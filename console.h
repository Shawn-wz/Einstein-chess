#pragma once

#include <optional>
#include <vector>

#include "game.h"
#include "save.h"

// Display the board on stdout with one-based x and y labels.
void printBoard(const GameState& game);

// Display a move on stdout in one-based (x, y) coordinates.
void printMove(const Move& move);

// Display eligible pieces and numbered moves on stdout.
void printMoveChoices(const GameState& game, const std::vector<Move>& moves);

// Display the suggested move's one-based number, piece, and coordinates on stdout.
// Use a hint selected from moves.
void printMoveHint(const GameState& game, const std::vector<Move>& moves, const Move& hint);

// Ask the player to choose a side. Return RED or BLUE, or an empty result on input failure.
std::optional<int> readPlayerSide();

// Read the opening arrangement from stdin. Return true if opening was filled successfully.
bool readOpeningOrder(int side, OpeningOrder& opening);

enum class TurnAction { Confirm, Move, Hint, Undo, Menu };

struct TurnInput {
    TurnAction action;
    int moveNumber = 0; // Set only for TurnAction::Move.
};

// Ask the player to roll, undo, or return to the menu.
TurnAction readRollCommand();

// Ask the player to choose a numbered move, request a hint, undo, or return to the menu.
TurnInput readMoveCommand(int moveCount);

enum class FinishAction { Save, Replay, Undo, Menu };

// Ask what to do after a game ends. Return Menu on Enter, M/m, or EOF.
FinishAction readFinishAction();

// Browse the recorded positions on stdout without changing the game.
void replayGame(const LocalGame& game);

enum class SaveAction { Create, Overwrite, Cancel };

// Show the save menu on stdout and read an action from stdin.
// Return Cancel for M/m or a failed read.
SaveAction readSaveAction();

// Display the save list on stdout and read a listed number from stdin.
// If defaultNumber is listed, mark it and allow Enter to select it.
// Return an empty result if there are no saves, the player cancels, or reading fails.
std::optional<int> readSaveNumber(const std::vector<SaveInfo>& saves,
                                  std::optional<int> defaultNumber = std::nullopt);

// Preview the saved board and ask the player to confirm loading or replaying it.
// Return true if the player confirms, or false on cancellation or input failure.
bool confirmOpenSave(const char* action, int number, const LocalGame& game);

// Preview the target and show the requested overwrite or delete action on stdout.
// Report if the target cannot be previewed.
// Read confirmation from stdin and return true only if the player confirms.
bool confirmSaveChange(const char* action, int number, const std::optional<LocalGame>& game);
