#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <cstdlib>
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

// Print the board with one-based x labels across the top and y labels down the left.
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

// Convert an internal row and column to a one-based (x, y) coordinate.
void printPosition(Position position) {
    std::cout << '(' << position.col + 1 << ", " << position.row + 1 << ')';
}

// Print the starting and ending squares of a move.
void printMove(const Move& move) {
    printPosition(move.from);
    std::cout << " -> ";
    printPosition(move.to);
}

// Read a permutation of the piece numbers in the displayed square order.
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

// List the eligible pieces and number their legal moves for selection.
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

// Wait for the player to roll or return to the menu.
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

// Read a valid move number, or return zero for the menu or end of input.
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
        if (input >> number && !(input >> extra) && number >= 1 &&
            number <= moveCount) {
            return number;
        }
        std::cout << "Invalid move number. Enter 1-" << moveCount << " or M: ";
    }
    return 0;
}

// Play and display a move, then report whether it ended the game.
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

// Play until a win, a menu request, or the end of input. Return true on a win.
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

// Accept a complete decimal value that fits in an unsigned 32-bit seed.
bool parseSeed(const std::string& text, std::uint32_t& seedValue) {
    const char* end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, seedValue);
    return result.ec == std::errc{} && result.ptr == end;
}

// Read the player's side and opening, then display the new board.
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

    // Assign both openings by color so the game can start with red.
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

// Run the main menu with one local game in memory.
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
                  << "Choose 1-3: ";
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
        } else {
            std::cout << "Invalid menu choice. Enter 1, 2, or 3.\n";
            continue;
        }

        // Keep paused games available and clear finished games.
        if (playGame(*currentGame, randomEngine)) {
            currentGame.reset();
        }
    }
    return 0;
}
