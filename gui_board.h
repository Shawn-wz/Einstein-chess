#pragma once

#include <raylib.h>

// Use the game engine's side IDs in place of raylib's color macros.
#undef RED
#undef BLUE
#include "game.h"

#include <optional>
#include <vector>

inline constexpr Color BACKGROUND{244, 240, 231, 255};
inline constexpr Color INK{33, 41, 50, 255};
inline constexpr Color MUTED{89, 94, 100, 255};
inline constexpr Color RED_PIECE{163, 53, 58, 255};
inline constexpr Color BLUE_PIECE{40, 83, 139, 255};

using Board = decltype(GameState::board);

struct BoardLayout {
    int left;
    int top;
    int cellSize;
};

// Compare two squares. Return true when both coordinates match.
bool sameSquare(Position first, Position second);

// Translate a window position to a zero-based board square.
// Return std::nullopt outside the layout, including its right and bottom edges.
std::optional<Position> squareAt(BoardLayout layout, Vector2 mouse);

// Draw a label centered on the given window coordinates.
void drawCenteredText(const char* label, int x, int y, int size, Color color);

// Draw a button in the window and dim it when its action is unavailable.
void drawButton(Rectangle bounds, const char* label, bool enabled = true,
                Color color = INK);

// Draw the board and pieces at the given layout in the window.
// Outline eligible pieces from moves and fill the selected piece's legal targets.
// Outline both endpoints of markedMove when showing a hint or replay step.
void drawBoard(BoardLayout layout, const Board& board,
               const std::optional<Position>& selected = std::nullopt,
               const std::vector<Move>& moves = {},
               const std::optional<Move>& markedMove = std::nullopt);
