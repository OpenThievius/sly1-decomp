// SPDX-License-Identifier: CC0-1.0
// From 0x1793C0 to 0x17B998: Clockwerk's fight: Sly's jetpack, the flying Clockwerk and his head. Its name
// is ours, after the jetpack, which holds most of its code.
#include "common.h"
#include "game_clock.h"
#include "hit_request.h"
#include "boss_stage.h"
#include "hit_kind.h"
#include "player_state.h"
#include "asm_functions.h"
#include "switched_collider.h"
#include "clockwerk_boss.h"
#include "clockwerk_head.h"
#include "globals.h"
#include "object_link.h"
#include "message_body.h"
#include "object_event.h"
#include "shapes.h"
#include "screen_element.h"
#include "placed_object.h"
#include "asm_func.h"
#include "vu0.h"
#include "pad_record.h"
#include "game_progress.h"
#include "attachment.h"
#include "animation.h"
#include "mul_rotation.h"
#include "memory_card.h"
#include "object_finder.h"
#include "functions/base_object.h"
#include "functions/blend_animation.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/game_progress.h"
#include "functions/matrix.h"
#include "functions/memory_card.h"
#include "functions/pad_input.h"
#include "functions/path_follower.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/screen_element.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/warp_menu.h"
#include "functions/world.h"
#include "functions/world_contacts.h"
#include "functions/anim_record.h"

// Classes 0x1B, 0x4A and 0x4B (Clockwerk's head). Its .rodata is SetJetpackMode's FLT_MAX literal
// at 0x24AFF4; its .data runs from 0x263AC0 to 0x263E34, in retail's order.

extern s32 g_displayMode;
extern s32 D_00270B54;
extern s32 D_002717CC;

void SetJetpackMode(Jetpack* self, s32 mode);
extern "C" f32 Cosine(f32 x);
void SetClockwerkBossMode(ClockwerkBoss* self, s32 mode);
void SetClockwerkBossLookEnabled(ClockwerkBoss* self, s32 flag);
void PlayClockwerkBossHitAnimation(ClockwerkBoss* self);
void SetClockwerkHeadState(ClockwerkHead* self, s32 state);

// The float UpdateClockwerkBoss reads as zero; the word after it is padding before the link table.
f32 g_clockwerkFourthBlendWeight = 0.0f;

ObjectLink g_jetpackLinks[26] = {
    { 0, 0x453, 0x688 },
    { 0, 0x454, 0x694 },
    { 0, 0x455, 0x6A0 },
    { 0, 0x456, 0x6AC },
    { 0, 0x457, 0x6B8 },
    { 0, 0x458, 0x6C4 },
    { 0, 0x459, 0x6C8 },
    { 0, 0x45A, 0x6CC },
    { 0, 0x44E, 0x654 },
    { 4, 0x50, 0x67C },
    { 4, 0x45, 0x680 },
    { 4, 0x44C, 0x6E4 },
    { 4, 0x44D, 0x6E8 },
    { 0, 0x162, 0x58C },
    { 0, 0x163, 0x590 },
    { 4, 0x160, 0x584 },
    { 32, 0x18D, 0x604 },
    { 4, 0x45B, 0x674 },
    { 4, 0x45C, 0x678 },
    { 4, 0x465, 0x66C },
    { 4, 0x466, 0x670 },
    { 4, 0x45D, 0x650 },
    { 5, 0x461, 0x65C },
    { 5, 0x45F, 0x660 },
    { 5, 0x45E, 0x664 },
    { 5, 0x460, 0x668 }
};
f32 D_00263C00[4] = { 0.0f, -600.0f, 0.0f, 0.0f };
f32 D_00263C10[4] = { 0.0f, -300.0f, 0.0f, 0.0f };

f32 g_jetpackAnchorPositionGain[4] = { 0.0f, 20.0f, 0.0f, 0.0f };
f32 g_jetpackAnchorVelocityGain[4] = { 0.0f, 10.0f, 0.0f, 0.0f };
f32 g_jetpackRotationGain[3] = { 25.0f, 0.0f, 0.5f };
f32 g_jetpackLeanSmoothing = 0.699999988f;
f32 g_jetpackButtonWindow[2] = { 0.150000006f, 0.0f };
f32 g_jetpackAimBoundsRamp[4] = { 1.5f, 0.0f, 0.75f, 0.0f };
f32 g_jetpackAimSpeedRamp[4] = { 20.0f, 0.0f, 0.100000001f, 0.0f };
f32 g_jetpackAimMargin[2] = { -1.0f, 1.0f };
f32 g_jetpackSteerRamp[4] = { 10.0f, 0.0f, 0.100000001f, 0.0f };
f32 g_jetpackSteerLimits[4] = { -1.0f, 1.0f, 0.0f, 0.0f };
f32 g_jetpackAimMapY[4] = { 0.0f, -750.0f, 0.0f, 0.0f };
f32 g_jetpackAimMapZ[4] = { 0.0f, -450.0f, 0.0f, 0.0f };
f32 g_jetpackSteerProgressCoefficients[4] = { 0.0f, 2.0f, -1.0f, 0.0f };
f32 g_jetpackPitchCoefficients[4] = { 0.0f, 0.5f, 0.0f, 0.0f };
f32 g_jetpackYawCoefficients[4] = { 0.0f, 0.300000012f, 0.0f, 0.0f };
f32 g_jetpackTiltCoefficients[4] = { 0.0f, 0.00100000005f, 0.0f, 0.0f };
f32 g_jetpackTiltLimits[2] = { 0.0f, 0.300000012f };
f32 g_jetpackPartRotationRamp[4] = { 30.0f, 0.0f, 0.5f, 0.0f };
f32 g_jetpackAimRotationRamp[6] = { 30.0f, 0.0f, 0.5f, 0.0f, 0.0f, 0.0f };

f32 g_jetpackHurtTintFadeCurve[4] = { 1.0f, 0.0f, -0.75f, 0.0f };
f32 g_jetpackHurtTintPulseCurve[6] = { 0.7f, 0.3f, 0.0f, 0.0f, 7e+02f, 6.5e+02f };

ObjectLink g_clockwerkBossLinks[13] = {
    { 0, 0x468, 0x584 },
    { 0, 0x469, 0x56C },
    { 0, 0x46A, 0x560 },
    { 0, 0x46B, 0x578 },
    { 0, 0x46C, 0x594 },
    { 0, 0x46D, 0x5A0 },
    { 0, 0x46E, 0x5AC },
    { 0, 0x46F, 0x5B8 },
    { 2, 0x470, 0x5C8 },
    { 2, 0x471, 0x5D4 },
    { 2, 0x472, 0x5E0 },
    { 2, 0x473, 0x5EC },
    { 2, 0x474, 0x5F8 }
};
f32 g_clockwerkBlendLookaheadTime = 0.5f;
f32 g_clockwerkFlyBlendSpeed = 1250.0f;
f32 g_clockwerkHoverBlendSpeedX = 750.0f;
f32 g_clockwerkHoverBlendSpeedY = 750.0f;

f32 g_clockwerkHeadEndingDelay = 3.0f;

ObjectLink g_clockwerkHeadLinks[3] = {
    { 0, 0x478, 0x55C },
    { 0, 0x479, 0x560 },
    { 0, 0x47A, 0x564 }
};
// size: s32, word load/store only
s32 g_clockwerkHeadStateRequest = 0;

s32 g_clockwerkHeadEndingStarted = 0;

// Initialiser of the jetpack: a switched collider with no mode yet (-1).
void InitJetpack(Jetpack* self)
{
    InitSwitchedCollider(self);
    self->mode = JETPACK_MODE_NONE;
}

// The object the link at 0x650 of a Jetpack resolves to: it keeps the frame object of the
// collider (0x660) at 0xE0 and, at 0xF0, a position in that frame (StartJetpack, UpdateJetpack).
struct JetpackAimMarker {
    u8 pad0[0xE0];
    void* frame;            // 0xE0
};
typedef char check_JetpackAimMarker[sizeof(JetpackAimMarker) == 0xE4 ? 1 : -1];

// Starts the jetpack: resolves its links, makes its follow objects and state
// walker, builds the five-weight blend animation (rest, minus and plus x and y) with the rest
// weight at 1, enters mode 2 and gives the aim reticle its icon (animation record
// 0x36A).
void StartJetpack(Jetpack* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, 0x1A, g_jetpackLinks);
    SetFollowObjects((PlacedObject*)self->follower, self->followTarget, self->followTarget);
    ((JetpackAimMarker*)self->aimMarker)->frame = self->aimFrame;
    self->stateWalker = CreateStateWalker((StateGraph*)self->stateGraph, self, -1, 0);
    BuildCombinedBlendAnimation(self, 0xC, 5, (u8*)&self->restWeight, 0, 0, 0, (BlendAnimation**)&self->leanBlend);
    self->restWeight = 1.0f;
    SetBlendItemWeights((BlendAnimationView*)self->leanBlend, 0xC, 5, &self->restWeight);
    SetJetpackMode(self, JETPACK_MODE_FLY);
    AimReticle* base = &g_spinningSpriteElement;
    ((F32P*)&base->alphaScale)->v = 0.0f;
    base->icon = FindAnimRecord(0x36A);
}

ASM_FUNC(func_001794E0);

// Per-frame forces of the jetpack: in modes 0 and 1 the ordinary collider step; in
// modes 2 and 3 it steers toward the anchor point (taken to the frame of its parent object), in
// mode 4 toward its own current position, and always turns toward its target rotation.
void StepJetpack(Jetpack* self, f32 dt)
{
    Vec4 anchor;
    Vec4 anchorVel;
    s32 mode = self->mode;
    if (mode < JETPACK_MODE_FLY) {
        goto single;
    }
    if (mode < JETPACK_MODE_FALL) {
        goto path2;
    }
    if (mode == JETPACK_MODE_FALL) {
        goto path3;
    }
single:
    StepCollider(self, dt);
    return;
path2:
    ComputeJetpackAnchor(self, &anchor, &anchorVel);
    anchorVel = g_zeroVector;
    TransformStateToAncestorFrame((PlacedObject*)self->anchorFrame, 0, &anchor, 0, &anchorVel, 0);
    goto tail;
path3:
    anchor = *(Vec4*)&self->pos;
    anchorVel = g_zeroVector;
tail:
    SteerColliderTowardPosition(self, &anchor, g_jetpackAnchorPositionGain, &anchorVel, g_jetpackAnchorVelocityGain, dt);
    TurnColliderTowardRotation(self, dt, &self->targetRot, g_jetpackRotationGain);
}

// Moves the collider, then calls slot 0x12 of its descriptor if it has one.
void MoveJetpack(Jetpack* self, f32 dt, s32 flag)
{
    MoveCollider(self, dt, 0);
    void (*fn)(BaseObject*) = self->desc->recomputeFrame;
    if (fn != 0) fn(self);
}

// value held within lo and hi.
static inline f32 ClampBetween(f32 value, f32 lo, f32 hi)
{
    if (value < lo) {
        return lo;
    }
    if (hi < value) {
        return hi;
    }
    return value;
}

// Per-frame update of the jetpack: when a release is pending it hands control back
// to the player; fades out the pulse after 2 s; shows or hides the spinning sprite by whether
// this is the active collider; and turns its motion relative to the parent into the weights of
// its five-way blend animation.
void UpdateJetpack(Jetpack* self, f32 dt)
{
    Vec4 frameMotion;
    Vec4 relVel;
    Vec4 aimLocal;
    f32 wx;
    f32 wy;
    UpdateSwitchedCollider(self, dt);
    // A pending release: Sly leaves the jetpack, falls, and takes a pit hit.
    if (self->fallReleasePending != 0) {
        self->fallReleasePending = 0;
        if (g_player != 0) {
            g_player->desc->addToParent(g_player);
            SetSwitchedColliderEnabled(g_player, 1);
            SetPlayerState(g_player, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
            g_player->desc02()->copyFrameFrom(g_player, (PlacedObject*)self->playerFrameObject);
            g_player->focusPoint = g_player->worldPos;
            ActivateSwitchedCollider(g_player);
            InitHitRequest((HitRequest*)&frameMotion, HIT_KIND_PIT, self);
            g_player->desc05()->applyHit(g_player, &frameMotion);
        }
        ((BaseObject*)self->playerFrameObject)->desc->removeFromParent((BaseObject*)self->playerFrameObject);
        self->colliderFlags = self->colliderFlags | (0x8000ULL << 27);
        ClearRootObjectStateBits(self->world, self, 7);
    }
    if (self->pulseActive != 0 && self->mode != JETPACK_MODE_CHARM_HIT) {
        if (g_gameTime - self->pulseFadeStart > 2.0f) {
            self->pulseActive = 0;
        }
    }
    // The aiming reticle shows while Sly flies the jetpack.
    if (self == GetActiveSwitchedCollider() && (g_padSelectFlags & 2) == 0) {
        g_spinningSpriteElement.vt->setMode(&g_spinningSpriteElement, 2);
    } else {
        g_spinningSpriteElement.vt->setMode(&g_spinningSpriteElement, 0);
    }
    // Lean the five-way blend by the motion relative to the anchor frame (smoothed, mirrored
    // when the aim frame lies behind).
    ComputeObjectMotionInFrame((PlacedObject*)self->anchorFrame, 0, &self->pos, &frameMotion, 0, 0, 0);
    Vu0::Q(relVel) = Vu0::Sub(Vu0::Q(self->velocity), Vu0::Q(frameMotion));
    TransformDirectionBetweenFrames(0, (PlacedObject*)self->anchorFrame, &relVel, &relVel);
    wx = relVel.y * -0.0016666667f;
    wy = relVel.z * -0.0033333334f;
    f32 smoothing = g_jetpackLeanSmoothing;
    f32 keep = 1.0f - smoothing;
    wx = smoothing * wx + keep * self->steerRateX;
    wy = smoothing * wy + keep * self->steerRateY;
    TransformPointBetweenFrames(0, (PlacedObject*)self->anchorFrame, &((PlacedObject*)self->aimFrame)->worldPos, &aimLocal);
    if (aimLocal.x < 0.0f) {
        wx = -wx;
    }
    f32 sum = __builtin_fabsf(wx) + __builtin_fabsf(wy);
    if (1.0f < sum) {
        wx = wx / sum;
        wy = wy / sum;
    }
    self->negXWeight = ClampBetween(-wx, 0.0f, 1.0f);
    self->posXWeight = ClampBetween(wx, 0.0f, 1.0f);
    self->negYWeight = ClampBetween(-wy, 0.0f, 1.0f);
    self->posYWeight = ClampBetween(wy, 0.0f, 1.0f);
    self->restWeight = 1.0f - self->negXWeight - self->posXWeight - self->negYWeight - self->posYWeight;
    SetBlendItemWeights((BlendAnimationView*)self->leanBlend, 0xC, 5, &self->restWeight);
}

// The three floats of a ramp profile ApproachValueWithRamp reads, copied whole.
struct RampProfile3 {
    f32 maxSpeed;
    f32 endSpeed;
    f32 rampTime;
};

// The product outer inner of two rotations into product: outer's rows loaded once, inner's rows
// each rotated by them, each result row stored to its vector local and then to product's row.
static inline void RotationProductInto(Mat3* product, const Mat3& outer, const Mat3& inner)
{
    Vu0::Vec row0 = Vu0::Vec::Of(outer.r[0]);
    Vu0::Vec row1 = Vu0::Vec::Of(outer.r[1]);
    Vu0::Vec row2 = Vu0::Vec::Of(outer.r[2]);
    Vec4 copy0;
    Vec4 copy1;
    Vec4 copy2;
    Vu0::Q(product->r[0]) = Vu0::Q(copy0) = Vu0::RotateRows(row0.q, row1.q, row2.q, Vu0::Q(inner.r[0]));
    Vu0::Q(product->r[1]) = Vu0::Q(copy1) = Vu0::RotateRows(row0.q, row1.q, row2.q, Vu0::Q(inner.r[1]));
    Vu0::Q(product->r[2]) = Vu0::Q(copy2) = Vu0::RotateRows(row0.q, row1.q, row2.q, Vu0::Q(inner.r[2]));
}

// The jetpack's pad control: the Lucky Charm's early end of a hit, Square's switch of the state
// walker's key, then while flying (or hit, or falling) the reticle's aim and the jetpack's lean
// from the stick, the turned parts pointed at the reticle. Every clamp returns its result
// (ClampBetween): the sum it is given is then a pseudo set once, which sched1's adjust_priority
// raises when it becomes ready, so the f700 sum is added before the bound's load and the bound
// takes the product's $f0 (docs/TOOLCHAIN.md, "sched1"). The function's insn count at GCSE sets
// the hash table, and with it the order of the address spill slots: the last `to` stored through
// Vu0::Q keeps it in retail's range.
void ControlJetpack(Jetpack* self, f32 dt, PadRecord* pad)
{
    Mat3 mats[2];
    s32 i;
    Mat3 aim;
    s32 key;
    f32 hiX;
    f32 loX;
    f32 hiY;
    f32 loY;

    if (self->mode == JETPACK_MODE_CHARM_HIT && HasLuckyCharm() != 0) {
        AnimationPlayer* src = self->modeAnimPlayer;
        if (src == 0 || src->speed == 0.0f) {
            self->desc05()->finishHit(self);
        } else {
            if (pad->flags & 0x40) {
                ClearPadPressedBits(pad, 0x40);
                self->buttonPressTime = g_gameTime;
            }
            if (self->pressArmed != 0 && g_gameTime - self->buttonPressTime < g_jetpackButtonWindow[0]) {
                self->desc05()->finishHit(self);
            }
        }
    }
    if (pad->buttons & 0x80) {
        GetStateWalkerCurrentKey((StateWalker*)self->stateWalker, &key);
        if (key >= 0x44F) {
            if (key < 0x451) {
                key = 0x451;
            } else if (key < 0x453) {
                key = 0x44F;
            }
        }
        SetStateWalkerTarget((StateWalker*)self->stateWalker, key);
    }
    switch (self->mode) {
    case JETPACK_MODE_FLY:
    case JETPACK_MODE_CHARM_HIT:
    case JETPACK_MODE_FALL: {
        // Move the reticle within a window about the aim target: the stick sets where it
        // heads while flying, the window's centre otherwise.
        Vec4 at;
        Vec4 pos;
        TransformPointBetweenFrames(0, (PlacedObject*)self->aimFrame, &self->aimTargetObject->worldPos, &at);
        f32 mapX = (at.y - g_jetpackAimMapY[0]) / g_jetpackAimMapY[1];
        f32 mapY = (at.z - g_jetpackAimMapZ[0]) / g_jetpackAimMapZ[1];
        ApproachValueWithRamp(self->aimX, mapX + g_jetpackAimMargin[1], 0.0f, (RampProfile*)g_jetpackAimBoundsRamp, &hiX);
        ApproachValueWithRamp(self->aimX, mapX + g_jetpackAimMargin[0], 0.0f, (RampProfile*)g_jetpackAimBoundsRamp, &loX);
        ApproachValueWithRamp(self->aimY, mapY + g_jetpackAimMargin[1], 0.0f, (RampProfile*)g_jetpackAimBoundsRamp, &hiY);
        ApproachValueWithRamp(self->aimY, mapY + g_jetpackAimMargin[0], 0.0f, (RampProfile*)g_jetpackAimBoundsRamp, &loY);
        f32 stickY = pad->stickY;
        if (g_saveData->optionFlags & 0x800) {
            stickY = -stickY;
        }
        f32 tx;
        f32 ty;
        if (self->mode == JETPACK_MODE_FLY) {
            tx = loX + (pad->stickX + 1.0f) * ((hiX - loX) * 0.5f);
            ty = loY + (stickY + 1.0f) * ((hiY - loY) * 0.5f);
        } else {
            tx = (loX + hiX) * 0.5f;
            ty = (loY + hiY) * 0.5f;
        }
        self->aimRateX = ApproachValueWithRamp(self->aimRateX, tx, dt, (RampProfile*)g_jetpackAimSpeedRamp, 0);
        self->aimRateY = ApproachValueWithRamp(self->aimRateY, ty, dt, (RampProfile*)g_jetpackAimSpeedRamp, 0);
        self->aimX = ClampBetween(self->aimX + dt * self->aimRateX, mapX + g_jetpackAimMargin[0], mapX + g_jetpackAimMargin[1]);
        f32 clampedY = ClampBetween(self->aimY + dt * self->aimRateY, mapY + g_jetpackAimMargin[0], mapY + g_jetpackAimMargin[1]);
        self->aimY = clampedY;
        f32 currentX = self->aimX;
        Vu0::Q(pos) = Vu0::FromFloats(at.x, g_jetpackAimMapY[0] + currentX * (g_jetpackAimMapY[1] + currentX * g_jetpackAimMapY[2]),
                                      g_jetpackAimMapZ[0] + clampedY * (g_jetpackAimMapZ[1] + clampedY * g_jetpackAimMapZ[2]));
        TransformPointBetweenFrames((PlacedObject*)self->aimFrame, 0, &pos, &pos);
        TransformPointBetweenFrames(0, (PlacedObject*)self->aimFrame, &pos, &((PlacedObject*)self->aimMarker)->rot.r[2]);
        ProjectPointToCamera(g_camera, &pos, g_spinningSpriteElement.aim);
        // The two turned parts point at the reticle.
        for (i = 0; i < 2; i++) {
            Vec4 dir;
            *(Vu0::Vec*)&dir = Vu0::Sub(Vu0::Vec::Of(pos), Vu0::Vec::Of(self->turnedParts[i]->worldPos));
            BuildBasisFromXAndZHint(&dir, &g_unitZVector, &mats[i]);
            TransformRotationBetweenFrames(0, (PlacedObject*)self->turnedParts[i]->parent, &mats[i], &mats[i]);
        }
        // The steering offsets: from the stick while flying, eased upward through the hit or
        // fall clip otherwise.
        ApproachValueWithRamp(self->steerX, g_jetpackSteerLimits[1], 0.0f, (RampProfile*)g_jetpackAimBoundsRamp, &hiX);
        ApproachValueWithRamp(self->steerX, g_jetpackSteerLimits[0], 0.0f, (RampProfile*)g_jetpackAimBoundsRamp, &loX);
        ApproachValueWithRamp(self->steerY, g_jetpackSteerLimits[1], 0.0f, (RampProfile*)g_jetpackAimBoundsRamp, &hiY);
        ApproachValueWithRamp(self->steerY, g_jetpackSteerLimits[0], 0.0f, (RampProfile*)g_jetpackAimBoundsRamp, &loY);
        RampProfile3 prof = *(RampProfile3*)g_jetpackSteerRamp;
        if (self->mode == JETPACK_MODE_FLY) {
            tx = loX + (pad->stickX + 1.0f) * ((hiX - loX) * 0.5f);
            ty = loY + (stickY + 1.0f) * ((hiY - loY) * 0.5f);
        } else {
            f32 progress = (g_gameTime - self->modeStartTime) / self->modeAnimPlayer->anim->length;
            f32 progressScale = g_jetpackSteerProgressCoefficients[0] + progress * (g_jetpackSteerProgressCoefficients[1] + progress * g_jetpackSteerProgressCoefficients[2]);
            tx = (loX + hiX) * 0.5f;
            ty = hiY;
            progressScale = ClampBetween(progressScale, g_unitRange.lo, g_unitRange.hi);
            prof.maxSpeed *= progressScale;
            prof.endSpeed *= progressScale;
        }
        self->steerRateX = ApproachValueWithRamp(self->steerRateX, tx, dt, (RampProfile*)&prof, 0);
        self->steerRateY = ApproachValueWithRamp(self->steerRateY, ty, dt, (RampProfile*)&prof, 0);
        self->steerX = ClampBetween(self->steerX + dt * self->steerRateX, g_jetpackSteerLimits[0], g_jetpackSteerLimits[1]);
        self->steerY = ClampBetween(self->steerY + dt * self->steerRateY, g_jetpackSteerLimits[0], g_jetpackSteerLimits[1]);

        Mat3 pitch;
        Mat3 yaw;
        Mat3 face;
        Vec4 to;
        Vec4 rel;
        Mat3 tilt;
        Vec4 axis;
        // The jetpack's target rotation: facing the aim frame, tilted into its motion, and
        // pitched and yawed by the stick; the third part aims at the reticle.
        TransformPointBetweenFrames(0, (PlacedObject*)self->anchorFrame, &((PlacedObject*)self->aimFrame)->worldPos, &rel);
        f32 sx = pad->stickX;
        if (rel.x < 0.0f) {
            sx = -sx;
        }
        BuildAxisAngleMatrix(&g_unitXVector, g_jetpackPitchCoefficients[0] + sx * (g_jetpackPitchCoefficients[1] + sx * g_jetpackPitchCoefficients[2]), &pitch);
        f32 sy = pad->stickY;
        BuildAxisAngleMatrix(&g_unitYVector, g_jetpackYawCoefficients[0] + sy * (g_jetpackYawCoefficients[1] + sy * g_jetpackYawCoefficients[2]), &yaw);
        *(Vu0::Vec*)&to = Vu0::Sub(Vu0::Vec::Of(((PlacedObject*)self->aimFrame)->worldPos), Vu0::Vec::Of(self->worldPos));
        BuildBasisFromXAndZHint(&to, &g_unitZVector, &face);
        f32 speed = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(self->velocity), Vu0::Q(self->velocity))));
        f32 angle = ClampBetween(g_jetpackTiltCoefficients[0] + speed * (g_jetpackTiltCoefficients[1] + speed * g_jetpackTiltCoefficients[2]), g_jetpackTiltLimits[0], g_jetpackTiltLimits[1]);
        Vu0::Vec side;
        side.q = Vu0::FromFloats(-self->velocity.y, self->velocity.x, 0.0f);
        *(Vu0::Vec*)&axis = side;
        *(Vu0::Vec*)&axis = Vu0::NormalizeOr(Vu0::Vec::Of(axis), Vu0::Vec::Of(g_unitXVector));
        BuildAxisAngleMatrix(&axis, angle, &tilt);
        Mat3 combined;
        Mat3 tiltFaceYaw;
        Mat3 tiltFace;
        RotationProductInto(&tiltFace, tilt, face);
        RotationProductInto(&tiltFaceYaw, tiltFace, yaw);
        RotationProductInto(&combined, tiltFaceYaw, pitch);
        self->targetRot = combined;
        Vu0::Q(to) = Vu0::Sub(Vu0::Vec::Of(pos), Vu0::Vec::Of(self->thirdTurnedPart->worldPos)).q;
        BuildBasisFromXAndZHint(&to, &g_unitZVector, &aim);
        TransformRotationBetweenFrames(0, (PlacedObject*)self->thirdTurnedPart->linkRecord->followed, &aim, &aim);
        break;
    }
    // Other modes: face the heading, parts at rest.
    default:
        BuildAxisAngleMatrix(&g_unitZVector, self->heading, &self->targetRot);
        for (i = 0; i < 2; i++) {
            mats[i] = self->turnedParts[i]->initialRot;
        }
        aim = g_identityMatrix;
        break;
    }
    // Ease the parts toward their aims.
    Mat3 rot;
    for (i = 0; i < 2; i++) {
        ApproachRotationWithRamp(&self->turnedParts[i]->rot, &mats[i], (RampProfile*)g_jetpackPartRotationRamp, dt, &rot, 0);
        self->turnedParts[i]->desc02()->setRotation(self->turnedParts[i], &rot);
    }
    if (self->thirdTurnedPart->orientationAttachment == 0) {
        MulRotationRowsIndexed(&aim, aim, self->thirdTurnedPart->initialRot);
        ApproachRotationWithRamp(&self->thirdTurnedPart->rot, &aim, (RampProfile*)g_jetpackAimRotationRamp, dt, &rot, 0);
        self->thirdTurnedPart->desc02()->setRotation(self->thirdTurnedPart, &rot);
    }
    HandleStepSequenceSkipButtons(self, pad);
    ClearRootTries(self);
}

// Finishes the switched collider and puts it in mode 2.
void FinishJetpackHit(Jetpack* self)
{
    FinishSwitchedCollider(self);
    SetJetpackMode(self, JETPACK_MODE_FLY);
}

// Reacts to the jetpack becoming the active switched collider (or no longer being it): the
// spinning sprite is aimed at (0, 0, 2000) on activation, and hidden with the pulse cleared on
// deactivation.
void HandleJetpackActivation(Jetpack* self, void* active)
{
    HandleSwitchedColliderActivation(self, active);
    if (active) {
        Vu0::Q(g_spinningSpriteElement.aim) = Vu0::FromFloats(0.0f, 0.0f, 2000.0f);
    } else {
        g_spinningSpriteElement.vt->setMode(&g_spinningSpriteElement, 0);
        self->pulseActive = 0;
    }
}

// Draw-time tint of the jetpack: sets its object-tree colour to the base colour
// mixed toward a fixed colour by a pulse (a cosine of the time since the pulse started, faded by
// a curve), then applies the placed object's transform.
void ApplyJetpackHurtTint(Jetpack* self, void* camera, void* transform)
{
    Rgba4 tint;
    f32 fadeTime;
    f32 wave;
    f32 fade;
    f32 pulse;
    f32 mix;
    f32 fadeClamped;
    f32 lo;
    f32 hi;
    u8 col[4];

    if ((self->flags & 0x100000000ULL) != 0) return;
    *(u32*)col = 0x800000A0;
    // While hurt, flash toward the hurt colour: a fast pulse fading out over the pulse's fade.
    if (self->pulseActive != 0) {
        if (self->mode != JETPACK_MODE_CHARM_HIT) {
            fadeTime = (g_gameClock.time - self->pulseFadeStart) * 0.5f;
        } else {
            fadeTime = 0.0f;
        }
        wave = Cosine((g_gameClock.time - self->pulseStartTime) * 10.0f);
        fade = g_jetpackHurtTintFadeCurve[0] + fadeTime * (g_jetpackHurtTintFadeCurve[1] + fadeTime * g_jetpackHurtTintFadeCurve[2]);
        hi = g_unitRange.hi;
        if (fade < g_unitRange.lo) {
            fadeClamped = g_unitRange.lo;
        } else if (hi < fade) {
            fadeClamped = hi;
        } else {
            fadeClamped = fade;
        }
        pulse = g_jetpackHurtTintPulseCurve[0] + wave * (g_jetpackHurtTintPulseCurve[1] + wave * g_jetpackHurtTintPulseCurve[2]);
        lo = g_unitRange.lo;
        hi = g_unitRange.hi;
        if (pulse < lo) {
            pulse = lo;
        } else if (hi < pulse) {
            pulse = hi;
        }
        mix = fadeClamped * pulse;
        tint.r = (s32)((1.0f - mix) * g_defaultModelColor.r + mix * col[0]);
        tint.g = (s32)((1.0f - mix) * g_defaultModelColor.g + mix * col[1]);
        tint.b = (s32)((1.0f - mix) * g_defaultModelColor.b + mix * col[2]);
        tint.a = g_defaultModelColor.a;
    } else {
        tint = g_defaultModelColor.color;
    }
    SetObjectTreeRecordValue(self, *(u32*)&tint);
    ApplyPlacedObjectTransform(self, (Camera*)camera, (ScaledTransform*)transform);
}

// Whether the jetpack ignores a hit: always for a pit, and for any hit in mode 0, the charm hit or
// the fall, while its pulse is active or while the pad's select flag is held. Each test jumps to a
// shared return, as retail's code has it.
s32 IsJetpackImmuneToHit(Jetpack* self, s32 hitKind)
{
    if (hitKind == HIT_KIND_PIT) goto one;
    if (self->mode == JETPACK_MODE_CHARM_HIT) goto one;
    if (self->mode == 0) goto one;
    if (self->mode == JETPACK_MODE_FALL) goto one;
    if (self->pulseActive != 0) goto one;
    if (IsPadSelectFlagHeld(self->world) == 0) goto zero;
one:
    return 1;
zero:
    return 0;
}

// The collider's answer to a request message: refuses when its own check (slot 75) says no;
// otherwise starts the pulse while Sly has a lucky charm, moves toward the anchor, enters mode 3
// (with a charm) or 4 (without), and sends event 0x17. Gives 1 when accepted.
s32 ApplyHitToJetpack(Jetpack* self, HitRequest* request)
{
    u8 bufA[16];
    u8 bufB[16];

    if (self->desc05()->isImmuneToHit(self, request->kind) != 0) {
        return 0;
    }
    if (HasLuckyCharm() != 0) {
        self->pulseActive = 1;
        self->pulseStartTime = g_gameClock.time;
    }
    if (self->pulseActive != 0) {
        self->steerRateX = 0.0f;
        self->steerRateY = 3.0f;
        ComputeJetpackAnchor((Jetpack*)self, (Vec4*)bufA, (Vec4*)bufB);
        TransformStateToAncestorFrame((PlacedObject*)self->anchorFrame, 0, (Vec4*)bufA, 0, (Vec4*)bufB, 0);
        self->desc02()->setVelocity(self, (Vec4*)bufB);
    }
    if (HasLuckyCharm() != 0) {
        SetJetpackMode(self, JETPACK_MODE_CHARM_HIT);
    } else {
        SetJetpackMode(self, JETPACK_MODE_FALL);
    }
    {
        HitNotice* notice = (HitNotice*)bufA;
        notice->receiver = self;
        notice->source = request->source;
        self->desc->sendNotification(self, 0x17, bufA);
    }
    return 1;
}

// Notification handler: for a kind 0x13 message from its mode animation player, codes 0x15E and
// 0x15F set and clear f6E0 and code 0x467 sets releasePending; then the switched collider's own
// handler runs.
void HandleJetpackNotification(Jetpack* self, s32 kind, MessageBody* rec)
{
    if (kind == 0x13 && (AnimationPlayer*)rec->sourceId == self->modeAnimPlayer) {
        switch (rec->code) {
        case 0x15E:
            self->pressArmed = 1;
            break;
        case 0x15F:
            self->pressArmed = 0;
            break;
        case 0x467:
            self->fallReleasePending = 1;
            break;
        }
    }
    HandleSwitchedColliderNotification(self, kind, rec);
}

// Whether the jetpack's pulse is active.
s32 HasJetpackAcceptedHit(Jetpack* self)
{
    return self->pulseActive != 0;
}

// Changes the collider's mode (1 to 4) and starts the animation of the new mode (mode 2 the five-
// way blend); mode 2 resets and shows the spinning sprite, modes 3 and 4 hold the pulse, and mode
// 4 also sets its follow objects.
void SetJetpackMode(Jetpack* self, s32 mode)
{
    s32 old = self->mode;
    if (mode == old) return;
    switch (old) {
    case JETPACK_MODE_CHARM_HIT:
    case JETPACK_MODE_FALL:
        self->pulseFadeStart = g_gameClock.time;
        break;
    }
    void* anim = 0;
    switch (mode) {
    case JETPACK_MODE_FLY: {
        Vu0::Q(g_spinningSpriteElement.aim) = Vu0::FromFloats(0.0f, 0.0f, 2000.0f);
        *(Vec4*)&g_spinningSpriteElement.rateX = g_zeroVector;
        g_spinningSpriteElement.vt->setMode(&g_spinningSpriteElement, 2);
        anim = self->leanBlend;
        break;
    }
    case 1:
        anim = self->mode1Anim;
        break;
    case JETPACK_MODE_CHARM_HIT:
        anim = self->charmHitAnim;
        self->pulseFadeStart = 3.4028235e+38f;
        break;
    case JETPACK_MODE_FALL:
        anim = self->fallAnim;
        self->pulseFadeStart = 3.4028235e+38f;
        SetFollowObjects((PlacedObject*)self->follower, self, self);
        break;
    }
    self->mode = mode;
    self->modeStartTime = g_gameClock.time;
    ReplaceAnimationPlayer((Animation*)anim, self, 1, &self->modeAnimPlayer, 0.0f, 1.0f);
}

// Computes the collider's two anchor points, converts them to the ancestor frame and passes them
// to descriptor slots 0x1D and 0x20 of the collider.
void PlaceJetpackAtAnchor(Jetpack* self)
{
    u8 bufA[16];
    u8 bufB[16];
    ComputeJetpackAnchor((Jetpack*)self, (Vec4*)bufA, (Vec4*)bufB);
    TransformStateToAncestorFrame((PlacedObject*)self->anchorFrame, 0, (Vec4*)bufA, 0, (Vec4*)bufB, 0);
    self->desc02()->setPosition(self, (Vec4*)bufA);
    self->desc02()->setVelocity(self, (Vec4*)bufB);
}

// Initialiser of the boss object: a collider with no mode yet (-1).
void InitClockwerkBoss(ClockwerkBoss* self)
{
    InitCollider(self);
    self->mode = CLOCKWERK_BOSS_MODE_NONE;
}

// Starts the flying Clockwerk: resolves its links, builds its three combined blend animations (mode
// 0, mode 1 and a loop) each at weight 1, enters mode 0 and starts the loop animation.
void StartClockwerkBoss(ClockwerkBoss* self)
{
    StartPlacedObject(self);
    f32 one = 1.0f;
    ResolveObjectLinks(self, 13, g_clockwerkBossLinks);

    BuildCombinedBlendAnimation(self, 12, 4, self->grpA, 0, 0, 0, (BlendAnimation**)&self->flightBlend);
    self->fA = one;
    SetBlendItemWeights((BlendAnimationView*)self->flightBlend, 12, 4, self->grpA);

    BuildCombinedBlendAnimation(self, 12, 4, (u8*)&self->fB, 0, 0, 0, (BlendAnimation**)&self->hoverBlend);
    self->fB = one;
    SetBlendItemWeights((BlendAnimationView*)self->hoverBlend, 12, 4, &self->fB);

    BuildCombinedBlendAnimation(self, 12, 5, (u8*)&self->fC, 0, 0, 0, (BlendAnimation**)&self->lookBlend);
    self->fC = one;
    SetBlendItemWeights((BlendAnimationView*)self->lookBlend, 12, 5, &self->fC);

    SetClockwerkBossMode(self, CLOCKWERK_BOSS_MODE_FLY);
    SetClockwerkBossLookEnabled(self, 1);
}

// The larger and the smaller of two floats.
static inline f32 MaxF(f32 first, f32 second) { return first >? second; }
static inline f32 MinF(f32 first, f32 second) { return first <? second; }

// The flying Clockwerk's update: blends his flight or hover clips by where his motion is about
// to take him, turns his head toward the active collider (Sly), and ends a finished hit clip.
// Mode 0 stores its weights unscaled and then scales them by 1 - g_clockwerkFourthBlendWeight in
// place: the stores before the scaling stay until flow2, so the remainder's product takes
// flyScale's register.
void UpdateClockwerkBoss(ClockwerkBoss* self, f32 dt)
{
    Vec4 inFrame;
    Vec4 rotated;
    Vec4 vel;
    Vec4 lookaheadVel;
    Vec4 pos;
    Mat3 rot;

    UpdateCollider(self, dt);
    if (self->mode >= CLOCKWERK_BOSS_MODE_FLY) {
    if (self->mode < CLOCKWERK_BOSS_MODE_HOVER + 1) {
        ComputeObjectMotionInFrame(self, 0, &self->worldPos, &inFrame, 0, 0, 0);
        Vu0::Q(rotated) = Vu0::RotateTransposed(self->worldRot, Vu0::Q(inFrame));
        ComputeObjectFrameAtTime(self, 0, g_clockwerkBlendLookaheadTime, &pos, &rot, &vel, 0);
        Vu0::Q(lookaheadVel) = Vu0::RotateTransposed(rot, Vu0::Q(vel));
        // Flying: bank left or right by the sideways speed ahead.
        if (self->mode == CLOCKWERK_BOSS_MODE_FLY) {
            f32 sideways = ClampBetween(lookaheadVel.x / g_clockwerkFlyBlendSpeed, -1.0f, 1.0f);
            f32 posWeight = MaxF(0.0f, sideways);
            f32 negWeight = MaxF(0.0f, -sideways);
            self->flightWeights[0].w = posWeight;
            self->flightWeights[1].w = 1.0f - posWeight - negWeight;
            self->flightWeights[2].w = negWeight;
            self->flightWeights[3].w = g_clockwerkFourthBlendWeight;
            f32 flyScale = 1.0f - g_clockwerkFourthBlendWeight;
            self->flightWeights[0].w *= flyScale;
            self->flightWeights[2].w *= flyScale;
            self->flightWeights[1].w *= flyScale;
            SetBlendItemWeights((BlendAnimationView*)self->flightBlend, 12, 4, self->flightWeights);
        } else {
            // Hovering: lean forward and sideways by the speed ahead.
            f32 forwardWeight = ClampBetween(lookaheadVel.x / g_clockwerkHoverBlendSpeedX, 0.0f, 1.0f);
            f32 sideWeight = ClampBetween(lookaheadVel.y / g_clockwerkHoverBlendSpeedY, -1.0f, 1.0f);
            f32 scale = 1.0f / MaxF(1.0f, __builtin_fabsf(forwardWeight) + __builtin_fabsf(sideWeight));
            scale = scale * (1.0f - g_clockwerkFourthBlendWeight);
            sideWeight *= scale;
            forwardWeight *= scale;
            self->hoverWeights[1].w = forwardWeight;
            self->hoverWeights[2].w = ClampBetween(sideWeight, 0.0f, 1.0f);
            self->hoverWeights[3].w = ClampBetween(-sideWeight, 0.0f, 1.0f);
            self->hoverWeights[0].w = 1.0f - forwardWeight - __builtin_fabsf(sideWeight);
            SetBlendItemWeights((BlendAnimationView*)self->hoverBlend, 12, 4, self->hoverWeights);
        }
    }
    }
    // Look toward Sly: the four look clips by the yaw and pitch to him.
    PlacedObject* active = (PlacedObject*)GetActiveSwitchedCollider();
    if (active != 0) {
        TransformPointBetweenFrames(0, self, &active->worldPos, &inFrame);
        f32 angle = ComputeAngleBetweenVectors((Vec4*)&g_unitXVector, &inFrame, &rotated);
        angle = MinF(1.0f, angle);
        f32 yawWeight = -angle * rotated.y;
        f32 pitchWeight = angle * rotated.z;
        f32 zp = pitchWeight >? 0.0f;
        f32 yp = yawWeight >? 0.0f;
        f32 zn = -pitchWeight >? 0.0f;
        f32 yn = -yawWeight >? 0.0f;
        self->lookWeights[3].w = zp;
        self->lookWeights[1].w = yp;
        self->lookWeights[4].w = zn;
        self->lookWeights[2].w = yn;
        self->lookWeights[0].w = 1.0f - yp - yn - zp - zn;
        SetBlendItemWeights((BlendAnimationView*)self->lookBlend, 12, 5, self->lookWeights);
    }
    AnimationPlayer* hit = self->hitPlayer;
    if (hit != 0) {
        if (hit->speed == 0.0f) {
            StopAnimationPlayer(hit);
            self->hitPlayer = 0;
        }
    }
}

// Shows his power meter while he is in mode 0 or 1 and nothing else (menus, a
// fade) is covering the screen, otherwise hides it.
void ShowClockwerkBossBar(ClockwerkBoss* self)
{
    s32 busy = 0;
    s32 mode = self->mode;
    if (mode < CLOCKWERK_BOSS_MODE_HOVER + 1) {
        if (mode >= CLOCKWERK_BOSS_MODE_FLY) {
            if (AreMenusAndFadeClear() != 0) {
                if (g_displayMode != 3 || (D_00270B54 == 0 && D_002717CC == 0)) busy = 1;
            }
        }
    }
    if (busy) g_gaugeBarElement.vt->show(&g_gaugeBarElement);
    else g_gaugeBarElement.vt->hide(&g_gaugeBarElement);
}

// A hit on the flying Clockwerk: a projectile's event that hit the object the script set
// (weakPoint) takes one away from his power meter, plays his hit animation and sends script event
// 2. Always gives 1.
s32 HandleClockwerkBossObjectEvent(ClockwerkBoss* self, ObjectEvent* ev)
{
    if (ev->attackMask & ATTACK_KIND_PROJECTILE) {
        if (ev->target == self->weakPoint) {
            DecrementGaugeCount(&g_gaugeBarElement);
            PlayClockwerkBossHitAnimation(self);
            TriggerScriptEvent(self, 2, 0, 0);
        }
    }
    return 1;
}

// Changes the boss's mode (0 to 3) and starts the animation of the mode: modes 0 and 1 reset and
// show the gauge bar and make the boss the world's active follower, modes 2 and 3 hide the gauge
// and release the follower.
void SetClockwerkBossMode(ClockwerkBoss* self, s32 mode)
{
    void* animation;
    if (mode == self->mode) {
        goto done;
    }
    animation = 0;
    if (mode != CLOCKWERK_BOSS_MODE_FLY) {
        if (mode == CLOCKWERK_BOSS_MODE_HOVER) {
            animation = self->hoverBlend;
        }
    } else {
        animation = self->flightBlend;
    }
    if (mode >= CLOCKWERK_BOSS_MODE_FLY) {
        if (mode < CLOCKWERK_BOSS_MODE_HOVER + 1) {
            GaugeBar* sys = &g_gaugeBarElement;
            sys->fillTarget = 1.0f;
            sys->segmentsLeft = sys->segmentCount;
            sys->cellsLeft = sys->cellsPerSegment;
            sys->fill = 0.0f;
            SetWorldActiveFollower(self->world, self);
        } else if (mode < 4) {
            GaugeBar* sys = &g_gaugeBarElement;
            sys->vt->hide(sys);
            SetWorldActiveFollower(self->world, 0);
        }
    }
    (void)ReplaceAnimationPlayer((Animation*)animation, self, 1, &self->modePlayer, 0.0f, 1.0f);
    // stored through the field's address, which flags the store neither as a member nor as a
    // scalar: a member store is scheduled after the clock's load (docs/toolchain/alias-classes.md)
    *&self->mode = mode;
    self->modeTime = g_gameTime;
done:
    return;
}

// Starts the boss's looping animation (or replaces it by none when flag is 0) on the loop player.
void SetClockwerkBossLookEnabled(ClockwerkBoss* self, s32 flag)
{
    void* animation = 0;
    if (flag != 0) {
        animation = self->lookBlend;
    }
    ReplaceAnimationPlayer((Animation*)animation, self, 1, &self->lookPlayer, 0.0f, 1.0f);
}

// Sets his hit animation: the animation found by id index, or none for -1.
void SetClockwerkBossHitAnimation(ClockwerkBoss* self, s32 index)
{
    if (index == -1) {
        self->hitAnimation = 0;
    } else {
        self->hitAnimation = (void*)FindFirstObjectById(self->world, 0x101, index, self);
    }
}

// Plays his hit animation on himself (hitPlayer).
void PlayClockwerkBossHitAnimation(ClockwerkBoss* self)
{
    ReplaceAnimationPlayer((Animation*)self->hitAnimation, self, 1, &self->hitPlayer, 0.0f, 1.0f);
}

// Initialiser of Clockwerk's head: 16 hits left, no pending state request and the ending not started.
void InitClockwerkHead(ClockwerkHead* self)
{
    InitCollider(self);
    self->hitsLeft = 0x10;
    g_clockwerkHeadStateRequest = CLOCKWERK_HEAD_STATE_NONE;
    g_clockwerkHeadEndingStarted = 0;
}

// Start of Clockwerk's head: the placed object's start, then resolves its three hit animations.
void StartClockwerkHead(ClockwerkHead* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, 3, g_clockwerkHeadLinks);
}

// Per-frame update of Clockwerk's head: stops its hit player once it has run out, applies a pending
// state request (g_clockwerkHeadStateRequest), and once defeated fades out to the ending movie
// after g_clockwerkHeadEndingDelay seconds.
void UpdateClockwerkHead(ClockwerkHead* self, f32 dt)
{
    AnimationPlayer* player;

    UpdateCollider(self, dt);
    player = self->hitPlayer;
    if (player != 0) {
        if (player->speed == 0.0f) {
            StopAnimationPlayer(player);
            self->hitPlayer = 0;
        }
    }
    if (g_clockwerkHeadStateRequest != CLOCKWERK_HEAD_STATE_NONE) {
        SetClockwerkHeadState(self, g_clockwerkHeadStateRequest);
    }
    if (self->state == CLOCKWERK_HEAD_STATE_DEFEATED) {
        if (g_clockwerkHeadEndingDelay < g_gameTime - self->startTime) {
            if (g_clockwerkHeadEndingStarted == 0) {
                g_clockwerkHeadEndingStarted = 1;
                FadeOutToGoalMovie(LEVEL_FLAG_KEY);
            }
        }
    }
}

// Same as ShowClockwerkBossBar for Clockwerk's head, which shows the bar in mode 1 only.
void ShowClockwerkHeadBar(ClockwerkHead* self)
{
    s32 busy = 0;
    if (self->state == CLOCKWERK_HEAD_STATE_FIGHT && AreMenusAndFadeClear() != 0) {
        if (g_displayMode != 3 || (D_00270B54 == 0 && D_002717CC == 0)) busy = 1;
    }
    if (busy) g_gaugeBarElement.vt->show(&g_gaugeBarElement);
    else g_gaugeBarElement.vt->hide(&g_gaugeBarElement);
}

// A hit on Clockwerk's head: on an event with flag 0x20 it decrements
// its hits left and its power meter, requests CLOCKWERK_HEAD_STATE_DEFEATED when they reach 0, otherwise picks
// one of three animations by the event's extra flags and the player's aim mode, plays it and
// sends script event 2; then handles the event as an object.
s32 HandleClockwerkHeadObjectEvent(ClockwerkHead* self, ObjectEvent* msg)
{
    void* animation;
    // A damaging hit: one hit off his meter, defeat at zero, otherwise a hit clip by the move
    // (either cane swing, or the jump attack).
    if (msg->eventFlags & OBJECT_EVENT_FLAG_DAMAGE) {
        s32 remaining = self->hitsLeft - 1;
        s32 positive = (0 < remaining);
        self->hitsLeft = positive ? remaining : 0;
        DecrementGaugeCount(&g_gaugeBarElement);
        if (self->hitsLeft == 0) {
            g_clockwerkHeadStateRequest = CLOCKWERK_HEAD_STATE_DEFEATED;
            animation = 0;
        } else {
            s32 flags = msg->attackMask;
            if (flags & ATTACK_KIND_CANE) {
                if (g_player == 0) {
                    animation = self->hitAnimation;
                } else {
                    s32 caneMode = g_player->caneMode;
                    if (caneMode == PLAYER_CANE_MODE_ATTACK_A || caneMode == PLAYER_CANE_MODE_ATTACK_A_STANDING) {
                        animation = self->hitAnimation;
                    } else {
                        animation = self->altHitAnimation;
                    }
                }
            } else if (flags & ATTACK_KIND_JUMP_ATTACK) {
                animation = self->thirdHitAnimation;
            } else {
                animation = self->hitAnimation;
            }
        }
        ReplaceAnimationPlayer((Animation*)animation, self, 1, &self->hitPlayer, 0.0f, 1.0f);
        msg->eventFlags &= ~OBJECT_EVENT_FLAG_DAMAGE;
        TriggerScriptEvent(self, 2, 0, 0);
    }
    return HandleObjectEvent(self, msg);
}

// Switches Clockwerk's head's state. The fight sets up his power meter (4 segments of 4 cells, 16
// hits, empty) and makes him the world's active follower; defeat marks the boss of episode 5 beaten
// (MarkBossBeaten(5)) and saves the game. Records the time of the change.
void SetClockwerkHeadState(ClockwerkHead* self, s32 state)
{
    if (state == self->state) {
        return;
    }
    g_clockwerkHeadStateRequest = CLOCKWERK_HEAD_STATE_NONE;
    switch (state) {
    case CLOCKWERK_HEAD_STATE_FIGHT:
        {
            GaugeBar* bar = &g_gaugeBarElement;
            bar->segmentsLeft = bar->segmentCount = 4;
            bar->cellsLeft = bar->cellsPerSegment = 4;
            bar->cellCount = 0x10;
            bar->fillTarget = 1.0f;
            bar->fill = 0.0f;
            bar->changedAt = -1.0f;
        }
        SetWorldActiveFollower(self->world, self);
        break;
    case CLOCKWERK_HEAD_STATE_DEFEATED:
        MarkBossBeaten(5);
        StartMemoryCardSave(&g_memoryCard);
        break;
    }
    self->state = state;
    self->startTime = g_gameClock.time;
}
