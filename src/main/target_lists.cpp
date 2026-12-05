// SPDX-License-Identifier: CC0-1.0
// The target lists, 0x169C58 to 0x16AA18 (its .rodata from 0x24A794, its .data from 0x2626E8):
// the three object lists SetObjectListLinkOffsets sets up and their classes, the target curve
// (0x6F), the target point (0x7F) and the listed collision part (0x3A), then the pooled
// children's hold helpers and FindRingPointTowardCollider. Its end is selection_menus.cpp's proved
// start; its start is not proved by retail, only by the change of role from the texture upload
// (texture_upload.cpp): the lists are this file's .data and only its functions read them, so
// the cut could lie from 0x169B18 to 0x169C58. The name is ours, after its role.
#include "common.h"
#include "game_clock.h"
#include "player_state.h"
#include "asm_func.h"
#include "system.h"
#include "listed_collision_part.h"
#include "pooled_object.h"
#include "collider.h"
#include "path_curve_object.h"
#include "point_object.h"
#include "on_off_object.h"
#include "list_iter.h"
#include "attachment.h"
#include "globals.h"
#include "strip_mesh.h"
#include "bump_allocator.h"
#include "texture_header.h"
#include "shapes.h"
#include "vu0.h"
#include "object_finder.h"
#include "functions/agent.h"
#include "functions/anim_record.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/cone_guard.h"
#include "functions/display.h"
#include "functions/group_marker.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/point_graph.h"
#include "functions/switched_collider.h"
#include "functions/system_calls.h"
#include "functions/target_lists.h"
#include "functions/text_format.h"
#include "functions/texture_upload.h"
#include "functions/placed_object.h"
#include "functions/pooled_object.h"
#include "functions/game_progress.h"
#include "functions/warp_menu.h"
#include "gs_display.h"
#include "texture_upload_packet.h"
#include "gathered_event_object.h"
#include "dma_chain_block.h"

// A walk over an object's children as the game keeps it (list_iter.h's ListFrame): pushed on
// g_activeListFrames while it lasts.
struct ChildListWalk {
    ObjectList* list;
    void* nextSlot; // where the next child is read from: the list head, then each child's link
    s32 linkOffset;
    void* outerFrame;

    ChildListWalk(ObjectList* children)
    {
        nextSlot = children;
        list = children;
        linkOffset = children->offset;
        outerFrame = g_activeListFrames;
        g_activeListFrames = (ListFrame*)this;
    }
    ~ChildListWalk() { g_activeListFrames = (ListFrame*)outerFrame; }
    // The next child, null at the end.
    void* Next()
    {
        void* child = *(void**)nextSlot;
        nextSlot = (u8*)child + linkOffset;
        return child;
    }
};

// What FindTargetCurveLengthNearCollider asks the curve (slot 10): a point in the curve's
// parent's frame, the constraint that drops the part along the up axis from the difference, and
// the arc length it answers.
struct CurveProbe {
    Vec4 pos;
    VectorConstraint anchor;
    f32 length;
};

// SetPartHeldByPlayer's matrices when the player takes the part.
struct HoldMatrices {
    Mat3 playerUpright;  // the player's rotation turned upright
    Mat3 partUpright;    // the part's rotation turned upright
    Mat3 partTilt;       // the rotation that turns the part upright
    Vec4 tiltAxis;       // partTilt as an axis and an angle (not used further)
    f32 tiltAngle;
    u8 pad[0xC];
};
typedef char check_HoldMatrices[sizeof(HoldMatrices) == 0xB0 ? 1 : -1];

// The largest float: no limit.
#define TARGET_NO_LIMIT 3.4028235e+38f
// Half a turn, in radians.
#define TARGET_HALF_TURN 3.14159274f
// How far the player stands off a target curve, point or held part in each sneak mode.
#define SNEAK_STAND_OFF 20.0f
#define SNEAK_REVERSED_STAND_OFF 70.0f
// How far from the ends of an open target curve the player is kept.
#define TARGET_CURVE_END_MARGIN 30.0f
// TargetCurve::openEnds: both ends open.
#define TARGET_CURVE_BOTH_ENDS_OPEN 3
// The script events a listed collision part raises when the player takes and lets go of it.
#define PART_EVENT_TAKEN 2
#define PART_EVENT_DROPPED 3
// SetColliderAnchors' mode that pins a held part to its parent [inference].
#define PART_ANCHOR_PINNED 3

extern "C" f32 ArctangentOfRatio(f32 y, f32 x);

// The file's .data, in retail's order (0x2626E8 to 0x262714): the three object lists.
ObjectList g_targetCurveList = { 0 };
ObjectList g_targetPointList = { 0 };
ObjectList g_partList = { 0 };

// Sets the link offset of the three lists: each class's own list link.
void SetObjectListLinkOffsets()
{
    SetListLinkOffset(&g_targetCurveList, 0x38);  // TargetCurve::link
    SetListLinkOffset(&g_targetPointList, 0x50);  // TargetPoint::link
    SetListLinkOffset(&g_partList, 0x558);        // ListedCollisionPart::listLink
}

// Empties the three lists (target curves, target points, parts).
void ClearObjectLists()
{
    ClearList(&g_targetCurveList);
    ClearList(&g_targetPointList);
    ClearList(&g_partList);
}

// Initialiser of the target curve (class 0x6F): no target id (-1), sneakUsesOnOffObject set, both
// ends open and no height limit.
void InitTargetCurve(TargetCurve* self)
{
    InitObject(self);
    self->targetId = -1;
    self->sneakUsesOnOffObject = 1;
    self->openEnds = TARGET_CURVE_BOTH_ENDS_OPEN;
    self->maxHeightAbove = TARGET_NO_LIMIT;
}

// Registers a target curve as an object and adds it to the list of target curves.
void RegisterTargetCurve(TargetCurve* self)
{
    RegisterObject(self);
    AppendToList(&g_targetCurveList, self);
}

// Undoes RegisterTargetCurve.
void UnregisterTargetCurve(TargetCurve* self)
{
    UnregisterObject(self);
    RemoveFromList(&g_targetCurveList, self);
}

// After loading: finds the on-off object the curve targets by id (under its parent), keeps it and
// clears its forced state.
void PostLoadTargetCurve(TargetCurve* self)
{
    if (self->targetId != -1) {
        OnOffObject* target = (OnOffObject*)FindFirstObjectByIdMode4(self->world, self->targetId, self->parent);
        self->target = target;
        target->forcedState = 0;
    }
}

// Copy of a target curve: copies the object data but keeps its own list link.
void CopyTargetCurve(TargetCurve* self, TargetCurve* src)
{
    PathCurveObjectLink saved = self->link;
    CopyObjectData(self, src);
    self->link = saved;
}

// Gives the place on a target curve at arc length `length` where the player is held: the curve's
// point (in the world) stood off sideways by the sneak mode's distance, and the heading that faces
// along the curve (turned half a turn for the reversed sneak).
void PlaceOnTargetCurve(TargetCurve* self, Vec4* out, f32* angleOut, f32 length)
{
    Vec4 pos;
    Vec4 tangent;
    PathCurve* curve = self->curve;
    if (curve->vt->sampleAtLength != 0) {
        curve->vt->sampleAtLength(curve, length, &pos, &tangent);
    }
    TransformPointBetweenFrames((PlacedObject*)self->parent, 0, &pos, &pos);
    TransformDirectionBetweenFrames((PlacedObject*)self->parent, 0, &tangent, &tangent);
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
    if (out) {
        // Sideways is the tangent crossed with up.
        u128 curvePoint = Vu0::Q(pos);
        u128 standOffScale = Vu0::Scalar(standOff);
        u128 side = Vu0::NormalizeOr(Vu0::Cross(Vu0::Q(tangent), Vu0::Q(g_unitZVector)), Vu0::Q(g_zeroVector));
        Vu0::Q(*out) = Vu0::MulAddX(curvePoint, side, standOffScale);
    }
    if (angleOut) {
        *angleOut = ArctangentOfRatio(-tangent.x, tangent.y);
        if (self->sneakMode == PLAYER_CONTEXT_MODE_SNEAK_REVERSED) {
            *angleOut = WrapAngle(*angleOut + TARGET_HALF_TURN);
        }
    }
}

// Finds the arc length along a target curve nearest the active switched collider (the player),
// kept TARGET_CURVE_END_MARGIN from the ends of an open curve, and puts the place and heading at
// that length (PlaceOnTargetCurve) in posOut and angleOut. The length is stored in *lengthOut.
void FindTargetCurveLengthNearCollider(TargetCurve* self, f32* lengthOut, void* posOut, void* angleOut)
{
    CurveProbe probe;
    PlacedObject* player = (PlacedObject*)GetActiveSwitchedCollider();
    PathCurve* curve = self->curve;
    // Ask in the curve's frame, measuring along the ground (up dropped).
    probe.anchor.kind = 1;
    TransformPointBetweenFrames(0, (PlacedObject*)self->parent, &player->worldPos, &probe.pos);
    TransformDirectionBetweenFrames(0, (PlacedObject*)self->parent, (Vec4*)&g_unitZVector, &probe.anchor.axis);
    if (curve->vt->findNearestPoint != 0) {
        curve->vt->findNearestPoint(curve, &probe.pos, &probe.anchor, 0, 0, 0, &probe.length);
    }
    if (curve->wrap == 0) {
        // Retail reloads self->curve and keeps the margin in a register: reusing `curve`, the
        // literal, or clamping probe.length in place all change the code.
        f32 margin = TARGET_CURVE_END_MARGIN;
        f32 last = self->curve->vt->endLength(self->curve) - margin;
        f32 length = probe.length;
        if (length < margin) {
            length = margin;
        } else if (last < length) {
            length = last;
        }
        probe.length = length;
    }
    PlaceOnTargetCurve(self, (Vec4*)posOut, (f32*)angleOut, probe.length);
    *lengthOut = probe.length;
}

// Initialiser of the target point (class 0x7F): no target id (-1), sneakUsesOnOffObject set and no
// height limit.
void InitTargetPoint(TargetPoint* self)
{
    InitObject(self);
    self->targetId = -1;
    self->sneakUsesOnOffObject = 1;
    self->maxHeightAbove = TARGET_NO_LIMIT;
}

// Registers a target point as an object and adds it to the list of target points.
void RegisterTargetPoint(TargetPoint* self)
{
    RegisterObject(self);
    AppendToList(&g_targetPointList, self);
}

// Undoes RegisterTargetPoint.
void UnregisterTargetPoint(TargetPoint* self)
{
    UnregisterObject(self);
    RemoveFromList(&g_targetPointList, self);
}

// After loading: finds the on-off object the point targets by id (under its parent), keeps it and
// clears its forced state.
void PostLoadTargetPoint(TargetPoint* self)
{
    if (self->targetId != -1) {
        OnOffObject* target = (OnOffObject*)FindFirstObjectByIdMode4(self->world, self->targetId, self->parent);
        self->target = target;
        target->forcedState = 0;
    }
}

// Copy of a target point: copies the object data but keeps its own list link.
void CopyTargetPoint(TargetPoint* self, TargetPoint* src)
{
    PointObjectLink saved = self->link;
    CopyObjectData(self, src);
    self->link = saved;
}

// Gives the place on a target point's circle at distance `arcLength` round it (the angle
// arcLength / circleRadius): the point's position plus the offset at that angle, the radius grown
// by the sneak mode's stand-off, and the heading (turned half a turn for the reversed sneak).
void PlaceOnTargetPoint(TargetPoint* self, Vec4* out, f32* angleOut, f32 arcLength)
{
    Vec4 offset;
    f32 angle = arcLength / self->circleRadius;
    if (out) {
        f32 radius = self->circleRadius;
        switch (self->sneakMode) {
        case PLAYER_CONTEXT_MODE_SNEAK:
            radius += SNEAK_STAND_OFF;
            break;
        case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
            radius += SNEAK_REVERSED_STAND_OFF;
            break;
        }
        ComputePolarOffset((Vec3*)&offset, angle, radius, 0.0f);
        ConvertPositionToWorld(self, out);
        Vu0::Q(*out) = Vu0::Add(Vu0::Q(*out), Vu0::Q(offset));
    }
    if (angleOut) {
        *angleOut = angle;
        if (self->sneakMode == PLAYER_CONTEXT_MODE_SNEAK_REVERSED)
            *angleOut = WrapAngle(angle + TARGET_HALF_TURN);
    }
}

// Places the player on the target point's circle at the angle from the point toward the active
// switched collider (PlaceOnTargetPoint).
void PlaceTargetPointNearCollider(TargetPoint* self, Vec4* out, f32* angleOut)
{
    Vec4 center;
    Vec4 toPlayer;
    PlacedObject* player = (PlacedObject*)GetActiveSwitchedCollider();
    ConvertPositionToWorld(self, &center);
    Vu0::Q(toPlayer) = Vu0::Sub(Vu0::Q(player->worldPos), Vu0::Q(center));
    PlaceOnTargetPoint(self, out, angleOut, ArctangentOfRatio(toPlayer.y, toPlayer.x) * self->circleRadius);
}

// Initialiser of class 0x3A: a collider with springs and ramps set to scale 3 (2 for the
// rotation ramp) and a leap height limit of 300.
void InitListedCollisionPart(ListedCollisionPart* self)
{
    InitCollider(self);
    SetScaledRotationSpring(self, 3.0f);
    SetScaledSpinSpring(self, 3.0f);
    SetScaledPositionRamp(self, 3.0f);
    SetScaledRotationRamp(self, 2.0f);
    self->maxHeightAbove = 300.0f;
}

// Loads a listed collision part: its collider data, then gives its link record (allocated when
// missing) a first offset rotation, the identity.
void LoadListedCollisionPart(ListedCollisionPart* self, BufferedStream* stream)
{
    LinkRecord* record;
    Quad16* dst;
    Quad16* src;

    LoadCollider(self, stream);
    if (self->linkRecord == 0) {
        self->linkRecord = (LinkRecord*)AllocateZeroedFrontMemory(sizeof(LinkRecord));
    }
    record = self->linkRecord;
    record->flags |= LINK_FIRST_OFFSET;
    // Copied as three quadwords: a Mat3 assignment copies word by word, and a loop over the rows
    // is not unrolled.
    dst = (Quad16*)&self->linkRecord->m[0];
    src = (Quad16*)&g_identityMatrix;
    dst[0] = src[0];
    dst[1] = src[1];
    dst[2] = src[2];
}

// Registers a collision part as a collider and adds it to the list of parts.
void AddToPartList(ListedCollisionPart* self)
{
    RegisterCollider(self);
    AppendToList(&g_partList, self);
}

// Undoes AddToPartList.
void RemoveFromPartList(ListedCollisionPart* self)
{
    UnregisterCollider(self);
    RemoveFromList(&g_partList, self);
}

// Copy of a listed collision part that keeps its own list link, so it stays on its own list.
void CopyKeepingListLink(ListedCollisionPart* self, ListedCollisionPart* src)
{
    ObjectListLink link = self->listLink;
    CopyCollider(self, src);
    self->listLink = link;
}

// Contact filter of a listed collision part: always allowed against the player that is holding
// it, otherwise the common test.
s32 TestListedCollisionPartMayContact(Collider* self, Collider* other)
{
    if ((void*)other == g_player && (void*)self == ((Player*)other)->heldObject) {
        return 1;
    }
    return TestCollidersMayContact(self, other);
}

// Per-frame step of a listed collision part: the collider's, then, unless the player holds it,
// steers it toward its own rotation made upright.
void StepListedCollisionPart(ListedCollisionPart* self, f32 dt)
{
    Mat3U upright;

    StepCollider(self, dt);
    if (self->heldByPlayer != 0) {
        return;
    }
    RotateMatrixUpright(&self->rot, 0, (Mat3*)&upright);
    SteerColliderTowardRotation(self, (Mat3*)&upright, (f32*)self->rotationSpring, (Vec4*)&g_zeroVector, (f32*)self->spinSpring, dt);
}

// Sets whether the player holds the part. Letting go reparents it to nothing, frees its anchors
// and raises PART_EVENT_DROPPED; taking it reparents it to the player, stops it, pins it, and
// keeps in its link record the player's upright rotation times its own upright rotation (its
// pose in the player's hands), raising PART_EVENT_TAKEN. The time of the change is stamped.
void SetPartHeldByPlayer(ListedCollisionPart* self, s32 held)
{
    HoldMatrices hold;

    if (self->heldByPlayer == held) {
        return;
    }
    if (self->heldByPlayer == 1) {
        self->desc->reparent(self, 0);
        SetColliderAnchors(self, 0, 0, 0, 0);
        TriggerScriptEvent(self, PART_EVENT_DROPPED, 0, 0);
    }
    if (held == 1) {
        self->desc->reparent(self, (BaseObject*)g_player);
        self->desc02()->setVelocity(self, (Vec4*)&g_zeroVector);
        self->desc02()->setSpin(self, (Vec4*)&g_zeroVector);
        SetColliderAnchors(self, PART_ANCHOR_PINNED, 0, PART_ANCHOR_PINNED, 0);
        RotateMatrixUpright(&g_player->worldRot, 0, &hold.playerUpright);
        RotateMatrixUpright(&self->worldRot, &hold.partTilt, &hold.partUpright);
        MatrixToAxisAngle(&hold.partTilt, &hold.tiltAngle, &hold.tiltAxis);
        MultiplyMatrices3x3(&hold.playerUpright, &hold.partUpright, &self->linkRecord->m[0]);
        TriggerScriptEvent(self, PART_EVENT_TAKEN, 0, 0);
    }
    self->heldByPlayer = held;
    self->holdTime = g_gameClock.time;
}

// The number of the object's pooled children (class 0x46) that have been caught (settling or
// landed), that is those it is holding at the moment.
s32 CountHeldPooledChildren(PlacedObject* self)
{
    ChildListWalk walk(&self->children);
    s32 count = 0;
    void* child = walk.Next();
    while (child != 0) {
        if (IsObjectOfKind((BaseObject*)child, CLASS_POOLED_OBJECT)) {
            s32 state = ((PooledObject*)child)->state;
            if (state == POOLED_STATE_SETTLING || state == POOLED_STATE_LANDED) {
                count++;
            }
        }
        child = walk.Next();
    }
    return count;
}

// Finds the pooled child (class 0x46) that landed earliest (the one that has been landed
// longest); null when there is none.
PooledObject* FindEarliestPooledChild(PlacedObject* self)
{
    ChildListWalk walk(&self->children);
    void* earliest = 0;
    f32 earliestTime = TARGET_NO_LIMIT;
    void* child = walk.Next();
    while (child != 0) {
        if (IsObjectOfKind((BaseObject*)child, CLASS_POOLED_OBJECT)) {
            PooledObject* pooled = (PooledObject*)child;
            if (pooled->state == POOLED_STATE_LANDED && pooled->stateTime < earliestTime) {
                earliest = child;
                earliestTime = pooled->stateTime;
            }
        }
        child = walk.Next();
    }
    return (PooledObject*)earliest;
}

// Gives the point on the ring round a part the player holds (its ring radius plus the reversed
// sneak's stand-off) toward the active switched collider, in the horizontal plane, and the heading
// of that direction turned half a turn (facing the part).
void FindRingPointTowardCollider(ListedCollisionPart* self, Vec4* out, f32* angleOut)
{
    Vec4 toPlayer;
    PlacedObject* player = (PlacedObject*)GetActiveSwitchedCollider();
    u128 center = Vu0::Q(self->worldPos);
    Vu0::Q(toPlayer) = Vu0::Sub(Vu0::Q(player->worldPos), center);
    toPlayer.z = 0.0f;
    if (out) {
        u128 radius = Vu0::Scalar(self->ringRadius + SNEAK_REVERSED_STAND_OFF);
        Vu0::Q(*out) = Vu0::MulAddX(center, Vu0::NormalizeOr(Vu0::Q(toPlayer), Vu0::Q(g_unitXVector)), radius);
    }
    if (angleOut) {
        *angleOut = WrapAngle(ArctangentOfRatio(toPlayer.y, toPlayer.x) + TARGET_HALF_TURN);
    }
}
