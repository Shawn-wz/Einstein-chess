#include "gui_board.h"
#include "gui_crystal.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace {
struct Typeface {
    Font body{}, button{}, heading{};
};
Typeface latin, han;
bool chinese = false;
const Typeface& type() { return chinese ? han : latin; }

Font loadFace(const std::string& directory, const char* file, const char* fallback, int size,
              const std::vector<int>& codes) {
    auto path = directory + file;
    if (!FileExists(path.c_str())) path = directory + fallback;
    Font face = LoadFontEx(path.c_str(), size, codes.data(), int(codes.size()));
    if (!face.texture.id || face.texture.id == GetFontDefault().texture.id) return GetFontDefault();
    SetTextureFilter(face.texture, TEXTURE_FILTER_BILINEAR);
    return face;
}

// Align the visual center of a capital or a Chinese character with the UI row.
void textLine(Font face, const char* text, float x, float cy, float size, Color color, float spacing = 0,
              bool centered = false, float maxWidth = 0) {
    float width = MeasureTextEx(face, text, size, spacing).x;
    if (maxWidth > 0 && width > maxWidth) {
        size *= maxWidth / width;
        spacing *= maxWidth / width;
        width = maxWidth;
    }
    const bool cjk = static_cast<unsigned char>(text[0]) >= 0xe0;
    const auto ref = GetGlyphInfo(face, cjk ? 0x4e2d : 'H');
    const float mid = (ref.offsetY + ref.image.height * .5f) * size / face.baseSize;
    DrawTextEx(face, text, {centered ? x - width * .5f : x, cy - mid}, size, spacing, color);
}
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
    drawCenteredText("!", x, y, 20, BACKGROUND, true);
}
} // namespace

const char* tr(const char* english, const char* zh) { return chinese ? zh : english; }
void toggleLanguage() { chinese = !chinese; }
void setChinese(bool enabled) { chinese = enabled; }
bool isChinese() { return chinese; }

void initFonts() {
    std::vector<int> ascii;
    for (int i = 32; i < 127; ++i) ascii.push_back(i);
    // The title face, Baskerville, has no middle dot or minus sign; use bullet and ASCII hyphen instead.
    ascii.insert(ascii.end(), {0x2022, 0xd7});
    std::vector<int> points{
#include "gui_glyphs.inc"
    };
    points.insert(points.end(), ascii.begin(), ascii.begin() + 95);
    const char* windows = std::getenv("SystemRoot");
    const std::string fonts = std::string(windows ? windows : "C:/Windows") + "/Fonts/";
    crystal::init((fonts + "timesbd.ttf").c_str());
    latin.body = loadFace(fonts, "BASKVILL.TTF", "georgia.ttf", 40, ascii);
    latin.button = loadFace(fonts, "BASKVILL.TTF", "georgia.ttf", 42, ascii);
    latin.heading = loadFace(fonts, "BASKVILL.TTF", "georgia.ttf", 74, ascii);
    han.body = loadFace(fonts, "STZHONGS.TTF", "simhei.ttf", 38, points);
    han.button = loadFace(fonts, "STZHONGS.TTF", "simhei.ttf", 38, points);
    han.heading = loadFace(fonts, "STZHONGS.TTF", "simhei.ttf", 66, points);
}

void freeFonts() {
    crystal::shutdown();
    for (auto set : {latin, han})
        for (auto font : {set.body, set.button, set.heading})
            if (font.texture.id != GetFontDefault().texture.id) UnloadFont(font);
}

Camera2D uiCamera() {
    float scale = std::min(float(GetScreenWidth()) / WIDTH, float(GetScreenHeight()) / HEIGHT);
    return {{(GetScreenWidth() - WIDTH * scale) / 2, (GetScreenHeight() - HEIGHT * scale) / 2}, {}, 0, scale};
}
Vector2 uiMouse() { return GetScreenToWorld2D(GetMousePosition(), uiCamera()); }

void label(const char* text, int x, int y, int size, Color color, bool numeric) {
    const bool heading = size >= 26;
    const Font face = numeric ? latin.button : heading ? type().heading : type().body;
    const float spacing = heading && chinese ? 1.6f : 0.f;
    const float height = size * (chinese && !numeric ? 1.f : heading ? 1.13f : 1.09f);
    textLine(face, text, x, y + size * .5f, height, color, spacing, false,
             x >= PANEL ? PANEL + PANEL_WIDTH - x : 0);
}

float labelWidth(const char* text, int size, bool numeric) {
    const bool heading = size >= 26;
    const Font face = numeric ? latin.button : heading ? type().heading : type().body;
    const float spacing = heading && chinese && !numeric ? 1.6f : 0.f;
    const float height = size * (chinese && !numeric ? 1.f : heading ? 1.13f : 1.09f);
    return MeasureTextEx(face, text, height, spacing).x;
}

void drawRightText(const char* text, int right, int y, int size, Color color, bool numeric) {
    const bool heading = size >= 26;
    const Font face = numeric ? latin.button : heading ? type().heading : type().body;
    const float spacing = heading && chinese && !numeric ? 1.6f : 0.f;
    const float height = size * (chinese && !numeric ? 1.f : heading ? 1.13f : 1.09f);
    const float width = MeasureTextEx(face, text, height, spacing).x;
    textLine(face, text, right - width, y + size * .5f, height, color, spacing);
}

void drawCenteredText(const char* text, int x, int y, int size, Color color, bool numeric) {
    const bool heading = size >= 26;
    const Font face = numeric ? latin.button : heading ? type().heading : type().body;
    const float spacing = heading && chinese && !numeric ? 3.f : 0.f;
    const float height = size * (chinese && !numeric ? 1.f : heading ? 1.16f : 1.07f);
    textLine(face, text, x, y, height, color, spacing, true, x == PANEL + PANEL_WIDTH / 2 ? PANEL_WIDTH : 0);
}

void drawLanguageSwitch(Rectangle bounds) {
    const float cx = bounds.x + bounds.width / 2, cy = bounds.y + bounds.height / 2;
    const bool hover = CheckCollisionPointRec(uiMouse(), bounds);
    if (hover) SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
    const bool right = uiMouse().x >= cx + 6;
    textLine(latin.button, "English", cx - 38, cy, 20,
             !chinese          ? GOLD
             : hover && !right ? INK
                               : MUTED,
             .2f, true);
    DrawRectangle(int(cx + 6), int(cy - 8), 1, 16, EDGE);
    textLine(han.body, "中文", cx + 48, cy, 18, chinese ? GOLD : hover && right ? INK : MUTED, 1, true);
}

void box(Rectangle r, Color c, float radius) {
    DrawRectangleRounded(r, std::min(1.f, 2 * radius / std::min(r.width, r.height)), 10, c);
}
void fillPolygon(const Vector2* points, int count, Color color) {
    if (count < 3) return;
    double twiceArea = 0;
    for (int i = 0; i < count; ++i) {
        const Vector2& a = points[i];
        const Vector2& b = points[(i + 1) % count];
        twiceArea += double(a.x) * b.y - double(b.x) * a.y;
    }
    std::vector<Vector2> ordered(points, points + count);
    if (twiceArea > 0) std::reverse(ordered.begin(), ordered.end());
    DrawTriangleFan(ordered.data(), count, color);
}
void drawButton(Rectangle r, const char* text, bool enabled, Color color) {
    const bool hover = enabled && CheckCollisionPointRec(uiMouse(), r);
    if (hover) SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
    const bool primary = ColorIsEqual(color, GOLD);
    Color fill = enabled ? color : Color{21, 32, 40, 255};
    if (hover) fill = ColorBrightness(fill, .12f);
    box(r, enabled ? ColorBrightness(fill, primary ? .33f : .13f) : EDGE, 8);
    box({r.x + 1, r.y + 1, r.width - 2, r.height - 2}, fill, 7);
    if (primary && enabled) {
        box({r.x + 4, r.y + 4, r.width - 8, r.height - 8}, {174, 134, 76, 255}, 5);
        box({r.x + 5, r.y + 5, r.width - 10, r.height - 10}, fill, 4);
    }
    // Mid-bright fills such as coral and sky read better with dark lettering.
    const bool light = fill.r * .3f + fill.g * .59f + fill.b * .11f > 110;
    const float size = r.height < 46 ? 20 : 23;
    textLine(type().button, text, r.x + r.width / 2, r.y + r.height / 2, chinese ? size * .91f : size,
             !enabled ? Color{128, 145, 152, 255}
             : light  ? BACKGROUND
                      : INK,
             chinese ? .8f : .18f, true, r.width - 16);
}
void drawOption(Rectangle r, const char* text, bool selected, bool enabled) {
    const bool hover = enabled && CheckCollisionPointRec(uiMouse(), r);
    if (hover) SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
    Color fill = !enabled ? Color{21, 32, 40, 255} : selected ? TINT : SOFT;
    if (hover) fill = ColorBrightness(fill, .12f);
    box(r, enabled ? (selected ? GOLD : EDGE) : EDGE, 8);
    const float inset = selected && enabled ? 2 : 1;
    box({r.x + inset, r.y + inset, r.width - 2 * inset, r.height - 2 * inset}, fill, 7);
    const bool light = fill.r * .3f + fill.g * .59f + fill.b * .11f > 110;
    const float size = r.height < 46 ? 20 : 23;
    textLine(type().button, text, r.x + r.width / 2, r.y + r.height / 2, chinese ? size * .91f : size,
             !enabled ? Color{128, 145, 152, 255}
             : light  ? BACKGROUND
                      : INK,
             chinese ? .8f : .18f, true, r.width - 16);
}
void header(const char* section) {
    const Vector2 v[] = {{63, 17}, {85, 30}, {85, 55}, {63, 68}, {41, 55}, {41, 30}, {63, 17}};
    for (int i = 0; i < 6; ++i) DrawLineEx(v[i], v[i + 1], 1.6f, GOLD);
    for (int i : {1, 3, 5}) DrawLineEx(v[i], {63, 43}, 1.6f, GOLD);
    for (int sign : {-1, 1}) {
        DrawLineEx({63, 56}, {63.f + sign * 22, 43}, 1.3f, GOLD);
        DrawLineEx({63.f + sign * 11, 36}, {63.f + sign * 11, 62}, 1.3f, GOLD);
    }
    DrawPoly({63, 30}, 4, 5, 0, GOLD);
    textLine(latin.heading, "EINSTEIN", 179, 32, 31, INK, 2.f, true);
    textLine(latin.button, "CHESS", 179, 58, 15, GOLD, 5.f, true);
    DrawRectangle(272, 29, 1, 28, EDGE);
    textLine(type().body, section, 290, 42, chinese ? 18 : 20, MUTED, .3f, false, 170);
    DrawRectangle(40, 84, 1006, 1, EDGE);
}
const char* sideName(int side) { return side == RED ? tr("Red", "红方") : tr("Blue", "蓝方"); }

void dice(int x, int y, int die) {
    // Rotate a six-face die. The actual roll always faces the player at rest.
    static int lastDie = 0;
    static double started = 0;
    if (die != lastDie) {
        lastDie = die;
        started = GetTime();
    }
    float spin = die ? powf(std::max(0.f, 1 - float(GetTime() - started) / .39f), 2) : 0.f;
    float a = -.48f + spin * 2 * PI, b = .39f + spin * 2 * PI;
    auto rotate = [=](Vector3 p) {
        float u = cosf(a) * p.x + sinf(a) * p.z, w = cosf(a) * p.z - sinf(a) * p.x;
        return Vector3{u, cosf(b) * p.y - sinf(b) * w, sinf(b) * p.y + cosf(b) * w};
    };
    ring(x, y, 57, 1, Fade(GOLD, .55f));
    ring(x, y, 53, 1, Fade(GOLD, .6f), true);
    for (int i : {-1, 1}) {
        DrawPoly({x + 57.f * i, float(y)}, 4, 4, 0, GOLD);
        DrawPoly({float(x), y + 57.f * i}, 4, 4, 0, GOLD);
    }
    const int front = die ? die : 5;
    const int side = front == 1 || front == 6 ? 2 : 1;
    const int top = 6 - side - std::min(front, 7 - front);
    auto face = [&](Vector3 normal, Vector3 horizontal, int number) {
        const auto n = rotate(normal);
        if (n.z <= 0) return;
        const auto u = rotate(horizontal);
        const Vector3 v{n.y * u.z - n.z * u.y, n.z * u.x - n.x * u.z, n.x * u.y - n.y * u.x};
        auto point = [=](float s, float t) {
            const float px = n.x + s * u.x + t * v.x, py = n.y + s * u.y + t * v.y;
            return Vector2{x + 26 * (px + .13f * py), y - 26 * (py - .13f * px)};
        };
        const Color ivory = ColorBrightness({255, 243, 215, 255}, -.11f + .13f * n.y - .09f * n.x);
        auto oval = [&](float cx, float cy, float size, float radius, Color c) {
            Vector2 poly[26] = {point(cx, cy)};
            for (int i = 0; i < 24; ++i) {
                float angle = (i / 6 + (i % 6) / 5.f) * PI / 2;
                float dx = (i < 6 || i >= 18 ? 1 : -1) * (size - radius);
                float dy = (i < 12 ? 1 : -1) * (size - radius);
                poly[i + 1] = point(cx + dx + radius * cosf(angle), cy + dy + radius * sinf(angle));
            }
            poly[25] = poly[1];
            DrawTriangleFan(poly, 26, c);
        };
        oval(0, 0, 1, .18f, ColorBrightness(ivory, .24f));
        oval(0, 0, .975f, .16f, ivory);
        if (!number) {
            drawCenteredText("?", int(point(0, 0).x), int(point(0, 0).y), 30, BACKGROUND, true);
            return;
        }
        const Color dot{52, 38, 31, 255};
        if (number % 2) oval(0, 0, .16f, .16f, number == 1 ? RED_PIECE : dot);
        for (float s : {-.52f, .52f}) {
            if (number >= 2) oval(s, s, .139f, .139f, dot);
            if (number >= 4) oval(s, -s, .139f, .139f, dot);
            if (number == 6) oval(s, 0, .139f, .139f, dot);
        }
    };
    for (float s : {-1.f, 1.f}) {
        face({0, 0, s}, {s, 0, 0}, s > 0 ? die : 7 - front);
        face({s, 0, 0}, {0, 0, -s}, s > 0 ? side : 7 - side);
        face({0, s, 0}, {1, 0, 0}, s > 0 ? top : 7 - top);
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
std::optional<Position> squareAt(BoardLayout layout, const Board& board, Vector2 mouse) {
    if (crystal::available()) return crystal::pick(layout, board, mouse);
    float x = mouse.x - layout.left, y = mouse.y - layout.top;
    int length = BOARD_SIZE * layout.cellSize;
    if (x < 0 || y < 0 || x >= length || y >= length) return std::nullopt;
    return Position{int(y) / layout.cellSize, int(x) / layout.cellSize};
}

void drawBoard(BoardLayout layout, const Board& board, const std::optional<Position>& selected,
               const std::vector<Move>& moves, const std::optional<Move>& marked,
               const std::optional<Move>& previous) {
    if (crystal::available()) {
        crystal::draw(layout, board, selected, moves, marked, previous);
        return;
    }
    const auto [left, top, s] = layout;
    const int length = s * BOARD_SIZE;
    box({float(left - 10), float(top - 6), float(length + 20), float(length + 21)}, {157, 124, 83, 255}, 16);
    box({float(left - 10), float(top - 10), float(length + 20), float(length + 20)}, {208, 181, 139, 255}, 16);
    const auto hover = squareAt(layout, board, uiMouse());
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
            const bool eligible = std::any_of(moves.begin(), moves.end(), [&](Move m) { return here(m.from); });
            const bool target = selected && std::any_of(moves.begin(), moves.end(), [&](Move m) {
                                    return sameSquare(*selected, m.from) && here(m.to);
                                });
            const bool hovered = hover && here(*hover) && (target || eligible);
            if (hovered) SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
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
    ring(92, 709, 12, 2, GOLD, true);
    label(tr("Eligible", "可选棋子"), 113, 698, 20, MUTED);
    DrawPoly({245, 709}, 4, 9, 0, GOLD);
    label(tr("Move", "可落子"), 261, 698, 20, MUTED);
    DrawRectangleLinesEx({361, 698, 22, 22}, 2, GOLD);
    label(tr("Capture", "吃对方"), 392, 698, 20, MUTED);
    DrawCircle(505, 709, 11, RED_PIECE);
    drawCenteredText("!", 505, 709, 18, INK, true);
    label(tr("Self-capture", "吃己方"), 525, 698, 20, MUTED);
}
