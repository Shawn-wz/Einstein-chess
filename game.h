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

// Look up a side's opening squares.
// Return the fixed squares for RED or BLUE, ordered by row then column.
const OpeningSquares& getOpeningSquares(int side);

// Initialize a game from both opening arrangements.
// Return the game for playerSide with red to move. Each opening must list 1
// through 6 once, in that side's square order.
GameState createGame(int playerSide, const OpeningOrder& redOpening,
                     const OpeningOrder& blueOpening);

// Generate the current side's legal moves.
// Return the moves for die, or an empty list if the roll is invalid. Use the
// matching piece if it survives, or the closest survivors below and above die.
std::vector<Move> getLegalMoves(const GameState& game, int die);

// Encode a legal move for the training samples and policy network.
// Return (piece number - 1) * 3 plus 0 for horizontal, 1 for vertical, or 2
// for diagonal. Read the piece from the board before applying the move.
int getMoveActionId(const GameState& game, const Move& move);

// Execute a move from the legal list.
// Update game.board and game.piecePositions, capturing any piece at the
// destination. The caller manages the turn.
void applyMove(GameState& game, const Move& move);

// Check whether the side that just moved has won.
// Return true if a piece of currentSide is in its goal corner or the
// opposing side has no pieces left. Call before changing currentSide.
bool hasWon(const GameState& game);
