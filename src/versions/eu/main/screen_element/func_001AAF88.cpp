// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: fields from index on sit 784 (0x310) bytes further on than in US.
void SetupScreenElementText(PalScreenElement* self);

// Sets up a counter caption (font 2, rate 6000) and points its value at the counter its index
// names: lives (3), the clue bottles found in the level out of its total (4), the treasure keys
// found in the episode (5), coins (6), or its own shown value for the other indices.
void InitCounterCaption(PalCounterCaption* self)
{
    SetupScreenElementText(self);
    self->font = GetFontById(2);
    self->shown = -1;
    self->rate = 6000.0f;
    switch (self->index) {
    case 3:
        self->target = &g_saveData->lives;
        break;
    case 4:
        self->target = &g_currentLevel->clueBottlesFound;
        self->limit = &g_currentWorld->clueBottleCount;
        break;
    case 5:
        self->target = &g_currentEpisode->keysFound;
        break;
    case 6:
        self->target = &g_saveData->coins;
        break;
    case 7: case 8: case 9: case 10: case 11: case 12: case 13: case 14: case 15:
    case 28: case 29:
    case 36:
        self->target = &self->shown;
        break;
    }
}
