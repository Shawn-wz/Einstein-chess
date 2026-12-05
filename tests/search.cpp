#include <charconv>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <string_view>
#include <system_error>

#include "ai.h"
#include "game.h"
#include "save.h"
#include "value-search.h"

namespace {

// Parse an unsigned depth or time budget from a command-line argument.
std::optional<std::uint32_t> parseUnsigned(std::string_view text) {
    std::uint32_t value;
    const char* end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    if (result.ec == std::errc{} && result.ptr == end) {
        return value;
    }
    return std::nullopt;
}

// Write a move to stdout as four one-based coordinates: fromX fromY toX toY.
void printMove(const Move& move) {
    std::cout << move.from.col + 1 << ' ' << move.from.row + 1 << ' '
              << move.to.col + 1 << ' ' << move.to.row + 1;
}

} // namespace

// Score one standalone or saved position read from stdin.
// Print the chosen move and candidate scores for fixed or timed search.
// Return 1 and report errors for invalid arguments, weights, or positions.
int main(int argc, char* argv[]) {
    const bool timed = (argc == 4 || argc == 5) && std::string_view(argv[1]) == "--value-time";
    const auto milliseconds = timed ? parseUnsigned(argv[2]) : std::nullopt;
    const auto depth = argc == 2 || (timed && argc == 5) ? parseUnsigned(argv[argc - 1])
        : std::optional<std::uint32_t>(VALUE_SEARCH_MAX_DEPTH);
    if ((!timed && argc != 2) || (timed && !milliseconds) || !depth || *depth == 0) {
        std::cerr << "Usage: Einstein-search.exe <depth>\n"
                  << "       Einstein-search.exe --value-time <ms> <weights-path> [max-depth]\n"
                  << "Read one standalone position or replay save from stdin.\n";
        return 1;
    }

    std::optional<ValueNetwork> network;
    if (timed) {
        std::ifstream weights(argv[3]);
        network = readValueNetwork(weights);
        if (!network) {
            std::cerr << "Could not load value weights: " << argv[3] << '\n';
            return 1;
        }
    }
    const auto position = readPosition(std::cin);
    if (!position || position->die == 0) {
        std::cerr << "Expected a valid nonterminal position with a roll from 1 to 6.\n";
        return 1;
    }

    const auto moves = getLegalMoves(position->state, position->die);
    if (moves.empty()) {
        std::cerr << "Expected at least one legal move.\n";
        return 1;
    }
    ValueSearchResult result;
    if (timed) {
        result = searchValueMoves(position->state, moves, *network,
                                  std::chrono::milliseconds{*milliseconds}, *depth);
    } else {
        result.scores = scoreSearchMoves(position->state, moves, *depth);
        result.move = chooseSearchMove(result.scores);
    }

    std::cout << "best ";
    printMove(result.move);
    std::cout << '\n' << std::setprecision(std::numeric_limits<double>::max_digits10);
    if (timed) {
        std::cout << "depth " << result.depth << " timed-out " << result.timedOut << '\n';
    }
    for (const ScoredMove& candidate : result.scores) {
        std::cout << "move ";
        printMove(candidate.move);
        std::cout << ' ' << candidate.score << '\n';
    }
    return 0;
}
