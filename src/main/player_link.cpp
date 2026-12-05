// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "game_clock.h"
#include "player_state.h"
#include "asm_functions.h"
#include "asm_func.h"
#include "vu0.h"
#include "globals.h"
#include "switched_collider.h"
#include "attachment.h"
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
#include "functions/player_link.h"
#include "functions/pose_source.h"
#include "functions/symmetric_solve.h"
#include "functions/turning_collider.h"
#include "functions/world_contacts.h"
#include "functions/warp_menu.h"

typedef u64 Quad128 __attribute__((mode(TI)));

// What the player's link system (Player::linkSystem) and its parts are read as.
struct LinkSystem { u8 pad0[4]; PlacedObject* object; };
struct LinkedRootHolder { s32 pad0; void* root; };
struct LinkedPartBlend { u8 pad0[0x34]; f32 length; };   // the blend's length (Animation::length)
struct LinkAimMessage { u8 pad0[0x14]; f32 time; f32 speed; }; // the state's animation player (AnimationPlayer::time, speed)

extern "C" f32 ArctangentOfRatio(f32 y, f32 x);

#define LINK_HALF_TURN 3.14159274f
#define LINK_QUARTER_TURN 1.57079637f
#define LINK_STICK_DEAD_ZONE 0.3f           // Player::stickLevel above which the stick counts
#define LINK_STICK_TOWARD_ANGLE 1.04719758f // 60 degrees either side of the heading: a push toward
#define LINK_STICK_AWAY_ANGLE 2.09439516f   // beyond 120 degrees: a push away
#define LINK_CLASS_FLAG_COLLIDER 2          // BaseObjectDescriptor::flags: a collider class, with a root body [inference: the classes that apply a pending move]
#define LINK_PAIR_FORCED 0x40               // SetContactPairFlags: the pair is kept in contact whatever its overlap
#define LINK_CONTACT_ONE_SIDED 10           // BodyContact::kind: pushes apart only
#define LINK_CONTACT_TWO_SIDED 11           // holds both ways (collider.cpp's CONTACT_KIND_TWO_SIDED)

// AddPlayerObjectContacts's flags, per axis of its frame.
enum PlayerContactAxes {
    PLAYER_CONTACT_HOLD_X = 0x01,   // always a two-sided contact
    PLAYER_CONTACT_HOLD_Y = 0x02,
    PLAYER_CONTACT_HOLD_Z = 0x04,
    PLAYER_CONTACT_STOP_X = 0x08,   // a one-sided contact once at or below the origin
    PLAYER_CONTACT_STOP_Y = 0x10,
    PLAYER_CONTACT_STOP_Z = 0x20,
};

// The file's .data, in retail's order: the constants of its assembly.
float g_linkAlongDrag = -0.25f;
float g_linkSwingAcrossDrag = -2.5f;
float g_linkRestAcrossDrag = -1.0f;
float g_linkKickDuration = 0.25f;
float g_linkKickAcceleration[4] = {5.0f, 0.0f, 0.0f, 0.0f};
float g_linkKickCurve[4] = {0.5f, -0.00999999978f, 0.0f, 0.0f};
float g_linkLengthRamp[4] = {1000.0f, 0.0f, 0.25f, 5000.0f};
float g_linkLengthMin = 75.0f;
float g_linkLengthMax = 230.0f;
float g_linkTurnRamp[3] = {15.0f, 0.0f, 0.100000001f};
float g_linkTowardHoldTime = 1.39999998f;
float g_linkAwayHoldTime = 1.39999998f;
float g_linkIdleDelay = 0.25f;
float g_linkAlignedAngle = 0.100000001f;
float g_linkMisalignedAngle = 0.400000006f;
float g_linkSlowSpeed = 80.0f;
float g_linkFastSpeed = 120.0f;
float g_linkWeightRamp[4] = {1.0f, 0.0f, 0.100000001f, 0.0f};
float g_linkBlendRamp[3] = {4.0f, 0.0f, 0.100000001f};
float g_linkAngleScale = 1.70000005f;
float g_linkAngleRateLimit = 3.0f;
float g_linkPoseTiltA = 3.5f;
float g_linkPoseTiltB = -1.70000005f;
float g_linkPoseOffsetRamp[3] = {3000.0f, 1000.0f, 0.150000006f};
float g_linkPoseRotationRamp[3] = {30.0f, 10.0f, 0.150000006f};

// Three blend items of 12 bytes, as CreateThreeEntryBlend sets their weights (0, 0, 1).
struct ThreeBlendRecord { s32 weight0; u8 pad0[0xC - 0x4]; s32 weight1; u8 pad1[0x18 - 0x10]; f32 weight2; };

// Builds a combined blend animation of three entries from the record (the last weight starting at
// 1) and gives it in *out if requested.
void CreateThreeEntryBlend(void* owner, ThreeBlendRecord* record, void** out)
{
    void* blend;
    record->weight0 = 0;
    record->weight1 = 0;
    record->weight2 = 1.0f;
    BuildCombinedBlendAnimation((Collider*)owner, 12, 3, (u8*)record, 0, 0, 0, (RuntimeAnimation**)&blend);
    SetBlendItemWeights((RuntimeAnimation*)blend, 12, 3, record);
    if (out != 0) {
        *out = blend;
    }
}

// A row of the link's system: an object's response to a unit impulse along one axis, in its
// velocity and in its spin.
struct LinkRow {
    Vec4 linear;
    Vec4 angular;
};

// The right-hand side of the link's system, read as components by index.
struct __attribute__((aligned(16))) LinkVector {
    f32 v[4];
};

// Works out the impulse at point (the hook) that gives the player and the body the hook hangs from
// the relative acceleration target: for each axis it measures how the point's velocity on each
// changes per unit impulse (mass, inverse inertia; the anchor body's impulse the other way), then
// factors and solves the 3 by 3 system. Each body's velocity and spin change go to out, in its
// parent's frame.
void SolvePlayerLinkSystem(PlacedObject* playerBody, PlacedObject* anchorBody, Vec4* point, const LinkVector* target, LinkRow* out)
{
    PlacedObject* bodies[2];
    Vec4 points[2];
    Vec4 axis;
    Vec4 torqueArm;
    Vec4 linearResponse;
    Vec4 angularResponse;
    LinkRow responses[2][3];
    Vec4 pointVelocity[2];
    Vec4 relativeResponse[3];
    f32 system[3][3];
    f32 factored[3][3];
    f32 wanted[3];
    f32 impulse[3];
    s32 bodyIndex;
    s32 axisIndex;
    s32 flipped = 1;    // the object whose impulse is turned the other way

    bodies[0] = playerBody;
    bodies[1] = anchorBody;
    points[0] = playerBody->worldPos;
    points[1] = *point;
    for (axisIndex = 0; axisIndex < 3; axisIndex++) {
        for (bodyIndex = 0; bodyIndex < 2; bodyIndex++) {
            PlacedObject* body = bodies[bodyIndex];
            axis = g_identityMatrix.r[axisIndex];
            if (bodyIndex == flipped) {
                Vu0::Q(axis) = Vu0::MulX(Vu0::Vec::Of(axis), Vu0::Vec::Scalar(-1.0f)).q;
            }
            Vu0::Vec pointPos = Vu0::Vec::Of(points[bodyIndex]);
            Vu0::Vec center = Vu0::Vec::Of(body->worldPos);
            Vu0::Vec arm = Vu0::Sub(pointPos, center);
            Vu0::Set(torqueArm, Vu0::Cross(arm, Vu0::Vec::Of(axis)).q);
            Vu0::Vec mass = Vu0::Vec::ScalarAtValue(((Collider*)body)->mass);
            Vu0::Set(linearResponse, Vu0::DivX(Vu0::Vec::Of(axis), mass).q);
            ConstrainVectorByParentAnchor((Collider*)body, (VectorConstraint*)&((Collider*)body)->linearAnchor, &linearResponse, &responses[bodyIndex][axisIndex].linear, 0);
            ApplyColliderInverseInertia((Collider*)body, &torqueArm, &angularResponse);
            ConstrainVectorByParentAnchor((Collider*)body, (VectorConstraint*)&((Collider*)body)->angularAnchor, &angularResponse, &responses[bodyIndex][axisIndex].angular, 0);
            ComputeColliderPointVelocity((Collider*)body, point, (ImpulseRow*)&responses[bodyIndex][axisIndex], &pointVelocity[bodyIndex]);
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
    FactorSymmetricMatrix(3, &system[0][0], &factored[0][0]);
    SolveFactoredSystem(3, &factored[0][0], wanted, impulse);
    for (bodyIndex = 0; bodyIndex < 2; bodyIndex++) {
        Vu0::Vec linearWeight0 = Vu0::Vec::ScalarAtValue(impulse[0]);
        Vu0::Vec linear0 = Vu0::Vec::Of(responses[bodyIndex][0].linear);
        Vu0::Vec linearWeight1 = Vu0::Vec::ScalarAtValue(impulse[1]);
        Vu0::Vec linear1 = Vu0::Vec::Of(responses[bodyIndex][1].linear);
        Vu0::Vec linearWeight2 = Vu0::Vec::ScalarAtValue(impulse[2]);
        Vu0::Vec linear2 = Vu0::Vec::Of(responses[bodyIndex][2].linear);
        Vu0::Q(out[bodyIndex].linear) = Vu0::MulXSum3(linear0, linearWeight0, linear1, linearWeight1, linear2, linearWeight2).q;
        Vu0::Vec angularWeight0 = Vu0::Vec::ScalarAtValue(impulse[0]);
        Vu0::Vec angular0 = Vu0::Vec::Of(responses[bodyIndex][0].angular);
        Vu0::Vec angularWeight1 = Vu0::Vec::ScalarAtValue(impulse[1]);
        Vu0::Vec angular1 = Vu0::Vec::Of(responses[bodyIndex][1].angular);
        Vu0::Vec angularWeight2 = Vu0::Vec::ScalarAtValue(impulse[2]);
        Vu0::Vec angular2 = Vu0::Vec::Of(responses[bodyIndex][2].angular);
        Vu0::Q(out[bodyIndex].angular) = Vu0::MulXSum3(angular0, angularWeight0, angular1, angularWeight1, angular2, angularWeight2).q;
        TransformDirectionBetweenFrames(0, (PlacedObject*)bodies[bodyIndex]->parent, &out[bodyIndex].linear, &out[bodyIndex].linear);
        TransformDirectionBetweenFrames(0, (PlacedObject*)bodies[bodyIndex]->parent, &out[bodyIndex].angular, &out[bodyIndex].angular);
    }
}

// The game clock as the link reads it.
static inline const f32& ClockDt(const GameClock* c) { return c->dt; }
static inline f32 ClockTime(const GameClock* c) { return c->time; }

// v made unit length in place, or the fallback when it is shorter than 0.0001; its length.
static inline f32 NormalizeInPlace(Vec4* v, const Vec4& fallback)
{
    u128 len = Vu0::Length(Vu0::Q(*v));
    if (Vu0::ToFloat(len) < 0.0001f) {
        *v = fallback;
    } else {
        Vu0::Q(*v) = Vu0::DivX(Vu0::Q(*v), len);
    }
    return Vu0::ToFloatMoved(len);
}

// Places the player swinging on the hook he is bound to: the anchor's frame and motion, the swing's
// turning about the anchor eased and damped (kicked by a push), its length kept, and the
// acceleration that gives it, handed to the link's system when there is one.
void PlacePlayerOnLinkedObject(Player* self)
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
    HookSpot* anchor = self->boundObject;
    // The swing now: the player's way from the anchor, his speed across it, and gravity's turn.
    GetObjectWorldPosition(anchor, &anchorPos);
    GetObjectWorldRotation(self->boundObject, &anchorRot);
    ComputeObjectMotionInFrame((PlacedObject*)self->boundObject->parent, 0, &anchorPos, &anchorMotion, 0, 0, 0);
    Vu0::Q(offset) = Vu0::Q(dir) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(anchorPos));
    f32 dist = NormalizeInPlace(&dir, g_unitZVector);
    Vu0::Q(relativeVel) = Vu0::Sub(Vu0::Q(self->velocity), Vu0::Q(anchorMotion));
    f32 speed = SplitVectorAlongAxis(&relativeVel, &dir, &along, &across);
    Vu0::Vec swingAxis = Vu0::NormalizeOr(Vu0::Cross(Vu0::Vec::Of(dir), Vu0::Vec::Of(across)), Vu0::Vec::Of(g_unitXVector));
    Vu0::Set(swingNormal, swingAxis.q);
    Vu0::Set(swingRate, Vu0::MulX(swingAxis, Vu0::Vec::Scalar(Vu0::ToFloatMoved(Vu0::Length(Vu0::Vec::Of(across))) / dist)).q);
    Vu0::Vec gravity = Vu0::Vec::Of(self->gravity);
    Vu0::Vec gravityAcross = Vu0::Sub(gravity, Vu0::MulX(Vu0::Vec::Of(dir), Vu0::Dot(gravity, Vu0::Vec::Of(dir))));
    Vec4 result;    // gravity across the rope; at the end, the acceleration handed on
    Vu0::Set(result, gravityAcross.q);
    Vu0::Vec gravityAxis = Vu0::NormalizeOr(Vu0::Cross(Vu0::Vec::Of(dir), gravityAcross), Vu0::Vec::Of(g_unitYVector));
    Vec4 gravityNormal;
    Vu0::Set(gravityNormal, gravityAxis.q);
    Vec4 gravityRate;
    Vu0::Set(gravityRate, Vu0::MulX(gravityAxis, Vu0::Vec::Scalar(Vu0::ToFloat(Vu0::Length(Vu0::Vec::Of(result))) / dist)).q);
    // Damp the turning (less across the hook while pushing), and kick it at the start of a push.
    f32 acrossDrag;
    if (self->subState == PLAYER_SUBSTATE_SWING_PUSH_TOWARD || self->subState == PLAYER_SUBSTATE_SWING_PUSH_AWAY) {
        acrossDrag = g_linkSwingAcrossDrag;
    } else {
        acrossDrag = g_linkRestAcrossDrag;
    }
    Vec4 turnRate;
    Vec4 turnAlong;
    Vec4 turnAcross;
    Vu0::Q(turnRate) = Vu0::MulAddX(Vu0::Q(swingRate), Vu0::Q(gravityRate), Vu0::ScalarAt(ClockDt(&g_gameClock)));
    SplitVectorAlongAxis(&turnRate, &anchorRot.r[1], &turnAlong, &turnAcross);
    f32 dt = ClockDt(&g_gameClock);
    Vu0::Q(turnRate) = Vu0::MulXSum(Vu0::Q(turnAlong), Vu0::Scalar(g_linkAlongDrag * dt + 1.0f), Vu0::Q(turnAcross), Vu0::Scalar(acrossDrag * dt + 1.0f));
    if (self->subState == PLAYER_SUBSTATE_SWING_PUSH_TOWARD || self->subState == PLAYER_SUBSTATE_SWING_PUSH_AWAY) {
        if (ClockTime(&g_gameClock) - self->subStateStartTime < g_linkKickDuration) {
            f32 push = dt * g_linkKickAcceleration[0];
            if (self->subState == PLAYER_SUBSTATE_SWING_PUSH_TOWARD) {
                push = -push;
            }
            if (self->linkReversed != 0) {
                push = -push;
            }
            f32 acrossSpeed = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(across)));
            f32 fallAccel = -self->gravity.z;
            f32 kickTime = (fallAccel * offset.z + acrossSpeed * (acrossSpeed * 0.5f)) / fallAccel;
            push *= g_unitRange.Limit(g_linkKickCurve[0] + kickTime * (g_linkKickCurve[1] + kickTime * g_linkKickCurve[2]));
            Vu0::Q(turnRate) = Vu0::MulAddX(Vu0::Q(turnRate), Vu0::Q(anchorRot.r[1]), Vu0::Scalar(push));
        }
    }
    // Keep the rope's length, easing it toward the hook's reach.
    f32 lengthRate;
    f32 length = ApproachValueClampingVelocity(dist, speed, g_linkLengthMax - self->boundObject->linkOffset, ClockDt(&g_gameClock), g_linkLengthRamp, &lengthRate);
    f32 minLength = g_linkLengthMin;
    f32 maxLength = g_linkLengthMax;
    Vu0::Q(turnRate) = Vu0::MulX(Vu0::Q(turnRate), Vu0::Scalar((maxLength <? dist) / (minLength >? length)));
    // The anchor's velocity, with its springs' pull when it hangs from a link system.
    Vec4 anchorVel;
    Vec4 springLinear;
    Vec4 springAngular;
    if (self->linkSystem != 0) {
        PlacedObject* anchorBody = ((LinkSystem*)self->linkSystem)->object;
        Attachment* attachment = anchorBody->positionAttachment;
        if (attachment != 0 && attachment->positionMode == 1) {
            Vec4 springPos;
            Vec4 springVel;
            attachment->vt->getPos(attachment, 0.0f, &springPos, &springVel);
            ComputePositionSpringAcceleration(anchorBody, ClockDt(&g_gameClock), &springPos, &springVel, &springLinear);
            TransformDirectionBetweenFrames((PlacedObject*)anchorBody->parent, 0, &springLinear, &springLinear);
        } else {
            springLinear = g_zeroVector;
        }
        attachment = anchorBody->orientationAttachment;
        if (attachment != 0 && attachment->rotationMode == 1) {
            Mat3 springRot;
            Vec4 springSpin;
            attachment->vt->getRot(attachment, 0.0f, &springRot, &springSpin);
            ComputeRotationSpringAcceleration(anchorBody, ClockDt(&g_gameClock), &springRot, &springSpin, &springAngular);
            TransformDirectionBetweenFrames((PlacedObject*)anchorBody->parent, 0, &springAngular, &springAngular);
        } else {
            springAngular = g_zeroVector;
        }
        u128 dtWeight = Vu0::ScalarAt(ClockDt(&g_gameClock));
        Vu0::Q(anchorVel) = Vu0::MulAddX2(Vu0::Q(anchorMotion), Vu0::Q(springLinear), dtWeight, Vu0::Cross(Vu0::Q(springAngular), Vu0::Sub(Vu0::Q(anchorPos), Vu0::Q(anchorBody->worldPos))), dtWeight);
    } else {
        anchorVel = anchorMotion;
    }
    // The next point on the swing, and the acceleration that takes the player there.
    Vec4 nextPos;
    Vec4 nextVel;
    Mat3 stepRot;
    // The half step's turn (springLinear and springAngular are reused as retail's slots are)
    Vu0::Q(springLinear) = Vu0::MulX(Vu0::Add(Vu0::Q(swingRate), Vu0::Q(turnRate)), Vu0::Scalar(ClockDt(&g_gameClock) * 0.5f));
    BuildRotationFromVector(&springLinear, &stepRot);
    u128 nextDir = Vu0::Rotate(stepRot, Vu0::Q(dir));
    // The new direction times the length is written at each use: cse1 merges the two products
    // and qmtc2s, and the second Scalar's slot store, which reload deletes, depends on the first
    // (docs/toolchain/sched1.md, "A weight written again in the next statement").
    Vu0::Q(nextPos) = Vu0::Add(Vu0::Q(anchorPos), Vu0::MulX(nextDir, Vu0::Scalar(length)));
    Vu0::Q(nextVel) = Vu0::Add(Vu0::Add(Vu0::Q(anchorVel), Vu0::Cross(Vu0::Q(turnRate), Vu0::MulX(nextDir, Vu0::Scalar(length)))), Vu0::MulX(nextDir, Vu0::ScalarAt(lengthRate)));
    *(u128*)&result = Vu0::Sub(Vu0::DivX(Vu0::Sub(Vu0::Q(nextVel), Vu0::Q(self->velocity)), Vu0::ScalarAt(ClockDt(&g_gameClock))), Vu0::Q(self->gravity));
    Vu0::Q(springAngular) = nextDir;
    if (self->linkSystem != 0) {
        SolvePlayerLinkSystem(self, ((LinkSystem*)self->linkSystem)->object, &anchorPos, (const LinkVector*)&result, (LinkRow*)&self->linkAcceleration);
    } else {
        Vu0::Q(self->linkAcceleration) = Vu0::Q(result);
    }
}

// The product a b of two rotations: b's rows each rotated by a.
static inline void MulRotation(Mat3* out, const Mat3& a, const Mat3& b)
{
    Mat3 r;
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Vu0::Q(x) = Vu0::RotateUntied(a, Vu0::Q(b.r[0]));
    r.r[0] = x;
    Vu0::Q(y) = Vu0::RotateUntied(a, Vu0::Q(b.r[1]));
    r.r[1] = y;
    Vu0::Q(z) = Vu0::RotateUntied(a, Vu0::Q(b.r[2]));
    r.r[2] = z;
    *out = r;
}

// Turns the player toward its bound object: adds the collider force, builds the rotation from the z
// axis to the direction of the object and spins it by the player's heading, and turns the collider
// toward it with the link turn ramp.
void TurnPlayerTowardLinkedObject(Player* self)
{
    Vec4 anchorPos;
    Vec4 toAnchor;
    Mat3 lean;
    Mat3 heading;
    Mat3 target;
    AddColliderForce(self, &self->linkAcceleration);
    GetObjectWorldPosition(self->boundObject, &anchorPos);
    Vu0::Q(toAnchor) = Vu0::Sub(Vu0::Q(anchorPos), Vu0::Q(self->worldPos));
    BuildShortestArcRotation(&g_unitZVector, &toAnchor, &lean);
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &heading);
    MulRotation(&target, lean, heading);
    TurnColliderTowardRotation(self, g_gameClock.dt, &target, g_linkTurnRamp);
}

struct LinkTargetHolder { s32 pad0; void* target; };

// Passes the player's force and torque (at 0x22D0 and 0x22E0) on to its link target collider.
void SyncPlayerTarget(Player* self)
{
    AddColliderForce((Collider*)((LinkTargetHolder*)self->linkSystem)->target, &self->linkForce);
    AddColliderTorque((Collider*)((LinkTargetHolder*)self->linkSystem)->target, &self->linkTorque);
}

// v limited to lo..hi.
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

// Per-frame control of the player while it is on a linked object: takes the heading from the object
// (reversed when linkReversed), compares the camera-relative stick direction with it to see whether
// the player pushes toward or away along the link, and moves the player accordingly.
void ControlPlayerOnLinkedObject(Player* self, void* pad)
{
    Vec4 anchorPos;
    Vec4 toAnchor;
    Vec4 localDir;
    Mat3 headingRot;
    f32 stickHeading;
    s32 toward = 0;
    s32 away = 0;
    GetLinkedObjectHeading(self, &self->heading);
    if (self->linkReversed != 0) {
        self->heading = WrapAngle(self->heading + LINK_HALF_TURN);
    }
    ComputeCameraRelativeStickHeading(g_camera, (PadRecord*)pad, 0, &stickHeading);
    f32 stickOffset = WrapAngle(stickHeading - self->heading);
    // The stick pushes toward (within 60 degrees of the heading) or away (beyond 120).
    if (LINK_STICK_DEAD_ZONE < self->stickLevel) {
        f32 stickAngle = __builtin_fabsf(stickOffset);
        if (stickAngle < LINK_STICK_TOWARD_ANGLE) {
            toward = 1;
            self->linkPushTime = g_gameTime;
        } else if (LINK_STICK_AWAY_ANGLE < stickAngle) {
            away = 1;
            self->linkPushTime = g_gameTime;
        }
    } else {
        self->linkReturnState = -1;
    }
    GetObjectWorldPosition(self->boundObject, &anchorPos);
    Vu0::Set(toAnchor, Vu0::NormalizeOr(Vu0::Sub(Vu0::Q(anchorPos), Vu0::Q(self->worldPos)), Vu0::Q(g_unitZVector)));
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &headingRot);
    Vu0::Q(localDir) = Vu0::RotateTransposed(headingRot, Vu0::Q(toAnchor));
    f32 swingAngle = WrapAngle(ArctangentOfRatio(localDir.z, localDir.x) - LINK_QUARTER_TURN);
    // The swing sub-state: pushing toward or away, swinging, and hanging still once aligned under
    // the hook and slow; holding a push long enough lets it swing, and the push it came from is
    // not taken again until the stick is let go.
    s32 subState = self->subState;
    switch (subState) {
    case PLAYER_SUBSTATE_SWING_PUSH_TOWARD:
        if (away) {
            subState = PLAYER_SUBSTATE_SWING_PUSH_AWAY;
        } else if (toward) {
            if (g_linkTowardHoldTime < g_gameTime - self->subStateStartTime) {
                self->linkReturnState = subState;
                subState = PLAYER_SUBSTATE_SWING;
            }
        } else if (g_linkIdleDelay < g_gameTime - self->linkPushTime) {
            subState = PLAYER_SUBSTATE_SWING;
        }
        break;
    case PLAYER_SUBSTATE_SWING_PUSH_AWAY:
        if (toward) {
            subState = PLAYER_SUBSTATE_SWING_PUSH_TOWARD;
        } else if (away) {
            if (g_linkAwayHoldTime < g_gameTime - self->subStateStartTime) {
                self->linkReturnState = subState;
                subState = PLAYER_SUBSTATE_SWING;
            }
        } else if (g_linkIdleDelay < g_gameTime - self->linkPushTime) {
            subState = PLAYER_SUBSTATE_SWING;
        }
        break;
    case PLAYER_SUBSTATE_SWING:
        if (toward && self->linkReturnState != PLAYER_SUBSTATE_SWING_PUSH_TOWARD) {
            self->linkReturnState = -1;
            subState = PLAYER_SUBSTATE_SWING_PUSH_TOWARD;
        } else if (away && self->linkReturnState != PLAYER_SUBSTATE_SWING_PUSH_AWAY) {
            self->linkReturnState = -1;
            subState = PLAYER_SUBSTATE_SWING_PUSH_AWAY;
        } else if (__builtin_fabsf(swingAngle) < g_linkAlignedAngle) {
            s32 slow = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->velocity))) < g_linkSlowSpeed;
            if (slow) {
                subState = PLAYER_SUBSTATE_SWING_HANG_STILL;
            }
        }
        break;
    case PLAYER_SUBSTATE_SWING_HANG_STILL:
        if (toward && self->linkReturnState != PLAYER_SUBSTATE_SWING_PUSH_TOWARD) {
            self->linkReturnState = -1;
            subState = PLAYER_SUBSTATE_SWING_PUSH_TOWARD;
        } else if (away && self->linkReturnState != PLAYER_SUBSTATE_SWING_PUSH_AWAY) {
            self->linkReturnState = -1;
            subState = PLAYER_SUBSTATE_SWING_PUSH_AWAY;
        } else if (__builtin_fabsf(swingAngle) > g_linkMisalignedAngle) {
            s32 fast = g_linkFastSpeed < Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->velocity)));
            if (fast) {
                subState = PLAYER_SUBSTATE_SWING;
            }
        }
        break;
    }
    SetPlayerState(self, PLAYER_STATE_SWING, subState);
    PlacePlayerOnLinkedObject(self);
    if (self->linkSystem != 0) {
        ClearRootTries((PlacedObject*)(((LinkedRootHolder*)self->linkSystem)->root));
    }
    // Blend the push and idle animations, and play the swing animation at the swing's angle.
    f32 moveTarget;
    f32 towardTarget;
    if (self->subState == PLAYER_SUBSTATE_SWING_HANG_STILL) {
        return;
    }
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
        towardTarget = (0.5f < self->linkTowardRamp) ? 1.0f : 0.0f;
        break;
    }
    self->linkMoveRamp = ApproachValueWithRamp(self->linkMoveRamp, moveTarget, g_gameClock.dt, (RampProfile*)g_linkWeightRamp, 0);
    f32 towardWeight = ApproachValueWithRamp(self->linkTowardRamp, towardTarget, g_gameClock.dt, (RampProfile*)g_linkBlendRamp, 0);
    self->linkTowardRamp = towardWeight;
    f32 moveWeight = self->linkMoveRamp;
    self->linkTowardWeight = moveWeight * towardWeight;
    self->linkAwayWeight = moveWeight * (1.0f - towardWeight);
    self->linkIdleWeight = 1.0f - moveWeight;
    SetBlendItemWeights((RuntimeAnimation*)self->linkBlend, 0xC, 3, &self->linkTowardWeight);
    f32 swingPhase = ClampBetween(swingAngle / g_linkAngleScale, -1.0f, 1.0f);
    ((LinkAimMessage*)self->stateAnimPlayer)->speed = ClampToMagnitude((((LinkedPartBlend*)self->linkBlend)->length * (swingPhase + 1.0f) * 0.5f - ((LinkAimMessage*)self->stateAnimPlayer)->time) / g_gameClock.dt, g_linkAngleRateLimit);
}

// Forgets the last hook or climbing curve once the cane tip has got away from it (more than 50
// from the hook, or from the curve's nearest point, kept as the cane moves), so it can be caught
// again.
void ReleaseFarPlayerLinks(Player* self)
{
    Vec4 hookPos;
    Vec4 nearest;
    HookSpot* hook = self->previousBoundObject;
    if (hook != 0) {
        TransformPointBetweenFrames((PlacedObject*)hook->parent, 0, &hook->pos, &hookPos);
        if (Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(((PlacedObject*)self->caneTip)->worldPos), Vu0::Q(hookPos)))) > 50.0f) {
            self->previousBoundObject = 0;
            self->stateBits = 0;
        }
    } else {
        if (self->previousAimCurve != 0) {
            TransformPointBetweenFrames(0, (PlacedObject*)self->previousAimCurve->parent, &((PlacedObject*)self->caneTip)->worldPos, &hookPos);
            PathCurve* curve = self->previousAimCurve->curve;
            void (*findNearest)(PathCurve*, f32, Vec4*, VectorConstraint*, Vec4*, Vec4*, f32*, f32*) = curve->vt->findNearestNearLength;
            if (findNearest != 0) {
                findNearest(curve, self->previousAimCurvePos, &hookPos, 0, &nearest, 0, 0, &self->previousAimCurvePos);
            }
            // The squared distance against 50 squared
            if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(nearest), Vu0::Q(nearest))) > 2500.0f) {
                self->previousAimCurve = 0;
            }
        }
    }
}

// Holds or lets go of the collider's contact with the collider owning node (the first of node and
// its parents of a collider class), while that one is attached: forced on when hold is set,
// unforced otherwise.
void SetFlaggedLinkContactMask(Collider* self, BaseObject* node, s32 hold)
{
    BaseObject* owner = node;
    while (owner != 0) {
        if ((owner->desc->flags & LINK_CLASS_FLAG_COLLIDER) != 0) {
            break;
        }
        owner = owner->parent;
    }
    if (owner != 0) {
        if (IsObjectAttached(owner) != 0) {
            SetContactPairFlags(self->world, self->contacts,
                                ((Collider*)((PlacedObject*)owner)->root)->contacts,
                                hold != 0 ? LINK_PAIR_FORCED : 0, hold != 0 ? 0 : LINK_PAIR_FORCED);
        }
    }
    self->stateBits = 0;
}

// Adds the player's contacts with the collider owning node, along the axes of a frame whose x is
// axis (the world's axes without one), at offset: an axis whose PLAYER_CONTACT_HOLD_* bit is set
// gets a two-sided contact; one whose PLAYER_CONTACT_STOP_* bit is set gets a one-sided contact when
// the player is at or below origin along it. They join the contact row of that collider's root (or
// the player's extra contacts). When node is no longer attached the player falls instead.
void AddPlayerObjectContacts(Player* self, s32 flags, BaseObject* node, Vec4* origin, Vec4* axis, Vec4* offset)
{
    Vec4 fromOrigin;
    Mat3 frame;
    if (IsObjectAttached(node) == 0) {
        SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
        return;
    }
    // (y's test first, as retail's code has it; a loop over the three axes does not match)
    s32 holdY = flags & PLAYER_CONTACT_HOLD_Y;
    s32 holdX = flags & PLAYER_CONTACT_HOLD_X;
    s32 holdZ = flags & PLAYER_CONTACT_HOLD_Z;
    BaseObject* owner = node;
    while (owner != 0 && (owner->desc->flags & LINK_CLASS_FLAG_COLLIDER) == 0) {
        owner = owner->parent;
    }
    // The list the contacts join: the row of the owner's root body, else the extra contacts
    BodyContact** last;
    BodyContact** head;
    if (owner != 0) {
        ContactRow* row = self->contacts->head;
        void* root = ((PlacedObject*)owner)->root;
        while (row != 0 && (void*)row->other != root) {
            row = row->next;
        }
        head = (BodyContact**)row;
        last = row->link;
    } else {
        last = &self->extraContacts;
        head = last;
    }
    if (axis != 0) {
        BuildBasisFromXAndZHint(axis, &g_unitZVector, &frame);
    } else {
        frame = g_identityMatrix;
    }
    // Where the player stands from origin, in the frame
    Vu0::Q(fromOrigin) = Vu0::Sub(Vu0::Add(Vu0::Q(*offset), Vu0::Q(self->pathPoseOffset)), Vu0::Q(*origin));
    Vu0::Q(fromOrigin) = Vu0::RotateTransposed(frame, Vu0::Q(fromOrigin));
    if (holdX != 0 || ((flags & PLAYER_CONTACT_STOP_X) != 0 && fromOrigin.x < 0.0001f)) {
        CreatePooledContact(self, owner, offset, &frame.r[0], fromOrigin.x, holdX != 0 ? LINK_CONTACT_TWO_SIDED : LINK_CONTACT_ONE_SIDED, 0, 0, head);
    }
    if (holdY != 0 || ((flags & PLAYER_CONTACT_STOP_Y) != 0 && fromOrigin.y < 0.0001f)) {
        CreatePooledContact(self, owner, offset, &frame.r[1], fromOrigin.y, holdY != 0 ? LINK_CONTACT_TWO_SIDED : LINK_CONTACT_ONE_SIDED, 0, 0, head);
    }
    // A one-sided contact along z is the player's ground contact (probeVertex)
    if (holdZ != 0 || ((flags & PLAYER_CONTACT_STOP_Z) != 0 && fromOrigin.z < 0.0001f)) {
        CreatePooledContact(self, owner, offset, &frame.r[2], fromOrigin.z, holdZ != 0 ? LINK_CONTACT_TWO_SIDED : LINK_CONTACT_ONE_SIDED, holdZ != 0 ? 0 : *(void**)&self->probeVertex, 0, head);
    }
    *last = *head;
}

struct HeadingVector {
    f32 x;
    f32 y;
};

// Gives the heading, as an angle in the x/y plane, of the bound hook's first axis in the world
// frame: the way the swing faces.
void GetLinkedObjectHeading(Player* self, f32* heading)
{
    HeadingVector axis;
    HookSpot* hook = self->boundObject;
    TransformDirectionBetweenFrames((PlacedObject*)hook->parent, 0, &hook->rot.r[0], (Vec4*)&axis);
    *heading = ArctangentOfRatio(axis.y, axis.x);
}

// Works out where the cane arm must be so the cane's tip reaches the hook while swinging, all in
// the player's frame: the arm's rotation turns x toward the hook from the part the arm hangs from,
// tilted by g_linkPoseTiltA; the cane's is a tilt of g_linkPoseTiltB; the arm's position puts the
// cane tip on the hook's point pushed linkOffset further along that line.
void ComputePlayerLinkPose(Player* self, Vec4* armPos, Mat3* armRot, Mat3* caneRot)
{
    Vec4 hookPoint;
    Vec4 heldPoint;
    Vec4 gap;
    Mat3 arc;
    Mat3 tilt;
    Vec4 spill;     // written twice and never read: retail's code stores both values there
    HookSpot* source = self->boundObject;
    PlacedObject* held = (PlacedObject*)((PlacedObject*)self->armPartB)->linkRecord->linkParent;
    TransformPointBetweenFrames((PlacedObject*)source->parent, self, &source->pos, &hookPoint);
    TransformPointBetweenFrames(0, self, &held->worldPos, &heldPoint);
    Vu0::Q(gap) = Vu0::Sub(Vu0::Q(hookPoint), Vu0::Q(heldPoint));
    BuildShortestArcRotation(&g_unitXVector, &gap, &arc);
    u128 hookAt = Vu0::Q(hookPoint);
    u128 reach = Vu0::FromFloatAt(self->boundObject->linkOffset);
    Vu0::Q(spill) = reach;
    Vu0::Q(hookPoint) = Vu0::MulAddX(hookAt, Vu0::NormalizeOr(Vu0::Q(gap), Vu0::Q(g_zeroVector)), reach);
    BuildAxisAngleMatrix(&g_unitXVector, g_linkPoseTiltA, &tilt);
    MulRotation(armRot, arc, tilt);
    BuildAxisAngleMatrix(&g_unitXVector, g_linkPoseTiltB, caneRot);
    u128 turned = Vu0::Rotate(*caneRot, Vu0::Q(((PlacedObject*)self->caneTip)->pos));
    u128 caneTipInArm = Vu0::Add(Vu0::Q(((PlacedObject*)self->cane)->pos), turned);
    u128 tipFromArm = Vu0::Rotate(*armRot, caneTipInArm);
    PlacedObject* arm = (PlacedObject*)self->armPartB;
    u128 tipPos = Vu0::Add(Vu0::Q(arm->pos), tipFromArm);
    Vu0::Q(spill) = tipPos;
    Vu0::Q(*armPos) = Vu0::Add(Vu0::Q(arm->pos), Vu0::Sub(Vu0::Q(hookPoint), tipPos));
}

struct LinkPoseTarget {
    u8 pad00[0x20];
    Vec4 pos;              // 0x20
    u8 pad30[0x40 - 0x30];
    Mat3 rot;              // 0x40
};

// obj's rotation = a times b.
static inline void MulRotationInto(LinkPoseTarget* obj, const Mat3& a, const Mat3& b)
{
    Mat3 r;
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Vu0::Q(x) = Vu0::RotateUntied(a, Vu0::Q(b.r[0]));
    r.r[0] = x;
    Vu0::Q(y) = Vu0::RotateUntied(a, Vu0::Q(b.r[1]));
    r.r[1] = y;
    Vu0::Q(z) = Vu0::RotateUntied(a, Vu0::Q(b.r[2]));
    r.r[2] = z;
    obj->rot = r;
}

// Per-frame update of the player's link attachments: eases their offset and two rotations back
// toward zero and identity, applies them on top of the pose from ComputePlayerLinkPose, and applies
// both attachments.
void UpdatePlayerLinkPose(Player* self)
{
    Vec4 armPos;
    Mat3 armRot;
    Mat3 caneRot;
    ComputePlayerLinkPose(self, &armPos, &armRot, &caneRot);
    *(Quad128*)&self->linkPoseOffset = ApproachPointWithRamp(*(Quad128*)&self->linkPoseOffset, *(const Quad128*)&g_zeroVector, g_gameClock.dt, (RampProfile*)g_linkPoseOffsetRamp, 0);
    ApproachRotationWithRamp(&self->linkArmRotation, (Mat3*)&g_identityMatrix, (RampProfile*)g_linkPoseRotationRamp, g_gameClock.dt, &self->linkArmRotation, 0);
    ApproachRotationWithRamp(&self->linkCaneRotation, (Mat3*)&g_identityMatrix, (RampProfile*)g_linkPoseRotationRamp, g_gameClock.dt, &self->linkCaneRotation, 0);
    Vu0::Q(((LinkPoseTarget*)self->snapshotPoseFirst)->pos) = Vu0::Add(Vu0::Q(armPos), Vu0::Q(self->linkPoseOffset));
    MulRotationInto((LinkPoseTarget*)self->snapshotPoseFirst, self->linkArmRotation, armRot);
    MulRotationInto((LinkPoseTarget*)self->snapshotPoseSecond, self->linkCaneRotation, caneRot);
    ApplyPoseSource((Attachment*)self->snapshotPoseFirst, 1);
    ApplyPoseSource((Attachment*)self->snapshotPoseSecond, 1);
}

// Gives the player's rotation (and spin) at time: while swinging (PLAYER_STATE_SWING) as a plain
// placed object's, else as a turning collider's.
void GetPlayerPose(Player* self, f32 time, void* rot, void* angularVel)
{
    if (self->state == PLAYER_STATE_SWING) {
        GetPlacedObjectRotationAt(self, time, (Mat3*)rot, (Vec4*)angularVel);
    } else {
        GetTurningColliderPose(self, rot, (Vec4*)angularVel, time);
    }
}
