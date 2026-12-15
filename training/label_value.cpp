#include <fstream>
#include <iomanip>
#include <iostream>
#include <string_view>

#include "value-search.h"

// Read an ID, side, and 25 cells per position from stdin. Write each completed
// label and its search time to stdout so interrupted jobs can resume.
int main(int argc, char* argv[]) {
    if (argc != 3 || (std::string_view(argv[2]) != "5" && std::string_view(argv[2]) != "6" &&
                      std::string_view(argv[2]) != "7")) {
        std::cerr << "Usage: Einstein-value-label <weights> <5|6|7>\n";
        return 1;
    }
    std::ifstream weights(argv[1]);
    const auto network = readValueNetwork(weights);
    if (!network) {
        std::cerr << "Cannot read value weights: " << argv[1] << '\n';
        return 1;
    }

    const int depth = argv[2][0] - '0';
    std::cout << std::setprecision(12);
    int id;
    while (std::cin >> id) {
        GameState game{};
        if (!(std::cin >> game.currentSide) ||
            (game.currentSide != RED && game.currentSide != BLUE)) {
            std::cerr << "Invalid side for position " << id << '\n';
            return 1;
        }
        for (int row = 0; row < BOARD_SIZE; ++row) {
            for (int col = 0; col < BOARD_SIZE; ++col) {
                int piece;
                if (!(std::cin >> piece) || piece < -PIECES_PER_SIDE || piece > PIECES_PER_SIDE ||
                    (piece != 0 && !game.piecePositions.emplace(piece, Position{row, col}).second)) {
                    std::cerr << "Invalid board for position " << id << '\n';
                    return 1;
                }
                game.board[row][col] = piece;
            }
        }
        const bool movingSideWon = hasWon(game);
        game.currentSide = -game.currentSide;
        const bool otherSideWon = hasWon(game);
        game.currentSide = -game.currentSide;
        if (movingSideWon || otherSideWon) {
            std::cerr << "Expected a nonterminal position: " << id << '\n';
            return 1;
        }

        const auto start = std::chrono::steady_clock::now();
        const double score = scoreValueBeforeRoll(game, *network, depth);
        const double seconds = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - start).count();
        std::cout << id << '\t' << (score + 100.0) / 200.0 << '\t' << seconds << std::endl;
        if (!std::cout) {
            std::cerr << "Cannot write label for position " << id << '\n';
            return 1;
        }
    }
    return std::cin.eof() ? 0 : 1;
}
