#include "gui_help.h"
#include "gui_audio.h"

#include <raymath.h>

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

namespace {
constexpr Rectangle SOUND_TOGGLE{596, 660, 240, 46};
constexpr Color TILE_LIGHT{246, 234, 207, 255}, TILE_DARK{232, 213, 175, 255};
constexpr int TEXT_WIDTH = 436;

struct Shortcut {
    const char* key;
    const char* english;
    const char* chinese;
};
constexpr Shortcut SHORTCUTS[] = {
    {"Space", "Roll the die", "掷骰子"},
    {"H", "Hint", "提示"},
    {"Ctrl+Z", "Undo", "悔棋"},
    {"1-6", "Pick an analysis move or trial roll", "选择分析候选或试走骰点"},
    {"A", "Toggle the analysis tab", "切换走法分析"},
    {"V", "Top / angled view", "俯视 / 斜视"},
    {"R", "Reset the view", "复位视角"},
    {"Drag", "Rotate the board", "拖动旋转棋盘"},
    {"Wheel", "Zoom the board", "滚轮缩放棋盘"},
    {"F2", "English / Chinese", "中英文切换"},
    {"F11", "Full screen", "全屏"},
    {"M", "Sound on / off", "声音开关"},
    {"F1 / ?", "This page", "打开本页"},
    {"Esc", "Back", "返回"},
};

// Read the UTF-8 byte length implied by a leading byte.
std::size_t charLength(unsigned char lead) {
    if (lead < 0x80) return 1;
    if (lead >= 0xF0) return 4;
    if (lead >= 0xE0) return 3;
    if (lead >= 0xC0) return 2;
    return 1;
}

// Draw wrapped text with label(), breaking Latin lines at spaces and CJK lines anywhere.
void paragraph(const char* text, int x, int y, int size, int maxWidth, int lineHeight, Color color,
               int maxLines) {
    const std::size_t length = std::strlen(text);
    std::vector<std::string> lines;
    std::string line;
    for (std::size_t i = 0; i < length;) {
        const std::size_t step = std::min<std::size_t>(charLength(static_cast<unsigned char>(text[i])), length - i);
        const std::string ch(text + i, step);
        const std::string candidate = line + ch;
        if (!line.empty() && ch != " " && labelWidth(candidate.c_str(), size) > maxWidth) {
            const auto breakAt = line.rfind(' ');
            if (breakAt != std::string::npos && breakAt > 0) {
                lines.push_back(line.substr(0, breakAt));
                line = line.substr(breakAt + 1) + ch;
            } else {
                lines.push_back(line);
                line = ch;
            }
        } else {
            line = candidate;
        }
        i += step;
    }
    if (!line.empty()) lines.push_back(line);
    for (int i = 0; i < int(lines.size()) && i < maxLines; ++i)
        label(lines[i].c_str(), x, y + i * lineHeight, size, color);
}

// Draw one numbered rule card with its title and wrapped explanation.
void drawRule(int number, const char* title, const char* detail, int y) {
    box({48, float(y), 512, 88}, SOFT, 10);
    DrawRing({74, float(y + 44)}, 15, 17.5f, 0, 360, 32, GOLD);
    drawCenteredText(TextFormat("%d", number), 74, y + 44, 20, GOLD, true);
    label(title, 100, y + 11, 21, INK);
    paragraph(detail, 100, y + 40, 18, TEXT_WIDTH, 22, MUTED, 2);
}

// Draw the 5x5 sample board with goal corners, two pieces, and their three moves.
void drawMiniBoard(int x, int y, int cell) {
    const int span = cell * BOARD_SIZE;
    box({float(x - 7), float(y - 7), float(span + 14), float(span + 14)}, EDGE, 10);
    for (int row = 0; row < BOARD_SIZE; ++row)
        for (int col = 0; col < BOARD_SIZE; ++col)
            DrawRectangle(x + col * cell, y + row * cell, cell, cell, (row + col) % 2 ? TILE_DARK : TILE_LIGHT);
    auto center = [&](int row, int col) {
        return Vector2{float(x + col * cell) + cell * .5f, float(y + row * cell) + cell * .5f};
    };
    auto arrow = [&](Position from, Position to, Color tone) {
        const Vector2 a = center(from.row, from.col), b = center(to.row, to.col);
        const Vector2 d = Vector2Normalize(Vector2Subtract(b, a));
        const Vector2 side{-d.y, d.x};
        const Vector2 start = Vector2Add(a, Vector2Scale(d, cell * .36f));
        const Vector2 tip = Vector2Subtract(b, Vector2Scale(d, cell * .24f));
        const Vector2 base = Vector2Subtract(tip, Vector2Scale(d, 5.5f));
        DrawLineEx(start, base, 2.2f, tone);
        Vector2 head[] = {tip, Vector2Add(base, Vector2Scale(side, 3.6f)),
                          Vector2Subtract(base, Vector2Scale(side, 3.6f))};
        fillPolygon(head, 3, tone);
    };
    const Vector2 blueCorner = center(0, 0), redCorner = center(4, 4);
    DrawRectangleLinesEx({float(x) + 1.5f, float(y) + 1.5f, cell - 3.f, cell - 3.f}, 2.f, BLUE_PIECE);
    DrawPoly(blueCorner, 4, cell * .22f, 0, BLUE_PIECE);
    DrawRectangleLinesEx({float(x + cell * 4) + 1.5f, float(y + cell * 4) + 1.5f, cell - 3.f, cell - 3.f}, 2.f,
                         RED_PIECE);
    DrawPoly(redCorner, 4, cell * .22f, 0, RED_PIECE);
    constexpr Position redPiece{2, 1}, bluePiece{1, 3};
    for (const Position& to : {Position{2, 2}, Position{3, 1}, Position{3, 2}})
        arrow(redPiece, to, GOLD);
    for (const Position& to : {Position{1, 2}, Position{0, 3}, Position{0, 2}})
        arrow(bluePiece, to, BLUE_PIECE);
    const Vector2 rp = center(redPiece.row, redPiece.col), bp = center(bluePiece.row, bluePiece.col);
    disc(int(rp.x), int(rp.y), int(cell * .30f), RED * 3);
    disc(int(bp.x), int(bp.y), int(cell * .30f), BLUE * 5);
}

// Draw the captions beside the sample board.
void drawDiagramNotes() {
    label(tr("Red moves right, down, or right-down.", "红方走：右、下、右下"), 250, 556, 18, MUTED);
    label(tr("Blue moves left, up, or left-up.", "蓝方走：左、上、左上"), 250, 588, 18, MUTED);
    DrawPoly({258, 642}, 4, 7, 0, RED_PIECE);
    label(tr("Red goal: bottom-right (5,5)", "红方目标：右下角 (5,5)"), 274, 632, 18, INK);
    DrawPoly({258, 672}, 4, 7, 0, BLUE_PIECE);
    label(tr("Blue goal: top-left (1,1)", "蓝方目标：左上角 (1,1)"), 274, 662, 18, INK);
}

// Draw the keycap list and the sound toggle button.
void drawControls() {
    label(tr("Controls", "操作"), 596, 100, 30, INK);
    int y = 148;
    for (const auto& shortcut : SHORTCUTS) {
        const float badgeWidth = labelWidth(shortcut.key, 16, true) + 20;
        box({596, float(y), badgeWidth, 28}, EDGE, 7);
        box({597, float(y + 1), badgeWidth - 2, 26}, SOFT, 6);
        drawCenteredText(shortcut.key, int(596 + badgeWidth * .5f), y + 14, 16, INK, true);
        label(tr(shortcut.english, shortcut.chinese), 708, y + 4, 18, MUTED);
        y += 36;
    }
    const bool on = !audio::muted();
    drawOption(SOUND_TOGGLE, on ? tr("Sound: on", "声音：开") : tr("Sound: off", "声音：关"), on);
}

} // namespace

// Draw the full how-to-play page: rules and a diagram on the left, shortcuts on the right.
void drawHelp() {
    header(tr("How to play", "玩法与操作"));
    drawButton(BACK, tr("Back", "返回"), true, SOFT);
    label(tr("Rules", "规则"), 48, 100, 30, INK);
    constexpr int cardTop = 148, cardStep = 98;
    drawRule(1, tr("Roll the die to move", "掷骰选子"),
             tr("The rolled number moves. If it is out, take the nearest surviving number below or above.",
                "掷出几点就走几号棋子；同号已出局时，在比它小和比它大的最近存活编号中任选。"),
             cardTop);
    drawRule(2, tr("Step toward the goal corner", "朝目标角走一格"),
             tr("Pieces move one square sideways, forward, or diagonally toward their own goal corner.",
                "每枚棋子朝己方目标角走一格：横向、纵向或斜向均可。"),
             cardTop + cardStep);
    drawRule(3, tr("Landing captures, even your own", "落子即吃子"),
             tr("Landing on an occupied square captures it, including a friendly piece. A red ! warns you.",
                "落到有棋子的格子就将其吃掉，己方棋子也会被吃；红色 ! 会提前提醒。"),
             cardTop + 2 * cardStep);
    drawRule(4, tr("Reach the corner or capture all", "到角获胜或吃光对方"),
             tr("Win at the goal corner or by capturing every enemy piece. Red aims at (5,5), Blue at (1,1).",
                "到达目标角或吃光对方棋子即获胜。红方目标是右下角，蓝方目标是左上角。"),
             cardTop + 3 * cardStep);
    drawMiniBoard(62, 548, 32);
    drawDiagramNotes();
    drawControls();
}

// Return which help-page control the pointer hits; the caller updates sound and pages.
HelpResult clickHelp(Vector2 mouse) {
    if (CheckCollisionPointRec(mouse, BACK)) return HelpResult::Back;
    if (CheckCollisionPointRec(mouse, SOUND_TOGGLE)) return HelpResult::ToggledSound;
    return HelpResult::Stay;
}
