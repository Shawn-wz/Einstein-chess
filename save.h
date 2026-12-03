#pragma once

#include <filesystem>
#include <iosfwd>
#include <optional>
#include <vector>

#include "game.h"

// Store the local game and the roll needed to resume its current turn.
struct LocalGame {
    GameState state;
    int die = 0; // Zero means the current turn has not rolled yet.
};

// Save the current game in the first available numbered slot.
// Return its path under save/, or std::nullopt if writing fails.
std::optional<std::filesystem::path> saveGame(const LocalGame& localGame);

// List the numbered files in the save directory.
// Return their numbers in ascending order.
std::vector<int> getSaveNumbers();

// Load the game saved under the given number.
// Return a restored game, or std::nullopt for an invalid number or unreadable save.
std::optional<LocalGame> loadGame(int number);

// Read a single game in the text save format from input.
// Return a resumable game, or std::nullopt for an invalid or unreadable save.
std::optional<LocalGame> readSavedGame(std::istream& input);
