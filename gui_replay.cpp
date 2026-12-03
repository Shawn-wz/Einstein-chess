#include "gui_replay.h"

namespace {

constexpr int PANEL_LEFT = 512;
constexpr Rectangle PREVIOUS{PANEL_LEFT, 270, 192, 44};
constexpr Rectangle NEXT{PANEL_LEFT, 330, 192, 44};
constexpr Rectangle BACK{PANEL_LEFT, 456, 192, 44};

} // namespace

// Move through the recorded steps in response to a click.
// Update step only for an enabled navigation button and return true for Back.
bool clickReplay(const LocalGame& game, std::size_t& step, Vector2 mouse) {
    if (CheckCollisionPointRec(mouse, BACK)) {
        return true;
    }
    if (step > 0 && CheckCollisionPointRec(mouse, PREVIOUS)) {
        --step;
    } else if (step < game.history.size() && CheckCollisionPointRec(mouse, NEXT)) {
        ++step;
    }
    return false;
}

// Display the board after step moves, with the last mover's dice and coordinates.
// Use the next record's pre-move board when more recorded moves follow.
void drawReplay(const LocalGame& game, std::size_t step, BoardLayout board) {
    const auto& history = game.history;
    const bool lastStep = step == history.size();
    const auto& position = lastStep ? game.state : history[step].before;
    std::optional<Move> lastMove;

    DrawText("Replay", board.left, 32, 32, INK);
    DrawText(TextFormat("Step %zu / %zu", step, history.size()), PANEL_LEFT, 100, 24, INK);
    if (step == 0) {
        DrawText(history.empty() ? "No moves recorded" : "Starting board", PANEL_LEFT, 138, 19, MUTED);
    } else {
        const TurnRecord& turn = history[step - 1];
        lastMove = turn.move;
        DrawText(TextFormat("%s rolled %d", turn.before.currentSide == RED ? "Red" : "Blue", turn.die),
                 PANEL_LEFT, 138, 20, INK);
        DrawText(TextFormat("(%d, %d) -> (%d, %d)", turn.move.from.col + 1, turn.move.from.row + 1,
                            turn.move.to.col + 1, turn.move.to.row + 1), PANEL_LEFT, 166, 18, MUTED);
    }
    if (lastStep && hasWon(game.state)) {
        const bool red = game.state.currentSide == RED;
        DrawText(red ? "Red wins" : "Blue wins", PANEL_LEFT, 208, 22, red ? RED_PIECE : BLUE_PIECE);
    }

    drawBoard(board, position.board, std::nullopt, {}, lastMove);
    drawButton(PREVIOUS, "Previous", step > 0);
    drawButton(NEXT, "Next", !lastStep);
    drawButton(BACK, "Back");
}
