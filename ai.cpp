#include "ai.h"

#include <cstddef>

// Draw an index uniformly from the nonempty list of legal moves.
Move chooseRandomMove(const std::vector<Move>& moves,
                      std::mt19937& randomEngine) {
    std::uniform_int_distribution<std::size_t> moveIndex(0, moves.size() - 1);
    return moves[moveIndex(randomEngine)];
}
