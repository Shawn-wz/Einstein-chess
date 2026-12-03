#include "save.h"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <iomanip>
#include <string>
#include <system_error>

namespace {

constexpr char SAVE_DIRECTORY[] = "save";
constexpr char SAVE_EXTENSION[] = ".txt";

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
    const GameState& game = localGame.state;
    std::ofstream output(temporaryFile);
    output << game.playerSide << ' ' << game.currentSide << ' ' << localGame.die << '\n';
    for (const auto& row : game.board) {
        for (int piece : row) {
            output << std::setw(3) << piece;
        }
        output << '\n';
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

// Read a saved game and rebuild its piece positions.
// Read the turn data followed by the board. Return false for invalid data.
bool readSaveData(std::istream& input, LocalGame& localGame) {
    GameState& game = localGame.state;
    if (!(input >> game.playerSide >> game.currentSide >> localGame.die)) {
        return false;
    }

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

    input >> std::ws;
    return input.eof() && !input.bad();
}

// Check that a saved game represents a turn still in progress.
// Return false for invalid sides, an invalid roll, or a winner on either side.
bool canResume(LocalGame& localGame) {
    GameState& game = localGame.state;
    if ((game.playerSide != RED && game.playerSide != BLUE) ||
        (game.currentSide != RED && game.currentSide != BLUE) ||
        localGame.die < 0 || localGame.die > PIECES_PER_SIDE || hasWon(game)) {
        return false;
    }

    // Reuse the win rule for the other side, then restore the turn.
    game.currentSide = -game.currentSide;
    const bool opponentWon = hasWon(game);
    game.currentSide = -game.currentSide;
    return !opponentWon;
}

} // namespace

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
            SaveInfo save{number, std::nullopt, std::nullopt};
            const auto modified = entry->last_write_time(fileError);
            if (!fileError) {
                save.modified = modified;
            }
            if (const auto game = loadGame(number)) {
                save.playerSide = game->state.playerSide;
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
    if (!input || !readSaveData(input, localGame) || !canResume(localGame)) {
        return std::nullopt;
    }
    return localGame;
}
