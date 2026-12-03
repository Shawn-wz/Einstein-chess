#include "console.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

namespace {

// Parse a single integer from a full input line.
// Return true with number assigned if the line contains only the integer and whitespace.
bool parseNumber(const std::string& line, int& number) {
    std::istringstream input(line);
    char extra;
    return (input >> number) && !(input >> extra);
}

// Read a turn command from stdin, retrying invalid input with the same prompt.
// Accept Enter for rolling and a hint request when there are numbered choices.
// Return Menu on EOF.
TurnInput readTurnInput(const std::string& prompt, int moveCount = 0) {
    std::cout << prompt;
    std::string line;
    while (std::getline(std::cin, line)) {
        if (line == "m" || line == "M") {
            return {TurnAction::Menu};
        }
        if (line == "u" || line == "U") {
            return {TurnAction::Undo};
        }
        if (moveCount > 0 && (line == "h" || line == "H" ||
                              line == "hint" || line == "HINT")) {
            return {TurnAction::Hint};
        }
        if (moveCount == 0 && line.empty()) {
            return {TurnAction::Confirm};
        }
        int number;
        if (moveCount > 0 && parseNumber(line, number) && number >= 1 &&
            number <= moveCount) {
            return {TurnAction::Move, number};
        }
        std::cout << "Invalid command. " << prompt;
    }
    return {TurnAction::Menu};
}

// Display a square's coordinates.
// Write one-based (x, y) to stdout without adding a newline.
void printPosition(Position position) {
    std::cout << '(' << position.col + 1 << ", " << position.row + 1 << ')';
}

// Display a save's modification time on stdout in local time, or print "Unknown".
void printSaveTime(const std::optional<std::filesystem::file_time_type>& modified) {
    if (modified) {
        using std::chrono::system_clock;
        using FileClock = std::filesystem::file_time_type::clock;
        // In C++17, translate the file clock using the two clocks' current readings.
        const auto systemTime = system_clock::now() + (*modified - FileClock::now());
        const auto seconds = std::chrono::round<std::chrono::seconds>(systemTime);
        const std::time_t timestamp = system_clock::to_time_t(seconds);
        if (const std::tm* local = std::localtime(&timestamp)) {
            std::cout << std::put_time(local, "%Y-%m-%d %H:%M:%S");
            return;
        }
    }
    std::cout << "Unknown";
}

// Preview a saved board with its winner or the pending turn on stdout.
void printSavePreview(int number, const LocalGame& game) {
    std::cout << "\nSave " << number << " preview\n";
    printBoard(game.state);
    const char* side = game.state.currentSide == RED ? "Red" : "Blue";
    if (hasWon(game.state)) {
        std::cout << side << " wins!\n";
        return;
    }
    std::cout << "To move: " << side << "\nDie: ";
    if (game.die == 0) {
        std::cout << "Not rolled\n";
    } else {
        std::cout << game.die << '\n';
    }
}

// Read Y/N from stdin and retry invalid answers with a prompt on stdout.
// Return true for Y/y, or false for N/n, an empty line, or a failed read.
bool readConfirmation() {
    std::string line;
    while (std::getline(std::cin, line)) {
        if (line == "Y" || line == "y") {
            return true;
        }
        if (line.empty() || line == "N" || line == "n") {
            return false;
        }
        std::cout << "Enter Y to confirm or N to cancel: ";
    }
    return false;
}

} // namespace

// Display the current board.
// Write it to stdout with one-based x labels above and y labels on the left.
void printBoard(const GameState& game) {
    constexpr int cellWidth = 4;
    std::cout << "y\\x";
    for (int col = 0; col < BOARD_SIZE; ++col) {
        std::cout << std::setw(cellWidth) << col + 1;
    }
    std::cout << '\n';

    for (int row = 0; row < BOARD_SIZE; ++row) {
        std::cout << std::setw(3) << row + 1;
        for (int col = 0; col < BOARD_SIZE; ++col) {
            int piece = game.board[row][col];
            std::string label = ".";
            if (piece != 0) {
                label = piece > 0 ? "R" : "B";
                label += std::to_string(std::abs(piece));
            }
            std::cout << std::setw(cellWidth) << label;
        }
        std::cout << '\n';
    }
}

// Display a move's starting and ending squares.
// Write start -> end to stdout in one-based (x, y) coordinates.
void printMove(const Move& move) {
    printPosition(move.from);
    std::cout << " -> ";
    printPosition(move.to);
}

// Read and validate the player's opening arrangement.
// Show the opening squares on stdout and read piece numbers from stdin.
// Return true with opening filled in display order, or false on a failed read.
// Use opening only on success.
bool readOpeningOrder(int side, OpeningOrder& opening) {
    std::cout << "\nOpening squares (x, y):";
    for (Position square : getOpeningSquares(side)) {
        std::cout << ' ';
        printPosition(square);
    }
    std::cout << "\nEnter piece numbers 1-6 in that order, separated by spaces: ";

    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream input(line);
        std::array<bool, PIECES_PER_SIDE + 1> used{};
        bool valid = true;
        std::string token;
        // Require one digit per token and reject repeated piece numbers.
        for (int& piece : opening) {
            if (!(input >> token) || token.size() != 1) {
                valid = false;
                break;
            }

            piece = token[0] - '0';
            if (piece < 1 || piece > PIECES_PER_SIDE || used[piece]) {
                valid = false;
                break;
            }
            used[piece] = true;
        }

        char extra;
        if (valid && !(input >> extra)) {
            return true;
        }
        std::cout << "Invalid opening. Enter each number from 1 to 6 once: ";
    }
    return false;
}

// Show the player's move choices.
// Write the eligible pieces and supplied moves to stdout, numbering moves from 1.
void printMoveChoices(const GameState& game, const std::vector<Move>& moves) {
    // A piece can appear as the starting square of several legal moves.
    std::array<bool, PIECES_PER_SIDE + 1> eligible{};
    for (const Move& move : moves) {
        int piece = game.board[move.from.row][move.from.col];
        eligible[std::abs(piece)] = true;
    }

    std::cout << "Eligible pieces:";
    for (int piece = 1; piece <= PIECES_PER_SIDE; ++piece) {
        if (eligible[piece]) {
            std::cout << ' ' << (game.currentSide == RED ? 'R' : 'B') << piece;
        }
    }

    std::cout << "\nLegal moves (x, y)\n";
    int number = 1;
    for (const Move& move : moves) {
        std::cout << number << ". ";
        printMove(move);
        std::cout << '\n';
        ++number;
    }
}

// Display the suggestion's number, piece, and move on stdout.
// Find the hint in moves to display its one-based number.
void printMoveHint(const GameState& game, const std::vector<Move>& moves, const Move& hint) {
    const auto choice = std::find_if(moves.begin(), moves.end(), [&hint](const Move& move) {
        return move.from.row == hint.from.row && move.from.col == hint.from.col &&
               move.to.row == hint.to.row && move.to.col == hint.to.col;
    });
    const auto moveNumber = choice - moves.begin() + 1;
    const int piece = game.board[hint.from.row][hint.from.col];
    std::cout << "Suggested move: " << moveNumber << ". "
              << (piece > 0 ? 'R' : 'B') << std::abs(piece) << ' ';
    printMove(hint);
    std::cout << '\n';
}

// Ask the player to roll, undo, or return to the menu.
// Return Confirm for Enter, Undo for U/u, or Menu for M/m or EOF.
TurnAction readRollCommand() {
    return readTurnInput("\nPress Enter to roll, U to undo, or M for the main menu: ").action;
}

// Read the player's move selection or a command for a hint, undo, or the menu.
// Set the one-based move number only when the player selects a legal choice.
TurnInput readMoveCommand(int moveCount) {
    return readTurnInput("Choose a move (1-" + std::to_string(moveCount) +
                         "), H or hint for a suggestion, U to undo, or M for the main menu: ",
                         moveCount);
}

// Read a command at the final board, retrying invalid input.
// An empty line or failed read returns to the main menu.
FinishAction readFinishAction() {
    std::string line;
    std::cout << "\nFinished game\nS. Save game\nR. Replay\nU. Undo\n"
              << "Enter/M. Main menu\nChoose S, R, U, or Enter/M: ";
    while (std::getline(std::cin, line) && !line.empty() && line != "m" && line != "M") {
        if (line == "s" || line == "S") {
            return FinishAction::Save;
        }
        if (line == "r" || line == "R") {
            return FinishAction::Replay;
        }
        if (line == "u" || line == "U") {
            return FinishAction::Undo;
        }
        std::cout << "Invalid command. Choose S, R, U, or Enter/M: ";
    }
    return FinishAction::Menu;
}

// Display the position after step moves. Step zero shows the starting board.
// Advance or go back on stdin until the player returns or input ends.
void replayGame(const LocalGame& game) {
    const auto& history = game.history;
    std::size_t step = 0;
    std::string line;
    while (true) {
        std::cout << "\nReplay " << step << '/' << history.size() << '\n';
        if (step > 0) {
            const TurnRecord& turn = history[step - 1];
            std::cout << (turn.before.currentSide == RED ? "Red" : "Blue")
                      << " rolled " << turn.die << " and moved ";
            printMove(turn.move);
            std::cout << '\n';
        }
        printBoard(step < history.size() ? history[step].before : game.state);
        if (step == history.size() && hasWon(game.state)) {
            std::cout << (game.state.currentSide == RED ? "Red" : "Blue") << " wins!\n";
        } else if (history.empty()) {
            std::cout << "No moves recorded.\n";
        }

        std::cout << "Enter/N for next, P for previous, or M to return: ";
        if (!std::getline(std::cin, line) || line == "m" || line == "M") {
            return;
        }
        if (line.empty() || line == "n" || line == "N") {
            if (step < history.size()) {
                ++step;
            } else {
                std::cout << "Already at the last position.\n";
            }
        } else if (line == "p" || line == "P") {
            if (step > 0) {
                --step;
            } else {
                std::cout << "Already at the first position.\n";
            }
        } else {
            std::cout << "Invalid replay command.\n";
        }
    }
}

// Ask the player to choose a side.
// Prompt on stdout and return RED or BLUE from stdin, or an empty result if input ends.
std::optional<int> readPlayerSide() {
    std::cout << "Choose your side (1 = Red, 2 = Blue): ";
    std::string choice;
    while (std::getline(std::cin, choice)) {
        if (choice == "1" || choice == "2") {
            return choice == "1" ? RED : BLUE;
        }
        std::cout << "Please enter 1 for Red or 2 for Blue: ";
    }
    return std::nullopt;
}

// Show the save menu and read the player's action.
// Prompt on stdout and retry invalid input from stdin. Return Cancel for M/m or EOF.
SaveAction readSaveAction() {
    std::cout << "\nSave game\n1. Create new save\n2. Overwrite existing save\n"
              << "M. Back\nChoose 1, 2, or M: ";
    std::string line;
    while (std::getline(std::cin, line) && line != "M" && line != "m") {
        if (line == "1") {
            return SaveAction::Create;
        }
        if (line == "2") {
            return SaveAction::Overwrite;
        }
        std::cout << "Invalid save action. Choose 1, 2, or M: ";
    }
    return SaveAction::Cancel;
}

// Display the save list and ask which game to preview.
// Print save details on stdout and retry invalid selections from stdin. An empty
// line uses defaultNumber when it is listed.
// Return std::nullopt if there are no saves, the player cancels, or reading fails.
std::optional<int> readSaveNumber(const std::vector<SaveInfo>& saves,
                                  std::optional<int> defaultNumber) {
    if (saves.empty()) {
        std::cout << "No saves found.\n";
        return std::nullopt;
    }

    std::cout << "\nAvailable saves (last saved in local time)\n";
    bool hasDefault = false;
    for (const SaveInfo& save : saves) {
        std::cout << "Save " << save.number << " | ";
        printSaveTime(save.modified);
        if (save.playerSide) {
            std::cout << " | You play " << (*save.playerSide == RED ? "Red" : "Blue");
            if (save.winner) {
                std::cout << " | " << (*save.winner == RED ? "Red" : "Blue") << " won";
            }
        } else {
            std::cout << " | Unreadable or invalid";
        }
        if (defaultNumber && save.number == *defaultNumber) {
            std::cout << " | Loaded save";
            hasDefault = true;
        }
        std::cout << '\n';
    }

    if (hasDefault) {
        std::cout << "Press Enter to select save " << *defaultNumber << ".\n";
    }
    std::cout << "Enter a save number to preview or M to go back: ";
    std::string line;
    while (std::getline(std::cin, line) && line != "M" && line != "m") {
        if (line.empty() && hasDefault) {
            return defaultNumber;
        }
        int number;
        if (parseNumber(line, number) &&
            std::any_of(saves.begin(), saves.end(),
                        [number](const SaveInfo& save) { return save.number == number; })) {
            return number;
        }
        std::cout << "Invalid save number. Enter a listed number or M: ";
    }
    return std::nullopt;
}

// Show the saved board before loading it or opening it for replay.
// Print the preview on stdout and read Y/N from stdin. Return true for Y/y,
// or false for N/n, an empty line, or a failed read.
bool confirmOpenSave(const char* action, int number, const LocalGame& game) {
    printSavePreview(number, game);
    std::cout << action << " this save? (y/N): ";
    return readConfirmation();
}

// Show the target preview or a preview failure on stdout, then read Y/N from stdin.
// Return true for Y/y, or false on cancellation or input failure.
bool confirmSaveChange(const char* action, int number, const std::optional<LocalGame>& game) {
    if (game) {
        printSavePreview(number, *game);
    } else {
        std::cout << "\nCould not preview save " << number << ".\n";
    }
    std::cout << action << " save " << number << "? (y/N): ";
    return readConfirmation();
}
