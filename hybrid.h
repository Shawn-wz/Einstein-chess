#pragma once

#include "endgame.h"
#include "value-search.h"

struct HybridChoice {
    Move move;
    bool proven;
    int eliminated;
    std::uint32_t valueDepth = 0;
};

struct HybridPolicy {
    int proofMs = 0;
    int maxPieces = 6;
    int maxDistance = 1000000000;
    bool prune = false;
};

// Choose a legal move for a nonterminal board. Pass a prebuilt table.
// Spend up to policy.proofMs of totalMs proving a decision when the material
// and distance limits allow it, then run MoveOnly on survivors for the
// remaining whole milliseconds. A zero proof budget gives a direct comparison
// with the original engine.
HybridChoice chooseHybrid(const GameState& game, int die, endgame::Table& table,
                          const ValueNetwork& network, int totalMs,
                          const HybridPolicy& policy);

// Compatibility overload for the round-two policy (six pieces, no distance cap).
HybridChoice chooseHybrid(const GameState& game, int die, endgame::Table& table,
                          const ValueNetwork& network, int totalMs, int proofMs,
                          bool prune = false);

// Sum of every surviving piece's Manhattan distance to its goal corner.
int goalDistance(const GameState& game);
