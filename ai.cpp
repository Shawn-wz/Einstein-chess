#include "ai.h"

#include <cstddef>

// Choose the computer's move at random.
// Draw a uniform index from the nonempty list with randomEngine and return
// the move at that index.
Move chooseRandomMove(const std::vector<Move>& moves,
                      std::mt19937& randomEngine) {
    std::uniform_int_distribution<std::size_t> moveIndex(0, moves.size() - 1);
    return moves[moveIndex(randomEngine)];
}
