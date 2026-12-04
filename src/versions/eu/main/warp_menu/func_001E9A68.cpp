// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the open flag and the mode of each element are at 0x56C and 0x560 (US 0x25C, 0x250).

extern s32 g_displayMode;

s32 IsArcDrawAllowed(void)
{
    s32 m;
    if (g_screenFade.mode != SCREEN_FADE_MODE_IDLE) goto fail;
    if (((PalPauseMenu*)&g_pauseMenuElement)->open != 0) goto fail;
    if (((PalPauseMenu*)&g_pauseMenuElement)->mode != 0) goto fail;
    if (((PalWarpPageList*)&g_mapScreenList)->open != 0) goto fail;
    if (((PalWarpPageList*)&g_mapScreenList)->mode != 0) goto fail;
    m = g_displayMode;
    if (m == 4) goto fail;
    if (m != 1) goto ok;
fail:
    return 0;
ok:
    return 1;
}
