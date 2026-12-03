#include "ai.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <limits>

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
