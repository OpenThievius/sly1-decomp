// SPDX-License-Identifier: CC0-1.0
// The path-speed collider (class 0x24, under 0x21), 0x182470 to 0x182C18 (its .data from
// 0x264230): its set-up, start, update and per-frame motion, and BuildPathSpeedProfile, the
// travel-time table its motion steps through. Its end is base_object.cpp's proved start; its
// start is not proved by retail, only by the change of role from mode_walker.cpp's mode walker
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
#include "functions/path_follower.h"
#include "functions/placed_object.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/warp_menu.h"
#include "functions/zone_collider.h"
#include "functions/pose_source.h"

// The state walker's keys: the start of the run, and the near end.
#define PATH_SPEED_KEY_START 0x36E
#define PATH_SPEED_KEY_NEAR_END 0x36F
// The level (episode << 8 | level) where the object's hit burns instead of knocking back.
#define PATH_SPEED_BURN_LEVEL 0x505
// The kind of the curve's keys: 4, a Hermite segment (anything but WEIGHT_KEY_HOLD); the byte
// before it is 4 too.
#define PATH_SPEED_KEY_KIND 4
// The curve table's key storage, 0xC00 bytes (up to 128 keys).
#define PATH_SPEED_CURVE_BYTES 0xC00

// The file's .data, 0x264230 to 0x264260, in retail's order.
ObjectLink g_pathSpeedColliderLinks[2] = { { 0, 0x36B, 0x6C4 }, { 0x20, 0x36C, 0x6EC } };
f32 g_pathSpeedColliderNearEndLevel = 2.5f;
f32 g_pathSpeedColliderHitRange = 300.0f;
f32 g_pathSpeedColliderRotationRamp[4] = { 20.0f, 0.0f, 0.5f, 0.0f };

// Initialises a path-speed collider (class slot 0): the player-flagged collider's defaults, then
// its level limit 10, level rate 1 and the speed ramp toward the path's end (top speed 1000, end
// speed 0, ramp time 0.5, top acceleration 3000).
void InitPathSpeedCollider(PathSpeedCollider* self)
{
    InitPlayerFlaggedCollider(self);
    self->levelLimit = 10.0f;
    self->levelRate = 1.0f;
    self->rampMaxAccel = 3000.0f;
    self->rampMaxSpeed = 1000.0f;
    self->rampEndSpeed = 0;
    self->rampTime = 0.5f;
}

// Starts a path-speed collider: starts it as a masked collider, resolves its links, creates its
// state walker and the curve table (an empty Hermite weight curve with room for its keys) that
// BuildPathSpeedProfile fills.
void StartPathSpeedCollider(PathSpeedCollider* self)
{
    StartMaskedCollider(self);
    ResolveObjectLinks(self, 2, g_pathSpeedColliderLinks);
    self->walker = (StateWalker*)CreateStateWalker((StateGraph*)self->stateGraph, self, PATH_SPEED_KEY_START, 0);
    TangentWeightCurve* curve = (TangentWeightCurve*)CreateWeightCurve(0);
    self->curveTable = curve;
    curve->count = 0;
    self->curveTable->keys = (TangentWeightKey*)AllocateFrontMemory(PATH_SPEED_CURVE_BYTES);
}

// Per-frame update of the path-speed object: advances its level by levelRate (kept between 0 and
// levelLimit); when it reaches the limit, or when the walker is at the near end and the player is
// within g_pathSpeedColliderHitRange, it hits the player, notifies its message target, leaves its
// parent and raises script event 2; near the end it sends its state walker to the near-end key.
void UpdatePathSpeedCollider(PathSpeedCollider* self, f32 dt)
{
    SwitchedCollider* target;
    u8 hit[0x10];
    s32 key;
    UpdateMaskedCollider(self, dt);
    if (self->curveTable != 0) {
        // The player, or the object the player's collider stands for.
        target = (SwitchedCollider*)GetActiveSwitchedCollider();
        if (IsObjectOfKind(target, CLASS_PLAYER_LINKED_COLLIDER) != 0) {
            target = (SwitchedCollider*)((PlayerLinkedCollider*)target)->target;
        }
        // Advance the level, kept between 0 and the limit.
        f32 level = self->level + dt * self->levelRate;
        f32 limit = self->levelLimit;
        if (level < 0.0f) {
            level = 0.0f;
        } else if (limit < level) {
            level = limit;
        }
        self->level = level;
        // The walker's key: where it is going, or where it is.
        GetStateWalkerTargetKey(self->walker, &key);
        if (key == -1) {
            GetStateWalkerCurrentKey(self->walker, &key);
        }
        s32 done = 0;
        if (key == PATH_SPEED_KEY_NEAR_END && target != 0 &&
            Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(target->worldPos)))) < g_pathSpeedColliderHitRange) {
            done = 1;
        } else if (self->level >= self->levelLimit) {
            done = 1;
        }
        // Done: hit the player (a burn in one level, else a knockback), tell the message target,
        // leave and raise event 2.
        if (done) {
            InitHitRequest((HitRequest*)hit, LEVEL_KEY(g_saveData->episodeIndex, g_saveData->levelIndex) == PATH_SPEED_BURN_LEVEL ? HIT_KIND_BURN : HIT_KIND_KNOCKBACK, self);
            target->desc05()->applyHit(target, hit);
            SendEmptyMessage((MemberObject*)self->messageTarget);
            self->desc->removeFromParent(self);
            TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, 0);
            return;
        }
        // Close to the end: send the walker to the near-end key.
        if (self->walker != 0 && self->levelLimit - self->level < g_pathSpeedColliderNearEndLevel) {
            SetStateWalkerTarget(self->walker, PATH_SPEED_KEY_NEAR_END);
        }
    }
    ClearRootTries(self);
}

// Moves the path-speed object (its class's move slot, each frame) to the point and velocity its
// curve table gives for the current level, turns it toward the velocity (with the acceleration
// relative to gravity as its up hint) through a rotation ramp, moves its placed children, and
// lets the class rebuild its frame unless skipRecompute is set.
void MovePathSpeedCollider(PathSpeedCollider* self, s32 skipRecompute, f32 dt)
{
    if (self->curveTable != 0) {
        Vec4 pos;
        Vec4 dir;
        Vec4 vel;
        Vec4 upHint;
        Mat3 basis;
        f32 distance, speed;
        // The distance along the path and the speed for the current level, as a point and a
        // velocity in the world.
        self->curveTable->vt->eval(self->curveTable, self, self->level, self->levelRate, 0, &distance, &speed);
        PathCurve* curve = ((PathCurveObject*)self->path)->curve;
        void (*sample)(PathCurve*, f32, Vec4*, Vec4*) = curve->vt->sampleAtLength;
        if (sample) {
            sample(curve, distance, &pos, &dir);
        }
        u128 speedVector = Vu0::FromFloatAt(speed);
        Vu0::Q(vel) = Vu0::MulX(Vu0::Q(dir), speedVector);
        void* pathParent = ((PathCurveObject*)self->path)->parent;
        Vu0::Set(upHint, speedVector);
        TransformStateToAncestorFrame((PlacedObject*)pathParent, 0, &pos, 0, &vel, 0);
        // Face the velocity, banked by the acceleration against gravity.
        Vu0::Set(upHint, Vu0::MulXSum(Vu0::Q(self->gravity), Vu0::Scalar(-1.0f),
                                      Vu0::Sub(Vu0::Q(vel), Vu0::Q(self->velocity)), Vu0::Scalar(1.0f / dt)));
        BuildBasisFromXAndZHint(&vel, &upHint, &basis);
        self->pos = pos;
        self->velocity = vel;
        ApproachRotationWithRamp(&self->rot, &basis, (RampProfile*)g_pathSpeedColliderRotationRamp, dt, &self->rot, &self->angularVelocity);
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

// Builds the speed table for travelling a path curve in a set time: at each curve node the speed
// is limited by the curve's sharpness (from points half a unit either side) and by a ramp toward
// the end; the times to each node are accumulated and the table is rescaled so the whole path
// takes the level range 0 to levelLimit (the given duration). Restarts the level at 0 and the
// walker at its start key.
void BuildPathSpeedProfile(PathSpeedCollider* self, PathCurveObject* path, f32 duration)
{
    Vec4 before;
    Vec4 after;
    f32 rampSpeed;
    s32 i;
    PushBackMemoryMark();
    self->path = path;
    self->levelLimit = duration;
    PathCurve* curve = path->curve;
    f32 totalLength = curve->vt->endLength(curve);
    s32 nodeCount = curve->count;
    TangentWeightKey* keys = self->curveTable->keys;
    self->curveTable->count = nodeCount;
    f32* speeds = (f32*)AllocateBackMemory(nodeCount << 2);
    // At each node, the top speed the curve's bend allows (sharper is slower: a chord across the
    // node shortens), and no more than a ramp toward the end allows.
    for (i = 0; i < nodeCount; i++) {
        if (curve->vt->sampleAtLength != 0) {
            curve->vt->sampleAtLength(curve, curve->lengths[i] - 0.5f, 0, &before);
            if (curve->vt->sampleAtLength != 0) {
                curve->vt->sampleAtLength(curve, curve->lengths[i] + 0.5f, 0, &after);
            }
        }
        f32 chord = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(before), Vu0::Q(after))));
        speeds[i] = Fpu::Sqrt(self->rampMaxAccel / chord);
        ApproachValueWithRamp(curve->lengths[i], totalLength + 100.0f, 0.0f, (RampProfile*)&self->rampMaxSpeed, &rampSpeed);
        speeds[i] = rampSpeed <? speeds[i];
    }
    // A key per node: the time to reach it at those speeds (trapezoids: distance over the mean
    // speed), its distance, and the speed as its slope.
    TangentWeightKey* key;
    for (i = 0; i < nodeCount; i++) {
        key = &keys[i];
        key->value = curve->lengths[i];
        if (i == 0) {
            key->time = 0.0f;
        } else {
            key->time = key[-1].time + (key->value - key[-1].value) * 2.0f / (speeds[i] + speeds[i - 1]);
        }
        key->c = PATH_SPEED_KEY_KIND;
        key->d = speeds[i];
    }
    // Rescale the times so that the whole path takes the duration (the slopes scale inversely).
    f32 scale = duration / key->time;
    for (i = 0; i < nodeCount; i++) {
        key = &keys[i];
        key->time = key->time * scale;
        key->d = key->d / scale;
    }
    // The slope out of each key equals the slope into it.
    for (i = 0; i < nodeCount; i++) {
        key = &keys[i];
        key->kind = PATH_SPEED_KEY_KIND;
        key->f = key->d;
    }
    self->level = 0.0f;
    TeleportStateWalker(self->walker, PATH_SPEED_KEY_START);
    PopBackMemoryMark();
}
