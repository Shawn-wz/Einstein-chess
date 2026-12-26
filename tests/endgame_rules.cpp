#include "endgame.h"
#include <algorithm>
#include <cassert>
#include <iostream>

using namespace endgame;

// Place one piece at a zero-based square in both rules-engine representations.
void put(GameState& game, int id, int square) {
    game.board[square / 5][square % 5] = id;
    game.piecePositions[id] = {square / 5, square % 5};
}

// Check the exact Bellman equation independently using the game's legal moves,
// captures, victory checks, and all six rolls without any dice compression.
void check(const GameState& game, Table& table) {
    Units sum = 0;
    for (int die = 1; die <= 6; ++die) {
        Units best = 0;
        for (auto move : getLegalMoves(game, die)) {
            GameState after = game;
            applyMove(after, move);
            if (hasWon(after)) {
                best = SCALE;
                break;
            }
            after.currentSide *= -1;
            best = std::max(best, SCALE - table.value(after));
        }
        sum += best;
    }
    assert(6 * table.value(game) == sum);
}

// Check both moving sides and all two-piece number combinations. Vary the
// singleton's number independently of the table builder's chosen convention.
int main() {
    Table table;
    const auto keys = table.build();
    int checked = 0;
    for (int red = 0; red < 24; ++red) {
        for (int blue = 1; blue < 25; ++blue) {
            if (red == blue) continue;
            GameState pair{};
            put(pair, red % 6 + 1, red);
            put(pair, -(blue % 6 + 1), blue);
            for (int side : {RED, BLUE}) {
                pair.currentSide = side;
                check(pair, table);
                ++checked;
            }
            for (int a = 1; a <= 6; ++a) {
                for (int b = a + 1; b <= 6; ++b) {
                    for (int other = 0; other < 24; ++other) {
                        if (other == red || other == blue) continue;
                        GameState triple{};
                        put(triple, a, red);
                        put(triple, b, other);
                        put(triple, -(blue % 6 + 1), blue);
                        for (int side : {RED, BLUE}) {
                            triple.currentSide = side;
                            check(triple, table);
                            ++checked;
                        }
                    }
                }
            }
        }
    }
    assert(table.build() == keys);
    std::cout << checked << " Bellman equations checked for " << keys << " keys\n";
}
