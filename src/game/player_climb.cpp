// SPDX-License-Identifier: CC0-1.0
// The player on a climbable (PLAYER_STATE_CLIMB), the pipes, ropes and poles he takes hold of with the cane.
#include "common.h"
#include "pose_source.h"
#include "animation.h"
#include "pad_record.h"
#include "player_state.h"
#include "controllable.h"
#include "game_clock.h"
#include "vu0.h"
#include "placed_object.h"
#include "collider.h"
#include "path_curve_object.h"
#include "ramp_profile.h"
#include "functions/base_object.h"
#include "functions/blend_animation.h"
#include "functions/camera.h"
#include "functions/matrix.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/player_climb.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/world.h"
#include "functions/collider_contact.h"
#include "class_id.h"
#include "scalar_math.h"
#include "normalize.h"
#include "functions/curve_segment.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "libm.h"

f32 g_climbFinishMargin = 35.0f;
f32 g_climbStartMargin = 100.0f;
f32 g_climbSteepSlope = 0.5f;
f32 g_climbTurnSlopeLimit = 0.3f;
f32 g_climbUnusedFloat = 10.0f;     // unused
f32 g_climbProbeDistance = 50.0f;
f32 g_climbSpeedEaseRate = 1.0f;
f32 g_climbTurnThreshold = 0.4f;
f32 g_climbFrameProbeStep = 10.0f;
RampProfile g_climbPoseOffsetRamp = { 1500.0f, 0.0f, 0.5f, 0.0f };

// Builds the blend of the two climbing clips and measures their speeds, and finds the hand and foot points
// that the idle clip holds a climbable by.
void CreatePlayerClimbBlend(Player* self)
{
    Vec4 velocity;
    for (s32 i = 0; i < PLAYER_CLIMB_CLIP_COUNT; i++) {
        ClimbClip* clip = &self->climbClips[i];
        SampleAnimationFrameChain(clip->anim, 0.0f, 1.0f, self->rightFoot, self, 1, NULL, NULL, &velocity, NULL);
        clip->speed = velocity.z;
    }
    BuildCombinedBlendAnimation(self, sizeof(ClimbClip), PLAYER_CLIMB_CLIP_COUNT, self->climbClips, 0, NULL,
                                NULL, &self->climbBlend);
    SampleAnimationFrameChain(self->climbIdleAnim, 0.0f, 1.0f, self->leftHand, self, 1, &self->climbHandPoint, NULL, NULL, NULL);
    SampleAnimationFrameChain(self->climbIdleAnim, 0.0f, 1.0f, self->rightFoot, self, 1, &self->climbFootPoint, NULL, NULL, NULL);
    f32 midX = (self->climbHandPoint.x + self->climbFootPoint.x) * 0.5f;
    self->climbFootPoint.y = 0.0f;
    self->climbHandPoint.y = 0.0f;
    self->climbFootPoint.x = midX;
    self->climbHandPoint.x = midX;
}

// Finds the player's frame on a climbable at a length: z along the curve and y off its side axis, turned about
// when he climbs against it. The side axis is carried along from the curve's start by the shortest turn
// between the two directions; a direction that is nearly opposite to the start's leaves that turn
// undefined, so the nearest place where it is not is used instead.
void ComputeClimbFrameAt(Player* self, Climbable* climbable, Mat3* out, f32 length)
{
    Vec4 startDir;
    Vec4 firstDir;
    Vec4 dir;
    PathCurve* curve = climbable->curve;
    f32 endLength = curve->vt->endLength(curve);
    if (curve->vt->sampleAtTime) {
        curve->vt->sampleAtTime(curve, curve->times[0], NULL, &startDir);
    }
    Vu0::Q(startDir) = Vu0::NormalizeOr(Vu0::Q(startDir), Vu0::Q(g_unitXVector));
    for (s32 probe = 0;; probe++) {
        f32 step;
        if (probe & 1) {
            step = (f32)(probe + 1) * g_climbFrameProbeStep;
        } else {
            step = (f32)probe * -g_climbFrameProbeStep;
        }
        f32 probeAt = length + step;
        if (curve->wrap == 0) {
            if (probeAt < curve->lengths[0]) {
                continue;
            }
            // Bug: tests the given length, not the probed one, so a length past the curve's end never leaves the loop.
            if (endLength < length) {
                continue;
            }
        } else {
            probeAt = WrapModulo(probeAt, endLength);
        }
        Vec4 ahead;
        Vec4 behind;
        if (curve->vt->sampleAtLength) {
            curve->vt->sampleAtLength(curve, probeAt + g_climbProbeDistance, &ahead, NULL);
            if (curve->vt->sampleAtLength) {
                curve->vt->sampleAtLength(curve, probeAt - g_climbProbeDistance, &behind, NULL);
            }
        }
        Vu0::Vec probeDir = NormalizeOrElse(Vu0::Sub(Vu0::Vec::Of(ahead), Vu0::Vec::Of(behind)), Vu0::Vec::Of(g_unitZVector));
        Vu0::Q(dir) = probeDir.q;
        if (probe == 0) {
            Vu0::V(firstDir) = probeDir;
        }
        if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(startDir), Vu0::Q(dir))) > -0.9f) {
            break;
        }
    }
    Mat3 arc;
    BuildShortestArcRotation(&startDir, &dir, &arc);
    // The side axis, turned with the curve from its start.
    Vec4 side;
    Vu0::Q(side) = Vu0::Rotate(arc, Vu0::Q(climbable->sideAxis));
    TransformDirectionBetweenFrames(climbable->parent, NULL, &firstDir, &firstDir);
    TransformDirectionBetweenFrames(climbable->parent, NULL, &side, &side);
    Mat3 frame;
    u128 forward = Vu0::NormalizeOr(Vu0::Q(firstDir), Vu0::Q(g_unitZVector));
    Vu0::Q(frame.r[2]) = forward;
    u128 up = Vu0::NormalizeOr(Vu0::Cross(forward, Vu0::Q(side)), Vu0::Q(g_unitYVector));
    Vu0::Q(frame.r[0]) = Vu0::Cross(up, Vu0::Q(frame.r[2]));
    Vu0::Q(frame.r[1]) = up;
    if (self->climbReversed != 0) {
        Vec4 scale;
        Vu0::Vec minusOne;
        minusOne.q = Vu0::FromFloat(-1.0f);
        Vu0::Vec flippedRow2 = Vu0::MulX(Vu0::Vec::Of(frame.r[2]), minusOne);
        Vu0::Vec flippedRow1 = Vu0::MulX(Vu0::Vec::Of(frame.r[1]), minusOne);
        Vu0::Q(scale) = minusOne.q;
        Vu0::V(frame.r[1]) = flippedRow1;
        Vu0::V(frame.r[2]) = flippedRow2;
    }
    if (out) {
        *out = frame;
    }
}

// Turns the player to his frame on the climbable, over the rest of the clip while he takes hold or turns
// round.
void StepPlayerClimbing(Player* self)
{
    Mat3 placed;
    Mat3 goal;
    Mat3 delta;
    Vec4 axis;
    f32 angle;
    ComputeClimbFrameAt(self, self->climbable, &placed, self->climbPos);
    if (self->subState == PLAYER_SUBSTATE_CLIMB_GRAB || self->subState == PLAYER_SUBSTATE_CLIMB_TURN) {
        AnimationPlayer* clipPlayer = self->stateAnimPlayer;
        f32 dt = g_gameClock.dt;
        f32 clipLeft = clipPlayer->anim->length - clipPlayer->time;
        BlendRotationsWithSpin(MaxF(dt, clipLeft), dt, 1.0f, &self->rot, &self->spin, &placed,
                               &g_zeroVector, &goal, NULL, NULL);
    } else {
        goal = placed;
    }
    ComputeTurnBetweenRotations(&self->rot, &goal, &delta);
    ConvertMatrixToAxisAngle(&delta, &angle, &axis);
    Vu0::Q(self->spin) = Vu0::MulX(Vu0::Q(axis), Vu0::Scalar(angle / g_gameClock.dt));
}

// Moves the player along his climbable each frame, as the stick or a script asks (ClimbDrive), and turns him round
// where he has to be.
void ControlPlayerClimbing(Player* self, PadRecord* pad)
{
    Climbable* climbable = self->climbable;
    PathCurve* curve = climbable->curve;
    Vec4 aheadPoint;
    Vec4 behindPoint;
    Vec4 aheadOnScreen;
    Vec4 behindOnScreen;
    Vec4 dir;
    f32 guideLength;
    f32 startStopSpeed;
    f32 endStopSpeed;
    s32 subState;
    f32 amount;
    f32 velocity;

    Vu0::Q(self->climbPoseOffset) = ApproachPointWithRamp(Vu0::Q(self->climbPoseOffset), Vu0::Q(g_zeroVector),
                                                          g_gameClock.dt, &g_climbPoseOffsetRamp.ramp, NULL);
    if (self->subState == PLAYER_SUBSTATE_CLIMB_GRAB || self->subState == PLAYER_SUBSTATE_CLIMB_TURN) {
        Vu0::Set(self->headingVelocity, Vu0::Zero());
        return;
    }
    if (curve->vt->sampleAtLength) {
        curve->vt->sampleAtLength(curve, self->climbPos + g_climbProbeDistance, &aheadPoint, NULL);
    }
    if (curve->vt->sampleAtLength) {
        curve->vt->sampleAtLength(curve, self->climbPos - g_climbProbeDistance, &behindPoint, NULL);
    }
    TransformPointBetweenFrames(climbable->parent, NULL, &aheadPoint, &aheadPoint);
    TransformPointBetweenFrames(climbable->parent, NULL, &behindPoint, &behindPoint);
    Vu0::Set(dir, Vu0::NormalizeOr(Vu0::Sub(Vu0::Q(aheadPoint), Vu0::Q(behindPoint)), Vu0::Q(g_unitZVector)));
    // Under the stick he turns round to climb a steep stretch head up, or, on a flatter one, once he has moved
    // backward for a while.
    if (self->climbDrive == CLIMB_DRIVE_STICK) {
        if (g_climbSteepSlope < fabsf(dir.z)) {
            if (dir.z > 0.0f) {
                if (self->climbReversed != 0) {
                    SetPlayerState(self, PLAYER_STATE_CLIMB, PLAYER_SUBSTATE_CLIMB_TURN);
                    return;
                }
            } else if (self->climbReversed == 0) {
                SetPlayerState(self, PLAYER_STATE_CLIMB, PLAYER_SUBSTATE_CLIMB_TURN);
                return;
            }
        }
        if (g_climbTurnThreshold < self->climbSpeedEased && self->climbReversed != 0 && -g_climbTurnSlopeLimit < dir.z) {
            SetPlayerState(self, PLAYER_STATE_CLIMB, PLAYER_SUBSTATE_CLIMB_TURN);
            return;
        }
        if (self->climbSpeedEased < -g_climbTurnThreshold && self->climbReversed == 0 && dir.z < g_climbTurnSlopeLimit) {
            SetPlayerState(self, PLAYER_STATE_CLIMB, PLAYER_SUBSTATE_CLIMB_TURN);
            return;
        }
    }
    // The climbable's direction on screen, or its steering guide's, to read the stick against.
    if (!climbable->steerGuide) {
        ProjectPointToCamera(g_camera, &aheadPoint, &aheadOnScreen);
        ProjectPointToCamera(g_camera, &behindPoint, &behindOnScreen);
    } else {
        Vec4 guidePoint;
        Vec4 worldPoint;
        PlacedObject* frame = climbable->steerGuide->parent;
        PathCurve* guide = climbable->steerGuide->curve;
        TransformPointBetweenFrames(NULL, frame, &self->worldPos, &guidePoint);
        if (guide->vt->findNearestPoint) {
            guide->vt->findNearestPoint(guide, &guidePoint, NULL, NULL, NULL, NULL, &guideLength);
        }
        guideLength = ClampBetween(guideLength, g_climbProbeDistance, guide->vt->endLength(guide) - g_climbProbeDistance);
        if (guide->vt->sampleAtLength) {
            guide->vt->sampleAtLength(guide, guideLength + g_climbProbeDistance, &guidePoint, NULL);
        }
        // Bug: both points are projected in the guide's frame; worldPoint is not used.
        TransformPointBetweenFrames(frame, NULL, &guidePoint, &worldPoint);
        ProjectPointToCamera(g_camera, &guidePoint, &aheadOnScreen);
        if (guide->vt->sampleAtLength) {
            guide->vt->sampleAtLength(guide, guideLength - g_climbProbeDistance, &guidePoint, NULL);
        }
        TransformPointBetweenFrames(frame, NULL, &guidePoint, &worldPoint);
        ProjectPointToCamera(g_camera, &guidePoint, &behindOnScreen);
    }
    Vu0::Set(dir, Vu0::Sub(Vu0::Q(aheadOnScreen), Vu0::Q(behindOnScreen)));
    dir.z = 0.0f;
    Vu0::Set(dir, Vu0::NormalizeOr(Vu0::Q(dir), Vu0::Q(g_unitYVector)));
    // The way to climb and how hard: driven, or by the stick.
    switch (self->climbDrive) {
    case CLIMB_DRIVE_FORWARD:
        subState = self->climbReversed ? PLAYER_SUBSTATE_CLIMB_BACKWARD : PLAYER_SUBSTATE_CLIMB_FORWARD;
        amount = 1.0f;
        break;
    case CLIMB_DRIVE_BACKWARD:
        subState = self->climbReversed ? PLAYER_SUBSTATE_CLIMB_FORWARD : PLAYER_SUBSTATE_CLIMB_BACKWARD;
        amount = 1.0f;
        break;
    default: {
        Vec4 stick;
        Vu0::Set(stick, Vu0::FromFloats(pad->stickX, pad->stickY, 0.0f));
        f32 stickLength = NormalizeVector(stick, g_zeroVector);
        amount = Vu0::ToFloat(Vu0::Dot(Vu0::Q(dir), Vu0::Q(stick)));
        switch (self->pathStickSide) {
        case PATH_STICK_FORWARD:
            if (stickLength < PATH_STICK_RELEASE) {
                self->pathStickSide = PATH_STICK_NONE;
            } else if (amount < -PATH_STICK_REVERSE) {
                self->pathStickSide = PATH_STICK_BACKWARD;
            }
            break;
        case PATH_STICK_BACKWARD:
            if (stickLength < PATH_STICK_RELEASE) {
                self->pathStickSide = PATH_STICK_NONE;
            } else if (amount > PATH_STICK_REVERSE) {
                self->pathStickSide = PATH_STICK_FORWARD;
            }
            break;
        case PATH_STICK_NONE:
            if (stickLength > PATH_STICK_ENGAGE) {
                if (amount >= 0.0f) {
                    self->pathStickSide = PATH_STICK_FORWARD;
                } else {
                    self->pathStickSide = PATH_STICK_BACKWARD;
                }
            }
            break;
        }
        switch (self->pathStickSide) {
        case PATH_STICK_FORWARD:
            subState = self->climbReversed ? PLAYER_SUBSTATE_CLIMB_BACKWARD : PLAYER_SUBSTATE_CLIMB_FORWARD;
            amount = stickLength;
            break;
        case PATH_STICK_BACKWARD:
            subState = self->climbReversed ? PLAYER_SUBSTATE_CLIMB_FORWARD : PLAYER_SUBSTATE_CLIMB_BACKWARD;
            amount = stickLength;
            break;
        case PATH_STICK_NONE:
            subState = PLAYER_SUBSTATE_CLIMB_IDLE;
            amount = 0.0f;
            break;
        }
        break;
    }
    }
    // A speed between the two clips'; positive runs against the curve.
    if (amount > 0.01f) {
        velocity = (1.0f - amount) * self->climbClips[0].speed + amount * self->climbClips[1].speed;
        if (subState == PLAYER_SUBSTATE_CLIMB_BACKWARD) {
            velocity = -velocity;
        }
    } else {
        velocity = 0.0f;
        subState = PLAYER_SUBSTATE_CLIMB_IDLE;
    }
    if (self->climbReversed != 0) {
        velocity = -velocity;
    }
    RampProfile profile;
    f32 easeStep = g_climbSpeedEaseRate * g_gameClock.dt;
    profile.ramp.maxSpeed = fabsf(self->climbClips[1].speed);
    profile.ramp.endSpeed = 0.0f;
    profile.ramp.rampTime = 0.2f;
    self->climbSpeedEased = -easeStep * velocity / profile.ramp.maxSpeed + (1.0f - easeStep) * self->climbSpeedEased;
    // Slow to a stop before either end of an open curve.
    if (curve->wrap == 0) {
        f32 startStop;
        f32 endStop;
        if (self->climbReversed != 0) {
            startStop = curve->lengths[0] + g_climbFinishMargin;
            endStop = curve->lengths[curve->count - 1] - g_climbStartMargin;
        } else {
            startStop = curve->lengths[0] + g_climbStartMargin;
            endStop = curve->lengths[curve->count - 1] - g_climbFinishMargin;
        }
        ApproachValueWithRamp(self->climbPos, startStop, g_gameClock.dt, &profile.ramp, &startStopSpeed);
        ApproachValueWithRamp(self->climbPos, endStop, g_gameClock.dt, &profile.ramp, &endStopSpeed);
        velocity = ClampBetween(velocity, -endStopSpeed, -startStopSpeed);
    }
    self->climbSpeed = -velocity;
    self->climbPos += -velocity * g_gameClock.dt;
    if (curve->wrap != 0) {
        self->climbPos = WrapModulo(self->climbPos, curve->vt->endLength(curve));
    }
    if (fabsf(velocity) < 0.01f) {
        subState = PLAYER_SUBSTATE_CLIMB_IDLE;
        SetPlayerClimbDrive(self, CLIMB_DRIVE_STICK);
    } else {
        amount = (fabsf(velocity) - fabsf(self->climbClips[0].speed)) /
                 (fabsf(self->climbClips[1].speed) - fabsf(self->climbClips[0].speed));
        amount = ClampBetween(amount, 0.0f, 1.0f);
        self->climbClips[1].weight = amount;
        self->climbClips[0].weight = 1.0f - amount;
        SetBlendItemWeights(self->climbBlend, sizeof(ClimbClip), PLAYER_CLIMB_CLIP_COUNT, self->climbClips);
    }
    SetPlayerState(self, PLAYER_STATE_CLIMB, subState);
}

// A contact along axis that closes the part of offset along it.
static inline void PinAlongAxis(Player* self, Climbable* climbable, Vec4* point, Vec4* axis, Vec4* offset, BodyContact** list)
{
    CreatePooledContact(self, (Collider*)climbable->parent, point, axis,
                        Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(*offset), Vu0::Q(*axis))), CONTACT_KIND_TWO_SIDED, NULL,
                        NULL, list);
}

// Holds the player's hand point to the climbable with three contacts, along the curve and across it.
void PinPlayerToClimbable(Player* self)
{
    Vec4 pos;
    Vec4 dir;
    Vec4 handPoint;
    Vec4 delta;
    Vec4 perp[2];
    Climbable* climbable = self->climbable;
    BodyContact** mirror;
    BodyContact** head;
    // The contacts join the row of the climbable's root, or the player's extra contacts.
    if (climbable->parent && (climbable->parent->desc->flags & CLASS_FLAG_COLLIDER) != 0) {
        ContactRow* row = self->contacts->head;
        Collider* root = (Collider*)climbable->parent->root;
        while (row && row->other != root) {
            row = row->next;
        }
        head = &row->head;
        mirror = row->mirrorHead;
    } else {
        mirror = &self->extraContacts;
        head = mirror;
    }
    if (self->climbable->curve->vt->sampleAtLength) {
        self->climbable->curve->vt->sampleAtLength(self->climbable->curve, self->climbPos, &pos, &dir);
    }
    TransformPointBetweenFrames(self->climbable->parent, NULL, &pos, &pos);
    TransformDirectionBetweenFrames(self->climbable->parent, NULL, &dir, &dir);
    Vu0::Set(dir, Vu0::NormalizeOr(Vu0::Q(dir), Vu0::Q(g_unitZVector)));
    BuildPerpendicularPair(&dir, perp, &g_unitXVector, &g_unitZVector);
    TransformPointBetweenFrames(self, NULL, &self->climbHandPoint, &handPoint);
    Vu0::Q(delta) = Vu0::Sub(Vu0::Add(Vu0::Q(handPoint), Vu0::Q(self->climbPoseOffset)), Vu0::Q(pos));
    PinAlongAxis(self, climbable, &handPoint, &perp[0], &delta, head);
    PinAlongAxis(self, climbable, &handPoint, &perp[1], &delta, head);
    PinAlongAxis(self, climbable, &handPoint, &dir, &delta, head);
    *mirror = *head;
}

// Hands the climb over to a script, which drives him one way along the climbable (a ClimbDrive), or back to
// the stick. The pad is held and the picture letterboxed while a script drives him.
void SetPlayerClimbDrive(Player* self, s32 mode)
{
    if (self->climbDrive != mode) {
        if (self->climbDrive == CLIMB_DRIVE_STICK) {
            AcquirePadSelectFlag(self->world);
            ShowLetterbox(self->world);
        }
        self->climbDrive = mode;
        if (mode == CLIMB_DRIVE_STICK) {
            ReleasePadSelectFlag(self->world);
            HideLetterbox(self->world);
        }
    }
}

// Puts the player on a climbable, at the place nearest him, and has him take hold. From one climbable to
// another, the scripts of both are told and he listens to the new one.
void GrabClimbable(Player* self, Climbable* climbable)
{
    Vec4 pos;
    Mat3 rot;
    Vec4 localPoint;
    Vec4 worldPos;
    if (self->climbable != climbable) {
        if (self->state == PLAYER_STATE_CLIMB) {
            TriggerScriptEvent(self->climbable, SCRIPT_EVENT_DEACTIVATED, 0, NULL);
            self->climbable->desc->removeListener(self->climbable, self);
            TriggerScriptEvent(climbable, SCRIPT_EVENT_ACTIVATED, 0, NULL);
            climbable->desc->addListener(climbable, self);
        }
        self->climbable = climbable;
        self->swingHook = NULL;
        self->aimTarget = NULL;
        TransformPointBetweenFrames(NULL, climbable->parent, &self->worldPos, &pos);
        if (climbable->curve->vt->findNearestPoint) {
            climbable->curve->vt->findNearestPoint(climbable->curve, &pos, NULL, NULL, NULL, NULL, &self->climbGrabPos);
        }
    }
    ComputeClimbFrameAt(self, climbable, &rot, self->climbGrabPos);
    self->descriptor()->setRotation(self, &rot);
    if (climbable->curve->vt->sampleAtLength) {
        climbable->curve->vt->sampleAtLength(climbable->curve, self->climbGrabPos, &pos, NULL);
    }
    TransformPointBetweenFrames(climbable->parent, self, &pos, &localPoint);
    Vu0::Q(localPoint) = Vu0::Sub(Vu0::Q(localPoint), Vu0::Q(self->climbHandPoint));
    TransformPointBetweenFrames(self, NULL, &localPoint, &worldPos);
    self->descriptor()->setPosition(self, &worldPos);
    SetPlayerState(self, PLAYER_STATE_CLIMB, PLAYER_SUBSTATE_CLIMB_GRAB);
}
