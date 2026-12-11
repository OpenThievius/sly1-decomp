// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Selects a choice and key index, with its sound and walker move (SetHideoutChoice in
// selection_menus.cpp). PAL: picks a sound through GetLoadedKeyRecord, by the id g_hideoutChoiceSounds
// holds (include/key_record.h), where US takes the record's address from that table.

const char* GetLoadedKeyRecord(u32 i);

void SetHideoutChoice(Hideout* self, s32 choice, s32 keyIndex)
{
    if (choice == self->choice && keyIndex == self->keyIndex) return;
    // The voice line for an episode: the one-time line (id 5) once it is entered, else its own.
    if (choice != self->walkerChoice && choice > 0) {
        KeyRecord* line = 0;
        if (g_saveData->episodes[choice].flags & EPISODE_FLAG_VISITED) {
            if (!(g_saveData->optionFlags & GAME_OPTION_CHOICE_LINE_PLAYED)) {
                line = (KeyRecord*)GetLoadedKeyRecord(5);
                g_saveData->optionFlags |= GAME_OPTION_CHOICE_LINE_PLAYED;
            }
        } else {
            HideoutCaption* caption = (HideoutCaption*)&g_hideoutCaption;
            if (g_hideoutChoiceSoundGap <= g_gameClock.time - caption->lastAt) {
                line = (KeyRecord*)GetLoadedKeyRecord(g_hideoutChoiceSounds[choice]);
                caption->lastAt = g_gameClock.time;
            }
        }
        if (line) {
            OpenKeyRecord(line);
            g_streamVoiceActive = HasStreamVoice();
        }
    }
    // Send walker 0 toward the choice's key (teleporting it on the first choice).
    StateWalker* walker = self->walkers[0].walker;
    if (walker) {
        if (self->choice == CHOICE_NONE) {
            if (choice != CHOICE_MOVIES) {
                TeleportStateWalker(walker, g_hideoutChoiceKeys[choice].targetKey);
                SetStateWalkerTarget(self->walkers[0].walker, g_hideoutChoiceKeys[choice].walkerKey);
            }
        } else {
            SetStateWalkerTarget(walker, g_hideoutChoiceKeys[choice].keys[keyIndex]);
        }
    }
    self->choice = choice;
    self->keyIndex = keyIndex;
    self->choiceTime = g_gameClock.time;
}
