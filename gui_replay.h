#pragma once

#include <cstddef>

#include "gui_board.h"
#include "local_game.h"

// Handle a replay button click. Keep step between zero and game.history.size().
// Return true for Back, or false to stay in the replay. Only step may change.
bool clickReplay(const LocalGame& game, std::size_t& step, Vector2 mouse);

// Draw the recorded position at step and the corresponding move and dice to the window.
// Step zero shows the opening. The final step shows game.state.
void drawReplay(const LocalGame& game, std::size_t step, BoardLayout board);
