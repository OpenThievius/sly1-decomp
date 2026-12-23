// SPDX-License-Identifier: CC0-1.0
// The player swinging on a hook (PLAYER_STATE_SWING): the pendulum, the stick's pushes and the pose that keeps
// the cane on the hook; then the contacts that hold him to a spire or a rail.
#include "common.h"
#include "ramp_profile.h"
#include "class_id.h"
#include "game_clock.h"
#include "player_state.h"
#include "vu0.h"
#include "camera.h"
#include "world.h"
#include "controllable.h"
#include "pose_source.h"
#include "animation.h"
#include "value_range.h"
#include "transform_object.h"
#include "path_curve_object.h"
#include "functions/base_object.h"
#include "functions/blend_animation.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/matrix.h"
#include "functions/oscillator.h"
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

// How far the cane's tip must leave a hook or climbable let go of before it can be caught again.
#define RELEASED_GRAB_DISTANCE 50.0f
#define SWING_STICK_DEAD_ZONE 0.3f          // Player::stickLevel above which the stick counts
#define SWING_STICK_TOWARD_ANGLE DEGREES_TO_RADIANS(60.0f)   // either side of the heading: a push toward
#define SWING_STICK_AWAY_ANGLE DEGREES_TO_RADIANS(120.0f)    // beyond it: a push away

// The swing: its drag along and across the hook's way, the pushes, and the length from the hook to Sly.
f32 g_swingDrag = -0.25f;
f32 g_swingSidewaysDragPushing = -2.5f;
f32 g_swingSidewaysDrag = -1.0f;
f32 g_swingPushDuration = 0.25f;
f32 g_swingPushAcceleration[] = { 5.0f, 0.0f, 0.0f };
f32 g_swingPushByPeakHeightCurve[] = { 0.5f, -0.01f, 0.0f };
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

// A vector read by component.
struct __attribute__((aligned(16))) VectorComponents {
    f32 v[4];
};

// Shares the swing's acceleration at the hook (point) between the player and the body the hook hangs from:
// works out how the relative velocity there answers a unit impulse along each axis, solves for the impulse
// that causes target, and writes each body's linear and angular acceleration to out, in its parent's frame.
void SolveHookSwingImpulse(PlacedObject* playerBody, PlacedObject* anchorBody, Vec4* point,
                           const VectorComponents* target, ImpulseRow* out)
{
    PlacedObject* bodies[2];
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
    s32 opposite = 1;   // the body that takes the impulse the other way

    bodies[0] = playerBody;
    bodies[1] = anchorBody;
    points[0] = playerBody->worldPos;
    points[1] = *point;
    for (axisIndex = 0; axisIndex < 3; axisIndex++) {
        for (bodyIndex = 0; bodyIndex < 2; bodyIndex++) {
            Collider* body = (Collider*)bodies[bodyIndex];
            axis = g_identityMatrix.r[axisIndex];
            if (bodyIndex == opposite) {
                Vu0::Q(axis) = Vu0::MulX(Vu0::Vec::Of(axis), Vu0::Vec::Scalar(-1.0f)).q;
            }
            Vu0::Vec pointPos = Vu0::Vec::Of(points[bodyIndex]);
            Vu0::Vec center = Vu0::Vec::Of(body->worldPos);
            Vu0::Vec arm = Vu0::Sub(pointPos, center);
            Vu0::Set(torqueArm, Vu0::Cross(arm, Vu0::Vec::Of(axis)).q);
            Vu0::Vec mass = Vu0::Vec::LoadScalar(body->mass);
            Vu0::Set(linearResponse, Vu0::DivX(Vu0::Vec::Of(axis), mass).q);
            ConstrainColliderWorldVector(body, &body->linearAnchor, &linearResponse,
                                          &responses[bodyIndex][axisIndex].linear, NULL);
            ApplyColliderInverseInertia(body, &torqueArm, &angularResponse);
            ConstrainColliderWorldVector(body, &body->angularAnchor, &angularResponse,
                                          &responses[bodyIndex][axisIndex].angular, NULL);
            ComputeColliderPointVelocity(body, point, &responses[bodyIndex][axisIndex], &pointVelocity[bodyIndex]);
        }
        Vu0::Vec vel0 = Vu0::Vec::Of(pointVelocity[0]);
        Vu0::Vec vel1 = Vu0::Vec::Of(pointVelocity[1]);
        Vu0::Q(relativeResponse[axisIndex]) = Vu0::Sub(vel0, vel1).q;
    }
    for (axisIndex = 0; axisIndex < 3; axisIndex++) {
        f32* systemRow = system[axisIndex];
        for (s32 column = 0; column < 3; column++) {
            Vu0::Vec basis = Vu0::Vec::Of(g_identityMatrix.r[column]);
            Vu0::Vec response = Vu0::Vec::Of(relativeResponse[axisIndex]);
            Vu0::StoreX(systemRow[column], Vu0::Dot(basis, response).q);
        }
        wanted[axisIndex] = target->v[axisIndex];
    }
    FactorMatrixLU(3, &system[0][0], &factored[0][0]);
    SolveTransposedLU(3, &factored[0][0], wanted, impulse);
    for (bodyIndex = 0; bodyIndex < 2; bodyIndex++) {
        Vu0::Vec linearWeight0 = Vu0::Vec::LoadScalar(impulse[0]);
        Vu0::Vec linear0 = Vu0::Vec::Of(responses[bodyIndex][0].linear);
        Vu0::Vec linearWeight1 = Vu0::Vec::LoadScalar(impulse[1]);
        Vu0::Vec linear1 = Vu0::Vec::Of(responses[bodyIndex][1].linear);
        Vu0::Vec linearWeight2 = Vu0::Vec::LoadScalar(impulse[2]);
        Vu0::Vec linear2 = Vu0::Vec::Of(responses[bodyIndex][2].linear);
        Vu0::Q(out[bodyIndex].linear) = Vu0::MulXSum3(linear0, linearWeight0, linear1, linearWeight1, linear2, linearWeight2).q;
        Vu0::Vec angularWeight0 = Vu0::Vec::LoadScalar(impulse[0]);
        Vu0::Vec angular0 = Vu0::Vec::Of(responses[bodyIndex][0].angular);
        Vu0::Vec angularWeight1 = Vu0::Vec::LoadScalar(impulse[1]);
        Vu0::Vec angular1 = Vu0::Vec::Of(responses[bodyIndex][1].angular);
        Vu0::Vec angularWeight2 = Vu0::Vec::LoadScalar(impulse[2]);
        Vu0::Vec angular2 = Vu0::Vec::Of(responses[bodyIndex][2].angular);
        Vu0::Q(out[bodyIndex].angular) = Vu0::MulXSum3(angular0, angularWeight0, angular1, angularWeight1,
                                                       angular2, angularWeight2).q;
        TransformDirectionBetweenFrames(NULL, bodies[bodyIndex]->parent, &out[bodyIndex].linear, &out[bodyIndex].linear);
        TransformDirectionBetweenFrames(NULL, bodies[bodyIndex]->parent, &out[bodyIndex].angular, &out[bodyIndex].angular);
    }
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
    Vec4 swingNormal;
    Vec4 swingRate;
    // The swing as turning rates about the hook: his own motion's, and what gravity adds in a second.
    GetObjectWorldPosition(self->swingHook, &anchorPos);
    GetObjectWorldRotation(self->swingHook, &anchorRot);
    ComputeObjectMotionInFrame(self->swingHook->parent, NULL, &anchorPos, &anchorMotion, NULL, NULL, NULL);
    Vu0::Q(offset) = Vu0::Q(dir) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(anchorPos));
    f32 dist = NormalizeVector(dir, g_unitZVector);
    Vu0::Q(relativeVel) = Vu0::Sub(Vu0::Q(self->velocity), Vu0::Q(anchorMotion));
    f32 speed = SplitVectorAlongAxis(&relativeVel, &dir, &along, &across);
    Vu0::Vec swingAxis = Vu0::NormalizeOr(Vu0::Cross(Vu0::Vec::Of(dir), Vu0::Vec::Of(across)), Vu0::Vec::Of(g_unitXVector));
    Vu0::Set(swingNormal, swingAxis.q);
    Vu0::Set(swingRate, Vu0::MulX(swingAxis, Vu0::Vec::Scalar(Vu0::ToFpuFloat(Vu0::Length(Vu0::Vec::Of(across))) / dist)).q);
    Vu0::Vec gravity = Vu0::Vec::Of(self->gravity);
    Vu0::Vec gravityAcross = Vu0::Sub(gravity, Vu0::MulX(Vu0::Vec::Of(dir), Vu0::Dot(gravity, Vu0::Vec::Of(dir))));
    Vec4 result;    // gravity across the way to him, then the acceleration to give him
    Vu0::Set(result, gravityAcross.q);
    Vu0::Vec gravityAxis = Vu0::NormalizeOr(Vu0::Cross(Vu0::Vec::Of(dir), gravityAcross), Vu0::Vec::Of(g_unitYVector));
    Vec4 gravityNormal;
    Vu0::Set(gravityNormal, gravityAxis.q);
    Vec4 gravityRate;
    Vu0::Set(gravityRate, Vu0::MulX(gravityAxis, Vu0::Vec::Scalar(Vu0::ToFloat(Vu0::Length(Vu0::Vec::Of(result))) / dist)).q);
    // Drag, then a kick at the start of a push.
    f32 acrossDrag;
    if (self->subState == PLAYER_SUBSTATE_SWING_PUSH_TOWARD || self->subState == PLAYER_SUBSTATE_SWING_PUSH_AWAY) {
        acrossDrag = g_swingSidewaysDragPushing;
    } else {
        acrossDrag = g_swingSidewaysDrag;
    }
    Vec4 turnRate;
    Vec4 turnAlong;
    Vec4 turnAcross;
    Vu0::Q(turnRate) = Vu0::MulAddX(Vu0::Q(swingRate), Vu0::Q(gravityRate), Vu0::LoadScalar(ClockDt(&g_gameClock)));
    SplitVectorAlongAxis(&turnRate, &anchorRot.r[1], &turnAlong, &turnAcross);
    f32 dt = ClockDt(&g_gameClock);
    Vu0::Q(turnRate) = Vu0::MulXSum(Vu0::Q(turnAlong), Vu0::Scalar(g_swingDrag * dt + 1.0f), Vu0::Q(turnAcross),
                                    Vu0::Scalar(acrossDrag * dt + 1.0f));
    if (self->subState == PLAYER_SUBSTATE_SWING_PUSH_TOWARD || self->subState == PLAYER_SUBSTATE_SWING_PUSH_AWAY) {
        if (g_gameClock.time - self->subStateStartTime < g_swingPushDuration) {
            f32 push = dt * g_swingPushAcceleration[0];
            if (self->subState == PLAYER_SUBSTATE_SWING_PUSH_TOWARD) {
                push = -push;
            }
            if (self->swingReversed != 0) {
                push = -push;
            }
            f32 acrossSpeed = Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(across)));
            f32 fallAccel = -self->gravity.z;
            // How high above the hook the swing would rise from here: the push fades near the top.
            f32 peakHeight = (fallAccel * offset.z + acrossSpeed * (acrossSpeed * 0.5f)) / fallAccel;
            push *= g_unitRange.Limit(EvaluateQuadratic(g_swingPushByPeakHeightCurve, peakHeight));
            Vu0::Q(turnRate) = Vu0::MulAddX(Vu0::Q(turnRate), Vu0::Q(anchorRot.r[1]), Vu0::Scalar(push));
        }
    }
    // Ease the length, and keep the speed as it changes: a shorter swing turns faster.
    f32 lengthRate;
    f32 length = ApproachValueLimitingAcceleration(dist, speed, g_swingLengthMax - self->swingHook->tipOvershoot,
                                               ClockDt(&g_gameClock), &g_swingLengthRamp, &lengthRate);
    Vu0::Q(turnRate) = Vu0::MulX(Vu0::Q(turnRate), Vu0::Scalar(MinF(g_swingLengthMax, dist) / MaxF(g_swingLengthMin, length)));
    // The hook's velocity next step, with the pull of the springs its body hangs from.
    Vec4 anchorVel;
    Vec4 springLinear;
    Vec4 springAngular;
    if (self->hookAttachment) {
        PlacedObject* anchorBody = self->hookAttachment->target;
        PoseSource* source = anchorBody->positionSource;
        if (source && source->positionMode == POSE_SOURCE_MODE_SPRING) {
            Vec4 springPos;
            Vec4 springVel;
            source->vt->getPosition(source, 0.0f, &springPos, &springVel);
            ComputePositionSpringAcceleration(anchorBody, ClockDt(&g_gameClock), &springPos, &springVel, &springLinear);
            TransformDirectionBetweenFrames(anchorBody->parent, NULL, &springLinear, &springLinear);
        } else {
            springLinear = g_zeroVector;
        }
        source = anchorBody->rotationSource;
        if (source && source->rotationMode == POSE_SOURCE_MODE_SPRING) {
            Mat3 springRot;
            Vec4 springSpin;
            source->vt->getRotation(source, 0.0f, &springRot, &springSpin);
            ComputeRotationSpringAcceleration(anchorBody, ClockDt(&g_gameClock), &springRot, &springSpin, &springAngular);
            TransformDirectionBetweenFrames(anchorBody->parent, NULL, &springAngular, &springAngular);
        } else {
            springAngular = g_zeroVector;
        }
        u128 dtWeight = Vu0::LoadScalar(ClockDt(&g_gameClock));
        Vu0::Q(anchorVel) = Vu0::MulAddX2(Vu0::Q(anchorMotion), Vu0::Q(springLinear), dtWeight,
                                          Vu0::Cross(Vu0::Q(springAngular),
                                                     Vu0::Sub(Vu0::Q(anchorPos), Vu0::Q(anchorBody->worldPos))),
                                          dtWeight);
    } else {
        anchorVel = anchorMotion;
    }
    // Turn on by the mean of the old and new rates; the acceleration takes him to the velocity he has there.
    Vec4 nextPos;
    Vec4 nextVel;
    Mat3 stepRot;
    Vu0::Q(springLinear) = Vu0::MulX(Vu0::Add(Vu0::Q(swingRate), Vu0::Q(turnRate)), Vu0::Scalar(ClockDt(&g_gameClock) * 0.5f));
    BuildRotationFromVector(&springLinear, &stepRot);
    u128 nextDir = Vu0::Rotate(stepRot, Vu0::Q(dir));
    Vu0::Q(nextPos) = Vu0::Add(Vu0::Q(anchorPos), Vu0::MulX(nextDir, Vu0::Scalar(length)));
    Vu0::Q(nextVel) = Vu0::Add(Vu0::Add(Vu0::Q(anchorVel),
                                        Vu0::Cross(Vu0::Q(turnRate), Vu0::MulX(nextDir, Vu0::Scalar(length)))),
                               Vu0::MulX(nextDir, Vu0::LoadScalar(lengthRate)));
    Vu0::Set(result, Vu0::Sub(Vu0::DivX(Vu0::Sub(Vu0::Q(nextVel), Vu0::Q(self->velocity)),
                                        Vu0::LoadScalar(ClockDt(&g_gameClock))), Vu0::Q(self->gravity)));
    Vu0::Q(springAngular) = nextDir;
    if (self->hookAttachment) {
        SolveHookSwingImpulse(self, self->hookAttachment->target, &anchorPos, (const VectorComponents*)&result,
                              self->swingResponses);
    } else {
        self->swingResponses[0].linear = result;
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

// The player's control while he swings: the stick within 60 degrees of his heading pushes the swing one
// way, beyond 120 the other.
void ControlPlayerOnHook(Player* self, PadRecord* pad)
{
    Vec4 anchorPos;
    Vec4 toAnchor;
    Vec4 localDir;
    Mat3 headingRot;
    f32 stickHeading;
    s32 toward = 0;
    s32 away = 0;
    GetHookHeading(self, &self->heading);
    if (self->swingReversed != 0) {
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
    GetObjectWorldPosition(self->swingHook, &anchorPos);
    Vu0::Set(toAnchor, Vu0::NormalizeOr(Vu0::Sub(Vu0::Q(anchorPos), Vu0::Q(self->worldPos)), Vu0::Q(g_unitZVector)));
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &headingRot);
    Vu0::Q(localDir) = Vu0::RotateTransposed(headingRot, Vu0::Q(toAnchor));
    f32 swingAngle = WrapAngle(ArctangentOfRatio(localDir.z, localDir.x) - HALF_PI);
    // A push ends when the stick is let go, or once it has been held for a whole swing; the same way is not
    // pushed again (swingSpentPush) until the stick is let go. Below the hook and slow, he hangs still.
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
        } else if (fabsf(swingAngle) < g_swingStillAngle) {
            s32 slow = Vu0::ToFloat(Vu0::Length(Vu0::Q(self->velocity))) < g_swingStillSpeed;
            if (slow) {
                subState = PLAYER_SUBSTATE_SWING_HANG_STILL;
            }
        }
        break;
    case PLAYER_SUBSTATE_SWING_HANG_STILL:
        if (toward && self->swingSpentPush != PLAYER_SUBSTATE_SWING_PUSH_TOWARD) {
            self->swingSpentPush = PLAYER_SUBSTATE_NONE;
            subState = PLAYER_SUBSTATE_SWING_PUSH_TOWARD;
        } else if (away && self->swingSpentPush != PLAYER_SUBSTATE_SWING_PUSH_AWAY) {
            self->swingSpentPush = PLAYER_SUBSTATE_NONE;
            subState = PLAYER_SUBSTATE_SWING_PUSH_AWAY;
        } else if (fabsf(swingAngle) > g_swingResumeAngle) {
            s32 fast = g_swingResumeSpeed < Vu0::ToFloat(Vu0::Length(Vu0::Q(self->velocity)));
            if (fast) {
                subState = PLAYER_SUBSTATE_SWING;
            }
        }
        break;
    }
    SetPlayerState(self, PLAYER_STATE_SWING, subState);
    ComputePlayerSwingAcceleration(self);
    if (self->hookAttachment) {
        ResetRootRestFrames(self->hookAttachment->target);
    }
    // Blend the push and idle clips, and move the clip to the swing's angle.
    if (self->subState == PLAYER_SUBSTATE_SWING_HANG_STILL) {
        return;
    }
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
        towardTarget = (self->swingTowardWeight > 0.5f) ? 1.0f : 0.0f;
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

// Lets the hook or climbable just let go of be caught again once the cane has left it.
void ForgetReleasedGrabTargets(Player* self)
{
    Vec4 hookPos;
    Vec4 nearest;
    HookSpot* hook = self->releasedHook;
    if (hook) {
        TransformPointBetweenFrames(hook->parent, NULL, &hook->pos, &hookPos);
        if (Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->caneTip->worldPos), Vu0::Q(hookPos)))) > RELEASED_GRAB_DISTANCE) {
            self->releasedHook = NULL;
            self->stateBits = 0;
        }
    } else if (self->releasedClimbable) {
        TransformPointBetweenFrames(NULL, self->releasedClimbable->parent, &self->caneTip->worldPos, &hookPos);
        PathCurve* curve = self->releasedClimbable->curve;
        if (curve->vt->findNearestNearLength) {
            curve->vt->findNearestNearLength(curve, &hookPos, self->releasedClimbablePos, NULL, &nearest, NULL,
                                             NULL, &self->releasedClimbablePos);
        }
        // Bug: measures how far the point is from the climbable's origin, not from the cane's tip.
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
        SetContactPairFlags(self->world, self->contacts,
                            ((Collider*)((Collider*)owner)->root)->contacts,
                            hold ? CONTACT_PAIR_FORCED : 0, hold ? 0 : CONTACT_PAIR_FORCED);
    }
    self->stateBits = 0;
}

// Holds the player to the collider that carries node: a contact at offset for each axis that
// PlayerContactAxes flags ask for, against the plane through origin. The axes are the world's, or a frame
// with x along axis. The player falls when node is no longer attached.
void AddPlayerObjectContacts(Player* self, s32 flags, BaseObject* node, Vec4* origin, Vec4* axis, Vec4* offset)
{
    Vec4 fromOrigin;
    Mat3 frame;
    if (!IsObjectAttached(node)) {
        SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
        return;
    }
    s32 holdY = flags & PLAYER_CONTACT_HOLD_Y;
    s32 holdX = flags & PLAYER_CONTACT_HOLD_X;
    s32 holdZ = flags & PLAYER_CONTACT_HOLD_Z;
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
        BuildBasisFromXAndZHint(axis, &g_unitZVector, &frame);
    } else {
        frame = g_identityMatrix;
    }
    Vu0::Q(fromOrigin) = Vu0::Sub(Vu0::Add(Vu0::Q(*offset), Vu0::Q(self->climbPoseOffset)), Vu0::Q(*origin));
    Vu0::Q(fromOrigin) = Vu0::RotateTransposed(frame, Vu0::Q(fromOrigin));
    if (holdX != 0 || ((flags & PLAYER_CONTACT_FLOOR_X) != 0 && fromOrigin.x < 0.0001f)) {
        CreatePooledContact(self, (Collider*)owner, offset, &frame.r[0], fromOrigin.x,
                            holdX != 0 ? CONTACT_KIND_TWO_SIDED : CONTACT_KIND_ONE_SIDED, NULL, NULL, head);
    }
    if (holdY != 0 || ((flags & PLAYER_CONTACT_FLOOR_Y) != 0 && fromOrigin.y < 0.0001f)) {
        CreatePooledContact(self, (Collider*)owner, offset, &frame.r[1], fromOrigin.y,
                            holdY != 0 ? CONTACT_KIND_TWO_SIDED : CONTACT_KIND_ONE_SIDED, NULL, NULL, head);
    }
    // A floor along z is the player's ground, which the probe vertex marks.
    if (holdZ != 0 || ((flags & PLAYER_CONTACT_FLOOR_Z) != 0 && fromOrigin.z < 0.0001f)) {
        CreatePooledContact(self, (Collider*)owner, offset, &frame.r[2], fromOrigin.z,
                            holdZ != 0 ? CONTACT_KIND_TWO_SIDED : CONTACT_KIND_ONE_SIDED,
                            holdZ != 0 ? NULL : self->probeVertex, NULL, head);
    }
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

// The pose that keeps the cane's tip on the hook, in the player's frame: the arm points from where it hangs
// to the hook, and is moved so that the tip reaches tipOvershoot past it.
void ComputeHookArmPose(Player* self, Vec4* armPos, Mat3* armRot, Mat3* caneRot)
{
    Vec4 hookPoint;
    Vec4 heldPoint;
    Vec4 gap;
    Mat3 arc;
    Mat3 tilt;
    Vec4 lastPoint;
    HookSpot* hook = self->swingHook;
    PlacedObject* held = self->rightHand->linkRecord->upperSegment;
    TransformPointBetweenFrames(hook->parent, self, &hook->pos, &hookPoint);
    TransformPointBetweenFrames(NULL, self, &held->worldPos, &heldPoint);
    Vu0::Q(gap) = Vu0::Sub(Vu0::Q(hookPoint), Vu0::Q(heldPoint));
    BuildShortestArcRotation(&g_unitXVector, &gap, &arc);
    u128 hookAt = Vu0::Q(hookPoint);
    u128 reach = Vu0::LoadX(self->swingHook->tipOvershoot);
    Vu0::Q(lastPoint) = reach;
    Vu0::Q(hookPoint) = Vu0::MulAddX(hookAt, Vu0::NormalizeOr(Vu0::Q(gap), Vu0::Q(g_zeroVector)), reach);
    BuildAxisAngleMatrix(&g_unitXVector, g_swingArmRoll, &tilt);
    *armRot = MulRotation(arc, tilt);
    BuildAxisAngleMatrix(&g_unitXVector, g_swingCaneRoll, caneRot);
    u128 turned = Vu0::Rotate(*caneRot, Vu0::Q(self->caneTip->pos));
    u128 caneTipInArm = Vu0::Add(Vu0::Q(self->cane->pos), turned);
    u128 tipFromArm = Vu0::Rotate(*armRot, caneTipInArm);
    PlacedObject* arm = self->rightHand;
    u128 tipPos = Vu0::Add(Vu0::Q(arm->pos), tipFromArm);
    Vu0::Q(lastPoint) = tipPos;
    Vu0::Q(*armPos) = Vu0::Add(Vu0::Q(arm->pos), Vu0::Sub(Vu0::Q(hookPoint), tipPos));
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
