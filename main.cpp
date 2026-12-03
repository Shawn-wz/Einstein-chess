#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include "ai.h"
#include "game.h"

// Keep the current roll with the local game so a turn can resume after rolling.
struct LocalGame {
    GameState state;
    int die = 0; // Zero means the current turn has not rolled yet.
};

// Write a local game as JSON.
// Use signed piece IDs on the board and store 0 as die before a roll.
void writeSaveJson(std::ostream& output, const LocalGame& localGame) {
    const GameState& game = localGame.state;
    output << "{\n  \"board\": [\n";
    for (int row = 0; row < BOARD_SIZE; ++row) {
        output << "    [";
        for (int col = 0; col < BOARD_SIZE; ++col) {
            if (col > 0) {
                output << ", ";
            }
            output << game.board[row][col];
        }
        output << (row + 1 == BOARD_SIZE ? "]\n" : "],\n");
    }
    output << "  ],\n"
           << "  \"playerSide\": " << game.playerSide << ",\n"
           << "  \"currentSide\": " << game.currentSide << ",\n"
           << "  \"die\": " << localGame.die << "\n}\n";
}

// Publish a complete JSON save.
// Write to temporaryFile first, and return false if writing or renaming fails.
bool writeSaveFile(const LocalGame& localGame,
                   const std::filesystem::path& temporaryFile,
                   const std::filesystem::path& savePath) {
    std::ofstream output(temporaryFile);
    writeSaveJson(output, localGame);
    output.close();

    std::error_code error;
    if (output) {
        std::filesystem::rename(temporaryFile, savePath, error);
    }
    const bool saved = output && !error;
    std::filesystem::remove(temporaryFile, error);
    return saved;
}

// Save the current game in the first available numbered slot.
// Return its path under save/, or std::nullopt if the save cannot be written.
std::optional<std::filesystem::path> saveGame(const LocalGame& localGame) {
    const std::filesystem::path saveDirectory = "save";
    std::error_code error;
    std::filesystem::create_directory(saveDirectory, error);
    if (error) {
        return std::nullopt;
    }

    for (int number = 1; ; ++number) {
        const std::string filename = "save" + std::to_string(number) + ".json";
        const auto savePath = saveDirectory / filename;
        if (std::filesystem::exists(savePath, error)) {
            continue;
        }
        if (error) {
            return std::nullopt;
        }

        // Reserve this number while writing so two instances do not share it.
        const auto temporaryDirectory = saveDirectory / (filename + ".tmp");
        if (!std::filesystem::create_directory(temporaryDirectory, error)) {
            if (error) {
                return std::nullopt;
            }
            continue;
        }

        // Another instance may have finished this slot before we reserved it.
        const bool occupied = std::filesystem::exists(savePath, error);
        const bool saved = !error && !occupied &&
            writeSaveFile(localGame, temporaryDirectory / filename, savePath);
        std::filesystem::remove(temporaryDirectory, error);

        if (saved) {
            return savePath;
        }
        if (!occupied) {
            return std::nullopt;
        }
    }
}

// Display the current board.
// Write it to stdout with one-based x labels above and y labels on the left.
void printBoard(const GameState& game) {
    constexpr int cellWidth = 4;
    std::cout << "y\\x";
    for (int col = 0; col < BOARD_SIZE; ++col) {
        std::cout << std::setw(cellWidth) << col + 1;
    }
    std::cout << '\n';

    for (int row = 0; row < BOARD_SIZE; ++row) {
        std::cout << std::setw(3) << row + 1;
        for (int col = 0; col < BOARD_SIZE; ++col) {
            int piece = game.board[row][col];
            std::string label = ".";
            if (piece != 0) {
                label = piece > 0 ? "R" : "B";
                label += std::to_string(std::abs(piece));
            }
            std::cout << std::setw(cellWidth) << label;
        }
        std::cout << '\n';
    }
}

// Display a square's coordinates.
// Write one-based (x, y) to stdout without adding a newline.
void printPosition(Position position) {
    std::cout << '(' << position.col + 1 << ", " << position.row + 1 << ')';
}

// Display a move's starting and ending squares.
// Write start -> end to stdout in one-based (x, y) coordinates.
void printMove(const Move& move) {
    printPosition(move.from);
    std::cout << " -> ";
    printPosition(move.to);
}

// Read and validate the player's opening arrangement.
// Show the opening squares on stdout and read piece numbers from stdin.
// Return true with opening filled in display order, or false on a failed read.
// Use opening only on success.
bool readOpeningOrder(int side, OpeningOrder& opening) {
    std::cout << "\nOpening squares (x, y):";
    for (Position square : getOpeningSquares(side)) {
        std::cout << ' ';
        printPosition(square);
    }
    std::cout << "\nEnter piece numbers 1-6 in that order, separated by spaces: ";

    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream input(line);
        std::array<bool, PIECES_PER_SIDE + 1> used{};
        bool valid = true;
        std::string token;
        // Require one digit per token and reject repeated piece numbers.
        for (int& piece : opening) {
            if (!(input >> token) || token.size() != 1) {
                valid = false;
                break;
            }

            piece = token[0] - '0';
            if (piece < 1 || piece > PIECES_PER_SIDE || used[piece]) {
                valid = false;
                break;
            }
            used[piece] = true;
        }

        char extra;
        if (valid && !(input >> extra)) {
            return true;
        }
        std::cout << "Invalid opening. Enter each number from 1 to 6 once: ";
    }
    return false;
}

// Show the player's move choices.
// Write the eligible pieces and supplied moves to stdout, numbering moves from 1.
void printMoveChoices(const GameState& game, const std::vector<Move>& moves) {
    // A piece can appear as the starting square of several legal moves.
    std::array<bool, PIECES_PER_SIDE + 1> eligible{};
    for (const Move& move : moves) {
        int piece = game.board[move.from.row][move.from.col];
        eligible[std::abs(piece)] = true;
    }

    std::cout << "Eligible pieces:";
    for (int piece = 1; piece <= PIECES_PER_SIDE; ++piece) {
        if (eligible[piece]) {
            std::cout << ' ' << (game.currentSide == RED ? 'R' : 'B') << piece;
        }
    }

    std::cout << "\nLegal moves (x, y)\n";
    int number = 1;
    for (const Move& move : moves) {
        std::cout << number << ". ";
        printMove(move);
        std::cout << '\n';
        ++number;
    }
}

// Ask the player to roll or pause.
// Prompt on stdout and read from stdin. Return true for an empty line, or
// false for M/m or a failed read. Retry any other input.
bool readRollCommand() {
    std::cout << "\nPress Enter to roll or M for the main menu: ";
    std::string line;
    while (std::getline(std::cin, line)) {
        if (line.empty()) {
            return true;
        }
        if (line == "m" || line == "M") {
            return false;
        }
        std::cout << "Press Enter to roll or M for the main menu: ";
    }
    return false;
}

// Read the player's move selection.
// Prompt on stdout and retry invalid lines from stdin. Return a number in
// [1, moveCount], or 0 for M/m or a failed read.
int readMoveNumber(int moveCount) {
    std::string line;
    std::cout << "Choose a move (1-" << moveCount << ") or M for the main menu: ";
    while (std::getline(std::cin, line)) {
        if (line == "m" || line == "M") {
            return 0;
        }
        std::istringstream input(line);
        int number;
        char extra;
        // A second extraction skips whitespace and detects trailing text.
        if (input >> number && !(input >> extra) && number >= 1 &&
            number <= moveCount) {
            return number;
        }
        std::cout << "Invalid move number. Enter 1-" << moveCount << " or M: ";
    }
    return 0;
}

// Execute a move and check for a win.
// Update game for the legal move and print the move, board, and any winner
// to stdout. Return whether the mover won. The caller handles switching sides.
bool playMove(GameState& game, const Move& move) {
    applyMove(game, move);
    bool won = hasWon(game);
    std::cout << "\nBoard after ";
    printMove(move);
    std::cout << '\n';
    printBoard(game);
    if (won) {
        std::cout << (game.currentSide == RED ? "Red" : "Blue") << " wins!\n";
    }
    return won;
}

// Run the turns of a local game.
// Read commands from stdin and display play on stdout. Update localGame in place,
// reuse any pending roll, and draw new rolls and computer moves with randomEngine.
// Return true on a win, or false for a menu request or failed read.
bool playGame(LocalGame& localGame, std::mt19937& randomEngine) {
    GameState& game = localGame.state;
    std::uniform_int_distribution<int> rollDie(1, PIECES_PER_SIDE);
    while (true) {
        const bool playerTurn = game.currentSide == game.playerSide;
        const bool needsRoll = localGame.die == 0;
        if (needsRoll) {
            if (playerTurn && !readRollCommand()) {
                return false;
            }
            localGame.die = rollDie(randomEngine);
        }

        std::cout << '\n'
                  << (game.currentSide == RED ? "Red" : "Blue")
                  << (playerTurn ? " (you)" : " (computer)")
                  << (needsRoll ? " rolls " : " already rolled ")
                  << localGame.die << '\n';
        const std::vector<Move> moves = getLegalMoves(game, localGame.die);

        Move move;
        if (playerTurn) {
            printMoveChoices(game, moves);
            int moveNumber = readMoveNumber(moves.size());
            if (moveNumber == 0) {
                return false;
            }
            move = moves[moveNumber - 1];
        } else {
            move = chooseRandomMove(moves, randomEngine);
        }

        // Finish the turn and switch sides only if the game continues.
        const bool won = playMove(game, move);
        localGame.die = 0;
        if (won) {
            return true;
        }
        game.currentSide = -game.currentSide;
    }
}

// Parse a command-line seed.
// Return true if the whole string is a valid unsigned 32-bit decimal number.
// Use the output seedValue only on success.
bool parseSeed(const std::string& text, std::uint32_t& seedValue) {
    const char* end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, seedValue);
    return result.ec == std::errc{} && result.ptr == end;
}

// Set up a new local game.
// Prompt on stdout and read the player's side and opening from stdin. Shuffle
// the computer's opening with randomEngine and print the board to stdout.
// Return the new game, or std::nullopt if a read fails during setup.
std::optional<LocalGame> startNewGame(std::mt19937& randomEngine) {
    // Ask the player to choose a side.
    std::string choice;
    std::cout << "Choose your side (1 = Red, 2 = Blue): ";
    while (std::getline(std::cin, choice)) {
        if (choice == "1" || choice == "2") {
            break;
        }
        std::cout << "Please enter 1 for Red or 2 for Blue: ";
    }
    if (!std::cin) {
        return std::nullopt;
    }

    // Read the player's arrangement for the chosen corner.
    int playerSide = choice == "1" ? RED : BLUE;
    OpeningOrder playerOpening;
    if (!readOpeningOrder(playerSide, playerOpening)) {
        return std::nullopt;
    }

    // Fill the computer's opening with 1 through 6 before shuffling it.
    OpeningOrder computerOpening;
    std::iota(computerOpening.begin(), computerOpening.end(), 1);
    std::shuffle(computerOpening.begin(), computerOpening.end(), randomEngine);

    // Put the arrangements in red and blue order for createGame.
    const OpeningOrder& redOpening =
        playerSide == RED ? playerOpening : computerOpening;
    const OpeningOrder& blueOpening =
        playerSide == BLUE ? playerOpening : computerOpening;
    LocalGame localGame{createGame(playerSide, redOpening, blueOpening)};
    const GameState& game = localGame.state;
    std::cout << "\nOpening board\n";
    printBoard(game);

    std::cout << "\nYou play " << (game.playerSide == RED ? "Red" : "Blue")
              << ".\n";
    std::cout << "Red moves first ("
              << (game.currentSide == game.playerSide ? "you" : "computer")
              << ").\n";

    return localGame;
}

// Run the game's command-line interface.
// Read commands from stdin and display the menu and game on stdout. Return 0
// after Exit or a failed stdin read. For invalid arguments, print usage to
// stderr and return 1.
int main(int argc, char* argv[]) {
    // Use a supplied seed for repeatable runs or obtain one from random_device.
    std::uint32_t seedValue;
    if (argc == 1) {
        std::random_device seed;
        seedValue = seed();
    } else if (argc != 3 || std::string(argv[1]) != "--seed" ||
               !parseSeed(argv[2], seedValue)) {
        std::cerr << "Usage: Einstein-chess.exe [--seed <0-4294967295>]\n";
        return 1;
    }

    // Share the engine across openings, dice rolls, and computer moves.
    std::mt19937 randomEngine(seedValue);
    std::optional<LocalGame> currentGame;
    while (std::cin) {
        std::cout << "\nMain menu\n1. New game\n2. Continue\n3. Exit\n"
                  << "4. Save game\nChoose 1-4: ";
        std::string choice;
        if (!std::getline(std::cin, choice) || choice == "3") {
            break;
        }

        if (choice == "1") {
            currentGame = startNewGame(randomEngine);
            if (!currentGame) {
                break;
            }
        } else if (choice == "2") {
            if (!currentGame) {
                std::cout << "No game to continue.\n";
                continue;
            }
            std::cout << "\nCurrent board\n";
            printBoard(currentGame->state);
        } else if (choice == "4") {
            if (!currentGame) {
                std::cout << "No game to save.\n";
            } else if (const auto savePath = saveGame(*currentGame)) {
                std::cout << "Game saved to " << savePath->generic_string() << ".\n";
            } else {
                std::cout << "Could not save the game in the save directory.\n";
            }
            continue;
        } else {
            std::cout << "Invalid menu choice. Enter a number from 1 to 4.\n";
            continue;
        }

        // Keep paused games available and clear finished games.
        if (playGame(*currentGame, randomEngine)) {
            currentGame.reset();
        }
    }
    return 0;
}
