#include "hybrid.h"

#include <algorithm>
#include <chrono>
#include <stdexcept>

int goalDistance(const GameState& game) {
    int total = 0;
    for (const auto& [id, pos] : game.piecePositions) {
        if (id > 0) total += (BOARD_SIZE - 1 - pos.row) + (BOARD_SIZE - 1 - pos.col);
        else total += pos.row + pos.col;
    }
    return total;
}

// Keep proofs separate from the heuristic scores of the fallback search.
HybridChoice chooseHybrid(const GameState& game, int die, endgame::Table& table,
                          const ValueNetwork& network, int totalMs,
                          const HybridPolicy& policy) {
    using namespace std::chrono;
    auto deadline = steady_clock::now() + milliseconds(totalMs);
    auto moves = getLegalMoves(game, die);
    if (moves.empty() || totalMs <= 0 || policy.proofMs < 0 || policy.proofMs > totalMs)
        throw std::invalid_argument("Invalid roll or time budget");
    int eliminated = 0;
    int pieces = static_cast<int>(game.piecePositions.size());
    bool attempt = policy.proofMs && pieces <= policy.maxPieces &&
                   goalDistance(game) <= policy.maxDistance;
    if (attempt) {
        auto result = endgame::search(game, die, table, 20, 5000000, policy.proofMs,
                                      false, policy.prune);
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

HybridChoice chooseHybrid(const GameState& game, int die, endgame::Table& table,
                          const ValueNetwork& network, int totalMs, int proofMs,
                          bool prune) {
    return chooseHybrid(game, die, table, network, totalMs,
                        HybridPolicy{proofMs, 6, 1000000000, prune});
}
