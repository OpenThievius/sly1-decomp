// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Selects a choice and key index, with its sound and walker move (SetCurrentObjectChoice in
// selection_menus.cpp). PAL: picks a sound through GetLoadedKeyRecord (by id) where US takes a
// slot address from a table. D_eu_00275374 is US g_streamVoiceActive, at an address the tools do
// not pair.

extern s32 D_eu_00263BC0[];
extern s32 D_eu_00275374;
KeyRecord* GetLoadedKeyRecord(s32 id);

void SetCurrentObjectChoice(CurrentPlacedObject* self, s32 choice, s32 keyIndex)
{
    if (choice == self->choice && keyIndex == self->keyIndex) return;
    // The voice line for an episode: the one-time line (id 5) once it is entered, else its own.
    if (choice != self->walkerChoice && choice > 0) {
        KeyRecord* line = 0;
        if (g_saveData->episodes[choice].flags & EPISODE_FLAG_VISITED) {
            if (!(g_saveData->optionFlags & 2)) {
                line = GetLoadedKeyRecord(5);
                g_saveData->optionFlags |= 2;
            }
        } else {
            PalObjectScreenCaption* caption = (PalObjectScreenCaption*)&g_selectionCaption;
            if (g_choiceSoundGap <= g_gameClock.time - caption->lastAt) {
                line = GetLoadedKeyRecord(D_eu_00263BC0[choice]);
                caption->lastAt = g_gameClock.time;
            }
        }
        if (line) {
            OpenKeyRecord(line);
            D_eu_00275374 = HasStreamVoice();
        }
    }
    // Send walker 0 toward the choice's key (teleporting it on the first choice).
    StateWalker* walker = self->walkers[0].walker;
    if (walker) {
        if (self->choice == CHOICE_NONE) {
            if (choice != CHOICE_MOVIES) {
                TeleportStateWalker(walker, g_choiceKeys[choice].targetKey);
                SetStateWalkerTarget(self->walkers[0].walker, g_choiceKeys[choice].walkerKey);
            }
        } else {
            // Word keyIndex of the choice's keys, as byte arithmetic (as US).
            SetStateWalkerTarget(walker, *(s32*)((u8*)g_choiceKeys + (choice * 8 + keyIndex * 4)));
        }
    }
    self->choice = choice;
    self->keyIndex = keyIndex;
    self->choiceTime = g_gameClock.time;
}
