// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the open flag and the mode of each element are at 0x56C and 0x560 (US 0x25C, 0x250).

s32 IsArcDrawAllowed(void)
{
    if (g_screenFade.mode != SCREEN_FADE_MODE_IDLE || ((PalPauseMenu*)&g_pauseMenuElement)->open != 0 || ((PalPauseMenu*)&g_pauseMenuElement)->mode != 0
        || ((PalWarpPageList*)&g_mapScreenList)->open != 0 || ((PalWarpPageList*)&g_mapScreenList)->mode != 0
        || g_binocucomScreenState == 4 || g_binocucomScreenState == 1) {
        return 0;
    }
    return 1;
}
