#pragma once

#include <filesystem>
#include <optional>

#include "game.h"

// Store the local game and the roll needed to resume its current turn.
struct LocalGame {
    GameState state;
    int die = 0; // Zero means the current turn has not rolled yet.
};

// Save the current game in the first available numbered slot.
// Return its path under save/, or std::nullopt if writing fails.
std::optional<std::filesystem::path> saveGame(const LocalGame& localGame);
