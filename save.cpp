#include "save.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>

namespace {

constexpr char SAVE_DIRECTORY[] = "save";
constexpr char SAVE_EXTENSION[] = ".txt";
constexpr char SAVE_FORMAT[] = "EinsteinChessReplay1";
constexpr char SAVE_WITH_ENGINE[] = "EinsteinChessReplay2";

enum class SaveResult { Written, Unavailable, Failed };

// Build the path for a numbered file in the save directory.
std::filesystem::path savePathForNumber(int number) {
    return std::filesystem::path(SAVE_DIRECTORY) /
        ("save" + std::to_string(number) + SAVE_EXTENSION);
}

// Build the temporary directory path used to reserve a numbered save slot.
std::filesystem::path temporarySaveDirectory(std::filesystem::path savePath) {
    savePath += ".tmp";
    return savePath;
}

// Publish a complete text save.
// Write and close temporaryFile before renaming it to savePath.
// Return false if writing or renaming fails.
bool writeSaveFile(const LocalGame& localGame,
                   const std::filesystem::path& temporaryFile,
                   const std::filesystem::path& savePath) {
    const auto& history = localGame.history;
    const GameState& start = history.empty() ? localGame.state : history.front().before;
    std::ofstream output(temporaryFile);
    const auto& settings = localGame.computer;
    if (settings.level == Level::Normal) {
        output << SAVE_FORMAT << '\n';
    } else {
        output << SAVE_WITH_ENGINE << '\n' << static_cast<int>(settings.level) << ' '
               << settings.neural << ' ' << settings.depth << ' ' << settings.milliseconds << '\n';
    }
    output << start.playerSide << ' ' << start.currentSide << ' '
           << localGame.die << ' ' << history.size() << '\n';
    for (const auto& row : start.board) {
        for (int piece : row) {
            output << std::setw(3) << piece;
        }
        output << '\n';
    }
    // The starting board and moves reconstruct every later board on load.
    output << localGame.randomEngine << '\n';
    for (const TurnRecord& turn : history) {
        const Move& move = turn.move;
        output << turn.die << ' ' << move.from.row << ' ' << move.from.col << ' '
               << move.to.row << ' ' << move.to.col << '\n';
        if (turn.randomEngine) {
            output << *turn.randomEngine << '\n';
        }
    }
    output.close();

    std::error_code error;
    if (output) {
        std::filesystem::rename(temporaryFile, savePath, error);
    }
    const bool saved = output && !error;
    std::filesystem::remove(temporaryFile, error);
    return saved;
}

// Reserve a numbered slot and publish a complete save there.
// Check the target while the slot is reserved. Return Unavailable if another
// writer holds the slot or the target does not match the requested operation.
SaveResult writeSaveToSlot(const LocalGame& localGame,
                           const std::filesystem::path& savePath, bool overwrite) {
    const auto temporaryDirectory = temporarySaveDirectory(savePath);
    std::error_code error;
    if (!std::filesystem::create_directory(temporaryDirectory, error)) {
        return error ? SaveResult::Failed : SaveResult::Unavailable;
    }

    // New saves need a free slot. Overwrites need an existing regular file.
    const bool canWrite = overwrite ? std::filesystem::is_regular_file(savePath, error)
                                   : !std::filesystem::exists(savePath, error);
    SaveResult result = SaveResult::Failed;
    if (!error) {
        if (!canWrite) {
            result = SaveResult::Unavailable;
        } else if (writeSaveFile(localGame, temporaryDirectory / savePath.filename(), savePath)) {
            result = SaveResult::Written;
        }
    }
    std::filesystem::remove(temporaryDirectory, error);
    return result;
}

// Read a board, building its position table and rejecting duplicate piece IDs.
bool readBoard(std::istream& input, GameState& game) {
    for (int row = 0; row < BOARD_SIZE; ++row) {
        for (int col = 0; col < BOARD_SIZE; ++col) {
            int& piece = game.board[row][col];
            if (!(input >> piece) || piece < -PIECES_PER_SIDE ||
                piece > PIECES_PER_SIDE) {
                return false;
            }
            if (piece != 0 &&
                !game.piecePositions.emplace(piece, Position{row, col}).second) {
                return false;
            }
        }
    }

    return true;
}

// Validate the starting position and the saved position's pending roll.
// A game history must begin before either side has won.
bool canStartFrom(GameState& game, int die) {
    if ((game.playerSide != RED && game.playerSide != BLUE) ||
        (game.currentSide != RED && game.currentSide != BLUE) ||
        die < 0 || die > PIECES_PER_SIDE || hasWon(game)) {
        return false;
    }

    // Reuse the win rule for the other side, then restore the turn.
    game.currentSide = -game.currentSide;
    const bool opponentWon = hasWon(game);
    game.currentSide = -game.currentSide;
    return !opponentWon;
}

// Read a move and its optional player checkpoint, then reconstruct the next board.
// Reject illegal moves before applying them to the current position.
bool readTurn(std::istream& input, LocalGame& game) {
    int die;
    Move move;
    if (!(input >> die >> move.from.row >> move.from.col >> move.to.row >> move.to.col)) {
        return false;
    }
    const auto legalMoves = getLegalMoves(game.state, die);
    const bool legal = std::any_of(legalMoves.begin(), legalMoves.end(), [&](const Move& legalMove) {
        return move.from.row == legalMove.from.row && move.from.col == legalMove.from.col &&
               move.to.row == legalMove.to.row && move.to.col == legalMove.to.col;
    });
    if (!legal) {
        return false;
    }

    TurnRecord turn{game.state, move, die, std::nullopt};
    if (game.state.currentSide == game.state.playerSide && !(input >> turn.randomEngine.emplace())) {
        return false;
    }
    game.history.push_back(std::move(turn));
    applyMove(game.state, move);
    if (!hasWon(game.state)) {
        game.state.currentSide = -game.state.currentSide;
    }
    return true;
}

// Read a save and rebuild its snapshots by replaying its legal moves.
bool readSaveData(std::istream& input, LocalGame& game) {
    std::string format;
    if (!(input >> format)) return false;
    if (format == SAVE_WITH_ENGINE) {
        auto& settings = game.computer;
        int level;
        if (!(input >> level >> settings.neural >> settings.depth >> settings.milliseconds) ||
            level < 0 || level > static_cast<int>(Level::Custom) ||
            settings.depth < 1 || settings.depth > 12 ||
            settings.milliseconds < 1 || settings.milliseconds > 500) return false;
        settings.level = static_cast<Level>(level);
    } else if (format != SAVE_FORMAT) {
        return false;
    }

    int turnCount;
    if (!(input >> game.state.playerSide >> game.state.currentSide >> game.die >> turnCount) ||
        turnCount < 0 ||
        !readBoard(input, game.state) || !canStartFrom(game.state, game.die)) {
        return false;
    }
    if (!(input >> game.randomEngine)) {
        return false;
    }
    for (int i = 0; i < turnCount; ++i) {
        if (hasWon(game.state) || !readTurn(input, game)) {
            return false;
        }
    }

    input >> std::ws;
    return input.eof() && !input.bad() && (game.die == 0 || !hasWon(game.state));
}

} // namespace

// Format a save's modification time as a local date and time.
// Return "Unknown" when the timestamp is missing or cannot be converted.
std::string formatSaveTime(const SaveInfo& save) {
    if (save.modified) {
        using std::chrono::system_clock;
        using FileClock = std::filesystem::file_time_type::clock;
        // C++17 has no direct conversion from file time to system time.
        const auto systemTime = system_clock::now() + (*save.modified - FileClock::now());
        const auto seconds = std::chrono::round<std::chrono::seconds>(systemTime);
        const std::time_t timestamp = system_clock::to_time_t(seconds);
        if (const std::tm* local = std::localtime(&timestamp)) {
            std::ostringstream label;
            label << std::put_time(local, "%Y-%m-%d %H:%M:%S");
            return label.str();
        }
    }
    return "Unknown";
}

// Save the current game in the first available numbered slot.
// Return its path under save/, or std::nullopt if the save cannot be written.
std::optional<std::filesystem::path> saveGame(const LocalGame& localGame) {
    const std::filesystem::path saveDirectory = SAVE_DIRECTORY;
    std::error_code error;
    std::filesystem::create_directory(saveDirectory, error);
    if (error) {
        return std::nullopt;
    }

    for (int number = 1; ; ++number) {
        const auto savePath = savePathForNumber(number);
        if (std::filesystem::exists(savePath, error)) {
            continue;
        }
        if (error) {
            return std::nullopt;
        }

        const SaveResult result = writeSaveToSlot(localGame, savePath, false);
        if (result == SaveResult::Written) {
            return savePath;
        }
        if (result == SaveResult::Failed) {
            return std::nullopt;
        }
    }
}

// Overwrite an existing numbered save in the save directory.
// Return false for an invalid number or when the existing file cannot be replaced.
bool overwriteSave(const LocalGame& localGame, int number) {
    return number > 0 &&
        writeSaveToSlot(localGame, savePathForNumber(number), true) == SaveResult::Written;
}

// Delete an existing numbered file from the save directory.
// Return false if the slot is invalid, busy, or cannot be deleted.
bool deleteSave(int number) {
    if (number <= 0) {
        return false;
    }

    // Use the same reservation as saving so the slot cannot be written at the same time.
    const auto path = savePathForNumber(number);
    const auto temporaryDirectory = temporarySaveDirectory(path);
    std::error_code error;
    if (!std::filesystem::create_directory(temporaryDirectory, error)) {
        return false;
    }

    const bool removed = std::filesystem::is_regular_file(path, error) &&
        std::filesystem::remove(path, error);
    std::filesystem::remove(temporaryDirectory, error);
    return removed;
}

// Read the numbered save files and their list details.
// Return newest first, with unknown times last and ties ordered by save number.
std::vector<SaveInfo> listSaves() {
    std::vector<SaveInfo> saves;
    std::error_code error;
    const std::filesystem::directory_iterator end;
    for (std::filesystem::directory_iterator entry(SAVE_DIRECTORY, error);
         !error && entry != end; entry.increment(error)) {
        std::error_code fileError;
        const auto& path = entry->path();
        if (path.extension() != SAVE_EXTENSION || !entry->is_regular_file(fileError)) {
            continue;
        }
        const std::string name = path.stem().u8string();
        if (name.size() < 5 || name.compare(0, 4, "save") != 0) {
            continue;
        }
        const char* first = name.data() + 4;
        const char* last = name.data() + name.size();
        int number;
        const auto result = std::from_chars(first, last, number);
        if (result.ec == std::errc{} && result.ptr == last && number > 0 &&
            *first != '0') {
            SaveInfo save{number, std::nullopt, std::nullopt, std::nullopt};
            const auto modified = entry->last_write_time(fileError);
            if (!fileError) {
                save.modified = modified;
            }
            if (const auto game = loadGame(number)) {
                save.playerSide = game->state.playerSide;
                if (hasWon(game->state)) {
                    save.winner = game->state.currentSide;
                }
            }
            saves.push_back(save);
        }
    }
    std::sort(saves.begin(), saves.end(), [](const SaveInfo& left, const SaveInfo& right) {
        if (left.modified != right.modified) {
            return left.modified > right.modified;
        }
        return left.number < right.number;
    });
    return saves;
}

// Restore one game from its save file.
// Read and validate a temporary game before returning it to the caller.
std::optional<LocalGame> loadGame(int number) {
    if (number <= 0) {
        return std::nullopt;
    }
    std::ifstream input(savePathForNumber(number), std::ios::binary);
    LocalGame localGame{};
    if (!input || !readSaveData(input, localGame)) {
        return std::nullopt;
    }
    return localGame;
}

// Read a standalone board or the current position of a replay save.
// Return std::nullopt for invalid input or a finished position.
std::optional<LocalGame> readPosition(std::istream& input) {
    LocalGame position{};
    input >> std::ws;
    if (input.peek() == SAVE_FORMAT[0]) {
        if (!readSaveData(input, position)) {
            return std::nullopt;
        }
    } else {
        if (!(input >> position.state.playerSide >> position.state.currentSide >> position.die) ||
            !readBoard(input, position.state)) {
            return std::nullopt;
        }
        input >> std::ws;
        if (!input.eof() || input.bad()) {
            return std::nullopt;
        }
    }
    if (!canStartFrom(position.state, position.die)) {
        return std::nullopt;
    }
    return position;
}
