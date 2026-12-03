#include "gui_board.h"

#include <algorithm>
#include <cstdlib>

namespace {

constexpr Color LIGHT_CELL{231, 221, 203, 255};
constexpr Color DARK_CELL{215, 200, 176, 255};
constexpr Color ELIGIBLE{93, 116, 87, 255};
constexpr Color SELECTED{34, 82, 70, 255};
constexpr Color TARGET{164, 201, 177, 255};
constexpr Color MOVE_MARK{162, 99, 6, 255};
constexpr Color DISABLED_BUTTON{225, 221, 212, 255};

} // namespace

// Compare two squares. Return true when both coordinates match.
bool sameSquare(Position first, Position second) {
    return first.row == second.row && first.col == second.col;
}

// Translate a mouse position into a zero-based board square.
// Return no square for pixels outside the board, including its right and bottom edges.
std::optional<Position> squareAt(BoardLayout layout, Vector2 mouse) {
    const int boardPixels = BOARD_SIZE * layout.cellSize;
    float x = mouse.x - layout.left;
    float y = mouse.y - layout.top;
    if (x < 0 || y < 0 || x >= boardPixels || y >= boardPixels) {
        return std::nullopt;
    }
    return Position{static_cast<int>(y) / layout.cellSize,
                    static_cast<int>(x) / layout.cellSize};
}

// Draw a label centered on the given pixel coordinates.
void drawCenteredText(const char* label, int x, int y, int size, Color color) {
    DrawText(label, x - MeasureText(label, size) / 2, y - size / 2, size, color);
}

// Draw a button and dim it when its action is unavailable.
void drawButton(Rectangle bounds, const char* label, bool enabled, Color color) {
    DrawRectangleRec(bounds, enabled ? color : DISABLED_BUTTON);
    drawCenteredText(label, static_cast<int>(bounds.x + bounds.width / 2),
                     static_cast<int>(bounds.y + bounds.height / 2), 20,
                     enabled ? RAYWHITE : MUTED);
}

// Draw the board, pieces, and highlights from the current legal moves.
// Outline eligible pieces and fill the selected piece's legal target cells.
// Draw an additional outline around each endpoint of a hint or replayed move.
void drawBoard(BoardLayout layout, const Board& board, const std::optional<Position>& selected,
               const std::vector<Move>& moves, const std::optional<Move>& markedMove) {
    const int boardPixels = BOARD_SIZE * layout.cellSize;
    const int labelSize = layout.cellSize / 5 + 2;
    drawCenteredText("y\\x", layout.left - 24, layout.top - 18, labelSize, MUTED);
    for (int i = 0; i < BOARD_SIZE; ++i) {
        int center = i * layout.cellSize + layout.cellSize / 2;
        drawCenteredText(TextFormat("%d", i + 1), layout.left + center,
                         layout.top - 18, labelSize, MUTED);
        drawCenteredText(TextFormat("%d", i + 1), layout.left - 24,
                         layout.top + center, labelSize, MUTED);
    }

    for (int row = 0; row < BOARD_SIZE; ++row) {
        for (int col = 0; col < BOARD_SIZE; ++col) {
            const Position square{row, col};
            int x = layout.left + col * layout.cellSize;
            int y = layout.top + row * layout.cellSize;
            const bool target = std::any_of(moves.begin(), moves.end(), [&](const Move& move) {
                return selected && sameSquare(move.from, *selected) && sameSquare(move.to, square);
            });
            const bool eligible = std::any_of(moves.begin(), moves.end(), [&](const Move& move) {
                return sameSquare(move.from, square);
            });
            Color tile = (row + col) % 2 == 0 ? LIGHT_CELL : DARK_CELL;
            DrawRectangle(x, y, layout.cellSize, layout.cellSize, target ? TARGET : tile);

            int piece = board[row][col];
            if (piece != 0) {
                int centerX = x + layout.cellSize / 2;
                int centerY = y + layout.cellSize / 2;
                Color color = piece > 0 ? RED_PIECE : BLUE_PIECE;
                DrawCircle(centerX, centerY, (layout.cellSize + 1) / 3, color);
                drawCenteredText(TextFormat("%d", std::abs(piece)), centerX,
                                 centerY, layout.cellSize / 3, RAYWHITE);
            }
            const bool chosen = selected && sameSquare(*selected, square);
            if (chosen || eligible) {
                Rectangle outline{static_cast<float>(x + 3),
                                  static_cast<float>(y + 3), static_cast<float>(layout.cellSize - 6),
                                  static_cast<float>(layout.cellSize - 6)};
                DrawRectangleLinesEx(outline, 3, chosen ? SELECTED : ELIGIBLE);
            }
            if (markedMove && (sameSquare(markedMove->from, square) || sameSquare(markedMove->to, square))) {
                Rectangle outline{static_cast<float>(x + 8), static_cast<float>(y + 8),
                                  static_cast<float>(layout.cellSize - 16),
                                  static_cast<float>(layout.cellSize - 16)};
                DrawRectangleLinesEx(outline, 3, MOVE_MARK);
            }
        }
    }
    DrawRectangleLines(layout.left - 1, layout.top - 1, boardPixels + 2,
                       boardPixels + 2, INK);
}
