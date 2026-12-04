#include "policy.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <istream>
#include <string>

namespace {

// Read the weights then the biases of one layer.
// Update layer and return true only if every expected value is finite.
template <std::size_t Inputs, std::size_t Outputs>
bool readLayer(std::istream& input, PolicyLayer<Inputs, Outputs>& layer) {
    for (auto& row : layer.weights) {
        for (float& weight : row) {
            if (!(input >> weight) || !std::isfinite(weight)) {
                return false;
            }
        }
    }
    for (float& bias : layer.biases) {
        if (!(input >> bias) || !std::isfinite(bias)) {
            return false;
        }
    }
    return true;
}

// Apply one linear layer, optionally followed by ReLU.
// Return one weighted sum plus bias per output unit.
template <std::size_t Inputs, std::size_t Outputs>
std::array<float, Outputs> forwardLayer(const PolicyLayer<Inputs, Outputs>& layer,
                                        const std::array<float, Inputs>& input,
                                        bool relu) {
    std::array<float, Outputs> output{};
    for (std::size_t unit = 0; unit < Outputs; ++unit) {
        float score = 0.0f;
        for (std::size_t feature = 0; feature < Inputs; ++feature) {
            score += layer.weights[unit][feature] * input[feature];
        }
        score += layer.biases[unit];
        output[unit] = relu ? std::max(0.0f, score) : score;
    }
    return output;
}

} // namespace

// Read a v1 text policy and validate its shape and parameters.
// Return std::nullopt if the stream does not contain exactly one network.
std::optional<PolicyNetwork> readPolicyNetwork(std::istream& input) {
    std::string version;
    std::size_t inputs, first, second, outputs;
    if (!(input >> version >> inputs >> first >> second >> outputs) ||
        version != "einstein-policy-v1" || inputs != POLICY_INPUTS ||
        first != POLICY_HIDDEN || second != POLICY_HIDDEN ||
        outputs != POLICY_ACTIONS) {
        return std::nullopt;
    }

    PolicyNetwork policy;
    if (!readLayer(input, policy.first) || !readLayer(input, policy.second) ||
        !readLayer(input, policy.output)) {
        return std::nullopt;
    }
    input >> std::ws;
    if (!input.eof() || input.bad()) {
        return std::nullopt;
    }
    return policy;
}

// Encode a position and a known roll from the current player's perspective.
// Return normalized coordinates with missing piece features set to zero.
PolicyInput encodePolicyInput(const GameState& game, int die) {
    constexpr int last = BOARD_SIZE - 1;
    PolicyInput features{};
    for (int row = 0; row < BOARD_SIZE; ++row) {
        for (int col = 0; col < BOARD_SIZE; ++col) {
            const int piece = game.currentSide * game.board[row][col];
            if (piece == 0) {
                continue;
            }
            const int slot = std::abs(piece) - 1 + (piece < 0 ? PIECES_PER_SIDE : 0);
            // Rotate both sets of pieces when blue is moving.
            const int orientedRow = game.currentSide == BLUE ? last - row : row;
            const int orientedCol = game.currentSide == BLUE ? last - col : col;
            features[3 * slot] = 1.0f;
            features[3 * slot + 1] = static_cast<float>(orientedRow) / last;
            features[3 * slot + 2] = static_cast<float>(orientedCol) / last;
        }
    }
    features[6 * PIECES_PER_SIDE + die - 1] = 1.0f;
    return features;
}

// Evaluate the three layers and return raw action logits.
PolicyScores predictPolicy(const PolicyNetwork& policy, const PolicyInput& input) {
    const auto first = forwardLayer(policy.first, input, true);
    const auto second = forwardLayer(policy.second, first, true);
    return forwardLayer(policy.output, second, false);
}

// Choose a move from the nonempty legal list for die.
// Use the greatest logit, and prefer a smaller action ID on an exact tie.
Move choosePolicyMove(const PolicyNetwork& policy, const GameState& game,
                      int die, const std::vector<Move>& moves) {
    const auto scores = predictPolicy(policy, encodePolicyInput(game, die));
    const Move* bestMove = &moves.front();
    int bestAction = getMoveActionId(game, *bestMove);
    for (const Move& move : moves) {
        const int action = getMoveActionId(game, move);
        if (scores[action] > scores[bestAction] ||
            (scores[action] == scores[bestAction] && action < bestAction)) {
            bestAction = action;
            bestMove = &move;
        }
    }
    return *bestMove;
}
