// SPDX-License-Identifier: CC0-1.0
// The submarine Sly drives in Treasure in the Depths: how it takes the two sticks, its states and its
// gun's, its engine and wake, and how it pushes against the ground, the chests and the crabs.
#include "common.h"
#include "class_id.h"
#include "screen_fade.h"
#include "vu0.h"
#include "effect_spawner.h"
#include "camera.h"
#include "submarine.h"
#include "object_link.h"
#include "object_message.h"
#include "pad_record.h"
#include "animation.h"
#include "heading_direction.h"
#include "pose_source.h"
#include "ramp_profile.h"
#include "object_finder.h"
#include "playing_sound.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/effect_spawner.h"
#include "functions/object_finder.h"
#include "functions/matrix.h"
#include "functions/level_exit.h"
#include "functions/placed_object.h"
#include "functions/animation.h"
#include "functions/object_class.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/controllable.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/world.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/submarine.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "sound_effect_id.h"
#include "level_data_ids.h"
#include "state_walker.h"
#include "normalize.h"

// The submarine's gun (Submarine::aimState): it fires while the right stick is pushed.
enum SubmarineAimState {
    SUBMARINE_AIM_NONE = -1,        // before the first state
    SUBMARINE_AIM_RESTING = 0,
    SUBMARINE_AIM_AIMING = 1,
};

// How far the left stick must be pushed to turn the submarine, and the right one to fire.
#define SUBMARINE_MOVE_STICK_THRESHOLD 0.3f
#define SUBMARINE_AIM_STICK_THRESHOLD 0.8f

// How far the engine and the gun's motor are heard, and up to where at full volume.
#define SUBMARINE_LOOP_FAR_RANGE 10000.0f
#define SUBMARINE_LOOP_NEAR_RANGE 6000.0f
// The same for the gun's shots.
#define SUBMARINE_FIRE_FAR_RANGE 12000.0f
#define SUBMARINE_FIRE_NEAR_RANGE 8000.0f

ObjectLink g_submarineLoadLinks[] = {
    { OBJECT_LINK_OPTIONAL, SUBMARINE_GRAPH_ID, offsetof(Submarine, stateGraph) },
    { OBJECT_LINK_OPTIONAL, SUBMARINE_AIM_GRAPH_ID, offsetof(Submarine, aimStateGraph) },
};

ObjectLink g_submarineStartLinks[] = {
    { OBJECT_LINK_NO_START, SUBMARINE_GUN_ID, offsetof(Submarine, gun) },
    { OBJECT_LINK_NO_START, SUBMARINE_WAKE_ID, offsetof(Submarine, wakeRoot) },
    { OBJECT_LINK_NO_START, SUBMARINE_LEFT_GUN_SPAWNER_ID, offsetof(Submarine, leftGunSpawner) },
    { OBJECT_LINK_NO_START, SUBMARINE_RIGHT_GUN_SPAWNER_ID, offsetof(Submarine, rightGunSpawner) },
    { OBJECT_LINK_OPTIONAL, SUBMARINE_START_CLIP, offsetof(Submarine, startAnimation) },
    { OBJECT_LINK_OPTIONAL, SUBMARINE_EXIT_CLIP, offsetof(Submarine, exitAnimation) },
};

RampProfile g_submarineTurnRamp = { { 20.0f, 0.0f, 0.3f }, 0.0f };

void InitSubmarine(Submarine* self)
{
    InitControllable(self);
    self->state = SUBMARINE_STATE_NONE;
    self->topSpeed = 2000.0f;
    self->aimState = SUBMARINE_AIM_NONE;
}

void LoadSubmarine(Submarine* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, ARRAY_COUNT(g_submarineLoadLinks), g_submarineLoadLinks);
}

// Starts the submarine on its start animation. Without a chest hunt manager it leaves the level.
void StartSubmarine(Submarine* self)
{
    StartPlacedObject(self);
    if (self->chestHunt) {
        ResolveObjectLinks(self, ARRAY_COUNT(g_submarineStartLinks), g_submarineStartLinks);
        SetColliderAnchors(self, ANCHOR_FREE, NULL, ANCHOR_LOCKED, NULL);
        if (self->stateGraph) {
            self->stateWalker = CreateStateWalker(self->stateGraph, self, STATE_WALKER_KEY_NONE, 0);
        }
        if (self->aimStateGraph) {
            self->aimStateWalker = CreateStateWalker(self->aimStateGraph, self, STATE_WALKER_KEY_NONE,
                                                     ANIMATION_PLAYER_FOLLOW_CURVES);
        }
        self->wakeSpawnerCount = GatherObjectsOfClass(g_currentWorld, OBJECT_SEARCH_DESCENDANTS, CLASS_EFFECT_SPAWNER,
                                                      self->wakeRoot, SUBMARINE_WAKE_SPAWNER_CAPACITY, self->wakeSpawners);
        SetSubmarineState(self, SUBMARINE_STATE_STARTING);
        SetSubmarineAimState(self, SUBMARINE_AIM_RESTING);
    } else {
        self->desc->removeFromParent(self);
    }
}

extern const RampProfile g_submarineGunTurnRamp = { { 30.0f, 0.0f, 0.2f }, 0.0f };

// Drives the submarine from the pad: the left stick sets its velocity, the right one the way its
// gun turns.
void ControlSubmarine(Submarine* self, PadRecord* pad, f32 dt)
{
    Mat3 rot;
    if (self->stateAnimDone != 0) {
        StopAnimationPlayer(self->stateAnimPlayer);
        self->stateAnimPlayer = NULL;
        self->stateAnimDone = 0;
    }
    ReadSubmarineInput(self, pad);
    ComputePolarOffset(&self->moveVelocity, self->heading, self->moveStickLength * self->topSpeed, 0.0f);
    RampProfileHead ramp = g_submarineGunTurnRamp.ramp;
    f32 yaw = GetRotationHeading(self->gun->worldRot);
    yaw = ApproachAngleWithRamp(yaw, self->aimHeading, g_gameClock.dt, &ramp, NULL);
    BuildYawPitchMatrix(yaw, 0.0f, &rot);
    TransformRotationBetweenFrames(NULL, self, &rot, &rot);
    self->gun->descriptor()->setRotation(self->gun, &rot);
}

// Updates the submarine. While an animation drives it, it takes the animation's position and
// velocity; on the exit animation it does not jump there but closes the distance along a ramp.
void UpdateSubmarine(Submarine* self, f32 dt)
{
    UpdateControllable(self, dt);
    if (HasSelfDrivenPoseSource(self)) {
        Vec4 pos;
        Vec4 vel;
        Vec4 toTarget;
        Vec4 dir;
        Vec4 sideVel;
        RampProfile profile;
        f32 rampSpeed;
        self->positionSource->vt->getPosition(self->positionSource, 0.0f, &pos, &vel);
        if (self->state == SUBMARINE_STATE_EXITING) {
            Vu0::Q(toTarget) = Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->pos));
            dir = toTarget;
            f32 distance;
            Vu0::Set(dir, NormalizeOrWithLength(Vu0::Vec::Of(dir), Vu0::Vec::Of(g_unitXVector), distance));
            // The target's speed away adds to the ramp's; the rest of its velocity is kept as is.
            f32 speedAway = SplitVectorAlongAxis(&vel, &dir, NULL, &sideVel);
            RampProfile* limits = self->positionRamp;
            profile.ramp.maxSpeed = limits->ramp.maxSpeed + speedAway;
            profile.ramp.endSpeed = limits->ramp.endSpeed + speedAway;
            profile.ramp.rampTime = limits->ramp.rampTime;
            f32 covered = ApproachValueWithRamp(0.0f, distance, g_gameClock.dt, &profile.ramp, &rampSpeed);
            Vu0::Q(pos) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(dir), Vu0::Scalar(covered));
            Vu0::Q(vel) = Vu0::MulAddX(Vu0::Q(sideVel), Vu0::Q(dir), Vu0::LoadScalar(rampSpeed));
        }
        self->descriptor()->setPosition(self, &pos);
        self->descriptor()->setVelocity(self, &vel);
        self->heading = ArctangentOfRatio(vel.y, vel.x);
    }
    s32 state;
    while ((state = ChooseSubmarineState(self)) != self->state) {
        SetSubmarineState(self, state);
    }
    s32 aimState;
    while ((aimState = ChooseSubmarineAimState(self)) != self->aimState) {
        SetSubmarineAimState(self, aimState);
    }
    ResetRootRestFrames(self);
}

// Reads the two sticks. One pushed past its threshold also sets its heading, relative to the camera.
void ReadSubmarineInput(Submarine* self, PadRecord* pad)
{
    if (pad->leftStick.magnitude > SUBMARINE_MOVE_STICK_THRESHOLD) {
        ComputeCameraRelativeStickHeading(g_camera, pad, CAMERA_RELATIVE_STICK_LEFT, &self->heading);
    }
    self->moveStickLength = pad->leftStick.magnitude;
    if (pad->rightStick.magnitude > SUBMARINE_AIM_STICK_THRESHOLD) {
        ComputeCameraRelativeStickHeading(g_camera, pad, CAMERA_RELATIVE_STICK_RIGHT, &self->aimHeading);
    }
    self->aimStickLength = pad->rightStick.magnitude;
}

s32 ChooseSubmarineState(Submarine* self)
{
    s32 next = self->state;
    switch (next) {
    case SUBMARINE_STATE_IDLE:
        if (self->moveStickLength > 0.0f) {
            next = SUBMARINE_STATE_MOVING;
        }
        break;
    case SUBMARINE_STATE_MOVING:
        if (self->moveStickLength == 0.0f) {
            next = SUBMARINE_STATE_IDLE;
        }
        break;
    case SUBMARINE_STATE_STARTING:
        if (!self->stateAnimPlayer) {
            next = SUBMARINE_STATE_MOVING;
        }
        break;
    }
    return next;
}

// Switches the submarine's state: its state walker, its wake (none while idle), the start or exit
// animation and the engine's loop sound. Exiting also begins the level exit.
void SetSubmarineState(Submarine* self, s32 state)
{
    s32 oldState = self->state;
    if (oldState == state) {
        return;
    }
    Animation* animation = NULL;
    self->state = state;
    s32 walkerKey = STATE_WALKER_KEY_NONE;
    s32 stopWake = 0;
    s32 loopSound = SOUND_EFFECT_SUBMARINE_ENGINE;
    switch (state) {
    case SUBMARINE_STATE_IDLE:
        walkerKey = SUBMARINE_KEY_IDLE;
        stopWake = 1;
        loopSound = SOUND_EFFECT_NONE;
        break;
    case SUBMARINE_STATE_MOVING:
        walkerKey = SUBMARINE_KEY_MOVING;
        break;
    case SUBMARINE_STATE_STARTING:
        walkerKey = SUBMARINE_KEY_MOVING;
        animation = self->startAnimation;
        break;
    case SUBMARINE_STATE_EXITING:
        walkerKey = SUBMARINE_KEY_MOVING;
        animation = self->exitAnimation;
        BeginLevelExit(0, SCREEN_FADE_STYLE_SLOW);
        break;
    }
    for (s32 i = 0; i < self->wakeSpawnerCount; i++) {
        if (stopWake) {
            StopEffectSpawner(self->wakeSpawners[i]);
        } else {
            ResumeEffectSpawner(self->wakeSpawners[i]);
        }
    }
    if (self->stateWalker) {
        SendStateWalker(self->stateWalker, walkerKey, oldState);
    }
    if (animation) {
        CreateAnimationPlayerForObject(animation, self, 0.0f, 1.0f, ANIMATION_PLAYER_FOLLOW_CURVES, &self->stateAnimPlayer);
    }
    if (self->engineSound) {
        if (loopSound == self->engineSound->entry) {
            return;
        }
        EndPlayingSound(self->engineSound, 0);
        self->engineSound = NULL;
    }
    if (loopSound != SOUND_EFFECT_NONE) {
        StartSoundEffect(loopSound, &self->engineSound, self, NULL, SUBMARINE_LOOP_FAR_RANGE, SUBMARINE_LOOP_NEAR_RANGE,
                         0.5f, 0.0f, 0.0f, NULL, NULL);
    }
}

s32 ChooseSubmarineAimState(Submarine* self)
{
    s32 next = self->aimState;
    switch (next) {
    case SUBMARINE_AIM_RESTING:
        if (self->aimStickLength >= SUBMARINE_AIM_STICK_THRESHOLD) {
            next = SUBMARINE_AIM_AIMING;
        }
        break;
    case SUBMARINE_AIM_AIMING:
        if (self->aimStickLength < SUBMARINE_AIM_STICK_THRESHOLD) {
            next = SUBMARINE_AIM_RESTING;
        }
        break;
    }
    return next;
}

// Switches the gun's state: its state walker, whose aiming clip fires the two barrels
// (HandleSubmarineNotification), and its loop sound.
void SetSubmarineAimState(Submarine* self, s32 state)
{
    s32 oldState = self->aimState;
    if (oldState == state) {
        return;
    }
    self->aimState = state;
    s32 walkerKey;
    s32 loopSound;
    switch (state) {
    case SUBMARINE_AIM_RESTING:
        walkerKey = SUBMARINE_AIM_KEY_RESTING;
        loopSound = SOUND_EFFECT_NONE;
        break;
    case SUBMARINE_AIM_AIMING:
        walkerKey = SUBMARINE_AIM_KEY_AIMING;
        loopSound = SOUND_EFFECT_SUBMARINE_GUN_AIM;
        break;
    }
    if (self->aimStateWalker) {
        SendStateWalker(self->aimStateWalker, walkerKey, oldState);
    }
    if (self->gunSound) {
        if (loopSound == self->gunSound->entry) {
            return;
        }
        EndPlayingSound(self->gunSound, 0);
        self->gunSound = NULL;
    }
    if (loopSound != SOUND_EFFECT_NONE) {
        StartSoundEffect(loopSound, &self->gunSound, self, NULL, SUBMARINE_LOOP_FAR_RANGE, SUBMARINE_LOOP_NEAR_RANGE,
                         1.0f, 0.0f, 0.0f, NULL, NULL);
    }
}

// Fires a barrel of the gun: its spawner launches a shot.
static inline void FireSubmarineGun(Submarine* self, EffectSpawner** barrel)
{
    StartSoundEffect(SOUND_EFFECT_SUBMARINE_FIRE, NULL, NULL, &self->worldPos, SUBMARINE_FIRE_FAR_RANGE,
                     SUBMARINE_FIRE_NEAR_RANGE, 0.5f, 0.0f, 0.0f, NULL, NULL);
    ResumeEffectSpawner(*barrel);
}

void HandleSubmarineNotification(Submarine* self, s32 kind, ObjectNotice* notice)
{
    HandleControllableNotification(self, kind, notice);
    switch (kind) {
    case OBJECT_NOTIFY_ANIMATION_MARKER:
        switch (notice->code) {
        case SUBMARINE_MARKER_FIRE_LEFT:
            FireSubmarineGun(self, &self->leftGunSpawner);
            break;
        case SUBMARINE_MARKER_FIRE_RIGHT:
            FireSubmarineGun(self, &self->rightGunSpawner);
            break;
        }
        break;
    case OBJECT_NOTIFY_ANIMATION_ENDED:
        if ((AnimationPlayer*)notice == self->stateAnimPlayer) {
            self->stateAnimDone = 1;
        }
        break;
    }
}

void StepSubmarine(Submarine* self, f32 dt)
{
    Mat3 headingRot;
    StepCollider(self, dt);
    BuildYawPitchMatrix(self->heading, 0.0f, &headingRot);
    TurnColliderTowardRotation(self, g_gameClock.dt, &headingRot, &g_submarineTurnRamp.ramp);
}

// Drives the submarine by friction: its velocity at the contact is offset against its drive, except along the
// contact's normal, so that the friction pushes it the way it drives.
void ResolveSubmarineContact(Submarine* self, BodyContact* contact, s32 index)
{
    if (!HasSelfDrivenPoseSource(self)) {
        Vec4* velocity = &contact->end[index].velocity;
        Vec4 drive;
        Vu0::Vec oldVelocity = Vu0::Vec::Of(*velocity);
        Vu0::Q(drive) = Vu0::Sub(Vu0::Q(self->moveVelocity),
                                 Vu0::MulX(Vu0::Q(contact->normal), Vu0::Dot(Vu0::Q(self->moveVelocity),
                                                                             Vu0::Q(contact->normal))));
        Vu0::Q(*velocity) = Vu0::Sub(oldVelocity.q, Vu0::Q(drive));
    }
}

// Makes the ground grip the submarine hard, so that it follows its drive.
void ComputeSubmarineContactMaterial(Submarine* self, BodyContact* contact)
{
    if (HasSelfDrivenPoseSource(self)) {
        return;
    }
    if (contact->normal.z > FLOOR_MIN_NORMAL_Z) {
        contact->friction = 20.0f;
    }
}

// Computes the collider's impulse response. Against a chest or a crab the submarine cannot be moved up or
// down, so it shoves them aside instead of riding up on them.
void ComputeSubmarineImpulseResponse(Submarine* self, s32 mode, BodyContact* contact, s32 side, ActiveSetItem* item,
                                     ImpulseRow* row)
{
    VectorConstraint savedAnchor;
    Collider* other = contact->end[1 - side].body;
    savedAnchor = self->linearAnchor;
    if (other && (IsObjectOfKind(other, CLASS_TREASURE_CHEST) || IsObjectOfKind(other, CLASS_CRAB))) {
        self->linearAnchor.mode = ANCHOR_OFF_AXIS;
        self->linearAnchor.axis = g_unitZVector;
    }
    ComputeColliderImpulseResponse(self, mode, contact, side, item, row);
    self->linearAnchor = savedAnchor;
}

s32 IsSubmarineCameraFree(void)
{
    return 0;
}
