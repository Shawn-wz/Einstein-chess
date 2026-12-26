#pragma once

#include <raylib.h>
#undef RED
#undef BLUE
#undef GREEN
#undef GOLD
#include "game.h"

#include <optional>
#include <vector>

inline constexpr Color BACKGROUND{7, 14, 20, 255}, INK{249, 238, 215, 255}, MUTED{175, 192, 198, 255};
inline constexpr Color RED_PIECE{234, 82, 91, 255}, BLUE_PIECE{63, 157, 239, 255};
inline constexpr Color GREEN{111, 214, 182, 255}, TINT{44, 68, 75, 255}, EDGE{61, 78, 83, 255};
inline constexpr Color GOLD{231, 194, 130, 255}, SOFT{26, 41, 50, 255};
// Semantic accents: AMBER warns about risks and mistakes, DANGER marks destructive actions.
inline constexpr Color AMBER{245, 170, 92, 255}, DANGER{116, 38, 46, 255};

using Board = decltype(GameState::board);
struct BoardLayout {
    int left, top, cellSize;
};
inline constexpr int WIDTH = 1100, HEIGHT = 760;
inline constexpr BoardLayout GAME_BOARD{76, 135, 104};
inline constexpr int PANEL = 666, PANEL_WIDTH = 380;
inline constexpr Rectangle BACK{932, 20, 118, 44};

const char* tr(const char* english, const char* chinese);
void toggleLanguage();
void setChinese(bool enabled);
bool isChinese();
void drawLanguageSwitch(Rectangle bounds);
void initFonts();
void freeFonts();
Vector2 uiMouse();
Camera2D uiCamera();
void label(const char* text, int x, int y, int size, Color color = INK, bool numeric = false);
float labelWidth(const char* text, int size, bool numeric = false);
void drawRightText(const char* text, int right, int y, int size, Color color = INK, bool numeric = false);
void drawCenteredText(const char* text, int x, int y, int size, Color color, bool numeric = false);
void box(Rectangle rect, Color color, float radius = 10);
// Fill a convex polygon. Vertices are reordered to the counter-clockwise screen
// winding that raylib's 2D triangle batch renders.
void fillPolygon(const Vector2* points, int count, Color color);
void drawButton(Rectangle bounds, const char* text, bool enabled = true, Color color = GOLD);
// Draw a selection toggle: the selected style uses a gold outline instead of a
// gold fill so it never competes with the page's primary action button.
void drawOption(Rectangle bounds, const char* text, bool selected, bool enabled = true);
void header(const char* section);
void dice(int x, int y, int die);
void disc(int x, int y, int radius, int piece);
const char* sideName(int side);
bool sameSquare(Position a, Position b);
std::optional<Position> squareAt(BoardLayout layout, const Board& board, Vector2 mouse);
void drawBoard(BoardLayout layout, const Board& board, const std::optional<Position>& selected = std::nullopt,
               const std::vector<Move>& moves = {}, const std::optional<Move>& markedMove = std::nullopt,
               const std::optional<Move>& previous = std::nullopt);
void boardLegend();
