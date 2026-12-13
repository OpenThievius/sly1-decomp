// SPDX-License-Identifier: CC0-1.0
// From 0x19C440 to 0x19D410: the aim blend grid (class 0x8B, aim_blend_grid.h), a grid of poses
// the player's aim blends between, with the VU0 helpers only it and TrackAimTargetObject and
// TrackAimTargetPoint call. It has no .rodata; its .data (0x26ABD0 to 0x26ABF0) is the globals
// below.
// Evidence: its end is the range's (group_marker.cpp starts at 0x19D410, its .data at 0x26ABF0).
// Choice: its start is by role (2026-12-13); it could be any function start from 0x19C3D0 to
// 0x19C728 (rat.cpp says why), and is where the grid's methods begin.
// Its name is ours, after the class.
#include "common.h"
#include "game_clock.h"
#include "switched_collider.h"
#include "mesh_collision.h"
#include "path_curve_object.h"
#include "effect_spawner.h"
#include "aim_blend_grid.h"
#include "functions/base_object.h"
#include "functions/blend_animation.h"
#include "functions/buffered_stream.h"
#include "functions/effect_spawner.h"
#include "functions/heap.h"
#include "functions/aim_blend_grid.h"
#include "functions/placed_object.h"
#include "functions/pose_source.h"
#include "functions/math_helpers.h"

// A cell of the grid FindNearestAcceptedPointOnSegment finds a point in: the indices of its four corners in the
// point table at 0xA8 and the record table at 0xC4.
struct GridCell { s32 corner[4]; };

// The file's .data, read by StartAimBlendGrid.
s32 g_aimBlendGridMarkers[2] = { 0x130, 0x132 };
s32 g_aimBlendGridRangeCounts[2] = { 2, 0 };
s32 g_aimBlendGridRangeOffsets[4] = { 0x10, 0, 0, 0 };

// Initializes the object with both ids at 0x34 and 0x38 unset (-1).
void InitAimBlendGrid(AimBlendGrid* obj)
{
    InitObject(obj);
    obj->sampledObjectId = -1;
    obj->rootObjectId = -1;
}

// The aim blend grid's load method (class 0x8B).
// Loads an aim blend grid from the stream: the 24 slot ids, the resolution, the mesh, the per-point
// records (computing each one's 24 blend weights from its grid coordinates), the cells (four
// corner indices each), and the plane tree of nodes with its child links (a positive number n is
// node n-1, a negative one ~n the leaf cell n, 0 none), then a float and the property records.
void LoadAimBlendGrid(AimBlendGrid* self, LoadStream* stream)
{
    BufferedStream* in = (BufferedStream*)stream;
    for (s32 slot = 0; slot < AIM_BLEND_SLOT_COUNT; slot++) {
        self->slots[slot].id = ReadBufferedS16(in);
    }
    // The mesh, and each point's blend weights from its place in the grid.
    self->resolution = ReadBufferedS16(in);
    ReadMeshFromStream(in, &self->mesh);
    self->pointRecords = (GridRecord*)AllocateZeroedFrontMemory(self->mesh.vertCount * sizeof(GridRecord));
    for (s32 point = 0; point < self->mesh.vertCount; point++) {
        f32 x;
        f32 y;
        f32 z;
        GridRecord* record = &self->pointRecords[point];
        self->pointRecords[point].id = ReadBufferedS8(in);
        DecodeAimBlendGridIndex(self, point, &x, &y, &z);
        ComputeGridBlendWeights(self, record->weights, x, y, z);
    }
    // The cells: four corner indices each.
    self->cellCount = ReadBufferedS16(in);
    self->cells = (u8*)AllocateZeroedFrontMemory(self->cellCount * sizeof(GridCell));
    for (s32 cell = 0; cell < self->cellCount; cell++) {
        s32* corner = ((GridCell*)self->cells)[cell].corner;
        for (s32 j = 0; j < 4; j++) {
            corner[j] = ReadBufferedS16(in);
        }
    }
    // The plane tree: each node's plane face and its two children.
    self->nodeCount = self->loadedNodeCount = ReadBufferedS16(in);
    self->nodes = (AimPlaneNode*)AllocateZeroedFrontMemory(self->nodeCount * sizeof(AimPlaneNode));
    self->leaves = (AimPlaneEdge*)AllocateZeroedFrontMemory(self->nodeCount * sizeof(AimPlaneEdge));
    for (s32 n = 0; n < self->nodeCount; n++) {
        AimPlaneNode* node = &self->nodes[n];
        AimPlaneEdge* leaf = &self->leaves[n];
        s32 face = ReadBufferedS16(in);
        s32 behind = ReadBufferedS16(in);
        s32 front = ReadBufferedS16(in);
        node->face = &self->mesh.faces[face];
        if (behind > 0) {
            behind--;
            node->behind = &self->nodes[behind];
        } else if (behind < 0) {
            behind = ~behind;
            leaf->behindCell = self->cells + (behind << 4);
        }
        if (front > 0) {
            front--;
            node->front = &self->nodes[front];
        } else if (front < 0) {
            front = ~front;
            leaf->frontCell = self->cells + (front << 4);
        }
    }
    self->fE0 = ReadBufferedFloat(in);
    ReadPropertyRecords(self, stream);
}

// The aim blend grid's start method.
// Starts the grid: finds its root and sampled objects and the 24 slot objects, builds the combined
// blend animation from them and samples it at the grid's blend point (and at a second point if
// there is a second vector, otherwise both are the same), keeping the sample time and the two
// resulting points.
void StartAimBlendGrid(AimBlendGrid* self)
{
    s32 i;
    StartObject(self);
    self->rootObject = (Collider*)FindNearestObjectById(self->world, self->rootObjectId, self);
    if (self->rootObject == NULL) return;
    self->sampledObject = (PlacedObject*)FindDescendantById(self->world, self->sampledObjectId, self->rootObject);
    if (self->sampledObject == NULL) return;
    // Combine the 24 slot animations into one blend.
    for (i = 0; i < AIM_BLEND_SLOT_COUNT; i++) {
        GridBlendSlot* blendSlot = &self->slots[i];
        SlotObject* slotObject = (SlotObject*)FindDescendantById(self->world, blendSlot->id, self->rootObject);
        blendSlot->object = slotObject;
        if (slotObject != NULL) slotObject->vtbl[7](slotObject);
    }
    FillBlendItemKeyRanges(sizeof(GridBlendSlot), AIM_BLEND_SLOT_COUNT, (u8*)self->slots, offsetof(GridBlendSlot, keyRanges), 2, g_aimBlendGridMarkers);
    BuildCombinedBlendAnimation(self->rootObject, sizeof(GridBlendSlot), AIM_BLEND_SLOT_COUNT, (u8*)self->slots, 1, g_aimBlendGridRangeOffsets, g_aimBlendGridRangeCounts, (BlendAnimation**)&self->blendAnimation);
    if (self->blendAnimation->key == 0) self->blendAnimation->key = 1;
    void* flaggedObject = FindDescendantById(self->world, 0x36, self->rootObject);
    if (flaggedObject != NULL) SetBlendRotationsComposed(self->blendAnimation, flaggedObject);
    // Sample the blend at the grid's own point, and at its second point when it has one.
    f32 weights[AIM_BLEND_SLOT_COUNT];
    ComputeGridBlendWeights(self, weights, self->blendX, self->blendY, self->blendZ);
    GridBlendSlot* slot = self->slots;
    f32* weight = weights;
    for (i = 0; i < AIM_BLEND_SLOT_COUNT; i++, slot++) slot->weight = *weight++;
    SetBlendItemWeights(self->blendAnimation, sizeof(GridBlendSlot), AIM_BLEND_SLOT_COUNT, self->slots);
    SampleAnimationFrameChain(self->blendAnimation, self->blendAnimation->sequences->ranges[1].start, 0.0f, self->sampledObject, self->rootObject, 1,
                  (Vec4*)&self->blendPoint, NULL, NULL, NULL);
    self->sampleTime = self->blendAnimation->sequences->ranges[1].start;
    if (self->hasSecondVector != 0) {
        ComputeGridBlendWeights(self, weights, self->secondBlendX, self->secondBlendY, self->secondBlendZ);
        slot = self->slots;
        weight = weights;
        for (i = 0; i < AIM_BLEND_SLOT_COUNT; i++, slot++) slot->weight = *weight++;
        SetBlendItemWeights(self->blendAnimation, sizeof(GridBlendSlot), AIM_BLEND_SLOT_COUNT, self->slots);
        SampleAnimationFrameChain(self->blendAnimation, self->blendAnimation->sequences->ranges[1].start, 0.0f, self->sampledObject, self->rootObject, 1,
                      (Vec4*)&self->originPoint, NULL, NULL, NULL);
    } else {
        self->originPoint = self->blendPoint;
    }
    self->started = 1;
}

// Blends the pose of an aim point inside a grid cell (a tetrahedron of four grid points): each
// corner's weight is the point's barycentric coordinate, its distance from the face opposite the
// corner as a share of the corner's own; the corners' 24 slot weights summed by those weights go
// to the grid's slots and on to the blend animation.
void BlendCellCornerRecords(AimBlendGrid* self, GridCell* cell, Quad16* point)
{
    s32 face[3];
    Vec4 side1;
    Vec4 side2;
    Vec4 normal;
    f32 weight[4];
    s32 i;
    s32 j;
    s32 slot;
    // Each corner's weight: how far the point is from the face opposite it, as a share of the
    // corner's own distance.
    for (i = 0; i < 4; i++) {
        for (j = 0; j < 3; j++) {
            face[j] = cell->corner[(i + j + 1) % 4];
        }
        Vec4* gridPoints = self->mesh.verts;
        Vu0::Q(side1) = Vu0::Sub(Vu0::Q(gridPoints[face[1]]), Vu0::Q(gridPoints[face[0]]));
        Vu0::Q(side2) = Vu0::Sub(Vu0::Q(gridPoints[face[2]]), Vu0::Q(gridPoints[face[0]]));
        Vu0::Q(normal) = Vu0::Cross(Vu0::Q(side1), Vu0::Q(side2));
        Vu0::Q(normal) = Vu0::DivX(Vu0::Q(normal), Vu0::Length(Vu0::Q(normal)));
        f32 pointDist = Vu0::ToFloat(Vu0::Dot(Vu0::Q(*point), Vu0::Q(normal)));
        f32 faceDist = Vu0::ToFloat(Vu0::Dot(Vu0::Q(gridPoints[face[0]]), Vu0::Q(normal)));
        f32 cornerDist = Vu0::ToFloat(Vu0::Dot(Vu0::Q(gridPoints[cell->corner[i]]), Vu0::Q(normal)));
        weight[i] = (pointDist - faceDist) / (cornerDist - faceDist);
    }
    // Sum the corners' records by those weights into each slot's weight.
    for (slot = 0; slot < AIM_BLEND_SLOT_COUNT; slot++) {
        self->slots[slot].weight = 0.0f;
    }
    for (i = 0; i < 4; i++) {
        f32 w = weight[i];
        f32* record = self->pointRecords[cell->corner[i]].weights;
        for (slot = 0; slot < AIM_BLEND_SLOT_COUNT; slot++) {
            self->slots[slot].weight += record[slot] * w;
        }
    }
    SetBlendItemWeights(self->blendAnimation, sizeof(GridBlendSlot), AIM_BLEND_SLOT_COUNT, self->slots);
}

// Computes the 24 blend weights for a grid coordinate (x in -1 to 1, left to right; y in 0 to 1,
// low to high; z in 0 to 3, the four levels): the products of the weights along each axis, linear
// between neighboring grid lines, written in the order of the slots.
void ComputeGridBlendWeights(AimBlendGrid* self, f32* out, f32 x, f32 y, f32 z)
{
    f32 xLeft, xMid;
    f32 level2, level3, level0;
    f32 yLow = 1.0f - y;
    // From here x is the weight of the right side (x > 0) and z that of level 1.
    if (x < 0.0f) {
        xMid = x + 1.0f;
        xLeft = -x;
        x = 0.0f;
    } else {
        xMid = 1.0f - x;
        xLeft = 0.0f;
    }
    if (z < 1.0f) {
        level0 = 1.0f - z;
        level3 = 0.0f;
        level2 = 0.0f;
    } else if (z < 2.0f) {
        z = 2.0f - z;
        level3 = 0.0f;
        level2 = 1.0f - z;
        level0 = 0.0f;
    } else {
        level2 = 3.0f - z;
        z = 0.0f;
        level3 = 1.0f - level2;
        level0 = 0.0f;
    }
    // Slot i = 8 * xSide + 4 * ySide + level.
    out[0] = level0 * yLow * xLeft;
    out[4] = level0 * y * xLeft;
    out[8] = level0 * yLow * xMid;
    out[1] = z * yLow * xLeft;
    out[5] = z * y * xLeft;
    out[12] = level0 * y * xMid;
    out[9] = z * yLow * xMid;
    out[13] = z * y * xMid;
    out[2] = level2 * yLow * xLeft;
    out[6] = level2 * y * xLeft;
    out[3] = level3 * yLow * xLeft;
    out[10] = level2 * yLow * xMid;
    out[14] = level2 * y * xMid;
    out[11] = level3 * yLow * xMid;
    out[16] = level0 * yLow * x;
    out[20] = level0 * y * x;
    out[17] = z * yLow * x;
    out[21] = z * y * x;
    out[7] = level3 * y * xLeft;
    out[15] = level3 * y * xMid;
    out[18] = level2 * yLow * x;
    out[22] = level2 * y * x;
    out[19] = level3 * yLow * x;
    out[23] = level3 * y * x;
}

// Turns a grid point's index back into its grid coordinate: with resolution n the grid has 2n+1
// columns in x by n+1 in y by 3n+1 in z, numbered z fastest; the x column is counted from -n, so
// the coordinate is x in -1 to 1, y in 0 to 1 and z in 0 to 3 (ComputeGridBlendWeights).
void DecodeAimBlendGridIndex(AimBlendGrid* self, s32 index, f32* x, f32* y, f32* z)
{
    s32 n = self->resolution;
    s32 column = index / ((n + 1) * (3 * n + 1));
    s32 inColumn = index - column * (n + 1) * (3 * n + 1);
    s32 row = inColumn / (3 * n + 1);
    s32 level = inColumn - row * (3 * n + 1);
    *x = (f32)(column - n) / (f32)self->resolution;
    *y = (f32)row / (f32)self->resolution;
    *z = (f32)level / (f32)self->resolution;
}

// Sets the grid coordinate StartAimBlendGrid samples the blend at first.
void SetAimBlendGridVector(AimBlendGrid* self, f32 x, f32 y, f32 z)
{
    self->blendX = x;
    self->blendY = y;
    self->blendZ = z;
}

// Sets the same grid coordinate and marks hasSecondVector (it writes blendX..Z all the same, not
// secondBlendX..Z).
void SetAimBlendGridVectorFlagged(AimBlendGrid* self, f32 x, f32 y, f32 z)
{
    self->hasSecondVector = 1;
    self->blendX = x;
    self->blendY = y;
    self->blendZ = z;
}

// Gives where a point fixed to an object's frame is at time t: the object's position and rotation
// at t applied to the point.
void PlaceFramePointAtTime(AimBlendGrid* self, TransformObject* target, Vec4* out, f32 t)
{
    Vec4 pos;
    Mat3 rot;
    ComputeObjectFrameAtTime((PlacedObject*)target->parent, NULL, t, &pos, &rot, NULL, NULL);
    Vu0::Q(*out) = Vu0::Add(Vu0::Rotate(rot, Vu0::Q(target->pos)), Vu0::Q(pos));
}

// The point PlaceFramePointAtTime places at time t, in the frame of the aim blend grid's root
// object at that time.
void PlaceFramePointInOwnerFrame(AimBlendGrid* self, TransformObject* target, Vec4* out, f32 t)
{
    Vec4 rootPos;
    Vec4 point;
    Mat3 rootRot;
    PlaceFramePointAtTime(self, target, &point, t);
    ComputeObjectFrameAtTime(self->rootObject, NULL, t, &rootPos, &rootRot, NULL, NULL);
    Vu0::Q(point) = Vu0::Sub(Vu0::Q(point), Vu0::Q(rootPos));
    Vu0::Q(*out) = Vu0::RotateTransposed(rootRot, Vu0::Q(point));
}

// Below this distance from a node's plane a point counts as on it.
#define AIM_PLANE_EPSILON 0.0001f

// Walks the plane tree from node (the root if null) to the leaf cell that holds point: it goes to
// the child on the side of the node's plane the point is on; a point on the plane tries the front
// first, then the back. Gives the cell found, or 0 when the side it ends on has no cell (outside
// the grid).
u8* FindPlaneTreeLeafAtPoint(AimBlendGrid* self, AimPlaneNode* node, Vec4* point)
{
    if (node == NULL) {
        node = self->nodes;
    }
    for (;;) {
        MeshFace* plane = node->face;
        f32 d = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(*point), Vu0::Q(plane->normal))) - plane->dist;
        if (d < -AIM_PLANE_EPSILON) {
            if (node->behind == NULL) {
                return self->leaves[node - self->nodes].behindCell;
            }
            node = node->behind;
        } else if (d > AIM_PLANE_EPSILON) {
            if (node->front == NULL) {
                return self->leaves[node - self->nodes].frontCell;
            }
            node = node->front;
        } else {
            // On the plane: the front first, then the back.
            u8* cell;
            if (node->front == NULL) {
                cell = self->leaves[node - self->nodes].frontCell;
            } else {
                cell = FindPlaneTreeLeafAtPoint(self, node->front, point);
            }
            if (cell != NULL) {
                return cell;
            }
            if (node->behind == NULL) {
                return self->leaves[node - self->nodes].behindCell;
            }
            node = node->behind;
        }
    }
}

// Limits an aim point to the grid: a point inside a cell is kept; otherwise it bisects the segment
// from the grid's origin point (inside) to it, ten halvings, for the farthest point still inside,
// falling back on the blend point. The point, its cell and its distance from target go into the
// outputs that are not 0.
void FindNearestAcceptedPointOnSegment(AimBlendGrid* self, Vec4* target, Vec4* out, GridCell** cellOut, f32* distOut)
{
    Vec4 point;
    Vec4 best;
    // A point already inside the grid is its own answer.
    GridCell* targetCell = (GridCell*)FindPlaneTreeLeafAtPoint(self, NULL, target);
    GridCell* found;
    if (targetCell != NULL) {
        if (out != NULL) {
            *out = *target;
        }
        if (cellOut != NULL) {
            *cellOut = targetCell;
        }
        if (distOut != NULL) {
            *distOut = 0.0f;
        }
        return;
    }
    // Otherwise halve the segment ten times, keeping the inside part toward the origin.
    found = NULL;
    f32 inside = 0.0f;
    f32 outside = 1.0f;
    for (s32 i = 0; i < 10; i++) {
        f32 t = (inside + outside) * 0.5f;
        Vu0::Q(point) = Vu0::MulXSum(Vu0::Q(self->originPoint), Vu0::Scalar(1.0f - t), Vu0::Q(*target), Vu0::Scalar(t));
        GridCell* cell = (GridCell*)FindPlaneTreeLeafAtPoint(self, NULL, &point);
        if (cell != NULL) {
            found = cell;
            inside = t;
            best = point;
        } else {
            outside = t;
        }
    }
    if (found == NULL) {
        Vu0::Q(best) = Vu0::Q(self->blendPoint);
        found = (GridCell*)FindPlaneTreeLeafAtPoint(self, NULL, &best);
    }
    if (out != NULL) {
        *out = best;
    }
    if (cellOut != NULL) {
        *cellOut = found;
    }
    if (distOut != NULL) {
        Vu0::StoreX(*distOut, Vu0::Length(Vu0::Sub(Vu0::Q(*target), Vu0::Q(best))));
    }
}

// Aims at a target object: its point placed at the time left of the cane move (at least one
// frame), in the grid root's frame, limited to the grid, and the cell's corner poses blended there.
void TrackAimTargetObject(Player* self, AimBlendGrid* grid, AimSpot* target)
{
    Quad16 targetPoint;
    Quad16 aimPoint;
    GridCell* cell;
    f32 dist;
    if (target != NULL) {
        f32 timeLeft = self->caneModeEndTime - g_gameClock.time;
        if (timeLeft < g_gameClock.dt) {
            timeLeft = g_gameClock.dt;
        }
        PlaceFramePointInOwnerFrame(grid, target, (Vec4*)&targetPoint, timeLeft);
        FindNearestAcceptedPointOnSegment(grid, (Vec4*)&targetPoint, (Vec4*)&aimPoint, &cell, &dist);
        BlendCellCornerRecords(grid, cell, &aimPoint);
    }
}

// Aims along a path: takes the player's position into the path curve object's frame, asks the
// curve (findNearestNearLength) for its nearest point from the position *curvePos and updates it,
// converts that point into the player's frame, limits it to the grid and blends the cell's corner
// poses there.
void TrackAimTargetPoint(Player* self, AimBlendGrid* grid, PathCurveObject* path, f32* curvePos)
{
    Vec4 local;
    Vec4 onCurve;
    Quad16 targetPoint;
    Quad16 aimPoint;
    GridCell* cell;
    f32 dist;
    TransformPointBetweenFrames(NULL, (PlacedObject*)path->parent, &self->worldPos, &local);
    PathCurve* curve = path->curve;
    if (curve->vt->findNearestNearLength != NULL) {
        curve->vt->findNearestNearLength(curve, *curvePos, &local, NULL, &onCurve, NULL, NULL, curvePos);
    }
    TransformPointBetweenFrames((PlacedObject*)path->parent, (PlacedObject*)self, &onCurve, (Vec4*)&targetPoint);
    FindNearestAcceptedPointOnSegment(grid, (Vec4*)&targetPoint, (Vec4*)&aimPoint, &cell, &dist);
    BlendCellCornerRecords(grid, cell, &aimPoint);
}
