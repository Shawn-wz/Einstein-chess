#pragma once

#include <mutex>

#include "endgame.h"
#include "local_game.h"
#include "value-search.h"

constexpr int ANALYSIS_DEPTH = 3;
constexpr int EXACT_PIECE_LIMIT = 3;

enum class AnalysisSource { Heuristic, Network, Exact };

struct Candidate {
    // Scores are win percentages for Network and Exact, raw heuristic score otherwise.
    ScoredMove result;
    int losingRolls; // Number of opponent dice faces permitting an immediate win.
};
struct MoveAnalysis {
    std::vector<Candidate> ranked;
    double milliseconds = 0;
    AnalysisSource source = AnalysisSource::Heuristic;
    int depth = ANALYSIS_DEPTH;
    double position = 0; // Pre-roll value for the side to move on the same scale as scores.
};
struct TurnAnalysis {
    double expected = 0; // Best play averaged over the six possible rolls.
    double best = 0;
    double actual = 0;
    Move suggestion;
    AnalysisSource source = AnalysisSource::Heuristic;
    double luck() const { return best - expected; }
    double loss() const { return best - actual; }
};

bool usesNetwork(const ComputerSettings& settings);
Move computerReply(LocalGame& game, const ValueNetwork* network);

// Fixed-depth analysis with the value network and exact tables inside three pieces.
// The engine is thread-safe; a supplied network must outlive it.
class AnalysisEngine {
public:
    void setNetwork(const ValueNetwork* network);
    MoveAnalysis analyzeMoves(const GameState& state, int die);
    TurnAnalysis analyzeTurn(const TurnRecord& turn);

private:
    MoveAnalysis analyzeMovesLocked(const GameState& state, int die);
    double heuristicPositionLocked(const GameState& state);

    const ValueNetwork* network_ = nullptr;
    std::mutex mutex_;
    endgame::Table table_;
    bool tableBuilt_ = false;
};
