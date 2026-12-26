#include "hybrid.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <numeric>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>

// A side is either the original timed MoveOnly search or the four-piece
// endgame hybrid with a 10 ms proof budget on six pieces or fewer.
struct Strategy {
    bool hybrid = false;
    ValueNetwork network;
};

Strategy readStrategy(const std::string& spec) {
    const std::string originalPrefix = "value-time50=";
    const std::string hybridPrefix = "hybrid-time50=";
    std::string path;
    bool hybrid;
    if (spec.rfind(originalPrefix, 0) == 0) {
        hybrid = false;
        path = spec.substr(originalPrefix.size());
    } else if (spec.rfind(hybridPrefix, 0) == 0) {
        hybrid = true;
        path = spec.substr(hybridPrefix.size());
    } else {
        throw std::invalid_argument("Unknown strategy: " + spec);
    }
    std::ifstream file(path);
    auto network = readValueNetwork(file);
    if (!network) throw std::runtime_error("Could not read value weights: " + path);
    return {hybrid, std::move(*network)};
}

struct Decision {
    Move move;
    int proven = 0;
    int eliminated = 0;
    int depth = 0;
};

Decision choose(const Strategy& strategy, const GameState& game, int die,
                endgame::Table& table) {
    using namespace std::chrono;
    if (strategy.hybrid) {
        auto selected = chooseHybrid(game, die, table, strategy.network, 50, 10, true);
        return {selected.move, selected.proven ? 1 : 0, selected.eliminated,
                static_cast<int>(selected.valueDepth)};
    }
    auto moves = getLegalMoves(game, die);
    auto result = searchValueMoves(game, moves, strategy.network, milliseconds(50),
                                   VALUE_SEARCH_MAX_DEPTH, ValueSearchMode::MoveOnly);
    return {result.move, 0, 0, static_cast<int>(result.depth)};
}

// Play one assignment of a fixed opening and dice stream. Write one row
// per move, marking the last row with the winner's color.
void play(GameState game, unsigned seed, unsigned dice, int aSideColor,
          const Strategy& sideA, const Strategy& sideB, endgame::Table& table,
          std::ostream& out) {
    using namespace std::chrono;
    std::mt19937 rng(dice);
    std::uniform_int_distribution<int> die(1, 6);
    for (int ply = 1; ply <= static_cast<int>(VALUE_SEARCH_MAX_DEPTH); ++ply) {
        int roll = die(rng);
        int side = game.currentSide;
        auto pieces = game.piecePositions.size();
        auto start = steady_clock::now();
        auto choice = choose(side == aSideColor ? sideA : sideB, game, roll, table);
        auto us = duration_cast<microseconds>(steady_clock::now() - start).count();
        Position a = choice.move.from, b = choice.move.to;
        auto legal = getLegalMoves(game, roll);
        if (std::none_of(legal.begin(), legal.end(), [&](Move m) {
            return a.row == m.from.row && a.col == m.from.col && b.row == m.to.row && b.col == m.to.col;
        })) throw std::logic_error("Illegal move");
        applyMove(game, choice.move);
        bool won = hasWon(game);
        out << seed << ',' << aSideColor << ',' << ply << ',' << side << ',' << roll << ','
            << pieces << ',' << a.row << a.col << b.row << b.col << ',' << choice.proven << ','
            << choice.eliminated << ',' << choice.depth << ',' << us << ',' << (won ? side : 0) << '\n';
        if (won) return;
        game.currentSide = -side;
    }
    throw std::logic_error("Position exceeded distance bound");
}

// Run consecutive independent seeds, alternating which color plays A first.
int main(int argc, char** argv) {
    if (argc != 6) {
        std::cerr << "Usage: merge-match sideA sideB firstSeed pairs moves.csv\n"
                  << "Sides: value-time50=<weights> (original MoveOnly 50 ms) or "
                     "hybrid-time50=<weights> (four-piece table, prune, 10 ms proof then MoveOnly)\n";
        return 1;
    }
    Strategy sideA, sideB;
    try {
        sideA = readStrategy(argv[1]);
        sideB = readStrategy(argv[2]);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    unsigned first = std::stoul(argv[3]);
    int count = std::stoi(argv[4]);
    std::ofstream out(argv[5]);
    if (!out || count <= 0) return 1;
    endgame::Table table;
    if (sideA.hybrid || sideB.hybrid) table.buildFour();
    out << "seed,a_color,ply,side,die,pieces,move,proven,eliminated,depth,us,winner\n";
    for (int i = 0; i < count; ++i) {
        unsigned seed = first + i;
        std::mt19937 setup(seed);
        OpeningOrder red, blue;
        std::iota(red.begin(), red.end(), 1);
        blue = red;
        std::shuffle(red.begin(), red.end(), setup);
        std::shuffle(blue.begin(), blue.end(), setup);
        auto game = createGame(RED, red, blue);
        unsigned dice = setup();
        int aColor = seed % 2 ? BLUE : RED;
        for (int color : {aColor, -aColor}) play(game, seed, dice, color, sideA, sideB, table, out);
        out.flush();
        if (!out) return 2;
    }
    return 0;
}
