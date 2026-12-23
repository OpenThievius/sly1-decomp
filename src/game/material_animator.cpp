// SPDX-License-Identifier: CC0-1.0
// The material animators but the crossfade (crossfade_animator.cpp): frames run through, forward and back, or jumped
// between at random, the frame of a viewing angle, a scroll or a circle of the texture, and the eye, which turns
// toward its object's gaze target.
#include "common.h"
#include "material.h"
#include "shapes.h"
#include "placed_object.h"
#include "camera.h"
#include "vu0.h"
#include "functions/game_clock.h"
#include "functions/material.h"
#include "functions/material_animator.h"
#include "functions/buffered_stream.h"
#include "functions/heap.h"
#include "functions/placed_object_model.h"
#include "functions/math_helpers.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/camera.h"
#include "functions/class_descriptors.h"
#include "functions/float_remainder.h"
#include "model_part.h"
#include "model_part_request.h"
#include "math_constants.h"
#include "scalar_math.h"
#include "transform_object.h"
#include "ramp_profile.h"
#include "point2.h"
#include "functions/placed_object.h"
#include "functions/memory_move.h"

// The bytes of an animator's parameters in the level data (ReadAnimator).
#define ANIMATOR_PARAMS_STREAM_SIZE 28

// AnimatorParams::phase of an angle-frame animator that starts at a random phase (the largest float).
#define ANGLE_PHASE_RANDOM F32_MAX

// StripPoint::flags: no triangle of the strip ends at this point.
#define STRIP_POINT_FLAG_NO_TRIANGLE 0x8000

// The corners of a strip's triangle in winding order, and for each of its edges the corner across
// from it, for the even and the odd triangles of the strip.
s32 g_stripCornersEven[] = { 0, 1, 2, 0 };
s32 g_stripOppositeCornerEven[] = { 2, 0, 1, 0 };
s32 g_stripCornersOdd[] = { 0, 2, 1, 0 };
s32 g_stripOppositeCornerOdd[] = { 1, 0, 2, 0 };

// Steps every material's animator, each at most once per game tick.
void StepAnimators(f32 dt)
{
    for (s32 i = 0; i < g_materialAnimatorCount; i++) {
        MaterialAnimator* animator = g_materialAnimators[i];
        if (ClaimAnimatorStep(animator) != 0) {
            void (*step)(MaterialAnimator*, f32) = animator->methods->step;
            if (step) {
                step(animator, dt);
            }
        }
    }
}

// The size of a type of animator (MaterialAnimatorType), 0 for an unknown one.
s32 GetAnimatorSize(s32 type)
{
    switch (type) {
    case ANIMATOR_FRAME_RUN:
        return sizeof(FrameRunAnimator);
    case ANIMATOR_FRAME_PING_PONG:
        return sizeof(FramePingPongAnimator);
    case ANIMATOR_RANDOM_JUMP:
        return sizeof(RandomJumpAnimator);
    case ANIMATOR_ANGLE_FRAME:
        return sizeof(AngleFrameAnimator);
    case ANIMATOR_CROSSFADE:
        return sizeof(CrossfadeAnimator);
    case ANIMATOR_SCROLL:
        return sizeof(ScrollAnimator);
    case ANIMATOR_CIRCLE:
        return sizeof(CircleAnimator);
    case ANIMATOR_EYE:
        return sizeof(EyeAnimator);
    }
    return 0;
}

// The methods of a type of animator, or null for an unknown one.
const MaterialAnimatorMethods* GetAnimatorMethods(s32 type)
{
    switch (type) {
    case ANIMATOR_FRAME_RUN: return &g_frameRunAnimatorMethods;
    case ANIMATOR_FRAME_PING_PONG: return &g_framePingPongAnimatorMethods;
    case ANIMATOR_RANDOM_JUMP: return &g_randomJumpAnimatorMethods;
    case ANIMATOR_ANGLE_FRAME: return &g_angleFrameAnimatorMethods;
    case ANIMATOR_CROSSFADE: return &g_crossfadeAnimatorMethods;
    case ANIMATOR_SCROLL: return &g_scrollAnimatorMethods;
    case ANIMATOR_CIRCLE: return &g_circleAnimatorMethods;
    case ANIMATOR_EYE: return &g_eyeAnimatorMethods;
    }
    return NULL;
}

// Reads an animator from the level data: a type, then its parameters. Null for ANIMATOR_NONE.
MaterialAnimator* ReadAnimator(BufferedStream* stream)
{
    s32 type = ReadStreamU16(stream);
    if (type != ANIMATOR_NONE) {
        MaterialAnimator* animator = (MaterialAnimator*)AllocateZeroedFrontMemory(GetAnimatorSize(type));
        animator->methods = GetAnimatorMethods(type);
        animator->type = type;
        AnimatorParams params;
        ReadStreamBytes(stream, ANIMATOR_PARAMS_STREAM_SIZE, &params);
        animator->methods->load(animator, &params);
        return animator;
    }
    return NULL;
}

// The load methods' shared part. The cursor starts as a frame cursor.
void LoadMaterialAnimator(MaterialAnimator* self, const AnimatorParams* params)
{
    self->materialKey = params->materialKey;
    self->cursor.flags |= MATERIAL_CURSOR_FRAMES;
    if (params->perInstance) {
        self->cursor.flags |= MATERIAL_CURSOR_PER_INSTANCE;
    }
}

// The bind methods' shared part: finds the material by its key, unless it was read with the animator.
void BindAnimatorMaterial(MaterialAnimator* self)
{
    if (!self->cursor.material) {
        self->cursor.material = FindMaterial(self->materialKey);
    }
}

// True the first time it is called in a game tick, so an animator is stepped only once per tick.
s32 ClaimAnimatorStep(MaterialAnimator* animator)
{
    if (animator->lastStepTime != g_gameClock.time) {
        animator->lastStepTime = g_gameClock.time;
        return 1;
    }
    return 0;
}

// The getProgress method of an animator with no cycle.
f32 GetAnimatorZeroProgress(void)
{
    return 0.0f;
}

// The findCursor method of an animator with one cursor.
MaterialCursor* FindAnimatorCursor(MaterialAnimator* self, const Material* material)
{
    if (material->key == self->materialKey) {
        return &self->cursor;
    }
    return NULL;
}

// Draws the next run at random: how long it takes and the wait before it.
static inline void ChooseFrameRun(FrameRunAnimator* animator)
{
    f32 duration = RandomFloatInRange(animator->runTimeMin, animator->runTimeMax);
    animator->rate = (f32)animator->cursor.material->frameCount / duration;
    f32 wait = RandomFloatInRange(animator->waitMin, animator->waitMax);
    animator->drawnWait = wait;
    animator->waitLeft = wait;
}

void LoadFrameRunAnimator(FrameRunAnimator* self, const AnimatorParams* params)
{
    LoadMaterialAnimator(self, params);
    self->runTimeMin = params->runTimeMin;
    self->runTimeMax = params->runTimeMax;
    self->waitMin = params->waitMin;
    self->waitMax = params->waitMax;
    self->framePosition = (f32)params->startFrame;
}

void BindFrameRunAnimator(FrameRunAnimator* self)
{
    BindAnimatorMaterial(self);
    if (self->cursor.material) {
        ChooseFrameRun(self);
    }
}

// Waits out the wait, then plays the frames through; at the end draws the next run.
void StepFrameRunAnimator(FrameRunAnimator* self, f32 dt)
{
    if (!self->cursor.material) {
        return;
    }
    if (self->cursor.material->frameCount < 2) {
        return;
    }
    if (self->waitLeft > 0.0f) {
        self->waitLeft -= dt;
        return;
    }
    self->framePosition += self->rate * dt;
    if ((f32)self->cursor.material->frameCount <= self->framePosition) {
        ChooseFrameRun(self);
    }
    self->framePosition = WrapModulo(self->framePosition, (f32)self->cursor.material->frameCount);
    SetCursorFrame(&self->cursor, (s32)self->framePosition);
}

// The time played over the run's time and its wait.
f32 GetFrameRunProgress(FrameRunAnimator* self)
{
    return (self->framePosition / self->rate) / ((f32)self->cursor.material->frameCount / self->rate + self->drawnWait);
}

// Draws the next run, forward and back, at random: how long it takes and the wait before it.
static inline void ChoosePingPongRun(FramePingPongAnimator* animator)
{
    f32 duration = RandomFloatInRange(animator->runTimeMin, animator->runTimeMax);
    animator->rate = (f32)(animator->cursor.material->frameCount * 2) / duration;
    f32 wait = RandomFloatInRange(animator->waitMin, animator->waitMax);
    animator->drawnWait = wait;
    animator->waitLeft = wait;
}

void LoadFramePingPongAnimator(FramePingPongAnimator* self, const AnimatorParams* params)
{
    LoadMaterialAnimator(self, params);
    self->runTimeMin = params->runTimeMin;
    self->runTimeMax = params->runTimeMax;
    self->waitMin = params->waitMin;
    self->waitMax = params->waitMax;
    self->framePosition = (f32)params->startFrame;
}

void BindFramePingPongAnimator(FramePingPongAnimator* self)
{
    BindAnimatorMaterial(self);
    if (self->cursor.material) {
        ChoosePingPongRun(self);
    }
}

// Waits out the wait, then plays the frames forward and back; back at the first draws the next run.
void StepFramePingPongAnimator(FramePingPongAnimator* self, f32 dt)
{
    Material* material = self->cursor.material;
    if (!material) {
        return;
    }
    if (material->frameCount < 2) {
        return;
    }
    if (self->waitLeft > 0.0f) {
        self->waitLeft -= dt;
        return;
    }
    f32 advance = self->rate * dt;
    f32 pos = self->framePosition + advance;
    self->framePosition = pos;
    if ((f32)material->frameCount <= pos) {
        self->framePosition = pos - advance;
        self->rate = -self->rate;
    }
    if (self->framePosition < 0.0f) {
        self->framePosition = 0.0f;
        ChoosePingPongRun(self);
    }
    SetCursorFrame(&self->cursor, (s32)self->framePosition);
}

// The time played over the run's time and its wait.
f32 GetFramePingPongProgress(FramePingPongAnimator* self)
{
    f32 speed = self->rate;
    f32 played;
    if (speed < 0.0f) {
        speed = -speed;
        played = (f32)(self->cursor.material->frameCount * 2) - self->framePosition;
    } else {
        played = self->framePosition;
    }
    return (played / speed) / ((f32)(self->cursor.material->frameCount * 2) / speed + self->drawnWait);
}

void LoadRandomJumpAnimator(RandomJumpAnimator* self, const AnimatorParams* params)
{
    LoadMaterialAnimator(self, params);
    self->waitMin = params->jumpWaitMin;
    self->waitMax = params->jumpWaitMax;
}

// Waits out the wait, then jumps to a random other frame and draws the next wait.
void StepRandomJumpAnimator(RandomJumpAnimator* self, f32 dt)
{
    Material* material = self->cursor.material;
    if (!material) {
        return;
    }
    s32 count = material->frameCount;
    if (count < 2) {
        return;
    }
    if (self->waitLeft > 0.0f) {
        self->waitLeft -= dt;
        return;
    }
    s32 jump = RandomIntInRange(1, count - 1);
    s32 frame = (self->cursor.frame + jump) % self->cursor.material->frameCount;
    SetCursorFrame(&self->cursor, frame);
    self->waitLeft = RandomFloatInRange(self->waitMin, self->waitMax);
}

void LoadAngleFrameAnimator(AngleFrameAnimator* self, const AnimatorParams* params)
{
    LoadMaterialAnimator(self, params);
    self->phase = params->phase;
    f32 sector = TWO_PI / (f32)(u32)params->sectorCount;
    self->sectorAngle = sector;
    if (self->phase == ANGLE_PHASE_RANDOM) {
        self->phase = RandomFloatInRange(0.0f, sector);
    }
}

void BindAngleFrameAnimator(AngleFrameAnimator* self)
{
    BindAnimatorMaterial(self);
    if (self->cursor.material) {
        s32 frameCount = self->cursor.material->frameCount;
        if (frameCount >= 2) {
            self->frameAngle = self->sectorAngle / (f32)frameCount;
        }
    }
}

// The followObject method of an angle frame: shows the frame of the camera's heading, or, on a part
// that is turned to the camera, of the part's own.
void FollowObjectAngle(AngleFrameAnimator* self, PlacedObject* object, ModelPartRequest* drawn)
{
    if (!self->cursor.material) {
        return;
    }
    if (self->cursor.material->frameCount < 2) {
        return;
    }
    if (drawn->callback != DrawModelPart) {
        return;
    }
    const Vec4* facing;
    if (drawn->part->cameraFacing != 0) {
        facing = (const Vec4*)drawn->transform.matrix.m[0];
    } else {
        facing = &g_camera->forward;
    }
    f32 angle = ArctangentOfRatio(facing->y, facing->x);
    f32 intoSector = WrapModulo(self->phase - angle, self->sectorAngle);
    s32 frame = (s32)(intoSector / self->frameAngle);
    SetCursorFrame(&self->cursor, frame);
}

void LoadScrollAnimator(ScrollAnimator* self, const AnimatorParams* params)
{
    LoadMaterialAnimator(self, params);
    self->velocityU = params->velocityU;
    self->velocityV = params->velocityV;
    self->wrapU = params->wrapU;
    self->wrapV = params->wrapV;
    self->scaleV = 1.0f;
    self->scaleU = 1.0f;
    self->cursor.flags = (self->cursor.flags & ~MATERIAL_CURSOR_FRAMES) | MATERIAL_CURSOR_COORDS;
}

void StepScrollAnimator(ScrollAnimator* self, f32 dt)
{
    if (self->cursor.material) {
        f32 u = FloatRemainder(self->cursor.u + self->velocityU * self->scaleU * dt, self->wrapU);
        f32 v = FloatRemainder(self->cursor.v + self->velocityV * self->scaleV * dt, self->wrapV);
        SetCursorCoords(&self->cursor, u, v);
    }
}

// Returns the mean of how far the two axes are to their wrap; one that does not move counts as all the way there.
f32 GetScrollProgress(ScrollAnimator* self)
{
    f32 progress = 0.0f;
    if (self->velocityU != 0.0f) {
        progress = self->cursor.u / self->wrapU * 0.5f;
    } else {
        progress = 0.5f;
    }
    if (self->velocityV != 0.0f) {
        progress += self->cursor.v / self->wrapV * 0.5f;
    } else {
        progress += 0.5f;
    }
    return progress;
}

// Changes the scroll's speed: scales of the velocities it was loaded with.
void SetScrollScale(ScrollAnimator* self, f32 scaleU, f32 scaleV)
{
    self->scaleU = scaleU;
    self->scaleV = scaleV;
}

void LoadCircleAnimator(CircleAnimator* self, const AnimatorParams* params)
{
    LoadMaterialAnimator(self, params);
    self->angularSpeed = params->angularSpeed;
    self->radius = params->radius;
    self->centerU = params->centerU;
    self->centerV = params->centerV;
    self->cursor.flags = (self->cursor.flags & ~MATERIAL_CURSOR_FRAMES) | MATERIAL_CURSOR_COORDS;
}

void StepCircleAnimator(CircleAnimator* self, f32 dt)
{
    if (self->cursor.material) {
        f32 u;
        f32 v;
        f32 angle = WrapAngle(g_gameClock.time * self->angularSpeed);
        ComputeSinCos(angle, &u, &v);
        u = u * self->radius + self->centerU;
        v = v * self->radius + self->centerV;
        SetCursorCoords(&self->cursor, u, v);
    }
}

f32 GetCircleProgress(CircleAnimator* self)
{
    f32 angle = WrapModulo(g_gameClock.time * self->angularSpeed, TWO_PI);
    return angle * (1.0f / TWO_PI);
}

void LoadEyeAnimator(EyeAnimator* self, const AnimatorParams* params)
{
    LoadMaterialAnimator(self, params);
    self->uOrigin = params->uOrigin;
    self->vOrigin = params->vOrigin;
    self->uMin = params->uLow - params->uOrigin;
    self->uMax = params->uHigh - params->uOrigin;
    self->vMin = params->vLow - params->vOrigin;
    self->vMax = params->vHigh - params->vOrigin;
    self->cursor.flags = (self->cursor.flags & ~MATERIAL_CURSOR_FRAMES) | MATERIAL_CURSOR_COORDS;
}

// The getOutputs method of an eye: the strip's points are kept in the animator.
void GetEyeStripOutputs(EyeAnimator* self, StripOutputs* outputs)
{
    outputs->count = &self->count;
    outputs->points = &self->points;
    outputs->coords = &self->coords;
}

// Copies a three-float vector.
void CopyVec3(Vec3* dst, Vec3* src)
{
    dst->x = src->x;
    dst->y = src->y;
    dst->z = src->z;
}

// Copies a two-float point.
void CopyVec2(Point2* dst, Point2* src)
{
    dst->x = src->x;
    dst->y = src->y;
}

// Drops the first of three entries: the other two move down.
template <class T>
static inline void DropFirst(T* window)
{
    MoveMemory(window, window + 1, 2 * sizeof(T));
}

// Turns an eye toward its object's gaze target: moves the cursor to the texture coordinates of the point where the
// segment from the gaze target to the eye's center crosses the eye's strip, flipped, offset and clamped.
// Bug: with no triangle crossed the coordinates are never set.
void AimEyeAnimator(EyeAnimator* self, PlacedObject* obj, ModelPartRequest* drawn)
{
    if (!self->cursor.material || drawn->callback != DrawModelPart) {
        return;
    }
    Vec4 segmentStart;
    Vec4 segmentEnd;
    Vec4 tri[3];
    Point2 uv[3];
    Vec4 edge[3];
    f32 hitU;
    f32 hitV;
    // The segment's ends, in the object's frame.
    TransformObject* gazeTarget = (TransformObject*)obj->linkRecord->gazeTarget;
    TransformPointBetweenFrames(gazeTarget->parent, obj, &gazeTarget->pos, &segmentStart);
    TransformObject* eyeCenter = (TransformObject*)obj->linkRecord->eyeCenter;
    TransformPointBetweenFrames(eyeCenter->parent, obj, &eyeCenter->pos, &segmentEnd);
    // Walk the strip's triangles, each made of the last three points, until one is crossed.
    CopyVec3((Vec3*)&tri[1], (Vec3*)&self->points[0]);
    CopyVec3((Vec3*)&tri[2], (Vec3*)&self->points[1]);
    CopyVec2(&uv[1], (Point2*)&self->coords[0]);
    CopyVec2(&uv[2], (Point2*)&self->coords[1]);
    for (s32 i = 2; i < self->count; i++) {
        s32* corners;
        s32* opposite;
        if (i & 1) {
            corners = g_stripCornersOdd;
            opposite = g_stripOppositeCornerOdd;
        } else {
            corners = g_stripCornersEven;
            opposite = g_stripOppositeCornerEven;
        }
        DropFirst(tri);
        DropFirst(uv);
        CopyVec3((Vec3*)&tri[2], (Vec3*)&self->points[i]);
        CopyVec2(&uv[2], (Point2*)&self->coords[i]);
        StripPoint* point = &self->points[i];
        if (point->flags & STRIP_POINT_FLAG_NO_TRIANGLE) {
            continue;
        }
        // The triangle's plane; skip it when both ends lie on the same side.
        Vec4 normal;
        Vec4 crossing;
        s32 j;
        for (j = 0; j < 3; j++) {
            Vu0::Q(edge[j]) = Vu0::Sub(Vu0::Q(tri[corners[(j + 1) % 3]]), Vu0::Q(tri[corners[j]]));
        }
        Vu0::Vec e0 = Vu0::Vec::Of(edge[0]);
        Vu0::Vec e2 = Vu0::Vec::Of(edge[2]);
        Vu0::Vec c;
        {
            Vec4 minusOne;
            Vu0::Q(minusOne) = Vu0::FromFloat(-1.0f);
            c = Vu0::Cross(e0, Vu0::MulX(e2, Vu0::Vec::Of(minusOne)));
        }
        Vu0::Q(normal) = Vu0::DivX(c, Vu0::Length(c)).q;
        f32 d0 = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Vec::Of(normal), Vu0::Vec::Of(tri[0])));
        f32 dEnd = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Vec::Of(normal), Vu0::Vec::Of(segmentEnd))) - d0;
        f32 dStart = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Vec::Of(normal), Vu0::Vec::Of(segmentStart))) - d0;
        if ((dEnd >= 0.0f && dStart >= 0.0f) || (dEnd < 0.0f && dStart < 0.0f)) {
            continue;
        }
        // Where the segment crosses the plane, and that point's strip coordinates from its
        // distances to the edges; it is inside when it is behind all three.
        f32 fraction = dEnd / (dEnd - dStart);
        Vu0::Q(crossing) = Vu0::Add(Vu0::MulX(Vu0::Vec::Of(segmentEnd), Vu0::Vec::Scalar(1.0f - fraction)),
                                    Vu0::MulX(Vu0::Vec::Of(segmentStart), Vu0::Vec::Scalar(fraction))).q;
        f32 sumU = 0.0f;
        f32 sumV = 0.0f;
        for (j = 0; j < 3; j++) {
            Vec4 edgeNormal;
            Vu0::Q(edgeNormal) = Vu0::Normalize(Vu0::Cross(Vu0::Vec::Of(edge[j]), Vu0::Vec::Of(normal))).q;
            f32 dEdge = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(edgeNormal), Vu0::Vec::Of(tri[corners[j]])));
            f32 dCrossing = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(edgeNormal), Vu0::Vec::Of(crossing))) - dEdge;
            if (dCrossing > 0.0f) {
                break;
            }
            // The share of the opposite corner: the crossing's distance to this edge over the corner's.
            f32 weight = dCrossing / (Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(edgeNormal),
                                                            Vu0::Vec::Of(tri[opposite[j]]))) - dEdge);
            sumU += weight * uv[opposite[j]].x;
            sumV += weight * uv[opposite[j]].y;
        }
        if (j >= 3) {
            hitU = sumU;
            hitV = sumV;
            break;
        }
    }
    // Bug: the eased values are dropped, so the cursor jumps to its new place.
    RampProfileHead ramp = { 1.0f, 0.1f, 0.1f };
    f32 flippedU = 1.0f - hitU;
    f32 flippedV = 1.0f - hitV;
    f32 cursorU = ClampBetween(flippedU - self->uOrigin, self->uMin, self->uMax);
    f32 cursorV = ClampBetween(flippedV - self->vOrigin, self->vMin, self->vMax);
    ApproachValueWithRamp(self->cursor.u, cursorU, g_gameClock.dt, &ramp, NULL);
    ApproachValueWithRamp(self->cursor.v, cursorV, g_gameClock.dt, &ramp, NULL);
    SetCursorCoords(&self->cursor, cursorU, cursorV);
}
