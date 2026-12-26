#pragma once

#include "gui_board.h"

// Result of a click on the how-to-play page.
enum class HelpResult { Stay, Back, ToggledSound };

// Draw the rules diagrams, shortcut list, and sound toggle.
void drawHelp();
// Interpret a click on the how-to-play page. Return Back when the Back button
// is hit and ToggledSound when the sound toggle is hit.
HelpResult clickHelp(Vector2 mouse);
