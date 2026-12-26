#include "endgame.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdlib>
#include <stdexcept>

namespace endgame {

using Clock = std::chrono::steady_clock;
using Key = std::uint64_t;

// Zero denotes a captured piece. Live squares use 1..25.
struct Board {
    std::array<int, 12> square{};
    std::array<int, 26> occupant{};
    int mask[2]{};
    int count = 0;

    // Put a zero-based piece on a square and remove any previous occupant.
    void put(int piece, int to) {
        if (square[piece]) occupant[square[piece]] = 0;
        else ++count;
        if (occupant[to]) {
            int old = occupant[to] - 1;
            mask[old / 6] &= ~(1 << (old % 6));
            square[old] = 0;
            --count;
        }
        mask[piece / 6] |= 1 << (piece % 6);
        square[piece] = to;
        occupant[to] = piece + 1;
    }

    // Construct a nonterminal compact board from the rules engine.
    explicit Board(const GameState& game) {
        for (auto [id, pos] : game.piecePositions)
            put((id < 0 ? 6 : 0) + std::abs(id) - 1, 5 * pos.row + pos.col + 1);
    }
    Board() = default;

    // Normalize colors and minimize the two number orders independently.
    // A singleton's number never affects the pre-roll distribution.
    Key key(int side) const {
        Key normal = 0, mirror = 0;
        for (int team : {side, 1 - side}) {
            Key a = 0, b = 0, c = 0, d = 0;
            bool single = (mask[team] & (mask[team] - 1)) == 0;
            for (int i = 0; i < 6; ++i) {
                int sq = square[6 * team + i];
                if (!sq) continue;
                int p = side ? 26 - sq : sq;
                int t = 5 * ((p - 1) % 5) + (p - 1) / 5 + 1;
                int j = single ? 0 : i;
                a |= Key(p) << (5 * j);
                b |= Key(p) << (5 * (5 - j));
                c |= Key(t) << (5 * j);
                d |= Key(t) << (5 * (5 - j));
            }
            normal = (normal << 30) | std::min(a, b);
            mirror = (mirror << 30) | std::min(c, d);
        }
        return std::min(normal, mirror);
    }
};

namespace {

struct Choices {
    int first, second, weight;
};
struct Rolls {
    Choices groups[6]{};
    int size = 0;
};

// Merge rolls with the same available pieces, keeping their multiplicity.
std::array<Rolls, 64> makeRolls() {
    std::array<Rolls, 64> result{};
    for (int mask = 1; mask < 64; ++mask) {
        Rolls& r = result[mask];
        for (int die = 0; die < 6; ++die) {
            int a = die, b = die;
            while (a >= 0 && !(mask & (1 << a))) --a;
            while (b < 6 && !(mask & (1 << b))) ++b;
            if (a < 0) a = b;
            if (b == 6) b = a;
            if (r.size && r.groups[r.size - 1].first == a && r.groups[r.size - 1].second == b)
                ++r.groups[r.size - 1].weight;
            else r.groups[r.size++] = {a, b, 1};
        }
    }
    return result;
}
const auto rolls = makeRolls();

// Determine the best endpoint separately for each roll. Round outward so
// cached bounds stay valid even if a long line exceeds the fixed scale.
Bounds average(int mask, const std::array<Bounds, 6>& best) {
    Units low = 0, high = 0;
    const auto& r = rolls[mask];
    for (int i = 0; i < r.size; ++i) {
        auto [a, b, weight] = r.groups[i];
        low += weight * std::max(best[a].low, best[b].low);
        high += weight * std::max(best[a].high, best[b].high);
    }
    return {low / 6, (high + 5) / 6};
}

// List valid destinations, with the diagonal first. Zero ends the list.
std::array<int, 3> destinations(int from, int side) {
    std::array<int, 3> out{};
    int dir = side ? -1 : 1;
    int edge = side ? 0 : 4;
    bool row = (from - 1) / 5 != edge;
    bool col = (from - 1) % 5 != edge;
    int i = 0;
    if (row && col) out[i++] = from + 6 * dir;
    if (row) out[i++] = from + 5 * dir;
    if (col) out[i++] = from + dir;
    return out;
}

// Check goal arrival or capture of the opposing side's only piece.
bool wins(const Board& board, int side, int to) {
    if (to == (side ? 1 : 25)) return true;
    int captured = board.occupant[to] - 1;
    return captured >= 0 && captured / 6 != side &&
           board.mask[1 - side] == (1 << (captured % 6));
}

// Convert an opponent interval to the previous mover's perspective.
Bounds complement(Bounds v) {
    return {SCALE - v.high, SCALE - v.low};
}

// Retain both proofs even when a partial iteration improves just one end.
Bounds intersect(Bounds a, Bounds b) {
    Bounds v{std::max(a.low, b.low), std::min(a.high, b.high)};
    assert(v.low <= v.high);
    return v;
}

} // namespace

// Evaluate each piece just once before accounting for shared dice.
Units Table::solve(const Board& board, int side) {
    Key key = board.key(side);
    if (auto it = values.find(key); it != values.end()) return it->second;
    std::array<Bounds, 6> best{};
    for (int i = 0; i < 6; ++i) {
        int piece = side * 6 + i;
        if (!board.square[piece]) continue;
        Units top = 0;
        for (int to : destinations(board.square[piece], side)) {
            if (!to) break;
            if (wins(board, side, to)) {
                top = SCALE;
                break;
            }
            Board child = board;
            child.put(piece, to);
            top = std::max(top, SCALE - solve(child, 1 - side));
        }
        best[i] = {top, top};
    }
    auto v = average(board.mask[side], best);
    assert(v.low == v.high);
    values.emplace(key, v.low);
    return v.low;
}

// Validate material before entering the small-table recursion.
Units Table::value(const GameState& game) {
    Board b(game);
    if (b.count > 3 || !b.mask[0] || !b.mask[1] || (b.occupant[25] > 0 && b.occupant[25] <= 6) ||
        b.occupant[1] > 6) throw std::invalid_argument("Expected a nonterminal two/three-piece board");
    return solve(b, game.currentSide == BLUE);
}

// Enumerate oriented positions. Only one ID is needed for the singleton.
std::size_t Table::build() {
    values.reserve(110000);
    for (int red = 1; red < 25; ++red) {
        for (int blue = 2; blue <= 25; ++blue) {
            if (red == blue) continue;
            Board pair;
            pair.put(0, red);
            pair.put(6, blue);
            solve(pair, 0);
            for (int team : {0, 1}) {
                for (int a = 0; a < 6; ++a) {
                    for (int b = a + 1; b < 6; ++b) {
                        for (int sq = 1; sq <= 25; ++sq) {
                            if (sq == red || sq == blue || sq == (team ? 1 : 25)) continue;
                            Board triple;
                            triple.put(team ? 0 : a, red);
                            triple.put(team ? a + 6 : 6, blue);
                            triple.put(team * 6 + b, sq);
                            solve(triple, 0);
                        }
                    }
                }
            }
        }
    }
    return values.size();
}

namespace {

struct Entry {
    Key key = 0;
    Bounds bounds;
    int depth = 0;
};

struct Solver {
    Table& table;
    Clock::time_point deadline;
    std::vector<Entry> cache;
    std::uint64_t left = 0;
    bool stopped = false;

    // A depth-zero node still proves every immediately winning roll.
    Bounds before(const Board& board, int side, int depth) {
        if (board.count <= 3) {
            Units exact = table.solve(board, side);
            return {exact, exact};
        }
        Key key = board.key(side);
        Key hash = (key ^ (key >> 31)) * 0x9e3779b97f4a7c15ULL;
        Entry& slot = cache[(hash >> 32) % cache.size()];
        Bounds prior;
        if (slot.key == key) {
            prior = slot.bounds;
            if (slot.depth >= depth || prior.low == prior.high) return prior;
        }
        if (stopped || !left || (left % 128 == 0 && Clock::now() >= deadline)) {
            stopped = true;
            return prior;
        }
        --left;
        std::array<Bounds, 6> best{};
        for (int i = 0; i < 6 && !stopped; ++i) {
            int piece = side * 6 + i;
            if (!board.square[piece]) continue;
            auto moves = destinations(board.square[piece], side);
            for (int to : moves) {
                if (!to) break;
                if (wins(board, side, to)) {
                    best[i] = {SCALE, SCALE};
                    break;
                }
            }
            if (best[i].low == SCALE || depth == 0) continue;
            best[i] = {0, 0};
            for (int to : moves) {
                if (!to) break;
                Board child = board;
                child.put(piece, to);
                Bounds v = complement(before(child, 1 - side, depth - 1));
                best[i].low = std::max(best[i].low, v.low);
                best[i].high = std::max(best[i].high, v.high);
                if (best[i].low == SCALE) break;
                if (stopped) {
                    best[i].high = SCALE;
                    break;
                }
            }
        }
        Bounds result = intersect(prior, average(board.mask[side], best));
        if (!stopped) slot = {key, result, depth};
        return result;
    }
};

// Return a certified optimal move including ties, or -1 if no proof exists.
int winner(const std::vector<Bounds>& candidates) {
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        bool best = true;
        for (std::size_t j = 0; j < candidates.size(); ++j)
            if (i != j && candidates[i].low < candidates[j].high) best = false;
        if (best) return static_cast<int>(i);
    }
    return -1;
}

} // namespace

// Keep intersecting root bounds across iterations and interrupted branches.
Result search(const GameState& game, int die, Table& table, int maxDepth,
              std::uint64_t nodesPerDepth, int milliseconds, bool allScores) {
    const auto deadline = milliseconds > 0 ? Clock::now() + std::chrono::milliseconds(milliseconds)
                                           : Clock::time_point::max();
    auto moves = getLegalMoves(game, die);
    if (moves.empty() || maxDepth < 0 || !nodesPerDepth || milliseconds < 0)
        throw std::invalid_argument("Invalid search input");
    Board board(game);
    int side = game.currentSide == BLUE;
    Result result;
    result.moves.resize(moves.size());
    Solver solver{table, deadline, std::vector<Entry>(1 << 16)};
    Units guaranteed = 0;
    for (int h = 0; h <= maxDepth; ++h) {
        solver.left = nodesPerDepth;
        for (std::size_t i = 0; i < moves.size(); ++i) {
            Bounds& v = result.moves[i];
            if (v.low == v.high || (!allScores && v.high < guaranteed)) continue;
            if (Clock::now() >= deadline) {
                solver.stopped = true;
                break;
            }
            auto [from, to] = moves[i];
            int dest = 5 * to.row + to.col + 1;
            if (wins(board, side, dest)) v = {SCALE, SCALE};
            else {
                Board child = board;
                child.put(board.occupant[5 * from.row + from.col + 1] - 1, dest);
                v = intersect(v, complement(solver.before(child, 1 - side, h)));
            }
            guaranteed = std::max(guaranteed, v.low);
            if (solver.stopped || (!allScores && winner(result.moves) >= 0)) break;
        }
        result.nodes += nodesPerDepth - solver.left;
        result.proven = winner(result.moves);
        if (solver.stopped) break;
        result.depth = h;
        if ((!allScores && result.proven >= 0) ||
            std::all_of(result.moves.begin(), result.moves.end(),
                        [](Bounds b) { return b.low == b.high; })) break;
    }
    return result;
}

} // namespace endgame
