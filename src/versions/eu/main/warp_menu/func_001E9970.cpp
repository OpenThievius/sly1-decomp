// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's gate: true when nothing blocks the action (the elements' fields 0x310 later than US's).

s32 AreMenusAndFadeClear(void)
{
    if (g_screenFade.mode != SCREEN_FADE_MODE_IDLE) goto fail;
    if (IsPadSelectFlagHeld(g_currentWorld) != 0) goto fail;
    if (((PalPauseMenu*)&g_pauseMenuElement)->open != 0 && ((PalPauseMenu*)&g_pauseMenuElement)->page != 0) goto fail;
    if (((PalWarpPageList*)&g_mapScreenList)->open != 0) goto fail;
    if (((PalWarpPageList*)&g_mapScreenList)->mode != 0) goto fail;
    if (g_displayMode == 2) goto fail;
    if (g_displayMode == 1) goto fail;
    if (g_displayMode != 4) goto ok;
fail:
    return 0;
ok:
    return 1;
}
