#include "gui_replay.h"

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
        r.variation.clear();
        r.selected.reset();
        r.hint.reset();
        return;
    }
    if (!click) return;
    if (CheckCollisionPointRec(mouse, BACK_ONE) && r.variation.size() > 1) {
        r.variation.pop_back();
        r.selected.reset();
        r.hint.reset();
        return;
    }
    if (hasWon(pos.state)) return;
    for (int n = 1; n <= 6; ++n)
        if (CheckCollisionPointRec(mouse, dieBounds(n))) {
            pos.die = n;
            r.selected.reset();
            r.hint.reset();
            return;
        }
    const auto moves = getLegalMoves(pos.state, pos.die);
    if (CheckCollisionPointRec(mouse, SUGGEST)) {
        r.hint = chooseLocalMove(pos.state, moves);
        r.selected = r.hint->from;
    }
    if (auto square = squareAt(GAME_BOARD, mouse)) {
        for (const auto& m : moves)
            if (r.selected && sameSquare(m.from, *r.selected) && sameSquare(m.to, *square)) {
                auto next = pos.state;
                applyMove(next, m);
                if (!hasWon(next)) next.currentSide *= -1;
                r.variation.push_back({std::move(next), 1});
                r.selected.reset();
                r.hint.reset();
                return;
            }
        r.selected.reset();
        r.hint.reset();
        for (auto m : moves)
            if (sameSquare(m.from, *square)) r.selected = m.from;
    }
}

void drawVariation(const Replay& r) {
    const auto& pos = r.variation.back();
    const bool over = hasWon(pos.state);
    header("复盘  /  试走分支");
    drawButton(BACK, "返回", true, SOFT);
    drawBoard(GAME_BOARD, pos.state.board, r.selected,
              over ? std::vector<Move>{} : getLegalMoves(pos.state, pos.die), r.hint);
    boardLegend();
    label(TextFormat("从第 %d 手开始   /   已试走 %d 手", std::max(1, r.step), int(r.variation.size()) - 1),
          PANEL, 143, 21, MUTED);
    label(TextFormat("%s%s", sideName(pos.state.currentSide), over ? "获胜" : "走棋"), PANEL, 191, 39);
    label("选择模拟骰点", PANEL, 274, 22);
    for (int n = 1; n <= 6; ++n)
        drawButton(dieBounds(n), TextFormat("%d", n), !over, n == pos.die ? GREEN : SOFT);
    label("可替双方选点和走棋，原棋局保持不变。", PANEL, 398, 20, MUTED);
    if (r.hint) label(moveText(*r.hint), PANEL, 448, 24, GOLD);
    drawButton(BACK_ONE, "撤销试走", r.variation.size() > 1, SOFT);
    drawButton(SUGGEST, "提示", !over, TINT);
    drawButton(LEAVE, "返回原棋谱");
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
    label(TextFormat("红方 %+.2f", scoreAt(r.step)), PANEL + 224, 109, 21, MUTED);
    auto point = [&](int step) {
        return Vector2{GRAPH.x + step * GRAPH.width / count, middle - float(scoreAt(step) / range) * 39};
    };
    for (int i = 1; i <= count; ++i) {
        Vector2 p = point(i);
        DrawLineEx(point(i - 1), p, 2.5f, p.y < middle ? RED_PIECE : BLUE_PIECE);
        if (r.analysis[i - 1].loss() >= MISTAKE) DrawCircleV(p, 4, GOLD);
    }
    Vector2 p = point(r.step);
    DrawLineEx({p.x, GRAPH.y}, {p.x, GRAPH.y + GRAPH.height}, 2, GREEN);
    DrawCircleV(p, 6, GREEN);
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
        seek(r, IsKeyPressed(KEY_HOME) ? 0 : r.step - 1, count);
    }
    if (hit(NEXT) || IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_END)) {
        r.playing = false;
        seek(r, IsKeyPressed(KEY_END) ? count : r.step + 1, count);
    }
    if (hit(SPEED)) {
        r.speed = (r.speed + 1) % 4;
        r.nextAt = GetTime() + 1 / SPEEDS[r.speed];
    }
    if (count && (hit(PLAY) || IsKeyPressed(KEY_SPACE))) {
        if (r.step == count) seek(r, 0, count);
        r.playing = !r.playing;
        r.nextAt = GetTime() + 1 / SPEEDS[r.speed];
    }
    if (r.step && (hit(BEST) || hit(ACTUAL))) {
        r.showBest = hit(BEST);
        r.playing = false;
    }
    const float wheel = GetMouseWheelMove();
    if (wheel) r.firstRow = std::clamp(r.firstRow + (wheel > 0 ? -1 : 1), 0, std::max(0, count - ROWS));
    for (int j = 0; j < ROWS && j + r.firstRow < count; ++j) {
        if (hit(rowBounds(j))) {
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
    header(TextFormat("棋局复盘    %d / %d", r.step, count));
    drawButton(BRANCH, "从此手试走", true, TINT);
    drawButton(BACK, "返回", true, SOFT);
    label("局面评价", PANEL, 105, 27);
    label("红优在上 / 蓝优在下     三步搜索评分", PANEL, 141, 19, MUTED);
    drawGraph(r, game);
    const auto& after = r.step == count ? game.state : game.history[r.step].before;
    if (r.step) {
        const auto& turn = game.history[r.step - 1];
        const auto& a = r.analysis[r.step - 1];
        if (r.showBest) {
            auto best = turn.before;
            applyMove(best, a.suggestion);
            drawBoard(GAME_BOARD, best.board, {}, {}, a.suggestion);
        } else
            drawBoard(GAME_BOARD, after.board, {}, {}, turn.move);
        auto line = [&](Rectangle rect, bool best, Move move, double score) {
            box(rect, best == r.showBest ? TINT : SOFT);
            label(best ? "推荐" : "实战", PANEL + 10, int(rect.y) + 9, 21, GREEN);
            label(moveText(move), PANEL + 80, int(rect.y) + 9, 21);
            label(TextFormat("%+.2f", score), PANEL + 285, int(rect.y) + 9, 20);
        };
        line(ACTUAL, false, turn.move, a.actual);
        line(BEST, true, a.suggestion, a.best);
        label(TextFormat("%s视角   骰点 %d   掷前期望 %+.2f", sideName(turn.before.currentSide), turn.die,
                         a.expected),
              PANEL, 381, 20, MUTED);
        const double luck = std::abs(a.luck()) < .005 ? 0 : a.luck();
        label(TextFormat("运气 %+.2f", luck), PANEL, 415, 23, luck >= 0 ? GREEN : GOLD);
        label(TextFormat("决策损失 %.2f", a.loss()), PANEL + 184, 415, 23, a.loss() >= MISTAKE ? GOLD : INK);
    } else {
        drawBoard(GAME_BOARD, after.board);
        label(count ? "全局累计" : "还没有走棋记录", PANEL, 280, 23);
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
                label(TextFormat("运气 %+.2f", std::abs(luck) < .005 ? 0 : luck), PANEL + 61, y, 20);
                label(TextFormat("决策损失 %.2f", loss), PANEL + 205, y, 20);
            }
        }
        label("运气 = 推荐评分 - 掷前期望", PANEL, 382, 19, MUTED);
        label("决策损失 = 推荐评分 - 实战评分", PANEL, 410, 19, MUTED);
    }
    label("棋谱", PANEL, 458, 22);
    label("金点标记损失达到 5 分的手", PANEL + 106, 459, 18, GOLD);
    for (int j = 0; j < ROWS && j + r.firstRow < count; ++j) {
        const int index = r.firstRow + j;
        const auto& t = game.history[index];
        const auto row = rowBounds(j);
        if (index + 1 == r.step || CheckCollisionPointRec(uiMouse(), row)) box(row, TINT);
        int y = int(row.y) + 7;
        label(TextFormat("%02d", index + 1), PANEL + 7, y, 19, MUTED);
        label(sideName(t.before.currentSide), PANEL + 46, y, 19,
              t.before.currentSide == RED ? RED_PIECE : BLUE_PIECE);
        label(TextFormat("骰 %d", t.die), PANEL + 105, y, 19);
        label(moveText(t.move), PANEL + 174, y, 19);
        if (r.analysis[index].loss() >= MISTAKE) DrawCircle(PANEL + 363, y + 10, 5, GOLD);
    }
    const float x = TRACK.x + (count ? TRACK.width * r.step / count : 0);
    DrawRectangle(76, 705, 520, 7, EDGE);
    DrawRectangle(76, 705, int(x) - 76, 7, GREEN);
    DrawCircle(int(x), 708, 10, GREEN);
    const char* caption = r.showBest      ? "推荐走法预览"
                          : hasWon(after) ? TextFormat("终局  /  %s胜", sideName(after.currentSide))
                          : r.step        ? "实战局面"
                                          : "开局";
    drawCenteredText(caption, 336, 681, 18, MUTED);
    drawButton(PREV, "上一步", r.step > 0, SOFT);
    drawButton(PLAY, r.playing ? "暂停" : "播放", count > 0);
    drawButton(NEXT, "下一步", r.step < count, SOFT);
    drawButton(SPEED, TextFormat("%gx", SPEEDS[r.speed]), true, TINT);
}
