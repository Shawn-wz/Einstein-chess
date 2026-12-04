#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

#include "ai.h"
#include "policy.h"
#include "save.h"

namespace {

struct StartPosition {
    std::uint32_t gameId;
    LocalGame position;
};

struct MoveDistribution {
    std::discrete_distribution<std::size_t> sample;
    std::vector<double> logProbs;
};

struct PolicySnapshot {
    std::string name;
    PolicyNetwork policy;
};

struct Rollout {
    int action;
    double oldLogProb;
    int winner;
    int plies;
    std::uint32_t diceSeed;
    std::uint32_t moveSeed;
};

// Read a decimal uint32_t, updating value only on a complete parse.
bool parseUnsigned(std::string_view text, std::uint32_t& value) {
    std::uint32_t parsed;
    const char* end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, parsed);
    if (result.ec != std::errc{} || result.ptr != end) {
        return false;
    }
    value = parsed;
    return true;
}

// Return whether a policy version or snapshot name is safe to write to JSON.
bool isPolicyName(std::string_view name) {
    return !name.empty() &&
           name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
                                  "0123456789._-") == std::string_view::npos;
}

// Load one named policy snapshot per nonblank line of the pool file.
// Resolve relative weight paths beside the pool file. Reject duplicate names,
// invalid weights, and an output path that would overwrite a pool input.
std::vector<PolicySnapshot> readSnapshots(const std::filesystem::path& poolPath,
                                         const std::filesystem::path& outputPath) {
    std::error_code pathError;
    if (std::filesystem::equivalent(outputPath, poolPath, pathError)) {
        throw std::runtime_error("The output must differ from the snapshot pool file.");
    }
    std::ifstream pool(poolPath);
    if (!pool) {
        throw std::runtime_error("Could not open snapshot pool: " + poolPath.string());
    }

    std::vector<PolicySnapshot> snapshots;
    std::string line;
    std::size_t lineNumber = 0;
    while (std::getline(pool, line)) {
        ++lineNumber;
        std::istringstream fields(line);
        std::string name, weightsName;
        if (!(fields >> name)) {
            continue;
        }
        std::getline(fields >> std::ws, weightsName);
        weightsName.erase(weightsName.find_last_not_of(" \t\r") + 1);
        const bool duplicate = std::any_of(snapshots.begin(), snapshots.end(),
            [&name](const PolicySnapshot& snapshot) { return snapshot.name == name; });
        if (!isPolicyName(name) || weightsName.empty() || duplicate) {
            throw std::runtime_error("Invalid snapshot entry on line " +
                                     std::to_string(lineNumber) + " of " + poolPath.string());
        }

        const auto weightsPath = poolPath.parent_path() / weightsName;
        if (std::filesystem::equivalent(outputPath, weightsPath, pathError)) {
            throw std::runtime_error("The output must differ from the snapshot weight files.");
        }
        std::ifstream weights(weightsPath);
        const auto policy = readPolicyNetwork(weights);
        if (!policy) {
            throw std::runtime_error("Could not load snapshot weights: " + weightsPath.string());
        }
        snapshots.push_back({name, *policy});
    }
    if (pool.bad() || snapshots.empty()) {
        throw std::runtime_error("Expected a readable, nonempty snapshot pool.");
    }
    return snapshots;
}

// Read the selected starts from path and rebuild each position table.
// Return the nonempty batch or throw with the offending file or line.
std::vector<StartPosition> readPositions(const char* path) {
    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error(std::string("Could not open starting positions: ") + path);
    }

    std::vector<StartPosition> positions;
    std::string line;
    while (std::getline(input, line)) {
        const auto split = line.find(' ');
        std::uint32_t gameId;
        if (split != std::string::npos &&
            parseUnsigned(std::string_view(line).substr(0, split), gameId)) {
            // The save reader validates the board and expects a player side first.
            std::istringstream board("1" + line.substr(split));
            const auto position = readSavedGame(board);
            if (position && position->die != 0) {
                positions.push_back({gameId, *position});
                continue;
            }
        }
        throw std::runtime_error("Invalid starting position on line " +
                                 std::to_string(positions.size() + 1));
    }
    if (input.bad() || positions.empty()) {
        throw std::runtime_error("Expected a readable, nonempty starting-position file.");
    }
    return positions;
}

// Build the frozen policy's distribution over the nonempty legal move list.
// Return a sampler and matching log-probabilities indexed by move-list index.
MoveDistribution makeDistribution(const PolicyNetwork& policy, const GameState& game,
                                  int die, const std::vector<Move>& moves) {
    const auto scores = predictPolicy(policy, encodePolicyInput(game, die));
    std::vector<double> logits;
    for (const Move& move : moves) {
        const double score = scores[getMoveActionId(game, move)];
        if (!std::isfinite(score)) {
            throw std::runtime_error("Policy produced a nonfinite legal logit.");
        }
        logits.push_back(score);
    }

    // Shift by the highest legal logit before exponentiating.
    const double maxLogit = *std::max_element(logits.begin(), logits.end());
    std::vector<double> weights;
    for (double& logit : logits) {
        logit -= maxLogit;
        weights.push_back(std::exp(logit));
    }
    const double logTotal = std::log(std::accumulate(weights.begin(), weights.end(), 0.0));
    for (double& logit : logits) {
        logit -= logTotal;
    }
    return {std::discrete_distribution<std::size_t>(weights.begin(), weights.end()),
            std::move(logits)};
}

// Play one continuation on a copy of the start and return its outcome.
// Use the known die for the first move and fresh dice on subsequent turns.
Rollout playRollout(GameState game, const std::vector<Move>& firstMoves,
                    MoveDistribution& firstDistribution, const PolicyNetwork& policy,
                    std::string_view opponent, const PolicySnapshot* snapshot, std::uint32_t diceSeed,
                    std::uint32_t moveSeed) {
    std::mt19937 diceEngine(diceSeed);
    std::mt19937 moveEngine(moveSeed);
    std::uniform_int_distribution<int> rollDie(1, PIECES_PER_SIDE);
    const int policySide = game.currentSide;
    const std::size_t first = firstDistribution.sample(moveEngine);
    Move move = firstMoves[first];
    const int action = getMoveActionId(game, move);
    int plies = 1;

    while (true) {
        applyMove(game, move);
        if (hasWon(game)) {
            return {action, firstDistribution.logProbs[first], game.currentSide,
                    plies, diceSeed, moveSeed};
        }

        game.currentSide = -game.currentSide;
        const int die = rollDie(diceEngine);
        const auto moves = getLegalMoves(game, die);
        if (game.currentSide == policySide) {
            auto distribution = makeDistribution(policy, game, die, moves);
            move = moves[distribution.sample(moveEngine)];
        } else if (snapshot) {
            move = choosePolicyMove(snapshot->policy, game, die, moves);
        } else if (opponent == "search3") {
            move = chooseSearchMove(scoreSearchMoves(game, moves, 3));
        } else {
            move = chooseGreedyMove(game, moves);
        }
        ++plies;
    }
}

// Write one group as a JSON line, including all continuation outcomes and seeds.
void writeGroup(std::ostream& output, std::size_t groupId, const StartPosition& start,
                const std::vector<Move>& moves, std::string_view version,
                std::string_view opponent, const std::vector<Rollout>& rollouts) {
    const GameState& game = start.position.state;
    output << "{\"group_id\":" << groupId << ",\"game_id\":" << start.gameId
           << ",\"side\":" << game.currentSide << ",\"die\":" << start.position.die
           << ",\"opponent\":\"" << opponent << "\",\"policy_version\":\"" << version
           << "\",\"board\":[";
    for (int row = 0; row < BOARD_SIZE; ++row) {
        output << (row == 0 ? "[" : ",[");
        for (int col = 0; col < BOARD_SIZE; ++col) {
            if (col != 0) {
                output << ',';
            }
            output << game.board[row][col];
        }
        output << ']';
    }
    output << "],\"legal_actions\":[";
    for (std::size_t i = 0; i < moves.size(); ++i) {
        if (i != 0) {
            output << ',';
        }
        output << getMoveActionId(game, moves[i]);
    }
    output << "],\"rollouts\":[";
    for (std::size_t i = 0; i < rollouts.size(); ++i) {
        const Rollout& run = rollouts[i];
        output << (i == 0 ? "{" : ",{") << "\"action\":" << run.action
               << ",\"old_log_prob\":" << run.oldLogProb << ",\"winner\":" << run.winner
               << ",\"reward\":" << (run.winner == game.currentSide)
               << ",\"plies\":" << run.plies << ",\"dice_seed\":" << run.diceSeed
               << ",\"move_seed\":" << run.moveSeed << '}';
    }
    output << "]}\n";
}

} // namespace

// Read starting positions and frozen weights and export grouped rollouts.
// Return 0 on a complete export or 1 after reporting an input or output error.
int main(int argc, char* argv[]) {
    std::uint32_t seed;
    std::uint32_t groupSize = 8;
    std::uint32_t snapshotPercent = 0;
    const std::string_view version = argc > 3 ? argv[3] : "";
    const std::string_view opponent = argc > 7 ? argv[7] : "search3";
    const bool useSnapshots = opponent == "snapshots";
    const bool validOpponent = useSnapshots
        ? argc == 10 && parseUnsigned(argv[8], snapshotPercent) && snapshotPercent <= 100
        : argc <= 8 && (opponent == "search3" || opponent == "greedy");
    if (argc < 6 || !validOpponent || !parseUnsigned(argv[5], seed) ||
        (argc > 6 && !parseUnsigned(argv[6], groupSize)) || groupSize == 0 ||
        !isPolicyName(version)) {
        std::cerr << "Usage: Einstein-rollout.exe <positions> <weights> <policy-version> "
                     "<output.jsonl> <seed> [group-size=8] [opponent]\n"
                  << "Opponent: search3 (default), greedy, or snapshots <percent 0-100> <pool-file>.\n"
                  << "Use letters, digits, dots, underscores or hyphens for policy-version.\n";
        return 1;
    }

    try {
        const auto positions = readPositions(argv[1]);
        std::ifstream weights(argv[2]);
        const auto policy = readPolicyNetwork(weights);
        if (!policy) {
            throw std::runtime_error(std::string("Could not load frozen policy: ") + argv[2]);
        }
        std::error_code pathError;
        if (std::filesystem::equivalent(argv[4], argv[1], pathError) ||
            std::filesystem::equivalent(argv[4], argv[2], pathError)) {
            throw std::runtime_error("The output must differ from the positions and weights files.");
        }
        const auto snapshots = useSnapshots ? readSnapshots(argv[9], argv[4])
                                            : std::vector<PolicySnapshot>{};
        std::ofstream output(argv[4]);
        if (!output) {
            throw std::runtime_error(std::string("Could not open output: ") + argv[4]);
        }
        output << std::setprecision(std::numeric_limits<double>::max_digits10);

        std::mt19937 seedEngine(seed);
        // Keep opponent draws separate so paired experiments use the same run seeds.
        std::seed_seq opponentSeed{seed, 1u};
        std::mt19937 opponentEngine(opponentSeed);
        std::bernoulli_distribution useSnapshot(snapshotPercent / 100.0);
        for (std::size_t groupId = 0; groupId < positions.size(); ++groupId) {
            const StartPosition& start = positions[groupId];
            const GameState& game = start.position.state;
            const int die = start.position.die;
            const auto moves = getLegalMoves(game, die);
            auto distribution = makeDistribution(*policy, game, die, moves);

            // Draw one opponent per position and keep it for every continuation.
            const PolicySnapshot* snapshot = nullptr;
            std::string groupOpponent(useSnapshots ? "search3" : opponent);
            if (useSnapshots && useSnapshot(opponentEngine)) {
                std::uniform_int_distribution<std::size_t> pick(0, snapshots.size() - 1);
                snapshot = &snapshots[pick(opponentEngine)];
                groupOpponent = "snapshot:" + snapshot->name;
            }

            // Use independent seed streams for the dice and policy draws in each run.
            std::vector<Rollout> rollouts;
            rollouts.reserve(groupSize);
            for (std::uint32_t i = 0; i < groupSize; ++i) {
                const std::uint32_t diceSeed = seedEngine();
                const std::uint32_t moveSeed = seedEngine();
                rollouts.push_back(playRollout(game, moves, distribution, *policy,
                                              groupOpponent, snapshot, diceSeed, moveSeed));
            }
            writeGroup(output, groupId, start, moves, version, groupOpponent, rollouts);
            if (!output) {
                throw std::runtime_error("Could not write output.");
            }
        }
        output.close();
        if (!output) {
            throw std::runtime_error("Could not finish writing output.");
        }
        std::cout << "Wrote " << positions.size() << " groups of " << groupSize
                  << " rollouts to " << argv[4] << '\n';
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
