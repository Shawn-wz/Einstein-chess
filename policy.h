#pragma once

#include <array>
#include <cstddef>
#include <iosfwd>
#include <optional>

#include "game.h"

constexpr std::size_t POLICY_INPUTS = 7 * PIECES_PER_SIDE;
constexpr std::size_t POLICY_HIDDEN = 32;
constexpr std::size_t POLICY_ACTIONS = 3 * PIECES_PER_SIDE;

using PolicyInput = std::array<float, POLICY_INPUTS>;
using PolicyScores = std::array<float, POLICY_ACTIONS>;

// Store a linear layer in output-first order, as in the PyTorch checkpoint.
template <std::size_t Inputs, std::size_t Outputs>
struct PolicyLayer {
    std::array<std::array<float, Inputs>, Outputs> weights;
    std::array<float, Outputs> biases;
};

// Store the parameters of the 42 -> 32 -> 32 -> 18 policy MLP.
struct PolicyNetwork {
    PolicyLayer<POLICY_INPUTS, POLICY_HIDDEN> first;
    PolicyLayer<POLICY_HIDDEN, POLICY_HIDDEN> second;
    PolicyLayer<POLICY_HIDDEN, POLICY_ACTIONS> output;
};

// Read a v1 text policy exported by training/export-policy.py.
// Return the loaded network, or std::nullopt for invalid or incomplete input.
std::optional<PolicyNetwork> readPolicyNetwork(std::istream& input);

// Encode a position and a known roll from the current player's perspective.
// Return piece features followed by dice one-hot. The roll must be 1 through 6.
PolicyInput encodePolicyInput(const GameState& game, int die);

// Evaluate the policy network.
// Return raw logits ordered by action ID.
PolicyScores predictPolicy(const PolicyNetwork& policy, const PolicyInput& input);

// Choose the highest-scoring move from the nonempty legal list for die.
// Return the move with the smallest action ID if scores are tied.
Move choosePolicyMove(const PolicyNetwork& policy, const GameState& game,
                      int die, const std::vector<Move>& moves);
