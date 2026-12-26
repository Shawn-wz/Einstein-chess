#include "endgame.h"
#include "hybrid.h"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <string>

using namespace endgame;

// Print the integer numerator without converting probabilities to floating point.
std::string decimal(Units n) {
    std::string s;
    do {
        s += char('0' + n % 10);
        n /= 10;
    } while (n);
    std::reverse(s.begin(), s.end());
    return s;
}

// Read proof/sample.txt and write one row of certified bounds per legal move.
int main(int argc, char** argv) {
    bool four = false, prune = false;
    while (argc > 1) {
        std::string option(argv[argc - 1]);
        if (option == "--four") four = true;
        else if (option == "--prune") prune = true;
        else break;
        --argc;
    }
    if (argc != 7 && argc != 9) {
        std::cerr << "Usage: endgame input.txt output.csv depth nodes ms all|choice|hybrid [weights proofMs] [--four] [--prune]\n";
        return 1;
    }
    std::ifstream in(argv[1]);
    std::ofstream out(argv[2]);
    const int depth = std::stoi(argv[3]), ms = std::stoi(argv[5]);
    const auto nodes = std::stoull(argv[4]);
    const std::string mode(argv[6]);
    if (!in || !out || (mode != "all" && mode != "choice" && mode != "hybrid")) return 1;
    std::optional<ValueNetwork> net;
    int proofMs = 0;
    if (mode == "hybrid") {
        if (argc != 9) return 1;
        std::ifstream weights(argv[7]);
        net = readValueNetwork(weights);
        if (!net) return 1;
        proofMs = std::stoi(argv[8]);
    }
    Table table;
    auto start = std::chrono::steady_clock::now();
    auto count = four ? table.buildFour() : table.build();
    std::cerr << count << " canonical positions at table level " << table.limit()
              << " (four-piece array " << table.fourBytes() << " bytes) in "
              << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count()
              << " s\n";
    if (net) out << "id,ply,move,proven,eliminated,us\n";
    else out << "id,ply,move,lower,upper,denom,proven,depth,nodes,us,cuts\n";
    std::string id, group;
    int ply, side, die, ignored;
    while (in >> id) {
        if (!(in >> ply >> group >> side >> die) || (side != 0 && side != 1)) return 2;
        for (int i = 0; i < 4; ++i) if (!(in >> ignored)) return 2;
        GameState game{};
        game.currentSide = game.playerSide = side ? BLUE : RED;
        for (int i = 0; i < 25; ++i) {
            int p;
            if (!(in >> p) || p < -6 || p > 6) return 2;
            Position pos{i / 5, i % 5};
            if (p && !game.piecePositions.emplace(p, pos).second) return 2;
            game.board[pos.row][pos.col] = p;
        }
        for (int color : {RED, BLUE}) {
            game.currentSide = color;
            if (hasWon(game)) return 2;
        }
        game.currentSide = game.playerSide;
        auto moves = getLegalMoves(game, die);
        start = std::chrono::steady_clock::now();
        if (net) {
            auto selected = chooseHybrid(game, die, table, *net, ms, proofMs, prune);
            auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now() - start).count();
            auto [a,b] = selected.move;
            out << id << ',' << ply << ',' << a.row << a.col << b.row << b.col << ','
                << selected.proven << ',' << selected.eliminated << ',' << elapsed << '\n';
            continue;
        }
        auto result = search(game, die, table, depth, nodes, ms, mode == "all", prune);
        auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now() - start).count();
        for (int i = 0; i < static_cast<int>(moves.size()); ++i) {
            auto [a,b] = moves[i];
            auto v = result.moves[i];
            out << id << ',' << ply << ',' << a.row << a.col << b.row << b.col << ','
                << decimal(v.low) << ',' << decimal(v.high) << ',' << decimal(SCALE) << ','
                << (result.proven == i) << ',' << result.depth << ',' << result.nodes
                << ',' << elapsed << ',' << result.cuts << '\n';
        }
    }
    out.flush();
    return in.eof() && out ? 0 : 2;
}
