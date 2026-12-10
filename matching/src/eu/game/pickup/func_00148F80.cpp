// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's CollectExtraLife: the same as US's (src/game/pickup.cpp), but PAL's counter
// captions are larger, so the lives counter's rate, onDone and doneArg are at 0x57C, 0x584 and
// 0x588 (US 0x26C, 0x274, 0x278).
void CollectExtraLife(ExtraLifePickup* pickup)
{
    PalCounterCaption* caption = (PalCounterCaption*)&g_livesCaption;
    caption->vt->show((ScreenElement*)caption);
    GameProgress* save = g_saveData;
    if (save->lives < PICKUP_MAX_LIVES) {
        save->lives = save->lives + 1;
        caption->rate = 250.0f;
        caption->onDone = 0;
        caption->doneArg = 0;
    } else {
        save->lives = PICKUP_MAX_LIVES;
    }
}
