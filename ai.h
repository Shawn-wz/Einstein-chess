#pragma once

#include <random>
#include <vector>

#include "game.h"

// Choose uniformly from a nonempty list of legal moves.
Move chooseRandomMove(const std::vector<Move>& moves,
                      std::mt19937& randomEngine);
