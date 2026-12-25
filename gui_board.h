#pragma once

#include <raylib.h>
#undef RED
#undef BLUE
#undef GREEN
#undef GOLD
#include "game.h"

#include <optional>
#include <vector>

inline constexpr Color BACKGROUND{248, 246, 239, 255}, INK{32, 54, 50, 255}, MUTED{87, 105, 97, 255};
inline constexpr Color RED_PIECE{198, 66, 54, 255}, BLUE_PIECE{36, 98, 162, 255};
inline constexpr Color GREEN{21, 92, 77, 255}, TINT{219, 234, 222, 255}, EDGE{219, 221, 208, 255};
inline constexpr Color GOLD{170, 96, 10, 255}, SOFT{238, 237, 228, 255};

using Board = decltype(GameState::board);
struct BoardLayout {
    int left, top, cellSize;
};
inline constexpr int WIDTH = 1100, HEIGHT = 760;
inline constexpr BoardLayout GAME_BOARD{76, 135, 104};
inline constexpr int PANEL = 666, PANEL_WIDTH = 380;
inline constexpr Rectangle BACK{932, 20, 118, 44};

void initFonts();
void freeFonts();
Vector2 uiMouse();
Camera2D uiCamera();
void label(const char* text, int x, int y, int size, Color color = INK, bool serif = false);
void drawCenteredText(const char* text, int x, int y, int size, Color color, bool serif = false);
void box(Rectangle rect, Color color, float radius = 10);
void drawButton(Rectangle bounds, const char* text, bool enabled = true, Color color = GREEN);
void header(const char* section);
void dice(int x, int y, int die);
void disc(int x, int y, int radius, int piece);
const char* sideName(int side);
bool sameSquare(Position a, Position b);
std::optional<Position> squareAt(BoardLayout layout, Vector2 mouse);
void drawBoard(BoardLayout layout, const Board& board, const std::optional<Position>& selected = std::nullopt,
               const std::vector<Move>& moves = {}, const std::optional<Move>& markedMove = std::nullopt,
               const std::optional<Move>& previous = std::nullopt);
void boardLegend();
