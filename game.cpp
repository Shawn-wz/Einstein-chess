#include "game.h"

#include <cstddef>

namespace {

// Place one side's pieces on the board and record their positions.
void placeOpening(GameState& game, int side, const OpeningOrder& opening) {
    const OpeningSquares& squares = getOpeningSquares(side);
    for (std::size_t i = 0; i < squares.size(); ++i) {
        Position square = squares[i];
        int piece = side * opening[i];
        game.board[square.row][square.col] = piece;
        game.piecePositions[piece] = square;
    }
}

// Add the piece's forward moves that stay inside the board.
void addMovesForPiece(Position from, int step, std::vector<Move>& moves) {
    // A positive step moves right or down, and a negative step moves left or
    // up.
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

// List a side's opening squares from top to bottom and left to right.
const OpeningSquares& getOpeningSquares(int side) {
    static constexpr OpeningSquares red = {
        {{0, 0}, {0, 1}, {0, 2}, {1, 0}, {1, 1}, {2, 0}}};
    static constexpr OpeningSquares blue = {
        {{2, 4}, {3, 3}, {3, 4}, {4, 2}, {4, 3}, {4, 4}}};
    return side == RED ? red : blue;
}

// Set up both sides' opening positions and give red the first turn.
GameState createGame(int playerSide, const OpeningOrder& redOpening,
                     const OpeningOrder& blueOpening) {
    GameState game{};
    game.playerSide = playerSide;
    game.currentSide = RED;
    placeOpening(game, RED, redOpening);
    placeOpening(game, BLUE, blueOpening);
    return game;
}

// Find the eligible pieces for this roll and collect their legal moves.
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

    // When the rolled piece is gone, take the closest surviving number on each
    // side.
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

// Update the board and position table after a legal move.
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

// Check whether the moving side reached its goal or captured every opponent piece.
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
