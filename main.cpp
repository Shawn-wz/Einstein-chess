#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <random>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include "ai.h"
#include "game.h"

void printBoard(const GameState& game) {
    // Display one-based x coordinates across the top and y down the left.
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

void printPosition(Position position) {
    std::cout << '(' << position.col + 1 << ", " << position.row + 1 << ')';
}

void printMove(const Move& move) {
    printPosition(move.from);
    std::cout << " -> ";
    printPosition(move.to);
}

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

int readMoveNumber(int moveCount) {
    std::string line;
    std::cout << "Choose a move (1-" << moveCount << "): ";
    while (std::getline(std::cin, line)) {
        std::istringstream input(line);
        int number;
        char extra;
        if (input >> number && !(input >> extra) && number >= 1 &&
            number <= moveCount) {
            return number;
        }
        std::cout << "Invalid move number. Enter 1-" << moveCount << ": ";
    }
    return 0;
}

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

bool parseSeed(const std::string& text, std::uint32_t& seedValue) {
    const char* end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, seedValue);
    return result.ec == std::errc{} && result.ptr == end;
}

int main(int argc, char* argv[]) {
    std::uint32_t seedValue;
    if (argc == 1) {
        std::random_device seed;
        seedValue = seed();
    } else if (argc != 3 || std::string(argv[1]) != "--seed" ||
               !parseSeed(argv[2], seedValue)) {
        std::cerr << "Usage: Einstein-chess.exe [--seed <0-4294967295>]\n";
        return 1;
    }

    // Ask the player to choose a side.
    std::string choice;
    std::cout << "Choose your side (1 = Red, 2 = Blue): ";
    while (std::getline(std::cin, choice)) {
        if (choice == "1" || choice == "2") {
            break;
        }
        std::cout << "Please enter 1 for Red or 2 for Blue: ";
    }
    if (!std::cin) {
        return 0;
    }

    int playerSide = choice == "1" ? RED : BLUE;
    OpeningOrder playerOpening;
    if (!readOpeningOrder(playerSide, playerOpening)) {
        return 0;
    }

    // Share one engine for the opening, dice rolls, and computer moves.
    std::mt19937 randomEngine(seedValue);
    OpeningOrder computerOpening;
    std::iota(computerOpening.begin(), computerOpening.end(), 1);
    std::shuffle(computerOpening.begin(), computerOpening.end(), randomEngine);

    const OpeningOrder& redOpening =
        playerSide == RED ? playerOpening : computerOpening;
    const OpeningOrder& blueOpening =
        playerSide == BLUE ? playerOpening : computerOpening;
    GameState game = createGame(playerSide, redOpening, blueOpening);
    std::cout << "\nOpening board\n";
    printBoard(game);

    std::cout << "\nYou play " << (game.playerSide == RED ? "Red" : "Blue")
              << ".\n";
    std::cout << "Red moves first ("
              << (game.currentSide == game.playerSide ? "you" : "computer")
              << ").\n";

    std::uniform_int_distribution<int> rollDie(1, PIECES_PER_SIDE);
    while (true) {
        int die = rollDie(randomEngine);
        bool playerTurn = game.currentSide == game.playerSide;
        std::cout << '\n'
                  << (game.currentSide == RED ? "Red" : "Blue")
                  << (playerTurn ? " (you)" : " (computer)") << " rolls " << die
                  << '\n';
        const std::vector<Move> moves = getLegalMoves(game, die);

        Move move;
        if (playerTurn) {
            printMoveChoices(game, moves);
            int moveNumber = readMoveNumber(moves.size());
            if (moveNumber == 0) {
                break;
            }
            move = moves[moveNumber - 1];
        } else {
            move = chooseRandomMove(moves, randomEngine);
        }

        if (playMove(game, move)) {
            break;
        }
        game.currentSide = -game.currentSide;
    }
    return 0;
}
