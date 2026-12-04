#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numeric>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "ai.h"
#include "game.h"
#include "policy.h"
#include "training/sample.h"
#include "value.h"

namespace {

constexpr std::uint32_t SAMPLE_DEPTH = 3;

enum class StrategyKind { Random, Greedy, Search, Policy };
enum class SampleKind { Policy, Value };

// Store the strategy, its search depth, and any loaded network.
struct Strategy {
    StrategyKind kind;
    std::uint32_t depth = 0;
    std::optional<PolicyNetwork> policy = std::nullopt;
    std::optional<ValueNetwork> value = std::nullopt;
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
// Return a ready-to-use strategy, or std::nullopt. Report model file errors
// to stderr.
std::optional<Strategy> parseStrategy(std::string_view name) {
    if (name == "random") {
        return Strategy{StrategyKind::Random};
    }
    if (name == "greedy") {
        return Strategy{StrategyKind::Greedy};
    }
    constexpr std::string_view policyPrefix = "policy=";
    if (name == "policy" || name.substr(0, policyPrefix.size()) == policyPrefix) {
        const std::string path{name == "policy" ? "build/6.3.4/policy-soft-unmasked.txt"
                                               : name.substr(policyPrefix.size())};
        std::ifstream input(path);
        if (!input) {
            std::cerr << "Could not open policy weights: " << path << '\n';
            return std::nullopt;
        }
        auto policy = readPolicyNetwork(input);
        if (!policy) {
            std::cerr << "Invalid policy weights: " << path << '\n';
            return std::nullopt;
        }
        return Strategy{StrategyKind::Policy, 0, std::move(policy)};
    }
    constexpr std::string_view searchPrefix = "search";
    constexpr std::string_view valuePrefix = "value";
    std::uint32_t depth;
    if (name.compare(0, searchPrefix.size(), searchPrefix) == 0 &&
        parseUnsigned(name.substr(searchPrefix.size()), depth) && depth > 0) {
        return Strategy{StrategyKind::Search, depth};
    }
    const auto separator = name.find('=');
    if (name.compare(0, valuePrefix.size(), valuePrefix) == 0 &&
        separator != std::string_view::npos && separator >= valuePrefix.size() &&
        parseUnsigned(name.substr(valuePrefix.size(), separator - valuePrefix.size()), depth) &&
        depth > 0) {
        const std::string path{name.substr(separator + 1)};
        std::ifstream input(path);
        auto model = readValueNetwork(input);
        if (!model) {
            std::cerr << "Could not read value weights: " << path << '\n';
            return std::nullopt;
        }
        return Strategy{StrategyKind::Search, depth, std::nullopt, std::move(model)};
    }
    return std::nullopt;
}

// Choose a move using the configured strategy and the nonempty legal list.
// Return the selected move, advancing moveEngine for the random strategy.
// If sampleScores is supplied and search uses SAMPLE_DEPTH, store its scores there.
Move chooseMove(const Strategy& strategy, const GameState& game, int die,
                const std::vector<Move>& moves, std::mt19937& moveEngine,
                std::vector<ScoredMove>* sampleScores) {
    if (strategy.kind == StrategyKind::Search) {
        if (strategy.value) {
            const auto scores = scoreSearchMoves(game, moves, strategy.depth,
                [&strategy](const GameState& leaf) {
                    return predictValue(*strategy.value, leaf);
                });
            return chooseSearchMove(scores);
        }
        auto scores = scoreSearchMoves(game, moves, strategy.depth);
        const Move move = chooseSearchMove(scores);
        if (sampleScores && strategy.depth == SAMPLE_DEPTH) {
            *sampleScores = std::move(scores);
        }
        return move;
    }
    if (strategy.kind == StrategyKind::Greedy) {
        return chooseGreedyMove(game, moves);
    }
    if (strategy.kind == StrategyKind::Policy) {
        return choosePolicyMove(*strategy.policy, game, die, moves);
    }
    return chooseRandomMove(moves, moveEngine);
}

// Play one game from the supplied starting state.
// Add each side's moves and decision times to stats and credit the winner.
// When samples is supplied, write scored moves or pre-roll boards with outcomes.
void playGame(GameState game, const Strategy& red, const Strategy& blue,
              std::uint32_t diceSeed, std::uint32_t moveSeed, MatchStats& stats,
              std::uint32_t gameId, std::ostream* samples, SampleKind sampleKind) {
    using Clock = std::chrono::steady_clock;
    // Keep dice rolls repeatable regardless of how often a strategy draws.
    std::mt19937 diceEngine(diceSeed);
    std::mt19937 moveEngine(moveSeed);
    std::uniform_int_distribution<int> rollDie(1, PIECES_PER_SIDE);
    const bool exportPolicy = samples && sampleKind == SampleKind::Policy;
    const bool exportValue = samples && sampleKind == SampleKind::Value;
    std::vector<GameState> positions;

    while (true) {
        const bool redTurn = game.currentSide == RED;
        const Strategy& strategy = redTurn ? red : blue;
        SideStats& side = redTurn ? stats.red : stats.blue;
        if (exportValue) {
            positions.push_back(game);
        }
        const int die = rollDie(diceEngine);
        const std::vector<Move> moves = getLegalMoves(game, die);

        // Time the strategy call between move generation and execution.
        std::vector<ScoredMove> sampleScores;
        const auto start = Clock::now();
        const Move move = chooseMove(strategy, game, die, moves, moveEngine,
                                     exportPolicy ? &sampleScores : nullptr);
        const auto elapsed = Clock::now() - start;
        const double micros =
            std::chrono::duration<double, std::micro>(elapsed).count();
        ++side.moves;
        side.totalMicros += micros;
        side.maxMicros = std::max(side.maxMicros, micros);

        if (exportPolicy) {
            // Reuse depth-3 scores when the playing strategy already computed them.
            if (sampleScores.empty()) {
                sampleScores = scoreSearchMoves(game, moves, SAMPLE_DEPTH);
            }
            writeTrainingSample(*samples, gameId, game, die, sampleScores);
        }

        applyMove(game, move);
        if (hasWon(game)) {
            ++side.wins;
            if (exportValue) {
                for (const GameState& position : positions) {
                    writeValueSample(*samples, gameId, position, game.currentSide);
                }
            }
            return;
        }
        game.currentSide = -game.currentSide;
    }
}

// Play a batch of games with one red and blue strategy assignment.
// Return the combined statistics for each side. Reusing seed generates the
// same openings and per-game seeds for the swapped assignment.
// If samples is supplied, write each game's samples starting at firstGameId.
MatchStats runMatch(const Strategy& red, const Strategy& blue, std::uint32_t games,
                    std::uint32_t seed, std::uint32_t firstGameId,
                    std::ostream* samples, SampleKind sampleKind) {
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
                 moveSeed, stats, firstGameId + i, samples, sampleKind);
        if (samples && !*samples) {
            break;
        }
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
// Print the results to stdout and optionally write scored positions to a file.
// Return 0 on success or 1 after reporting invalid arguments or a file error.
int main(int argc, char* argv[]) {
    const std::string_view exportOption = argc == 8 ? argv[5] : "";
    const bool exportValue = exportOption == "--export-value";
    const bool exportSamples = exportOption == "--export" || exportValue;
    const bool swapColors = !exportValue || std::string_view(argv[1]) != argv[2];
    const auto sampleKind = exportValue ? SampleKind::Value : SampleKind::Policy;
    const bool validArgCount = argc == 5 || exportSamples;
    const auto red = validArgCount ? parseStrategy(argv[1]) : std::nullopt;
    const auto blue = validArgCount ? parseStrategy(argv[2]) : std::nullopt;
    std::uint32_t games;
    std::uint32_t seed;
    std::uint32_t firstGameId = 0;
    if (!red || !blue || !parseUnsigned(argv[3], games) || games == 0 ||
        !parseUnsigned(argv[4], seed) ||
        (exportSamples && !parseUnsigned(argv[7], firstGameId))) {
        std::cerr << "Usage: Einstein-match.exe <red> <blue> "
                     "<games-per-assignment> <seed> "
                     "[--export <jsonl-path> <first-game-id> | "
                     "--export-value <jsonl-path> <first-game-id>]\n"
                  << "Strategies: random, greedy, search<N> (e.g. search3), "
                     "policy, policy=<weights-path>, value<N>=<weights-path>.\n"
                  << "Seed: 0-4294967295.\n";
        return 1;
    }

    std::ofstream sampleFile;
    std::ostream* samples = nullptr;
    if (exportSamples) {
        const auto lastGameId = firstGameId + (swapColors ? 2 : 1) * std::uint64_t{games} - 1;
        if (lastGameId > std::numeric_limits<std::uint32_t>::max()) {
            std::cerr << "Game IDs must fit in the range 0-4294967295.\n";
            return 1;
        }
        sampleFile.open(argv[6]);
        if (!sampleFile) {
            std::cerr << "Could not open sample file: " << argv[6] << '\n';
            return 1;
        }
        samples = &sampleFile;
    }

    std::cout << "Seed " << seed << ", " << games << " games per assignment\n"
              << std::fixed << std::setprecision(2);

    const MatchStats first = runMatch(*red, *blue, games, seed, firstGameId, samples, sampleKind);
    if (exportSamples && !sampleFile) {
        std::cerr << "Could not write sample file: " << argv[6] << '\n';
        return 1;
    }
    std::cout << "\nOriginal assignment\n";
    printStats("Red", argv[1], first.red, games);
    printStats("Blue", argv[2], first.blue, games);

    // Value self-play with the same strategy would replay identical games.
    if (swapColors) {
        const MatchStats swapped =
            runMatch(*blue, *red, games, seed, firstGameId + games, samples, sampleKind);
        std::cout << "\nSwapped assignment\n";
        printStats("Red", argv[2], swapped.red, games);
        printStats("Blue", argv[1], swapped.blue, games);
    }
    if (exportSamples) {
        sampleFile.close();
        if (!sampleFile) {
            std::cerr << "Could not write sample file: " << argv[6] << '\n';
            return 1;
        }
    }
    return 0;
}
