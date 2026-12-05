// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL reads the sprint caption's state at 0x570 (US 0x260).
void StartObjectSubGroupFinish(ObjectSubGroup* self)
{
    BaseObject* key;
    s32 i;
    s32 found = 0;
    s32 next;
    Animation* it;

    // A running Master Thief Sprint ends at its finish (or at the way back to the hub).
    key = (BaseObject*)GetActiveSwitchedCollider();
    if (((PalSprintCaption*)&g_timerCaption)->state == 2
        && (self->finishesTimedRun != 0 || self->requiresKey != 0
            || (g_saveData->levelIndex == 0 && (u8)GetLevelIdByKey(self->levelEntry) == 1))) {
        FinishBestTimeRun(&g_timerCaption);
        SetObjectSubGroupState(self, 2);
        goto tail;
    }
    if (((PalSprintCaption*)&g_timerCaption)->state >= 2) {
        SetBestTimeState(&g_timerCaption, SPRINT_CAPTION_STATE_LEFT_LEVEL);
    }
    // An exit that leaves the level at once.
    if (self->exitsLevel != 0) {
        BeginLevelExit(1, self->exitFadeStyle);
        SetObjectSubGroupState(self, 0);
        return;
    }
    // Otherwise play the exit's animations; without an animation event to start the fade, it
    // starts after the delay or the first animation.
    if (key == 0 || IsObjectOfKind(key, 0x16) == 0) {
        RemoveCameraControllers(g_camera, 2, 0, (CameraController*)((u8*)g_camera + 0x460), 0, 0);
    }
    SetObjectSubGroupState(self, 5);
    for (i = 0; i < self->count; i++) {
        it = (Animation*)self->items[i];
        CreateAnimationPlayerWithoutPresetTargets(it, 0, 0.0f, 1.0f, 0, 0);
        next = 0;
        if (found != 0 || HasAnimationEventKind19(it) != 0) {
            next = 1;
        }
        found = next;
    }
    if (found == 0) {
        if (self->fadeDelay > 0.0f) {
            self->fadeTime = g_gameTime + self->fadeDelay;
        } else if (self->count > 0) {
            self->fadeTime = g_gameTime + ((Animation*)self->items[0])->length;
        } else {
            self->fadeTime = g_gameTime;
        }
    }
tail:
    TriggerScriptEvent(self, 2, 0, 0);
}
