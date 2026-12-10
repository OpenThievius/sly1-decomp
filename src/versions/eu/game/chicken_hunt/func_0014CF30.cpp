// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the count caption's target and limit are at 0x574 and 0x578 (not 0x264 and 0x268).

// Notification handler of the chicken hunt manager: when a spawn's animation ends it frees
// that spawn; when its stage walker arrives it starts the timer and the count caption on
// entering CHICKEN_HUNT_STAGE_PLAYING, and stops them when leaving it.
void HandleChickenHuntManagerNotification(ChickenHuntManager* self, s32 kind, void* key)
{
    HandlePlacedObjectNotification(self, kind, key);
    switch (kind) {
    // A spawn's animation ended: the spawn is free again
    case OBJECT_NOTIFY_ANIMATION_STOPPED: {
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
    case OBJECT_NOTIFY_WALKER_EDGE_STARTED:
        if (key == self->stageWalker) {
            s32 out;
            GetStateWalkerCurrentKey(self->stageWalker, &out);
            if (out == CHICKEN_HUNT_STAGE_PLAYING) {
                PalCounterCaption* caption = (PalCounterCaption*)&g_minigameCountCaption;
                caption->target = &self->chickenCount;
                caption->limit = &self->chickenGoal;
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
