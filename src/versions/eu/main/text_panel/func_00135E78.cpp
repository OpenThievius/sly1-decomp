// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the bank's fields are 0x28C later (bankState at 0x5B4, count at 0x5E0, entries at 0x5E8).
void ReleasePanelEntries(PalCaptionBox* self, s32 state, s32 flag)
{
    if (state == self->bankState) return;
    s32 i = 0;
    s32* blockA = self->blockA;
    if (self->count > 0) {
        GlyphBankSlot* e = self->bank.entries;
        do {
            if (flag != 0) {
                RemoveEffect((Effect*)e->handle);
                FillMemory(self->blockB, 0, 16);
            } else {
                SetEffectPhase((Effect*)e->handle, 2);
            }
            i++;
            e++;
        } while (i < self->count);
    }
    self->count = 0;
    self->countA = 0;
    FillMemory(blockA, 0, 16);
    self->bankState = state;
}
