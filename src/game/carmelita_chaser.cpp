// SPDX-License-Identifier: CC0-1.0
// Carmelita as she chases Sly in the chase jobs (class 0x47, include/carmelita_chaser.h; "the
// follower" below, after the zones it follows), the Carmelita attack pattern (0x64) that gives her
// target points and firing settings, and the Carmelita perch zone (0x2A) that gives her the perch
// to leap to and its attack pattern. Its name is ours, after the class most of its code serves.
#include "common.h"
#include "switched_collider.h"
#include "draw_forwarding_object.h"
#include "carmelita_attack_pattern.h"
#include "trigger_volume.h"
#include "explosive.h"
#include "carmelita_chaser.h"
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
#include "vu0.h"
#include "object_finder.h"
#include "class_id.h"
#include "object_message.h"
#include "functions/collider.h"
#include "functions/matrix.h"
#include "functions/object_pool.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/climbable.h"
#include "functions/object_list.h"
#include "functions/pose_source.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/switched_collider.h"
#include "functions/world.h"
#include "math_constants.h"

#ifdef VERSION_EU
// PAL: the voices' key record ids, words 4 apart (StartRandomStreamVoice).
extern const s32 g_streamVoiceKeys[7];
#else
extern const KeyRecord g_streamVoiceKeys[7];
#endif

extern "C" f32 ArctangentOfRatio(f32 y, f32 x);

// This file's functions, called before their definitions.
void FollowObjectById(CarmelitaChaser* self, s32 objectId);
void SetFollowedObject(CarmelitaChaser* self, CarmelitaPerchZone* followable);
void PlaceCarmelitaChaserOnFollowed(CarmelitaChaser* self);
void SetCarmelitaChaserMode(CarmelitaChaser* self, s32 mode);
void PlayPendingFollowerSound(CarmelitaChaser* self);
s32 ChooseCarmelitaChaserMode(CarmelitaChaser* self);
void* ChooseAttackPatternTarget(CarmelitaAttackPattern* self);

// The state walker's target keys, one per mode (and clip variant).
enum FollowerStateKey {
    FOLLOWER_KEY_TURN = 0x2EF,
    FOLLOWER_KEY_LEAP = 0x2F0,
    FOLLOWER_KEY_LAUNCH_0 = 0x2F1,    // attack pattern follower mode 0 (and others)
    FOLLOWER_KEY_LAUNCH_1 = 0x2F2,    // attack pattern follower mode 1
    FOLLOWER_KEY_IDLE = 0x2F3,
    FOLLOWER_KEY_ATTACK = 0x2F4,      // attack pattern follower modes other than 0 and 1, or mode 0 at random
    FOLLOWER_KEY_ATTACK_0 = 0x2F5,    // attack pattern follower mode 0
    FOLLOWER_KEY_ATTACK_1 = 0x2F6     // attack pattern follower mode 1
};

// The codes of the animation markers (notification 0x13) the follower acts on.
enum FollowerMarkerCode {
    FOLLOWER_MARKER_LAUNCH_ITEM = 0x2FD,  // launch the pool item at the look target
    FOLLOWER_MARKER_VOICE = 0x2FE,        // start a random voice line, 20 times in 101 (StartRandomStreamVoice)
    FOLLOWER_MARKER_ATTACK = 0x2FF,       // back to attacking
    FOLLOWER_MARKER_LEAP = 0x300          // leap at the followed object
};

#define ENTRY_TABLE_CAPACITY 16         // CarmelitaAttackPattern::entries: its target points

// The Carmelita chaser (class 0x47), the attack pattern (0x64) and the perch zone
// (0x2A): the current follower, the two link tables of class 0x47 and the two floats
// LaunchPoolItemAtTarget reads.
CarmelitaChaser* g_currentCarmelitaChaser = NULL;
s32 g_carmelitaChaserLoadLinks[16] = { 0x0, 0x2EE, offsetof(CarmelitaChaser, stateGraph), 0x0, 0x2F8, offsetof(CarmelitaChaser, f57C), 0x0, 0x2F9, offsetof(CarmelitaChaser, f580), 0x0, 0x2FB, offsetof(CarmelitaChaser, f588), 0x0, 0x2FC, offsetof(CarmelitaChaser, f58C), 0x0 };
s32 g_carmelitaChaserResolveLinks[6] = { 0x0, 0x2FA, offsetof(CarmelitaChaser, f584), 0x0, 0x2F7, offsetof(CarmelitaChaser, heightObject) };
f32 g_followerLaunchLifetimeScale[2] = { 1.25f, 1.5f };

// Initializes the collider and sets the follower's defaults (no followed id, no mode, 3000 and
// 1000 for its sound ranges, its tune values) and clears the current Carmelita chaser.
void InitCarmelitaChaser(CarmelitaChaser* self)
{
    InitCollider(self);
    self->followedObjectId = -1;
    self->mode = -1;
    self->soundFarRange = 3000.0f;
    self->soundNearRange = 1000.0f;
    SetListLinkOffset(&self->followables, offsetof(CarmelitaPerchZone, followablesLink));
    ChaserTuning* tuning = &self->tuning;
    tuning->maxSpin = 25.0f;
    tuning->spinUpTime = 0.25f;
    tuning->startSpin = 0.0f;
    g_currentCarmelitaChaser = NULL;
}

// Loads a Carmelita chaser: the collider data, its links, and the lead time of the state graph's
// transition from the turn key to the leap key.
void LoadCarmelitaChaserRecords(CarmelitaChaser* self, BufferedStream* stream)
{
    s32 i;
    LoadCollider(self, stream);
    ResolveObjectLinks(self, 5, (ObjectLink*)g_carmelitaChaserLoadLinks);
    // Find the turn-to-leap edge
    for (i = 0; i < self->stateGraph->count; i++) {
        FollowerStateEdge* edge = &self->stateGraph->items[i];
        if (GetStateEntryKey((StateGraph*)self->stateGraph, edge->a) == FOLLOWER_KEY_TURN && GetStateEntryKey((StateGraph*)self->stateGraph, edge->b) == FOLLOWER_KEY_LEAP) {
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
void ResolveCarmelitaChaserLinks(CarmelitaChaser* self)
{
    Vec4 heightObjectPos;

    StartPlacedObject(self);
    ResolveObjectLinks(self, 2, (ObjectLink*)g_carmelitaChaserResolveLinks);
    self->stateWalker = CreateStateWalker((StateGraph*)self->stateGraph, self, -1, 1);
    self->launchPool = (ObjectPool*)FindFirstObjectOfClass(self->world, OBJECT_SEARCH_DESCENDANTS, CLASS_OBJECT_POOL, self);
    ConvertPositionToWorld(self->heightObject, &heightObjectPos);
    self->heightOffset = self->worldPos.z - heightObjectPos.z;
    if (self->followedObjectId != -1)
    {
        FollowObjectById(self, self->followedObjectId);
    }
    self->colliderFlags |= COLLIDER_FLAG_BODY_UNTOUCHABLE;
    self->trailObject = (TransformObject*)CreateTypedRecord(CLASS_TRANSFORM_OBJECT, g_currentWorld, NULL, 0x302, -1);
}

// Remembers the id, finds that perch zone and, if it exists, follows it and puts the follower on
// its perch, attacking when the zone has an attack pattern and idle when it has none.
void FollowObjectById(CarmelitaChaser* self, s32 objectId)
{
    self->followedObjectId = objectId;
    CarmelitaPerchZone* followable = (CarmelitaPerchZone*)FindNearestObjectById(self->world, objectId, self);
    if (followable != NULL) {
        SetFollowedObject(self, followable);
        PlaceCarmelitaChaserOnFollowed(self);
        if (followable->tuneObject != NULL) {
            SetCarmelitaChaserMode(self, FOLLOWER_MODE_ATTACK);
        } else {
            SetCarmelitaChaserMode(self, FOLLOWER_MODE_IDLE);
        }
    }
}

// Steps the collider and, unless stepping is halted, turns the collider toward a rotation about
// the up axis by the follower's heading.
void StepCarmelitaChaser(CarmelitaChaser* self, f32 dt)
{
    Mat3U facing;

    StepCollider(self, dt);
    if (self->stepHalted != 0) {
        return;
    }
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, (Mat3*)&facing);
    TurnColliderTowardRotation((Collider*)self, dt, (Mat3*)&facing, &self->tuning.maxSpin);
}

// Per-frame update: updates the collider and any pending sound; only the current Carmelita chaser
// goes on, changing mode until the chosen mode is stable and, while at an anchor, turning its
// heading toward the active switched collider (the player).
void UpdateCarmelitaChaser(CarmelitaChaser* self, f32 dt)
{
    UpdateCollider(self, dt);
    PlayPendingFollowerSound(self);
    if (self != g_currentCarmelitaChaser) {
        return;
    }
    s32 mode;
    while ((mode = ChooseCarmelitaChaserMode(self)) != self->mode) {
        SetCarmelitaChaserMode(self, mode);
    }
    switch (mode) {
    case FOLLOWER_MODE_TURN:
    case FOLLOWER_MODE_LEAP:
    case FOLLOWER_MODE_LAUNCH:
        break;
    case FOLLOWER_MODE_ATTACK:
    case FOLLOWER_MODE_IDLE:
        Collider* player = (Collider*)GetActiveSwitchedCollider();
        if (player == NULL) {
            return;
        }
        Vec4 toPlayer;
        Vu0::Q(toPlayer) = Vu0::Sub(Vu0::Q(player->worldPos), Vu0::Q(self->worldPos));
        self->heading = ArctangentOfRatio(toPlayer.y, toPlayer.x);
        break;
    }
}

// Chooses the follower's next mode from the current one: on a perch it follows the newest perch
// zone that is on (the player is in it) and decides whether to attack, launch or leap; the leap's
// two phases end at their set times.
s32 ChooseCarmelitaChaserMode(CarmelitaChaser* self)
{
    CarmelitaPerchZone* newest;
    Collider* player;
    s32 mode = self->mode;
    switch (mode) {
    case FOLLOWER_MODE_ATTACK:
    case FOLLOWER_MODE_IDLE: {
        // The newest perch zone that is on becomes the followed one: on the same perch, or within
        // 5 of a new one, it stays put; otherwise it turns to leap there.
        newest = (CarmelitaPerchZone*)self->followables.tail;
        if (newest != self->followedObject) {
            if (newest == NULL) {
                mode = FOLLOWER_MODE_IDLE;
            } else if (self->followedObject != NULL && newest->anchor == self->followedObject->anchor) {
                mode = FOLLOWER_MODE_IDLE;
                if (newest->tuneObject != NULL) {
                    mode = FOLLOWER_MODE_ATTACK;
                }
            } else {
                Vec4 anchorPos;
                ConvertPositionToWorld(newest->anchor, &anchorPos);
                u128 toAnchor = Vu0::Sub(Vu0::Q(anchorPos), Vu0::Q(self->worldPos));
                f32 distance = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(toAnchor, toAnchor)));
                if (distance < 5.0f) {
                    mode = FOLLOWER_MODE_IDLE;
                    if (newest->tuneObject != NULL) {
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
        if (player != NULL && player == (Collider*)g_player) {
            if (((SwitchedCollider*)player)->desc05()->getHitPhase((SwitchedCollider*)player) == 0) {
                if (mode == FOLLOWER_MODE_IDLE && self->followedObject != NULL) {
                    if (self->followedObject->tuneObject != NULL) {
                        mode = FOLLOWER_MODE_ATTACK;
                    }
                }
            } else if (mode == FOLLOWER_MODE_ATTACK) {
                mode = FOLLOWER_MODE_IDLE;
            }
        }
        // When the launch interval is up and the pool has an item, launch at a target point of the
        // attack pattern.
        if (player != NULL && mode == FOLLOWER_MODE_ATTACK && self->nextLaunchTime < g_gameTime) {
            if (self->launchPool != NULL && HasObjectPoolChoice(self->launchPool) != 0) {
                void* target = ChooseAttackPatternTarget(self->followedObject->tuneObject);
                if (target != NULL) {
                    self->lookTarget = (BaseObject*)target;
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
            if (self->followedObject->tuneObject != NULL) {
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

// Makes the perch zone the followed one (nothing if it is already); when its attack pattern differs
// it records it and sets the trail countdown to 3, and passes the pattern's mode to the launch pool.
void SetFollowedObject(CarmelitaChaser* self, CarmelitaPerchZone* followable)
{
    if (followable == self->followedObject) {
        return;
    }
    CarmelitaAttackPattern* tune = NULL;
    if (followable != NULL) {
        tune = followable->tuneObject;
    }
    // A new attack pattern: the trail countdown starts over; the pattern picks the pool's item, and
    // sound level 0x6B (the guards' alert level) holds while there is one.
    if (tune != self->lastTune) {
        self->lastTune = tune;
        self->trailCountdown = 3;
    }
    self->followedObject = followable;
    if (tune != NULL) {
        self->launchPool->entryIndex = followable->tuneObject->followerMode;
        ChooseObjectPoolItem(self->launchPool);
        if (self->soundLevel != NULL) {
            return;
        }
        self->soundLevel = PushSoundLevel(0x6B);
    } else {
        if (self->soundLevel != NULL) {
            RemoveSoundLevelAndRecompute(self->soundLevel);
            self->soundLevel = NULL;
        }
    }
}

// Launches the chosen shot of the follower's pool at the object it looks at (on the launch-item
// marker): from the pool's launch transform, with a velocity worked out from the attack pattern's
// firing settings by the shot's class, then sets when the next launch may go.
void LaunchPoolItemAtTarget(CarmelitaChaser* self)
{
    Vec4 targetPos;
    Vec4 launchPos;
    Mat3 launchRot;
    // The look target, and where and how the chosen item leaves the pool.
    GetObjectWorldPosition(self->lookTarget, &targetPos);
    ObjectPool* pool = self->launchPool;
    SteeredShot* item = (SteeredShot*)pool->chosenObject;
    ObjectPoolLaunch* launch = &pool->launch;
    ObjectPoolTarget* poolTarget = &pool->target;
    if (item == NULL) {
        return;
    }
    GetObjectPoolLaunchTransform(launch, &launchPos, launchRot.r, NULL);
    CarmelitaAttackPattern* tune = self->followedObject->tuneObject;
    // A straight shot: straight at the target, its speed changing from start to end so that it
    // arrives after the flight time.
    if (IsObjectOfKind((BaseObject*)item, CLASS_STRAIGHT_SHOT) != 0) {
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
    // A homing shot: thrown straight up, then curving onto its target to arrive after the
    // flight time, falling at the drop speed.
    } else if (IsObjectOfKind((BaseObject*)item, CLASS_HOMING_SHOT) != 0) {
        Vu0::Q(pool->launch.velocity) = Vu0::MulX(Vu0::Q(g_unitZVector), Vu0::ScalarAt(tune->launchSpeed));
        Vu0::Q(item->goalVelocity) = Vu0::MulX(Vu0::Q(g_unitZVector), Vu0::Scalar(-tune->dropSpeed));
        item->glideSpeed = tune->flightTime;
    // Anything else: a ballistic arc at the launch angle, gravity scaled so the flight takes the
    // flight time.
    } else {
        Vec4 dir;
        if (ComputeBallisticLaunchVelocity(tune->launchAngle, &launchPos, &targetPos, &dir, NULL) == 0) {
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
void PlaceCarmelitaChaserOnFollowed(CarmelitaChaser* self)
{
    Vec3 anchorPos;
    SetColliderAnchors(self, 3, NULL, 3, NULL);
    self->desc02()->setVelocity(self, &g_zeroVector);
    self->desc02()->setSpin(self, &g_zeroVector);
    ConvertPositionToWorld(self->followedObject->anchor, (Vec4*)&anchorPos);
    anchorPos.z = anchorPos.z + self->heightOffset;
    self->desc02()->setPosition(self, (Vec4*)&anchorPos);
}

// Throws the follower at the followed object: the target is the anchor's position raised by
// heightOffset, the ballistic launch velocity to it is computed and applied, and the arrival time
// (now plus distance / speed) and the end of the first phase (arrival minus leadTime) are stored.
void LaunchCarmelitaChaserAtFollowed(CarmelitaChaser* self)
{
    Vec4 target;
    Vec4 velocity;
    Vec4 toTarget;
    ConvertPositionToWorld(self->followedObject->anchor, &target);
    target.z = target.z + self->heightOffset;
    ComputeBallisticLaunchVelocity(0.5f, &self->worldPos, &target, &velocity, self);
    SetColliderAnchors(self, 0, NULL, 3, NULL);
    self->desc02()->setVelocity(self, &velocity);
    Vu0::Q(toTarget) = Vu0::Sub(Vu0::Q(target), Vu0::Q(self->worldPos));
    f32 groundDistance = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(toTarget), Vu0::Q(toTarget))));
    f32 groundSpeed = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(velocity), Vu0::Q(velocity))));
    f32 arrival = g_gameTime + groundDistance / groundSpeed;
    self->arrivalTime = arrival;
    self->phaseOneEndTime = arrival - self->leadTime;
}

// With a 20 in 101 chance (a roll of 0 to 100 below 20), when voices are enabled and none is
// playing, opens one of the seven stream voice keys (RandomIntInRange(0, 6) includes both ends) at
// random and marks the voice pending (PAL: by its key record id, through GetLoadedKeyRecord).
void StartRandomStreamVoice(CarmelitaChaser* self)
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
#ifdef VERSION_EU
    const s32* voiceIds = g_streamVoiceKeys;
    roll = RandomIntInRange(0, 6);
    StartStreamVoice((KeyRecord*)GetLoadedKeyRecord(voiceIds[roll]));
#else
    roll = RandomIntInRange(0, 6);
    StartStreamVoice((KeyRecord*)&g_streamVoiceKeys[roll]);
#endif
    self->voicePending = 1;
}

// When a voice is pending and the stream voice has finished loading, clears the pending flag and
// places the stream voice at the follower with its far and near ranges.
void PlayPendingFollowerSound(CarmelitaChaser* self)
{
    if (self->voicePending != 0) {
        if (CheckStreamVoicePending() == 0) {
            self->voicePending = 0;
            PlaceStreamVoiceAtObject(self, NULL, self->soundFarRange, self->soundNearRange);
        }
    }
}

// On an animation marker, acts on the marker's code: launches a pool item at the look target,
// may start a random voice line, goes back to attacking, or leaps at the followed object.
void HandleCarmelitaChaserNotification(CarmelitaChaser* self, s32 kind, ObjectNotice* packet)
{
    HandlePlacedObjectNotification(self, kind, packet);
    if (kind != OBJECT_NOTIFY_ANIMATION_MARKER) {
        return;
    }
    switch (packet->code) {
    case FOLLOWER_MARKER_LEAP:
        LaunchCarmelitaChaserAtFollowed(self);
        break;
    case FOLLOWER_MARKER_LAUNCH_ITEM:
        LaunchPoolItemAtTarget(self);
        break;
    case FOLLOWER_MARKER_ATTACK:
        SetCarmelitaChaserMode(self, FOLLOWER_MODE_ATTACK);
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
void SetCarmelitaChaserMode(CarmelitaChaser* self, s32 mode)
{
    s32 key;
    if (self->mode == mode) {
        return;
    }
    if (self->mode == FOLLOWER_MODE_LEAP) {
        PlaceCarmelitaChaserOnFollowed(self);
    }
    self->mode = mode;
    self->modeStartTime = g_gameClock.time;
    switch (mode) {
    // Turning to leap: face the followed object's anchor; the leap times are not set yet.
    case FOLLOWER_MODE_TURN: {
        Vec4 anchorPos;
        Vec4 toAnchor;
        key = FOLLOWER_KEY_TURN;
        ConvertPositionToWorld(self->followedObject->anchor, &anchorPos);
        Vu0::Q(toAnchor) = Vu0::Sub(Vu0::Q(anchorPos), Vu0::Q(self->worldPos));
        self->heading = ArctangentOfRatio(toAnchor.y, toAnchor.x);
        self->arrivalTime = F32_MAX;
        self->phaseOneEndTime = F32_MAX;
        break;
    }
    // Launching: every few launches (the trail countdown) aim at a trail object put where the
    // player stands, otherwise at a target point of the attack pattern; face it.
    case FOLLOWER_MODE_LAUNCH: {
        Vec4 targetPos;
        Vec4 toTarget;
        GetActiveSwitchedCollider();
        CarmelitaAttackPattern* tune = self->followedObject->tuneObject;
        if (self->trailCountdown <= 0) {
            self->lookTarget = self->trailObject;
            TransformObject* trail = (TransformObject*)self->trailObject;
            trail->pos = g_player->worldPos;
            trail = self->trailObject;
            trail->rot.r[0] = g_identityMatrix.r[0];
            trail->rot.r[1] = g_identityMatrix.r[1];
            trail->rot.r[2] = g_identityMatrix.r[2];
            self->trailCountdown = RandomIntInRange(1, 3);
        } else {
            self->lookTarget = (BaseObject*)ChooseAttackPatternTarget(tune);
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
        GetObjectWorldPosition(self->lookTarget, &targetPos);
        Vu0::Q(toTarget) = Vu0::Sub(Vu0::Q(targetPos), Vu0::Q(self->worldPos));
        self->heading = ArctangentOfRatio(toTarget.y, toTarget.x);
        break;
    }
    // Leaping: no launch until a second after take-off.
    case FOLLOWER_MODE_LEAP:
        self->nextLaunchTime = g_gameClock.time + 1.0f;
        key = FOLLOWER_KEY_LEAP;
        break;
    // Attacking with the attack pattern: the clip by its follower mode (mode 0 picks one of two at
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
    SetStateWalkerTarget(self->stateWalker, key);
}

// Makes follower the current Carmelita chaser (a global).
void SetCurrentCarmelitaChaser(CarmelitaChaser* follower)
{
    g_currentCarmelitaChaser = follower;
}

// Clears the current Carmelita chaser, whichever it was.
void ClearCurrentCarmelitaChaser(CarmelitaChaser* follower)
{
    g_currentCarmelitaChaser = NULL;
}

// The attack pattern's init method: initializes the placed object and sets its firing settings
// (2.25, 2, 0.8, 4, 0.5, 1000, 2000).
void InitCarmelitaAttackPattern(CarmelitaAttackPattern* self)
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

// The attack pattern's load method: loads the placed object and gathers up to 16 transform objects
// (class 0x73) among its descendants (search flags OBJECT_SEARCH_TRUE_COUNT |
// OBJECT_SEARCH_DESCENDANTS, 0x201) into its entries, its target points, storing their count.
void LoadEntryTable(CarmelitaAttackPattern* self, BufferedStream* stream)
{
    LoadPlacedObject(self, stream);
    s32 count = GatherObjectsOfClass(self->world, OBJECT_SEARCH_TRUE_COUNT | OBJECT_SEARCH_DESCENDANTS, CLASS_TRANSFORM_OBJECT, self, ENTRY_TABLE_CAPACITY, self->entries);
    self->entryCount = count;
    if ((u32)count > ENTRY_TABLE_CAPACITY) {
        self->entryCount = ENTRY_TABLE_CAPACITY;
    }
}

// Starts the placed object and then takes it out of its parent.
void StartCarmelitaAttackPattern(CarmelitaAttackPattern* self)
{
    StartPlacedObject(self);
    self->desc->removeFromParent(self);
}

// Picks a target point of the attack pattern by its pickMode: a random one, or the one nearest the
// active switched collider (the player); any other mode, or no target points, gives 0.
void* ChooseAttackPatternTarget(CarmelitaAttackPattern* self)
{
    if (self->entryCount > 0) {
        if (self->pickMode != ENTRY_PICK_NEAREST) {
            if (self->pickMode != ENTRY_PICK_RANDOM) {
                return NULL;
            }
            s32 pick = RandomIntInRange(0, self->entryCount - 1);
            void** entries = (void**)self->entries;
            return entries[pick];
        }
        f32 nearest = F32_MAX;
        void* found = NULL;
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
    return NULL;
}

// The perch zone's init method: initializes the trigger volume and clears the zone duration and
// the two ids (perch and attack pattern) to -1.
void InitCarmelitaPerchZone(CarmelitaPerchZone* self)
{
    InitTriggerVolume(self);
    self->zone.duration = 0;
    self->anchorId = -1;
    self->tuneObjectId = -1;
}

// The perch zone's post-load: finishes loading the placed object and finds its perch (by its own
// id, or its first point object child when it has none) and its attack pattern.
void ResolveCarmelitaPerchZoneLinks(CarmelitaPerchZone* self)
{
    PostLoadPlacedObject(self);
    if (self->anchorId != -1) {
        self->anchor = (BaseObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST, self->anchorId, self);
    } else {
        self->anchor = (BaseObject*)FindFirstObjectOfClass(self->world, OBJECT_SEARCH_CHILDREN, CLASS_POINT_OBJECT, self);
    }
    self->tuneObject = (CarmelitaAttackPattern*)FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST, self->tuneObjectId, self);
}

// The perch zone's notification handler: handles the placed-object notification and keeps the
// current Carmelita chaser's list of perch zones that are on (the zones the player is in) in step:
// appends this zone when it activates, removes it when it deactivates or the object is taken out.
void HandleCarmelitaPerchZoneNotification(CarmelitaPerchZone* self, s32 kind, void* arg)
{
    HandlePlacedObjectNotification(self, kind, arg);
    switch (kind)
    {
    case OBJECT_NOTIFY_DETACHED:
        if (g_currentCarmelitaChaser != NULL)
        {
            if (IsInList(&g_currentCarmelitaChaser->followables, self) != 0)
            {
                RemoveFromList(&g_currentCarmelitaChaser->followables, self);
            }
        }
        break;
    case OBJECT_NOTIFY_ZONE_ACTIVATED:
        if (g_currentCarmelitaChaser != NULL)
        {
            AppendToList(&g_currentCarmelitaChaser->followables, self);
        }
        break;
    case OBJECT_NOTIFY_ZONE_DEACTIVATED:
        if (g_currentCarmelitaChaser != NULL)
        {
            RemoveFromList(&g_currentCarmelitaChaser->followables, self);
        }
        break;
    }
}
