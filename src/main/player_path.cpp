// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "player_state.h"
#include "asm_functions.h"
#include "asm_func.h"
#include "switched_collider.h"
#include "game_clock.h"
#include "globals.h"
#include "vu0.h"
#include "placed_object.h"
#include "collider.h"
#include "path_curve_object.h"
#include "aim_blend_grid.h"
#include "ramp_profile.h"
#include "functions/base_object.h"
#include "functions/blend_animation.h"
#include "functions/camera.h"
#include "functions/matrix.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/player_path.h"
#include "functions/warp_menu.h"
#include "functions/world.h"
#include "functions/collider_contact.h"
#include "class_id.h"

// Player::padSelectMode: -1 while the stick moves the player along the path; 0 or 1 force a way
// (and hold the pad-select flag, SetPlayerPadSelectMode).
enum PathMoveMode {
    PATH_MOVE_STICK = -1,
    PATH_MOVE_FORWARD = 0,      // along the path as it runs (backward when it is flipped)
    PATH_MOVE_BACKWARD = 1,
};

// Player::pathStickSide: the way the stick last chose along the path, or none.
enum PathStickSide {
    PATH_STICK_NONE = -1,
    PATH_STICK_FORWARD = 0,
    PATH_STICK_BACKWARD = 1,
};

// The stick on a path (ControlPlayerOnPath): past ENGAGE it picks a way, kept until the stick
// falls below RELEASE or points the other way along the path past REVERSE.
#define PATH_STICK_ENGAGE 0.35f
#define PATH_STICK_RELEASE 0.25f
#define PATH_STICK_REVERSE 0.7f

// The two clips of the path blend: slow and fast (CreatePlayerTwoEntryBlend).
#define PATH_BLEND_CLIP_COUNT 2

// The script events the path gets as the player takes hold of it and lets go [inference: other
// objects send event 2 when they are triggered].
#define SCRIPT_EVENT_PLAYER_ON_PATH 2
#define SCRIPT_EVENT_PLAYER_OFF_PATH 3

// The kind of the contacts that hold the player on the path (PinPlayerToPath) [inference: after
// ContactKind's mesh and sphere kinds].
#define CONTACT_KIND_PATH_PIN 11

// The player's state animation player (+0x2230) as StepPlayerOnPath reads it while grabbing on
// (PLAYER_SUBSTATE_CLIMB_GRAB) or turning round (PLAYER_SUBSTATE_CLIMB_TURN).
struct PathWatch { u8 pad00[8]; struct PathWatchTarget* target; u8 pad0C[8]; f32 time; };   // an AnimationPlayer: its animation and time
struct PathWatchTarget { u8 pad00[0x34]; f32 length; };                                     // the animation's length (Animation::length)

// The pad's stick (+0x40, +0x44) as ControlPlayerOnPath reads it.
struct PathPad { u8 pad00[0x40]; f32 x; f32 y; };

extern f32 g_pathFlipDirectionLimit;

void BlendRotationsWithSpin(f32 dur, f32 t, f32 e, Mat3* a, const Vec4* wa, Mat3* b, const Vec4* wb, Mat3* out, Vec4* outW,
                            s32 unused6);

// The file's .data, in retail's order. g_pathFlipDirectionLimit holds two floats (0.3, 10) under one label, which
// GCC would align to 8 as one object: it stays included, and ControlPlayerOnPath reads its first.
float g_pathFinishMargin = 35.0f;
float g_pathStartMargin = 100.0f;
float g_steepSlopeThreshold = 0.5f;
INCLUDE_DATA(D_00274F0C);
float g_pathProbeDistance = 50.0f;
float g_pathSpeedEaseRate = 1.0f;
float g_pathTurnThreshold = 0.400000006f;
float g_pathPlaceStep[2] = {10.0f, 0.0f};
float g_pathVelocityRamp[4] = {1500.0f, 0.0f, 0.5f, 0.0f};

// Sets up the player's path animations: each of the two path clips' speed (the forward velocity
// of linkPartB in it), the blend of the two, and the hand and foot points the player holds the
// path by, taken from the idle clip and centred between each other.
void CreatePlayerTwoEntryBlend(Player* self)
{
    f32 velocity[4];
    PlayerBlendEntry* entry = self->pathBlendEntries;
    for (s32 i = 0; i < PATH_BLEND_CLIP_COUNT; i++, entry++) {
        SampleAnimationFrameChain((Animation*)entry->anim, 0.0f, 1.0f, (PlacedObject*)self->linkPartB, (PlacedObject*)self, 1, 0, 0, (Vec4*)velocity, 0);
        entry->speed = velocity[2];
    }
    BuildCombinedBlendAnimation(self, sizeof(PlayerBlendEntry), PATH_BLEND_CLIP_COUNT, (u8*)self->pathBlendEntries, 0, 0, 0, (RuntimeAnimation**)&self->pathBlendItem);
    SampleAnimationFrameChain((Animation*)self->pathIdleAnim, 0.0f, 1.0f, (PlacedObject*)self->armPartA, (PlacedObject*)self, 1, &self->climbHandPoint, 0, 0, 0);
    SampleAnimationFrameChain((Animation*)self->pathIdleAnim, 0.0f, 1.0f, (PlacedObject*)self->linkPartB, (PlacedObject*)self, 1, &self->climbFootPoint, 0, 0, 0);
    f32 midX = (self->climbHandPoint.x + self->climbFootPoint.x) * 0.5f;
    self->climbFootPoint.y = 0.0f;
    self->climbHandPoint.y = 0.0f;
    self->climbFootPoint.x = midX;
    self->climbHandPoint.x = midX;
}

// v made unit length, or fallback when shorter than 0.0001, as an if with the fallback in its
// first arm: retail's bc1f to the divide, with the fallback's qmtc2 in the slot of the branch
// over it (Vu0::NormalizeOr's early return lays the arms out the other way).
static inline Vu0::Vec NormalizeOrElse(Vu0::Vec v, Vu0::Vec fallback)
{
    u128 len = Vu0::Length(v.q);
    Vu0::Vec r;
    if (Vu0::ToFloatMoved(len) < 0.0001f) {
        r = fallback;
    } else {
        r.q = Vu0::DivX(v.q, len);
    }
    return r;
}

// The player's frame on its path at a length (SetPlayerPath, StepPlayerOnPath): its forward axis
// is the path's direction there, its side axis the path's side axis turned along with the path
// from its start. To turn that axis, lengths are probed alternately behind and ahead of the
// length (0, +2, -2, +4... steps) until the direction there is not reversed (dot above -0.9)
// from the start's, and the shortest-arc rotation between the two directions turns it. The
// frame is turned about when the player is flipped on the path.
void PlaceOnPathAt(Player* self, TargetVector* path, Mat3* out, f32 length)
{
    Vec4 startDir;
    Vec4 firstDir;
    Vec4 dir;
    Vec4 ahead;
    PathCurve* curve = path->curve;
    f32 endLength = curve->vt->endLength(curve);
    if (curve->vt->sampleAtTime != 0) {
        curve->vt->sampleAtTime(curve, *curve->times, 0, &startDir);
    }
    Vu0::Q(startDir) = Vu0::NormalizeOr(Vu0::Q(startDir), Vu0::Q(g_unitXVector));
    s32 probe = 0;
    for (;; probe++) {
        f32 step;
        if (probe & 1) {
            step = (f32)(probe + 1) * g_pathPlaceStep[0];
        } else {
            step = (f32)probe * -g_pathPlaceStep[0];
        }
        f32 probeAt = length + step;
        // An open path skips probes off its start (and every one when length is past its end);
        // a closed one wraps them round.
        if (curve->wrap == 0) {
            if (probeAt < *curve->lengths) {
                continue;
            }
            if (endLength < length) {
                continue;
            }
        } else {
            probeAt = WrapModulo(probeAt, endLength);
        }
        // The direction at the probe, from points a probe distance either side.
        Vec4 behind;
        if (curve->vt->sampleAtLength != 0) {
            curve->vt->sampleAtLength(curve, probeAt + g_pathProbeDistance, &ahead, 0);
            if (curve->vt->sampleAtLength != 0) {
                curve->vt->sampleAtLength(curve, probeAt - g_pathProbeDistance, &behind, 0);
            }
        }
        Vu0::Vec probeDir = NormalizeOrElse(Vu0::Sub(Vu0::Vec::Of(ahead), Vu0::Vec::Of(behind)), Vu0::Vec::Of(g_unitZVector));
        Vu0::Q(dir) = probeDir.q;
        if (probe == 0) {
            *(Vu0::Vec*)&firstDir = probeDir;
        }
        if (-0.9f < Vu0::ToFloat(Vu0::Dot(Vu0::Q(startDir), Vu0::Q(dir)))) {
            break;
        }
    }
    // The side axis turned along the path, and both directions in world space.
    Mat3 arc;
    BuildShortestArcRotation(&startDir, &dir, &arc);
    // ahead's storage holds the side axis from here on.
    Vu0::Q(ahead) = Vu0::Rotate(arc, Vu0::Q(path->sideAxis));
    TransformDirectionBetweenFrames((PlacedObject*)path->parent, 0, &firstDir, &firstDir);
    TransformDirectionBetweenFrames((PlacedObject*)path->parent, 0, &ahead, &ahead);
    // The frame: z along the path, y across it from the side axis, x completing it.
    Mat3 frame;
    u128 forward = Vu0::NormalizeOr(Vu0::Q(firstDir), Vu0::Q(g_unitZVector));
    Vu0::Q(frame.r[2]) = forward;
    // NormalizeOrElse, written out: through the inline its operands are allocated differently.
    u128 across = Vu0::Cross(forward, Vu0::Q(ahead));
    u128 fallbackUp = Vu0::Q(g_unitYVector);
    u128 acrossLength = Vu0::Length(across);
    Vu0::Vec up;
    if (Vu0::ToFloatMoved(acrossLength) < 0.0001f) {
        up.q = fallbackUp;
    } else {
        up.q = Vu0::DivX(across, acrossLength);
    }
    Vu0::Q(frame.r[0]) = Vu0::Cross(up.q, Vu0::Q(frame.r[2]));
    Vu0::Q(frame.r[1]) = up.q;
    if (self->pathFlipped != 0) {
        // The -1 vector is stored to a local of its own after the two products (retail's sqc2
        // to the frame before the rows' stores, scheduled after both vmulx).
        Vec4 flip;
        Vu0::Vec minusOne;
        minusOne.q = Vu0::FromFloat(-1.0f);
        Vu0::Vec flippedRow2 = Vu0::MulX(Vu0::Vec::Of(frame.r[2]), minusOne);
        Vu0::Vec flippedRow1 = Vu0::MulX(Vu0::Vec::Of(frame.r[1]), minusOne);
        *(Vu0::Vec*)&flip = minusOne;
        *(Vu0::Vec*)&frame.r[1] = flippedRow1;
        *(Vu0::Vec*)&frame.r[2] = flippedRow2;
    }
    if (out != 0) {
        *out = frame;
    }
}

// Turns the player toward its frame on the path each frame: the frame at its place along the
// path is the goal, reached through a spin blend over what is left of the clip while grabbing on
// or turning round, taken at once otherwise; the turn to it becomes the angular velocity.
void StepPlayerOnPath(Player* self)
{
    Mat3 placed;
    Mat3 goal;
    Mat3 delta;
    Vec4 axis;
    Vec4 angularSpeed;
    Vec4 angle;
    PlaceOnPathAt(self, self->aimCurve, &placed, self->pathPos);
    if (self->subState == PLAYER_SUBSTATE_CLIMB_GRAB || self->subState == PLAYER_SUBSTATE_CLIMB_TURN) {
        PathWatch* watch = (PathWatch*)self->stateAnimPlayer;
        f32 dt = g_gameClock.dt;
        f32 clipLeft = watch->target->length - watch->time;
        BlendRotationsWithSpin(dt >? clipLeft, dt, 1.0f, &self->rot, &self->angularVelocity, &placed, &g_zeroVector, &goal, 0, 0);
    } else {
        goal = placed;
    }
    MultiplyMatrices3x3(&self->rot, &goal, &delta);
    MatrixToAxisAngle(&delta, (f32*)&angle, &axis);
    // The turn's angle over one frame, about its axis.
    Vu0::Q(angularSpeed) = Vu0::FromFloat(angle.x / g_gameClock.dt);
    Vu0::Q(self->angularVelocity) = Vu0::MulX(Vu0::Q(axis), Vu0::Q(angularSpeed));
}

// value clamped to low..high.
static inline f32 ClampBetween(f32 value, f32 low, f32 high)
{
    if (value < low) {
        return low;
    }
    if (high < value) {
        return high;
    }
    return value;
}

// v made unit length, or fallback when shorter than 0.0001; returns its length.
static inline f32 NormalizeVector(Vec4& v, const Vec4& fallback)
{
    u128 len = Vu0::Length(Vu0::Q(v));
    if (Vu0::ToFloat(len) < 0.0001f) {
        v = fallback;
    } else {
        Vu0::Set(v, Vu0::DivX(Vu0::Q(v), len));
    }
    return Vu0::ToFloatMoved(len);
}

// Per-frame control of the player on a path (PLAYER_STATE_CLIMB): turns the player round where the
// path or its speed calls for it, reads the stick against the path's direction on screen (or
// takes the way padSelectMode forces), picks the sub-state (forward, backward or idle), and sets
// the speed and the place along the path, slowing before an open path's ends, and the blend of
// the slow and fast clips.
void ControlPlayerOnPath(Player* self, PathPad* pad)
{
    TargetVector* path = self->aimCurve;
    PathCurve* curve = path->curve;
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
    s32 flipped;
    f32 easeStep;

    // Ease the pose offset back to nothing; no more while grabbing on or turning round.
    Vu0::Q(self->pathPoseOffset) = ApproachPointWithRamp(Vu0::Q(self->pathPoseOffset), Vu0::Q(g_zeroVector), g_gameClock.dt, (RampProfile*)g_pathVelocityRamp, 0);
    if (self->subState == PLAYER_SUBSTATE_CLIMB_GRAB || self->subState == PLAYER_SUBSTATE_CLIMB_TURN) {
        Vu0::Set(self->headingVelocity, Vu0::Zero());
        return;
    }
    // The path's direction at the player, from points a probe distance either side.
    if (curve->vt->sampleAtLength) {
        curve->vt->sampleAtLength(curve, self->pathPos + g_pathProbeDistance, &aheadPoint, 0);
    }
    if (curve->vt->sampleAtLength) {
        curve->vt->sampleAtLength(curve, self->pathPos - g_pathProbeDistance, &behindPoint, 0);
    }
    TransformPointBetweenFrames((PlacedObject*)path->parent, 0, &aheadPoint, &aheadPoint);
    TransformPointBetweenFrames((PlacedObject*)path->parent, 0, &behindPoint, &behindPoint);
    Vu0::Set(dir, Vu0::NormalizeOr(Vu0::Sub(Vu0::Q(aheadPoint), Vu0::Q(behindPoint)), Vu0::Q(g_unitZVector)));
    // Under the stick's control: a steep stretch going the wrong way for the player's facing, or a
    // fast enough reversal, turns the player round. (One if joining the three tests with || or a
    // ?: compiles longer than retail's separate returns.)
    if (self->padSelectMode == PATH_MOVE_STICK) {
        if (g_steepSlopeThreshold < __builtin_fabsf(dir.z)) {
            if (0.0f < dir.z) {
                if (self->pathFlipped != 0) {
                    SetPlayerState(self, PLAYER_STATE_CLIMB, PLAYER_SUBSTATE_CLIMB_TURN);
                    return;
                }
            } else if (self->pathFlipped == 0) {
                SetPlayerState(self, PLAYER_STATE_CLIMB, PLAYER_SUBSTATE_CLIMB_TURN);
                return;
            }
        }
        if (g_pathTurnThreshold < self->pathSpeedEased && self->pathFlipped != 0 && -g_pathFlipDirectionLimit < dir.z) {
            SetPlayerState(self, PLAYER_STATE_CLIMB, PLAYER_SUBSTATE_CLIMB_TURN);
            return;
        }
        if (self->pathSpeedEased < -g_pathTurnThreshold && self->pathFlipped == 0 && dir.z < g_pathFlipDirectionLimit) {
            SetPlayerState(self, PLAYER_STATE_CLIMB, PLAYER_SUBSTATE_CLIMB_TURN);
            return;
        }
    }
    // The path's direction on screen, from the path itself or its target's guide curve, to read the
    // stick against.
    if (path->target == 0) {
        ProjectPointToCamera(g_camera, &aheadPoint, (f32*)&aheadOnScreen);
        ProjectPointToCamera(g_camera, &behindPoint, (f32*)&behindOnScreen);
    } else {
        Vec4 guidePoint;
        Vec4 worldPoint;
        BaseObject* frame = path->target->parent;
        PathCurve* guide = path->target->curve;
        TransformPointBetweenFrames(0, (PlacedObject*)frame, &self->worldPos, &guidePoint);
        if (guide->vt->findNearestPoint) {
            guide->vt->findNearestPoint(guide, &guidePoint, 0, 0, 0, 0, &guideLength);
        }
        guideLength = ClampBetween(guideLength, g_pathProbeDistance, guide->vt->endLength(guide) - g_pathProbeDistance);
        if (guide->vt->sampleAtLength) {
            guide->vt->sampleAtLength(guide, guideLength + g_pathProbeDistance, &guidePoint, 0);
        }
        // Retail projects the guide's point as it is, in the guide's frame; the world point is
        // computed and left unused, both times.
        TransformPointBetweenFrames((PlacedObject*)frame, 0, &guidePoint, &worldPoint);
        ProjectPointToCamera(g_camera, &guidePoint, (f32*)&aheadOnScreen);
        if (guide->vt->sampleAtLength) {
            guide->vt->sampleAtLength(guide, guideLength - g_pathProbeDistance, &guidePoint, 0);
        }
        TransformPointBetweenFrames((PlacedObject*)frame, 0, &guidePoint, &worldPoint);
        ProjectPointToCamera(g_camera, &guidePoint, (f32*)&behindOnScreen);
    }
    Vu0::Set(dir, Vu0::Sub(Vu0::Q(aheadOnScreen), Vu0::Q(behindOnScreen)));
    dir.z = 0.0f;
    Vu0::Set(dir, Vu0::NormalizeOr(Vu0::Q(dir), Vu0::Q(g_unitYVector)));
    // The way to move: forced by the pad select mode, or the stick along the screen direction,
    // amount its push along the path.
    switch (self->padSelectMode) {
    case PATH_MOVE_FORWARD:
        subState = self->pathFlipped ? PLAYER_SUBSTATE_CLIMB_BACKWARD : PLAYER_SUBSTATE_CLIMB_FORWARD;
        amount = 1.0f;
        break;
    case PATH_MOVE_BACKWARD:
        subState = self->pathFlipped ? PLAYER_SUBSTATE_CLIMB_FORWARD : PLAYER_SUBSTATE_CLIMB_BACKWARD;
        amount = 1.0f;
        break;
    default: {
        Vec4 stick;
        Vu0::Set(stick, Vu0::FromFloats(pad->x, pad->y, 0.0f));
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
            } else if (PATH_STICK_REVERSE < amount) {
                self->pathStickSide = PATH_STICK_FORWARD;
            }
            break;
        case PATH_STICK_NONE:
            if (PATH_STICK_ENGAGE < stickLength) {
                if (0.0f <= amount) {
                    self->pathStickSide = PATH_STICK_FORWARD;
                } else {
                    self->pathStickSide = PATH_STICK_BACKWARD;
                }
            }
            break;
        }
        switch (self->pathStickSide) {
        case PATH_STICK_FORWARD:
            subState = self->pathFlipped ? PLAYER_SUBSTATE_CLIMB_BACKWARD : PLAYER_SUBSTATE_CLIMB_FORWARD;
            amount = stickLength;
            break;
        case PATH_STICK_BACKWARD:
            subState = self->pathFlipped ? PLAYER_SUBSTATE_CLIMB_FORWARD : PLAYER_SUBSTATE_CLIMB_BACKWARD;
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
    // The speed between the slow and fast clips' speeds, signed by the way and the path's flip, and
    // eased for the turn test.
    flipped = self->pathFlipped;
    if (0.01f < amount) {
        velocity = (1.0f - amount) * self->pathBlendEntries[0].speed + amount * self->pathBlendEntries[1].speed;
        if (subState == PLAYER_SUBSTATE_CLIMB_BACKWARD) {
            velocity = -velocity;
        }
    } else {
        velocity = 0.0f;
        subState = PLAYER_SUBSTATE_CLIMB_IDLE;
    }
    if (flipped != 0) {
        velocity = -velocity;
    }
    // The slowing toward an end: from the fast clip's speed to a stop in 0.2 s.
    RampProfile ramp;
    easeStep = g_pathSpeedEaseRate * g_gameClock.dt;
    ramp.maxSpeed = __builtin_fabsf(self->pathBlendEntries[1].speed);
    ramp.endSpeed = 0.0f;
    ramp.rampTime = 0.2f;
    self->pathSpeedEased = -easeStep * velocity / ramp.maxSpeed + (1.0f - easeStep) * self->pathSpeedEased;
    // On an open path, slow to a stop before either end.
    if (curve->wrap == 0) {
        f32 startStop;
        f32 endStop;
        if (flipped != 0) {
            startStop = curve->lengths[0] + g_pathFinishMargin;
            endStop = curve->lengths[curve->count - 1] - g_pathStartMargin;
        } else {
            startStop = curve->lengths[0] + g_pathStartMargin;
            endStop = curve->lengths[curve->count - 1] - g_pathFinishMargin;
        }
        ApproachValueWithRamp(self->pathPos, startStop, g_gameClock.dt, &ramp, &startStopSpeed);
        ApproachValueWithRamp(self->pathPos, endStop, g_gameClock.dt, &ramp, &endStopSpeed);
        velocity = ClampBetween(velocity, -endStopSpeed, -startStopSpeed);
    }
    // Move along the path, then blend the two clips by speed; nearly still is the standing
    // sub-state.
    self->pathSpeed = -velocity;
    self->pathPos += -velocity * g_gameClock.dt;
    if (curve->wrap != 0) {
        self->pathPos = WrapModulo(self->pathPos, curve->vt->endLength(curve));
    }
    if (__builtin_fabsf(velocity) < 0.01f) {
        subState = PLAYER_SUBSTATE_CLIMB_IDLE;
        SetPlayerPadSelectMode(self, PATH_MOVE_STICK);
    } else {
        amount = (__builtin_fabsf(velocity) - __builtin_fabsf(self->pathBlendEntries[0].speed)) /
                 (__builtin_fabsf(self->pathBlendEntries[1].speed) - __builtin_fabsf(self->pathBlendEntries[0].speed));
        amount = ClampBetween(amount, 0.0f, 1.0f);
        self->pathBlendEntries[1].weight = amount;
        self->pathBlendEntries[0].weight = 1.0f - amount;
        SetBlendItemWeights((RuntimeAnimation*)self->pathBlendItem, sizeof(PlayerBlendEntry), PATH_BLEND_CLIP_COUNT, self->pathBlendEntries);
    }
    SetPlayerState(self, PLAYER_STATE_CLIMB, subState);
}

// One pin contact along axis, as deep as offset reaches along it.
static inline void PinAlongAxis(Player* self, TargetVector* path, Vec4* point, Vec4* axis, Vec4* offset, ContactRow* row)
{
    CreatePooledContact(self, path->parent, point, axis, Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(*offset), Vu0::Q(*axis))), CONTACT_KIND_PATH_PIN, 0, 0, row);
}

// Holds the player on its path through the frame's contacts: three contacts of
// CONTACT_KIND_PATH_PIN at the player's hand point, along the two directions across the path and
// along it, each as deep as the hand point (plus the pose offset) is off the path's point there.
// They go to the player's contact row with the path's collider, or to its own list extraContacts
// when the path is not on a collider. The depth is the fifth
// parameter of CreatePooledContact, where every caller's code has its $f12 move among the integer
// moves (docs/TOOLCHAIN.md, "local-alloc").
void PinPlayerToPath(Player* self)
{
    Vec4 pos;
    Vec4 dir;
    Vec4 handPoint;
    Vec4 delta;
    Vec4 perp[2];
    TargetVector* path = self->aimCurve;
    BodyContact** link;
    ContactRow* row;
    // The contact row of the path's root, or the player's own list.
    if (path->parent != 0 && (path->parent->desc->flags & CLASS_FLAG_COLLIDER) != 0) {
        ContactRow* found = self->contacts->head;
        Collider* root = (Collider*)((PlacedObject*)path->parent)->root;
        while (found != 0 && found->other != root) {
            found = found->next;
        }
        row = found;
        link = row->link;
    } else {
        link = &self->extraContacts;
        row = (ContactRow*)link;
    }
    // The path's point and direction at the player, in world space, and the two directions across
    // it.
    if (self->aimCurve->curve->vt->sampleAtLength != 0) {
        self->aimCurve->curve->vt->sampleAtLength(self->aimCurve->curve, self->pathPos, &pos, &dir);
    }
    TransformPointBetweenFrames((PlacedObject*)self->aimCurve->parent, 0, &pos, &pos);
    TransformDirectionBetweenFrames((PlacedObject*)self->aimCurve->parent, 0, &dir, &dir);
    Vu0::Set(dir, Vu0::NormalizeOrMoved(Vu0::Q(dir), *(const u128*)&g_unitZVector));
    BuildPerpendicularPair(&dir, perp, &g_unitXVector, &g_unitZVector);
    TransformPointBetweenFrames(self, 0, &self->climbHandPoint, &handPoint);
    Vu0::Q(delta) = Vu0::Sub(Vu0::Add(Vu0::Q(handPoint), Vu0::Q(self->pathPoseOffset)), Vu0::Q(pos));
    PinAlongAxis(self, path, &handPoint, &perp[0], &delta, row);
    PinAlongAxis(self, path, &handPoint, &perp[1], &delta, row);
    PinAlongAxis(self, path, &handPoint, &dir, &delta, row);
    *link = (BodyContact*)row->head;
}

// Changes the player's path move mode; leaving PATH_MOVE_STICK takes a pad-select hold and shows
// the counted screen element, and going back to it releases and hides them.
void SetPlayerPadSelectMode(Player* self, s32 mode)
{
    if (self->padSelectMode != mode) {
        if (self->padSelectMode == PATH_MOVE_STICK) {
            AcquirePadSelectFlag(self->world);
            ShowCountedScreenElement(self->world);
        }
        self->padSelectMode = mode;
        if (mode == PATH_MOVE_STICK) {
            ReleasePadSelectFlag(self->world);
            HideCountedScreenElement(self->world);
        }
    }
}

// Puts the player on a path and has it grab on: a new path is handed over (when the player is
// on one already, the old path gets SCRIPT_EVENT_PLAYER_OFF_PATH and loses the player as a
// listener, the new one gets SCRIPT_EVENT_PLAYER_ON_PATH and the listener), the bound object and
// aim target are cleared and the place along it is the nearest to the player; then the player is
// turned to its frame there and moved so that its hand point is on the path.
void SetPlayerPath(Player* self, TargetVector* path)
{
    Vec4 pos;
    Mat3 rot;
    Vec4 localPoint;
    Vec4 worldPos;
    // A new path: hand the player over (events and listeners) when it is on a path already, and
    // find its place along the new one.
    if (self->aimCurve != path) {
        if (self->state == PLAYER_STATE_CLIMB) {
            TriggerScriptEvent(self->aimCurve, SCRIPT_EVENT_PLAYER_OFF_PATH, 0, 0);
            self->aimCurve->desc->removeListener(self->aimCurve, self);
            TriggerScriptEvent(path, SCRIPT_EVENT_PLAYER_ON_PATH, 0, 0);
            path->desc->addListener(path, self);
        }
        self->aimCurve = path;
        self->boundObject = 0;
        self->aimTarget = 0;
        TransformPointBetweenFrames(0, (PlacedObject*)path->parent, &self->worldPos, &pos);
        if (path->curve->vt->findNearestPoint != 0) {
            path->curve->vt->findNearestPoint(path->curve, &pos, 0, 0, 0, 0, &self->aimCurvePos);
        }
    }
    // Turn and move the player so that its hand point is on the path, then grab on.
    PlaceOnPathAt(self, path, &rot, self->aimCurvePos);
    self->desc02()->setRotation(self, &rot);
    if (path->curve->vt->sampleAtLength != 0) {
        path->curve->vt->sampleAtLength(path->curve, self->aimCurvePos, &pos, 0);
    }
    TransformPointBetweenFrames((PlacedObject*)path->parent, self, &pos, &localPoint);
    Vu0::Q(localPoint) = Vu0::Sub(Vu0::Q(localPoint), Vu0::Q(self->climbHandPoint));
    TransformPointBetweenFrames(self, 0, &localPoint, &worldPos);
    self->desc02()->setPosition(self, &worldPos);
    SetPlayerState(self, PLAYER_STATE_CLIMB, PLAYER_SUBSTATE_CLIMB_GRAB);
}
