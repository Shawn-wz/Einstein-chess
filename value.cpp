#include "value.h"

#include <array>
#include <cmath>
#include <istream>
#include <string>

namespace {

// Hidden layers keep prediction buffers on the stack without heap allocation.
constexpr std::size_t MAX_HIDDEN_UNITS = 256;

} // namespace

// Read the exported network header and exactly three layers.
// Return std::nullopt if the format, dimensions, or weights are invalid.
std::optional<ValueNetwork> readValueNetwork(std::istream& input) {
    std::string version;
    std::size_t inputs, first, second, outputs;
    if (!(input >> version >> inputs >> first >> second >> outputs) ||
        version != "einstein-value-v1" || inputs != PIECE_COORDINATE_COUNT ||
        first == 0 || first > MAX_HIDDEN_UNITS ||
        second == 0 || second > MAX_HIDDEN_UNITS || outputs != 1) {
        return std::nullopt;
    }

    ValueNetwork network;
    if (!readNetworkLayer(input, inputs, first, network.first) ||
        !readNetworkLayer(input, first, second, network.second) ||
        !readNetworkLayer(input, second, outputs, network.output)) {
        return std::nullopt;
    }
    input >> std::ws;
    if (!input.eof() || input.bad()) {
        return std::nullopt;
    }
    return network;
}

// Encode the current player's position and evaluate it with the value MLP.
double predictValue(const ValueNetwork& network, const GameState& game) {
    return predictValue(network, encodePieceCoordinates(game));
}

// Run the value MLP and convert its win logit to an expected outcome in [-1, 1].
double predictValue(const ValueNetwork& network, const PieceCoordinates& features) {
    std::array<float, MAX_HIDDEN_UNITS> first;
    std::array<float, MAX_HIDDEN_UNITS> second;
    float logit;
    forwardLinear(network.first, features.data(), first.data(), true);
    forwardLinear(network.second, first.data(), second.data(), true);
    forwardLinear(network.output, second.data(), &logit, false);
    return std::tanh(static_cast<double>(logit) / 2.0);
}
