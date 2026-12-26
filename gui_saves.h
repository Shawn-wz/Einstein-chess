#pragma once

#include "gui_board.h"
#include "save.h"

enum class GuiSaveAction { Load, Overwrite, Delete };
enum class SaveScreenResult { Stay, Back, Loaded, ViewResult, Replay, Saved };

// Keep the visible save page, selected slot, and its loaded preview.
struct SaveScreen {
    std::vector<SaveInfo> entries;
    std::size_t page = 0;
    std::optional<int> number;
    std::optional<LocalGame> preview;
    std::optional<GuiSaveAction> confirmation;
    std::string message;
};

// Read the slot number from a path like save/save12.txt.
// Return std::nullopt when the file name does not follow the numbered save pattern.
std::optional<int> saveNumberFromPath(const std::filesystem::path& path);

// Open or refresh the save browser by reading the numbered files from save/.
// Reset the view, then select and preview preferredNumber if it is listed.
void openSaveScreen(SaveScreen& screen, std::optional<int> preferredNumber = std::nullopt);

// Handle a click on the save screen and update its selection or confirmation.
// Read or write files under save/ for the chosen action. On an unfinished load,
// replace game and sourceNumber and return Loaded. On a finished load, keep the
// active game and return ViewResult with the loaded game in screen.preview.
// Return Replay with the selected file in screen.preview and keep the active game.
// Update sourceNumber after a successful save of the active game and return Saved.
// Clear sourceNumber if its file is deleted. Return Back for Back, or Stay otherwise.
SaveScreenResult clickSaveScreen(SaveScreen& screen, Vector2 mouse,
                                 std::optional<LocalGame>& game,
                                 std::optional<int>& sourceNumber);

// Draw the save list, selected game's preview, and available actions to the window.
// Enable saving only when there is a current game. Mark its source slot if known.
void drawSaveScreen(const SaveScreen& screen, bool hasGame, std::optional<int> sourceNumber);
