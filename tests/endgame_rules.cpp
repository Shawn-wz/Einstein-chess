#include "endgame.h"
#include <algorithm>
#include <cassert>
#include <iostream>
#include <string>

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

// Enumerate one team independently in absolute board coordinates. Use
// lexicographic order on all six piece positions to break number symmetry.
using Team = std::array<int, 6>;
struct Placement {
    Team squares;
    unsigned occupied;
    int mirrorOrder;
};

// Append placements excluding the team's own goal. Zero means captured.
void generate(std::vector<Placement>& out, Team& team, int id, int left, int goal, unsigned used) {
    if (!left) {
        Team reversed = team;
        std::reverse(reversed.begin(), reversed.end());
        if (team > reversed) return;
        Team mirror = team;
        for (int& p : mirror)
            if (p) p = 1 + (p - 1) % 5 * 5 + (p - 1) / 5;
        reversed = mirror;
        std::reverse(reversed.begin(), reversed.end());
        mirror = std::min(mirror, reversed);
        out.push_back({team, used, (team > mirror) - (team < mirror)});
        return;
    }
    // A lone piece always uses ID 6 here.
    if (!used && left == 1) id = 5;
    for (int i = id; i <= 6 - left; ++i) {
        for (int p = 1; p <= 25; ++p) {
            if (p == goal || (used & (1u << p))) continue;
            team[i] = p;
            generate(out, team, i + 1, left - 1, goal, used | (1u << p));
            team[i] = 0;
        }
    }
}

// Check one representative of every four-piece orbit with game.cpp.
void checkFour(Table& table) {
    auto keys = table.buildFour();
    std::size_t checked = 0;
    for (int n : {1, 2, 3}) {
        Team team{};
        std::vector<Placement> red, blue;
        generate(red, team, 0, n, 25, 0);
        generate(blue, team, 0, 4 - n, 1, 0);
        for (const auto& a : red) {
            if (a.mirrorOrder > 0) continue;
            for (const auto& b : blue) {
                if ((a.occupied & b.occupied) || (!a.mirrorOrder && b.mirrorOrder > 0)) continue;
                GameState game{};
                game.currentSide = RED;
                for (int i = 0; i < 6; ++i) {
                    if (a.squares[i]) put(game, i + 1, a.squares[i] - 1);
                    if (b.squares[i]) put(game, -i - 1, b.squares[i] - 1);
                }
                check(game, table);
                ++checked;
            }
        }
        std::cout << n << "v" << 4 - n << " cumulative four-piece checks: " << checked << std::endl;
    }
    assert(keys == checked && table.buildFour() == keys);
}

// Check all orientations of a six-piece reference, including interrupted
// proofs. Exact fractions are from game 6b2013187645315f669a2642, ply 15.
void checkSearch(Table& table) {
    GameState base{};
    put(base, 2, 12);
    put(base, 3, 13);
    put(base, 6, 16);
    put(base, -4, 14);
    put(base, -2, 18);
    put(base, -3, 22);
    for (int flags = 0; flags < 16; ++flags) {
        GameState game{};
        game.currentSide = flags & 8 ? BLUE : RED;
        for (auto [piece, pos] : base.piecePositions) {
            int id = piece;
            if (flags & 1) std::swap(pos.row, pos.col);
            if (flags & 2 && piece > 0) id = 7 - piece;
            if (flags & 4 && piece < 0) id = -7 - piece;
            int square = pos.row * 5 + pos.col;
            if (flags & 8) square = 24 - square;
            put(game, id * game.currentSide, square);
        }
        int die = flags & 2 ? 4 : 3;
        auto moves = getLegalMoves(game, die);
        assert(moves.size() == 3);
        for (int cap : {1, 128, 500000}) {
            auto result = search(game, die, table, 16, cap, 0, true, true);
            for (int i = 0; i < 3; ++i) {
                auto [a, b] = moves[i];
                bool horizontal = a.row == b.row;
                if (flags & 1) horizontal = a.col == b.col;
                bool diagonal = a.row != b.row && a.col != b.col;
                Units exact = diagonal ? SCALE * 7753 / 7776 :
                              horizontal ? SCALE * 5870 / 6561 : SCALE * 431 / 432;
                auto v = result.moves[i];
                assert(v.low <= exact && exact <= v.high);
                if (cap == 500000) assert(v.low == v.high && result.cuts > 0);
                if (result.proven == i) assert(exact == SCALE * 431 / 432);
            }
        }
    }
}

// Check both moving sides and all two-piece number combinations. Vary the
// singleton's number independently of the table builder's chosen convention.
int main(int argc, char** argv) {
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
    checkSearch(table);
    if (argc == 2 && std::string(argv[1]) == "--four") {
        checkFour(table);
        checkSearch(table);
    }
}
