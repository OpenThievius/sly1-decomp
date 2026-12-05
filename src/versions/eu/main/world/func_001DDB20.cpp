// SPDX-License-Identifier: CC0-1.0
// PAL: the unaligned word is at 0x590 (US 0x280).
void ShowPauseMenuPageWith(void* unused, s32 page, s32 pageWord)
{
    u8* menu = (u8*)&g_pauseMenuElement;
    ((PackedPageWord*)(menu + 0x590))->v = pageWord;
    SetPauseMenuLayerPage(&g_pauseMenuElement, 0, page);
}
