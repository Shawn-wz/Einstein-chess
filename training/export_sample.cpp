#include <charconv>
#include <cstdint>
#include <iostream>
#include <string_view>
#include <system_error>

#include "sample.h"
#include "save.h"

namespace {

// Parse a decimal command-line argument into value.
// Return false if the entire text is not a uint32_t.
bool parseUnsigned(std::string_view text, std::uint32_t& value) {
    const char* end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    return result.ec == std::errc{} && result.ptr == end;
}

} // namespace

// Read one standalone or saved position from stdin and write its sample to stdout.
// Return 1 on invalid input or output failure, and 0 after writing the sample.
int main(int argc, char* argv[]) {
    std::uint32_t depth;
    std::uint32_t gameId;
    if (argc != 3 || !parseUnsigned(argv[1], depth) || depth == 0 ||
        !parseUnsigned(argv[2], gameId)) {
        std::cerr << "Usage: Einstein-sample.exe <depth> <game-id>\n"
                  << "Read one standalone position or replay save from stdin.\n";
        return 1;
    }

    const auto position = readPosition(std::cin);
    if (!position || position->die == 0) {
        std::cerr << "Expected a valid nonterminal position with a roll from 1 to 6.\n";
        return 1;
    }

    const auto moves = getLegalMoves(position->state, position->die);
    if (moves.empty()) {
        std::cerr << "Expected at least one legal move.\n";
        return 1;
    }
    const auto scores = scoreSearchMoves(position->state, moves, depth);
    writeTrainingSample(std::cout, gameId, position->state, position->die, scores);
    return std::cout.flush() ? 0 : 1;
}
