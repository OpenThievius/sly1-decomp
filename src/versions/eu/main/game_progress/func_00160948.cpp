// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
// Resumes the game at the saved level (ResumeAtSavedLevel in game_progress.cpp). PAL's fallback
// key is entry D_eu_00263710 (the language being played) of a table of 0x20-byte keys, not the
// first one.
extern s32 D_eu_00263710;

void ResumeAtSavedLevel(void)
{
    SessionKey* k = (SessionKey*)LookupLevelInfo((g_saveData->episodeIndex << 8) | g_saveData->levelIndex);
    if (k == 0) {
        k = (SessionKey*)((IdentityKey*)&g_titleLevelKey + D_eu_00263710);
    }
    ClearTwoWords(D_002623D8);
    if (g_elementStack.resumeState != 1 || g_saveData->totalTime != 0.0f || !SessionKey::Same(k, (SessionKey*)&g_loadedLevelKey)) {
        StartLevelFade(k, -1, SCREEN_FADE_STYLE_SLOW);
    } else if (g_elementStack.resumeState == 1) {
        // Already in the saved level with no time played: once no fade runs, restore the sound
        // options, stop the animations of object 0x494 and resume play.
        if (g_screenFadeMode == SCREEN_FADE_MODE_IDLE) {
            SilenceVolumeChannel3(g_saveData->optionFlags & 0x80);
            ApplySoundOptionFlag(g_saveData->optionFlags & 0x40);
            Animation* r = (Animation*)FindFirstObjectById(g_currentWorld, 0x105, 0x494, 0);
            if (r != 0) {
                PlayerListWalk frame((AnimationPlayerList*)r->players);
                void* head = *(void**)r->players;
                frame.cursor = (u8*)head + frame.next_off;
                void* node = head;
                if (node != 0) {
                    do {
                        StopAnimationPlayer((AnimationPlayer*)node);
                        node = frame.Next();
                    } while (node != 0);
                }
            }
            g_elementStack.resumeState = -1;
            SetElementStackState(&g_elementStack, 3);
        }
    }
}
