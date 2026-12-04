#pragma once

#include <filesystem>
#include <iosfwd>
#include <optional>
#include <string>
#include <vector>

#include "local_game.h"

// Describe a numbered save file. Missing fields mean the time or game could not be read.
struct SaveInfo {
    int number;
    std::optional<std::filesystem::file_time_type> modified;
    std::optional<int> playerSide;
    std::optional<int> winner;
};

// Format a save's modification time as a local date and time.
// Return "Unknown" when the timestamp is missing or cannot be converted.
std::string formatSaveTime(const SaveInfo& save);

// Save the current game in the first available numbered slot.
// Return its path under save/, or std::nullopt if writing fails.
std::optional<std::filesystem::path> saveGame(const LocalGame& localGame);

// Replace the numbered save with the current game.
// Return true on success, or false if the slot is missing, busy, or unwritable.
bool overwriteSave(const LocalGame& localGame, int number);

// Remove the numbered save file from the save directory.
// Return true if removed, or false if the number is invalid or the file cannot be removed.
bool deleteSave(int number);

// Read the numbered files in the save directory for display.
// Return newest first, with unknown times last and ties ordered by save number.
std::vector<SaveInfo> listSaves();

// Load the game saved under the given number.
// Return std::nullopt for an invalid number or unreadable save.
std::optional<LocalGame> loadGame(int number);

// Read a standalone position (turn header and board) or a replay save.
// Return its current position, or std::nullopt for invalid or finished input.
std::optional<LocalGame> readPosition(std::istream& input);
