#pragma once

#include <cstdint>
#include <functional>
#include <random>
#include <vector>

#include "game.h"

// Choose the computer's move at random.
// Return a uniformly chosen move from the nonempty legal list, advancing
// randomEngine for the choice.
Move chooseRandomMove(const std::vector<Move>& moves,
                      std::mt19937& randomEngine);

// Evaluate the board from RED's or BLUE's perspective.
// Return that side's material and goal progress score minus its opponent's.
// Use hasWon to test for a terminal result.
int evaluatePosition(const GameState& game, int side);

// Choose a greedy move for game.currentSide.
// Given a nonempty legal move list, return the first immediate win if present.
// Otherwise, return the first move with the highest score after it is played.
Move chooseGreedyMove(const GameState& game, const std::vector<Move>& moves);

// Record a root move's expected score and whether it wins immediately.
struct ScoredMove {
    Move move;
    double score;
    bool winsImmediately;
};

// Estimate a nonterminal, pre-roll position from the next player's perspective.
// Return an expected outcome between -1 (loss) and +1 (win).
using LeafEvaluator = std::function<double(const GameState&)>;

// Score the legal moves for the current roll with fixed-depth Expectiminimax.
// Return scores in input order from game.currentSide's perspective. The game
// must be in progress and depth must be positive, counting the current move.
// Use the static evaluation if no leaf evaluator is supplied.
std::vector<ScoredMove> scoreSearchMoves(const GameState& game,
                                        const std::vector<Move>& moves,
                                        std::uint32_t depth,
                                        const LeafEvaluator& evaluateLeaf = {});

// Select a move from a nonempty list of scored root moves.
// Return the first immediate win if present, or the first highest-scoring move.
Move chooseSearchMove(const std::vector<ScoredMove>& scoredMoves);
