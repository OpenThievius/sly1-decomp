// SPDX-License-Identifier: CC0-1.0
// PAL: the two slots written in D_0026D348 are at 0x574 and 0x578 (not 0x264 and 0x268).
struct Glob_eu_14CF30 {
    u8 pad0[0x574];
    void* f574;
    void* f578;
};

void HandleChickenHuntManagerNotification(ChickenHuntManager* self, s32 kind, void* key)
{
    HandlePlacedObjectNotification(self, kind, key);
    switch (kind) {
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
    case 0x14:
        if (key == self->stageWalker) {
            s32 out;
            GetStateWalkerCurrentKey((StateWalker*)key, &out);
            if (out == CHICKEN_HUNT_STAGE_PLAYING) {
                (*(Glob_eu_14CF30*)&g_minigameCountCaption).f574 = &self->chickenCount;
                (*(Glob_eu_14CF30*)&g_minigameCountCaption).f578 = &self->chickenGoal;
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

