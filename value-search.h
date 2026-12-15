#pragma once

#include <chrono>

#include "ai.h"
#include "value.h"

// Each move reduces the total Manhattan distance to the pieces' goal corners.
constexpr std::uint32_t VALUE_SEARCH_MAX_DEPTH = 4 * PIECES_PER_SIDE * (BOARD_SIZE - 1);

enum class ValueSearchMode { FullScores, MoveOnly };

// Return the fixed-depth expected score for the moving player before rolling.
// The caller supplies a nonterminal board. Depth counts moves after this roll.
double scoreValueBeforeRoll(const GameState& game, const ValueNetwork& network,
                            std::uint32_t depth);

// Keep the chosen move and the depth of the last complete iteration.
// FullScores also returns all exact root scores from that iteration.
struct ValueSearchResult {
    Move move;
    std::vector<ScoredMove> scores;
    std::uint32_t depth = 0;
    bool timedOut = false;
    // Legal root moves and how many non-winning ones leave an immediate loss.
    std::uint32_t rootMoves = 0;
    std::uint32_t unsafeRootMoves = 0;
    // Whether the selected move leaves such an immediate win.
    bool choseUnsafeMove = false;
    // Whether the defense filter restricted the root moves to safe candidates.
    bool defenseApplied = false;
    // Number of root moves excluded by that filter.
    std::uint32_t defenseBlocked = 0;
};

// Run timed Expectiminimax with the value network at nonterminal leaves.
// Pass a nonempty legal move list for the known root roll. Depth counts the
// current move, and scores use the root player's perspective in [-100, 100].
// If no depth completes, return an immediate win or the first legal move with
// depth zero and no scores. Stop early if every root move is solved to the end.
// MoveOnly uses bounds and move ordering to prove the choice without requiring
// an exact score for every candidate.
// When preventImmediateWin is set, and no root move wins at once, restrict the
// search to moves after which the opponent cannot win in one move whenever
// such a move exists.
ValueSearchResult searchValueMoves(const GameState& game, const std::vector<Move>& moves,
                                   const ValueNetwork& network,
                                   std::chrono::milliseconds timeLimit,
                                   std::uint32_t maxDepth = VALUE_SEARCH_MAX_DEPTH,
                                   ValueSearchMode mode = ValueSearchMode::FullScores,
                                   bool preventImmediateWin = false);

// Run the same timed search with the hand-written static evaluation at
// nonterminal leaves. Scores use that evaluation's scale (roughly -60 to 60)
// instead of [-100, 100], so compare them only within one run. Compare this
// strategy against searchValueMoves to hold the engine constant and vary only
// the leaf evaluation.
ValueSearchResult searchHandMoves(const GameState& game, const std::vector<Move>& moves,
                                  std::chrono::milliseconds timeLimit,
                                  std::uint32_t maxDepth = VALUE_SEARCH_MAX_DEPTH,
                                  ValueSearchMode mode = ValueSearchMode::FullScores);
