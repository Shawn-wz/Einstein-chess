#include "gui_saves.h"
#include "gui_audio.h"

#include <algorithm>
#include <utility>

namespace {

constexpr std::size_t SAVES_PER_PAGE = 6;
constexpr int LIST_LEFT = 48;
constexpr int PREVIEW_LEFT = 551;
constexpr BoardLayout PREVIEW_BOARD{PREVIEW_LEFT, 156, 80};
constexpr Rectangle PREVIOUS{48, 537, 119, 44};
constexpr Rectangle NEXT{318, 537, 119, 44};
constexpr Rectangle SAVE_NEW{48, 672, 155, 50};
constexpr Rectangle OVERWRITE{218, 672, 155, 50};
constexpr Rectangle DELETE_SAVE{388, 672, 155, 50};
constexpr Rectangle LOAD{558, 672, 155, 50};
constexpr Rectangle REPLAY{728, 672, 155, 50};
constexpr Rectangle CANCEL{898, 672, 155, 50};

// Locate a visible row by its zero-based index on the current page.
// Return its bounds in window coordinates.
Rectangle rowBounds(std::size_t row) { return {LIST_LEFT, 119.0f + static_cast<float>(row) * 68, 389, 60}; }

// Count the pages needed for the listed saves. Return at least one for an empty list.
std::size_t pageCount(const SaveScreen& screen) {
    return std::max<std::size_t>(1, (screen.entries.size() + SAVES_PER_PAGE - 1) / SAVES_PER_PAGE);
}

// Select a slot and read its board from save/ for preview.
// Store the slot even if loading fails so damaged saves can be replaced or deleted.
void selectSave(SaveScreen& screen, int number) {
    screen.number = number;
    screen.preview = loadGame(number);
    screen.message.clear();
}

// Get the confirmation text for an action. Return a question about the selected slot.
const char* confirmPrompt(GuiSaveAction action, int number, bool finished) {
    switch (action) {
    case GuiSaveAction::Load:
        return TextFormat(finished
                              ? tr("View the result of game %d?", "查看存档 %d 的终局？")
                              : tr("Replace the current game with save %d?", "载入存档 %d，替换当前对局？"),
                          number);
    case GuiSaveAction::Overwrite:
        return TextFormat(tr("Overwrite save %d with this game?", "用当前对局覆盖存档 %d？"), number);
    case GuiSaveAction::Delete:
        return TextFormat(tr("Permanently delete save %d?", "永久删除存档 %d？"), number);
    }
    return "";
}

// Read the selected file from save/ for loading or replay.
// Return the game, or std::nullopt after refreshing the list and reporting failure.
std::optional<LocalGame> readSelectedSave(SaveScreen& screen) {
    const int number = *screen.number;
    // Read again so a file removed or damaged after preview cannot be opened.
    auto loaded = loadGame(number);
    if (!loaded) {
        openSaveScreen(screen, number);
        screen.message = tr("Could not load the game.", "无法载入存档。");
    }
    return loaded;
}

// Apply the selected and confirmed action using save/.
// Refresh the list after a write or failure. Return Loaded after replacing game,
// ViewResult for a finished save in screen.preview, or Stay after other actions.
SaveScreenResult confirmAction(SaveScreen& screen, std::optional<LocalGame>& game,
                               std::optional<int>& sourceNumber) {
    const int number = *screen.number;
    const GuiSaveAction action = *screen.confirmation;
    screen.confirmation.reset();

    if (action == GuiSaveAction::Load) {
        auto loaded = readSelectedSave(screen);
        if (!loaded) {
            return SaveScreenResult::Stay;
        }
        if (hasWon(loaded->state)) {
            screen.preview = std::move(loaded);
            return SaveScreenResult::ViewResult;
        }
        game = std::move(loaded);
        sourceNumber = number;
        return SaveScreenResult::Loaded;
    }
    if (action == GuiSaveAction::Overwrite) {
        const bool saved = overwriteSave(*game, number);
        if (saved) {
            sourceNumber = number;
        }
        openSaveScreen(screen, number);
        screen.message = saved ? TextFormat(tr("Updated save %d.", "已覆盖存档 %d。"), number)
                               : TextFormat(tr("Could not update save %d.", "无法覆盖存档 %d。"), number);
        return saved ? SaveScreenResult::Saved : SaveScreenResult::Stay;
    } else {
        const bool deleted = deleteSave(number);
        if (deleted && sourceNumber == number) {
            sourceNumber.reset();
        }
        openSaveScreen(screen, deleted ? std::nullopt : std::optional<int>{number});
        screen.message = deleted ? TextFormat(tr("Deleted save %d.", "已删除存档 %d。"), number)
                                 : TextFormat(tr("Could not delete save %d.", "无法删除存档 %d。"), number);
    }
    return SaveScreenResult::Stay;
}

// Draw the selected slot's board and turn information to the window.
// Show a status message in the preview area for an empty or unreadable selection.
void drawSavePreview(const SaveScreen& screen) {
    if (!screen.preview) {
        label(screen.number ? tr("Cannot read this save", "无法读取此存档")
                            : tr("Select a save to preview the game.", "选择左侧存档预览棋局"),
              PREVIEW_LEFT, 320, 25, MUTED);
        return;
    }
    const LocalGame& saved = *screen.preview;
    drawBoard(PREVIEW_BOARD, saved.state.board);
    label(TextFormat(tr("You play %s    •    Moves played %d", "你执%s   /   已走 %d 手"),
                     sideName(saved.state.playerSide), int(saved.history.size())),
          PREVIEW_LEFT, 589, 21);
    const char* side = sideName(saved.state.currentSide);
    if (hasWon(saved.state))
        label(TextFormat(tr("%s wins", "%s获胜"), side), PREVIEW_LEFT, 622, 20, GREEN);
    else if (saved.die)
        label(TextFormat(tr("%s rolled %d", "%s走棋，已掷 %d 点"), side, saved.die), PREVIEW_LEFT, 622, 20,
              MUTED);
    else
        label(TextFormat(tr("%s to roll", "%s待掷骰"), side), PREVIEW_LEFT, 622, 20, MUTED);
}

} // namespace

// Read the slot number from a path like save/save12.txt.
// Return std::nullopt when the file name does not follow the numbered save pattern.
std::optional<int> saveNumberFromPath(const std::filesystem::path& path) {
    const std::string stem = path.stem().string();
    if (stem.size() <= 4 || stem.compare(0, 4, "save") != 0) {
        return std::nullopt;
    }
    int number = 0;
    for (std::size_t i = 4; i < stem.size(); ++i) {
        if (stem[i] < '0' || stem[i] > '9') {
            return std::nullopt;
        }
        number = number * 10 + (stem[i] - '0');
        if (number > 1000000) {
            return std::nullopt;
        }
    }
    return number > 0 ? std::optional<int>{number} : std::nullopt;
}

// Reload the ordered list of save files and reset the browser.
// If preferredNumber is listed, open its page and read its preview from save/.
void openSaveScreen(SaveScreen& screen, std::optional<int> preferredNumber) {
    screen = {};
    screen.entries = listSaves();
    if (!preferredNumber) {
        return;
    }
    const auto slot = std::find_if(screen.entries.begin(), screen.entries.end(),
                                   [&](const SaveInfo& entry) { return entry.number == *preferredNumber; });
    if (slot != screen.entries.end()) {
        screen.page = static_cast<std::size_t>(slot - screen.entries.begin()) / SAVES_PER_PAGE;
        selectSave(screen, *preferredNumber);
    }
}

// Handle selection, pagination, and save actions for the browser.
// Update the screen and change the active game and source only after a valid load,
// or clear the source after deleting it. Return the requested page change or Stay.
SaveScreenResult clickSaveScreen(SaveScreen& screen, Vector2 mouse, std::optional<LocalGame>& game,
                                 std::optional<int>& sourceNumber) {
    if (screen.confirmation) {
        if (CheckCollisionPointRec(mouse, LOAD)) {
            audio::play(Cue::Click);
            return confirmAction(screen, game, sourceNumber);
        }
        if (CheckCollisionPointRec(mouse, CANCEL)) {
            audio::play(Cue::Click);
            screen.confirmation.reset();
        }
        return SaveScreenResult::Stay;
    }

    if (CheckCollisionPointRec(mouse, CANCEL)) {
        audio::play(Cue::Click);
        return SaveScreenResult::Back;
    }
    if (CheckCollisionPointRec(mouse, PREVIOUS) && screen.page > 0) {
        audio::play(Cue::Click);
        --screen.page;
    } else if (CheckCollisionPointRec(mouse, NEXT) && screen.page + 1 < pageCount(screen)) {
        audio::play(Cue::Click);
        ++screen.page;
    } else if (game && CheckCollisionPointRec(mouse, SAVE_NEW)) {
        audio::play(Cue::Click);
        const auto path = saveGame(*game);
        if (path) {
            if (const auto saved = saveNumberFromPath(*path)) {
                sourceNumber = saved;
            }
            openSaveScreen(screen);
            screen.message = tr("Saved to ", "已保存至 ") + path->generic_string() + ".";
            return SaveScreenResult::Saved;
        }
        screen.message = tr("Could not create a save.", "无法新建存档。");
    } else if (game && screen.number && CheckCollisionPointRec(mouse, OVERWRITE)) {
        audio::play(Cue::Click);
        screen.confirmation = GuiSaveAction::Overwrite;
    } else if (screen.number && CheckCollisionPointRec(mouse, DELETE_SAVE)) {
        audio::play(Cue::Click);
        screen.confirmation = GuiSaveAction::Delete;
    } else if (screen.preview && CheckCollisionPointRec(mouse, LOAD)) {
        audio::play(Cue::Click);
        screen.confirmation = GuiSaveAction::Load;
    } else if (screen.preview && CheckCollisionPointRec(mouse, REPLAY)) {
        audio::play(Cue::Click);
        if (auto loaded = readSelectedSave(screen)) {
            screen.preview = std::move(loaded);
            return SaveScreenResult::Replay;
        }
    } else {
        const std::size_t start = screen.page * SAVES_PER_PAGE;
        const std::size_t end = std::min(start + SAVES_PER_PAGE, screen.entries.size());
        for (std::size_t i = start; i < end; ++i) {
            if (CheckCollisionPointRec(mouse, rowBounds(i - start))) {
                audio::play(Cue::Select);
                selectSave(screen, screen.entries[i].number);
                break;
            }
        }
    }
    return SaveScreenResult::Stay;
}

// Draw the browser's visible rows, the selected board, and the footer to the window.
// Replace the footer with confirmation controls while an action is pending.
void drawSaveScreen(const SaveScreen& screen, bool hasGame, std::optional<int> sourceNumber) {
    drawSavePreview(screen);
    header(tr("Saves & replays", "存档与复盘"));
    const std::size_t start = screen.page * SAVES_PER_PAGE;
    const std::size_t end = std::min(start + SAVES_PER_PAGE, screen.entries.size());
    for (std::size_t i = start; i < end; ++i) {
        const SaveInfo& entry = screen.entries[i];
        const Rectangle row = rowBounds(i - start);
        const int y = static_cast<int>(row.y);
        if (CheckCollisionPointRec(uiMouse(), row)) SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
        box(row, screen.number == entry.number ? TINT : SOFT);
        label(TextFormat(sourceNumber == entry.number ? tr("Save %d   /   Current", "存档 %d  /  来源")
                                                      : tr("Save %d", "存档 %d"),
                         entry.number),
              LIST_LEFT + 16, y + 6, 21);
        label(formatSaveTime(entry).c_str(), LIST_LEFT + 16, y + 33, 18, MUTED);
        const char* status = entry.winner       ? TextFormat(tr("%s won", "%s胜"), sideName(*entry.winner))
                             : entry.playerSide ? tr("In play", "进行中")
                                                : tr("Unreadable", "无法读取");
        label(status, LIST_LEFT + 284, y + 20, 20, MUTED);
    }
    if (screen.entries.empty()) label(tr("No saved games", "暂无存档"), LIST_LEFT, 139, 23, MUTED);
    drawButton(PREVIOUS, tr("Previous", "上一页"), screen.page > 0, SOFT);
    drawButton(NEXT, tr("Next", "下一页"), screen.page + 1 < pageCount(screen), SOFT);
    drawCenteredText(TextFormat("%d / %d", int(screen.page) + 1, int(pageCount(screen))), 242, 559, 21, MUTED);

    const bool finished = screen.preview && hasWon(screen.preview->state);
    if (screen.confirmation) {
        label(confirmPrompt(*screen.confirmation, *screen.number, finished), LIST_LEFT, 615, 19, INK);
        const bool deleting = *screen.confirmation == GuiSaveAction::Delete;
        drawButton(LOAD, tr("Confirm", "确认"), true, deleting ? DANGER : GOLD);
        drawButton(CANCEL, tr("Cancel", "取消"), true, SOFT);
    } else {
        label(screen.message.c_str(), LIST_LEFT, 615, 19, INK);
        drawButton(SAVE_NEW, tr("New save", "新建存档"), hasGame, TINT);
        drawButton(OVERWRITE, tr("Overwrite", "覆盖"), hasGame && screen.number.has_value(), TINT);
        drawButton(DELETE_SAVE, tr("Delete", "删除"), screen.number.has_value(), DANGER);
        drawButton(LOAD, finished ? tr("View result", "查看终局") : tr("Load", "载入"),
                   screen.preview.has_value(), GOLD);
        drawButton(REPLAY, tr("Replay", "复盘"), screen.preview.has_value(), TINT);
        drawButton(CANCEL, tr("Back", "返回"), true, SOFT);
    }
}
