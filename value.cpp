#include "value.h"

#include <cmath>
#include <istream>
#include <string>

namespace {

constexpr std::size_t FIRST_UNITS = 32;
constexpr std::size_t SECOND_UNITS = 16;

} // namespace

// Read the exported network header and exactly three layers.
// Return std::nullopt if the format, dimensions, or weights are invalid.
std::optional<ValueNetwork> readValueNetwork(std::istream& input) {
    std::string version;
    std::size_t inputs, first, second, outputs;
    if (!(input >> version >> inputs >> first >> second >> outputs) ||
        version != "einstein-value-v1" || inputs != PIECE_COORDINATE_COUNT ||
        first != FIRST_UNITS || second != SECOND_UNITS || outputs != 1) {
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

// Run the value MLP and convert its win logit to an expected outcome in [-1, 1].
double predictValue(const ValueNetwork& network, const GameState& game) {
    const auto features = encodePieceCoordinates(game);
    std::array<float, FIRST_UNITS> first{};
    std::array<float, SECOND_UNITS> second{};
    float logit;
    forwardLinear(network.first, features.data(), first.data(), true);
    forwardLinear(network.second, first.data(), second.data(), true);
    forwardLinear(network.output, second.data(), &logit, false);
    return std::tanh(static_cast<double>(logit) / 2.0);
}
