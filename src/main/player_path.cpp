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

// What the player watches while it follows the path (+0x2230) in states 0x17 and 0x1B: a record
// whose second word points to an object with a float at +0x34, and a float at +0x14.
struct PathWatch { u8 pad00[8]; struct PathWatchTarget* target; u8 pad0C[8]; f32 time; };   // an AnimationPlayer: its animation and time
struct PathWatchTarget { u8 pad00[0x34]; f32 length; };                                     // the animation's length (Animation::length)

// The pad's stick (+0x40, +0x44) as ControlPlayerOnPath reads it.
struct PathPad { u8 pad00[0x40]; f32 x; f32 y; };

// The easing ApproachValueWithRamp takes: a rate, then two more values.
struct PathRamp { f32 rate; f32 endSpeed; f32 rampTime; f32 maxAccel; };   // a RampProfile (ramp_profile.h)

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

// Builds the player's blend of its two path animation entries: samples the frame chain of each,
// stores the value, builds the combined blend animation (kind 0x10, 2 entries) and sets the blend's
// starting values from the average of two stored values.
void CreatePlayerTwoEntryBlend(Player* self)
{
    f32 out[4];
    PlayerBlendEntry* e = self->pathBlendEntries;
    s32 i = 1;
    do {
        SampleAnimationFrameChain((BlendAnimationView*)e->anim, 0.0f, 1.0f, (PlacedObject*)self->linkPartB, (PlacedObject*)self, 1, 0, 0, (Vec4*)out, 0);
        e->speed = out[2];
        e++;
        i--;
    } while (i >= 0);
    BuildCombinedBlendAnimation(self, 0x10, 2, (u8*)self->pathBlendEntries, 0, 0, 0, (BlendAnimation**)&self->pathBlendItem);
    SampleAnimationFrameChain((BlendAnimationView*)self->pathIdleAnim, 0.0f, 1.0f, (PlacedObject*)self->armPartA, (PlacedObject*)self, 1, &self->climbHandPoint, 0, 0, 0);
    SampleAnimationFrameChain((BlendAnimationView*)self->pathIdleAnim, 0.0f, 1.0f, (PlacedObject*)self->linkPartB, (PlacedObject*)self, 1, &self->climbFootPoint, 0, 0, 0);
    f32 avg = (self->climbHandPoint.x + self->climbFootPoint.x) * 0.5f;
    self->climbFootPoint.y = 0.0f;
    self->climbHandPoint.y = 0.0f;
    self->climbFootPoint.x = avg;
    self->climbHandPoint.x = avg;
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

// The player's frame on its path at a length: the path's start direction, then lengths stepped
// out on both sides until the direction there turns less than 0.9 away from it, the shortest-arc
// rotation of the path's offset, and the frame built from the first direction and that offset,
// turned about when 0x221C is set.
void PlaceOnPathAt(Player* self, TargetVector* path, Mat3* out, f32 length)
{
    Vec4 start;
    Vec4 first;
    Vec4 dir;
    Vec4 ahead;
    PathCurve* h = path->curve;
    f32 total = h->vt->endLength(h);
    if (h->vt->sampleAtTime != 0) {
        h->vt->sampleAtTime(h, *h->times, 0, &start);
    }
    Vu0::Q(start) = Vu0::NormalizeOr(Vu0::Q(start), Vu0::Q(g_unitXVector));
    s32 i = 0;
    for (;; i++) {
        f32 step;
        if (i & 1) {
            step = (f32)(i + 1) * g_pathPlaceStep[0];
        } else {
            step = (f32)i * -g_pathPlaceStep[0];
        }
        f32 at = length + step;
        if (h->wrap == 0) {
            if (at < *h->lengths) {
                continue;
            }
            if (total < length) {
                continue;
            }
        } else {
            at = WrapModulo(at, total);
        }
        Vec4 behind;
        if (h->vt->sampleAtLength != 0) {
            h->vt->sampleAtLength(h, at + g_pathProbeDistance, &ahead, 0);
            if (h->vt->sampleAtLength != 0) {
                h->vt->sampleAtLength(h, at - g_pathProbeDistance, &behind, 0);
            }
        }
        Vu0::Vec d = NormalizeOrElse(Vu0::Sub(Vu0::Vec::Of(ahead), Vu0::Vec::Of(behind)), Vu0::Vec::Of(g_unitZVector));
        Vu0::Q(dir) = d.q;
        if (i == 0) {
            *(Vu0::Vec*)&first = d;
        }
        if (-0.9f < Vu0::ToFloat(Vu0::Dot(Vu0::Q(start), Vu0::Q(dir)))) {
            break;
        }
    }
    Mat3 arc;
    BuildShortestArcRotation(&start, &dir, &arc);
    Vu0::Q(ahead) = Vu0::Rotate(arc, Vu0::Q(path->sideAxis));
    TransformDirectionBetweenFrames((PlacedObject*)path->parent, 0, &first, &first);
    TransformDirectionBetweenFrames((PlacedObject*)path->parent, 0, &ahead, &ahead);
    Mat3 m;
    u128 z = Vu0::NormalizeOr(Vu0::Q(first), Vu0::Q(g_unitZVector));
    Vu0::Q(m.r[2]) = z;
    u128 c = Vu0::Cross(z, Vu0::Q(ahead));
    u128 fy = Vu0::Q(g_unitYVector);
    u128 cl = Vu0::Length(c);
    Vu0::Vec y;
    if (Vu0::ToFloatMoved(cl) < 0.0001f) {
        y.q = fy;
    } else {
        y.q = Vu0::DivX(c, cl);
    }
    Vu0::Q(m.r[0]) = Vu0::Cross(y.q, Vu0::Q(m.r[2]));
    Vu0::Q(m.r[1]) = y.q;
    if (self->pathFlipped != 0) {
        // The -1 vector is stored to a local of its own after the two products (retail's sqc2
        // to the frame before the rows' stores, scheduled after both vmulx).
        Vec4 flip;
        Vu0::Vec k;
        k.q = Vu0::FromFloat(-1.0f);
        Vu0::Vec flippedRow2 = Vu0::MulX(Vu0::Vec::Of(m.r[2]), k);
        Vu0::Vec flippedRow1 = Vu0::MulX(Vu0::Vec::Of(m.r[1]), k);
        *(Vu0::Vec*)&flip = k;
        *(Vu0::Vec*)&m.r[1] = flippedRow1;
        *(Vu0::Vec*)&m.r[2] = flippedRow2;
    }
    if (out != 0) {
        *out = m;
    }
}

// Moves the player one step along the path: places the goal pose on the path at the current
// position, then turns the player's rotation to it with a spin blend (limited by the time left in
// the sub-states 0x17 and 0x1B, otherwise it takes the placed pose directly).
void StepPlayerOnPath(Player* self)
{
    Mat3 placed;
    Mat3 goal;
    Mat3 delta;
    Vec4 axis;
    Vec4 k;
    Vec4 angle;
    PlaceOnPathAt(self, self->aimCurve, &placed, self->pathPos);
    if (self->subState == PLAYER_SUBSTATE_CLIMB_GRAB || self->subState == PLAYER_SUBSTATE_CLIMB_TURN) {
        PathWatch* watch = (PathWatch*)self->stateAnimPlayer;
        f32 dt = g_gameClock.dt;
        f32 t = watch->target->length - watch->time;
        BlendRotationsWithSpin(dt >? t, dt, 1.0f, &self->rot, &self->angularVelocity, &placed, &g_zeroVector, &goal, 0, 0);
    } else {
        goal = placed;
    }
    MultiplyMatrices3x3(&self->rot, &goal, &delta);
    MatrixToAxisAngle(&delta, (f32*)&angle, &axis);
    Vu0::Q(k) = Vu0::FromFloat(angle.x / g_gameClock.dt);
    Vu0::Q(self->angularVelocity) = Vu0::MulX(Vu0::Q(axis), Vu0::Q(k));
}

// v clamped to lo to hi.
static inline f32 ClampBetween(f32 v, f32 lo, f32 hi)
{
    if (v < lo) {
        return lo;
    }
    if (hi < v) {
        return hi;
    }
    return v;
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

// Per-frame control of the player while it moves along a path object: reads the stick, turns it
// into a direction along the path (reversed when the path is flipped), picks the player's sub-state
// (0x19 and 0x1A for the two directions, 0x18 standing still) and sets its speed and position along
// the path.
void ControlPlayerOnPath(Player* self, PathPad* pad)
{
    TargetVector* path = self->aimCurve;
    PathCurve* holder = path->curve;
    Vec4 a;
    Vec4 b;
    Vec4 pa;
    Vec4 pb;
    Vec4 dir;
    f32 t;
    f32 lo;
    f32 hi;
    s32 state;
    f32 amount;
    f32 vel;
    s32 rev;
    f32 k;

    // Ease the pose offset back to nothing; no more while grabbing on or turning round.
    Vu0::Q(self->pathPoseOffset) = ApproachPointWithRamp(Vu0::Q(self->pathPoseOffset), Vu0::Q(g_zeroVector), g_gameClock.dt, (RampProfile*)g_pathVelocityRamp, 0);
    if (self->subState == PLAYER_SUBSTATE_CLIMB_GRAB || self->subState == PLAYER_SUBSTATE_CLIMB_TURN) {
        Vu0::Set(self->headingVelocity, Vu0::Zero());
        return;
    }
    // The path's direction at the player, from points a probe distance either side.
    if (holder->vt->sampleAtLength) {
        holder->vt->sampleAtLength(holder, self->pathPos + g_pathProbeDistance, &a, 0);
    }
    if (holder->vt->sampleAtLength) {
        holder->vt->sampleAtLength(holder, self->pathPos - g_pathProbeDistance, &b, 0);
    }
    TransformPointBetweenFrames((PlacedObject*)path->parent, 0, &a, &a);
    TransformPointBetweenFrames((PlacedObject*)path->parent, 0, &b, &b);
    Vu0::Set(dir, Vu0::NormalizeOr(Vu0::Sub(Vu0::Q(a), Vu0::Q(b)), Vu0::Q(g_unitZVector)));
    // Under the stick's control: a steep stretch going the wrong way for the player's facing, or a
    // fast enough reversal, turns the player round.
    if (self->padSelectMode == -1) {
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
        ProjectPointToCamera(g_camera, &a, (f32*)&pa);
        ProjectPointToCamera(g_camera, &b, (f32*)&pb);
    } else {
        Vec4 c;
        Vec4 d;
        BaseObject* frame = path->target->parent;
        PathCurve* guide = path->target->curve;
        TransformPointBetweenFrames(0, (PlacedObject*)frame, &self->worldPos, &c);
        if (guide->vt->findNearestPoint) {
            guide->vt->findNearestPoint(guide, &c, 0, 0, 0, 0, &t);
        }
        t = ClampBetween(t, g_pathProbeDistance, guide->vt->endLength(guide) - g_pathProbeDistance);
        if (guide->vt->sampleAtLength) {
            guide->vt->sampleAtLength(guide, t + g_pathProbeDistance, &c, 0);
        }
        TransformPointBetweenFrames((PlacedObject*)frame, 0, &c, &d);
        ProjectPointToCamera(g_camera, &c, (f32*)&pa);
        if (guide->vt->sampleAtLength) {
            guide->vt->sampleAtLength(guide, t - g_pathProbeDistance, &c, 0);
        }
        TransformPointBetweenFrames((PlacedObject*)frame, 0, &c, &d);
        ProjectPointToCamera(g_camera, &c, (f32*)&pb);
    }
    Vu0::Set(dir, Vu0::Sub(Vu0::Q(pa), Vu0::Q(pb)));
    dir.z = 0.0f;
    Vu0::Set(dir, Vu0::NormalizeOr(Vu0::Q(dir), Vu0::Q(g_unitYVector)));
    // The way to move: forced by the pad select mode, or the stick along the screen direction. The
    // stick picks a side past 0.35 and keeps it until pushed the other way (past 0.7) or let go
    // (below 0.25).
    switch (self->padSelectMode) {
    case 0:
        state = self->pathFlipped ? 0x1A : 0x19;
        amount = 1.0f;
        break;
    case 1:
        state = self->pathFlipped ? 0x19 : 0x1A;
        amount = 1.0f;
        break;
    default: {
        Vec4 stick;
        Vu0::Set(stick, Vu0::FromFloats(pad->x, pad->y, 0.0f));
        f32 mag = NormalizeVector(stick, g_zeroVector);
        amount = Vu0::ToFloat(Vu0::Dot(Vu0::Q(dir), Vu0::Q(stick)));
        switch (self->pathStickSide) {
        case 0:
            if (mag < 0.25f) {
                self->pathStickSide = -1;
            } else if (amount < -0.7f) {
                self->pathStickSide = 1;
            }
            break;
        case 1:
            if (mag < 0.25f) {
                self->pathStickSide = -1;
            } else if (0.7f < amount) {
                self->pathStickSide = 0;
            }
            break;
        case -1:
            if (0.35f < mag) {
                if (0.0f <= amount) {
                    self->pathStickSide = 0;
                } else {
                    self->pathStickSide = 1;
                }
            }
            break;
        }
        switch (self->pathStickSide) {
        case 0:
            state = self->pathFlipped ? 0x1A : 0x19;
            amount = mag;
            break;
        case 1:
            state = self->pathFlipped ? 0x19 : 0x1A;
            amount = mag;
            break;
        case -1:
            state = 0x18;
            amount = 0.0f;
            break;
        }
        break;
    }
    }
    // The speed between the slow and fast clips' speeds, signed by the way and the path's flip, and
    // eased for the turn test.
    rev = self->pathFlipped;
    if (0.01f < amount) {
        vel = (1.0f - amount) * self->pathBlendEntries[0].speed + amount * self->pathBlendEntries[1].speed;
        if (state == 0x1A) {
            vel = -vel;
        }
    } else {
        vel = 0.0f;
        state = 0x18;
    }
    if (rev != 0) {
        vel = -vel;
    }
    PathRamp ramp;
    k = g_pathSpeedEaseRate * g_gameClock.dt;
    ramp.rate = __builtin_fabsf(self->pathBlendEntries[1].speed);
    ramp.endSpeed = 0.0f;
    ramp.rampTime = 0.2f;
    self->pathSpeedEased = -k * vel / ramp.rate + (1.0f - k) * self->pathSpeedEased;
    // On an open path, slow to a stop before either end.
    if (holder->wrap == 0) {
        f32 start;
        f32 end;
        if (rev != 0) {
            start = holder->lengths[0] + g_pathFinishMargin;
            end = holder->lengths[holder->count - 1] - g_pathStartMargin;
        } else {
            start = holder->lengths[0] + g_pathStartMargin;
            end = holder->lengths[holder->count - 1] - g_pathFinishMargin;
        }
        ApproachValueWithRamp(self->pathPos, start, g_gameClock.dt, (RampProfile*)&ramp, &lo);
        ApproachValueWithRamp(self->pathPos, end, g_gameClock.dt, (RampProfile*)&ramp, &hi);
        vel = ClampBetween(vel, -hi, -lo);
    }
    // Move along the path, then blend the two clips by speed; nearly still is the standing
    // sub-state.
    self->pathSpeed = -vel;
    self->pathPos += -vel * g_gameClock.dt;
    if (holder->wrap != 0) {
        self->pathPos = WrapModulo(self->pathPos, holder->vt->endLength(holder));
    }
    if (__builtin_fabsf(vel) < 0.01f) {
        state = 0x18;
        SetPlayerPadSelectMode(self, -1);
    } else {
        amount = (__builtin_fabsf(vel) - __builtin_fabsf(self->pathBlendEntries[0].speed)) /
                 (__builtin_fabsf(self->pathBlendEntries[1].speed) - __builtin_fabsf(self->pathBlendEntries[0].speed));
        amount = ClampBetween(amount, 0.0f, 1.0f);
        self->pathBlendEntries[1].weight = amount;
        self->pathBlendEntries[0].weight = 1.0f - amount;
        SetBlendItemWeights((BlendAnimationView*)self->pathBlendItem, 0x10, 2, self->pathBlendEntries);
    }
    SetPlayerState(self, PLAYER_STATE_CLIMB, state);
}

// The player held on its path: the contact row for the path's frame's root (or the player's own
// list extraContacts when the frame has no flag 2), the point and direction at the player's length
// in world space, and three contacts of kind 0xB, along the two directions across the path and
// along it, each at the offset of the player's point from the path's. The depth is the fifth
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
    ContactRow03* row;
    // The contact row of the path's root, or the player's own list.
    if (path->parent != 0 && (path->parent->desc->flags & 2) != 0) {
        ContactRow03* r = self->contacts->head;
        Collider* key = (Collider*)((PlacedObject*)path->parent)->root;
        while (r != 0 && r->other != key) {
            r = r->next;
        }
        row = r;
        link = row->link;
    } else {
        link = &self->extraContacts;
        row = (ContactRow03*)link;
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
    CreatePooledContact(self, path->parent, &handPoint, &perp[0], Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(delta), Vu0::Q(perp[0]))), 0xB, 0, 0, row);
    CreatePooledContact(self, path->parent, &handPoint, &perp[1], Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(delta), Vu0::Q(perp[1]))), 0xB, 0, 0, row);
    CreatePooledContact(self, path->parent, &handPoint, &dir, Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(delta), Vu0::Q(dir))), 0xB, 0, 0, row);
    *link = (BodyContact*)row->head;
}

// Changes the player's pad select mode; leaving -1 takes a pad-select hold and shows the
// counted screen element, and going back to -1 releases and hides them.
void SetPlayerPadSelectMode(Player* self, s32 mode)
{
    if (self->padSelectMode != mode) {
        if (self->padSelectMode == -1) {
            AcquirePadSelectFlag(self->world);
            ShowCountedScreenElement(self->world);
        }
        self->padSelectMode = mode;
        if (mode == -1) {
            ReleasePadSelectFlag(self->world);
            HideCountedScreenElement(self->world);
        }
    }
}

// Binds the player to a path object (or another): when the player was already on a path (state 7)
// it sends the old one script event 3 and its leave method and the new one event 2 and its enter
// method, then stores the path, clears the bound object and aim target, and places the player on
// it.
void SetPlayerPath(Player* self, TargetVector* path)
{
    Vec4 pos;
    Mat3 rot;
    Vec4 localPoint;
    Vec4 world;
    // A new path: hand the player over (events and listeners) when it is on a path already, and
    // find its place along the new one.
    if (self->aimCurve != path) {
        if (self->state == PLAYER_STATE_CLIMB) {
            TriggerScriptEvent(self->aimCurve, 3, 0, 0);
            self->aimCurve->desc->removeListener(self->aimCurve, self);
            TriggerScriptEvent(path, 2, 0, 0);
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
    TransformPointBetweenFrames(self, 0, &localPoint, &world);
    self->desc02()->setPosition(self, &world);
    SetPlayerState(self, PLAYER_STATE_CLIMB, PLAYER_SUBSTATE_CLIMB_GRAB);
}
