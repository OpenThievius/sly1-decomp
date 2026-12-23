// SPDX-License-Identifier: CC0-1.0
// Treasure in the Depths, the submarine job of Tide of Terror, and the pad's vibration patterns.
//
// The chest hunt manager drops 40 treasure chests into the arena; Sly steers the submarine with the
// left stick and fires its gun with the right one. Shots break a chest open, which counts it.
// Crabs come out of tubes, chase the nearest free chest, grab it and carry it back to the nearest
// free tube; a crab shot on the way drops its chest. Opening every chest wins (the treasure key's
// holder opens); a single chest carried into a tube loses, and the try-again page opens.
#include "common.h"
#include "class_id.h"
#include "game_clock.h"
#include "screen_fade.h"
#include "pause_menu_page.h"
#include "vu0.h"
#include "list_iter.h"
#include "effect_spawner.h"
#include "camera.h"
#include "controllable.h"
#include "crab.h"
#include "treasure_chest.h"
#include "spawn_point.h"
#include "chest_hunt_key_holder.h"
#include "chest_hunt_manager.h"
#include "point_object.h"
#include "step_sequence.h"
#include "screen_element.h"
#include "shapes.h"
#include "object_link.h"
#include "target_binding.h"
#include "game_progress.h"
#include "object_message.h"
#include "object_event.h"
#include "pad_record.h"
#include "animation.h"
#include "pose_source.h"
#include "ramp_profile.h"
#include "object_finder.h"
#include "list_walk.h"
#include "playing_sound.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/collider_span.h"
#include "functions/effect_spawner.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/climbable.h"
#include "functions/assist_controller.h"
#include "functions/object_list.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/controllable.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/world.h"
#include "functions/pause_menu.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/chest_hunt.h"
#include "functions/game_clock.h"
#include "functions/game_progress.h"
#include "functions/global_tables.h"
#include "functions/pad.h"
#include "functions/screen_element_set.h"
#include "clamped_quadratic.h"
#include "math_constants.h"
#include "pad_pattern.h"
#include "pickup.h"
#include "scalar_math.h"
#include "sound_effect_id.h"
#include "libm.h"
#include "level_data_ids.h"
#include "state_walker.h"
#include "unaligned_word.h"

// The submarine's states (Submarine::state).
enum SubmarineState {
    SUBMARINE_STATE_IDLE = 0,      // the left stick is released
    SUBMARINE_STATE_MOVING = 1,
    SUBMARINE_STATE_STARTING = 2,  // its start animation brings it into the arena
    SUBMARINE_STATE_EXITING = 3,   // its exit animation takes it out as the level fades
};

// The submarine's gun (Submarine::aimState): it fires while the right stick is pushed.
enum SubmarineAimState {
    SUBMARINE_AIM_RESTING = 0,
    SUBMARINE_AIM_AIMING = 1,
};

// How far the left stick must be pushed to turn the submarine, and the right one to fire.
#define SUBMARINE_MOVE_STICK_THRESHOLD 0.3f
#define SUBMARINE_AIM_STICK_THRESHOLD 0.8f

#define SOUND_TREASURE_CHEST_BROKEN 0x23
#define SOUND_CRAB_HIT 0x37
#define SOUND_CRAB_DELIVERED 0x51
#define SOUND_SUBMARINE_MOVE_LOOP 0x14D
#define SOUND_CRAB_LEAVES_TUBE 0x14E
#define SOUND_TREASURE_CHEST_HIT 0x14F
#define SOUND_SUBMARINE_GUN_LOOP 0x150
#define SOUND_CRAB_GRABBED 0x151
#define SOUND_SUBMARINE_FIRE 0x152

// The random spots DropTreasureChest tries before it gives up until the next frame.
#define CHEST_DROP_TRIES 8

// How far off its goal a crab may face and still drive at it.
#define CRAB_FACING_TOLERANCE DEGREES_TO_RADIANS(3.0f)

// A crab's states (Crab::state).
enum CrabState {
    CRAB_IN_TUBE = 0,           // in reserve
    CRAB_LEAVING = 1,           // heading for its tube's exit point
    CRAB_WANDERING = 2,         // no chest is free: roams the arena
    CRAB_CHASING = 3,           // heads for its chest
    CRAB_GRABBING = 4,          // touched a chest: plays the grab animation holding it
    CRAB_RETURNING = 5,         // backs up to a tube's exit point with it
    CRAB_DOCKING = 6,           // then backs into the tube
    CRAB_HUNT_LOST = 7,         // the hunt is lost: runs huntLostGraph
    CRAB_HUNT_WON = 8,          // the hunt is won: runs huntWonGraph
    CRAB_HIT = 9,               // shot
    CRAB_GONE = 10,             // back in reserve after a hit
};

// A treasure chest's states (TreasureChest::state): the hits it has taken, one forgotten every
// recoverDelay, then TREASURE_CHEST_BROKEN once they reach its hit limit.
enum TreasureChestState {
    TREASURE_CHEST_UNTOUCHED = 0,
    TREASURE_CHEST_BROKEN = 9,
};

// The key holder's states (ChestHuntKeyHolder::state).
enum ChestHuntKeyHolderState {
    KEY_HOLDER_WAITING = 0,
    KEY_HOLDER_OPENING = 1,
    KEY_HOLDER_FLYING = 2,         // the key flies to the submarine
    KEY_HOLDER_DONE = 3,           // the submarine has the key
};

// Where the vibration setting comes from (g_vibrationSetting): the saved game's option until the
// player changes it, then the player's choice, which holds whatever game is loaded.
enum VibrationSetting {
    VIBRATION_SETTING_UNSET = 0,
    VIBRATION_SETTING_FOLLOW_OPTION = 1,
    VIBRATION_SETTING_ON = 2,
    VIBRATION_SETTING_OFF = 3,
};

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

ObjectLink g_crabLinks[] = {
    { OBJECT_LINK_OPTIONAL, CRAB_ROAM_CLIP, offsetof(Crab, roamAnimation) },
    { OBJECT_LINK_OPTIONAL, CRAB_CARRY_CLIP, offsetof(Crab, carryAnimation) },
    { OBJECT_LINK_OPTIONAL, CRAB_GRAB_CLIP, offsetof(Crab, grabAnimation) },
    { OBJECT_LINK_OPTIONAL, CRAB_HIT_CLIP, offsetof(Crab, hitAnimation) },
    { OBJECT_LINK_OPTIONAL, CRAB_HUNT_LOST_GRAPH_ID, offsetof(Crab, huntLostGraph) },
    { OBJECT_LINK_OPTIONAL, CRAB_HUNT_WON_GRAPH_ID, offsetof(Crab, huntWonGraph) },
};

ObjectLink g_treasureChestLoadLinks[] = {
    { OBJECT_LINK_OPTIONAL, TREASURE_CHEST_GRAPH_ID, offsetof(TreasureChest, stateGraph) },
};

ObjectLink g_treasureChestStartLinks[] = {
    { OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START, TREASURE_CHEST_BUBBLE_SPAWNER_ID, offsetof(TreasureChest, bubbleSpawner) },
};

RampProfile g_treasureChestTurnRamp = { { 2.0f, 0.0f, 0.7f }, 0.0f };

// The keys of the chest's state walker, by TreasureChestState.
s32 g_treasureChestStateKeys[] = {
    TREASURE_CHEST_KEY_UNTOUCHED, TREASURE_CHEST_KEY_HIT_1, TREASURE_CHEST_KEY_HIT_2, TREASURE_CHEST_KEY_HIT_3,
    TREASURE_CHEST_KEY_HIT_4, TREASURE_CHEST_KEY_HIT_5, TREASURE_CHEST_KEY_HIT_6, TREASURE_CHEST_KEY_HIT_7,
    TREASURE_CHEST_KEY_HIT_8, TREASURE_CHEST_KEY_BROKEN
};

ObjectLink g_spawnPointLinks[] = {
    { OBJECT_LINK_OPTIONAL, SPAWN_POINT_GRAPH_ID, offsetof(SpawnPoint, stateGraph) },
};

// The keys of the spawn point's state walker, by SpawnPointState.
s32 g_spawnPointStateKeys[] = { SPAWN_POINT_KEY_IDLE, SPAWN_POINT_KEY_ACTIVE };

ObjectLink g_chestHuntKeyHolderLinks[] = {
    { OBJECT_LINK_OPTIONAL, KEY_HOLDER_OPEN_CLIP, offsetof(ChestHuntKeyHolder, openAnimation) },
};

PadPattern g_padPatterns[] = {
    { 1, { { { 1, 0 }, 0.05f } } },
    { 2, { { { 0, 150 }, 0.05f }, { { 0, 0 }, 0.05f } } },
    { 2, { { { 0, 210 }, 0.05f }, { { 0, 0 }, 0.1f } } },
    { 2, { { { 0, 255 }, 0.1f }, { { 0, 0 }, 0.1f } } },
    { 7, { { { 0, 210 }, 0.1f }, { { 0, 190 }, 0.01f }, { { 0, 170 }, 0.01f }, { { 0, 150 }, 0.01f },
           { { 0, 130 }, 0.01f }, { { 0, 110 }, 0.01f }, { { 0, 0 }, 0.25f } } },
    { 2, { { { 1, 255 }, 0.1f }, { { 1, 0 }, 0.05f } } },
    { 2, { { { 0, 170 }, 0.05f }, { { 0, 0 }, 0.1f } } },
    { 2, { { { 0, 170 }, 0.05f }, { { 0, 0 }, 0.1f } } },
    { 2, { { { 0, 170 }, 0.05f }, { { 0, 0 }, 0.1f } } },
    { 3, { { { 0, 160 }, 0.15f }, { { 0, 0 }, 0.1f }, { { 0, 90 }, 0.05f } } },
    { 5, { { { 0, 255 }, 0.2f }, { { 0, 0 }, 0.08f }, { { 0, 200 }, 0.13f }, { { 0, 0 }, 0.06f },
           { { 0, 150 }, 0.11f } } },
};

s32 g_vibrationSetting = VIBRATION_SETTING_UNSET;

void InitSubmarine(Submarine* self)
{
    InitControllable(self);
    self->state = -1;
    self->topSpeed = 2000.0f;
    self->aimState = -1;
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
    f32 yaw = ArctangentOfRatio(self->gun->worldRot.r[0].y, self->gun->worldRot.r[0].x);
    yaw = ApproachAngleWithRamp(yaw, self->aimHeading, g_gameClock.dt, &ramp, NULL);
    BuildYawPitchMatrix(yaw, 0.0f, &rot);
    TransformRotationBetweenFrames(NULL, self, &rot, &rot);
    self->gun->descriptor()->setRotation(self->gun, &rot);
}

// Vu0::NormalizeOr that also stores the length of v.
static inline u128 NormalizeOrWithLength(u128 v, u128 fallback, f32& length)
{
    u128 len = Vu0::Length(v);
    length = Vu0::ToFloat(len);
    if (length < 0.0001f) {
        return fallback;
    }
    return Vu0::DivX(v, len);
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
            u128 offset = Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->pos));
            Vu0::Q(toTarget) = offset;
            Vu0::Q(dir) = offset;
            f32 distance;
            Vu0::Set(dir, NormalizeOrWithLength(offset, Vu0::Q(g_unitXVector), distance));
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
    if (pad->stickMagnitude > SUBMARINE_MOVE_STICK_THRESHOLD) {
        ComputeCameraRelativeStickHeading(g_camera, pad, CAMERA_RELATIVE_STICK_LEFT, &self->heading);
    }
    self->moveStickLength = pad->stickMagnitude;
    if (pad->secondStickMagnitude > SUBMARINE_AIM_STICK_THRESHOLD) {
        ComputeCameraRelativeStickHeading(g_camera, pad, CAMERA_RELATIVE_STICK_RIGHT, &self->aimHeading);
    }
    self->aimStickLength = pad->secondStickMagnitude;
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
    s32 loopSound = SOUND_SUBMARINE_MOVE_LOOP;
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
        if (oldState == -1) {
            TeleportStateWalker(self->stateWalker, walkerKey);
        } else {
            SetStateWalkerTarget(self->stateWalker, walkerKey);
        }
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
        StartSoundEffect(loopSound, &self->engineSound, self, NULL, 10000.0f, 6000.0f, 0.5f, 0.0f, 0.0f, NULL, NULL);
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
        loopSound = SOUND_SUBMARINE_GUN_LOOP;
        break;
    }
    if (self->aimStateWalker) {
        if (oldState == -1) {
            TeleportStateWalker(self->aimStateWalker, walkerKey);
        } else {
            SetStateWalkerTarget(self->aimStateWalker, walkerKey);
        }
    }
    if (self->gunSound) {
        if (loopSound == self->gunSound->entry) {
            return;
        }
        EndPlayingSound(self->gunSound, 0);
        self->gunSound = NULL;
    }
    if (loopSound != SOUND_EFFECT_NONE) {
        StartSoundEffect(loopSound, &self->gunSound, self, NULL, 10000.0f, 6000.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
    }
}

// Fires a barrel of the gun: its spawner launches a shot.
static inline void FireSubmarineGun(Submarine* self, EffectSpawner** barrel)
{
    StartSoundEffect(SOUND_SUBMARINE_FIRE, NULL, NULL, &self->worldPos, 12000.0f, 8000.0f, 0.5f, 0.0f, 0.0f, NULL, NULL);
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
    if (contact->normal.z > 0.7f) {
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

extern const ChestHuntTuning g_defaultChestHuntTuning = {
    { 2.0f, 5.0f, { 0.0f, 1.0f, 0.0f } },
    { 0.0f, 8.0f, { 0.0f, 1.0f, 0.0f } },
    { { 1.0f, 2.5f }, { 0.1f, 0.3f }, { 0.0f, 1.0f, 0.0f } },
    { { 1.5f, 3.0f }, { 0.15f, 0.4f }, { 0.0f, 1.0f, 0.0f } },
    { 400.0f, 1500.0f, { 0.0f, 1.0f, 0.0f } },
    { 3.0f, 6.0f, { 0.0f, 1.0f, 0.0f } },
};

void InitChestHuntManager(ChestHuntManager* self)
{
    InitPlacedObject(self);
    SetListLinkOffset(&self->claimedChests, offsetof(TreasureChest, chestLink));
    SetListLinkOffset(&self->waitingChests, offsetof(TreasureChest, chestLink));
    SetListLinkOffset(&self->spareChests, offsetof(TreasureChest, chestLink));
    SetListLinkOffset(&self->activeCrabs, offsetof(Crab, crabLink));
    SetListLinkOffset(&self->spareCrabs, offsetof(Crab, crabLink));
    SetListLinkOffset(&self->freeTubes, offsetof(SpawnPoint, link));
    SetListLinkOffset(&self->usedTubes, offsetof(SpawnPoint, link));
    self->chestTemplateId = OBJECT_ID_NONE;
    self->crabTemplateId = OBJECT_ID_NONE;
    self->submarineId = OBJECT_ID_NONE;
    self->keyHolderId = OBJECT_ID_NONE;
    self->variant = CHEST_HUNT_VARIANT_NONE;
    self->state = -1;
    self->chestTotal = 40;
    ChestHuntTuning tuning = g_defaultChestHuntTuning;
    CopyMemory(&self->tunings[0], &tuning, sizeof(tuning));
    CopyMemory(&self->tunings[1], &tuning, sizeof(tuning));
    self->assistCurve = g_constantOneCurve;
    self->innerRadius = 0.0f;
    self->roamRadius = 2300.0f;
    self->chestDropRadius = 1500.0f;
    self->arenaStretchY = 1.46f;
    self->chestDropHeight = 3000.0f;
}

void SetChestHuntChestTemplateId(ChestHuntManager* self, s32 id)
{
    self->chestTemplateId = id;
}

void SetChestHuntCrabTemplateId(ChestHuntManager* self, s32 id)
{
    self->crabTemplateId = id;
}

void SetChestHuntSubmarineId(ChestHuntManager* self, s32 id)
{
    self->submarineId = id;
}

void SetChestHuntKeyHolderId(ChestHuntManager* self, s32 id)
{
    self->keyHolderId = id;
}

void AddChestHuntTubeId(ChestHuntManager* self, s32 id)
{
    self->tubeIds[self->tubeCount++] = id;
}

// Returns the variant of the hunt the level is in, by what the player has already won here.
s32 GetCurrentChestHuntVariant(void)
{
    s32 flags = g_currentLevel->flags;
    if (!(flags & LEVEL_FLAG_VAULT)) {
        if (!(flags & LEVEL_FLAG_KEY)) {
            return CHEST_HUNT_VARIANT_FIRST_VISIT;
        }
        return CHEST_HUNT_VARIANT_KEY_TAKEN;
    }
    return CHEST_HUNT_VARIANT_VAULT_OPEN;
}

// The manager of the level's current variant finds the submarine, the key holder and the tubes, and
// makes enough chests and crabs for either tuning.
void ResolveChestHuntManagerLinks(ChestHuntManager* self)
{
    PostLoadPlacedObject(self);
    if (self->variant != GetCurrentChestHuntVariant()) {
        return;
    }
    self->submarine = (Submarine*)FindNearestObjectById(g_currentWorld, self->submarineId, self);
    self->submarine->chestHunt = self;
    TreasureChest* chestTemplate = (TreasureChest*)FindNearestObjectById(g_currentWorld, self->chestTemplateId, self);
    chestTemplate->chestHunt = self;
    Crab* crabTemplate = (Crab*)FindNearestObjectById(g_currentWorld, self->crabTemplateId, self);
    crabTemplate->chestHunt = self;
    if (self->keyHolderId != OBJECT_ID_NONE) {
        self->keyHolder = (ChestHuntKeyHolder*)FindNearestObjectById(g_currentWorld, self->keyHolderId, self);
        self->keyHolder->chestHunt = self;
    }
    for (s32 i = 0; (f32)i < Greater(self->tunings[0].chestLimit.to, self->tunings[1].chestLimit.to); i++) {
        BaseObject* chest;
        if (i == 0) {
            chest = chestTemplate;
        } else {
            chest = CreateObjectCopy(chestTemplate, g_currentWorld, chestTemplate->parent);
        }
        AppendToList(&self->spareChests, chest);
    }
    for (s32 i = 0; (f32)i < Greater(self->tunings[0].crabLimit.to, self->tunings[1].crabLimit.to); i++) {
        BaseObject* crab;
        if (i == 0) {
            crab = crabTemplate;
        } else {
            crab = CreateObjectCopy(crabTemplate, g_currentWorld, crabTemplate->parent);
        }
        AppendToList(&self->spareCrabs, crab);
    }
    for (s32 i = 0; i < self->tubeCount; i++) {
        BaseObject* found[4];
        s32 foundCount = GatherObjectsWithId(g_currentWorld, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                             self->tubeIds[i], self, 2, found);
        SpawnPoint* tube = NULL;
        for (s32 j = 0; j < foundCount; j++) {
            if (IsObjectOfKind(found[j], CLASS_SPAWN_POINT)) {
                tube = (SpawnPoint*)found[j];
                break;
            }
        }
        tube->chestHunt = self;
        AppendToList(&self->freeTubes, tube);
    }
}

// Starts the manager of the level's current variant (another leaves the level): blends its two
// tunings by the level's assist level and waits for the submarine.
void StartChestHuntManager(ChestHuntManager* self)
{
    StartPlacedObject(self);
    if (self->variant != GetCurrentChestHuntVariant()) {
        self->desc->removeFromParent(self);
        return;
    }
    Vec4* curve = &self->assistCurve;
    f32 assist = g_currentLevel->assistLevel;
    f32 value = curve->x + assist * (curve->y + assist * curve->z);
    f32 assistWeight = g_unitRange.Limit(value);
    f32 baseWeight = 1.0f - assistWeight;
    f32* base = (f32*)&self->tunings[0];
    f32* assisted = (f32*)&self->tunings[1];
    f32* blended = (f32*)&self->tuning;
    for (u32 i = 0; i < CHEST_HUNT_TUNING_FLOAT_COUNT; i++) {
        *blended++ = baseWeight * *base++ + assistWeight * *assisted++;
    }
    UpdateChestHuntTuning(self, 0.0f);
    SetChestHuntState(self, CHEST_HUNT_STATE_WAIT_SUBMARINE);
}

void UpdateChestHuntManager(ChestHuntManager* self, f32 dt)
{
    UpdatePlacedObject(self, dt);
    s32 state;
    while ((state = ChooseChestHuntState(self)) != self->state) {
        SetChestHuntState(self, state);
    }
    switch (state) {
    case CHEST_HUNT_STATE_WAIT_SUBMARINE:
    case CHEST_HUNT_STATE_INTRO:
    case CHEST_HUNT_STATE_FAILED:
    case CHEST_HUNT_STATE_TRY_AGAIN:
    case CHEST_HUNT_STATE_DONE:
        break;
    case CHEST_HUNT_STATE_PLAYING:
        if (self->chestsDropped < self->chestTotal && self->nextChestTime < g_gameClock.time) {
            DropTreasureChest(self);
        }
        if (self->nextCrabTime < g_gameClock.time) {
            ReleaseCrabFromTube(self);
        }
        break;
    case CHEST_HUNT_STATE_SUCCEEDED: {
        // The key comes out once the success scene is over.
        ChestHuntKeyHolder* keyHolder = self->keyHolder;
        if (keyHolder && keyHolder->state == KEY_HOLDER_WAITING) {
            StepSequence* sequence = self->sequence;
            if (!sequence || sequence->state != SEQUENCE_STATE_RUNNING) {
                SetChestHuntKeyHolderState(keyHolder, KEY_HOLDER_OPENING);
            }
        }
        break;
    }
    }
}

// Shows the count of chests opened while playing, unless a menu or a fade covers the screen.
void ShowChestHuntCount(ChestHuntManager* self)
{
    s32 visible = 0;
    if (self->state == CHEST_HUNT_STATE_PLAYING) {
        visible = AreMenusAndFadeClear();
    }
    if (visible) {
        g_chestCountCaption.vt->show(&g_chestCountCaption);
    } else {
        g_chestCountCaption.vt->hide(&g_chestCountCaption);
    }
}

s32 ChooseChestHuntState(ChestHuntManager* self)
{
    s32 next = self->state;
    switch (next) {
    case CHEST_HUNT_STATE_WAIT_SUBMARINE:
        if (self->submarine->state == SUBMARINE_STATE_IDLE || self->submarine->state == SUBMARINE_STATE_MOVING) {
            next = CHEST_HUNT_STATE_INTRO;
        }
        break;
    case CHEST_HUNT_STATE_INTRO:
        if (!self->sequence || self->sequence->state != SEQUENCE_STATE_RUNNING) {
            next = CHEST_HUNT_STATE_PLAYING;
        }
        break;
    case CHEST_HUNT_STATE_PLAYING:
        if (self->chestsDelivered) {
            next = CHEST_HUNT_STATE_FAILED;
        } else if (self->chestsOpened == self->chestTotal) {
            next = CHEST_HUNT_STATE_SUCCEEDED;
        }
        break;
    case CHEST_HUNT_STATE_FAILED:
        if (self->sequence->state != SEQUENCE_STATE_RUNNING) {
            next = CHEST_HUNT_STATE_TRY_AGAIN;
        }
        break;
    case CHEST_HUNT_STATE_SUCCEEDED:
        // The key reaches the submarine first, if there is one to win.
        if (self->keyHolder) {
            if (self->keyHolder->state == KEY_HOLDER_DONE && self->keyHolder->stateStartTime + 3.0f < g_gameClock.time) {
                next = CHEST_HUNT_STATE_DONE;
            }
        } else if (self->stateStartTime + 5.0f < g_gameClock.time) {
            if (!self->sequence || self->sequence->state != SEQUENCE_STATE_RUNNING) {
                next = CHEST_HUNT_STATE_DONE;
            }
        }
        break;
    case CHEST_HUNT_STATE_TRY_AGAIN:
    case CHEST_HUNT_STATE_DONE:
        break;
    }
    return next;
}

// Finds a scene of the hunt and plays it in the Binocucom screen, if the level has it.
static inline void PlayChestHuntSequence(ChestHuntManager* self, s32 sequenceId)
{
    StepSequence* sequence = (StepSequence*)FindFirstObjectById(
        self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD, sequenceId, NULL);
    self->sequence = sequence;
    if (sequence) {
        g_binocucomScreen.sequence = sequence;
        PushStackElement(&g_elementStack, &g_binocucomScreen);
    }
}

void SetChestHuntState(ChestHuntManager* self, s32 state)
{
    Crab* crab;
    ListFrame frame;
    if (self->state == state) {
        return;
    }
    self->state = state;
    self->stateStartTime = g_gameClock.time;
    self->sequence = NULL;
    switch (state) {
    case CHEST_HUNT_STATE_WAIT_SUBMARINE:
        break;
    case CHEST_HUNT_STATE_INTRO: {
        switch (self->variant) {
        case CHEST_HUNT_VARIANT_FIRST_VISIT:
        case CHEST_HUNT_VARIANT_KEY_TAKEN:
        case CHEST_HUNT_VARIANT_VAULT_OPEN:
            // The intro plays only once.
            if (g_currentLevel->playedFlags[0]) {
                self->sequence = NULL;
            } else {
                self->sequence = (StepSequence*)FindFirstObjectById(
                    self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD, SEQUENCE_LEVEL_INTRO, NULL);
            }
            break;
        }
        StepSequence* sequence = self->sequence;
        if (sequence) {
            BinocucomScreen* screen = &g_binocucomScreen;
            STORE_POINTER(&screen->sequence, sequence);
            PushStackElement(&g_elementStack, screen);
        }
        break;
    }
    case CHEST_HUNT_STATE_PLAYING:
        g_chestCountCaption.target = &self->chestsOpened;
        g_chestCountCaption.limit = &self->chestTotal;
        SetWorldHudOwner(self->world, self);
        break;
    case CHEST_HUNT_STATE_SUCCEEDED:
        PlayChestHuntSequence(self, SEQUENCE_CHESTS_WON);
        for (crab = (Crab*)self->activeCrabs.head; crab; crab = crab->crabLink.next) {
            SetCrabState(crab, CRAB_HUNT_WON);
        }
        ResetAssist(&g_assistController);
        break;
    case CHEST_HUNT_STATE_FAILED:
        PlayChestHuntSequence(self, SEQUENCE_CHESTS_LOST);
        // The crabs carrying a chest go on with it.
        for (crab = (Crab*)self->activeCrabs.head; crab; crab = crab->crabLink.next) {
            TreasureChest* chest = crab->chest;
            if (!chest || chest->parent != crab) {
                SetCrabState(crab, CRAB_HUNT_LOST);
            }
        }
        RaiseAssistForFailure(&g_assistController, 1.0f);
        break;
    case CHEST_HUNT_STATE_TRY_AGAIN:
        SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_MINIGAME_TRY_AGAIN);
        break;
    case CHEST_HUNT_STATE_DONE:
        SetSubmarineState(self->submarine, SUBMARINE_STATE_EXITING);
        g_buttonHintElement.vt->hide(&g_buttonHintElement);
        break;
    }
}

// Whether a spot is on the ground within the two radii of an object.
static inline s32 IsSpotNear(const Vec4& spot, const PlacedObject* object, const f32& radiusA, const f32& radiusB)
{
    u128 offset = Vu0::Sub(Vu0::Q(spot), Vu0::Q(object->worldPos));
    return Vu0::ToFpuFloat(Vu0::Sqrt(Vu0::DotXY(offset, offset))) < radiusA + radiusB;
}

// Drops the next chest in at a random spot of the arena clear of the submarine, the crabs and the
// other chests, and sends the nearest free crab after it. With as many chests out as the limit
// allows, the next one waits until one is gone.
void DropTreasureChest(ChestHuntManager* self)
{
    Vec4 spot;
    ListFrame frame;
    Mat3 turn;
    s32 i;

    if (self->chestsOut >= self->chestLimit) {
        self->nextChestTime = TIME_NEVER;
        return;
    }
    TreasureChest* chest = (TreasureChest*)self->spareChests.head;
    for (i = 0; i < CHEST_DROP_TRIES; i++) {
        f32 angle = RandomFloatInRange(0.0f, TWO_PI);
        f32 radius = RandomFloatInRange(self->innerRadius + chest->outerRadius, self->chestDropRadius);
        Collider* submarine = GetActiveControllable();
        ComputePolarOffset(&spot, angle, radius, 0.0f);
        spot.y *= self->arenaStretchY;
        Vu0::Q(spot) = Vu0::Add(Vu0::Q(self->arenaCenter), Vu0::Q(spot));
        if (submarine && IsSpotNear(spot, submarine, chest->outerRadius, submarine->outerRadius)) {
            continue;
        }
        Crab* crab;
        for (crab = (Crab*)self->activeCrabs.head; crab; crab = crab->crabLink.next) {
            if (IsSpotNear(spot, crab, crab->outerRadius, chest->outerRadius)) {
                break;
            }
        }
        if (crab) {
            continue;
        }
        // The chests on the ground; one a crab carries is its child and does not count.
        TreasureChest* other;
        for (other = (TreasureChest*)self->claimedChests.head; other; other = other->chestLink.next) {
            if (!other->parent && IsSpotNear(spot, other, chest->outerRadius, other->outerRadius)) {
                break;
            }
        }
        if (other) {
            continue;
        }
        for (other = (TreasureChest*)self->waitingChests.head; other; other = other->chestLink.next) {
            if (other != chest && IsSpotNear(spot, other, chest->outerRadius, other->outerRadius)) {
                break;
            }
        }
        if (!other) {
            break;
        }
    }
    if (i < CHEST_DROP_TRIES) {
        self->chestsDropped++;
        self->chestsOut++;
        chest->desc->addToParent(chest);
        spot.z = self->chestDropHeight;
        chest->descriptor()->setPosition(chest, &spot);
        f32 heading = RandomFloatInRange(0.0f, TWO_PI);
        BuildAxisAngleMatrix(&g_unitZVector, heading, &turn);
        chest->descriptor()->setRotation(chest, &turn);
        chest->descriptor()->setVelocity(chest, &g_zeroVector);
        chest->descriptor()->setSpin(chest, &g_zeroVector);
        SetColliderAnchors(chest, ANCHOR_ON_AXIS, &g_unitZVector, ANCHOR_LOCKED, NULL);
        SetTreasureChestState(chest, TREASURE_CHEST_UNTOUCHED);
        RemoveFromList(&self->spareChests, chest);
        AppendToList(&self->waitingChests, chest);
        PairChestWithNearestCrab(self, chest);
        self->nextChestTime = g_gameTime + self->chestDelay.Random();
    }
}

// Sends the next crab out of a random free tube. With as many crabs out as the limit allows, the
// next one waits until one is gone.
void ReleaseCrabFromTube(ChestHuntManager* self)
{
    if (self->crabsOut >= self->crabLimit) {
        self->nextCrabTime = TIME_NEVER;
        return;
    }
    Crab* crab = (Crab*)self->spareCrabs.head;
    s32 count = CountListItems(&self->freeTubes);
    if (count != 0) {
        ListWalk walk(&self->freeTubes);
        SpawnPoint* tube;
        s32 pick = RandomIntInRange(0, count - 1);
        while (pick-- >= 0) {
            tube = (SpawnPoint*)walk.Next();
        }
        RemoveFromList(&self->freeTubes, tube);
        AppendToList(&self->usedTubes, tube);
        RemoveFromList(&self->spareCrabs, crab);
        AppendToList(&self->activeCrabs, crab);
        crab->tube = tube;
        self->crabsOut++;
        crab->desc->addToParent(crab);
        crab->descriptor()->setPosition(crab, &tube->worldPos);
        crab->descriptor()->setRotation(crab, &tube->worldRot);
        SetCrabState(crab, CRAB_LEAVING);
        SetSpawnPointState(crab->tube, SPAWN_POINT_ACTIVE);
        crab->maxSpeed = self->crabSpeed;
        crab->maxTurn = self->crabTurn;
        self->nextCrabTime = g_gameClock.time + self->crabDelay.Random();
        StartSoundEffect(SOUND_EFFECT_NONE, NULL, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
        StartSoundEffect(SOUND_CRAB_LEAVES_TUBE, NULL, tube, NULL, 12000.0f, 5000.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
    }
}

// Sets the hunt's delays, limits and crab speeds for its progress, the share of the chests opened.
// When a limit that was reached rises, the next chest or crab is scheduled.
void UpdateChestHuntTuning(ChestHuntManager* self, f32 progress)
{
    f32 chestDelayMix;
    ClampedQuadratic::Clamp(chestDelayMix, self->tuning.chestDelay.curve.Eval(progress), &g_unitRange);
    self->chestDelay.lo = Lerp(chestDelayMix, self->tuning.chestDelay.from.lo, self->tuning.chestDelay.to.lo);
    self->chestDelay.hi = Lerp(chestDelayMix, self->tuning.chestDelay.from.hi, self->tuning.chestDelay.to.hi);

    f32 crabDelayMix;
    ClampedQuadratic::Clamp(crabDelayMix, self->tuning.crabDelay.curve.Eval(progress), &g_unitRange);
    self->crabDelay.lo = Lerp(crabDelayMix, self->tuning.crabDelay.from.lo, self->tuning.crabDelay.to.lo);
    self->crabDelay.hi = Lerp(crabDelayMix, self->tuning.crabDelay.from.hi, self->tuning.crabDelay.to.hi);

    f32 crabSpeedMix;
    ClampedQuadratic::Clamp(crabSpeedMix, self->tuning.crabSpeed.curve.Eval(progress), &g_unitRange);
    self->crabSpeed = Lerp(crabSpeedMix, self->tuning.crabSpeed.from, self->tuning.crabSpeed.to);

    f32 crabTurnMix;
    ClampedQuadratic::Clamp(crabTurnMix, self->tuning.crabTurn.curve.Eval(progress), &g_unitRange);
    self->crabTurn = Lerp(crabTurnMix, self->tuning.crabTurn.from, self->tuning.crabTurn.to);

    f32 chestLimitMix;
    ClampedQuadratic::Clamp(chestLimitMix, self->tuning.chestLimit.curve.Eval(progress), &g_unitRange);
    s32 limit = (s32)Lerp(chestLimitMix, self->tuning.chestLimit.from, self->tuning.chestLimit.to);
    if (self->chestLimit < limit && self->chestsOut == self->chestLimit) {
        self->nextChestTime = g_gameClock.time + self->chestDelay.Random();
    }
    self->chestLimit = limit;

    f32 crabLimitMix;
    ClampedQuadratic::Clamp(crabLimitMix, self->tuning.crabLimit.curve.Eval(progress), &g_unitRange);
    limit = (s32)Lerp(crabLimitMix, self->tuning.crabLimit.from, self->tuning.crabLimit.to);
    if (self->crabLimit < limit && self->crabsOut == self->crabLimit) {
        self->nextCrabTime = g_gameClock.time + self->crabDelay.Random();
    }
    self->crabLimit = limit;
}

// Counts an opened chest and takes it back; the crab that was after it goes for the next one.
void RemoveOpenedTreasureChest(ChestHuntManager* self, TreasureChest* chest)
{
    self->chestsOpened++;
    UpdateChestHuntTuning(self, (f32)self->chestsOpened / (f32)self->chestTotal);
    if (chest->crab) {
        RemoveFromList(&self->claimedChests, chest);
    } else {
        RemoveFromList(&self->waitingChests, chest);
    }
    AppendToList(&self->spareChests, chest);
    if (chest->crab) {
        if (PairCrabWithNearestChest(self, chest->crab) != 0) {
            SetCrabState(chest->crab, CRAB_CHASING);
        } else {
            chest->crab->chest = NULL;
            SetCrabState(chest->crab, CRAB_WANDERING);
        }
    }
    chest->crab = NULL;
    chest->desc->removeFromParent(chest);
    if (self->chestsOut == self->chestLimit) {
        self->nextChestTime = g_gameClock.time + self->chestDelay.Random();
    }
    self->chestsOut--;
}

// Frees the tube of a crab that has come out of it.
void ReleaseCrabTube(ChestHuntManager* self, Crab* crab)
{
    RemoveFromList(&self->usedTubes, crab->tube);
    AppendToList(&self->freeTubes, crab->tube);
    SetSpawnPointState(crab->tube, SPAWN_POINT_IDLE);
    crab->tube = NULL;
}

static inline void PlayChestHuntSound(s32 sound, Vec4* position, f32 farRange, f32 nearRange)
{
    StartSoundEffect(sound, NULL, NULL, position, farRange, nearRange, 1.0f, 0.0f, 0.0f, NULL, NULL);
}

// Has the crab take hold of its chest, which moves with it from then on.
void GrabChestWithCrab(ChestHuntManager* self, Crab* crab)
{
    crab->chest->desc->reparent(crab->chest, crab);
    crab->chest->descriptor()->setVelocity(crab->chest, &g_zeroVector);
    crab->chest->descriptor()->setSpin(crab->chest, &g_zeroVector);
    SetColliderAnchors(crab->chest, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
    PlayChestHuntSound(SOUND_CRAB_GRABBED, NULL, 3000.0f, 300.0f);
}

// Has the crab let go of the chest it carries, which sinks to the ground.
void DropChestFromCrab(ChestHuntManager* self, Crab* crab)
{
    TreasureChest* chest = crab->chest;
    chest->desc->reparent(chest, NULL);
    chest->descriptor()->setVelocity(chest, &g_zeroVector);
    chest->descriptor()->setSpin(chest, &g_zeroVector);
    SetColliderAnchors(chest, ANCHOR_ON_AXIS, &g_unitZVector, ANCHOR_LOCKED, NULL);
}

// Activates the tube a crab starts to back into.
void ActivateCrabTube(ChestHuntManager* self, Crab* crab)
{
    SetSpawnPointState(crab->tube, SPAWN_POINT_ACTIVE);
}

// Counts the delivery of a crab that is in its tube with its chest, which loses the hunt, and takes both
// back.
void DeliverChestWithCrab(ChestHuntManager* self, Crab* crab)
{
    self->chestsDelivered++;
    RemoveFromList(&self->claimedChests, crab->chest);
    AppendToList(&self->spareChests, crab->chest);
    RemoveFromList(&self->activeCrabs, crab);
    AppendToList(&self->spareCrabs, crab);
    RemoveFromList(&self->usedTubes, crab->tube);
    AppendToList(&self->freeTubes, crab->tube);
    crab->chest->desc->reparent(crab->chest, NULL);
    crab->chest->desc->removeFromParent(crab->chest);
    crab->desc->removeFromParent(crab);
    SetSpawnPointState(crab->tube, SPAWN_POINT_IDLE);
    crab->tube = NULL;
    crab->chest->crab = NULL;
    crab->chest = NULL;
    if (self->chestsOut == self->chestLimit) {
        self->nextChestTime = g_gameClock.time + self->chestDelay.Random();
    }
    self->chestsOut--;
    if (self->crabsOut == self->crabLimit) {
        self->nextCrabTime = g_gameClock.time + self->crabDelay.Random();
    }
    self->crabsOut--;
    PlayChestHuntSound(SOUND_CRAB_DELIVERED, NULL, 3000.0f, 300.0f);
}

// Takes a shot crab back; the chest it carried or was after goes to the nearest free crab.
void RemoveHitCrab(ChestHuntManager* self, Crab* crab)
{
    RemoveFromList(&self->activeCrabs, crab);
    AppendToList(&self->spareCrabs, crab);
    if (crab->tube) {
        RemoveFromList(&self->usedTubes, crab->tube);
        AppendToList(&self->freeTubes, crab->tube);
        SetSpawnPointState(crab->tube, SPAWN_POINT_IDLE);
    }
    TreasureChest* chest = crab->chest;
    if (chest) {
        if (chest->parent == crab) {
            DropChestFromCrab(self, crab);
        }
        RemoveFromList(&self->claimedChests, chest);
        AppendToList(&self->waitingChests, chest);
        if (PairChestWithNearestCrab(self, chest) == 0) {
            chest->crab = NULL;
        }
    }
    crab->tube = NULL;
    crab->chest = NULL;
    crab->desc->removeFromParent(crab);
    if (self->crabsOut == self->crabLimit) {
        self->nextCrabTime = g_gameClock.time + self->crabDelay.Random();
    }
    self->crabsOut--;
}

// Returns the distance between two points on the ground, whatever their heights.
static inline f32 GroundDistance(u128 a, u128 b)
{
    u128 d = Vu0::Sub(a, b);
    return Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(d, d)));
}

// Sends a crab after the nearest waiting chest. Returns 0 when none waits.
s32 PairCrabWithNearestChest(ChestHuntManager* self, Crab* crab)
{
    ListFrame frame;
    if (IsListEmpty(&self->waitingChests)) {
        return 0;
    }
    f32 nearestDistance = F32_MAX;
    TreasureChest* nearest;
    for (TreasureChest* chest = (TreasureChest*)self->waitingChests.head; chest; chest = chest->chestLink.next) {
        f32 distance = GroundDistance(Vu0::Q(chest->worldPos), Vu0::Q(crab->worldPos));
        if (distance < nearestDistance) {
            nearestDistance = distance;
            nearest = chest;
        }
    }
    crab->chest = nearest;
    nearest->crab = crab;
    RemoveFromList(&self->waitingChests, nearest);
    AppendToList(&self->claimedChests, nearest);
    return 1;
}

// Pairs a crab with the chest it ran into. The chest it was after, if another, waits for a crab
// again, and the crab that was after this one looks for another.
void LinkCrabAndChest(ChestHuntManager* self, Crab* crab, TreasureChest* chest)
{
    TreasureChest* oldChest = crab->chest;
    if (oldChest && oldChest == chest) {
        return;
    }
    Crab* oldCrab = chest->crab;
    crab->chest = chest;
    chest->crab = crab;
    if (!oldCrab) {
        RemoveFromList(&self->waitingChests, chest);
        AppendToList(&self->claimedChests, chest);
    }
    if (oldChest) {
        RemoveFromList(&self->claimedChests, oldChest);
        AppendToList(&self->waitingChests, oldChest);
        oldChest->crab = NULL;
        PairChestWithNearestCrab(self, oldChest);
    }
    if (oldCrab) {
        oldCrab->chest = NULL;
        SetCrabState(oldCrab, CRAB_WANDERING);
        if (PairCrabWithNearestChest(self, oldCrab) != 0) {
            SetCrabState(oldCrab, CRAB_CHASING);
        }
    }
}

// Sends the nearest wandering crab after a waiting chest. Returns 0 when no crab is free.
s32 PairChestWithNearestCrab(ChestHuntManager* self, TreasureChest* chest)
{
    ListFrame frame;
    f32 nearestDistance = F32_MAX;
    Crab* nearest = NULL;
    for (Crab* crab = (Crab*)self->activeCrabs.head; crab; crab = crab->crabLink.next) {
        if (!crab->chest && crab->state == CRAB_WANDERING) {
            f32 distance = GroundDistance(Vu0::Q(chest->worldPos), Vu0::Q(crab->worldPos));
            if (distance < nearestDistance) {
                nearestDistance = distance;
                nearest = crab;
            }
        }
    }
    if (!nearest) {
        return 0;
    }
    chest->crab = nearest;
    nearest->chest = chest;
    RemoveFromList(&self->waitingChests, chest);
    AppendToList(&self->claimedChests, chest);
    SetCrabState(nearest, CRAB_CHASING);
    return 1;
}

// Assigns a crab with a chest the nearest free tube to carry it to. Returns 0 when none is free.
s32 AssignNearestTubeToCrab(ChestHuntManager* self, Crab* crab)
{
    ListFrame frame;
    if (IsListEmpty(&self->freeTubes)) {
        return 0;
    }
    f32 nearestDistance = F32_MAX;
    SpawnPoint* nearest = NULL;
    for (SpawnPoint* tube = (SpawnPoint*)self->freeTubes.head; tube; tube = tube->link.next) {
        f32 distance = GroundDistance(Vu0::Q(tube->worldPos), Vu0::Q(crab->worldPos));
        if (distance < nearestDistance) {
            nearestDistance = distance;
            nearest = tube;
        }
    }
    RemoveFromList(&self->freeTubes, nearest);
    AppendToList(&self->usedTubes, nearest);
    crab->tube = nearest;
    return 1;
}

void ChooseCrabRoamPoint(ChestHuntManager* self, Crab* crab)
{
    f32 angle = RandomFloatInRange(0.0f, TWO_PI);
    f32 radius = RandomFloatInRange(0.0f, self->roamRadius);
    // Bug: the center of the arena is not added, so this is right only for an arena at the origin.
    ComputePolarOffset(&crab->roamPoint, angle, radius, 0.0f);
    crab->roamPoint.y *= self->arenaStretchY;
}

// Returns the tuning the level's tuning properties set: at no assist or at full assist (editedTuning).
void* GetChestHuntTuning(ChestHuntManager* self)
{
    return &self->tunings[self->editedTuning];
}

void InitCrab(Crab* self)
{
    InitCollider(self);
    self->state = -1;
    self->roamWait.lo = 1.0f;
    self->roamWait.hi = 2.5f;
    SetColliderAnchors(self, ANCHOR_OFF_AXIS, &g_unitZVector, ANCHOR_ON_AXIS, &g_unitZVector);
}

void LoadCrab(Crab* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, ARRAY_COUNT(g_crabLinks), g_crabLinks);
    FindOrGroupTriggeredEffects(&self->hitEffect, self);
}

// Copies all but the list link.
void CopyCrab(Crab* self, Crab* src)
{
    CrabListLink link = self->crabLink;
    CopyCollider(self, src);
    self->crabLink = link;
}

void StartCrab(Crab* self)
{
    StartPlacedObject(self);
    SetCrabState(self, CRAB_IN_TUBE);
    self->desc->removeFromParent(self);
}

void UpdateCrab(Crab* self, f32 dt)
{
    Vec4 exitPos;
    UpdateCollider(self, dt);
    s32 state;
    while ((state = ChooseCrabState(self)) != self->state) {
        SetCrabState(self, state);
    }
    switch (state) {
    case CRAB_LEAVING:
        ConvertPositionToWorld(self->tube->exitPoint, &exitPos);
        SteerCrabTowardPoint(self, &exitPos, 0);
        break;
    case CRAB_WANDERING:
        if (self->nextRoamTime < g_gameClock.time || GroundDistance(Vu0::Q(self->worldPos), Vu0::Q(self->roamPoint)) < 50.0f) {
            ChooseCrabRoamPoint(self->chestHunt, self);
            self->nextRoamTime = g_gameClock.time + self->roamWait.Random();
        }
        SteerCrabTowardPoint(self, &self->roamPoint, 0);
        break;
    case CRAB_CHASING:
        SteerCrabTowardPoint(self, &self->chest->worldPos, 0);
        break;
    case CRAB_RETURNING:
        ConvertPositionToWorld(self->tube->exitPoint, &exitPos);
        SteerCrabTowardPoint(self, &exitPos, 1);
        break;
    case CRAB_DOCKING:
        SteerCrabTowardPoint(self, &self->tube->worldPos, 1);
        break;
    case CRAB_IN_TUBE:
    case CRAB_GRABBING:
    case CRAB_HUNT_LOST:
    case CRAB_HUNT_WON:
    case CRAB_HIT:
    case CRAB_GONE:
        self->descriptor()->setVelocity(self, &g_zeroVector);
        self->descriptor()->setSpin(self, &g_zeroVector);
        break;
    }
}

// Returns v made unit length; v must not be zero.
static inline u128 Normalized(Vec4 v)
{
    return Vu0::DivX(Vu0::Q(v), Vu0::Length(Vu0::Q(v)));
}

// Steers the crab toward a goal on the ground, going around the obstacle in the middle of the arena
// (at 1.5 times its radius). It turns in place until it faces the goal, then drives at it, backwards
// if asked.
void SteerCrabTowardPoint(Crab* self, Vec4* goal, s32 backwards)
{
    Vec4 from;
    Vec4 to;
    Vec4 delta;
    from = self->worldPos;
    from.z = 0.0f;
    to = *goal;
    to.z = 0.0f;
    ChestHuntManager* chestHunt = self->chestHunt;
    if (chestHunt->innerRadius > 0.0001f) {
        ColliderSpan span;
        if (CollectSphereSpans(&chestHunt->arenaCenter, &from, &to, chestHunt->innerRadius, 1, &span)) {
            Vec4 middle;
            Vec4 dir;
            Vu0::Q(middle) = Vu0::MulXSum(Vu0::Q(span.point[0]), Vu0::Scalar(0.5f), Vu0::Q(span.point[1]), Vu0::Scalar(0.5f));
            Vu0::Q(dir) = Vu0::Sub(Vu0::Q(middle), Vu0::Q(self->chestHunt->arenaCenter));
            Vu0::Q(dir) = Normalized(dir);
            // Bug: the center of the arena is not added, so this is right only for an arena at the origin.
            Vu0::Q(to) = Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(self->chestHunt->innerRadius * 1.5f));
        }
    }
    Vu0::Q(delta) = Vu0::Sub(Vu0::Q(to), Vu0::Q(from));
    f32 bearing = ArctangentOfRatio(delta.y, delta.x);
    f32 heading = ArctangentOfRatio(self->worldRot.r[0].y, self->worldRot.r[0].x);
    if (backwards) {
        heading = WrapAngle(heading + PI);
    }
    f32 turn = WrapAngle(bearing - heading);
    if (fabsf(turn) > CRAB_FACING_TOLERANCE) {
        self->descriptor()->setVelocity(self, &g_zeroVector);
    } else {
        f32 speed = MinF(Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(delta))) / g_gameClock.dt, self->maxSpeed);
        if (backwards) {
            speed = -speed;
        }
        Vec4 velocity;
        Vu0::Q(velocity) = Vu0::FromFloats(speed, 0.0f, 0.0f);
        SetPlacedObjectLocalVelocity(self, &velocity);
    }
    f32 spin = turn / g_gameClock.dt;
    spin = ClampBetween(spin, -self->maxTurn, self->maxTurn);
    SetPlacedObjectSpinFromFloats(self, 0.0f, 0.0f, spin);
}

s32 ChooseCrabState(Crab* self)
{
    Vec4 exitPos;
    s32 next = self->state;
    switch (next) {
    case CRAB_LEAVING: {
        TreasureChest* chest = FindTouchedTreasureChest(self);
        if (chest) {
            LinkCrabAndChest(self->chestHunt, self, chest);
            next = CRAB_GRABBING;
            break;
        }
        ConvertPositionToWorld(self->tube->exitPoint, &exitPos);
        if (GroundDistance(Vu0::Q(exitPos), Vu0::Q(self->worldPos)) < 10.0f) {
            next = CRAB_WANDERING;
            if (PairCrabWithNearestChest(self->chestHunt, self) != 0) {
                next = CRAB_CHASING;
            }
        }
        break;
    }
    case CRAB_WANDERING:
    case CRAB_CHASING: {
        TreasureChest* chest = FindTouchedTreasureChest(self);
        if (chest) {
            LinkCrabAndChest(self->chestHunt, self, chest);
            next = CRAB_GRABBING;
        }
        break;
    }
    case CRAB_GRABBING: {
        AnimationPlayer* grab = self->animationPlayer;
        if (grab && grab->time < self->grabAnimation->length) {
            next = CRAB_GRABBING;
        } else if (AssignNearestTubeToCrab(self->chestHunt, self) != 0) {
            next = CRAB_RETURNING;
        } else {
            next = CRAB_WANDERING;
        }
        break;
    }
    case CRAB_RETURNING:
        ConvertPositionToWorld(self->tube->exitPoint, &exitPos);
        if (GroundDistance(Vu0::Q(self->worldPos), Vu0::Q(exitPos)) < 10.0f) {
            next = CRAB_DOCKING;
        }
        break;
    case CRAB_DOCKING:
        if (GroundDistance(Vu0::Q(self->worldPos), Vu0::Q(self->tube->worldPos)) < 10.0f) {
            next = CRAB_IN_TUBE;
        }
        break;
    case CRAB_IN_TUBE:
    case CRAB_HUNT_LOST:
    case CRAB_HUNT_WON:
    case CRAB_GONE:
        break;
    case CRAB_HIT:
        next = CRAB_GONE;
        break;
    }
    return next;
}

// Switches the crab's state: finishes the old one (the manager takes back its tube, its chest or
// the crab itself), then starts the new one's clip or state graph.
void SetCrabState(Crab* self, s32 state)
{
    TargetBinding bindings[2];

    if (self->state == state) {
        return;
    }
    if (self->animationPlayer) {
        StopAnimationPlayer(self->animationPlayer);
        self->animationPlayer = NULL;
    }
    if (self->graphWalker) {
        DestroyStateWalker(self->graphWalker);
        self->graphWalker = NULL;
    }
    switch (self->state) {
    case CRAB_LEAVING:
        ReleaseCrabTube(self->chestHunt, self);
        break;
    case CRAB_RETURNING:
        if (state == CRAB_DOCKING) {
            ActivateCrabTube(self->chestHunt, self);
        }
        break;
    case CRAB_DOCKING:
        if (state == CRAB_IN_TUBE) {
            DeliverChestWithCrab(self->chestHunt, self);
        }
        break;
    case CRAB_HIT:
        RemoveHitCrab(self->chestHunt, self);
        break;
    default:
        break;
    }
    self->state = state;
    Animation* animation = NULL;
    StateGraph* stateGraph = NULL;
    self->stateStartTime = g_gameClock.time;
    TargetBinding* binding = bindings;
    switch (state) {
    case CRAB_IN_TUBE:
    case CRAB_GONE:
        break;
    case CRAB_LEAVING:
    case CRAB_WANDERING:
    case CRAB_CHASING:
        animation = self->roamAnimation;
        break;
    case CRAB_GRABBING:
        GrabChestWithCrab(self->chestHunt, self);
        binding->key = BINDING_KEY_CHEST;
        binding->object = self->chest;
        binding++;
        animation = self->grabAnimation;
        break;
    case CRAB_RETURNING:
    case CRAB_DOCKING:
        binding->key = BINDING_KEY_CHEST;
        binding->object = self->chest;
        binding++;
        animation = self->carryAnimation;
        break;
    case CRAB_HUNT_LOST:
        stateGraph = self->huntLostGraph;
        break;
    case CRAB_HUNT_WON:
        stateGraph = self->huntWonGraph;
        break;
    case CRAB_HIT:
        animation = self->hitAnimation;
        break;
    }
    if (animation) {
        CreateAnimationPlayer(animation, self, binding - bindings, bindings, ANIMATION_PLAYER_FOLLOW_CURVES,
                              &self->animationPlayer, 0.0f, 1.0f);
    }
    if (stateGraph) {
        self->graphWalker = CreateStateWalker(stateGraph, self, STATE_WALKER_KEY_NONE, ANIMATION_PLAYER_FOLLOW_CURVES);
    }
}

// Sets off an object's effects where a shot hit it, thrown along the shot and upward.
static inline void SpawnHitEffects(TriggeredEffect* effect, const ObjectEvent* ev, const f32& lift)
{
    if (effect) {
        ObjectMessage message;
        message.flags = SPAWN_MESSAGE_DIRECTION | SPAWN_MESSAGE_POINT;
        message.direction = ev->velocity;
        message.point = ev->pos;
        message.direction.z += lift;
        effect->desc->receiveMessage(effect, &message);
    }
}

// A shot takes a crab out. When it is shot as it backs into its tube, its chest breaks open as well.
s32 HandleCrabHit(Crab* self, ObjectEvent* ev)
{
    if (ev->eventFlags & OBJECT_EVENT_FLAG_DAMAGE) {
        switch (self->state) {
        case CRAB_LEAVING:
        case CRAB_WANDERING:
        case CRAB_CHASING:
        case CRAB_GRABBING:
        case CRAB_RETURNING:
        case CRAB_HUNT_LOST:
        case CRAB_HUNT_WON:
            SetCrabState(self, CRAB_HIT);
            break;
        case CRAB_DOCKING: {
            TreasureChest* chest = self->chest;
            SetCrabState(self, CRAB_HIT);
            if (chest) {
                SetTreasureChestState(chest, TREASURE_CHEST_BROKEN);
            }
            break;
        }
        }
        if (self->state == CRAB_HIT) {
            SpawnHitEffects(self->hitEffect, ev, 3000.0f);
            PlayChestHuntSound(SOUND_CRAB_HIT, &ev->pos, 12000.0f, 8000.0f);
        }
    }
    return ev->eventFlags != 0;
}

TreasureChest* FindTouchedTreasureChest(Collider* self)
{
    for (ContactRow* row = self->contacts->head; row; row = row->next) {
        if (row->head && IsObjectOfKind(row->other, CLASS_TREASURE_CHEST)) {
            return (TreasureChest*)row->other;
        }
    }
    return NULL;
}

void InitTreasureChest(TreasureChest* self)
{
    InitCollider(self);
    SetColliderAnchors(self, ANCHOR_ON_AXIS, &g_unitZVector, ANCHOR_LOCKED, NULL);
    f32* rateCurve = self->bubbleRateCurve.c;
    self->recoverDelay = 1.0f;
    rateCurve[0] = 1.0f;
    self->hitLimit = 8;
    self->state = -1;
    self->hitInterval = 0.2f;
    rateCurve[1] = 0.0f;
    rateCurve[2] = 0.0f;
}

void LoadTreasureChest(TreasureChest* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, ARRAY_COUNT(g_treasureChestLoadLinks), g_treasureChestLoadLinks);
    FindOrGroupTriggeredEffects(&self->breakEffect, self);
}

// Copies all but the list link.
void CopyTreasureChest(TreasureChest* self, TreasureChest* src)
{
    TreasureChestListLink link = self->chestLink;
    CopyCollider(self, src);
    self->chestLink = link;
}

void StartTreasureChest(TreasureChest* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_treasureChestStartLinks), g_treasureChestStartLinks);
    if (self->bubbleSpawner) {
        self->bubbleRate = self->bubbleSpawner->rateRange;
    }
    if (self->stateGraph) {
        self->stateWalker = CreateStateWalker(self->stateGraph, self, STATE_WALKER_KEY_NONE, 0);
    }
    SetTreasureChestState(self, TREASURE_CHEST_UNTOUCHED);
    self->desc->removeFromParent(self);
}

// The chest trails bubbles while it sinks, the more the faster.
void UpdateTreasureChest(TreasureChest* self, f32 dt)
{
    UpdateCollider(self, dt);
    s32 state;
    while ((state = ChooseTreasureChestState(self)) != self->state) {
        SetTreasureChestState(self, state);
    }
    if (self->bubbleSpawner) {
        f32 sinkSpeed = -self->velocity.z;
        if (sinkSpeed > 0.0001f) {
            ResumeEffectSpawner(self->bubbleSpawner);
            f32 scale = g_unitRange.Limit(self->bubbleRateCurve.Eval(sinkSpeed));
            f32 rateMin = self->bubbleRate.lo * scale;
            f32 rateMax = self->bubbleRate.hi * scale;
            EffectSpawner* spawner = self->bubbleSpawner;
            spawner->rateMin = rateMin;
            spawner->rateMax = rateMax;
        } else {
            StopEffectSpawner(self->bubbleSpawner);
        }
    }
}

// A chest no crab carries rights itself.
void StepTreasureChest(TreasureChest* self, f32 dt)
{
    StepCollider(self, dt);
    if (!self->parent) {
        Mat3 upright;
        RotateMatrixUpright(&self->worldRot, NULL, &upright);
        TurnColliderTowardRotation(self, g_gameClock.dt, &upright, &g_treasureChestTurnRamp.ramp);
    }
}

void ComputeTreasureChestContactMaterial(TreasureChest* self, BodyContact* contact)
{
    contact->bounce *= 0.6f;
}

// Counts a shot on a chest no crab carries, at most one every hitInterval; the last one breaks it
// open.
s32 ApplyTreasureChestHit(TreasureChest* self, ObjectEvent* ev)
{
    if ((ev->eventFlags & OBJECT_EVENT_FLAG_STRIKE) && !self->parent) {
        s32 hits = self->state;
        if (hits != TREASURE_CHEST_BROKEN && !(g_gameClock.time < self->stateStartTime + self->hitInterval)) {
            hits++;
            if (hits >= self->hitLimit) {
                SetTreasureChestState(self, TREASURE_CHEST_BROKEN);
                SpawnHitEffects(self->breakEffect, ev, 1000.0f);
                PlayChestHuntSound(SOUND_TREASURE_CHEST_BROKEN, &ev->pos, 12000.0f, 8000.0f);
            } else {
                SetTreasureChestState(self, hits);
                PlayChestHuntSound(SOUND_TREASURE_CHEST_HIT, &ev->pos, 12000.0f, 8000.0f);
            }
        }
    }
    return ev->eventFlags != 0;
}

s32 ChooseTreasureChestState(TreasureChest* self)
{
    s32 next = self->state;
    switch (next) {
    case 1: case 2: case 3: case 4: case 5: case 6: case 7: case 8:
        if (self->recoverDelay < g_gameClock.time - self->stateStartTime) {
            next--;
        }
        break;
    case TREASURE_CHEST_BROKEN:
        next = TREASURE_CHEST_UNTOUCHED;
        break;
    }
    return next;
}

void SetTreasureChestState(TreasureChest* self, s32 state)
{
    s32 oldState = self->state;
    if (state == oldState) {
        return;
    }
    if (oldState == TREASURE_CHEST_BROKEN) {
        RemoveOpenedTreasureChest(self->chestHunt, self);
    }
    self->state = state;
    self->stateStartTime = g_gameClock.time;
    StateWalker* walker = self->stateWalker;
    if (walker) {
        s32 stateKey = g_treasureChestStateKeys[state];
        if (oldState == -1) {
            TeleportStateWalker(walker, stateKey);
        } else {
            SetStateWalkerTarget(walker, stateKey);
        }
    }
}

void InitSpawnPoint(SpawnPoint* self)
{
    InitCollider(self);
    self->state = -1;
}

void LoadSpawnPoint(SpawnPoint* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, ARRAY_COUNT(g_spawnPointLinks), g_spawnPointLinks);
}

// Copies all but the list link.
void CopySpawnPoint(SpawnPoint* self, SpawnPoint* src)
{
    SpawnPointListLink link = self->link;
    CopyCollider(self, src);
    self->link = link;
}

void StartSpawnPoint(SpawnPoint* self)
{
    ListFrame frame;
    StartPlacedObject(self);
    if (self->stateGraph) {
        self->stateWalker = CreateStateWalker(self->stateGraph, self, STATE_WALKER_KEY_NONE, ANIMATION_PLAYER_FOLLOW_CURVES);
    }
    for (BaseObject* child = (BaseObject*)self->children.head; child; child = child->next) {
        if (IsObjectOfKind(child, CLASS_POINT_OBJECT)) {
            self->exitPoint = (PointObject*)child;
            break;
        }
    }
    SetSpawnPointState(self, SPAWN_POINT_IDLE);
}

void UpdateSpawnPoint(SpawnPoint* self, f32 dt)
{
    UpdateCollider(self, dt);
    s32 state;
    while ((state = GetSpawnPointState(self)) != self->state) {
        SetSpawnPointState(self, state);
    }
}

// A spawn point stays as its owner sets it.
s32 GetSpawnPointState(SpawnPoint* self)
{
    return self->state;
}

void SetSpawnPointState(SpawnPoint* self, s32 state)
{
    s32 oldState = self->state;
    if (oldState == state) {
        return;
    }
    self->state = state;
    StateWalker* walker = self->stateWalker;
    self->stateStartTime = g_gameClock.time;
    if (walker) {
        s32 stateKey = g_spawnPointStateKeys[state];
        if (oldState == -1) {
            TeleportStateWalker(walker, stateKey);
        } else {
            SetStateWalkerTarget(walker, stateKey);
        }
    }
}

void InitChestHuntKeyHolder(ChestHuntKeyHolder* self)
{
    InitCollider(self);
    self->state = -1;
    SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
}

void LoadChestHuntKeyHolder(ChestHuntKeyHolder* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, ARRAY_COUNT(g_chestHuntKeyHolderLinks), g_chestHuntKeyHolderLinks);
    FindOrGroupTriggeredEffects(&self->openEffect, self);
}

void StartChestHuntKeyHolder(ChestHuntKeyHolder* self)
{
    StartPlacedObject(self);
    if (!self->chestHunt) {
        self->desc->removeFromParent(self);
        return;
    }
    self->key = FindFirstObjectOfClass(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_DESCENDANTS,
                                       CLASS_TREASURE_KEY, self->children.head);
    SetChestHuntKeyHolderState(self, KEY_HOLDER_WAITING);
}

// Sets dir to d made unit length, or to the fallback when d is shorter than 0.0001.
static inline void SetDirectionOr(Vec4& dir, u128 d, const Vec4& fallback)
{
    Vu0::Q(dir) = d;
    u128 len = Vu0::Length(d);
    if (Vu0::ToFloat(len) < 0.0001f) {
        dir = fallback;
    } else {
        Vu0::Q(dir) = Vu0::DivX(d, len);
    }
}

// The released key flies to the submarine, facing where it goes.
void UpdateChestHuntKeyHolder(ChestHuntKeyHolder* self, f32 dt)
{
    Vec4 dir;
    RampProfile ramp;
    Vec4 velocity;
    UpdateCollider(self, dt);
    s32 state;
    while ((state = ChooseChestHuntKeyHolderState(self)) != self->state) {
        SetChestHuntKeyHolderState(self, state);
    }
    if (state == KEY_HOLDER_FLYING) {
        ChestHuntManager* chestHunt = self->chestHunt;
        SetDirectionOr(dir, Vu0::Sub(Vu0::Q(chestHunt->submarine->worldPos), Vu0::Q(self->key->worldPos)), g_unitXVector);
        f32 currentSpeed = Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(self->key->velocity)));
        ramp.Set(3000.0f, 0.0f, 0.2f);
        f32 speed = ApproachValueWithRamp(currentSpeed, 3000.0f, g_gameClock.dt, &ramp.ramp, NULL);
        Vu0::Q(velocity) = Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(speed));
        self->key->descriptor()->setVelocity(self->key, &velocity);
        Mat3 basis;
        BuildBasisFromX(&dir, &basis);
        self->key->descriptor()->setRotation(self->key, &basis);
    }
}

void SetChestHuntKeyHolderState(ChestHuntKeyHolder* self, s32 state)
{
    if (self->state == state) {
        return;
    }
    if (self->animationPlayer) {
        StopAnimationPlayer(self->animationPlayer);
        self->animationPlayer = NULL;
    }
    self->state = state;
    Animation* animation = NULL;
    self->stateStartTime = g_gameClock.time;
    switch (state) {
    case KEY_HOLDER_OPENING: {
        TriggeredEffect* effect = self->openEffect;
        animation = self->openAnimation;
        if (effect) {
            ObjectMessage message;
            message.flags = SPAWN_MESSAGE_POINT;
            message.point = self->worldPos;
            effect->desc->receiveMessage(effect, &message);
        }
        break;
    }
    case KEY_HOLDER_FLYING:
        self->key->desc->reparent(self->key, NULL);
        self->key->descriptor()->setState(self->key, PICKUP_STATE_COLLECTED);
        break;
    }
    if (animation) {
        CreateAnimationPlayerForObject(animation, self, 0.0f, 1.0f, 0, &self->animationPlayer);
    }
}

s32 ChooseChestHuntKeyHolderState(ChestHuntKeyHolder* self)
{
    s32 state = self->state;
    s32 next = state;
    switch (state) {
    case KEY_HOLDER_WAITING:
        break;
    case KEY_HOLDER_OPENING: {
        AnimationPlayer* opening = self->animationPlayer;
        if (!opening || opening->anim->length <= opening->time) {
            next = KEY_HOLDER_FLYING;
        }
    }
        // fall through: the level's key taken ends either state
    case KEY_HOLDER_FLYING:
        if (g_currentLevel->flags & LEVEL_FLAG_KEY) {
            next = KEY_HOLDER_DONE;
        }
        break;
    }
    return next;
}

// Sends a step of the pattern being played to the pad.
static inline void SendPadPatternStep(PadPatternPlayer* self, s32 step)
{
    u8 motors[2];
    motors[0] = self->pattern->steps[step].motors[0];
    motors[1] = self->pattern->steps[step].motors[1];
    SetPadActuatorBytes(self->port, self->slot, motors);
}

// Assigns the pattern player to a pad. One that had a pad stops what it plays there first.
void ClaimPadPatternPlayer(PadPatternPlayer* self, s32 port, s32 slot)
{
    if (self->state == PAD_PATTERN_UNCLAIMED) {
        SetPadPatternState(self, PAD_PATTERN_IDLE);
    } else {
        SetPadPatternState(self, PAD_PATTERN_RELEASING);
    }
    self->port = port;
    self->slot = slot;
}

// Steps a pad's vibration, once a frame: the pattern's steps in a loop until its time is up or the
// game pauses, then the motors held off for a few frames.
void UpdatePadPatternPlayer(PadPatternPlayer* self)
{
    f32 dt = g_gameClock.step;
    switch (self->state) {
    case PAD_PATTERN_PLAYING:
        if (g_gameClock.running != 0 && self->timeLeft > 0.0f) {
            self->stepTime -= dt;
            if (self->stepTime <= 0.0f) {
                self->step++;
                if (self->step >= self->pattern->count) {
                    self->step = 0;
                }
                SendPadPatternStep(self, self->step);
                self->stepTime = self->pattern->steps[self->step].duration;
            }
            self->timeLeft -= dt;
        } else {
            SetPadPatternState(self, PAD_PATTERN_RELEASING);
        }
        break;
    case PAD_PATTERN_RELEASING:
    case PAD_PATTERN_STOPPING:
        if (self->stepTime > 0.0f) {
            StopPadPatternOutput(self);
            self->stepTime -= dt;
        } else {
            SetPadPatternState(self, self->state == PAD_PATTERN_RELEASING ? PAD_PATTERN_IDLE : PAD_PATTERN_UNCLAIMED);
        }
        break;
    }
}

void StartPadPatternFromTable(PadPatternPlayer* self, s32 index, f32 duration)
{
    StartPadPattern(self, &g_padPatterns[index], duration);
}

// Vibrates the pad with a pattern for `duration` seconds, from the pattern's start even when it is
// already playing.
void StartPadPattern(PadPatternPlayer* self, PadPattern* pattern, f32 duration)
{
    if (self->state != PAD_PATTERN_UNCLAIMED && pattern->count > 0 && IsVibrationEnabled(g_saveData)) {
        self->timeLeft = duration;
        self->pattern = pattern;
        self->step = 0;
        self->stepTime = pattern->steps[0].duration;
        self->state = -1;
        SetPadPatternState(self, PAD_PATTERN_PLAYING);
    }
}

void SetPadPatternState(PadPatternPlayer* self, s32 state)
{
    if (state == self->state) {
        return;
    }
    switch (state) {
    case PAD_PATTERN_PLAYING:
        SendPadPatternStep(self, 0);
        break;
    case PAD_PATTERN_RELEASING:
    case PAD_PATTERN_STOPPING:
        StopPadPatternOutput(self);
        self->stepTime = g_gameClock.step * 4.0f;
        break;
    case PAD_PATTERN_UNCLAIMED:
    case PAD_PATTERN_IDLE:
        break;
    }
    self->state = state;
}

void StopPadPatternOutput(PadPatternPlayer* self)
{
    u8 motors[2];
    motors[0] = 0;
    motors[1] = 0;
    SetPadActuatorBytes(self->port, self->slot, motors);
}

void InitVibrationSetting(void)
{
    if (g_vibrationSetting == VIBRATION_SETTING_UNSET) {
        g_vibrationSetting = VIBRATION_SETTING_FOLLOW_OPTION;
    }
}

// Writes the player's choice, if there is one, into a loaded game's options.
void ApplyVibrationSetting(GameProgress* progress)
{
    switch (g_vibrationSetting) {
    case VIBRATION_SETTING_FOLLOW_OPTION:
        break;
    case VIBRATION_SETTING_ON:
        progress->flags &= ~(u32)GAME_FLAG_VIBRATION_OFF;
        break;
    case VIBRATION_SETTING_OFF:
        progress->flags |= GAME_FLAG_VIBRATION_OFF;
        break;
    }
}

s32 IsVibrationEnabled(GameProgress* progress)
{
    switch (g_vibrationSetting) {
    case VIBRATION_SETTING_FOLLOW_OPTION:
        break;
    case VIBRATION_SETTING_ON:
        return 1;
    case VIBRATION_SETTING_UNSET:
    case VIBRATION_SETTING_OFF:
        return 0;
    }
    return (progress->flags & GAME_FLAG_VIBRATION_OFF) == 0;
}

// Turns vibration on or off, in the game's options and as the player's choice.
void ToggleVibration(GameProgress* progress)
{
    switch (g_vibrationSetting) {
    case VIBRATION_SETTING_FOLLOW_OPTION:
        progress->flags ^= GAME_FLAG_VIBRATION_OFF;
        break;
    case VIBRATION_SETTING_ON:
        progress->flags |= GAME_FLAG_VIBRATION_OFF;
        break;
    case VIBRATION_SETTING_OFF:
        progress->flags &= ~(u32)GAME_FLAG_VIBRATION_OFF;
        break;
    }
    if (progress->flags & GAME_FLAG_VIBRATION_OFF) {
        g_vibrationSetting = VIBRATION_SETTING_OFF;
        return;
    }
    g_vibrationSetting = VIBRATION_SETTING_ON;
}
