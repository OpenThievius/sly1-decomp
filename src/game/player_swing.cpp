// SPDX-License-Identifier: CC0-1.0
// The player swinging on a hook (PLAYER_STATE_SWING): the pendulum, the stick's pushes and the pose that keeps
// the cane on the hook; then the contacts that hold him to a spire, a rail or a ledge.
#include "common.h"
#include "ramp_profile.h"
#include "class_id.h"
#include "game_clock.h"
#include "player_state.h"
#include "vu0.h"
#include "camera.h"
#include "world.h"
#include "player.h"
#include "pose_source.h"
#include "animation.h"
#include "value_range.h"
#include "aim_spot.h"
#include "path_curve_object.h"
#include "functions/base_object.h"
#include "functions/blend_animation.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/matrix.h"
#include "functions/transform_object.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/player_swing.h"
#include "functions/pose_source.h"
#include "functions/lu_solve.h"
#include "functions/character.h"
#include "functions/world_contacts.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "math_constants.h"
#include "scalar_math.h"
#include "mul_rotation.h"
#include "libm.h"
#include "normalize.h"

// How far the cane's tip must be from a released hook before it can be caught again; a released climbable is forgotten by
// the same distance.
#define RELEASED_GRAB_DISTANCE 50.0f
#define SWING_STICK_DEAD_ZONE 0.3f          // Player::stickLevel above which the stick counts
#define SWING_STICK_TOWARD_ANGLE DEGREES_TO_RADIANS(60.0f)   // either side of the heading: a push toward
#define SWING_STICK_AWAY_ANGLE DEGREES_TO_RADIANS(120.0f)    // beyond it: a push away

// The swing: its drag along and across the hook's way, the pushes, and the length from the hook to Sly.
f32 g_swingDrag = -0.25f;
f32 g_swingSidewaysDragPushing = -2.5f;
f32 g_swingSidewaysDrag = -1.0f;
f32 g_swingPushDuration = 0.25f;
f32 g_swingPushAcceleration[] = { 5.0f, 0.0f, 0.0f }; // only the first is used
QuadraticCurve g_swingPushByPeakHeightCurve = { { 0.5f, -0.01f, 0.0f } };
RampProfile g_swingLengthRamp = { 1000.0f, 0.0f, 0.25f, 5000.0f };
f32 g_swingLengthMin = 75.0f;
f32 g_swingLengthMax = 230.0f;
RampProfileHead g_swingTurnRamp = { 15.0f, 0.0f, 0.1f };
f32 g_swingTowardPushMaxTime = 1.4f;
f32 g_swingAwayPushMaxTime = 1.4f;
f32 g_swingPushReleaseDelay = 0.25f;
f32 g_swingStillAngle = 0.1f;
f32 g_swingResumeAngle = 0.4f;
f32 g_swingStillSpeed = 80.0f;
f32 g_swingResumeSpeed = 120.0f;
RampProfile g_swingPushWeightRamp = { 1.0f, 0.0f, 0.1f, 0.0f };
RampProfileHead g_swingTowardWeightRamp = { 4.0f, 0.0f, 0.1f };
f32 g_swingClipAngleRange = 1.7f;
f32 g_swingClipSpeedLimit = 3.0f;
f32 g_swingArmRoll = 3.5f;
f32 g_swingCaneRoll = -1.7f;
RampProfileHead g_swingArmOffsetRamp = { 3000.0f, 1000.0f, 0.15f };
RampProfileHead g_swingArmRotationRamp = { 30.0f, 10.0f, 0.15f };

// Builds the blend of the swing's clips (SwingClip), all idle to begin with.
void CreateSwingBlend(Collider* owner, BlendItemSlot* clips, BlendAnimation** out)
{
    BlendAnimation* blend;
    clips[SWING_CLIP_TOWARD].weight = 0.0f;
    clips[SWING_CLIP_AWAY].weight = 0.0f;
    clips[SWING_CLIP_IDLE].weight = 1.0f;
    BuildCombinedBlendAnimation(owner, sizeof(BlendItemSlot), PLAYER_SWING_CLIP_COUNT, clips, 0, NULL, NULL, &blend);
    SetBlendItemWeights(blend, sizeof(BlendItemSlot), PLAYER_SWING_CLIP_COUNT, clips);
    if (out) {
        *out = blend;
    }
}

// The sum of three responses, each times its impulse.
static inline Vu0::Vec CombineResponses(const Vec4& response0, const Vec4& response1, const Vec4& response2, const f32* impulse)
{
    Vu0::Vec weight0 = Vu0::Vec::LoadScalar(impulse[0]);
    Vu0::Vec term0 = Vu0::Vec::Of(response0);
    Vu0::Vec weight1 = Vu0::Vec::LoadScalar(impulse[1]);
    Vu0::Vec term1 = Vu0::Vec::Of(response1);
    Vu0::Vec weight2 = Vu0::Vec::LoadScalar(impulse[2]);
    Vu0::Vec term2 = Vu0::Vec::Of(response2);
    return Vu0::MulXSum3(term0, weight0, term1, weight1, term2, weight2);
}

// Shares the swing's acceleration at the hook (point) between the player and the body the hook hangs from:
// works out how the relative velocity there answers a unit impulse along each axis, solves for the impulse
// that causes target, and writes each body's linear and angular acceleration to out, in its parent's frame.
void SolveHookSwingImpulse(PlacedObject* playerBody, PlacedObject* anchorBody, Vec4* point, const Vec4* target,
                           ImpulseRow* out)
{
    Collider* bodies[2];
    Vec4 points[2];
    Vec4 axis;
    Vec4 torqueArm;
    Vec4 linearResponse;
    Vec4 angularResponse;
    ImpulseRow responses[2][3];
    Vec4 pointVelocity[2];
    Vec4 relativeResponse[3];
    f32 system[3][3];
    f32 factored[3][3];
    f32 wanted[3];
    f32 impulse[3];
    s32 bodyIndex;
    s32 axisIndex;

    bodies[0] = (Collider*)playerBody;
    bodies[1] = (Collider*)anchorBody;
    points[0] = playerBody->worldPos;
    points[1] = *point;
    s32 opposite = 1;   // the body that takes the impulse the other way
    for (axisIndex = 0; axisIndex < 3; axisIndex++) {
        for (bodyIndex = 0; bodyIndex < 2; bodyIndex++) {
            Collider* body = bodies[bodyIndex];
            axis = g_identityMatrix.r[axisIndex];
            if (bodyIndex == opposite) {
                Vu0::Set(axis, Vu0::MulX(Vu0::Vec::Of(axis), Vu0::Vec::Scalar(-1.0f)));
            }
            Vu0::Vec arm = Vu0::Sub(Vu0::Vec::Of(points[bodyIndex]), Vu0::Vec::Of(body->worldPos));
            Vu0::Set(torqueArm, Vu0::Cross(arm, Vu0::Vec::Of(axis)));
            Vu0::Set(linearResponse, Vu0::DivX(Vu0::Vec::Of(axis), Vu0::Vec::LoadScalar(body->mass)));
            ConstrainColliderWorldVector(body, &body->linearAnchor, &linearResponse,
                                          &responses[bodyIndex][axisIndex].linear, NULL);
            ApplyColliderInverseInertia(body, &torqueArm, &angularResponse);
            ConstrainColliderWorldVector(body, &body->angularAnchor, &angularResponse,
                                          &responses[bodyIndex][axisIndex].angular, NULL);
            ComputeColliderPointVelocity(body, point, &responses[bodyIndex][axisIndex], &pointVelocity[bodyIndex]);
        }
        Vu0::Q(relativeResponse[axisIndex]) = Vu0::Sub(Vu0::Vec::Of(pointVelocity[0]), Vu0::Vec::Of(pointVelocity[1])).q;
    }
    for (axisIndex = 0; axisIndex < 3; axisIndex++) {
        f32* systemRow = system[axisIndex];
        for (s32 column = 0; column < 3; column++) {
            Vu0::StoreX(systemRow[column], Vu0::Dot(Vu0::Vec::Of(g_identityMatrix.r[column]),
                                                    Vu0::Vec::Of(relativeResponse[axisIndex])).q);
        }
        wanted[axisIndex] = (*target)[axisIndex];
    }
    FactorMatrixLU(3, &system[0][0], &factored[0][0]);
    SolveTransposedLU(3, &factored[0][0], wanted, impulse);
    for (bodyIndex = 0; bodyIndex < 2; bodyIndex++) {
        Vu0::V(out[bodyIndex].linear) = CombineResponses(responses[bodyIndex][0].linear, responses[bodyIndex][1].linear,
                                                         responses[bodyIndex][2].linear, impulse);
        Vu0::V(out[bodyIndex].angular) = CombineResponses(responses[bodyIndex][0].angular, responses[bodyIndex][1].angular,
                                                          responses[bodyIndex][2].angular, impulse);
        TransformDirectionBetweenFrames(NULL, bodies[bodyIndex]->parent, &out[bodyIndex].linear, &out[bodyIndex].linear);
        TransformDirectionBetweenFrames(NULL, bodies[bodyIndex]->parent, &out[bodyIndex].angular, &out[bodyIndex].angular);
    }
}

// How much a push adds in dt to the swing's turning rate about the hook's y axis: negative for a push toward and
// positive for one away, or the other way round when he faces against the hook's direction.
static inline f32 ComputeSwingPush(Player* self, const Vec4& offset, const Vec4& across, f32 dt)
{
    f32 push = dt * g_swingPushAcceleration[0];
    if (self->subState == PLAYER_SUBSTATE_SWING_PUSH_TOWARD) {
        push = -push;
    }
    if (self->swingReversed) {
        push = -push;
    }
    f32 acrossSpeed = Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(across)));
    f32 fallAccel = -self->gravity.z;
    // How high above the hook the swing would rise from here: the push fades from full at 50 below the hook to none at
    // 50 above it.
    f32 peakHeight = (fallAccel * offset.z + acrossSpeed * (acrossSpeed * 0.5f)) / fallAccel;
    push *= g_unitRange.Limit(g_swingPushByPeakHeightCurve.Eval(peakHeight));
    return push;
}

// Works out the next step of the swing: a pendulum about the hook, with drag, the push of the stick and a
// length that eases to the reach of the arm and the cane. Stores the acceleration it takes in swingResponses.
void ComputePlayerSwingAcceleration(Player* self)
{
    Vec4 anchorPos;
    Vec4 offset;
    Vec4 anchorMotion;
    Vec4 dir;
    Mat3 anchorRot;
    Vec4 relativeVel;
    Vec4 across;
    Vec4 along;
    GetObjectWorldPosition(self->swingHook, &anchorPos);
    GetObjectWorldRotation(self->swingHook, &anchorRot);
    ComputeObjectMotionInFrame(self->swingHook->parent, NULL, &anchorPos, &anchorMotion, NULL, NULL, NULL);
    Vu0::Q(offset) = Vu0::Q(dir) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(anchorPos));
    f32 dist = NormalizeVector(dir, g_unitZVector);
    Vu0::Q(relativeVel) = Vu0::Sub(Vu0::Q(self->velocity), Vu0::Q(anchorMotion));
    f32 speed = SplitVectorAlongAxis(&relativeVel, &dir, &along, &across);
    // The swing as turning rates about the hook: his own motion's, and what gravity adds in a second.
    Vec4 swingNormal;
    Vec4 swingRate;
    Vu0::Set(swingNormal, Vu0::NormalizeOr(Vu0::Cross(Vu0::Q(dir), Vu0::Q(across)), Vu0::Q(g_unitXVector)));
    Vu0::Q(swingRate) = Vu0::MulX(Vu0::Q(swingNormal), Vu0::Scalar(Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(across))) / dist));
    Vec4 accel;     // first gravity's, across the way to him; at the end what he needs besides gravity
    Vu0::Set(accel, Vu0::Sub(Vu0::Q(self->gravity), Vu0::MulX(Vu0::Q(dir), Vu0::Dot(Vu0::Q(self->gravity), Vu0::Q(dir)))));
    Vec4 gravityNormal;
    Vu0::Set(gravityNormal, Vu0::NormalizeOr(Vu0::Cross(Vu0::Q(dir), Vu0::Q(accel)), Vu0::Q(g_unitYVector)));
    Vec4 gravityRate;
    Vu0::Q(gravityRate) = Vu0::MulX(Vu0::Q(gravityNormal), Vu0::Scalar(Vu0::ToFloat(Vu0::Length(Vu0::Q(accel))) / dist));
    // Drag, then the kick at the start of a push.
    f32 acrossDrag = self->subState == PLAYER_SUBSTATE_SWING_PUSH_TOWARD || self->subState == PLAYER_SUBSTATE_SWING_PUSH_AWAY
        ? g_swingSidewaysDragPushing : g_swingSidewaysDrag;
    Vec4 turnRate;
    Vec4 turnAlong;
    Vec4 turnAcross;
    Vu0::Q(turnRate) = Vu0::MulAddX(Vu0::Q(swingRate), Vu0::Q(gravityRate), Vu0::LoadScalar(g_gameClock.dt));
    SplitVectorAlongAxis(&turnRate, &anchorRot.r[1], &turnAlong, &turnAcross);
    f32 dt = g_gameClock.dt;
    Vu0::Q(turnRate) = Vu0::MulXSum(Vu0::Q(turnAlong), Vu0::Scalar(g_swingDrag * dt + 1.0f), Vu0::Q(turnAcross),
                                    Vu0::Scalar(acrossDrag * dt + 1.0f));
    if ((self->subState == PLAYER_SUBSTATE_SWING_PUSH_TOWARD || self->subState == PLAYER_SUBSTATE_SWING_PUSH_AWAY)
        && g_gameClock.time - self->subStateStartTime < g_swingPushDuration) {
        f32 push = ComputeSwingPush(self, offset, across, dt);
        Vu0::Q(turnRate) = Vu0::MulAddX(Vu0::Q(turnRate), Vu0::Q(anchorRot.r[1]), Vu0::Scalar(push));
    }
    // Ease the length, and keep the speed as it changes: a shorter swing turns faster.
    f32 lengthRate;
    f32 length = ApproachValueLimitingAcceleration(dist, speed, g_swingLengthMax - self->swingHook->tipOvershoot,
                                               g_gameClock.dt, &g_swingLengthRamp, &lengthRate);
    Vu0::Q(turnRate) = Vu0::MulX(Vu0::Q(turnRate), Vu0::Scalar(MinF(g_swingLengthMax, dist) / MaxF(g_swingLengthMin, length)));
    // The hook's velocity next step, with the pull of the springs its body hangs from.
    Vec4 anchorVel;
    if (self->hookAttachment) {
        Vec4 springLinear;
        Vec4 springAngular;
        PlacedObject* anchorBody = self->hookAttachment->target;
        PoseSource* source = anchorBody->positionSource;
        if (source && source->positionMode == POSE_SOURCE_MODE_SPRING) {
            Vec4 springPos;
            Vec4 springVel;
            source->vt->getPosition(source, 0.0f, &springPos, &springVel);
            ComputePositionSpringAcceleration(anchorBody, g_gameClock.dt, &springPos, &springVel, &springLinear);
            TransformDirectionBetweenFrames(anchorBody->parent, NULL, &springLinear, &springLinear);
        } else {
            springLinear = g_zeroVector;
        }
        source = anchorBody->rotationSource;
        if (source && source->rotationMode == POSE_SOURCE_MODE_SPRING) {
            Mat3 springRot;
            Vec4 springSpin;
            source->vt->getRotation(source, 0.0f, &springRot, &springSpin);
            ComputeRotationSpringAcceleration(anchorBody, g_gameClock.dt, &springRot, &springSpin, &springAngular);
            TransformDirectionBetweenFrames(anchorBody->parent, NULL, &springAngular, &springAngular);
        } else {
            springAngular = g_zeroVector;
        }
        u128 dtWeight = Vu0::LoadScalar(g_gameClock.dt);
        Vu0::Q(anchorVel) = Vu0::MulAddX2(Vu0::Q(anchorMotion), Vu0::Q(springLinear), dtWeight,
                                          Vu0::Cross(Vu0::Q(springAngular),
                                                     Vu0::Sub(Vu0::Q(anchorPos), Vu0::Q(anchorBody->worldPos))),
                                          dtWeight);
    } else {
        anchorVel = anchorMotion;
    }
    // Turn on by the mean of the old and new rates; the acceleration takes him to the velocity he has there.
    Vec4 stepTurn;
    Vec4 nextDir;
    Vec4 nextPos;       // set, but not used
    Vec4 nextVel;
    Mat3 stepRot;
    Vu0::Q(stepTurn) = Vu0::MulX(Vu0::Add(Vu0::Q(swingRate), Vu0::Q(turnRate)), Vu0::Scalar(g_gameClock.dt * 0.5f));
    BuildRotationFromVector(&stepTurn, &stepRot);
    Vu0::Q(nextDir) = Vu0::Rotate(stepRot, Vu0::Q(dir));
    Vu0::Q(nextPos) = Vu0::Add(Vu0::Q(anchorPos), Vu0::MulX(Vu0::Q(nextDir), Vu0::Scalar(length)));
    Vu0::Q(nextVel) = Vu0::Add(Vu0::Add(Vu0::Q(anchorVel),
                                        Vu0::Cross(Vu0::Q(turnRate), Vu0::MulX(Vu0::Q(nextDir), Vu0::Scalar(length)))),
                               Vu0::MulX(Vu0::Q(nextDir), Vu0::LoadScalar(lengthRate)));
    Vu0::Set(accel, Vu0::Sub(Vu0::DivX(Vu0::Sub(Vu0::Q(nextVel), Vu0::Q(self->velocity)),
                                       Vu0::LoadScalar(g_gameClock.dt)), Vu0::Q(self->gravity)));
    if (self->hookAttachment) {
        SolveHookSwingImpulse(self, self->hookAttachment->target, &anchorPos, &accel, self->swingResponses);
    } else {
        self->swingResponses[0].linear = accel;
    }
}

// The physics step on a hook: applies the swing's acceleration to the player and turns him so that he hangs
// from the hook, facing his heading.
void StepPlayerOnHook(Player* self)
{
    Vec4 anchorPos;
    Vec4 toAnchor;
    Mat3 lean;
    Mat3 heading;
    Mat3 target;
    AddColliderForce(self, &self->swingResponses[0].linear);
    GetObjectWorldPosition(self->swingHook, &anchorPos);
    Vu0::Q(toAnchor) = Vu0::Sub(Vu0::Q(anchorPos), Vu0::Q(self->worldPos));
    BuildShortestArcRotation(&g_unitZVector, &toAnchor, &lean);
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &heading);
    target = MulRotation(lean, heading);
    TurnColliderTowardRotation(self, g_gameClock.dt, &target, &g_swingTurnRamp);
}

// Applies the swing's pull to the body the hook hangs from.
void ApplySwingToHookBody(Player* self)
{
    AddColliderForce(self->hookAttachment->target, &self->swingResponses[1].linear);
    AddColliderTorque(self->hookAttachment->target, &self->swingResponses[1].angular);
}

// The angle of the swing from straight below the hook, in the upright plane of his heading.
static inline f32 ComputeSwingAngle(Player* self)
{
    Vec4 anchorPos;
    Vec4 toAnchor;
    Vec4 localDir;
    Mat3 headingRot;
    GetObjectWorldPosition(self->swingHook, &anchorPos);
    Vu0::Set(toAnchor, Vu0::NormalizeOr(Vu0::Sub(Vu0::Q(anchorPos), Vu0::Q(self->worldPos)), Vu0::Q(g_unitZVector)));
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &headingRot);
    Vu0::Q(localDir) = Vu0::RotateTransposed(headingRot, Vu0::Q(toAnchor));
    return WrapAngle(ArctangentOfRatio(localDir.z, localDir.x) - HALF_PI);
}

// Finds the sub-state the stick and the swing lead to. A push ends when the stick is let go or pushes the other way, or once
// it has been held for its longest time; the same way is then not pushed again (swingSpentPush) until the stick is let go
// or pushes the other way. Below the hook and slow, he hangs still.
static inline s32 ChooseSwingSubState(Player* self, s32 toward, s32 away, f32 swingAngle)
{
    s32 subState = self->subState;
    switch (subState) {
    case PLAYER_SUBSTATE_SWING_PUSH_TOWARD:
        if (away) {
            subState = PLAYER_SUBSTATE_SWING_PUSH_AWAY;
        } else if (toward) {
            if (g_swingTowardPushMaxTime < g_gameClock.time - self->subStateStartTime) {
                self->swingSpentPush = subState;
                subState = PLAYER_SUBSTATE_SWING;
            }
        } else if (g_swingPushReleaseDelay < g_gameClock.time - self->swingPushTime) {
            subState = PLAYER_SUBSTATE_SWING;
        }
        break;
    case PLAYER_SUBSTATE_SWING_PUSH_AWAY:
        if (toward) {
            subState = PLAYER_SUBSTATE_SWING_PUSH_TOWARD;
        } else if (away) {
            if (g_swingAwayPushMaxTime < g_gameClock.time - self->subStateStartTime) {
                self->swingSpentPush = subState;
                subState = PLAYER_SUBSTATE_SWING;
            }
        } else if (g_swingPushReleaseDelay < g_gameClock.time - self->swingPushTime) {
            subState = PLAYER_SUBSTATE_SWING;
        }
        break;
    case PLAYER_SUBSTATE_SWING:
        if (toward && self->swingSpentPush != PLAYER_SUBSTATE_SWING_PUSH_TOWARD) {
            self->swingSpentPush = PLAYER_SUBSTATE_NONE;
            subState = PLAYER_SUBSTATE_SWING_PUSH_TOWARD;
        } else if (away && self->swingSpentPush != PLAYER_SUBSTATE_SWING_PUSH_AWAY) {
            self->swingSpentPush = PLAYER_SUBSTATE_NONE;
            subState = PLAYER_SUBSTATE_SWING_PUSH_AWAY;
        } else if (fabsf(swingAngle) < g_swingStillAngle
                   && Vu0::ToFloat(Vu0::Length(Vu0::Vec::Of(self->velocity))) < g_swingStillSpeed) {
            subState = PLAYER_SUBSTATE_SWING_HANG_STILL;
        }
        break;
    case PLAYER_SUBSTATE_SWING_HANG_STILL:
        if (toward && self->swingSpentPush != PLAYER_SUBSTATE_SWING_PUSH_TOWARD) {
            self->swingSpentPush = PLAYER_SUBSTATE_NONE;
            subState = PLAYER_SUBSTATE_SWING_PUSH_TOWARD;
        } else if (away && self->swingSpentPush != PLAYER_SUBSTATE_SWING_PUSH_AWAY) {
            self->swingSpentPush = PLAYER_SUBSTATE_NONE;
            subState = PLAYER_SUBSTATE_SWING_PUSH_AWAY;
        } else if (fabsf(swingAngle) > g_swingResumeAngle
                   && Vu0::ToFloat(Vu0::Length(Vu0::Vec::Of(self->velocity))) > g_swingResumeSpeed) {
            subState = PLAYER_SUBSTATE_SWING;
        }
        break;
    }
    return subState;
}

// Blends the push and idle clips, and moves the clip to the swing's angle.
static inline void PoseSwingClips(Player* self, f32 swingAngle)
{
    f32 moveTarget;
    f32 towardTarget;
    switch (self->subState) {
    case PLAYER_SUBSTATE_SWING_PUSH_TOWARD:
        moveTarget = towardTarget = 1.0f;
        break;
    case PLAYER_SUBSTATE_SWING_PUSH_AWAY:
        moveTarget = 1.0f;
        towardTarget = 0.0f;
        break;
    case PLAYER_SUBSTATE_SWING:
        moveTarget = 0.0f;
        towardTarget = self->swingTowardWeight > 0.5f ? 1.0f : 0.0f;
        break;
    }
    self->swingPushWeight = ApproachValueWithRamp(self->swingPushWeight, moveTarget, g_gameClock.dt,
                                                  &g_swingPushWeightRamp.ramp, NULL);
    self->swingTowardWeight = ApproachValueWithRamp(self->swingTowardWeight, towardTarget, g_gameClock.dt,
                                                    &g_swingTowardWeightRamp, NULL);
    self->swingClips[SWING_CLIP_TOWARD].weight = self->swingPushWeight * self->swingTowardWeight;
    self->swingClips[SWING_CLIP_AWAY].weight = self->swingPushWeight * (1.0f - self->swingTowardWeight);
    self->swingClips[SWING_CLIP_IDLE].weight = 1.0f - self->swingPushWeight;
    SetBlendItemWeights(self->swingBlend, sizeof(BlendItemSlot), PLAYER_SWING_CLIP_COUNT, self->swingClips);
    f32 swingPhase = ClampBetween(swingAngle / g_swingClipAngleRange, -1.0f, 1.0f);
    self->stateAnimPlayer->speed = ClampToMagnitude((self->swingBlend->length * (swingPhase + 1.0f) * 0.5f
                                                     - self->stateAnimPlayer->time) / g_gameClock.dt,
                                                    g_swingClipSpeedLimit);
}

// The player's control while he swings: the stick within 60 degrees of his heading pushes the swing one
// way, beyond 120 the other.
void ControlPlayerOnHook(Player* self, PadRecord* pad)
{
    f32 stickHeading;
    s32 toward = 0;
    s32 away = 0;
    GetHookHeading(self, &self->heading);
    if (self->swingReversed) {
        self->heading = WrapAngle(self->heading + PI);
    }
    ComputeCameraRelativeStickHeading(g_camera, pad, CAMERA_RELATIVE_STICK_LEFT, &stickHeading);
    f32 stickOffset = WrapAngle(stickHeading - self->heading);
    if (self->stickLevel > SWING_STICK_DEAD_ZONE) {
        f32 stickAngle = fabsf(stickOffset);
        if (stickAngle < SWING_STICK_TOWARD_ANGLE) {
            toward = 1;
            self->swingPushTime = g_gameClock.time;
        } else if (stickAngle > SWING_STICK_AWAY_ANGLE) {
            away = 1;
            self->swingPushTime = g_gameClock.time;
        }
    } else {
        self->swingSpentPush = PLAYER_SUBSTATE_NONE;
    }
    f32 swingAngle = ComputeSwingAngle(self);
    SetPlayerState(self, PLAYER_STATE_SWING, ChooseSwingSubState(self, toward, away, swingAngle));
    ComputePlayerSwingAcceleration(self);
    if (self->hookAttachment) {
        ResetRootRestFrames(self->hookAttachment->target);
    }
    if (self->subState != PLAYER_SUBSTATE_SWING_HANG_STILL) {
        PoseSwingClips(self, swingAngle);
    }
}

// Lets the hook just let go of be caught again once the cane has left it, and forgets the climbable just let go of, which
// nothing keeps him from catching.
void ForgetReleasedGrabTargets(Player* self)
{
    HookSpot* hook = self->releasedHook;
    if (hook) {
        Vec4 hookPos;
        TransformPointBetweenFrames(hook->parent, NULL, &hook->pos, &hookPos);
        if (Vu0::Distance(self->caneTip->worldPos, hookPos) > RELEASED_GRAB_DISTANCE) {
            self->releasedHook = NULL;
            self->stateBits = 0;
        }
    } else if (self->releasedClimbable) {
        Vec4 localTip;
        Vec4 nearest;
        TransformPointBetweenFrames(NULL, self->releasedClimbable->parent, &self->caneTip->worldPos, &localTip);
        PathCurve* curve = self->releasedClimbable->curve;
        if (curve->vt->findNearestNearLength) {
            curve->vt->findNearestNearLength(curve, &localTip, self->releasedClimbablePos, NULL, &nearest, NULL,
                                             NULL, &self->releasedClimbablePos);
        }
        // Bug: measures how far the point is from the origin of the climbable's parent, not from the cane's tip.
        if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(nearest), Vu0::Q(nearest))) > RELEASED_GRAB_DISTANCE * RELEASED_GRAB_DISTANCE) {
            self->releasedClimbable = NULL;
        }
    }
}

// Forces the contacts between the collider and the one that carries node, or stops forcing them.
void SetContactForcedWithOwner(Collider* self, BaseObject* node, s32 hold)
{
    BaseObject* owner = node;
    while (owner && (owner->desc->flags & CLASS_FLAG_COLLIDER) == 0) {
        owner = owner->parent;
    }
    if (owner && IsObjectAttached(owner)) {
        Collider* root = (Collider*)((Collider*)owner)->root;
        SetContactPairFlags(self->world, self->contacts, root->contacts, hold ? CONTACT_PAIR_FORCED : 0,
                            hold ? 0 : CONTACT_PAIR_FORCED);
    }
    self->stateBits = 0;
}

#define FLOOR_CONTACT_DISTANCE 0.0001f  // a floor counts once he is this near above it

// The axes the contacts hold the player along, and how far he is held from the planes across them, in those axes,
// climbPoseOffset included.
struct PlayerContactFrame {
    Vec4 fromOrigin;
    Mat3 axes;
};

// Adds the contact at point that flags (PlayerContactAxes) ask for along an axis of the frame, 0 to 2: one that holds him
// both ways, or a floor once he has come down to it. The flags of the three axes are consecutive bits. A floor along z is
// the player's ground, which the probe vertex marks.
static inline void AddAxisContact(Player* self, s32 flags, s32 axis, Collider* owner, Vec4* point,
                                  const PlayerContactFrame& frame, BodyContact** head)
{
    s32 hold = flags & (PLAYER_CONTACT_HOLD_X << axis);
    if (hold || ((flags & (PLAYER_CONTACT_FLOOR_X << axis)) && frame.fromOrigin[axis] < FLOOR_CONTACT_DISTANCE)) {
        CreatePooledContact(self, owner, point, &frame.axes.r[axis], frame.fromOrigin[axis],
                            hold ? CONTACT_KIND_TWO_SIDED : CONTACT_KIND_ONE_SIDED,
                            axis == 2 && !hold ? self->probeVertex : NULL, NULL, head);
    }
}

// Holds the player to the collider that carries node: a contact at point, a place on him in the world, for each axis that
// PlayerContactAxes flags ask for, against the plane through origin. The axes are the world's, or a frame
// with x along axis. The player falls when node is no longer attached.
void AddPlayerObjectContacts(Player* self, s32 flags, BaseObject* node, Vec4* origin, Vec4* axis, Vec4* point)
{
    PlayerContactFrame frame;
    if (!IsObjectAttached(node)) {
        SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
        return;
    }
    BaseObject* owner = node;
    while (owner && (owner->desc->flags & CLASS_FLAG_COLLIDER) == 0) {
        owner = owner->parent;
    }
    // The contacts join the row of the owner's root, or the player's extra contacts.
    BodyContact** last;
    BodyContact** head;
    if (owner) {
        ContactRow* row = self->contacts->head;
        PlacedObject* root = ((Collider*)owner)->root;
        while (row && row->other != root) {
            row = row->next;
        }
        head = &row->head;
        last = row->mirrorHead;
    } else {
        last = &self->extraContacts;
        head = last;
    }
    if (axis) {
        BuildBasisFromXAndZHint(axis, &g_unitZVector, &frame.axes);
    } else {
        frame.axes = g_identityMatrix;
    }
    Vu0::Q(frame.fromOrigin) = Vu0::Sub(Vu0::Add(Vu0::Q(*point), Vu0::Q(self->climbPoseOffset)), Vu0::Q(*origin));
    Vu0::Q(frame.fromOrigin) = Vu0::RotateTransposed(frame.axes, Vu0::Q(frame.fromOrigin));
    AddAxisContact(self, flags, 0, (Collider*)owner, point, frame, head);
    AddAxisContact(self, flags, 1, (Collider*)owner, point, frame, head);
    AddAxisContact(self, flags, 2, (Collider*)owner, point, frame, head);
    *last = *head;
}

// Finds the heading of the hook the player hangs from: that of its x axis.
void GetHookHeading(Player* self, f32* heading)
{
    Vec4 axis;
    HookSpot* hook = self->swingHook;
    TransformDirectionBetweenFrames(hook->parent, NULL, &hook->rot.r[0], &axis);
    *heading = ArctangentOfRatio(axis.y, axis.x);
}

// The pose that keeps the cane's tip on the hook, in the player's frame: the arm points from the shoulder
// to the hook, and is moved so that the tip reaches tipOvershoot past it.
void ComputeHookArmPose(Player* self, Vec4* armPos, Mat3* armRot, Mat3* caneRot)
{
    Vec4 hookPoint;
    Vec4 shoulder;
    Vec4 gap;
    Mat3 arc;
    Mat3 tilt;
    HookSpot* hook = self->swingHook;
    PlacedObject* upperArm = self->rightHand->linkRecord->upperSegment;
    TransformPointBetweenFrames(hook->parent, self, &hook->pos, &hookPoint);
    TransformPointBetweenFrames(NULL, self, &upperArm->worldPos, &shoulder);
    Vu0::Q(gap) = Vu0::Sub(Vu0::Q(hookPoint), Vu0::Q(shoulder));
    BuildShortestArcRotation(&g_unitXVector, &gap, &arc);
    u128 reach = Vu0::LoadScalar(self->swingHook->tipOvershoot);
    Vu0::V(hookPoint) = Vu0::MulAddX(Vu0::Vec::Of(hookPoint),
                                     Vu0::NormalizeOr(Vu0::Vec::Of(gap), Vu0::Vec::Of(g_zeroVector)), Vu0::Vec::Of(reach));
    BuildAxisAngleMatrix(&g_unitXVector, g_swingArmRoll, &tilt);
    *armRot = MulRotation(arc, tilt);
    BuildAxisAngleMatrix(&g_unitXVector, g_swingCaneRoll, caneRot);
    u128 tipInArm = Vu0::Add(Vu0::Q(self->cane->pos), Vu0::Rotate(*caneRot, Vu0::Q(self->caneTip->pos)));
    Vec4 tipPos;
    Vu0::Q(tipPos) = Vu0::Add(Vu0::Q(self->rightHand->pos), Vu0::Rotate(*armRot, tipInArm));
    Vu0::Q(*armPos) = Vu0::Add(Vu0::Q(self->rightHand->pos), Vu0::Sub(Vu0::Q(hookPoint), Vu0::Q(tipPos)));
}

// Poses the arm and the cane on the hook, easing out the difference from the pose he caught it in.
void UpdateHookArmPose(Player* self)
{
    Vec4 armPos;
    Mat3 armRot;
    Mat3 caneRot;
    ComputeHookArmPose(self, &armPos, &armRot, &caneRot);
    Vu0::Q(self->swingArmOffset) = ApproachPointWithRamp(Vu0::Q(self->swingArmOffset), Vu0::Q(g_zeroVector),
                                                         g_gameClock.dt, &g_swingArmOffsetRamp, NULL);
    ApproachRotationWithRamp(&self->swingArmRotation, &g_identityMatrix, &g_swingArmRotationRamp,
                             g_gameClock.dt, &self->swingArmRotation, NULL);
    ApproachRotationWithRamp(&self->swingCaneRotation, &g_identityMatrix, &g_swingArmRotationRamp,
                             g_gameClock.dt, &self->swingCaneRotation, NULL);
    Vu0::Q(self->hookHandPose->pos) = Vu0::Add(Vu0::Q(armPos), Vu0::Q(self->swingArmOffset));
    self->hookHandPose->rot = MulRotation(self->swingArmRotation, armRot);
    self->hookCanePose->rot = MulRotation(self->swingCaneRotation, caneRot);
    ApplyPoseSource(self->hookHandPose, 1);
    ApplyPoseSource(self->hookCanePose, 1);
}

// The player's rotation and spin at a time: on a hook they follow from his own motion, else from his turn
// toward his heading.
void GetPlayerRotationAt(Player* self, f32 time, Mat3* rot, Vec4* angularVel)
{
    if (self->state == PLAYER_STATE_SWING) {
        GetPlacedObjectRotationAhead(self, time, rot, angularVel);
    } else {
        GetCharacterRotationAt(self, rot, angularVel, time);
    }
}
