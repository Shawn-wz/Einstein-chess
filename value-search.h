#pragma once

#include <chrono>

#include "ai.h"
#include "value.h"

// Each move reduces the total Manhattan distance to the pieces' goal corners.
constexpr std::uint32_t VALUE_SEARCH_MAX_DEPTH = 4 * PIECES_PER_SIDE * (BOARD_SIZE - 1);

// Keep the chosen move and only the scores from the last complete iteration.
struct ValueSearchResult {
    Move move;
    std::vector<ScoredMove> scores;
    std::uint32_t depth = 0;
    bool timedOut = false;
};

// Run timed Expectiminimax with the value network at nonterminal leaves.
// Pass a nonempty legal move list for the known root roll. Depth counts the
// current move, and scores use the root player's perspective in [-100, 100].
// If no depth completes, return an immediate win or the first legal move with
// depth zero and no scores. Stop early if every root move is solved to the end.
ValueSearchResult searchValueMoves(const GameState& game, const std::vector<Move>& moves,
                                   const ValueNetwork& network,
                                   std::chrono::milliseconds timeLimit,
                                   std::uint32_t maxDepth = VALUE_SEARCH_MAX_DEPTH);

// Run the same timed search with the hand-written static evaluation at
// nonterminal leaves. Scores use that evaluation's scale (roughly -60 to 60)
// instead of [-100, 100], so compare them only within one run. Compare this
// strategy against searchValueMoves to hold the engine constant and vary only
// the leaf evaluation.
ValueSearchResult searchHandMoves(const GameState& game, const std::vector<Move>& moves,
                                  std::chrono::milliseconds timeLimit,
                                  std::uint32_t maxDepth = VALUE_SEARCH_MAX_DEPTH);
