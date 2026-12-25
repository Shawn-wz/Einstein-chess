#include "local_game.h"

#include <algorithm>
#include <iterator>
#include <numeric>
#include <utility>

#include "ai.h"

namespace {

constexpr int SEARCH_DEPTH = 3;

// Apply a legal move and append its pre-move snapshot to game.history.
// Update the board and piece positions, clear game.die, and pass the turn if play continues.
void commitMove(LocalGame& game, const Move& move) {
    TurnRecord turn{game.state, move, game.die, std::nullopt};
    if (game.state.currentSide == game.state.playerSide) {
        // Save the engine after the roll so undo can reuse that roll and resume the same sequence.
        turn.randomEngine = game.randomEngine;
    }
    game.history.push_back(std::move(turn));
    applyMove(game.state, move);
    game.die = 0;
    if (!hasWon(game.state)) {
        game.state.currentSide = -game.state.currentSide;
    }
}

} // namespace

// Set up the player's opening and shuffle the computer's opening.
// Return a game with red to move and the engine state after shuffling.
// Supply a valid side ID and an opening containing each piece number once.
LocalGame createLocalGame(int playerSide, const OpeningOrder& playerOpening,
                          std::mt19937 randomEngine) {
    OpeningOrder computerOpening;
    std::iota(computerOpening.begin(), computerOpening.end(), 1);
    std::shuffle(computerOpening.begin(), computerOpening.end(), randomEngine);

    const OpeningOrder& redOpening = playerSide == RED ? playerOpening : computerOpening;
    const OpeningOrder& blueOpening = playerSide == BLUE ? playerOpening : computerOpening;
    return {createGame(playerSide, redOpening, blueOpening), 0, {}, randomEngine};
}

// Get the current turn's dice roll.
// Return 0 at game over. Otherwise, advance game.randomEngine and fill game.die
// only if the turn has no pending roll, then return game.die.
int rollLocalDie(LocalGame& game) {
    if (hasWon(game.state)) {
        return 0;
    }
    if (game.die == 0) {
        std::uniform_int_distribution<int> roll(1, PIECES_PER_SIDE);
        game.die = roll(game.randomEngine);
    }
    return game.die;
}

// Check and apply a player's move for the pending roll.
// Return true after updating game.state and game.history and clearing game.die.
// Return false with game unchanged if the turn or move is invalid.
static bool playCheckedMove(LocalGame& game, const Move& move, bool player) {
    if ((game.state.currentSide == game.state.playerSide) != player || hasWon(game.state)) {
        return false;
    }
    const auto moves = getLegalMoves(game.state, game.die);
    const bool legal = std::any_of(moves.begin(), moves.end(), [&](const Move& candidate) {
        return move.from.row == candidate.from.row && move.from.col == candidate.from.col &&
               move.to.row == candidate.to.row && move.to.col == candidate.to.col;
    });
    if (!legal) {
        return false;
    }
    commitMove(game, move);
    return true;
}

bool playPlayerMove(LocalGame& game, const Move& move) {
    return playCheckedMove(game, move, true);
}

bool playComputerMove(LocalGame& game, const Move& move) {
    return playCheckedMove(game, move, false);
}

// Choose the move used by the local computer and the hint.
// Score the nonempty legal list from the moving side's perspective at depth 3.
Move chooseLocalMove(const GameState& game, const std::vector<Move>& moves) {
    return chooseSearchMove(scoreSearchMoves(game, moves, SEARCH_DEPTH));
}

// Roll if needed, choose a move, and finish the computer's turn.
// Update game.state and game.history and clear game.die. Advance the engine only
// when rolling.
// Return the move played, or std::nullopt with game unchanged if play is finished
// or it is the player's turn.
std::optional<Move> playComputerTurn(LocalGame& game) {
    if (game.state.currentSide == game.state.playerSide || rollLocalDie(game) == 0) {
        return std::nullopt;
    }
    const auto moves = getLegalMoves(game.state, game.die);
    const Move move = chooseLocalMove(game.state, moves);
    commitMove(game, move);
    return move;
}

// Undo the latest player move and any later moves.
// Return true after restoring game.state, game.die, and game.randomEngine and
// trimming game.history. Return false with game unchanged if no player move exists.
bool undoLocalMove(LocalGame& game) {
    auto& history = game.history;
    const auto turn = std::find_if(history.rbegin(), history.rend(), [](const TurnRecord& record) {
        return record.randomEngine.has_value();
    });
    if (turn == history.rend()) {
        return false;
    }

    game.state = std::move(turn->before);
    game.die = turn->die;
    game.randomEngine = *turn->randomEngine;
    // base() points past the player move in forward order, so step back to erase it too.
    history.erase(std::prev(turn.base()), history.end());
    return true;
}
