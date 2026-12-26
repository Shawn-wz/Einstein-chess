#include "gui_replay.h"
#include "gui_crystal.h"
#include "gui_saves.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <future>

namespace {
constexpr Rectangle NEW_GAME{666, 286, 380, 63}, CONTINUE_GAME{666, 364, 380, 63},
    SAVE_FILES{666, 442, 380, 63}, EXIT_GAME{666, 520, 380, 63};
constexpr Rectangle PLAY_RED{666, 163, 182, 48}, PLAY_BLUE{864, 163, 182, 48}, START{666, 628, 380, 58},
    SHUFFLE{412, 686, 184, 46};
constexpr Rectangle MODEL{666, 433, 380, 44}, DEPTH_DOWN{876, 489, 48, 43}, DEPTH_UP{998, 489, 48, 43},
    TIME_DOWN{876, 542, 48, 43}, TIME_UP{998, 542, 48, 43};
constexpr Rectangle SAVES{808, 20, 106, 44}, REPLAY{684, 20, 106, 44};
constexpr Rectangle GAME_TAB{666, 226, 102, 54}, ANALYSIS_TAB{788, 226, 139, 54}, ROLL{666, 532, 380, 57},
    HINT{666, 622, 180, 57}, UNDO{862, 622, 184, 57};
constexpr OpeningOrder DEFAULT_OPENING{1, 2, 3, 4, 5, 6};
const char* levelName(int i) {
    constexpr const char* en[] = {"Beginner", "Easy", "Normal", "Hard", "Master", "Custom"};
    constexpr const char* zh[] = {"入门", "简单", "普通", "困难", "大师", "自定义"};
    return tr(en[i], zh[i]);
}
const char* description(Level level) {
    switch (level) {
    case Level::Random: return tr("Chooses a legal move at random.", "随机选择合法走法");
    case Level::Greedy: return tr("Favors captures and forward moves.", "优先吃子和推进");
    case Level::Normal: return tr("Looks three moves ahead, including rolls.", "搜索三层，考虑后续骰点");
    case Level::Hard: return tr("Heuristic search, up to 5 plies or 50 ms.", "手工评估，最多搜索 5 层或 50 ms");
    case Level::Master: return tr("Value network, 50 ms per move.", "价值网络，限时搜索 50 ms");
    case Level::Custom: return "";
    }
    return "";
}
constexpr Rectangle LANGUAGE{878, 20, 168, 44};

Rectangle levelRect(int i) { return {666.f + (i % 3) * 130, 293.f + (i / 3) * 59, 120, 49}; }
Rectangle optionRect(int i) { return {666, 337.f + i * 48, 380, 44}; }

enum class Page { Menu, Opening, Game, Saves, SavedResult, Replay };
struct GuiState {
    Page page = Page::Menu;
    std::optional<LocalGame> game;
    std::optional<int> sourceSave;
    SaveScreen saves;
    Page returnFromSaves = Page::Menu, returnFromReplay = Page::Game;
    Replay replay;
    int openingSide = RED;
    OpeningOrder opening = DEFAULT_OPENING;
    ComputerSettings settings;
    std::mt19937 setupRandom{std::random_device{}()};
    std::optional<Position> selected;
    std::optional<Move> hint;
    std::optional<MoveAnalysis> analysis;
    bool analyzing = false;
    double computerAt = 0;
    std::optional<ValueNetwork> network;
    std::future<LocalGame> reply;
    bool discardReply = false;
    bool quit = false;
};

Board openingBoard(const GuiState& gui) {
    Board board{};
    const auto& squares = getOpeningSquares(gui.openingSide);
    for (std::size_t i = 0; i < squares.size(); ++i)
        board[squares[i].row][squares[i].col] = gui.openingSide * gui.opening[i];
    return board;
}

void resetTurn(GuiState& gui) {
    crystal::stopAnimation();
    gui.hint.reset();
    gui.selected.reset();
    gui.analysis.reset();
    gui.analyzing = false;
    gui.computerAt = GetTime() + .45;
    if (gui.reply.valid()) gui.discardReply = true;
    const auto& g = *gui.game;
    if (!hasWon(g.state) && g.die && g.state.currentSide == g.state.playerSide) {
        const auto moves = getLegalMoves(g.state, g.die);
        if (!moves.empty() && sameSquare(moves.front().from, moves.back().from))
            gui.selected = moves.front().from;
    }
}

void showSaves(GuiState& gui) {
    gui.returnFromSaves = gui.page;
    openSaveScreen(gui.saves, gui.sourceSave);
    gui.page = Page::Saves;
}

const LocalGame& replayedGame(const GuiState& gui) {
    return gui.returnFromReplay == Page::Game ? *gui.game : *gui.saves.preview;
}
void showReplay(GuiState& gui) {
    gui.returnFromReplay = gui.page;
    openReplay(gui.replay, replayedGame(gui));
    gui.page = Page::Replay;
}

void clickOpening(GuiState& gui, Vector2 mouse) {
    auto hit = [&](Rectangle rect) { return CheckCollisionPointRec(mouse, rect); };
    auto& settings = gui.settings;
    auto& opening = gui.opening;
    if (hit(BACK)) {
        gui.page = Page::Menu;
        return;
    }
    if (hit(PLAY_RED) || hit(PLAY_BLUE)) {
        gui.openingSide = hit(PLAY_RED) ? RED : BLUE;
        gui.selected.reset();
    }
    for (int i = 0; i < 6; ++i)
        if (hit(levelRect(i)) && (gui.network || Level(i) != Level::Master)) settings.level = Level(i);
    if (settings.level == Level::Custom) {
        if (hit(MODEL) && gui.network) settings.neural = !settings.neural;
        settings.depth = std::clamp(settings.depth + hit(DEPTH_UP) - hit(DEPTH_DOWN), 1, 12);
        settings.milliseconds =
            std::clamp(settings.milliseconds + 10 * (hit(TIME_UP) - hit(TIME_DOWN)), 10, 990);
    }
    if (hit(SHUFFLE)) {
        std::shuffle(opening.begin(), opening.end(), gui.setupRandom);
        gui.selected.reset();
    }
    if (auto square = squareAt(GAME_BOARD, openingBoard(gui), mouse)) {
        const auto& squares = getOpeningSquares(gui.openingSide);
        auto position = [&](Position p) {
            return std::find_if(squares.begin(), squares.end(), [&](Position q) { return sameSquare(p, q); }) -
                   squares.begin();
        };
        auto index = position(*square);
        if (index == int(squares.size())) return;
        if (gui.selected) {
            std::swap(opening[index], opening[position(*gui.selected)]);
            gui.selected.reset();
        } else
            gui.selected = square;
    }
    if (hit(START)) {
        gui.game = createLocalGame(gui.openingSide, opening, std::mt19937{gui.setupRandom()});
        gui.game->computer = settings;
        gui.sourceSave.reset();
        resetTurn(gui);
        gui.page = Page::Game;
    }
}

void selectMove(GuiState& gui, Position square) {
    auto& game = *gui.game;
    const auto moves = getLegalMoves(game.state, game.die);
    // A legal destination can itself be a candidate piece.
    for (const auto& move : moves)
        if (gui.selected && sameSquare(move.from, *gui.selected) && sameSquare(move.to, square) &&
            playPlayerMove(game, move)) {
            resetTurn(gui);
            crystal::animate(game.history.back().before.board, move);
            return;
        }
    gui.hint.reset();
    if (gui.selected && sameSquare(*gui.selected, square))
        gui.selected.reset();
    else
        for (auto m : moves)
            if (sameSquare(m.from, square)) gui.selected = square;
}

bool canUndo(const LocalGame& g) {
    return std::any_of(g.history.begin(), g.history.end(),
                       [](const TurnRecord& t) { return t.randomEngine.has_value(); });
}

void clickGame(GuiState& gui, Vector2 mouse) {
    auto& g = *gui.game;
    auto hit = [&](Rectangle rect) { return CheckCollisionPointRec(mouse, rect); };
    if (hit(BACK)) {
        gui.page = Page::Menu;
        return;
    }
    if (hit(SAVES)) {
        showSaves(gui);
        return;
    }
    if (hit(REPLAY) || (hasWon(g.state) && hit(ROLL))) {
        showReplay(gui);
        return;
    }
    if (hit(UNDO) && !gui.analyzing) {
        if (undoLocalMove(g)) resetTurn(gui);
        return;
    }
    if (hasWon(g.state) || g.state.currentSide != g.state.playerSide) return;
    if (!g.die) {
        if (hit(ROLL)) {
            rollLocalDie(g);
            resetTurn(gui);
        }
        return;
    }
    if (hit(GAME_TAB)) {
        gui.analyzing = false;
        return;
    }
    if (hit(ANALYSIS_TAB) || (hit(HINT) && !gui.analyzing)) {
        if (!gui.analysis) gui.analysis = analyzeMoves(g.state, g.die);
        gui.analyzing = hit(ANALYSIS_TAB);
        gui.hint = gui.analysis->ranked.front().result.move;
        gui.selected = gui.hint->from;
        return;
    }
    if (gui.analyzing) {
        const auto& rows = gui.analysis->ranked;
        for (int i = 0; i < int(rows.size()); ++i)
            if (hit(optionRect(i))) {
                gui.hint = rows[i].result.move;
                gui.selected = gui.hint->from;
            }
    }
    if (auto square = squareAt(GAME_BOARD, g.state.board, mouse)) selectMove(gui, *square);
}

void handleClick(GuiState& gui, Vector2 mouse) {
    auto hit = [&](Rectangle rect) { return CheckCollisionPointRec(mouse, rect); };
    switch (gui.page) {
    case Page::Menu:
        if (hit(LANGUAGE))
            setChinese(mouse.x >= LANGUAGE.x + LANGUAGE.width / 2 + 6);
        else if (hit(NEW_GAME)) {
            gui.page = Page::Opening;
            gui.selected.reset();
            gui.opening = DEFAULT_OPENING;
        } else if (hit(CONTINUE_GAME) && gui.game) {
            gui.page = Page::Game;
            resetTurn(gui);
        } else if (hit(SAVE_FILES))
            showSaves(gui);
        else if (hit(EXIT_GAME))
            gui.quit = true;
        break;
    case Page::Opening: clickOpening(gui, mouse); break;
    case Page::Game: clickGame(gui, mouse); break;
    case Page::Saves:
        switch (clickSaveScreen(gui.saves, mouse, gui.game, gui.sourceSave)) {
        case SaveScreenResult::Back: gui.page = gui.returnFromSaves; break;
        case SaveScreenResult::Loaded:
            resetTurn(gui);
            gui.page = Page::Game;
            break;
        case SaveScreenResult::ViewResult: gui.page = Page::SavedResult; break;
        case SaveScreenResult::Replay: showReplay(gui); break;
        case SaveScreenResult::Stay: break;
        }
        break;
    case Page::SavedResult:
        if (hit(BACK))
            gui.page = Page::Saves;
        else if (hit(ROLL) || hit(REPLAY))
            showReplay(gui);
        break;
    case Page::Replay: break;
    }
}

// The worker only sees a snapshot. A load, undo or new game invalidates its result.
void advanceComputer(GuiState& gui) {
    auto& game = *gui.game;
    if (gui.reply.valid()) {
        if (gui.reply.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            auto played = gui.reply.get();
            if (!gui.discardReply) {
                game = std::move(played);
                resetTurn(gui);
                crystal::animate(game.history.back().before.board, game.history.back().move);
            }
        }
        return;
    }
    if (game.state.currentSide == game.state.playerSide || hasWon(game.state)) return;
    if (!game.die) rollLocalDie(game);
    if (GetTime() < gui.computerAt) return;
    gui.discardReply = false;
    const auto* network = gui.network ? &*gui.network : nullptr;
    gui.reply = std::async(std::launch::async, [snapshot = game, network]() mutable {
        const auto move = computerReply(snapshot, network);
        playComputerMove(snapshot, move);
        return std::move(snapshot);
    });
}

void drawMenu(const GuiState& gui) {
    static const Board sample = createGame(RED, DEFAULT_OPENING, {4, 5, 6, 3, 2, 1}).board;
    drawBoard(GAME_BOARD, gui.game ? gui.game->state.board : sample);
    header(tr("Menu", "主菜单"));
    drawLanguageSwitch(LANGUAGE);
    drawCenteredText(tr("Drag to rotate   ·   Scroll to zoom   ·   F11 full screen",
                        "拖动旋转   /   滚轮缩放   /   F11 全屏"),
                     336, 708, 19, MUTED);
    drawCenteredText(tr("Einstein Chess", "爱因斯坦棋"), 856, 172, 52, INK);
    drawCenteredText(
        tr("5 × 5 board    ·    One die    ·    Red moves first", "5 × 5 棋盘   /   六面骰   /   红方先行"),
        856, 229, 19, GOLD);
    drawButton(NEW_GAME, tr("New game", "新对局"));
    drawButton(CONTINUE_GAME,
               gui.game && hasWon(gui.game->state) ? tr("View result", "查看终局")
                                                   : tr("Resume game", "继续对局"),
               gui.game.has_value(), TINT);
    drawButton(SAVE_FILES, tr("Saves & replays", "存档与复盘"), true, SOFT);
    drawButton(EXIT_GAME, tr("Quit", "退出"), true, SOFT);
}

void drawOpening(const GuiState& gui) {
    drawBoard(GAME_BOARD, openingBoard(gui), gui.selected);
    header(tr("Game setup", "新对局  /  布阵"));
    drawButton(BACK, tr("Back", "返回"), true, SOFT);
    label(tr("Click two pieces to swap them.", "依次点击两枚棋子交换位置"), 76, 698, 21, MUTED);
    drawButton(SHUFFLE, tr("Shuffle", "随机布阵"), true, TINT);
    label(tr("Choose your side", "选择阵营"), PANEL, 118, 26);
    drawButton(PLAY_RED, tr("Red  ·  First", "红方先手"), true, gui.openingSide == RED ? RED_PIECE : SOFT);
    drawButton(PLAY_BLUE, tr("Blue  ·  Second", "蓝方后手"), true, gui.openingSide == BLUE ? BLUE_PIECE : SOFT);
    label(tr("Difficulty", "电脑难度"), PANEL, 245, 26);
    const auto& cfg = gui.settings;
    for (int i = 0; i < 6; ++i)
        drawButton(levelRect(i), levelName(i), i != int(Level::Master) || bool(gui.network),
                   i == int(cfg.level) ? GOLD : SOFT);
    if (cfg.level == Level::Custom) {
        drawButton(MODEL,
                   cfg.neural ? tr("Evaluation   ·   Value network", "评估模型   价值网络")
                              : tr("Evaluation   ·   Heuristic", "评估模型   手工评估"),
                   bool(gui.network), TINT);
        label(tr("Search depth", "最大搜索深度"), PANEL, 499, 21);
        label(tr("Time limit (ms)", "时间上限 (ms)"), PANEL, 552, 21);
        drawButton(DEPTH_DOWN, "-", cfg.depth > 1, SOFT);
        drawButton(DEPTH_UP, "+", cfg.depth < 12, SOFT);
        drawButton(TIME_DOWN, "-", cfg.milliseconds > 10, SOFT);
        drawButton(TIME_UP, "+", cfg.milliseconds < 990, SOFT);
        drawCenteredText(TextFormat("%d", cfg.depth), 961, 510, 21, INK);
        drawCenteredText(TextFormat("%d", cfg.milliseconds), 961, 563, 21, INK);
    } else
        label(description(cfg.level), PANEL, 442, 22, MUTED);
    if (!gui.network)
        label(tr("Value weights unavailable. Using heuristic evaluation.",
                 "未找到价值权重，仅使用手工评估"), PANEL, 594, 19, GOLD);
    drawButton(START, tr("Start game", "开始对局"));
}

void drawPieces(const GameState& state, int side, int y) {
    label(side == state.playerSide ? tr("You", "你") : tr("AI", "电脑"), PANEL, y - 12, 22);
    for (int n = 1; n <= 6; ++n) {
        int x = PANEL + 57 + n * 49;
        if (state.piecePositions.count(side * n))
            disc(x, y, 17, side * n);
        else {
            DrawCircleLines(x, y, 16, MUTED);
            drawCenteredText(TextFormat("%d", n), x, y, 20, MUTED, true);
            DrawLine(x - 12, y + 11, x + 12, y - 11, MUTED);
        }
    }
}

void drawAnalysis(const GuiState& gui, const GameState& state) {
    const auto& a = *gui.analysis;
    label(TextFormat(tr("Depth 3    ·    %.2f ms    ·    Score for %s", "搜索 3 层   %.2f ms   /   %s评分"),
                     a.milliseconds, sideName(state.currentSide)),
          PANEL, 298, 20, MUTED);
    for (int i = 0; i < int(a.ranked.size()); ++i) {
        const auto& candidate = a.ranked[i];
        const auto& result = candidate.result;
        const auto m = result.move;
        const auto rect = optionRect(i);
        bool active = gui.hint && sameSquare(gui.hint->from, m.from) && sameSquare(gui.hint->to, m.to);
        box(rect, active ? TINT : CheckCollisionPointRec(uiMouse(), rect) ? SOFT : BACKGROUND);
        int y = int(rect.y) + 22;
        disc(PANEL + 24, y, 14, state.board[m.from.row][m.from.col]);
        label(TextFormat("> (%d,%d)", m.to.col + 1, m.to.row + 1), PANEL + 50, y - 10, 21);
        if (result.winsImmediately)
            label(tr("Win now", "立即获胜"), PANEL + 161, y - 10, 19, GREEN);
        else if (candidate.losingRolls)
            label(TextFormat(tr("Risk %d/6", "危险 %d/6"), candidate.losingRolls), PANEL + 161, y - 10, 19,
                  GOLD);
        label(TextFormat("%+.2f", result.score), PANEL + 285, y - 11, 21, INK);
    }
    label(tr("Select a move to preview it on the board.", "点击行预览，在棋盘上落子"), PANEL, 645, 20, GREEN);
    label(tr("Risk shows how many rolls win for the AI.", "危险表示对手下一手可获胜的骰点占比"), PANEL, 682, 19,
          MUTED);
}

void drawGame(const GuiState& gui, bool saved = false) {
    const auto& game = saved ? *gui.saves.preview : *gui.game;
    const auto& state = game.state;
    const bool finished = hasWon(state), player = state.currentSide == state.playerSide;
    const bool ready = player && game.die && !finished;
    const auto moves = ready ? getLegalMoves(state, game.die) : std::vector<Move>{};
    const auto last = game.history.empty() ? std::optional<Move>{} : game.history.back().move;
    drawBoard(GAME_BOARD, state.board, ready ? gui.selected : std::nullopt, moves,
              ready ? gui.hint : std::nullopt, last);
    header(TextFormat(tr("%s   /   Move %d", "%s / 第%d手"),
                      saved ? tr("Result", "存档终局") : tr("Vs AI", "人机对弈"),
                      int(game.history.size()) + !finished));
    drawButton(REPLAY, tr("Replay", "复盘"), true, SOFT);
    if (!saved) drawButton(SAVES, tr("Saves", "存档"), true, SOFT);
    drawButton(BACK, saved ? tr("Back", "返回") : tr("Menu", "主菜单"), true, SOFT);
    if (!finished)
        boardLegend();
    else
        drawCenteredText(tr("Game over", "对局结束"), 336, 708, 23, GREEN);
    const bool missing = usesNetwork(game.computer) && !gui.network;
    if (missing)
        label(tr("Value weights unavailable. Using heuristics.", "价值权重缺失，改用手工评估"),
              PANEL, 120, 20, GOLD);
    else
        label(TextFormat(tr("You play %s    ·    %s AI", "你执%s  /  电脑 · %s"), sideName(state.playerSide),
                         levelName(int(game.computer.level))),
              PANEL, 120, 20, MUTED);
    if (finished) {
        label(TextFormat(tr("%s wins", "%s获胜"), sideName(state.currentSide)), PANEL, 174, 43,
              state.currentSide == RED ? RED_PIECE : BLUE_PIECE);
        label(player ? tr("You won", "你赢了") : tr("The AI won", "电脑获胜"), PANEL, 240, 24, MUTED);
        drawPieces(state, state.playerSide, 360);
        drawPieces(state, -state.playerSide, 425);
        drawButton(ROLL, tr("Review game", "查看复盘与分析"));
        if (!saved) drawButton(UNDO, tr("Undo", "悔棋"), canUndo(game), TINT);
        return;
    }
    label(player ? tr("Your turn", "轮到你了") : tr("AI thinking", "电脑思考中"), PANEL, 156, 43);
    dice(1000, 165, game.die);
    const Rectangle active = gui.analyzing ? ANALYSIS_TAB : GAME_TAB;
    DrawRectangle(PANEL, 278, PANEL_WIDTH, 2, EDGE);
    DrawRectangle(int(active.x), 276, int(active.width), 4, GREEN);
    drawCenteredText(tr("Play", "对弈"), 717, 251, 23, gui.analyzing ? MUTED : GREEN);
    drawCenteredText(tr("Analysis", "走法分析"), 857, 251, 23, gui.analyzing ? GREEN : ready ? MUTED : GRAY);
    if (gui.analyzing) {
        drawAnalysis(gui, state);
        return;
    }
    if (ready) {
        const auto first = moves.front().from, lastFrom = moves.back().from;
        int a = std::abs(state.board[first.row][first.col]),
            b = std::abs(state.board[lastFrom.row][lastFrom.col]);
        if (a != b)
            label(TextFormat(tr("Rolled %d. Move %d or %d.", "掷出 %d 点，可走 %d 或 %d 号"), game.die, a, b),
                  PANEL, 307, 25);
        else
            label(TextFormat(tr("Rolled %d. Move piece %d.", "掷出 %d 点，可走 %d 号"), game.die, a), PANEL,
                  307, 25);
        if (gui.hint)
            label(TextFormat(tr("Try moving %d to (%d, %d).", "建议 %d 号走到 (%d,%d)"),
                             std::abs(state.board[gui.hint->from.row][gui.hint->from.col]),
                             gui.hint->to.col + 1, gui.hint->to.row + 1),
                  PANEL, 351, 21, GREEN);
        else if (gui.selected)
            label(TextFormat(tr("Choose a destination for piece %d.", "已选 %d 号，点击目标格走棋"),
                             std::abs(state.board[gui.selected->row][gui.selected->col])),
                  PANEL, 351, 21, MUTED);
        else
            label(tr("Select a highlighted piece.", "请选择一枚可走的棋子"), PANEL, 351, 21, MUTED);
    } else {
        label(player ? tr("Roll to see which piece can move.", "掷骰决定可走的棋子")
                     : TextFormat(tr("The AI rolled %d.", "电脑掷出 %d 点"), game.die),
              PANEL, 307, 25);
        if (last) {
            const auto& turn = game.history.back();
            label(
                TextFormat(tr("%s rolled %d    ·    (%d, %d) to (%d, %d)", "上手 %s掷 %d   (%d,%d) > (%d,%d)"),
                           sideName(turn.before.currentSide), turn.die, last->from.col + 1, last->from.row + 1,
                           last->to.col + 1, last->to.row + 1),
                PANEL, 351, 20, MUTED);
        }
    }
    drawPieces(state, state.playerSide, 422);
    DrawRectangle(PANEL, 453, PANEL_WIDTH, 2, EDGE);
    drawPieces(state, -state.playerSide, 485);
    if (!game.die && player)
        drawButton(ROLL, tr("Roll the die    [Space]", "掷骰子    [Space]"));
    else if (ready && !state.piecePositions.count(state.playerSide * game.die))
        label(tr("That piece is out. Play a nearby number.", "同号棋子已出局，改走最近的存活编号"), PANEL, 551,
              19, MUTED);
    drawButton(HINT, tr("Hint    [H]", "提示    [H]"), ready, ready ? GOLD : SOFT);
    drawButton(UNDO, tr("Undo", "悔棋"), canUndo(game), TINT);
    drawCenteredText(tr("Drag to rotate   ·   Scroll to zoom   ·   F11 full screen",
                        "拖动旋转   /   滚轮缩放   /   F11 全屏"),
                     856, 713, 17, MUTED);
}

void drawPage(const GuiState& gui) {
    switch (gui.page) {
    case Page::Menu: drawMenu(gui); break;
    case Page::Opening: drawOpening(gui); break;
    case Page::Game: drawGame(gui); break;
    case Page::Saves: drawSaveScreen(gui.saves, gui.game.has_value(), gui.sourceSave); break;
    case Page::SavedResult: drawGame(gui, true); break;
    case Page::Replay: drawReplay(gui.replay, replayedGame(gui)); break;
    }
    if (gui.page != Page::Saves) crystal::controls();
}

void update(GuiState& gui) {
    const auto mouse = uiMouse();
    const bool click =
        crystal::processInput(mouse, IsMouseButtonPressed(MOUSE_BUTTON_LEFT), gui.page != Page::Saves);
    if (IsKeyPressed(KEY_F2)) {
        toggleLanguage();
        gui.saves.message.clear();
    }
    if (IsKeyPressed(KEY_F11)) ToggleBorderlessWindowed();
    if (gui.page == Page::Replay) {
        if (updateReplay(gui.replay, replayedGame(gui), mouse, click)) gui.page = gui.returnFromReplay;
        return;
    }
    if (click)
        handleClick(gui, mouse);
    else if (IsKeyPressed(KEY_ESCAPE)) {
        if (gui.page == Page::Saves) {
            if (gui.saves.confirmation)
                gui.saves.confirmation.reset();
            else
                gui.page = gui.returnFromSaves;
        } else if (gui.page == Page::SavedResult)
            gui.page = Page::Saves;
        else if (gui.page == Page::Game && gui.analyzing)
            gui.analyzing = false;
        else if (gui.page == Page::Menu)
            gui.quit = true;
        else
            gui.page = Page::Menu;
    } else if (gui.page == Page::Game) {
        if (IsKeyPressed(KEY_SPACE) && !hasWon(gui.game->state)) clickGame(gui, {ROLL.x, ROLL.y});
        if (IsKeyPressed(KEY_H) && !gui.analyzing) clickGame(gui, {HINT.x, HINT.y});
        if (IsKeyPressed(KEY_Z) && (IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL)))
            if (undoLocalMove(*gui.game)) resetTurn(gui);
    }
    if (gui.page == Page::Game) advanceComputer(gui);
}
} // namespace

int main() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT);
    InitWindow(WIDTH, HEIGHT, "Einstein Chess");
    if (!IsWindowReady()) return 1;
    SetWindowMinSize(770, 532);
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);
    initFonts();
    GuiState gui;
    std::ifstream weights(std::filesystem::path(GetApplicationDirectory()) / "value-student-a2-64.txt");
    if (weights) gui.network = readValueNetwork(weights);
    while (!gui.quit && !WindowShouldClose()) {
        update(gui);
        BeginDrawing();
        ClearBackground(BACKGROUND);
        BeginMode2D(uiCamera());
        drawPage(gui);
        EndMode2D();
        EndDrawing();
    }
    freeFonts();
    CloseWindow();
    return 0;
}
