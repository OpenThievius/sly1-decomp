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
#include "class_id.h"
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
void FollowObjectById(TargetFollower* self, s32 objectId);
void SetFollowedObject(TargetFollower* self, FollowableObject* followable);
void PlaceTargetFollowerOnFollowed(TargetFollower* self);
void SetTargetFollowerMode(TargetFollower* self, s32 mode);
void PlayPendingFollowerSound(TargetFollower* self);
s32 ChooseTargetFollowerMode(TargetFollower* self);
void* ChooseEntryTableObject(EntryTableObject* self);

// TargetFollower::mode.
enum TargetFollowerMode {
    FOLLOWER_MODE_TURN = 0,    // turning to leap to a new anchor
    FOLLOWER_MODE_LEAP = 1,    // in the air toward the anchor
    FOLLOWER_MODE_ATTACK = 2,  // at an anchor with a tune to attack with
    FOLLOWER_MODE_LAUNCH = 3,  // launching a pool item at a target
    FOLLOWER_MODE_IDLE = 4     // at an anchor without a tune
};

// The state walker's target keys, one per mode (and clip variant).
enum FollowerStateKey {
    FOLLOWER_KEY_TURN = 0x2EF,
    FOLLOWER_KEY_LEAP = 0x2F0,
    FOLLOWER_KEY_LAUNCH_0 = 0x2F1,    // tune follower mode 0 (and others)
    FOLLOWER_KEY_LAUNCH_1 = 0x2F2,    // tune follower mode 1
    FOLLOWER_KEY_IDLE = 0x2F3,
    FOLLOWER_KEY_ATTACK = 0x2F4,      // tune follower modes other than 0 and 1, or mode 0 at random
    FOLLOWER_KEY_ATTACK_0 = 0x2F5,    // tune follower mode 0
    FOLLOWER_KEY_ATTACK_1 = 0x2F6     // tune follower mode 1
};

// The codes of the animation markers (notification 0x13) the follower acts on.
enum FollowerMarkerCode {
    FOLLOWER_MARKER_LAUNCH_ITEM = 0x2FD,  // launch the pool item at the look target
    FOLLOWER_MARKER_VOICE = 0x2FE,        // maybe start a voice line
    FOLLOWER_MARKER_ATTACK = 0x2FF,       // back to attacking
    FOLLOWER_MARKER_LEAP = 0x300          // leap at the followed object
};

// The placed-object notifications this file handles.
enum FollowerNotificationKind {
    FOLLOWER_NOTIFY_REMOVED = 2,            // the object is taken out [inference]
    FOLLOWER_NOTIFY_ZONE_ACTIVATED = 0xC,   // its zone activated: the player is in it
    FOLLOWER_NOTIFY_ZONE_DEACTIVATED = 0xD, // its zone deactivated
    FOLLOWER_NOTIFY_ANIM_MARKER = 0x13      // an animation marker (FollowerNotification::code)
};

// EntryTableObject::pickMode.
enum EntryPickMode {
    ENTRY_PICK_NEAREST = 0,             // the entry nearest the player
    ENTRY_PICK_RANDOM = 1
};

#define ENTRY_TABLE_CAPACITY 16         // EntryTableObject::entries
#define CLASS_OBJECT_POOL 0x8C
#define CLASS_GLIDER 0x3D               // a pooled item flying straight at its target
#define CLASS_DROPPER 0x3E              // a pooled item thrown up and falling back
#define FOLLOWER_LIST_LINK_OFFSET 0x7B0 // FollowableObject's link in TargetFollower::followables
#define FOLLOWER_FLT_MAX 3.40282347e+38f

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
    SetListLinkOffset(&self->followables, FOLLOWER_LIST_LINK_OFFSET);
    FollowerTuning* tuning = &self->tuning;
    tuning->a = 25.0f;
    tuning->c = 0.25f;
    tuning->b = 0;
    g_currentTargetFollower = 0;
}

// Loads a target follower: the collider data, its links, and the lead time of the state graph's
// transition from the turn key to the leap key.
void LoadTargetFollowerRecords(TargetFollower* self, BufferedStream* stream)
{
    s32 fromKey = FOLLOWER_KEY_TURN;
    s32 toKey = FOLLOWER_KEY_LEAP;
    s32 i;
    LoadCollider(self, stream);
    ResolveObjectLinks(self, 5, (ObjectLink*)g_targetFollowerLoadLinks);
    // Find the turn-to-leap edge
    for (i = 0; i < self->stateGraph->count; i++) {
        FollowerStateEdge* edge = &self->stateGraph->items[i];
        if (GetStateEntryKey((StateGraph*)self->stateGraph, edge->a) == fromKey && GetStateEntryKey((StateGraph*)self->stateGraph, edge->b) == toKey) {
            break;
        }
    }
    if (i < self->stateGraph->count) {
        self->leadTime = self->stateGraph->items[i].ref->leadTime;
    }
}

// Starts the placed object and resolves its links: creates its state walker, finds the launch
// pool, works out the height offset of the follower above its anchor, and follows the object with
// the saved id if there is one.
void ResolveTargetFollowerLinks(TargetFollower* self)
{
    Vec4 heightObjectPos;

    StartPlacedObject(self);
    ResolveObjectLinks(self, 2, (ObjectLink*)g_targetFollowerResolveLinks);
    self->stateWalker = CreateStateWalker((StateGraph*)self->stateGraph, self, -1, 1);
    self->launchPool = (ObjectPool*)FindFirstObjectByIdGathered(self->world, 1, CLASS_OBJECT_POOL, self);
    ConvertPositionToWorld((BaseObject*)self->heightObject, &heightObjectPos);
    self->heightOffset = self->worldPos.z - heightObjectPos.z;
    if (self->followedObjectId != -1)
    {
        FollowObjectById(self, self->followedObjectId);
    }
    self->colliderFlags |= COLLIDER_FLAG_BODY_UNTOUCHABLE;
    self->trailObject = CreateTypedRecord(CLASS_TRANSFORM_OBJECT, g_currentWorld, 0, 0x302, -1);
}

// Remembers the id, finds that object and, if it exists, follows it and puts the follower on it,
// attacking when the object has a tune object and idle when it has none.
void FollowObjectById(TargetFollower* self, s32 objectId)
{
    self->followedObjectId = objectId;
    FollowableObject* followable = (FollowableObject*)FindFirstObjectByIdMode4(self->world, objectId, self);
    if (followable != 0) {
        SetFollowedObject(self, followable);
        PlaceTargetFollowerOnFollowed(self);
        if (followable->tuneObject != 0) {
            SetTargetFollowerMode(self, FOLLOWER_MODE_ATTACK);
        } else {
            SetTargetFollowerMode(self, FOLLOWER_MODE_IDLE);
        }
    }
}

// Steps the collider and, unless stepping is halted, turns the collider toward a rotation about
// the up axis by the follower's heading.
void StepTargetFollower(TargetFollower* self, f32 dt)
{
    Mat3U facing;

    StepCollider(self, dt);
    if (self->stepHalted != 0) {
        return;
    }
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, (Mat3*)&facing);
    TurnColliderTowardRotation((Collider*)self, dt, (Mat3*)&facing, (f32*)self->tuningBytes);
}

// Per-frame update: updates the collider and any pending sound; only the current target follower
// goes on, changing mode until the chosen mode is stable and, while at an anchor, turning its
// heading toward the active switched collider (the player).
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
    case FOLLOWER_MODE_TURN:
    case FOLLOWER_MODE_LEAP:
    case FOLLOWER_MODE_LAUNCH:
        break;
    case FOLLOWER_MODE_ATTACK:
    case FOLLOWER_MODE_IDLE:
        Collider* player = (Collider*)GetActiveSwitchedCollider();
        if (player == 0) {
            return;
        }
        Vec4 toPlayer;
        Vu0::Q(toPlayer) = Vu0::Sub(Vu0::Q(player->worldPos), Vu0::Q(self->worldPos));
        self->heading = ArctangentOfRatio(toPlayer.y, toPlayer.x);
        break;
    }
}

// Chooses the follower's next mode from the current one: at an anchor it follows the newest
// followable the player is in and decides whether to attack, launch or leap; the leap's two
// phases end at their set times.
s32 ChooseTargetFollowerMode(TargetFollower* self)
{
    FollowableObject* newest;
    Collider* player;
    s32 mode = self->mode;
    switch (mode) {
    case FOLLOWER_MODE_ATTACK:
    case FOLLOWER_MODE_IDLE: {
        // The newest followable the player is in becomes the followed one: on the same anchor, or
        // within 5 of a new one, it stays put; otherwise it turns to leap there.
        newest = (FollowableObject*)self->followables.tail;
        if (newest != self->followedObject) {
            if (newest == 0) {
                mode = FOLLOWER_MODE_IDLE;
            } else if (self->followedObject != 0 && newest->anchor == self->followedObject->anchor) {
                mode = FOLLOWER_MODE_IDLE;
                if (newest->tuneObject != 0) {
                    mode = FOLLOWER_MODE_ATTACK;
                }
            } else {
                Vec4 anchorPos;
                ConvertPositionToWorld((BaseObject*)newest->anchor, &anchorPos);
                u128 toAnchor = Vu0::Sub(Vu0::Q(anchorPos), Vu0::Q(self->worldPos));
                f32 distance = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(toAnchor, toAnchor)));
                if (distance < 5.0f) {
                    mode = FOLLOWER_MODE_IDLE;
                    if (newest->tuneObject != 0) {
                        mode = FOLLOWER_MODE_ATTACK;
                    }
                } else {
                    mode = FOLLOWER_MODE_TURN;
                }
            }
            SetFollowedObject(self, newest);
        }
        // It attacks only while the player can be hit.
        player = (Collider*)GetActiveSwitchedCollider();
        if (player != 0 && player == (Collider*)g_player) {
            if (((SwitchedCollider*)player)->desc05()->getHitPhase((SwitchedCollider*)player) == 0) {
                if (mode == FOLLOWER_MODE_IDLE && self->followedObject != 0) {
                    if (self->followedObject->tuneObject != 0) {
                        mode = FOLLOWER_MODE_ATTACK;
                    }
                }
            } else if (mode == FOLLOWER_MODE_ATTACK) {
                mode = FOLLOWER_MODE_IDLE;
            }
        }
        // When the launch interval is up and the pool has an item, launch at a target of the tune.
        if (player != 0 && mode == FOLLOWER_MODE_ATTACK && self->nextLaunchTime < g_gameTime) {
            if (self->launchPool != 0 && HasObjectPoolChoice(self->launchPool) != 0) {
                void* target = ChooseEntryTableObject(self->followedObject->tuneObject);
                if (target != 0) {
                    self->lookTarget = target;
                    mode = FOLLOWER_MODE_LAUNCH;
                    break;
                }
            }
        }
        break;
    }
    // Leaping: settle at the anchor on arrival.
    case FOLLOWER_MODE_LEAP:
        if (self->arrivalTime <= g_gameTime) {
            mode = FOLLOWER_MODE_IDLE;
            if (self->followedObject->tuneObject != 0) {
                mode = FOLLOWER_MODE_ATTACK;
            }
        }
        break;
    // Turning to leap: the leap's first phase ends at its set time.
    case FOLLOWER_MODE_TURN:
        if (self->phaseOneEndTime <= g_gameTime) {
            mode = FOLLOWER_MODE_LEAP;
        }
        break;
    case FOLLOWER_MODE_LAUNCH:
    default:
        break;
    }
    return mode;
}

// Makes followable the followed object (nothing if it is already); when its tune object differs
// it records it and sets the trail countdown to 3, and passes the tune's mode to the launch pool.
void SetFollowedObject(TargetFollower* self, FollowableObject* followable)
{
    if (followable == self->followedObject) {
        return;
    }
    void* tune = 0;
    if (followable != 0) {
        tune = followable->tuneObject;
    }
    // A new tune: the trail countdown starts over; the tune picks the pool's item, and sound level
    // 0x6B (the guards' alert level) holds while there is one.
    if (tune != self->lastTune) {
        self->lastTune = tune;
        self->trailCountdown = 3;
    }
    self->followedObject = followable;
    if (tune != 0) {
        self->launchPool->entryIndex = followable->tuneObject->followerMode;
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

// Launches the chosen item of the follower's pool at the object it looks at (on the launch-item
// marker): from the pool's launch transform, with a velocity worked out from the tune's values by
// the item's kind, then sets when the next launch may go.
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
    GetObjectPoolLaunchTransform(launch, &launchPos, launchRot.r, 0);
    EntryTableObject* tune = self->followedObject->tuneObject;
    // A glider: straight at the target, its speed changing from start to end so that it arrives
    // after the flight time.
    if (IsObjectOfKind((BaseObject*)item, CLASS_GLIDER) != 0) {
        Vec4 dir;
        const Vec4* fallback = &g_unitXVector;
        Vu0::Q(dir) = Vu0::Sub(Vu0::Q(targetPos), Vu0::Q(launchPos));
        u128 len = Vu0::Length(Vu0::Q(dir));
        if (Vu0::ToFloat(len) < 0.0001f) {
            dir = *fallback;
        } else {
            Vu0::Q(dir) = Vu0::DivX(Vu0::Q(dir), len);
        }
        f32 endRatio = tune->endSpeedRatio;
        f32 distance = Vu0::ToFloat(len);
        f32 speedChange = tune->speedChangeFraction;
        if (endRatio == 1.0f) {
            // Constant speed
            f32 speed = distance / tune->flightTime;
            item->turnRate = 0.0f;
            item->glideSpeed = speed;
            item->initialSpeed = speed;
        } else {
            // The speed goes from s to e s over the fraction f of the flight time T, then holds:
            // distance = s T (f (1 + e) / 2 + e (1 - f)); turnRate is the acceleration
            f32 speed = (distance + distance) / ((speedChange - endRatio * speedChange + (endRatio + endRatio)) * tune->flightTime);
            item->initialSpeed = speed;
            item->glideSpeed = speed * endRatio;
            item->turnRate = (item->glideSpeed - speed) / (speedChange * tune->flightTime);
        }
        Vu0::Q(launch->velocity) = Vu0::MulX(Vu0::Q(dir), Vu0::ScalarAt(item->initialSpeed));
    // A dropper: thrown straight up, then falling at the drop speed.
    } else if (IsObjectOfKind((BaseObject*)item, CLASS_DROPPER) != 0) {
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
        // Gravity and velocity scaled so that the horizontal distance takes the flight time
        u128 targetToLaunch = Vu0::Sub(Vu0::Q(launchPos), Vu0::Q(targetPos));
        f32 groundDistance = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(targetToLaunch, targetToLaunch)));
        f32 groundSpeed = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(dir), Vu0::Q(dir))));
        f32 timeScale = groundDistance / groundSpeed / tune->flightTime;
        Vu0::Q(item->gravity) = Vu0::MulX(Vu0::Q(self->world->gravity), Vu0::Scalar(timeScale * timeScale));
        Vu0::Q(pool->launch.velocity) = Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(timeScale));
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
    Vec3 anchorPos;
    SetColliderAnchors(self, 3, 0, 3, 0);
    self->desc02()->setVelocity(self, (Vec4*)&g_zeroVector);
    self->desc02()->setSpin(self, (Vec4*)&g_zeroVector);
    ConvertPositionToWorld((BaseObject*)self->followedObject->anchor, (Vec4*)&anchorPos);
    anchorPos.z = anchorPos.z + self->heightOffset;
    self->desc02()->setPosition(self, (Vec4*)&anchorPos);
}

// Throws the follower at the followed object: the target is the anchor's position raised by
// heightOffset, the ballistic launch velocity to it is computed and applied, and the arrival time
// (now plus distance / speed) and the end of the first phase (arrival minus leadTime) are stored.
void LaunchTargetFollowerAtFollowed(TargetFollower* self)
{
    Vec4 target;
    Vec4 velocity;
    Vec4 toTarget;
    ConvertPositionToWorld((BaseObject*)self->followedObject->anchor, &target);
    target.z = target.z + self->heightOffset;
    ComputeBallisticLaunchVelocity(0.5f, &self->worldPos, &target, &velocity, (u8*)self);
    SetColliderAnchors(self, 0, 0, 3, 0);
    self->desc02()->setVelocity(self, &velocity);
    Vu0::Q(toTarget) = Vu0::Sub(Vu0::Q(target), Vu0::Q(self->worldPos));
    f32 groundDistance = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(toTarget), Vu0::Q(toTarget))));
    f32 groundSpeed = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(velocity), Vu0::Q(velocity))));
    f32 arrival = g_gameTime + groundDistance / groundSpeed;
    self->arrivalTime = arrival;
    self->phaseOneEndTime = arrival - self->leadTime;
}

// With a 20 in 100 chance, when voices are enabled and none is playing, opens one of six stream
// voice keys at random and marks the voice pending.
void StartRandomStreamVoice(TargetFollower* self)
{
    s32 roll;

    if (self->voiceEnabled == 0) {
        return;
    }
    if (HasStreamVoice() != 0) {
        return;
    }
    roll = RandomIntInRange(0, 100);
    if (roll >= 20) {
        return;
    }
    roll = RandomIntInRange(0, 6);
    OpenKeyRecord((KeyRecord*)&g_streamVoiceKeys[roll]);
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

// On an animation marker, acts on the marker's code: launches a pool item at the look target,
// may start a random voice line, goes back to attacking, or leaps at the followed object.
void HandleTargetFollowerNotification(TargetFollower* self, s32 kind, FollowerNotification* packet)
{
    HandlePlacedObjectNotification(self, kind, packet);
    if (kind != FOLLOWER_NOTIFY_ANIM_MARKER) {
        return;
    }
    switch (packet->code) {
    case FOLLOWER_MARKER_LEAP:
        LaunchTargetFollowerAtFollowed(self);
        break;
    case FOLLOWER_MARKER_LAUNCH_ITEM:
        LaunchPoolItemAtTarget(self);
        break;
    case FOLLOWER_MARKER_ATTACK:
        SetTargetFollowerMode(self, FOLLOWER_MODE_ATTACK);
        break;
    case FOLLOWER_MARKER_VOICE:
        StartRandomStreamVoice(self);
        break;
    }
}

// Changes the follower's mode: landing from a leap puts it on the followed object, then it records
// the time, sets up what the new mode needs (facing and leap times when turning, a launch target
// when launching, the earliest next launch when leaping) and sets the state walker's target key
// for the mode's clip.
void SetTargetFollowerMode(TargetFollower* self, s32 mode)
{
    s32 key;
    if (self->mode == mode) {
        return;
    }
    if (self->mode == FOLLOWER_MODE_LEAP) {
        PlaceTargetFollowerOnFollowed(self);
    }
    self->mode = mode;
    self->modeStartTime = g_gameClock.time;
    switch (mode) {
    // Turning to leap: face the followed object's anchor; the leap times are not set yet.
    case FOLLOWER_MODE_TURN: {
        Vec4 anchorPos;
        Vec4 toAnchor;
        key = FOLLOWER_KEY_TURN;
        ConvertPositionToWorld((BaseObject*)self->followedObject->anchor, &anchorPos);
        Vu0::Q(toAnchor) = Vu0::Sub(Vu0::Q(anchorPos), Vu0::Q(self->worldPos));
        self->heading = ArctangentOfRatio(toAnchor.y, toAnchor.x);
        f32 never = FOLLOWER_FLT_MAX;
        self->arrivalTime = never;
        self->phaseOneEndTime = never;
        break;
    }
    // Launching: every few launches (the trail countdown) aim at a trail object put where the
    // player stands, otherwise at a target of the tune; face it.
    case FOLLOWER_MODE_LAUNCH: {
        Vec4 targetPos;
        Vec4 toTarget;
        GetActiveSwitchedCollider();
        EntryTableObject* tune = self->followedObject->tuneObject;
        if (self->trailCountdown <= 0) {
            self->lookTarget = self->trailObject;
            TransformObject* trail = (TransformObject*)self->trailObject;
            trail->pos = g_player->worldPos;
            // Retail reads trailObject again here (a whole-matrix copy or rows through the same
            // pointer both change the code)
            trail = (TransformObject*)self->trailObject;
            trail->rot.r[0] = g_identityMatrix.r[0];
            trail->rot.r[1] = g_identityMatrix.r[1];
            trail->rot.r[2] = g_identityMatrix.r[2];
            self->trailCountdown = RandomIntInRange(1, 3);
        } else {
            self->lookTarget = ChooseEntryTableObject(tune);
            self->trailCountdown--;
        }
        switch (tune->followerMode) {
        case 0:
            key = FOLLOWER_KEY_LAUNCH_0;
            break;
        case 1:
            key = FOLLOWER_KEY_LAUNCH_1;
            break;
        default:
            key = FOLLOWER_KEY_LAUNCH_0;
            break;
        }
        GetObjectWorldPosition((BaseObject*)self->lookTarget, &targetPos);
        Vu0::Q(toTarget) = Vu0::Sub(Vu0::Q(targetPos), Vu0::Q(self->worldPos));
        self->heading = ArctangentOfRatio(toTarget.y, toTarget.x);
        break;
    }
    // Leaping: no launch until a second after take-off.
    case FOLLOWER_MODE_LEAP:
        self->nextLaunchTime = g_gameClock.time + 1.0f;
        key = FOLLOWER_KEY_LEAP;
        break;
    // Attacking with the tune: the clip by the tune's follower mode (mode 0 picks one of two at
    // random).
    case FOLLOWER_MODE_ATTACK: {
        switch (self->followedObject->tuneObject->followerMode) {
        default:
            key = FOLLOWER_KEY_ATTACK;
            break;
        case 0:
            key = FOLLOWER_KEY_ATTACK_0;
            if (RandomFloatInRange(0.0f, 1.0f) < 0.5f) {
                key = FOLLOWER_KEY_ATTACK;
            }
            break;
        case 1:
            key = FOLLOWER_KEY_ATTACK_1;
            break;
        }
        break;
    }
    case FOLLOWER_MODE_IDLE:
        key = FOLLOWER_KEY_IDLE;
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

// Loads the placed object and gathers up to 16 transform objects (id 0x201) into its entries,
// storing their count.
void LoadEntryTable(EntryTableObject* self, BufferedStream* stream)
{
    LoadPlacedObject(self, stream);
    s32 count = GatherObjectsById(self->world, 0x201, CLASS_TRANSFORM_OBJECT, self, ENTRY_TABLE_CAPACITY, self->entries);
    self->entryCount = count;
    if ((u32)count > ENTRY_TABLE_CAPACITY) {
        self->entryCount = ENTRY_TABLE_CAPACITY;
    }
}

// Starts the placed object and then takes it out of its parent.
void StartEntryTableObject(EntryTableObject* self)
{
    StartPlacedObject(self);
    self->desc->removeFromParent(self);
}

// Picks an object from the entry table by its pickMode: a random one, or the one nearest the
// active switched collider (the player); any other mode, or an empty table, gives 0.
void* ChooseEntryTableObject(EntryTableObject* self)
{
    if (self->entryCount > 0) {
        if (self->pickMode != ENTRY_PICK_NEAREST) {
            if (self->pickMode != ENTRY_PICK_RANDOM) {
                return 0;
            }
            s32 pick = RandomIntInRange(0, self->entryCount - 1);
            void** entries = (void**)self->entries;
            return entries[pick];
        }
        f32 nearest = FOLLOWER_FLT_MAX;
        void* found = 0;
        Collider* player = (Collider*)GetActiveSwitchedCollider();
        for (s32 i = 0; i < self->entryCount; i++) {
            void* candidate = ((void**)self->entries)[i];
            Vec4 candidatePos;
            GetObjectWorldPosition((BaseObject*)candidate, &candidatePos);
            u128 toCandidate = Vu0::Sub(Vu0::Q(candidatePos), Vu0::Q(player->worldPos));
            f32 distanceSquared = Vu0::ToFloat(Vu0::Dot(toCandidate, toCandidate));
            if (distanceSquared < nearest) {
                nearest = distanceSquared;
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
// point object when it has none) and its tune object.
void ResolveFollowableObjectLinks(FollowableObject* self)
{
    PostLoadPlacedObject(self);
    if (self->anchorId != -1) {
        self->anchor = (void*)FindFirstObjectById(self->world, 4, self->anchorId, self);
    } else {
        self->anchor = (void*)FindFirstObjectByIdGathered(self->world, 2, CLASS_POINT_OBJECT, self);
    }
    self->tuneObject = (EntryTableObject*)FindFirstObjectById(self->world, 4, self->tuneObjectId, self);
}

// Handles the placed-object notification and keeps the current target follower's list of
// followables (the zones the player is in) in step: appends this object when its zone activates,
// removes it when it deactivates or the object is taken out.
void HandleFollowableObjectNotification(FollowableObject* self, s32 kind, void* arg)
{
    HandlePlacedObjectNotification(self, kind, arg);
    switch (kind)
    {
    case FOLLOWER_NOTIFY_REMOVED:
        if (g_currentTargetFollower != 0)
        {
            if (IsInList(&g_currentTargetFollower->followables, self) != 0)
            {
                RemoveFromList(&g_currentTargetFollower->followables, self);
            }
        }
        break;
    case FOLLOWER_NOTIFY_ZONE_ACTIVATED:
        if (g_currentTargetFollower != 0)
        {
            AppendToList(&g_currentTargetFollower->followables, self);
        }
        break;
    case FOLLOWER_NOTIFY_ZONE_DEACTIVATED:
        if (g_currentTargetFollower != 0)
        {
            RemoveFromList(&g_currentTargetFollower->followables, self);
        }
        break;
    }
}
