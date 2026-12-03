#include <charconv>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <string_view>
#include <system_error>

#include "ai.h"
#include "game.h"
#include "save.h"

namespace {

// Parse the search depth from a command-line argument.
// Return the positive depth, or zero if the argument is invalid.
std::uint32_t parseDepth(std::string_view text) {
    std::uint32_t depth;
    const char* end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, depth);
    return result.ec == std::errc{} && result.ptr == end ? depth : 0;
}

// Write a move to stdout as four one-based coordinates: fromX fromY toX toY.
void printMove(const Move& move) {
    std::cout << move.from.col + 1 << ' ' << move.from.row + 1 << ' '
              << move.to.col + 1 << ' ' << move.to.row + 1;
}

} // namespace

// Score one position read from stdin in the text save format.
// Print the chosen move and candidate scores to stdout and return 0. For an
// invalid depth, board, or roll, print an error to stderr and return 1.
int main(int argc, char* argv[]) {
    const std::uint32_t depth = argc == 2 ? parseDepth(argv[1]) : 0;
    if (depth == 0) {
        std::cerr << "Usage: Einstein-search.exe <depth>\n"
                  << "Read one position in the text save format from stdin.\n";
        return 1;
    }

    const auto position = readSavedGame(std::cin);
    if (!position || position->die == 0) {
        std::cerr << "Expected a valid nonterminal position with a roll from 1 to 6.\n";
        return 1;
    }

    const auto moves = getLegalMoves(position->state, position->die);
    const auto scores = scoreSearchMoves(position->state, moves, depth);
    std::cout << "best ";
    printMove(chooseSearchMove(scores));
    std::cout << '\n' << std::setprecision(std::numeric_limits<double>::max_digits10);
    for (const ScoredMove& candidate : scores) {
        std::cout << "move ";
        printMove(candidate.move);
        std::cout << ' ' << candidate.score << '\n';
    }
    return 0;
}
