#pragma once

#include "local_game.h"
#include "value-search.h"

struct Candidate {
    ScoredMove result;
    int losingRolls; // Number of opponent dice faces permitting an immediate win.
};
struct MoveAnalysis {
    std::vector<Candidate> ranked;
    double milliseconds;
};
struct TurnAnalysis {
    double expected; // Best play averaged over the six possible rolls.
    double best;
    double actual;
    Move suggestion;
    double luck() const { return best - expected; }
    double loss() const { return best - actual; }
};

bool usesNetwork(const ComputerSettings& settings);
Move computerReply(LocalGame& game, const ValueNetwork* network);
MoveAnalysis analyzeMoves(const GameState& state, int die);
TurnAnalysis analyzeTurn(const TurnRecord& turn);
