#pragma once

#include <array>
#include <unordered_map>
#include <vector>

constexpr int BOARD_SIZE = 5;
constexpr int PIECES_PER_SIDE = 6;
constexpr int RED = 1;
constexpr int BLUE = -1;

// Store a square by zero-based row and column.
struct Position {
    int row = -1;
    int col = -1;
};

// Store the starting and ending squares of a move.
struct Move {
    Position from;
    Position to;
};

// Pair each opening square with the piece number at the same index.
using OpeningSquares = std::array<Position, PIECES_PER_SIDE>;
using OpeningOrder = std::array<int, PIECES_PER_SIDE>;

// Map each surviving piece's signed ID to its position.
using PiecePositions = std::unordered_map<int, Position>;

// Store the board, turn, and piece locations for a game in progress.
struct GameState {
    // Positive values are red pieces, negative values are blue, and zero is
    // empty.
    std::array<std::array<int, BOARD_SIZE>, BOARD_SIZE> board;
    int playerSide;
    int currentSide;
    PiecePositions piecePositions;
};

// Return the opening squares in the order used for placement.
const OpeningSquares& getOpeningSquares(int side);

// Each opening lists the piece numbers in that side's square order.
GameState createGame(int playerSide, const OpeningOrder& redOpening,
                     const OpeningOrder& blueOpening);
// Return all legal moves for the current side and die roll.
std::vector<Move> getLegalMoves(const GameState& game, int die);

// Apply a move from the legal move list for the current state.
void applyMove(GameState& game, const Move& move);

// Check whether the side that just moved has won, before changing currentSide.
bool hasWon(const GameState& game);
