#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <optional>
#include <random>
#include <string_view>
#include <system_error>
#include <vector>

#include "ai.h"
#include "game.h"

namespace {

enum class StrategyKind { Random, Greedy, Search };

// Store the kind of strategy and its depth for fixed-depth search.
struct Strategy {
    StrategyKind kind;
    std::uint32_t depth = 0;
};

// Accumulate wins, move counts, and decision times for one color.
struct SideStats {
    std::uint32_t wins = 0;
    std::uint64_t moves = 0;
    double totalMicros = 0.0;
    double maxMicros = 0.0;
};

struct MatchStats {
    SideStats red;
    SideStats blue;
};

// Parse an unsigned 32-bit decimal argument.
// Return true and write value if the entire string is valid. If it returns
// false, the caller should ignore value.
bool parseUnsigned(std::string_view text, std::uint32_t& value) {
    const char* end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    return result.ec == std::errc{} && result.ptr == end;
}

// Parse a strategy name from a command-line argument.
// Return the strategy, including the depth in search<N>, or std::nullopt.
std::optional<Strategy> parseStrategy(std::string_view name) {
    if (name == "random") {
        return Strategy{StrategyKind::Random};
    }
    if (name == "greedy") {
        return Strategy{StrategyKind::Greedy};
    }
    constexpr std::string_view searchPrefix = "search";
    std::uint32_t depth;
    if (name.substr(0, searchPrefix.size()) == searchPrefix &&
        parseUnsigned(name.substr(searchPrefix.size()), depth) && depth > 0) {
        return Strategy{StrategyKind::Search, depth};
    }
    return std::nullopt;
}

// Choose a move using the configured strategy and the nonempty legal list.
// Return the selected move, advancing moveEngine for the random strategy.
Move chooseMove(Strategy strategy, const GameState& game,
                const std::vector<Move>& moves, std::mt19937& moveEngine) {
    if (strategy.kind == StrategyKind::Search) {
        return chooseSearchMove(scoreSearchMoves(game, moves, strategy.depth));
    }
    if (strategy.kind == StrategyKind::Greedy) {
        return chooseGreedyMove(game, moves);
    }
    return chooseRandomMove(moves, moveEngine);
}

// Play one game from the supplied starting state.
// Add each side's moves and decision times to stats and credit the winner.
void playGame(GameState game, Strategy red, Strategy blue,
              std::uint32_t diceSeed, std::uint32_t moveSeed, MatchStats& stats) {
    using Clock = std::chrono::steady_clock;
    // Keep dice rolls repeatable regardless of how often a strategy draws.
    std::mt19937 diceEngine(diceSeed);
    std::mt19937 moveEngine(moveSeed);
    std::uniform_int_distribution<int> rollDie(1, PIECES_PER_SIDE);

    while (true) {
        const bool redTurn = game.currentSide == RED;
        const Strategy strategy = redTurn ? red : blue;
        SideStats& side = redTurn ? stats.red : stats.blue;
        const std::vector<Move> moves = getLegalMoves(game, rollDie(diceEngine));

        // Time the strategy call between move generation and execution.
        const auto start = Clock::now();
        const Move move = chooseMove(strategy, game, moves, moveEngine);
        const auto elapsed = Clock::now() - start;
        const double micros =
            std::chrono::duration<double, std::micro>(elapsed).count();
        ++side.moves;
        side.totalMicros += micros;
        side.maxMicros = std::max(side.maxMicros, micros);

        applyMove(game, move);
        if (hasWon(game)) {
            ++side.wins;
            return;
        }
        game.currentSide = -game.currentSide;
    }
}

// Play a batch of games with one red and blue strategy assignment.
// Return the combined statistics for each side. Reusing seed generates the
// same openings and per-game seeds for the swapped assignment.
MatchStats runMatch(Strategy red, Strategy blue, std::uint32_t games,
                    std::uint32_t seed) {
    std::mt19937 setupEngine(seed);
    MatchStats stats;
    for (std::uint32_t i = 0; i < games; ++i) {
        // Shuffle each side's opening independently using the batch engine.
        OpeningOrder redOpening;
        std::iota(redOpening.begin(), redOpening.end(), 1);
        OpeningOrder blueOpening = redOpening;
        std::shuffle(redOpening.begin(), redOpening.end(), setupEngine);
        std::shuffle(blueOpening.begin(), blueOpening.end(), setupEngine);

        const std::uint32_t diceSeed = setupEngine();
        const std::uint32_t moveSeed = setupEngine();
        playGame(createGame(RED, redOpening, blueOpening), red, blue, diceSeed,
                 moveSeed, stats);
    }
    return stats;
}

// Write one color's wins, win rate, and move timings to stdout.
// Require games to be positive. Report a mean of zero if the side made no moves.
void printStats(std::string_view color, std::string_view strategy,
                const SideStats& stats, std::uint32_t games) {
    const double winRate = 100.0 * stats.wins / games;
    const double meanMicros =
        stats.moves == 0 ? 0.0 : stats.totalMicros / stats.moves;
    std::cout << color << " (" << strategy << "): " << stats.wins << '/' << games
              << " wins (" << winRate << "%), " << stats.moves << " moves, mean "
              << meanMicros << " us/move, max " << stats.maxMicros << " us\n";
}

} // namespace

// Run both color assignments using the command-line arguments.
// Print the results to stdout and return 0 on success. For invalid arguments,
// print usage to stderr and return 1.
int main(int argc, char* argv[]) {
    const auto red = argc == 5 ? parseStrategy(argv[1]) : std::nullopt;
    const auto blue = argc == 5 ? parseStrategy(argv[2]) : std::nullopt;
    std::uint32_t games;
    std::uint32_t seed;
    if (!red || !blue || !parseUnsigned(argv[3], games) || games == 0 ||
        !parseUnsigned(argv[4], seed)) {
        std::cerr << "Usage: Einstein-match.exe <red> <blue> "
                     "<games-per-assignment> <seed>\n"
                  << "Strategies: random, greedy, search<N> (e.g. search3).\n"
                  << "Seed: 0-4294967295.\n";
        return 1;
    }

    std::cout << "Seed " << seed << ", " << games << " games per assignment\n"
              << std::fixed << std::setprecision(2);

    const MatchStats first = runMatch(*red, *blue, games, seed);
    std::cout << "\nOriginal assignment\n";
    printStats("Red", argv[1], first.red, games);
    printStats("Blue", argv[2], first.blue, games);

    // Assign each strategy the other color and reuse the same batch seed.
    const MatchStats swapped = runMatch(*blue, *red, games, seed);
    std::cout << "\nSwapped assignment\n";
    printStats("Red", argv[2], swapped.red, games);
    printStats("Blue", argv[1], swapped.blue, games);
    return 0;
}
