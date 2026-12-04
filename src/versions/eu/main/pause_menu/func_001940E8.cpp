// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: opens or closes the pause menu (its open flag and page at 0x56C and 0x570 in PAL).

void SetPauseMenuOpen(PalPauseMenu* self, s32 mode) {
    if (self->open == mode) return;
    if (mode != 0) {
        s32 key = (g_saveData->episodeIndex << 8) | g_saveData->levelIndex;
        if (key == 0x308) {
            PauseStagedBankVoice();
            SetElementStackState(&g_elementStack, 5);
        } else if (g_activeStepSequence != 0) {
            SetElementStackState(&g_elementStack, 5);
        } else {
            ElementStack* stack = &g_elementStack;
            if (stack->state == 3) {
                SetElementStackState(stack, 4);
            } else {
                SetElementStackState(stack, 5);
            }
        }
        ChangePauseMenuPage(self, -1, self->page);
        self->vt->show((ScreenElement*)self);
        SetPadSelectFlags((PadSelectBits)1);
        ResetPadStepRepeat(&g_padRecord);
    } else {
        s32 key = (g_saveData->episodeIndex << 8) | g_saveData->levelIndex;
        if (key == 0x308) {
            ResumeStagedBankVoice();
            SetElementStackState(&g_elementStack, 3);
        } else if (g_activeStepSequence != 0) {
            SetElementStackState(&g_elementStack, 3);
        } else if (self->page != 0) {
            SetElementStackState(&g_elementStack, 3);
        } else {
            SetElementStackState(&g_elementStack, 6);
        }
        ChangePauseMenuPage(self, self->page, -1);
        self->vt->hide((ScreenElement*)self);
        ClearPadSelectFlags((PadSelectBits)1);
    }
    self->open = mode;
}

