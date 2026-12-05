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

// The three floats of ApproachAngleWithRamp's ramp (g_walkerControlRamp), copied as a doubleword and a word.
struct RampParams { s64 a __attribute__((packed)); s32 b; };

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

// What ResolveWalkerColliderContact moves: a walker's point (+0x630), and a contact record's normal (+0x80)
// with its entries of 0x40 bytes, each with a point at +0x30.
struct WalkerPointView {
    u8 pad0[0x630];
    Vec4 point;            // 0x630
};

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

// Slot 0 of the walker collider: switched-collider init, both states -1 and a speed scale of
// 2000.0.
void InitWalkerCollider(WalkerCollider* self)
{
    WalkerCollider* o = self;
    InitSwitchedCollider(self);
    o->state = -1;
    o->speedScale = 2000.0f;
    o->subState = -1;
}

// Slot 10 of the walker collider: loads the collider and resolves its two object links.
void LoadWalkerCollider(WalkerCollider* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, 2, g_walkerColliderLoadLinks);
}

// Starts the walker collider: when a pair controller watches it (controller), resolves its links, sets its anchors,
// creates its state and sub-state walkers (if it has their graphs), gathers up to three effect
// spawners (id 0x50) and enters state 2 and sub-state 0; otherwise the object is turned off.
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
        self->spawnerCount = GatherObjectsById(g_currentWorld, 1, 0x50, self->spawnerScope, 3, self->spawners);
        SetWalkerColliderState(self, 2);
        SetWalkerColliderSubState(self, 0);
    } else {
        self->desc->removeFromParent(self);
    }
}

extern const f32 g_walkerControlRamp[4] = { 30.0f, 0.0f, 0.2f, 0.0f };

// Pad control of the walker collider: finishes the state animation player once it is done, reads
// the stick input, sets the move offset from the heading and the stick length, and turns the
// controlled object toward the aim heading with an angle ramp, in the walker's frame.
void ControlWalkerCollider(WalkerCollider* self, PadRecord* src, f32 dt)
{
    HeadingFrame f;
    if (self->stateAnimDone != 0) {
        StopAnimationPlayer(((AnimationPlayer*)self->stateAnimPlayer));
        self->stateAnimPlayer = 0;
        self->stateAnimDone = 0;
    }
    ReadWalkerColliderInput(self, src);
    ComputePolarOffset((Vec3*)&self->moveOffset, self->heading, self->stickLength * self->speedScale, 0.0f);
    f.ramp = *(RampParams*)g_walkerControlRamp;
    f32 r = ArctangentOfRatio(self->aimedPart->worldRot.r[0].y, self->aimedPart->worldRot.r[0].x);
    r = ApproachAngleWithRamp(r, self->aimHeading, g_frameDt, &f.ramp, 0);
    BuildYawPitchMatrix(r, 0.0f, (Mat3*)&f.rot);
    TransformRotationBetweenFrames(0, self, &f.rot, &f.rot);
    ((PlacedObject*)self->aimedPart)->desc02()->setRotation(((PlacedObject*)self->aimedPart), &f.rot);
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

// Per-frame update of the walker collider: after the base update, when an animation drives it, it
// takes the attachment's position and velocity (in state 3 it moves toward that position by a
// ramp), sets them and the heading. It then steps the state and sub-state until
// ChooseWalkerColliderState and ChooseWalkerColliderSubState agree, and clears the root tries.
void UpdateWalkerCollider(WalkerCollider* self, f32 dt)
{
    UpdateSwitchedCollider(self, dt);
    // Driven by an animation: follow its attachment (in state 3 by a ramp toward its position)
    if (HasAnimationDrivenAttachment(self) != 0) {
        Vec4 pos;
        Vec4 vel;
        Vec4 diff;
        Vec4 dir;
        Vec4 split;
        RampProfile ramp;
        f32 out;
        self->positionAttachment->vt->getPos(self->positionAttachment, 0.0f, &pos, &vel);
        if (self->state == 3) {
            u128 d = Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->pos));
            Vu0::Q(diff) = d;
            Vu0::Q(dir) = d;
            f32 l;
            Vu0::Set(dir, NormalizeOrLength(d, Vu0::Q(g_unitXVector), l));
            f32 along = SplitVectorAlongAxis(&vel, &dir, 0, &split);
            f32* lim = (f32*)self->positionRamp;
            ramp.maxSpeed = lim[0] + along;
            ramp.endSpeed = lim[1] + along;
            ramp.rampTime = lim[2];
            f32 res = ApproachValueWithRamp(0.0f, l, g_frameDt, &ramp, &out);
            u128 w = Vu0::Scalar(res);
            Vu0::Q(pos) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(dir), w);
            Vu0::Q(vel) = Vu0::MulAddX(Vu0::Q(split), Vu0::Q(dir), Vu0::ScalarAt(out));
        }
        self->desc02()->setPosition(self, &pos);
        self->desc02()->setVelocity(self, &vel);
        self->heading = ArctangentOfRatio(vel.y, vel.x);
    }
    // Settle the state, then the sub-state
    s32 v;
    while ((v = ChooseWalkerColliderState(self)) != self->state) {
        SetWalkerColliderState(self, v);
    }
    s32 w;
    while ((w = ChooseWalkerColliderSubState(self)) != self->subState) {
        SetWalkerColliderSubState(self, w);
    }
    ClearRootTries(self);
}

// Reads the pad record's two stick magnitudes into the collider; above 0.3 (first stick) or 0.8
// (second) it also stores that stick's camera-relative heading.
void ReadWalkerColliderInput(WalkerCollider* out, PadRecord* src)
{
    if (0.3f < src->stickMagnitude) {
        ComputeCameraRelativeStickHeading(g_camera, src, 0, &out->heading);
    }
    out->stickLength = src->stickMagnitude;
    if (0.8f < src->secondStickMagnitude) {
        ComputeCameraRelativeStickHeading(g_camera, src, 1, &out->aimHeading);
    }
    out->aimLength = src->secondStickMagnitude;
}

// Next state of the walker collider: 0 to 1 when the first stick is pushed, 1 back to 0 when
// released, 2 to 1 when its state animation player is gone.
s32 ChooseWalkerColliderState(WalkerCollider* self)
{
    s32 r = self->state;
    switch (r) {
    case 0:
        if (0.0f < self->stickLength) {
            r = 1;
        }
        break;
    case 1:
        if (self->stickLength == 0.0f) {
            r = 0;
        }
        break;
    case 2:
        if (self->stateAnimPlayer == 0) {
            r = 1;
        }
        break;
    }
    return r;
}

// Switches the walker collider's state (nothing if unchanged): picks a sound for the walker's state
// walker (0x28F or 0x290) and a looping sound (0x14D, or none for state 0), turns its effect
// spawners on for state 0 and off otherwise, and for 2 and 3 starts an animation (state 3 also
// begins the level exit).
void SetWalkerColliderState(WalkerCollider* self, s32 n)
{
    s32 old = self->state;
    if (old == n) return;
    void* h = 0;
    self->state = n;
    s32 snd = -1;
    s32 flag = 0;
    s32 kind = 0x14D;
    switch (n) {
    case 0:
        snd = 0x28F;
        flag = 1;
        kind = -1;
        break;
    case 1:
        snd = 0x290;
        break;
    case 2:
        snd = 0x290;
        h = self->startAnimation;
        break;
    case 3:
        snd = 0x290;
        h = self->exitAnimation;
        BeginLevelExit(0, SCREEN_FADE_STYLE_SLOW);
        break;
    }
    for (s32 i = 0; i < self->spawnerCount; i++) {
        if (flag) SetEffectSpawnerActiveForever((EffectSpawner*)(((void**)self->spawners)[i]));
        else SetEffectSpawnerInactive((EffectSpawner*)(((void**)self->spawners)[i]));
    }
    if (self->stateWalker) {
        if (old == -1) TeleportStateWalker((StateWalker*)self->stateWalker, snd);
        else SetStateWalkerTarget((StateWalker*)self->stateWalker, snd);
    }
    if (h) {
        CreateAnimationPlayerWithoutPresetTargets((Animation*)h, self, 0.0f, 1.0f, 1, (AnimationPlayer**)&self->stateAnimPlayer);
    }
    if (self->stateSound) {
        if (kind == *self->stateSound) return;
        StopSoundRecord((PlayingSound*)self->stateSound, 0);
        self->stateSound = 0;
    }
    if (kind != -1) {
        StartSoundEffect(kind, (PlayingSound**)&self->stateSound, (BaseObject*)self, 0, 10000.0f, 6000.0f, 0.5f, 0.0f, 0.0f, 0, 0);
    }
}

// Next sub-state of the walker collider: 0 to 1 when the second stick reaches 0.8, back to 0 below
// it.
s32 ChooseWalkerColliderSubState(WalkerCollider* self)
{
    s32 r = self->subState;
    switch (r) {
    case 0:
        if (0.8f <= self->aimLength) {
            r = 1;
        }
        break;
    case 1:
        if (self->aimLength < 0.8f) {
            r = 0;
        }
        break;
    }
    return r;
}

// Switches the walker collider's sub-state (nothing if unchanged): sends its sub-state walker to
// key 0x293 (state 0) or 0x294 (state 1), and, for state 1, starts the looping sound 0x150 (state 0
// has none), replacing the previous sound.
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
    case 0:
        stateKey = 0x293;
        sound = -1;
        break;
    case 1:
        stateKey = 0x294;
        sound = 0x150;
        break;
    }
    if (self->subStateWalker != 0) {
        if (old == -1) {
            TeleportStateWalker((StateWalker*)self->subStateWalker, stateKey);
        } else {
            SetStateWalkerTarget((StateWalker*)self->subStateWalker, stateKey);
        }
    }
    s32 cur = -1;
    if (self->subStateSound != 0) {
        cur = *(s32*)self->subStateSound;
        if (sound == cur) {
            return;
        }
        StopSoundRecord((PlayingSound*)self->subStateSound, 0);
        self->subStateSound = 0;
        cur = -1;
    }
    if (sound == cur) {
        return;
    }
    f32 zero = 0.0f;
    StartSoundEffect(sound, (PlayingSound**)&self->subStateSound, self, 0, 10000.0f, 6000.0f, 1.0f, zero, zero, 0, 0);
}

// Handles notifications after the base handler: code 5 from the state animation player marks it as
// done; code 0x13 with message 0x295 or 0x296 plays sound 0x152 at the collider and turns one of
// its two effect spawners off.
void HandleWalkerColliderNotification(WalkerCollider* self, s32 code, MessageBody* rec)
{
    HandleSwitchedColliderNotification(self, code, rec);
    if (code == 5) {
        goto code5;
    }
    if (code != 0x13) {
        return;
    }
    if (rec->code == 0x295) {
        goto kind295;
    }
    if (rec->code == 0x296) {
        goto kind296;
    }
    return;
kind295:
    StartSoundEffect(0x152, 0, 0, &self->worldPos, 12000.0f, 8000.0f, 0.5f, 0.0f, 0.0f, 0, 0);
    SetEffectSpawnerInactive((EffectSpawner*)self->stopSpawnerA);
    return;
kind296:
    StartSoundEffect(0x152, 0, 0, &self->worldPos, 12000.0f, 8000.0f, 0.5f, 0.0f, 0.0f, 0, 0);
    SetEffectSpawnerInactive((EffectSpawner*)self->stopSpawnerB);
    return;
code5:
    if (rec == self->stateAnimPlayer) {
        self->stateAnimDone = 1;
    }
}

// Slot 0x80 of the walker collider: steps the collider and turns it toward its heading with the
// walker's turn ramp.
void StepWalkerCollider(WalkerCollider* self, f32 dt)
{
    f32 buf[12];
    StepCollider(self, dt);
    BuildYawPitchMatrix(self->heading, 0.0f, (Mat3*)buf);
    TurnColliderTowardRotation(self, g_frameDt, (Mat3*)buf, g_walkerTurnRamp);
}

// Slot 0x104 of the walker collider: unless its attachment is animation-driven, removes from the
// contact point the part of its drive along the contact normal.
void ResolveWalkerColliderContact(WalkerPointView* self, ContactPoints* c, s32 i)
{
    if (HasAnimationDrivenAttachment((SwitchedCollider*)self) == 0) {
        Vec4* p = &c->entries[i].point;
        Vec4 d;
        Vu0::Vec e = Vu0::Vec::Of(*p);
        Vu0::Q(d) = Vu0::Sub(Vu0::Q(self->point),
                             Vu0::MulX(Vu0::Q(c->normal), Vu0::Dot(Vu0::Q(self->point), Vu0::Q(c->normal))));
        Vu0::Q(*p) = Vu0::Sub(e.q, Vu0::Q(d));
    }
}

// Slot 0x100 of the walker collider: unless animation-driven, a contact whose normal points up (z
// above 0.7) gets friction 20.
void ComputeWalkerColliderContactValue(WalkerCollider* ctx, BodyContact* obj)
{
    if (HasAnimationDrivenAttachment(ctx) != 0) {
        return;
    }
    if (0.7f < obj->normal.z) {
        obj->friction = 20.0f;
    }
}

// Computes the collision response as the collider's does, but when the other object of the contact
// is of kind 0x43 or 0x42 it first sets the mode at +0x450 to 1 and the up vector to the z axis for
// that call, then restores both.
void ComputeWalkerColliderImpulseResponse(WalkerCollider* self, s32 mode, BodyContact* contact, s32 side, ContactEnd03* end, ImpulseRow* row)
{
    Vec4 savedAnchor;
    Vec4 savedAnchorMode;
    Collider* other = contact->end[1 - side].body;
    savedAnchor = self->linearAnchor;
    savedAnchorMode = self->linearAnchorModeQuad;
    if (other != 0) {
        if (IsObjectOfKind((BaseObject*)other, 0x43) || IsObjectOfKind((BaseObject*)other, 0x42)) {
            self->linearAnchorMode = 1;
            self->linearAnchor = g_unitZVector;
        }
    }
    ComputeColliderImpulseResponse(self, mode, contact, side, end, row);
    self->linearAnchor = savedAnchor;
    self->linearAnchorModeQuad = savedAnchorMode;
}

// Slot 0x138 of the walker collider: always 0.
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

// Initialises the controller: its seven lists get the link offsets of the object kind they hold,
// the ids and state are set to -1, the limit to 0x28, two pose tables are copied from the defaults
// and the tuning values (1500, 2300, 1.46 and 3000) are set.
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
    self->spawnLimit = 0x28;
    poseTable = g_pairControllerPoseTable;
    CopyMemory(self->poseA, &poseTable, 0xC0);
    CopyMemory(self->poseB, &poseTable, 0xC0);
    self->kinQuad = *(AlignedQuad*)&g_unitXQuad;
    f32 k2300 = 2300.0f;
    f32 k1500 = 1500.0f;
    f32 k146 = 1.46f;
    f32 k3000 = 3000.0f;
    self->spawnHeight = k3000;
    self->offsetRadius = k2300;
    self->spawnRadius = k1500;
    self->yScale = k146;
    self->innerRadiusBits = 0;
}

// Sets the id of the first paired object's template.
void SetPairControllerFirstTemplateId(PairController* obj, s32 value)
{
    obj->firstTemplateId = value;
}

// Sets the id of the second paired object's template.
void SetPairControllerSecondTemplateId(PairController* obj, s32 value)
{
    obj->secondTemplateId = value;
}

// Sets the id of the watched object (the walker collider), at 0x2D8.
void SetPairControllerHostId(u8* self, s32 value)
{
    *(s32*)(self + 0x2D8) = value;
}

// Sets the id of the optional target (the object creator).
void SetPairControllerExtraId(PairController* obj, s32 value)
{
    obj->targetId = value;
}

// Appends an id to the controller's list of ids.
void AppendPairControllerId(PairController* list, s32 value)
{
    s32 n = list->idCount;
    list->ids[n] = value;
    list->idCount = n + 1;
}

// The variant of the current entry from its flags: 2 when bit 2 is set, else 1 when bit 1 is set,
// else 0; the pair controller acts only when it equals its own.
s32 GetCurrentEntryVariant(void)
{
    s32 flags = g_currentLevel->flags;
    if ((flags & 4) == 0) {
        s32 bit = flags & 2;
        return bit != 0;
    }
    return 2;
}

// The larger of two floats (max.s; through an inline function, b >? a reads a first and gives
// the result b's register, as retail's pose counts are).
static inline f32 MaxF(f32 a, f32 b) { return b >? a; }

// After loading, only for the entry variant it belongs to: finds the objects it controls by id (a
// watched object, two kinds of paired object, an optional target) and tells each its controller;
// makes copies of the two paired objects (enough for the larger pose count) onto spareFirsts and
// spareSeconds, and finds for each of its ids a kind-0x44 object for freeAttachments.
void ResolvePairControllerLinks(PairController* self)
{
    PostLoadPlacedObject(self);
    if (self->entryVariant == GetCurrentEntryVariant()) {
        // The watched walker collider, the two paired-object templates and the optional
        // target, each told its controller
        void* first = FindFirstObjectByIdMode4(g_currentWorld, self->watchedObjectId, self);
        self->watchedObject = first;
        ((WalkerCollider*)first)->controller = self;
        PairedObject* a = (PairedObject*)FindFirstObjectByIdMode4(g_currentWorld, self->firstTemplateId, self);
        a->controller = self;
        PairedObject* b = (PairedObject*)FindFirstObjectByIdMode4(g_currentWorld, self->secondTemplateId, self);
        b->controller = self;
        if (self->targetId != -1) {
            self->target = (ObjectCreator*)FindFirstObjectByIdMode4(g_currentWorld, self->targetId, self);
            ((HitTarget*)self->target)->controller = self;
        }
        // Enough copies of each template for the larger of the two tables' counts
        s32 i;
        for (i = 0; (f32)i < MaxF(self->poseA[1], self->poseB[1]); i++) {
            void* o;
            if (i == 0) {
                o = a;
            } else {
                o = CreateObjectCopy(a, g_currentWorld, a->parent);
            }
            AppendToList((ObjectList*)self->spareFirsts, o);
        }
        for (i = 0; (f32)i < MaxF(self->poseA[9], self->poseB[9]); i++) {
            void* o;
            if (i == 0) {
                o = b;
            } else {
                o = CreateObjectCopy(b, g_currentWorld, b->parent);
            }
            AppendToList((ObjectList*)self->spareSeconds, o);
        }
        // For each id, its sound state object (kind 0x44), a free attachment node
        for (i = 0; i < self->idCount; i++) {
            void* found[4];
            s32 n = GatherObjectsByMode(g_currentWorld, 0x104, self->ids[i], self, 2, found);
            void* hit = 0;
            for (s32 k = 0; k < n; k++) {
                if (IsObjectOfKind((BaseObject*)found[k], 0x44) != 0) {
                    hit = found[k];
                    break;
                }
            }
            ((SoundStateObject*)hit)->controller = self;
            AppendToList((ObjectList*)self->freeAttachments, hit);
        }
    }
}

// Starts the object and, if this is the entry variant it belongs to, blends its two tables of 48
// values by a clamped quadratic of the level's assist level (poseOut = (1 - t) * poseA + t *
// poseB), updates the tuning values at 0 and enters state 0; for another variant the object is
// turned off.
void BlendPairControllerPose(PairController* self)
{
    StartPlacedObject(self);
    if (self->entryVariant != GetCurrentEntryVariant()) {
        self->desc->removeFromParent(self);
    } else {
        BlendMotion* k = &self->kin;
        f32 assist = g_currentLevel->assistLevel;
        f32 v = k->pos + assist * (k->vel + assist * k->acc);
        f32 lo = g_unitRange.lo;
        f32 hi = g_unitRange.hi;
        f32 t;
        if (v < lo) {
            t = lo;
        } else if (hi < v) {
            t = hi;
        } else {
            t = v;
        }
        f32 u = 1.0f - t;
        f32* pa = self->poseA;
        f32* pb = self->poseB;
        f32* po = self->poseOut;
        for (u32 i = 0; i < 48; i++) {
            *po++ = u * *pa++ + t * *pb++;
        }
        UpdatePairControllerTuning(self, 0.0f);
        SetPairControllerState(self, 0);
    }
}

// Per-frame update of the controller: after the placed object update it steps its state until
// ChoosePairControllerState agrees. In state 2 it spawns paired objects (below the limit and once
// the start time has come) and attaches them when the attach time has come; in state 5 it starts
// the target creator once the link is not in its state 3.
void UpdatePairController(PairController* self, f32 dt)
{
    ObjectCreator* t;
    s32 st;
    UpdatePlacedObject(self, dt);
    while ((st = ChoosePairControllerState(self)) != self->state) {
        SetPairControllerState(self, st);
    }
    switch (st) {
    case 0:
    case 1:
    case 3:
    case 4:
    case 6:
        break;
    case 2:
        if (self->spawnedCount < self->spawnLimit) {
            if (self->nextStartTime < g_gameClock.time) {
                SpawnPairedObject(self);
            }
        }
        if (self->nextAttachTime < g_gameClock.time) {
            StartPairedObjects(self);
        }
        break;
    case 5: {
        t = self->target;
        if (t) {
            if (t->state == 0) {
                StepSequence* s = self->link;
                if (s == 0 || s->state != 3) {
                    SetObjectCreatorState(t, 1);
                }
            }
        }
        break;
    }
    }
}

// Slot 0xC8 of the pair controller: shows its caption element (slot 14) in state 2 while the menus
// and fade are clear, otherwise hides it (slot 15).
void ShowPairControllerElement(PairController* self)
{
    s32 p = 0;
    if (self->state == 2) {
        p = AreMenusAndFadeClear();
    }
    if (p != 0) {
        g_pairControllerCountCaption.vt->show(&g_pairControllerCountCaption);
    } else {
        g_pairControllerCountCaption.vt->hide(&g_pairControllerCountCaption);
    }
}

// Chooses the controller's next state: 0 goes to 1 when the watched object's state is 1 or less, 1
// to 2 when its step sequence is not playing (state 3), 2 to 3 once a transition is counted or to 5
// when the finished count reaches the limit, 3 to 4 when the step sequence stops playing, and 5 to 6 three
// seconds after the target reached its state 3 (five seconds on with no target). 4 and 6 are final.
s32 ChoosePairControllerState(PairController* self)
{
    u32 s = self->state;
    switch (s) {
    case 0:
        { u32 one = 1;
        if (((WalkerCollider*)self->watchedObject)->state <= one) s = one; }
        break;
    case 1:
        if (!self->link || self->link->state != 3) s = 2;
        break;
    case 2:
        if (self->transitionCount) { s = 3; break; }
        if (self->finishedCount == self->spawnLimit) s = 5;
        break;
    case 3:
        if (self->link->state != 3) s = 4;
        break;
    case 5:
        if (self->target) {
            if (self->target->state == 3 && self->target->stateTime + 3.0f < g_gameClock.time) s = 6;
        } else if (self->stateStartTime + 5.0f < g_gameClock.time) {
            if (!self->link || self->link->state != 3) s = 6;
        }
        break;
    case 4:
    case 6:
        break;
    }
    return s;
}

// Switches the controller's state: 1 shows a caption from object 0x33B (some entry variants); 2
// points the count caption at the finished and limit counts and becomes the world's active
// follower; 5 shows 0x33D, sets the active objects to state 8 and resets the assist level and
// extra-life meter; 3 shows 0x33E and sets unpaired ones to 7; 4 opens pause page 0x1A; 6 sets
// the watched object to state 3.
void SetPairControllerState(PairController* self, s32 state)
{
    PairedObject* o;
    void* v;
    ListFrame frame;
    if (self->state == state) return;
    self->state = state;
    self->stateStartTime = g_gameClock.time;
    self->link = 0;
    switch (state) {
    case 0:
        break;
    case 1: {
        if (self->entryVariant < 3) {
            if (self->entryVariant >= 0) {
                if (g_currentLevel->f14) {
                    self->link = 0;
                } else {
                    self->link = (StepSequence*)FindFirstObjectById(self->world, 0x105, 0x33B, 0);
                }
            }
        }
        void* w = self->link;
        if (w) {
            CaptionBox* box = &g_typedTextCaptionBox;
            ((PtrP*)&box->child)->v = w;
            PushStackElement(&g_elementStack, box);
        }
        break;
    }
    case 2: {
        g_pairControllerCountCaption.target = &self->finishedCount;
        g_pairControllerCountCaption.limit = &self->spawnLimit;
        SetWorldActiveFollower(self->world, self);
        break;
    }
    case 5:
        v = FindFirstObjectById(self->world, 0x105, 0x33D, 0);
        self->link = (StepSequence*)v;
        if (v) {
            g_typedTextCaptionBox.child = (void*)v;
            PushStackElement(&g_elementStack, &g_typedTextCaptionBox);
        }
        for (o = self->activeSecondsHead; o; o = o->nextActive) SetPairedState(o, 8);
        ResetAssist(&g_assistController);
        break;
    case 3:
        v = FindFirstObjectById(self->world, 0x105, 0x33E, 0);
        self->link = (StepSequence*)v;
        if (v) {
            g_typedTextCaptionBox.child = (void*)v;
            PushStackElement(&g_elementStack, &g_typedTextCaptionBox);
        }
        for (o = self->activeSecondsHead; o; o = o->nextActive) {
            BaseObject* l = (BaseObject*)o->partner;
            if (l == 0 || l->parent != o) SetPairedState(o, 7);
        }
        RaiseAssistForFailure(&g_assistController, 1.0f);
        break;
    case 4:
        SetPauseMenuLayerPage(&g_pauseMenuElement, 0, PAUSE_MENU_PAGE_TRY_AGAIN_2);
        break;
    case 6:
        SetWalkerColliderState((WalkerCollider*)(self->watchedObject), 3);
        g_buttonHintElement.vt->hide(&g_buttonHintElement);
        break;
    }
}

// Whether the spot is within reach of n: the xy distance to its position is less than the two radii.
static inline s32 IsNearSpot(const Vec4& pos, PairedObject* n, PairedObject* o)
{
    s32 near = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Sub(Vu0::Q(pos), Vu0::Q(n->worldPos)), Vu0::Sub(Vu0::Q(pos), Vu0::Q(n->worldPos))))) < o->outerRadius + n->outerRadius;
    return near;
}

// The same test with the radii added in the other order, as the active lists' walk has it.
static inline s32 IsNearSpotOf(const Vec4& pos, PairedObject* n, PairedObject* o)
{
    s32 near = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Sub(Vu0::Q(pos), Vu0::Q(n->worldPos)), Vu0::Sub(Vu0::Q(pos), Vu0::Q(n->worldPos))))) < n->outerRadius + o->outerRadius;
    return near;
}

// Brings one object of the free list (spareFirsts) into play unless the limit is reached. It tries up
// to eight random points around the controller and takes the first not near the active collider or
// any object of the active lists; the object is turned on there with a random heading, moved to the
// active list, paired with the nearest waiting object, and the next start is scheduled.
void SpawnPairedObject(PairController* self)
{
    Vec4 pos;
    Vec4 spare;
    Mat3 turn;
    PairedObject* o;
    PairedObject* n;
    PairedObject* m;
    PairedObject* other;
    s32 i;

    if (self->outCount >= self->outLimit) {
        self->nextStartTime = 3.4028235e+38f;
        return;
    }
    o = *(PairedObject**)self->spareFirsts;
    // Up to eight random spots around the centre, clear of the active collider and of every
    // object in play
    for (i = 0; i < 8; i++) {
        f32 angle = RandomFloatInRange(0.0f, 6.2831855f);
        f32 radius = RandomFloatInRange(self->innerRadius + o->outerRadius, self->spawnRadius);
        other = (PairedObject*)GetActiveSwitchedCollider();
        ComputePolarOffset((Vec3*)&pos, angle, radius, 0.0f);
        pos.y = pos.y * self->yScale;
        Vu0::Q(pos) = Vu0::Add(Vu0::Q(self->spawnCentre), Vu0::Q(pos));
        if (other != 0 && IsNearSpot(pos, other, o)) {
            continue;
        }
        for (n = self->activeSecondsHead; n != 0; n = n->nextActive) {
            if (IsNearSpotOf(pos, n, o)) {
                break;
            }
        }
        if (n != 0) {
            continue;
        }
        for (m = self->pairedFirstsHead; m != 0; m = m->nextFree) {
            if (m->parent == 0 && IsNearSpot(pos, m, o)) {
                break;
            }
        }
        if (m != 0) {
            continue;
        }
        for (m = self->waitingFirstsHead; m != 0; m = m->nextFree) {
            if (m != o && IsNearSpot(pos, m, o)) {
                break;
            }
        }
        if (m == 0) {
            break;
        }
    }
    // Bring the object in at the spot, at rest with a random heading, and pair it
    if (i < 8) {
        self->spawnedCount++;
        self->outCount++;
        o->desc->addToParent(o);
        pos.z = self->spawnHeight;
        o->desc02()->setPosition(o, &pos);
        f32 spin = RandomFloatInRange(0.0f, 6.2831855f);
        BuildAxisAngleMatrix(&g_unitZVector, spin, &turn);
        o->desc02()->setRotation(o, &turn);
        o->desc02()->setVelocity(o, (Vec4*)&g_zeroVector);
        o->desc02()->setSpin(o, (Vec4*)&g_zeroVector);
        SetColliderAnchors(o, 2, (Vec4*)&g_unitZVector, 3, 0);
        SetHitTargetState((HitTarget*)o, 0);
        RemoveFromList((ObjectList*)self->spareFirsts, o);
        AppendToList((ObjectList*)self->waitingFirsts, o);
        PairWithNearestWaitingObject(self, o);
        self->nextStartTime = g_gameTime + RandomFloatInRange(self->startDelayMin, self->startDelayMax);
    }
}

// Attaches one object of spareSeconds to a random node of freeAttachments (both move to their active lists)
// unless the attach limit is reached (then the next attach time is the largest float). The object
// is turned on at the node's position and orientation in state 1 with the controller's speed and
// turn limits, sounds start and the next attach time is scheduled.
void StartPairedObjects(PairController* self)
{
    if (self->attachCount >= self->attachLimit) {
        self->nextAttachTime = 3.4028234663852886e+38f;
    } else {
        PairedObject* owner = *(PairedObject**)(self->spareSeconds);
        s32 count = CountListItems((ObjectList*)self->freeAttachments);
        // A random free node
        if (count != 0) {
            ListWalk w((ObjectList*)self->freeAttachments);
            u8* node;
            s32 r = RandomIntInRange(0, count - 1);
            s32 j = r;
            j--;
            if (r >= 0) {
                do {
                    node = (u8*)w.Next();
                } while (j-- >= 0);
            }
            // The object starts at the node in state 1 with the blended speed and turn
            RemoveFromList((ObjectList*)self->freeAttachments, node);
            AppendToList((ObjectList*)self->usedAttachments, node);
            RemoveFromList((ObjectList*)self->spareSeconds, owner);
            AppendToList((ObjectList*)self->activeSeconds, owner);
            owner->attachment = (SoundStateObject*)node;
            (self->attachCount)++;
            owner->desc->addToParent(owner);
            owner->desc02()->setPosition(owner, (Vec4*)(node + 0x140));
            owner->desc02()->setRotation(owner, (Mat3*)(node + 0x110));
            SetPairedState(owner, 1);
            SetSoundStateObjectState(owner->attachment, 1);
            owner->maxSpeed = self->blendedSpeed;
            owner->maxTurn = self->blendedTurn;
            f32* fp = &self->attachDelayMin;
            self->nextAttachTime = g_gameClock.time + RandomFloatInRange(self->attachDelayMin, fp[1]);
            StartSoundEffect(-1, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            StartSoundEffect(0x14E, 0, (BaseObject*)node, 0, 12000.0f, 5000.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        }
    }
}

// Recomputes the controller's current tuning values from pairs of start and end values (blended by
// a clamped quadratic of dt each): the two delay ranges, two further ranges, two single values and
// the two limits of active objects. When a limit rises while the old limit was reached, the next
// start (or attach) time is scheduled at once.
void UpdatePairControllerTuning(PairController* self, f32 dt)
{
    f32 t0;
    ClampedQuadratic::Get(t0, &self->blend.startDelay.q, dt);
    self->startDelayMin = (1.0f - t0) * self->blend.startDelay.value[0] + t0 * self->blend.startDelay.value[2];
    self->startDelayMax = (1.0f - t0) * self->blend.startDelay.value[1] + t0 * self->blend.startDelay.value[3];

    f32 t1;
    ClampedQuadratic::Get(t1, &self->blend.attachDelay.q, dt);
    self->attachDelayMin = (1.0f - t1) * self->blend.attachDelay.value[0] + t1 * self->blend.attachDelay.value[2];
    self->attachDelayMax = (1.0f - t1) * self->blend.attachDelay.value[1] + t1 * self->blend.attachDelay.value[3];

    f32 t2;
    ClampedQuadratic::Get(t2, &self->blend.speed.q, dt);
    self->blendedSpeed = (1.0f - t2) * self->blend.speed.value[0] + t2 * self->blend.speed.value[1];

    f32 t3;
    ClampedQuadratic::Get(t3, &self->blend.turn.q, dt);
    self->blendedTurn = (1.0f - t3) * self->blend.turn.value[0] + t3 * self->blend.turn.value[1];

    f32 t4;
    ClampedQuadratic::Get(t4, &self->blend.limit.q, dt);
    s32 n = (s32)((1.0f - t4) * self->blend.limit.value[0] + t4 * self->blend.limit.value[1]);
    if (self->outLimit < n && self->outCount == self->outLimit) {
        self->nextStartTime = g_gameClock.time + RandomFloatInRange(self->startDelayMin, self->startDelayMax);
    }
    self->outLimit = n;

    f32 t5;
    ClampedQuadratic::Get(t5, &self->blend.attachLimit.q, dt);
    n = (s32)((1.0f - t5) * self->blend.attachLimit.value[0] + t5 * self->blend.attachLimit.value[1]);
    if (self->attachLimit < n && self->attachCount == self->attachLimit) {
        self->nextAttachTime = g_gameClock.time + RandomFloatInRange(self->attachDelayMin, self->attachDelayMax);
    }
    self->attachLimit = n;
}

// Takes a finished hit target out of play: counts it as finished (and updates the controller's
// tuning to the finished fraction), returns it to the free list, re-pairs its partner with the
// nearest free object (state 3) or, if there is none, leaves it unpaired (state 2), turns it off,
// and, where the limit had been reached, schedules the next start time.
void RemoveFinishedHitTarget(PairController* self, HitTarget* obj)
{
    s32 n = self->finishedCount + 1;
    f32 x = (f32)self->spawnLimit;
    self->finishedCount = n;
    UpdatePairControllerTuning(self, (f32)n / x);
    if (obj->partner != 0) {
        RemoveFromList((ObjectList*)self->pairedFirsts, obj);
    } else {
        RemoveFromList((ObjectList*)self->waitingFirsts, obj);
    }
    AppendToList((ObjectList*)self->spareFirsts, obj);
    if (obj->partner != 0) {
        if (PairWithNearestFreeObject(self, obj->partner) != 0) {
            SetPairedState((PairedObject*)obj->partner, 3);
        } else {
            ((HitTarget*)obj->partner)->partner = 0;
            SetPairedState((PairedObject*)obj->partner, 2);
        }
    }
    obj->partner = 0;
    obj->desc->removeFromParent(obj);
    if (self->outCount == self->outLimit) {
        f32 t = RandomFloatInRange(self->startDelayMin, self->startDelayMax);
        self->nextStartTime = g_gameClock.time + t;
    }
    self->outCount = self->outCount - 1;
}

// Moves the paired object's attachment back from the used list to the free list, sets its state to
// 0 and clears the field.
void ReleasePairedAttachment(PairController* self, PairedObject* obj)
{
    RemoveFromList((ObjectList*)self->usedAttachments, obj->attachment);
    AppendToList((ObjectList*)self->freeAttachments, obj->attachment);
    SetSoundStateObjectState(obj->attachment, 0);
    obj->attachment = 0;
}

// Makes the paired object the parent of its partner, stops the partner's velocity and spin, fixes
// its anchors and plays sound 0x151.
void AttachPairedPartner(void* controller, void* paired)
{
    PairedObject* pairedObject = (PairedObject*)paired;
    ((Collider*)pairedObject->partner)->desc->reparent((Collider*)pairedObject->partner, (BaseObject*)paired);
    pairedObject = (PairedObject*)paired;
    ((Collider*)pairedObject->partner)->desc02()->setVelocity((Collider*)pairedObject->partner, (Vec4*)&g_zeroVector);
    pairedObject = (PairedObject*)paired;
    ((Collider*)pairedObject->partner)->desc02()->setSpin((Collider*)pairedObject->partner, (Vec4*)&g_zeroVector);
    SetColliderAnchors((Collider*)((PairedObject*)paired)->partner, 3, 0, 3, 0);
    StartSoundEffect(0x151, (PlayingSound**)0, 0, (Vec4*)0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
}

// Releases the partner from its parent, stops its velocity and spin and lets it move only along z
// again.
void DetachPairedPartner(PairController* controller, PairedObject* paired)
{
    Collider* partner = (Collider*)paired->partner;

    (void)controller;
    partner->desc->reparent(partner, 0);
    partner->desc02()->setVelocity(partner, (Vec4*)&g_zeroVector);
    partner->desc02()->setSpin(partner, (Vec4*)&g_zeroVector);
    SetColliderAnchors(partner, 2, (Vec4*)&g_unitZVector, 3, 0);
}

// Sets the paired object's attachment to state 1; SetPairedState calls it on the transition from
// state 5 to 6.
void ActivatePairedAttachment(void* controller, PairedObject* paired)
{
    SetSoundStateObjectState(paired->attachment, 1);
}

// Ends a pairing: counts the transition, returns the partner to its free list (spareFirsts), the object
// to spareSeconds and the attachment node to freeAttachments (and turns the node's state to 0), turns both
// objects off, clears the links and, where a limit had been reached, schedules the next start and
// attach times. Plays sound 0x51.
void FinishPairedObjectTransition(PairController* self, PairedObject* obj)
{
    self->transitionCount = self->transitionCount + 1;
    RemoveFromList((ObjectList*)self->pairedFirsts, obj->partner);
    AppendToList((ObjectList*)self->spareFirsts, obj->partner);
    RemoveFromList((ObjectList*)self->activeSeconds, obj);
    AppendToList((ObjectList*)self->spareSeconds, obj);
    RemoveFromList((ObjectList*)self->usedAttachments, obj->attachment);
    AppendToList((ObjectList*)self->freeAttachments, obj->attachment);
    {
        PairedObject* p = (PairedObject*)obj->partner;
        p->desc->reparent(p, 0);
    }
    {
        PairedObject* q = (PairedObject*)obj->partner;
        q->desc->removeFromParent(q);
    }
    obj->desc->removeFromParent(obj);
    SetSoundStateObjectState(obj->attachment, 0);
    obj->attachment = 0;
    ((PairedObject*)obj->partner)->partner = 0;
    obj->partner = 0;
    if (self->outCount == self->outLimit) {
        f32 t = RandomFloatInRange(self->startDelayMin, self->startDelayMax);
        self->nextStartTime = g_gameClock.time + t;
    }
    self->outCount = self->outCount - 1;
    if (self->attachCount == self->attachLimit) {
        f32 t2 = RandomFloatInRange(self->attachDelayMin, self->attachDelayMax);
        self->nextAttachTime = g_gameClock.time + t2;
    }
    self->attachCount = self->attachCount - 1;
    StartSoundEffect(0x51, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
}

// Takes a paired object out of play: back to the spareSeconds (and its attachment node to freeAttachments and
// state 0), its partner detached and returned to the free list (re-paired with the nearest waiting
// object if there is one), the links cleared, the object turned off, and, where the attach limit
// had been reached, the next attach time scheduled.
void RemovePairedObject(PairController* self, PairedObject* obj)
{
    RemoveFromList((ObjectList*)self->activeSeconds, obj);
    AppendToList((ObjectList*)self->spareSeconds, obj);
    if (obj->attachment != 0) {
        RemoveFromList((ObjectList*)self->usedAttachments, obj->attachment);
        AppendToList((ObjectList*)self->freeAttachments, obj->attachment);
        SetSoundStateObjectState(obj->attachment, 0);
    }
    PairedObject* child = (PairedObject*)obj->partner;
    if (child != 0) {
        if (child->parent == obj) {
            DetachPairedPartner(self, obj);
        }
        RemoveFromList((ObjectList*)self->pairedFirsts, child);
        AppendToList((ObjectList*)self->waitingFirsts, child);
        if (PairWithNearestWaitingObject(self, child) == 0) {
            child->partner = 0;
        }
    }
    obj->attachment = 0;
    obj->partner = 0;
    obj->desc->removeFromParent(obj);
    if (self->attachCount == self->attachLimit) {
        f32 r = RandomFloatInRange(self->attachDelayMin, self->attachDelayMax);
        self->nextAttachTime = g_gameClock.time + r;
    }
    self->attachCount = self->attachCount - 1;
}

// Pairs the object with the nearest (in xy) object of the free list waitingFirsts: both become partners
// and the found one moves to pairedFirsts. Gives 1, or 0 if the list is empty.
s32 PairWithNearestFreeObject(void* self, void* child)
{
    ListFrame frame;
    PairController* c = (PairController*)self;
    PairedObject* o = (PairedObject*)child;
    if (IsListEmpty((ObjectList*)c->waitingFirsts) != 0) {
        return 0;
    }
    f32 best = 3.4028234663852886e+38f;
    PairedObject* found;
    for (PairedObject* p = c->waitingFirstsHead; p != 0; p = p->nextFree) {
        u128 d = Vu0::Sub(Vu0::Q(p->worldPos), Vu0::Q(o->worldPos));
        f32 dist = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(d, d)));
        if (dist < best) {
            best = dist;
            found = p;
        }
    }
    o->partner = found;
    found->partner = o;
    RemoveFromList((ObjectList*)c->waitingFirsts, found);
    AppendToList((ObjectList*)c->pairedFirsts, found);
    return 1;
}

// Pairs obj with node (each becomes the other's partner), moving node from the controller's waiting
// list to its paired list; whoever either had as a partner before is unpaired and looks for a new
// one.
void LinkPairedObjects(u8* self, PairedObject* obj, PairedObject* node)
{
    PairedObject* cur = (PairedObject*)obj->partner;
    if (cur != 0 && cur == node) {
        return;
    }
    PairedObject* previous = (PairedObject*)node->partner;
    obj->partner = node;
    node->partner = obj;
    if (previous == 0) {
        RemoveFromList((ObjectList*)(self + 0x368), node);
        AppendToList((ObjectList*)(self + 0x35C), node);
    }
    if (cur != 0) {
        RemoveFromList((ObjectList*)(self + 0x35C), cur);
        AppendToList((ObjectList*)(self + 0x368), cur);
        cur->partner = 0;
        PairWithNearestWaitingObject(self, cur);
    }
    if (previous != 0) {
        previous->partner = 0;
        SetPairedState(previous, 2);
        if (PairWithNearestFreeObject(self, previous) != 0) {
            SetPairedState(previous, 3);
        }
    }
}

// Pairs the object with the nearest (in xy) attached object that has no partner and is in state 2:
// both become partners, the object moves to pairedFirsts, and the other is put in state 3. Gives 1, or 0
// if there is none.
s32 PairWithNearestWaitingObject(void* self, void* child)
{
    ListFrame frame;
    PairController* c = (PairController*)self;
    PairedObject* o = (PairedObject*)child;
    f32 best = 3.4028234663852886e+38f;
    PairedObject* found = 0;
    for (PairedObject* p = c->activeSecondsHead; p != 0; p = p->nextActive) {
        if (p->partner == 0 && p->state == 2) {
            u128 d = Vu0::Sub(Vu0::Q(o->worldPos), Vu0::Q(p->worldPos));
            f32 dist = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(d, d)));
            if (dist < best) {
                best = dist;
                found = p;
            }
        }
    }
    if (found == 0) {
        return 0;
    }
    o->partner = found;
    found->partner = o;
    RemoveFromList((ObjectList*)c->waitingFirsts, o);
    AppendToList((ObjectList*)c->pairedFirsts, o);
    SetPairedState(found, 3);
    return 1;
}

// Takes the object of the controller's free list nearest (in x and y) to the paired object, moves
// it to the used list and stores it as the paired object's attachment; 0 when the free list is
// empty.
s32 AssignNearestListedObjectToPair(PairController* self, PairedObject* obj)
{
    ListFrame frame;
    if (IsListEmpty((ObjectList*)self->freeAttachments) != 0) {
        return 0;
    }
    f32 best = 3.4028234663852886e+38f;
    SoundStateObject* found = 0;
    for (SoundStateObject* p = self->freeAttachmentsHead; p != 0; p = p->listNext) {
        u128 d = Vu0::Sub(Vu0::Q(p->worldPos), Vu0::Q(obj->worldPos));
        f32 dist = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(d, d)));
        if (dist < best) {
            best = dist;
            found = p;
        }
    }
    RemoveFromList((ObjectList*)self->freeAttachments, found);
    AppendToList((ObjectList*)self->usedAttachments, found);
    obj->attachment = found;
    return 1;
}

// Gives the paired object a random offset in the plane (random angle, radius up to the
// controller's) and scales its +0x574 value by the controller's.
void RandomizePairedObjectOffset(PairController* self, PairedObject* b)
{
    f32 r0 = RandomFloatInRange(0.0f, 6.2831855f);
    f32 r1 = RandomFloatInRange(0.0f, self->offsetRadius);
    ComputePolarOffset((Vec3*)&b->steerTarget, r0, r1, 0.0f);
    b->steerTarget.y = b->steerTarget.y * self->yScale;
}

// Address of the controller's current pose record (0xC0 bytes each, from +0x3E0).
void* GetPairControllerPose(void* self)
{
    PairController* obj = (PairController*)self;
    return (u8*)self + (obj->poseIndex * 0xC0 + 0x3E0);
}

// Slot 0 of the paired object: collider init, state -1, offset wait times of 1.0 and 2.5 and its
// anchors.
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

// Slot 16 of the paired object: starts the placed object, sets state 0 and calls its slot 3.
void StartPairedObject(PairedObject* self)
{
    StartPlacedObject(self);
    SetPairedState(self, 0);
    self->desc->removeFromParent(self);
}

// The distance from b to a on the ground (their x and y).
static inline f32 GroundDistance(u128 a, u128 b)
{
    u128 d = Vu0::Sub(a, b);
    return Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(d, d)));
}

// Each frame: the state the object should be in, then where it steers in it.
void UpdatePairedObject(PairedObject* self, f32 dt)
{
    Vec4 v;
    UpdateCollider(self, dt);
    s32 s;
    for (;;) {
        s = ChoosePairedObjectState(self);
        if (s == self->state) {
            break;
        }
        SetPairedState(self, s);
    }
    switch (s) {
    // Free: heading for its attachment's anchor
    case 1:
        ConvertPositionToWorld((BaseObject*)self->attachment->anchorChild, &v);
        SteerPairedObjectWithinArea(self, &v, 0);
        break;
    // Unpaired: wander between random offsets
    case 2: {
        if (self->nextOffsetTime < g_gameClock.time || GroundDistance(Vu0::Q(self->worldPos), Vu0::Q(self->steerTarget)) < 50.0f) {
            RandomizePairedObjectOffset((PairController*)self->controller, self);
            self->nextOffsetTime = g_gameClock.time + RandomFloatInRange(self->offsetWaitMin, self->offsetWaitMax);
        }
        SteerPairedObjectWithinArea(self, &self->steerTarget, 0);
        break;
    }
    // Paired: go to the partner
    case 3:
        SteerPairedObjectWithinArea(self, &((PlacedObject*)self->partner)->worldPos, 0);
        break;
    // Back to the attachment's anchor, then onto the attachment, both reversing
    case 5:
        ConvertPositionToWorld((BaseObject*)self->attachment->anchorChild, &v);
        SteerPairedObjectWithinArea(self, &v, 1);
        break;
    case 6:
        SteerPairedObjectWithinArea(self, &self->attachment->worldPos, 1);
        break;
    // Every other state holds still
    case 0:
    case 4:
    case 7:
    case 8:
    case 9:
    case 10:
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
    f32 w = turn / g_gameClock.dt;
    f32 lo = -self->maxTurn;
    if (w < lo) {
        w = lo;
    } else if (self->maxTurn < w) {
        w = self->maxTurn;
    }
    SetPlacedObjectSpinFromFloats(self, 0.0f, 0.0f, w);
}

// The state the paired object should be in: free (1) until it reaches its attachment and a
// free partner takes it (3) or none (2); while paired (2, 3) until a hit target child links
// it (4); then back to an attachment (5) and close in on it (6, then 0); 9 ends in 10.
s32 ChoosePairedObjectState(PairedObject* self)
{
    Vec4 v;
    s32 s = self->state;
    switch (s) {
    case 1: {
        void* h = FindHitTargetChild(self);
        if (h != 0) {
            LinkPairedObjects((u8*)self->controller, self, (PairedObject*)h);
            s = 4;
            break;
        }
        ConvertPositionToWorld((BaseObject*)self->attachment->anchorChild, &v);
        if (GroundDistance(Vu0::Q(v), Vu0::Q(self->worldPos)) < 10.0f) {
            s = 2;
            if (PairWithNearestFreeObject(self->controller, self) != 0) {
                s = 3;
            }
        }
        break;
    }
    case 2:
    case 3: {
        void* h = FindHitTargetChild(self);
        if (h != 0) {
            LinkPairedObjects((u8*)self->controller, self, (PairedObject*)h);
            s = 4;
        }
        break;
    }
    case 4: {
        AnimationPlayer* p = (AnimationPlayer*)self->activeHandle;
        if (p != 0 && p->time < ((Animation*)self->attachAnimation)->length) {
            s = 4;
            break;
        }
        if (AssignNearestListedObjectToPair((PairController*)self->controller, self) != 0) {
            s = 5;
        } else {
            s = 2;
        }
        break;
    }
    case 5:
        ConvertPositionToWorld((BaseObject*)self->attachment->anchorChild, &v);
        if (GroundDistance(Vu0::Q(self->worldPos), Vu0::Q(v)) < 10.0f) {
            s = 6;
        }
        break;
    case 6:
        if (GroundDistance(Vu0::Q(self->worldPos), Vu0::Q(self->attachment->worldPos)) < 10.0f) {
            s = 0;
        }
        break;
    case 0:
    case 7:
    case 8:
    case 10:
        break;
    case 9:
        s = 10;
        break;
    }
    return s;
}

// Switches the paired object's state: stops its animation player and state walker, runs the old
// state's exit action (release the attachment from 1, activate it from 5 to 6, finish the
// transition from 6 to 0, remove from 9), then starts what the new state needs: an animation (roam,
// attach, paired or remove, with the partner bound by key 0x2A0) or the state graph of 7 or 8.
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
    case 1:
        ReleasePairedAttachment((PairController*)self->controller, self);
        break;
    case 5:
        if (mode == 6) ActivatePairedAttachment(self->controller, self);
        break;
    case 6:
        if (mode == 0) FinishPairedObjectTransition((PairController*)self->controller, self);
        break;
    case 9:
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
    case 0: case 10:
        break;
    case 1: case 2: case 3:
        animation = self->roamAnimation;
        break;
    case 4:
        AttachPairedPartner(self->controller, self);
        binding->key = 0x2A0; binding->object = self->partner; binding++;
        animation = self->attachAnimation;
        break;
    case 5: case 6:
        binding->key = 0x2A0; binding->object = self->partner; binding++;
        animation = self->pairedAnimation;
        break;
    case 7:
        stateGraph = self->graphState7;
        break;
    case 8:
        stateGraph = self->graphState8;
        break;
    case 9:
        animation = self->removeAnimation;
        break;
    }
    if (animation) CreateAnimationPlayer((Animation*)animation, self, binding - buf, buf, 1, (AnimationPlayer**)&self->activeHandle, 0.0f, 1.0f);
    if (stateGraph) self->soundHandle = CreateStateWalker((StateGraph*)stateGraph, self, -1, 1);
}

// Handles a hit event (flag 0x20) on a paired object: from most states it goes to state 9
// (removal), from state 6 it takes its partner target to state 9 as well. When it has reached state
// 9 it sends its notify record a message (kind 6, with the hit's vectors, 3000 above in z) and
// plays sound 0x37. Gives whether the event had any flags.
s32 HandlePairedHit(PairedObject* o, ObjectEvent* ev)
{
    if (ev->eventFlags & OBJECT_EVENT_FLAG_DAMAGE) {
        switch (o->state) {
        case 1: case 2: case 3: case 4: case 5: case 7: case 8:
            SetPairedState(o, 9);
            break;
        case 6: {
            HitTarget* c = (HitTarget*)o->partner;
            SetPairedState(o, 9);
            if (c) SetHitTargetState(c, 9);
            break;
        }
        }
        if (o->state == 9) {
            HitTarget* t = (HitTarget*)o->notifyRecord;
            if (t) {
                SlotMessage m;
                m.kind = 6;
                m.va = ev->velocity;
                m.vb = ev->pos;
                m.va.z += 3000.0f;
                t->desc->receiveMessage(t, &m);
            }
            StartSoundEffect(0x37, 0, 0, &ev->pos, 12000.0f, 8000.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        }
    }
    return ev->eventFlags != 0;
}

// Returns the first object among the collider's contacts, with data, that is a hit target (kind
// 0x43); 0 if none.
void* FindHitTargetChild(Collider* self)
{
    ContactRow03* cur = self->contacts->head;
    while (cur) {
        if (cur->head != 0 && IsObjectOfKind(cur->other, 0x43) != 0)
            return cur->other;
        cur = cur->next;
    }
    return 0;
}

// Slot 0 of the hit target: collider init, anchors, state -1, a hit limit of 8, recover delay 1.0
// and hit interval 0.2, with its scale polynomial reset to 1.
void InitHitTarget(HitTarget* self)
{
    s32* z;
    InitCollider(self);
    SetColliderAnchors(self, 2, (Vec4*)&g_unitZVector, 3, 0);
    f32 one = 1.0f;
    f32 pt2 = 0.2f;
    z = (s32*)&self->scalePoly;
self->recoverDelay = one;
self->scalePoly.x = one;
self->hitLimit = 8;
self->state = -1;
self->hitInterval = pt2;
z[1]=0;z[2]=0;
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

// Slot 16 of the hit target: starts the placed object, resolves its link, copies the pair of values
// from its scaled object, creates its sound walker, sets state 0 and calls its slot 3.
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
    SetHitTargetState(self, 0);
    self->desc->removeFromParent(self);
}

// Per-frame update of the hit target: after the base update it steps its state until
// ChooseHitTargetState agrees, then drives the effect spawner of its scaled object from the upward
// speed: stopped while the object is not falling, otherwise its interval range scaled by a clamped
// quadratic of the speed.
void UpdateHitTarget(HitTarget* self, f32 dt)
{
    UpdateCollider(self, dt);
    s32 n;
    while ((n = ChooseHitTargetState(self)) != self->state) {
        SetHitTargetState(self, n);
    }
    if (self->scaledObject != 0) {
        f32 t = -self->velocity.z;
        if (9.99999975e-05f < t) {
            SetEffectSpawnerInactive(self->scaledObject);
            TimePolynomial* v = &self->scalePoly;
            f32 p = v->x + t * (v->y + t * v->z);
            f32 lo = g_unitRange.lo;
            f32 hi = g_unitRange.hi;
            f32 x;
            if (p < lo) {
                x = lo;
            } else if (hi < p) {
                x = hi;
            } else {
                x = p;
            }
            f32 a = self->spawnerIntervalMin * x;
            f32 b = self->spawnerIntervalMax * x;
            EffectSpawner* o = self->scaledObject;
            o->delayMin = a;
            o->delayMax = b;
        } else {
            SetEffectSpawnerActiveForever(self->scaledObject);
        }
    }
}

// Slot 0x80 of the hit target: steps the collider and, without a parent, turns it toward its
// upright rotation with the hit target's turn ramp.
void StepHitTarget(HitTarget* self, f32 dt)
{
    StepCollider(self, dt);
    if (self->parent == 0) {
        u8 buf[0x30];
        RotateMatrixUpright(&self->worldRot, 0, (Mat3*)buf);
        TurnColliderTowardRotation(self, g_frameDt, (Mat3*)buf, g_hitTargetTurnRamp);
    }
}

// Slot 0x100 of the hit target: scales the contact's bounce by 0.6.
void ComputeHitTargetContactValue(HitTarget* self, BodyContact* obj)
{
    obj->bounce = obj->bounce * 0.6f;
}

// Handles a hit event on a hit target: if the event has flag 0x10, the target has no parent, is not
// in state 9 and its hit interval has passed, it steps to the next state; at the hit limit it goes
// to state 9, sends its notify record a message (kind 6, with the hit's vectors, 1000 above in z)
// and plays sound 0x23, otherwise it plays sound 0x14F. Gives whether the event had any flags.
s32 ApplyHitTargetHit(HitTarget* self, ObjectEvent* ev)
{
    s32 st;

    if ((ev->eventFlags & OBJECT_EVENT_FLAG_STRIKE) == 0) {
        goto done;
    }
    if (self->parent != 0) {
        goto done;
    }
    st = self->state;
    if (st == 9) {
        goto done;
    }
    if (g_gameClock.time < self->stateTime + self->hitInterval) {
        goto done;
    }
    st += 1;
    if (st >= self->hitLimit) {
        SetHitTargetState(self, 9);
        void* obj = self->notifyRecord;
        if (obj != 0) {
            SlotMessage msg;
            msg.va = ev->velocity;
            f32 f = msg.va.z + 1000.0f;
            msg.kind = 6;
            msg.vb = ev->pos;
            msg.va.z = f;
            ((BaseObject*)obj)->desc->receiveMessage((BaseObject*)obj, &msg);
        }
        StartSoundEffect(0x23, 0, 0, &ev->pos, 12000.0f, 8000.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    } else {
        SetHitTargetState(self, st);
        StartSoundEffect(0x14F, 0, 0, &ev->pos, 12000.0f, 8000.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    }
done:
    return ev->eventFlags != 0;
}

// Next state of a hit target: one lower once the recover delay has passed since the last change,
// and 0 from state 9.
s32 ChooseHitTargetState(HitTarget* self)
{
    s32 v = self->state;
    if (v > 0) {
        if (v >= 9) {
            if (v == 9) {
                goto zero;
            }
            goto end;
        }
        f32 t = g_gameClock.time - self->stateTime;
        if (self->recoverDelay < t) {
            v -= 1;
        }
        goto end;
    }
    goto end;
zero:
    v = 0;
end:
    return v;
}

// Changes a hit target's state: stamps the clock, tells the controller when it leaves state 9 and
// moves its sound walker to the sound of the new state (jumping straight there for the first
// state).
void SetHitTargetState(HitTarget* self, s32 value)
{
    s32 old = self->state;
    if (value == old) {
        return;
    }
    if (old == 9) {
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

// Slot 0 of the sound-state object: collider init and state -1.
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

// Slot 16 of the sound-state object: starts the placed object, creates its sound walker, finds its
// first child of kind 0x7E and sets state 0.
void StartSoundStateObject(SoundStateObject* self)
{
    ListFrame frame;
    StartPlacedObject(self);
    if (self->soundId != 0) {
        self->soundHandle = (void*)CreateStateWalker((StateGraph*)self->soundId, self, -1, 1);
    }
    BaseObject* n = (BaseObject*)self->children.head;
    while (n != 0) {
        if (IsObjectOfKind(n, 0x7E) != 0) {
            self->anchorChild = n;
            break;
        }
        n = n->next;
    }
    SetSoundStateObjectState(self, 0);
}

// Slot 17 of the sound-state object: updates the collider, then changes state until the chosen
// state equals the current one.
void UpdateSoundStateObject(SoundStateObject* self, f32 dt)
{
    UpdateCollider(self, dt);
    s32 v;
    while ((v = GetSoundStateObjectState(self)) != self->state) {
        SetSoundStateObjectState(self, v);
    }
}

// The state a sound-state object should be in: its own (only the controller changes it).
s32 GetSoundStateObjectState(SoundStateObject* p) { return p->state; }

// Changes a sound-state object's state, stamps the clock and moves its sound walker to the sound of
// the new state (jumping straight there for the first state).
void SetSoundStateObjectState(SoundStateObject* self, s32 idx)
{
    s32 old = self->state;
    if (old == idx) return;
    self->state = idx;
    void* child = self->soundHandle;
    f32 d = g_gameClock.time;
    self->stateTime = d;
    if (child == 0) return;
    s32 v = g_soundStateSoundIds[idx];
    if (old == -1) TeleportStateWalker((StateWalker*)child, v);
    else SetStateWalkerTarget((StateWalker*)child, v);
}

// Slot 0 of the object creator: collider init, state -1 and its anchors.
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

// Slot 16 of the object creator: starts the placed object, then either calls its slot 3 or, when it
// creates an object, finds that object and sets state 0.
void StartObjectCreator(ObjectCreator* self)
{
    StartPlacedObject(self);
    if (self->createsObject == 0) {
        self->desc->removeFromParent(self);
        return;
    }
    self->created = FindFirstObjectByIdGathered(self->world, 0x101, 0x59, self->children.head);
    SetObjectCreatorState(self, 0);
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

// Per-frame update of the creator: after the base update it steps its state until it agrees with
// ChooseObjectCreatorState; in state 2 it flies the created object toward the point of the object
// it creates for, at a speed taken from a ramp (limit 3000) and turned to face it.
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
    if (v == 2) {
        PairController* anchor = (PairController*)self->createsObject;
        SetDirectionOr(dir, Vu0::Sub(Vu0::Q(((PlacedObject*)anchor->watchedObject)->worldPos), Vu0::Q(((PlacedObject*)self->created)->worldPos)), g_unitXVector);
        f32 len = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(((PlacedObject*)self->created)->velocity)));
        ramp.Set(3000.0f, 0.0f, 0.2f);
        f32 speed = ApproachValueWithRamp(len, 3000.0f, g_frameDt, &ramp, 0);
        Vu0::Q(vel) = Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(speed));
        PlacedObject* o = (PlacedObject*)self->created;
        o->desc02()->setVelocity(o, &vel);
        Mat3 basis;
        BuildBasisFromX(&dir, &basis);
        ((PlacedObject*)self->created)->desc02()->setRotation((PlacedObject*)self->created, &basis);
    }
}

// Switches the creator's state (nothing if unchanged): stops its animation player; state 1 starts
// its start animation and sends its notify record a message (kind 4, with its position); state 2
// calls method 0x15 and 0x2F on the created object.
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
        case 1: {
            void* notifyRecord = self->notifyRecord;
            animation = self->startAnimation;
            if (notifyRecord != 0) {
                SlotMessage buf;
                buf.kind = 4;
                buf.qb = *(Quad16*)&self->worldPos;
                ((BaseObject*)notifyRecord)->desc->receiveMessage((BaseObject*)notifyRecord, &buf);
            }
            break;
        }
        case 2: {
            void* created = self->created;
            ((PlacedObject*)created)->desc->reparent((PlacedObject*)created, 0);
            created = self->created;
            ((PlacedObject*)created)->desc02()->setState((PlacedObject*)created, 1);
            break;
        }
        }
        if (animation != 0) CreateAnimationPlayerWithoutPresetTargets((Animation*)animation, self, 0.0f, 1.0f, 0, (AnimationPlayer**)&self->activeHandle);
    }
}

// Next state of the object creator: 1 becomes 2 when its handle's animation has ended; bit 1 of the
// current entry's flags then gives 3 from states 1 and 2.
s32 ChooseObjectCreatorState(ObjectCreator* self)
{
    s32 mode = self->state;
    s32 r = mode;
    AnimationPlayer* p;
    s32* g;
    s32 bits;
    if (mode == 1) {
        goto acc;
    }
    if (mode < 2) {
        goto out;
    }
    if (mode == 2) {
        goto flags;
    }
    goto out;
acc:
    p = (AnimationPlayer*)self->activeHandle;
    if (p == 0) {
        goto two;
    }
    if (!(p->anim->length <= p->time)) {
        goto flags;
    }
two:
    r = 2;
flags:
    g = *(s32**)&g_currentLevel;
    bits = *g;
    r = (bits & 2) ? 3 : r;
out:
    return r;
}

// Selects the pad port and slot to play on; goes to state 1 when idle and to state 3 otherwise.
void RequestPadPattern(PadPatternPlayer* self, s32 port, s32 slot)
{
    if (self->state == 0) {
        SetPadPatternState(self, 1);
    } else {
        SetPadPatternState(self, 3);
    }
    self->port = port;
    self->slot = slot;
}

// Steps the vibration pattern player once per frame: in state 2 it counts down the step and total
// times and, at the end of a step, goes on to the next one (wrapping) and sends its two actuator
// bytes to the pad; when the total time is used up it goes to state 3. In states 3 and 4 it stops
// the output while the step time lasts, then changes state (to 1 from state 3).
void UpdatePadPattern(PadPatternPlayer* s)
{
    f32 dt = g_gameClock.step;
    switch (s->state) {
    case 2:
        if (g_gameClock.running != 0 && s->timeLeft > 0.0f) {
            s->stepTime -= dt;
            if (s->stepTime <= 0.0f) {
                s->step++;
                if (s->step >= s->pattern->count) {
                    s->step = 0;
                }
                u8 bytes[2];
                bytes[0] = s->pattern->steps[s->step].bytes[0];
                bytes[1] = s->pattern->steps[s->step].bytes[1];
                SetPadActuatorBytes(s->port, s->slot, bytes);
                s->stepTime = s->pattern->steps[s->step].delay;
            }
            s->timeLeft -= dt;
        } else {
            SetPadPatternState(s, 3);
        }
        break;
    case 3:
    case 4:
        if (s->stepTime > 0.0f) {
            StopPadPatternOutput(s);
            s->stepTime -= dt;
        } else {
            SetPadPatternState(s, s->state == 3);
        }
        break;
    }
}

// Starts pad pattern number index of the global pattern table.
void StartPadPatternFromTable(PadPatternPlayer* self, s32 index, f32 time)
{
    StartPadPattern(self, &g_padPatterns[index], time);
}

// Starts a pad pattern when the player is not idle-off, the pattern has steps and pad patterns are
// enabled: stores the pattern and its first delay and enters state 2.
void StartPadPattern(PadPatternPlayer* self, PadPattern* p, f32 f)
{
    if (self->state != 0 && p->count > 0) {
        if (IsPadPatternEnabled(g_saveData) != 0) {
            self->timeLeft = f;
            self->pattern = p;
            self->step = 0;
            f32 x = p->steps[0].delay;
            self->state = -1;
            self->stepTime = x;
            SetPadPatternState(self, 2);
        }
    }
}

// State change of a pad pattern player: state 2 sends the first step's two bytes to the pad, states
// 3 and 4 stop the pad output and set the step time to four frame steps; stores the state.
void SetPadPatternState(PadPatternPlayer* self, s32 state)
{
    u8 bytes[2];
    if (state == self->state) return;
    switch (state) {
    case 2:
        bytes[0] = self->pattern->steps[0].bytes[0];
        bytes[1] = self->pattern->steps[0].bytes[1];
        SetPadActuatorBytes(self->port, self->slot, bytes);
        self->state = state;
        return;
    case 3:
    case 4:
        StopPadPatternOutput(self);
        self->stepTime = g_frameStep * 4.0f;
        break;
    case 0:
    case 1:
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

// Sets the pad pattern setting to 1 (follow the option flag) when it is still unset.
void InitPadPatternSetting(void)
{
    if (g_padPatternSetting == 0) {
        g_padPatternSetting = 1;
    }
}

// Writes the pad pattern setting into bit 5 of the option flags: 2 clears it, 3 sets it.
void ApplyPadPatternSetting(GameProgress* ctx)
{
    s32 v = g_padPatternSetting;
    if (v == 2) {
        goto clear;
    }
    if (v < 3) {
        return;
    }
    if (v == 3) {
        goto set;
    }
    return;
clear:
    ctx->optionFlags &= 0xFFFFFFDF;
    return;
set:
    ctx->optionFlags |= 0x20;
}

// Whether pad patterns are on: setting 2 is always on, 0 and 3 off, 1 follows the inverse of bit 5
// of the option flags.
s32 IsPadPatternEnabled(GameProgress* ctx)
{
    s32 v = g_padPatternSetting;
    if (v == 1) {
        goto tail;
    }
    if (v < 2) {
        if (v == 0) {
            goto zero;
        }
        goto tail;
    }
    if (v == 2) {
        goto one;
    }
    if (v == 3) {
        goto zero;
    }
    goto tail;
one:
    return 1;
zero:
    return 0;
tail:
    return ((ctx->optionFlags >> 5) ^ 1) & 1;
}

// Applies the pad pattern setting to bit 5 of the option flags (1 toggles, 2 sets, 3 clears) and
// then records which way the bit is now (3 set, 2 clear).
void TogglePadPatternSetting(GameProgress* self)
{
    s32 g = g_padPatternSetting;
    switch (g) {
    case 1: self->optionFlags = self->optionFlags ^ 0x20; break;
    case 2: self->optionFlags = self->optionFlags | 0x20; break;
    case 3: self->optionFlags = self->optionFlags & 0xFFFFFFDF; break;
    }
    if (self->optionFlags & 0x20) {
        g_padPatternSetting = 3;
        return;
    }
    g_padPatternSetting = 2;
}
