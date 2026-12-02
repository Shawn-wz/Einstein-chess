#include <cstdlib>
#include <iomanip>
#include <iostream>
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
              << ") -> (" << move.to.col + 1 << ", " << move.to.row + 1
              << ')';
}

int main() {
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

    int playerSide = choice == "1" ? RED : BLUE;
    GameState game = createGame(playerSide);
    std::cout << "\nOpening board\n";
    printBoard(game);

    std::cout << "\nYou play " << (game.playerSide == RED ? "Red" : "Blue")
              << ".\n";
    std::cout << "Red moves first ("
              << (game.currentSide == game.playerSide ? "you" : "computer")
              << ").\n";

    // Demonstrate one legal move with a fixed roll.
    constexpr int die = 1;
    const std::vector<Move> moves = getLegalMoves(game, die);
    std::cout << "\nDemo roll: " << die << "\nLegal moves (x, y)\n";
    for (const Move& move : moves) {
        printMove(move);
        std::cout << '\n';
    }
    if (!moves.empty()) {
        std::cout << "\nBoard after ";
        printMove(moves.front());
        std::cout << '\n';
        applyMove(game, moves.front());
        printBoard(game);
    }
    return 0;
}
