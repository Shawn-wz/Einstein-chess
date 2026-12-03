#include "console.h"

#include <array>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

namespace {

// Parse a single integer from a full input line.
// Return true with number assigned if the line contains only the integer and whitespace.
bool parseNumber(const std::string& line, int& number) {
    std::istringstream input(line);
    char extra;
    return (input >> number) && !(input >> extra);
}

// Display a square's coordinates.
// Write one-based (x, y) to stdout without adding a newline.
void printPosition(Position position) {
    std::cout << '(' << position.col + 1 << ", " << position.row + 1 << ')';
}

} // namespace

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
        int number;
        if (parseNumber(line, number) && number >= 1 && number <= moveCount) {
            return number;
        }
        std::cout << "Invalid move number. Enter 1-" << moveCount << " or M: ";
    }
    return 0;
}

// Ask the player to choose a side.
// Prompt on stdout and return RED or BLUE from stdin, or an empty result if input ends.
std::optional<int> readPlayerSide() {
    std::cout << "Choose your side (1 = Red, 2 = Blue): ";
    std::string choice;
    while (std::getline(std::cin, choice)) {
        if (choice == "1" || choice == "2") {
            return choice == "1" ? RED : BLUE;
        }
        std::cout << "Please enter 1 for Red or 2 for Blue: ";
    }
    return std::nullopt;
}

// Ask which saved game to open.
// Print available numbers and read one from stdin. Return std::nullopt if no
// saves exist, the choice is invalid, the player cancels, or reading fails.
std::optional<int> readSaveNumber(const std::vector<int>& numbers) {
    if (numbers.empty()) {
        std::cout << "No saves found.\n";
        return std::nullopt;
    }

    std::cout << "\nAvailable saves:";
    for (int number : numbers) {
        std::cout << ' ' << number;
    }
    std::cout << "\nEnter a save number or M for the main menu: ";

    std::string line;
    if (!std::getline(std::cin, line) || line == "M" || line == "m") {
        return std::nullopt;
    }
    int number;
    if (!parseNumber(line, number) || number <= 0) {
        std::cout << "Invalid save number.\n";
        return std::nullopt;
    }
    return number;
}
