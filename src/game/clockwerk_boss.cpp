// SPDX-License-Identifier: CC0-1.0
// Clockwerk's fight, the last of the game: Sly's jetpack (class 0x1B),
// the flying Clockwerk (0x4A) and his head (0x4B). Its name is ours, after the boss.
//
// The level's script runs the fight; this code gives it its pieces. In the air, Sly flies the
// jetpack about an anchor the level moves, steering with the stick, Square working its state walker
// [inference: firing its rockets]; the script sets the flying Clockwerk's mode (flying, hovering, or
// one of two without a meter) and the object a projectile must hit (weakPoint), and each such hit
// takes one off his power meter and tells the script (SCRIPT_EVENT_ACTIVATED). A hit on the jetpack
// costs a Lucky Charm or, without one, drops Sly (a pit hit). On foot at the end, the script puts
// the head into its fight: 16 damaging hits (4 segments of 4 on the meter), then the boss of
// episode 5 is beaten (MarkBossBeaten(5): the story's movies unlocked), the game saved, and 3 s
// later the screen fades to the hideout with the "Ten Seconds" movie and the credits queued.
#include "common.h"
#include "game_clock.h"
#include "animation_marker.h"
#include "hit_request.h"
#include "boss_stage.h"
#include "hit_kind.h"
#include "player_state.h"
#include "switched_collider.h"
#include "shapes.h"
#include "clockwerk_boss.h"
#include "clockwerk_head.h"
#include "globals.h"
#include "camera.h"
#include "object_link.h"
#include "object_message.h"
#include "object_event.h"
#include "attack_kind.h"
#include "screen_element.h"
#include "placed_object.h"
#include "object_pool.h"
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
#include "functions/explosive_hat.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/screen_element.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/world.h"
#include "functions/world_contacts.h"
#include "functions/anim_record.h"
#include "functions/clockwerk_boss.h"
#include "functions/cosine.h"
#include "functions/effect_spawner.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/screen_element_set.h"
#include "math_constants.h"

// Classes 0x1B, 0x4A and 0x4B (Clockwerk's head).

// The float UpdateClockwerkBoss reads as zero.
f32 g_clockwerkFourthBlendWeight = 0.0f;

ObjectLink g_jetpackLinks[26] = {
    { 0, 0x453, offsetof(Jetpack, restClip) },
    { 0, 0x454, offsetof(Jetpack, negXClip) },
    { 0, 0x455, offsetof(Jetpack, posXClip) },
    { 0, 0x456, offsetof(Jetpack, negYClip) },
    { 0, 0x457, offsetof(Jetpack, posYClip) },
    { 0, 0x458, offsetof(Jetpack, unusedModeAnim) },
    { 0, 0x459, offsetof(Jetpack, charmHitAnim) },
    { 0, 0x45A, offsetof(Jetpack, fallAnim) },
    { 0, 0x44E, offsetof(Jetpack, stateGraph) },
    { OBJECT_LINK_NO_START, 0x50, offsetof(Jetpack, thirdTurnedPart) },
    { OBJECT_LINK_NO_START, 0x45, offsetof(Jetpack, followTarget) },
    { OBJECT_LINK_NO_START, 0x44C, offsetof(Jetpack, playerFrameObject) },
    { OBJECT_LINK_NO_START, 0x44D, offsetof(Jetpack, follower) },
    { 0, 0x162, offsetof(Jetpack, data.charmDisplays[1]) },
    { 0, 0x163, offsetof(Jetpack, data.charmDisplays[2]) },
    { OBJECT_LINK_NO_START, 0x160, offsetof(Jetpack, data.charmAnchor) },
    { OBJECT_LINK_SEARCH_UNATTACHED, 0x18D, offsetof(Jetpack, charmLossObject) },
    { OBJECT_LINK_NO_START, 0x45B, offsetof(Jetpack, turnedParts[0]) },
    { OBJECT_LINK_NO_START, 0x45C, offsetof(Jetpack, turnedParts[1]) },
    { OBJECT_LINK_NO_START, 0x465, 0x66C },
    { OBJECT_LINK_NO_START, 0x466, 0x670 },
    { OBJECT_LINK_NO_START, 0x45D, offsetof(Jetpack, shotPool) },
    { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_NO_START, 0x461, 0x65C },
    { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_NO_START, 0x45F, offsetof(Jetpack, aimFrame) },
    { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_NO_START, 0x45E, offsetof(Jetpack, aimTargetObject) },
    { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_NO_START, 0x460, offsetof(Jetpack, anchorFrame) }
};
f32 g_jetpackAnchorSideCurve[4] = { 0.0f, -600.0f, 0.0f, 0.0f };
f32 g_jetpackAnchorVerticalCurve[4] = { 0.0f, -300.0f, 0.0f, 0.0f };

f32 g_jetpackAnchorPositionGain[4] = { 0.0f, 20.0f, 0.0f, 0.0f };
f32 g_jetpackAnchorVelocityGain[4] = { 0.0f, 10.0f, 0.0f, 0.0f };
f32 g_jetpackRotationGain[3] = { 25.0f, 0.0f, 0.5f };
f32 g_jetpackLeanSmoothing = 0.699999988f;
f32 g_jetpackRecoverPressWindow[2] = { 0.150000006f, 0.0f };
RampProfile g_jetpackAimBoundsRamp = { 1.5f, 0.0f, 0.75f, 0.0f };
RampProfile g_jetpackAimSpeedRamp = { 20.0f, 0.0f, 0.100000001f, 0.0f };
f32 g_jetpackAimMargin[2] = { -1.0f, 1.0f };
RampProfile g_jetpackSteerRamp = { 10.0f, 0.0f, 0.100000001f, 0.0f };
f32 g_jetpackSteerLimits[4] = { -1.0f, 1.0f, 0.0f, 0.0f };
f32 g_jetpackAimMapY[4] = { 0.0f, -750.0f, 0.0f, 0.0f };
f32 g_jetpackAimMapZ[4] = { 0.0f, -450.0f, 0.0f, 0.0f };
f32 g_jetpackSteerProgressCoefficients[4] = { 0.0f, 2.0f, -1.0f, 0.0f };
f32 g_jetpackBankCoefficients[4] = { 0.0f, 0.5f, 0.0f, 0.0f };
f32 g_jetpackPitchCoefficients[4] = { 0.0f, 0.300000012f, 0.0f, 0.0f };
f32 g_jetpackTiltCoefficients[4] = { 0.0f, 0.00100000005f, 0.0f, 0.0f };
f32 g_jetpackTiltLimits[2] = { 0.0f, 0.300000012f };
RampProfile g_jetpackPartRotationRamp = { 30.0f, 0.0f, 0.5f, 0.0f };
f32 g_jetpackAimRotationRamp[6] = { 30.0f, 0.0f, 0.5f, 0.0f, 0.0f, 0.0f };

f32 g_jetpackHurtTintFadeCurve[4] = { 1.0f, 0.0f, -0.75f, 0.0f };
f32 g_jetpackHurtTintPulseCurve[6] = { 0.7f, 0.3f, 0.0f, 0.0f, 7e+02f, 6.5e+02f };

ObjectLink g_clockwerkBossLinks[13] = {
    { 0, 0x468, offsetof(ClockwerkBoss, flightItems[3].clip) },
    { 0, 0x469, offsetof(ClockwerkBoss, flightItems[1].clip) },
    { 0, 0x46A, offsetof(ClockwerkBoss, flightItems[0].clip) },
    { 0, 0x46B, offsetof(ClockwerkBoss, flightItems[2].clip) },
    { 0, 0x46C, offsetof(ClockwerkBoss, hoverItems[0].clip) },
    { 0, 0x46D, offsetof(ClockwerkBoss, hoverItems[1].clip) },
    { 0, 0x46E, offsetof(ClockwerkBoss, hoverItems[2].clip) },
    { 0, 0x46F, offsetof(ClockwerkBoss, hoverItems[3].clip) },
    { OBJECT_LINK_UNREAD, 0x470, offsetof(ClockwerkBoss, lookItems[0].clip) },
    { OBJECT_LINK_UNREAD, 0x471, offsetof(ClockwerkBoss, lookItems[1].clip) },
    { OBJECT_LINK_UNREAD, 0x472, offsetof(ClockwerkBoss, lookItems[2].clip) },
    { OBJECT_LINK_UNREAD, 0x473, offsetof(ClockwerkBoss, lookItems[3].clip) },
    { OBJECT_LINK_UNREAD, 0x474, offsetof(ClockwerkBoss, lookItems[4].clip) }
};
f32 g_clockwerkBlendLookaheadTime = 0.5f;
f32 g_clockwerkFlyBlendSpeed = 1250.0f;
f32 g_clockwerkHoverBlendSpeedX = 750.0f;
f32 g_clockwerkHoverBlendSpeedY = 750.0f;

f32 g_clockwerkHeadEndingDelay = 3.0f;

ObjectLink g_clockwerkHeadLinks[3] = {
    { 0, 0x478, offsetof(ClockwerkHead, hitAnimation) },
    { 0, 0x479, offsetof(ClockwerkHead, altHitAnimation) },
    { 0, 0x47A, offsetof(ClockwerkHead, thirdHitAnimation) }
};
// size: s32, word load/store only
s32 g_clockwerkHeadStateRequest = CLOCKWERK_HEAD_STATE_IDLE;

s32 g_clockwerkHeadEndingStarted = 0;

// Initializer of the jetpack: a switched collider with no mode yet (-1).
void InitJetpack(Jetpack* self)
{
    InitSwitchedCollider(self);
    self->mode = JETPACK_MODE_NONE;
}

// The stride of the items BuildCombinedBlendAnimation and SetBlendItemWeights walk
// (BlendItemSlot), and the jetpack's lean clips: rest, then minus and plus x and y.
#define BLEND_WEIGHT_STRIDE 12
#define JETPACK_LEAN_CLIP_COUNT 5
// The animation record of the aim reticle's icon.
#define JETPACK_RETICLE_ICON 0x36A

// Starts the jetpack (class slot start): resolves its links, makes its follow objects, aims its
// object pool's target (shotPool) at aimFrame, makes its state walker, builds its five-way lean
// blend at rest (rest weight 1), starts flying and gives the aim reticle its icon, fully
// transparent.
void StartJetpack(Jetpack* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, sizeof(g_jetpackLinks) / sizeof(g_jetpackLinks[0]), g_jetpackLinks);
    SetFollowObjects(self->follower, self->followTarget, self->followTarget);
    self->shotPool->target.frameObject = self->aimFrame;
    self->stateWalker = CreateStateWalker(self->stateGraph, self, -1, 0);
    BuildCombinedBlendAnimation(self, BLEND_WEIGHT_STRIDE, JETPACK_LEAN_CLIP_COUNT, (u8*)&self->restWeight, 0, NULL, NULL, (BlendAnimation**)&self->leanBlend);
    self->restWeight = 1.0f;
    SetBlendItemWeights(self->leanBlend, BLEND_WEIGHT_STRIDE, JETPACK_LEAN_CLIP_COUNT, &self->restWeight);
    SetJetpackMode(self, JETPACK_MODE_FLY);
    AimReticle* reticle = &g_spinningSpriteElement;
    ((F32P*)&reticle->alphaScale)->v = 0.0f;
    reticle->icon = FindAnimRecord(JETPACK_RETICLE_ICON);
}

// The jetpack's anchor point and its velocity: the side and vertical curves (quadratics) of the
// steer values for the anchor's y and z, and each curve's linear term times the steer rate for the
// velocity's.
void ComputeJetpackAnchor(Jetpack* self, Vec4* anchor, Vec4* velocity)
{
    Vu0::Q(*anchor) = Vu0::FromFloats(0.0f,
        g_jetpackAnchorSideCurve[0] + self->steerX * (g_jetpackAnchorSideCurve[1] + self->steerX * g_jetpackAnchorSideCurve[2]),
        g_jetpackAnchorVerticalCurve[0] + self->steerY * (g_jetpackAnchorVerticalCurve[1] + self->steerY * g_jetpackAnchorVerticalCurve[2]));
    Vu0::Q(*velocity) = Vu0::FromFloats(0.0f,
        self->steerRateX * g_jetpackAnchorSideCurve[1],
        self->steerRateY * g_jetpackAnchorVerticalCurve[1]);
}

// Per-frame forces of the jetpack (class slot stepBeforeMove): in modes below JETPACK_MODE_FLY the
// ordinary collider step; flying or charm-hit it is pulled toward its anchor point (taken to the
// frame of the anchor object), falling it holds its own position; either way it then turns toward
// its target rotation.
void StepJetpack(Jetpack* self, f32 dt)
{
    Vec4 anchor;
    Vec4 anchorVel;
    switch (self->mode) {
    default:
        StepCollider(self, dt);
        return;
    case JETPACK_MODE_FLY:
    case JETPACK_MODE_CHARM_HIT:
        ComputeJetpackAnchor(self, &anchor, &anchorVel);
        anchorVel = g_zeroVector;
        TransformStateToAncestorFrame(self->anchorFrame, NULL, &anchor, NULL, &anchorVel, NULL);
        break;
    case JETPACK_MODE_FALL:
        anchor = self->pos;
        anchorVel = g_zeroVector;
        break;
    }
    SteerColliderTowardPosition(self, &anchor, g_jetpackAnchorPositionGain, &anchorVel, g_jetpackAnchorVelocityGain, dt);
    TurnColliderTowardRotation(self, dt, &self->targetRot, g_jetpackRotationGain);
}

// Moves the collider, then recomputes its frame through its descriptor when it has that slot.
void MoveJetpack(Jetpack* self, f32 dt, s32 unused)
{
    MoveCollider(self, dt, 0);
    void (*recomputeFrame)(BaseObject*) = self->desc->recomputeFrame;
    if (recomputeFrame != NULL) recomputeFrame(self);
}

// The value held within lo and hi.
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

// Speeds (relative to the anchor frame) at which the jetpack leans fully: sideways (y) and up or
// down (z).
#define JETPACK_FULL_LEAN_SIDE_SPEED 600.0f
#define JETPACK_FULL_LEAN_VERTICAL_SPEED 300.0f
// How long the hurt flash lasts after a hit's clip ends.
#define JETPACK_HURT_FLASH_TIME 2.0f

// Per-frame update of the jetpack (class slot update): when the fall clip has reached its
// release event, hands Sly back to the player object falling with a pit hit; ends the hurt flash
// JETPACK_HURT_FLASH_TIME after the hit clip; shows the aim reticle while Sly flies it; and turns
// its motion relative to the anchor frame into the weights of its five-way lean blend.
void UpdateJetpack(Jetpack* self, f32 dt)
{
    Vec4 frameMotion; // also the pit hit's HitRequest, before it holds the frame's motion
    Vec4 relVel;
    Vec4 aimLocal;
    f32 leanX;
    f32 leanY;
    UpdateSwitchedCollider(self, dt);
    // A pending release: Sly leaves the jetpack, falls, and takes a pit hit.
    if (self->fallReleasePending != 0) {
        self->fallReleasePending = 0;
        if (g_player != NULL) {
            g_player->desc->addToParent(g_player);
            SetSwitchedColliderEnabled(g_player, 1);
            SetPlayerState(g_player, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
            g_player->descriptor()->copyFrameFrom(g_player, self->playerFrameObject);
            g_player->focusPoint = g_player->worldPos;
            ActivateSwitchedCollider(g_player);
            InitHitRequest((HitRequest*)&frameMotion, HIT_KIND_PIT, self);
            g_player->descriptor()->applyHit(g_player, &frameMotion);
        }
        // The jetpack drops out of the world's collision queries.
        self->playerFrameObject->desc->removeFromParent(self->playerFrameObject);
        self->colliderFlags = self->colliderFlags | COLLIDER_FLAG_BODY_UNTOUCHABLE;
        ClearRootObjectStateBits(self->world, self, CONTACT_STATE_SETTLED);
    }
    if (self->pulseActive != 0 && self->mode != JETPACK_MODE_CHARM_HIT) {
        if (g_gameTime - self->pulseFadeStart > JETPACK_HURT_FLASH_TIME) {
            self->pulseActive = 0;
        }
    }
    // The aiming reticle shows while Sly flies the jetpack (and pad select bit 1 is clear).
    if (self == GetActiveSwitchedCollider() && (g_padSelectFlags & PAD_SELECT_SCENE) == 0) {
        g_spinningSpriteElement.vt->setMode(&g_spinningSpriteElement, SCREEN_ELEMENT_MODE_SHOWN);
    } else {
        g_spinningSpriteElement.vt->setMode(&g_spinningSpriteElement, SCREEN_ELEMENT_MODE_HIDDEN);
    }
    // Lean the five-way blend against the motion relative to the anchor frame (smoothed with the
    // steering rates, mirrored when the aim frame lies behind).
    ComputeObjectMotionInFrame(self->anchorFrame, NULL, &self->pos, &frameMotion, NULL, NULL, NULL);
    Vu0::Q(relVel) = Vu0::Sub(Vu0::Q(self->velocity), Vu0::Q(frameMotion));
    TransformDirectionBetweenFrames(NULL, self->anchorFrame, &relVel, &relVel);
    leanX = relVel.y * (-1.0f / JETPACK_FULL_LEAN_SIDE_SPEED);
    leanY = relVel.z * (-1.0f / JETPACK_FULL_LEAN_VERTICAL_SPEED);
    f32 smoothing = g_jetpackLeanSmoothing;
    f32 keep = 1.0f - smoothing;
    leanX = smoothing * leanX + keep * self->steerRateX;
    leanY = smoothing * leanY + keep * self->steerRateY;
    TransformPointBetweenFrames(NULL, self->anchorFrame, &self->aimFrame->worldPos, &aimLocal);
    if (aimLocal.x < 0.0f) {
        leanX = -leanX;
    }
    // The four lean weights share at most a total weight of 1 with the rest weight.
    f32 sum = __builtin_fabsf(leanX) + __builtin_fabsf(leanY);
    if (1.0f < sum) {
        leanX = leanX / sum;
        leanY = leanY / sum;
    }
    self->negXWeight = ClampBetween(-leanX, 0.0f, 1.0f);
    self->posXWeight = ClampBetween(leanX, 0.0f, 1.0f);
    self->negYWeight = ClampBetween(-leanY, 0.0f, 1.0f);
    self->posYWeight = ClampBetween(leanY, 0.0f, 1.0f);
    self->restWeight = 1.0f - self->negXWeight - self->posXWeight - self->negYWeight - self->posYWeight;
    SetBlendItemWeights(self->leanBlend, BLEND_WEIGHT_STRIDE, JETPACK_LEAN_CLIP_COUNT, &self->restWeight);
}

// The product outer inner of two rotations into product: inner's rows each rotated by outer's,
// each result row kept in a vector local and stored to product's row.
static inline void RotationProductInto(Mat3* product, const Mat3& outer, const Mat3& inner)
{
    Vu0::Vec row0 = Vu0::Vec::Of(outer.r[0]);
    Vu0::Vec row1 = Vu0::Vec::Of(outer.r[1]);
    Vu0::Vec row2 = Vu0::Vec::Of(outer.r[2]);
    Vec4 productRow0;
    Vec4 productRow1;
    Vec4 productRow2;
    Vu0::Q(product->r[0]) = Vu0::Q(productRow0) = Vu0::RotateRows(row0.q, row1.q, row2.q, Vu0::Q(inner.r[0]));
    Vu0::Q(product->r[1]) = Vu0::Q(productRow1) = Vu0::RotateRows(row0.q, row1.q, row2.q, Vu0::Q(inner.r[1]));
    Vu0::Q(product->r[2]) = Vu0::Q(productRow2) = Vu0::RotateRows(row0.q, row1.q, row2.q, Vu0::Q(inner.r[2]));
}

// The keys of the jetpack's state walker (stateGraph, level data) that Square moves it between:
// two pairs, the first from JETPACK_WALKER_FIRST_PAIR and the second from
// JETPACK_WALKER_SECOND_PAIR up to JETPACK_WALKER_PAIRS_END [inference: each pair fires a rocket
// from one of the two launchers (turnedParts), so that holding Square fires from each in turn].
#define JETPACK_WALKER_FIRST_PAIR 0x44F
#define JETPACK_WALKER_SECOND_PAIR 0x451
#define JETPACK_WALKER_PAIRS_END 0x453

// The jetpack's pad control: the Lucky Charm's early end of a hit, Square's switch of the state
// walker's key, then while flying (or hit, or falling) the reticle's aim and the jetpack's steer
// values and pose from the stick, the turned parts pointed at the reticle.
void ControlJetpack(Jetpack* self, f32 dt, PadRecord* pad)
{
    Mat3 partAims[2];
    s32 i;
    Mat3 thirdPartAim;
    s32 key;
    f32 highX;
    f32 lowX;
    f32 highY;
    f32 lowY;

    // With a Lucky Charm, the hit clip ends early once it stops, or on Cross pressed while the
    // clip's window is open (pressArmed) and within g_jetpackRecoverPressWindow of the press.
    if (self->mode == JETPACK_MODE_CHARM_HIT && HasLuckyCharm() != 0) {
        AnimationPlayer* clipPlayer = self->modeAnimPlayer;
        if (clipPlayer == NULL || clipPlayer->speed == 0.0f) {
            self->descriptor()->finishHit(self);
        } else {
            if (pad->pressed & PAD_BUTTON_CROSS) {
                ClearPadPressedBits(pad, PAD_BUTTON_CROSS);
                self->buttonPressTime = g_gameTime;
            }
            if (self->pressArmed != 0 && g_gameTime - self->buttonPressTime < g_jetpackRecoverPressWindow[0]) {
                self->descriptor()->finishHit(self);
            }
        }
    }
    // While Square is held the state walker heads for the other pair's first key each frame:
    // from the first pair to the second, from the second back to the first. Any other key stays.
    if (pad->buttons & PAD_BUTTON_SQUARE) {
        GetStateWalkerCurrentKey(self->stateWalker, &key);
        if (key >= JETPACK_WALKER_FIRST_PAIR) {
            if (key < JETPACK_WALKER_SECOND_PAIR) {
                key = JETPACK_WALKER_SECOND_PAIR;
            } else if (key < JETPACK_WALKER_PAIRS_END) {
                key = JETPACK_WALKER_FIRST_PAIR;
            }
        }
        SetStateWalkerTarget(self->stateWalker, key);
    }
    switch (self->mode) {
    case JETPACK_MODE_FLY:
    case JETPACK_MODE_CHARM_HIT:
    case JETPACK_MODE_FALL: {
        // Move the reticle within a window about the aim target: the stick sets where it
        // heads while flying, the window's center otherwise.
        Vec4 targetInAim;
        Vec4 reticlePos;
        TransformPointBetweenFrames(NULL, self->aimFrame, &self->aimTargetObject->worldPos, &targetInAim);
        f32 targetX = (targetInAim.y - g_jetpackAimMapY[0]) / g_jetpackAimMapY[1];
        f32 targetY = (targetInAim.z - g_jetpackAimMapZ[0]) / g_jetpackAimMapZ[1];
        ApproachValueWithRamp(self->aimX, targetX + g_jetpackAimMargin[1], 0.0f, &g_jetpackAimBoundsRamp, &highX);
        ApproachValueWithRamp(self->aimX, targetX + g_jetpackAimMargin[0], 0.0f, &g_jetpackAimBoundsRamp, &lowX);
        ApproachValueWithRamp(self->aimY, targetY + g_jetpackAimMargin[1], 0.0f, &g_jetpackAimBoundsRamp, &highY);
        ApproachValueWithRamp(self->aimY, targetY + g_jetpackAimMargin[0], 0.0f, &g_jetpackAimBoundsRamp, &lowY);
        f32 stickY = pad->stickY;
        if (g_saveData->optionFlags & GAME_OPTION_INVERT_JET_PACK) {
            stickY = -stickY;
        }
        f32 goalX;
        f32 goalY;
        if (self->mode == JETPACK_MODE_FLY) {
            goalX = lowX + (pad->stickX + 1.0f) * ((highX - lowX) * 0.5f);
            goalY = lowY + (stickY + 1.0f) * ((highY - lowY) * 0.5f);
        } else {
            goalX = (lowX + highX) * 0.5f;
            goalY = (lowY + highY) * 0.5f;
        }
        self->aimRateX = ApproachValueWithRamp(self->aimRateX, goalX, dt, &g_jetpackAimSpeedRamp, NULL);
        self->aimRateY = ApproachValueWithRamp(self->aimRateY, goalY, dt, &g_jetpackAimSpeedRamp, NULL);
        self->aimX = ClampBetween(self->aimX + dt * self->aimRateX, targetX + g_jetpackAimMargin[0], targetX + g_jetpackAimMargin[1]);
        f32 clampedY = ClampBetween(self->aimY + dt * self->aimRateY, targetY + g_jetpackAimMargin[0], targetY + g_jetpackAimMargin[1]);
        self->aimY = clampedY;
        f32 currentX = self->aimX;
        Vu0::Q(reticlePos) = Vu0::FromFloats(targetInAim.x, g_jetpackAimMapY[0] + currentX * (g_jetpackAimMapY[1] + currentX * g_jetpackAimMapY[2]),
                                      g_jetpackAimMapZ[0] + clampedY * (g_jetpackAimMapZ[1] + clampedY * g_jetpackAimMapZ[2]));
        TransformPointBetweenFrames(self->aimFrame, NULL, &reticlePos, &reticlePos);
        TransformPointBetweenFrames(NULL, self->aimFrame, &reticlePos, &self->shotPool->target.point);
        ProjectPointToCamera(g_camera, &reticlePos, g_spinningSpriteElement.aim);
        // The two turned parts point at the reticle.
        for (i = 0; i < 2; i++) {
            Vec4 toReticle;
            Vu0::Q(toReticle) = Vu0::Sub(Vu0::Vec::Of(reticlePos), Vu0::Vec::Of(self->turnedParts[i]->worldPos)).q;
            BuildBasisFromXAndZHint(&toReticle, &g_unitZVector, &partAims[i]);
            TransformRotationBetweenFrames(NULL, (PlacedObject*)self->turnedParts[i]->parent, &partAims[i], &partAims[i]);
        }
        // The steer values: from the stick while flying (stick up, steerY up, flies down unless
        // GAME_OPTION_INVERT_JET_PACK turns the stick's y round); through the hit or fall clip,
        // eased toward the middle of steerX's range and the top of steerY's, the bottom of the
        // anchor's range (z -300 on g_jetpackAnchorVerticalCurve), faster as the clip goes on.
        ApproachValueWithRamp(self->steerX, g_jetpackSteerLimits[1], 0.0f, &g_jetpackAimBoundsRamp, &highX);
        ApproachValueWithRamp(self->steerX, g_jetpackSteerLimits[0], 0.0f, &g_jetpackAimBoundsRamp, &lowX);
        ApproachValueWithRamp(self->steerY, g_jetpackSteerLimits[1], 0.0f, &g_jetpackAimBoundsRamp, &highY);
        ApproachValueWithRamp(self->steerY, g_jetpackSteerLimits[0], 0.0f, &g_jetpackAimBoundsRamp, &lowY);
        RampProfileHead steerRamp = *(RampProfileHead*)&g_jetpackSteerRamp;
        if (self->mode == JETPACK_MODE_FLY) {
            goalX = lowX + (pad->stickX + 1.0f) * ((highX - lowX) * 0.5f);
            goalY = lowY + (stickY + 1.0f) * ((highY - lowY) * 0.5f);
        } else {
            f32 progress = (g_gameTime - self->modeStartTime) / self->modeAnimPlayer->anim->length;
            f32 progressScale = g_jetpackSteerProgressCoefficients[0] + progress * (g_jetpackSteerProgressCoefficients[1] + progress * g_jetpackSteerProgressCoefficients[2]);
            goalX = (lowX + highX) * 0.5f;
            goalY = highY;
            progressScale = ClampBetween(progressScale, g_unitRange.lo, g_unitRange.hi);
            steerRamp.maxSpeed *= progressScale;
            steerRamp.endSpeed *= progressScale;
        }
        self->steerRateX = ApproachValueWithRamp(self->steerRateX, goalX, dt, (RampProfile*)&steerRamp, NULL);
        self->steerRateY = ApproachValueWithRamp(self->steerRateY, goalY, dt, (RampProfile*)&steerRamp, NULL);
        self->steerX = ClampBetween(self->steerX + dt * self->steerRateX, g_jetpackSteerLimits[0], g_jetpackSteerLimits[1]);
        self->steerY = ClampBetween(self->steerY + dt * self->steerRateY, g_jetpackSteerLimits[0], g_jetpackSteerLimits[1]);

        Mat3 bank;
        Mat3 pitch;
        Mat3 face;
        Vec4 toward;
        Vec4 aimInAnchor;
        Mat3 tilt;
        Vec4 axis;
        // The jetpack's target rotation: facing the aim frame (its x axis toward it), tilted into
        // its motion, banked about that x axis by the stick's x and pitched about its y axis by the
        // stick's y; the third part aims at the reticle.
        TransformPointBetweenFrames(NULL, self->anchorFrame, &self->aimFrame->worldPos, &aimInAnchor);
        f32 bankStick = pad->stickX;
        if (aimInAnchor.x < 0.0f) {
            bankStick = -bankStick;
        }
        BuildAxisAngleMatrix(&g_unitXVector, g_jetpackBankCoefficients[0] + bankStick * (g_jetpackBankCoefficients[1] + bankStick * g_jetpackBankCoefficients[2]), &bank);
        f32 pitchStick = pad->stickY;
        BuildAxisAngleMatrix(&g_unitYVector, g_jetpackPitchCoefficients[0] + pitchStick * (g_jetpackPitchCoefficients[1] + pitchStick * g_jetpackPitchCoefficients[2]), &pitch);
        *(Vu0::Vec*)&toward = Vu0::Sub(Vu0::Vec::Of(self->aimFrame->worldPos), Vu0::Vec::Of(self->worldPos));
        BuildBasisFromXAndZHint(&toward, &g_unitZVector, &face);
        f32 speed = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(self->velocity), Vu0::Q(self->velocity))));
        f32 angle = ClampBetween(g_jetpackTiltCoefficients[0] + speed * (g_jetpackTiltCoefficients[1] + speed * g_jetpackTiltCoefficients[2]), g_jetpackTiltLimits[0], g_jetpackTiltLimits[1]);
        Vu0::Vec side;
        side.q = Vu0::FromFloats(-self->velocity.y, self->velocity.x, 0.0f);
        *(Vu0::Vec*)&axis = side;
        *(Vu0::Vec*)&axis = Vu0::NormalizeOr(Vu0::Vec::Of(axis), Vu0::Vec::Of(g_unitXVector));
        BuildAxisAngleMatrix(&axis, angle, &tilt);
        Mat3 combined;
        Mat3 tiltFacePitch;
        Mat3 tiltFace;
        RotationProductInto(&tiltFace, tilt, face);
        RotationProductInto(&tiltFacePitch, tiltFace, pitch);
        RotationProductInto(&combined, tiltFacePitch, bank);
        self->targetRot = combined;
        Vu0::Q(toward) = Vu0::Sub(Vu0::Vec::Of(reticlePos), Vu0::Vec::Of(self->thirdTurnedPart->worldPos)).q;
        BuildBasisFromXAndZHint(&toward, &g_unitZVector, &thirdPartAim);
        TransformRotationBetweenFrames(NULL, (PlacedObject*)self->thirdTurnedPart->linkRecord->followed, &thirdPartAim, &thirdPartAim);
        break;
    }
    // Other modes: face the heading, parts at rest.
    default:
        BuildAxisAngleMatrix(&g_unitZVector, self->heading, &self->targetRot);
        for (i = 0; i < 2; i++) {
            partAims[i] = self->turnedParts[i]->initialRot;
        }
        thirdPartAim = g_identityMatrix;
        break;
    }
    // Ease the parts toward their aims.
    Mat3 eased;
    for (i = 0; i < 2; i++) {
        ApproachRotationWithRamp(&self->turnedParts[i]->rot, &partAims[i], &g_jetpackPartRotationRamp, dt, &eased, NULL);
        self->turnedParts[i]->descriptor()->setRotation(self->turnedParts[i], &eased);
    }
    if (self->thirdTurnedPart->orientationAttachment == NULL) {
        MulRotationRowsIndexed(&thirdPartAim, thirdPartAim, self->thirdTurnedPart->initialRot);
        ApproachRotationWithRamp(&self->thirdTurnedPart->rot, &thirdPartAim, (RampProfile*)g_jetpackAimRotationRamp, dt, &eased, NULL);
        self->thirdTurnedPart->descriptor()->setRotation(self->thirdTurnedPart, &eased);
    }
    HandleStepSequenceSkipButtons(self, pad);
    ResetRootRestFrames(self);
}

// Finishes a charm hit (class slot finishHit): the switched collider's own finish, which spends a
// Lucky Charm and shows its loss, then back to flying.
void FinishJetpackHit(Jetpack* self)
{
    FinishSwitchedCollider(self);
    SetJetpackMode(self, JETPACK_MODE_FLY);
}

// Reacts to the jetpack becoming the active switched collider (or no longer being it): on
// activation the aim reticle is put straight ahead at (0, 0, 2000); on deactivation the reticle
// hides and the hurt flash ends.
void HandleJetpackActivation(Jetpack* self, void* active)
{
    HandleSwitchedColliderActivation(self, active);
    if (active) {
        Vu0::Q(g_spinningSpriteElement.aim) = Vu0::FromFloats(0.0f, 0.0f, 2000.0f);
    } else {
        g_spinningSpriteElement.vt->setMode(&g_spinningSpriteElement, SCREEN_ELEMENT_MODE_HIDDEN);
        self->pulseActive = 0;
    }
}

// The hurt flash's color (r 0xA0, g 0, b 0, a 0x80: a dark red) and how fast it pulses.
#define JETPACK_HURT_COLOR 0x800000A0
#define JETPACK_HURT_PULSE_RATE 10.0f

// Draw-time tint of the jetpack (class slot applyTransform): while the hurt flash is on, its
// object tree's color is the default model color mixed toward the hurt color by a pulse (a
// cosine of the time since the hit) faded out over the time since the hit clip ended; otherwise
// the default color. Then applies the placed object's transform. Skipped for objects with flag
// bit 32 (hidden).
void ApplyJetpackHurtTint(Jetpack* self, Camera* camera, ScaledTransform* transform)
{
    Rgba tint;
    f32 fadeTime;
    f32 wave;
    f32 fade;
    f32 pulse;
    f32 mix;
    f32 fadeClamped;
    u8 hurtColor[4];

    if ((self->flags & PLACED_FLAG_HIDDEN) != 0) return;
    *(u32*)hurtColor = JETPACK_HURT_COLOR;
    if (self->pulseActive != 0) {
        // The fade holds while the charm-hit clip runs, then runs on half speed.
        if (self->mode != JETPACK_MODE_CHARM_HIT) {
            fadeTime = (g_gameClock.time - self->pulseFadeStart) * 0.5f;
        } else {
            fadeTime = 0.0f;
        }
        wave = Cosine((g_gameClock.time - self->pulseStartTime) * JETPACK_HURT_PULSE_RATE);
        fade = g_jetpackHurtTintFadeCurve[0] + fadeTime * (g_jetpackHurtTintFadeCurve[1] + fadeTime * g_jetpackHurtTintFadeCurve[2]);
        fadeClamped = ClampBetween(fade, g_unitRange.lo, g_unitRange.hi);
        pulse = g_jetpackHurtTintPulseCurve[0] + wave * (g_jetpackHurtTintPulseCurve[1] + wave * g_jetpackHurtTintPulseCurve[2]);
        pulse = ClampBetween(pulse, g_unitRange.lo, g_unitRange.hi);
        mix = fadeClamped * pulse;
        tint.r = (s32)((1.0f - mix) * g_defaultOutlineColor.r + mix * hurtColor[0]);
        tint.g = (s32)((1.0f - mix) * g_defaultOutlineColor.g + mix * hurtColor[1]);
        tint.b = (s32)((1.0f - mix) * g_defaultOutlineColor.b + mix * hurtColor[2]);
        tint.a = g_defaultOutlineColor.a;
    } else {
        tint = g_defaultOutlineColor;
    }
    SetObjectTreeRecordValue(self, tint.word);
    ApplyPlacedObjectTransform(self, camera, transform);
}

// Whether the jetpack ignores a hit (class slot isImmuneToHit): always for a pit, and for any hit
// in mode 0, while a hit clip runs (charm hit or fall), while the hurt flash is on or while the
// pad's select flag is held.
s32 IsJetpackImmuneToHit(Jetpack* self, s32 hitKind)
{
    if (hitKind == HIT_KIND_PIT || self->mode == JETPACK_MODE_CHARM_HIT || self->mode == 0
        || self->mode == JETPACK_MODE_FALL || self->pulseActive != 0 || IsPadSelectFlagHeld(self->world) != 0) {
        return 1;
    }
    return 0;
}

// The steer rates a hit with a Lucky Charm sets: none along steerX, and steerY driven toward the
// top of its range, the bottom of the anchor's (g_jetpackAnchorVerticalCurve): knocked down.
#define JETPACK_KNOCK_RATE_X 0.0f
#define JETPACK_KNOCK_RATE_Y 3.0f

// Takes a hit (class slot applyHit) unless the jetpack is immune: with a Lucky Charm the hurt
// flash starts (since an immune jetpack never gets here, the flash is on only then) and the
// jetpack is knocked (JETPACK_KNOCK_RATE_X, JETPACK_KNOCK_RATE_Y) and set moving with its anchor;
// then the charm-hit clip plays (with a charm) or the fall (without), and the listeners are told
// of the hit. Gives 1 when the hit counts. The charm is spent when the hit ends (FinishJetpackHit).
s32 ApplyHitToJetpack(Jetpack* self, HitRequest* request)
{
    Vec4 anchor; // then the HitNotice
    Vec4 anchorVel;

    if (self->descriptor()->isImmuneToHit(self, request->kind) != 0) {
        return 0;
    }
    if (HasLuckyCharm() != 0) {
        self->pulseActive = 1;
        self->pulseStartTime = g_gameClock.time;
    }
    if (self->pulseActive != 0) {
        self->steerRateX = JETPACK_KNOCK_RATE_X;
        self->steerRateY = JETPACK_KNOCK_RATE_Y;
        ComputeJetpackAnchor(self, &anchor, &anchorVel);
        TransformStateToAncestorFrame(self->anchorFrame, NULL, &anchor, NULL, &anchorVel, NULL);
        self->descriptor()->setVelocity(self, &anchorVel);
    }
    if (HasLuckyCharm() != 0) {
        SetJetpackMode(self, JETPACK_MODE_CHARM_HIT);
    } else {
        SetJetpackMode(self, JETPACK_MODE_FALL);
    }
    HitNotice* notice = (HitNotice*)&anchor;
    notice->receiver = self;
    notice->source = request->source;
    self->desc->sendNotification(self, OBJECT_NOTIFY_HIT, notice);
    return 1;
}

// The jetpack's clips' event for the moment Sly lets go in the fall (the window for Cross to end a
// charm hit opens and closes on ANIMATION_MARKER_PRESS_ARM and ANIMATION_MARKER_PRESS_DISARM).
#define JETPACK_CLIP_EVENT_RELEASE 0x467

// Notification handler (class slot handleNotification): marks the events of its mode clip (ControlJetpack and
// UpdateJetpack act on them), then runs the switched collider's own handler.
void HandleJetpackNotification(Jetpack* self, s32 kind, ObjectNotice* message)
{
    if (kind == OBJECT_NOTIFY_ANIMATION_MARKER && message->player == self->modeAnimPlayer) {
        switch (message->code) {
        case ANIMATION_MARKER_PRESS_ARM:
            self->pressArmed = 1;
            break;
        case ANIMATION_MARKER_PRESS_DISARM:
            self->pressArmed = 0;
            break;
        case JETPACK_CLIP_EVENT_RELEASE:
            self->fallReleasePending = 1;
            break;
        }
    }
    HandleSwitchedColliderNotification(self, kind, message);
}

// Whether the jetpack's hurt flash is on (a hit has counted and not yet worn off).
s32 HasJetpackAcceptedHit(Jetpack* self)
{
    return self->pulseActive != 0;
}

// Changes the jetpack's mode and starts the mode's clip (flying: the five-way lean blend).
// Leaving a hit clip starts the hurt flash's fade; entering one holds it (FLT_MAX); flying resets
// the aim reticle straight ahead and shows it; the fall makes the follower follow the jetpack
// itself.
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
    Animation* clip = NULL;
    switch (mode) {
    case JETPACK_MODE_FLY: {
        Vu0::Q(g_spinningSpriteElement.aim) = Vu0::FromFloats(0.0f, 0.0f, 2000.0f);
        Vu0::Q(g_spinningSpriteElement.rate) = Vu0::Q(g_zeroVector);
        g_spinningSpriteElement.vt->setMode(&g_spinningSpriteElement, SCREEN_ELEMENT_MODE_SHOWN);
        clip = self->leanBlend;
        break;
    }
    case 1:
        clip = self->unusedModeAnim;
        break;
    case JETPACK_MODE_CHARM_HIT:
        clip = self->charmHitAnim;
        self->pulseFadeStart = F32_MAX;
        break;
    case JETPACK_MODE_FALL:
        clip = self->fallAnim;
        self->pulseFadeStart = F32_MAX;
        SetFollowObjects(self->follower, self, self);
        break;
    }
    self->mode = mode;
    self->modeStartTime = g_gameClock.time;
    ReplaceAnimationPlayer(clip, self, ANIMATION_PLAYER_FOLLOW_CURVES, &self->modeAnimPlayer, 0.0f, 1.0f);
}

// Puts the jetpack at its anchor point, moving with it (both in the anchor frame's ancestor).
void PlaceJetpackAtAnchor(Jetpack* self)
{
    Vec4 anchor;
    Vec4 anchorVel;
    ComputeJetpackAnchor(self, &anchor, &anchorVel);
    TransformStateToAncestorFrame(self->anchorFrame, NULL, &anchor, NULL, &anchorVel, NULL);
    self->descriptor()->setPosition(self, &anchor);
    self->descriptor()->setVelocity(self, &anchorVel);
}

// Initializer of the boss object: a collider with no mode yet (-1).
void InitClockwerkBoss(ClockwerkBoss* self)
{
    InitCollider(self);
    self->mode = CLOCKWERK_BOSS_MODE_NONE;
}

// Clockwerk's blend clips: four for flight (items 0 and 2 by his velocity along his x axis, plus or
// minus, item 1 the rest, and a fourth held at g_clockwerkFourthBlendWeight), four for hovering
// (rest, along x, and either way along y) and five for his look (ahead, then two by pitch and two
// by yaw).
#define CLOCKWERK_FLIGHT_CLIP_COUNT 4
#define CLOCKWERK_HOVER_CLIP_COUNT 4
#define CLOCKWERK_LOOK_CLIP_COUNT 5

// Starts the flying Clockwerk (class slot start): resolves his links, builds his three blend
// animations (flight with its fourth clip at weight 1, hover and look at rest), starts flying and
// turns his look on.
void StartClockwerkBoss(ClockwerkBoss* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, sizeof(g_clockwerkBossLinks) / sizeof(g_clockwerkBossLinks[0]), g_clockwerkBossLinks);

    BuildCombinedBlendAnimation(self, BLEND_WEIGHT_STRIDE, CLOCKWERK_FLIGHT_CLIP_COUNT, (u8*)self->flightItems, 0, NULL, NULL, (BlendAnimation**)&self->flightBlend);
    self->flightItems[3].weight = 1.0f;
    SetBlendItemWeights(self->flightBlend, BLEND_WEIGHT_STRIDE, CLOCKWERK_FLIGHT_CLIP_COUNT, self->flightItems);

    BuildCombinedBlendAnimation(self, BLEND_WEIGHT_STRIDE, CLOCKWERK_HOVER_CLIP_COUNT, (u8*)self->hoverItems, 0, NULL, NULL, (BlendAnimation**)&self->hoverBlend);
    self->hoverItems[0].weight = 1.0f;
    SetBlendItemWeights(self->hoverBlend, BLEND_WEIGHT_STRIDE, CLOCKWERK_HOVER_CLIP_COUNT, self->hoverItems);

    BuildCombinedBlendAnimation(self, BLEND_WEIGHT_STRIDE, CLOCKWERK_LOOK_CLIP_COUNT, (u8*)self->lookItems, 0, NULL, NULL, (BlendAnimation**)&self->lookBlend);
    self->lookItems[0].weight = 1.0f;
    SetBlendItemWeights(self->lookBlend, BLEND_WEIGHT_STRIDE, CLOCKWERK_LOOK_CLIP_COUNT, self->lookItems);

    SetClockwerkBossMode(self, CLOCKWERK_BOSS_MODE_FLY);
    SetClockwerkBossLookEnabled(self, 1);
}

// The larger and the smaller of two floats.
static inline f32 MaxF(f32 first, f32 second) { return first >? second; }
static inline f32 MinF(f32 first, f32 second) { return first <? second; }

// The flying Clockwerk's update: blends his flight or hover clips by where his motion is about
// to take him, turns his head toward the active collider (Sly), and ends a finished hit clip.
// Mode 0 stores its weights unscaled and then scales them by 1 - g_clockwerkFourthBlendWeight in
// place.
void UpdateClockwerkBoss(ClockwerkBoss* self, f32 dt)
{
    Vec4 frameMotion; // then Sly's position in his frame
    Vec4 lookAxis;    // first his motion in his own axes, which nothing reads
    Vec4 aheadVel;
    Vec4 lookaheadVel;
    Vec4 aheadPos;
    Mat3 aheadRot;

    UpdateCollider(self, dt);
    if (self->mode >= CLOCKWERK_BOSS_MODE_FLY) {
        if (self->mode < CLOCKWERK_BOSS_MODE_HOVER + 1) {
            ComputeObjectMotionInFrame(self, NULL, &self->worldPos, &frameMotion, NULL, NULL, NULL);
            Vu0::Q(lookAxis) = Vu0::RotateTransposed(self->worldRot, Vu0::Q(frameMotion));
            ComputeObjectFrameAtTime(self, NULL, g_clockwerkBlendLookaheadTime, &aheadPos, &aheadRot, &aheadVel, NULL);
            Vu0::Q(lookaheadVel) = Vu0::RotateTransposed(aheadRot, Vu0::Q(aheadVel));
            // Flying: the two outer clips by the speed ahead along his x axis, the level clip between.
            if (self->mode == CLOCKWERK_BOSS_MODE_FLY) {
                f32 alongX = ClampBetween(lookaheadVel.x / g_clockwerkFlyBlendSpeed, -1.0f, 1.0f);
                f32 posWeight = MaxF(0.0f, alongX);
                f32 negWeight = MaxF(0.0f, -alongX);
                self->flightItems[0].weight = posWeight;
                self->flightItems[1].weight = 1.0f - posWeight - negWeight;
                self->flightItems[2].weight = negWeight;
                self->flightItems[3].weight = g_clockwerkFourthBlendWeight;
                f32 flyScale = 1.0f - g_clockwerkFourthBlendWeight;
                self->flightItems[0].weight *= flyScale;
                self->flightItems[2].weight *= flyScale;
                self->flightItems[1].weight *= flyScale;
                SetBlendItemWeights(self->flightBlend, BLEND_WEIGHT_STRIDE, CLOCKWERK_FLIGHT_CLIP_COUNT, self->flightItems);
            } else {
                // Hovering: the forward clip by the speed ahead along x, the side clips by that along y,
                // together at most the weight left by the fourth.
                f32 forwardWeight = ClampBetween(lookaheadVel.x / g_clockwerkHoverBlendSpeedX, 0.0f, 1.0f);
                f32 sideWeight = ClampBetween(lookaheadVel.y / g_clockwerkHoverBlendSpeedY, -1.0f, 1.0f);
                f32 scale = 1.0f / MaxF(1.0f, __builtin_fabsf(forwardWeight) + __builtin_fabsf(sideWeight));
                scale = scale * (1.0f - g_clockwerkFourthBlendWeight);
                sideWeight *= scale;
                forwardWeight *= scale;
                self->hoverItems[1].weight = forwardWeight;
                self->hoverItems[2].weight = ClampBetween(sideWeight, 0.0f, 1.0f);
                self->hoverItems[3].weight = ClampBetween(-sideWeight, 0.0f, 1.0f);
                self->hoverItems[0].weight = 1.0f - forwardWeight - __builtin_fabsf(sideWeight);
                SetBlendItemWeights(self->hoverBlend, BLEND_WEIGHT_STRIDE, CLOCKWERK_HOVER_CLIP_COUNT, self->hoverItems);
            }
        }
    }
    // Look toward Sly: the four look clips by the pitch and yaw to him. The turn from his x axis to
    // Sly is about lookAxis: its y part is the pitch (Sly above gives -y, so a positive pitch), its
    // z part the yaw (Sly toward +y gives +z).
    PlacedObject* active = (PlacedObject*)GetActiveSwitchedCollider();
    if (active != NULL) {
        TransformPointBetweenFrames(NULL, self, &active->worldPos, &frameMotion);
        f32 angle = ComputeAngleBetweenVectors(&g_unitXVector, &frameMotion, &lookAxis);
        angle = MinF(1.0f, angle);
        f32 pitchWeight = -angle * lookAxis.y;
        f32 yawWeight = angle * lookAxis.z;
        f32 lookYawPos = yawWeight >? 0.0f;
        f32 lookPitchPos = pitchWeight >? 0.0f;
        f32 lookYawNeg = -yawWeight >? 0.0f;
        f32 lookPitchNeg = -pitchWeight >? 0.0f;
        self->lookItems[3].weight = lookYawPos;
        self->lookItems[1].weight = lookPitchPos;
        self->lookItems[4].weight = lookYawNeg;
        self->lookItems[2].weight = lookPitchNeg;
        self->lookItems[0].weight = 1.0f - lookPitchPos - lookPitchNeg - lookYawPos - lookYawNeg;
        SetBlendItemWeights(self->lookBlend, BLEND_WEIGHT_STRIDE, CLOCKWERK_LOOK_CLIP_COUNT, self->lookItems);
    }
    // A hit clip that has run out stops.
    AnimationPlayer* hitPlayer = self->hitPlayer;
    if (hitPlayer != NULL) {
        if (hitPlayer->speed == 0.0f) {
            StopAnimationPlayer(hitPlayer);
            self->hitPlayer = NULL;
        }
    }
}

// Whether nothing covers the power meter: the Binocucom screen shows no framed caption, or
// it does and neither portrait arc shows a speaker.
#define IS_GAUGE_BAR_UNCOVERED() (g_binocucomScreen.state != BINOCUCOM_STATE_FRAMED_CAPTION || (g_leftArcElement.current == 0 && g_rightArcElement.current == 0))

// Shows his power meter while he flies or hovers and nothing (menus, a fade) covers the screen,
// otherwise hides it (each frame, before drawing).
void ShowClockwerkBossBar(ClockwerkBoss* self)
{
    s32 showBar = 0;
    s32 mode = self->mode;
    if (mode < CLOCKWERK_BOSS_MODE_HOVER + 1) {
        if (mode >= CLOCKWERK_BOSS_MODE_FLY) {
            if (AreMenusAndFadeClear() != 0) {
                if (IS_GAUGE_BAR_UNCOVERED()) showBar = 1;
            }
        }
    }
    if (showBar) g_gaugeBarElement.vt->show(&g_gaugeBarElement);
    else g_gaugeBarElement.vt->hide(&g_gaugeBarElement);
}

// A hit on the flying Clockwerk (class slot handleEvent): a projectile's event that hit the
// object the script set (weakPoint) takes one away from his power meter, plays his hit animation
// and sends SCRIPT_EVENT_ACTIVATED. Always gives 1.
s32 HandleClockwerkBossObjectEvent(ClockwerkBoss* self, ObjectEvent* event)
{
    if (event->attackMask & ATTACK_KIND_PROJECTILE) {
        if (event->target == self->weakPoint) {
            DecrementGaugeCount(&g_gaugeBarElement);
            PlayClockwerkBossHitAnimation(self);
            TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
        }
    }
    return 1;
}

// Changes the boss's mode (the level's script, and StartClockwerkBoss) and starts the mode's
// blend: flying and hovering refill the power meter and make him the world's active follower;
// modes 2 and 3 hide the meter and release the follower.
void SetClockwerkBossMode(ClockwerkBoss* self, s32 mode)
{
    void* animation;
    if (mode == self->mode) {
        return;
    }
    animation = NULL;
    if (mode != CLOCKWERK_BOSS_MODE_FLY) {
        if (mode == CLOCKWERK_BOSS_MODE_HOVER) {
            animation = self->hoverBlend;
        }
    } else {
        animation = self->flightBlend;
    }
    if (mode >= CLOCKWERK_BOSS_MODE_FLY) {
        if (mode < CLOCKWERK_BOSS_MODE_HOVER + 1) {
            GaugeBar* bar = &g_gaugeBarElement;
            bar->fillTarget = 1.0f;
            bar->segmentsLeft = bar->segmentCount;
            bar->cellsLeft = bar->cellsPerSegment;
            bar->fill = 0.0f;
            SetWorldActiveFollower(self->world, self);
        } else if (mode < 4) {
            GaugeBar* bar = &g_gaugeBarElement;
            bar->vt->hide(bar);
            SetWorldActiveFollower(self->world, NULL);
        }
    }
    ReplaceAnimationPlayer((Animation*)animation, self, ANIMATION_PLAYER_FOLLOW_CURVES, &self->modePlayer, 0.0f, 1.0f);
    self->mode = mode;
    self->modeTime = g_gameClock.time;
}

// Turns his look blend on (or, with enabled 0, off) on its own player.
void SetClockwerkBossLookEnabled(ClockwerkBoss* self, s32 enabled)
{
    void* animation = NULL;
    if (enabled != 0) {
        animation = self->lookBlend;
    }
    ReplaceAnimationPlayer((Animation*)animation, self, ANIMATION_PLAYER_FOLLOW_CURVES, &self->lookPlayer, 0.0f, 1.0f);
}

// Sets his hit animation (the level's script): the object with that id in his group, or none for
// -1.
void SetClockwerkBossHitAnimation(ClockwerkBoss* self, s32 id)
{
    if (id == -1) {
        self->hitAnimation = NULL;
    } else {
        self->hitAnimation = (Animation*)FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_DESCENDANTS, id, self);
    }
}

// Plays his hit animation on himself (hitPlayer).
void PlayClockwerkBossHitAnimation(ClockwerkBoss* self)
{
    ReplaceAnimationPlayer(self->hitAnimation, self, ANIMATION_PLAYER_FOLLOW_CURVES, &self->hitPlayer, 0.0f, 1.0f);
}

// Hits it takes to beat Clockwerk's head: its power meter's 4 segments of 4 cells.
#define CLOCKWERK_HEAD_HITS 16
#define CLOCKWERK_HEAD_METER_SEGMENTS 4
#define CLOCKWERK_HEAD_METER_CELLS_PER_SEGMENT 4
// The episode whose boss Clockwerk is, for MarkBossBeaten.
#define CLOCKWERK_EPISODE 5

// Initializer of Clockwerk's head: CLOCKWERK_HEAD_HITS hits left, no pending state request and the
// ending not started.
void InitClockwerkHead(ClockwerkHead* self)
{
    InitCollider(self);
    self->hitsLeft = CLOCKWERK_HEAD_HITS;
    g_clockwerkHeadStateRequest = CLOCKWERK_HEAD_STATE_NONE;
    g_clockwerkHeadEndingStarted = 0;
}

// Start of Clockwerk's head: the placed object's start, then resolves its three hit animations.
void StartClockwerkHead(ClockwerkHead* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, sizeof(g_clockwerkHeadLinks) / sizeof(g_clockwerkHeadLinks[0]), g_clockwerkHeadLinks);
}

// Per-frame update of Clockwerk's head: stops its hit player once it has run out, applies a pending
// state request (g_clockwerkHeadStateRequest), and once defeated fades out to the ending movie
// after g_clockwerkHeadEndingDelay seconds.
void UpdateClockwerkHead(ClockwerkHead* self, f32 dt)
{
    UpdateCollider(self, dt);
    AnimationPlayer* hitPlayer = self->hitPlayer;
    if (hitPlayer != NULL) {
        if (hitPlayer->speed == 0.0f) {
            StopAnimationPlayer(hitPlayer);
            self->hitPlayer = NULL;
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

// Same as ShowClockwerkBossBar for Clockwerk's head, which shows the meter during the fight only.
void ShowClockwerkHeadBar(ClockwerkHead* self)
{
    s32 showBar = 0;
    if (self->state == CLOCKWERK_HEAD_STATE_FIGHT && AreMenusAndFadeClear() != 0) {
        if (IS_GAUGE_BAR_UNCOVERED()) showBar = 1;
    }
    if (showBar) g_gaugeBarElement.vt->show(&g_gaugeBarElement);
    else g_gaugeBarElement.vt->hide(&g_gaugeBarElement);
}

// A hit on Clockwerk's head (class slot handleEvent): a damaging event takes one hit off his
// count and his power meter and requests his defeat at zero; otherwise it plays a hit clip by the
// move (the first for one cane swing, the second for the other, the third for the jump attack) and
// sends SCRIPT_EVENT_ACTIVATED. The event, with its damage flag consumed, then goes to the
// object's own handler.
s32 HandleClockwerkHeadObjectEvent(ClockwerkHead* self, ObjectEvent* event)
{
    void* animation;
    if (event->eventFlags & OBJECT_EVENT_FLAG_DAMAGE) {
        // One hit off, not below zero.
        s32 remaining = self->hitsLeft - 1;
        s32 positive = (0 < remaining);
        self->hitsLeft = positive ? remaining : 0;
        DecrementGaugeCount(&g_gaugeBarElement);
        if (self->hitsLeft == 0) {
            g_clockwerkHeadStateRequest = CLOCKWERK_HEAD_STATE_DEFEATED;
            animation = NULL;
        } else {
            s32 attacks = event->attackMask;
            if (attacks & ATTACK_KIND_CANE) {
                if (g_player == NULL) {
                    animation = self->hitAnimation;
                } else {
                    s32 caneMode = g_player->caneMode;
                    if (caneMode == PLAYER_CANE_MODE_ATTACK_A || caneMode == PLAYER_CANE_MODE_ATTACK_A_STANDING) {
                        animation = self->hitAnimation;
                    } else {
                        animation = self->altHitAnimation;
                    }
                }
            } else if (attacks & ATTACK_KIND_JUMP_ATTACK) {
                animation = self->thirdHitAnimation;
            } else {
                animation = self->hitAnimation;
            }
        }
        ReplaceAnimationPlayer((Animation*)animation, self, ANIMATION_PLAYER_FOLLOW_CURVES, &self->hitPlayer, 0.0f, 1.0f);
        event->eventFlags &= ~OBJECT_EVENT_FLAG_DAMAGE;
        TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
    }
    return HandleObjectEvent(self, event);
}

// Switches Clockwerk's head's state (UpdateClockwerkHead, on a request). The fight sets up his
// power meter (full, CLOCKWERK_HEAD_HITS cells in 4 segments of 4) and makes him the world's active
// follower; defeat marks the boss of episode 5 beaten and saves the game. Records the time of the
// change.
void SetClockwerkHeadState(ClockwerkHead* self, s32 state)
{
    if (state == self->state) {
        return;
    }
    g_clockwerkHeadStateRequest = CLOCKWERK_HEAD_STATE_NONE;
    switch (state) {
    case CLOCKWERK_HEAD_STATE_FIGHT: {
        GaugeBar* bar = &g_gaugeBarElement;
        bar->segmentsLeft = bar->segmentCount = CLOCKWERK_HEAD_METER_SEGMENTS;
        bar->cellsLeft = bar->cellsPerSegment = CLOCKWERK_HEAD_METER_CELLS_PER_SEGMENT;
        bar->cellCount = CLOCKWERK_HEAD_HITS;
        bar->fillTarget = 1.0f;
        bar->fill = 0.0f;
        bar->changedAt = -1.0f;
        SetWorldActiveFollower(self->world, self);
        break;
    }
    case CLOCKWERK_HEAD_STATE_DEFEATED:
        MarkBossBeaten(CLOCKWERK_EPISODE);
        StartMemoryCardSave(&g_memoryCard);
        break;
    }
    self->state = state;
    self->startTime = g_gameClock.time;
}
