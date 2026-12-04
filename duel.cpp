// Play one game against the search3 opponent one decision at a time.
//
// The tool is stateless: every call replays the whole game from the seed and the
// agent's move indices, auto-plays the opponent, and stops at the point where the
// agent must choose. Nothing about the opponent's search scores is printed, so
// the agent only sees the board, the current roll, and the legal moves it may
// pick from.

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "ai.h"
#include "game.h"

namespace {

// Use the same depth as the deployed local computer and the search3 baseline.
constexpr std::uint32_t DEFAULT_DEPTH = 3;

// Exit codes reported to the caller.
constexpr int EXIT_READY = 0;     // Agent to move, or the game is finished.
constexpr int EXIT_BAD_MOVE = 2;  // Supplied move indices do not fit the game.
constexpr int EXIT_BAD_ARGS = 3;  // Command line could not be interpreted.
constexpr int EXIT_INTERNAL = 4;  // A position without legal moves was reached.

// Store one completed ply with the state it was played from.
struct Ply {
    int side;
    int die;
    Move move;
    int action;      // Encoded action ID used by the policy network.
    int piece;       // Signed piece ID, read before the move.
    bool mine;       // True when the agent played this ply.
    GameState before;
    std::vector<int> legalActions;  // Only filled for the agent's plies.
};

struct Options {
    std::uint32_t seed = 0;
    int side = 0;
    std::uint32_t depth = DEFAULT_DEPTH;
    std::vector<int> moves;
    std::optional<OpeningOrder> opening;
    bool json = false;
    std::string recordDir;
};

// Parse an unsigned 32-bit decimal argument.
bool parseUnsigned(std::string_view text, std::uint32_t& value) {
    const char* end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    return result.ec == std::errc{} && result.ptr == end;
}

// Parse red, blue, 1, or 2 into RED or BLUE.
bool parseSide(std::string_view text, int& side) {
    if (text == "red" || text == "1") {
        side = RED;
        return true;
    }
    if (text == "blue" || text == "2") {
        side = BLUE;
        return true;
    }
    return false;
}

// Parse a comma-separated 1-based move index list. An empty string is valid.
bool parseIndexList(std::string_view text, std::vector<int>& indices) {
    indices.clear();
    std::size_t start = 0;
    while (start < text.size()) {
        const std::size_t comma = text.find(',', start);
        const std::size_t length = comma == std::string_view::npos ? std::string_view::npos
                                                                   : comma - start;
        std::uint32_t value = 0;
        if (!parseUnsigned(text.substr(start, length), value) || value == 0 ||
            value > 99) {
            return false;
        }
        indices.push_back(static_cast<int>(value));
        if (comma == std::string_view::npos) {
            return true;
        }
        start = comma + 1;
    }
    return true;
}

// Parse six distinct piece numbers, 1 to 6, as one side's opening.
bool parseOpening(std::string_view text, OpeningOrder& opening) {
    std::vector<int> values;
    if (!parseIndexList(text, values) || values.size() != PIECES_PER_SIDE) {
        return false;
    }
    std::array<bool, PIECES_PER_SIDE + 1> used{};
    for (std::size_t index = 0; index < values.size(); ++index) {
        if (used[values[index]]) {
            return false;
        }
        used[values[index]] = true;
        opening[index] = values[index];
    }
    return true;
}

// Label a signed piece ID as R1..R6 or B1..B6.
std::string pieceLabel(int piece) {
    std::string label = piece > 0 ? "R" : "B";
    label += std::to_string(std::abs(piece));
    return label;
}

// Write a square as one-based (x, y).
void printSquare(Position position) {
    std::cout << '(' << position.col + 1 << ',' << position.row + 1 << ')';
}

// Write the board with one-based row and column labels.
void printBoard(const GameState& game) {
    std::cout << "      x1  x2  x3  x4  x5\n";
    for (int row = 0; row < BOARD_SIZE; ++row) {
        std::cout << "  y" << row + 1;
        for (int col = 0; col < BOARD_SIZE; ++col) {
            const int piece = game.board[row][col];
            std::cout << std::setw(4)
                      << (piece == 0 ? std::string(".") : pieceLabel(piece));
        }
        std::cout << '\n';
    }
}

// Write a JSON array for one board.
void printJsonBoard(std::ostream& output, const GameState& game) {
    output << '[';
    for (int row = 0; row < BOARD_SIZE; ++row) {
        if (row != 0) {
            output << ',';
        }
        output << '[';
        for (int col = 0; col < BOARD_SIZE; ++col) {
            if (col != 0) {
                output << ',';
            }
            output << game.board[row][col];
        }
        output << ']';
    }
    output << ']';
}

// Write one legal move as a numbered choice in one-based coordinates.
void printChoice(const GameState& game, const Move& move, int number) {
    const int piece = game.board[move.from.row][move.from.col];
    std::cout << "   " << number << ". " << pieceLabel(piece) << ' ';
    printSquare(move.from);
    std::cout << " -> ";
    printSquare(move.to);
    std::cout << '\n';
}

// Write the signed piece ID of a move's origin square.
int pieceAt(const GameState& game, const Move& move) {
    return game.board[move.from.row][move.from.col];
}

// Format the command that continues from the current move list.
std::string nextCommand(const Options& options, int myPlies) {
    std::string command = "Einstein-duel.exe --seed " + std::to_string(options.seed) +
                          " --side " + (options.side == RED ? "red" : "blue") + " --moves ";
    if (myPlies == 0) {
        // An empty argument needs quoting when the command is pasted into a shell.
        command += "''";
    }
    for (int index = 0; index < myPlies; ++index) {
        if (index != 0) {
            command += ',';
        }
        command += std::to_string(options.moves[index]);
    }
    if (options.opening) {
        command += " --opening ";
        for (int index = 0; index < PIECES_PER_SIDE; ++index) {
            if (index != 0) {
                command += ',';
            }
            command += std::to_string((*options.opening)[index]);
        }
    }
    if (options.depth != DEFAULT_DEPTH) {
        command += " --depth " + std::to_string(options.depth);
    }
    if (options.json) {
        command += " --json";
    }
    if (!options.recordDir.empty()) {
        command += " --record-dir " + options.recordDir;
    }
    return command;
}

// Write one JSON Lines record for an agent ply.
void writeRecordLine(std::ostream& output, const Options& options, const Ply& ply, int moveNumber) {
    output << "{\"game\":\"seed" << options.seed << '-'
           << (options.side == RED ? "red" : "blue") << "\",\"seed\":" << options.seed
           << ",\"side\":" << options.side << ",\"move_no\":" << moveNumber
           << ",\"die\":" << ply.die << ",\"board\":";
    printJsonBoard(output, ply.before);
    output << ",\"legal_actions\":[";
    for (std::size_t index = 0; index < ply.legalActions.size(); ++index) {
        if (index != 0) {
            output << ',';
        }
        output << ply.legalActions[index];
    }
    output << "],\"chosen_action\":" << ply.action << ",\"chosen_from\":{\"x\":"
           << ply.move.from.col + 1 << ",\"y\":" << ply.move.from.row + 1
           << "},\"chosen_to\":{\"x\":" << ply.move.to.col + 1
           << ",\"y\":" << ply.move.to.row + 1 << "}}\n";
}

// Escape a string for a JSON string literal.
std::string jsonEscape(std::string_view text) {
    std::string escaped;
    for (const char character : text) {
        if (character == '"' || character == '\\') {
            escaped += '\\';
        }
        escaped += character;
    }
    return escaped;
}

// Read the command line.
// Return the parsed options, or std::nullopt after writing a usage message.
std::optional<Options> parseArguments(int argc, char* argv[]) {
    Options options;
    bool hasSeed = false;
    bool hasSide = false;
    for (int arg = 1; arg < argc; ++arg) {
        const std::string_view name = argv[arg];
        const auto value = [&]() -> std::optional<std::string_view> {
            if (arg + 1 >= argc) {
                std::cerr << "Missing value for " << name << ".\n";
                return std::nullopt;
            }
            return std::string_view(argv[++arg]);
        };

        if (name == "--seed") {
            const auto text = value();
            if (!text || !parseUnsigned(*text, options.seed)) {
                return std::nullopt;
            }
            hasSeed = true;
        } else if (name == "--side") {
            const auto text = value();
            if (!text || !parseSide(*text, options.side)) {
                return std::nullopt;
            }
            hasSide = true;
        } else if (name == "--moves") {
            const auto text = value();
            if (!text || !parseIndexList(*text, options.moves)) {
                return std::nullopt;
            }
        } else if (name == "--depth") {
            const auto text = value();
            if (!text || !parseUnsigned(*text, options.depth) || options.depth == 0) {
                return std::nullopt;
            }
        } else if (name == "--opening") {
            OpeningOrder opening{};
            const auto text = value();
            if (!text || !parseOpening(*text, opening)) {
                return std::nullopt;
            }
            options.opening = opening;
        } else if (name == "--json") {
            options.json = true;
        } else if (name == "--record-dir") {
            const auto text = value();
            if (!text) {
                return std::nullopt;
            }
            options.recordDir = std::string(*text);
        } else if (name == "--help" || name == "-h") {
            return std::nullopt;
        } else {
            std::cerr << "Unknown option: " << name << '\n';
            return std::nullopt;
        }
    }

    if (!hasSeed || !hasSide) {
        return std::nullopt;
    }
    return options;
}

// Report how the supplied move list disagrees with the game.
int reportBadMove(const std::string& reason, const GameState& game, int die,
                  const std::vector<Move>& legal) {
    std::cerr << "Illegal move list: " << reason << '\n';
    if (legal.empty()) {
        return EXIT_BAD_MOVE;
    }
    std::cerr << "Position: " << (game.currentSide == RED ? "RED" : "BLUE")
              << " to move on die " << die << ", " << legal.size() << " legal moves:\n";
    int number = 1;
    for (const Move& move : legal) {
        std::cerr << "   " << number++ << ". " << pieceLabel(pieceAt(game, move)) << ' '
                  << '(' << move.from.col + 1 << ',' << move.from.row + 1 << ") -> ("
                  << move.to.col + 1 << ',' << move.to.row + 1 << ")\n";
    }
    return EXIT_BAD_MOVE;
}

}  // namespace

// Replay the game up to the agent's next decision, then print it and stop.
int main(int argc, char* argv[]) {
    const auto parsed = parseArguments(argc, argv);
    if (!parsed) {
        std::cerr << "Usage: Einstein-duel.exe --seed <0-4294967295> --side red|blue "
                     "--moves <i1,i2,...>\n"
                     "       [--opening <p1,...,p6>] [--depth <n>] [--json] "
                     "[--record-dir <dir>]\n"
                     "Moves are 1-based indices into the legal moves printed for each "
                     "agent turn.\n";
        return EXIT_BAD_ARGS;
    }
    const Options& options = *parsed;

    // Derive both openings and the dice stream from the seed.
    std::mt19937 setupEngine(options.seed);
    OpeningOrder redOpening;
    std::iota(redOpening.begin(), redOpening.end(), 1);
    OpeningOrder blueOpening = redOpening;
    std::shuffle(redOpening.begin(), redOpening.end(), setupEngine);
    std::shuffle(blueOpening.begin(), blueOpening.end(), setupEngine);
    if (options.opening) {
        (options.side == RED ? redOpening : blueOpening) = *options.opening;
    }
    const std::uint32_t diceSeed = setupEngine();

    GameState game = createGame(options.side, redOpening, blueOpening);
    std::mt19937 diceEngine(diceSeed);
    std::uniform_int_distribution<int> roll(1, PIECES_PER_SIDE);

    std::vector<Ply> plies;
    std::size_t nextMine = 0;
    bool finished = false;
    int winner = 0;
    int dieForMe = 0;
    std::vector<Move> legalForMe;

    while (!finished) {
        const int die = roll(diceEngine);
        const std::vector<Move> legal = getLegalMoves(game, die);
        if (legal.empty()) {
            std::cerr << "Internal error: no legal move for die " << die << ".\n";
            return EXIT_INTERNAL;
        }

        if (game.currentSide == options.side) {
            if (nextMine == options.moves.size()) {
                dieForMe = die;
                legalForMe = legal;
                break;
            }
            const int index = options.moves[nextMine];
            if (index < 1 || static_cast<std::size_t>(index) > legal.size()) {
                return reportBadMove("move " + std::to_string(nextMine + 1) + " is " +
                                         std::to_string(index) + ", outside 1-" +
                                         std::to_string(legal.size()),
                                     game, die, legal);
            }
            Ply ply{game.currentSide, die, legal[index - 1],
                    getMoveActionId(game, legal[index - 1]),
                    pieceAt(game, legal[index - 1]), true, game, {}};
            ply.legalActions.reserve(legal.size());
            for (const Move& move : legal) {
                ply.legalActions.push_back(getMoveActionId(game, move));
            }
            applyMove(game, ply.move);
            plies.push_back(std::move(ply));
            ++nextMine;
        } else {
            const Move move = chooseSearchMove(scoreSearchMoves(game, legal, options.depth));
            Ply ply{game.currentSide, die, move, getMoveActionId(game, move),
                    pieceAt(game, move), false, {}, {}};
            applyMove(game, move);
            plies.push_back(std::move(ply));
        }

        if (hasWon(game)) {
            finished = true;
            winner = game.currentSide;
        } else {
            game.currentSide = -game.currentSide;
        }
    }

    if (finished && nextMine != options.moves.size()) {
        return reportBadMove(
            "the game ended after " + std::to_string(plies.size()) +
                " plies, but " + std::to_string(options.moves.size()) + " agent moves were supplied",
            game, 0, {});
    }

    // Rebuild each agent ply's pre-move board for the training record.
    if (!options.recordDir.empty()) {
        std::error_code error;
        std::filesystem::create_directories(options.recordDir, error);
        const std::string name = "seed" + std::to_string(options.seed) + "-" +
                                 (options.side == RED ? "red" : "blue") + ".jsonl";
        std::ofstream record(std::filesystem::path(options.recordDir) / name);
        int moveNumber = 0;
        for (const Ply& ply : plies) {
            if (ply.mine) {
                writeRecordLine(record, options, ply, ++moveNumber);
            }
        }
        if (!record) {
            std::cerr << "Could not write record file in " << options.recordDir << ".\n";
        }
    }

    // Emit the position where the agent must decide.
    if (options.json) {
        std::cout << "{\"seed\":" << options.seed << ",\"side\":" << options.side
                  << ",\"depth\":" << options.depth << ",\"opens\":{\"red\":[";
        for (int index = 0; index < PIECES_PER_SIDE; ++index) {
            std::cout << (index == 0 ? "" : ",") << redOpening[index];
        }
        std::cout << "],\"blue\":[";
        for (int index = 0; index < PIECES_PER_SIDE; ++index) {
            std::cout << (index == 0 ? "" : ",") << blueOpening[index];
        }
        std::cout << "]},\"history\":[";
        for (std::size_t index = 0; index < plies.size(); ++index) {
            const Ply& ply = plies[index];
            std::cout << (index == 0 ? "" : ",") << "{\"ply\":" << index + 1
                      << ",\"side\":" << ply.side << ",\"die\":" << ply.die
                      << ",\"action\":" << ply.action << ",\"by\":\""
                      << (ply.mine ? "agent" : "search3") << "\",\"from\":{\"x\":"
                      << ply.move.from.col + 1 << ",\"y\":" << ply.move.from.row + 1
                      << "},\"to\":{\"x\":" << ply.move.to.col + 1 << ",\"y\":"
                      << ply.move.to.row + 1 << "}}";
        }
        std::cout << "],\"finished\":" << (finished ? "true" : "false")
                  << ",\"winner\":" << winner << ",\"board\":";
        printJsonBoard(std::cout, game);
        if (!finished) {
            std::cout << ",\"die\":" << dieForMe << ",\"legal\":[";
            for (std::size_t index = 0; index < legalForMe.size(); ++index) {
                const Move& move = legalForMe[index];
                std::cout << (index == 0 ? "" : ",") << "{\"n\":" << index + 1
                          << ",\"piece\":\"" << pieceLabel(pieceAt(game, move))
                          << "\",\"action\":" << getMoveActionId(game, move)
                          << ",\"from\":{\"x\":" << move.from.col + 1 << ",\"y\":"
                          << move.from.row + 1 << "},\"to\":{\"x\":"
                          << move.to.col + 1 << ",\"y\":" << move.to.row + 1 << "}}";
            }
            std::cout << ']';
        }
        std::cout << ",\"next\":\""
                  << jsonEscape(nextCommand(options, static_cast<int>(nextMine)))
                  << "\"}\n";
        return EXIT_READY;
    }

    std::cout << "duel seed " << options.seed << " | you play "
              << (options.side == RED ? "RED" : "BLUE") << " | opponent search"
              << options.depth << "\n"
              << "openings  red " << redOpening[0];
    for (int index = 1; index < PIECES_PER_SIDE; ++index) {
        std::cout << ' ' << redOpening[index];
    }
    std::cout << "   blue " << blueOpening[0];
    for (int index = 1; index < PIECES_PER_SIDE; ++index) {
        std::cout << ' ' << blueOpening[index];
    }
    std::cout << "\n\nhistory\n";
    for (std::size_t index = 0; index < plies.size(); ++index) {
        const Ply& ply = plies[index];
        std::cout << "  " << std::setw(2) << index + 1 << ". "
                  << (ply.side == RED ? "RED " : "BLUE") << " die " << ply.die << "  ";
        std::cout << pieceLabel(ply.piece) << ' ';
        printSquare(ply.move.from);
        std::cout << " -> ";
        printSquare(ply.move.to);
        std::cout << (ply.mine ? "   you" : "   search" + std::to_string(options.depth))
                  << '\n';
    }

    if (finished) {
        std::cout << "\nresult: " << (winner == RED ? "RED" : "BLUE") << " wins in "
                  << plies.size() << " plies. you "
                  << (winner == options.side ? "won" : "lost") << ".\n\nboard\n";
        printBoard(game);
        return EXIT_READY;
    }

    std::cout << "\nply " << plies.size() + 1 << "  " << (options.side == RED ? "RED" : "BLUE")
              << "  die " << dieForMe << "  -- your move\n\nboard\n";
    printBoard(game);
    std::cout << "\nlegal moves (die " << dieForMe << ", " << legalForMe.size() << ")\n";
    for (std::size_t index = 0; index < legalForMe.size(); ++index) {
        printChoice(game, legalForMe[index], static_cast<int>(index) + 1);
    }
    std::cout << "\nnext: " << nextCommand(options, static_cast<int>(nextMine)) << '\n';
    return EXIT_READY;
}
