#include "game.h"

#include <cstddef>
#include <cstdlib>

namespace {

// Place one side's opening pieces.
// Follow the opening square order and record signed piece IDs in both
// game.board and game.piecePositions.
void placeOpening(GameState& game, int side, const OpeningOrder& opening) {
    const OpeningSquares& squares = getOpeningSquares(side);
    for (std::size_t i = 0; i < squares.size(); ++i) {
        Position square = squares[i];
        int piece = side * opening[i];
        game.board[square.row][square.col] = piece;
        game.piecePositions[piece] = square;
    }
}

// Generate moves for one eligible piece.
// Append in-bounds moves to moves in horizontal, vertical, then diagonal order.
// A step of +1 moves right or down. A step of -1 moves left or up.
void addMovesForPiece(Position from, int step, std::vector<Move>& moves) {
    const Position destinations[] = {{from.row, from.col + step},
                                     {from.row + step, from.col},
                                     {from.row + step, from.col + step}};
    for (Position to : destinations) {
        if (to.row >= 0 && to.row < BOARD_SIZE && to.col >= 0 &&
            to.col < BOARD_SIZE) {
            moves.push_back({from, to});
        }
    }
}

} // namespace

// Look up a side's opening squares.
// Return a reference to the fixed squares, ordered by row then column.
const OpeningSquares& getOpeningSquares(int side) {
    static constexpr OpeningSquares red = {
        {{0, 0}, {0, 1}, {0, 2}, {1, 0}, {1, 1}, {2, 0}}};
    static constexpr OpeningSquares blue = {
        {{2, 4}, {3, 3}, {3, 4}, {4, 2}, {4, 3}, {4, 4}}};
    return side == RED ? red : blue;
}

// Initialize a game from both opening arrangements.
// Return the initialized GameState with red to move.
GameState createGame(int playerSide, const OpeningOrder& redOpening,
                     const OpeningOrder& blueOpening) {
    GameState game{};
    game.playerSide = playerSide;
    game.currentSide = RED;
    placeOpening(game, RED, redOpening);
    placeOpening(game, BLUE, blueOpening);
    return game;
}

// Generate the current side's legal moves.
// Return the moves for die, or an empty list if the roll is out of range.
std::vector<Move> getLegalMoves(const GameState& game, int die) {
    std::vector<Move> moves;
    if (die < 1 || die > PIECES_PER_SIDE) {
        return moves;
    }

    const PiecePositions& positions = game.piecePositions;
    int side = game.currentSide;

    // A surviving piece with the rolled number takes priority.
    auto rolledPiece = positions.find(side * die);
    if (rolledPiece != positions.end()) {
        addMovesForPiece(rolledPiece->second, side, moves);
        return moves;
    }

    // If that piece is gone, find the nearest surviving number below and above die.
    for (int piece = die - 1; piece >= 1; --piece) {
        auto candidate = positions.find(side * piece);
        if (candidate != positions.end()) {
            addMovesForPiece(candidate->second, side, moves);
            break;
        }
    }
    for (int piece = die + 1; piece <= PIECES_PER_SIDE; ++piece) {
        auto candidate = positions.find(side * piece);
        if (candidate != positions.end()) {
            addMovesForPiece(candidate->second, side, moves);
            break;
        }
    }
    return moves;
}

// Encode a legal move for the training samples and policy network.
// Return the color-independent action ID for its piece and direction.
int getMoveActionId(const GameState& game, const Move& move) {
    const int piece = std::abs(game.board[move.from.row][move.from.col]);
    int direction = 0;
    if (move.from.row != move.to.row) {
        direction = move.from.col == move.to.col ? 1 : 2;
    }
    return (piece - 1) * 3 + direction;
}

// Execute a move from the legal list.
// Update the board and position table. Capture any piece at the destination,
// including a friendly piece.
void applyMove(GameState& game, const Move& move) {
    int& from = game.board[move.from.row][move.from.col];
    int& to = game.board[move.to.row][move.to.col];

    game.piecePositions.at(from) = move.to;
    // Remove the captured piece before overwriting its square.
    if (to != 0) {
        game.piecePositions.erase(to);
    }
    to = from;
    from = 0;
}

// Check whether the side that just moved has won.
// Return true if it occupies its goal corner or the other side has no pieces.
bool hasWon(const GameState& game) {
    int side = game.currentSide;
    int target = side == RED ? BOARD_SIZE - 1 : 0;
    if (game.board[target][target] * side > 0) {
        return true;
    }

    // The opponent survives if any of their piece IDs are still in the table.
    int opponent = -side;
    for (int piece = 1; piece <= PIECES_PER_SIDE; ++piece) {
        if (game.piecePositions.find(opponent * piece) !=
            game.piecePositions.end()) {
            return false;
        }
    }
    return true;
}
