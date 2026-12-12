// SPDX-License-Identifier: CC0-1.0
// The path-speed collider (class 0x24, under 0x21), 0x182470 to 0x182C18 (its .data from
// 0x264230): its set-up, start, update and per-frame motion, and BuildPathSpeedProfile, the
// travel-time table its motion steps through. Its end is base_object.cpp's proved start; its
// start is not proved by the binary, only by the change of role from mode_walker.cpp's turret van
// (class 0x1A) and its sprite element: none of these functions reads the other side's .data,
// which follows the code's order (this file's from g_pathSpeedColliderLinks, its link table), and neither
// side has .rodata here, so the cut could lie from 0x1821B0 to 0x182470. The name is ours,
// after its role.
#include "common.h"
#include "hit_kind.h"
#include "vu0.h"
#include "list_iter.h"
#include "screen_element.h"
#include "switched_collider.h"
#include "path_curve_object.h"
#include "cone_volume.h"
#include "world.h"
#include "masked_collider.h"
#include "object_link.h"
#include "message_body.h"
#include "shapes.h"
#include "game_progress.h"
#include "globals.h"
#include "script_value.h"
#include "fpu.h"
#include "collider.h"
#include "state_walker.h"
#include "asm_func.h"
#include "transform_object.h"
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
#include "functions/switched_collider.h"
#include "functions/math_helpers.h"
#include "functions/zone_collider.h"
#include "functions/pose_source.h"

// The state walker's keys: the start of the run, and the near end.
#define PATH_SPEED_KEY_START 0x36E
#define PATH_SPEED_KEY_NEAR_END 0x36F
// The level where the object's hit burns instead of knocking back: LEVEL_KEY(5, 5), A Temporary
// Truce, episode 5's fifth job (pause_menu.cpp places Burning Rubber at 2 and Bentley Comes
// Through at 4, as the jobs' order does).
#define PATH_SPEED_BURN_LEVEL 0x505
// The kind of the curve's keys: 4, a Hermite segment (anything but SCALAR_KEY_HOLD); the byte
// before it is 4 too.
#define PATH_SPEED_KEY_KIND 4
// The curve table's key storage, 0xC00 bytes (up to 128 keys).
#define PATH_SPEED_CURVE_BYTES 0xC00

// The file's .data, 0x264230 to 0x264260.
ObjectLink g_pathSpeedColliderLinks[2] = { { 0, 0x36B, 0x6C4 }, { 0x20, 0x36C, 0x6EC } };
f32 g_pathSpeedColliderNearEndTime = 2.5f;
f32 g_pathSpeedColliderHitRange = 300.0f;
RampProfile g_pathSpeedColliderRotationRamp = { 20.0f, 0.0f, 0.5f, 0.0f };

// Initializes a path-speed collider (class slot 0): the player-flagged collider's defaults, then
// a run of 10 seconds at time scale 1 and the speed ramp toward the path's end (top speed 1000,
// end speed 0, ramp time 0.5, top acceleration 3000).
void InitPathSpeedCollider(PathSpeedCollider* self)
{
    InitPlayerFlaggedCollider(self);
    self->travelDuration = 10.0f;
    self->timeScale = 1.0f;
    self->ramp.maxAccel = 3000.0f;
    self->ramp.maxSpeed = 1000.0f;
    self->ramp.endSpeed = 0.0f;
    self->ramp.rampTime = 0.5f;
}

// Starts a path-speed collider: starts it as a masked collider, resolves its links, creates its
// state walker and the curve table (an empty Hermite scalar curve with room for its keys) that
// BuildPathSpeedProfile fills.
void StartPathSpeedCollider(PathSpeedCollider* self)
{
    StartMaskedCollider(self);
    ResolveObjectLinks(self, 2, g_pathSpeedColliderLinks);
    self->walker = (StateWalker*)CreateStateWalker(self->stateGraph, self, PATH_SPEED_KEY_START, 0);
    HermiteScalarCurve* curve = (HermiteScalarCurve*)CreateScalarCurve(0);
    self->curveTable = curve;
    curve->count = 0;
    self->curveTable->keys = (HermiteScalarKey*)AllocateFrontMemory(PATH_SPEED_CURVE_BYTES);
}

// Per-frame update of the path-speed object: advances its travel time by timeScale (kept between 0
// and travelDuration); when the run is over, or when the walker is at the near-end key and the
// player is within g_pathSpeedColliderHitRange, it hits the player, notifies its message target,
// leaves its parent and raises script event 2; near the end it sends its walker to the near-end key.
void UpdatePathSpeedCollider(PathSpeedCollider* self, f32 dt)
{
    SwitchedCollider* target;
    HitRequest hit;
    s32 key;
    UpdateMaskedCollider(self, dt);
    if (self->curveTable != 0) {
        // The active switched collider, or for a turret the object it stands for.
        target = (SwitchedCollider*)GetActiveSwitchedCollider();
        if (IsObjectOfKind(target, CLASS_TURRET) != 0) {
            target = ((Turret*)target)->target;
        }
        // Advance the travel time, kept between 0 and the duration.
        f32 time = self->travelTime + dt * self->timeScale;
        f32 limit = self->travelDuration;
        if (time < 0.0f) {
            time = 0.0f;
        } else if (limit < time) {
            time = limit;
        }
        self->travelTime = time;
        // The walker's key: where it is going, or where it is.
        GetStateWalkerTargetKey(self->walker, &key);
        if (key == -1) {
            GetStateWalkerCurrentKey(self->walker, &key);
        }
        s32 done = 0;
        if (key == PATH_SPEED_KEY_NEAR_END && target != 0 &&
            Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(target->worldPos)))) < g_pathSpeedColliderHitRange) {
            done = 1;
        } else if (self->travelTime >= self->travelDuration) {
            done = 1;
        }
        // Done: hit the player (a burn in A Temporary Truce, else a knockback), tell the message
        // target, leave and raise event 2.
        if (done) {
            InitHitRequest(&hit, LEVEL_KEY(g_saveData->episodeIndex, g_saveData->levelIndex) == PATH_SPEED_BURN_LEVEL ? HIT_KIND_BURN : HIT_KIND_KNOCKBACK, self);
            target->desc05()->applyHit(target, &hit);
            SendEmptyMessage(self->messageTarget);
            self->desc->removeFromParent(self);
            TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, 0);
            return;
        }
        // Close to the end: send the walker to the near-end key.
        if (self->walker != 0 && self->travelDuration - self->travelTime < g_pathSpeedColliderNearEndTime) {
            SetStateWalkerTarget(self->walker, PATH_SPEED_KEY_NEAR_END);
        }
    }
    ResetRootRestFrames(self);
}

// Moves the path-speed object (its class's move slot, each frame) to the point and velocity its
// curve table gives for the current travel time, turns it toward the velocity (with the
// acceleration relative to gravity as its up hint) through a rotation ramp, moves its placed
// children, and lets the class rebuild its frame unless skipRecompute is set.
void MovePathSpeedCollider(PathSpeedCollider* self, s32 skipRecompute, f32 dt)
{
    if (self->curveTable != 0) {
        Vec4 pos;
        Vec4 dir;
        Vec4 vel;
        Vec4 upHint;
        Mat3 basis;
        f32 distance, speed;
        // The distance along the path and the speed at the travel time, as a point and a
        // velocity in the world.
        self->curveTable->vt->eval(self->curveTable, self, self->travelTime, self->timeScale, 0, &distance, &speed);
        PathCurve* curve = self->path->curve;
        void (*sample)(PathCurve*, f32, Vec4*, Vec4*) = curve->vt->sampleAtLength;
        if (sample) {
            sample(curve, distance, &pos, &dir);
        }
        u128 speedVector = Vu0::FromFloatAt(speed);
        Vu0::Q(vel) = Vu0::MulX(Vu0::Q(dir), speedVector);
        PlacedObject* pathParent = (PlacedObject*)self->path->parent;
        Vu0::Set(upHint, speedVector);
        TransformStateToAncestorFrame(pathParent, 0, &pos, 0, &vel, 0);
        // Face the velocity, banked by the acceleration against gravity.
        Vu0::Set(upHint, Vu0::MulXSum(Vu0::Q(self->gravity), Vu0::Scalar(-1.0f),
                                      Vu0::Sub(Vu0::Q(vel), Vu0::Q(self->velocity)), Vu0::Scalar(1.0f / dt)));
        BuildBasisFromXAndZHint(&vel, &upHint, &basis);
        self->pos = pos;
        self->velocity = vel;
        ApproachRotationWithRamp(&self->rot, &basis, &g_pathSpeedColliderRotationRamp, dt, &self->rot, &self->angularVelocity);
    }
    // Move the placed children with it, then let the class rebuild the frame.
    ScopedListFrame frame(&self->children);
    void* head = *(void**)&self->children;
    frame.cursor = (void*)((s32)head + frame.next_off);
    BaseObject* child = (BaseObject*)head;
    while (child != 0) {
        if (child->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
            child->desc->move(child, dt, 1);
        }
        void* next = *(void**)frame.cursor;
        frame.cursor = (void*)((s32)next + frame.next_off);
        child = (BaseObject*)next;
    }
    if (skipRecompute == 0) {
        void (*recompute)(BaseObject*) = self->desc->recomputeFrame;
        if (recompute != 0) {
            recompute(self);
        }
    }
}

// Builds the speed table for running a path curve in a set time: at each curve node the speed
// is limited by sqrt(maxAccel / chord), the chord between the points half a unit either side of
// the node, and by a ramp toward the end; the times to each node are accumulated and the table is
// rescaled so the whole path takes the duration. Restarts the run at time 0 and the walker at its
// start key.
void BuildPathSpeedProfile(PathSpeedCollider* self, PathCurveObject* path, f32 duration)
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
    HermiteScalarKey* keys = self->curveTable->keys;
    self->curveTable->count = nodeCount;
    f32* speeds = (f32*)AllocateBackMemory(nodeCount * sizeof(f32));
    // At each node, the limit sqrt(maxAccel / chord) (the chord across the node is 1 on a
    // straight run and shorter in a bend), and no more than a ramp toward the end allows.
    for (i = 0; i < nodeCount; i++) {
        if (curve->vt->sampleAtLength != 0) {
            curve->vt->sampleAtLength(curve, curve->lengths[i] - 0.5f, 0, &before);
            if (curve->vt->sampleAtLength != 0) {
                curve->vt->sampleAtLength(curve, curve->lengths[i] + 0.5f, 0, &after);
            }
        }
        f32 chord = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(before), Vu0::Q(after))));
        speeds[i] = Fpu::Sqrt(self->ramp.maxAccel / chord);
        ApproachValueWithRamp(curve->lengths[i], totalLength + 100.0f, 0.0f, &self->ramp, &rampSpeed);
        speeds[i] = rampSpeed <? speeds[i];
    }
    // A key per node: the time to reach it at those speeds (trapezoids: distance over the mean
    // speed), its distance, and the speed as its slope.
    HermiteScalarKey* key;
    for (i = 0; i < nodeCount; i++) {
        key = &keys[i];
        key->value = curve->lengths[i];
        if (i == 0) {
            key->time = 0.0f;
        } else {
            key->time = key[-1].time + (key->value - key[-1].value) * 2.0f / (speeds[i] + speeds[i - 1]);
        }
        key->inKind = PATH_SPEED_KEY_KIND;
        key->inSlope = speeds[i];
    }
    // Rescale the times so that the whole path takes the duration (the slopes scale inversely).
    f32 scale = duration / key->time;
    for (i = 0; i < nodeCount; i++) {
        key = &keys[i];
        key->time = key->time * scale;
        key->inSlope = key->inSlope / scale;
    }
    // The slope out of each key equals the slope into it.
    for (i = 0; i < nodeCount; i++) {
        key = &keys[i];
        key->outKind = PATH_SPEED_KEY_KIND;
        key->outSlope = key->inSlope;
    }
    self->travelTime = 0.0f;
    TeleportStateWalker(self->walker, PATH_SPEED_KEY_START);
    PopBackMemoryMark();
}
