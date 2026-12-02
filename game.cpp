#include "game.h"

GameState createGame(int playerSide) {
    // Use the sample opening from the course rules. Red always starts.
    GameState game = {
        {{
            {1, 2, 3, 0, 0},
            {4, 5, 0, 0, 0},
            {6, 0, 0, 0, -4},
            {0, 0, 0, -5, -6},
            {0, 0, -3, -2, -1}
        }},
        playerSide,
        RED
    };
    return game;
}
