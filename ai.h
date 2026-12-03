#pragma once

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
