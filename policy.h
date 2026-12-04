#pragma once

#include <array>
#include <cstddef>
#include <iosfwd>
#include <optional>
#include <vector>

#include "game.h"

constexpr std::size_t POLICY_INPUTS = 7 * PIECES_PER_SIDE;
constexpr std::size_t POLICY_ACTIONS = 3 * PIECES_PER_SIDE;

using PolicyInput = std::array<float, POLICY_INPUTS>;
using PolicyScores = std::array<float, POLICY_ACTIONS>;

// Store a layer in output-first order, as in the PyTorch checkpoint.
struct PolicyLayer {
    std::size_t inputs = 0;
    std::vector<float> weights;
    std::vector<float> biases;
};

// Store the two convolution layers used before the CNN's linear head.
struct PolicyConvolutions {
    PolicyLayer first;
    PolicyLayer second;
};

// Store an MLP or a CNN. Only the MLP uses the second linear layer.
struct PolicyNetwork {
    PolicyLayer first;
    PolicyLayer second;
    PolicyLayer output;
    std::optional<PolicyConvolutions> convolutions;
};

// Read an MLP or CNN text policy exported by training/export-policy.py.
// Return the loaded network, or std::nullopt for invalid or incomplete input.
std::optional<PolicyNetwork> readPolicyNetwork(std::istream& input);

// Encode a position and a known roll for the MLP in the moving side's view.
// Return piece features followed by dice one-hot. The roll must be 1 through 6.
PolicyInput encodePolicyInput(const GameState& game, int die);

// Evaluate an MLP on its encoded coordinate input.
// Return raw logits ordered by action ID.
PolicyScores predictPolicy(const PolicyNetwork& policy, const PolicyInput& input);

// Encode the position for the loaded network and return its raw action logits.
// The roll must be 1 through 6.
PolicyScores predictPolicy(const PolicyNetwork& policy, const GameState& game, int die);

// Choose the highest-scoring move from the nonempty legal list for die.
// Return the move with the smallest action ID if scores are tied.
Move choosePolicyMove(const PolicyNetwork& policy, const GameState& game,
                      int die, const std::vector<Move>& moves);
