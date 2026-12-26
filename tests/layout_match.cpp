#include "game.h"
#include "value-search.h"
#include "value.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

// One timed MoveOnly strategy used by both sides; layouts and dice come from the trial schedule.
struct Strategy {
    int timeMs = 50;
    ValueNetwork network;
};

struct Trial {
    unsigned id = 0;
    int ownSide = RED;
    std::string oppText;
    std::vector<int> dice;
};

// Convert a six-digit Botzone layout into the opening order expected by createGame.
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

std::string trim(std::string text) {
    if (!text.empty() && text.back() == '\r') text.pop_back();
    return text;
}

std::unordered_map<unsigned, Trial> readTrials(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("Could not open trials: " + path);
    std::string line;
    if (!std::getline(in, line)) throw std::runtime_error("Empty trials file: " + path);
    if (trim(line) != "trial,our_side,opp_layout,dice")
        throw std::runtime_error("Unexpected trials header");
    std::unordered_map<unsigned, Trial> trials;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty()) continue;
        auto a = line.find(',');
        auto b = a == std::string::npos ? a : line.find(',', a + 1);
        auto c = b == std::string::npos ? b : line.find(',', b + 1);
        if (a == std::string::npos || b == std::string::npos || c == std::string::npos)
            throw std::runtime_error("Malformed trial row: " + line);
        Trial trial;
        trial.id = std::stoul(line.substr(0, a));
        int side = std::stoi(line.substr(a + 1, b - a - 1));
        if (side != 1 && side != -1)
            throw std::invalid_argument("our_side must be 1 or -1");
        trial.ownSide = side;
        trial.oppText = line.substr(b + 1, c - b - 1);
        parseLayout(trial.oppText, trial.ownSide == RED);
        parseLayout(trial.oppText, trial.ownSide == BLUE);
        std::string dice = line.substr(c + 1);
        if (dice.empty()) throw std::runtime_error("Empty dice stream");
        for (char ch : dice) {
            if (ch < '1' || ch > '6')
                throw std::runtime_error("Invalid die in trial: " + line);
            trial.dice.push_back(ch - '0');
        }
        if (!trials.emplace(trial.id, std::move(trial)).second)
            throw std::runtime_error("Duplicate trial id in schedule");
    }
    return trials;
}

Strategy readStrategy(const std::string& spec) {
    const std::string prefix = "value-time";
    if (spec.rfind(prefix, 0) != 0)
        throw std::invalid_argument("Unknown strategy: " + spec);
    auto separator = spec.find('=');
    if (separator == std::string::npos || separator <= prefix.size())
        throw std::invalid_argument("Unknown strategy: " + spec);
    std::string amount = spec.substr(prefix.size(), separator - prefix.size());
    std::size_t consumed = 0;
    unsigned long parsed = std::stoul(amount, &consumed);
    if (consumed != amount.size() || parsed == 0 || parsed > 60000)
        throw std::invalid_argument("Invalid time limit: " + spec);
    std::ifstream file(spec.substr(separator + 1));
    auto network = readValueNetwork(file);
    if (!network) throw std::runtime_error("Could not read value weights");
    return {static_cast<int>(parsed), std::move(*network)};
}

// Play one game with the given own layout and append one row per move.
void play(const Trial& trial, const std::string& ownText, const char* role,
          const Strategy& strategy, std::ostream& out) {
    using namespace std::chrono;
    const bool ownIsRed = trial.ownSide == RED;
    OpeningOrder red = parseLayout(ownIsRed ? ownText : trial.oppText, false);
    OpeningOrder blue = parseLayout(ownIsRed ? trial.oppText : ownText, true);
    GameState game = createGame(RED, red, blue);
    for (std::size_t i = 0; i < trial.dice.size(); ++i) {
        const int die = trial.dice[i];
        const int side = game.currentSide;
        const auto pieces = game.piecePositions.size();
        const auto moves = getLegalMoves(game, die);
        if (moves.empty()) throw std::logic_error("No legal move in trial");
        auto start = steady_clock::now();
        auto result = searchValueMoves(game, moves, strategy.network,
                                       milliseconds(strategy.timeMs),
                                       VALUE_SEARCH_MAX_DEPTH, ValueSearchMode::MoveOnly);
        const long long us = duration_cast<microseconds>(steady_clock::now() - start).count();
        const Move move = result.move;
        const bool legal = std::any_of(moves.begin(), moves.end(), [&](Move m) {
            return m.from.row == move.from.row && m.from.col == move.from.col &&
                   m.to.row == move.to.row && m.to.col == move.to.col;
        });
        if (!legal) throw std::logic_error("Search returned an illegal move");
        applyMove(game, move);
        const bool won = hasWon(game);
        out << trial.id << ',' << trial.ownSide << ',' << role << ',' << i + 1 << ','
            << side << ',' << die << ',' << pieces << ','
            << move.from.row << ',' << move.from.col << ','
            << move.to.row << ',' << move.to.col << ','
            << result.depth << ',' << us << ',' << (won ? side : 0) << ','
            << trial.oppText << '\n';
        if (won) return;
        game.currentSide = -side;
    }
    throw std::logic_error("Trial dice stream ended before a win");
}

int main(int argc, char** argv) {
    if (argc != 8) {
        std::cerr << "Usage: layout-match value-time<ms>=<weights> baseLayout candidateLayout "
                     "trials.csv firstTrial count out.csv\n"
                  << "Trials CSV columns: trial,our_side,opp_layout,dice (our_side 1=red, -1=blue)\n";
        return 1;
    }
    try {
        Strategy strategy = readStrategy(argv[1]);
        const std::string baseText = argv[2];
        const std::string candidateText = argv[3];
        parseLayout(baseText, false);
        parseLayout(baseText, true);
        parseLayout(candidateText, false);
        parseLayout(candidateText, true);
        const auto trials = readTrials(argv[4]);
        const unsigned first = std::stoul(argv[5]);
        const int count = std::stoi(argv[6]);
        if (count <= 0) throw std::invalid_argument("Count must be positive");
        std::ofstream out(argv[7]);
        if (!out) throw std::runtime_error("Could not open output CSV");
        out << "trial,our_side,layout,ply,side,die,pieces,from_row,from_col,to_row,to_col,"
               "depth,us,winner,opp_layout\n";
        for (int i = 0; i < count; ++i) {
            const unsigned id = first + static_cast<unsigned>(i);
            auto found = trials.find(id);
            if (found == trials.end())
                throw std::runtime_error("Missing trial in schedule: " + std::to_string(id));
            const Trial& trial = found->second;
            // Alternate evaluation order in blocks of two trial ids so each color is balanced.
            if ((id / 2) % 2 == 0) {
                play(trial, baseText, "base", strategy, out);
                play(trial, candidateText, "cand", strategy, out);
            } else {
                play(trial, candidateText, "cand", strategy, out);
                play(trial, baseText, "base", strategy, out);
            }
            out.flush();
            if (!out) return 2;
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
