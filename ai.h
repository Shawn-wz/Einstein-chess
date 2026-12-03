#pragma once

#include <random>
#include <vector>

#include "game.h"

// Choose the computer's move at random.
// Return a uniformly chosen move from the nonempty legal list, advancing
// randomEngine for the choice.
Move chooseRandomMove(const std::vector<Move>& moves,
                      std::mt19937& randomEngine);
