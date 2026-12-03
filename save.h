#pragma once

#include <filesystem>
#include <optional>
#include <vector>

#include "game.h"

// Store the local game and the roll needed to resume its current turn.
struct LocalGame {
    GameState state;
    int die = 0; // Zero means the current turn has not rolled yet.
};

// Describe a numbered save file. Missing fields mean the time or game could not be read.
struct SaveInfo {
    int number;
    std::optional<std::filesystem::file_time_type> modified;
    std::optional<int> playerSide;
};

// Save the current game in the first available numbered slot.
// Return its path under save/, or std::nullopt if writing fails.
std::optional<std::filesystem::path> saveGame(const LocalGame& localGame);

// Replace the numbered save with the current game.
// Return true on success, or false if the slot is missing, busy, or unwritable.
bool overwriteSave(const LocalGame& localGame, int number);

// Read the numbered files in the save directory for display.
// Return newest first, with unknown times last and ties ordered by save number.
std::vector<SaveInfo> listSaves();

// Load the game saved under the given number.
// Return a restored game, or std::nullopt for an invalid number or unreadable save.
std::optional<LocalGame> loadGame(int number);
