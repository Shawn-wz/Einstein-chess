#include <iostream>
#include <random>
#include <string>
#include <vector>

#include "ai.h"
#include "game.h"
#include "jsoncpp/json.h"

namespace {

// Rebuild a fresh game and read the die from the current move request.
// Return false if the color, die, or board is invalid.
bool readMoveRequest(const Json::Value& request, GameState& game, int& die) {
    const Json::Value& color = request["color"];
    const Json::Value& dice = request["dice"];
    const Json::Value& board = request["board"];
    if (!color.isInt() || !dice.isInt() || !board.isArray() ||
        board.size() != BOARD_SIZE) {
        return false;
    }

    const int botColor = color.asInt();
    die = dice.asInt();
    if (botColor < 0 || botColor > 1 || die < 1 || die > PIECES_PER_SIDE) {
        return false;
    }

    // The request gives our color, and it is our turn to move.
    game.playerSide = botColor == 0 ? RED : BLUE;
    game.currentSide = game.playerSide;
    for (int row = 0; row < BOARD_SIZE; ++row) {
        const Json::Value& boardRow = board[row];
        if (!boardRow.isArray() || boardRow.size() != BOARD_SIZE) {
            return false;
        }
        for (int col = 0; col < BOARD_SIZE; ++col) {
            const Json::Value& cell = boardRow[col];
            if (!cell.isInt()) {
                return false;
            }
            const int piece = cell.asInt();
            if (piece < -PIECES_PER_SIDE || piece > PIECES_PER_SIDE) {
                return false;
            }
            game.board[row][col] = piece;
            if (piece != 0 &&
                !game.piecePositions.emplace(piece, Position{row, col}).second) {
                return false;
            }
        }
    }
    return true;
}

} // namespace

// Read the current Botzone request and handle its phase.
// Return 0 after writing a response, or 1 if no response was written.
int main() {
    std::string line;
    Json::Value input;
    Json::Reader reader;
    if (!std::getline(std::cin, line) || !reader.parse(line, input, false) ||
        !input.isObject()) {
        std::cerr << "Invalid Botzone input.\n";
        return 1;
    }

    // The current request is the one that has no matching response yet.
    const Json::Value& requests = input["requests"];
    const Json::Value& responses = input["responses"];
    if (!requests.isArray() || !responses.isArray() || requests.empty() ||
        responses.size() != requests.size() - 1) {
        std::cerr << "Invalid Botzone request history.\n";
        return 1;
    }

    const Json::Value& request = requests[responses.size()];
    if (request.isObject() && request["phase"] == "layout") {
        // Each number corresponds to the square at the same index in region.
        Json::Value layout(Json::arrayValue);
        for (int piece = 1; piece <= 6; ++piece) {
            layout.append(piece);
        }

        Json::Value output;
        output["response"]["layout"] = layout;
        std::cout << Json::FastWriter().write(output);
        return 0;
    }

    if (request.isObject() && request["phase"] == "move") {
        GameState game{};
        int die;
        if (!readMoveRequest(request, game, die)) {
            std::cerr << "Invalid Botzone move request.\n";
            return 1;
        }

        const std::vector<Move> moves = getLegalMoves(game, die);
        if (moves.empty()) {
            std::cerr << "No legal Botzone move.\n";
            return 1;
        }
        std::random_device seed;
        std::mt19937 randomEngine(seed());
        const Move move = chooseRandomMove(moves, randomEngine);

        // Botzone uses x for the row and y for the column.
        Json::Value output;
        Json::Value& response = output["response"];
        response["x0"] = move.from.row;
        response["y0"] = move.from.col;
        response["x1"] = move.to.row;
        response["y1"] = move.to.col;
        std::cout << Json::FastWriter().write(output);
        return 0;
    }

    std::cerr << "Unsupported Botzone request phase.\n";
    return 1;
}
