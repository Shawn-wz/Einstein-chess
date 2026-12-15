#include "value-search.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <numeric>
#include <optional>

namespace {

using SearchClock = std::chrono::steady_clock;
constexpr int LAST = BOARD_SIZE - 1;
constexpr int SQUARES = BOARD_SIZE * BOARD_SIZE;
constexpr int SLOTS = 2 * PIECES_PER_SIDE;
constexpr int EMPTY = -1;
constexpr int CAPTURED = 31;
constexpr double WIN = 100.0;
constexpr double CUTOFF_MARGIN = 1e-9;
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
    bool lowerBound = false;
};

using PieceScores = std::array<double, PIECES_PER_SIDE>;
using DiceChoices = std::array<std::array<int, 2>, PIECES_PER_SIDE>;

struct RollOrdering {
    // Store destination + 1 so zero denotes a missing hint.
    std::array<int, PIECES_PER_SIDE> bestDestinations{};
    double cutoff = WIN;
};

// Return the chance value (or a lower bound) for the supplied per-piece scores.
double rollAverage(const DiceChoices& choices, const PieceScores& bestByPiece) {
    double total = 0.0;
    for (const auto& pieces : choices) {
        double best = -WIN;
        for (int piece : pieces) {
            if (piece != EMPTY) {
                best = std::max(best, bestByPiece[piece]);
            }
        }
        total += best;
    }
    return total / PIECES_PER_SIDE;
}

// Return the first winning destination, or EMPTY when none wins immediately.
int winningDestination(const SearchBoard& board, int color,
                       const std::array<int, 3>& destinations) {
    const int goal = color == 0 ? SQUARES - 1 : 0;
    for (int to : destinations) {
        if (to == EMPTY) {
            continue;
        }
        const int captured = board.cells[to];
        if (to == goal || (board.alive[1 - color] == 1 && captured != EMPTY &&
                           captured / PIECES_PER_SIDE != color)) {
            return to;
        }
    }
    return EMPTY;
}

// Test whether color can win immediately on its next turn for some die roll.
// Each surviving piece is selectable by rolling its own number, so one
// surviving piece with a winning destination suffices.
bool hasImmediateWin(const SearchBoard& board, int color) {
    const int offset = color * PIECES_PER_SIDE;
    const int step = color == 0 ? 1 : -1;
    const int edge = color == 0 ? LAST : 0;
    for (int piece = 0; piece < PIECES_PER_SIDE; ++piece) {
        const int from = board.positions[offset + piece];
        if (from == CAPTURED) {
            continue;
        }
        const bool horizontal = from % BOARD_SIZE != edge;
        const bool vertical = from / BOARD_SIZE != edge;
        const int diagonal = horizontal && vertical ? from + step * (BOARD_SIZE + 1) : EMPTY;
        const std::array<int, 3> destinations{horizontal ? from + step : EMPTY,
                                              vertical ? from + step * BOARD_SIZE : EMPTY,
                                              diagonal};
        if (winningDestination(board, color, destinations) != EMPTY) {
            return true;
        }
    }
    return false;
}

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
    bool moveOnly;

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
        if (!moveOnly && wonAfterMove(next, color, to)) {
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
                                         std::uint32_t depth, RollOrdering* ordering = nullptr) {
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
        const auto value = expandRolls(board, color, depth, ordering);
        if (value && !value->lowerBound) {
            entry = {key, depth, *value};
        }
        return value;
    }

    // Reuse each surviving piece's best move for all dice that allow that piece.
    // At a root child, return early when the partial average exceeds the cutoff.
    std::optional<Evaluation> expandRolls(const SearchBoard& board, int color,
                                          std::uint32_t depth, RollOrdering* ordering) {
        const int offset = color * PIECES_PER_SIDE;
        const int step = color == 0 ? 1 : -1;
        const int edge = color == 0 ? LAST : 0;
        const auto choices = diceChoices(board, offset);
        PieceScores bestByPiece;
        bestByPiece.fill(-WIN);
        std::array<int, PIECES_PER_SIDE> pieceOrder;
        std::iota(pieceOrder.begin(), pieceOrder.end(), 0);
        if (ordering) {
            std::array<int, PIECES_PER_SIDE> coverage{};
            for (const auto& pieces : choices) {
                for (int piece : pieces) {
                    if (piece != EMPTY) {
                        ++coverage[piece];
                    }
                }
            }
            std::sort(pieceOrder.begin(), pieceOrder.end(), [&](int a, int b) {
                return coverage[a] == coverage[b] ? a < b : coverage[a] > coverage[b];
            });
        }

        bool solved = true;
        for (int piece : pieceOrder) {
            const int from = board.positions[offset + piece];
            if (from == CAPTURED) {
                continue;
            }
            const bool horizontal = from % BOARD_SIZE != edge;
            const bool vertical = from / BOARD_SIZE != edge;
            const int diagonal = horizontal && vertical ? from + step * (BOARD_SIZE + 1) : EMPTY;
            std::array<int, 3> destinations{horizontal ? from + step : EMPTY,
                                             vertical ? from + step * BOARD_SIZE : EMPTY,
                                             diagonal};
            const int win = moveOnly ? winningDestination(board, color, destinations) : EMPTY;
            if (win != EMPTY) {
                bestByPiece[piece] = WIN;
                if (ordering) {
                    ordering->bestDestinations[piece] = win + 1;
                    const double lower = rollAverage(choices, bestByPiece);
                    if (lower > ordering->cutoff) {
                        return Evaluation{lower, false, true};
                    }
                }
                continue;
            }
            if (ordering) {
                const int hint = ordering->bestDestinations[piece];
                auto priority = [&](int to) {
                    if (to == EMPTY) {
                        return -1;
                    }
                    const int captured = board.cells[to];
                    const bool capturesOpponent = captured != EMPTY &&
                                                  captured / PIECES_PER_SIDE != color;
                    return 4 * (to + 1 == hint) + 2 * capturesOpponent + (to == diagonal);
                };
                std::sort(destinations.begin(), destinations.end(), [&](int a, int b) {
                    return priority(a) > priority(b);
                });
            }
            int bestTo = EMPTY;
            for (int to : destinations) {
                if (to == EMPTY) {
                    continue;
                }
                const auto value = afterMove(board, from, to, color, depth - 1);
                if (!value) {
                    return std::nullopt;
                }
                if (value->score > bestByPiece[piece]) {
                    bestByPiece[piece] = value->score;
                    bestTo = to;
                    if (ordering && ordering->cutoff < WIN) {
                        const double lower = rollAverage(choices, bestByPiece);
                        if (lower > ordering->cutoff) {
                            return Evaluation{lower, false, true};
                        }
                    }
                }
                if (bestTo == EMPTY) {
                    bestTo = to;
                }
                solved = solved && value->solved;
            }
            if (ordering) {
                ordering->bestDestinations[piece] = bestTo + 1;
            }
        }
        return Evaluation{rollAverage(choices, bestByPiece), solved};
    }

    // Map each die to the exact-number piece or its nearest surviving neighbors.
    static DiceChoices diceChoices(const SearchBoard& board, int offset) {
        DiceChoices choices;
        for (int die = 0; die < PIECES_PER_SIDE; ++die) {
            if (board.positions[offset + die] != CAPTURED) {
                choices[die] = {die, EMPTY};
            } else {
                choices[die] = {nearestPiece(board, offset, die, -1),
                                nearestPiece(board, offset, die, 1)};
            }
        }
        return choices;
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
    RollOrdering ordering{};
};

// Deepen one ply at a time until the deadline, a solved root, or the depth cap.
// Share the iteration code between the network and the hand-written leaf
// scores; a null network selects the hand-written evaluation.
ValueSearchResult runSearch(const GameState& game, const std::vector<Move>& moves,
                            const ValueNetwork* network,
                            std::chrono::milliseconds timeLimit,
                            std::uint32_t maxDepth, ValueSearchMode mode,
                            bool preventImmediateWin) {
    const auto deadline = SearchClock::now() + timeLimit;
    const bool moveOnly = mode == ValueSearchMode::MoveOnly;
    ValueSearchResult result{moves.front(), {}};
    result.rootMoves = static_cast<std::uint32_t>(moves.size());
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
            if (moveOnly) {
                result.timedOut = SearchClock::now() >= deadline;
                result.depth = !result.timedOut && maxDepth > 0 ? 1 : 0;
                return result;
            }
            foundWin = true;
        }
        children.push_back({next, wins});
    }

    // Classify each root child by whether the opponent can win immediately.
    std::vector<bool> childUnsafe(moves.size(), false);
    std::uint32_t unsafeCount = 0;
    for (std::size_t i = 0; i < moves.size(); ++i) {
        if (!children[i].wins && hasImmediateWin(children[i].after, 1 - color)) {
            childUnsafe[i] = true;
            ++unsafeCount;
        }
    }
    result.unsafeRootMoves = unsafeCount;
    const std::uint32_t safeCount =
        static_cast<std::uint32_t>(moves.size()) - unsafeCount;
    const bool applyDefense =
        preventImmediateWin && !foundWin && unsafeCount > 0 && safeCount > 0;
    std::vector<std::size_t> order;
    order.reserve(moves.size());
    for (std::size_t i = 0; i < moves.size(); ++i) {
        if (!applyDefense || !childUnsafe[i]) {
            order.push_back(i);
        }
    }
    if (applyDefense) {
        result.move = moves[order.front()];
        result.defenseApplied = true;
        result.defenseBlocked = unsafeCount;
    }
    auto chosenIsUnsafe = [&]() -> bool {
        for (std::size_t i = 0; i < moves.size(); ++i) {
            const Move& move = moves[i];
            if (move.from.row == result.move.from.row &&
                move.from.col == result.move.from.col &&
                move.to.row == result.move.to.row &&
                move.to.col == result.move.to.col) {
                return childUnsafe[i];
            }
        }
        return false;
    };

    if (SearchClock::now() >= deadline) {
        result.timedOut = true;
        result.choseUnsafeMove = chosenIsUnsafe();
        return result;
    }
    Search search{network, deadline, std::vector<CacheEntry>(CACHE_SIZE), moveOnly};
    std::vector<ScoredMove> scores;
    scores.reserve(moves.size());
    std::vector<std::optional<double>> exact(moves.size());
    for (std::uint32_t depth = 1; depth <= std::min(maxDepth, VALUE_SEARCH_MAX_DEPTH); ++depth) {
        if (moveOnly && depth > 1) {
            const int bestAction = getMoveActionId(game, result.move);
            std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
                const bool aBest = getMoveActionId(game, moves[a]) == bestAction;
                const bool bBest = getMoveActionId(game, moves[b]) == bestAction;
                if (aBest != bBest) {
                    return aBest;
                }
                return exact[a] == exact[b] ? a < b : exact[a] > exact[b];
            });
        }
        scores.clear();
        std::fill(exact.begin(), exact.end(), std::nullopt);
        bool solved = true;
        bool completed = true;
        for (std::size_t i : order) {
            RootMove& child = children[i];
            if (child.wins) {
                exact[i] = WIN;
                continue;
            }
            if (moveOnly) {
                // An exact earlier candidate bounds the incumbent when replaying
                // the original order, preserving its tolerance-based tie rule.
                double earlierBest = -WIN;
                for (std::size_t j = 0; j < i; ++j) {
                    earlierBest = std::max(earlierBest, exact[j].value_or(-WIN));
                }
                child.ordering.cutoff = -earlierBest + CUTOFF_MARGIN;
            }
            const auto value = search.beforeRoll(child.after, 1 - color, depth - 1,
                                                moveOnly ? &child.ordering : nullptr);
            if (!value) {
                completed = false;
                break;
            }
            solved = solved && value->solved;
            if (!value->lowerBound) {
                exact[i] = -value->score;
            }
        }
        if (!completed || SearchClock::now() >= deadline) {
            result.timedOut = true;
            break;
        }
        for (std::size_t i = 0; i < moves.size(); ++i) {
            if (exact[i]) {
                scores.push_back({moves[i], *exact[i], children[i].wins});
            }
        }
        result.depth = depth;
        result.move = chooseSearchMove(scores);
        if (!moveOnly) {
            result.scores.swap(scores);
        }
        if (solved) {
            break;
        }
    }
    result.choseUnsafeMove = chosenIsUnsafe();
    return result;
}

} // namespace

double scoreValueBeforeRoll(const GameState& game, const ValueNetwork& network,
                            std::uint32_t depth) {
    // With no root cutoff, immediate-win shortcuts preserve the exact expectation.
    Search search{&network, SearchClock::time_point::max(),
                  std::vector<CacheEntry>(CACHE_SIZE), true};
    const SearchBoard board = makeSearchBoard(game);
    const int color = game.currentSide == RED ? 0 : 1;
    return search.beforeRoll(board, color, depth).value().score;
}

ValueSearchResult searchValueMoves(const GameState& game, const std::vector<Move>& moves,
                                   const ValueNetwork& network,
                                   std::chrono::milliseconds timeLimit,
                                   std::uint32_t maxDepth, ValueSearchMode mode,
                                   bool preventImmediateWin) {
    return runSearch(game, moves, &network, timeLimit, maxDepth, mode, preventImmediateWin);
}

ValueSearchResult searchHandMoves(const GameState& game, const std::vector<Move>& moves,
                                  std::chrono::milliseconds timeLimit,
                                  std::uint32_t maxDepth, ValueSearchMode mode) {
    return runSearch(game, moves, nullptr, timeLimit, maxDepth, mode, false);
}
