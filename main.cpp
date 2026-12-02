#include <array>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "game.h"

void printBoard(const GameState& game) {
    // Display one-based x coordinates across the top and y down the left.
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

void printMove(const Move& move) {
    std::cout << '(' << move.from.col + 1 << ", " << move.from.row + 1
              << ") -> (" << move.to.col + 1 << ", " << move.to.row + 1 << ')';
}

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

int readMoveNumber(int moveCount) {
    std::string line;
    std::cout << "Choose a move (1-" << moveCount << "): ";
    while (std::getline(std::cin, line)) {
        std::istringstream input(line);
        int number;
        char extra;
        if (input >> number && !(input >> extra) && number >= 1 &&
            number <= moveCount) {
            return number;
        }
        std::cout << "Invalid move number. Enter 1-" << moveCount << ": ";
    }
    return 0;
}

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

int main() {
    // The player choose a side.
    std::string choice;
    std::cout << "Choose your side (1 = Red, 2 = Blue): ";
    while (std::getline(std::cin, choice)) {
        if (choice == "1" || choice == "2") {
            break;
        }
        std::cout << "Please enter 1 for Red or 2 for Blue: ";
    }
    if (!std::cin) {
        return 0;
    }

    // Start a game.
    int playerSide = choice == "1" ? RED : BLUE;
    GameState game = createGame(playerSide);
    std::cout << "\nOpening board\n";
    printBoard(game);

    std::cout << "\nYou play " << (game.playerSide == RED ? "Red" : "Blue")
              << ".\n";
    std::cout << "Red moves first ("
              << (game.currentSide == game.playerSide ? "you" : "computer")
              << ").\n";

    // Use the same roll each turn to make the game reproducible.
    constexpr int die = 1;
    while (true) {
        bool playerTurn = game.currentSide == game.playerSide;
        std::cout << '\n' << (game.currentSide == RED ? "Red" : "Blue")
                  << (playerTurn ? " (you)" : " (computer)")
                  << " rolls " << die << '\n';
        const std::vector<Move> moves = getLegalMoves(game, die);

        int moveNumber = 1; // The computer picks the first legal move.
        if (playerTurn) {
            printMoveChoices(game, moves);
            moveNumber = readMoveNumber(moves.size());
            if (moveNumber == 0) {
                break;
            }
        }

        if (playMove(game, moves[moveNumber - 1])) {
            break;
        }
        game.currentSide = -game.currentSide;
    }
    return 0;
}
