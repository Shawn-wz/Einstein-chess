#include "gui_board.h"
#include "gui_replay.h"
#include "gui_saves.h"
#include "ai.h"
#include "local_game.h"

#include <algorithm>
#include <optional>
#include <random>
#include <utility>
#include <vector>

namespace {

constexpr int WINDOW_WIDTH = 740;
constexpr int WINDOW_HEIGHT = 560;
constexpr int BOARD_LEFT = 72;
constexpr int BOARD_TOP = 100;
constexpr BoardLayout GAME_BOARD{BOARD_LEFT, BOARD_TOP, 80};
constexpr int PANEL_LEFT = 512;
constexpr double COMPUTER_DELAY = 0.35;

constexpr Rectangle FIRST_BUTTON{260, 184, 220, 44};
constexpr Rectangle SECOND_BUTTON{260, 244, 220, 44};
constexpr Rectangle THIRD_BUTTON{260, 304, 220, 44};
constexpr Rectangle EXIT_BUTTON{260, 364, 220, 44};
constexpr Rectangle ACTION_BUTTON{PANEL_LEFT, 270, 192, 44};
constexpr Rectangle HINT_BUTTON{PANEL_LEFT, 331, 90, 44};
constexpr Rectangle UNDO_BUTTON{PANEL_LEFT + 102, 331, 90, 44};
constexpr Rectangle SAVES_BUTTON{PANEL_LEFT, 392, 192, 44};
constexpr Rectangle BACK_BUTTON{PANEL_LEFT, 456, 192, 44};

constexpr OpeningOrder DEFAULT_OPENING{1, 2, 3, 4, 5, 6};

enum class Page { Menu, ChooseSide, Opening, Game, Saves, SavedResult, Replay };

// Hold the open page, the current game, and the pending board selection.
struct GuiState {
    Page page = Page::Menu;
    std::optional<LocalGame> game;
    std::optional<int> sourceSave;
    SaveScreen saves;
    Page returnFromSaves = Page::Menu;
    Page returnFromReplay = Page::Game;
    std::size_t replayStep = 0;
    int openingSide = RED;
    OpeningOrder opening = DEFAULT_OPENING;
    std::optional<Position> selected;
    std::optional<Move> hint;
    std::mt19937::result_type initialSeed = std::random_device{}();
    std::mt19937 hintEngine{initialSeed};
    double computerTurnAt = 0.0;
    bool quit = false;
};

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
            gui.hint.reset();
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

// Enter the save browser and remember the page to return to.
// Read the list from save/ and preview the current game's source slot if available.
void showSaves(GuiState& gui) {
    gui.returnFromSaves = gui.page;
    openSaveScreen(gui.saves, gui.sourceSave);
    gui.page = Page::Saves;
}

// Open the replay at the starting position and remember the calling page.
void showReplay(GuiState& gui) {
    gui.returnFromReplay = gui.page;
    gui.replayStep = 0;
    gui.page = Page::Replay;
}

// Get the game being replayed without taking ownership of its history.
// Return the current game for a game-page replay, or the save preview otherwise.
// Call only while the replay page is open.
const LocalGame& replayedGame(const GuiState& gui) {
    return gui.returnFromReplay == Page::Game ? *gui.game : *gui.saves.preview;
}

// Handle a click on the live game page and update the game or open another page.
// Cache one hint for the current roll, advancing only the separate hint engine.
void clickGame(GuiState& gui, Vector2 mouse) {
    LocalGame& game = *gui.game;
    const bool finished = hasWon(game.state);
    if (CheckCollisionPointRec(mouse, BACK_BUTTON)) {
        gui.page = Page::Menu;
    } else if (CheckCollisionPointRec(mouse, SAVES_BUTTON)) {
        showSaves(gui);
    } else if (CheckCollisionPointRec(mouse, UNDO_BUTTON)) {
        if (undoLocalMove(game)) {
            gui.selected.reset();
            gui.hint.reset();
        }
    } else if (finished && CheckCollisionPointRec(mouse, ACTION_BUTTON)) {
        showReplay(gui);
    } else if (!finished && game.state.currentSide == game.state.playerSide) {
        if (CheckCollisionPointRec(mouse, ACTION_BUTTON) && game.die == 0) {
            rollLocalDie(game);
        } else if (CheckCollisionPointRec(mouse, HINT_BUTTON) && !gui.hint) {
            const auto moves = playerMoves(game);
            if (!moves.empty()) {
                gui.hint = chooseRandomMove(moves, gui.hintEngine);
            }
        } else if (auto square = squareAt(GAME_BOARD, mouse)) {
            chooseMove(gui, *square);
        }
    }
}

// Handle a click on the current page.
// Update the opening, active game, save browser, or replay as appropriate.
void handleClick(GuiState& gui, Vector2 mouse) {
    switch (gui.page) {
    case Page::Menu:
        if (CheckCollisionPointRec(mouse, FIRST_BUTTON)) {
            gui.page = Page::ChooseSide;
        } else if (gui.game && CheckCollisionPointRec(mouse, SECOND_BUTTON)) {
            showGame(gui);
        } else if (CheckCollisionPointRec(mouse, THIRD_BUTTON)) {
            showSaves(gui);
        } else if (CheckCollisionPointRec(mouse, EXIT_BUTTON)) {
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
            const auto engine = gui.game ? gui.game->randomEngine : std::mt19937{gui.initialSeed};
            gui.game = createLocalGame(gui.openingSide, gui.opening, engine);
            gui.sourceSave.reset();
            gui.hint.reset();
            showGame(gui);
        } else if (auto square = squareAt(GAME_BOARD, mouse)) {
            arrangePiece(gui, *square);
        }
        break;
    case Page::Game:
        clickGame(gui, mouse);
        break;
    case Page::Saves:
        switch (clickSaveScreen(gui.saves, mouse, gui.game, gui.sourceSave)) {
        case SaveScreenResult::Back:
            gui.page = gui.returnFromSaves;
            break;
        case SaveScreenResult::Loaded:
            gui.hint.reset();
            showGame(gui);
            break;
        case SaveScreenResult::ViewResult:
            gui.page = Page::SavedResult;
            break;
        case SaveScreenResult::Replay:
            showReplay(gui);
            break;
        case SaveScreenResult::Stay:
            break;
        }
        break;
    case Page::SavedResult:
        if (CheckCollisionPointRec(mouse, BACK_BUTTON)) {
            gui.page = Page::Saves;
        } else if (CheckCollisionPointRec(mouse, ACTION_BUTTON)) {
            showReplay(gui);
        }
        break;
    case Page::Replay:
        if (clickReplay(replayedGame(gui), gui.replayStep, mouse)) {
            gui.page = gui.returnFromReplay;
        }
        break;
    }
}

// Draw the game board, turn status, dice, and available actions to the window.
// The local game retains the winning side in currentSide at game over.
// A saved result offers Replay and Back and leaves the current game in memory.
void drawGame(const LocalGame& game, const std::optional<Position>& selected,
              const std::optional<Move>& hint, bool viewingSavedResult = false) {
    const bool finished = hasWon(game.state);
    const bool playerTurn = game.state.currentSide == game.state.playerSide;
    const bool red = game.state.currentSide == RED;
    const char* side = red ? "Red" : "Blue";

    const auto moves = playerMoves(game);
    drawBoard(GAME_BOARD, game.state.board, selected, moves, hint);
    if (finished) {
        DrawText(TextFormat("%s wins", side), PANEL_LEFT, BOARD_TOP, 24, red ? RED_PIECE : BLUE_PIECE);
        DrawText(playerTurn ? "You win" : "Computer wins", PANEL_LEFT, BOARD_TOP + 38, 19, INK);
        drawButton(ACTION_BUTTON, "Replay");
    } else {
        DrawText(TextFormat("%s to move", side), PANEL_LEFT, BOARD_TOP, 24, red ? RED_PIECE : BLUE_PIECE);
        if (!playerTurn) {
            DrawText("Computer is playing", PANEL_LEFT, BOARD_TOP + 38, 18, MUTED);
        } else if (game.die == 0) {
            DrawText("Your turn", PANEL_LEFT, BOARD_TOP + 38, 19, INK);
        } else {
            DrawText(selected ? "Choose a target" : "Choose a piece", PANEL_LEFT, BOARD_TOP + 38, 19, INK);
        }

        if (game.die != 0) {
            DrawText(TextFormat("Roll %d", game.die), PANEL_LEFT, BOARD_TOP + 84, 27, INK);
        } else if (!game.history.empty()) {
            const TurnRecord& last = game.history.back();
            DrawText(TextFormat("%s rolled %d", last.before.currentSide == RED ? "Red" : "Blue", last.die),
                     PANEL_LEFT, BOARD_TOP + 84, 20, MUTED);
        }
        if (hint) {
            DrawText(TextFormat("Hint (%d, %d) -> (%d, %d)", hint->from.col + 1, hint->from.row + 1,
                                hint->to.col + 1, hint->to.row + 1), PANEL_LEFT, BOARD_TOP + 126, 17, INK);
        }
        drawButton(ACTION_BUTTON, "Roll dice", playerTurn && game.die == 0);
        drawButton(HINT_BUTTON, "Hint", !moves.empty());
    }
    if (!viewingSavedResult) {
        const bool canUndo = std::any_of(game.history.begin(), game.history.end(), [](const TurnRecord& turn) {
            return turn.randomEngine.has_value();
        });
        drawButton(UNDO_BUTTON, "Undo", canUndo);
        drawButton(SAVES_BUTTON, "Save game");
    }
    drawButton(BACK_BUTTON, viewingSavedResult ? "Back" : "Main menu");
}

// Draw the active page to the raylib window.
void drawPage(const GuiState& gui) {
    switch (gui.page) {
    case Page::Menu:
        drawCenteredText("Einstein Chess", WINDOW_WIDTH / 2, 110, 44, INK);
        drawButton(FIRST_BUTTON, "New game");
        drawButton(SECOND_BUTTON, gui.game && hasWon(gui.game->state) ? "View result" : "Continue",
                   gui.game.has_value());
        drawButton(THIRD_BUTTON, "Save files");
        drawButton(EXIT_BUTTON, "Exit");
        break;
    case Page::ChooseSide:
        drawCenteredText("Choose your side", WINDOW_WIDTH / 2, 110, 34, INK);
        drawButton(FIRST_BUTTON, "Play red", true, RED_PIECE);
        drawButton(SECOND_BUTTON, "Play blue", true, BLUE_PIECE);
        drawButton(THIRD_BUTTON, "Back");
        break;
    case Page::Opening:
        DrawText("Arrange your pieces", BOARD_LEFT, 32, 32, INK);
        drawBoard(GAME_BOARD, openingBoard(gui), gui.selected);
        DrawText(gui.openingSide == RED ? "You play red" : "You play blue", PANEL_LEFT, BOARD_TOP, 23,
                 gui.openingSide == RED ? RED_PIECE : BLUE_PIECE);
        DrawText("Click two pieces\nto swap them", PANEL_LEFT, BOARD_TOP + 42, 19, MUTED);
        drawButton(ACTION_BUTTON, "Start game");
        drawButton(BACK_BUTTON, "Back");
        break;
    case Page::Game:
        DrawText("Einstein Chess", BOARD_LEFT, 32, 32, INK);
        drawGame(*gui.game, gui.selected, gui.hint);
        break;
    case Page::Saves:
        drawSaveScreen(gui.saves, gui.game.has_value(), gui.sourceSave);
        break;
    case Page::SavedResult:
        DrawText(TextFormat("Save %d", *gui.saves.number), BOARD_LEFT, 32, 32, INK);
        drawGame(*gui.saves.preview, std::nullopt, std::nullopt, true);
        break;
    case Page::Replay:
        drawReplay(replayedGame(gui), gui.replayStep, GAME_BOARD);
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
