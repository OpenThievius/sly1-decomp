// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's ShowPauseMenuPageWith: the pause menu's page word is at 0x590 (US 0x280).
void ShowPauseMenuPageWith(void* unused, s32 page, s32 pageWord)
{
    // the page word is written unaligned
    PalPauseMenu* menu = (PalPauseMenu*)&g_pauseMenuElement;
    ((PackedWord*)&menu->walker)->v = pageWord;
    SetPauseMenuLayerPage(&g_pauseMenuElement, 0, page);
}
