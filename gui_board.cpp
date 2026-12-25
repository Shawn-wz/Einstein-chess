#include "gui_board.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace {
Font sans{}, title{};
constexpr Color LIGHT{246, 234, 207, 255}, DARK{232, 213, 175, 255};
constexpr Color MARK{24, 115, 91, 255}, WARNING{255, 203, 88, 255};
void ring(int x, int y, float radius, float width, Color color, bool dashed = false) {
    const Vector2 center{float(x), float(y)};
    if (!dashed)
        DrawRing(center, radius - width, radius, 0, 360, 64, color);
    else
        for (int i = 0; i < 360; i += 18) DrawRing(center, radius - width, radius, i, i + 11, 5, color);
}
void warning(int x, int y) {
    DrawCircle(x, y, 13, GOLD);
    DrawCircle(x, y, 12, WARNING);
    drawCenteredText("!", x, y, 20, INK, true);
}
} // namespace

void initFonts() {
    std::vector<int> points{
#include "gui_glyphs.inc"
    };
    for (int i = 32; i < 127; ++i)
        if (i != '|') points.push_back(i);
    const char* windows = std::getenv("SystemRoot");
    const std::string fonts = std::string(windows ? windows : "C:/Windows") + "/Fonts/";
    sans = LoadFontEx((fonts + "simhei.ttf").c_str(), 48, points.data(), int(points.size()));
    title = LoadFontEx((fonts + "georgiab.ttf").c_str(), 64, nullptr, 0);
    for (Font* f : {&sans, &title}) {
        if (!f->texture.id) *f = GetFontDefault();
        SetTextureFilter(f->texture, TEXTURE_FILTER_BILINEAR);
    }
}

void freeFonts() {
    for (auto font : {sans, title})
        if (font.texture.id != GetFontDefault().texture.id) UnloadFont(font);
}

Camera2D uiCamera() {
    float scale = std::min(float(GetScreenWidth()) / WIDTH, float(GetScreenHeight()) / HEIGHT);
    return {{(GetScreenWidth() - WIDTH * scale) / 2, (GetScreenHeight() - HEIGHT * scale) / 2}, {}, 0, scale};
}
Vector2 uiMouse() { return GetScreenToWorld2D(GetMousePosition(), uiCamera()); }

void label(const char* text, int x, int y, int size, Color color, bool serif) {
    DrawTextEx(serif ? title : sans, text, {float(x), float(y)}, size, 0, color);
}
void drawCenteredText(const char* text, int x, int y, int size, Color color, bool serif) {
    float w = MeasureTextEx(serif ? title : sans, text, size, 0).x;
    label(text, x - int(w / 2), y - size / 2, size, color, serif);
}
void box(Rectangle r, Color c, float radius) {
    DrawRectangleRounded(r, std::min(1.f, 2 * radius / std::min(r.width, r.height)), 10, c);
}
void drawButton(Rectangle r, const char* text, bool enabled, Color color) {
    bool hover = enabled && CheckCollisionPointRec(uiMouse(), r);
    const bool light = color.r > 200;
    box(r, enabled ? (hover ? ColorBrightness(color, light ? -.07f : .12f) : color) : SOFT);
    drawCenteredText(text, int(r.x + r.width / 2), int(r.y + r.height / 2), 21,
                     !enabled ? Color{141, 149, 141, 255}
                     : light  ? INK
                              : RAYWHITE);
}
void header(const char* section) {
    box({48, 21, 21, 21}, RED_PIECE, 6);
    box({71, 44, 21, 21}, BLUE_PIECE, 6);
    DrawCircle(59, 31, 3, WHITE);
    DrawCircle(78, 51, 2, WHITE);
    DrawCircle(85, 58, 2, WHITE);
    DrawLineEx({74, 31}, {83, 31}, 3, INK);
    DrawLineEx({82, 30}, {82, 40}, 3, INK);
    DrawLineEx({58, 47}, {58, 56}, 3, INK);
    DrawLineEx({57, 55}, {67, 55}, 3, INK);
    label("Einstein Chess", 109, 23, 37, INK, true);
    DrawRectangle(373, 30, 2, 26, EDGE);
    label(section, 395, 31, 23, MUTED);
    DrawRectangle(40, 85, 1020, 2, EDGE);
}
const char* sideName(int side) { return side == RED ? "红方" : "蓝方"; }

void dice(int x, int y, int die) {
    box({float(x - 37), float(y - 34), 74, 74}, {205, 193, 171, 255}, 15);
    box({float(x - 37), float(y - 38), 74, 74}, WHITE, 15);
    if (!die) {
        drawCenteredText("?", x, y, 37, MUTED, true);
        return;
    }
    if (die % 2) DrawCircle(x, y, die == 1 ? 8 : 6, die == 1 ? RED_PIECE : INK);
    for (int sign : {-1, 1}) {
        if (die >= 2) DrawCircle(x + sign * 20, y - sign * 20, 6, INK);
        if (die >= 4) DrawCircle(x + sign * 20, y + sign * 20, 6, INK);
        if (die == 6) DrawCircle(x + sign * 20, y, 6, INK);
    }
}
void disc(int x, int y, int r, int piece) {
    Color team = piece > 0 ? RED_PIECE : BLUE_PIECE;
    DrawCircle(x, y + r * .14f, r * 1.03f, Fade(INK, .16f));
    DrawCircle(x, y + r * .06f, r, ColorBrightness(team, -.28f));
    y -= int(r * .08f);
    DrawCircle(x, y, r, team);
    ring(x, y, r * .84f, 1.3f, Fade(WHITE, .45f));
    drawCenteredText(TextFormat("%d", std::abs(piece)), x, y - 1, int(r * 1.16), WHITE, true);
}
bool sameSquare(Position a, Position b) { return a.row == b.row && a.col == b.col; }
std::optional<Position> squareAt(BoardLayout layout, Vector2 mouse) {
    float x = mouse.x - layout.left, y = mouse.y - layout.top;
    int length = BOARD_SIZE * layout.cellSize;
    if (x < 0 || y < 0 || x >= length || y >= length) return std::nullopt;
    return Position{int(y) / layout.cellSize, int(x) / layout.cellSize};
}

void drawBoard(BoardLayout layout, const Board& board, const std::optional<Position>& selected,
               const std::vector<Move>& moves, const std::optional<Move>& marked,
               const std::optional<Move>& previous) {
    const auto [left, top, s] = layout;
    const int length = s * BOARD_SIZE;
    box({float(left - 10), float(top - 6), float(length + 20), float(length + 21)}, {157, 124, 83, 255}, 16);
    box({float(left - 10), float(top - 10), float(length + 20), float(length + 20)}, {208, 181, 139, 255},
        16);
    const auto hover = squareAt(layout, uiMouse());
    for (int i = 0; i < BOARD_SIZE; ++i) {
        const char* n = TextFormat("%d", i + 1);
        drawCenteredText(n, left + i * s + s / 2, top - 28, 18, MUTED, true);
        drawCenteredText(n, left - 29, top + i * s + s / 2, 18, MUTED, true);
    }
    for (int row = 0; row < BOARD_SIZE; ++row)
        for (int col = 0; col < BOARD_SIZE; ++col) {
            Position at{row, col};
            auto here = [&](Position p) { return sameSquare(at, p); };
            const int x = left + col * s, y = top + row * s, cx = x + s / 2, cy = y + s / 2,
                      piece = board[row][col];
            const bool chosen = selected && here(*selected);
            const bool eligible =
                std::any_of(moves.begin(), moves.end(), [&](Move m) { return here(m.from); });
            const bool target = selected && std::any_of(moves.begin(), moves.end(), [&](Move m) {
                                    return sameSquare(*selected, m.from) && here(m.to);
                                });
            const bool hovered = hover && here(*hover) && (target || eligible);
            DrawRectangle(x, y, s, s,
                          chosen || hovered ? Color{192, 216, 181, 255}
                          : (row + col) % 2 ? DARK
                                            : LIGHT);
            Rectangle tile{float(x), float(y), float(s), float(s)};
            if (previous && (here(previous->from) || here(previous->to))) {
                DrawRectangleRec(tile, Fade(GOLD, .14f));
                DrawCircle(x + 10, y + 10, 4, GOLD);
            }
            if (!piece && row == col && (row == 0 || row == 4)) {
                const Color flag = Fade(row == 0 ? BLUE_PIECE : RED_PIECE, .6f);
                DrawRectangle(x + s * 6 / 10, y + s / 2, s / 24, s * 4 / 10, flag);
                DrawRectangle(x + s * 6 / 10, y + s / 2, s * 3 / 10, s / 5, flag);
            }
            if (piece) disc(cx, cy, s / 3, piece);
            if (chosen) DrawRectangleLinesEx(tile, 3, GREEN);
            if (eligible) ring(cx, cy, s * .43f, 3, MARK, !chosen);
            if (target) {
                if (!piece)
                    DrawCircle(cx, cy, s * .105f, MARK);
                else if (piece * board[selected->row][selected->col] > 0)
                    warning(x + s - 18, y + 18);
                else
                    ring(cx, cy, s * .43f, 4, MARK);
            }
            if (marked && (here(marked->from) || here(marked->to))) {
                DrawRectangleLinesEx({tile.x + 4, tile.y + 4, tile.width - 8, tile.height - 8}, 4, GOLD);
                if (here(marked->to)) DrawCircle(x + s - 12, y + s - 12, 6, GOLD);
            }
        }
}
void boardLegend() {
    ring(92, 709, 12, 2, MARK, true);
    label("可选棋子", 113, 698, 20, MUTED);
    DrawCircle(245, 709, 6, MARK);
    label("可落子", 261, 698, 20, MUTED);
    ring(372, 709, 11, 3, MARK);
    label("吃对方", 392, 698, 20, MUTED);
    warning(505, 709);
    label("吃己方", 525, 698, 20, MUTED);
}
