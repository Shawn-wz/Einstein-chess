#include <chrono>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "ai.h"
#include "game.h"
#include "jsoncpp/json.h"
#include "value-search.h"
#include "value.h"

namespace {

// Search budget; package-botzone.ps1 replaces the default value when packaging.
constexpr std::chrono::milliseconds SEARCH_TIME_LIMIT{50};

// Fixed opening layout returned for layout requests; package-botzone.ps1 replaces it from -Layout.
constexpr char OPENING_LAYOUT[] = "125634";
static_assert(sizeof(OPENING_LAYOUT) - 1 == PIECES_PER_SIDE, "Opening layout must list six pieces");

// Defined by package-botzone.ps1 from the exported text weights.
const char* embeddedValueWeights();

std::optional<ValueNetwork> loadEmbeddedValueNetwork() {
    std::istringstream input(embeddedValueWeights());
    return readValueNetwork(input);
}

// Rebuild the game from the judge's current move request.
// Pass a fresh GameState. Set the bot's side and the side to move, copy the
// board, and rebuild the position table. Store the judge's roll in die.
// Return false for an invalid color, die, or board. Use the outputs only on success.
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

    // Map the judge's colors (0 red, 1 blue) to our side constants.
    // A move request always arrives on the bot's turn.
    game.playerSide = botColor == 0 ? RED : BLUE;
    game.currentSide = game.playerSide;

    // The judge sends the full board, so rebuild the position table from it.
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
            // Skip empty squares and reject duplicate signed piece IDs.
            if (piece != 0 &&
                !game.piecePositions.emplace(piece, Position{row, col}).second) {
                return false;
            }
        }
    }
    return true;
}

} // namespace

// Handle one Botzone request.
// Read one JSON line from stdin. Write one JSON line to stdout and return 0
// on success. On failure, report the reason to stderr and return 1.
int main() {
    std::string line;
    Json::Value input;
    Json::Reader reader;
    if (!std::getline(std::cin, line) || !reader.parse(line, input, false) ||
        !input.isObject()) {
        std::cerr << "Invalid Botzone input.\n";
        return 1;
    }

    // Each completed turn has one response. The final request is still pending.
    const Json::Value& requests = input["requests"];
    const Json::Value& responses = input["responses"];
    if (!requests.isArray() || !responses.isArray() || requests.empty() ||
        responses.size() != requests.size() - 1) {
        std::cerr << "Invalid Botzone request history.\n";
        return 1;
    }

    const Json::Value& request = requests[responses.size()];
    if (request.isObject() && request["phase"] == "layout") {
        // Return the fixed arrangement in the order of the judge's region.
        Json::Value layout(Json::arrayValue);
        for (int i = 0; i < PIECES_PER_SIDE; ++i) {
            const int piece = OPENING_LAYOUT[i] - '0';
            if (piece < 1 || piece > PIECES_PER_SIDE) {
                std::cerr << "Invalid opening layout.\n";
                return 1;
            }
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

        // Reuse the local game's rules with the judge's die roll.
        const std::vector<Move> moves = getLegalMoves(game, die);
        if (moves.empty()) {
            std::cerr << "No legal Botzone move.\n";
            return 1;
        }

        // Use the embedded value network with iterative-deepening Expectiminimax.
        const std::optional<ValueNetwork> network = loadEmbeddedValueNetwork();
        if (!network) {
            std::cerr << "Invalid embedded value weights.\n";
            return 1;
        }
        const ValueSearchResult result =
            searchValueMoves(game, moves, *network, SEARCH_TIME_LIMIT,
                             VALUE_SEARCH_MAX_DEPTH, ValueSearchMode::MoveOnly);
        const Move move = result.move;

        // Encode zero-based squares with the row in x and the column in y.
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
