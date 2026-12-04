// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
#include "pal_screen_element.h"
// PAL: the fields sit later (open 0x56C, palette 0x5AC, child 0x5B0, bankState 0x5B4, savedBank
// 0x5B8); toggles the menu state and its callbacks.
struct TextPointObject;

void ResumeStreamVoice(void);
void PauseStreamVoice(void);
s32 GetUsableVaultRewards(void);
void ReleasePanelEntries(PalCaptionBox* self, s32 state, s32 flag);
void ResetTextPointToHalf(TextPointObject* self);

void SetTextPanelOpen(PalCaptionBox* self, s32 on)
{
    LevelBit in;
    void* arr[0x100];
    s32 n;
    if ((on != 0) != (self->open == 0)) return;
    if (self->child != 0 && ((StepSequence*)self->child)->state2D4 == 3) {
        if (on != 0) ResumeStreamVoice();
        else PauseStreamVoice();
    }
    self->open = on;
    self->palette = 0;
    if (on != 0) {
        self->vt->setMode((ScreenElement*)self, 2);
        GetEpisodeBlueprintsReward((u32*)&in);
        if (GetUsableVaultRewards() & in.v) {
            if (GetUsableVaultRewards() & g_panelBankReleaseMasks[self->savedBank]) ReleasePanelEntries(self, self->savedBank, 1);
        }
        if (GetUsableVaultRewards() & VAULT_REWARD_COMPUTER_HACKING) {
            n = GatherObjectsById(g_currentWorld, 0x205, 0x82, 0, 0x100, arr);
            n = ClampBelow::Of(n, 0x100);
            if (n > 0) {
                void** p = arr;
                s32 i = n;
                do { i--; ResetTextPointToHalf((TextPointObject*)*p); p++; } while (i != 0);
            }
        }
    } else {
        self->vt->setMode((ScreenElement*)self, 0);
        self->savedBank = self->bankState;
        ReleasePanelEntries(self, 0, 1);
    }
}
