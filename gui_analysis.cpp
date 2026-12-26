#include "gui_analysis.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>

namespace {
constexpr int DEPTH = ANALYSIS_DEPTH;
constexpr double WIN_SCORE = 100.0;

int immediateThreats(GameState next, const ScoredMove& option) {
    if (option.winsImmediately) return 0;
    applyMove(next, option.move);
    next.currentSide *= -1;
    int count = 0;
    for (int die = 1; die <= 6; ++die) {
        for (const Move& reply : getLegalMoves(next, die)) {
            GameState after = next;
            applyMove(after, reply);
            if (hasWon(after)) {
                ++count;
                break;
            }
        }
    }
    return count;
}

// The network predicts 2p - 1 for the side to move, scaled by 100 in search.
double winPercent(double score) {
    return (score + WIN_SCORE) / 2.0;
}

double exactPercent(endgame::Units value) {
    return 100.0 * static_cast<double>(value) / static_cast<double>(endgame::SCALE);
}

double bestHeuristicValue(const std::vector<ScoredMove>& scored) {
    if (scored.empty()) return 0;
    double best = -std::numeric_limits<double>::infinity();
    bool winning = false;
    for (const auto& option : scored) {
        if (option.winsImmediately) {
            winning = true;
            best = std::max(best, option.score);
        } else if (!winning) {
            best = std::max(best, option.score);
        }
    }
    return best;
}
} // namespace

bool usesNetwork(const ComputerSettings& settings) {
    return settings.level == Level::Master || (settings.level == Level::Custom && settings.neural);
}

// Called with a pending computer roll. Only random play consumes another random draw.
Move computerReply(LocalGame& game, const ValueNetwork* network) {
    using namespace std::chrono;
    const auto& state = game.state;
    const auto& config = game.computer;
    const auto moves = getLegalMoves(state, game.die);
    switch (config.level) {
    case Level::Random:
        return chooseRandomMove(moves, game.randomEngine);
    case Level::Greedy:
        return chooseGreedyMove(state, moves);
    case Level::Normal:
        return chooseLocalMove(state, moves);
    default:
        break;
    }
    const bool custom = config.level == Level::Custom;
    const milliseconds budget(custom ? config.milliseconds : 50);
    if (usesNetwork(config) && network) {
        return searchValueMoves(state, moves, *network, budget,
                                custom ? config.depth : VALUE_SEARCH_MAX_DEPTH, ValueSearchMode::MoveOnly)
            .move;
    }
    return searchHandMoves(state, moves, budget, custom ? config.depth : 5, ValueSearchMode::MoveOnly).move;
}

void AnalysisEngine::setNetwork(const ValueNetwork* network) {
    std::lock_guard<std::mutex> lock(mutex_);
    network_ = network;
}

double AnalysisEngine::heuristicPositionLocked(const GameState& state) {
    double total = 0;
    for (int die = 1; die <= 6; ++die) {
        const auto scored = scoreSearchMoves(state, getLegalMoves(state, die), DEPTH);
        total += bestHeuristicValue(scored);
    }
    return total / 6.0;
}

MoveAnalysis AnalysisEngine::analyzeMovesLocked(const GameState& state, int die) {
    using namespace std::chrono;
    const auto start = steady_clock::now();
    MoveAnalysis result{};
    const auto moves = getLegalMoves(state, die);
    if (moves.empty()) {
        result.milliseconds = duration<double, std::milli>(steady_clock::now() - start).count();
        return result;
    }

    if (network_ && int(state.piecePositions.size()) <= EXACT_PIECE_LIMIT) {
        if (!tableBuilt_) {
            table_.build();
            tableBuilt_ = true;
        }
        result.source = AnalysisSource::Exact;
        result.depth = 0;
        result.position = exactPercent(table_.value(state));
        for (const auto& move : moves) {
            GameState next = state;
            applyMove(next, move);
            const bool won = hasWon(next);
            double score = WIN_SCORE;
            if (!won) {
                next.currentSide *= -1;
                score = WIN_SCORE - exactPercent(table_.value(next));
            }
            const ScoredMove option{move, score, won};
            result.ranked.push_back({option, immediateThreats(state, option)});
        }
    } else if (network_) {
        result.source = AnalysisSource::Network;
        result.depth = DEPTH;
        const ValueNetwork* network = network_;
        const auto scored = scoreSearchMoves(
            state, moves, DEPTH, [network](const GameState& game) { return predictValue(*network, game); });
        result.position = winPercent(scoreValueBeforeRoll(state, *network, DEPTH));
        for (auto option : scored) {
            option.score = winPercent(option.score);
            result.ranked.push_back({option, immediateThreats(state, option)});
        }
    } else {
        result.source = AnalysisSource::Heuristic;
        result.depth = DEPTH;
        const auto scored = scoreSearchMoves(state, moves, DEPTH);
        result.position = heuristicPositionLocked(state);
        for (const auto& option : scored) result.ranked.push_back({option, immediateThreats(state, option)});
    }

    std::stable_sort(result.ranked.begin(), result.ranked.end(), [](const Candidate& a, const Candidate& b) {
        if (a.result.winsImmediately != b.result.winsImmediately) return a.result.winsImmediately;
        return a.result.score > b.result.score;
    });
    result.milliseconds = duration<double, std::milli>(steady_clock::now() - start).count();
    return result;
}

MoveAnalysis AnalysisEngine::analyzeMoves(const GameState& state, int die) {
    std::lock_guard<std::mutex> lock(mutex_);
    return analyzeMovesLocked(state, die);
}

// All three terms use the same horizon, evaluation and mover's perspective.
// Comparing to a fresh search after switching turns would shift the horizon.
TurnAnalysis AnalysisEngine::analyzeTurn(const TurnRecord& turn) {
    std::lock_guard<std::mutex> lock(mutex_);
    TurnAnalysis result{};
    const auto analysis = analyzeMovesLocked(turn.before, turn.die);
    if (analysis.ranked.empty()) return result;
    result.source = analysis.source;
    result.expected = analysis.position;
    result.suggestion = analysis.ranked.front().result.move;
    result.best = analysis.ranked.front().result.score;
    const int action = getMoveActionId(turn.before, turn.move);
    for (const auto& candidate : analysis.ranked) {
        if (getMoveActionId(turn.before, candidate.result.move) == action) {
            result.actual = candidate.result.score;
            break;
        }
    }
    if (std::abs(result.best - result.expected) < 1e-9) result.expected = result.best;
    if (std::abs(result.best - result.actual) < 1e-9) result.actual = result.best;
    return result;
}
