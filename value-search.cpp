#include "value-search.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <optional>

namespace {

using SearchClock = std::chrono::steady_clock;
constexpr int LAST = BOARD_SIZE - 1;
constexpr int SQUARES = BOARD_SIZE * BOARD_SIZE;
constexpr int SLOTS = 2 * PIECES_PER_SIDE;
constexpr int EMPTY = -1;
constexpr int CAPTURED = 31;
constexpr double WIN = 100.0;
constexpr std::size_t CACHE_SIZE = 1 << 16;
static_assert(SQUARES <= CAPTURED && SLOTS * 5 < 64);

struct SearchBoard {
    std::array<std::int8_t, SQUARES> cells;
    std::array<std::int8_t, SLOTS> positions;
    std::array<int, 2> alive{};
    std::uint64_t key = 0;
};

// Set a piece's square in both the position list and the packed board key.
void setSquare(SearchBoard& board, int slot, int square) {
    const int shift = 5 * slot;
    board.key = (board.key & ~(std::uint64_t{CAPTURED} << shift)) |
                (static_cast<std::uint64_t>(square) << shift);
    board.positions[slot] = square;
}

// Convert the game board to a compact board with red slots before blue slots.
SearchBoard makeSearchBoard(const GameState& game) {
    SearchBoard board;
    board.cells.fill(EMPTY);
    for (int slot = 0; slot < SLOTS; ++slot) {
        setSquare(board, slot, CAPTURED);
    }
    for (const auto& [piece, position] : game.piecePositions) {
        const int color = piece > 0 ? 0 : 1;
        const int slot = color * PIECES_PER_SIDE + std::abs(piece) - 1;
        const int square = position.row * BOARD_SIZE + position.col;
        setSquare(board, slot, square);
        board.cells[square] = slot;
        ++board.alive[color];
    }
    return board;
}

// Play one compact-board move, capturing any piece on the destination square.
void playSearchMove(SearchBoard& board, int from, int to) {
    const int slot = board.cells[from];
    const int captured = board.cells[to];
    if (captured != EMPTY) {
        setSquare(board, captured, CAPTURED);
        --board.alive[captured / PIECES_PER_SIDE];
    }
    setSquare(board, slot, to);
    board.cells[to] = slot;
    board.cells[from] = EMPTY;
}

// Test whether this move reached the goal or removed the last opposing piece.
bool wonAfterMove(const SearchBoard& board, int color, int to) {
    return to == (color == 0 ? SQUARES - 1 : 0) || board.alive[1 - color] == 0;
}

// Encode the compact board in the value model's moving-player coordinate order.
PieceCoordinates encodeSearchBoard(const SearchBoard& board, int color) {
    PieceCoordinates features{};
    for (int slot = 0; slot < SLOTS; ++slot) {
        int square = board.positions[slot];
        if (square == CAPTURED) {
            continue;
        }
        int feature = 3 * slot;
        if (color == 1) {
            square = SQUARES - 1 - square;
            feature = 3 * ((slot + PIECES_PER_SIDE) % SLOTS);
        }
        features[feature] = 1.0f;
        features[feature + 1] = static_cast<float>(square / BOARD_SIZE) / LAST;
        features[feature + 2] = static_cast<float>(square % BOARD_SIZE) / LAST;
    }
    return features;
}

struct Evaluation {
    double score;
    bool solved; // Every line used here reached a terminal position.
};

// Score a compact board with the hand-written evaluation used by fixed-depth
// search: each piece is worth 6 plus its remaining diagonal distance to the
// goal corner, and the result is the moving color's total minus its opponent's.
double handScore(const SearchBoard& board, int color) {
    constexpr int PIECE_VALUE = 6;
    int score = 0;
    for (int slot = 0; slot < SLOTS; ++slot) {
        const int square = board.positions[slot];
        if (square == CAPTURED) {
            continue;
        }
        const int side = slot / PIECES_PER_SIDE;
        const int goal = side == 0 ? LAST : 0;
        const int distance = std::max(std::abs(goal - square / BOARD_SIZE),
                                      std::abs(goal - square % BOARD_SIZE));
        const int value = PIECE_VALUE + LAST - distance;
        score += side == color ? value : -value;
    }
    return score;
}

struct CacheEntry {
    std::uint64_t key = 0;
    std::uint32_t depth = VALUE_SEARCH_MAX_DEPTH + 1;
    Evaluation value{};
};

struct Search {
    const ValueNetwork* network;
    SearchClock::time_point deadline;
    std::vector<CacheEntry> cache;

    // Score a nonterminal leaf for the side to move with the configured
    // evaluation: the value network, or the hand-written board score.
    double leafScore(const SearchBoard& board, int color) const {
        if (network) {
            return WIN * predictValue(*network, encodeSearchBoard(board, color));
        }
        return handScore(board, color);
    }

    // Score a child from the mover's perspective, or report an interruption.
    std::optional<Evaluation> afterMove(const SearchBoard& board, int from, int to,
                                        int color, std::uint32_t depth) {
        SearchBoard next = board;
        playSearchMove(next, from, to);
        if (wonAfterMove(next, color, to)) {
            return Evaluation{WIN, true};
        }
        auto value = beforeRoll(next, 1 - color, depth);
        if (value) {
            value->score = -value->score;
        }
        return value;
    }

    // Score a pre-roll board for its moving player at the given remaining depth.
    // Cache only complete evaluations, and reuse them only at the same depth.
    std::optional<Evaluation> beforeRoll(const SearchBoard& board, int color,
                                         std::uint32_t depth) {
        if (SearchClock::now() >= deadline) {
            return std::nullopt;
        }
        const std::uint64_t key = board.key | (static_cast<std::uint64_t>(color) << (5 * SLOTS));
        // Fold the piece slots before indexing the bounded transposition table.
        const std::uint64_t hash = (key ^ (key >> 31)) * 0x9e3779b97f4a7c15ULL + depth;
        const std::size_t index = (hash ^ (hash >> 32)) & (CACHE_SIZE - 1);
        CacheEntry& entry = cache[index];
        if (entry.depth == depth && entry.key == key) {
            return entry.value;
        }

        if (depth == 0) {
            const double score = leafScore(board, color);
            entry = {key, depth, {score, false}};
            return entry.value;
        }
        const auto value = expandRolls(board, color, depth);
        if (value) {
            entry = {key, depth, *value};
        }
        return value;
    }

    // Reuse each surviving piece's best move for all dice that allow that piece.
    std::optional<Evaluation> expandRolls(const SearchBoard& board, int color,
                                          std::uint32_t depth) {
        const int offset = color * PIECES_PER_SIDE;
        const int step = color == 0 ? 1 : -1;
        const int edge = color == 0 ? LAST : 0;
        std::array<double, PIECES_PER_SIDE> bestByPiece;
        bestByPiece.fill(-WIN);
        bool solved = true;
        for (int piece = 0; piece < PIECES_PER_SIDE; ++piece) {
            const int from = board.positions[offset + piece];
            if (from == CAPTURED) {
                continue;
            }
            const bool horizontal = from % BOARD_SIZE != edge;
            const bool vertical = from / BOARD_SIZE != edge;
            const int destinations[] = {horizontal ? from + step : EMPTY,
                                        vertical ? from + step * BOARD_SIZE : EMPTY,
                                        horizontal && vertical ? from + step * (BOARD_SIZE + 1) : EMPTY};
            for (int to : destinations) {
                if (to == EMPTY) {
                    continue;
                }
                const auto value = afterMove(board, from, to, color, depth - 1);
                if (!value) {
                    return std::nullopt;
                }
                bestByPiece[piece] = std::max(bestByPiece[piece], value->score);
                solved = solved && value->solved;
            }
        }

        double total = 0.0;
        for (int die = 0; die < PIECES_PER_SIDE; ++die) {
            if (board.positions[offset + die] != CAPTURED) {
                total += bestByPiece[die];
                continue;
            }
            double best = -WIN;
            for (int piece : {nearestPiece(board, offset, die, -1),
                              nearestPiece(board, offset, die, 1)}) {
                if (piece != EMPTY) {
                    best = std::max(best, bestByPiece[piece]);
                }
            }
            total += best;
        }
        return Evaluation{total / PIECES_PER_SIDE, solved};
    }

    // Find the closest surviving number in one direction from a missing roll.
    static int nearestPiece(const SearchBoard& board, int offset, int die, int step) {
        for (int piece = die + step; piece >= 0 && piece < PIECES_PER_SIDE; piece += step) {
            if (board.positions[offset + piece] != CAPTURED) {
                return piece;
            }
        }
        return EMPTY;
    }
};

struct RootMove {
    SearchBoard after;
    bool wins;
};

// Deepen one ply at a time until the deadline, a solved root, or the depth cap.
// Share the iteration code between the network and the hand-written leaf
// scores; a null network selects the hand-written evaluation.
ValueSearchResult runSearch(const GameState& game, const std::vector<Move>& moves,
                            const ValueNetwork* network,
                            std::chrono::milliseconds timeLimit,
                            std::uint32_t maxDepth) {
    const auto deadline = SearchClock::now() + timeLimit;
    ValueSearchResult result{moves.front(), {}};
    const SearchBoard board = makeSearchBoard(game);
    const int color = game.currentSide == RED ? 0 : 1;

    // Precompute root children and always preserve a legal, tactical fallback.
    std::vector<RootMove> children;
    children.reserve(moves.size());
    bool foundWin = false;
    for (const Move& move : moves) {
        SearchBoard next = board;
        const int from = move.from.row * BOARD_SIZE + move.from.col;
        const int to = move.to.row * BOARD_SIZE + move.to.col;
        playSearchMove(next, from, to);
        const bool wins = wonAfterMove(next, color, to);
        if (wins && !foundWin) {
            result.move = move;
            foundWin = true;
        }
        children.push_back({next, wins});
    }

    if (SearchClock::now() >= deadline) {
        result.timedOut = true;
        return result;
    }
    Search search{network, deadline, std::vector<CacheEntry>(CACHE_SIZE)};
    std::vector<ScoredMove> scores;
    scores.reserve(moves.size());
    for (std::uint32_t depth = 1; depth <= std::min(maxDepth, VALUE_SEARCH_MAX_DEPTH); ++depth) {
        scores.clear();
        bool solved = true;
        for (std::size_t i = 0; i < moves.size(); ++i) {
            const RootMove& child = children[i];
            if (child.wins) {
                scores.push_back({moves[i], WIN, true});
                continue;
            }
            const auto value = search.beforeRoll(child.after, 1 - color, depth - 1);
            if (!value) {
                break;
            }
            solved = solved && value->solved;
            scores.push_back({moves[i], -value->score, false});
        }
        if (scores.size() != moves.size() || SearchClock::now() >= deadline) {
            result.timedOut = true;
            break;
        }
        result.depth = depth;
        result.move = chooseSearchMove(scores);
        result.scores.swap(scores);
        if (solved) {
            break;
        }
    }
    return result;
}

} // namespace

ValueSearchResult searchValueMoves(const GameState& game, const std::vector<Move>& moves,
                                   const ValueNetwork& network,
                                   std::chrono::milliseconds timeLimit,
                                   std::uint32_t maxDepth) {
    return runSearch(game, moves, &network, timeLimit, maxDepth);
}

ValueSearchResult searchHandMoves(const GameState& game, const std::vector<Move>& moves,
                                  std::chrono::milliseconds timeLimit,
                                  std::uint32_t maxDepth) {
    return runSearch(game, moves, nullptr, timeLimit, maxDepth);
}
