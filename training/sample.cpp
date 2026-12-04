#include "sample.h"

#include <cstddef>
#include <limits>
#include <ostream>

namespace {

// Write count integers from values as a JSON array to output.
void writeArray(std::ostream& output, const int* values, std::size_t count) {
    output << '[';
    for (std::size_t index = 0; index < count; ++index) {
        if (index != 0) {
            output << ',';
        }
        output << values[index];
    }
    output << ']';
}

// Write a JSON record's shared fields and leave its object open.
void writeSamplePosition(std::ostream& output, std::uint32_t gameId,
                         const GameState& game) {
    output << "{\"game_id\":" << gameId << ",\"board\":[";
    for (std::size_t row = 0; row < game.board.size(); ++row) {
        if (row != 0) {
            output << ',';
        }
        writeArray(output, game.board[row].data(), game.board[row].size());
    }
    output << "],\"side\":" << game.currentSide;
}

} // namespace

// Write the pre-move board, die, and scored actions as one JSON line to output.
// Require a nonempty list of scored legal moves for this board and die.
void writeTrainingSample(std::ostream& output, std::uint32_t gameId,
                         const GameState& game, int die,
                         const std::vector<ScoredMove>& scores) {
    std::vector<int> legalActions;
    std::vector<int> immediateWinActions;
    for (const ScoredMove& candidate : scores) {
        const int action = getMoveActionId(game, candidate.move);
        legalActions.push_back(action);
        if (candidate.winsImmediately) {
            immediateWinActions.push_back(action);
        }
    }

    writeSamplePosition(output, gameId, game);
    output << ",\"die\":" << die << ",\"legal_actions\":";
    writeArray(output, legalActions.data(), legalActions.size());

    // Preserve fractional scores in the same order as the legal action IDs.
    output << ",\"action_scores\":[";
    const auto previousPrecision =
        output.precision(std::numeric_limits<double>::max_digits10);
    for (std::size_t index = 0; index < scores.size(); ++index) {
        if (index != 0) {
            output << ',';
        }
        output << scores[index].score;
    }
    output.precision(previousPrecision);
    output << "],\"immediate_win_actions\":";
    writeArray(output, immediateWinActions.data(), immediateWinActions.size());
    output << "}\n";
}

// Write a pre-roll training record after its game reaches a terminal state.
void writeValueSample(std::ostream& output, std::uint32_t gameId,
                      const GameState& game, int winner) {
    writeSamplePosition(output, gameId, game);
    output << ",\"winner\":" << winner << "}\n";
}
