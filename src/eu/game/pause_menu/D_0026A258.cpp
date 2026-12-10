// SPDX-License-Identifier: CC0-1.0
// PAL: the options page's items run 10 words, to PAL's next label (0x26B510), where US's run 138.
s32 g_optionsMenuItems[10] = { 0 };
// PAL only: the items of the language page (page 0x21 of g_pauseMenuPages, 8 words to the next
// label): PAL's BuildPauseMenuPage (0x1943D8) writes a choice per language on offer, then Back.
s32 D_eu_0026B510[8] = { 0 };
// PAL only, where US has its label buffers: a 16-bit summary per save slot, 0x200 bytes apart,
// that PAL's GetMenuChoiceLabel (0x194190) fills (FormatGameSummary) and returns.
u16 g_wideSaveSlotLabels[3][0x100] = { 0 };
