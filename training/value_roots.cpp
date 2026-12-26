#include "value-search.h"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <random>
#include <string>

// Mix random openings with four common layouts in the mover's orientation.
OpeningOrder opening(std::mt19937& rng, int side) {
    constexpr OpeningOrder common[] = {{1,2,5,6,3,4}, {6,5,2,1,4,3},
                                       {1,6,4,2,3,5}, {6,1,3,5,4,2}};
    OpeningOrder order{1,2,3,4,5,6};
    if (rng() % 2) order = common[rng() % 4];
    else std::shuffle(order.begin(), order.end(), rng);
    if (side == BLUE) std::reverse(order.begin(), order.end());
    return order;
}

// Return the four row/column digits used by the proof tools.
std::string code(Move move) {
    auto [a, b] = move;
    return std::to_string(a.row) + std::to_string(a.col)
         + std::to_string(b.row) + std::to_string(b.col);
}

// Write one row per decision to stdout, marking immediate wins with '*'.
int main(int argc, char** argv) {
    if (argc != 5) {
        std::cerr << "Usage: value-roots weights seed firstGame count\n";
        return 1;
    }
    std::ifstream input(argv[1]);
    const auto net = readValueNetwork(input);
    if (!net) return 1;
    const auto seed = std::stoul(argv[2]);
    const int first = std::stoi(argv[3]), count = std::stoi(argv[4]);
    for (int id = first; id < first + count; ++id) {
        std::seed_seq init{static_cast<unsigned>(seed), static_cast<unsigned>(id)};
        std::mt19937 rng(init);
        const auto red = opening(rng, RED);
        auto game = createGame(RED, red, opening(rng, BLUE));
        for (int ply = 1; ; ++ply) {
            int die = std::uniform_int_distribution<int>(1, 6)(rng);
            auto moves = getLegalMoves(game, die);
            auto choice = searchValueMoves(game, moves, *net, std::chrono::seconds(60),
                                           3, ValueSearchMode::MoveOnly);
            if (choice.timedOut) return 2;
            std::cout << id << ' ' << ply << ' ' << game.currentSide << ' ' << die
                      << ' ' << code(choice.move);
            for (auto& row : game.board) for (int p : row) std::cout << ' ' << p;
            for (auto move : moves) {
                auto child = game;
                applyMove(child, move);
                std::cout << ' ' << code(move) << (hasWon(child) ? "*" : "");
            }
            std::cout << '\n';
            applyMove(game, choice.move);
            if (hasWon(game)) break;
            game.currentSide *= -1;
        }
    }
    std::cout.flush();
    return std::cout ? 0 : 3;
}
