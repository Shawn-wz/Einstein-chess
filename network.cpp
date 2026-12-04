#include "network.h"

#include <algorithm>
#include <cmath>
#include <istream>

// Encode the moving side as positive pieces progressing towards the far corner.
// Return zero triples for captured pieces.
PieceCoordinates encodePieceCoordinates(const GameState& game) {
    constexpr int last = BOARD_SIZE - 1;
    PieceCoordinates features{};
    for (int row = 0; row < BOARD_SIZE; ++row) {
        for (int col = 0; col < BOARD_SIZE; ++col) {
            const int piece = game.currentSide == RED ? game.board[row][col]
                                                     : -game.board[last - row][last - col];
            if (piece == 0) {
                continue;
            }
            const int slot = std::abs(piece) - 1 + (piece < 0 ? PIECES_PER_SIDE : 0);
            features[3 * slot] = 1.0f;
            features[3 * slot + 1] = static_cast<float>(row) / last;
            features[3 * slot + 2] = static_cast<float>(col) / last;
        }
    }
    return features;
}

// Read one layer in row-major weight order followed by its bias vector.
// Return true after reading finite values into both buffers.
bool readNetworkLayer(std::istream& input, std::size_t inputs,
                      std::size_t outputs, NetworkLayer& layer) {
    layer.inputs = inputs;
    for (std::size_t unit = 0; unit < outputs; ++unit) {
        for (std::size_t feature = 0; feature < inputs; ++feature) {
            float weight;
            if (!(input >> weight) || !std::isfinite(weight)) {
                return false;
            }
            layer.weights.push_back(weight);
        }
    }
    for (std::size_t unit = 0; unit < outputs; ++unit) {
        float bias;
        if (!(input >> bias) || !std::isfinite(bias)) {
            return false;
        }
        layer.biases.push_back(bias);
    }
    return true;
}

// Write one weighted sum plus bias per output unit to the caller's buffer.
// Clamp negative sums to zero when relu is true.
void forwardLinear(const NetworkLayer& layer, const float* input, float* output,
                   bool relu) {
    for (std::size_t unit = 0; unit < layer.biases.size(); ++unit) {
        const float* weights = layer.weights.data() + unit * layer.inputs;
        float score = 0.0f;
        for (std::size_t feature = 0; feature < layer.inputs; ++feature) {
            score += weights[feature] * input[feature];
        }
        score += layer.biases[unit];
        output[unit] = relu ? std::max(0.0f, score) : score;
    }
}
