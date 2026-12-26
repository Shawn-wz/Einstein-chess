#include "hybrid.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <numeric>
#include <random>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>

// A side is either the original timed MoveOnly search or the four-piece
// endgame hybrid with a 10 ms proof budget on six pieces or fewer.
struct Strategy {
    bool hybrid = false;
    int timeMs = 50;
    ValueNetwork network;
};

// Convert a six-digit Botzone layout into the opening order expected by
// createGame. Botzone lists blue pieces in the red-oriented layout region,
// so the blue string is reversed before being assigned to blue opening squares.
OpeningOrder parseLayout(const std::string& text, bool blue) {
    if (text.size() != PIECES_PER_SIDE)
        throw std::invalid_argument("Layout must have six digits: " + text);
    std::string s = text;
    if (blue) std::reverse(s.begin(), s.end());
    OpeningOrder order{};
    bool used[PIECES_PER_SIDE + 1] = {};
    for (int i = 0; i < PIECES_PER_SIDE; ++i) {
        if (s[i] < '1' || s[i] > '6' || used[s[i] - '0'])
            throw std::invalid_argument("Layout must be a permutation of 1..6: " + text);
        used[s[i] - '0'] = true;
        order[i] = s[i] - '0';
    }
    return order;
}

std::string layoutText(const OpeningOrder& order, bool blue) {
    std::string s;
    for (int piece : order) s += static_cast<char>('0' + piece);
    if (blue) std::reverse(s.begin(), s.end());
    return s;
}

std::unordered_map<unsigned, std::pair<std::string, std::string>>
readSchedule(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("Could not open layout schedule: " + path);
    std::string line;
    if (!std::getline(in, line)) throw std::runtime_error("Empty layout schedule: " + path);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line != "seed,red_layout,blue_layout")
        throw std::runtime_error("Unexpected layout schedule header");
    std::unordered_map<unsigned, std::pair<std::string, std::string>> schedule;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        auto first = line.find(',');
        auto second = first == std::string::npos ? first : line.find(',', first + 1);
        if (first == std::string::npos || second == std::string::npos)
            throw std::runtime_error("Malformed layout schedule row: " + line);
        unsigned seed = std::stoul(line.substr(0, first));
        std::string red = line.substr(first + 1, second - first - 1);
        std::string blue = line.substr(second + 1);
        parseLayout(red, false);
        parseLayout(blue, true);
        if (!schedule.emplace(seed, std::make_pair(red, blue)).second)
            throw std::runtime_error("Duplicate seed in layout schedule");
    }
    return schedule;
}

Strategy readStrategy(const std::string& spec) {
    const std::string valuePrefix = "value-time";
    const std::string hybridPrefix = "hybrid-time50=";
    std::string path;
    bool hybrid;
    int timeMs = 50;
    if (spec.rfind(valuePrefix, 0) == 0) {
        auto separator = spec.find('=');
        if (separator == std::string::npos || separator <= valuePrefix.size())
            throw std::invalid_argument("Unknown strategy: " + spec);
        std::string amount = spec.substr(valuePrefix.size(), separator - valuePrefix.size());
        std::size_t consumed = 0;
        unsigned long parsed = std::stoul(amount, &consumed);
        if (consumed != amount.size() || parsed == 0 || parsed > 60000)
            throw std::invalid_argument("Invalid time limit: " + spec);
        timeMs = static_cast<int>(parsed);
        hybrid = false;
        path = spec.substr(separator + 1);
    } else if (spec.rfind(hybridPrefix, 0) == 0) {
        hybrid = true;
        path = spec.substr(hybridPrefix.size());
    } else {
        throw std::invalid_argument("Unknown strategy: " + spec);
    }
    std::ifstream file(path);
    auto network = readValueNetwork(file);
    if (!network) throw std::runtime_error("Could not read value weights: " + path);
    return {hybrid, timeMs, std::move(*network)};
}

struct Decision {
    Move move;
    int proven = 0;
    int eliminated = 0;
    int depth = 0;
};

Decision choose(const Strategy& strategy, const GameState& game, int die,
                endgame::Table& table) {
    using namespace std::chrono;
    if (strategy.hybrid) {
        auto selected = chooseHybrid(game, die, table, strategy.network, 50, 10, true);
        return {selected.move, selected.proven ? 1 : 0, selected.eliminated,
                static_cast<int>(selected.valueDepth)};
    }
    auto moves = getLegalMoves(game, die);
    auto result = searchValueMoves(game, moves, strategy.network, milliseconds(strategy.timeMs),
                                   VALUE_SEARCH_MAX_DEPTH, ValueSearchMode::MoveOnly);
    return {result.move, 0, 0, static_cast<int>(result.depth)};
}

// Play one assignment of a fixed opening and dice stream. Write one row
// per move, marking the last row with the winner's color.
void play(GameState game, unsigned seed, unsigned dice, int aSideColor,
          const Strategy& sideA, const Strategy& sideB, endgame::Table& table,
          const std::string& redText, const std::string& blueText, std::ostream& out) {
    using namespace std::chrono;
    std::mt19937 rng(dice);
    std::uniform_int_distribution<int> die(1, 6);
    for (int ply = 1; ply <= static_cast<int>(VALUE_SEARCH_MAX_DEPTH); ++ply) {
        int roll = die(rng);
        int side = game.currentSide;
        auto pieces = game.piecePositions.size();
        auto start = steady_clock::now();
        auto choice = choose(side == aSideColor ? sideA : sideB, game, roll, table);
        auto us = duration_cast<microseconds>(steady_clock::now() - start).count();
        Position a = choice.move.from, b = choice.move.to;
        auto legal = getLegalMoves(game, roll);
        if (std::none_of(legal.begin(), legal.end(), [&](Move m) {
            return a.row == m.from.row && a.col == m.from.col && b.row == m.to.row && b.col == m.to.col;
        })) throw std::logic_error("Illegal move");
        applyMove(game, choice.move);
        bool won = hasWon(game);
        out << seed << ',' << aSideColor << ',' << ply << ',' << side << ',' << roll << ','
            << pieces << ',' << a.row << a.col << b.row << b.col << ',' << choice.proven << ','
            << choice.eliminated << ',' << choice.depth << ',' << us << ',' << (won ? side : 0)
            << ',' << redText << ',' << blueText << '\n';
        if (won) return;
        game.currentSide = -side;
    }
    throw std::logic_error("Position exceeded distance bound");
}

// Run consecutive independent seeds, alternating which color plays A first.
int main(int argc, char** argv) {
    const bool useSchedule = argc == 8 && std::string(argv[6]) == "--schedule";
    if (argc != 6 && !useSchedule) {
        std::cerr << "Usage: merge-match sideA sideB firstSeed pairs moves.csv [--schedule layouts.csv]\n"
                  << "Sides: value-time<ms>=<weights> (original MoveOnly timed search, e.g. value-time990=...) or "
                     "hybrid-time50=<weights> (four-piece table, prune, 10 ms proof then MoveOnly)\n";
        return 1;
    }
    Strategy sideA, sideB;
    std::unordered_map<unsigned, std::pair<std::string, std::string>> schedule;
    try {
        sideA = readStrategy(argv[1]);
        sideB = readStrategy(argv[2]);
        if (useSchedule) schedule = readSchedule(argv[7]);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    unsigned first = std::stoul(argv[3]);
    int count = std::stoi(argv[4]);
    std::ofstream out(argv[5]);
    if (!out || count <= 0) return 1;
    endgame::Table table;
    if (sideA.hybrid || sideB.hybrid) table.buildFour();
    out << "seed,a_color,ply,side,die,pieces,move,proven,eliminated,depth,us,winner,"
           "red_layout,blue_layout\n";
    for (int i = 0; i < count; ++i) {
        unsigned seed = first + i;
        OpeningOrder red, blue;
        std::string redText, blueText;
        unsigned dice;
        if (useSchedule) {
            auto found = schedule.find(seed);
            if (found == schedule.end())
                throw std::runtime_error("Missing seed in layout schedule: " + std::to_string(seed));
            redText = found->second.first;
            blueText = found->second.second;
            red = parseLayout(redText, false);
            blue = parseLayout(blueText, true);
            std::mt19937 setup(seed);
            dice = setup();
        } else {
            std::mt19937 setup(seed);
            std::iota(red.begin(), red.end(), 1);
            blue = red;
            std::shuffle(red.begin(), red.end(), setup);
            std::shuffle(blue.begin(), blue.end(), setup);
            redText = layoutText(red, false);
            blueText = layoutText(blue, true);
            dice = setup();
        }
        auto game = createGame(RED, red, blue);
        int aColor = seed % 2 ? BLUE : RED;
        for (int color : {aColor, -aColor})
            play(game, seed, dice, color, sideA, sideB, table, redText, blueText, out);
        out.flush();
        if (!out) return 2;
    }
    return 0;
}
