#pragma once
#include "game.h"
#include <chrono>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace endgame {

struct Board;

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
    std::uint64_t cuts = 0;
};

// Hold exact pre-roll values for two or three pieces, optionally also four.
// Keys always use the moving player's orientation.
class Table {
public:
    // Enumerate two and three pieces and return the number of distinct keys.
    std::size_t build();
    // Build the full four-piece extension and return its distinct key count.
    std::size_t buildFour();
    // Return the number of pieces covered by exact lookups.
    int limit() const { return four.empty() ? 3 : 4; }
    // Return bytes reserved for the four-piece value array alone.
    std::size_t fourBytes() const { return four.capacity() * sizeof(Units); }
    // Solve a nonterminal pre-roll position within the table's material limit.
    Units value(const GameState& game);
    // Return the stored value if present, or solve and store a compact position.
    Units solve(const Board& board, int side);
private:
    std::unordered_map<std::uint64_t, Units> values;
    std::vector<Units> four;
    std::size_t filled = 0;
    // Compute the exact pre-roll mean from recursively solved successors.
    Units evaluate(const Board& board, int side);
};

// Evaluate a nonterminal board for a known roll, in getLegalMoves order.
// Each iteration has its own node cap. Zero milliseconds means no clock limit.
// Stop at a proof of optimality unless allScores is requested. Even partial
// iterations return rigorous intervals. A proven index of -1 means undecided.
// With prune enabled a sibling's guaranteed score can stop a child early.
Result search(const GameState& game, int die, Table& table, int maxDepth,
              std::uint64_t nodesPerDepth, int milliseconds = 0, bool allScores = false,
              bool prune = false);

} // namespace endgame
