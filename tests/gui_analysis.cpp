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

void checkTurn(const TurnRecord& turn) {
    auto info = analyzeTurn(turn);
    double mean = 0;
    for (int die = 1; die <= 6; ++die) {
        const auto options = analyzeMoves(turn.before, die);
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
    assert(std::abs(mean - info.expected) < 1e-8);
    assert(std::abs(info.expected + info.luck() - info.loss() - info.actual) < 1e-8);
    assert(info.loss() >= 0);
}
} // namespace

int main(int argc, char** argv) {
    assert(argc == 2);
    std::ifstream file(argv[1]);
    auto model = readValueNetwork(file);
    assert(model);
    auto sample = position("1 1 5 3 0 0 0 0  0 0 0 2 0  6 1 0 4 -2  0 -3 -1 -4 -6  0 0 0 0 0");
    auto ranked = analyzeMoves(sample, 5);
    assert(ranked.ranked.size() == 6);
    assert(std::abs(ranked.ranked.front().result.score - 39.777778) < .00001);
    assert(std::abs(ranked.ranked.back().result.score + 7) < .00001);
    checkTurn({sample, {{2, 3}, {3, 3}}, 5, {}});
    auto end = position("1 1 1 0 0 0 0 0  0 -1 0 0 0  0 0 0 0 0  0 0 0 1 0  0 0 0 0 0");
    auto critical = analyzeMoves(end, 1).ranked;
    assert(critical.front().result.winsImmediately && critical.front().losingRolls == 0);
    assert(critical.back().losingRolls == 6);
    assert(analyzeTurn({end, critical.front().result.move, 1, {}}).luck() == 0);
    assert(analyzeTurn({end, critical.back().result.move, 1, {}}).loss() == 200);

    for (int level = 0; level <= int(Level::Custom); ++level) {
        LocalGame game = createLocalGame(BLUE, {1, 2, 3, 4, 5, 6}, std::mt19937{71});
        game.computer = {Level(level), level == int(Level::Custom), 4, 20};
        rollLocalDie(game);
        assert(playComputerMove(game, computerReply(game, &*model)));
        int die = rollLocalDie(game);
        const auto before = game.randomEngine;
        Move move = chooseLocalMove(game.state, getLegalMoves(game.state, die));
        assert(playPlayerMove(game, move));
        checkTurn(game.history.back());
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
