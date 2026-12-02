#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <string>

#include "game.h"

void printBoard(const GameState& game) {
    // The terminal uses one-based coordinates in (column, row) order.
    std::cout << "\nOpening board (column, row)\n";
    std::cout << "     ";
    for (int column = 0; column < BOARD_SIZE; ++column) {
        std::cout << std::setw(4) << column + 1;
    }
    std::cout << '\n';

    for (int row = 0; row < BOARD_SIZE; ++row) {
        std::cout << "Row " << row + 1;
        for (int column = 0; column < BOARD_SIZE; ++column) {
            int piece = game.board[row][column];
            std::string label = ".";
            if (piece != 0) {
                label = piece > 0 ? "R" : "B";
                label += std::to_string(std::abs(piece));
            }
            std::cout << std::setw(4) << label;
        }
        std::cout << '\n';
    }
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
    printBoard(game);

    std::cout << "\nYou play " << (game.playerSide == RED ? "Red" : "Blue") << ".\n";
    std::cout << "Red moves first ("
              << (game.currentSide == game.playerSide ? "you" : "computer") << ").\n";
    return 0;
}
