#include "ai.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <limits>

namespace {

// A terminal result outweighs every possible static board score.
constexpr double WIN_SCORE = 100.0;
constexpr double SCORE_TOLERANCE = 1e-9;

double scoreBeforeRoll(const GameState& game, std::uint32_t depth, int rootSide,
                       const LeafEvaluator& evaluateLeaf);

// Score a position just after a move, with currentSide still set to the mover.
// Return the terminal, static, or expected continuation score for rootSide.
// Set game.currentSide to the next player before evaluating a pre-roll node.
double scoreAfterMove(GameState& game, std::uint32_t depth, int rootSide,
                      bool won, const LeafEvaluator& evaluateLeaf) {
    if (won) {
        return game.currentSide == rootSide ? WIN_SCORE : -WIN_SCORE;
    }
    if (depth == 0 && !evaluateLeaf) {
        return evaluatePosition(game, rootSide);
    }

    game.currentSide = -game.currentSide;
    if (depth == 0) {
        const double value = evaluateLeaf(game);
        return WIN_SCORE * (game.currentSide == rootSide ? value : -value);
    }
    return scoreBeforeRoll(game, depth, rootSide, evaluateLeaf);
}

// Score an in-progress turn before rolling, with at least one move left.
// Return the average value of optimal play over the six possible rolls.
double scoreBeforeRoll(const GameState& game, std::uint32_t depth, int rootSide,
                       const LeafEvaluator& evaluateLeaf) {
    const bool maximize = game.currentSide == rootSide;
    double total = 0.0;
    for (int die = 1; die <= PIECES_PER_SIDE; ++die) {
        // The moving side chooses its best move after seeing this roll.
        double best = maximize ? -WIN_SCORE : WIN_SCORE;
        for (const Move& move : getLegalMoves(game, die)) {
            GameState next = game;
            applyMove(next, move);
            const double score =
                scoreAfterMove(next, depth - 1, rootSide, hasWon(next), evaluateLeaf);
            best = maximize ? std::max(best, score) : std::min(best, score);
        }
        total += best;
    }
    return total / PIECES_PER_SIDE;
}

} // namespace

// Choose the computer's move at random.
// Draw a uniform index from the nonempty list with randomEngine and return
// the move at that index.
Move chooseRandomMove(const std::vector<Move>& moves,
                      std::mt19937& randomEngine) {
    std::uniform_int_distribution<std::size_t> moveIndex(0, moves.size() - 1);
    return moves[moveIndex(randomEngine)];
}

// Score surviving pieces by material and distance to their goal corners.
// Return the total for side minus the total for its opponent.
int evaluatePosition(const GameState& game, int side) {
    constexpr int pieceValue = 6;
    constexpr int lastSquare = BOARD_SIZE - 1;
    int score = 0;
    for (const auto& [piece, position] : game.piecePositions) {
        const int pieceSide = piece > 0 ? RED : BLUE;
        const int goal = pieceSide == RED ? lastSquare : 0;
        // A diagonal step closes both gaps, so the larger gap sets the distance.
        const int distance = std::max(std::abs(goal - position.row),
                                      std::abs(goal - position.col));
        const int value = pieceValue + lastSquare - distance;
        score += pieceSide == side ? value : -value;
    }
    return score;
}

// Choose a move by evaluating the board after each legal candidate.
// Require a nonempty list and return the first winning or highest-scoring move.
Move chooseGreedyMove(const GameState& game, const std::vector<Move>& moves) {
    Move bestMove = moves.front();
    int bestScore = std::numeric_limits<int>::min();
    for (const Move& move : moves) {
        // Test each candidate on its own board copy.
        GameState next = game;
        applyMove(next, move);

        // Give a win priority over the heuristic score.
        if (hasWon(next)) {
            return move;
        }

        const int score = evaluatePosition(next, game.currentSide);
        if (score > bestScore) {
            bestScore = score;
            bestMove = move;
        }
    }
    return bestMove;
}

// Score each move from the known root roll in legal-list order.
// Return the expected scores and immediate-win flags for the moving side.
std::vector<ScoredMove> scoreSearchMoves(const GameState& game,
                                        const std::vector<Move>& moves,
                                        std::uint32_t depth,
                                        const LeafEvaluator& evaluateLeaf) {
    std::vector<ScoredMove> scores;
    scores.reserve(moves.size());
    for (const Move& move : moves) {
        GameState next = game;
        applyMove(next, move);
        const bool won = hasWon(next);
        const double score =
            scoreAfterMove(next, depth - 1, game.currentSide, won, evaluateLeaf);
        scores.push_back({move, score, won});
    }
    return scores;
}

// Choose the first immediate win or the first best-scoring move.
// Require a nonempty list and treat rounding-level score differences as ties.
Move chooseSearchMove(const std::vector<ScoredMove>& scoredMoves) {
    const ScoredMove* best = &scoredMoves.front();
    for (const ScoredMove& candidate : scoredMoves) {
        if (candidate.winsImmediately) {
            return candidate.move;
        }
        if (candidate.score > best->score + SCORE_TOLERANCE) {
            best = &candidate;
        }
    }
    return best->move;
}
