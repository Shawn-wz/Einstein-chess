#include "gui_replay.h"
#include "gui_audio.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr Rectangle BRANCH{749, 20, 161, 44}, GRAPH{666, 174, 380, 92}, TRACK{76, 683, 520, 52};
constexpr Rectangle ACTUAL{666, 284, 380, 40}, BEST{666, 328, 380, 40};
constexpr Rectangle PREV{666, 682, 88, 48}, PLAY{762, 682, 100, 48}, NEXT{870, 682, 88, 48},
    SPEED{966, 682, 80, 48};
constexpr Rectangle BACK_ONE{666, 540, 180, 48}, SUGGEST{862, 540, 184, 48}, LEAVE{666, 606, 380, 50};
constexpr int ROWS = 5;
constexpr double SPEEDS[] = {.5, 1, 2, 4};
constexpr double MISTAKE = 5;
Rectangle rowBounds(int row) { return {666, 491.f + row * 36, 380, 34}; }
Rectangle dieBounds(int n) { return {666.f + (n - 1) * 64, 314, 56, 48}; }
const char* moveText(Move m) {
    return TextFormat("(%d,%d) > (%d,%d)", m.from.col + 1, m.from.row + 1, m.to.col + 1, m.to.row + 1);
}

void seek(Replay& r, int step, int count) {
    r.step = std::clamp(step, 0, count);
    r.firstRow = std::clamp(r.step - 3, 0, std::max(0, count - ROWS));
    r.showBest = false;
    if (r.step == count) r.playing = false;
}

void startVariation(Replay& r, const LocalGame& game) {
    // Branch at the decision being reviewed, with the original die.
    if (r.step) {
        const auto& turn = game.history[r.step - 1];
        r.variation.push_back({turn.before, turn.die});
    } else if (!game.history.empty()) {
        r.variation.push_back({game.history.front().before, game.history.front().die});
    } else {
        r.variation.push_back({game.state, game.die ? game.die : 1});
    }
    r.playing = false;
    r.dragging = false;
}

void updateVariation(Replay& r, Vector2 mouse, bool click) {
    auto& pos = r.variation.back();
    if (IsKeyPressed(KEY_ESCAPE) ||
        (click && (CheckCollisionPointRec(mouse, LEAVE) || CheckCollisionPointRec(mouse, BACK)))) {
        audio::play(Cue::Click);
        r.variation.clear();
        r.selected.reset();
        r.hint.reset();
        return;
    }
    constexpr int digitKeys[] = {KEY_ONE, KEY_TWO, KEY_THREE, KEY_FOUR, KEY_FIVE, KEY_SIX};
    if (!hasWon(pos.state)) {
        for (int n = 0; n < 6; ++n)
            if (IsKeyPressed(digitKeys[n])) {
                pos.die = n + 1;
                r.selected.reset();
                r.hint.reset();
                audio::play(Cue::Click);
                return;
            }
    }
    if (!click) return;
    if (CheckCollisionPointRec(mouse, BACK_ONE) && r.variation.size() > 1) {
        audio::play(Cue::Click);
        r.variation.pop_back();
        r.selected.reset();
        r.hint.reset();
        return;
    }
    if (hasWon(pos.state)) return;
    for (int n = 1; n <= 6; ++n)
        if (CheckCollisionPointRec(mouse, dieBounds(n))) {
            audio::play(Cue::Click);
            pos.die = n;
            r.selected.reset();
            r.hint.reset();
            return;
        }
    const auto moves = getLegalMoves(pos.state, pos.die);
    if (CheckCollisionPointRec(mouse, SUGGEST)) {
        audio::play(Cue::Click);
        r.hint = chooseLocalMove(pos.state, moves);
        r.selected = r.hint->from;
    }
    if (auto square = squareAt(GAME_BOARD, pos.state.board, mouse)) {
        for (const auto& m : moves)
            if (r.selected && sameSquare(m.from, *r.selected) && sameSquare(m.to, *square)) {
                auto next = pos.state;
                const bool captured = next.board[m.to.row][m.to.col] != 0;
                applyMove(next, m);
                const bool won = hasWon(next);
                if (!won) next.currentSide *= -1;
                audio::play(won ? Cue::Win : captured ? Cue::Capture : Cue::Move);
                r.variation.push_back({std::move(next), 1});
                r.selected.reset();
                r.hint.reset();
                return;
            }
        r.selected.reset();
        r.hint.reset();
        for (auto m : moves)
            if (sameSquare(m.from, *square)) r.selected = m.from;
        if (r.selected) audio::play(Cue::Select);
    }
}

void drawVariation(const Replay& r) {
    const auto& pos = r.variation.back();
    const bool over = hasWon(pos.state);
    drawBoard(GAME_BOARD, pos.state.board, r.selected,
              over ? std::vector<Move>{} : getLegalMoves(pos.state, pos.die), r.hint);
    header(tr("Variation", "复盘  /  试走分支"));
    drawButton(BACK, tr("Back", "返回"), true, SOFT);
    boardLegend();
    label(TextFormat(tr("From move %d    •    Moves tried %d", "从第 %d 手开始   /   已试走 %d 手"),
                     std::max(1, r.step), int(r.variation.size()) - 1),
          PANEL, 143, 21, MUTED);
    label(TextFormat("%s%s", sideName(pos.state.currentSide),
                     over ? tr(" wins", "获胜") : tr(" to move", "走棋")),
          PANEL, 191, 39);
    label(tr("Choose a roll    [1-6]", "选择模拟骰点    [1-6]"), PANEL, 274, 22);
    for (int n = 1; n <= 6; ++n)
        drawButton(dieBounds(n), TextFormat("%d", n), !over, n == pos.die ? GREEN : SOFT);
    label(tr("Try either side without changing the game.", "可替双方选点和走棋，原棋局保持不变。"), PANEL, 398,
          20, MUTED);
    if (r.hint) label(moveText(*r.hint), PANEL, 448, 24, GOLD);
    drawButton(BACK_ONE, tr("Undo move", "撤销试走"), r.variation.size() > 1, SOFT);
    drawButton(SUGGEST, tr("Hint", "提示"), !over, TINT);
    drawButton(LEAVE, tr("Back to replay", "返回原棋谱"));
}

void drawGraph(const Replay& r, const LocalGame& game) {
    const int count = int(game.history.size());
    box(GRAPH, SOFT);
    const float middle = GRAPH.y + GRAPH.height / 2;
    DrawLineEx({GRAPH.x, middle}, {GRAPH.x + GRAPH.width, middle}, 1.5f, EDGE);
    if (!count) return;
    // Standardize the chart on red, even when blue made the move.
    auto scoreAt = [&](int step) {
        return step ? r.analysis[step - 1].actual * game.history[step - 1].before.currentSide
                    : r.analysis.front().expected * game.history.front().before.currentSide;
    };
    double range = 5;
    for (int i = 0; i <= count; ++i) range = std::max(range, std::abs(scoreAt(i)));
    range = std::ceil(range);
    label(TextFormat(tr("Red %+.2f", "红方 %+.2f"), scoreAt(r.step)), PANEL + 224, 109, 21, MUTED);
    auto point = [&](int step) {
        return Vector2{GRAPH.x + step * GRAPH.width / count, middle - float(scoreAt(step) / range) * 39};
    };
    // Fill each segment back to the zero line with the leading side's color.
    for (int i = 1; i <= count; ++i) {
        const Vector2 a = point(i - 1), b = point(i);
        const Color tone = (scoreAt(i - 1) + scoreAt(i)) >= 0 ? RED_PIECE : BLUE_PIECE;
        Vector2 area[] = {{a.x, middle}, {a.x, a.y}, {b.x, b.y}, {b.x, middle}};
        fillPolygon(area, 4, Fade(tone, .16f));
    }
    for (int i = 0; i <= count; ++i) {
        const float x = GRAPH.x + i * GRAPH.width / count;
        DrawLineEx({x, GRAPH.y + GRAPH.height - 4}, {x, GRAPH.y + GRAPH.height - 1}, 1, Fade(MUTED, .35f));
    }
    label(TextFormat("+%.1f", range), int(GRAPH.x) + 7, int(GRAPH.y) + 4, 14, Fade(MUTED, .8f));
    label(TextFormat("-%.1f", range), int(GRAPH.x) + 7, int(GRAPH.y + GRAPH.height) - 18, 14, Fade(MUTED, .8f));
    for (int i = 1; i <= count; ++i) {
        const Vector2 p = point(i);
        DrawLineEx(point(i - 1), p, 2.5f, p.y < middle ? RED_PIECE : BLUE_PIECE);
        if (r.analysis[i - 1].loss() >= MISTAKE) {
            DrawCircleV(p, 5.5f, Fade(AMBER, .3f));
            DrawCircleV(p, 3.4f, AMBER);
        }
    }
    Vector2 p = point(r.step);
    DrawLineEx({p.x, GRAPH.y}, {p.x, GRAPH.y + GRAPH.height}, 2, GREEN);
    DrawCircleV(p, 6, GREEN);

    // Hovering previews the move under the pointer; clicking seeks to the same step.
    const Vector2 mouse = uiMouse();
    if (CheckCollisionPointRec(mouse, GRAPH)) {
        SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
        const int hover = std::clamp(int(std::lround(count * (mouse.x - GRAPH.x) / GRAPH.width)), 0, count);
        const Vector2 hp = point(hover);
        DrawLineEx({hp.x, GRAPH.y}, {hp.x, GRAPH.y + GRAPH.height}, 1.4f, Fade(INK, .5f));
        DrawCircleV(hp, 4, INK);
        const char* tip = hover
            ? TextFormat(tr("Move %d   %s   %+.2f", "第%d手   %s   %+.2f"), hover,
                         sideName(game.history[hover - 1].before.currentSide), scoreAt(hover))
            : TextFormat(tr("Start   %+.2f", "开局   %+.2f"), scoreAt(0));
        drawRightText(tip, int(GRAPH.x + GRAPH.width) - 7, int(GRAPH.y) + 4, 15, INK);
    }
}
} // namespace

void openReplay(Replay& r, const LocalGame& game) {
    r = {};
    r.analysis.reserve(game.history.size());
    for (const auto& turn : game.history) r.analysis.push_back(analyzeTurn(turn));
}

bool updateReplay(Replay& r, const LocalGame& game, Vector2 mouse, bool click) {
    const int count = int(game.history.size());
    auto hit = [&](Rectangle rect) { return click && CheckCollisionPointRec(mouse, rect); };
    if (!r.variation.empty()) {
        updateVariation(r, mouse, click);
        return false;
    }
    if (hit(BACK) || IsKeyPressed(KEY_ESCAPE)) return true;
    if (hit(BRANCH)) {
        audio::play(Cue::Click);
        startVariation(r, game);
        return false;
    }
    // Include the handle radius past both ends of the track.
    if (hit({TRACK.x - 10, TRACK.y, TRACK.width + 20, TRACK.height})) r.dragging = true;
    if (r.dragging || hit(GRAPH)) {
        const auto rect = r.dragging ? TRACK : GRAPH;
        seek(r, int(std::round(count * (mouse.x - rect.x) / rect.width)), count);
        r.playing = false;
        r.dragging = r.dragging && IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    }
    if (hit(PREV) || IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_HOME)) {
        r.playing = false;
        const int before = r.step;
        seek(r, IsKeyPressed(KEY_HOME) ? 0 : r.step - 1, count);
        if (r.step != before) audio::play(Cue::Click);
    }
    if (hit(NEXT) || IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_END)) {
        r.playing = false;
        const int before = r.step;
        seek(r, IsKeyPressed(KEY_END) ? count : r.step + 1, count);
        if (r.step != before) audio::play(Cue::Click);
    }
    if (hit(SPEED)) {
        audio::play(Cue::Click);
        r.speed = (r.speed + 1) % 4;
        r.nextAt = GetTime() + 1 / SPEEDS[r.speed];
    }
    if (count && (hit(PLAY) || IsKeyPressed(KEY_SPACE))) {
        audio::play(Cue::Click);
        if (r.step == count) seek(r, 0, count);
        r.playing = !r.playing;
        r.nextAt = GetTime() + 1 / SPEEDS[r.speed];
    }
    if (r.step && (hit(BEST) || hit(ACTUAL))) {
        audio::play(Cue::Click);
        r.showBest = hit(BEST);
        r.playing = false;
    }
    const float wheel = GetMouseWheelMove();
    if (wheel && mouse.x >= PANEL)
        r.firstRow = std::clamp(r.firstRow + (wheel > 0 ? -1 : 1), 0, std::max(0, count - ROWS));
    for (int j = 0; j < ROWS && j + r.firstRow < count; ++j) {
        if (hit(rowBounds(j))) {
            audio::play(Cue::Click);
            r.playing = false;
            seek(r, r.firstRow + j + 1, count);
            break;
        }
    }
    if (r.playing && GetTime() >= r.nextAt) {
        seek(r, r.step + 1, count);
        r.nextAt = GetTime() + 1 / SPEEDS[r.speed];
    }
    return false;
}

void drawReplay(const Replay& r, const LocalGame& game) {
    if (!r.variation.empty()) {
        drawVariation(r);
        return;
    }
    const int count = int(game.history.size());
    const auto& after = r.step == count ? game.state : game.history[r.step].before;
    if (!r.step)
        drawBoard(GAME_BOARD, after.board);
    else if (r.showBest) {
        auto best = game.history[r.step - 1].before;
        const auto suggestion = r.analysis[r.step - 1].suggestion;
        applyMove(best, suggestion);
        drawBoard(GAME_BOARD, best.board, {}, {}, suggestion);
    } else
        drawBoard(GAME_BOARD, after.board, {}, {}, game.history[r.step - 1].move);
    header(TextFormat(tr("Replay   %d / %d", "棋局复盘  %d/%d"), r.step, count));
    drawButton(BRANCH, tr("Try a line", "从此手试走"), true, TINT);
    drawButton(BACK, tr("Back", "返回"), true, SOFT);
    label(tr("Evaluation", "局面评价"), PANEL, 105, 27);
    label(tr("Red above, Blue below    •    Depth 3", "红优在上 / 蓝优在下     三步搜索评分"), PANEL, 141, 19,
          MUTED);
    drawGraph(r, game);
    if (r.step) {
        const auto& turn = game.history[r.step - 1];
        const auto& a = r.analysis[r.step - 1];
        auto line = [&](Rectangle rect, bool best, Move move, double score) {
            box(rect, best == r.showBest ? TINT : SOFT);
            label(best ? tr("Best", "推荐") : tr("Played", "实战"), PANEL + 10, int(rect.y) + 9, 21, GREEN);
            label(moveText(move), PANEL + 80, int(rect.y) + 9, 21);
            label(TextFormat("%+.2f", score), PANEL + 285, int(rect.y) + 9, 20);
        };
        line(ACTUAL, false, turn.move, a.actual);
        line(BEST, true, a.suggestion, a.best);
        label(TextFormat(tr("%s    •    Roll %d    •    Expected %+.2f", "%s视角   骰点 %d   掷前期望 %+.2f"),
                         sideName(turn.before.currentSide), turn.die, a.expected),
              PANEL, 381, 20, MUTED);
        const double luck = std::abs(a.luck()) < .005 ? 0 : a.luck();
        label(TextFormat(tr("Luck %+.2f", "运气 %+.2f"), luck), PANEL, 415, 23, luck >= 0 ? GREEN : AMBER);
        label(TextFormat(tr("Loss %.2f", "决策损失 %.2f"), a.loss()), PANEL + 184, 415, 23,
              a.loss() >= MISTAKE ? AMBER : INK);
    } else {
        label(count ? tr("Game totals", "全局累计") : tr("No moves yet", "还没有走棋记录"), PANEL, 280, 23);
        if (count) {
            for (int side : {RED, BLUE}) {
                double luck = 0, loss = 0;
                for (int i = 0; i < count; ++i)
                    if (game.history[i].before.currentSide == side) {
                        luck += r.analysis[i].luck();
                        loss += r.analysis[i].loss();
                    }
                const int y = side == RED ? 314 : 345;
                label(sideName(side), PANEL, y, 20, side == RED ? RED_PIECE : BLUE_PIECE);
                label(TextFormat(tr("Luck %+.2f", "运气 %+.2f"), std::abs(luck) < .005 ? 0 : luck), PANEL + 61,
                      y, 20);
                label(TextFormat(tr("Loss %.2f", "决策损失 %.2f"), loss), PANEL + 205, y, 20);
            }
        }
        label(tr("Luck = best score - expected score", "运气 = 推荐评分 - 掷前期望"), PANEL, 382, 19, MUTED);
        label(tr("Loss = best score - actual score", "决策损失 = 推荐评分 - 实战评分"), PANEL, 410, 19, MUTED);
    }
    label(tr("Moves", "棋谱"), PANEL, 458, 22);
    label(tr("Amber marks losses of 5 or more", "橙点标记损失达到 5 分的手"), PANEL + 106, 459, 18, AMBER);
    for (int j = 0; j < ROWS && j + r.firstRow < count; ++j) {
        const int index = r.firstRow + j;
        const auto& t = game.history[index];
        const auto row = rowBounds(j);
        const bool hovered = CheckCollisionPointRec(uiMouse(), row);
        if (hovered) SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
        if (index + 1 == r.step || hovered) box(row, TINT);
        int y = int(row.y) + 7;
        label(TextFormat("%02d", index + 1), PANEL + 7, y, 19, MUTED);
        label(sideName(t.before.currentSide), PANEL + 46, y, 19,
              t.before.currentSide == RED ? RED_PIECE : BLUE_PIECE);
        label(TextFormat(tr("Roll %d", "骰 %d"), t.die), PANEL + 105, y, 19);
        label(moveText(t.move), PANEL + 174, y, 19);
        if (r.analysis[index].loss() >= MISTAKE) DrawCircle(PANEL + 363, y + 10, 5, AMBER);
    }
    if (CheckCollisionPointRec(uiMouse(), {TRACK.x - 10, TRACK.y, TRACK.width + 20, TRACK.height}))
        SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
    const float x = TRACK.x + (count ? TRACK.width * r.step / count : 0);
    DrawRectangle(76, 705, 520, 7, EDGE);
    DrawRectangle(76, 705, int(x) - 76, 7, GREEN);
    DrawCircle(int(x), 708, 10, GREEN);
    const char* caption = r.showBest      ? tr("Best move", "推荐走法预览")
                          : hasWon(after) ? TextFormat(tr("Game over   /   %s wins", "终局  /  %s胜"),
                                                       sideName(after.currentSide))
                          : r.step        ? tr("Played position", "实战局面")
                                          : tr("Starting position", "开局");
    drawCenteredText(caption, 336, 681, 18, MUTED);
    drawButton(PREV, tr("Prev", "上一步"), r.step > 0, SOFT);
    drawButton(PLAY, r.playing ? tr("Pause", "暂停") : tr("Play", "播放"), count > 0);
    drawButton(NEXT, tr("Next", "下一步"), r.step < count, SOFT);
    drawButton(SPEED, TextFormat("%gx", SPEEDS[r.speed]), true, TINT);
}
