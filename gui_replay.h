#pragma once
#include <atomic>
#include <future>
#include <memory>
#include <mutex>

#include "gui_board.h"
#include "gui_analysis.h"

struct VariationPosition {
    GameState state;
    int die;
};

// Results published one turn at a time by the replay analysis worker.
struct ReplayProgress {
    std::mutex mutex;
    std::vector<TurnAnalysis> results;
    std::atomic<bool> cancel{false};
    bool done = false;
};

struct Replay {
    int step = 0;
    int firstRow = 0;
    bool playing = false;
    bool dragging = false;
    bool showBest = false;
    int speed = 1;
    double nextAt = 0;
    int total = 0;
    std::vector<TurnAnalysis> analysis; // Completed prefix of the game history.
    std::vector<VariationPosition> variation;
    std::optional<Position> selected;
    std::optional<Move> hint;
    std::optional<MoveAnalysis> variationAnalysis;
    std::shared_ptr<ReplayProgress> progress;
    std::optional<std::future<void>> task;
};

void openReplay(Replay& replay, const LocalGame& game, AnalysisEngine& engine);
// Process keyboard, mouse and autoplay. Return true to leave the replay.
bool updateReplay(Replay& replay, const LocalGame& game, Vector2 mouse, bool click,
                  AnalysisEngine& engine);
void drawReplay(const Replay& replay, const LocalGame& game);
