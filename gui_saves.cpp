#include "gui_saves.h"

#include <algorithm>
#include <utility>

namespace {

constexpr std::size_t SAVES_PER_PAGE = 6;
constexpr int LIST_LEFT = 48;
constexpr int PREVIEW_LEFT = 345;
constexpr BoardLayout PREVIEW_BOARD{PREVIEW_LEFT, 107, 52};
constexpr Rectangle PREVIOUS{48, 392, 88, 32};
constexpr Rectangle NEXT{200, 392, 88, 32};
constexpr Rectangle SAVE_NEW{48, 488, 102, 44};
constexpr Rectangle OVERWRITE{157, 488, 107, 44};
constexpr Rectangle DELETE_SAVE{271, 488, 89, 44};
constexpr Rectangle LOAD{367, 488, 119, 44};
constexpr Rectangle REPLAY{493, 488, 96, 44};
constexpr Rectangle BACK{596, 488, 100, 44};
constexpr Color ROW_COLOR{231, 221, 203, 255};
constexpr Color SELECTED_ROW{164, 201, 177, 255};

// Locate a visible row by its zero-based index on the current page.
// Return its bounds in window coordinates.
Rectangle rowBounds(std::size_t row) {
    return {LIST_LEFT, 92.0f + static_cast<float>(row) * 48, 240, 44};
}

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
        return TextFormat(finished ? "View the result of save %d?" : "Load save %d?", number);
    case GuiSaveAction::Overwrite:
        return TextFormat("Overwrite save %d with the current game?", number);
    case GuiSaveAction::Delete:
        return TextFormat("Permanently delete save %d?", number);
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
        screen.message = "Could not load this save.";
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
        openSaveScreen(screen, number);
        screen.message = saved ? TextFormat("Save %d overwritten.", number)
                               : TextFormat("Could not overwrite save %d.", number);
    } else {
        const bool deleted = deleteSave(number);
        if (deleted && sourceNumber == number) {
            sourceNumber.reset();
        }
        openSaveScreen(screen, deleted ? std::nullopt : std::optional<int>{number});
        screen.message = deleted ? TextFormat("Save %d deleted.", number)
                                 : TextFormat("Could not delete save %d.", number);
    }
    return SaveScreenResult::Stay;
}

// Draw the selected slot's board and turn information to the window.
// Show a status message in the preview area for an empty or unreadable selection.
void drawSavePreview(const SaveScreen& screen) {
    if (screen.number) {
        DrawText(TextFormat("Save %d preview", *screen.number), PREVIEW_LEFT, 52, 22, INK);
    }
    if (!screen.preview) {
        DrawText(screen.number ? "Could not read this save." : "Select a save to preview it.",
                 PREVIEW_LEFT, 120, 19, MUTED);
        return;
    }
    const LocalGame& saved = *screen.preview;
    drawBoard(PREVIEW_BOARD, saved.state.board);
    const char* player = saved.state.playerSide == RED ? "Red" : "Blue";
    const char* side = saved.state.currentSide == RED ? "Red" : "Blue";
    DrawText(TextFormat("You play %s", player), PREVIEW_LEFT, 380, 18, MUTED);
    if (hasWon(saved.state)) {
        DrawText(TextFormat("%s wins", side), PREVIEW_LEFT, 404, 20, INK);
    } else if (saved.die == 0) {
        DrawText(TextFormat("%s to move. Not rolled.", side), PREVIEW_LEFT, 404, 20, INK);
    } else {
        DrawText(TextFormat("%s to move. Roll %d.", side, saved.die), PREVIEW_LEFT, 404, 20, INK);
    }
}

} // namespace

// Reload the ordered list of save files and reset the browser.
// If preferredNumber is listed, open its page and read its preview from save/.
void openSaveScreen(SaveScreen& screen, std::optional<int> preferredNumber) {
    screen = {};
    screen.entries = listSaves();
    if (!preferredNumber) {
        return;
    }
    const auto slot = std::find_if(screen.entries.begin(), screen.entries.end(), [&](const SaveInfo& entry) {
        return entry.number == *preferredNumber;
    });
    if (slot != screen.entries.end()) {
        screen.page = static_cast<std::size_t>(slot - screen.entries.begin()) / SAVES_PER_PAGE;
        selectSave(screen, *preferredNumber);
    }
}

// Handle selection, pagination, and save actions for the browser.
// Update the screen and change the active game and source only after a valid load,
// or clear the source after deleting it. Return the requested page change or Stay.
SaveScreenResult clickSaveScreen(SaveScreen& screen, Vector2 mouse,
                                 std::optional<LocalGame>& game,
                                 std::optional<int>& sourceNumber) {
    if (screen.confirmation) {
        if (CheckCollisionPointRec(mouse, LOAD)) {
            return confirmAction(screen, game, sourceNumber);
        }
        if (CheckCollisionPointRec(mouse, BACK)) {
            screen.confirmation.reset();
        }
        return SaveScreenResult::Stay;
    }

    if (CheckCollisionPointRec(mouse, BACK)) {
        return SaveScreenResult::Back;
    }
    if (CheckCollisionPointRec(mouse, PREVIOUS) && screen.page > 0) {
        --screen.page;
    } else if (CheckCollisionPointRec(mouse, NEXT) && screen.page + 1 < pageCount(screen)) {
        ++screen.page;
    } else if (game && CheckCollisionPointRec(mouse, SAVE_NEW)) {
        const auto path = saveGame(*game);
        if (path) {
            openSaveScreen(screen);
            screen.message = "Game saved to " + path->generic_string() + ".";
        } else {
            screen.message = "Could not create a new save.";
        }
    } else if (game && screen.number && CheckCollisionPointRec(mouse, OVERWRITE)) {
        screen.confirmation = GuiSaveAction::Overwrite;
    } else if (screen.number && CheckCollisionPointRec(mouse, DELETE_SAVE)) {
        screen.confirmation = GuiSaveAction::Delete;
    } else if (screen.preview && CheckCollisionPointRec(mouse, LOAD)) {
        screen.confirmation = GuiSaveAction::Load;
    } else if (screen.preview && CheckCollisionPointRec(mouse, REPLAY)) {
        if (auto loaded = readSelectedSave(screen)) {
            screen.preview = std::move(loaded);
            return SaveScreenResult::Replay;
        }
    } else {
        const std::size_t start = screen.page * SAVES_PER_PAGE;
        const std::size_t end = std::min(start + SAVES_PER_PAGE, screen.entries.size());
        for (std::size_t i = start; i < end; ++i) {
            if (CheckCollisionPointRec(mouse, rowBounds(i - start))) {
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
    DrawText("Save files", LIST_LEFT, 32, 32, INK);
    const std::size_t start = screen.page * SAVES_PER_PAGE;
    const std::size_t end = std::min(start + SAVES_PER_PAGE, screen.entries.size());
    for (std::size_t i = start; i < end; ++i) {
        const SaveInfo& entry = screen.entries[i];
        const Rectangle row = rowBounds(i - start);
        const int y = static_cast<int>(row.y);
        DrawRectangleRec(row, screen.number == entry.number ? SELECTED_ROW : ROW_COLOR);
        DrawText(TextFormat(sourceNumber == entry.number ? "Save %d (source)" : "Save %d", entry.number),
                 LIST_LEFT + 8, y + 4, 17, INK);
        const std::string date = formatSaveTime(entry);
        DrawText(date.c_str(), LIST_LEFT + 8, y + 24, 15, MUTED);
        if (entry.winner) {
            DrawText(*entry.winner == RED ? "Red won" : "Blue won", LIST_LEFT + 163, y + 24, 15, MUTED);
        } else if (!entry.playerSide) {
            DrawText("Unreadable", LIST_LEFT + 154, y + 24, 15, MUTED);
        }
    }
    if (screen.entries.empty()) {
        DrawText("No save files", LIST_LEFT, 102, 19, MUTED);
    }
    drawButton(PREVIOUS, "Prev", screen.page > 0);
    drawButton(NEXT, "Next", screen.page + 1 < pageCount(screen));
    drawCenteredText(TextFormat("%zu/%zu", screen.page + 1, pageCount(screen)), 168, 408, 17, MUTED);
    drawSavePreview(screen);

    const bool finished = screen.preview && hasWon(screen.preview->state);
    if (screen.confirmation) {
        DrawText(confirmPrompt(*screen.confirmation, *screen.number, finished), LIST_LEFT, 451, 20, INK);
        drawButton(LOAD, "Confirm", true, *screen.confirmation == GuiSaveAction::Delete ? RED_PIECE : INK);
        drawButton(BACK, "Cancel");
    } else {
        DrawText(screen.message.c_str(), LIST_LEFT, 451, 20, INK);
        drawButton(SAVE_NEW, "Save new", hasGame);
        drawButton(OVERWRITE, "Overwrite", hasGame && screen.number.has_value());
        drawButton(DELETE_SAVE, "Delete", screen.number.has_value());
        drawButton(LOAD, finished ? "View result" : "Load", screen.preview.has_value());
        drawButton(REPLAY, "Replay", screen.preview.has_value());
        drawButton(BACK, "Back");
    }
}
