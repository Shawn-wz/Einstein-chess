#pragma once

#include <iosfwd>
#include <optional>

#include "network.h"

// Store the two hidden layers and the scalar output of the value MLP.
struct ValueNetwork {
    NetworkLayer first;
    NetworkLayer second;
    NetworkLayer output;
};

// Read a value network exported by training/train-value.py.
// Return std::nullopt for an invalid or incomplete file.
std::optional<ValueNetwork> readValueNetwork(std::istream& input);

// Evaluate a nonterminal board before the current player rolls.
// Return twice the current player's predicted win probability minus one.
double predictValue(const ValueNetwork& network, const GameState& game);

// Evaluate already encoded piece coordinates with the same value model.
// Return the expected outcome in [-1, 1] for the side represented first.
double predictValue(const ValueNetwork& network, const PieceCoordinates& features);
