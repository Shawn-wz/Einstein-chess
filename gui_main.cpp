#include <raylib.h>

// Use the game engine's side IDs in place of raylib's color macros.
#undef RED
#undef BLUE
#include "local_game.h"

#include <algorithm>
#include <cstdlib>
#include <optional>
#include <random>
#include <utility>
#include <vector>

namespace {

constexpr int WINDOW_WIDTH = 740;
constexpr int WINDOW_HEIGHT = 560;
constexpr int BOARD_LEFT = 72;
constexpr int BOARD_TOP = 100;
constexpr int CELL_SIZE = 80;
constexpr int BOARD_PIXELS = BOARD_SIZE * CELL_SIZE;
constexpr int PANEL_LEFT = 512;
constexpr double COMPUTER_DELAY = 0.35;

constexpr Rectangle FIRST_BUTTON{260, 184, 220, 44};
constexpr Rectangle SECOND_BUTTON{260, 244, 220, 44};
constexpr Rectangle THIRD_BUTTON{260, 304, 220, 44};
constexpr Rectangle ACTION_BUTTON{PANEL_LEFT, 270, 192, 44};
constexpr Rectangle BACK_BUTTON{PANEL_LEFT, 456, 192, 44};

constexpr Color BACKGROUND{244, 240, 231, 255};
constexpr Color INK{33, 41, 50, 255};
constexpr Color MUTED{89, 94, 100, 255};
constexpr Color LIGHT_CELL{231, 221, 203, 255};
constexpr Color DARK_CELL{215, 200, 176, 255};
constexpr Color RED_PIECE{163, 53, 58, 255};
constexpr Color BLUE_PIECE{40, 83, 139, 255};
constexpr Color ELIGIBLE{93, 116, 87, 255};
constexpr Color SELECTED{34, 82, 70, 255};
constexpr Color TARGET{164, 201, 177, 255};
constexpr Color DISABLED_BUTTON{225, 221, 212, 255};

using Board = decltype(GameState::board);

constexpr OpeningOrder DEFAULT_OPENING{1, 2, 3, 4, 5, 6};

enum class Page { Menu, ChooseSide, Opening, Game };

// Hold the open page, the current game, and the pending board selection.
struct GuiState {
    Page page = Page::Menu;
    std::optional<LocalGame> game;
    int openingSide = RED;
    OpeningOrder opening = DEFAULT_OPENING;
    std::optional<Position> selected;
    double computerTurnAt = 0.0;
    bool quit = false;
};

// Compare two squares. Return true when both coordinates match.
bool sameSquare(Position first, Position second) {
    return first.row == second.row && first.col == second.col;
}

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

// Draw a button and dim it when its action is unavailable.
void drawButton(Rectangle bounds, const char* label, bool enabled = true,
                Color color = INK) {
    DrawRectangleRec(bounds, enabled ? color : DISABLED_BUTTON);
    drawCenteredText(label, static_cast<int>(bounds.x + bounds.width / 2),
                     static_cast<int>(bounds.y + bounds.height / 2), 20,
                     enabled ? RAYWHITE : MUTED);
}

// Draw the board, pieces, and highlights from the current legal moves.
// Outline eligible pieces and fill the selected piece's legal target cells.
// Opening setup uses an empty move list and can still show a selection.
void drawBoard(const Board& board, const std::optional<Position>& selected,
               const std::vector<Move>& moves = {}) {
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
            const Position square{row, col};
            int x = BOARD_LEFT + col * CELL_SIZE;
            int y = BOARD_TOP + row * CELL_SIZE;
            const bool target = std::any_of(moves.begin(), moves.end(), [&](const Move& move) {
                return selected && sameSquare(move.from, *selected) && sameSquare(move.to, square);
            });
            const bool eligible = std::any_of(moves.begin(), moves.end(), [&](const Move& move) {
                return sameSquare(move.from, square);
            });
            Color tile = (row + col) % 2 == 0 ? LIGHT_CELL : DARK_CELL;
            DrawRectangle(x, y, CELL_SIZE, CELL_SIZE, target ? TARGET : tile);

            int piece = board[row][col];
            if (piece != 0) {
                int centerX = x + CELL_SIZE / 2;
                int centerY = y + CELL_SIZE / 2;
                Color color = piece > 0 ? RED_PIECE : BLUE_PIECE;
                DrawCircle(centerX, centerY, 27, color);
                drawCenteredText(TextFormat("%d", std::abs(piece)), centerX,
                                 centerY, 26, RAYWHITE);
            }
            const bool chosen = selected && sameSquare(*selected, square);
            if (chosen || eligible) {
                Rectangle outline{static_cast<float>(x + 3),
                                  static_cast<float>(y + 3), CELL_SIZE - 6,
                                  CELL_SIZE - 6};
                DrawRectangleLinesEx(outline, 3, chosen ? SELECTED : ELIGIBLE);
            }
        }
    }
    DrawRectangleLines(BOARD_LEFT - 1, BOARD_TOP - 1, BOARD_PIXELS + 2,
                       BOARD_PIXELS + 2, INK);
}

// Build the arrangement preview with just the player's pieces.
// Return the display board for the current opening order.
Board openingBoard(const GuiState& gui) {
    Board board{};
    const auto& squares = getOpeningSquares(gui.openingSide);
    for (std::size_t i = 0; i < squares.size(); ++i) {
        const Position square = squares[i];
        board[square.row][square.col] = gui.openingSide * gui.opening[i];
    }
    return board;
}

// Handle a click on the opening board.
// Select a starting square or swap its piece with the next starting square clicked.
void arrangePiece(GuiState& gui, Position clicked) {
    const auto& squares = getOpeningSquares(gui.openingSide);
    const auto clickedSquare = std::find_if(squares.begin(), squares.end(), [&](Position square) {
        return sameSquare(square, clicked);
    });
    if (clickedSquare == squares.end()) {
        return;
    }
    if (!gui.selected) {
        gui.selected = clicked;
        return;
    }

    // The selection was made from the same list of opening squares.
    const auto selectedSquare = std::find_if(squares.begin(), squares.end(), [&](Position square) {
        return sameSquare(square, *gui.selected);
    });
    std::swap(gui.opening[selectedSquare - squares.begin()],
              gui.opening[clickedSquare - squares.begin()]);
    gui.selected.reset();
}

// List the moves that the player can currently choose in the game window.
// Return an empty list before rolling, on the computer's turn, or after a win.
std::vector<Move> playerMoves(const LocalGame& game) {
    if (game.state.currentSide != game.state.playerSide || hasWon(game.state)) {
        return {};
    }
    return getLegalMoves(game.state, game.die);
}

// Handle a click during a player turn.
// Update the selection or apply a legal move and schedule the computer's reply.
void chooseMove(GuiState& gui, Position clicked) {
    LocalGame& game = *gui.game;
    const auto moves = playerMoves(game);
    if (gui.selected) {
        if (sameSquare(*gui.selected, clicked)) {
            gui.selected.reset();
            return;
        }

        // A target takes priority over selecting another piece because friendly captures are legal.
        const auto move = std::find_if(moves.begin(), moves.end(), [&](const Move& candidate) {
            return sameSquare(candidate.from, *gui.selected) && sameSquare(candidate.to, clicked);
        });
        if (move != moves.end() && playPlayerMove(game, *move)) {
            gui.selected.reset();
            gui.computerTurnAt = GetTime() + COMPUTER_DELAY;
            return;
        }
    }

    if (std::any_of(moves.begin(), moves.end(), [&](const Move& move) {
            return sameSquare(move.from, clicked);
        })) {
        gui.selected = clicked;
    }
}

// Open the current game and schedule any pending computer reply.
// Clear the board selection while keeping the game and its pending roll.
void showGame(GuiState& gui) {
    gui.page = Page::Game;
    gui.selected.reset();
    gui.computerTurnAt = GetTime() + COMPUTER_DELAY;
}

// Handle a click on the current page.
// Change pages, edit the opening, or advance the current game as appropriate.
void handleClick(GuiState& gui, Vector2 mouse) {
    switch (gui.page) {
    case Page::Menu:
        if (CheckCollisionPointRec(mouse, FIRST_BUTTON)) {
            gui.page = Page::ChooseSide;
        } else if (gui.game && CheckCollisionPointRec(mouse, SECOND_BUTTON)) {
            showGame(gui);
        } else if (CheckCollisionPointRec(mouse, THIRD_BUTTON)) {
            gui.quit = true;
        }
        break;
    case Page::ChooseSide:
        if (CheckCollisionPointRec(mouse, THIRD_BUTTON)) {
            gui.page = Page::Menu;
        } else if (CheckCollisionPointRec(mouse, FIRST_BUTTON) ||
                   CheckCollisionPointRec(mouse, SECOND_BUTTON)) {
            gui.openingSide = CheckCollisionPointRec(mouse, FIRST_BUTTON) ? RED : BLUE;
            gui.opening = DEFAULT_OPENING;
            gui.selected.reset();
            gui.page = Page::Opening;
        }
        break;
    case Page::Opening:
        if (CheckCollisionPointRec(mouse, BACK_BUTTON)) {
            gui.page = Page::ChooseSide;
        } else if (CheckCollisionPointRec(mouse, ACTION_BUTTON)) {
            const auto engine = gui.game ? gui.game->randomEngine : std::mt19937{std::random_device{}()};
            gui.game = createLocalGame(gui.openingSide, gui.opening, engine);
            showGame(gui);
        } else if (auto square = squareAt(mouse)) {
            arrangePiece(gui, *square);
        }
        break;
    case Page::Game:
        if (CheckCollisionPointRec(mouse, BACK_BUTTON)) {
            gui.page = Page::Menu;
        } else if (gui.game->state.currentSide == gui.game->state.playerSide &&
                   !hasWon(gui.game->state)) {
            if (CheckCollisionPointRec(mouse, ACTION_BUTTON) && gui.game->die == 0) {
                rollLocalDie(*gui.game);
            } else if (auto square = squareAt(mouse)) {
                chooseMove(gui, *square);
            }
        }
        break;
    }
}

// Draw the active board, turn status, dice, and available game actions.
// The local game retains the winning side in currentSide at game over.
void drawGame(const GuiState& gui) {
    const LocalGame& game = *gui.game;
    const bool finished = hasWon(game.state);
    const bool playerTurn = game.state.currentSide == game.state.playerSide;
    const bool red = game.state.currentSide == RED;
    const char* side = red ? "Red" : "Blue";

    drawBoard(game.state.board, gui.selected, playerMoves(game));
    if (finished) {
        DrawText(TextFormat("%s wins", side), PANEL_LEFT, BOARD_TOP, 24, red ? RED_PIECE : BLUE_PIECE);
        DrawText(playerTurn ? "You win" : "Computer wins", PANEL_LEFT, BOARD_TOP + 38, 19, INK);
    } else {
        DrawText(TextFormat("%s to move", side), PANEL_LEFT, BOARD_TOP, 24, red ? RED_PIECE : BLUE_PIECE);
        if (!playerTurn) {
            DrawText("Computer is playing", PANEL_LEFT, BOARD_TOP + 38, 18, MUTED);
        } else if (game.die == 0) {
            DrawText("Your turn", PANEL_LEFT, BOARD_TOP + 38, 19, INK);
        } else {
            DrawText(gui.selected ? "Choose a target" : "Choose a piece", PANEL_LEFT, BOARD_TOP + 38, 19, INK);
        }

        if (game.die != 0) {
            DrawText(TextFormat("Roll %d", game.die), PANEL_LEFT, BOARD_TOP + 84, 27, INK);
        } else if (!game.history.empty()) {
            const TurnRecord& last = game.history.back();
            DrawText(TextFormat("%s rolled %d", last.before.currentSide == RED ? "Red" : "Blue", last.die),
                     PANEL_LEFT, BOARD_TOP + 84, 20, MUTED);
        }
        drawButton(ACTION_BUTTON, "Roll dice", playerTurn && game.die == 0);
    }
    drawButton(BACK_BUTTON, "Main menu");
}

// Draw the active page to the raylib window.
void drawPage(const GuiState& gui) {
    switch (gui.page) {
    case Page::Menu:
        drawCenteredText("Einstein Chess", WINDOW_WIDTH / 2, 110, 44, INK);
        drawButton(FIRST_BUTTON, "New game");
        drawButton(SECOND_BUTTON, gui.game && hasWon(gui.game->state) ? "View result" : "Continue",
                   gui.game.has_value());
        drawButton(THIRD_BUTTON, "Exit");
        break;
    case Page::ChooseSide:
        drawCenteredText("Choose your side", WINDOW_WIDTH / 2, 110, 34, INK);
        drawButton(FIRST_BUTTON, "Play red", true, RED_PIECE);
        drawButton(SECOND_BUTTON, "Play blue", true, BLUE_PIECE);
        drawButton(THIRD_BUTTON, "Back");
        break;
    case Page::Opening:
        DrawText("Arrange your pieces", BOARD_LEFT, 32, 32, INK);
        drawBoard(openingBoard(gui), gui.selected);
        DrawText(gui.openingSide == RED ? "You play red" : "You play blue", PANEL_LEFT, BOARD_TOP, 23,
                 gui.openingSide == RED ? RED_PIECE : BLUE_PIECE);
        DrawText("Click two pieces\nto swap them", PANEL_LEFT, BOARD_TOP + 42, 19, MUTED);
        drawButton(ACTION_BUTTON, "Start game");
        drawButton(BACK_BUTTON, "Back");
        break;
    case Page::Game:
        DrawText("Einstein Chess", BOARD_LEFT, 32, 32, INK);
        drawGame(gui);
        break;
    }
}

} // namespace

// Run the local human-versus-computer game in a raylib window.
// Read mouse clicks and draw the current page until the player exits.
// Return 0 on normal exit or 1 if raylib could not open a window.
int main() {
    InitWindow(WINDOW_WIDTH, WINDOW_HEIGHT, "Einstein Chess");
    if (!IsWindowReady()) {
        return 1;
    }
    SetTargetFPS(60);

    GuiState gui;

    while (!gui.quit && !WindowShouldClose()) {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            handleClick(gui, GetMousePosition());
        }
        // Let the player's move appear before replying, without blocking input.
        if (gui.page == Page::Game && gui.game->state.currentSide != gui.game->state.playerSide &&
            !hasWon(gui.game->state) && GetTime() >= gui.computerTurnAt) {
            playComputerTurn(*gui.game);
        }

        BeginDrawing();
        ClearBackground(BACKGROUND);
        drawPage(gui);
        EndDrawing();
    }

    CloseWindow();
    return 0;
}
