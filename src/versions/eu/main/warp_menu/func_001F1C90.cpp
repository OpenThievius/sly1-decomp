// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the list's open flag, page and scales are at 0x56C, 0x570, 0x58C and 0x590 (US 0x25C, 0x260, 0x27C, 0x280).

void HideScreenElements(void* self);
void BeginWarpPageClose(void* self);
void SetScreenElementSlideInTime(void* self, f32 v);
void SetScreenElementSlideOutTime(void* self, f32 v);
void PauseStagedBankVoice(void);
void ResumeStagedBankVoice(void);
s32 SetPadSelectFlags(s32 bits);
void ClearPadSelectFlags(u32 mask);
void ResetPadStepRepeat(PadRecord* p);
void SetElementStackState(void* obj, s32 mode);

// Slot 3 (setTopOfStack) of the map screen list: opens or closes the map, as US's.
void SetWarpMenuOpen(PalWarpPageList* self, s32 open)
{
    if ((open != 0) != (self->open == 0)) return;
    if (open != 0) {
        HideScreenElements(self);
        s32 r = GetCurrentWarpEntry();
        if (r == 10) {
            r = (IsWarpEntryAvailable(self->current, 1, 0, 0) != 0);
        }
        SetWarpCursor(self->current, r, 2);
        self->scaleTarget = 1.0f;
        self->scale = 1.0f;
        Animation* an = self->current->openAnimation;
        if (an != 0) {
            SetScreenElementSlideInTime(self, an->length);
        }
        GameProgress* g = g_saveData;
        if (((g->episodeIndex << 8) | g->levelIndex) == 0x308) {
            PauseStagedBankVoice();
        }
        self->vt->show((ScreenElement*)self);
        SetPadSelectFlags(1);
        ResetPadStepRepeat(&g_padRecord);
        SetElementStackState(&g_elementStack, 7);
    } else {
        self->vt->hide((ScreenElement*)self);
        if (self->current->warpChosen == 0) {
            BeginWarpPageClose(self->current);
            Animation* an = self->current->closeAnimation;
            if (an != 0) {
                SetScreenElementSlideOutTime(self, an->length);
            }
            ClearPadSelectFlags(1);
            SetElementStackState(&g_elementStack, 3);
            GameProgress* g = g_saveData;
            if (((g->episodeIndex << 8) | g->levelIndex) == 0x308) {
                ResumeStagedBankVoice();
            }
        }
    }
    self->open = open;
}
