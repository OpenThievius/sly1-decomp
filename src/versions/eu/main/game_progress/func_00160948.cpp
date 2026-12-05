// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
// Resumes the game at the saved level (ResumeAtSavedLevel in game_progress.cpp). PAL's fallback
// key is entry D_eu_00263710 (the language being played) of a table of 0x20-byte keys, not the
// first one.
extern s32 D_eu_00263710;

void ResumeAtSavedLevel(void)
{
    // The saved level's key, the title level's when there is none.
    SessionKey* key = (SessionKey*)LookupLevelInfo(LEVEL_KEY(g_saveData->episodeIndex, g_saveData->levelIndex));
    if (key == 0) {
        key = (SessionKey*)((IdentityKey*)&g_titleLevelKey + D_eu_00263710);
    }
    ClearTwoWords(g_activeStateTriggerCounter);
    if (g_elementStack.resumeState != ELEMENT_STACK_TITLE || g_saveData->totalTime != 0.0f || !SessionKey::Same(key, (SessionKey*)&g_loadedLevelKey)) {
        StartLevelFade(key, -1, SCREEN_FADE_STYLE_SLOW);
    } else if (g_elementStack.resumeState == ELEMENT_STACK_TITLE) {
        // Already in the saved level with no time played: once no fade runs, restore the sound
        // options, stop the animations of object 0x494 and resume play.
        if (g_screenFadeMode == SCREEN_FADE_MODE_IDLE) {
            SilenceVolumeChannel3(g_saveData->optionFlags & GAME_OPTION_MUSIC_OFF);
            ApplySoundOptionFlag(g_saveData->optionFlags & GAME_OPTION_SPEAKERS_MONO);
            Animation* animation = (Animation*)FindFirstObjectById(g_currentWorld, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD, RESUME_ANIMATIONS_ID, 0);
            if (animation != 0) {
                PlayerListWalk walk((AnimationPlayerList*)animation->players);
                for (void* player = walk.Next(); player != 0; player = walk.Next()) {
                    StopAnimationPlayer((AnimationPlayer*)player);
                }
            }
            g_elementStack.resumeState = ELEMENT_STACK_NO_RESUME;
            SetElementStackState(&g_elementStack, ELEMENT_STACK_PLAY);
        }
    }
}
