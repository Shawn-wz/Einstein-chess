#include "hybrid.h"

#include <algorithm>
#include <chrono>
#include <stdexcept>

// Keep proofs separate from the heuristic scores of the fallback search.
HybridChoice chooseHybrid(const GameState& game, int die, endgame::Table& table,
                          const ValueNetwork& network, int totalMs, int proofMs, bool prune) {
    using namespace std::chrono;
    auto deadline = steady_clock::now() + milliseconds(totalMs);
    auto moves = getLegalMoves(game, die);
    if (moves.empty() || totalMs <= 0 || proofMs < 0 || proofMs > totalMs)
        throw std::invalid_argument("Invalid roll or time budget");
    int eliminated = 0;
    bool attempt = proofMs && game.piecePositions.size() <= 6;
    if (attempt) {
        auto result = endgame::search(game, die, table, 20, 5000000, proofMs, false, prune);
        if (result.proven >= 0) return {moves[result.proven], true, 0};
        endgame::Units best = 0;
        for (auto v : result.moves) best = std::max(best, v.low);
        std::vector<Move> remaining;
        for (std::size_t i = 0; i < moves.size(); ++i) {
            if (result.moves[i].high >= best) remaining.push_back(moves[i]);
            else ++eliminated;
        }
        moves.swap(remaining);
    }
    auto budget = attempt ? duration_cast<milliseconds>(deadline - steady_clock::now())
                          : milliseconds(totalMs);
    if (budget.count() <= 0) return {moves.front(), false, eliminated};
    auto result = searchValueMoves(game, moves, network, budget, VALUE_SEARCH_MAX_DEPTH,
                                   ValueSearchMode::MoveOnly);
    return {result.move, false, eliminated, result.depth};
}
