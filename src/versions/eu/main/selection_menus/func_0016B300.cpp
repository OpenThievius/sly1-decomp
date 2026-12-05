// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Selects a choice and key index, with its sound and walker move (SetCurrentObjectChoice in
// selection_menus.cpp). PAL: picks a sound through GetLoadedKeyRecord (by id) where US takes a
// slot address from a table. D_eu_00275374 is US g_streamVoiceActive, at an address the tools do
// not pair.

extern s32 D_eu_00263BC0[];
extern s32 D_eu_00275374;
KeyRecord* GetLoadedKeyRecord(s32 id);

void SetCurrentObjectChoice(CurrentPlacedObject* self, s32 a, s32 b)
{
    if (a == self->choice && b == self->keyIndex) return;
    if (a != self->walkerChoice && a > 0) {
        KeyRecord* slot = 0;
        if (g_saveData->episodes[a].flags & 1) {
            if (!(g_saveData->optionFlags & 2)) {
                slot = GetLoadedKeyRecord(5);
                g_saveData->optionFlags |= 2;
            }
        } else {
            PalObjectScreenCaption* gp = (PalObjectScreenCaption*)&g_selectionCaption;
            if (g_choiceSoundGap <= g_gameClock.time - gp->lastAt) {
                slot = GetLoadedKeyRecord(D_eu_00263BC0[a]);
                gp->lastAt = g_gameClock.time;
            }
        }
        if (slot) {
            OpenKeyRecord(slot);
            D_eu_00275374 = HasStreamVoice();
        }
    }
    void* h = self->walkers[0].walker;
    if (h) {
        if (self->choice == -1) {
            if (a != 0) {
                TeleportStateWalker((StateWalker*)h, g_choiceKeys[a].targetKey);
                SetStateWalkerTarget(self->walkers[0].walker, g_choiceKeys[a].walkerKey);
            }
        } else {
            SetStateWalkerTarget((StateWalker*)h, *(s32*)((u8*)g_choiceKeys + (a * 8 + b * 4)));
        }
    }
    self->choice = a;
    self->keyIndex = b;
    self->choiceTime = g_gameClock.time;
}
