#pragma once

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

enum class Level { Random, Greedy, Normal, Hard, Master, Custom };

struct ComputerSettings {
    Level level = Level::Normal;
    bool neural = false;
    int depth = 5;
    int milliseconds = 50;
};

// Store the current position, pending roll, and history of a local game.
struct LocalGame {
    GameState state;
    int die = 0; // Zero means the current turn has not rolled yet.
    std::vector<TurnRecord> history;
    std::mt19937 randomEngine;
    ComputerSettings computer{};
};

// Create a local game with red to move and a shuffled computer opening.
// Return the game with an empty history, no pending roll, and the engine state
// after shuffling. Supply RED or BLUE and list each number from 1 to 6 once.
LocalGame createLocalGame(int playerSide, const OpeningOrder& playerOpening,
                          std::mt19937 randomEngine);

// Get the current side's roll, drawing one if needed.
// Advance game.randomEngine and set game.die only when drawing a new roll.
// Return the pending roll, or 0 if the game is over.
int rollLocalDie(LocalGame& game);

// Play one player move using the pending dice roll.
// Update the board and history, clear the roll, and pass the turn if play continues.
// Return true on success, or false with game unchanged if play is finished,
// it is the computer's turn, the roll is missing, or the move is illegal.
bool playPlayerMove(LocalGame& game, const Move& move);

// Choose a move for the local computer or the hint with depth-3 Expectiminimax.
// Return the first immediate win or highest-scoring move from a nonempty list
// of legal moves for the current roll.
Move chooseLocalMove(const GameState& game, const std::vector<Move>& moves);

// Play one computer turn, rolling first if needed.
// Record and apply the move, clear the roll, and pass the turn if play continues.
// Return the move played, or std::nullopt with game unchanged if play is finished
// or it is the player's turn.
std::optional<Move> playComputerTurn(LocalGame& game);

// Validate and commit a GUI engine reply for the pending computer roll.
bool playComputerMove(LocalGame& game, const Move& move);

// Restore the latest player turn and discard it and any later moves.
// Return true after restoring the board, piece positions, side to move, pending
// roll, and random engine. Return false with game unchanged if there is no player move.
bool undoLocalMove(LocalGame& game);
