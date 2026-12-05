// SPDX-License-Identifier: CC0-1.0
// The file from 0x16CE00 to 0x16E0B8: the target follower (class 0x47, include/target_follower.h),
// the entry-table object (0x64) and the followable object (0x2A) that tells it what to follow.
// Its name is ours, after the follower that most of its code serves.
#include "common.h"
#include "switched_collider.h"
#include "draw_forwarding_object.h"
#include "entry_table_object.h"
#include "zone_collider.h"
#include "child_group_object.h"
#include "target_follower.h"
#include "globals.h"
#include "game_clock.h"
#include "key_record.h"
#include "base_object.h"
#include "placed_object.h"
#include "transform_object.h"
#include "object_pool.h"
#include "world.h"
#include "game_progress.h"
#include "shapes.h"
#include "asm_func.h"
#include "vu0.h"
#include "object_finder.h"
#include "functions/collider.h"
#include "functions/matrix.h"
#include "functions/object_pool.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/point_graph.h"
#include "functions/pooled_object.h"
#include "functions/pose_source.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/warp_menu.h"
#include "functions/switched_collider.h"

extern const KeyRecord g_streamVoiceKeys[7];

extern "C" f32 ArctangentOfRatio(f32 y, f32 x);

// This file's functions, called before their definitions.
void FollowObjectById(TargetFollower* self, s32 x);
void SetFollowedObject(TargetFollower* self, FollowableObject* x);
void PlaceTargetFollowerOnFollowed(TargetFollower* self);
void SetTargetFollowerMode(TargetFollower* self, s32 mode);
void PlayPendingFollowerSound(TargetFollower* self);
s32 ChooseTargetFollowerMode(TargetFollower* self);
void* ChooseEntryTableObject(EntryTableObject* self);

// The target follower (class 0x47), the entry-table object (0x64) and the followable object
// (0x2A). Its .data runs from 0x2629C8 to 0x262A30: the current follower, the two link tables of
// class 0x47 and the two floats LaunchPoolItemAtTarget reads. Its .rodata, from 0x24A7F0, is the jump
// tables and FLT_MAX literals of its VU0 functions.
TargetFollower* g_currentTargetFollower = 0;
s32 g_targetFollowerLoadLinks[16] = { 0x0, 0x2EE, 0x550, 0x0, 0x2F8, 0x57C, 0x0, 0x2F9, 0x580, 0x0, 0x2FB, 0x588, 0x0, 0x2FC, 0x58C, 0x0 };
s32 g_targetFollowerResolveLinks[6] = { 0x0, 0x2FA, 0x584, 0x0, 0x2F7, 0x568 };
f32 g_followerLaunchLifetimeScale[2] = { 1.25f, 1.5f };

// Initialises the collider and sets the follower's defaults (no followed id, no mode, 3000 and
// 1000 for its sound ranges, its tune values) and clears the current target follower.
void InitTargetFollower(TargetFollower* self)
{
    InitCollider(self);
    self->followedObjectId = -1;
    self->mode = -1;
    self->soundFarRange = 3000.0f;
    self->soundNearRange = 1000.0f;
    SetListLinkOffset(&self->followables, 0x7B0);
    FollowerTuning* tuning = &self->tuning;
    tuning->a = 25.0f;
    tuning->c = 0.25f;
    tuning->b = 0;
    g_currentTargetFollower = 0;
}

// Loads a target follower: the collider data, its links, and a scan of the state graph's
// transitions for the one between keys 0x2EF and 0x2F0.
void LoadTargetFollowerRecords(TargetFollower* self, BufferedStream* stream)
{
    s32 k1 = 0x2EF;
    s32 k2 = 0x2F0;
    s32 i = 0;
    s32 off = 0;
    LoadCollider(self, stream);
    ResolveObjectLinks(self, 5, (ObjectLink*)g_targetFollowerLoadLinks);
    for (;;) {
        if (i >= self->stateGraph->count) {
            return;
        }
        // address arithmetic over a variable index
        FollowerStateEdge* e = (FollowerStateEdge*)((u8*)self->stateGraph->items + off);
        if (GetStateEntryKey((StateGraph*)self->stateGraph, e->a) == k1 && GetStateEntryKey((StateGraph*)self->stateGraph, e->b) == k2) {
            break;
        }
        off += 0x14;
        i++;
    }
    if (i < self->stateGraph->count) {
        // address arithmetic over a variable index
        FollowerStateEdge* p = (FollowerStateEdge*)((u8*)(i * 0x14) + (s32)self->stateGraph->items);
        self->leadTime = p->ref->leadTime;
    }
}

// Starts the placed object and resolves its links: creates its state walker, finds the launch
// pool, works out the height offset of the follower above its anchor, and follows the object with
// the saved id if there is one.
void ResolveTargetFollowerLinks(TargetFollower* self)
{
    f32 scratch[4];

    StartPlacedObject(self);
    ResolveObjectLinks(self, 2, (ObjectLink*)g_targetFollowerResolveLinks);
    self->stateWalker = CreateStateWalker((StateGraph*)self->stateGraph, self, -1, 1);
    self->launchPool = (ObjectPool*)FindFirstObjectByIdGathered(self->world, 1, 0x8C, self);
    ConvertPositionToWorld((BaseObject*)self->heightObject, (Vec4*)scratch);
    self->heightOffset = self->worldPos.z - scratch[2];
    if (self->followedObjectId != -1)
    {
        FollowObjectById(self, self->followedObjectId);
    }
    u64 m = 0x8000;
    s32 sh = 27;
    m <<= sh;
    self->colliderFlags |= m;
    self->trailObject = CreateTypedRecord(0x73, g_currentWorld, 0, 0x302, -1);
}

// Remembers the id, finds that object and, if it exists, follows it and puts the follower on it,
// into mode 2 when the object has a tune object and mode 4 when it has none.
void FollowObjectById(TargetFollower* self, s32 x)
{
    self->followedObjectId = x;
    FollowableObject* p = (FollowableObject*)FindFirstObjectByIdMode4(self->world, x, self);
    if (p != 0) {
        SetFollowedObject(self, p);
        PlaceTargetFollowerOnFollowed(self);
        if (p->tuneObject != 0) {
            SetTargetFollowerMode(self, 2);
        } else {
            SetTargetFollowerMode(self, 4);
        }
    }
}

// Steps the collider and, unless stepping is halted, turns the collider toward a rotation about
// the up axis by the follower's heading.
void StepTargetFollower(TargetFollower* self, f32 t)
{
    Mat3U buf;

    StepCollider(self, t);
    if (self->stepHalted != 0) {
        return;
    }
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, (Mat3*)&buf);
    TurnColliderTowardRotation((Collider*)self, t, (Mat3*)&buf, (f32*)self->tuningBytes);
}

// Per-frame update: updates the collider and any pending sound; only the current target follower
// goes on, changing mode until the chosen mode is stable and, in modes 2 and 4, turning its
// heading toward the active switched collider.
void UpdateTargetFollower(TargetFollower* self, f32 dt)
{
    UpdateCollider(self, dt);
    PlayPendingFollowerSound(self);
    if (self != g_currentTargetFollower) {
        return;
    }
    s32 mode;
    while ((mode = ChooseTargetFollowerMode(self)) != self->mode) {
        SetTargetFollowerMode(self, mode);
    }
    switch (mode) {
    case 0:
    case 1:
    case 3:
        break;
    case 2:
    case 4:
        Collider* other = (Collider*)GetActiveSwitchedCollider();
        if (other == 0) {
            return;
        }
        Vec4 d;
        Vu0::Q(d) = Vu0::Sub(Vu0::Q(other->worldPos), Vu0::Q(self->worldPos));
        self->heading = ArctangentOfRatio(d.y, d.x);
        break;
    }
}

// Chooses the follower's next mode from the current one: in modes 2 and 4 it compares the next
// entry of its followed list with the current followed object (mode 4 when there is none or it
// shares the anchor without tuning, else 2), and the other modes test their own exit conditions.
s32 ChooseTargetFollowerMode(TargetFollower* self)
{
    FollowableObject* next;
    Collider* c;
    s32 mode = self->mode;
    switch (mode) {
    // At an anchor (2 with a tune to attack with, 4 without).
    case 2:
    case 4: {
        // The newest followable the player is in becomes the followed one: on the same anchor, or
        // within 5 of a new one, it stays put (2 or 4); otherwise it turns to leap there (0).
        next = (FollowableObject*)self->followables.tail;
        if (next != self->followedObject) {
            if (next == 0) {
                mode = 4;
            } else if (self->followedObject != 0 && next->anchor == self->followedObject->anchor) {
                mode = 4;
                if (next->tuneObject != 0) {
                    mode = 2;
                }
            } else {
                Vec4 v;
                ConvertPositionToWorld((BaseObject*)next->anchor, (Vec4*)&v);
                u128 d = Vu0::Sub(Vu0::Q(v), Vu0::Q(self->worldPos));
                f32 len = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(d, d)));
                if (len < 5.0f) {
                    mode = 4;
                    if (next->tuneObject != 0) {
                        mode = 2;
                    }
                } else {
                    mode = 0;
                }
            }
            SetFollowedObject(self, next);
        }
        // It attacks (2) only while the player can be hit.
        next = (FollowableObject*)GetActiveSwitchedCollider();
        c = (Collider*)next;
        if (c != 0 && c == (Collider*)g_player) {
            if (((SwitchedCollider*)c)->desc05()->getHitPhase((SwitchedCollider*)c) == 0) {
                if (mode == 4 && self->followedObject != 0) {
                    if (self->followedObject->tuneObject != 0) {
                        mode = 2;
                    }
                }
            } else if (mode == 2) {
                mode = 4;
            }
        }
        // When the launch interval is up and the pool has an item, launch at a target of the tune
        // (3).
        if (c != 0 && mode == 2 && self->nextLaunchTime < g_gameTime) {
            if (self->launchPool != 0 && HasObjectPoolChoice(self->launchPool) != 0) {
                void* t = ChooseEntryTableObject(self->followedObject->tuneObject);
                if (t != 0) {
                    self->lookTarget = t;
                    mode = 3;
                    break;
                }
            }
        }
        break;
    }
    // Leaping: settle at the anchor on arrival.
    case 1:
        if (self->arrivalTime <= g_gameTime) {
            mode = 4;
            if (self->followedObject->tuneObject != 0) {
                mode = 2;
            }
        }
        break;
    // Turning to leap: the leap's first phase ends at its set time.
    case 0:
        if (self->phaseOneEndTime <= g_gameTime) {
            mode = 1;
        }
        break;
    case 3:
    default:
        break;
    }
    return mode;
}

// Makes x the followed object (nothing if it is already); when its tune object differs it records
// it and sets the trail countdown to 3, and passes the tune's value to the launch pool.
void SetFollowedObject(TargetFollower* self, FollowableObject* x)
{
    if (x == self->followedObject) {
        return;
    }
    void* v = 0;
    if (x != 0) {
        v = x->tuneObject;
    }
    // A new tune: the trail countdown starts over; the tune picks the pool's item, and sound level
    // 0x6B (the guards' alert level) holds while there is one.
    if (v != self->lastTune) {
        self->lastTune = v;
        self->trailCountdown = 3;
    }
    self->followedObject = x;
    if (v != 0) {
        self->launchPool->entryIndex = x->tuneObject->followerMode;
        ChooseObjectPoolItem(self->launchPool);
        if (self->soundLevel != 0) {
            return;
        }
        self->soundLevel = PushSoundLevel(0x6B);
    } else {
        if (self->soundLevel != 0) {
            RemoveSoundLevelAndRecompute(self->soundLevel);
            self->soundLevel = 0;
        }
    }
}

// Launches the item of the follower's pool at the object it looks at: takes the item's current
// chase target and pose, and when that target is of class 0x3D (or otherwise) computes a launch
// velocity from the follower's tuning toward the look target's position and gives it to the item.
void LaunchPoolItemAtTarget(TargetFollower* self)
{
    Vec4 targetPos;
    Vec4 launchPos;
    Mat3 launchRot;
    // The look target, and where and how the chosen item leaves the pool.
    GetObjectWorldPosition((BaseObject*)self->lookTarget, &targetPos);
    ObjectPool* pool = self->launchPool;
    ContactListGlider* item = (ContactListGlider*)pool->chosenObject;
    ObjectPoolLaunch* launch = &pool->launch;
    ObjectPoolTarget* poolTarget = &pool->target;
    if (item == 0) {
        return;
    }
    GetObjectPoolLaunchTransform((ObjectPoolLaunch*)launch, &launchPos, launchRot.r, 0);
    EntryTableObject* tune = self->followedObject->tuneObject;
    // A glider (class 0x3D): straight at the target, its speed changing from start to end so that
    // it arrives after the flight time.
    if (IsObjectOfKind((BaseObject*)item, 0x3D) != 0) {
        Vec4 dir;
        const Vec4* fb = &g_unitXVector;
        Vu0::Q(dir) = Vu0::Sub(Vu0::Q(targetPos), Vu0::Q(launchPos));
        u128 len = Vu0::Length(Vu0::Q(dir));
        if (Vu0::ToFloat(len) < 0.0001f) {
            dir = *fb;
        } else {
            Vu0::Q(dir) = Vu0::DivX(Vu0::Q(dir), len);
        }
        f32 e = tune->endSpeedRatio;
        f32 l = Vu0::ToFloat(len);
        f32 speedChange = tune->speedChangeFraction;
        if (e == 1.0f) {
            f32 speed = l / tune->flightTime;
            item->turnRate = 0.0f;
            item->glideSpeed = speed;
            item->initialSpeed = speed;
        } else {
            f32 speed = (l + l) / ((speedChange - e * speedChange + (e + e)) * tune->flightTime);
            item->initialSpeed = speed;
            item->glideSpeed = speed * e;
            item->turnRate = (item->glideSpeed - speed) / (speedChange * tune->flightTime);
        }
        Vu0::Q(launch->velocity) = Vu0::MulX(Vu0::Q(dir), Vu0::ScalarAt(item->initialSpeed));
    // Class 0x3E: thrown straight up, then falling at the drop speed.
    } else if (IsObjectOfKind((BaseObject*)item, 0x3E) != 0) {
        Vu0::Q(pool->launch.velocity) = Vu0::MulX(Vu0::Q(g_unitZVector), Vu0::ScalarAt(tune->launchSpeed));
        Vu0::Q(item->goalVelocity) = Vu0::MulX(Vu0::Q(g_unitZVector), Vu0::Scalar(-tune->dropSpeed));
        item->glideSpeed = tune->flightTime;
    // Anything else: a ballistic arc at the launch angle, gravity scaled so the flight takes the
    // flight time.
    } else {
        Vec4 dir;
        if (ComputeBallisticLaunchVelocity(tune->launchAngle, &launchPos, &targetPos, &dir, 0) == 0) {
            return;
        }
        u128 d1 = Vu0::Sub(Vu0::Q(launchPos), Vu0::Q(targetPos));
        f32 l1 = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(d1, d1)));
        f32 l2 = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(dir), Vu0::Q(dir))));
        f32 u = l1 / l2 / tune->flightTime;
        Vu0::Q(item->gravity) = Vu0::MulX(Vu0::Q(self->world->gravity), Vu0::Scalar(u * u));
        Vu0::Q(pool->launch.velocity) = Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(u));
    }
    // Launch it, and set when the next one may go.
    launch->lifetime = tune->flightTime * g_followerLaunchLifetimeScale[0];
    poolTarget->point = targetPos;
    if (LaunchChosenPoolObject(self->launchPool, 0) != 0) {
        self->nextLaunchTime = g_gameTime + self->followedObject->tuneObject->launchInterval;
    }
}

// Puts the follower on the followed object's anchor: clears the anchors and velocities, and moves
// it to the anchor's world position raised by the height offset.
void PlaceTargetFollowerOnFollowed(TargetFollower* self)
{
    Vec3 v;
    SetColliderAnchors(self, 3, 0, 3, 0);
    self->desc02()->setVelocity(self, (Vec4*)&g_zeroVector);
    self->desc02()->setSpin(self, (Vec4*)&g_zeroVector);
    ConvertPositionToWorld((BaseObject*)self->followedObject->anchor, (Vec4*)&v);
    v.z = v.z + self->heightOffset;
    self->desc02()->setPosition(self, (Vec4*)&v);
}

// Throws the follower at the followed object: the target is the anchor's position raised by
// heightOffset, the ballistic launch velocity to it is computed and applied, and the arrival time
// (now plus distance / speed) and the end of the first phase (arrival minus leadTime) are stored.
void LaunchTargetFollowerAtFollowed(TargetFollower* self)
{
    Vec4 target;
    Vec4 vel;
    Vec4 d;
    ConvertPositionToWorld((BaseObject*)self->followedObject->anchor, (Vec4*)&target);
    target.z = target.z + self->heightOffset;
    ComputeBallisticLaunchVelocity(0.5f, &self->worldPos, &target, &vel, (u8*)self);
    SetColliderAnchors(self, 0, 0, 3, 0);
    self->desc02()->setVelocity(self, &vel);
    Vu0::Q(d) = Vu0::Sub(Vu0::Q(target), Vu0::Q(self->worldPos));
    f32 dist = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(d), Vu0::Q(d))));
    f32 speed = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(vel), Vu0::Q(vel))));
    f32 t = g_gameTime + dist / speed;
    self->arrivalTime = t;
    self->phaseOneEndTime = t - self->leadTime;
}

// With a 20 in 100 chance, when voices are enabled and none is playing, opens one of six stream
// voice keys at random and marks the voice pending.
void StartRandomStreamVoice(TargetFollower* self)
{
    s32 r;

    if (self->voiceEnabled == 0) {
        return;
    }
    if (HasStreamVoice() != 0) {
        return;
    }
    r = RandomIntInRange(0, 0x64);
    if (r >= 0x14) {
        return;
    }
    r = RandomIntInRange(0, 6);
    // address arithmetic over a variable index
    OpenKeyRecord((KeyRecord*)((u8*)g_streamVoiceKeys + (r << 5)));
    self->voicePending = 1;
}

// When a voice is pending and the stream voice has finished loading, clears the pending flag and
// plays the sound with the follower's volume and pan.
void PlayPendingFollowerSound(TargetFollower* self)
{
    if (self->voicePending != 0) {
        if (CheckStreamVoicePending() == 0) {
            self->voicePending = 0;
            PlaySoundAndApplyVolumePan(self, 0, self->soundFarRange, self->soundNearRange);
        }
    }
}

// On notification 0x13 (an animation marker) acts on the marker's code: 0x2FD launches a pool item
// at the look target, 0x2FE may start a random voice line, 0x2FF goes to mode 2 and 0x300 launches
// the follower at the followed object.
void HandleTargetFollowerNotification(TargetFollower* self, s32 type, FollowerNotification* packet)
{
    HandlePlacedObjectNotification(self, type, packet);
    if (type != 0x13) {
        return;
    }
    s32 code = packet->code;
    if (code == 0x2FE) {
        goto call928;
    }
    if (code < 0x2FF) {
        if (code == 0x2FD) {
            goto call490;
        }
        return;
    }
    if (code == 0x2FF) {
        goto callDAC0;
    }
    if (code == 0x300) {
        LaunchTargetFollowerAtFollowed(self);
    }
    return;
call490:
    LaunchPoolItemAtTarget(self);
    return;
callDAC0:
    SetTargetFollowerMode(self, 2);
    return;
call928:
    StartRandomStreamVoice(self);
}

// Changes the follower's mode (0 to 4): leaving mode 1 puts it on the followed object, then it
// records the time, sets up what the new mode needs (the next launch time one second on for mode 1,
// positions for 0 and 3) and sets the state walker's target key (0x2EF to 0x2F6 by mode and sub-
// state).
void SetTargetFollowerMode(TargetFollower* self, s32 mode)
{
    s32 key;
    if (self->mode == mode) {
        return;
    }
    if (self->mode == 1) {
        PlaceTargetFollowerOnFollowed(self);
    }
    self->mode = mode;
    self->modeStartTime = g_gameClock.time;
    switch (mode) {
    // Turning to leap: face the followed object's anchor; the leap times are not set yet.
    case 0: {
        Vec4 pos;
        Vec4 d;
        key = 0x2EF;
        ConvertPositionToWorld((BaseObject*)self->followedObject->anchor, (Vec4*)&pos);
        Vu0::Q(d) = Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->worldPos));
        self->heading = ArctangentOfRatio(d.y, d.x);
        f32 big = 3.4028234663852886e+38f;
        self->arrivalTime = big;
        self->phaseOneEndTime = big;
        break;
    }
    // Launching: every few launches (the trail countdown) aim at a trail object put where the
    // player stands, otherwise at a target of the tune; face it.
    case 3: {
        Vec4 pos;
        Vec4 d;
        GetActiveSwitchedCollider();
        EntryTableObject* table = self->followedObject->tuneObject;
        if (self->trailCountdown <= 0) {
            self->lookTarget = self->trailObject;
            TransformObject* t = (TransformObject*)self->trailObject;
            t->pos = g_player->worldPos;
            t = (TransformObject*)self->trailObject;
            t->rot.r[0] = g_identityMatrix.r[0];
            t->rot.r[1] = g_identityMatrix.r[1];
            t->rot.r[2] = g_identityMatrix.r[2];
            self->trailCountdown = RandomIntInRange(1, 3);
        } else {
            self->lookTarget = ChooseEntryTableObject(table);
            self->trailCountdown--;
        }
        switch (table->followerMode) {
        case 0:
            key = 0x2F1;
            break;
        case 1:
            key = 0x2F2;
            break;
        default:
            key = 0x2F1;
            break;
        }
        GetObjectWorldPosition((BaseObject*)self->lookTarget, &pos);
        Vu0::Q(d) = Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->worldPos));
        self->heading = ArctangentOfRatio(d.y, d.x);
        break;
    }
    // Leaping.
    case 1:
        self->nextLaunchTime = g_gameClock.time + 1.0f;
        key = 0x2F0;
        break;
    // Attacking with the tune: the clip by the tune's follower mode.
    case 2: {
        switch (self->followedObject->tuneObject->followerMode) {
        default:
            key = 0x2F4;
            break;
        case 0:
            key = 0x2F5;
            if (RandomFloatInRange(0.0f, 1.0f) < 0.5f) {
                key = 0x2F4;
            }
            break;
        case 1:
            key = 0x2F6;
            break;
        }
        break;
    }
    // Idle at the anchor.
    case 4:
        key = 0x2F3;
        break;
    }
    SetStateWalkerTarget((StateWalker*)self->stateWalker, key);
}

// Makes follower the current target follower (a global).
void SetCurrentTargetFollower(TargetFollower* follower)
{
    g_currentTargetFollower = follower;
}

// Clears the current target follower, whichever it was.
void ClearCurrentTargetFollower(TargetFollower* follower)
{
    g_currentTargetFollower = 0;
}

// Initialises the placed object and sets its tuning values (2.25, 2, 0.8, 4, 0.5, 1000, 2000).
void InitEntryTableObject(EntryTableObject* self)
{
    InitPlacedObject(self);
    self->launchInterval = 2.25f;
    self->flightTime = 2.0f;
    self->speedChangeFraction = 0.8f;
    self->endSpeedRatio = 4.0f;
    self->launchAngle = 0.5f;
    self->launchSpeed = 1000.0f;
    self->dropSpeed = 2000.0f;
}

// Loads the placed object and gathers up to 16 objects of the entry kind (0x201, 0x73) into its
// entries, storing their count.
void LoadEntryTable(EntryTableObject* self, BufferedStream* stream)
{
    LoadPlacedObject(self, stream);
    s32 r = GatherObjectsById(self->world, 0x201, 0x73, self, 0x10, self->entries);
    self->entryCount = r;
    if ((u32)r >= 0x11) {
        self->entryCount = 0x10;
    }
}

// Starts the placed object and then calls the class's method 3 on it.
void StartEntryTableObject(EntryTableObject* self)
{
    StartPlacedObject(self);
    self->desc->removeFromParent(self);
}

// Picks an object from the entry table by its pickMode: 1 a random one, 0 the one
// nearest the active switched collider (the player), any other mode gives 0.
void* ChooseEntryTableObject(EntryTableObject* self)
{
    if (self->entryCount > 0) {
        if (self->pickMode != 0) {
            if (self->pickMode != 1) {
                return 0;
            }
            s32 r = RandomIntInRange(0, self->entryCount - 1);
            void** base = (void**)self->entries;
            // address arithmetic over a variable index
            return *(void**)((u8*)base + r * 4);
        }
        f32 best = 3.40282347e+38f;
        void* found = 0;
        Collider* player = (Collider*)GetActiveSwitchedCollider();
        for (s32 i = 0; i < self->entryCount; i++) {
            void* candidate = ((void**)self->entries)[i];
            Vec4 pos;
            GetObjectWorldPosition((BaseObject*)candidate, &pos);
            u128 d = Vu0::Sub(Vu0::Q(pos), Vu0::Q(player->worldPos));
            f32 dist = Vu0::ToFloat(Vu0::Dot(d, d));
            if (dist < best) {
                best = dist;
                found = candidate;
            }
        }
        return found;
    }
    return 0;
}

// Initialises the zone collider and clears the zone duration and the two ids (anchor and tune
// object) to -1.
void InitFollowableObject(FollowableObject* self)
{
    InitZoneCollider(self);
    self->zone.duration = 0;
    self->anchorId = -1;
    self->tuneObjectId = -1;
}

// Finishes loading the placed object and finds its anchor (by its own id, or the first gathered
// object of the kind 0x7E when it has none) and its tune object.
void ResolveFollowableObjectLinks(FollowableObject* self)
{
    PostLoadPlacedObject(self);
    if (self->anchorId != -1) {
        self->anchor = (void*)FindFirstObjectById(self->world, 4, self->anchorId, self);
    } else {
        self->anchor = (void*)FindFirstObjectByIdGathered(self->world, 2, 0x7E, self);
    }
    self->tuneObject = (EntryTableObject*)FindFirstObjectById(self->world, 4, self->tuneObjectId, self);
}

// Handles the placed-object notification and keeps the current target follower's list of
// followables in step: kind 0xC appends this object, kind 0xD removes it, and kind 2 removes it
// if it is listed.
void HandleFollowableObjectNotification(FollowableObject* self, s32 kind, void* arg)
{
    HandlePlacedObjectNotification(self, kind, arg);
    switch (kind)
    {
    case 2:
        if (g_currentTargetFollower != 0)
        {
            if (IsInList(&g_currentTargetFollower->followables, self) != 0)
            {
                RemoveFromList(&g_currentTargetFollower->followables, self);
            }
        }
        break;
    case 0xC:
        if (g_currentTargetFollower != 0)
        {
            AppendToList(&g_currentTargetFollower->followables, self);
        }
        break;
    case 0xD:
        if (g_currentTargetFollower != 0)
        {
            RemoveFromList(&g_currentTargetFollower->followables, self);
        }
        break;
    }
}
