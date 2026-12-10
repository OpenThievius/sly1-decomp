// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL reads the sprint caption's state at 0x570 (US 0x260).
// The player reaches an exit, as US's StartLevelExitFinish.
void StartLevelExitFinish(LevelExit* self)
{
    BaseObject* player = (BaseObject*)GetActiveSwitchedCollider();
    s32 fadeByEvent = 0;
    if (((PalSprintCaption*)&g_timerCaption)->state == SPRINT_CAPTION_STATE_RUNNING
        && (self->finishesTimedRun != 0 || self->requiresKey != 0
            || (g_saveData->levelIndex == LEVEL_INDEX_INTRO && (u8)GetLevelIdByKey(self->levelEntry) == LEVEL_INDEX_HUB))) {
        FinishBestTimeRun(&g_timerCaption);
        SetLevelExitState(self, LEVEL_EXIT_STATE_FINISHED);
    } else {
        if (((PalSprintCaption*)&g_timerCaption)->state >= SPRINT_CAPTION_STATE_RUNNING) {
            SetBestTimeState(&g_timerCaption, SPRINT_CAPTION_STATE_LEFT_LEVEL);
        }
        // An exit that leaves the level at once.
        if (self->exitsLevel != 0) {
            BeginLevelExit(1, self->exitFadeStyle);
            SetLevelExitState(self, LEVEL_EXIT_STATE_STARTED_INSIDE);
            return;
        }
        // Otherwise play the exit's animations and time the fade, first removing the camera's own
        // target-controller entries unless the active switched collider is a turret.
        if (player == 0 || IsObjectOfKind(player, CLASS_TURRET) == 0) {
            RemoveCameraControllers(g_camera, CAMERA_MATCH_CONTROLLER, 0, &g_camera->targetController, 0, 0);
        }
        SetLevelExitState(self, LEVEL_EXIT_STATE_LEAVING);
        for (s32 i = 0; i < self->count; i++) {
            Animation* animation = (Animation*)self->items[i];
            CreateAnimationPlayerWithoutPresetTargets(animation, 0, 0.0f, 1.0f, 0, 0);
            s32 next = 0;
            if (fadeByEvent != 0 || HasAnimationScreenFade(animation) != 0) {
                next = 1;
            }
            fadeByEvent = next;
        }
        if (fadeByEvent == 0) {
            if (self->fadeDelay > 0.0f) {
                self->fadeTime = g_gameTime + self->fadeDelay;
            } else if (self->count > 0) {
                self->fadeTime = g_gameTime + ((Animation*)self->items[0])->length;
            } else {
                self->fadeTime = g_gameTime;
            }
        }
    }
    TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, 0);
}
