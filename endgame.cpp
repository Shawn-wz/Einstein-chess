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

// Use each team's own orientation, so its goal (square 25) is always absent.
using Layout = std::array<int, 6>;

// Encode a fixed-size team by its live mask and base-24 coordinates.
int layoutCode(const Layout& squares) {
    int mask = 0, code = 0, stride = 1;
    for (int i = 0; i < 6; ++i) {
        if (!squares[i]) continue;
        mask |= 1 << i;
        code = code * 24 + squares[i] - 1;
        stride *= 24;
    }
    return stride == 24 ? code : mask * stride + code;
}

// Reflect one team's squares across the main diagonal.
Layout transpose(Layout squares) {
    for (int& p : squares)
        if (p) p = 5 * ((p - 1) % 5) + (p - 1) / 5 + 1;
    return squares;
}

// Read a layout in reversed piece-number order.
Layout reverseIds(Layout team) {
    std::reverse(team.begin(), team.end());
    return team;
}

// Give both number orders the same rank. Put representatives of transpose
// pairs first so only these rows are needed in a Cartesian product of teams.
struct Layouts {
    std::vector<Layout> rows;
    std::vector<int> rank, reflected;
    int representatives = 0;

    // Enumerate all non-overlapping placements of a team of the given size.
    explicit Layouts(int count) {
        int capacity = 64;
        for (int i = 0; i < count; ++i) capacity *= 24;
        rank.resize(capacity);
        Layout team{};
        enumerate(team, 0, count, 0);
        auto split = std::partition(rows.begin(), rows.end(), [](const Layout& row) {
            Layout mirror = transpose(row);
            return layoutCode(row) <= std::min(layoutCode(mirror), layoutCode(reverseIds(mirror)));
        });
        representatives = static_cast<int>(split - rows.begin());
        for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
            rank[layoutCode(rows[i])] = i;
            rank[layoutCode(reverseIds(rows[i]))] = i;
        }
        for (const auto& row : rows) reflected.push_back(rank[layoutCode(transpose(row))]);
    }

    // Generate one row per number-reversal orbit, ignoring singleton IDs.
    void enumerate(Layout& team, int start, int left, unsigned used) {
        if (left == 0) {
            if (layoutCode(team) <= layoutCode(reverseIds(team))) rows.push_back(team);
            return;
        }
        for (int i = start; i <= 6 - left; ++i) {
            for (int p = 1; p <= 24; ++p) {
                if (used & (1u << p)) continue;
                team[i] = p;
                enumerate(team, i + 1, left - 1, used | (1u << p));
                team[i] = 0;
            }
            if (!used && left == 1) break;
        }
    }
};

// Construct the indexing data only for experiments that request four pieces.
struct FourLayouts {
    Layouts single{1}, pair{2}, triple{3};
    std::size_t pairs = pair.representatives * pair.rows.size();
    std::size_t mixed = single.representatives * triple.rows.size();
};

// Share immutable ranks across all full tables in this process.
const FourLayouts& layouts() {
    static const FourLayouts data;
    return data;
}

// Rank the moving team first in 2v2, the singleton first in both mixed
// splits. Reflect both teams together, including when the first is symmetric.
std::size_t fourIndex(const Board& board, int side) {
    const auto& data = layouts();
    Layout team[2]{};
    int count = 0;
    for (int i = 0; i < 6; ++i) {
        team[0][i] = board.square[i];
        int blue = board.square[i + 6];
        team[1][i] = blue ? 26 - blue : 0;
        count += team[side][i] != 0;
    }
    int first = count == 3 ? 1 - side : side;
    const auto& rows = count == 2 ? data.pair : data.single;
    const auto& cols = count == 2 ? data.pair : data.triple;
    int a = rows.rank[layoutCode(team[first])];
    int b = cols.rank[layoutCode(team[1 - first])];
    std::size_t offset = count == 2 ? 0 : data.pairs + (count == 3 ? data.mixed : 0);
    return offset + std::min(a * cols.rows.size() + b,
                             rows.reflected[a] * cols.rows.size() + cols.reflected[b]);
}

} // namespace

// Visit every disjoint pair of layouts, including both turns for 1v3.
std::size_t Table::buildFour() {
    if (!four.empty()) return filled;
    build();
    const auto& data = layouts();
    four.assign(data.pairs + 2 * data.mixed, SCALE + 1);
    for (bool mixed : {false, true}) {
        const auto& red = mixed ? data.single : data.pair;
        const auto& blue = mixed ? data.triple : data.pair;
        for (int r = 0; r < red.representatives; ++r) {
            Board base;
            for (int i = 0; i < 6; ++i)
                if (red.rows[r][i]) base.put(i, red.rows[r][i]);
            for (const Layout& other : blue.rows) {
                Board board = base;
                for (int i = 0; i < 6; ++i)
                    if (other[i]) board.put(i + 6, 26 - other[i]);
                if (board.count != 4) continue;
                solve(board, 0);
                if (mixed) solve(board, 1);
            }
        }
    }
    return filled;
}

// Look up small positions by full key and four-piece positions by dense index.
Units Table::solve(const Board& board, int side) {
    if (board.count == 4) {
        auto& cell = four[fourIndex(board, side)];
        if (cell > SCALE) {
            cell = evaluate(board, side);
            ++filled;
        }
        return cell;
    }
    Key key = board.key(side);
    if (auto it = values.find(key); it != values.end()) return it->second;
    return values.emplace(key, evaluate(board, side)).first->second;
}

// Evaluate each piece just once before accounting for shared dice.
Units Table::evaluate(const Board& board, int side) {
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
    return v.low;
}

// Validate material before entering the small-table recursion.
Units Table::value(const GameState& game) {
    Board b(game);
    if (b.count > limit() || !b.mask[0] || !b.mask[1] || (b.occupant[25] > 0 && b.occupant[25] <= 6) ||
        b.occupant[1] > 6) throw std::invalid_argument("Expected a nonterminal position within table limit");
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
    bool prune;
    std::uint64_t cuts = 0;
    std::uint64_t left = 0;
    bool stopped = false;

    // A depth-zero node still proves every immediately winning roll. A
    // lower bound of cutoff suffices to rule out improving the parent.
    Bounds before(const Board& board, int side, int depth, Units cutoff = SCALE) {
        if (board.count <= table.limit()) {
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
            if (prior.low >= cutoff) {
                ++cuts;
                return prior;
            }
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
            if (best[i].low < SCALE && depth > 0) {
                best[i] = {0, 0};
                for (int to : moves) {
                    if (!to) break;
                    Board child = board;
                    child.put(piece, to);
                    Units threshold = prune ? SCALE - best[i].low : SCALE;
                    Bounds v = complement(before(child, 1 - side, depth - 1, threshold));
                    best[i].low = std::max(best[i].low, v.low);
                    best[i].high = std::max(best[i].high, v.high);
                    if (best[i].low == SCALE) break;
                    if (stopped) {
                        best[i].high = SCALE;
                        break;
                    }
                }
            }
            // Unvisited pieces retain [0,1]. Never mark a partial result as
            // a completed cache entry at this depth.
            if (cutoff < SCALE && (board.mask[side] >> (i + 1)) && best[i].low > 0) {
                Bounds partial = average(board.mask[side], best);
                if (partial.low >= cutoff) {
                    ++cuts;
                    return intersect(prior, partial);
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
              std::uint64_t nodesPerDepth, int milliseconds, bool allScores, bool prune) {
    const auto deadline = milliseconds > 0 ? Clock::now() + std::chrono::milliseconds(milliseconds)
                                           : Clock::time_point::max();
    auto moves = getLegalMoves(game, die);
    if (moves.empty() || maxDepth < 0 || !nodesPerDepth || milliseconds < 0)
        throw std::invalid_argument("Invalid search input");
    Board board(game);
    int side = game.currentSide == BLUE;
    Result result;
    result.moves.resize(moves.size());
    Solver solver{table, deadline, std::vector<Entry>(1 << 16), prune};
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
    result.cuts = solver.cuts;
    return result;
}

} // namespace endgame
