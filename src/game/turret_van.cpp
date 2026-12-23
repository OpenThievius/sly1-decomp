// SPDX-License-Identifier: CC0-1.0
// The Cooper Van with its roof turret, in A Hazardous Path: Sly aims and fires the turret while the van drives
// itself, and is thrown off when he is hit without a lucky charm.
#include "common.h"
#include "unaligned_word.h"
#include "pad_record.h"
#include "game_clock.h"
#include "hit_request.h"
#include "hit_kind.h"
#include "player_state.h"
#include "vu0.h"
#include "screen_element.h"
#include "controllable.h"
#include "shapes.h"
#include "path_curve_object.h"
#include "object_link.h"
#include "object_message.h"
#include "camera.h"
#include "collider.h"
#include "state_walker.h"
#include "pose_source.h"
#include "ramp_profile.h"
#include "path_curve.h"
#include "scalar_math.h"
#include "collider_pose.h"
#include "value_range.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/game_progress.h"
#include "functions/matrix.h"
#include "functions/pad_input.h"
#include "functions/vehicle.h"
#include "functions/explosive_hat.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/state_walker.h"
#include "functions/controllable.h"
#include "functions/character.h"
#include "functions/math_helpers.h"
#include "functions/world.h"
#include "functions/material.h"
#include "functions/aim_reticle.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/cosine.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/screen_element_set.h"
#include "functions/turret_van.h"
#include "math_constants.h"
#include "mul_rotation.h"
#include "level_data_ids.h"

// TurretVan::turretMode.
enum TurretVanMode {
    TURRET_VAN_MODE_OFF = 0,
    TURRET_VAN_MODE_READY = 1,  // aiming and firing
    TURRET_VAN_MODE_HIT = 2,    // a lucky charm has taken a hit: Sly reels until the clip ends, or Cross is
                                // pressed at the right moment
    TURRET_VAN_MODE_THROWN = 3, // hit without a charm: Sly is off the van
};

#define TURRET_VAN_FIRE_BUTTON PAD_BUTTON_SQUARE
#define TURRET_VAN_RECOVER_BUTTON PAD_BUTTON_CROSS

#define TURRET_VAN_TINT_COLOR 0x800000A0 // red, as an Rgba word

ObjectLink g_turretVanLinks[] = {
    { 0, TURRET_VAN_GRAPH_ID, offsetof(TurretVan, stateGraph) },
    { OBJECT_LINK_NO_START, TURRET_VAN_GUN_ID, offsetof(TurretVan, gun) },
    { OBJECT_LINK_NO_START, TURRET_VAN_MOUNT_ID, offsetof(TurretVan, turretMount) },
    { OBJECT_LINK_NO_START, BODY_ID, offsetof(TurretVan, riderBody) },
    { OBJECT_LINK_NO_START, TURRET_VAN_RIDER_ID, offsetof(TurretVan, playerFrameObject) },
    { OBJECT_LINK_OPTIONAL, CHARM_DISPLAY0_ID, offsetof(TurretVan, collector.charmDisplays[0]) },
    { OBJECT_LINK_OPTIONAL, CHARM_DISPLAY1_ID, offsetof(TurretVan, collector.charmDisplays[1]) },
    { OBJECT_LINK_OPTIONAL, CHARM_DISPLAY2_ID, offsetof(TurretVan, collector.charmDisplays[2]) },
    { OBJECT_LINK_NO_START, CHARM_ANCHOR_ID, offsetof(TurretVan, collector.charmAnchor) },
    { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START, TURRET_VAN_PATH_FRAME_ID,
      offsetof(TurretVan, pathFrameObject) }
};
f32 g_turretVanRecoverPressWindow = 0.15f;
RampProfileHead g_turretVanRotationRamp = { 30.0f, 0.0f, 0.5f };
f32 g_turretVanAimShare = 0.5f; // how much of the gun's turn Sly's body follows
PaddedQuadratic g_turretVanSpringRampCurve = { { 0.0f, 2.0f, 0.0f } };
f32 g_turretVanPositionSpring = 6.0f;
f32 g_turretVanRotationSpring = 3.0f;
PaddedQuadratic g_turretVanTintFadeCurve = { { 1.0f, 0.0f, -0.75f } };
PaddedQuadratic g_turretVanTintPulseCurve = { { 0.7f, 0.3f, 0.0f } };
Vec4 g_turretVanThrowPoint = { -300.0f, 0.0f, 200.0f, 0.0f };
f32 g_turretVanThrowApexHeight = 150.0f;

void InitTurretVan(TurretVan* self)
{
    InitVehicle(self);
    self->pulseStartTime = -10.0f;
}

void StartTurretVan(TurretVan* self)
{
    StartVehicle(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_turretVanLinks), g_turretVanLinks);
    self->stateWalker = CreateStateWalker(self->stateGraph, self, STATE_WALKER_KEY_NONE, 0);
    AddOffsetPoseSource(self->riderBody, POSE_SOURCE_KEY_PART_OFFSET, &self->riderPose);
    self->riderPose->positionMode = POSE_SOURCE_MODE_RAMP_HOLD;
    self->riderPose->rotationMode = POSE_SOURCE_MODE_RAMP_HOLD;
    self->riderBody->descriptor()->chooseActivePoseSources(self->riderBody);
    TransformPointBetweenFrames(NULL, self->gun, &self->riderBody->worldPos, &self->riderOffset);
    SetTurretVanMode(self, TURRET_VAN_MODE_READY);
    self->paceChangeTime = F32_MAX;
    AimReticle* reticle = &g_aimReticle;
    STORE_FLOAT(&reticle->alphaScale, 0.0f);
    reticle->icon = FindMaterial(RETICLE_ICON);
}

// Fires with Square, or recovers from a hit with Cross, and points the gun, the turret and Sly at the
// reticle.
void ControlTurretVan(TurretVan* self, PadRecord* pad, f32 dt)
{
    s32 currentKey;
    s32 targetKey;
    Mat3 rot;
    Vec4 aimPoint;
    Vec4 offset;
    f32 angle;
    ControlVehicle(self, pad, dt);
    GetStateWalkerCurrentKey(self->stateWalker, &currentKey);
    GetStateWalkerTargetKey(self->stateWalker, &targetKey);
    switch (self->turretMode) {
    case TURRET_VAN_MODE_READY:
        if ((pad->buttons & TURRET_VAN_FIRE_BUTTON) != 0) {
            SetStateWalkerTarget(self->stateWalker, TURRET_VAN_KEY_FIRE);
        } else {
            SetStateWalkerTarget(self->stateWalker, TURRET_VAN_KEY_READY);
        }
        break;
    case TURRET_VAN_MODE_HIT:
        if (currentKey == TURRET_VAN_KEY_READY) {
            self->descriptor()->finishHit(self);
        } else {
            if ((pad->pressed & TURRET_VAN_RECOVER_BUTTON) != 0) {
                ClearPadPressedBits(pad, TURRET_VAN_RECOVER_BUTTON);
                self->recoverPressTime = g_gameTime;
            }
            if (self->pressArmed != 0 && g_gameTime - self->recoverPressTime < g_turretVanRecoverPressWindow) {
                self->descriptor()->finishHit(self);
                TeleportStateWalker(self->stateWalker, TURRET_VAN_KEY_READY);
                GetStateWalkerCurrentKey(self->stateWalker, &currentKey);
                GetStateWalkerTargetKey(self->stateWalker, &targetKey);
            }
        }
        break;
    }
    if (currentKey == TURRET_VAN_KEY_READY || currentKey == TURRET_VAN_KEY_FIRE) {
        if (targetKey == STATE_WALKER_KEY_NONE || targetKey == TURRET_VAN_KEY_READY || targetKey == TURRET_VAN_KEY_FIRE) {
            if (self->turretMode == TURRET_VAN_MODE_HIT) {
                pad = &g_blankPadRecord;
            }
            SteerTurretVanReticle(&g_aimReticle, pad);
            // The turret turns about the van's up axis with the camera
            rot.r[2] = self->worldRot.r[2];
            u128 side = Vu0::NormalizeOr(Vu0::Cross(Vu0::Q(rot.r[2]), Vu0::Q(g_camera->forward)), Vu0::Q(self->worldRot.r[1]));
            Vu0::Q(rot.r[1]) = side;
            Vu0::Q(rot.r[0]) = Vu0::Cross(side, Vu0::Q(rot.r[2]));
            TransformRotationBetweenFrames(NULL, self->turretMount->parent, &rot, &rot);
            ApproachRotationWithRamp(&self->turretMount->rot, &rot, &g_turretVanRotationRamp, dt, &rot, NULL);
            self->turretMount->descriptor()->setRotation(self->turretMount, &rot);
            // The gun points at the reticle
            UnprojectCameraPoint(g_camera, &g_aimReticle.aim.x, &aimPoint);
            Vu0::Q(offset) = Vu0::Sub(Vu0::Q(aimPoint), Vu0::Q(self->gun->worldPos));
            BuildBasisFromXAndZHint(&offset, &g_unitZVector, &rot);
            TransformRotationBetweenFrames(NULL, self->gun->parent, &rot, &rot);
            self->gun->descriptor()->setRotation(self->gun, &rot);
            // Sly's body follows it part of the way
            u128 restOffset = Vu0::Q(self->riderOffset);
            u128 turnedOffset = Vu0::RotateXyz(rot, restOffset);
            Vu0::Q(offset) = Vu0::MulX(Vu0::Sub(turnedOffset, restOffset), Vu0::LoadScalar(g_turretVanAimShare));
            Mat3 turn;
            Vec4 axis;
            TransformDirectionBetweenFrames(self->gun->parent, self->riderBody->parent, &offset, &self->riderPose->pos);
            ComputeTurnBetweenRotations(&self->gun->initialRot, &rot, &turn);
            TransformRotationBetweenFrames(self->gun->parent, self->riderBody->parent, &turn, &turn);
            ConvertMatrixToAxisAngle(&turn, &angle, &axis);
            BuildAxisAngleMatrix(&axis, g_turretVanAimShare * angle, &self->riderPose->rot);
            ResetRootRestFrames(self);
        }
    }
}

// Hits the van with whatever harmful it touches. Sly's body is loose after a hit and stiffens again within half a
// second.
void UpdateTurretVan(TurretVan* self, f32 dt)
{
    HitRequest request;
    UpdateVehicle(self, dt);
    if (self->hittingPartContacts) {
        for (BodyContact* contact = self->hittingPartContacts; contact; contact = contact->next) {
            s32 selfIsSecond = (contact->end[0].body != self);
            Collider* part = contact->end[1 - selfIsSecond].part;
            while (part && part->partMode == PART_MODE_NONE) {
                part = (Collider*)part->parent;
            }
            if (part && (part->partMode == PART_MODE_COPY || part->partMode == PART_MODE_MOVE)) {
                InitHitRequest(&request, HIT_KIND_KNOCKBACK, part);
                while (part) {
                    if (part->descriptor()->prepareHit(part, contact, &request) != 0) {
                        break;
                    }
                    part = (Collider*)part->parent;
                }
                self->descriptor()->applyHit(self, &request);
            }
        }
        FreePooledContactChain(self->world, self->hittingPartContacts);
        self->hittingPartContacts = NULL;
    }
    f32 sincePulse = g_gameClock.time - self->pulseStartTime;
    f32 springScale = g_unitRange.Limit(g_turretVanSpringRampCurve.Eval(sincePulse));
    SetScaledPositionSpring(self->riderBody, springScale * g_turretVanPositionSpring);
    SetScaledRotationSpring(self->riderBody, springScale * g_turretVanRotationSpring);
    if (self->pulseActive != 0 && self->turretMode != TURRET_VAN_MODE_HIT && g_gameClock.time - self->pulseFadeStart > 2.0f) {
        self->pulseActive = 0;
    }
}

// Moves pathFrameObject along the path with the van, turned as the path runs.
void RecomputeTurretVanFrame(TurretVan* self)
{
    RecomputeVehicleFrame(self);
    if (self->path && self->pathFrameObject) {
        Vec4 pos;
        Vec4 dir;
        Mat3 restRot;
        Mat3 frameRot;
        PathCurve* curve = self->path->curve;
        void (*sampleAtTime)(PathCurve*, f32, Vec4*, Vec4*) = curve->vt->sampleAtTime;
        if (sampleAtTime) {
            sampleAtTime(curve, self->pathTime, &pos, &dir);
        }
        ComputeTurnBetweenRotations(&self->initialRot, &self->pathFrameObject->initialRot, &restRot);
        BuildBasisFromXAndZHint(&dir, &g_unitZVector, &frameRot);
        Mat3 turned;
        MulRotationThenSet(&turned, restRot, frameRot);
        frameRot = turned;
        self->pathFrameObject->descriptor()->setPosition(self->pathFrameObject, &pos);
        self->pathFrameObject->descriptor()->setRotation(self->pathFrameObject, &frameRot);
    }
}

void HandleTurretVanActivation(TurretVan* self, s32 active)
{
    HandleVehicleActivation(self, active);
    if (active) {
        AimReticle* reticle = &g_aimReticle;
        reticle->vt->setMode(reticle, SCREEN_ELEMENT_MODE_SHOWN);
        Vu0::Q(reticle->aim) = Vu0::FromFloats(0.0f, 0.0f, 2000.0f);
    } else {
        g_aimReticle.vt->setMode(&g_aimReticle, SCREEN_ELEMENT_MODE_HIDDEN);
        self->pulseActive = 0;
    }
}

// Draws the van, flashing red after a hit; the flash fades out once Sly has recovered.
void DrawTurretVanTree(TurretVan* self, Camera* camera, FadedTransform* transform)
{
    Rgba color;
    Rgba tint;
    tint.word = TURRET_VAN_TINT_COLOR;
    if (self->pulseActive) {
        f32 fade;
        if (self->turretMode != TURRET_VAN_MODE_HIT) {
            fade = (g_gameClock.time - self->pulseFadeStart) * 0.5f;
        } else {
            fade = 0.0f;
        }
        f32 wave = Cosine((g_gameClock.time - self->pulseStartTime) * 10.0f);
        f32 fadeWeight = g_unitRange.Limit(g_turretVanTintFadeCurve.Eval(fade));
        f32 waveWeight = g_unitRange.Limit(g_turretVanTintPulseCurve.Eval(wave));
        f32 tintWeight = fadeWeight * waveWeight;
        f32 baseWeight = 1.0f - tintWeight;
        color.r = (u8)(baseWeight * g_defaultOutlineColor.r + tintWeight * tint.r);
        color.g = (u8)(baseWeight * g_defaultOutlineColor.g + tintWeight * tint.g);
        color.b = (u8)(baseWeight * g_defaultOutlineColor.b + tintWeight * tint.b);
        color.a = g_defaultOutlineColor.a;
    } else {
        color = g_defaultOutlineColor;
    }
    SetObjectTreeOutlineColor(self, color.word);
    DrawPlacedObjectTree(self, camera, transform);
}

// Captures the van's pose for the camera, which follows the gun.
void CaptureTurretVanPose(TurretVan* self, f32 dt, ColliderPose* pose)
{
    CaptureVehiclePose(self, dt, pose);
    pose->position = self->gun->worldPos;
}

s32 IsTurretVanImmuneToHit(TurretVan* self)
{
    if (self->turretMode != TURRET_VAN_MODE_READY || self->pulseActive != 0 || IsPadSelectFlagHeld(self->world)) {
        return 1;
    }
    return 0;
}

s32 GetTurretVanHitPhase(TurretVan* self)
{
    return self->pulseActive ? HIT_PHASE_HURT : HIT_PHASE_NONE;
}

void FinishTurretVanHit(TurretVan* self)
{
    FinishControllableHit(self);
    SetTurretVanMode(self, TURRET_VAN_MODE_READY);
}

// HitRequest::onHit of the hit that throws the player off: he flies backward to a point behind the van.
void ThrowPlayerFromTurretVan(PlacedObject* van, Player* player)
{
    Vec4 landingPoint;
    Vec4 velocity;

    TransformPointBetweenFrames(van, NULL, &g_turretVanThrowPoint, &landingPoint);
    ComputeColliderJumpVelocity(player, &landingPoint, &velocity, g_turretVanThrowApexHeight);
    player->descriptor()->setVelocity(player, &velocity);
    f32 flightHeading = ArctangentOfRatio(velocity.y, velocity.x);
    player->heading = WrapAngle(flightHeading + PI);
    TurnCharacterTowardHeading(player);
    SetPlayerState(player, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK);
}

// A lucky charm takes the hit; without one the player takes the place of his figure in the turret and is
// thrown off.
s32 ApplyHitToTurretVan(TurretVan* self, HitRequest* request)
{
    HitRequestOrNotice message;

    if (self->descriptor()->isImmuneToHit(self, request->kind)) {
        return 0;
    }
    if (HasLuckyCharm()) {
        self->pulseActive = 1;
    }
    self->pulseStartTime = g_gameTime;
    if (HasLuckyCharm() || !g_player) {
        SetTurretVanMode(self, TURRET_VAN_MODE_HIT);
    } else {
        g_player->desc->addToParent(g_player);
        g_player->descriptor()->copyFrameFrom(g_player, self->playerFrameObject);
        self->playerFrameObject->desc->removeFromParent(self->playerFrameObject);
        SetControllableEnabled(g_player, 1);
        SetPlayerState(g_player, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
        ActivateControllable(g_player);
        SetTurretVanMode(self, TURRET_VAN_MODE_THROWN);
        InitHitRequest(&message.request, HIT_KIND_KNOCKBACK, self);
        Player* receiver = g_player;
        message.request.onPlayerHit = (PlayerHitReactionFn)ThrowPlayerFromTurretVan;
        receiver->descriptor()->applyHit(receiver, &message.request);
    }
    message.notice.receiver = self;
    message.notice.source = request->source;
    self->desc->sendNotification(self, OBJECT_NOTIFY_HIT, &message.notice);
    return 1;
}

void HandleTurretVanNotification(TurretVan* self, s32 kind, ObjectNotice* notice)
{
    if (kind == OBJECT_NOTIFY_ANIMATION_MARKER) {
        StateWalker* walker = self->stateWalker;
        AnimationPlayer* source = notice->player;
        if (walker && source == walker->animationPlayer) {
            switch (notice->code) {
            case ANIMATION_MARKER_PRESS_ARM:
                self->pressArmed = 1;
                break;
            case ANIMATION_MARKER_PRESS_DISARM:
                self->pressArmed = 0;
                break;
            }
        }
    }
    HandleVehicleNotification(self, kind, notice);
}

void ExtractTurretVanContacts(TurretVan* self)
{
    ExtractContactsByPartMode(self, &self->hittingPartContacts);
}

// Pickups come to the van only while it is ready.
void SetTurretVanMode(TurretVan* self, s32 mode)
{
    if (mode == self->turretMode) {
        return;
    }
    switch (self->turretMode) {
    case TURRET_VAN_MODE_HIT:
    case TURRET_VAN_MODE_THROWN:
        self->pulseFadeStart = g_gameClock.time;
        break;
    }
    switch (mode) {
    case TURRET_VAN_MODE_OFF:
        SetStateWalkerTarget(self->stateWalker, TURRET_VAN_KEY_OFF);
        break;
    case TURRET_VAN_MODE_READY:
        SetStateWalkerTarget(self->stateWalker, TURRET_VAN_KEY_READY);
        break;
    case TURRET_VAN_MODE_HIT:
        TeleportStateWalker(self->stateWalker, TURRET_VAN_KEY_HIT);
        self->pulseFadeStart = F32_MAX;
        break;
    case TURRET_VAN_MODE_THROWN:
        TeleportStateWalker(self->stateWalker, TURRET_VAN_KEY_THROWN);
        self->pulseFadeStart = F32_MAX;
        break;
    }
    switch (mode) {
    case TURRET_VAN_MODE_OFF:
    case TURRET_VAN_MODE_HIT:
    case TURRET_VAN_MODE_THROWN:
        self->collector.pickupReachActive = 0;
        break;
    default:
        self->collector.pickupReachActive = 1;
        break;
    }
    self->turretMode = mode;
    self->turretModeTime = g_gameClock.time;
}
