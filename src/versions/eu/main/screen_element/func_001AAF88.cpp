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
    self->font = GetFontById(FONT_ID_COUNTER);
    self->shown = -1;
    self->rate = 6000.0f;
    switch (self->index) {
    case SCREEN_ELEMENT_LIVES:
        self->target = &g_saveData->lives;
        break;
    case SCREEN_ELEMENT_CLUE_BOTTLES:
        self->target = &g_currentLevel->clueBottlesFound;
        self->limit = &g_currentWorld->clueBottleCount;
        break;
    case SCREEN_ELEMENT_KEYS:
        self->target = &g_currentEpisode->keysFound;
        break;
    case SCREEN_ELEMENT_COINS:
        self->target = &g_saveData->coins;
        break;
    case SCREEN_ELEMENT_PAIR_CONTROLLER_COUNT:
    case SCREEN_ELEMENT_MINIGAME_COUNT:
    case SCREEN_ELEMENT_RACE_LAP:
    case SCREEN_ELEMENT_NITRO_COUNT:
    case SCREEN_ELEMENT_RACE_PLACE:
    case SCREEN_ELEMENT_HIT_COUNT_A:
    case SCREEN_ELEMENT_HIT_COUNT_B:
    case SCREEN_ELEMENT_GAUGE_BAR:  // [inference] never a counter caption: the gauge bar has its own set-up
    case SCREEN_ELEMENT_SWAMP_SKIFF_FUEL:
    case SCREEN_ELEMENT_FIRST_TALLY:
    case SCREEN_ELEMENT_SECOND_TALLY:
    case SCREEN_ELEMENT_COMPLETION_PERCENT:
        self->target = &self->shown;
        break;
    }
}
