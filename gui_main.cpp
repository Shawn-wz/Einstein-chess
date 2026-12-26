#include "gui_analysis.h"
#include "gui_audio.h"
#include "gui_help.h"
#include "gui_replay.h"
#include "gui_crystal.h"
#include "gui_saves.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <future>
#include <string>
#include <vector>

// GLFW is linked with raylib. Take over the window close callback so a close
// request can open the quit prompt and be cleared again when the prompt is cancelled.
extern "C" void* glfwGetCurrentContext(void);
extern "C" void glfwSetWindowShouldClose(void* window, int value);
extern "C" void* glfwSetWindowCloseCallback(void* window, void (*callback)(void*));

namespace {
bool closeRequested = false;
void onWindowClose(void*) { closeRequested = true; }

constexpr Rectangle NEW_GAME{666, 286, 380, 63}, CONTINUE_GAME{666, 364, 380, 63},
    SAVE_FILES{666, 442, 380, 63}, EXIT_GAME{666, 520, 380, 63}, HELP_MENU{666, 601, 380, 52},
    MENU_SOUND{822, 20, 44, 44};
constexpr Rectangle PLAY_RED{666, 163, 182, 48}, PLAY_BLUE{864, 163, 182, 48}, START{666, 628, 380, 58},
    SHUFFLE{412, 686, 184, 46};
constexpr Rectangle MODEL{666, 433, 380, 44}, DEPTH_DOWN{876, 489, 48, 43}, DEPTH_UP{998, 489, 48, 43},
    TIME_DOWN{876, 542, 48, 43}, TIME_UP{998, 542, 48, 43};
constexpr Rectangle SAVES{808, 20, 106, 44}, REPLAY{684, 20, 106, 44};
constexpr Rectangle GAME_TAB{666, 226, 102, 54}, ANALYSIS_TAB{788, 226, 139, 54}, ROLL{666, 532, 380, 57},
    HINT{666, 622, 180, 57}, UNDO{862, 622, 184, 57};
constexpr Rectangle CONFIRM_CARD{250, 226, 600, 308}, CONFIRM_SAVE{276, 458, 176, 52},
    CONFIRM_DISCARD{470, 458, 176, 52}, CONFIRM_CANCEL{664, 458, 160, 52};
constexpr char SETTINGS_PATH[] = "save/gui-settings.txt";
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

enum class Page { Menu, Opening, Game, Saves, SavedResult, Replay, Help };
enum class Confirm { None, Quit, NewGame, Rematch };
struct GuiState {
    Page page = Page::Menu;
    std::optional<LocalGame> game;
    std::optional<int> sourceSave;
    SaveScreen saves;
    Page returnFromSaves = Page::Menu, returnFromReplay = Page::Game, returnFromHelp = Page::Menu;
    Replay replay;
    int openingSide = RED;
    OpeningOrder opening = DEFAULT_OPENING;
    ComputerSettings settings;
    std::mt19937 setupRandom{std::random_device{}()};
    std::optional<Position> selected;
    std::optional<Move> hint;
    std::optional<MoveAnalysis> analysis;
    bool analyzing = false;
    AnalysisEngine analyzer;
    std::uint64_t analysisToken = 0;
    std::optional<std::future<MoveAnalysis>> analysisTask;
    std::uint64_t analysisTaskToken = 0;
    std::vector<std::future<MoveAnalysis>> retiredAnalysis;
    double computerAt = 0;
    std::optional<ValueNetwork> network;
    std::future<LocalGame> reply;
    bool discardReply = false;
    bool dirty = false;
    Confirm confirm = Confirm::None;
    std::string confirmError;
    bool quit = false;
};

// Parse a decimal integer setting and return fallback for malformed text.
int settingNumber(const std::string& value, int fallback) {
    int result = 0;
    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), result);
    return parsed.ec == std::errc{} && parsed.ptr == value.data() + value.size() ? result : fallback;
}

// Read saved preferences from save/gui-settings.txt; missing keys keep their defaults.
void loadSettings(GuiState& gui) {
    std::ifstream input(SETTINGS_PATH);
    std::string line;
    while (std::getline(input, line)) {
        const auto split = line.find('=');
        if (split == std::string::npos) continue;
        const std::string key = line.substr(0, split), value = line.substr(split + 1);
        if (key == "language") {
            setChinese(value == "zh");
        } else if (key == "sound") {
            audio::setMuted(value == "off");
        } else if (key == "level") {
            const int level = settingNumber(value, -1);
            if (level >= 0 && level <= int(Level::Custom)) gui.settings.level = Level(level);
        } else if (key == "neural") {
            gui.settings.neural = value == "1";
        } else if (key == "depth") {
            gui.settings.depth = std::clamp(settingNumber(value, gui.settings.depth), 1, 12);
        } else if (key == "ms") {
            gui.settings.milliseconds =
                std::clamp(settingNumber(value, gui.settings.milliseconds), 10, 990);
        }
    }
}

// Write the language, sound, and computer preferences to save/gui-settings.txt.
void saveSettings(const GuiState& gui) {
    std::error_code error;
    std::filesystem::create_directory("save", error);
    std::ofstream output(SETTINGS_PATH);
    if (!output) return;
    const auto& cfg = gui.settings;
    output << "language=" << (isChinese() ? "zh" : "en") << '\n'
           << "sound=" << (audio::muted() ? "off" : "on") << '\n'
           << "level=" << int(cfg.level) << '\n'
           << "neural=" << (cfg.neural ? 1 : 0) << '\n'
           << "depth=" << cfg.depth << '\n'
           << "ms=" << cfg.milliseconds << '\n';
}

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
    ++gui.analysisToken;
    if (gui.analysisTask) {
        gui.retiredAnalysis.push_back(std::move(*gui.analysisTask));
        gui.analysisTask.reset();
    }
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
    openReplay(gui.replay, replayedGame(gui), gui.analyzer);
    gui.page = Page::Replay;
}

// Enter the setup page for a fresh game with the default opening.
void openOpening(GuiState& gui) {
    gui.page = Page::Opening;
    gui.selected.reset();
    gui.opening = DEFAULT_OPENING;
}

// Read the player's opening order from the starting board of a game.
// Fall back to the default order when the start board does not hold a full 1-6 placement.
OpeningOrder playerOpening(const LocalGame& game) {
    const int side = game.state.playerSide;
    const Board& start = game.history.empty() ? game.state.board : game.history.front().before.board;
    const auto& squares = getOpeningSquares(side);
    OpeningOrder order{};
    bool seen[PIECES_PER_SIDE + 1] = {};
    for (std::size_t i = 0; i < squares.size(); ++i) {
        const int piece = start[squares[i].row][squares[i].col] * side;
        if (piece < 1 || piece > PIECES_PER_SIDE || seen[piece]) return DEFAULT_OPENING;
        seen[piece] = true;
        order[i] = piece;
    }
    return order;
}

// Start a fresh game with the same side, difficulty, and player opening.
void playAgain(GuiState& gui) {
    const LocalGame& last = *gui.game;
    const int side = last.state.playerSide;
    const OpeningOrder order = playerOpening(last);
    const ComputerSettings settings = last.computer;
    gui.openingSide = side;
    gui.opening = order;
    gui.game = createLocalGame(side, order, std::mt19937{gui.setupRandom()});
    gui.game->computer = settings;
    gui.sourceSave.reset();
    gui.dirty = false;
    resetTurn(gui);
    gui.page = Page::Game;
}

// Save the active game to its source slot, or to a new slot when it has none.
// Clear the unsaved flag and remember a new slot. Return false if writing fails.
bool saveCurrentGame(GuiState& gui) {
    if (!gui.game) return false;
    if (gui.sourceSave) {
        if (!overwriteSave(*gui.game, *gui.sourceSave)) return false;
    } else {
        const auto path = saveGame(*gui.game);
        if (!path) return false;
        if (const auto saved = saveNumberFromPath(*path)) gui.sourceSave = saved;
    }
    gui.dirty = false;
    return true;
}

// Quit directly when there is nothing unsaved; otherwise open the confirmation dialog.
void requestQuit(GuiState& gui) {
    if (gui.game && gui.dirty) {
        gui.confirm = Confirm::Quit;
        gui.confirmError.clear();
    } else {
        gui.quit = true;
    }
}

// Flip the sound preference and save it; unmuting plays a click as feedback.
void toggleSound(GuiState& gui) {
    const bool turningOn = audio::muted();
    audio::setMuted(!turningOn);
    if (turningOn) audio::play(Cue::Click);
    saveSettings(gui);
}

// Answer the unsaved-progress dialog with save, discard, or cancel.
void clickConfirm(GuiState& gui, Vector2 mouse) {
    auto hit = [&](Rectangle rect) { return CheckCollisionPointRec(mouse, rect); };
    const Confirm action = gui.confirm;
    if (hit(CONFIRM_CANCEL)) {
        audio::play(Cue::Click);
        gui.confirm = Confirm::None;
        gui.confirmError.clear();
        return;
    }
    if (hit(CONFIRM_SAVE)) {
        audio::play(Cue::Click);
        if (!saveCurrentGame(gui)) {
            gui.confirmError = tr("Could not save the game.", "无法保存当前对局。");
            return;
        }
    } else if (hit(CONFIRM_DISCARD)) {
        audio::play(Cue::Click);
    } else {
        return;
    }
    gui.confirm = Confirm::None;
    if (action == Confirm::Quit) gui.quit = true;
    else if (action == Confirm::NewGame) openOpening(gui);
    else playAgain(gui);
}

// Start the move analysis for the pending player roll and preview one row.
// The worker sees a snapshot; a load, undo or new game invalidates its result.
void openAnalysis(GuiState& gui, bool tab) {
    auto& game = *gui.game;
    gui.analyzing = tab;
    if (!gui.analysis) {
        if (!gui.analysisTask) {
            gui.analysisTaskToken = gui.analysisToken;
            gui.analysisTask.emplace(
                std::async(std::launch::async, [engine = &gui.analyzer, state = game.state, die = game.die]() {
                    return engine->analyzeMoves(state, die);
                }));
        }
        return;
    }
    if (!gui.analysis->ranked.empty()) {
        gui.hint = gui.analysis->ranked.front().result.move;
        gui.selected = gui.hint->from;
    }
}

// Toggle the analysis tab for the current roll when the player can move.
void toggleAnalysis(GuiState& gui) {
    const auto& game = *gui.game;
    if (hasWon(game.state) || game.state.currentSide != game.state.playerSide || !game.die) return;
    audio::play(Cue::Click);
    if (gui.analyzing) gui.analyzing = false;
    else openAnalysis(gui, true);
}

// Preview ranked candidate number n (zero-based) of the open move analysis.
void selectAnalysisRow(GuiState& gui, int n) {
    if (!gui.analysis || n < 0 || n >= int(gui.analysis->ranked.size())) return;
    gui.hint = gui.analysis->ranked[n].result.move;
    gui.selected = gui.hint->from;
    audio::play(Cue::Select);
}

// Map number keys 1 to 6 to analysis rows.
void selectAnalysisKey(GuiState& gui) {
    constexpr int digitKeys[] = {KEY_ONE, KEY_TWO, KEY_THREE, KEY_FOUR, KEY_FIVE, KEY_SIX};
    for (int n = 0; n < 6; ++n)
        if (IsKeyPressed(digitKeys[n])) selectAnalysisRow(gui, n);
}

void clickOpening(GuiState& gui, Vector2 mouse) {
    auto hit = [&](Rectangle rect) { return CheckCollisionPointRec(mouse, rect); };
    auto& settings = gui.settings;
    auto& opening = gui.opening;
    if (hit(BACK)) {
        audio::play(Cue::Click);
        gui.page = Page::Menu;
        return;
    }
    if (hit(PLAY_RED) || hit(PLAY_BLUE)) {
        audio::play(Cue::Select);
        gui.openingSide = hit(PLAY_RED) ? RED : BLUE;
        gui.selected.reset();
    }
    bool settingsChanged = false;
    for (int i = 0; i < 6; ++i)
        if (hit(levelRect(i)) && (gui.network || Level(i) != Level::Master) && settings.level != Level(i)) {
            settings.level = Level(i);
            settingsChanged = true;
            audio::play(Cue::Click);
        }
    if (settings.level == Level::Custom) {
        if (hit(MODEL) && gui.network) {
            settings.neural = !settings.neural;
            settingsChanged = true;
            audio::play(Cue::Click);
        }
        const int depth = std::clamp(settings.depth + hit(DEPTH_UP) - hit(DEPTH_DOWN), 1, 12);
        if (depth != settings.depth) {
            settings.depth = depth;
            settingsChanged = true;
            audio::play(Cue::Click);
        }
        const int milliseconds =
            std::clamp(settings.milliseconds + 10 * (hit(TIME_UP) - hit(TIME_DOWN)), 10, 990);
        if (milliseconds != settings.milliseconds) {
            settings.milliseconds = milliseconds;
            settingsChanged = true;
            audio::play(Cue::Click);
        }
    }
    if (settingsChanged) saveSettings(gui);
    if (hit(SHUFFLE)) {
        audio::play(Cue::Click);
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
            audio::play(Cue::Move);
            std::swap(opening[index], opening[position(*gui.selected)]);
            gui.selected.reset();
        } else {
            audio::play(Cue::Select);
            gui.selected = square;
        }
    }
    if (hit(START)) {
        audio::play(Cue::Click);
        gui.game = createLocalGame(gui.openingSide, opening, std::mt19937{gui.setupRandom()});
        gui.game->computer = settings;
        gui.sourceSave.reset();
        gui.dirty = false;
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
            const bool captured = game.history.back().before.board[move.to.row][move.to.col] != 0;
            const bool finished = hasWon(game.state);
            gui.dirty = true;
            audio::play(finished ? Cue::Win : captured ? Cue::Capture : Cue::Move);
            resetTurn(gui);
            crystal::animate(game.history.back().before.board, move);
            return;
        }
    gui.hint.reset();
    if (gui.selected && sameSquare(*gui.selected, square)) {
        audio::play(Cue::Click);
        gui.selected.reset();
        return;
    }
    for (auto m : moves)
        if (sameSquare(m.from, square)) {
            audio::play(Cue::Select);
            gui.selected = square;
            return;
        }
}

bool canUndo(const LocalGame& g) {
    return std::any_of(g.history.begin(), g.history.end(),
                       [](const TurnRecord& t) { return t.randomEngine.has_value(); });
}

void clickGame(GuiState& gui, Vector2 mouse) {
    auto& g = *gui.game;
    auto hit = [&](Rectangle rect) { return CheckCollisionPointRec(mouse, rect); };
    if (hit(BACK)) {
        audio::play(Cue::Click);
        gui.page = Page::Menu;
        return;
    }
    if (hit(SAVES)) {
        audio::play(Cue::Click);
        showSaves(gui);
        return;
    }
    if (hit(REPLAY) || (hasWon(g.state) && hit(HINT))) {
        audio::play(Cue::Click);
        showReplay(gui);
        return;
    }
    if (hasWon(g.state) && hit(ROLL)) {
        audio::play(Cue::Click);
        if (gui.dirty) {
            gui.confirm = Confirm::Rematch;
            gui.confirmError.clear();
        } else {
            playAgain(gui);
        }
        return;
    }
    if (hit(UNDO) && !gui.analyzing) {
        if (undoLocalMove(g)) {
            audio::play(Cue::Undo);
            gui.dirty = true;
            resetTurn(gui);
        }
        return;
    }
    if (hasWon(g.state) || g.state.currentSide != g.state.playerSide) return;
    if (!g.die) {
        if (hit(ROLL)) {
            rollLocalDie(g);
            audio::play(Cue::Roll);
            gui.dirty = true;
            resetTurn(gui);
        }
        return;
    }
    if (hit(GAME_TAB)) {
        audio::play(Cue::Click);
        gui.analyzing = false;
        return;
    }
    if (hit(ANALYSIS_TAB) || (hit(HINT) && !gui.analyzing)) {
        audio::play(Cue::Click);
        openAnalysis(gui, hit(ANALYSIS_TAB));
        return;
    }
    if (gui.analyzing && gui.analysis) {
        const auto& rows = gui.analysis->ranked;
        for (int i = 0; i < int(rows.size()); ++i)
            if (hit(optionRect(i))) {
                selectAnalysisRow(gui, i);
                break;
            }
    }
    if (auto square = squareAt(GAME_BOARD, g.state.board, mouse)) selectMove(gui, *square);
}

void handleClick(GuiState& gui, Vector2 mouse) {
    if (gui.confirm != Confirm::None) {
        clickConfirm(gui, mouse);
        return;
    }
    auto hit = [&](Rectangle rect) { return CheckCollisionPointRec(mouse, rect); };
    switch (gui.page) {
    case Page::Menu:
        if (hit(LANGUAGE)) {
            setChinese(mouse.x >= LANGUAGE.x + LANGUAGE.width / 2 + 6);
            audio::play(Cue::Click);
            saveSettings(gui);
        } else if (hit(MENU_SOUND)) {
            toggleSound(gui);
        } else if (hit(HELP_MENU)) {
            audio::play(Cue::Click);
            gui.returnFromHelp = Page::Menu;
            gui.page = Page::Help;
        } else if (hit(NEW_GAME)) {
            audio::play(Cue::Click);
            if (gui.game && gui.dirty) {
                gui.confirm = Confirm::NewGame;
                gui.confirmError.clear();
            } else {
                openOpening(gui);
            }
        } else if (hit(CONTINUE_GAME) && gui.game) {
            audio::play(Cue::Click);
            gui.page = Page::Game;
            resetTurn(gui);
        } else if (hit(SAVE_FILES)) {
            audio::play(Cue::Click);
            showSaves(gui);
        } else if (hit(EXIT_GAME)) {
            audio::play(Cue::Click);
            requestQuit(gui);
        }
        break;
    case Page::Opening: clickOpening(gui, mouse); break;
    case Page::Game: clickGame(gui, mouse); break;
    case Page::Help:
        switch (clickHelp(mouse)) {
        case HelpResult::Back:
            audio::play(Cue::Click);
            gui.page = gui.returnFromHelp;
            break;
        case HelpResult::ToggledSound: toggleSound(gui); break;
        case HelpResult::Stay: break;
        }
        break;
    case Page::Saves: {
        const auto previousSource = gui.sourceSave;
        switch (clickSaveScreen(gui.saves, mouse, gui.game, gui.sourceSave)) {
        case SaveScreenResult::Back: gui.page = gui.returnFromSaves; break;
        case SaveScreenResult::Loaded:
            gui.dirty = false;
            resetTurn(gui);
            gui.page = Page::Game;
            break;
        case SaveScreenResult::Saved: gui.dirty = false; break;
        case SaveScreenResult::ViewResult: gui.page = Page::SavedResult; break;
        case SaveScreenResult::Replay: showReplay(gui); break;
        case SaveScreenResult::Stay:
            if (previousSource && !gui.sourceSave) gui.dirty = true;
            break;
        }
        break;
    }
    case Page::SavedResult:
        if (hit(BACK)) {
            audio::play(Cue::Click);
            gui.page = Page::Saves;
        } else if (hit(ROLL) || hit(REPLAY)) {
            audio::play(Cue::Click);
            showReplay(gui);
        }
        break;
    case Page::Replay: break;
    }
}

// Collect the background move analysis and apply it if its snapshot is still current.
void advanceAnalysis(GuiState& gui) {
    auto& retired = gui.retiredAnalysis;
    retired.erase(std::remove_if(retired.begin(), retired.end(), [](std::future<MoveAnalysis>& task) {
                      return task.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
                  }),
                  retired.end());
    if (!gui.analysisTask ||
        gui.analysisTask->wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return;
    MoveAnalysis result = gui.analysisTask->get();
    const bool current = gui.analysisTaskToken == gui.analysisToken;
    gui.analysisTask.reset();
    if (!current || !gui.game) return;
    gui.analysis = std::move(result);
    if (!gui.analysis->ranked.empty()) {
        gui.hint = gui.analysis->ranked.front().result.move;
        gui.selected = gui.hint->from;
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
                const auto& turn = game.history.back();
                const bool captured = turn.before.board[turn.move.to.row][turn.move.to.col] != 0;
                gui.dirty = true;
                audio::play(hasWon(game.state) ? Cue::Lose : captured ? Cue::Capture : Cue::Move);
                resetTurn(gui);
                crystal::animate(game.history.back().before.board, game.history.back().move);
            }
        }
        return;
    }
    if (game.state.currentSide == game.state.playerSide || hasWon(game.state)) return;
    if (!game.die) {
        rollLocalDie(game);
        gui.dirty = true;
        audio::play(Cue::Roll);
    }
    if (GetTime() < gui.computerAt) return;
    gui.discardReply = false;
    const auto* network = gui.network ? &*gui.network : nullptr;
    gui.reply = std::async(std::launch::async, [snapshot = game, network]() mutable {
        const auto move = computerReply(snapshot, network);
        playComputerMove(snapshot, move);
        return std::move(snapshot);
    });
}

// Draw the header speaker toggle shown on the menu page.
void drawSoundButton(Rectangle r) {
    const bool hover = CheckCollisionPointRec(uiMouse(), r);
    if (hover) SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
    const Color fill = hover ? ColorBrightness(SOFT, .12f) : SOFT;
    box(r, ColorBrightness(fill, .13f), 8);
    box({r.x + 1, r.y + 1, r.width - 2, r.height - 2}, fill, 7);
    const float cx = r.x + r.width * .5f, cy = r.y + r.height * .5f;
    const Color tone = audio::muted() ? MUTED : INK;
    const Vector2 cone[] = {{cx - 11, cy - 4}, {cx - 6, cy - 4}, {cx + 1, cy - 10},
                            {cx + 1, cy + 10}, {cx - 6, cy + 4}, {cx - 11, cy + 4}};
    fillPolygon(cone, 6, tone);
    if (audio::muted()) {
        DrawLineEx({cx - 2, cy - 8}, {cx + 10, cy + 8}, 2.4f, MUTED);
    } else {
        DrawRing({cx + 1, cy}, 6.5f, 8.f, -52, 52, 14, tone);
        DrawRing({cx + 1, cy}, 11.f, 12.5f, -52, 52, 16, tone);
    }
}

void drawMenu(const GuiState& gui) {
    static const Board sample = createGame(RED, DEFAULT_OPENING, {4, 5, 6, 3, 2, 1}).board;
    drawBoard(GAME_BOARD, gui.game ? gui.game->state.board : sample);
    header(tr("Menu", "主菜单"));
    drawLanguageSwitch(LANGUAGE);
    drawSoundButton(MENU_SOUND);
    drawCenteredText(tr("Drag to rotate   •   Scroll to zoom   •   F11 full screen   •   ? Help",
                        "拖动旋转   /   滚轮缩放   /   F11 全屏   /   ? 帮助"),
                     336, 708, 19, MUTED);
    drawCenteredText(tr("Einstein Chess", "爱因斯坦棋"), 856, 172, 52, INK);
    drawCenteredText(
        tr("5 × 5 board    •    One die    •    Red moves first", "5 × 5 棋盘   /   六面骰   /   红方先行"),
        856, 229, 19, GOLD);
    drawButton(NEW_GAME, tr("New game", "新对局"));
    drawButton(CONTINUE_GAME,
               gui.game && hasWon(gui.game->state) ? tr("View result", "查看终局")
                                                   : tr("Resume game", "继续对局"),
               gui.game.has_value(), TINT);
    drawButton(SAVE_FILES, tr("Saves & replays", "存档与复盘"), true, SOFT);
    drawButton(EXIT_GAME, tr("Quit", "退出"), true, SOFT);
    drawButton(HELP_MENU, tr("How to play", "玩法与操作"), true, TINT);
}

void drawOpening(const GuiState& gui) {
    drawBoard(GAME_BOARD, openingBoard(gui), gui.selected);
    if (auto square = squareAt(GAME_BOARD, openingBoard(gui), uiMouse())) {
        for (const Position& spot : getOpeningSquares(gui.openingSide))
            if (sameSquare(*square, spot)) {
                SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
                break;
            }
    }
    header(tr("Game setup", "新对局  /  布阵"));
    drawButton(BACK, tr("Back", "返回"), true, SOFT);
    label(tr("Click two pieces to swap them.", "依次点击两枚棋子交换位置"), 76, 698, 21, MUTED);
    drawButton(SHUFFLE, tr("Shuffle", "随机布阵"), true, TINT);
    label(tr("Choose your side", "选择阵营"), PANEL, 118, 26);
    drawButton(PLAY_RED, tr("Red  •  First", "红方先手"), true, gui.openingSide == RED ? RED_PIECE : SOFT);
    drawButton(PLAY_BLUE, tr("Blue  •  Second", "蓝方后手"), true, gui.openingSide == BLUE ? BLUE_PIECE : SOFT);
    label(tr("Difficulty", "电脑难度"), PANEL, 245, 26);
    const auto& cfg = gui.settings;
    for (int i = 0; i < 6; ++i)
        drawOption(levelRect(i), levelName(i), i == int(cfg.level), i != int(Level::Master) || bool(gui.network));
    if (cfg.level == Level::Custom) {
        drawOption(MODEL,
                   cfg.neural ? tr("Evaluation   •   Value network", "评估模型   价值网络")
                              : tr("Evaluation   •   Heuristic", "评估模型   手工评估"),
                   cfg.neural, bool(gui.network));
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
                 "未找到价值权重，仅使用手工评估"), PANEL, 594, 19, AMBER);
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
    if (!gui.analysis) {
        label(tr("Analyzing position...", "正在分析局面..."), PANEL, 298, 23, MUTED);
        return;
    }
    const auto& a = *gui.analysis;
    const bool percent = a.source != AnalysisSource::Heuristic;
    const char* source = a.source == AnalysisSource::Exact ? tr("exact", "精确")
                         : a.source == AnalysisSource::Network ? tr("est.", "估计")
                                                              : tr("heuristic", "手工");
    if (percent)
        label(TextFormat(tr("%s win %.1f%% (%s)", "%s胜率 %.1f%%（%s）"),
                         sideName(state.currentSide), a.position, source),
              PANEL, 286, 21, INK);
    else
        label(TextFormat(tr("%s score %+.2f (%s)", "%s评分 %+.2f（%s）"),
                         sideName(state.currentSide), a.position, source),
              PANEL, 286, 21, INK);
    const char* meta = a.source == AnalysisSource::Exact
        ? TextFormat(tr("Exact endgame table  •  %.1f ms", "残局精确表  •  %.1f ms"), a.milliseconds)
        : a.source == AnalysisSource::Network
            ? TextFormat(tr("Value network depth %d  •  %.1f ms", "价值网络 %d 层  •  %.1f ms"), a.depth,
                         a.milliseconds)
            : TextFormat(tr("Heuristic depth %d  •  %.1f ms", "手工评估 %d 层  •  %.1f ms"), a.depth,
                         a.milliseconds);
    label(meta, PANEL, 311, 16, MUTED);
    double scale = 1;
    for (const auto& candidate : a.ranked) {
        const double value = percent ? candidate.result.score - 50.0 : candidate.result.score;
        scale = std::max(scale, std::abs(value));
    }
    for (int i = 0; i < int(a.ranked.size()); ++i) {
        const auto& candidate = a.ranked[i];
        const auto& result = candidate.result;
        const auto m = result.move;
        const auto rect = optionRect(i);
        const bool active = gui.hint && sameSquare(gui.hint->from, m.from) && sameSquare(gui.hint->to, m.to);
        const bool hover = CheckCollisionPointRec(uiMouse(), rect);
        if (hover) SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
        box(rect, active ? TINT : hover ? SOFT : BACKGROUND);
        int y = int(rect.y) + 22;
        disc(PANEL + 24, y, 14, state.board[m.from.row][m.from.col]);
        label(TextFormat("> (%d,%d)", m.to.col + 1, m.to.row + 1), PANEL + 46, y - 10, 21);
        if (result.winsImmediately)
            label(tr("Win now", "立即获胜"), PANEL + 130, y - 10, 19, GREEN);
        else if (candidate.losingRolls)
            label(TextFormat(tr("Risk %d/6", "危险 %d/6"), candidate.losingRolls), PANEL + 130, y - 10, 19,
                  AMBER);
        // Diverging bar around a shared neutral line; positive favors the side to move.
        const int zero = PANEL + 262, span = 38;
        DrawLineEx({float(zero), rect.y + 13}, {float(zero), rect.y + 31}, 1.4f, Fade(MUTED, .55f));
        const double value = percent ? result.score - 50.0 : result.score;
        const float length = float(span * std::clamp(std::abs(value) / scale, 0.0, 1.0));
        if (value >= 0)
            box({float(zero), rect.y + 18, length, 8}, Fade(GREEN, .9f), 3);
        else
            box({float(zero) - length, rect.y + 18, length, 8}, Fade(RED_PIECE, .9f), 3);
        const Color tone = percent ? (result.winsImmediately || result.score > 50 ? GREEN
                                      : result.score < 50 ? RED_PIECE : INK)
                                   : (result.winsImmediately || result.score > 0 ? GREEN
                                      : result.score < 0 ? RED_PIECE : INK);
        if (percent)
            drawRightText(TextFormat("%.1f%%", result.score), PANEL + 372, y - 11, 21, tone);
        else
            drawRightText(TextFormat("%+.2f", result.score), PANEL + 372, y - 11, 21, tone);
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
              PANEL, 120, 20, AMBER);
    else
        label(TextFormat(tr("You play %s    •    %s AI", "你执%s  /  电脑 · %s"), sideName(state.playerSide),
                         levelName(int(game.computer.level))),
              PANEL, 120, 20, MUTED);
    if (finished) {
        label(TextFormat(tr("%s wins", "%s获胜"), sideName(state.currentSide)), PANEL, 174, 43,
              state.currentSide == RED ? RED_PIECE : BLUE_PIECE);
        label(player ? tr("You won", "你赢了") : tr("The AI won", "电脑获胜"), PANEL, 240, 24, MUTED);
        drawPieces(state, state.playerSide, 360);
        drawPieces(state, -state.playerSide, 425);
        if (saved) {
            drawButton(ROLL, tr("Review game", "查看复盘与分析"));
            return;
        }
        drawButton(ROLL, tr("Play again", "再来一局"));
        drawButton(HINT, tr("Review game", "查看复盘与分析"), true, TINT);
        drawButton(UNDO, tr("Undo    [Ctrl+Z]", "悔棋 [Ctrl+Z]"), canUndo(game), TINT);
        return;
    }
    label(player ? tr("Your turn", "轮到你了") : tr("AI thinking", "电脑思考中"), PANEL, 156, 43);
    dice(1000, 165, game.die);
    const Rectangle active = gui.analyzing ? ANALYSIS_TAB : GAME_TAB;
    DrawRectangle(PANEL, 278, PANEL_WIDTH, 2, EDGE);
    DrawRectangle(int(active.x), 276, int(active.width), 4, GREEN);
    drawCenteredText(tr("Play", "对弈"), 717, 251, 23, gui.analyzing ? MUTED : GREEN);
    drawCenteredText(tr("Analysis", "走法分析"), 857, 251, 23, gui.analyzing ? GREEN : ready ? MUTED : GRAY);
    if (ready && (CheckCollisionPointRec(uiMouse(), GAME_TAB) || CheckCollisionPointRec(uiMouse(), ANALYSIS_TAB)))
        SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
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
                TextFormat(tr("%s rolled %d    •    (%d, %d) to (%d, %d)", "上手 %s掷 %d   (%d,%d) > (%d,%d)"),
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
    drawButton(UNDO, tr("Undo    [Ctrl+Z]", "悔棋 [Ctrl+Z]"), canUndo(game), TINT);
    drawCenteredText(tr("Drag to rotate   •   Scroll to zoom   •   F11 full screen",
                        "拖动旋转   /   滚轮缩放   /   F11 全屏"),
                     856, 713, 17, MUTED);
}

// Draw the unsaved-progress dialog over the current page.
void drawConfirm(const GuiState& gui) {
    const bool quit = gui.confirm == Confirm::Quit;
    const bool again = gui.confirm == Confirm::Rematch;
    const char* title = quit ? tr("Quit the game?", "退出游戏？")
                        : again ? tr("Play again?", "再来一局？")
                                : tr("Start a new game?", "开始新对局？");
    const char* question = quit ? tr("Save it before quitting?", "退出前要保存吗？")
                           : again ? tr("Save it before playing again?", "再来一局前要保存吗？")
                                   : tr("Save it before starting another?", "开始新对局前要保存吗？");
    const char* saveLabel = quit ? tr("Save and quit", "保存并退出")
                            : again ? tr("Save and play again", "保存并再来一局")
                                    : tr("Save and continue", "保存并继续");
    const char* discardLabel = quit ? tr("Quit anyway", "不保存退出")
                               : again ? tr("Discard and play again", "不保存并再来一局")
                                       : tr("Discard and continue", "不保存并继续");
    DrawRectangle(0, 0, WIDTH, HEIGHT, Fade(BACKGROUND, .78f));
    box({CONFIRM_CARD.x - 2, CONFIRM_CARD.y - 2, CONFIRM_CARD.width + 4, CONFIRM_CARD.height + 4}, EDGE, 16);
    box(CONFIRM_CARD, SOFT, 15);
    drawCenteredText(title, 550, 274, 34, INK);
    drawCenteredText(tr("The current game has unsaved progress.", "当前对局有未保存的进度。"), 550, 330, 21,
                     MUTED);
    drawCenteredText(question, 550, 362, 21, MUTED);
    if (!gui.confirmError.empty())
        drawCenteredText(gui.confirmError.c_str(), 550, 410, 20, AMBER);
    drawButton(CONFIRM_SAVE, saveLabel, true, GOLD);
    drawButton(CONFIRM_DISCARD, discardLabel, true, DANGER);
    drawButton(CONFIRM_CANCEL, tr("Cancel", "取消"), true, SOFT);
}

void drawPage(const GuiState& gui) {
    SetMouseCursor(MOUSE_CURSOR_DEFAULT);
    switch (gui.page) {
    case Page::Menu: drawMenu(gui); break;
    case Page::Opening: drawOpening(gui); break;
    case Page::Game: drawGame(gui); break;
    case Page::Saves: drawSaveScreen(gui.saves, gui.game.has_value(), gui.sourceSave); break;
    case Page::SavedResult: drawGame(gui, true); break;
    case Page::Replay: drawReplay(gui.replay, replayedGame(gui)); break;
    case Page::Help: drawHelp(); break;
    }
    if (gui.page != Page::Saves && gui.page != Page::Help) crystal::controls();
    if (gui.confirm != Confirm::None) drawConfirm(gui);
}

void update(GuiState& gui) {
    const auto mouse = uiMouse();
    if (closeRequested) {
        closeRequested = false;
        if (void* window = glfwGetCurrentContext()) glfwSetWindowShouldClose(window, 0);
        if (gui.confirm == Confirm::None) requestQuit(gui);
    }
    if (gui.confirm != Confirm::None) {
        if (IsKeyPressed(KEY_ESCAPE)) {
            audio::play(Cue::Click);
            gui.confirm = Confirm::None;
            gui.confirmError.clear();
        } else if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            handleClick(gui, mouse);
        }
        return;
    }
    if (IsKeyPressed(KEY_F2)) {
        toggleLanguage();
        gui.saves.message.clear();
        audio::play(Cue::Click);
        saveSettings(gui);
    }
    if (IsKeyPressed(KEY_M)) toggleSound(gui);
    if (IsKeyPressed(KEY_F11)) ToggleBorderlessWindowed();
    const bool helpKey = IsKeyPressed(KEY_F1) ||
        (IsKeyPressed(KEY_SLASH) && (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)));
    if (helpKey) {
        if (gui.page == Page::Help) {
            gui.page = gui.returnFromHelp;
        } else {
            gui.returnFromHelp = gui.page;
            gui.page = Page::Help;
        }
        audio::play(Cue::Click);
        return;
    }
    const bool click = crystal::processInput(mouse, IsMouseButtonPressed(MOUSE_BUTTON_LEFT),
                                             gui.page != Page::Saves && gui.page != Page::Help);
    if (gui.page == Page::Help) {
        if (click) handleClick(gui, mouse);
        else if (IsKeyPressed(KEY_ESCAPE)) {
            audio::play(Cue::Click);
            gui.page = gui.returnFromHelp;
        }
        return;
    }
    if (gui.page == Page::Replay) {
        if (updateReplay(gui.replay, replayedGame(gui), mouse, click, gui.analyzer)) {
            audio::play(Cue::Click);
            gui.page = gui.returnFromReplay;
        }
        return;
    }
    if (click)
        handleClick(gui, mouse);
    else if (IsKeyPressed(KEY_ESCAPE)) {
        audio::play(Cue::Click);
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
            requestQuit(gui);
        else
            gui.page = Page::Menu;
    } else if (gui.page == Page::Game) {
        if (IsKeyPressed(KEY_SPACE) && !hasWon(gui.game->state)) clickGame(gui, {ROLL.x, ROLL.y});
        if (IsKeyPressed(KEY_H) && !gui.analyzing && !hasWon(gui.game->state))
            clickGame(gui, {HINT.x, HINT.y});
        if (IsKeyPressed(KEY_A)) toggleAnalysis(gui);
        if (gui.analyzing) selectAnalysisKey(gui);
        if (IsKeyPressed(KEY_Z) && (IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL)))
            if (undoLocalMove(*gui.game)) {
                audio::play(Cue::Undo);
                gui.dirty = true;
                resetTurn(gui);
            }
    }
    advanceAnalysis(gui);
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
    if (void* window = glfwGetCurrentContext()) glfwSetWindowCloseCallback(window, onWindowClose);
    initFonts();
    audio::init();
    GuiState gui;
    loadSettings(gui);
    std::ifstream weights(std::filesystem::path(GetApplicationDirectory()) / "value-student-a2-64.txt");
    if (weights) gui.network = readValueNetwork(weights);
    if (gui.network) gui.analyzer.setNetwork(&*gui.network);
    while (!gui.quit) {
        update(gui);
        BeginDrawing();
        ClearBackground(BACKGROUND);
        BeginMode2D(uiCamera());
        drawPage(gui);
        EndMode2D();
        EndDrawing();
    }
    saveSettings(gui);
    audio::shutdown();
    freeFonts();
    CloseWindow();
    return 0;
}
