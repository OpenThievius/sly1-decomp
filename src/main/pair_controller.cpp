// SPDX-License-Identifier: CC0-1.0
// The file from 0x1A3AE0 to 0x1A7FE8 (its .rodata from 0x24C9C0, its .data from 0x26B778): class
// 0x15 (the walker collider), the pair controller (class 0x5F) and the paired objects (class
// 0x42), classes 0x43, 0x44 and 0x45 (the hit target, the sound state object, the object
// creator) and the pad pattern player. It ends at an exact edge (object_pool.cpp's start). Its
// start is NOT proved by retail: the cut from effect.cpp at 0x1A3AE0 follows the change of role
// only (effect.cpp says what range retail's data allows), and these families could themselves
// be several files. Its .rodata is the FLT_MAX constants of its functions (literals in their code),
// the jump tables, the triangle ControlWalkerCollider copies and the pose table InitPairController copies; its
// .data is the globals below. Its name is ours, after its largest family, the pair controller and
// the paired objects (classes 0x5F and 0x42); none of its families names the whole.
#include "common.h"
#include "assist_controller.h"
#include "game_clock.h"
#include "screen_fade.h"
#include "pause_menu_page.h"
#include "asm_functions.h"
#include "vu0.h"
#include "list_iter.h"
#include "aim_blend_grid.h"
#include "effect_owner.h"
#include "effect_spawner.h"
#include "world.h"
#include "camera.h"
#include "object_gatherer.h"
#include "switched_collider.h"
#include "packet_writer.h"
#include "effect.h"
#include "globals.h"
#include "group_marker.h"
#include "deferred_request.h"
#include "color_fade.h"
#include "paired_object.h"
#include "hit_target.h"
#include "sound_state_object.h"
#include "object_creator.h"
#include "object_pool.h"
#include "pair_controller.h"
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
#include "attachment.h"
#include "message_body.h"
#include "asm_func.h"
#include "mul_rotation.h"
#include "ramp_profile.h"
#include "object_finder.h"
#include "list_walk.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/collider_span.h"
#include "functions/effect_spawner.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/point_graph.h"
#include "functions/pooled_object.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/warp_menu.h"
#include "functions/world.h"
#include "clamped_quadratic.h"

// The three floats of ApproachAngleWithRamp's ramp (g_walkerControlRamp: the top speed, the end
// speed and the ramp time), copied as a doubleword and a word.
struct RampParams {
    s64 speeds __attribute__((packed)); // 0x00: the top and end speeds
    s32 rampTime;                       // 0x08
};

// The class ids the walker collider and the pair controller test objects against
// (config/us/classes.tsv).
enum PairControllerClassId {
    CLASS_ID_PAIRED_OBJECT = 0x42,
    CLASS_ID_HIT_TARGET = 0x43,
    CLASS_ID_SOUND_STATE_OBJECT = 0x44,
};

// The walker collider's states (WalkerCollider::state; ChooseWalkerColliderState).
enum WalkerColliderState {
    WALKER_STATE_IDLE = 0,      // the first stick is released
    WALKER_STATE_MOVING = 1,    // the first stick is pushed
    WALKER_STATE_STARTING = 2,  // its start animation plays (StartWalkerCollider)
    WALKER_STATE_EXITING = 3,   // its exit animation plays and the level exit begins (the pair controller's done state)
};

// The walker collider's sub-states (WalkerCollider::subState): whether the second stick aims.
enum WalkerColliderSubState {
    WALKER_AIM_RESTING = 0,
    WALKER_AIM_AIMING = 1,
};

// The stick magnitudes above which the walker moves (first stick) and aims (second stick).
#define WALKER_MOVE_STICK_THRESHOLD 0.3f
#define WALKER_AIM_STICK_THRESHOLD 0.8f

// The walker collider's object ids: the effect spawners it gathers, the keys its state and
// sub-state walkers are sent to, and the two messages that each resume one of its spawners.
#define WALKER_SPAWNER_ID 0x50
#define WALKER_KEY_IDLE 0x28F
#define WALKER_KEY_MOVING 0x290
#define WALKER_AIM_KEY_RESTING 0x293
#define WALKER_AIM_KEY_AIMING 0x294
#define WALKER_MESSAGE_START_SPAWNER_A 0x295
#define WALKER_MESSAGE_START_SPAWNER_B 0x296

// The sounds the walker collider and the pair controller play.
#define SOUND_WALKER_MOVE_LOOP 0x14D
#define SOUND_PAIRED_ATTACH 0x14E
#define SOUND_WALKER_AIM_LOOP 0x150
#define SOUND_WALKER_SPAWNER_START 0x152

// The notification codes HandleWalkerColliderNotification acts on.
#define NOTIFY_ANIMATION_DONE 5
#define NOTIFY_MESSAGE 0x13

// The pair controller's states (PairController::state; ChoosePairControllerState).
enum PairControllerState {
    PAIR_STATE_WAIT_WALKER = 0,  // waits for the watched walker collider to finish starting
    PAIR_STATE_INTRO = 1,        // the intro step sequence plays in the Binocucom screen
    PAIR_STATE_PLAYING = 2,      // paired objects spawn and attach; the count caption shows
    PAIR_STATE_FAILED = 3,       // a transition was counted: the failure sequence plays
    PAIR_STATE_TRY_AGAIN = 4,    // final: the pause menu's try-again page is open
    PAIR_STATE_SUCCEEDED = 5,    // every object finished: the success sequence plays
    PAIR_STATE_DONE = 6,         // final: the walker collider exits the level
};

// The step sequences the pair controller shows (object ids, found with mode 0x105).
#define PAIR_SEQUENCE_FIND_MODE 0x105
#define PAIR_SEQUENCE_INTRO 0x33B
#define PAIR_SEQUENCE_SUCCESS 0x33D
#define PAIR_SEQUENCE_FAILURE 0x33E
#define STEP_SEQUENCE_PLAYING 3   // StepSequence::state while it plays

// The largest float: the next start or attach time while its limit is reached; and a full turn.
#define NEVER_TIME 3.4028235e+38f
#define TWO_PI 6.2831855f

// The paired object's states (PairedObject::state): ChoosePairedObjectState picks them,
// SetPairedState enters them. A paired object leaves its attachment, finds a partner (a hit
// target, class 0x43) and grabs it on touch, then carries it back onto an attachment.
enum PairedObjectState {
    PAIRED_PARKED = 0,          // on its attachment, still
    PAIRED_LEAVING = 1,         // heading for its attachment's anchor
    PAIRED_WANDERING = 2,       // no partner: roams between random offsets
    PAIRED_CHASING = 3,         // goes to its partner
    PAIRED_GRABBING = 4,        // touched a hit target: plays the attach animation holding it
    PAIRED_RETURNING = 5,       // carries it back to an attachment's anchor (reversing)
    PAIRED_DOCKING = 6,         // then onto the attachment (reversing)
    PAIRED_GRAPH_UNPAIRED = 7,  // runs graphState7 (the controller sends the unpaired ones here)
    PAIRED_GRAPH_ALL = 8,       // runs graphState8 (the controller sends all active ones here)
    PAIRED_HIT = 9,             // hit: plays the remove animation
    PAIRED_GONE = 10,           // out of play, still
};

// A hit target's states (HitTarget::state): 0 untouched, one more per hit, back down one per
// recover delay; HIT_TARGET_BROKEN once it took its hit limit.
enum HitTargetState {
    HIT_TARGET_UNTOUCHED = 0,
    HIT_TARGET_BROKEN = 9,
};

// The attachment's (sound-state object's) states: idle, or active while its paired object docks.
enum AttachmentState {
    ATTACHMENT_IDLE = 0,
    ATTACHMENT_ACTIVE = 1,
};

// The object creator's states: it creates the level's treasure key (an object of class 0x59) and
// flies it to the watched object of its controller.
enum ObjectCreatorState {
    CREATOR_WAITING = 0,
    CREATOR_OPENING = 1,        // plays its start animation
    CREATOR_FLYING = 2,         // flies the key to the controller's watched object
    CREATOR_DONE = 3,           // the level's key is already taken
};

// What ControlWalkerCollider turns its object with: the yaw matrix it builds and the ramp it approaches the
// heading by.
struct HeadingFrame {
    Mat3 rot;          // 0x00
    RampParams ramp;   // 0x30
};

// Eight bytes kept across a copy, at any alignment.
struct Bytes8 { u8 b[8]; };

// A step of a pad pattern: the two bytes the actuators get, and how long they keep them.
struct PadStep {
    u8 bytes[2];            // 0x00
    u8 pad02[0x04 - 0x02];
    f32 delay;              // 0x04
};

// A pad pattern (g_padPatterns, 0x104 bytes): count steps, played in a loop.
struct PadPattern {
    s32 count;              // 0x00
    PadStep steps[32];      // 0x04
};

// The pad pattern player (0x20 bytes, PadRecord::patternPlayer): the pad it drives, its state (0 and 1
// idle, 2 playing, 3 and 4 stopping), the pattern and its step, the time left to play and the time
// left in the step (or before stopping).
struct PadPatternPlayer {
    u8 pad00[0x04];
    s32 port;               // 0x04: PadRecord::port (RequestPadPattern)
    s32 slot;               // 0x08: PadRecord::slot
    s32 state;              // 0x0C
    PadPattern* pattern;    // 0x10
    s32 step;               // 0x14
    f32 timeLeft;           // 0x18
    f32 stepTime;           // 0x1C
};

// A pair controller's pose (0xC0 bytes, twelve quadwords): the table InitPairController copies into
// PairController::poseA and poseB (g_pairControllerPoseTable).
struct __attribute__((aligned(16))) PairPose {
    AlignedQuad q[12];
};

// What ResolveWalkerColliderContact moves: a contact record's normal (+0x80) with its entries of
// 0x40 bytes, each with a point at +0x30.

struct ContactPointEntry {
    u8 pad0[0x30];
    Vec4 point;            // 0x30
};

union ContactPoints {
    ContactPointEntry entries[1];   // 0x00
    struct {
        u8 pad0[0x80];
        Vec4 normal;       // 0x80
    };
};

extern EffectQuad g_unitXQuad;
extern const f32 g_walkerControlRamp[4];
extern const PairPose g_pairControllerPoseTable;
extern f32 g_frameStep;

void SetWalkerColliderState(WalkerCollider* self, s32 n);
void SetWalkerColliderSubState(WalkerCollider* self, s32 state);
void ReadWalkerColliderInput(WalkerCollider* self, PadRecord* src);
s32 ChooseWalkerColliderState(WalkerCollider* self);
s32 ChooseWalkerColliderSubState(WalkerCollider* self);
void UpdatePairControllerTuning(PairController* self, f32 dt);
s32 ChoosePairControllerState(PairController* self);
void SetPairControllerState(PairController* self, s32 mode);
void SpawnPairedObject(PairController* self);
void StartPairedObjects(PairController* self);
void ReleasePairedAttachment(PairController* self, PairedObject* obj);
void FinishPairedObjectTransition(PairController* self, PairedObject* obj);
void RemovePairedObject(PairController* self, PairedObject* obj);
void RemoveFinishedHitTarget(PairController* self, HitTarget* obj);
void ActivatePairedAttachment(void* controller, PairedObject* paired);
void AttachPairedPartner(void* controller, void* paired);
void DetachPairedPartner(void* controller, void* paired);
s32 PairWithNearestWaitingObject(void* self, void* child);
s32 PairWithNearestFreeObject(void* self, void* child);
void SetPairedState(PairedObject* self, s32 mode);
s32 ChoosePairedObjectState(PairedObject* self);
void SteerPairedObjectWithinArea(PairedObject* self, Vec4* goal, s32 flag);
s32 ChooseHitTargetState(HitTarget* self);
void SetHitTargetState(HitTarget* self, s32 value);
void* FindHitTargetChild(Collider* self);
s32 GetSoundStateObjectState(SoundStateObject* self);
void SetSoundStateObjectState(SoundStateObject* self, s32 idx);
s32 ChooseObjectCreatorState(ObjectCreator* self);
void SetObjectCreatorState(ObjectCreator* self, s32 flag);
void StopPadPatternOutput(PadPatternPlayer* self);
void SetPadPatternState(PadPatternPlayer* self, s32 state);
void StartPadPattern(PadPatternPlayer* self, PadPattern* p, f32 f);
int IsPadPatternEnabled(GameProgress* ctx);
s32 GetCurrentEntryVariant(void);
void SetPauseMenuLayerPage(PauseMenu* self, s32 idx, s32 value);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
extern "C" s32 SetPadActuatorBytes(s32 port, s32 slot, u8* src);

ObjectLink g_walkerColliderLoadLinks[2] = { { 0x2, 0x28E, 0x640 }, { 0x2, 0x292, 0x650 } };

ObjectLink g_walkerColliderStartLinks[6] = {
    { 0x4, 0x291, 0x64C },
    { 0x4, 0x299, 0x664 },
    { 0x4, 0x297, 0x65C },
    { 0x4, 0x298, 0x660 },
    { 0x2, 0x29A, 0x680 },
    { 0x2, 0x29B, 0x67C },
};

f32 g_walkerTurnRamp[4] = { 20.0f, 0.0f, 0.30000001192092896f, 0.0f };

ObjectLink g_pairedObjectLinks[6] = {
    { 0x2, 0x29C, 0x58C },
    { 0x2, 0x29D, 0x590 },
    { 0x2, 0x29E, 0x594 },
    { 0x2, 0x29F, 0x598 },
    { 0x2, 0x2A1, 0x5A0 },
    { 0x2, 0x2A2, 0x5A4 }
};

ObjectLink g_hitTargetLoadLinks[1] = { { 0x2, 0x2A3, 0x560 } };

ObjectLink g_hitTargetStartLinks[1] = { { 0x6, 0x2AE, 0x578 } };

f32 g_hitTargetTurnRamp[4] = { 2.0f, 0.0f, 0.699999988079071f, 0.0f };

s32 g_hitTargetStateIds[10] = { 0x2A4, 0x2A5, 0x2A6, 0x2A7, 0x2A8, 0x2A9, 0x2AA, 0x2AB, 0x2AC, 0x2AD };

ObjectLink g_soundStateObjectLinks[1] = { { 0x2, 0x2AF, 0x55C } };

s32 g_soundStateSoundIds[2] = { 688, 689 };

ObjectLink g_objectCreatorLinks[1] = { { 0x2, 0x2B3, 0x560 } };

PadPattern g_padPatterns[11] = {
    { 1, { { { 0x1, 0x0 }, { 0, 0 }, 0.05f } } },
    { 2, { { { 0x0, 0x96 }, { 0, 0 }, 0.05f }, { { 0x0, 0x0 }, { 0, 0 }, 0.05f } } },
    { 2, { { { 0x0, 0xD2 }, { 0, 0 }, 0.05f }, { { 0x0, 0x0 }, { 0, 0 }, 0.1f } } },
    { 2, { { { 0x0, 0xFF }, { 0, 0 }, 0.1f }, { { 0x0, 0x0 }, { 0, 0 }, 0.1f } } },
    { 7, { { { 0x0, 0xD2 }, { 0, 0 }, 0.1f }, { { 0x0, 0xBE }, { 0, 0 }, 0.01f }, { { 0x0, 0xAA }, { 0, 0 }, 0.01f }, { { 0x0, 0x96 }, { 0, 0 }, 0.01f }, { { 0x0, 0x82 }, { 0, 0 }, 0.01f }, { { 0x0, 0x6E }, { 0, 0 }, 0.01f }, { { 0x0, 0x0 }, { 0, 0 }, 0.25f } } },
    { 2, { { { 0x1, 0xFF }, { 0, 0 }, 0.1f }, { { 0x1, 0x0 }, { 0, 0 }, 0.05f } } },
    { 2, { { { 0x0, 0xAA }, { 0, 0 }, 0.05f }, { { 0x0, 0x0 }, { 0, 0 }, 0.1f } } },
    { 2, { { { 0x0, 0xAA }, { 0, 0 }, 0.05f }, { { 0x0, 0x0 }, { 0, 0 }, 0.1f } } },
    { 2, { { { 0x0, 0xAA }, { 0, 0 }, 0.05f }, { { 0x0, 0x0 }, { 0, 0 }, 0.1f } } },
    { 3, { { { 0x0, 0xA0 }, { 0, 0 }, 0.15f }, { { 0x0, 0x0 }, { 0, 0 }, 0.1f }, { { 0x0, 0x5A }, { 0, 0 }, 0.05f } } },
    { 5, { { { 0x0, 0xFF }, { 0, 0 }, 0.2f }, { { 0x0, 0x0 }, { 0, 0 }, 0.08f }, { { 0x0, 0xC8 }, { 0, 0 }, 0.13f }, { { 0x0, 0x0 }, { 0, 0 }, 0.06f }, { { 0x0, 0x96 }, { 0, 0 }, 0.11f } } }
};

s32 g_padPatternSetting = 0;

// Slot 0 of the walker collider: sets up the switched collider, leaves the state and sub-state
// unset (-1) and sets the speed scale the stick's length is multiplied by.
void InitWalkerCollider(WalkerCollider* self)
{
    InitSwitchedCollider(self);
    self->state = -1;
    self->speedScale = 2000.0f;
    self->subState = -1;
}

// Slot 10 of the walker collider: loads the collider and resolves its two object links.
void LoadWalkerCollider(WalkerCollider* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, 2, g_walkerColliderLoadLinks);
}

// Starts the walker collider. Only a walker some pair controller watches takes part: it resolves
// its links, sets its anchors, creates its state and sub-state walkers (when it has their graphs),
// gathers up to three of its effect spawners and starts with its start animation, not aiming. A
// walker no controller watches is taken out of the world.
void StartWalkerCollider(WalkerCollider* self)
{
    StartPlacedObject(self);
    if (self->controller != 0) {
        ResolveObjectLinks(self, 6, g_walkerColliderStartLinks);
        SetColliderAnchors(self, 0, 0, 3, 0);
        if (self->stateGraph != 0) {
            self->stateWalker = CreateStateWalker((StateGraph*)self->stateGraph, self, -1, 0);
        }
        if (self->subStateGraph != 0) {
            self->subStateWalker = CreateStateWalker((StateGraph*)self->subStateGraph, self, -1, 1);
        }
        self->spawnerCount = GatherObjectsById(g_currentWorld, 1, WALKER_SPAWNER_ID, self->spawnerScope, 3, self->spawners);
        SetWalkerColliderState(self, WALKER_STATE_STARTING);
        SetWalkerColliderSubState(self, WALKER_AIM_RESTING);
    } else {
        self->desc->removeFromParent(self);
    }
}

extern const f32 g_walkerControlRamp[4] = { 30.0f, 0.0f, 0.2f, 0.0f };

// Pad control of the walker collider, each frame the player drives it: drops the state animation
// player once it has finished, reads both sticks, sets the move offset along the heading (the
// first stick's length times the speed scale) and turns the aimed part toward the second stick's
// heading by an angle ramp, the new yaw built in the walker's frame.
void ControlWalkerCollider(WalkerCollider* self, PadRecord* src, f32 dt)
{
    HeadingFrame frame;
    if (self->stateAnimDone != 0) {
        StopAnimationPlayer((AnimationPlayer*)self->stateAnimPlayer);
        self->stateAnimPlayer = 0;
        self->stateAnimDone = 0;
    }
    ReadWalkerColliderInput(self, src);
    ComputePolarOffset((Vec3*)&self->moveOffset, self->heading, self->stickLength * self->speedScale, 0.0f);
    // The aimed part's current yaw (its x axis), ramped toward the aim heading
    frame.ramp = *(RampParams*)g_walkerControlRamp;
    f32 yaw = ArctangentOfRatio(self->aimedPart->worldRot.r[0].y, self->aimedPart->worldRot.r[0].x);
    yaw = ApproachAngleWithRamp(yaw, self->aimHeading, g_frameDt, &frame.ramp, 0);
    BuildYawPitchMatrix(yaw, 0.0f, &frame.rot);
    TransformRotationBetweenFrames(0, self, &frame.rot, &frame.rot);
    PlacedObject* aimedPart = (PlacedObject*)self->aimedPart;
    aimedPart->desc02()->setRotation(aimedPart, &frame.rot);
}

// Vu0::NormalizeOr that also gives the length it found.
static inline u128 NormalizeOrLength(u128 v, u128 fallback, f32& length)
{
    u128 len = Vu0::Length(v);
    length = Vu0::ToFloat(len);
    if (length < 0.0001f) {
        return fallback;
    }
    return Vu0::DivX(v, len);
}

// Per-frame update of the walker collider. After the switched collider's update, a walker an
// animation drives takes its position attachment's position and velocity; while exiting it does
// not jump there but closes the distance by a ramp whose speeds add the attachment's speed toward
// it. It then steps the state and sub-state until ChooseWalkerColliderState and
// ChooseWalkerColliderSubState agree, and clears the root tries.
void UpdateWalkerCollider(WalkerCollider* self, f32 dt)
{
    UpdateSwitchedCollider(self, dt);
    if (HasAnimationDrivenAttachment(self) != 0) {
        Vec4 pos;
        Vec4 vel;
        Vec4 toTarget;
        Vec4 dir;
        Vec4 sideVel;
        RampProfile ramp;
        f32 rampSpeed;
        self->positionAttachment->vt->getPos(self->positionAttachment, 0.0f, &pos, &vel);
        if (self->state == WALKER_STATE_EXITING) {
            // The direction to the attachment and the distance left (along x when already there)
            u128 offset = Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->pos));
            Vu0::Q(toTarget) = offset;
            Vu0::Q(dir) = offset;
            f32 distance;
            Vu0::Set(dir, NormalizeOrLength(offset, Vu0::Q(g_unitXVector), distance));
            // The attachment's speed toward it raises the ramp's speeds; the rest of its velocity
            // is kept as is
            f32 along = SplitVectorAlongAxis(&vel, &dir, 0, &sideVel);
            f32* rampLimits = (f32*)self->positionRamp;
            ramp.maxSpeed = rampLimits[0] + along;
            ramp.endSpeed = rampLimits[1] + along;
            ramp.rampTime = rampLimits[2];
            f32 covered = ApproachValueWithRamp(0.0f, distance, g_frameDt, &ramp, &rampSpeed);
            u128 coveredQ = Vu0::Scalar(covered);
            Vu0::Q(pos) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(dir), coveredQ);
            Vu0::Q(vel) = Vu0::MulAddX(Vu0::Q(sideVel), Vu0::Q(dir), Vu0::ScalarAt(rampSpeed));
        }
        self->desc02()->setPosition(self, &pos);
        self->desc02()->setVelocity(self, &vel);
        self->heading = ArctangentOfRatio(vel.y, vel.x);
    }
    // Settle the state, then the sub-state
    s32 nextState;
    while ((nextState = ChooseWalkerColliderState(self)) != self->state) {
        SetWalkerColliderState(self, nextState);
    }
    s32 nextSubState;
    while ((nextSubState = ChooseWalkerColliderSubState(self)) != self->subState) {
        SetWalkerColliderSubState(self, nextSubState);
    }
    ClearRootTries(self);
}

// Reads the pad record's two stick magnitudes into the collider; a stick pushed past its threshold
// also gives its camera-relative heading (the first the move heading, the second the aim heading).
void ReadWalkerColliderInput(WalkerCollider* walker, PadRecord* pad)
{
    if (WALKER_MOVE_STICK_THRESHOLD < pad->stickMagnitude) {
        ComputeCameraRelativeStickHeading(g_camera, pad, 0, &walker->heading);
    }
    walker->stickLength = pad->stickMagnitude;
    if (WALKER_AIM_STICK_THRESHOLD < pad->secondStickMagnitude) {
        ComputeCameraRelativeStickHeading(g_camera, pad, 1, &walker->aimHeading);
    }
    walker->aimLength = pad->secondStickMagnitude;
}

// The walker collider's next state: idle starts moving when the first stick is pushed and stops
// when it is released; the start ends once its animation player is gone. Exiting is final.
s32 ChooseWalkerColliderState(WalkerCollider* self)
{
    s32 next = self->state;
    switch (next) {
    case WALKER_STATE_IDLE:
        if (0.0f < self->stickLength) {
            next = WALKER_STATE_MOVING;
        }
        break;
    case WALKER_STATE_MOVING:
        if (self->stickLength == 0.0f) {
            next = WALKER_STATE_IDLE;
        }
        break;
    case WALKER_STATE_STARTING:
        if (self->stateAnimPlayer == 0) {
            next = WALKER_STATE_MOVING;
        }
        break;
    }
    return next;
}

// Switches the walker collider's state (nothing if unchanged): sends its state walker to the idle
// or moving key (jumping there the first time), stops its effect spawners while idle (resuming them otherwise),
// starts the start or exit animation (exiting also begins the level exit) and keeps the moving
// loop sound playing in every state but idle.
void SetWalkerColliderState(WalkerCollider* self, s32 state)
{
    s32 old = self->state;
    if (old == state) return;
    void* animation = 0;
    self->state = state;
    s32 walkerKey = -1;
    s32 stopSpawners = 0;
    s32 loopSound = SOUND_WALKER_MOVE_LOOP;
    switch (state) {
    case WALKER_STATE_IDLE:
        walkerKey = WALKER_KEY_IDLE;
        stopSpawners = 1;
        loopSound = -1;
        break;
    case WALKER_STATE_MOVING:
        walkerKey = WALKER_KEY_MOVING;
        break;
    case WALKER_STATE_STARTING:
        walkerKey = WALKER_KEY_MOVING;
        animation = self->startAnimation;
        break;
    case WALKER_STATE_EXITING:
        walkerKey = WALKER_KEY_MOVING;
        animation = self->exitAnimation;
        BeginLevelExit(0, SCREEN_FADE_STYLE_SLOW);
        break;
    }
    for (s32 i = 0; i < self->spawnerCount; i++) {
        if (stopSpawners) StopEffectSpawner(((EffectSpawner**)self->spawners)[i]);
        else ResumeEffectSpawner(((EffectSpawner**)self->spawners)[i]);
    }
    if (self->stateWalker) {
        if (old == -1) TeleportStateWalker((StateWalker*)self->stateWalker, walkerKey);
        else SetStateWalkerTarget((StateWalker*)self->stateWalker, walkerKey);
    }
    if (animation) {
        CreateAnimationPlayerWithoutPresetTargets((Animation*)animation, self, 0.0f, 1.0f, 1, (AnimationPlayer**)&self->stateAnimPlayer);
    }
    // Keep the loop sound when it is already the one playing, otherwise replace it
    if (self->stateSound) {
        if (loopSound == *self->stateSound) return;
        StopSoundRecord((PlayingSound*)self->stateSound, 0);
        self->stateSound = 0;
    }
    if (loopSound != -1) {
        StartSoundEffect(loopSound, (PlayingSound**)&self->stateSound, (BaseObject*)self, 0, 10000.0f, 6000.0f, 0.5f, 0.0f, 0.0f, 0, 0);
    }
}

// The walker collider's next sub-state: it aims while the second stick is pushed to the aim
// threshold or beyond.
s32 ChooseWalkerColliderSubState(WalkerCollider* self)
{
    s32 next = self->subState;
    switch (next) {
    case WALKER_AIM_RESTING:
        if (WALKER_AIM_STICK_THRESHOLD <= self->aimLength) {
            next = WALKER_AIM_AIMING;
        }
        break;
    case WALKER_AIM_AIMING:
        if (self->aimLength < WALKER_AIM_STICK_THRESHOLD) {
            next = WALKER_AIM_RESTING;
        }
        break;
    }
    return next;
}

// Switches the walker collider's sub-state (nothing if unchanged): sends its sub-state walker to
// the resting or aiming key (jumping there the first time) and plays the aim loop sound only while
// aiming, replacing the previous sound.
void SetWalkerColliderSubState(WalkerCollider* self, s32 state)
{
    s32 old = self->subState;
    if (old == state) {
        return;
    }
    self->subState = state;
    s32 stateKey;
    s32 sound;
    switch (state) {
    case WALKER_AIM_RESTING:
        stateKey = WALKER_AIM_KEY_RESTING;
        sound = -1;
        break;
    case WALKER_AIM_AIMING:
        stateKey = WALKER_AIM_KEY_AIMING;
        sound = SOUND_WALKER_AIM_LOOP;
        break;
    }
    if (self->subStateWalker != 0) {
        if (old == -1) {
            TeleportStateWalker((StateWalker*)self->subStateWalker, stateKey);
        } else {
            SetStateWalkerTarget((StateWalker*)self->subStateWalker, stateKey);
        }
    }
    if (self->subStateSound != 0) {
        if (sound == *(s32*)self->subStateSound) {
            return;
        }
        StopSoundRecord((PlayingSound*)self->subStateSound, 0);
        self->subStateSound = 0;
    }
    if (sound == -1) {
        return;
    }
    StartSoundEffect(sound, (PlayingSound**)&self->subStateSound, self, 0, 10000.0f, 6000.0f, 1.0f, 0.0f, 0.0f, 0, 0);
}

// Plays the spawner sound at the walker and lets that effect spawner spawn again.
static inline void StartWalkerSpawner(WalkerCollider* self, EffectSpawner** spawner)
{
    StartSoundEffect(SOUND_WALKER_SPAWNER_START, 0, 0, &self->worldPos, 12000.0f, 8000.0f, 0.5f, 0.0f, 0.0f, 0, 0);
    ResumeEffectSpawner(*spawner);
}

// Handles notifications after the switched collider's handler: the state animation player's end
// marks it as done (ControlWalkerCollider drops it), and each of the two spawner messages resumes one of
// its effect spawners with a sound.
void HandleWalkerColliderNotification(WalkerCollider* self, s32 code, MessageBody* rec)
{
    HandleSwitchedColliderNotification(self, code, rec);
    if (code != NOTIFY_ANIMATION_DONE) {
        if (code == NOTIFY_MESSAGE) {
            switch (rec->code) {
            case WALKER_MESSAGE_START_SPAWNER_A:
                StartWalkerSpawner(self, &self->stopSpawnerA);
                break;
            case WALKER_MESSAGE_START_SPAWNER_B:
                StartWalkerSpawner(self, &self->stopSpawnerB);
                break;
            }
        }
        return;
    }
    if (rec == self->stateAnimPlayer) {
        self->stateAnimDone = 1;
    }
}

// Slot 0x80 of the walker collider: steps the collider and turns it toward its heading with the
// walker's turn ramp.
void StepWalkerCollider(WalkerCollider* self, f32 dt)
{
    Mat3 headingRot;
    StepCollider(self, dt);
    BuildYawPitchMatrix(self->heading, 0.0f, &headingRot);
    TurnColliderTowardRotation(self, g_frameDt, &headingRot, g_walkerTurnRamp);
}

// Slot 0x104 of the walker collider: unless an animation drives it, moves the contact's point
// back by its drive (the move offset) without the part along the contact normal:
// point -= moveOffset - (moveOffset . normal) normal.
void ResolveWalkerColliderContact(WalkerCollider* self, ContactPoints* contact, s32 index)
{
    if (HasAnimationDrivenAttachment(self) == 0) {
        Vec4* point = &contact->entries[index].point;
        Vec4 drive;
        Vu0::Vec oldPoint = Vu0::Vec::Of(*point);
        Vu0::Q(drive) = Vu0::Sub(Vu0::Q(self->moveOffset),
                                 Vu0::MulX(Vu0::Q(contact->normal), Vu0::Dot(Vu0::Q(self->moveOffset), Vu0::Q(contact->normal))));
        Vu0::Q(*point) = Vu0::Sub(oldPoint.q, Vu0::Q(drive));
    }
}

// Slot 0x100 of the walker collider: unless an animation drives it, a contact whose normal points
// up (z above 0.7, floor-like) gets friction 20.
void ComputeWalkerColliderContactValue(WalkerCollider* self, BodyContact* contact)
{
    if (HasAnimationDrivenAttachment(self) != 0) {
        return;
    }
    if (0.7f < contact->normal.z) {
        contact->friction = 20.0f;
    }
}

// Computes the collision response as the collider's does, except against a hit target or a paired
// object: for that call its linear anchor is the z axis (mode 1), so the walker pushes them only
// sideways [inference]; both are restored after.
void ComputeWalkerColliderImpulseResponse(WalkerCollider* self, s32 mode, BodyContact* contact, s32 side, ContactEnd* end, ImpulseRow* row)
{
    Vec4 savedAnchor;
    Vec4 savedAnchorMode;
    Collider* other = contact->end[1 - side].body;
    savedAnchor = self->linearAnchor;
    savedAnchorMode = self->linearAnchorModeQuad;
    if (other != 0) {
        if (IsObjectOfKind((BaseObject*)other, CLASS_ID_HIT_TARGET) || IsObjectOfKind((BaseObject*)other, CLASS_ID_PAIRED_OBJECT)) {
            self->linearAnchorMode = 1;
            self->linearAnchor = g_unitZVector;
        }
    }
    ComputeColliderImpulseResponse(self, mode, contact, side, end, row);
    self->linearAnchor = savedAnchor;
    self->linearAnchorModeQuad = savedAnchorMode;
}

// Slot 0x138 of the walker collider: its camera is never free.
s32 IsWalkerColliderCameraFree(void)
{
    return 0;
}

extern const PairPose g_pairControllerPoseTable = { {
    { 2.0f, 5.0f, 0.0f, 0.0f },
    { 0.0f, 1.0f, 0.0f, 0.0f },
    { 0.0f, 8.0f, 0.0f, 0.0f },
    { 0.0f, 1.0f, 0.0f, 0.0f },
    { 1.0f, 2.5f, 0.10000000149011612f, 0.30000001192092896f },
    { 0.0f, 1.0f, 0.0f, 0.0f },
    { 1.5f, 3.0f, 0.15000000596046448f, 0.4000000059604645f },
    { 0.0f, 1.0f, 0.0f, 0.0f },
    { 400.0f, 1500.0f, 0.0f, 0.0f },
    { 0.0f, 1.0f, 0.0f, 0.0f },
    { 3.0f, 6.0f, 0.0f, 0.0f },
    { 0.0f, 1.0f, 0.0f, 0.0f }
} };

// Slot 0 of the pair controller: sets up its seven lists with the link offset of the objects each
// holds, leaves its ids, entry variant and state unset (-1), allows 40 spawns, copies the default
// pose table into both poses and sets the spawn area (radii, y stretch, height).
void InitPairController(PairController* self)
{
    PairPose poseTable;

    InitPlacedObject(self);
    SetListLinkOffset((ObjectList*)self->pairedFirsts, 0x5A0);
    SetListLinkOffset((ObjectList*)self->waitingFirsts, 0x5A0);
    SetListLinkOffset((ObjectList*)self->spareFirsts, 0x5A0);
    SetListLinkOffset((ObjectList*)self->activeSeconds, 0x5B0);
    SetListLinkOffset((ObjectList*)self->spareSeconds, 0x5B0);
    SetListLinkOffset((ObjectList*)self->freeAttachments, 0x568);
    SetListLinkOffset((ObjectList*)self->usedAttachments, 0x568);
    self->firstTemplateId = -1;
    self->secondTemplateId = -1;
    self->watchedObjectId = -1;
    self->targetId = -1;
    self->entryVariant = -1;
    self->state = -1;
    self->spawnLimit = 40;
    poseTable = g_pairControllerPoseTable;
    CopyMemory(self->poseA, &poseTable, sizeof(PairPose));
    CopyMemory(self->poseB, &poseTable, sizeof(PairPose));
    self->kinQuad = *(AlignedQuad*)&g_unitXQuad;
    // The spawn area (the constants loaded in this order, then stored)
    f32 offsetRadius = 2300.0f;
    f32 spawnRadius = 1500.0f;
    f32 yScale = 1.46f;
    f32 spawnHeight = 3000.0f;
    self->spawnHeight = spawnHeight;
    self->offsetRadius = offsetRadius;
    self->spawnRadius = spawnRadius;
    self->yScale = yScale;
    self->innerRadiusBits = 0;
}

// Sets the id of the first paired object's template.
void SetPairControllerFirstTemplateId(PairController* self, s32 id)
{
    self->firstTemplateId = id;
}

// Sets the id of the second paired object's template.
void SetPairControllerSecondTemplateId(PairController* self, s32 id)
{
    self->secondTemplateId = id;
}

// Sets the id of the watched object (the walker collider).
void SetPairControllerHostId(u8* self, s32 id)
{
    ((PairController*)self)->watchedObjectId = id;
}

// Sets the id of the optional target (the object creator).
void SetPairControllerExtraId(PairController* self, s32 id)
{
    self->targetId = id;
}

// Appends an id to the controller's list of attachment ids.
void AppendPairControllerId(PairController* self, s32 id)
{
    s32 count = self->idCount;
    self->ids[count] = id;
    self->idCount = count + 1;
}

// The variant of the current entry from its flags: 2 when bit 2 is set, else 1 when bit 1 is set,
// else 0; the pair controller acts only when it equals its own.
s32 GetCurrentEntryVariant(void)
{
    s32 flags = g_currentLevel->flags;
    if ((flags & 4) == 0) {
        s32 bit1 = flags & 2;
        return bit1 != 0;
    }
    return 2;
}

// The larger of two floats (max.s; through an inline function, b >? a reads a first and gives
// the result b's register, as retail's pose counts are).
static inline f32 MaxF(f32 a, f32 b) { return b >? a; }

// After loading, only for the entry variant it belongs to: finds the objects it controls by id (a
// watched object, two kinds of paired object, an optional target) and tells each its controller;
// makes copies of the two paired objects (enough for the larger pose count) onto spareFirsts and
// spareSeconds, and finds for each of its ids a sound state object for freeAttachments.
void ResolvePairControllerLinks(PairController* self)
{
    PostLoadPlacedObject(self);
    if (self->entryVariant == GetCurrentEntryVariant()) {
        // The watched walker collider, the two paired-object templates and the optional
        // target, each told its controller
        void* watched = FindFirstObjectByIdMode4(g_currentWorld, self->watchedObjectId, self);
        self->watchedObject = watched;
        ((WalkerCollider*)watched)->controller = self;
        PairedObject* firstTemplate = (PairedObject*)FindFirstObjectByIdMode4(g_currentWorld, self->firstTemplateId, self);
        firstTemplate->controller = self;
        PairedObject* secondTemplate = (PairedObject*)FindFirstObjectByIdMode4(g_currentWorld, self->secondTemplateId, self);
        secondTemplate->controller = self;
        if (self->targetId != -1) {
            self->target = (ObjectCreator*)FindFirstObjectByIdMode4(g_currentWorld, self->targetId, self);
            ((HitTarget*)self->target)->controller = self;
        }
        // Enough copies of each template (the template itself first) for the larger of the two
        // poses' counts
        s32 i;
        for (i = 0; (f32)i < MaxF(self->poseA[1], self->poseB[1]); i++) {
            void* copy;
            if (i == 0) {
                copy = firstTemplate;
            } else {
                copy = CreateObjectCopy(firstTemplate, g_currentWorld, firstTemplate->parent);
            }
            AppendToList((ObjectList*)self->spareFirsts, copy);
        }
        for (i = 0; (f32)i < MaxF(self->poseA[9], self->poseB[9]); i++) {
            void* copy;
            if (i == 0) {
                copy = secondTemplate;
            } else {
                copy = CreateObjectCopy(secondTemplate, g_currentWorld, secondTemplate->parent);
            }
            AppendToList((ObjectList*)self->spareSeconds, copy);
        }
        // For each id, its sound state object, a free attachment
        for (i = 0; i < self->idCount; i++) {
            void* found[4];
            s32 foundCount = GatherObjectsByMode(g_currentWorld, 0x104, self->ids[i], self, 2, found);
            void* attachment = 0;
            for (s32 j = 0; j < foundCount; j++) {
                if (IsObjectOfKind((BaseObject*)found[j], CLASS_ID_SOUND_STATE_OBJECT) != 0) {
                    attachment = found[j];
                    break;
                }
            }
            ((SoundStateObject*)attachment)->controller = self;
            AppendToList((ObjectList*)self->freeAttachments, attachment);
        }
    }
}

// Starts the controller. For another entry variant it is taken out of the world; otherwise its
// pose is blended between poseA and poseB by a clamped quadratic of the level's assist level
// (poseOut = (1 - t) poseA + t poseB, 48 values), its tuning values start at the blends' starts and
// it waits for the walker collider.
void BlendPairControllerPose(PairController* self)
{
    StartPlacedObject(self);
    if (self->entryVariant != GetCurrentEntryVariant()) {
        self->desc->removeFromParent(self);
    } else {
        // t = clamp(a + b x + c x^2) of the assist level x
        BlendMotion* curve = &self->kin;
        f32 assist = g_currentLevel->assistLevel;
        f32 value = curve->pos + assist * (curve->vel + assist * curve->acc);
        f32 lo = g_unitRange.lo;
        f32 hi = g_unitRange.hi;
        f32 t;
        if (value < lo) {
            t = lo;
        } else if (hi < value) {
            t = hi;
        } else {
            t = value;
        }
        f32 weightA = 1.0f - t;
        f32* fromA = self->poseA;
        f32* fromB = self->poseB;
        f32* blended = self->poseOut;
        for (u32 i = 0; i < 48; i++) {
            *blended++ = weightA * *fromA++ + t * *fromB++;
        }
        UpdatePairControllerTuning(self, 0.0f);
        SetPairControllerState(self, PAIR_STATE_WAIT_WALKER);
    }
}

// Per-frame update of the controller: after the placed object update it steps its state until
// ChoosePairControllerState agrees. While playing it brings a paired object in (below the spawn
// limit, once the start time has come) and starts a paired object from an attachment when the
// attach time has come; after a success it opens the target creator once no sequence plays.
void UpdatePairController(PairController* self, f32 dt)
{
    ObjectCreator* creator;
    s32 state;
    UpdatePlacedObject(self, dt);
    while ((state = ChoosePairControllerState(self)) != self->state) {
        SetPairControllerState(self, state);
    }
    switch (state) {
    case PAIR_STATE_WAIT_WALKER:
    case PAIR_STATE_INTRO:
    case PAIR_STATE_FAILED:
    case PAIR_STATE_TRY_AGAIN:
    case PAIR_STATE_DONE:
        break;
    case PAIR_STATE_PLAYING:
        if (self->spawnedCount < self->spawnLimit) {
            if (self->nextStartTime < g_gameClock.time) {
                SpawnPairedObject(self);
            }
        }
        if (self->nextAttachTime < g_gameClock.time) {
            StartPairedObjects(self);
        }
        break;
    case PAIR_STATE_SUCCEEDED: {
        creator = self->target;
        if (creator) {
            if (creator->state == CREATOR_WAITING) {
                StepSequence* sequence = self->link;
                if (sequence == 0 || sequence->state != STEP_SEQUENCE_PLAYING) {
                    SetObjectCreatorState(creator, CREATOR_OPENING);
                }
            }
        }
        break;
    }
    }
}

// Slot 0xC8 of the pair controller: shows the count caption while playing and the menus and fade
// are clear, and hides it otherwise.
void ShowPairControllerElement(PairController* self)
{
    s32 visible = 0;
    if (self->state == PAIR_STATE_PLAYING) {
        visible = AreMenusAndFadeClear();
    }
    if (visible != 0) {
        g_pairControllerCountCaption.vt->show(&g_pairControllerCountCaption);
    } else {
        g_pairControllerCountCaption.vt->hide(&g_pairControllerCountCaption);
    }
}

// Chooses the controller's next state: play begins once the walker collider has finished starting
// and the intro sequence is over; a counted transition fails it, every spawn finished succeeds it.
// A failure ends on the try-again page when its sequence is over; a success ends three seconds
// after the target creator is done (with no target, five seconds in, once no sequence plays).
s32 ChoosePairControllerState(PairController* self)
{
    u32 next = self->state;
    switch (next) {
    case PAIR_STATE_WAIT_WALKER:
        if ((u32)((WalkerCollider*)self->watchedObject)->state <= WALKER_STATE_MOVING) next = PAIR_STATE_INTRO;
        break;
    case PAIR_STATE_INTRO:
        if (!self->link || self->link->state != STEP_SEQUENCE_PLAYING) next = PAIR_STATE_PLAYING;
        break;
    case PAIR_STATE_PLAYING:
        if (self->transitionCount) { next = PAIR_STATE_FAILED; break; }
        if (self->finishedCount == self->spawnLimit) next = PAIR_STATE_SUCCEEDED;
        break;
    case PAIR_STATE_FAILED:
        if (self->link->state != STEP_SEQUENCE_PLAYING) next = PAIR_STATE_TRY_AGAIN;
        break;
    case PAIR_STATE_SUCCEEDED:
        if (self->target) {
            if (self->target->state == CREATOR_DONE && self->target->stateTime + 3.0f < g_gameClock.time) next = PAIR_STATE_DONE;
        } else if (self->stateStartTime + 5.0f < g_gameClock.time) {
            if (!self->link || self->link->state != STEP_SEQUENCE_PLAYING) next = PAIR_STATE_DONE;
        }
        break;
    case PAIR_STATE_TRY_AGAIN:
    case PAIR_STATE_DONE:
        break;
    }
    return next;
}

// Shows a step sequence (found by object id) in the Binocucom screen, if there is one, and keeps it
// as the controller's link.
static inline void ShowPairSequence(PairController* self, s32 sequenceId)
{
    void* sequence = FindFirstObjectById(self->world, PAIR_SEQUENCE_FIND_MODE, sequenceId, 0);
    self->link = (StepSequence*)sequence;
    if (sequence) {
        g_binocucomScreen.sequence = sequence;
        PushStackElement(&g_elementStack, &g_binocucomScreen);
    }
}

// Switches the controller's state (nothing if unchanged), noting when and dropping its link. The
// intro shows its sequence (entry variants 0 to 2, unless the level's f14 is set); play points the
// count caption at the finished count and the spawn limit and makes the controller the world's
// active follower; a success shows its sequence, sends every active paired object to its success
// graph and resets the assist level; a failure shows its sequence, sends the paired objects not
// holding their partner to their failure graph and raises the assist level; the try-again state
// opens the pause menu's try-again page; done makes the walker collider exit the level and hides
// the button hint.
void SetPairControllerState(PairController* self, s32 state)
{
    PairedObject* paired;
    ListFrame frame;  // never used: retail's frame has room for it
    if (self->state == state) return;
    self->state = state;
    self->stateStartTime = g_gameClock.time;
    self->link = 0;
    switch (state) {
    case PAIR_STATE_WAIT_WALKER:
        break;
    case PAIR_STATE_INTRO: {
        if (self->entryVariant < 3) {
            if (self->entryVariant >= 0) {
                if (g_currentLevel->f14) {
                    self->link = 0;
                } else {
                    self->link = (StepSequence*)FindFirstObjectById(self->world, PAIR_SEQUENCE_FIND_MODE, PAIR_SEQUENCE_INTRO, 0);
                }
            }
        }
        // Stored through a packed view (an unaligned swl/swr store, as retail's code has it; the
        // plain store is a sw)
        void* sequence = self->link;
        if (sequence) {
            BinocucomScreen* screen = &g_binocucomScreen;
            ((PtrP*)&screen->sequence)->v = sequence;
            PushStackElement(&g_elementStack, screen);
        }
        break;
    }
    case PAIR_STATE_PLAYING: {
        g_pairControllerCountCaption.target = &self->finishedCount;
        g_pairControllerCountCaption.limit = &self->spawnLimit;
        SetWorldActiveFollower(self->world, self);
        break;
    }
    case PAIR_STATE_SUCCEEDED:
        ShowPairSequence(self, PAIR_SEQUENCE_SUCCESS);
        for (paired = self->activeSecondsHead; paired; paired = paired->nextActive) SetPairedState(paired, PAIRED_GRAPH_ALL);
        ResetAssist(&g_assistController);
        break;
    case PAIR_STATE_FAILED:
        ShowPairSequence(self, PAIR_SEQUENCE_FAILURE);
        for (paired = self->activeSecondsHead; paired; paired = paired->nextActive) {
            BaseObject* partner = (BaseObject*)paired->partner;
            if (partner == 0 || partner->parent != paired) SetPairedState(paired, PAIRED_GRAPH_UNPAIRED);
        }
        RaiseAssistForFailure(&g_assistController, 1.0f);
        break;
    case PAIR_STATE_TRY_AGAIN:
        SetPauseMenuLayerPage(&g_pauseMenuElement, 0, PAUSE_MENU_PAGE_TRY_AGAIN_2);
        break;
    case PAIR_STATE_DONE:
        SetWalkerColliderState((WalkerCollider*)self->watchedObject, WALKER_STATE_EXITING);
        g_buttonHintElement.vt->hide(&g_buttonHintElement);
        break;
    }
}

// Whether a spot is too close to object near for object spawning to start there: their xy distance
// is less than the sum of their radii.
static inline s32 IsNearSpot(const Vec4& spot, PairedObject* near, PairedObject* spawning)
{
    u128 offset = Vu0::Sub(Vu0::Q(spot), Vu0::Q(near->worldPos));
    s32 isNear = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(offset, offset))) < spawning->outerRadius + near->outerRadius;
    return isNear;
}

// The same test with the radii added in the other order, as the active list's walk has it.
static inline s32 IsNearSpotOf(const Vec4& spot, PairedObject* near, PairedObject* spawning)
{
    u128 offset = Vu0::Sub(Vu0::Q(spot), Vu0::Q(near->worldPos));
    s32 isNear = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(offset, offset))) < near->outerRadius + spawning->outerRadius;
    return isNear;
}

// Brings the first spare paired object (spareFirsts) into play, unless as many are out as the
// limit allows (then no start is scheduled). It tries up to eight random spots in the ring around
// the spawn centre (its y stretched) and takes the first clear of the active collider and of every
// object in play; the object starts there at the spawn height, at rest with a random heading, joins
// the waiting list, pairs with the nearest waiting object, and the next start is scheduled.
void SpawnPairedObject(PairController* self)
{
    Vec4 spot;
    Vec4 spare;
    Mat3 turn;
    PairedObject* spawning;
    PairedObject* active;
    PairedObject* first;
    PairedObject* collider;
    s32 i;

    if (self->outCount >= self->outLimit) {
        self->nextStartTime = NEVER_TIME;
        return;
    }
    spawning = *(PairedObject**)self->spareFirsts;
    for (i = 0; i < 8; i++) {
        f32 angle = RandomFloatInRange(0.0f, TWO_PI);
        f32 radius = RandomFloatInRange(self->innerRadius + spawning->outerRadius, self->spawnRadius);
        collider = (PairedObject*)GetActiveSwitchedCollider();
        ComputePolarOffset((Vec3*)&spot, angle, radius, 0.0f);
        spot.y = spot.y * self->yScale;
        Vu0::Q(spot) = Vu0::Add(Vu0::Q(self->spawnCentre), Vu0::Q(spot));
        if (collider != 0 && IsNearSpot(spot, collider, spawning)) {
            continue;
        }
        for (active = self->activeSecondsHead; active != 0; active = active->nextActive) {
            if (IsNearSpotOf(spot, active, spawning)) {
                break;
            }
        }
        if (active != 0) {
            continue;
        }
        // Paired objects not carried away (no parent), then the other waiting ones
        for (first = self->pairedFirstsHead; first != 0; first = first->nextFree) {
            if (first->parent == 0 && IsNearSpot(spot, first, spawning)) {
                break;
            }
        }
        if (first != 0) {
            continue;
        }
        for (first = self->waitingFirstsHead; first != 0; first = first->nextFree) {
            if (first != spawning && IsNearSpot(spot, first, spawning)) {
                break;
            }
        }
        if (first == 0) {
            break;
        }
    }
    // Bring the object in at the spot, at rest with a random heading, and pair it
    if (i < 8) {
        self->spawnedCount++;
        self->outCount++;
        spawning->desc->addToParent(spawning);
        spot.z = self->spawnHeight;
        spawning->desc02()->setPosition(spawning, &spot);
        f32 heading = RandomFloatInRange(0.0f, TWO_PI);
        BuildAxisAngleMatrix(&g_unitZVector, heading, &turn);
        spawning->desc02()->setRotation(spawning, &turn);
        spawning->desc02()->setVelocity(spawning, (Vec4*)&g_zeroVector);
        spawning->desc02()->setSpin(spawning, (Vec4*)&g_zeroVector);
        SetColliderAnchors(spawning, 2, (Vec4*)&g_unitZVector, 3, 0);
        SetHitTargetState((HitTarget*)spawning, HIT_TARGET_UNTOUCHED);
        RemoveFromList((ObjectList*)self->spareFirsts, spawning);
        AppendToList((ObjectList*)self->waitingFirsts, spawning);
        PairWithNearestWaitingObject(self, spawning);
        self->nextStartTime = g_gameTime + RandomFloatInRange(self->startDelayMin, self->startDelayMax);
    }
}

// Starts the first spare paired object (spareSeconds) from a random free attachment (both move to
// their used lists), unless as many attachments are out as the limit allows (then no attach is
// scheduled). The object appears at the attachment's position and orientation and leaves it with
// the controller's blended speed and turn; the attachment becomes active, sounds play and the next
// attach is scheduled.
void StartPairedObjects(PairController* self)
{
    if (self->attachCount >= self->attachLimit) {
        self->nextAttachTime = NEVER_TIME;
    } else {
        PairedObject* paired = *(PairedObject**)(self->spareSeconds);
        s32 count = CountListItems((ObjectList*)self->freeAttachments);
        if (count != 0) {
            // The pick-th free attachment, at random
            ListWalk walk((ObjectList*)self->freeAttachments);
            SoundStateObject* attachment;
            s32 pick = RandomIntInRange(0, count - 1);
            s32 left = pick;
            while (left-- >= 0) {
                attachment = (SoundStateObject*)walk.Next();
            }
            RemoveFromList((ObjectList*)self->freeAttachments, attachment);
            AppendToList((ObjectList*)self->usedAttachments, attachment);
            RemoveFromList((ObjectList*)self->spareSeconds, paired);
            AppendToList((ObjectList*)self->activeSeconds, paired);
            paired->attachment = attachment;
            (self->attachCount)++;
            paired->desc->addToParent(paired);
            paired->desc02()->setPosition(paired, &attachment->worldPos);
            paired->desc02()->setRotation(paired, &attachment->worldRot);
            SetPairedState(paired, PAIRED_LEAVING);
            SetSoundStateObjectState(paired->attachment, ATTACHMENT_ACTIVE);
            paired->maxSpeed = self->blendedSpeed;
            paired->maxTurn = self->blendedTurn;
            // The delay range read through a pointer: naming attachDelayMax directly changes retail's code
            f32* attachDelay = &self->attachDelayMin;
            self->nextAttachTime = g_gameClock.time + RandomFloatInRange(self->attachDelayMin, attachDelay[1]);
            StartSoundEffect(-1, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            StartSoundEffect(SOUND_PAIRED_ATTACH, 0, (BaseObject*)attachment, 0, 12000.0f, 5000.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        }
    }
}

// (1 - t) from + t to: the value a tuning blend gives at factor t.
static inline f32 LerpTuning(f32 from, f32 to, f32 t)
{
    return (1.0f - t) * from + t * to;
}

// Recomputes the controller's tuning values at progress dt (the finished fraction), each blended
// from its start to its end value by a clamped quadratic: the start and attach delay ranges, the
// paired objects' speed and turn, and the limits of objects and attachments out. When a limit rises
// while it was reached, the next start (or attach) is scheduled at once.
void UpdatePairControllerTuning(PairController* self, f32 dt)
{
    f32 t0;
    ClampedQuadratic::Get(t0, &self->blend.startDelay.q, dt);
    self->startDelayMin = LerpTuning(self->blend.startDelay.value[0], self->blend.startDelay.value[2], t0);
    self->startDelayMax = LerpTuning(self->blend.startDelay.value[1], self->blend.startDelay.value[3], t0);

    f32 t1;
    ClampedQuadratic::Get(t1, &self->blend.attachDelay.q, dt);
    self->attachDelayMin = LerpTuning(self->blend.attachDelay.value[0], self->blend.attachDelay.value[2], t1);
    self->attachDelayMax = LerpTuning(self->blend.attachDelay.value[1], self->blend.attachDelay.value[3], t1);

    f32 t2;
    ClampedQuadratic::Get(t2, &self->blend.speed.q, dt);
    self->blendedSpeed = LerpTuning(self->blend.speed.value[0], self->blend.speed.value[1], t2);

    f32 t3;
    ClampedQuadratic::Get(t3, &self->blend.turn.q, dt);
    self->blendedTurn = LerpTuning(self->blend.turn.value[0], self->blend.turn.value[1], t3);

    // A higher limit while the old one was reached schedules the next start now
    f32 t4;
    ClampedQuadratic::Get(t4, &self->blend.limit.q, dt);
    s32 limit = (s32)LerpTuning(self->blend.limit.value[0], self->blend.limit.value[1], t4);
    if (self->outLimit < limit && self->outCount == self->outLimit) {
        self->nextStartTime = g_gameClock.time + RandomFloatInRange(self->startDelayMin, self->startDelayMax);
    }
    self->outLimit = limit;

    f32 t5;
    ClampedQuadratic::Get(t5, &self->blend.attachLimit.q, dt);
    limit = (s32)LerpTuning(self->blend.attachLimit.value[0], self->blend.attachLimit.value[1], t5);
    if (self->attachLimit < limit && self->attachCount == self->attachLimit) {
        self->nextAttachTime = g_gameClock.time + RandomFloatInRange(self->attachDelayMin, self->attachDelayMax);
    }
    self->attachLimit = limit;
}

// Takes a finished hit target out of play: counts it as finished (and moves the controller's
// tuning to the finished fraction), returns it to the spare list, sends its paired object after
// the nearest free hit target or, with none, leaves it wandering unpaired, takes the target out of
// the world and, if the out limit had been reached, schedules the next start.
void RemoveFinishedHitTarget(PairController* self, HitTarget* target)
{
    s32 finished = self->finishedCount + 1;
    f32 limit = (f32)self->spawnLimit;
    self->finishedCount = finished;
    UpdatePairControllerTuning(self, (f32)finished / limit);
    if (target->partner != 0) {
        RemoveFromList((ObjectList*)self->pairedFirsts, target);
    } else {
        RemoveFromList((ObjectList*)self->waitingFirsts, target);
    }
    AppendToList((ObjectList*)self->spareFirsts, target);
    if (target->partner != 0) {
        if (PairWithNearestFreeObject(self, target->partner) != 0) {
            SetPairedState((PairedObject*)target->partner, PAIRED_CHASING);
        } else {
            ((HitTarget*)target->partner)->partner = 0;
            SetPairedState((PairedObject*)target->partner, PAIRED_WANDERING);
        }
    }
    target->partner = 0;
    target->desc->removeFromParent(target);
    if (self->outCount == self->outLimit) {
        f32 delay = RandomFloatInRange(self->startDelayMin, self->startDelayMax);
        self->nextStartTime = g_gameClock.time + delay;
    }
    self->outCount = self->outCount - 1;
}

// Returns the paired object's attachment from the used list to the free list, idle, and forgets it.
void ReleasePairedAttachment(PairController* self, PairedObject* paired)
{
    RemoveFromList((ObjectList*)self->usedAttachments, paired->attachment);
    AppendToList((ObjectList*)self->freeAttachments, paired->attachment);
    SetSoundStateObjectState(paired->attachment, ATTACHMENT_IDLE);
    paired->attachment = 0;
}

// The pad pattern player's states.
enum PadPatternState {
    PAD_PATTERN_UNCLAIMED = 0,  // no pad yet (RequestPadPattern claims one)
    PAD_PATTERN_IDLE = 1,
    PAD_PATTERN_PLAYING = 2,
    PAD_PATTERN_RELEASING = 3,  // stops the output, then back to idle
    PAD_PATTERN_STOPPING = 4,   // stops the output, then back to unclaimed
};

// The vibration setting (g_padPatternSetting): unset, follow the option flag, or forced on or off
// (TogglePadPatternSetting records the option flag's side there).
enum PadPatternSetting {
    PAD_SETTING_UNSET = 0,
    PAD_SETTING_FOLLOW_OPTION = 1,
    PAD_SETTING_ON = 2,
    PAD_SETTING_OFF = 3,
};

// GameProgress::optionFlags bit: vibration switched off.
#define OPTION_FLAG_VIBRATION_OFF 0x20

// The classes these objects look for (IsObjectOfKind, FindFirstObjectByIdGathered).
#define CLASS_HIT_TARGET 0x43
#define CLASS_ATTACHMENT_ANCHOR 0x7E
#define CLASS_TREASURE_KEY 0x59
#define FIND_BY_CLASS 0x101

// The binding key that hands the partner to the grab and carry animations.
#define BINDING_KEY_PARTNER 0x2A0

// The kind of message sent to a notify record: an object's position (4), or a hit's velocity
// and position (6).
#define MESSAGE_KIND_POSITION 4
#define MESSAGE_KIND_HIT 6

// Sound effects [inference: by when they play].
#define SOUND_PARTNER_GRABBED 0x151
#define SOUND_PARTNER_DELIVERED 0x51
#define SOUND_PAIRED_HIT 0x37
#define SOUND_HIT_TARGET_BROKEN 0x23
#define SOUND_HIT_TARGET_HIT 0x14F

// Plays a sound effect with no handle, with the given ranges.
static inline void PlayPairSound(s32 sound, Vec4* position, f32 farRange, f32 nearRange)
{
    StartSoundEffect(sound, 0, 0, position, farRange, nearRange, 1.0f, 0.0f, 0.0f, 0, 0);
}

// The largest float: the starting best distance of the nearest-object searches.
#define FAR_DISTANCE 3.4028234663852886e+38f

// The paired object's partner, as a collider.
static inline Collider* PartnerOf(PairedObject* self)
{
    return (Collider*)self->partner;
}

// State 4 entry: the paired object grabs its partner: the partner becomes its child, stops
// moving and spinning and is pinned in place; plays the grab sound.
void AttachPairedPartner(void* controller, void* paired)
{
    // The calls may change the link, so each step reads the partner afresh
    PairedObject* grabber = (PairedObject*)paired;
    PartnerOf(grabber)->desc->reparent(PartnerOf(grabber), grabber);
    PartnerOf(grabber)->desc02()->setVelocity(PartnerOf(grabber), (Vec4*)&g_zeroVector);
    PartnerOf(grabber)->desc02()->setSpin(PartnerOf(grabber), (Vec4*)&g_zeroVector);
    SetColliderAnchors(PartnerOf(grabber), 3, 0, 3, 0);
    PlayPairSound(SOUND_PARTNER_GRABBED, 0, 3000.0f, 300.0f);
}

// Drops the grabbed partner (a paired object removed while holding it): the partner is unparented,
// stops moving and spinning and may again move along z only.
void DetachPairedPartner(PairController* controller, PairedObject* paired)
{
    Collider* partner = (Collider*)paired->partner;

    (void)controller;
    partner->desc->reparent(partner, 0);
    partner->desc02()->setVelocity(partner, (Vec4*)&g_zeroVector);
    partner->desc02()->setSpin(partner, (Vec4*)&g_zeroVector);
    SetColliderAnchors(partner, 2, (Vec4*)&g_unitZVector, 3, 0);
}

// Turns the attachment active as the paired object starts docking onto it (SetPairedState, on the
// change from PAIRED_RETURNING to PAIRED_DOCKING).
void ActivatePairedAttachment(void* controller, PairedObject* paired)
{
    SetSoundStateObjectState(paired->attachment, ATTACHMENT_ACTIVE);
}

// The paired object has docked with its partner (PAIRED_DOCKING to PAIRED_PARKED): counts the
// delivery, returns the partner to spareFirsts, the object to spareSeconds and the attachment to
// freeAttachments (idle again), takes both objects out of the world, clears the links and, where
// the out or attach limit had been reached, schedules the next start or attach time. Plays the
// delivery sound.
void FinishPairedObjectTransition(PairController* self, PairedObject* obj)
{
    self->transitionCount = self->transitionCount + 1;
    RemoveFromList((ObjectList*)self->pairedFirsts, obj->partner);
    AppendToList((ObjectList*)self->spareFirsts, obj->partner);
    RemoveFromList((ObjectList*)self->activeSeconds, obj);
    AppendToList((ObjectList*)self->spareSeconds, obj);
    RemoveFromList((ObjectList*)self->usedAttachments, obj->attachment);
    AppendToList((ObjectList*)self->freeAttachments, obj->attachment);
    PartnerOf(obj)->desc->reparent(PartnerOf(obj), 0);
    PartnerOf(obj)->desc->removeFromParent(PartnerOf(obj));
    obj->desc->removeFromParent(obj);
    SetSoundStateObjectState(obj->attachment, ATTACHMENT_IDLE);
    obj->attachment = 0;
    ((PairedObject*)obj->partner)->partner = 0;
    obj->partner = 0;
    if (self->outCount == self->outLimit) {
        f32 delay = RandomFloatInRange(self->startDelayMin, self->startDelayMax);
        self->nextStartTime = g_gameClock.time + delay;
    }
    self->outCount = self->outCount - 1;
    if (self->attachCount == self->attachLimit) {
        f32 delay = RandomFloatInRange(self->attachDelayMin, self->attachDelayMax);
        self->nextAttachTime = g_gameClock.time + delay;
    }
    self->attachCount = self->attachCount - 1;
    PlayPairSound(SOUND_PARTNER_DELIVERED, 0, 3000.0f, 300.0f);
}

// The paired object's remove animation ended (it leaves PAIRED_HIT): it goes back to spareSeconds
// (its attachment to freeAttachments, idle), drops its partner if it held it and returns it to the
// waiting list (paired again with the nearest wandering object if there is one), clears its links,
// leaves the world, and, where the attach limit had been reached, schedules the next attach time.
void RemovePairedObject(PairController* self, PairedObject* obj)
{
    RemoveFromList((ObjectList*)self->activeSeconds, obj);
    AppendToList((ObjectList*)self->spareSeconds, obj);
    if (obj->attachment != 0) {
        RemoveFromList((ObjectList*)self->usedAttachments, obj->attachment);
        AppendToList((ObjectList*)self->freeAttachments, obj->attachment);
        SetSoundStateObjectState(obj->attachment, ATTACHMENT_IDLE);
    }
    PairedObject* partner = (PairedObject*)obj->partner;
    if (partner != 0) {
        if (partner->parent == obj) {
            DetachPairedPartner(self, obj);
        }
        RemoveFromList((ObjectList*)self->pairedFirsts, partner);
        AppendToList((ObjectList*)self->waitingFirsts, partner);
        if (PairWithNearestWaitingObject(self, partner) == 0) {
            partner->partner = 0;
        }
    }
    obj->attachment = 0;
    obj->partner = 0;
    obj->desc->removeFromParent(obj);
    if (self->attachCount == self->attachLimit) {
        f32 delay = RandomFloatInRange(self->attachDelayMin, self->attachDelayMax);
        self->nextAttachTime = g_gameClock.time + delay;
    }
    self->attachCount = self->attachCount - 1;
}

// The distance from b to a on the ground (their x and y).
static inline f32 GroundDistance(u128 a, u128 b)
{
    u128 d = Vu0::Sub(a, b);
    return Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(d, d)));
}

// A paired object without a partner looks for one: the waiting hit target nearest it on the
// ground becomes its partner (and it the target's) and moves to pairedFirsts. Gives 1, or 0 when
// no target waits.
s32 PairWithNearestFreeObject(void* self, void* child)
{
    ListFrame frame;
    PairController* controller = (PairController*)self;
    PairedObject* seeker = (PairedObject*)child;
    if (IsListEmpty((ObjectList*)controller->waitingFirsts) != 0) {
        return 0;
    }
    f32 best = FAR_DISTANCE;
    PairedObject* found;
    for (PairedObject* target = controller->waitingFirstsHead; target != 0; target = target->nextFree) {
        f32 dist = GroundDistance(Vu0::Q(target->worldPos), Vu0::Q(seeker->worldPos));
        if (dist < best) {
            best = dist;
            found = target;
        }
    }
    seeker->partner = found;
    found->partner = seeker;
    RemoveFromList((ObjectList*)controller->waitingFirsts, found);
    AppendToList((ObjectList*)controller->pairedFirsts, found);
    return 1;
}

// The paired object touched the hit target "target" (ChoosePairedObjectState): they become each
// other's partners, the target moving from the waiting to the paired list if it had no partner.
// The object's former target goes back to waiting and looks for another seeker; the target's
// former seeker wanders off and looks for another target.
void LinkPairedObjects(PairController* self, PairedObject* obj, PairedObject* target)
{
    PairedObject* oldTarget = (PairedObject*)obj->partner;
    if (oldTarget != 0 && oldTarget == target) {
        return;
    }
    PairedObject* oldSeeker = (PairedObject*)target->partner;
    obj->partner = target;
    target->partner = obj;
    if (oldSeeker == 0) {
        RemoveFromList((ObjectList*)self->waitingFirsts, target);
        AppendToList((ObjectList*)self->pairedFirsts, target);
    }
    if (oldTarget != 0) {
        RemoveFromList((ObjectList*)self->pairedFirsts, oldTarget);
        AppendToList((ObjectList*)self->waitingFirsts, oldTarget);
        oldTarget->partner = 0;
        PairWithNearestWaitingObject(self, oldTarget);
    }
    if (oldSeeker != 0) {
        oldSeeker->partner = 0;
        SetPairedState(oldSeeker, PAIRED_WANDERING);
        if (PairWithNearestFreeObject(self, oldSeeker) != 0) {
            SetPairedState(oldSeeker, PAIRED_CHASING);
        }
    }
}

// A waiting hit target looks for a seeker: the wandering paired object without a partner nearest
// it on the ground becomes its partner and starts chasing it; the target moves to pairedFirsts.
// Gives 1, or 0 when no paired object wanders free.
s32 PairWithNearestWaitingObject(void* self, void* child)
{
    ListFrame frame;
    PairController* controller = (PairController*)self;
    PairedObject* target = (PairedObject*)child;
    f32 best = FAR_DISTANCE;
    PairedObject* found = 0;
    for (PairedObject* seeker = controller->activeSecondsHead; seeker != 0; seeker = seeker->nextActive) {
        if (seeker->partner == 0 && seeker->state == PAIRED_WANDERING) {
            f32 dist = GroundDistance(Vu0::Q(target->worldPos), Vu0::Q(seeker->worldPos));
            if (dist < best) {
                best = dist;
                found = seeker;
            }
        }
    }
    if (found == 0) {
        return 0;
    }
    target->partner = found;
    found->partner = target;
    RemoveFromList((ObjectList*)controller->waitingFirsts, target);
    AppendToList((ObjectList*)controller->pairedFirsts, target);
    SetPairedState(found, PAIRED_CHASING);
    return 1;
}

// After the grab, the paired object picks where to carry its partner: the free attachment nearest
// it on the ground moves to the used list and becomes its attachment. Gives 0 when none is free.
s32 AssignNearestListedObjectToPair(PairController* self, PairedObject* obj)
{
    ListFrame frame;
    if (IsListEmpty((ObjectList*)self->freeAttachments) != 0) {
        return 0;
    }
    f32 best = FAR_DISTANCE;
    SoundStateObject* found = 0;
    for (SoundStateObject* attachment = self->freeAttachmentsHead; attachment != 0; attachment = attachment->listNext) {
        f32 dist = GroundDistance(Vu0::Q(attachment->worldPos), Vu0::Q(obj->worldPos));
        if (dist < best) {
            best = dist;
            found = attachment;
        }
    }
    RemoveFromList((ObjectList*)self->freeAttachments, found);
    AppendToList((ObjectList*)self->usedAttachments, found);
    obj->attachment = found;
    return 1;
}

// Picks the next point a wandering paired object roams to: a random angle and a random radius up
// to the controller's offsetRadius, the y squashed by the controller's yScale (an ellipse).
void RandomizePairedObjectOffset(PairController* self, PairedObject* obj)
{
    f32 angle = RandomFloatInRange(0.0f, 6.2831855f);
    f32 radius = RandomFloatInRange(0.0f, self->offsetRadius);
    ComputePolarOffset((Vec3*)&obj->steerTarget, angle, radius, 0.0f);
    obj->steerTarget.y = obj->steerTarget.y * self->yScale;
}

// The controller's current pose (a property target of the object host: its fields are read and
// set through it): poses of 0xC0 bytes from +0x3E0, poseIndex picks one.
void* GetPairControllerPose(void* self)
{
    PairController* controller = (PairController*)self;
    return (u8*)self + (controller->poseIndex * 0xC0 + 0x3E0);
}

// Slot 0 of the paired object: collider set-up, no state yet (-1), a new roaming point every 1 to
// 2.5 seconds, and anchors that keep it upright (it turns about z only).
void InitPairedObject(PairedObject* self)
{
    InitCollider(self);
    self->state = -1;
    self->offsetWaitMin = 1.0f;
    self->offsetWaitMax = 2.5f;
    SetColliderAnchors(self, 1, (Vec4*)&g_unitZVector, 2, (Vec4*)&g_unitZVector);
}

// Slot 10 of the paired object: loads the collider, resolves its six object links and sets up its
// notify group.
void LoadPairedObject(PairedObject* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, 6, g_pairedObjectLinks);
    FindOrBuildMemberGroup(&self->notifyRecord, self);
}

// Slot 9 of the paired object: copies as a collider but keeps its own 8-byte field at +0x5B0.
void CopyPairedObject(PairedObject* self, PairedObject* src)
{
    Bytes8 kept = *(Bytes8*)&self->blob5B0;
    CopyCollider(self, src);
    *(Bytes8*)&self->blob5B0 = kept;
}

// Slot 16 of the paired object: starts the placed object, parks it and takes it out of the world
// until the controller sends it out.
void StartPairedObject(PairedObject* self)
{
    StartPlacedObject(self);
    SetPairedState(self, PAIRED_PARKED);
    self->desc->removeFromParent(self);
}

// Slot 17, each frame: settles the state the object should be in, then steers as that state wants.
void UpdatePairedObject(PairedObject* self, f32 dt)
{
    Vec4 anchor;
    UpdateCollider(self, dt);
    s32 state;
    for (;;) {
        state = ChoosePairedObjectState(self);
        if (state == self->state) {
            break;
        }
        SetPairedState(self, state);
    }
    switch (state) {
    // Leaving: heading for its attachment's anchor
    case PAIRED_LEAVING:
        ConvertPositionToWorld((BaseObject*)self->attachment->anchorChild, &anchor);
        SteerPairedObjectWithinArea(self, &anchor, 0);
        break;
    // Unpaired: wander between random points, a new one on reaching it (50 units) or when its time is up
    case PAIRED_WANDERING: {
        if (self->nextOffsetTime < g_gameClock.time || GroundDistance(Vu0::Q(self->worldPos), Vu0::Q(self->steerTarget)) < 50.0f) {
            RandomizePairedObjectOffset((PairController*)self->controller, self);
            self->nextOffsetTime = g_gameClock.time + RandomFloatInRange(self->offsetWaitMin, self->offsetWaitMax);
        }
        SteerPairedObjectWithinArea(self, &self->steerTarget, 0);
        break;
    }
    // Paired: go to the partner
    case PAIRED_CHASING:
        SteerPairedObjectWithinArea(self, &((PlacedObject*)self->partner)->worldPos, 0);
        break;
    // Back to the attachment's anchor, then onto the attachment, both reversing
    case PAIRED_RETURNING:
        ConvertPositionToWorld((BaseObject*)self->attachment->anchorChild, &anchor);
        SteerPairedObjectWithinArea(self, &anchor, 1);
        break;
    case PAIRED_DOCKING:
        SteerPairedObjectWithinArea(self, &self->attachment->worldPos, 1);
        break;
    // Every other state holds still
    case PAIRED_PARKED:
    case PAIRED_GRABBING:
    case PAIRED_GRAPH_UNPAIRED:
    case PAIRED_GRAPH_ALL:
    case PAIRED_HIT:
    case PAIRED_GONE:
        self->desc02()->setVelocity(self, (Vec4*)&g_zeroVector);
        self->desc02()->setSpin(self, (Vec4*)&g_zeroVector);
        break;
    }
}

// v made unit length (no test for zero; SteerPairedObjectWithinArea).
static inline u128 Normalized(Vec4 v)
{
    return Vu0::DivX(Vu0::Q(v), Vu0::Length(Vu0::Q(v)));
}

// The smaller of two floats (min.s; through an inline function the result takes b's register).
static inline f32 MinF(f32 a, f32 b) { return a <? b; }

// Steers the object toward goal in the horizontal plane around the controller's inner circle (a
// path that would cross it goes instead to 1.5 inner radii from the centre, on the side it
// crosses). Facing more than 3 degrees off it stops and turns; otherwise it moves at up to
// maxSpeed (backwards if asked) and turns at up to maxTurn per second.
void SteerPairedObjectWithinArea(PairedObject* self, Vec4* goal, s32 backwards)
{
    Vec4 from;
    Vec4 to;
    Vec4 delta;
    from = self->worldPos;
    from.z = 0.0f;
    to = *goal;
    to.z = 0.0f;
    PairController* area = (PairController*)self->controller;
    if (0.0001f < area->innerRadius) {
        ColliderSpan span;
        if (CollectBoundsSpans(&area->spawnCentre, &from, &to, area->innerRadius, 1, &span)) {
            Vec4 mid;
            Vec4 dir;
            Vu0::Q(mid) = Vu0::MulXSum(Vu0::Q(span.q[0]), Vu0::Scalar(0.5f), Vu0::Q(span.q[1]), Vu0::Scalar(0.5f));
            Vu0::Q(dir) = Vu0::Sub(Vu0::Q(mid), Vu0::Q(((PairController*)self->controller)->spawnCentre));
            Vu0::Q(dir) = Normalized(dir);
            Vu0::Q(to) = Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(((PairController*)self->controller)->innerRadius * 1.5f));
        }
    }
    // Turn in place until facing the goal, then drive at it
    Vu0::Q(delta) = Vu0::Sub(Vu0::Q(to), Vu0::Q(from));
    f32 bearing = ArctangentOfRatio(delta.y, delta.x);
    f32 heading = ArctangentOfRatio(self->worldRot.r[0].y, self->worldRot.r[0].x);
    if (backwards) {
        heading = WrapAngle(heading + 3.1415927f);
    }
    f32 turn = WrapAngle(bearing - heading);
    if (0.05235988f < __builtin_fabsf(turn)) {
        self->desc02()->setVelocity(self, (Vec4*)&g_zeroVector);
    } else {
        f32 speed = MinF(Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(delta))) / g_gameClock.dt, self->maxSpeed);
        if (backwards) {
            speed = -speed;
        }
        Vec4 v;
        Vu0::Q(v) = Vu0::FromFloats(speed, 0.0f, 0.0f);
        SetPlacedObjectLocalVelocity(self, &v);
    }
    // Turn to face it this frame, limited to maxTurn a second either way
    f32 spin = turn / g_gameClock.dt;
    f32 leftLimit = -self->maxTurn;
    if (spin < leftLimit) {
        spin = leftLimit;
    } else if (self->maxTurn < spin) {
        spin = self->maxTurn;
    }
    SetPlacedObjectSpinFromFloats(self, 0.0f, 0.0f, spin);
}

// The state the paired object should be in now: touching a hit target while leaving, wandering or
// chasing grabs it; having left its attachment it chases the nearest waiting target or wanders;
// once the grab animation ends it heads for the nearest free attachment (or wanders if none is
// free), then docks when within 10 units of the anchor and of the attachment; a hit ends in
// PAIRED_GONE.
s32 ChoosePairedObjectState(PairedObject* self)
{
    Vec4 anchor;
    s32 next = self->state;
    switch (next) {
    case PAIRED_LEAVING: {
        void* target = FindHitTargetChild(self);
        if (target != 0) {
            LinkPairedObjects((PairController*)self->controller, self, (PairedObject*)target);
            next = PAIRED_GRABBING;
            break;
        }
        ConvertPositionToWorld((BaseObject*)self->attachment->anchorChild, &anchor);
        if (GroundDistance(Vu0::Q(anchor), Vu0::Q(self->worldPos)) < 10.0f) {
            next = PAIRED_WANDERING;
            if (PairWithNearestFreeObject(self->controller, self) != 0) {
                next = PAIRED_CHASING;
            }
        }
        break;
    }
    case PAIRED_WANDERING:
    case PAIRED_CHASING: {
        void* target = FindHitTargetChild(self);
        if (target != 0) {
            LinkPairedObjects((PairController*)self->controller, self, (PairedObject*)target);
            next = PAIRED_GRABBING;
        }
        break;
    }
    case PAIRED_GRABBING: {
        AnimationPlayer* grab = (AnimationPlayer*)self->activeHandle;
        if (grab != 0 && grab->time < ((Animation*)self->attachAnimation)->length) {
            next = PAIRED_GRABBING;
            break;
        }
        if (AssignNearestListedObjectToPair((PairController*)self->controller, self) != 0) {
            next = PAIRED_RETURNING;
        } else {
            next = PAIRED_WANDERING;
        }
        break;
    }
    case PAIRED_RETURNING:
        ConvertPositionToWorld((BaseObject*)self->attachment->anchorChild, &anchor);
        if (GroundDistance(Vu0::Q(self->worldPos), Vu0::Q(anchor)) < 10.0f) {
            next = PAIRED_DOCKING;
        }
        break;
    case PAIRED_DOCKING:
        if (GroundDistance(Vu0::Q(self->worldPos), Vu0::Q(self->attachment->worldPos)) < 10.0f) {
            next = PAIRED_PARKED;
        }
        break;
    case PAIRED_PARKED:
    case PAIRED_GRAPH_UNPAIRED:
    case PAIRED_GRAPH_ALL:
    case PAIRED_GONE:
        break;
    case PAIRED_HIT:
        next = PAIRED_GONE;
        break;
    }
    return next;
}

// Switches the paired object's state: stops its animation player and state walker, runs the old
// state's exit action (frees the attachment on leaving it, activates it on docking, delivers the
// partner on parking, removes the object after a hit), then starts what the new state needs: the
// roam, grab (grabbing the partner first), carry or remove animation, the partner bound to the
// latter two, or the state graph of the two graph states.
void SetPairedState(PairedObject* self, s32 mode)
{
    TargetBinding buf[2];
    TargetBinding* binding;
    void* animation;
    void* stateGraph;

    if (self->state == mode) return;
    if (self->activeHandle) {
        StopAnimationPlayer((AnimationPlayer*)self->activeHandle);
        self->activeHandle = 0;
    }
    if (self->soundHandle) {
        DestroyStateWalker((StateWalker*)self->soundHandle);
        self->soundHandle = 0;
    }
    switch (self->state) {
    case PAIRED_LEAVING:
        ReleasePairedAttachment((PairController*)self->controller, self);
        break;
    case PAIRED_RETURNING:
        if (mode == PAIRED_DOCKING) ActivatePairedAttachment(self->controller, self);
        break;
    case PAIRED_DOCKING:
        if (mode == PAIRED_PARKED) FinishPairedObjectTransition((PairController*)self->controller, self);
        break;
    case PAIRED_HIT:
        RemovePairedObject((PairController*)self->controller, self);
        break;
    default:
        break;
    }
    self->state = mode;
    animation = 0;
    stateGraph = 0;
    self->stateTime = g_gameClock.time;
    binding = buf;
    switch (mode) {
    case PAIRED_PARKED: case PAIRED_GONE:
        break;
    case PAIRED_LEAVING: case PAIRED_WANDERING: case PAIRED_CHASING:
        animation = self->roamAnimation;
        break;
    case PAIRED_GRABBING:
        AttachPairedPartner(self->controller, self);
        binding->key = BINDING_KEY_PARTNER; binding->object = self->partner; binding++;
        animation = self->attachAnimation;
        break;
    case PAIRED_RETURNING: case PAIRED_DOCKING:
        binding->key = BINDING_KEY_PARTNER; binding->object = self->partner; binding++;
        animation = self->pairedAnimation;
        break;
    case PAIRED_GRAPH_UNPAIRED:
        stateGraph = self->graphState7;
        break;
    case PAIRED_GRAPH_ALL:
        stateGraph = self->graphState8;
        break;
    case PAIRED_HIT:
        animation = self->removeAnimation;
        break;
    }
    if (animation) CreateAnimationPlayer((Animation*)animation, self, binding - buf, buf, 1, (AnimationPlayer**)&self->activeHandle, 0.0f, 1.0f);
    if (stateGraph) self->soundHandle = CreateStateWalker((StateGraph*)stateGraph, self, -1, 1);
}

// Handles an event on a paired object: damage knocks it into PAIRED_HIT from any active state (while
// docking, its partner target breaks too). Once hit it sends its notify record the hit (its velocity
// lifted by 3000 in z, and its position) and plays the hit sound. Gives whether the event had any
// flags.
s32 HandlePairedHit(PairedObject* self, ObjectEvent* ev)
{
    if (ev->eventFlags & OBJECT_EVENT_FLAG_DAMAGE) {
        switch (self->state) {
        case PAIRED_LEAVING: case PAIRED_WANDERING: case PAIRED_CHASING: case PAIRED_GRABBING:
        case PAIRED_RETURNING: case PAIRED_GRAPH_UNPAIRED: case PAIRED_GRAPH_ALL:
            SetPairedState(self, PAIRED_HIT);
            break;
        case PAIRED_DOCKING: {
            HitTarget* target = (HitTarget*)self->partner;
            SetPairedState(self, PAIRED_HIT);
            if (target) SetHitTargetState(target, HIT_TARGET_BROKEN);
            break;
        }
        }
        if (self->state == PAIRED_HIT) {
            HitTarget* listener = (HitTarget*)self->notifyRecord;
            if (listener) {
                SlotMessage message;
                message.kind = MESSAGE_KIND_HIT;
                message.va = ev->velocity;
                message.vb = ev->pos;
                message.va.z += 3000.0f;
                listener->desc->receiveMessage(listener, &message);
            }
            PlayPairSound(SOUND_PAIRED_HIT, &ev->pos, 12000.0f, 8000.0f);
        }
    }
    return ev->eventFlags != 0;
}

// The hit target the collider is touching: the first of its contacts, with contact data, whose
// object is a hit target; 0 if none.
void* FindHitTargetChild(Collider* self)
{
    ContactRow* cur = self->contacts->head;
    while (cur) {
        if (cur->head != 0 && IsObjectOfKind(cur->other, CLASS_HIT_TARGET) != 0)
            return cur->other;
        cur = cur->next;
    }
    return 0;
}

// Slot 0 of the hit target: collider set-up, anchors that let it move along z only, no state yet
// (-1), 8 hits to break, one level recovered a second, hits at most every 0.2 seconds, and a
// spawner scale of a constant 1.
void InitHitTarget(HitTarget* self)
{
    InitCollider(self);
    SetColliderAnchors(self, 2, (Vec4*)&g_unitZVector, 3, 0);
    TimePolynomial* scale = &self->scalePoly;
    self->recoverDelay = 1.0f;
    scale->x = 1.0f;
    self->hitLimit = 8;
    self->state = -1;
    self->hitInterval = 0.2f;
    scale->y = 0.0f;
    scale->z = 0.0f;
}

// Slot 10 of the hit target: loads the collider, resolves its object link and sets up its notify
// group.
void LoadHitTarget(HitTarget* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, 1, g_hitTargetLoadLinks);
    FindOrBuildMemberGroup(&self->notifyRecord, self);
}

// Slot 9 of the hit target: copies as a collider but keeps its own 8-byte field at +0x5A0.
void CopyHitTarget(HitTarget* self, HitTarget* src)
{
    Bytes8 kept = *(Bytes8*)&self->blob5A0;
    CopyCollider(self, src);
    *(Bytes8*)&self->blob5A0 = kept;
}

// Slot 16 of the hit target: starts the placed object, resolves its link, keeps its effect
// spawner's interval range (UpdateHitTarget scales it), starts its sound walker, and takes it out
// of the world untouched until the controller places it.
void StartHitTarget(HitTarget* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, 1, g_hitTargetStartLinks);
    if (self->scaledObject != 0) {
        self->spawnerInterval = self->scaledObject->delay;
    }
    if (self->soundId != 0) {
        self->soundHandle = (void*)CreateStateWalker((StateGraph*)self->soundId, self, -1, 0);
    }
    SetHitTargetState(self, HIT_TARGET_UNTOUCHED);
    self->desc->removeFromParent(self);
}

// Slot 17 of the hit target, each frame: settles its state, then drives its effect spawner from
// how fast it falls: while falling the spawner runs with its interval range scaled by the
// quadratic scalePoly of the fall speed (clamped to g_unitRange); otherwise it is held.
void UpdateHitTarget(HitTarget* self, f32 dt)
{
    UpdateCollider(self, dt);
    s32 next;
    while ((next = ChooseHitTargetState(self)) != self->state) {
        SetHitTargetState(self, next);
    }
    if (self->scaledObject != 0) {
        f32 fallSpeed = -self->velocity.z;
        if (9.99999975e-05f < fallSpeed) {
            ResumeEffectSpawner(self->scaledObject);
            TimePolynomial* poly = &self->scalePoly;
            f32 scale = poly->x + fallSpeed * (poly->y + fallSpeed * poly->z);
            f32 lo = g_unitRange.lo;
            f32 hi = g_unitRange.hi;
            f32 clamped;
            if (scale < lo) {
                clamped = lo;
            } else if (hi < scale) {
                clamped = hi;
            } else {
                clamped = scale;
            }
            f32 delayMin = self->spawnerIntervalMin * clamped;
            f32 delayMax = self->spawnerIntervalMax * clamped;
            EffectSpawner* spawner = self->scaledObject;
            spawner->delayMin = delayMin;
            spawner->delayMax = delayMax;
        } else {
            StopEffectSpawner(self->scaledObject);
        }
    }
}

// Slot 0x80 of the hit target: steps the collider and, unless a paired object holds it, rights it
// with the hit target's turn ramp.
void StepHitTarget(HitTarget* self, f32 dt)
{
    StepCollider(self, dt);
    if (self->parent == 0) {
        Mat3 upright;
        RotateMatrixUpright(&self->worldRot, 0, &upright);
        TurnColliderTowardRotation(self, g_frameDt, &upright, g_hitTargetTurnRamp);
    }
}

// Slot 0x100 of the hit target: its contacts bounce at 0.6 of the usual.
void ComputeHitTargetContactValue(HitTarget* self, BodyContact* contact)
{
    contact->bounce = contact->bounce * 0.6f;
}

// Handles an event on a hit target: a strike on a free (not held), unbroken target at least
// hitInterval after its last change raises its state by one, playing the hit sound; the strike
// that reaches hitLimit breaks it instead, sends its notify record the hit (its velocity lifted by
// 1000 in z, and its position) and plays the break sound. Gives whether the event had any flags.
s32 ApplyHitTargetHit(HitTarget* self, ObjectEvent* ev)
{
    if ((ev->eventFlags & OBJECT_EVENT_FLAG_STRIKE) != 0 && self->parent == 0) {
        s32 hits = self->state;
        if (hits != HIT_TARGET_BROKEN && !(g_gameClock.time < self->stateTime + self->hitInterval)) {
            hits += 1;
            if (hits >= self->hitLimit) {
                SetHitTargetState(self, HIT_TARGET_BROKEN);
                void* listener = self->notifyRecord;
                if (listener != 0) {
                    SlotMessage message;
                    message.va = ev->velocity;
                    f32 liftedZ = message.va.z + 1000.0f;
                    message.kind = MESSAGE_KIND_HIT;
                    message.vb = ev->pos;
                    message.va.z = liftedZ;
                    ((BaseObject*)listener)->desc->receiveMessage((BaseObject*)listener, &message);
                }
                PlayPairSound(SOUND_HIT_TARGET_BROKEN, &ev->pos, 12000.0f, 8000.0f);
            } else {
                SetHitTargetState(self, hits);
                PlayPairSound(SOUND_HIT_TARGET_HIT, &ev->pos, 12000.0f, 8000.0f);
            }
        }
    }
    return ev->eventFlags != 0;
}

// The state a hit target should be in: one hit level lower each recoverDelay since the last change;
// a broken target is set up again untouched (the controller has taken it back by then).
s32 ChooseHitTargetState(HitTarget* self)
{
    // Kept with gotos: the nested if/else forms (with or without early returns, the broken case
    // tested first or last, one goto to a trailing label) all lay the blocks out differently.
    s32 hits = self->state;
    if (hits > 0) {
        if (hits >= HIT_TARGET_BROKEN) {
            if (hits == HIT_TARGET_BROKEN) {
                goto setUp;
            }
            goto done;
        }
        f32 sinceChange = g_gameClock.time - self->stateTime;
        if (self->recoverDelay < sinceChange) {
            hits -= 1;
        }
        goto done;
    }
    goto done;
setUp:
    hits = HIT_TARGET_UNTOUCHED;
done:
    return hits;
}

// Changes a hit target's state: tells the controller when it leaves HIT_TARGET_BROKEN, stamps the
// clock and moves its sound walker to the new state's sound (jumping straight there for the first
// state).
void SetHitTargetState(HitTarget* self, s32 value)
{
    s32 old = self->state;
    if (value == old) {
        return;
    }
    if (old == HIT_TARGET_BROKEN) {
        RemoveFinishedHitTarget((PairController*)self->controller, self);
    }
    self->state = value;
    self->stateTime = g_gameClock.time;
    void* walker = self->soundHandle;
    if (walker != 0) {
        s32 stateKey = g_hitTargetStateIds[value];
        if (old == -1) {
            TeleportStateWalker((StateWalker*)walker, stateKey);
        } else {
            SetStateWalkerTarget((StateWalker*)walker, stateKey);
        }
    }
}

// The attachment (sound-state object, class 0x44) is where paired objects start from and deliver
// their partners to; its sound walker follows its state.

// Slot 0 of the sound-state object: collider set-up, no state yet (-1).
void InitSoundStateObject(SoundStateObject* self)
{
    InitCollider(self);
    self->state = -1;
}

// Slot 10 of the sound-state object: loads the collider and resolves its object link.
void LoadSoundStateObject(SoundStateObject* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, 1, g_soundStateObjectLinks);
}

// Slot 9 of the sound-state object: copies as a collider but keeps its own 8 bytes of kept data.
void CopySoundStateObject(SoundStateObject* self, SoundStateObject* src)
{
    PackedWord8 kept;
    kept = self->keptBytes;
    CopyCollider(self, src);
    self->keptBytes = kept;
}

// Slot 16 of the sound-state object: starts the placed object, starts its sound walker, finds its
// anchor (its first child of class 0x7E: the point paired objects leave by and come back to) and
// makes it idle.
void StartSoundStateObject(SoundStateObject* self)
{
    ListFrame frame;
    StartPlacedObject(self);
    if (self->soundId != 0) {
        self->soundHandle = (void*)CreateStateWalker((StateGraph*)self->soundId, self, -1, 1);
    }
    BaseObject* child = (BaseObject*)self->children.head;
    while (child != 0) {
        if (IsObjectOfKind(child, CLASS_ATTACHMENT_ANCHOR) != 0) {
            self->anchorChild = child;
            break;
        }
        child = child->next;
    }
    SetSoundStateObjectState(self, ATTACHMENT_IDLE);
}

// Slot 17 of the sound-state object: updates the collider, then settles its state.
void UpdateSoundStateObject(SoundStateObject* self, f32 dt)
{
    UpdateCollider(self, dt);
    s32 next;
    while ((next = GetSoundStateObjectState(self)) != self->state) {
        SetSoundStateObjectState(self, next);
    }
}

// The state a sound-state object should be in: its own (only the controller changes it).
s32 GetSoundStateObjectState(SoundStateObject* self) { return self->state; }

// Changes a sound-state object's state, stamps the clock and moves its sound walker to the sound of
// the new state (jumping straight there for the first state).
void SetSoundStateObjectState(SoundStateObject* self, s32 state)
{
    s32 old = self->state;
    if (old == state) return;
    self->state = state;
    void* walker = self->soundHandle;
    f32 now = g_gameClock.time;
    self->stateTime = now;
    if (walker == 0) return;
    s32 sound = g_soundStateSoundIds[state];
    if (old == -1) TeleportStateWalker((StateWalker*)walker, sound);
    else SetStateWalkerTarget((StateWalker*)walker, sound);
}

// Slot 0 of the object creator: collider set-up, no state yet (-1), pinned in place.
void InitObjectCreator(ObjectCreator* self)
{
    InitCollider(self);
    self->state = -1;
    SetColliderAnchors(self, 3, 0, 3, 0);
}

// Slot 10 of the object creator: loads the collider, resolves its object link and sets up its
// notify group.
void LoadObjectCreator(ObjectCreator* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, 1, g_objectCreatorLinks);
    FindOrBuildMemberGroup(&self->notifyRecord, self);
}

// Slot 16 of the object creator: starts the placed object; without a controller to fly to it
// leaves the world, otherwise it finds the key among its children and waits.
void StartObjectCreator(ObjectCreator* self)
{
    StartPlacedObject(self);
    if (self->createsObject == 0) {
        self->desc->removeFromParent(self);
        return;
    }
    self->created = FindFirstObjectByIdGathered(self->world, FIND_BY_CLASS, CLASS_TREASURE_KEY, self->children.head);
    SetObjectCreatorState(self, CREATOR_WAITING);
}

// dir = d made unit length, or fallback when d is shorter than 0.0001.
static inline void SetDirectionOr(Vec4& dir, u128 d, const Vec4& fallback)
{
    Vu0::Q(dir) = d;
    u128 len = Vu0::Length(d);
    if (Vu0::ToFloatMoved(len) < 0.0001f) {
        dir = fallback;
    } else {
        Vu0::Q(dir) = Vu0::DivX(d, len);
    }
}

// Slot 17 of the creator, each frame: settles its state; while flying, the key heads for the
// controller's watched object, speeding up along a ramp to 3000 and facing where it goes.
void UpdateObjectCreator(ObjectCreator* self, f32 dt)
{
    Vec4 dir;
    RampProfile ramp;
    Vec4 vel;
    UpdateCollider(self, dt);
    s32 v;
    while ((v = ChooseObjectCreatorState(self)) != self->state) {
        SetObjectCreatorState(self, v);
    }
    if (v == CREATOR_FLYING) {
        PairController* controller = (PairController*)self->createsObject;
        SetDirectionOr(dir, Vu0::Sub(Vu0::Q(((PlacedObject*)controller->watchedObject)->worldPos), Vu0::Q(((PlacedObject*)self->created)->worldPos)), g_unitXVector);
        f32 currentSpeed = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(((PlacedObject*)self->created)->velocity)));
        ramp.Set(3000.0f, 0.0f, 0.2f);
        f32 speed = ApproachValueWithRamp(currentSpeed, 3000.0f, g_frameDt, &ramp, 0);
        Vu0::Q(vel) = Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(speed));
        PlacedObject* key = (PlacedObject*)self->created;
        key->desc02()->setVelocity(key, &vel);
        Mat3 basis;
        BuildBasisFromX(&dir, &basis);
        ((PlacedObject*)self->created)->desc02()->setRotation((PlacedObject*)self->created, &basis);
    }
}

// Switches the creator's state (nothing if unchanged): stops its animation player; opening starts
// its start animation and sends its notify record its position; flying releases the key from the
// creator and sets the key's state to 1.
void SetObjectCreatorState(ObjectCreator* self, s32 idx)
{
    if (self->state != idx) {
        if (self->activeHandle != 0) {
            StopAnimationPlayer((AnimationPlayer*)self->activeHandle);
            self->activeHandle = 0;
        }
        self->state = idx;
        void* animation = 0;
        self->stateTime = g_gameClock.time;
        switch (idx) {
        case CREATOR_OPENING: {
            void* notifyRecord = self->notifyRecord;
            animation = self->startAnimation;
            if (notifyRecord != 0) {
                SlotMessage message;
                message.kind = MESSAGE_KIND_POSITION;
                message.qb = *(Quad16*)&self->worldPos;
                ((BaseObject*)notifyRecord)->desc->receiveMessage((BaseObject*)notifyRecord, &message);
            }
            break;
        }
        case CREATOR_FLYING: {
            // The reparent may change the link, so the key is read again
            PlacedObject* key = (PlacedObject*)self->created;
            key->desc->reparent(key, 0);
            key = (PlacedObject*)self->created;
            key->desc02()->setState(key, 1);
            break;
        }
        }
        if (animation != 0) CreateAnimationPlayerWithoutPresetTargets((Animation*)animation, self, 0.0f, 1.0f, 0, (AnimationPlayer**)&self->activeHandle);
    }
}

// The state the object creator should be in: opening becomes flying when the start animation has
// ended; while opening or flying, it is done once the level's key is taken.
s32 ChooseObjectCreatorState(ObjectCreator* self)
{
    s32 state = self->state;
    s32 next = state;
    switch (state) {
    case CREATOR_WAITING:
        break;
    case CREATOR_OPENING: {
        AnimationPlayer* opening = (AnimationPlayer*)self->activeHandle;
        if (opening == 0 || opening->anim->length <= opening->time) {
            next = CREATOR_FLYING;
        }
    }
        // fall through: opening or flying, it is done once the key is taken
    case CREATOR_FLYING:
        if (g_currentLevel->flags & LEVEL_FLAG_KEY) {
            next = CREATOR_DONE;
        }
        break;
    }
    return next;
}

// Claims the player for a pad's port and slot: an unclaimed player becomes idle, a claimed one
// stops what it plays first.
void RequestPadPattern(PadPatternPlayer* self, s32 port, s32 slot)
{
    if (self->state == PAD_PATTERN_UNCLAIMED) {
        SetPadPatternState(self, PAD_PATTERN_IDLE);
    } else {
        SetPadPatternState(self, PAD_PATTERN_RELEASING);
    }
    self->port = port;
    self->slot = slot;
}

// Steps the vibration pattern player once per frame: while playing (and the game clock runs) it
// counts down the step and total times and, at the end of a step, sends the next step's (looping)
// actuator bytes to the pad; when the total time is used up or the clock stops it starts
// releasing. Releasing or stopping, it keeps the output off for the step time, then becomes idle
// (releasing) or unclaimed (stopping).
void UpdatePadPattern(PadPatternPlayer* self)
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
                u8 bytes[2];
                bytes[0] = self->pattern->steps[self->step].bytes[0];
                bytes[1] = self->pattern->steps[self->step].bytes[1];
                SetPadActuatorBytes(self->port, self->slot, bytes);
                self->stepTime = self->pattern->steps[self->step].delay;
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
            // Releasing ends idle (1), stopping unclaimed (0)
            SetPadPatternState(self, self->state == PAD_PATTERN_RELEASING);
        }
        break;
    }
}

// Starts pad pattern number index of the global pattern table.
void StartPadPatternFromTable(PadPatternPlayer* self, s32 index, f32 time)
{
    StartPadPattern(self, &g_padPatterns[index], time);
}

// Plays a pad pattern for "duration" seconds when the player is claimed, the pattern has steps and
// vibration is on: starts from its first step (restarting even if it was already playing).
void StartPadPattern(PadPatternPlayer* self, PadPattern* pattern, f32 duration)
{
    if (self->state != PAD_PATTERN_UNCLAIMED && pattern->count > 0) {
        if (IsPadPatternEnabled(g_saveData) != 0) {
            self->timeLeft = duration;
            self->pattern = pattern;
            self->step = 0;
            f32 firstDelay = pattern->steps[0].delay;
            self->state = -1;
            self->stepTime = firstDelay;
            SetPadPatternState(self, PAD_PATTERN_PLAYING);
        }
    }
}

// Changes a pad pattern player's state: playing sends the first step's two bytes to the pad;
// releasing and stopping turn the output off and keep it off for four frame steps.
void SetPadPatternState(PadPatternPlayer* self, s32 state)
{
    u8 bytes[2];
    if (state == self->state) return;
    switch (state) {
    case PAD_PATTERN_PLAYING:
        bytes[0] = self->pattern->steps[0].bytes[0];
        bytes[1] = self->pattern->steps[0].bytes[1];
        SetPadActuatorBytes(self->port, self->slot, bytes);
        self->state = state;
        return;
    case PAD_PATTERN_RELEASING:
    case PAD_PATTERN_STOPPING:
        StopPadPatternOutput(self);
        self->stepTime = g_frameStep * 4.0f;
        break;
    case PAD_PATTERN_UNCLAIMED:
    case PAD_PATTERN_IDLE:
        break;
    }
    self->state = state;
}

// Sends zeros to the pad's actuators for the player's port and slot, stopping the output.
void StopPadPatternOutput(PadPatternPlayer* self)
{
    u8 bytes[2];
    bytes[0] = 0;
    bytes[1] = 0;
    SetPadActuatorBytes(self->port, self->slot, bytes);
}

// Makes an unset vibration setting follow the option flag.
void InitPadPatternSetting(void)
{
    if (g_padPatternSetting == PAD_SETTING_UNSET) {
        g_padPatternSetting = PAD_SETTING_FOLLOW_OPTION;
    }
}

// Writes a forced vibration setting into the option flags (on clears the off flag, off sets it).
void ApplyPadPatternSetting(GameProgress* progress)
{
    switch (g_padPatternSetting) {
    case PAD_SETTING_FOLLOW_OPTION:
        break;
    case PAD_SETTING_ON:
        progress->optionFlags &= ~(u32)OPTION_FLAG_VIBRATION_OFF;
        break;
    case PAD_SETTING_OFF:
        progress->optionFlags |= OPTION_FLAG_VIBRATION_OFF;
        break;
    }
}

// Whether vibration is on: forced on or off by the setting, unset counts as off, and otherwise the
// option flag decides.
s32 IsPadPatternEnabled(GameProgress* progress)
{
    switch (g_padPatternSetting) {
    case PAD_SETTING_FOLLOW_OPTION:
        break;
    case PAD_SETTING_ON:
        return 1;
    case PAD_SETTING_UNSET:
    case PAD_SETTING_OFF:
        return 0;
    }
    return ((progress->optionFlags >> 5) ^ 1) & 1;
}

// The vibration option was toggled: following the option flag flips it, a forced setting writes
// the other side (forced on sets the off flag, forced off clears it);
// then the setting is forced to whichever side the flag now says.
void TogglePadPatternSetting(GameProgress* self)
{
    switch (g_padPatternSetting) {
    case PAD_SETTING_FOLLOW_OPTION: self->optionFlags = self->optionFlags ^ OPTION_FLAG_VIBRATION_OFF; break;
    case PAD_SETTING_ON: self->optionFlags = self->optionFlags | OPTION_FLAG_VIBRATION_OFF; break;
    case PAD_SETTING_OFF: self->optionFlags = self->optionFlags & ~(u32)OPTION_FLAG_VIBRATION_OFF; break;
    }
    if (self->optionFlags & OPTION_FLAG_VIBRATION_OFF) {
        g_padPatternSetting = PAD_SETTING_OFF;
        return;
    }
    g_padPatternSetting = PAD_SETTING_ON;
}
