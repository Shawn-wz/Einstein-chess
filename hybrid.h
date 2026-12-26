#pragma once

#include "endgame.h"
#include "value-search.h"

struct HybridChoice {
    Move move;
    bool proven;
    int eliminated;
    std::uint32_t valueDepth = 0;
};

// Choose a legal move for a nonterminal board. Pass a prebuilt table.
// Spend up to proofMs of totalMs proving a decision on small material,
// then run MoveOnly on survivors for the remaining whole milliseconds.
// Set proofMs to zero for a direct comparison with the original engine.
HybridChoice chooseHybrid(const GameState& game, int die, endgame::Table& table,
                          const ValueNetwork& network, int totalMs, int proofMs, bool prune = false);
