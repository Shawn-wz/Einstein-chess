// Run from a scratch directory. The save round trip writes one new numbered save.
#include "gui_analysis.h"
#include "save.h"

#include <cassert>
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>

namespace {
GameState position(const char* text) {
    std::istringstream input(text);
    auto game = readPosition(input);
    assert(game);
    return game->state;
}

void checkTurn(const TurnRecord& turn, AnalysisEngine& engine) {
    auto info = engine.analyzeTurn(turn);
    double mean = 0;
    for (int die = 1; die <= 6; ++die) {
        const auto options = engine.analyzeMoves(turn.before, die);
        assert(!options.ranked.empty());
        assert(options.source == info.source);
        const auto& best = options.ranked.front().result;
        mean += best.score / 6;
        if (die == turn.die) {
            assert(std::abs(best.score - info.best) < 1e-8);
            bool found = false;
            for (const auto& option : options.ranked) {
                if (getMoveActionId(turn.before, option.result.move) ==
                    getMoveActionId(turn.before, turn.move)) {
                    assert(std::abs(option.result.score - info.actual) < 1e-8);
                    found = true;
                }
            }
            assert(found);
        }
    }
    assert(std::abs(mean - info.expected) < 1e-6);
    assert(std::abs(info.expected + info.luck() - info.loss() - info.actual) < 1e-8);
    assert(info.loss() >= 0);
}
} // namespace

int main(int argc, char** argv) {
    assert(argc == 2);
    std::ifstream file(argv[1]);
    auto model = readValueNetwork(file);
    assert(model);
    AnalysisEngine engine;
    engine.setNetwork(&*model);
    AnalysisEngine hand;

    auto sample = position("1 1 5 3 0 0 0 0  0 0 0 2 0  6 1 0 4 -2  0 -3 -1 -4 -6  0 0 0 0 0");
    auto handRanked = hand.analyzeMoves(sample, 5);
    assert(handRanked.source == AnalysisSource::Heuristic);
    assert(handRanked.depth == ANALYSIS_DEPTH);
    assert(handRanked.ranked.size() == 6);
    assert(std::abs(handRanked.ranked.front().result.score - 39.777778) < .00001);
    assert(std::abs(handRanked.ranked.back().result.score + 7) < .00001);

    auto ranked = engine.analyzeMoves(sample, 5);
    assert(ranked.source == AnalysisSource::Network);
    assert(ranked.depth == ANALYSIS_DEPTH);
    assert(ranked.ranked.size() == 6);
    assert(ranked.position >= 0 && ranked.position <= 100);
    for (const auto& candidate : ranked.ranked)
        assert(candidate.result.score >= 0 && candidate.result.score <= 100);
    assert(ranked.ranked.front().result.score >= ranked.ranked.back().result.score);

    checkTurn({sample, {{2, 3}, {3, 3}}, 5, {}}, engine);
    checkTurn({sample, {{2, 3}, {3, 3}}, 5, {}}, hand);

    auto end = position("1 1 1 0 0 0 0 0  0 -1 0 0 0  0 0 0 0 0  0 0 0 1 0  0 0 0 0 0");
    auto critical = engine.analyzeMoves(end, 1);
    assert(critical.source == AnalysisSource::Exact);
    assert(critical.depth == 0);
    assert(critical.ranked.front().result.winsImmediately);
    assert(critical.ranked.front().result.score == 100);
    assert(critical.ranked.back().losingRolls == 6);
    assert(std::abs(critical.ranked.back().result.score) < 1e-9);
    assert(std::abs(critical.position - 100) < 1e-9);
    assert(engine.analyzeTurn({end, critical.ranked.front().result.move, 1, {}}).luck() == 0);
    assert(std::abs(engine.analyzeTurn({end, critical.ranked.back().result.move, 1, {}}).loss() - 100) <
           1e-9);
    checkTurn({end, critical.ranked.back().result.move, 1, {}}, engine);
    auto three = position("1 1 1  0 0 0 0 0  0 -1 0 0 0  0 0 0 0 0  0 0 0 1 0  2 0 0 0 0");
    auto threeAnalysis = engine.analyzeMoves(three, 1);
    assert(threeAnalysis.source == AnalysisSource::Exact);
    assert(threeAnalysis.ranked.front().result.winsImmediately);
    assert(threeAnalysis.ranked.front().result.score == 100);
    checkTurn({three, threeAnalysis.ranked.front().result.move, 1, {}}, engine);

    auto handCritical = hand.analyzeMoves(end, 1);
    assert(handCritical.source == AnalysisSource::Heuristic);
    assert(handCritical.ranked.front().result.winsImmediately);
    assert(handCritical.ranked.back().losingRolls == 6);
    assert(hand.analyzeTurn({end, handCritical.ranked.front().result.move, 1, {}}).luck() == 0);
    assert(std::abs(hand.analyzeTurn({end, handCritical.ranked.back().result.move, 1, {}}).loss() - 200) <
           1e-8);

    for (int level = 0; level <= int(Level::Custom); ++level) {
        LocalGame game = createLocalGame(BLUE, {1, 2, 3, 4, 5, 6}, std::mt19937{71});
        game.computer = {Level(level), level == int(Level::Custom), 4, 20};
        rollLocalDie(game);
        assert(playComputerMove(game, computerReply(game, &*model)));
        int die = rollLocalDie(game);
        const auto before = game.randomEngine;
        Move move = chooseLocalMove(game.state, getLegalMoves(game.state, die));
        assert(playPlayerMove(game, move));
        checkTurn(game.history.back(), engine);
        rollLocalDie(game);
        assert(playComputerMove(game, computerReply(game, &*model)));
        auto path = saveGame(game);
        assert(path);
        auto loaded = loadGame(std::stoi(path->stem().string().substr(4)));
        assert(loaded && loaded->computer.level == game.computer.level);
        assert(loaded->history.size() == 3 && loaded->randomEngine == game.randomEngine);
        if (level == int(Level::Custom))
            assert(loaded->computer.neural && loaded->computer.depth == 4 &&
                   loaded->computer.milliseconds == 20);
        assert(undoLocalMove(*loaded));
        assert(loaded->die == die && loaded->randomEngine == before && loaded->history.size() == 1);
    }
    std::cout << "GUI analysis, engine and save checks passed\n";
}
