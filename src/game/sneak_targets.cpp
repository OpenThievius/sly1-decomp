// SPDX-License-Identifier: CC0-1.0
// The places Sly moves to and hides at with Circle: the sneak curves and sneak points he sneaks along
// and around, and the barrels he hides in, with the darts stuck in them.
#include "common.h"
#include "list_walk.h"
#include "game_clock.h"
#include "player_state.h"
#include "barrel.h"
#include "dart.h"
#include "class_id.h"
#include "collider.h"
#include "path_curve_object.h"
#include "point_object.h"
#include "camera_zone.h"
#include "pose_source.h"
#include "controllable.h"
#include "vu0.h"
#include "object_finder.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/climbable.h"
#include "functions/controllable.h"
#include "functions/placed_object.h"
#include "functions/object_list.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/effect_spawner.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/player.h"
#include "functions/sneak_targets.h"
#include "math_constants.h"
#include "scalar_math.h"

// How far the player stands off a sneak curve, a sneak point's circle or a barrel in each sneak mode.
#define SNEAK_STAND_OFF 20.0f
#define SNEAK_REVERSED_STAND_OFF 70.0f
// How far from the ends of an open sneak curve the player is kept.
#define SNEAK_CURVE_END_MARGIN 30.0f

ObjectList g_sneakCurveList = { NULL };
ObjectList g_sneakPointList = { NULL };
ObjectList g_barrelList = { NULL };

// Sets where the members of each list keep their link.
void InitSneakTargetLists()
{
    SetListLinkOffset(&g_sneakCurveList, offsetof(SneakCurve, link));
    SetListLinkOffset(&g_sneakPointList, offsetof(SneakPoint, link));
    SetListLinkOffset(&g_barrelList, offsetof(Barrel, listLink));
}

// Empties the lists, when a world is unloaded.
void ClearSneakTargetLists()
{
    ClearList(&g_sneakCurveList);
    ClearList(&g_sneakPointList);
    ClearList(&g_barrelList);
}

void InitSneakCurve(SneakCurve* self)
{
    InitObject(self);
    self->cameraZoneId = OBJECT_ID_NONE;
    self->sneakUsesCameraZone = 1;
    self->openEnds = SNEAK_CURVE_BOTH_ENDS_OPEN;
    self->maxHeightAbove = F32_MAX;
}

void RegisterSneakCurve(SneakCurve* self)
{
    RegisterObject(self);
    AppendToList(&g_sneakCurveList, self);
}

void UnregisterSneakCurve(SneakCurve* self)
{
    UnregisterObject(self);
    RemoveFromList(&g_sneakCurveList, self);
}

// Finds the camera zone the curve turns on while the player sneaks along it, and turns it off for now.
void PostLoadSneakCurve(SneakCurve* self)
{
    if (self->cameraZoneId != OBJECT_ID_NONE) {
        CameraZone* zone = (CameraZone*)FindNearestObjectById(self->world, self->cameraZoneId, self->parent);
        self->cameraZone = zone;
        zone->forcedState = CAMERA_ZONE_STATE_OFF;
    }
}

// Copies the curve but keeps its own list link.
void CopySneakCurve(SneakCurve* self, SneakCurve* src)
{
    PathCurveObjectLink saved = self->link;
    CopyObjectData(self, src);
    self->link = saved;
}

// Computes where the player is held on a sneak curve at an arc length and the heading he takes there; either
// output may be null. He stands off the curve to its right with his back to it, or, in the reversed sneak,
// farther off and facing it.
void ComputePlaceOnSneakCurve(SneakCurve* self, Vec4* outPos, f32* outHeading, f32 length)
{
    Vec4 pos;
    Vec4 tangent;
    PathCurve* curve = self->curve;
    if (curve->vt->sampleAtLength) {
        curve->vt->sampleAtLength(curve, length, &pos, &tangent);
    }
    TransformPointBetweenFrames(self->parent, NULL, &pos, &pos);
    TransformDirectionBetweenFrames(self->parent, NULL, &tangent, &tangent);
    f32 standOff;
    switch (self->sneakMode) {
    case PLAYER_CONTEXT_MODE_SNEAK:
        standOff = SNEAK_STAND_OFF;
        break;
    case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
        standOff = SNEAK_REVERSED_STAND_OFF;
        break;
    default:
        standOff = 0.0f;
        break;
    }
    if (outPos) {
        u128 curvePoint = Vu0::Q(pos);
        u128 standOffScale = Vu0::Scalar(standOff);
        u128 side = Vu0::NormalizeOr(Vu0::Cross(Vu0::Q(tangent), Vu0::Q(g_unitZVector)), Vu0::Q(g_zeroVector));
        Vu0::Q(*outPos) = Vu0::MulAddX(curvePoint, side, standOffScale);
    }
    if (outHeading) {
        *outHeading = ArctangentOfRatio(-tangent.x, tangent.y);
        if (self->sneakMode == PLAYER_CONTEXT_MODE_SNEAK_REVERSED) {
            *outHeading = WrapAngle(*outHeading + PI);
        }
    }
}

// Finds the place on a sneak curve nearest the player along the ground: its arc length, position and heading.
// He is kept off the ends of an open curve.
void FindNearestPlaceOnSneakCurve(SneakCurve* self, f32* outLength, Vec4* outPos, f32* outHeading)
{
    Vec4 localPos;
    VectorConstraint alongGround;
    f32 length;
    PlacedObject* player = GetActiveControllable();
    PathCurve* curve = self->curve;
    // In the curve's frame, with the difference in height left out.
    alongGround.mode = ANCHOR_OFF_AXIS;
    TransformPointBetweenFrames(NULL, self->parent, &player->worldPos, &localPos);
    TransformDirectionBetweenFrames(NULL, self->parent, &g_unitZVector, &alongGround.axis);
    if (curve->vt->findNearestPoint) {
        curve->vt->findNearestPoint(curve, &localPos, &alongGround, NULL, NULL, NULL, &length);
    }
    if (curve->wrap == 0) {
        f32 margin = SNEAK_CURVE_END_MARGIN;
        length = ClampBetween(length, margin, self->curve->vt->endLength(self->curve) - margin);
    }
    ComputePlaceOnSneakCurve(self, outPos, outHeading, length);
    *outLength = length;
}

void InitSneakPoint(SneakPoint* self)
{
    InitObject(self);
    self->cameraZoneId = OBJECT_ID_NONE;
    self->sneakUsesCameraZone = 1;
    self->maxHeightAbove = F32_MAX;
}

void RegisterSneakPoint(SneakPoint* self)
{
    RegisterObject(self);
    AppendToList(&g_sneakPointList, self);
}

void UnregisterSneakPoint(SneakPoint* self)
{
    UnregisterObject(self);
    RemoveFromList(&g_sneakPointList, self);
}

// Finds the camera zone the point turns on while the player sneaks around it, and turns it off for now.
void PostLoadSneakPoint(SneakPoint* self)
{
    if (self->cameraZoneId != OBJECT_ID_NONE) {
        CameraZone* zone = (CameraZone*)FindNearestObjectById(self->world, self->cameraZoneId, self->parent);
        self->cameraZone = zone;
        zone->forcedState = CAMERA_ZONE_STATE_OFF;
    }
}

// Copies the point but keeps its own list link.
void CopySneakPoint(SneakPoint* self, SneakPoint* src)
{
    PointObjectLink saved = self->link;
    CopyObjectData(self, src);
    self->link = saved;
}

// Computes where the player is held at an arc length around a sneak point's circle and the heading he takes
// there, as ComputePlaceOnSneakCurve does for a curve.
void ComputePlaceOnSneakPoint(SneakPoint* self, Vec4* outPos, f32* outHeading, f32 arcLength)
{
    Vec4 offset;
    f32 angle = arcLength / self->circleRadius;
    if (outPos) {
        f32 radius = self->circleRadius;
        switch (self->sneakMode) {
        case PLAYER_CONTEXT_MODE_SNEAK:
            radius += SNEAK_STAND_OFF;
            break;
        case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
            radius += SNEAK_REVERSED_STAND_OFF;
            break;
        }
        ComputePolarOffset(&offset, angle, radius, 0.0f);
        ConvertPositionToWorld(self, outPos);
        Vu0::Q(*outPos) = Vu0::Add(Vu0::Q(*outPos), Vu0::Q(offset));
    }
    if (outHeading) {
        *outHeading = angle;
        if (self->sneakMode == PLAYER_CONTEXT_MODE_SNEAK_REVERSED) {
            *outHeading = WrapAngle(angle + PI);
        }
    }
}

// Finds the place on a sneak point's circle nearest the player.
void FindNearestPlaceOnSneakPoint(SneakPoint* self, Vec4* outPos, f32* outHeading)
{
    Vec4 center;
    Vec4 toPlayer;
    PlacedObject* player = GetActiveControllable();
    ConvertPositionToWorld(self, &center);
    Vu0::Q(toPlayer) = Vu0::Sub(Vu0::Q(player->worldPos), Vu0::Q(center));
    ComputePlaceOnSneakPoint(self, outPos, outHeading, ArctangentOfRatio(toPlayer.y, toPlayer.x) * self->circleRadius);
}

void InitBarrel(Barrel* self)
{
    InitCollider(self);
    SetScaledRotationSpring(self, 3.0f);
    SetScaledSpinSpring(self, 3.0f);
    SetScaledPositionRamp(self, 3.0f);
    SetScaledRotationRamp(self, 2.0f);
    self->maxHeightAbove = 300.0f;
}

// Loads the barrel and makes sure that it has a link record, whose inner rotation holds how it is turned to the
// player while he is in it.
void LoadBarrel(Barrel* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    if (!self->linkRecord) {
        self->linkRecord = (LinkRecord*)AllocateZeroedFrontMemory(sizeof(LinkRecord));
    }
    self->linkRecord->flags |= LINK_INNER_ROTATION;
    self->linkRecord->innerRotation = g_identityMatrix;
}

void RegisterBarrel(Barrel* self)
{
    RegisterCollider(self);
    AppendToList(&g_barrelList, self);
}

void UnregisterBarrel(Barrel* self)
{
    UnregisterCollider(self);
    RemoveFromList(&g_barrelList, self);
}

// Copies the barrel but keeps its own list link.
void CopyBarrel(Barrel* self, Barrel* src)
{
    ListLink link = self->listLink;
    CopyCollider(self, src);
    self->listLink = link;
}

// A barrel makes no contact with the player inside it.
s32 TestBarrelIgnoresContact(Collider* self, Collider* other)
{
    if (other == g_player && self == g_player->barrel) {
        return 1;
    }
    return TestCollidersIgnoreContact(self, other);
}

// Steps the barrel, and turns it upright while the player is not in it.
void StepBarrel(Barrel* self, f32 dt)
{
    Mat3 upright;

    StepCollider(self, dt);
    if (self->occupied != 0) {
        return;
    }
    RotateMatrixUpright(&self->rot, NULL, &upright);
    SteerColliderTowardRotation(self, &upright, self->rotationSpring->gains, &g_zeroVector, self->spinSpring->gains, dt);
}

// Puts the player in the barrel or lets him out. An occupied barrel is attached to the player, turned to him as
// it was when he got in with both upright, and has no motion of its own.
void SetBarrelOccupied(Barrel* self, s32 occupied)
{
    Mat3 playerUpright;
    Mat3 barrelUpright;
    Mat3 barrelTilt;
    Vec4 tiltAxis;
    f32 tiltAngle;

    if (self->occupied == occupied) {
        return;
    }
    if (self->occupied == 1) {
        self->desc->reparent(self, NULL);
        SetColliderAnchors(self, ANCHOR_FREE, NULL, ANCHOR_FREE, NULL);
        TriggerScriptEvent(self, SCRIPT_EVENT_DEACTIVATED, 0, NULL);
    }
    if (occupied == 1) {
        self->desc->reparent(self, g_player);
        self->descriptor()->setVelocity(self, &g_zeroVector);
        self->descriptor()->setSpin(self, &g_zeroVector);
        SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
        RotateMatrixUpright(&g_player->worldRot, NULL, &playerUpright);
        RotateMatrixUpright(&self->worldRot, &barrelTilt, &barrelUpright);
        ConvertMatrixToAxisAngle(&barrelTilt, &tiltAngle, &tiltAxis);
        ComputeTurnBetweenRotations(&playerUpright, &barrelUpright, &self->linkRecord->innerRotation);
        TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
    }
    self->occupied = occupied;
    self->occupiedChangeTime = g_gameClock.time;
}

// Returns the number of darts stuck in the barrel.
s32 CountDartsInBarrel(PlacedObject* self)
{
    ListWalk walk(&self->children);
    s32 count = 0;
    for (BaseObject* child = (BaseObject*)walk.Next(); child; child = (BaseObject*)walk.Next()) {
        if (IsObjectOfKind(child, CLASS_DART)) {
            s32 state = ((Dart*)child)->state;
            if (state == DART_STATE_SETTLING || state == DART_STATE_LANDED) {
                count++;
            }
        }
    }
    return count;
}

// Returns the dart that has been stuck in the barrel longest, or null.
Dart* FindEarliestDartInBarrel(PlacedObject* self)
{
    ListWalk walk(&self->children);
    Dart* earliest = NULL;
    f32 earliestTime = F32_MAX;
    for (BaseObject* child = (BaseObject*)walk.Next(); child; child = (BaseObject*)walk.Next()) {
        if (IsObjectOfKind(child, CLASS_DART)) {
            Dart* dart = (Dart*)child;
            if (dart->state == DART_STATE_LANDED && dart->stateStart < earliestTime) {
                earliest = dart;
                earliestTime = dart->stateStart;
            }
        }
    }
    return earliest;
}

// Finds where the player stands to sneak around a barrel, on the side he is on, and the heading that faces it.
void FindNearestPlaceAroundBarrel(Barrel* self, Vec4* outPos, f32* outHeading)
{
    Vec4 toPlayer;
    PlacedObject* player = GetActiveControllable();
    u128 center = Vu0::Q(self->worldPos);
    Vu0::Q(toPlayer) = Vu0::Sub(Vu0::Q(player->worldPos), center);
    toPlayer.z = 0.0f;
    if (outPos) {
        u128 radius = Vu0::Scalar(self->ringRadius + SNEAK_REVERSED_STAND_OFF);
        Vu0::Q(*outPos) = Vu0::MulAddX(center, Vu0::NormalizeOr(Vu0::Q(toPlayer), Vu0::Q(g_unitXVector)), radius);
    }
    if (outHeading) {
        *outHeading = WrapAngle(ArctangentOfRatio(toPlayer.y, toPlayer.x) + PI);
    }
}
