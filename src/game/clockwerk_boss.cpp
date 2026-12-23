// SPDX-License-Identifier: CC0-1.0
// The last fight, against Clockwerk: the jetpack Sly flies (Jetpack), Clockwerk in the air
// (ClockwerkBoss) and his head once he is brought down (ClockwerkHead). The level's script runs the
// fight; these are its pieces.
#include "common.h"
#include "ramp_profile.h"
#include "unaligned_word.h"
#include "game_clock.h"
#include "hit_request.h"
#include "boss_stage.h"
#include "hit_kind.h"
#include "player_state.h"
#include "controllable.h"
#include "shapes.h"
#include "clockwerk_boss.h"
#include "clockwerk_head.h"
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
#include "pose_source.h"
#include "animation.h"
#include "mul_rotation.h"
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
#include "functions/controllable.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/world.h"
#include "functions/world_contacts.h"
#include "functions/material.h"
#include "functions/clockwerk_boss.h"
#include "functions/cosine.h"
#include "functions/effect_spawner.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/screen_element_set.h"
#include "math_constants.h"
#include "scalar_math.h"
#include "libm.h"
#include "level_data_ids.h"
#include "state_walker.h"

// The share of the rest clip in Clockwerk's flight and hover.
f32 g_clockwerkRestBlendWeight = 0.0f;

ObjectLink g_jetpackLinks[] = {
    { 0, JETPACK_LEAN_REST_CLIP, offsetof(Jetpack, leanItems[JETPACK_LEAN_REST].clip) },
    { 0, JETPACK_LEAN_LEFT_CLIP, offsetof(Jetpack, leanItems[JETPACK_LEAN_LEFT].clip) },
    { 0, JETPACK_LEAN_RIGHT_CLIP, offsetof(Jetpack, leanItems[JETPACK_LEAN_RIGHT].clip) },
    { 0, JETPACK_LEAN_UP_CLIP, offsetof(Jetpack, leanItems[JETPACK_LEAN_UP].clip) },
    { 0, JETPACK_LEAN_DOWN_CLIP, offsetof(Jetpack, leanItems[JETPACK_LEAN_DOWN].clip) },
    { 0, JETPACK_UNUSED_MODE_CLIP, offsetof(Jetpack, unusedModeAnim) },
    { 0, JETPACK_CHARM_HIT_CLIP, offsetof(Jetpack, charmHitAnim) },
    { 0, JETPACK_FALL_CLIP, offsetof(Jetpack, fallAnim) },
    { 0, JETPACK_GRAPH_ID, offsetof(Jetpack, stateGraph) },
    { OBJECT_LINK_NO_START, HEAD_ID, offsetof(Jetpack, slyHead) },
    { OBJECT_LINK_NO_START, JETPACK_MOUNT_ID, offsetof(Jetpack, packMount) },
    { OBJECT_LINK_NO_START, JETPACK_RIDER_ID, offsetof(Jetpack, playerFrameObject) },
    { OBJECT_LINK_NO_START, JETPACK_PACK_ID, offsetof(Jetpack, pack) },
    { 0, CHARM_DISPLAY1_ID, offsetof(Jetpack, collector.charmDisplays[1]) },
    { 0, CHARM_DISPLAY2_ID, offsetof(Jetpack, collector.charmDisplays[2]) },
    { OBJECT_LINK_NO_START, CHARM_ANCHOR_ID, offsetof(Jetpack, collector.charmAnchor) },
    { OBJECT_LINK_SEARCH_UNATTACHED, LOST_CHARM_ID, offsetof(Jetpack, charmLossObject) },
    { OBJECT_LINK_NO_START, JETPACK_LEFT_LAUNCHER_ID, offsetof(Jetpack, rocketLaunchers[0]) },
    { OBJECT_LINK_NO_START, JETPACK_RIGHT_LAUNCHER_ID, offsetof(Jetpack, rocketLaunchers[1]) },
    { OBJECT_LINK_NO_START, JETPACK_FLAME_SPAWNER0_ID, offsetof(Jetpack, flameSpawners[0]) },
    { OBJECT_LINK_NO_START, JETPACK_FLAME_SPAWNER1_ID, offsetof(Jetpack, flameSpawners[1]) },
    { OBJECT_LINK_NO_START, JETPACK_ROCKET_POOL_ID, offsetof(Jetpack, rocketPool) },
    { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_NO_START, JETPACK_FLIGHT_PATH_ID, offsetof(Jetpack, flightPathObject) },
    { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_NO_START, JETPACK_AIM_FRAME_ID, offsetof(Jetpack, aimFrame) },
    { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_NO_START, JETPACK_RETICLE_CENTER_ID, offsetof(Jetpack, reticleCenterObject) },
    { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_NO_START, JETPACK_ANCHOR_FRAME_ID, offsetof(Jetpack, anchorFrame) },
};
// Where the jetpack hangs in its anchor's frame by its steer values: to the right and down.
PaddedQuadratic g_jetpackAnchorSideCurve = { { 0.0f, -600.0f, 0.0f } };
PaddedQuadratic g_jetpackAnchorVerticalCurve = { { 0.0f, -300.0f, 0.0f } };
f32 g_jetpackAnchorPositionGain[] = { 0.0f, 20.0f, 0.0f, 0.0f };
f32 g_jetpackAnchorVelocityGain[] = { 0.0f, 10.0f, 0.0f, 0.0f };
RampProfileHead g_jetpackRotationRamp = { 25.0f, 0.0f, 0.5f };
f32 g_jetpackLeanSmoothing = 0.7f;
f32 g_jetpackRecoverPressWindow = 0.15f;
RampProfile g_jetpackAimBoundsRamp = { 1.5f, 0.0f, 0.75f, 0.0f };
RampProfile g_jetpackAimSpeedRamp = { 20.0f, 0.0f, 0.1f, 0.0f };
ValueRange g_jetpackAimMargin = { -1.0f, 1.0f };
RampProfile g_jetpackSteerRamp = { 10.0f, 0.0f, 0.1f, 0.0f };
ValueRange g_jetpackSteerLimits = { -1.0f, 1.0f };
// The reticle's place in the aim frame by its aim values: to the right and down.
PaddedQuadratic g_jetpackAimMapY = { { 0.0f, -750.0f, 0.0f } };
PaddedQuadratic g_jetpackAimMapZ = { { 0.0f, -450.0f, 0.0f } };
// The rate a hit jetpack steers at by the progress of the hit's clip.
PaddedQuadratic g_jetpackHitSteerCurve = { { 0.0f, 2.0f, -1.0f } };
// Its turns by the stick, and by its speed.
PaddedQuadratic g_jetpackBankCurve = { { 0.0f, 0.5f, 0.0f } };
PaddedQuadratic g_jetpackPitchCurve = { { 0.0f, 0.3f, 0.0f } };
PaddedQuadratic g_jetpackTiltCurve = { { 0.0f, 0.001f, 0.0f } };
ValueRange g_jetpackTiltLimits = { 0.0f, 0.3f };
RampProfile g_jetpackLauncherRotationRamp = { 30.0f, 0.0f, 0.5f, 0.0f };
RampProfile g_jetpackHeadRotationRamp = { 30.0f, 0.0f, 0.5f, 0.0f };
// The strength of the red flash after a hit, by the time it fades and by a cosine of its pulse.
PaddedQuadratic g_jetpackHurtTintFadeCurve = { { 1.0f, 0.0f, -0.75f } };
PaddedQuadratic g_jetpackHurtTintPulseCurve = { { 0.7f, 0.3f, 0.0f } };
f32 g_jetpackKnockbackSpeed = 700.0f;   // unused
f32 g_jetpackKnockbackLift = 650.0f;    // unused

ObjectLink g_clockwerkBossLinks[] = {
    { 0, CLOCKWERK_FLIGHT_REST_CLIP, offsetof(ClockwerkBoss, flightItems[CLOCKWERK_FLIGHT_REST].clip) },
    { 0, CLOCKWERK_FLIGHT_LEVEL_CLIP, offsetof(ClockwerkBoss, flightItems[CLOCKWERK_FLIGHT_LEVEL].clip) },
    { 0, CLOCKWERK_FLIGHT_FORWARD_CLIP, offsetof(ClockwerkBoss, flightItems[CLOCKWERK_FLIGHT_FORWARD].clip) },
    { 0, CLOCKWERK_FLIGHT_BACKWARD_CLIP, offsetof(ClockwerkBoss, flightItems[CLOCKWERK_FLIGHT_BACKWARD].clip) },
    { 0, CLOCKWERK_HOVER_REST_CLIP, offsetof(ClockwerkBoss, hoverItems[CLOCKWERK_HOVER_REST].clip) },
    { 0, CLOCKWERK_HOVER_FORWARD_CLIP, offsetof(ClockwerkBoss, hoverItems[CLOCKWERK_HOVER_FORWARD].clip) },
    { 0, CLOCKWERK_HOVER_LEFT_CLIP, offsetof(ClockwerkBoss, hoverItems[CLOCKWERK_HOVER_LEFT].clip) },
    { 0, CLOCKWERK_HOVER_RIGHT_CLIP, offsetof(ClockwerkBoss, hoverItems[CLOCKWERK_HOVER_RIGHT].clip) },
    { OBJECT_LINK_OPTIONAL, CLOCKWERK_LOOK_AHEAD_CLIP, offsetof(ClockwerkBoss, lookItems[CLOCKWERK_LOOK_AHEAD].clip) },
    { OBJECT_LINK_OPTIONAL, CLOCKWERK_LOOK_UP_CLIP, offsetof(ClockwerkBoss, lookItems[CLOCKWERK_LOOK_UP].clip) },
    { OBJECT_LINK_OPTIONAL, CLOCKWERK_LOOK_DOWN_CLIP, offsetof(ClockwerkBoss, lookItems[CLOCKWERK_LOOK_DOWN].clip) },
    { OBJECT_LINK_OPTIONAL, CLOCKWERK_LOOK_LEFT_CLIP, offsetof(ClockwerkBoss, lookItems[CLOCKWERK_LOOK_LEFT].clip) },
    { OBJECT_LINK_OPTIONAL, CLOCKWERK_LOOK_RIGHT_CLIP, offsetof(ClockwerkBoss, lookItems[CLOCKWERK_LOOK_RIGHT].clip) },
};
f32 g_clockwerkBlendLookaheadTime = 0.5f;
// The speeds that bring his flight and hover clips in fully.
f32 g_clockwerkFlyBlendSpeed = 1250.0f;
f32 g_clockwerkHoverBlendSpeedX = 750.0f;
f32 g_clockwerkHoverBlendSpeedY = 750.0f;

f32 g_clockwerkHeadEndingDelay = 3.0f;

ObjectLink g_clockwerkHeadLinks[] = {
    { 0, CLOCKWERK_HEAD_HIT_CLIP, offsetof(ClockwerkHead, hitAnimation) },
    { 0, CLOCKWERK_HEAD_BACKHAND_HIT_CLIP, offsetof(ClockwerkHead, backhandHitAnimation) },
    { 0, CLOCKWERK_HEAD_JUMP_ATTACK_HIT_CLIP, offsetof(ClockwerkHead, jumpAttackHitAnimation) },
};
// The state the head takes on its next update.
s32 g_clockwerkHeadStateRequest = CLOCKWERK_HEAD_STATE_IDLE;
s32 g_clockwerkHeadEndingStarted = 0;

void InitJetpack(Jetpack* self)
{
    InitControllable(self);
    self->mode = JETPACK_MODE_NONE;
}

void StartJetpack(Jetpack* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_jetpackLinks), g_jetpackLinks);
    SetFollowObjects(self->pack, self->packMount, self->packMount);
    self->rocketPool->target.frameObject = self->aimFrame;
    self->stateWalker = CreateStateWalker(self->stateGraph, self, STATE_WALKER_KEY_NONE, 0);
    BuildCombinedBlendAnimation(self, sizeof(BlendItemSlot), JETPACK_LEAN_CLIP_COUNT, self->leanItems, 0, NULL, NULL,
                                &self->leanBlend);
    self->leanItems[JETPACK_LEAN_REST].weight = 1.0f;
    SetBlendItemWeights(self->leanBlend, sizeof(BlendItemSlot), JETPACK_LEAN_CLIP_COUNT, self->leanItems);
    SetJetpackMode(self, JETPACK_MODE_FLY);
    AimReticle* reticle = &g_aimReticle;
    STORE_FLOAT(&reticle->alphaScale, 0.0f);
    reticle->icon = FindMaterial(RETICLE_ICON);
}

// Computes where the steer values hang the jetpack in its anchor's frame, and how fast it moves there.
void ComputeJetpackAnchor(Jetpack* self, Vec4* anchor, Vec4* velocity)
{
    Vu0::Q(*anchor) = Vu0::FromFloats(0.0f, g_jetpackAnchorSideCurve.Eval(self->steerX),
                                      g_jetpackAnchorVerticalCurve.Eval(self->steerY));
    Vu0::Q(*velocity) = Vu0::FromFloats(0.0f, self->steerRateX * g_jetpackAnchorSideCurve.c[1],
                                        self->steerRateY * g_jetpackAnchorVerticalCurve.c[1]);
}

// Pulls the jetpack to its place about the anchor frame and turns it.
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
    TurnColliderTowardRotation(self, dt, &self->targetRot, &g_jetpackRotationRamp);
}

void MoveJetpack(Jetpack* self, f32 dt, s32 parentMoved)
{
    MoveCollider(self, dt, 0);
    ObjectFn recomputeFrame = self->desc->recomputeFrame;
    if (recomputeFrame) {
        recomputeFrame(self);
    }
}

// The speeds at which the jetpack leans fully.
#define JETPACK_FULL_LEAN_SIDE_SPEED 600.0f
#define JETPACK_FULL_LEAN_VERTICAL_SPEED 300.0f
#define JETPACK_HURT_FLASH_TIME 2.0f

// Updates the jetpack: drops Sly when the fall lets him go, ends the flash of a hit, and leans into its motion.
void UpdateJetpack(Jetpack* self, f32 dt)
{
    UpdateControllable(self, dt);
    if (self->fallReleasePending != 0) {
        self->fallReleasePending = 0;
        if (g_player) {
            g_player->desc->addToParent(g_player);
            SetControllableEnabled(g_player, 1);
            SetPlayerState(g_player, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
            g_player->descriptor()->copyFrameFrom(g_player, self->playerFrameObject);
            g_player->focusPoint = g_player->worldPos;
            ActivateControllable(g_player);
            HitRequest hit;
            InitHitRequest(&hit, HIT_KIND_PIT, self);
            g_player->descriptor()->applyHit(g_player, &hit);
        }
        self->playerFrameObject->desc->removeFromParent(self->playerFrameObject);
        self->colliderFlags |= COLLIDER_FLAG_BODY_UNTOUCHABLE;
        InvalidateContactState(self->world, self, CONTACT_STATE_SETTLED);
    }
    if (self->pulseActive != 0 && self->mode != JETPACK_MODE_CHARM_HIT) {
        if (g_gameTime - self->pulseFadeStart > JETPACK_HURT_FLASH_TIME) {
            self->pulseActive = 0;
        }
    }
    if (self == GetActiveControllable() && (g_padSelectFlags & PAD_SELECT_SCENE) == 0) {
        g_aimReticle.vt->setMode(&g_aimReticle, SCREEN_ELEMENT_MODE_SHOWN);
    } else {
        g_aimReticle.vt->setMode(&g_aimReticle, SCREEN_ELEMENT_MODE_HIDDEN);
    }
    Vec4 anchorMotion;
    Vec4 relVel;
    Vec4 aimLocal;
    ComputeObjectMotionInFrame(self->anchorFrame, NULL, &self->pos, &anchorMotion, NULL, NULL, NULL);
    Vu0::Q(relVel) = Vu0::Sub(Vu0::Q(self->velocity), Vu0::Q(anchorMotion));
    TransformDirectionBetweenFrames(NULL, self->anchorFrame, &relVel, &relVel);
    f32 leanX = relVel.y * (-1.0f / JETPACK_FULL_LEAN_SIDE_SPEED);
    f32 leanY = relVel.z * (-1.0f / JETPACK_FULL_LEAN_VERTICAL_SPEED);
    f32 smoothing = g_jetpackLeanSmoothing;
    f32 keep = 1.0f - smoothing;
    leanX = smoothing * leanX + keep * self->steerRateX;
    leanY = smoothing * leanY + keep * self->steerRateY;
    // When it faces back along the way it flies, its left is the frame's right.
    TransformPointBetweenFrames(NULL, self->anchorFrame, &self->aimFrame->worldPos, &aimLocal);
    if (aimLocal.x < 0.0f) {
        leanX = -leanX;
    }
    f32 sum = fabsf(leanX) + fabsf(leanY);
    if (sum > 1.0f) {
        leanX /= sum;
        leanY /= sum;
    }
    self->leanItems[JETPACK_LEAN_LEFT].weight = ClampBetween(-leanX, 0.0f, 1.0f);
    self->leanItems[JETPACK_LEAN_RIGHT].weight = ClampBetween(leanX, 0.0f, 1.0f);
    self->leanItems[JETPACK_LEAN_UP].weight = ClampBetween(-leanY, 0.0f, 1.0f);
    self->leanItems[JETPACK_LEAN_DOWN].weight = ClampBetween(leanY, 0.0f, 1.0f);
    self->leanItems[JETPACK_LEAN_REST].weight = 1.0f - self->leanItems[JETPACK_LEAN_LEFT].weight
        - self->leanItems[JETPACK_LEAN_RIGHT].weight
        - self->leanItems[JETPACK_LEAN_UP].weight - self->leanItems[JETPACK_LEAN_DOWN].weight;
    SetBlendItemWeights(self->leanBlend, sizeof(BlendItemSlot), JETPACK_LEAN_CLIP_COUNT, self->leanItems);
}

// product = outer * inner: inner's rotation, then outer's.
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

// Flies the jetpack from the pad: Square fires its launchers in turn, the stick steers it and moves its
// reticle, and its launchers and Sly's head turn to the reticle. Cross recovers from a hit early.
void ControlJetpack(Jetpack* self, f32 dt, PadRecord* pad)
{
    Mat3 launcherAims[2];
    s32 i;
    Mat3 headAim;
    s32 key;
    f32 highX;
    f32 lowX;
    f32 highY;
    f32 lowY;

    if (self->mode == JETPACK_MODE_CHARM_HIT && HasLuckyCharm()) {
        AnimationPlayer* clipPlayer = self->modeAnimPlayer;
        if (!clipPlayer || clipPlayer->speed == 0.0f) {
            self->descriptor()->finishHit(self);
        } else {
            if (pad->pressed & PAD_BUTTON_CROSS) {
                ClearPadPressedBits(pad, PAD_BUTTON_CROSS);
                self->recoverPressTime = g_gameTime;
            }
            if (self->pressArmed != 0 && g_gameTime - self->recoverPressTime < g_jetpackRecoverPressWindow) {
                self->descriptor()->finishHit(self);
            }
        }
    }
    if (pad->buttons & PAD_BUTTON_SQUARE) {
        GetStateWalkerCurrentKey(self->stateWalker, &key);
        switch (key) {
        case JETPACK_KEY_LEFT_READY:
        case JETPACK_KEY_LEFT_FIRED:
            key = JETPACK_KEY_RIGHT_READY;
            break;
        case JETPACK_KEY_RIGHT_READY:
        case JETPACK_KEY_RIGHT_FIRED:
            key = JETPACK_KEY_LEFT_READY;
            break;
        }
        SetStateWalkerTarget(self->stateWalker, key);
    }
    switch (self->mode) {
    case JETPACK_MODE_FLY:
    case JETPACK_MODE_CHARM_HIT:
    case JETPACK_MODE_FALL: {
        // The stick sends the reticle anywhere within its margin of the object it stays about; during a
        // hit it goes back to that object.
        Vec4 centerInAim;
        Vec4 reticlePos;
        TransformPointBetweenFrames(NULL, self->aimFrame, &self->reticleCenterObject->worldPos, &centerInAim);
        f32 centerX = (centerInAim.y - g_jetpackAimMapY.c[0]) / g_jetpackAimMapY.c[1];
        f32 centerY = (centerInAim.z - g_jetpackAimMapZ.c[0]) / g_jetpackAimMapZ.c[1];
        ApproachValueWithRamp(self->aimX, centerX + g_jetpackAimMargin.hi, 0.0f, &g_jetpackAimBoundsRamp.ramp, &highX);
        ApproachValueWithRamp(self->aimX, centerX + g_jetpackAimMargin.lo, 0.0f, &g_jetpackAimBoundsRamp.ramp, &lowX);
        ApproachValueWithRamp(self->aimY, centerY + g_jetpackAimMargin.hi, 0.0f, &g_jetpackAimBoundsRamp.ramp, &highY);
        ApproachValueWithRamp(self->aimY, centerY + g_jetpackAimMargin.lo, 0.0f, &g_jetpackAimBoundsRamp.ramp, &lowY);
        f32 stickY = pad->stickY;
        if (g_saveData->flags & GAME_FLAG_INVERT_JET_PACK) {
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
        self->aimRateX = ApproachValueWithRamp(self->aimRateX, goalX, dt, &g_jetpackAimSpeedRamp.ramp, NULL);
        self->aimRateY = ApproachValueWithRamp(self->aimRateY, goalY, dt, &g_jetpackAimSpeedRamp.ramp, NULL);
        self->aimX = ClampBetween(self->aimX + dt * self->aimRateX, centerX + g_jetpackAimMargin.lo,
                                  centerX + g_jetpackAimMargin.hi);
        self->aimY = ClampBetween(self->aimY + dt * self->aimRateY, centerY + g_jetpackAimMargin.lo,
                                  centerY + g_jetpackAimMargin.hi);
        Vu0::Q(reticlePos) = Vu0::FromFloats(centerInAim.x, g_jetpackAimMapY.Eval(self->aimX), g_jetpackAimMapZ.Eval(self->aimY));
        TransformPointBetweenFrames(self->aimFrame, NULL, &reticlePos, &reticlePos);
        TransformPointBetweenFrames(NULL, self->aimFrame, &reticlePos, &self->rocketPool->target.point);
        ProjectPointToCamera(g_camera, &reticlePos, &g_aimReticle.aim);
        for (i = 0; i < 2; i++) {
            Vec4 toReticle;
            Vu0::Q(toReticle) = Vu0::Sub(Vu0::Vec::Of(reticlePos), Vu0::Vec::Of(self->rocketLaunchers[i]->worldPos)).q;
            BuildBasisFromXAndZHint(&toReticle, &g_unitZVector, &launcherAims[i]);
            TransformRotationBetweenFrames(NULL, self->rocketLaunchers[i]->parent, &launcherAims[i], &launcherAims[i]);
        }
        // The stick steers the jetpack the same way; a hit sinks it to the bottom.
        ApproachValueWithRamp(self->steerX, g_jetpackSteerLimits.hi, 0.0f, &g_jetpackAimBoundsRamp.ramp, &highX);
        ApproachValueWithRamp(self->steerX, g_jetpackSteerLimits.lo, 0.0f, &g_jetpackAimBoundsRamp.ramp, &lowX);
        ApproachValueWithRamp(self->steerY, g_jetpackSteerLimits.hi, 0.0f, &g_jetpackAimBoundsRamp.ramp, &highY);
        ApproachValueWithRamp(self->steerY, g_jetpackSteerLimits.lo, 0.0f, &g_jetpackAimBoundsRamp.ramp, &lowY);
        RampProfileHead steerRamp = g_jetpackSteerRamp.ramp;
        if (self->mode == JETPACK_MODE_FLY) {
            goalX = lowX + (pad->stickX + 1.0f) * ((highX - lowX) * 0.5f);
            goalY = lowY + (stickY + 1.0f) * ((highY - lowY) * 0.5f);
        } else {
            f32 progress = (g_gameTime - self->modeStartTime) / self->modeAnimPlayer->anim->length;
            f32 rampScale = g_jetpackHitSteerCurve.Eval(progress);
            goalX = (lowX + highX) * 0.5f;
            goalY = highY;
            rampScale = ClampBetween(rampScale, g_unitRange.lo, g_unitRange.hi);
            steerRamp.maxSpeed *= rampScale;
            steerRamp.endSpeed *= rampScale;
        }
        self->steerRateX = ApproachValueWithRamp(self->steerRateX, goalX, dt, &steerRamp, NULL);
        self->steerRateY = ApproachValueWithRamp(self->steerRateY, goalY, dt, &steerRamp, NULL);
        self->steerX = g_jetpackSteerLimits.Limit(self->steerX + dt * self->steerRateX);
        self->steerY = g_jetpackSteerLimits.Limit(self->steerY + dt * self->steerRateY);

        // It faces the aim frame, tilted into its motion, banked and pitched by the stick.
        Mat3 bank;
        Mat3 pitch;
        Mat3 face;
        Vec4 toward;
        Vec4 aimInAnchor;
        Mat3 tilt;
        Vec4 axis;
        TransformPointBetweenFrames(NULL, self->anchorFrame, &self->aimFrame->worldPos, &aimInAnchor);
        f32 bankStick = pad->stickX;
        if (aimInAnchor.x < 0.0f) {
            bankStick = -bankStick;
        }
        BuildAxisAngleMatrix(&g_unitXVector, g_jetpackBankCurve.Eval(bankStick), &bank);
        // Bug: the pitch leaves GAME_FLAG_INVERT_JET_PACK out, so with it the jetpack pitches against its steering.
        BuildAxisAngleMatrix(&g_unitYVector, g_jetpackPitchCurve.Eval(pad->stickY), &pitch);
        Vu0::V(toward) = Vu0::Sub(Vu0::Vec::Of(self->aimFrame->worldPos), Vu0::Vec::Of(self->worldPos));
        BuildBasisFromXAndZHint(&toward, &g_unitZVector, &face);
        f32 speed = Vu0::ToFpuFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(self->velocity), Vu0::Q(self->velocity))));
        f32 angle = g_jetpackTiltLimits.Clamp(g_jetpackTiltCurve.Eval(speed));
        Vu0::Vec side;
        side.q = Vu0::FromFloats(-self->velocity.y, self->velocity.x, 0.0f);
        Vu0::V(axis) = side;
        Vu0::Set(axis, Vu0::NormalizeOr(Vu0::Vec::Of(axis), Vu0::Vec::Of(g_unitXVector)));
        BuildAxisAngleMatrix(&axis, angle, &tilt);
        Mat3 combined;
        Mat3 tiltFacePitch;
        Mat3 tiltFace;
        RotationProductInto(&tiltFace, tilt, face);
        RotationProductInto(&tiltFacePitch, tiltFace, pitch);
        RotationProductInto(&combined, tiltFacePitch, bank);
        self->targetRot = combined;
        Vu0::Q(toward) = Vu0::Sub(Vu0::Vec::Of(reticlePos), Vu0::Vec::Of(self->slyHead->worldPos)).q;
        BuildBasisFromXAndZHint(&toward, &g_unitZVector, &headAim);
        TransformRotationBetweenFrames(NULL, self->slyHead->linkRecord->followed, &headAim, &headAim);
        break;
    }
    default:
        BuildAxisAngleMatrix(&g_unitZVector, self->heading, &self->targetRot);
        for (i = 0; i < 2; i++) {
            launcherAims[i] = self->rocketLaunchers[i]->initialRot;
        }
        headAim = g_identityMatrix;
        break;
    }
    Mat3 eased;
    for (i = 0; i < 2; i++) {
        ApproachRotationWithRamp(&self->rocketLaunchers[i]->rot, &launcherAims[i], &g_jetpackLauncherRotationRamp.ramp,
                                 dt, &eased, NULL);
        self->rocketLaunchers[i]->descriptor()->setRotation(self->rocketLaunchers[i], &eased);
    }
    if (!self->slyHead->rotationSource) {
        MulRotationInto(&headAim, headAim, self->slyHead->initialRot);
        ApproachRotationWithRamp(&self->slyHead->rot, &headAim, &g_jetpackHeadRotationRamp.ramp, dt, &eased, NULL);
        self->slyHead->descriptor()->setRotation(self->slyHead, &eased);
    }
    HandleStepSequenceSkipButtons(self, pad);
    ResetRootRestFrames(self);
}

// Ends a hit that a lucky charm has taken, which spends the charm.
void FinishJetpackHit(Jetpack* self)
{
    FinishControllableHit(self);
    SetJetpackMode(self, JETPACK_MODE_FLY);
}

// The reticle's place as it appears, straight ahead.
#define JETPACK_RETICLE_START_DEPTH 2000.0f

void HandleJetpackActivation(Jetpack* self, s32 active)
{
    HandleControllableActivation(self, active);
    if (active) {
        Vu0::Q(g_aimReticle.aim) = Vu0::FromFloats(0.0f, 0.0f, JETPACK_RETICLE_START_DEPTH);
    } else {
        g_aimReticle.vt->setMode(&g_aimReticle, SCREEN_ELEMENT_MODE_HIDDEN);
        self->pulseActive = 0;
    }
}

#define JETPACK_HURT_COLOR 0x800000A0       // dark red
#define JETPACK_HURT_PULSE_RATE 10.0f

// Flashes the jetpack red after a hit.
void ApplyJetpackHurtTint(Jetpack* self, Camera* camera, FadedTransform* transform)
{
    Rgba tint;
    Rgba hurtColor;

    if ((self->flags & PLACED_FLAG_HIDDEN) != 0) {
        return;
    }
    hurtColor.word = JETPACK_HURT_COLOR;
    if (self->pulseActive != 0) {
        f32 fadeTime;
        if (self->mode != JETPACK_MODE_CHARM_HIT) {
            fadeTime = (g_gameClock.time - self->pulseFadeStart) * 0.5f;
        } else {
            fadeTime = 0.0f;
        }
        f32 wave = Cosine((g_gameClock.time - self->pulseStartTime) * JETPACK_HURT_PULSE_RATE);
        f32 fade = g_unitRange.Limit(g_jetpackHurtTintFadeCurve.Eval(fadeTime));
        f32 pulse = g_unitRange.Clamp(g_jetpackHurtTintPulseCurve.Eval(wave));
        f32 mix = fade * pulse;
        tint.r = (s32)((1.0f - mix) * g_defaultOutlineColor.r + mix * hurtColor.r);
        tint.g = (s32)((1.0f - mix) * g_defaultOutlineColor.g + mix * hurtColor.g);
        tint.b = (s32)((1.0f - mix) * g_defaultOutlineColor.b + mix * hurtColor.b);
        tint.a = g_defaultOutlineColor.a;
    } else {
        tint = g_defaultOutlineColor;
    }
    SetObjectTreeOutlineColor(self, tint.word);
    DrawPlacedObjectTree(self, camera, transform);
}

s32 IsJetpackImmuneToHit(Jetpack* self, s32 hitKind)
{
    if (hitKind == HIT_KIND_PIT || self->mode == JETPACK_MODE_CHARM_HIT || self->mode == JETPACK_MODE_IDLE
        || self->mode == JETPACK_MODE_FALL || self->pulseActive != 0 || IsPadSelectFlagHeld(self->world)) {
        return 1;
    }
    return 0;
}

// The steer rates a hit sets on the jetpack: straight down.
#define JETPACK_KNOCK_RATE_X 0.0f
#define JETPACK_KNOCK_RATE_Y 3.0f

// Knocks the jetpack down for a lucky charm, or drops Sly without one.
s32 ApplyHitToJetpack(Jetpack* self, HitRequest* request)
{
    if (self->descriptor()->isImmuneToHit(self, request->kind) != 0) {
        return 0;
    }
    if (HasLuckyCharm()) {
        self->pulseActive = 1;
        self->pulseStartTime = g_gameClock.time;
    }
    if (self->pulseActive != 0) {
        Vec4 anchor;
        Vec4 anchorVel;
        self->steerRateX = JETPACK_KNOCK_RATE_X;
        self->steerRateY = JETPACK_KNOCK_RATE_Y;
        ComputeJetpackAnchor(self, &anchor, &anchorVel);
        TransformStateToAncestorFrame(self->anchorFrame, NULL, &anchor, NULL, &anchorVel, NULL);
        self->descriptor()->setVelocity(self, &anchorVel);
    }
    if (HasLuckyCharm()) {
        SetJetpackMode(self, JETPACK_MODE_CHARM_HIT);
    } else {
        SetJetpackMode(self, JETPACK_MODE_FALL);
    }
    HitNotice notice;
    notice.receiver = self;
    notice.source = request->source;
    self->desc->sendNotification(self, OBJECT_NOTIFY_HIT, &notice);
    return 1;
}

void HandleJetpackNotification(Jetpack* self, s32 kind, ObjectNotice* notice)
{
    if (kind == OBJECT_NOTIFY_ANIMATION_MARKER && notice->player == self->modeAnimPlayer) {
        switch (notice->code) {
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
    HandleControllableNotification(self, kind, notice);
}

s32 GetJetpackHitPhase(Jetpack* self)
{
    return self->pulseActive != 0;
}

void SetJetpackMode(Jetpack* self, s32 mode)
{
    s32 oldMode = self->mode;
    if (mode == oldMode) {
        return;
    }
    switch (oldMode) {
    case JETPACK_MODE_CHARM_HIT:
    case JETPACK_MODE_FALL:
        self->pulseFadeStart = g_gameClock.time;
        break;
    }
    Animation* clip = NULL;
    switch (mode) {
    case JETPACK_MODE_FLY:
        Vu0::Q(g_aimReticle.aim) = Vu0::FromFloats(0.0f, 0.0f, JETPACK_RETICLE_START_DEPTH);
        Vu0::Q(g_aimReticle.aimRate) = Vu0::Q(g_zeroVector);
        g_aimReticle.vt->setMode(&g_aimReticle, SCREEN_ELEMENT_MODE_SHOWN);
        clip = self->leanBlend;
        break;
    case JETPACK_MODE_UNUSED:
        clip = self->unusedModeAnim;
        break;
    case JETPACK_MODE_CHARM_HIT:
        clip = self->charmHitAnim;
        self->pulseFadeStart = TIME_NEVER;
        break;
    case JETPACK_MODE_FALL:
        // Sly falls out of the pack.
        clip = self->fallAnim;
        self->pulseFadeStart = TIME_NEVER;
        SetFollowObjects(self->pack, self, self);
        break;
    }
    self->mode = mode;
    self->modeStartTime = g_gameClock.time;
    ReplaceAnimationPlayer(clip, self, ANIMATION_PLAYER_FOLLOW_CURVES, &self->modeAnimPlayer, 0.0f, 1.0f);
}

// Puts the jetpack at its place about the anchor frame at once, as the level's script moves the frame.
void PlaceJetpackAtAnchor(Jetpack* self)
{
    Vec4 anchor;
    Vec4 anchorVel;
    ComputeJetpackAnchor(self, &anchor, &anchorVel);
    TransformStateToAncestorFrame(self->anchorFrame, NULL, &anchor, NULL, &anchorVel, NULL);
    self->descriptor()->setPosition(self, &anchor);
    self->descriptor()->setVelocity(self, &anchorVel);
}

void InitClockwerkBoss(ClockwerkBoss* self)
{
    InitCollider(self);
    self->mode = CLOCKWERK_BOSS_MODE_NONE;
}

void StartClockwerkBoss(ClockwerkBoss* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_clockwerkBossLinks), g_clockwerkBossLinks);

    BuildCombinedBlendAnimation(self, sizeof(BlendItemSlot), CLOCKWERK_FLIGHT_CLIP_COUNT, self->flightItems, 0, NULL,
                                NULL, &self->flightBlend);
    self->flightItems[CLOCKWERK_FLIGHT_REST].weight = 1.0f;
    SetBlendItemWeights(self->flightBlend, sizeof(BlendItemSlot), CLOCKWERK_FLIGHT_CLIP_COUNT, self->flightItems);

    BuildCombinedBlendAnimation(self, sizeof(BlendItemSlot), CLOCKWERK_HOVER_CLIP_COUNT, self->hoverItems, 0, NULL,
                                NULL, &self->hoverBlend);
    self->hoverItems[CLOCKWERK_HOVER_REST].weight = 1.0f;
    SetBlendItemWeights(self->hoverBlend, sizeof(BlendItemSlot), CLOCKWERK_HOVER_CLIP_COUNT, self->hoverItems);

    BuildCombinedBlendAnimation(self, sizeof(BlendItemSlot), CLOCKWERK_LOOK_CLIP_COUNT, self->lookItems, 0, NULL, NULL,
                                &self->lookBlend);
    self->lookItems[CLOCKWERK_LOOK_AHEAD].weight = 1.0f;
    SetBlendItemWeights(self->lookBlend, sizeof(BlendItemSlot), CLOCKWERK_LOOK_CLIP_COUNT, self->lookItems);

    SetClockwerkBossMode(self, CLOCKWERK_BOSS_MODE_FLY);
    SetClockwerkBossLookEnabled(self, 1);
}

// Blends his flight or hover by the way he is about to move, and turns his head to Sly.
void UpdateClockwerkBoss(ClockwerkBoss* self, f32 dt)
{
    UpdateCollider(self, dt);
    switch (self->mode) {
    case CLOCKWERK_BOSS_MODE_FLY:
    case CLOCKWERK_BOSS_MODE_HOVER: {
        Vec4 motion;
        Vec4 localMotion;
        Vec4 aheadVel;
        Vec4 localAheadVel;
        Vec4 aheadPos;
        Mat3 aheadRot;
        ComputeObjectMotionInFrame(self, NULL, &self->worldPos, &motion, NULL, NULL, NULL);
        Vu0::Q(localMotion) = Vu0::RotateTransposed(self->worldRot, Vu0::Q(motion));
        ComputeObjectFrameAhead(self, NULL, g_clockwerkBlendLookaheadTime, &aheadPos, &aheadRot, &aheadVel, NULL);
        Vu0::Q(localAheadVel) = Vu0::RotateTransposed(aheadRot, Vu0::Q(aheadVel));
        if (self->mode == CLOCKWERK_BOSS_MODE_FLY) {
            f32 speed = ClampBetween(localAheadVel.x / g_clockwerkFlyBlendSpeed, -1.0f, 1.0f);
            f32 forwardWeight = MaxF(0.0f, speed);
            f32 backwardWeight = MaxF(0.0f, -speed);
            self->flightItems[CLOCKWERK_FLIGHT_FORWARD].weight = forwardWeight;
            self->flightItems[CLOCKWERK_FLIGHT_LEVEL].weight = 1.0f - forwardWeight - backwardWeight;
            self->flightItems[CLOCKWERK_FLIGHT_BACKWARD].weight = backwardWeight;
            self->flightItems[CLOCKWERK_FLIGHT_REST].weight = g_clockwerkRestBlendWeight;
            f32 scale = 1.0f - g_clockwerkRestBlendWeight;
            self->flightItems[CLOCKWERK_FLIGHT_FORWARD].weight *= scale;
            self->flightItems[CLOCKWERK_FLIGHT_BACKWARD].weight *= scale;
            self->flightItems[CLOCKWERK_FLIGHT_LEVEL].weight *= scale;
            SetBlendItemWeights(self->flightBlend, sizeof(BlendItemSlot), CLOCKWERK_FLIGHT_CLIP_COUNT, self->flightItems);
        } else {
            f32 forwardWeight = ClampBetween(localAheadVel.x / g_clockwerkHoverBlendSpeedX, 0.0f, 1.0f);
            f32 sideWeight = ClampBetween(localAheadVel.y / g_clockwerkHoverBlendSpeedY, -1.0f, 1.0f);
            f32 scale = 1.0f / MaxF(1.0f, fabsf(forwardWeight) + fabsf(sideWeight));
            scale *= (1.0f - g_clockwerkRestBlendWeight);
            sideWeight *= scale;
            forwardWeight *= scale;
            self->hoverItems[CLOCKWERK_HOVER_FORWARD].weight = forwardWeight;
            self->hoverItems[CLOCKWERK_HOVER_LEFT].weight = ClampBetween(sideWeight, 0.0f, 1.0f);
            self->hoverItems[CLOCKWERK_HOVER_RIGHT].weight = ClampBetween(-sideWeight, 0.0f, 1.0f);
            self->hoverItems[CLOCKWERK_HOVER_REST].weight = 1.0f - forwardWeight - fabsf(sideWeight);
            SetBlendItemWeights(self->hoverBlend, sizeof(BlendItemSlot), CLOCKWERK_HOVER_CLIP_COUNT, self->hoverItems);
        }
        break;
    }
    case CLOCKWERK_BOSS_MODE_UNUSED:
    case CLOCKWERK_BOSS_MODE_DOWN:
        break;
    }
    PlacedObject* active = GetActiveControllable();
    if (active) {
        // The turn to Sly from straight ahead is about the axis: along -y up, along z left.
        Vec4 toActive;
        Vec4 axis;
        TransformPointBetweenFrames(NULL, self, &active->worldPos, &toActive);
        f32 angle = ComputeAngleBetweenVectors(&g_unitXVector, &toActive, &axis);
        angle = MinF(1.0f, angle);
        f32 pitch = -angle * axis.y;
        f32 yaw = angle * axis.z;
        f32 leftWeight = MaxF(yaw, 0.0f);
        f32 upWeight = MaxF(pitch, 0.0f);
        f32 rightWeight = MaxF(-yaw, 0.0f);
        f32 downWeight = MaxF(-pitch, 0.0f);
        self->lookItems[CLOCKWERK_LOOK_LEFT].weight = leftWeight;
        self->lookItems[CLOCKWERK_LOOK_UP].weight = upWeight;
        self->lookItems[CLOCKWERK_LOOK_RIGHT].weight = rightWeight;
        self->lookItems[CLOCKWERK_LOOK_DOWN].weight = downWeight;
        self->lookItems[CLOCKWERK_LOOK_AHEAD].weight = 1.0f - upWeight - downWeight - leftWeight - rightWeight;
        SetBlendItemWeights(self->lookBlend, sizeof(BlendItemSlot), CLOCKWERK_LOOK_CLIP_COUNT, self->lookItems);
    }
    AnimationPlayer* hitPlayer = self->hitPlayer;
    if (hitPlayer && hitPlayer->speed == 0.0f) {
        StopAnimationPlayer(hitPlayer);
        self->hitPlayer = NULL;
    }
}

// Whether the boss gauge would be clear of the Binocucom's talking heads.
#define IS_BOSS_GAUGE_UNCOVERED() \
    (g_binocucomScreen.state != BINOCUCOM_STATE_FRAMED_CAPTION || \
     (g_leftPortrait.shownSpeaker == 0 && g_rightPortrait.shownSpeaker == 0))

void ShowClockwerkBossGauge(ClockwerkBoss* self)
{
    s32 shown = 0;
    switch (self->mode) {
    case CLOCKWERK_BOSS_MODE_FLY:
    case CLOCKWERK_BOSS_MODE_HOVER:
        if (AreMenusAndFadeClear() != 0 && IS_BOSS_GAUGE_UNCOVERED()) {
            shown = 1;
        }
        break;
    }
    if (shown) {
        g_bossGauge.vt->show(&g_bossGauge);
    } else {
        g_bossGauge.vt->hide(&g_bossGauge);
    }
}

// Only a rocket that strikes his weak point hurts him.
s32 HandleClockwerkBossObjectEvent(ClockwerkBoss* self, ObjectEvent* event)
{
    if (event->attackMask & ATTACK_KIND_PROJECTILE && event->target == self->weakPoint) {
        DecrementBossGauge(&g_bossGauge);
        PlayClockwerkBossHitAnimation(self);
        TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
    }
    return 1;
}

// Starts a part of the fight. In the air he has a full gauge.
void SetClockwerkBossMode(ClockwerkBoss* self, s32 mode)
{
    if (mode == self->mode) {
        return;
    }
    Animation* animation = NULL;
    switch (mode) {
    case CLOCKWERK_BOSS_MODE_HOVER:
        animation = self->hoverBlend;
        break;
    case CLOCKWERK_BOSS_MODE_FLY:
        animation = self->flightBlend;
        break;
    }
    switch (mode) {
    case CLOCKWERK_BOSS_MODE_FLY:
    case CLOCKWERK_BOSS_MODE_HOVER: {
        BossGauge* gauge = &g_bossGauge;
        gauge->fillTarget = 1.0f;
        gauge->segmentsLeft = gauge->segmentCount;
        gauge->cellsLeft = gauge->cellsPerSegment;
        gauge->fill = 0.0f;
        SetWorldHudOwner(self->world, self);
        break;
    }
    case CLOCKWERK_BOSS_MODE_UNUSED:
    case CLOCKWERK_BOSS_MODE_DOWN:
        g_bossGauge.vt->hide(&g_bossGauge);
        SetWorldHudOwner(self->world, NULL);
        break;
    }
    ReplaceAnimationPlayer(animation, self, ANIMATION_PLAYER_FOLLOW_CURVES, &self->modePlayer, 0.0f, 1.0f);
    self->mode = mode;
    self->modeStartTime = g_gameClock.time;
}

// Sets whether his head follows Sly.
void SetClockwerkBossLookEnabled(ClockwerkBoss* self, s32 enabled)
{
    Animation* animation = NULL;
    if (enabled != 0) {
        animation = self->lookBlend;
    }
    ReplaceAnimationPlayer(animation, self, ANIMATION_PLAYER_FOLLOW_CURVES, &self->lookPlayer, 0.0f, 1.0f);
}

void SetClockwerkBossHitAnimation(ClockwerkBoss* self, s32 id)
{
    if (id == OBJECT_ID_NONE) {
        self->hitAnimation = NULL;
    } else {
        self->hitAnimation = (Animation*)FindFirstObjectById(
            self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_DESCENDANTS, id, self);
    }
}

void PlayClockwerkBossHitAnimation(ClockwerkBoss* self)
{
    ReplaceAnimationPlayer(self->hitAnimation, self, ANIMATION_PLAYER_FOLLOW_CURVES, &self->hitPlayer, 0.0f, 1.0f);
}

// The hits that break the head up: its gauge's segments by their cells.
#define CLOCKWERK_HEAD_GAUGE_SEGMENTS 4
#define CLOCKWERK_HEAD_GAUGE_CELLS_PER_SEGMENT 4
#define CLOCKWERK_HEAD_HITS (CLOCKWERK_HEAD_GAUGE_SEGMENTS * CLOCKWERK_HEAD_GAUGE_CELLS_PER_SEGMENT)

void InitClockwerkHead(ClockwerkHead* self)
{
    InitCollider(self);
    self->hitsLeft = CLOCKWERK_HEAD_HITS;
    g_clockwerkHeadStateRequest = CLOCKWERK_HEAD_STATE_NONE;
    g_clockwerkHeadEndingStarted = 0;
}

void StartClockwerkHead(ClockwerkHead* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_clockwerkHeadLinks), g_clockwerkHeadLinks);
}

// Updates the head. A while after its defeat, the game fades out to the ending.
void UpdateClockwerkHead(ClockwerkHead* self, f32 dt)
{
    UpdateCollider(self, dt);
    AnimationPlayer* hitPlayer = self->hitPlayer;
    if (hitPlayer && hitPlayer->speed == 0.0f) {
        StopAnimationPlayer(hitPlayer);
        self->hitPlayer = NULL;
    }
    if (g_clockwerkHeadStateRequest != CLOCKWERK_HEAD_STATE_NONE) {
        SetClockwerkHeadState(self, g_clockwerkHeadStateRequest);
    }
    if (self->state == CLOCKWERK_HEAD_STATE_DEFEATED && g_clockwerkHeadEndingDelay < g_gameTime - self->stateStartTime) {
        if (g_clockwerkHeadEndingStarted == 0) {
            g_clockwerkHeadEndingStarted = 1;
            FadeOutToGoalMovie(LEVEL_FLAG_KEY);
        }
    }
}

void ShowClockwerkHeadGauge(ClockwerkHead* self)
{
    s32 shown = 0;
    if (self->state == CLOCKWERK_HEAD_STATE_FIGHT && AreMenusAndFadeClear() != 0 && IS_BOSS_GAUGE_UNCOVERED()) {
        shown = 1;
    }
    if (shown) {
        g_bossGauge.vt->show(&g_bossGauge);
    } else {
        g_bossGauge.vt->hide(&g_bossGauge);
    }
}

// Each of Sly's hits takes a cell off the head's gauge and shakes the head the way of his blow.
s32 HandleClockwerkHeadObjectEvent(ClockwerkHead* self, ObjectEvent* event)
{
    Animation* animation;
    if (event->eventFlags & OBJECT_EVENT_FLAG_DAMAGE) {
        self->hitsLeft = MaxInt(0, self->hitsLeft - 1);
        DecrementBossGauge(&g_bossGauge);
        if (self->hitsLeft == 0) {
            g_clockwerkHeadStateRequest = CLOCKWERK_HEAD_STATE_DEFEATED;
            animation = NULL;
        } else {
            s32 attacks = event->attackMask;
            if (attacks & ATTACK_KIND_CANE) {
                if (!g_player) {
                    animation = self->hitAnimation;
                } else {
                    s32 caneMode = g_player->caneMode;
                    if (caneMode == PLAYER_CANE_MODE_FOREHAND || caneMode == PLAYER_CANE_MODE_FOREHAND_STANDING) {
                        animation = self->hitAnimation;
                    } else {
                        animation = self->backhandHitAnimation;
                    }
                }
            } else if (attacks & ATTACK_KIND_JUMP_ATTACK) {
                animation = self->jumpAttackHitAnimation;
            } else {
                animation = self->hitAnimation;
            }
        }
        ReplaceAnimationPlayer(animation, self, ANIMATION_PLAYER_FOLLOW_CURVES, &self->hitPlayer, 0.0f, 1.0f);
        event->eventFlags &= ~OBJECT_EVENT_FLAG_DAMAGE;
        TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
    }
    return HandleColliderObjectEvent(self, event);
}

// Puts the head in the fight with a full gauge, or ends the game's last fight.
void SetClockwerkHeadState(ClockwerkHead* self, s32 state)
{
    if (state == self->state) {
        return;
    }
    g_clockwerkHeadStateRequest = CLOCKWERK_HEAD_STATE_NONE;
    switch (state) {
    case CLOCKWERK_HEAD_STATE_FIGHT: {
        BossGauge* gauge = &g_bossGauge;
        gauge->segmentsLeft = gauge->segmentCount = CLOCKWERK_HEAD_GAUGE_SEGMENTS;
        gauge->cellsLeft = gauge->cellsPerSegment = CLOCKWERK_HEAD_GAUGE_CELLS_PER_SEGMENT;
        gauge->cellCount = CLOCKWERK_HEAD_HITS;
        gauge->fillTarget = 1.0f;
        gauge->fill = 0.0f;
        gauge->changedAt = -1.0f;
        SetWorldHudOwner(self->world, self);
        break;
    }
    case CLOCKWERK_HEAD_STATE_DEFEATED:
        MarkBossBeaten(EPISODE_COLD_HEART_OF_HATE);
        StartMemoryCardSave(&g_memoryCard);
        break;
    }
    self->state = state;
    self->stateStartTime = g_gameClock.time;
}
