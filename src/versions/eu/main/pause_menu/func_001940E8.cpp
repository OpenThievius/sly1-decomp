// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: opens or closes the pause menu (its open flag and page at 0x56C and 0x570 in PAL), as US's.
void SetPauseMenuOpen(PalPauseMenu* self, s32 open)
{
    if (self->open == open) return;
    if (open != 0) {
        s32 levelKey = LEVEL_KEY(g_saveData->episodeIndex, g_saveData->levelIndex);
        if (levelKey == LEVEL_KEY_DEADLY_DANCE) {
            PauseStagedBankVoice();
            SetElementStackState(&g_elementStack, ELEMENT_STACK_PAUSED);
        } else if (g_activeStepSequence != 0) {
            SetElementStackState(&g_elementStack, ELEMENT_STACK_PAUSED);
        } else {
            ElementStack* stack = &g_elementStack;
            if (stack->state == ELEMENT_STACK_PLAY) {
                SetElementStackState(stack, ELEMENT_STACK_PAUSING);
            } else {
                SetElementStackState(stack, ELEMENT_STACK_PAUSED);
            }
        }
        ChangePauseMenuPage(self, PAUSE_MENU_PAGE_NONE, self->page);
        self->vt->show((ScreenElement*)self);
        SetPadSelectFlags(PAD_SELECT_PAUSE_MENU);
        ResetPadStepRepeat(&g_padRecord);
    } else {
        s32 levelKey = LEVEL_KEY(g_saveData->episodeIndex, g_saveData->levelIndex);
        if (levelKey == LEVEL_KEY_DEADLY_DANCE) {
            ResumeStagedBankVoice();
            SetElementStackState(&g_elementStack, ELEMENT_STACK_PLAY);
        } else if (g_activeStepSequence != 0) {
            SetElementStackState(&g_elementStack, ELEMENT_STACK_PLAY);
        } else if (self->page != PAUSE_MENU_PAGE_PAUSED) {
            SetElementStackState(&g_elementStack, ELEMENT_STACK_PLAY);
        } else {
            SetElementStackState(&g_elementStack, ELEMENT_STACK_UNPAUSING);
        }
        ChangePauseMenuPage(self, self->page, PAUSE_MENU_PAGE_NONE);
        self->vt->hide((ScreenElement*)self);
        ClearPadSelectFlags(PAD_SELECT_PAUSE_MENU);
    }
    self->open = open;
}
