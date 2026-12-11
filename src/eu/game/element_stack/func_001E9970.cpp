// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's gate: true when nothing blocks the action (the elements' fields 0x310 later than US's).

s32 AreMenusAndFadeClear(void)
{
    if (g_screenFade.mode != SCREEN_FADE_MODE_IDLE || IsPadSelectFlagHeld(g_currentWorld) != 0
        || (((PauseMenu*)&g_pauseMenuElement)->open != 0 && ((PauseMenu*)&g_pauseMenuElement)->page != 0)
        || ((WarpPageList*)&g_mapScreenList)->open != 0 || ((WarpPageList*)&g_mapScreenList)->mode != 0
        || g_binocucomScreenState == 2 || g_binocucomScreenState == 1 || g_binocucomScreenState == 4) {
        return 0;
    }
    return 1;
}
