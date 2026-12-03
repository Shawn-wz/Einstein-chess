#include "sample.h"

#include <cstddef>
#include <cstdlib>
#include <limits>
#include <ostream>

namespace {

// Encode a legal move as a piece number and a direction in the range 0 to 17.
// Horizontal, vertical, and diagonal moves have offsets 0, 1, and 2.
int actionId(const GameState& game, const Move& move) {
    const int piece = std::abs(game.board[move.from.row][move.from.col]);
    int direction = 0;
    if (move.from.row != move.to.row) {
        direction = move.from.col == move.to.col ? 1 : 2;
    }
    return (piece - 1) * 3 + direction;
}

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

} // namespace

// Write the pre-move board, die, and scored actions as one JSON line to output.
// Require a nonempty list of scored legal moves for this board and die.
void writeTrainingSample(std::ostream& output, std::uint32_t gameId,
                         const GameState& game, int die,
                         const std::vector<ScoredMove>& scores) {
    std::vector<int> legalActions;
    std::vector<int> immediateWinActions;
    for (const ScoredMove& candidate : scores) {
        const int action = actionId(game, candidate.move);
        legalActions.push_back(action);
        if (candidate.winsImmediately) {
            immediateWinActions.push_back(action);
        }
    }

    output << "{\"game_id\":" << gameId << ",\"board\":[";
    for (std::size_t row = 0; row < game.board.size(); ++row) {
        if (row != 0) {
            output << ',';
        }
        writeArray(output, game.board[row].data(), game.board[row].size());
    }
    output << "],\"side\":" << game.currentSide << ",\"die\":" << die
           << ",\"legal_actions\":";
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
