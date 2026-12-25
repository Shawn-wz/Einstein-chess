#pragma once
#include "gui_board.h"
#include "gui_analysis.h"

struct VariationPosition {
    GameState state;
    int die;
};

struct Replay {
    int step = 0;
    int firstRow = 0;
    bool playing = false;
    bool dragging = false;
    bool showBest = false;
    int speed = 1;
    double nextAt = 0;
    std::vector<TurnAnalysis> analysis;
    std::vector<VariationPosition> variation;
    std::optional<Position> selected;
    std::optional<Move> hint;
};

void openReplay(Replay& replay, const LocalGame& game);
// Process keyboard, mouse and autoplay. Return true to leave the replay.
bool updateReplay(Replay& replay, const LocalGame& game, Vector2 mouse, bool click);
void drawReplay(const Replay& replay, const LocalGame& game);
