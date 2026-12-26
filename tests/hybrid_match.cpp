#include "hybrid.h"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <numeric>
#include <random>
#include <stdexcept>
#include <string>

// Play one assignment of a fixed opening and dice stream. Write one row
// per move, marking the last row with the winner's color.
void play(GameState game, unsigned seed, unsigned dice, int hybridSide,
          endgame::Table& table, const ValueNetwork& net, const HybridPolicy& policy,
          std::ostream& out) {
    using namespace std::chrono;
    std::mt19937 rng(dice);
    std::uniform_int_distribution<int> die(1, 6);
    for (int ply = 1; ply <= static_cast<int>(VALUE_SEARCH_MAX_DEPTH); ++ply) {
        int roll = die(rng);
        int side = game.currentSide;
        auto pieces = game.piecePositions.size();
        auto distance = goalDistance(game);
        auto start = steady_clock::now();
        HybridPolicy active = side == hybridSide ? policy : HybridPolicy{};
        auto choice = chooseHybrid(game, roll, table, net, 50, active);
        auto us = duration_cast<microseconds>(steady_clock::now() - start).count();
        Position a = choice.move.from, b = choice.move.to;
        auto legal = getLegalMoves(game, roll);
        if (std::none_of(legal.begin(), legal.end(), [&](Move m) {
            return a.row == m.from.row && a.col == m.from.col && b.row == m.to.row && b.col == m.to.col;
        })) throw std::logic_error("Illegal move");
        applyMove(game, choice.move);
        bool won = hasWon(game);
        out << seed << ',' << hybridSide << ',' << ply << ',' << side << ',' << roll << ','
            << pieces << ',' << distance << ',' << a.row << a.col << b.row << b.col << ','
            << choice.proven << ',' << choice.eliminated << ',' << choice.valueDepth << ','
            << us << ',' << (won ? side : 0) << '\n';
        if (won) return;
        game.currentSide = -side;
    }
    throw std::logic_error("Position exceeded distance bound");
}

// Run consecutive independent seeds, alternating which assignment plays first.
int main(int argc, char** argv) {
    if (argc < 5) {
        std::cerr << "Usage: hybrid-match weights firstSeed pairs moves.csv "
                     "[--proof-ms N] [--max-pieces N] [--max-distance N] [--no-prune]\n";
        return 1;
    }
    std::ifstream file(argv[1]);
    auto net = readValueNetwork(file);
    unsigned first = std::stoul(argv[2]);
    int count = std::stoi(argv[3]);
    std::ofstream out(argv[4]);
    HybridPolicy policy{10, 6, 1000000000, true};
    try {
        for (int i = 5; i < argc;) {
            std::string option(argv[i]);
            if (option == "--proof-ms" && i + 1 < argc) {
                policy.proofMs = std::stoi(argv[i + 1]);
                i += 2;
            } else if (option == "--max-pieces" && i + 1 < argc) {
                policy.maxPieces = std::stoi(argv[i + 1]);
                i += 2;
            } else if (option == "--max-distance" && i + 1 < argc) {
                policy.maxDistance = std::stoi(argv[i + 1]);
                i += 2;
            } else if (option == "--no-prune") {
                policy.prune = false;
                ++i;
            } else {
                throw std::invalid_argument("Unknown option: " + option);
            }
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    if (!net || !out || count <= 0) return 1;
    endgame::Table table;
    table.buildFour();
    out << "seed,hybrid,ply,side,die,pieces,distance,move,proven,eliminated,depth,us,winner\n";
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
        int color = seed % 2 ? BLUE : RED;
        for (int side : {color, -color})
            play(game, seed, dice, side, table, *net, policy, out);
        out.flush();
        if (!out) return 2;
    }
}
