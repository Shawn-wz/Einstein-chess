#pragma once

#include <cstdint>
#include <iosfwd>
#include <vector>

#include "ai.h"

// Write one JSON Lines record for a turn with a known roll.
// Write the original board, legal action IDs with their scores in input order,
// and immediate-win action IDs to output. scores must contain every legal move,
// with at least one candidate.
void writeTrainingSample(std::ostream& output, std::uint32_t gameId,
                         const GameState& game, int die,
                         const std::vector<ScoredMove>& scores);

// Write one pre-roll board with its moving side and eventual winner to output.
void writeValueSample(std::ostream& output, std::uint32_t gameId,
                      const GameState& game, int winner);
