#pragma once

#include <array>
#include <cstddef>
#include <iosfwd>
#include <vector>

#include "game.h"

constexpr std::size_t PIECE_COORDINATE_COUNT = 6 * PIECES_PER_SIDE;
using PieceCoordinates = std::array<float, PIECE_COORDINATE_COUNT>;

// Store the weights in output-first order, as in a PyTorch Linear layer.
struct NetworkLayer {
    std::size_t inputs = 0;
    std::vector<float> weights;
    std::vector<float> biases;
};

// Encode the board from the moving side's perspective.
// Return presence, normalized row, and normalized column for each piece,
// ordered by number for the moving side and then its opponent.
PieceCoordinates encodePieceCoordinates(const GameState& game);

// Read weights followed by biases into an empty layer.
// Return false if an expected value is missing or non-finite.
bool readNetworkLayer(std::istream& input, std::size_t inputs,
                      std::size_t outputs, NetworkLayer& layer);

// Write the layer's outputs, optionally applying ReLU to each weighted sum.
// The caller must provide buffers of the layer's input and output sizes.
void forwardLinear(const NetworkLayer& layer, const float* input, float* output,
                   bool relu);
