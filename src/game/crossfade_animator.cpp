// SPDX-License-Identifier: CC0-1.0
// The crossfade animator (material.h), which fades a surface back and forth between two materials.
#include "common.h"
#include "material.h"
#include "functions/material.h"
#include "functions/material_animator.h"
#include "functions/math_helpers.h"
#include "functions/crossfade_animator.h"
#include "functions/game_clock.h"
#include "scalar_math.h"
#include "value_range.h"

// The crossfade animator's load method.
void LoadCrossfadeAnimator(CrossfadeAnimator* self, const AnimatorParams* src)
{
    LoadMaterialAnimator(self, src);
    self->secondCursor.flags = self->cursor.flags;
    self->secondMaterialKey = src->secondMaterialKey;
    self->passTime = src->crossfadeTime;
    self->waitMin = src->crossfadeWaitMin;
    self->waitMax = src->crossfadeWaitMax;
    self->noWaitChance = src->noWaitChance;
}

// Finds the animator's two materials and starts waiting. When the animator drives the first material and nothing
// drives the second, it drives that one too. It runs over the frames of the longer one.
void BindCrossfadeAnimator(CrossfadeAnimator* self)
{
    BindAnimatorMaterial(self);
    Material* second = FindMaterial(self->secondMaterialKey);
    self->secondCursor.material = second;
    // Bug: the first material may be missing too, and is not tested here.
    if (second && !second->animator && self->cursor.material->animator == self) {
        second->animator = self;
    }
    Material* first = self->cursor.material;
    s32 firstFrames = first ? first->frameCount : 0;
    s32 secondFrames = self->secondCursor.material ? self->secondCursor.material->frameCount : 0;
    self->mode = CROSSFADE_NONE;
    self->frameCount = MaxInt(secondFrames, firstFrames);
    SetCrossfadeMode(self, CROSSFADE_WAITING);
}

// Changes the mode of the crossfade. Waiting puts it at the ratio's share of the frames, for a random time
// or, by chance, none; held puts it at the last frame.
void SetCrossfadeMode(CrossfadeAnimator* self, s32 mode)
{
    if (self->mode == mode) {
        return;
    }
    switch (mode) {
    case CROSSFADE_WAITING: {
        s32 frames = self->frameCount;
        self->framePosition = (f32)(frames - 1) * self->ratio;
        self->rate = (f32)(frames * 2) * (1.0f - self->ratio) / self->passTime;
        if (RandomFraction() < self->noWaitChance) {
            self->wait = 0.0f;
        } else {
            self->wait = RandomFloatInRange(self->waitMin, self->waitMax);
        }
        break;
    }
    case CROSSFADE_HELD: {
        s32 last = self->frameCount - 1;
        if ((s32)self->framePosition != last) {
            self->framePosition = (f32)last;
        }
        break;
    }
    case CROSSFADE_FORWARD:
    case CROSSFADE_BACK:
        break;
    }
    self->mode = mode;
    self->modeChangeTime = g_gameClock.time;
}

// Sets both cursors to the frame the crossfade is at.
static inline void ShowCrossfadeFrame(CrossfadeAnimator* self)
{
    SetCursorFrame(&self->cursor, (s32)self->framePosition);
    SetCursorFrame(&self->secondCursor, (s32)self->framePosition);
}

// The crossfade animator's step method: waits, runs forward to the last frame and back to the ratio's
// share of the frames, and waits again; at a ratio of 1 or more it is held at the last frame.
void StepCrossfadeAnimator(CrossfadeAnimator* self, f32 dt)
{
    s32 count = self->frameCount;
    if (count < 2) {
        return;
    }
    s32 mode = self->mode;
    switch (mode) {
    case CROSSFADE_WAITING:
        if (self->wait <= g_gameClock.time - self->modeChangeTime) {
            mode = CROSSFADE_FORWARD;
        }
        break;
    case CROSSFADE_FORWARD: {
        f32 step = self->rate * dt;
        self->framePosition += step;
        if ((f32)count <= self->framePosition) {
            self->framePosition -= step;
            mode = ((s32)self->framePosition == count - 1) ? CROSSFADE_HELD : CROSSFADE_BACK;
        }
        break;
    }
    case CROSSFADE_HELD:
        if (self->ratio < 1.0f) {
            mode = CROSSFADE_BACK;
        }
        break;
    case CROSSFADE_BACK:
        self->framePosition -= self->rate * dt;
        if (self->framePosition <= (f32)count * self->ratio) {
            mode = CROSSFADE_WAITING;
        }
        break;
    }
    SetCrossfadeMode(self, mode);
    ShowCrossfadeFrame(self);
}

// Sets the ratio, the share of the frames the crossfade runs back to, and starts again from there.
void SetCrossfadeRatio(CrossfadeAnimator* self, f32 ratio)
{
    self->ratio = ratio;
    if (ratio >= 1.0f) {
        SetCrossfadeMode(self, CROSSFADE_HELD);
    } else {
        self->mode = CROSSFADE_NONE;
        SetCrossfadeMode(self, CROSSFADE_WAITING);
    }
    ShowCrossfadeFrame(self);
}

// Returns the animator's cursor that shows a material, or null.
MaterialCursor* FindCrossfadeCursor(CrossfadeAnimator* self, const Material* material)
{
    MaterialCursor* cursor = FindAnimatorCursor(self, material);
    if (!cursor && material->key == self->secondMaterialKey) {
        cursor = &self->secondCursor;
    }
    return cursor;
}
