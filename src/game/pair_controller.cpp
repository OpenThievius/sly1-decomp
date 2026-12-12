// SPDX-License-Identifier: CC0-1.0
// The file from 0x1A3AE0 to 0x1A7FE8 (its .rodata from 0x24C9C0, its .data from 0x26B778): class
// 0x15 (the submarine), the chest hunt manager (class 0x5F) and the crabs (class 0x42), classes
// 0x43, 0x44 and 0x45 (the treasure chest, the sound state object, the object creator) and the
// pad pattern player.
//
// The chest hunt is Treasure in the Depths, the submarine job of Tide of Terror [inference: its
// rules match the job's]: the manager drops treasure chests (40 in all, chestTotal) into a ring
// around its center; Sly steers the submarine with the left stick and aims (and fires
// [inference]) with the right; each chest breaks after hitLimit hits (8 by default; the level may
// load another) and counts as opened; crabs come out of tubes (sound state objects), chase the
// nearest free chest, grab it and carry it back to the nearest free tube. A crab hit on the way
// drops its chest (hit while docking, the chest breaks). Every chest opened wins (the treasure key's creator, class 0x45, is
// started); one chest delivered to a tube fails the job (the try-again page). The pause menu
// leaves level (1, 6), an episode 1 level, through this manager (LEVEL_KEY_CHEST_HUNT). The
// classes were formerly named WalkerCollider (0x15), PairController (0x5F), PairedObject (0x42)
// and HitTarget (0x43). It ends at an exact edge (object_pool.cpp's start). Its
// start is NOT proved by retail: the cut from effect.cpp at 0x1A3AE0 follows the change of role
// only (effect.cpp says what range retail's data allows), and these families could themselves
// be several files. Its .rodata is the FLT_MAX constants of its functions (literals in their code),
// the jump tables, the triangle ControlSubmarine copies and the pose table InitChestHuntManager copies; its
// .data is the globals below. Its name is ours, after its largest family under the classes' former
// names, the pair controller and the paired objects (classes 0x5F and 0x42); none of its families
// names the whole.
#include "common.h"
#include "class_id.h"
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
#include "fleeing_critter.h"
#include "switched_collider.h"
#include "packet_writer.h"
#include "effect.h"
#include "globals.h"
#include "group_marker.h"
#include "deferred_request.h"
#include "color_fade.h"
#include "crab.h"
#include "treasure_chest.h"
#include "sound_state_object.h"
#include "object_creator.h"
#include "object_pool.h"
#include "chest_hunt_manager.h"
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
#include "functions/climbable.h"
#include "functions/assist_controller.h"
#include "functions/object_list.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/world.h"
#include "clamped_quadratic.h"
#include "math_constants.h"

// The three floats of ApproachAngleWithRamp's ramp: the top speed, the end speed and the ramp time.
struct RampParams {
    f32 maxSpeed;   // 0x00
    f32 endSpeed;   // 0x04: the speed at the target
    f32 rampTime;   // 0x08
};

// g_submarineControlRamp: the ramp and an unused fourth float (RampProfile's maxAccel slot).
struct PaddedRampParams {
    RampParams ramp;    // 0x00
    f32 unused;         // 0x0C
};

// The submarine's states (Submarine::state; ChooseSubmarineState).
enum SubmarineState {
    SUBMARINE_STATE_IDLE = 0,      // the first stick is released
    SUBMARINE_STATE_MOVING = 1,    // the first stick is pushed
    SUBMARINE_STATE_STARTING = 2,  // its start animation plays (StartSubmarine)
    SUBMARINE_STATE_EXITING = 3,   // its exit animation plays and the level exit begins (the chest hunt manager's done state)
};

// The submarine's aim states (Submarine::aimState): whether the second stick aims [inference: fires].
enum SubmarineAimState {
    SUBMARINE_AIM_RESTING = 0,
    SUBMARINE_AIM_AIMING = 1,
};

// The stick magnitudes above which the submarine moves (first stick) and aims (second stick).
#define SUBMARINE_MOVE_STICK_THRESHOLD 0.3f
#define SUBMARINE_AIM_STICK_THRESHOLD 0.8f

// The submarine's object ids: the effect spawners it gathers, the keys its state and
// sub-state walkers are sent to, and the two messages that each resume one of its spawners.
#define SUBMARINE_SPAWNER_ID 0x50
#define SUBMARINE_KEY_IDLE 0x28F
#define SUBMARINE_KEY_MOVING 0x290
#define SUBMARINE_AIM_KEY_RESTING 0x293
#define SUBMARINE_AIM_KEY_AIMING 0x294
#define SUBMARINE_MESSAGE_START_SPAWNER_A 0x295
#define SUBMARINE_MESSAGE_START_SPAWNER_B 0x296

// The sounds the submarine and the chest hunt manager play.
#define SOUND_SUBMARINE_MOVE_LOOP 0x14D
#define SOUND_CRAB_LEAVES_TUBE 0x14E
#define SOUND_SUBMARINE_AIM_LOOP 0x150
#define SOUND_SUBMARINE_SPAWNER_START 0x152

// The chest hunt manager's states (ChestHuntManager::state; ChooseChestHuntState).
enum ChestHuntState {
    CHEST_HUNT_STATE_WAIT_SUBMARINE = 0,  // waits for the watched submarine to finish starting
    CHEST_HUNT_STATE_INTRO = 1,        // the intro step sequence plays in the Binocucom screen
    CHEST_HUNT_STATE_PLAYING = 2,      // chests drop and crabs come out; the count caption shows
    CHEST_HUNT_STATE_FAILED = 3,       // a crab delivered a chest: the failure sequence plays
    CHEST_HUNT_STATE_TRY_AGAIN = 4,    // final: the pause menu's try-again page is open
    CHEST_HUNT_STATE_SUCCEEDED = 5,    // every chest opened: the success sequence plays
    CHEST_HUNT_STATE_DONE = 6,         // final: the submarine exits the level
};

// The step sequences the chest hunt manager shows (object ids, searched for over the whole world).
#define CHEST_HUNT_SEQUENCE_INTRO 0x33B
#define CHEST_HUNT_SEQUENCE_SUCCESS 0x33D
#define CHEST_HUNT_SEQUENCE_FAILURE 0x33E

// The crab's states (Crab::state): ChooseCrabState picks them,
// SetCrabState enters them. A crab leaves its tube, finds a partner (a treasure
// chest, class 0x43) and grabs it on touch, then carries it back onto a tube.
enum CrabState {
    CRAB_IN_TUBE = 0,          // on its tube, still
    CRAB_LEAVING = 1,         // heading for its tube's anchor
    CRAB_WANDERING = 2,       // no partner: roams between random offsets
    CRAB_CHASING = 3,         // goes to its partner
    CRAB_GRABBING = 4,        // touched a treasure chest: plays the attach animation holding it
    CRAB_RETURNING = 5,       // carries it back to a tube's anchor (reversing)
    CRAB_DOCKING = 6,         // then onto the tube (reversing)
    CRAB_GRAPH_UNPAIRED = 7,  // runs graphState7 (the controller sends the unpaired ones here)
    CRAB_GRAPH_ALL = 8,       // runs graphState8 (the controller sends all active ones here)
    CRAB_HIT = 9,             // hit: plays the remove animation
    CRAB_GONE = 10,           // out of play, still
};

// A treasure chest's states (TreasureChest::state): 0 untouched, one more per hit, back down one per
// recover delay; TREASURE_CHEST_BROKEN once it took its hit limit.
enum TreasureChestState {
    TREASURE_CHEST_UNTOUCHED = 0,
    TREASURE_CHEST_BROKEN = 9,
};

// The tube's (sound-state object's) states: idle, or active while its crab docks.
enum TubeState {
    TUBE_IDLE = 0,
    TUBE_ACTIVE = 1,
};

// The object creator's states: it creates the level's treasure key (an object of class 0x59) and
// flies it to the watched object of its controller.
enum ObjectCreatorState {
    CREATOR_WAITING = 0,
    CREATOR_OPENING = 1,        // plays its start animation
    CREATOR_FLYING = 2,         // flies the key to the controller's watched object
    CREATOR_DONE = 3,           // the level's key is already taken
};

// What ControlSubmarine turns its object with: the yaw matrix it builds and the ramp it approaches the
// heading by.
struct HeadingFrame {
    Mat3 rot;          // 0x00
    RampParams ramp;   // 0x30
};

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

// A chest hunt manager's pose (0xC0 bytes, twelve quadwords): the table InitChestHuntManager copies into
// ChestHuntManager::poseA and poseB (g_chestHuntPoseTable).
struct __attribute__((aligned(16))) ChestHuntPose {
    AlignedQuad q[12];
};

// What ResolveSubmarineContact moves: a contact record's normal (+0x80) with its entries of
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

extern AlignedQuad g_unitXQuad;
extern const PaddedRampParams g_submarineControlRamp;
extern const ChestHuntPose g_chestHuntPoseTable;
extern f32 g_frameStep;

void SetSubmarineState(Submarine* self, s32 n);
void SetSubmarineAimState(Submarine* self, s32 state);
void ReadSubmarineInput(Submarine* self, PadRecord* src);
s32 ChooseSubmarineState(Submarine* self);
s32 ChooseSubmarineAimState(Submarine* self);
void UpdateChestHuntTuning(ChestHuntManager* self, f32 dt);
s32 ChooseChestHuntState(ChestHuntManager* self);
void SetChestHuntState(ChestHuntManager* self, s32 mode);
void SpawnTreasureChest(ChestHuntManager* self);
void ReleaseCrabFromTube(ChestHuntManager* self);
void ReleaseCrabTube(ChestHuntManager* self, Crab* obj);
void DeliverCrabChest(ChestHuntManager* self, Crab* obj);
void RemoveHitCrab(ChestHuntManager* self, Crab* obj);
void RemoveOpenedTreasureChest(ChestHuntManager* self, TreasureChest* obj);
void ActivateCrabTube(void* controller, Crab* crab);
void GrabCrabChest(void* controller, void* crab);
void DropCrabChest(void* controller, void* crab);
s32 PairChestWithNearestCrab(void* self, void* child);
s32 PairCrabWithNearestChest(void* self, void* child);
void SetCrabState(Crab* self, s32 mode);
s32 ChooseCrabState(Crab* self);
void SteerCrabWithinArea(Crab* self, Vec4* goal, s32 flag);
s32 ChooseTreasureChestState(TreasureChest* self);
void SetTreasureChestState(TreasureChest* self, s32 value);
void* FindTouchedTreasureChest(Collider* self);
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

ObjectLink g_submarineLoadLinks[2] = { { 0x2, 0x28E, 0x640 }, { 0x2, 0x292, 0x650 } };

ObjectLink g_submarineStartLinks[6] = {
    { 0x4, 0x291, 0x64C },
    { 0x4, 0x299, 0x664 },
    { 0x4, 0x297, 0x65C },
    { 0x4, 0x298, 0x660 },
    { 0x2, 0x29A, 0x680 },
    { 0x2, 0x29B, 0x67C },
};

f32 g_submarineTurnRamp[4] = { 20.0f, 0.0f, 0.30000001192092896f, 0.0f };

ObjectLink g_crabLinks[6] = {
    { 0x2, 0x29C, 0x58C },
    { 0x2, 0x29D, 0x590 },
    { 0x2, 0x29E, 0x594 },
    { 0x2, 0x29F, 0x598 },
    { 0x2, 0x2A1, 0x5A0 },
    { 0x2, 0x2A2, 0x5A4 }
};

ObjectLink g_treasureChestLoadLinks[1] = { { 0x2, 0x2A3, 0x560 } };

ObjectLink g_treasureChestStartLinks[1] = { { 0x6, 0x2AE, 0x578 } };

f32 g_treasureChestTurnRamp[4] = { 2.0f, 0.0f, 0.699999988079071f, 0.0f };

s32 g_treasureChestStateIds[10] = { 0x2A4, 0x2A5, 0x2A6, 0x2A7, 0x2A8, 0x2A9, 0x2AA, 0x2AB, 0x2AC, 0x2AD };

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

// Slot 0 of the submarine: sets up the switched collider, leaves the state and sub-state
// unset (-1) and sets the speed scale the stick's length is multiplied by.
void InitSubmarine(Submarine* self)
{
    InitSwitchedCollider(self);
    self->state = -1;
    self->speedScale = 2000.0f;
    self->aimState = -1;
}

// Slot 10 of the submarine: loads the collider and resolves its two object links.
void LoadSubmarine(Submarine* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, 2, g_submarineLoadLinks);
}

// Starts the submarine. Only a walker some chest hunt manager watches takes part: it resolves
// its links, sets its anchors, creates its state and sub-state walkers (when it has their graphs),
// gathers up to three of its effect spawners and starts with its start animation, not aiming. A
// walker no controller watches is taken out of the world.
void StartSubmarine(Submarine* self)
{
    StartPlacedObject(self);
    if (self->controller != 0) {
        ResolveObjectLinks(self, 6, g_submarineStartLinks);
        SetColliderAnchors(self, 0, 0, 3, 0);
        if (self->stateGraph != 0) {
            self->stateWalker = CreateStateWalker(self->stateGraph, self, -1, 0);
        }
        if (self->aimStateGraph != 0) {
            self->aimStateWalker = CreateStateWalker(self->aimStateGraph, self, -1, 1);
        }
        self->spawnerCount = GatherObjectsOfClass(g_currentWorld, OBJECT_SEARCH_DESCENDANTS, SUBMARINE_SPAWNER_ID, self->spawnerScope, 3, self->spawners);
        SetSubmarineState(self, SUBMARINE_STATE_STARTING);
        SetSubmarineAimState(self, SUBMARINE_AIM_RESTING);
    } else {
        self->desc->removeFromParent(self);
    }
}

extern const PaddedRampParams g_submarineControlRamp = { { 30.0f, 0.0f, 0.2f }, 0.0f };

// Pad control of the submarine, each frame the player drives it: drops the state animation
// player once it has finished, reads both sticks, sets the move offset along the heading (the
// first stick's length times the speed scale) and turns the aimed part toward the second stick's
// heading by an angle ramp, the new yaw built in the walker's frame.
void ControlSubmarine(Submarine* self, PadRecord* src, f32 dt)
{
    HeadingFrame frame;
    if (self->stateAnimDone != 0) {
        StopAnimationPlayer(self->stateAnimPlayer);
        self->stateAnimPlayer = 0;
        self->stateAnimDone = 0;
    }
    ReadSubmarineInput(self, src);
    ComputePolarOffset((Vec3*)&self->moveOffset, self->heading, self->stickLength * self->speedScale, 0.0f);
    // The aimed part's current yaw (its x axis), ramped toward the aim heading
    frame.ramp = g_submarineControlRamp.ramp;
    f32 yaw = ArctangentOfRatio(self->aimedPart->worldRot.r[0].y, self->aimedPart->worldRot.r[0].x);
    yaw = ApproachAngleWithRamp(yaw, self->aimHeading, g_frameDt, &frame.ramp, 0);
    BuildYawPitchMatrix(yaw, 0.0f, &frame.rot);
    TransformRotationBetweenFrames(0, self, &frame.rot, &frame.rot);
    self->aimedPart->desc02()->setRotation(self->aimedPart, &frame.rot);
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

// Per-frame update of the submarine. After the switched collider's update, a walker an
// animation drives takes its position attachment's position and velocity; while exiting it does
// not jump there but closes the distance by a ramp whose speeds add the attachment's speed toward
// it. It then steps the state and sub-state until ChooseSubmarineState and
// ChooseSubmarineAimState agree, and clears the root's rest count.
void UpdateSubmarine(Submarine* self, f32 dt)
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
        if (self->state == SUBMARINE_STATE_EXITING) {
            // The direction to the attachment and the distance left (along x when already there)
            u128 offset = Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->pos));
            Vu0::Q(toTarget) = offset;
            Vu0::Q(dir) = offset;
            f32 distance;
            Vu0::Set(dir, NormalizeOrLength(offset, Vu0::Q(g_unitXVector), distance));
            // The attachment's speed toward it raises the ramp's speeds; the rest of its velocity
            // is kept as is
            f32 along = SplitVectorAlongAxis(&vel, &dir, 0, &sideVel);
            RampProfile* limits = self->positionRamp;
            ramp.maxSpeed = limits->maxSpeed + along;
            ramp.endSpeed = limits->endSpeed + along;
            ramp.rampTime = limits->rampTime;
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
    while ((nextState = ChooseSubmarineState(self)) != self->state) {
        SetSubmarineState(self, nextState);
    }
    s32 nextSubState;
    while ((nextSubState = ChooseSubmarineAimState(self)) != self->aimState) {
        SetSubmarineAimState(self, nextSubState);
    }
    ResetRootRestFrames(self);
}

// Reads the pad record's two stick magnitudes into the collider; a stick pushed past its threshold
// also gives its camera-relative heading (the first the move heading, the second the aim heading).
void ReadSubmarineInput(Submarine* walker, PadRecord* pad)
{
    if (SUBMARINE_MOVE_STICK_THRESHOLD < pad->stickMagnitude) {
        ComputeCameraRelativeStickHeading(g_camera, pad, 0, &walker->heading);
    }
    walker->stickLength = pad->stickMagnitude;
    if (SUBMARINE_AIM_STICK_THRESHOLD < pad->secondStickMagnitude) {
        ComputeCameraRelativeStickHeading(g_camera, pad, 1, &walker->aimHeading);
    }
    walker->aimLength = pad->secondStickMagnitude;
}

// The submarine's next state: idle starts moving when the first stick is pushed and stops
// when it is released; the start ends once its animation player is gone. Exiting is final.
s32 ChooseSubmarineState(Submarine* self)
{
    s32 next = self->state;
    switch (next) {
    case SUBMARINE_STATE_IDLE:
        if (0.0f < self->stickLength) {
            next = SUBMARINE_STATE_MOVING;
        }
        break;
    case SUBMARINE_STATE_MOVING:
        if (self->stickLength == 0.0f) {
            next = SUBMARINE_STATE_IDLE;
        }
        break;
    case SUBMARINE_STATE_STARTING:
        if (self->stateAnimPlayer == 0) {
            next = SUBMARINE_STATE_MOVING;
        }
        break;
    }
    return next;
}

// Switches the submarine's state (nothing if unchanged): sends its state walker to the idle
// or moving key (jumping there the first time), stops its effect spawners while idle (resuming them otherwise),
// starts the start or exit animation (exiting also begins the level exit) and keeps the moving
// loop sound playing in every state but idle.
void SetSubmarineState(Submarine* self, s32 state)
{
    s32 old = self->state;
    if (old == state) return;
    Animation* animation = 0;
    self->state = state;
    s32 walkerKey = -1;
    s32 stopSpawners = 0;
    s32 loopSound = SOUND_SUBMARINE_MOVE_LOOP;
    switch (state) {
    case SUBMARINE_STATE_IDLE:
        walkerKey = SUBMARINE_KEY_IDLE;
        stopSpawners = 1;
        loopSound = -1;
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
    for (s32 i = 0; i < self->spawnerCount; i++) {
        if (stopSpawners) StopEffectSpawner(self->spawners[i]);
        else ResumeEffectSpawner(self->spawners[i]);
    }
    if (self->stateWalker) {
        if (old == -1) TeleportStateWalker(self->stateWalker, walkerKey);
        else SetStateWalkerTarget(self->stateWalker, walkerKey);
    }
    if (animation) {
        CreateAnimationPlayerWithoutPresetTargets(animation, self, 0.0f, 1.0f, 1, (AnimationPlayer**)&self->stateAnimPlayer);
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

// The submarine's next sub-state: it aims while the second stick is pushed to the aim
// threshold or beyond.
s32 ChooseSubmarineAimState(Submarine* self)
{
    s32 next = self->aimState;
    switch (next) {
    case SUBMARINE_AIM_RESTING:
        if (SUBMARINE_AIM_STICK_THRESHOLD <= self->aimLength) {
            next = SUBMARINE_AIM_AIMING;
        }
        break;
    case SUBMARINE_AIM_AIMING:
        if (self->aimLength < SUBMARINE_AIM_STICK_THRESHOLD) {
            next = SUBMARINE_AIM_RESTING;
        }
        break;
    }
    return next;
}

// Switches the submarine's sub-state (nothing if unchanged): sends its sub-state walker to
// the resting or aiming key (jumping there the first time) and plays the aim loop sound only while
// aiming, replacing the previous sound.
void SetSubmarineAimState(Submarine* self, s32 state)
{
    s32 old = self->aimState;
    if (old == state) {
        return;
    }
    self->aimState = state;
    s32 stateKey;
    s32 sound;
    switch (state) {
    case SUBMARINE_AIM_RESTING:
        stateKey = SUBMARINE_AIM_KEY_RESTING;
        sound = -1;
        break;
    case SUBMARINE_AIM_AIMING:
        stateKey = SUBMARINE_AIM_KEY_AIMING;
        sound = SOUND_SUBMARINE_AIM_LOOP;
        break;
    }
    if (self->aimStateWalker != 0) {
        if (old == -1) {
            TeleportStateWalker(self->aimStateWalker, stateKey);
        } else {
            SetStateWalkerTarget(self->aimStateWalker, stateKey);
        }
    }
    if (self->aimStateSound != 0) {
        if (sound == *self->aimStateSound) {
            return;
        }
        StopSoundRecord((PlayingSound*)self->aimStateSound, 0);
        self->aimStateSound = 0;
    }
    if (sound == -1) {
        return;
    }
    StartSoundEffect(sound, (PlayingSound**)&self->aimStateSound, self, 0, 10000.0f, 6000.0f, 1.0f, 0.0f, 0.0f, 0, 0);
}

// Plays the spawner sound at the walker and lets that effect spawner spawn again.
static inline void StartSubmarineSpawner(Submarine* self, EffectSpawner** spawner)
{
    StartSoundEffect(SOUND_SUBMARINE_SPAWNER_START, 0, 0, &self->worldPos, 12000.0f, 8000.0f, 0.5f, 0.0f, 0.0f, 0, 0);
    ResumeEffectSpawner(*spawner);
}

// Handles notifications after the switched collider's handler: the state animation player's end
// marks it as done (ControlSubmarine drops it), and each of the two spawner messages resumes one of
// its effect spawners with a sound.
void HandleSubmarineNotification(Submarine* self, s32 code, MessageBody* rec)
{
    HandleSwitchedColliderNotification(self, code, rec);
    if (code != OBJECT_NOTIFY_ANIMATION_ENDED) {
        if (code == OBJECT_NOTIFY_ANIMATION_MARKER) {
            switch (rec->code) {
            case SUBMARINE_MESSAGE_START_SPAWNER_A:
                StartSubmarineSpawner(self, &self->stopSpawnerA);
                break;
            case SUBMARINE_MESSAGE_START_SPAWNER_B:
                StartSubmarineSpawner(self, &self->stopSpawnerB);
                break;
            }
        }
        return;
    }
    if ((AnimationPlayer*)rec == self->stateAnimPlayer) {
        self->stateAnimDone = 1;
    }
}

// Slot 0x80 of the submarine: steps the collider and turns it toward its heading with the
// walker's turn ramp.
void StepSubmarine(Submarine* self, f32 dt)
{
    Mat3 headingRot;
    StepCollider(self, dt);
    BuildYawPitchMatrix(self->heading, 0.0f, &headingRot);
    TurnColliderTowardRotation(self, g_frameDt, &headingRot, g_submarineTurnRamp);
}

// Slot 0x104 of the submarine: unless an animation drives it, moves the contact's point
// back by its drive (the move offset) without the part along the contact normal:
// point -= moveOffset - (moveOffset . normal) normal.
void ResolveSubmarineContact(Submarine* self, ContactPoints* contact, s32 index)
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

// Slot 0x100 of the submarine: unless an animation drives it, a contact whose normal points
// up (z above 0.7, floor-like) gets friction 20.
void ComputeSubmarineContactValue(Submarine* self, BodyContact* contact)
{
    if (HasAnimationDrivenAttachment(self) != 0) {
        return;
    }
    if (0.7f < contact->normal.z) {
        contact->friction = 20.0f;
    }
}

// Computes the collision response as the collider's does, except against a treasure chest or a paired
// object: for that call its linear anchor is the z axis (mode 1), so the walker pushes them only
// sideways [inference]; both are restored after.
void ComputeSubmarineImpulseResponse(Submarine* self, s32 mode, BodyContact* contact, s32 side, ActiveSetItem* item, ImpulseRow* row)
{
    Vec4 savedAnchor;
    Vec4 savedAnchorMode;
    Collider* other = contact->end[1 - side].body;
    savedAnchor = self->linearAnchor;
    savedAnchorMode = self->linearAnchorModeQuad;
    if (other != 0) {
        if (IsObjectOfKind((BaseObject*)other, CLASS_TREASURE_CHEST) || IsObjectOfKind((BaseObject*)other, CLASS_CRAB)) {
            self->linearAnchorMode = 1;
            self->linearAnchor = g_unitZVector;
        }
    }
    ComputeColliderImpulseResponse(self, mode, contact, side, item, row);
    self->linearAnchor = savedAnchor;
    self->linearAnchorModeQuad = savedAnchorMode;
}

// Slot 0x138 of the submarine: its camera is never free.
s32 IsSubmarineCameraFree(void)
{
    return 0;
}

extern const ChestHuntPose g_chestHuntPoseTable = { {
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

// Slot 0 of the chest hunt manager: sets up its seven lists with the link offset of the objects each
// holds, leaves its ids, entry variant and state unset (-1), allows 40 spawns, copies the default
// pose table into both poses and sets the spawn area (radii, y stretch, height).
void InitChestHuntManager(ChestHuntManager* self)
{
    ChestHuntPose poseTable;

    InitPlacedObject(self);
    SetListLinkOffset((ObjectList*)self->claimedChests, offsetof(Crab, nextFree));
    SetListLinkOffset((ObjectList*)self->waitingChests, offsetof(Crab, nextFree));
    SetListLinkOffset((ObjectList*)self->spareChests, offsetof(Crab, nextFree));
    SetListLinkOffset((ObjectList*)self->activeCrabs, offsetof(Crab, nextActive));
    SetListLinkOffset((ObjectList*)self->spareCrabs, offsetof(Crab, nextActive));
    SetListLinkOffset((ObjectList*)self->freeTubes, offsetof(SoundStateObject, listNext));
    SetListLinkOffset((ObjectList*)self->usedTubes, offsetof(SoundStateObject, listNext));
    self->chestTemplateId = -1;
    self->crabTemplateId = -1;
    self->submarineId = -1;
    self->targetId = -1;
    self->entryVariant = -1;
    self->state = -1;
    self->chestTotal = 40;
    poseTable = g_chestHuntPoseTable;
    CopyMemory(self->poseA, &poseTable, sizeof(ChestHuntPose));
    CopyMemory(self->poseB, &poseTable, sizeof(ChestHuntPose));
    self->assistCurveQuad = g_unitXQuad;
    self->innerRadius = 0.0f;
    self->offsetRadius = 2300.0f;
    self->spawnRadius = 1500.0f;
    self->yScale = 1.46f;
    self->spawnHeight = 3000.0f;
}

// Sets the id of the treasure chest's template.
void SetChestHuntChestTemplateId(ChestHuntManager* self, s32 id)
{
    self->chestTemplateId = id;
}

// Sets the id of the crab's template.
void SetChestHuntCrabTemplateId(ChestHuntManager* self, s32 id)
{
    self->crabTemplateId = id;
}

// Sets the id of the watched object (the submarine).
void SetChestHuntSubmarineId(ChestHuntManager* self, s32 id)
{
    self->submarineId = id;
}

// Sets the id of the optional target (the object creator of the treasure key).
void SetChestHuntTargetId(ChestHuntManager* self, s32 id)
{
    self->targetId = id;
}

// Appends an id to the controller's list of tube ids.
void AppendChestHuntTubeId(ChestHuntManager* self, s32 id)
{
    s32 count = self->idCount;
    self->ids[count] = id;
    self->idCount = count + 1;
}

// The variant of the current entry from its flags: 2 when bit 2 is set, else 1 when bit 1 is set,
// else 0; the chest hunt manager acts only when it equals its own.
s32 GetCurrentEntryVariant(void)
{
    s32 flags = g_currentLevel->flags;
    if ((flags & 4) == 0) {
        s32 bit1 = flags & 2;
        return bit1 != 0;
    }
    return 2;
}

// The larger of two floats.
static inline f32 MaxF(f32 a, f32 b) { return b >? a; }

// After loading, only for the entry variant it belongs to: finds the objects it controls by id (a
// watched submarine, the chest and crab templates, an optional target) and tells each its
// controller; makes copies of the two templates (enough for the larger pose count) onto spareChests and
// spareCrabs, and finds for each of its ids a sound state object for freeTubes.
void ResolveChestHuntManagerLinks(ChestHuntManager* self)
{
    PostLoadPlacedObject(self);
    if (self->entryVariant == GetCurrentEntryVariant()) {
        // The watched submarine, the chest and crab templates and the optional
        // target, each told its controller
        void* watched = FindNearestObjectById(g_currentWorld, self->submarineId, self);
        self->submarine = (Submarine*)watched;
        ((Submarine*)watched)->controller = self;
        Crab* firstTemplate = (Crab*)FindNearestObjectById(g_currentWorld, self->chestTemplateId, self);
        firstTemplate->controller = self;
        Crab* secondTemplate = (Crab*)FindNearestObjectById(g_currentWorld, self->crabTemplateId, self);
        secondTemplate->controller = self;
        if (self->targetId != -1) {
            self->target = (ObjectCreator*)FindNearestObjectById(g_currentWorld, self->targetId, self);
            self->target->controller = self;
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
            AppendToList((ObjectList*)self->spareChests, copy);
        }
        for (i = 0; (f32)i < MaxF(self->poseA[9], self->poseB[9]); i++) {
            void* copy;
            if (i == 0) {
                copy = secondTemplate;
            } else {
                copy = CreateObjectCopy(secondTemplate, g_currentWorld, secondTemplate->parent);
            }
            AppendToList((ObjectList*)self->spareCrabs, copy);
        }
        // For each id, its sound state object, a free tube
        for (i = 0; i < self->idCount; i++) {
            void* found[4];
            s32 foundCount = GatherObjectsWithId(g_currentWorld, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, self->ids[i], self, 2, found);
            void* tube = 0;
            for (s32 j = 0; j < foundCount; j++) {
                if (IsObjectOfKind((BaseObject*)found[j], CLASS_SOUND_STATE_OBJECT) != 0) {
                    tube = found[j];
                    break;
                }
            }
            ((SoundStateObject*)tube)->controller = self;
            AppendToList((ObjectList*)self->freeTubes, tube);
        }
    }
}

// Starts the controller. For another entry variant it is taken out of the world; otherwise its
// pose is blended between poseA and poseB by a clamped quadratic of the level's assist level
// (poseOut = (1 - t) poseA + t poseB, 48 values), its tuning values start at the blends' starts and
// it waits for the submarine.
void BlendChestHuntManagerPose(ChestHuntManager* self)
{
    StartPlacedObject(self);
    if (self->entryVariant != GetCurrentEntryVariant()) {
        self->desc->removeFromParent(self);
    } else {
        // t = clamp(a + b x + c x^2) of the assist level x
        ChestHuntAssistCurve* curve = &self->assistCurve;
        f32 assist = g_currentLevel->assistLevel;
        f32 value = curve->a + assist * (curve->b + assist * curve->c);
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
        UpdateChestHuntTuning(self, 0.0f);
        SetChestHuntState(self, CHEST_HUNT_STATE_WAIT_SUBMARINE);
    }
}

// Per-frame update of the controller: after the placed object update it steps its state until
// ChooseChestHuntState agrees. While playing it drops a chest in (below the chest limit,
// once its time has come) and sends a crab out of a tube when the crab's time has come; after a success it opens the target creator once no sequence plays.
void UpdateChestHuntManager(ChestHuntManager* self, f32 dt)
{
    ObjectCreator* creator;
    s32 state;
    UpdatePlacedObject(self, dt);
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
        if (self->chestsSpawned < self->chestTotal) {
            if (self->nextChestTime < g_gameClock.time) {
                SpawnTreasureChest(self);
            }
        }
        if (self->nextCrabTime < g_gameClock.time) {
            ReleaseCrabFromTube(self);
        }
        break;
    case CHEST_HUNT_STATE_SUCCEEDED: {
        creator = self->target;
        if (creator) {
            if (creator->state == CREATOR_WAITING) {
                StepSequence* sequence = self->link;
                if (sequence == 0 || sequence->state != SEQUENCE_STATE_RUNNING) {
                    SetObjectCreatorState(creator, CREATOR_OPENING);
                }
            }
        }
        break;
    }
    }
}

// Slot 0xC8 of the chest hunt manager: shows the count caption while playing and the menus and fade
// are clear, and hides it otherwise.
void ShowChestHuntCount(ChestHuntManager* self)
{
    s32 visible = 0;
    if (self->state == CHEST_HUNT_STATE_PLAYING) {
        visible = AreMenusAndFadeClear();
    }
    if (visible != 0) {
        g_chestCountCaption.vt->show(&g_chestCountCaption);
    } else {
        g_chestCountCaption.vt->hide(&g_chestCountCaption);
    }
}

// Chooses the controller's next state: play begins once the submarine has finished starting
// and the intro sequence is over; a counted transition fails it, every spawn finished succeeds it.
// A failure ends on the try-again page when its sequence is over; a success ends three seconds
// after the target creator is done (with no target, five seconds in, once no sequence plays).
s32 ChooseChestHuntState(ChestHuntManager* self)
{
    u32 next = self->state;
    switch (next) {
    case CHEST_HUNT_STATE_WAIT_SUBMARINE:
        if ((u32)(self->submarine)->state <= SUBMARINE_STATE_MOVING) next = CHEST_HUNT_STATE_INTRO;
        break;
    case CHEST_HUNT_STATE_INTRO:
        if (!self->link || self->link->state != SEQUENCE_STATE_RUNNING) next = CHEST_HUNT_STATE_PLAYING;
        break;
    case CHEST_HUNT_STATE_PLAYING:
        if (self->deliveredCount) { next = CHEST_HUNT_STATE_FAILED; break; }
        if (self->openedCount == self->chestTotal) next = CHEST_HUNT_STATE_SUCCEEDED;
        break;
    case CHEST_HUNT_STATE_FAILED:
        if (self->link->state != SEQUENCE_STATE_RUNNING) next = CHEST_HUNT_STATE_TRY_AGAIN;
        break;
    case CHEST_HUNT_STATE_SUCCEEDED:
        if (self->target) {
            if (self->target->state == CREATOR_DONE && self->target->stateTime + 3.0f < g_gameClock.time) next = CHEST_HUNT_STATE_DONE;
        } else if (self->stateStartTime + 5.0f < g_gameClock.time) {
            if (!self->link || self->link->state != SEQUENCE_STATE_RUNNING) next = CHEST_HUNT_STATE_DONE;
        }
        break;
    case CHEST_HUNT_STATE_TRY_AGAIN:
    case CHEST_HUNT_STATE_DONE:
        break;
    }
    return next;
}

// Shows a step sequence (found by object id) in the Binocucom screen, if there is one, and keeps it
// as the controller's link.
static inline void ShowChestHuntSequence(ChestHuntManager* self, s32 sequenceId)
{
    void* sequence = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD, sequenceId, 0);
    self->link = (StepSequence*)sequence;
    if (sequence) {
        g_binocucomScreen.sequence = (StepSequence*)sequence;
        PushStackElement(&g_elementStack, &g_binocucomScreen);
    }
}

// Switches the controller's state (nothing if unchanged), noting when and dropping its link. The
// intro shows its sequence (entry variants 0 to 2, unless the level's f14 is set); play points the
// count caption at the finished count and the spawn limit and makes the controller the world's
// active follower; a success shows its sequence, sends every active crab to its success
// graph and resets the assist level; a failure shows its sequence, sends the crabs not
// holding their partner to their failure graph and raises the assist level; the try-again state
// opens the pause menu's try-again page; done makes the submarine exit the level and hides
// the button hint.
void SetChestHuntState(ChestHuntManager* self, s32 state)
{
    Crab* crab;
    ListFrame frame;
    if (self->state == state) return;
    self->state = state;
    self->stateStartTime = g_gameClock.time;
    self->link = 0;
    switch (state) {
    case CHEST_HUNT_STATE_WAIT_SUBMARINE:
        break;
    case CHEST_HUNT_STATE_INTRO: {
        if (self->entryVariant < 3) {
            if (self->entryVariant >= 0) {
                if (g_currentLevel->chestHuntIntroPlayed) {
                    self->link = 0;
                } else {
                    self->link = (StepSequence*)FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD, CHEST_HUNT_SEQUENCE_INTRO, 0);
                }
            }
        }
        // The screen's sequence field is written as an unaligned pointer (PtrP)
        void* sequence = self->link;
        if (sequence) {
            BinocucomScreen* screen = &g_binocucomScreen;
            ((PtrP*)&screen->sequence)->v = sequence;
            PushStackElement(&g_elementStack, screen);
        }
        break;
    }
    case CHEST_HUNT_STATE_PLAYING: {
        g_chestCountCaption.target = &self->openedCount;
        g_chestCountCaption.limit = &self->chestTotal;
        SetWorldActiveFollower(self->world, self);
        break;
    }
    case CHEST_HUNT_STATE_SUCCEEDED:
        ShowChestHuntSequence(self, CHEST_HUNT_SEQUENCE_SUCCESS);
        for (crab = self->activeCrabsHead; crab; crab = crab->nextActive) SetCrabState(crab, CRAB_GRAPH_ALL);
        ResetAssist(&g_assistController);
        break;
    case CHEST_HUNT_STATE_FAILED:
        ShowChestHuntSequence(self, CHEST_HUNT_SEQUENCE_FAILURE);
        for (crab = self->activeCrabsHead; crab; crab = crab->nextActive) {
            BaseObject* partner = (BaseObject*)crab->partner;
            if (partner == 0 || partner->parent != crab) SetCrabState(crab, CRAB_GRAPH_UNPAIRED);
        }
        RaiseAssistForFailure(&g_assistController, 1.0f);
        break;
    case CHEST_HUNT_STATE_TRY_AGAIN:
        SetPauseMenuLayerPage(&g_pauseMenuElement, 0, PAUSE_MENU_PAGE_MINIGAME_TRY_AGAIN);
        break;
    case CHEST_HUNT_STATE_DONE:
        SetSubmarineState(self->submarine, SUBMARINE_STATE_EXITING);
        g_buttonHintElement.vt->hide(&g_buttonHintElement);
        break;
    }
}

// Whether a spot is too close to object near for object spawning to start there: their xy distance
// is less than the sum of their radii.
static inline s32 IsNearSpot(const Vec4& spot, Crab* near, Crab* spawning)
{
    u128 offset = Vu0::Sub(Vu0::Q(spot), Vu0::Q(near->worldPos));
    return Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(offset, offset))) < spawning->outerRadius + near->outerRadius;
}

// The same test with the radii added in the other order (the active list's walk).
static inline s32 IsNearSpotOf(const Vec4& spot, Crab* near, Crab* spawning)
{
    u128 offset = Vu0::Sub(Vu0::Q(spot), Vu0::Q(near->worldPos));
    return Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(offset, offset))) < near->outerRadius + spawning->outerRadius;
}

// Drops the first spare treasure chest (spareChests) in, unless as many are out as the
// limit allows (then no start is scheduled). It tries up to eight random spots in the ring around
// the spawn center (its y stretched) and takes the first clear of the active collider and of every
// object in play; the object starts there at the spawn height, at rest with a random heading, joins
// the waiting list, pairs with the nearest waiting object, and the next start is scheduled.
void SpawnTreasureChest(ChestHuntManager* self)
{
    Vec4 spot;
    Vec4 spare;
    Mat3 turn;
    Crab* spawning;
    Crab* active;
    Crab* first;
    Crab* collider;
    s32 i;

    if (self->chestsOut >= self->chestLimit) {
        self->nextChestTime = TIME_NEVER;
        return;
    }
    spawning = self->spareChestsHead;
    for (i = 0; i < 8; i++) {
        f32 angle = RandomFloatInRange(0.0f, TWO_PI);
        f32 radius = RandomFloatInRange(self->innerRadius + spawning->outerRadius, self->spawnRadius);
        collider = (Crab*)GetActiveSwitchedCollider();
        ComputePolarOffset((Vec3*)&spot, angle, radius, 0.0f);
        spot.y = spot.y * self->yScale;
        Vu0::Q(spot) = Vu0::Add(Vu0::Q(self->spawnCenter), Vu0::Q(spot));
        if (collider != 0 && IsNearSpot(spot, collider, spawning)) {
            continue;
        }
        for (active = self->activeCrabsHead; active != 0; active = active->nextActive) {
            if (IsNearSpotOf(spot, active, spawning)) {
                break;
            }
        }
        if (active != 0) {
            continue;
        }
        // Claimed chests not carried away (no parent), then the other waiting ones
        for (first = self->claimedChestsHead; first != 0; first = first->nextFree) {
            if (first->parent == 0 && IsNearSpot(spot, first, spawning)) {
                break;
            }
        }
        if (first != 0) {
            continue;
        }
        for (first = self->waitingChestsHead; first != 0; first = first->nextFree) {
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
        self->chestsSpawned++;
        self->chestsOut++;
        spawning->desc->addToParent(spawning);
        spot.z = self->spawnHeight;
        spawning->desc02()->setPosition(spawning, &spot);
        f32 heading = RandomFloatInRange(0.0f, TWO_PI);
        BuildAxisAngleMatrix(&g_unitZVector, heading, &turn);
        spawning->desc02()->setRotation(spawning, &turn);
        spawning->desc02()->setVelocity(spawning, &g_zeroVector);
        spawning->desc02()->setSpin(spawning, &g_zeroVector);
        SetColliderAnchors(spawning, 2, (Vec4*)&g_unitZVector, 3, 0);
        SetTreasureChestState((TreasureChest*)spawning, TREASURE_CHEST_UNTOUCHED);
        RemoveFromList((ObjectList*)self->spareChests, spawning);
        AppendToList((ObjectList*)self->waitingChests, spawning);
        PairChestWithNearestCrab(self, spawning);
        self->nextChestTime = g_gameTime + RandomFloatInRange(self->chestDelayMin, self->chestDelayMax);
    }
}

// Starts the first spare crab (spareCrabs) from a random free tube (both move to
// their used lists), unless as many tubes are out as the limit allows (then no attach is
// scheduled). The object appears at the tube's position and orientation and leaves it with
// the controller's blended speed and turn; the tube becomes active, sounds play and the next
// attach is scheduled.
void ReleaseCrabFromTube(ChestHuntManager* self)
{
    if (self->crabsOut >= self->crabLimit) {
        self->nextCrabTime = TIME_NEVER;
    } else {
        Crab* crab = self->spareCrabsHead;
        s32 count = CountListItems((ObjectList*)self->freeTubes);
        if (count != 0) {
            // The pick-th free tube, at random
            ListWalk walk((ObjectList*)self->freeTubes);
            SoundStateObject* tube;
            s32 pick = RandomIntInRange(0, count - 1);
            while (pick-- >= 0) {
                tube = (SoundStateObject*)walk.Next();
            }
            RemoveFromList((ObjectList*)self->freeTubes, tube);
            AppendToList((ObjectList*)self->usedTubes, tube);
            RemoveFromList((ObjectList*)self->spareCrabs, crab);
            AppendToList((ObjectList*)self->activeCrabs, crab);
            crab->tube = tube;
            self->crabsOut++;
            crab->desc->addToParent(crab);
            crab->desc02()->setPosition(crab, &tube->worldPos);
            crab->desc02()->setRotation(crab, &tube->worldRot);
            SetCrabState(crab, CRAB_LEAVING);
            SetSoundStateObjectState(crab->tube, TUBE_ACTIVE);
            crab->maxSpeed = self->crabSpeed;
            crab->maxTurn = self->crabTurn;
            // The attach delay range, as a pair of floats
            f32* attachDelay = &self->crabDelayMin;
            self->nextCrabTime = g_gameClock.time + RandomFloatInRange(self->crabDelayMin, attachDelay[1]);
            StartSoundEffect(-1, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            StartSoundEffect(SOUND_CRAB_LEAVES_TUBE, 0, (BaseObject*)tube, 0, 12000.0f, 5000.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        }
    }
}

// (1 - t) from + t to: the value a tuning blend gives at factor t.
static inline f32 LerpTuning(f32 from, f32 to, f32 t)
{
    return (1.0f - t) * from + t * to;
}

// Recomputes the controller's tuning values at progress dt (the finished fraction), each blended
// from its start to its end value by a clamped quadratic: the chest and crab delay ranges, the
// crabs' speed and turn, and the limits of chests and crabs out. When a limit rises
// while it was reached, the next start (or attach) is scheduled at once.
void UpdateChestHuntTuning(ChestHuntManager* self, f32 dt)
{
    f32 chestDelayMix;
    ClampedQuadratic::Get(chestDelayMix, &self->blend.chestDelay.q, dt);
    self->chestDelayMin = LerpTuning(self->blend.chestDelay.value[0], self->blend.chestDelay.value[2], chestDelayMix);
    self->chestDelayMax = LerpTuning(self->blend.chestDelay.value[1], self->blend.chestDelay.value[3], chestDelayMix);

    f32 crabDelayMix;
    ClampedQuadratic::Get(crabDelayMix, &self->blend.crabDelay.q, dt);
    self->crabDelayMin = LerpTuning(self->blend.crabDelay.value[0], self->blend.crabDelay.value[2], crabDelayMix);
    self->crabDelayMax = LerpTuning(self->blend.crabDelay.value[1], self->blend.crabDelay.value[3], crabDelayMix);

    f32 crabSpeedMix;
    ClampedQuadratic::Get(crabSpeedMix, &self->blend.crabSpeed.q, dt);
    self->crabSpeed = LerpTuning(self->blend.crabSpeed.value[0], self->blend.crabSpeed.value[1], crabSpeedMix);

    f32 crabTurnMix;
    ClampedQuadratic::Get(crabTurnMix, &self->blend.crabTurn.q, dt);
    self->crabTurn = LerpTuning(self->blend.crabTurn.value[0], self->blend.crabTurn.value[1], crabTurnMix);

    // A higher limit while the old one was reached schedules the next start now
    f32 chestLimitMix;
    ClampedQuadratic::Get(chestLimitMix, &self->blend.chestLimit.q, dt);
    s32 limit = (s32)LerpTuning(self->blend.chestLimit.value[0], self->blend.chestLimit.value[1], chestLimitMix);
    if (self->chestLimit < limit && self->chestsOut == self->chestLimit) {
        self->nextChestTime = g_gameClock.time + RandomFloatInRange(self->chestDelayMin, self->chestDelayMax);
    }
    self->chestLimit = limit;

    f32 crabLimitMix;
    ClampedQuadratic::Get(crabLimitMix, &self->blend.crabLimit.q, dt);
    limit = (s32)LerpTuning(self->blend.crabLimit.value[0], self->blend.crabLimit.value[1], crabLimitMix);
    if (self->crabLimit < limit && self->crabsOut == self->crabLimit) {
        self->nextCrabTime = g_gameClock.time + RandomFloatInRange(self->crabDelayMin, self->crabDelayMax);
    }
    self->crabLimit = limit;
}

// Takes an opened treasure chest out of play: counts it as opened (and moves the controller's
// tuning to the finished fraction), returns it to the spare list, sends its crab after
// the nearest free treasure chest or, with none, leaves it wandering unpaired, takes the target out of
// the world and, if the out limit had been reached, schedules the next start.
void RemoveOpenedTreasureChest(ChestHuntManager* self, TreasureChest* target)
{
    self->openedCount++;
    UpdateChestHuntTuning(self, (f32)self->openedCount / (f32)self->chestTotal);
    if (target->partner != 0) {
        RemoveFromList((ObjectList*)self->claimedChests, target);
    } else {
        RemoveFromList((ObjectList*)self->waitingChests, target);
    }
    AppendToList((ObjectList*)self->spareChests, target);
    if (target->partner != 0) {
        if (PairCrabWithNearestChest(self, target->partner) != 0) {
            SetCrabState((Crab*)target->partner, CRAB_CHASING);
        } else {
            ((TreasureChest*)target->partner)->partner = 0;
            SetCrabState((Crab*)target->partner, CRAB_WANDERING);
        }
    }
    target->partner = 0;
    target->desc->removeFromParent(target);
    if (self->chestsOut == self->chestLimit) {
        self->nextChestTime = g_gameClock.time + RandomFloatInRange(self->chestDelayMin, self->chestDelayMax);
    }
    self->chestsOut--;
}

// Returns the crab's tube from the used list to the free list, idle, and forgets it.
void ReleaseCrabTube(ChestHuntManager* self, Crab* crab)
{
    RemoveFromList((ObjectList*)self->usedTubes, crab->tube);
    AppendToList((ObjectList*)self->freeTubes, crab->tube);
    SetSoundStateObjectState(crab->tube, TUBE_IDLE);
    crab->tube = 0;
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

// The binding key that hands the partner to the grab and carry animations.
#define BINDING_KEY_PARTNER 0x2A0

// The kind of message sent to a notify record: an object's position (4), or a hit's velocity
// and position (6).
#define MESSAGE_KIND_POSITION 4
#define MESSAGE_KIND_HIT 6

// Sound effects [inference: by when they play].
#define SOUND_CRAB_GRABBED 0x151
#define SOUND_CRAB_DELIVERED 0x51
#define SOUND_CRAB_HIT 0x37
#define SOUND_TREASURE_CHEST_BROKEN 0x23
#define SOUND_TREASURE_CHEST_HIT 0x14F

// Plays a sound effect with no handle, with the given ranges.
static inline void PlayChestHuntSound(s32 sound, Vec4* position, f32 farRange, f32 nearRange)
{
    StartSoundEffect(sound, 0, 0, position, farRange, nearRange, 1.0f, 0.0f, 0.0f, 0, 0);
}

// The crab's partner, as a collider.
static inline Collider* PartnerOf(Crab* self)
{
    return (Collider*)self->partner;
}

// State 4 entry: the crab grabs its partner: the partner becomes its child, stops
// moving and spinning and is pinned in place; plays the grab sound.
void GrabCrabChest(void* controller, void* crab)
{
    // The calls may change the link, so each step reads the partner afresh
    Crab* grabber = (Crab*)crab;
    PartnerOf(grabber)->desc->reparent(PartnerOf(grabber), grabber);
    PartnerOf(grabber)->desc02()->setVelocity(PartnerOf(grabber), &g_zeroVector);
    PartnerOf(grabber)->desc02()->setSpin(PartnerOf(grabber), &g_zeroVector);
    SetColliderAnchors(PartnerOf(grabber), 3, 0, 3, 0);
    PlayChestHuntSound(SOUND_CRAB_GRABBED, 0, 3000.0f, 300.0f);
}

// Drops the grabbed partner (a crab removed while holding it): the partner is unparented,
// stops moving and spinning and may again move along z only.
void DropCrabChest(ChestHuntManager* controller, Crab* crab)
{
    Collider* partner = (Collider*)crab->partner;
    partner->desc->reparent(partner, 0);
    partner->desc02()->setVelocity(partner, &g_zeroVector);
    partner->desc02()->setSpin(partner, &g_zeroVector);
    SetColliderAnchors(partner, 2, (Vec4*)&g_unitZVector, 3, 0);
}

// Turns the tube active as the crab starts docking onto it (SetCrabState, on the
// change from CRAB_RETURNING to CRAB_DOCKING).
void ActivateCrabTube(void* controller, Crab* crab)
{
    SetSoundStateObjectState(crab->tube, TUBE_ACTIVE);
}

// The crab has docked with its partner (CRAB_DOCKING to CRAB_IN_TUBE): counts the
// delivery, returns the partner to spareChests, the object to spareCrabs and the tube to
// freeTubes (idle again), takes both objects out of the world, clears the links and, where
// the out or attach limit had been reached, schedules the next start or attach time. Plays the
// delivery sound.
void DeliverCrabChest(ChestHuntManager* self, Crab* obj)
{
    self->deliveredCount++;
    RemoveFromList((ObjectList*)self->claimedChests, obj->partner);
    AppendToList((ObjectList*)self->spareChests, obj->partner);
    RemoveFromList((ObjectList*)self->activeCrabs, obj);
    AppendToList((ObjectList*)self->spareCrabs, obj);
    RemoveFromList((ObjectList*)self->usedTubes, obj->tube);
    AppendToList((ObjectList*)self->freeTubes, obj->tube);
    PartnerOf(obj)->desc->reparent(PartnerOf(obj), 0);
    PartnerOf(obj)->desc->removeFromParent(PartnerOf(obj));
    obj->desc->removeFromParent(obj);
    SetSoundStateObjectState(obj->tube, TUBE_IDLE);
    obj->tube = 0;
    ((Crab*)obj->partner)->partner = 0;
    obj->partner = 0;
    if (self->chestsOut == self->chestLimit) {
        self->nextChestTime = g_gameClock.time + RandomFloatInRange(self->chestDelayMin, self->chestDelayMax);
    }
    self->chestsOut--;
    if (self->crabsOut == self->crabLimit) {
        self->nextCrabTime = g_gameClock.time + RandomFloatInRange(self->crabDelayMin, self->crabDelayMax);
    }
    self->crabsOut--;
    PlayChestHuntSound(SOUND_CRAB_DELIVERED, 0, 3000.0f, 300.0f);
}

// The crab's remove animation ended (it leaves CRAB_HIT): it goes back to spareCrabs
// (its tube to freeTubes, idle), drops its partner if it held it and returns it to the
// waiting list (paired again with the nearest wandering object if there is one), clears its links,
// leaves the world, and, where the attach limit had been reached, schedules the next attach time.
void RemoveHitCrab(ChestHuntManager* self, Crab* obj)
{
    RemoveFromList((ObjectList*)self->activeCrabs, obj);
    AppendToList((ObjectList*)self->spareCrabs, obj);
    if (obj->tube != 0) {
        RemoveFromList((ObjectList*)self->usedTubes, obj->tube);
        AppendToList((ObjectList*)self->freeTubes, obj->tube);
        SetSoundStateObjectState(obj->tube, TUBE_IDLE);
    }
    Crab* partner = (Crab*)obj->partner;
    if (partner != 0) {
        if (partner->parent == obj) {
            DropCrabChest(self, obj);
        }
        RemoveFromList((ObjectList*)self->claimedChests, partner);
        AppendToList((ObjectList*)self->waitingChests, partner);
        if (PairChestWithNearestCrab(self, partner) == 0) {
            partner->partner = 0;
        }
    }
    obj->tube = 0;
    obj->partner = 0;
    obj->desc->removeFromParent(obj);
    if (self->crabsOut == self->crabLimit) {
        self->nextCrabTime = g_gameClock.time + RandomFloatInRange(self->crabDelayMin, self->crabDelayMax);
    }
    self->crabsOut--;
}

// The distance from b to a on the ground (their x and y).
static inline f32 GroundDistance(u128 a, u128 b)
{
    u128 d = Vu0::Sub(a, b);
    return Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(d, d)));
}

// A crab without a partner looks for one: the waiting treasure chest nearest it on the
// ground becomes its partner (and it the target's) and moves to claimedChests. Gives 1, or 0 when
// no target waits.
s32 PairCrabWithNearestChest(void* self, void* child)
{
    ListFrame frame;
    ChestHuntManager* controller = (ChestHuntManager*)self;
    Crab* seeker = (Crab*)child;
    if (IsListEmpty((ObjectList*)controller->waitingChests) != 0) {
        return 0;
    }
    f32 best = F32_MAX;
    Crab* found;
    for (Crab* target = controller->waitingChestsHead; target != 0; target = target->nextFree) {
        f32 dist = GroundDistance(Vu0::Q(target->worldPos), Vu0::Q(seeker->worldPos));
        if (dist < best) {
            best = dist;
            found = target;
        }
    }
    seeker->partner = found;
    found->partner = seeker;
    RemoveFromList((ObjectList*)controller->waitingChests, found);
    AppendToList((ObjectList*)controller->claimedChests, found);
    return 1;
}

// The crab touched the treasure chest "target" (ChooseCrabState): they become each
// other's partners, the target moving from the waiting to the paired list if it had no partner.
// The object's former target goes back to waiting and looks for another seeker; the target's
// former seeker wanders off and looks for another target.
void LinkCrabAndChest(ChestHuntManager* self, Crab* obj, Crab* target)
{
    Crab* oldTarget = (Crab*)obj->partner;
    if (oldTarget != 0 && oldTarget == target) {
        return;
    }
    Crab* oldSeeker = (Crab*)target->partner;
    obj->partner = target;
    target->partner = obj;
    if (oldSeeker == 0) {
        RemoveFromList((ObjectList*)self->waitingChests, target);
        AppendToList((ObjectList*)self->claimedChests, target);
    }
    if (oldTarget != 0) {
        RemoveFromList((ObjectList*)self->claimedChests, oldTarget);
        AppendToList((ObjectList*)self->waitingChests, oldTarget);
        oldTarget->partner = 0;
        PairChestWithNearestCrab(self, oldTarget);
    }
    if (oldSeeker != 0) {
        oldSeeker->partner = 0;
        SetCrabState(oldSeeker, CRAB_WANDERING);
        if (PairCrabWithNearestChest(self, oldSeeker) != 0) {
            SetCrabState(oldSeeker, CRAB_CHASING);
        }
    }
}

// A waiting treasure chest looks for a seeker: the wandering crab without a partner nearest
// it on the ground becomes its partner and starts chasing it; the target moves to claimedChests.
// Gives 1, or 0 when no crab wanders free.
s32 PairChestWithNearestCrab(void* self, void* child)
{
    ListFrame frame;
    ChestHuntManager* controller = (ChestHuntManager*)self;
    Crab* target = (Crab*)child;
    f32 best = F32_MAX;
    Crab* found = 0;
    for (Crab* seeker = controller->activeCrabsHead; seeker != 0; seeker = seeker->nextActive) {
        if (seeker->partner == 0 && seeker->state == CRAB_WANDERING) {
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
    RemoveFromList((ObjectList*)controller->waitingChests, target);
    AppendToList((ObjectList*)controller->claimedChests, target);
    SetCrabState(found, CRAB_CHASING);
    return 1;
}

// After the grab, the crab picks where to carry its partner: the free tube nearest
// it on the ground moves to the used list and becomes its tube. Gives 0 when none is free.
s32 AssignNearestTubeToCrab(ChestHuntManager* self, Crab* obj)
{
    ListFrame frame;
    if (IsListEmpty((ObjectList*)self->freeTubes) != 0) {
        return 0;
    }
    f32 best = F32_MAX;
    SoundStateObject* found = 0;
    for (SoundStateObject* tube = self->freeTubesHead; tube != 0; tube = tube->listNext) {
        f32 dist = GroundDistance(Vu0::Q(tube->worldPos), Vu0::Q(obj->worldPos));
        if (dist < best) {
            best = dist;
            found = tube;
        }
    }
    RemoveFromList((ObjectList*)self->freeTubes, found);
    AppendToList((ObjectList*)self->usedTubes, found);
    obj->tube = found;
    return 1;
}

// Picks the next point a wandering crab roams to: a random angle and a random radius up
// to the controller's offsetRadius, the y squashed by the controller's yScale (an ellipse).
void RandomizeCrabRoamPoint(ChestHuntManager* self, Crab* obj)
{
    f32 angle = RandomFloatInRange(0.0f, TWO_PI);
    f32 radius = RandomFloatInRange(0.0f, self->offsetRadius);
    ComputePolarOffset((Vec3*)&obj->steerTarget, angle, radius, 0.0f);
    obj->steerTarget.y = obj->steerTarget.y * self->yScale;
}

// The controller's current pose (a property target of the object host: its fields are read and
// set through it): poses of 0xC0 bytes from +0x3E0, poseIndex picks one.
void* GetChestHuntManagerPose(void* self)
{
    ChestHuntManager* controller = (ChestHuntManager*)self;
    return &controller->poseA[controller->poseIndex * 48];
}

// Slot 0 of the crab: collider set-up, no state yet (-1), a new roaming point every 1 to
// 2.5 seconds, and anchors that keep it upright (it turns about z only).
void InitCrab(Crab* self)
{
    InitCollider(self);
    self->state = -1;
    self->offsetWaitMin = 1.0f;
    self->offsetWaitMax = 2.5f;
    SetColliderAnchors(self, 1, (Vec4*)&g_unitZVector, 2, (Vec4*)&g_unitZVector);
}

// Slot 10 of the crab: loads the collider, resolves its six object links and sets up its
// notify group.
void LoadCrab(Crab* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, 6, g_crabLinks);
    FindOrBuildMemberGroup(&self->notifyRecord, self);
}

// Slot 9 of the crab: copies as a collider but keeps its own 8 bytes at +0x5B0.
void CopyCrab(Crab* self, Crab* src)
{
    PackedWord8 kept = self->keptBytes;
    CopyCollider(self, src);
    self->keptBytes = kept;
}

// Slot 16 of the crab: starts the placed object, parks it and takes it out of the world
// until the controller sends it out.
void StartCrab(Crab* self)
{
    StartPlacedObject(self);
    SetCrabState(self, CRAB_IN_TUBE);
    self->desc->removeFromParent(self);
}

// Slot 17, each frame: settles the state the object should be in, then steers as that state wants.
void UpdateCrab(Crab* self, f32 dt)
{
    Vec4 anchor;
    UpdateCollider(self, dt);
    s32 state;
    for (;;) {
        state = ChooseCrabState(self);
        if (state == self->state) {
            break;
        }
        SetCrabState(self, state);
    }
    switch (state) {
    // Leaving: heading for its tube's anchor
    case CRAB_LEAVING:
        ConvertPositionToWorld((BaseObject*)self->tube->anchorChild, &anchor);
        SteerCrabWithinArea(self, &anchor, 0);
        break;
    // Unpaired: wander between random points, a new one on reaching it (50 units) or when its time is up
    case CRAB_WANDERING: {
        if (self->nextOffsetTime < g_gameClock.time || GroundDistance(Vu0::Q(self->worldPos), Vu0::Q(self->steerTarget)) < 50.0f) {
            RandomizeCrabRoamPoint(self->controller, self);
            self->nextOffsetTime = g_gameClock.time + RandomFloatInRange(self->offsetWaitMin, self->offsetWaitMax);
        }
        SteerCrabWithinArea(self, &self->steerTarget, 0);
        break;
    }
    // Paired: go to the partner
    case CRAB_CHASING:
        SteerCrabWithinArea(self, &((PlacedObject*)self->partner)->worldPos, 0);
        break;
    // Back to the tube's anchor, then onto the tube, both reversing
    case CRAB_RETURNING:
        ConvertPositionToWorld((BaseObject*)self->tube->anchorChild, &anchor);
        SteerCrabWithinArea(self, &anchor, 1);
        break;
    case CRAB_DOCKING:
        SteerCrabWithinArea(self, &self->tube->worldPos, 1);
        break;
    // Every other state holds still
    case CRAB_IN_TUBE:
    case CRAB_GRABBING:
    case CRAB_GRAPH_UNPAIRED:
    case CRAB_GRAPH_ALL:
    case CRAB_HIT:
    case CRAB_GONE:
        self->desc02()->setVelocity(self, &g_zeroVector);
        self->desc02()->setSpin(self, &g_zeroVector);
        break;
    }
}

// v made unit length (no test for zero; SteerCrabWithinArea).
static inline u128 Normalized(Vec4 v)
{
    return Vu0::DivX(Vu0::Q(v), Vu0::Length(Vu0::Q(v)));
}

// The smaller of two floats.
static inline f32 MinF(f32 a, f32 b) { return a <? b; }

// How far off its goal (3 degrees, in radians) a crab may face and still drive at it.
#define CRAB_FACING_TOLERANCE 0.05235988f

// Steers the object toward goal in the horizontal plane around the controller's inner circle (a
// path that would cross it goes instead to 1.5 inner radii from the center, on the side it
// crosses). Facing more than 3 degrees off it stops and turns; otherwise it moves at up to
// maxSpeed (backwards if asked) and turns at up to maxTurn per second.
void SteerCrabWithinArea(Crab* self, Vec4* goal, s32 backwards)
{
    Vec4 from;
    Vec4 to;
    Vec4 delta;
    from = self->worldPos;
    from.z = 0.0f;
    to = *goal;
    to.z = 0.0f;
    ChestHuntManager* area = self->controller;
    if (0.0001f < area->innerRadius) {
        ColliderSpan span;
        if (CollectBoundsSpans(&area->spawnCenter, &from, &to, area->innerRadius, 1, &span)) {
            Vec4 mid;
            Vec4 dir;
            Vu0::Q(mid) = Vu0::MulXSum(Vu0::Q(span.q[0]), Vu0::Scalar(0.5f), Vu0::Q(span.q[1]), Vu0::Scalar(0.5f));
            Vu0::Q(dir) = Vu0::Sub(Vu0::Q(mid), Vu0::Q(self->controller->spawnCenter));
            Vu0::Q(dir) = Normalized(dir);
            Vu0::Q(to) = Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(self->controller->innerRadius * 1.5f));
        }
    }
    // Turn in place until facing the goal, then drive at it
    Vu0::Q(delta) = Vu0::Sub(Vu0::Q(to), Vu0::Q(from));
    f32 bearing = ArctangentOfRatio(delta.y, delta.x);
    f32 heading = ArctangentOfRatio(self->worldRot.r[0].y, self->worldRot.r[0].x);
    if (backwards) {
        heading = WrapAngle(heading + PI);
    }
    f32 turn = WrapAngle(bearing - heading);
    if (CRAB_FACING_TOLERANCE < __builtin_fabsf(turn)) {
        self->desc02()->setVelocity(self, &g_zeroVector);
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

// The state the crab should be in now: touching a treasure chest while leaving, wandering or
// chasing grabs it; having left its tube it chases the nearest waiting target or wanders;
// once the grab animation ends it heads for the nearest free tube (or wanders if none is
// free), then docks when within 10 units of the anchor and of the tube; a hit ends in
// CRAB_GONE.
s32 ChooseCrabState(Crab* self)
{
    Vec4 anchor;
    s32 next = self->state;
    switch (next) {
    case CRAB_LEAVING: {
        void* target = FindTouchedTreasureChest(self);
        if (target != 0) {
            LinkCrabAndChest(self->controller, self, (Crab*)target);
            next = CRAB_GRABBING;
            break;
        }
        ConvertPositionToWorld((BaseObject*)self->tube->anchorChild, &anchor);
        if (GroundDistance(Vu0::Q(anchor), Vu0::Q(self->worldPos)) < 10.0f) {
            next = CRAB_WANDERING;
            if (PairCrabWithNearestChest(self->controller, self) != 0) {
                next = CRAB_CHASING;
            }
        }
        break;
    }
    case CRAB_WANDERING:
    case CRAB_CHASING: {
        void* target = FindTouchedTreasureChest(self);
        if (target != 0) {
            LinkCrabAndChest(self->controller, self, (Crab*)target);
            next = CRAB_GRABBING;
        }
        break;
    }
    case CRAB_GRABBING: {
        AnimationPlayer* grab = self->activeHandle;
        if (grab != 0 && grab->time < self->attachAnimation->length) {
            next = CRAB_GRABBING;
            break;
        }
        if (AssignNearestTubeToCrab(self->controller, self) != 0) {
            next = CRAB_RETURNING;
        } else {
            next = CRAB_WANDERING;
        }
        break;
    }
    case CRAB_RETURNING:
        ConvertPositionToWorld((BaseObject*)self->tube->anchorChild, &anchor);
        if (GroundDistance(Vu0::Q(self->worldPos), Vu0::Q(anchor)) < 10.0f) {
            next = CRAB_DOCKING;
        }
        break;
    case CRAB_DOCKING:
        if (GroundDistance(Vu0::Q(self->worldPos), Vu0::Q(self->tube->worldPos)) < 10.0f) {
            next = CRAB_IN_TUBE;
        }
        break;
    case CRAB_IN_TUBE:
    case CRAB_GRAPH_UNPAIRED:
    case CRAB_GRAPH_ALL:
    case CRAB_GONE:
        break;
    case CRAB_HIT:
        next = CRAB_GONE;
        break;
    }
    return next;
}

// Switches the crab's state: stops its animation player and state walker, runs the old
// state's exit action (frees the tube on leaving it, activates it on docking, delivers the
// partner on parking, removes the object after a hit), then starts what the new state needs: the
// roam, grab (grabbing the partner first), carry or remove animation, the partner bound to the
// latter two, or the state graph of the two graph states.
void SetCrabState(Crab* self, s32 mode)
{
    TargetBinding buf[2];
    TargetBinding* binding;
    Animation* animation;
    StateGraph* stateGraph;

    if (self->state == mode) return;
    if (self->activeHandle) {
        StopAnimationPlayer(self->activeHandle);
        self->activeHandle = 0;
    }
    if (self->graphWalker) {
        DestroyStateWalker(self->graphWalker);
        self->graphWalker = 0;
    }
    switch (self->state) {
    case CRAB_LEAVING:
        ReleaseCrabTube(self->controller, self);
        break;
    case CRAB_RETURNING:
        if (mode == CRAB_DOCKING) ActivateCrabTube(self->controller, self);
        break;
    case CRAB_DOCKING:
        if (mode == CRAB_IN_TUBE) DeliverCrabChest(self->controller, self);
        break;
    case CRAB_HIT:
        RemoveHitCrab(self->controller, self);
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
    case CRAB_IN_TUBE: case CRAB_GONE:
        break;
    case CRAB_LEAVING: case CRAB_WANDERING: case CRAB_CHASING:
        animation = self->roamAnimation;
        break;
    case CRAB_GRABBING:
        GrabCrabChest(self->controller, self);
        binding->key = BINDING_KEY_PARTNER; binding->object = (PlacedObject*)self->partner; binding++;
        animation = self->attachAnimation;
        break;
    case CRAB_RETURNING: case CRAB_DOCKING:
        binding->key = BINDING_KEY_PARTNER; binding->object = (PlacedObject*)self->partner; binding++;
        animation = self->pairedAnimation;
        break;
    case CRAB_GRAPH_UNPAIRED:
        stateGraph = self->graphState7;
        break;
    case CRAB_GRAPH_ALL:
        stateGraph = self->graphState8;
        break;
    case CRAB_HIT:
        animation = self->removeAnimation;
        break;
    }
    if (animation) CreateAnimationPlayer(animation, self, binding - buf, buf, 1, (AnimationPlayer**)&self->activeHandle, 0.0f, 1.0f);
    if (stateGraph) self->graphWalker = CreateStateWalker(stateGraph, self, -1, 1);
}

// Handles an event on a crab: damage knocks it into CRAB_HIT from any active state (while
// docking, its partner target breaks too). Once hit it sends its notify record the hit (its velocity
// lifted by 3000 in z, and its position) and plays the hit sound. Gives whether the event had any
// flags.
s32 HandleCrabHit(Crab* self, ObjectEvent* ev)
{
    if (ev->eventFlags & OBJECT_EVENT_FLAG_DAMAGE) {
        switch (self->state) {
        case CRAB_LEAVING: case CRAB_WANDERING: case CRAB_CHASING: case CRAB_GRABBING:
        case CRAB_RETURNING: case CRAB_GRAPH_UNPAIRED: case CRAB_GRAPH_ALL:
            SetCrabState(self, CRAB_HIT);
            break;
        case CRAB_DOCKING: {
            TreasureChest* target = (TreasureChest*)self->partner;
            SetCrabState(self, CRAB_HIT);
            if (target) SetTreasureChestState(target, TREASURE_CHEST_BROKEN);
            break;
        }
        }
        if (self->state == CRAB_HIT) {
            TreasureChest* listener = (TreasureChest*)self->notifyRecord;
            if (listener) {
                SlotMessage message;
                message.kind = MESSAGE_KIND_HIT;
                message.va = ev->velocity;
                message.vb = ev->pos;
                message.va.z += 3000.0f;
                listener->desc->receiveMessage(listener, &message);
            }
            PlayChestHuntSound(SOUND_CRAB_HIT, &ev->pos, 12000.0f, 8000.0f);
        }
    }
    return ev->eventFlags != 0;
}

// The treasure chest the collider is touching: the first of its contacts, with contact data, whose
// object is a treasure chest; 0 if none.
void* FindTouchedTreasureChest(Collider* self)
{
    ContactRow* cur = self->contacts->head;
    while (cur) {
        if (cur->head != 0 && IsObjectOfKind(cur->other, CLASS_TREASURE_CHEST) != 0)
            return cur->other;
        cur = cur->next;
    }
    return 0;
}

// Slot 0 of the treasure chest: collider set-up, anchors that let it move along z only, no state yet
// (-1), 8 hits to break, one level recovered a second, hits at most every 0.2 seconds, and a
// spawner scale of a constant 1.
void InitTreasureChest(TreasureChest* self)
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

// Slot 10 of the treasure chest: loads the collider, resolves its object link and sets up its notify
// group.
void LoadTreasureChest(TreasureChest* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, 1, g_treasureChestLoadLinks);
    FindOrBuildMemberGroup(&self->notifyRecord, self);
}

// Slot 9 of the treasure chest: copies as a collider but keeps its own 8 bytes at +0x5A0.
void CopyTreasureChest(TreasureChest* self, TreasureChest* src)
{
    PackedWord8 kept = self->keptBytes;
    CopyCollider(self, src);
    self->keptBytes = kept;
}

// Slot 16 of the treasure chest: starts the placed object, resolves its link, keeps its effect
// spawner's interval range (UpdateTreasureChest scales it), starts its sound walker, and takes it out
// of the world untouched until the controller places it.
void StartTreasureChest(TreasureChest* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, 1, g_treasureChestStartLinks);
    if (self->scaledObject != 0) {
        self->spawnerInterval = self->scaledObject->rateRange;
    }
    if (self->soundGraph != 0) {
        self->soundWalker = CreateStateWalker(self->soundGraph, self, -1, 0);
    }
    SetTreasureChestState(self, TREASURE_CHEST_UNTOUCHED);
    self->desc->removeFromParent(self);
}

// Slot 17 of the treasure chest, each frame: settles its state, then drives its effect spawner from
// how fast it falls: while falling the spawner runs with its interval range scaled by the
// quadratic scalePoly of the fall speed (clamped to g_unitRange); otherwise it is held.
void UpdateTreasureChest(TreasureChest* self, f32 dt)
{
    UpdateCollider(self, dt);
    s32 next;
    while ((next = ChooseTreasureChestState(self)) != self->state) {
        SetTreasureChestState(self, next);
    }
    if (self->scaledObject != 0) {
        f32 fallSpeed = -self->velocity.z;
        if (0.0001f < fallSpeed) {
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
            f32 rateMin = self->spawnerIntervalMin * clamped;
            f32 rateMax = self->spawnerIntervalMax * clamped;
            EffectSpawner* spawner = self->scaledObject;
            spawner->rateMin = rateMin;
            spawner->rateMax = rateMax;
        } else {
            StopEffectSpawner(self->scaledObject);
        }
    }
}

// Slot 0x80 of the treasure chest: steps the collider and, unless a crab holds it, rights it
// with the treasure chest's turn ramp.
void StepTreasureChest(TreasureChest* self, f32 dt)
{
    StepCollider(self, dt);
    if (self->parent == 0) {
        Mat3 upright;
        RotateMatrixUpright(&self->worldRot, 0, &upright);
        TurnColliderTowardRotation(self, g_frameDt, &upright, g_treasureChestTurnRamp);
    }
}

// Slot 0x100 of the treasure chest: its contacts bounce at 0.6 of the usual.
void ComputeTreasureChestContactValue(TreasureChest* self, BodyContact* contact)
{
    contact->bounce = contact->bounce * 0.6f;
}

// Handles an event on a treasure chest: a strike on a free (not held), unbroken target at least
// hitInterval after its last change raises its state by one, playing the hit sound; the strike
// that reaches hitLimit breaks it instead, sends its notify record the hit (its velocity lifted by
// 1000 in z, and its position) and plays the break sound. Gives whether the event had any flags.
s32 ApplyTreasureChestHit(TreasureChest* self, ObjectEvent* ev)
{
    if ((ev->eventFlags & OBJECT_EVENT_FLAG_STRIKE) != 0 && self->parent == 0) {
        s32 hits = self->state;
        if (hits != TREASURE_CHEST_BROKEN && !(g_gameClock.time < self->stateTime + self->hitInterval)) {
            hits += 1;
            if (hits >= self->hitLimit) {
                SetTreasureChestState(self, TREASURE_CHEST_BROKEN);
                void* listener = self->notifyRecord;
                if (listener != 0) {
                    SlotMessage message;
                    message.kind = MESSAGE_KIND_HIT;
                    message.va = ev->velocity;
                    message.vb = ev->pos;
                    message.va.z += 1000.0f;
                    ((BaseObject*)listener)->desc->receiveMessage((BaseObject*)listener, &message);
                }
                PlayChestHuntSound(SOUND_TREASURE_CHEST_BROKEN, &ev->pos, 12000.0f, 8000.0f);
            } else {
                SetTreasureChestState(self, hits);
                PlayChestHuntSound(SOUND_TREASURE_CHEST_HIT, &ev->pos, 12000.0f, 8000.0f);
            }
        }
    }
    return ev->eventFlags != 0;
}

// The state a treasure chest should be in: one hit level lower each recoverDelay since the last change;
// a broken target is set up again untouched (the controller has taken it back by then).
s32 ChooseTreasureChestState(TreasureChest* self)
{
    s32 hits = self->state;
    if (hits > 0) {
        if (hits >= TREASURE_CHEST_BROKEN) {
            if (hits == TREASURE_CHEST_BROKEN) {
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
    hits = TREASURE_CHEST_UNTOUCHED;
done:
    return hits;
}

// Changes a treasure chest's state: tells the controller when it leaves TREASURE_CHEST_BROKEN, stamps the
// clock and moves its sound walker to the new state's sound (jumping straight there for the first
// state).
void SetTreasureChestState(TreasureChest* self, s32 value)
{
    s32 old = self->state;
    if (value == old) {
        return;
    }
    if (old == TREASURE_CHEST_BROKEN) {
        RemoveOpenedTreasureChest(self->controller, self);
    }
    self->state = value;
    self->stateTime = g_gameClock.time;
    StateWalker* walker = self->soundWalker;
    if (walker != 0) {
        s32 stateKey = g_treasureChestStateIds[value];
        if (old == -1) {
            TeleportStateWalker(walker, stateKey);
        } else {
            SetStateWalkerTarget(walker, stateKey);
        }
    }
}

// The tube (sound-state object, class 0x44) is where crabs start from and deliver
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
    PackedWord8 kept = self->keptBytes;
    CopyCollider(self, src);
    self->keptBytes = kept;
}

// Slot 16 of the sound-state object: starts the placed object, starts its sound walker, finds its
// anchor (its first child of class 0x7E: the point crabs leave by and come back to) and
// makes it idle.
void StartSoundStateObject(SoundStateObject* self)
{
    ListFrame frame;
    StartPlacedObject(self);
    if (self->soundGraph != 0) {
        self->soundWalker = CreateStateWalker(self->soundGraph, self, -1, 1);
    }
    BaseObject* child = (BaseObject*)self->children.head;
    while (child != 0) {
        if (IsObjectOfKind(child, CLASS_POINT_OBJECT) != 0) {
            self->anchorChild = child;
            break;
        }
        child = child->next;
    }
    SetSoundStateObjectState(self, TUBE_IDLE);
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
    StateWalker* walker = self->soundWalker;
    self->stateTime = g_gameClock.time;
    if (walker == 0) return;
    s32 sound = g_soundStateSoundIds[state];
    if (old == -1) TeleportStateWalker(walker, sound);
    else SetStateWalkerTarget(walker, sound);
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
    if (self->controller == 0) {
        self->desc->removeFromParent(self);
        return;
    }
    self->created = FindFirstObjectOfClass(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_DESCENDANTS, CLASS_TREASURE_KEY, self->children.head);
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
        ChestHuntManager* controller = self->controller;
        SetDirectionOr(dir, Vu0::Sub(Vu0::Q(controller->submarine->worldPos), Vu0::Q(self->created->worldPos)), g_unitXVector);
        f32 currentSpeed = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->created->velocity)));
        ramp.Set(3000.0f, 0.0f, 0.2f);
        f32 speed = ApproachValueWithRamp(currentSpeed, 3000.0f, g_frameDt, &ramp, 0);
        Vu0::Q(vel) = Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(speed));
        self->created->desc02()->setVelocity(self->created, &vel);
        Mat3 basis;
        BuildBasisFromX(&dir, &basis);
        self->created->desc02()->setRotation(self->created, &basis);
    }
}

// Switches the creator's state (nothing if unchanged): stops its animation player; opening starts
// its start animation and sends its notify record its position; flying releases the key from the
// creator and sets the key's state to 1.
void SetObjectCreatorState(ObjectCreator* self, s32 idx)
{
    if (self->state != idx) {
        if (self->activeHandle != 0) {
            StopAnimationPlayer(self->activeHandle);
            self->activeHandle = 0;
        }
        self->state = idx;
        Animation* animation = 0;
        self->stateTime = g_gameClock.time;
        switch (idx) {
        case CREATOR_OPENING: {
            void* notifyRecord = self->notifyRecord;
            animation = self->startAnimation;
            if (notifyRecord != 0) {
                SlotMessage message;
                message.kind = MESSAGE_KIND_POSITION;
                message.vb = self->worldPos;
                ((BaseObject*)notifyRecord)->desc->receiveMessage((BaseObject*)notifyRecord, &message);
            }
            break;
        }
        case CREATOR_FLYING: {
            // The reparent may change the link, so the key is read again
            self->created->desc->reparent(self->created, 0);
            self->created->desc02()->setState(self->created, 1);
            break;
        }
        }
        if (animation != 0) CreateAnimationPlayerWithoutPresetTargets(animation, self, 0.0f, 1.0f, 0, (AnimationPlayer**)&self->activeHandle);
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
        AnimationPlayer* opening = self->activeHandle;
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
            self->stepTime = pattern->steps[0].delay;
            self->state = -1;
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
    return (progress->optionFlags & OPTION_FLAG_VIBRATION_OFF) == 0;
}

// The vibration option was toggled: following the option flag flips it, a forced setting writes
// the other side (forced on sets the off flag, forced off clears it);
// then the setting is forced to whichever side the flag now says.
void TogglePadPatternSetting(GameProgress* self)
{
    switch (g_padPatternSetting) {
    case PAD_SETTING_FOLLOW_OPTION: self->optionFlags ^= OPTION_FLAG_VIBRATION_OFF; break;
    case PAD_SETTING_ON: self->optionFlags |= OPTION_FLAG_VIBRATION_OFF; break;
    case PAD_SETTING_OFF: self->optionFlags &= ~(u32)OPTION_FLAG_VIBRATION_OFF; break;
    }
    if (self->optionFlags & OPTION_FLAG_VIBRATION_OFF) {
        g_padPatternSetting = PAD_SETTING_OFF;
        return;
    }
    g_padPatternSetting = PAD_SETTING_ON;
}
