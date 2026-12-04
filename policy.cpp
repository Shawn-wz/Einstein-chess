#include "policy.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <istream>
#include <string>

namespace {

// Read the weights then the biases of one layer.
// Update layer and return true only if every expected value is finite.
bool readLayer(std::istream& input, std::size_t inputs, std::size_t outputs,
               PolicyLayer& layer) {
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

// Apply one linear layer, optionally followed by ReLU.
// Write one weighted sum plus bias per output unit to the caller's buffer.
void forwardLayer(const PolicyLayer& layer, const float* input, float* output,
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

} // namespace

// Read a v1 text policy and validate its shape and parameters.
// Return std::nullopt if the stream does not contain exactly one network.
std::optional<PolicyNetwork> readPolicyNetwork(std::istream& input) {
    std::string version;
    std::size_t inputs, first, second, outputs;
    if (!(input >> version >> inputs >> first >> second >> outputs) ||
        version != "einstein-policy-v1" || inputs != POLICY_INPUTS ||
        first == 0 || second == 0 || outputs != POLICY_ACTIONS) {
        return std::nullopt;
    }

    PolicyNetwork policy;
    if (!readLayer(input, inputs, first, policy.first) ||
        !readLayer(input, first, second, policy.second) ||
        !readLayer(input, second, outputs, policy.output)) {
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
    std::vector<float> first(policy.first.biases.size());
    std::vector<float> second(policy.second.biases.size());
    PolicyScores scores{};
    forwardLayer(policy.first, input.data(), first.data(), true);
    forwardLayer(policy.second, first.data(), second.data(), true);
    forwardLayer(policy.output, second.data(), scores.data(), false);
    return scores;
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
