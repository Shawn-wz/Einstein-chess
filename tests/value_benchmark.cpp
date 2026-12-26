#include "value-search.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <string>

// Read selected positions in proof/sample.txt format and report the same
// full-score engine's decisions at fixed depths or with a time budget.
int main(int argc, char** argv) {
    if (argc != 4) return 1;
    std::ifstream weights(argv[1]);
    auto net = readValueNetwork(weights);
    if (!net) return 2;
    const int depth = std::stoi(argv[2]), ms = std::stoi(argv[3]);
    if (depth < 1 || ms < 0) return 2;
    std::string id, group;
    int ply, side, die, ignored;
    while (std::cin >> id) {
        if (!(std::cin >> ply >> group >> side >> die) || (side != 0 && side != 1)) return 3;
        for (int i = 0; i < 4; ++i) if (!(std::cin >> ignored)) return 3;
        GameState game{};
        game.currentSide = game.playerSide = side ? BLUE : RED;
        for (int i = 0; i < 25; ++i) {
            int p;
            if (!(std::cin >> p) || p < -6 || p > 6) return 3;
            Position pos{i / 5, i % 5};
            if (p && !game.piecePositions.emplace(p, pos).second) return 3;
            game.board[pos.row][pos.col] = p;
        }
        auto moves = getLegalMoves(game, die);
        if (moves.empty()) return 3;
        auto start = std::chrono::steady_clock::now();
        auto result = searchValueMoves(game, moves, *net,
            std::chrono::milliseconds(ms ? ms : 600000), depth,
            ms ? ValueSearchMode::MoveOnly : ValueSearchMode::FullScores);
        auto us = std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now() - start).count();
        if (!ms && result.timedOut) return 4;
        auto [a,b] = result.move;
        std::cout << id << ' ' << ply << ' ' << a.row << a.col << b.row << b.col
                  << ' ' << result.depth << ' ' << us << '\n';
    }
    return std::cin.eof() ? 0 : 3;
}
