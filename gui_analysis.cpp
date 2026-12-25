#include "gui_analysis.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace {
constexpr int DEPTH = 3;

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

std::vector<ScoredMove> scoresFor(const GameState& state, int die) {
    return scoreSearchMoves(state, getLegalMoves(state, die), DEPTH);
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

MoveAnalysis analyzeMoves(const GameState& state, int die) {
    using namespace std::chrono;
    const auto start = steady_clock::now();
    MoveAnalysis result{};
    for (const auto& option : scoresFor(state, die)) {
        result.ranked.push_back({option, immediateThreats(state, option)});
    }
    std::stable_sort(result.ranked.begin(), result.ranked.end(), [](const Candidate& a, const Candidate& b) {
        if (a.result.winsImmediately != b.result.winsImmediately) return a.result.winsImmediately;
        return a.result.score > b.result.score;
    });
    result.milliseconds = duration<double, std::milli>(steady_clock::now() - start).count();
    return result;
}

// All three terms use the same horizon, evaluation and mover's perspective.
// Comparing to a fresh search after switching turns would shift the horizon.
TurnAnalysis analyzeTurn(const TurnRecord& turn) {
    TurnAnalysis result{};
    const auto& state = turn.before;
    for (int die = 1; die <= 6; ++die) {
        const auto scores = scoresFor(state, die);
        const Move best = chooseSearchMove(scores);
        for (const auto& option : scores) {
            const int action = getMoveActionId(state, option.move);
            if (action == getMoveActionId(state, best)) {
                result.expected += option.score;
                if (die == turn.die) {
                    result.best = option.score;
                    result.suggestion = best;
                }
            }
            if (die == turn.die && action == getMoveActionId(state, turn.move)) result.actual = option.score;
        }
    }
    result.expected /= 6;
    if (std::abs(result.best - result.expected) < 1e-9) result.expected = result.best;
    if (std::abs(result.best - result.actual) < 1e-9) result.actual = result.best;
    return result;
}
