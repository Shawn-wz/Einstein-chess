#pragma once

#include <array>

constexpr int BOARD_SIZE = 5;
constexpr int RED = 1;
constexpr int BLUE = -1;

struct GameState {
    // Positive values are red pieces, negative values are blue, and zero is empty.
    std::array<std::array<int, BOARD_SIZE>, BOARD_SIZE> board;
    int playerSide;
    int currentSide;
};

GameState createGame(int playerSide);
