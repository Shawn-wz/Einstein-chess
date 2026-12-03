#include <charconv>
#include <cstdint>
#include <iostream>
#include <optional>
#include <random>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "ai.h"
#include "console.h"
#include "game.h"
#include "local_game.h"
#include "save.h"

// Undo the latest player move and display the result.
// Restore the board, roll, and random engine and trim the history on success.
// Print the restored board or report to stdout that no player move can be undone.
void undoMove(LocalGame& game) {
    if (!undoLocalMove(game)) {
        std::cout << "No player move to undo.\n";
        return;
    }

    std::cout << "\nMove undone. Restored board\n";
    printBoard(game.state);
}

// Print a completed move, the resulting board, and any winner to stdout.
// Return true if the resulting position ends the game, or false if play continues.
bool printPlayedMove(const GameState& game, const Move& move) {
    std::cout << "\nBoard after ";
    printMove(move);
    std::cout << '\n';
    printBoard(game);
    const bool won = hasWon(game);
    if (won) {
        std::cout << (game.currentSide == RED ? "Red" : "Blue") << " wins!\n";
    }
    return won;
}

// Run an unfinished local game through the terminal.
// Read turn commands from stdin and print rolls, moves, and boards to stdout.
// Update the board, roll, history, and game engine as play advances. Advance
// hintEngine for each new suggestion. Return true at a win, or false on leaving
// play, reaching EOF, or failing to apply a move.
bool playGame(LocalGame& localGame, std::mt19937& hintEngine) {
    const GameState& game = localGame.state;
    while (true) {
        const bool playerTurn = game.currentSide == game.playerSide;
        // A paused or restored turn can already have a dice roll.
        const bool needsRoll = localGame.die == 0;
        if (needsRoll) {
            if (playerTurn) {
                const TurnAction action = readRollCommand();
                if (action == TurnAction::Menu) {
                    return false;
                }
                if (action == TurnAction::Undo) {
                    undoMove(localGame);
                    continue;
                }
            }
            rollLocalDie(localGame);
        }

        std::cout << '\n'
                  << (game.currentSide == RED ? "Red" : "Blue")
                  << (playerTurn ? " (you)" : " (computer)")
                  << (needsRoll ? " rolls " : " already rolled ")
                  << localGame.die << '\n';
        Move move;
        if (playerTurn) {
            const std::vector<Move> moves = getLegalMoves(game, localGame.die);
            printMoveChoices(game, moves);
            const int moveCount = static_cast<int>(moves.size());
            TurnInput input = readMoveCommand(moveCount);
            if (input.action == TurnAction::Hint) {
                // Repeat the same suggestion until the player chooses another action.
                const Move hint = chooseRandomMove(moves, hintEngine);
                do {
                    printMoveHint(game, moves, hint);
                    input = readMoveCommand(moveCount);
                } while (input.action == TurnAction::Hint);
            }
            if (input.action == TurnAction::Menu) {
                return false;
            }
            if (input.action == TurnAction::Undo) {
                undoMove(localGame);
                continue;
            }
            move = moves[input.moveNumber - 1];
            if (!playPlayerMove(localGame, move)) {
                return false;
            }
        } else {
            const auto computerMove = playComputerTurn(localGame);
            if (!computerMove) {
                return false;
            }
            move = *computerMove;
        }

        if (printPlayedMove(game, move)) {
            return true;
        }
    }
}

// Parse a command-line seed.
// Return true if the whole string is a valid unsigned 32-bit decimal number.
// Use the output seedValue only on success.
bool parseSeed(const std::string& text, std::uint32_t& seedValue) {
    const char* end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, seedValue);
    return result.ec == std::errc{} && result.ptr == end;
}

// Set up a new local game through the terminal.
// Prompt on stdout, read the player's side and opening from stdin, then print
// the opening board and sides to stdout. Use a copy of randomEngine for setup.
// Return the new game, or std::nullopt if a read fails during setup.
std::optional<LocalGame> startNewGame(const std::mt19937& randomEngine) {
    const auto chosenSide = readPlayerSide();
    if (!chosenSide) {
        return std::nullopt;
    }

    const int playerSide = *chosenSide;
    OpeningOrder playerOpening;
    if (!readOpeningOrder(playerSide, playerOpening)) {
        return std::nullopt;
    }

    LocalGame localGame = createLocalGame(playerSide, playerOpening, randomEngine);
    const GameState& game = localGame.state;
    std::cout << "\nOpening board\n";
    printBoard(game);

    std::cout << "\nYou play " << (game.playerSide == RED ? "Red" : "Blue")
              << ".\n";
    std::cout << "Red moves first ("
              << (game.currentSide == game.playerSide ? "you" : "computer")
              << ").\n";

    return localGame;
}

// Save the current game using the player's choice from stdin.
// Offer its source save as the default overwrite target and report the result on stdout.
void saveCurrentGame(const LocalGame& game, std::optional<int> loadedSaveNumber) {
    const SaveAction action = readSaveAction();
    if (action == SaveAction::Create) {
        if (const auto path = saveGame(game)) {
            std::cout << "Game saved to " << path->generic_string() << ".\n";
        } else {
            std::cout << "Could not create a new save.\n";
        }
    } else if (action == SaveAction::Overwrite) {
        const auto number = readSaveNumber(listSaves(), loadedSaveNumber);
        if (!number || !confirmSaveChange("Overwrite", *number, loadGame(*number))) {
            return;
        }

        if (overwriteSave(game, *number)) {
            std::cout << "Save " << *number << " overwritten.\n";
        } else {
            std::cout << "Could not overwrite save " << *number << ".\n";
        }
    }
}

// Run or resume a game, keeping its final board available for terminal actions.
// Use hintEngine for suggestions during play.
// Saving and replaying return to the finish menu. Undo resumes play if successful.
void playCurrentGame(LocalGame& game, std::optional<int> loadedSaveNumber,
                     std::mt19937& hintEngine) {
    while (true) {
        if (!hasWon(game.state) && !playGame(game, hintEngine)) {
            return;
        }

        switch (readFinishAction()) {
        case FinishAction::Save:
            saveCurrentGame(game, loadedSaveNumber);
            break;
        case FinishAction::Replay:
            replayGame(game);
            break;
        case FinishAction::Undo:
            undoMove(game);
            break;
        case FinishAction::Menu:
            return;
        }
    }
}

// Run the game's command-line interface.
// Read commands from stdin and display the menu and game on stdout. Return 0
// after Exit or a failed stdin read. For invalid arguments, print usage to
// stderr and return 1.
int main(int argc, char* argv[]) {
    // Read each seed option at most once, in either order.
    std::optional<std::uint32_t> gameSeed;
    std::optional<std::uint32_t> hintSeed;
    int arg = 1;
    for (; arg + 1 < argc; arg += 2) {
        const std::string option = argv[arg];
        std::uint32_t value;
        if (!parseSeed(argv[arg + 1], value)) {
            break;
        }
        if (option == "--seed" && !gameSeed) {
            gameSeed = value;
        } else if (option == "--hint-seed" && !hintSeed) {
            hintSeed = value;
        } else {
            break;
        }
    }
    if (arg != argc) {
        std::cerr << "Usage: Einstein-chess.exe [--seed <0-4294967295>] "
                     "[--hint-seed <0-4294967295>]\n";
        return 1;
    }

    if (!gameSeed) {
        gameSeed = std::random_device{}();
    }
    // Share the default seed while keeping the engines' states separate.
    std::mt19937 randomEngine(*gameSeed);
    std::mt19937 hintEngine(hintSeed.value_or(*gameSeed));
    std::optional<LocalGame> currentGame;
    std::optional<int> loadedSaveNumber;
    while (std::cin) {
        std::cout << "\nMain menu\n1. New game\n2. Continue\n3. Save game\n"
                  << "4. Load game\n5. Delete save\n6. Replay save\n7. Exit\nChoose 1-7: ";
        std::string choice;
        if (!std::getline(std::cin, choice) || choice == "7") {
            break;
        }

        if (choice == "1") {
            currentGame = startNewGame(randomEngine);
            loadedSaveNumber.reset();
            if (!currentGame) {
                break;
            }
        } else if (choice == "2") {
            if (!currentGame) {
                std::cout << "No game to continue.\n";
                continue;
            }
        } else if (choice == "3") {
            if (!currentGame) {
                std::cout << "No game to save.\n";
            } else {
                saveCurrentGame(*currentGame, loadedSaveNumber);
            }
            continue;
        } else if (choice == "4" || choice == "6") {
            const auto number = readSaveNumber(listSaves());
            if (!number) {
                continue;
            }
            auto loadedGame = loadGame(*number);
            if (!loadedGame) {
                std::cout << "Could not load save " << *number
                          << ". The file is missing, unreadable, or invalid.\n";
                continue;
            }
            // Finished saves open in replay mode and leave any paused game alone.
            const bool replay = choice == "6" || hasWon(loadedGame->state);
            if (!confirmOpenSave(replay ? "Replay" : "Load", *number, *loadedGame)) {
                continue;
            }
            if (replay) {
                replayGame(*loadedGame);
                continue;
            }

            currentGame = std::move(loadedGame);
            loadedSaveNumber = number;
            std::cout << "\nLoaded save " << *number << ".\n";
        } else if (choice == "5") {
            const auto number = readSaveNumber(listSaves());
            if (!number || !confirmSaveChange("Delete", *number, loadGame(*number))) {
                continue;
            }
            if (deleteSave(*number)) {
                if (loadedSaveNumber == number) {
                    loadedSaveNumber.reset();
                }
                std::cout << "Save " << *number << " deleted.\n";
            } else {
                std::cout << "Could not delete save " << *number << ".\n";
            }
            continue;
        } else {
            std::cout << "Invalid menu choice. Enter a number from 1 to 7.\n";
            continue;
        }

        if (choice == "2") {
            std::cout << "\nCurrent board\n";
            printBoard(currentGame->state);
        }

        // Keep paused games available and clear finished games.
        playCurrentGame(*currentGame, loadedSaveNumber, hintEngine);
        randomEngine = currentGame->randomEngine;
        if (hasWon(currentGame->state)) {
            currentGame.reset();
            loadedSaveNumber.reset();
        }
    }
    return 0;
}
