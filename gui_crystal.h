#pragma once
#include "gui_board.h"

namespace crystal {
bool init(const char* digitFont);
void shutdown();
bool available();
void controls();
// Consume camera gestures, forwarding only stationary board clicks on release.
bool processInput(Vector2 mouse, bool pressed, bool hasBoard);
void animate(const Board& before, Move move);
void stopAnimation();
Vector2 project(BoardLayout layout, Position square, float elevation = 0);
std::optional<Position> pick(BoardLayout layout, const Board& board, Vector2 mouse);
void draw(BoardLayout layout, const Board& board, const std::optional<Position>& selected,
          const std::vector<Move>& moves, const std::optional<Move>& marked,
          const std::optional<Move>& previous);
} // namespace crystal
