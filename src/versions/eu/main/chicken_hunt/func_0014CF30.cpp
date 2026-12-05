// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the count caption's target and limit are at 0x574 and 0x578 (not 0x264 and 0x268).

// Notification handler of the chicken hunt manager: when a spawn's animation ends (kind 6) it
// frees that spawn; when its stage walker changes (kind 0x14) it starts the timer and the count
// caption on entering CHICKEN_HUNT_STAGE_PLAYING, and stops them when leaving it.
void HandleChickenHuntManagerNotification(ChickenHuntManager* self, s32 kind, void* key)
{
    HandlePlacedObjectNotification(self, kind, key);
    switch (kind) {
    // A spawn's animation ended: the spawn is free again
    case 6: {
        s32 i;
        for (i = 0; i < self->spawnCount; i++) {
            if (self->spawns[i].key == key) {
                break;
            }
        }
        if (i < self->spawnCount) {
            self->spawns[i].key = 0;
        }
        break;
    }
    // The stage walker moved: the timer and the count caption run while playing
    case 0x14:
        if (key == self->stageWalker) {
            s32 out;
            GetStateWalkerCurrentKey((StateWalker*)key, &out);
            if (out == CHICKEN_HUNT_STAGE_PLAYING) {
                (*(PalCounterCaption*)&g_minigameCountCaption).target = &self->chickenCount;
                (*(PalCounterCaption*)&g_minigameCountCaption).limit = &self->chickenGoal;
                SetWorldActiveFollower(self->world, self);
                StartTimer(&g_timerElement, self->timeLimit);
                SetTimerLimit(&g_timerElement, 0.0f, EndChickenHuntOnTimeout);
                StartTimerCounting(&g_timerElement);
            }
            if (self->lastStage == CHICKEN_HUNT_STAGE_PLAYING) {
                g_minigameCountCaption.vt->hide(&g_minigameCountCaption);
                g_timerElement.vt->hide(&g_timerElement);
                SetWorldActiveFollower(self->world, 0);
            }
            self->lastStage = out;
        }
        break;
    }
}
