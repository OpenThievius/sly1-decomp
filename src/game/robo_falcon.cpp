// SPDX-License-Identifier: CC0-1.0
// The robo-falcon that flies a path and dives at Sly (RoboFalcon, breakable.h).
#include "common.h"
#include "hit_kind.h"
#include "vu0.h"
#include "list_iter.h"
#include "controllable.h"
#include "path_curve_object.h"
#include "breakable.h"
#include "object_link.h"
#include "game_progress.h"
#include "fpu.h"
#include "collider.h"
#include "ramp_profile.h"
#include "path_curve.h"
#include "list_walk.h"
#include "anim_curve.h"
#include "class_id.h"
#include "functions/base_object.h"
#include "functions/effect_spawner.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/explosive_hat.h"
#include "functions/placed_object.h"
#include "functions/state_walker.h"
#include "functions/controllable.h"
#include "functions/math_helpers.h"
#include "functions/switch.h"
#include "functions/pose_source.h"
#include "functions/game_progress.h"
#include "scalar_math.h"
#include "level_data_ids.h"
#include "state_walker.h"

ObjectLink g_roboFalconLinks[] = {
    { 0, ROBO_FALCON_GRAPH_ID, offsetof(RoboFalcon, stateGraph) },
    { OBJECT_LINK_SEARCH_UNATTACHED, ROBO_FALCON_IMPACT_EFFECT_ID, offsetof(RoboFalcon, impactEffect) },
};
// How long before its end the run turns into a dive.
f32 g_roboFalconNearEndTime = 2.5f;
f32 g_roboFalconHitRange = 300.0f;
RampProfile g_roboFalconRotationRamp = { 20.0f, 0.0f, 0.5f, 0.0f };

// How many keys its distance curve has room for, one for each node of its path.
#define ROBO_FALCON_KEY_CAPACITY 128

void InitRoboFalcon(RoboFalcon* self)
{
    InitStrikeBreakable(self);
    self->travelDuration = 10.0f;
    self->timeScale = 1.0f;
    self->ramp.maxAccel = 3000.0f;
    self->ramp.ramp.maxSpeed = 1000.0f;
    self->ramp.ramp.endSpeed = 0.0f;
    self->ramp.ramp.rampTime = 0.5f;
}

void StartRoboFalcon(RoboFalcon* self)
{
    StartBreakable(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_roboFalconLinks), g_roboFalconLinks);
    self->walker = CreateStateWalker(self->stateGraph, self, ROBO_FALCON_KEY_START, 0);
    self->distanceCurve = (HermiteScalarCurve*)CreateScalarCurve(SCALAR_CURVE_KIND_HERMITE);
    self->distanceCurve->count = 0;
    self->distanceCurve->keys = (HermiteScalarKey*)AllocateFrontMemory(ROBO_FALCON_KEY_CAPACITY * sizeof(HermiteScalarKey));
}

// Flies on along the path. Once it is near Sly in its dive, or at the path's end, it hits him and is gone.
void UpdateRoboFalcon(RoboFalcon* self, f32 dt)
{
    Controllable* target;
    HitRequest hit;
    s32 key;
    UpdateBreakable(self, dt);
    if (self->distanceCurve) {
        // It dives at Sly, not at the turret he fires from.
        target = GetActiveControllable();
        if (IsObjectOfKind(target, CLASS_TURRET)) {
            target = ((Turret*)target)->covered;
        }
        self->travelTime = ClampBetween(self->travelTime + dt * self->timeScale, 0.0f, self->travelDuration);
        GetStateWalkerTargetKey(self->walker, &key);
        if (key == STATE_WALKER_KEY_NONE) {
            GetStateWalkerCurrentKey(self->walker, &key);
        }
        s32 done = 0;
        if (key == ROBO_FALCON_KEY_NEAR_END && target &&
            Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(target->worldPos)))) < g_roboFalconHitRange) {
            done = 1;
        } else if (self->travelTime >= self->travelDuration) {
            done = 1;
        }
        if (done) {
            InitHitRequest(&hit,
                           LEVEL_ID(g_saveData->episodeIndex, g_saveData->levelIndex) == LEVEL_A_TEMPORARY_TRUCE
                               ? HIT_KIND_BURN
                               : HIT_KIND_KNOCKBACK,
                           self);
            // Bug: the target may be null, which only the range test above allows for. IsObjectOfKind above reads
            // through a null active controllable, and at the path's end so does this call through a null target.
            target->descriptor()->applyHit(target, &hit);
            TriggerEffect(self->impactEffect);
            self->desc->removeFromParent(self);
            TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
            return;
        }
        if (self->walker && self->travelDuration - self->travelTime < g_roboFalconNearEndTime) {
            SetStateWalkerTarget(self->walker, ROBO_FALCON_KEY_NEAR_END);
        }
    }
    ResetRootRestFrames(self);
}

// Moves the falcon to its place on the path, facing along it and banked into its turns.
void MoveRoboFalcon(RoboFalcon* self, f32 dt, s32 parentMoved)
{
    if (self->distanceCurve) {
        Vec4 pos;
        Vec4 dir;
        Vec4 vel;
        Vec4 upHint;
        Mat3 basis;
        f32 distance;
        f32 speed;
        self->distanceCurve->vt->evaluate(self->distanceCurve, self, self->travelTime, self->timeScale, 0,
                                          &distance, &speed);
        PathCurve* curve = self->path->curve;
        if (curve->vt->sampleAtLength) {
            curve->vt->sampleAtLength(curve, distance, &pos, &dir);
        }
        u128 speedVector = Vu0::LoadX(speed);
        Vu0::Q(vel) = Vu0::MulX(Vu0::Q(dir), speedVector);
        PlacedObject* pathParent = self->path->parent;
        Vu0::Set(upHint, speedVector);
        TransformStateToAncestorFrame(pathParent, NULL, &pos, NULL, &vel, NULL);
        Vu0::Set(upHint, Vu0::MulXSum(Vu0::Q(self->gravity), Vu0::Scalar(-1.0f),
                                      Vu0::Sub(Vu0::Q(vel), Vu0::Q(self->velocity)), Vu0::Scalar(1.0f / dt)));
        BuildBasisFromXAndZHint(&vel, &upHint, &basis);
        self->pos = pos;
        self->velocity = vel;
        ApproachRotationWithRamp(&self->rot, &basis, &g_roboFalconRotationRamp.ramp, dt, &self->rot, &self->spin);
    }
    ListWalk children(&self->children);
    PlacedObject* child = (PlacedObject*)children.First();
    while (child) {
        if (child->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
            child->descriptor()->move(child, dt, 1);
        }
        child = (PlacedObject*)children.Next();
    }
    if (parentMoved == 0 && self->desc->recomputeFrame) {
        self->desc->recomputeFrame(self);
    }
}

// Sends the falcon along a path in the given time: slower where the path bends and, by its ramp, toward
// the end.
void SetRoboFalconPath(RoboFalcon* self, PathCurveObject* path, f32 duration)
{
    Vec4 before;
    Vec4 after;
    f32 rampSpeed;
    s32 i;
    PushBackMemoryMark();
    self->path = path;
    self->travelDuration = duration;
    PathCurve* curve = path->curve;
    f32 totalLength = curve->vt->endLength(curve);
    s32 nodeCount = curve->count;
    HermiteScalarKey* keys = self->distanceCurve->keys;
    self->distanceCurve->count = nodeCount;
    f32* speeds = (f32*)AllocateBackMemory(nodeCount * sizeof(f32));
    // before and after are the path's directions to each side of the node, so that their difference is
    // how sharply it bends there.
    for (i = 0; i < nodeCount; i++) {
        if (curve->vt->sampleAtLength) {
            curve->vt->sampleAtLength(curve, curve->lengths[i] - 0.5f, NULL, &before);
            if (curve->vt->sampleAtLength) {
                curve->vt->sampleAtLength(curve, curve->lengths[i] + 0.5f, NULL, &after);
            }
        }
        f32 bend = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(before), Vu0::Q(after))));
        speeds[i] = Fpu::Sqrt(self->ramp.maxAccel / bend);
        ApproachValueWithRamp(curve->lengths[i], totalLength + 100.0f, 0.0f, &self->ramp.ramp, &rampSpeed);
        speeds[i] = MinF(rampSpeed, speeds[i]);
    }
    HermiteScalarKey* key;
    for (i = 0; i < nodeCount; i++) {
        key = &keys[i];
        key->value = curve->lengths[i];
        if (i == 0) {
            key->time = 0.0f;
        } else {
            key->time = key[-1].time + (key->value - key[-1].value) * 2.0f / (speeds[i] + speeds[i - 1]);
        }
        key->inTangentType = SCALAR_KEY_TANGENT_SMOOTH;
        key->inSlope = speeds[i];
    }
    // Scale the time the run takes at those speeds to the duration.
    f32 scale = duration / key->time;
    for (i = 0; i < nodeCount; i++) {
        key = &keys[i];
        key->time *= scale;
        key->inSlope /= scale;
    }
    for (i = 0; i < nodeCount; i++) {
        key = &keys[i];
        key->outTangentType = SCALAR_KEY_TANGENT_SMOOTH;
        key->outSlope = key->inSlope;
    }
    self->travelTime = 0.0f;
    TeleportStateWalker(self->walker, ROBO_FALCON_KEY_START);
    PopBackMemoryMark();
}
