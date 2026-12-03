#include <algorithm>
#include <charconv>
#include <cstdint>
#include <iostream>
#include <iterator>
#include <numeric>
#include <optional>
#include <random>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "ai.h"
#include "console.h"
#include "game.h"
#include "save.h"

// Restore the latest player turn and remove it and any later computer moves.
// Print the restored board or report that no move can be undone.
void undoMove(LocalGame& game) {
    auto& history = game.history;
    const auto turn = std::find_if(history.rbegin(), history.rend(), [](const TurnRecord& record) {
        return record.randomEngine.has_value();
    });
    if (turn == history.rend()) {
        std::cout << "No player move to undo.\n";
        return;
    }

    game.state = std::move(turn->before);
    game.die = turn->die;
    game.randomEngine = *turn->randomEngine;
    history.erase(std::prev(turn.base()), history.end());
    std::cout << "\nMove undone. Restored board\n";
    printBoard(game.state);
}

// Execute a move and check for a win.
// Update game for the legal move and print the move, board, and any winner
// to stdout. Return whether the mover won. The caller handles switching sides.
bool playMove(GameState& game, const Move& move) {
    applyMove(game, move);
    bool won = hasWon(game);
    std::cout << "\nBoard after ";
    printMove(move);
    std::cout << '\n';
    printBoard(game);
    if (won) {
        std::cout << (game.currentSide == RED ? "Red" : "Blue") << " wins!\n";
    }
    return won;
}

// Run the turns of a local game.
// Read commands from stdin, record each move, and display play on stdout.
// Advance hintEngine when choosing a new suggestion.
// Return true at a win, or false when play is paused.
bool playGame(LocalGame& localGame, std::mt19937& hintEngine) {
    GameState& game = localGame.state;
    std::mt19937& randomEngine = localGame.randomEngine;
    std::uniform_int_distribution<int> rollDie(1, PIECES_PER_SIDE);
    while (true) {
        const bool playerTurn = game.currentSide == game.playerSide;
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
            localGame.die = rollDie(randomEngine);
        }

        std::cout << '\n'
                  << (game.currentSide == RED ? "Red" : "Blue")
                  << (playerTurn ? " (you)" : " (computer)")
                  << (needsRoll ? " rolls " : " already rolled ")
                  << localGame.die << '\n';
        const std::vector<Move> moves = getLegalMoves(game, localGame.die);

        Move move;
        std::optional<std::mt19937> checkpoint;
        if (playerTurn) {
            printMoveChoices(game, moves);
            const int moveCount = static_cast<int>(moves.size());
            TurnInput input = readMoveCommand(moveCount);
            if (input.action == TurnAction::Hint) {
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
            // Resume this player turn with the same roll and subsequent random draws.
            checkpoint = randomEngine;
            move = moves[input.moveNumber - 1];
        } else {
            move = chooseRandomMove(moves, randomEngine);
        }

        localGame.history.push_back({game, move, localGame.die, std::move(checkpoint)});
        // Finish the turn and switch sides only if the game continues.
        const bool won = playMove(game, move);
        localGame.die = 0;
        if (won) {
            return true;
        }
        game.currentSide = -game.currentSide;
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

// Set up a new local game.
// Prompt on stdout and read the player's side and opening from stdin. Shuffle
// the computer's opening with randomEngine and print the board to stdout.
// Return the new game, or std::nullopt if a read fails during setup.
std::optional<LocalGame> startNewGame(std::mt19937& randomEngine) {
    const auto chosenSide = readPlayerSide();
    if (!chosenSide) {
        return std::nullopt;
    }

    const int playerSide = *chosenSide;
    OpeningOrder playerOpening;
    if (!readOpeningOrder(playerSide, playerOpening)) {
        return std::nullopt;
    }

    // Fill the computer's opening with 1 through 6 before shuffling it.
    OpeningOrder computerOpening;
    std::iota(computerOpening.begin(), computerOpening.end(), 1);
    std::shuffle(computerOpening.begin(), computerOpening.end(), randomEngine);

    // Put the arrangements in red and blue order for createGame.
    const OpeningOrder& redOpening =
        playerSide == RED ? playerOpening : computerOpening;
    const OpeningOrder& blueOpening =
        playerSide == BLUE ? playerOpening : computerOpening;
    LocalGame localGame{createGame(playerSide, redOpening, blueOpening), 0, {}, randomEngine};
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
