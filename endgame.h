#pragma once
#include "game.h"
#include <chrono>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace endgame {

// A common scale lets us intersect bounds across different horizons.
// 6^32 and the sum of six endpoints fit into the compiler's 128-bit integer.
using Units = __uint128_t;
constexpr Units SCALE = Units{1679616} * 1679616 * 1679616 * 1679616;
struct Bounds {
    Units low = 0;
    Units high = SCALE;
};
struct Result {
    std::vector<Bounds> moves;
    int proven = -1;
    int depth = 0;
    std::uint64_t nodes = 0;
};

// Hold exact pre-roll values for positions with two or three pieces.
// Keys always use the moving player's orientation.
class Table {
public:
    // Enumerate both material splits and return the number of distinct keys.
    std::size_t build();
    // Solve a nonterminal pre-roll position with at most three pieces.
    Units value(const GameState& game);
    // Return the stored value if present, or solve and store a compact position.
    Units solve(const struct Board& board, int side);
private:
    std::unordered_map<std::uint64_t, Units> values;
};

// Evaluate a nonterminal board for a known roll, in getLegalMoves order.
// Each iteration has its own node cap. Zero milliseconds means no clock limit.
// Stop at a proof of optimality unless allScores is requested. Even partial
// iterations return rigorous intervals. A proven index of -1 means undecided.
Result search(const GameState& game, int die, Table& table, int maxDepth,
              std::uint64_t nodesPerDepth, int milliseconds = 0, bool allScores = false);

} // namespace endgame
