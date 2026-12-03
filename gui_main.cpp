#include <raylib.h>

// Use the game engine's side IDs in place of raylib's color macros.
#undef RED
#undef BLUE
#include "game.h"

#include <cstdlib>
#include <optional>

namespace {

constexpr int WINDOW_WIDTH = 740;
constexpr int WINDOW_HEIGHT = 560;
constexpr int BOARD_LEFT = 72;
constexpr int BOARD_TOP = 100;
constexpr int CELL_SIZE = 80;
constexpr int BOARD_PIXELS = BOARD_SIZE * CELL_SIZE;

constexpr Color BACKGROUND{244, 240, 231, 255};
constexpr Color INK{33, 41, 50, 255};
constexpr Color MUTED{89, 94, 100, 255};
constexpr Color LIGHT_CELL{231, 221, 203, 255};
constexpr Color DARK_CELL{215, 200, 176, 255};
constexpr Color RED_PIECE{163, 53, 58, 255};
constexpr Color BLUE_PIECE{40, 83, 139, 255};

// Translate a mouse position into a zero-based board square.
// Return no square for pixels outside the board, including its right and bottom edges.
std::optional<Position> squareAt(Vector2 mouse) {
    float x = mouse.x - BOARD_LEFT;
    float y = mouse.y - BOARD_TOP;
    if (x < 0 || y < 0 || x >= BOARD_PIXELS || y >= BOARD_PIXELS) {
        return std::nullopt;
    }
    return Position{static_cast<int>(y) / CELL_SIZE,
                    static_cast<int>(x) / CELL_SIZE};
}

// Draw a label centered on the given pixel coordinates.
void drawCenteredText(const char* label, int x, int y, int size, Color color) {
    DrawText(label, x - MeasureText(label, size) / 2, y - size / 2, size, color);
}

// Draw the axes, board cells, numbered pieces, and the selected square outline.
// Read the signed piece IDs from game.board. An empty selection draws no outline.
void drawBoard(const GameState& game, const std::optional<Position>& selected) {
    drawCenteredText("y\\x", BOARD_LEFT - 24, BOARD_TOP - 18, 17, MUTED);
    for (int i = 0; i < BOARD_SIZE; ++i) {
        int center = i * CELL_SIZE + CELL_SIZE / 2;
        drawCenteredText(TextFormat("%d", i + 1), BOARD_LEFT + center,
                         BOARD_TOP - 18, 18, MUTED);
        drawCenteredText(TextFormat("%d", i + 1), BOARD_LEFT - 24,
                         BOARD_TOP + center, 18, MUTED);
    }

    for (int row = 0; row < BOARD_SIZE; ++row) {
        for (int col = 0; col < BOARD_SIZE; ++col) {
            int x = BOARD_LEFT + col * CELL_SIZE;
            int y = BOARD_TOP + row * CELL_SIZE;
            Color tile = (row + col) % 2 == 0 ? LIGHT_CELL : DARK_CELL;
            DrawRectangle(x, y, CELL_SIZE, CELL_SIZE, tile);

            int piece = game.board[row][col];
            if (piece != 0) {
                int centerX = x + CELL_SIZE / 2;
                int centerY = y + CELL_SIZE / 2;
                Color color = piece > 0 ? RED_PIECE : BLUE_PIECE;
                DrawCircle(centerX, centerY, 27, color);
                drawCenteredText(TextFormat("%d", std::abs(piece)), centerX,
                                 centerY, 26, RAYWHITE);
            }
            if (selected && selected->row == row && selected->col == col) {
                Rectangle outline{static_cast<float>(x + 3),
                                  static_cast<float>(y + 3), CELL_SIZE - 6,
                                  CELL_SIZE - 6};
                DrawRectangleLinesEx(outline, 3, INK);
            }
        }
    }
    DrawRectangleLines(BOARD_LEFT - 1, BOARD_TOP - 1, BOARD_PIXELS + 2,
                       BOARD_PIXELS + 2, INK);
}

} // namespace

// Open the board preview and run the input and drawing loop until it closes.
// Return 0 on normal exit or 1 if raylib could not open a window.
int main() {
    InitWindow(WINDOW_WIDTH, WINDOW_HEIGHT, "Einstein Chess");
    if (!IsWindowReady()) {
        return 1;
    }
    SetTargetFPS(60);

    constexpr OpeningOrder opening{1, 2, 3, 4, 5, 6};
    const GameState game = createGame(RED, opening, opening);
    std::optional<Position> selected;

    while (!WindowShouldClose()) {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (auto clicked = squareAt(GetMousePosition())) {
                selected = clicked;
            }
        }

        BeginDrawing();
        ClearBackground(BACKGROUND);
        DrawText("Einstein Chess", BOARD_LEFT, 32, 32, INK);
        drawBoard(game, selected);

        DrawText("Opening position", 512, BOARD_TOP, 22, INK);
        DrawText("Red to move", 512, BOARD_TOP + 36, 20, RED_PIECE);
        if (selected) {
            DrawText(TextFormat("Selected (%d, %d)", selected->col + 1,
                                selected->row + 1),
                     512, BOARD_TOP + 102, 20, INK);
        } else {
            DrawText("Click a square", 512, BOARD_TOP + 102, 20, MUTED);
        }
        EndDrawing();
    }

    CloseWindow();
    return 0;
}
