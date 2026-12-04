#include "policy.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <istream>
#include <string>

namespace {

constexpr int PIECE_CHANNELS = 2 * PIECES_PER_SIDE;
constexpr int BOARD_AREA = BOARD_SIZE * BOARD_SIZE;
constexpr int KERNEL_SIZE = 3;
constexpr int CNN_FIRST_CHANNELS = 8;
constexpr int CNN_SECOND_CHANNELS = 4;
constexpr int CNN_HIDDEN = 16;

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

// Read a piece from the moving side's view, with its own pieces positive.
int orientedPiece(const GameState& game, int row, int col) {
    constexpr int last = BOARD_SIZE - 1;
    if (game.currentSide == BLUE) {
        return -game.board[last - row][last - col];
    }
    return game.currentSide * game.board[row][col];
}

// Return the own-then-opponent feature slot of a nonempty relative piece.
int pieceSlot(int piece) {
    return std::abs(piece) - 1 + (piece < 0 ? PIECES_PER_SIDE : 0);
}

// Apply a 3x3 convolution with one-cell zero padding and ReLU.
// Read and write channel-first planes. Store one output plane per bias.
void forwardConvolution(const PolicyLayer& layer, const float* input,
                        int inputChannels, float* output) {
    constexpr int paddedSize = BOARD_SIZE + 2;
    constexpr int paddedArea = paddedSize * paddedSize;
    std::array<float, PIECE_CHANNELS * paddedArea> padded{};
    for (int channel = 0; channel < inputChannels; ++channel) {
        for (int row = 0; row < BOARD_SIZE; ++row) {
            const float* source = input + channel * BOARD_AREA + row * BOARD_SIZE;
            float* target = padded.data() + channel * paddedArea + (row + 1) * paddedSize + 1;
            std::copy_n(source, BOARD_SIZE, target);
        }
    }

    for (std::size_t unit = 0; unit < layer.biases.size(); ++unit) {
        for (int row = 0; row < BOARD_SIZE; ++row) {
            for (int col = 0; col < BOARD_SIZE; ++col) {
                const float* weights = layer.weights.data() + unit * layer.inputs;
                float score = 0.0f;
                for (int channel = 0; channel < inputChannels; ++channel) {
                    const float* window = padded.data() + channel * paddedArea + row * paddedSize + col;
                    for (int kr = 0; kr < KERNEL_SIZE; ++kr) {
                        for (int kc = 0; kc < KERNEL_SIZE; ++kc) {
                            score += (*weights++) * window[kr * paddedSize + kc];
                        }
                    }
                }
                output[unit * BOARD_AREA + row * BOARD_SIZE + col] =
                    std::max(0.0f, score + layer.biases[unit]);
            }
        }
    }
}

} // namespace

// Read a text policy and validate its shape and parameters.
// Return std::nullopt if the stream does not contain exactly one network.
std::optional<PolicyNetwork> readPolicyNetwork(std::istream& input) {
    std::string version;
    if (!(input >> version)) {
        return std::nullopt;
    }

    PolicyNetwork policy;
    if (version == "einstein-policy-v1") {
        std::size_t inputs, first, second, outputs;
        if (!(input >> inputs >> first >> second >> outputs) || inputs != POLICY_INPUTS ||
            first == 0 || second == 0 || outputs != POLICY_ACTIONS ||
            !readLayer(input, inputs, first, policy.first) ||
            !readLayer(input, first, second, policy.second) ||
            !readLayer(input, second, outputs, policy.output)) {
            return std::nullopt;
        }
    } else if (version == "einstein-policy-cnn-v1") {
        auto& convolutions = policy.convolutions.emplace();
        constexpr int kernelArea = KERNEL_SIZE * KERNEL_SIZE;
        if (!readLayer(input, PIECE_CHANNELS * kernelArea, CNN_FIRST_CHANNELS, convolutions.first) ||
            !readLayer(input, CNN_FIRST_CHANNELS * kernelArea, CNN_SECOND_CHANNELS, convolutions.second) ||
            !readLayer(input, CNN_SECOND_CHANNELS * BOARD_AREA + PIECES_PER_SIDE, CNN_HIDDEN, policy.first) ||
            !readLayer(input, CNN_HIDDEN, POLICY_ACTIONS, policy.output)) {
            return std::nullopt;
        }
    } else {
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
            const int piece = orientedPiece(game, row, col);
            if (piece == 0) {
                continue;
            }
            const int slot = pieceSlot(piece);
            features[3 * slot] = 1.0f;
            features[3 * slot + 1] = static_cast<float>(row) / last;
            features[3 * slot + 2] = static_cast<float>(col) / last;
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

// Run the MLP or CNN on the board and die roll, returning raw action logits.
PolicyScores predictPolicy(const PolicyNetwork& policy, const GameState& game, int die) {
    if (!policy.convolutions) {
        return predictPolicy(policy, encodePolicyInput(game, die));
    }

    std::array<float, PIECE_CHANNELS * BOARD_AREA> planes{};
    for (int row = 0; row < BOARD_SIZE; ++row) {
        for (int col = 0; col < BOARD_SIZE; ++col) {
            const int piece = orientedPiece(game, row, col);
            if (piece != 0) {
                planes[pieceSlot(piece) * BOARD_AREA + row * BOARD_SIZE + col] = 1.0f;
            }
        }
    }

    std::array<float, CNN_FIRST_CHANNELS * BOARD_AREA> first{};
    std::array<float, CNN_SECOND_CHANNELS * BOARD_AREA + PIECES_PER_SIDE> combined{};
    std::array<float, CNN_HIDDEN> hidden{};
    PolicyScores scores{};
    forwardConvolution(policy.convolutions->first, planes.data(), PIECE_CHANNELS, first.data());
    forwardConvolution(policy.convolutions->second, first.data(), CNN_FIRST_CHANNELS, combined.data());
    combined[CNN_SECOND_CHANNELS * BOARD_AREA + die - 1] = 1.0f;
    forwardLayer(policy.first, combined.data(), hidden.data(), true);
    forwardLayer(policy.output, hidden.data(), scores.data(), false);
    return scores;
}

// Choose a move from the nonempty legal list for die.
// Use the greatest logit, and prefer a smaller action ID on an exact tie.
Move choosePolicyMove(const PolicyNetwork& policy, const GameState& game,
                      int die, const std::vector<Move>& moves) {
    const auto scores = predictPolicy(policy, game, die);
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
