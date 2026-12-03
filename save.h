#pragma once

#include <filesystem>
#include <optional>
#include <random>
#include <vector>

#include "game.h"

// Record one move and the position just before it. Only player moves need an
// engine checkpoint because undo always returns to a player turn.
struct TurnRecord {
    GameState before;
    Move move;
    int die;
    std::optional<std::mt19937> randomEngine;
};

// Store the current position, pending roll, and history of a local game.
struct LocalGame {
    GameState state;
    int die = 0; // Zero means the current turn has not rolled yet.
    std::vector<TurnRecord> history;
    std::mt19937 randomEngine;
};

// Describe a numbered save file. Missing fields mean the time or game could not be read.
struct SaveInfo {
    int number;
    std::optional<std::filesystem::file_time_type> modified;
    std::optional<int> playerSide;
    std::optional<int> winner;
};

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
