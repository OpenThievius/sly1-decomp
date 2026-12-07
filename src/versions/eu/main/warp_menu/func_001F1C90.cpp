// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the list's open flag, page and scales are at 0x56C, 0x570, 0x58C and 0x590 (US 0x25C, 0x260, 0x27C, 0x280).

void HideScreenElements(void* self);
void BeginWarpPageClose(void* self);
void SetScreenElementSlideInTime(void* self, f32 v);
void SetScreenElementSlideOutTime(void* self, f32 v);
void PauseStagedBankVoice(void);
void ResumeStagedBankVoice(void);
void SetPadSelectFlags(s32 bits);
void ClearPadSelectFlags(u32 mask);
void ResetPadStepRepeat(PadRecord* p);
void SetElementStackState(void* obj, s32 mode);

// Slot 3 (setTopOfStack) of the map screen list: opens or closes the map, as US's.
void SetWarpMenuOpen(PalWarpPageList* self, s32 open)
{
    if ((open != 0) != (self->open == 0)) return;
    if (open != 0) {
        HideScreenElements(self);
        s32 entry = GetCurrentWarpEntry();
        if (entry == WARP_ENTRY_HIDEOUT) {
            entry = (IsWarpEntryAvailable(self->current, WARP_ENTRY_HUB, 0, 0) != 0);
        }
        SetWarpCursor(self->current, entry, WARP_OPEN_FROM_MENU);
        self->scaleTarget = 1.0f;
        self->scale = 1.0f;
        Animation* animation = self->current->openAnimation;
        if (animation != 0) {
            SetScreenElementSlideInTime(self, animation->length);
        }
        GameProgress* progress = g_saveData;
        if (((progress->episodeIndex << 8) | progress->levelIndex) == 0x308) {
            PauseStagedBankVoice();
        }
        self->vt->show((ScreenElement*)self);
        SetPadSelectFlags(PAD_SELECT_MENU);
        ResetPadStepRepeat(&g_padRecord);
        SetElementStackState(&g_elementStack, ELEMENT_STACK_WARP_MENU);
    } else {
        self->vt->hide((ScreenElement*)self);
        if (self->current->warpChosen == 0) {
            BeginWarpPageClose(self->current);
            Animation* animation = self->current->closeAnimation;
            if (animation != 0) {
                SetScreenElementSlideOutTime(self, animation->length);
            }
            ClearPadSelectFlags(PAD_SELECT_MENU);
            SetElementStackState(&g_elementStack, ELEMENT_STACK_PLAY);
            GameProgress* progress = g_saveData;
            if (((progress->episodeIndex << 8) | progress->levelIndex) == 0x308) {
                ResumeStagedBankVoice();
            }
        }
    }
    self->open = open;
}
