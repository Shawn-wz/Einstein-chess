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

bool winScale(AnalysisSource source) { return source != AnalysisSource::Heuristic; }

const char* sourceWord(AnalysisSource source) {
    switch (source) {
    case AnalysisSource::Exact: return tr("Exact", "精确");
    case AnalysisSource::Network: return tr("Network d3", "网络 3 层");
    case AnalysisSource::Heuristic: break;
    }
    return tr("Heuristic", "手工评估");
}

void seek(Replay& r, int step, int count) {
    r.step = std::clamp(step, 0, count);
    r.firstRow = std::clamp(r.step - 3, 0, std::max(0, count - ROWS));
    r.showBest = false;
    if (r.step == count) r.playing = false;
}

void refreshVariation(Replay& r, AnalysisEngine& engine) {
    r.hint.reset();
    r.selected.reset();
    const auto& pos = r.variation.back();
    if (hasWon(pos.state)) {
        r.variationAnalysis.reset();
        return;
    }
    r.variationAnalysis = engine.analyzeMoves(pos.state, pos.die);
}

void startVariation(Replay& r, const LocalGame& game, AnalysisEngine& engine) {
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
    refreshVariation(r, engine);
}

void updateVariation(Replay& r, Vector2 mouse, bool click, AnalysisEngine& engine) {
    auto& pos = r.variation.back();
    auto leave = [&]() {
        r.variation.clear();
        r.selected.reset();
        r.hint.reset();
        r.variationAnalysis.reset();
    };
    if (IsKeyPressed(KEY_ESCAPE) ||
        (click && (CheckCollisionPointRec(mouse, LEAVE) || CheckCollisionPointRec(mouse, BACK)))) {
        audio::play(Cue::Click);
        leave();
        return;
    }
    constexpr int digitKeys[] = {KEY_ONE, KEY_TWO, KEY_THREE, KEY_FOUR, KEY_FIVE, KEY_SIX};
    if (!hasWon(pos.state)) {
        for (int n = 0; n < 6; ++n)
            if (IsKeyPressed(digitKeys[n])) {
                pos.die = n + 1;
                refreshVariation(r, engine);
                audio::play(Cue::Click);
                return;
            }
    }
    if (!click) return;
    if (CheckCollisionPointRec(mouse, BACK_ONE) && r.variation.size() > 1) {
        audio::play(Cue::Click);
        r.variation.pop_back();
        refreshVariation(r, engine);
        return;
    }
    if (hasWon(pos.state)) return;
    for (int n = 1; n <= 6; ++n)
        if (CheckCollisionPointRec(mouse, dieBounds(n))) {
            audio::play(Cue::Click);
            pos.die = n;
            refreshVariation(r, engine);
            return;
        }
    const auto moves = getLegalMoves(pos.state, pos.die);
    if (CheckCollisionPointRec(mouse, SUGGEST)) {
        audio::play(Cue::Click);
        if (r.variationAnalysis && !r.variationAnalysis->ranked.empty()) {
            r.hint = r.variationAnalysis->ranked.front().result.move;
            r.selected = r.hint->from;
        }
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
                refreshVariation(r, engine);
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
    if (!over && r.variationAnalysis) {
        const auto& a = *r.variationAnalysis;
        if (winScale(a.source))
            label(TextFormat(tr("%s win %.1f%% (%s)", "%s胜率 %.1f%%（%s）"), sideName(pos.state.currentSide),
                             a.position, a.source == AnalysisSource::Exact ? tr("exact", "精确")
                                                                           : tr("est.", "估计")),
                  PANEL, 242, 20, MUTED);
        else
            label(TextFormat(tr("%s score %+.2f (heuristic)", "%s评分 %+.2f（手工）"),
                             sideName(pos.state.currentSide), a.position),
                  PANEL, 242, 20, MUTED);
    }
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
    const int available = std::min(count, int(r.analysis.size()));
    const bool winMode = available > 0 && winScale(r.analysis.front().source);
    // Standardize the chart on red, even when blue made the move.
    auto redValue = [&](double value, int side) {
        if (!winMode) return value * side;
        return side == RED ? value : 100.0 - value;
    };
    auto scoreAt = [&](int step) {
        return redValue(r.analysis[step - 1].actual, game.history[step - 1].before.currentSide);
    };
    auto startValue = [&]() {
        return redValue(r.analysis.front().expected, game.history.front().before.currentSide);
    };
    double range = 5;
    if (!winMode)
        for (int i = 0; i < available; ++i) range = std::max(range, std::abs(scoreAt(i + 1)));
    range = std::ceil(range);
    auto point = [&](int step, double value) {
        const float x = GRAPH.x + step * GRAPH.width / count;
        if (winMode) return Vector2{x, middle + float((50.0 - value) / 50.0) * 39};
        return Vector2{x, middle - float(value / range) * 39};
    };
    const bool atStep = available > 0 && (r.step == 0 ? available >= 1 : r.step <= available);
    if (!atStep)
        label(TextFormat(tr("Analyzing %d / %d...", "分析中 %d / %d..."), available, count), PANEL + 224, 109,
              18, MUTED);
    else if (winMode)
        label(TextFormat(tr("Red %.1f%%", "红方 %.1f%%"),
                         r.step ? scoreAt(r.step) : startValue()),
              PANEL + 224, 109, 21, MUTED);
    else
        label(TextFormat(tr("Red %+.2f", "红方 %+.2f"),
                         r.step ? scoreAt(r.step) : startValue()),
              PANEL + 224, 109, 21, MUTED);
    // Fill each segment back to the neutral line with the leading side's color.
    const double neutral = winMode ? 50.0 : 0.0;
    if (available > 0) {
        double previous = startValue();
        for (int i = 1; i <= available; ++i) {
            const Vector2 a = point(i - 1, previous), b = point(i, scoreAt(i));
            const Color tone = (previous + scoreAt(i)) / 2 >= neutral ? RED_PIECE : BLUE_PIECE;
            Vector2 area[] = {{a.x, middle}, {a.x, a.y}, {b.x, b.y}, {b.x, middle}};
            fillPolygon(area, 4, Fade(tone, .16f));
            previous = scoreAt(i);
        }
    }
    for (int i = 0; i <= count; ++i) {
        const float x = GRAPH.x + i * GRAPH.width / count;
        DrawLineEx({x, GRAPH.y + GRAPH.height - 4}, {x, GRAPH.y + GRAPH.height - 1}, 1, Fade(MUTED, .35f));
    }
    if (winMode) {
        label("100%", int(GRAPH.x) + 7, int(GRAPH.y) + 4, 14, Fade(MUTED, .8f));
        label("0%", int(GRAPH.x) + 7, int(GRAPH.y + GRAPH.height) - 18, 14, Fade(MUTED, .8f));
    } else {
        label(TextFormat("+%.1f", range), int(GRAPH.x) + 7, int(GRAPH.y) + 4, 14, Fade(MUTED, .8f));
        label(TextFormat("-%.1f", range), int(GRAPH.x) + 7, int(GRAPH.y + GRAPH.height) - 18, 14,
              Fade(MUTED, .8f));
    }
    if (available > 0) {
        for (int i = 1; i <= available; ++i) {
            const Vector2 p = point(i, scoreAt(i));
            const Vector2 before = point(i - 1, i == 1 ? startValue() : scoreAt(i - 1));
            DrawLineEx(before, p, 2.5f, p.y < middle ? RED_PIECE : BLUE_PIECE);
            if (r.analysis[i - 1].loss() >= MISTAKE) {
                DrawCircleV(p, 5.5f, Fade(AMBER, .3f));
                DrawCircleV(p, 3.4f, AMBER);
            }
        }
    }
    {
        const float x = GRAPH.x + r.step * GRAPH.width / count;
        if (atStep) {
            const Vector2 p = point(r.step, r.step ? scoreAt(r.step) : startValue());
            DrawLineEx({p.x, GRAPH.y}, {p.x, GRAPH.y + GRAPH.height}, 2, GREEN);
            DrawCircleV(p, 6, GREEN);
        } else {
            DrawLineEx({x, GRAPH.y}, {x, GRAPH.y + GRAPH.height}, 1.4f, Fade(GREEN, .4f));
        }
    }

    // Hovering previews the move under the pointer; clicking seeks to the same step.
    const Vector2 mouse = uiMouse();
    if (CheckCollisionPointRec(mouse, GRAPH)) {
        SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
        const int hover = std::clamp(int(std::lround(count * (mouse.x - GRAPH.x) / GRAPH.width)), 0, count);
        const Vector2 hp{GRAPH.x + hover * GRAPH.width / count, GRAPH.y};
        DrawLineEx({hp.x, GRAPH.y}, {hp.x, GRAPH.y + GRAPH.height}, 1.4f, Fade(INK, .5f));
        const bool hoverReady = available > 0 && (hover == 0 ? true : hover <= available);
        if (hoverReady) {
            const double value = hover ? scoreAt(hover) : startValue();
            DrawCircleV({hp.x, hover ? point(hover, value).y : point(0, value).y}, 4, INK);
            const char* tip = hover
                ? (winMode ? TextFormat(tr("Move %d   Red %.1f%%", "第%d手   红方 %.1f%%"), hover, value)
                           : TextFormat(tr("Move %d   %s   %+.2f", "第%d手   %s   %+.2f"), hover,
                                        sideName(game.history[hover - 1].before.currentSide), value))
                : (winMode ? TextFormat(tr("Start   Red %.1f%%", "开局   红方 %.1f%%"), value)
                           : TextFormat(tr("Start   %+.2f", "开局   %+.2f"), value));
            drawRightText(tip, int(GRAPH.x + GRAPH.width) - 7, int(GRAPH.y) + 4, 15, INK);
        }
    }
}

void syncReplay(Replay& r) {
    if (!r.progress) return;
    bool done = false;
    {
        std::lock_guard<std::mutex> lock(r.progress->mutex);
        while (r.analysis.size() < r.progress->results.size())
            r.analysis.push_back(r.progress->results[r.analysis.size()]);
        done = r.progress->done;
    }
    if (done) {
        r.progress.reset();
        if (r.task && r.task->valid()) r.task->wait();
        r.task.reset();
    }
}
} // namespace

void openReplay(Replay& r, const LocalGame& game, AnalysisEngine& engine) {
    if (r.progress) r.progress->cancel.store(true);
    r = {};
    r.total = int(game.history.size());
    if (!r.total) return;
    auto progress = std::make_shared<ReplayProgress>();
    r.progress = progress;
    std::vector<TurnRecord> turns = game.history;
    AnalysisEngine* analyzer = &engine;
    r.task.emplace(std::async(std::launch::async, [turns = std::move(turns), analyzer, progress]() {
        for (const auto& turn : turns) {
            if (progress->cancel.load()) break;
            auto result = analyzer->analyzeTurn(turn);
            std::lock_guard<std::mutex> lock(progress->mutex);
            progress->results.push_back(std::move(result));
        }
        std::lock_guard<std::mutex> lock(progress->mutex);
        progress->done = true;
    }));
}

bool updateReplay(Replay& r, const LocalGame& game, Vector2 mouse, bool click, AnalysisEngine& engine) {
    syncReplay(r);
    const int count = int(game.history.size());
    auto hit = [&](Rectangle rect) { return click && CheckCollisionPointRec(mouse, rect); };
    if (!r.variation.empty()) {
        updateVariation(r, mouse, click, engine);
        return false;
    }
    if (hit(BACK) || IsKeyPressed(KEY_ESCAPE)) {
        if (r.progress) r.progress->cancel.store(true);
        return true;
    }
    if (hit(BRANCH)) {
        audio::play(Cue::Click);
        startVariation(r, game, engine);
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
    const int available = int(r.analysis.size());
    const bool haveAnalysis = !r.analysis.empty();
    const bool win = haveAnalysis && winScale(r.analysis.front().source);
    const auto& after = r.step == count ? game.state : game.history[r.step].before;
    const bool haveStep = r.step == 0 || r.step <= available;
    if (!r.step)
        drawBoard(GAME_BOARD, after.board);
    else if (r.showBest && haveStep) {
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
    if (count && !haveAnalysis)
        label(tr("Analyzing game...", "正在分析棋局..."), PANEL, 141, 19, MUTED);
    else if (win || !count)
        label(tr("Red win %  •  Network depth 3 + exact endgame", "红方胜率  •  网络 3 层 + 残局精确解"), PANEL,
              141, 18, MUTED);
    else
        label(tr("Red above, Blue below  •  Heuristic depth 3", "红优在上 / 蓝优在下  •  三步手工评分"), PANEL, 141,
              18, MUTED);
    drawGraph(r, game);
    if (r.step) {
        if (!haveStep) {
            label(TextFormat(tr("Analyzing move %d...", "正在分析第 %d 手..."), r.step), PANEL, 300, 23, MUTED);
        } else {
            const auto& turn = game.history[r.step - 1];
            const auto& a = r.analysis[r.step - 1];
            const bool win = winScale(a.source);
            auto line = [&](Rectangle rect, bool best, Move move, double score) {
                box(rect, best == r.showBest ? TINT : SOFT);
                label(best ? tr("Best", "推荐") : tr("Played", "实战"), PANEL + 10, int(rect.y) + 9, 21, GREEN);
                label(moveText(move), PANEL + 80, int(rect.y) + 9, 21);
                label(win ? TextFormat("%.1f%%", score) : TextFormat("%+.2f", score), PANEL + 285,
                      int(rect.y) + 9, 20);
            };
            line(ACTUAL, false, turn.move, a.actual);
            line(BEST, true, a.suggestion, a.best);
            if (win)
                label(TextFormat(tr("%s  •  Roll %d  •  Expected %.1f%%  •  %s",
                                    "%s视角 / 骰点 %d / 掷前期望 %.1f%% / %s"),
                                 sideName(turn.before.currentSide), turn.die, a.expected, sourceWord(a.source)),
                      PANEL, 381, 19, MUTED);
            else
                label(TextFormat(tr("%s    •    Roll %d    •    Expected %+.2f",
                                    "%s视角   骰点 %d   掷前期望 %+.2f"),
                                 sideName(turn.before.currentSide), turn.die, a.expected),
                      PANEL, 381, 20, MUTED);
            const double luck = std::abs(a.luck()) < .005 ? 0 : a.luck();
            if (win) {
                label(TextFormat(tr("Luck %+.1f pts", "运气 %+.1f 点"), luck), PANEL, 415, 22,
                      luck >= 0 ? GREEN : AMBER);
                label(TextFormat(tr("Loss %.1f pts", "决策损失 %.1f 点"), a.loss()), PANEL + 184, 415, 22,
                      a.loss() >= MISTAKE ? AMBER : INK);
            } else {
                label(TextFormat(tr("Luck %+.2f", "运气 %+.2f"), luck), PANEL, 415, 23,
                      luck >= 0 ? GREEN : AMBER);
                label(TextFormat(tr("Loss %.2f", "决策损失 %.2f"), a.loss()), PANEL + 184, 415, 23,
                      a.loss() >= MISTAKE ? AMBER : INK);
            }
        }
    } else {
        if (count && available < count) {
            label(TextFormat(tr("Analyzing game %d / %d...", "正在分析棋局 %d / %d..."), available, count),
                  PANEL, 280, 23, MUTED);
        } else if (count) {
            const bool win = winScale(r.analysis.front().source);
            for (int side : {RED, BLUE}) {
                double luck = 0, loss = 0;
                for (int i = 0; i < count; ++i)
                    if (game.history[i].before.currentSide == side) {
                        luck += r.analysis[i].luck();
                        loss += r.analysis[i].loss();
                    }
                const int y = side == RED ? 314 : 345;
                label(sideName(side), PANEL, y, 20, side == RED ? RED_PIECE : BLUE_PIECE);
                if (win) {
                    label(TextFormat(tr("Luck %+.1f pts", "运气 %+.1f 点"), std::abs(luck) < .005 ? 0 : luck),
                          PANEL + 61, y, 20);
                    label(TextFormat(tr("Loss %.1f pts", "决策损失 %.1f 点"), loss), PANEL + 205, y, 20);
                } else {
                    label(TextFormat(tr("Luck %+.2f", "运气 %+.2f"), std::abs(luck) < .005 ? 0 : luck),
                          PANEL + 61, y, 20);
                    label(TextFormat(tr("Loss %.2f", "决策损失 %.2f"), loss), PANEL + 205, y, 20);
                }
            }
        } else {
            label(tr("No moves yet", "还没有走棋记录"), PANEL, 280, 23);
        }
        const bool win = !r.analysis.empty() && winScale(r.analysis.front().source);
        if (win) {
            label(tr("Luck = best - expected  •  win % points", "运气 = 推荐 - 掷前期望  •  胜率百分点"), PANEL,
                  382, 19, MUTED);
            label(tr("Loss = best - actual  •  win % points", "决策损失 = 推荐 - 实战  •  胜率百分点"), PANEL, 410,
                  19, MUTED);
        } else {
            label(tr("Luck = best score - expected score", "运气 = 推荐评分 - 掷前期望"), PANEL, 382, 19, MUTED);
            label(tr("Loss = best score - actual score", "决策损失 = 推荐评分 - 实战评分"), PANEL, 410, 19, MUTED);
        }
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
        if (index < available && r.analysis[index].loss() >= MISTAKE) DrawCircle(PANEL + 363, y + 10, 5, AMBER);
    }
    if (CheckCollisionPointRec(uiMouse(), {TRACK.x - 10, TRACK.y, TRACK.width + 20, TRACK.height}))
        SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
    const float x = TRACK.x + (count ? TRACK.width * r.step / count : 0);
    DrawRectangle(76, 705, 520, 7, EDGE);
    DrawRectangle(76, 705, int(x) - 76, 7, GREEN);
    DrawCircle(int(x), 708, 10, GREEN);
    const char* caption = r.showBest && haveStep ? tr("Best move", "推荐走法预览")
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
