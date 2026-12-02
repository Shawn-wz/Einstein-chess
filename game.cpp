#include "game.h"

namespace {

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

GameState createGame(int playerSide) {
    // Use the sample opening from the course rules. Red always starts.
    GameState game = {{{{1, 2, 3, 0, 0},
                        {4, 5, 0, 0, 0},
                        {6, 0, 0, 0, -4},
                        {0, 0, 0, -5, -6},
                        {0, 0, -3, -2, -1}}},
                      playerSide,
                      RED,
                      {}};

    // Build the position table once from the opening board.
    for (int row = 0; row < BOARD_SIZE; ++row) {
        for (int col = 0; col < BOARD_SIZE; ++col) {
            int piece = game.board[row][col];
            if (piece != 0) {
                game.piecePositions[piece] = {row, col};
            }
        }
    }
    return game;
}

std::vector<Move> getLegalMoves(const GameState& game, int die) {
    std::vector<Move> moves;
    if (die < 1 || die > PIECES_PER_SIDE) {
        return moves;
    }

    const PiecePositions& positions = game.piecePositions;
    int side = game.currentSide;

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
