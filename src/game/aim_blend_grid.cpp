// SPDX-License-Identifier: CC0-1.0
// The aim blend grid (aim_blend_grid.h): the blend of poses that puts the tip of Sly's cane at the
// aim spot or the climbable he reaches for.
#include "common.h"
#include "game_clock.h"
#include "player.h"
#include "mesh_collision.h"
#include "path_curve_object.h"
#include "placed_object.h"
#include "path_curve.h"
#include "aim_spot.h"
#include "shapes.h"
#include "aim_blend_grid.h"
#include "functions/base_object.h"
#include "functions/blend_animation.h"
#include "functions/buffered_stream.h"
#include "functions/object_finder.h"
#include "functions/heap.h"
#include "functions/aim_blend_grid.h"
#include "functions/placed_object.h"
#include "functions/animation.h"
#include "functions/object_loading.h"
#include "functions/game_clock.h"
#include "vu0.h"
#include "object_finder.h"
#include "level_data_ids.h"

// The markers that bound the clips' key ranges, then the number of the ranges and their offset in a slot, by key
// sequence. The blend has one sequence: only the first count and the first offset are used.
s32 g_aimBlendGridMarkers[] = { AIM_GRID_MARKER_FIRST_PART, AIM_GRID_MARKER_SECOND_PART };
s32 g_aimBlendGridRangeCounts[] = { ARRAY_COUNT(g_aimBlendGridMarkers), 0 };
s32 g_aimBlendGridRangeOffsets[] = { offsetof(AimGridSlot, keyRanges), 0, 0, 0 };

void InitAimBlendGrid(AimBlendGrid* self)
{
    InitObject(self);
    self->aimedObjectId = OBJECT_ID_NONE;
    self->rootObjectId = OBJECT_ID_NONE;
}

// Loads the grid: the poses' clip ids, the points, the cells and the plane tree. The data gives a
// node's child as n + 1 for node n, ~n for cell n and 0 for the outside.
void LoadAimBlendGrid(AimBlendGrid* self, BufferedStream* stream)
{
    for (s32 slot = 0; slot < AIM_GRID_SLOT_COUNT; slot++) {
        self->slots[slot].id = ReadStreamS16(stream);
    }
    // The points, and each one's blend weights from its place in the grid.
    self->resolution = ReadStreamS16(stream);
    ReadCollisionMesh(stream, &self->mesh);
    self->pointWeights = (AimGridPointWeights*)AllocateZeroedFrontMemory(self->mesh.vertCount * sizeof(AimGridPointWeights));
    for (s32 point = 0; point < self->mesh.vertCount; point++) {
        f32 x;
        f32 y;
        f32 z;
        AimGridPointWeights* pointWeights = &self->pointWeights[point];
        self->pointWeights[point].id = ReadStreamS8(stream);
        DecodeAimGridPointIndex(self, point, &x, &y, &z);
        ComputeAimGridWeights(self, pointWeights->weights, x, y, z);
    }
    self->cellCount = ReadStreamS16(stream);
    self->cells = (AimGridCell*)AllocateZeroedFrontMemory(self->cellCount * sizeof(AimGridCell));
    for (s32 i = 0; i < self->cellCount; i++) {
        AimGridCell* cell = &self->cells[i];
        for (s32 j = 0; j < AIM_GRID_CELL_CORNER_COUNT; j++) {
            cell->corner[j] = ReadStreamS16(stream);
        }
    }
    // The plane tree: each node's plane face and its two children.
    self->nodeCount = self->unusedNodeCount = ReadStreamS16(stream);
    self->nodes = (AimPlaneNode*)AllocateZeroedFrontMemory(self->nodeCount * sizeof(AimPlaneNode));
    self->leaves = (AimPlaneLeaves*)AllocateZeroedFrontMemory(self->nodeCount * sizeof(AimPlaneLeaves));
    for (s32 n = 0; n < self->nodeCount; n++) {
        AimPlaneNode* node = &self->nodes[n];
        AimPlaneLeaves* leaf = &self->leaves[n];
        s32 face = ReadStreamS16(stream);
        s32 behind = ReadStreamS16(stream);
        s32 front = ReadStreamS16(stream);
        node->face = &self->mesh.faces[face];
        if (behind > 0) {
            behind--;
            node->behind = &self->nodes[behind];
        } else if (behind < 0) {
            behind = ~behind;
            leaf->behindCell = &self->cells[behind];
        }
        if (front > 0) {
            front--;
            node->front = &self->nodes[front];
        } else if (front < 0) {
            front = ~front;
            leaf->frontCell = &self->cells[front];
        }
    }
    self->unusedFloat = ReadStreamFloat(stream);
    ReadPropertyRecords(self, stream);
}

// Blends the poses by the weights in the slots and finds where that puts the aimed object as the clips'
// second part starts.
static inline void SampleAimedPoint(AimBlendGrid* self, Vec4* out)
{
    SetBlendItemWeights(self->blendAnimation, sizeof(AimGridSlot), AIM_GRID_SLOT_COUNT, self->slots);
    SampleAnimationFrameChain(self->blendAnimation, self->blendAnimation->sequences->ranges[AIM_GRID_RANGE_SECOND_PART].start,
                              0.0f, self->aimedObject, self->rootObject, 1, out, NULL, NULL, NULL);
}

// Starts the grid: combines the poses into one blend, then finds where that puts the aimed object
// at the rest coordinate and at the origin coordinate (the same point when it has none).
void StartAimBlendGrid(AimBlendGrid* self)
{
    s32 i;
    StartObject(self);
    self->rootObject = (Collider*)FindNearestObjectById(self->world, self->rootObjectId, self);
    if (!self->rootObject) {
        return;
    }
    self->aimedObject = (PlacedObject*)FindDescendantById(self->world, self->aimedObjectId, self->rootObject);
    if (!self->aimedObject) {
        return;
    }
    for (i = 0; i < AIM_GRID_SLOT_COUNT; i++) {
        AimGridSlot* slot = &self->slots[i];
        Animation* clip = (Animation*)FindDescendantById(self->world, slot->id, self->rootObject);
        slot->clip = clip;
        if (clip) {
            clip->desc->removeFromParent(clip);
        }
    }
    FillBlendItemKeyRanges(sizeof(AimGridSlot), AIM_GRID_SLOT_COUNT, self->slots, offsetof(AimGridSlot, keyRanges),
                           ARRAY_COUNT(g_aimBlendGridMarkers), g_aimBlendGridMarkers);
    BuildCombinedBlendAnimation(self->rootObject, sizeof(AimGridSlot), AIM_GRID_SLOT_COUNT, self->slots, 1,
                                g_aimBlendGridRangeOffsets, g_aimBlendGridRangeCounts, &self->blendAnimation);
    if (self->blendAnimation->sortKey == 0) {
        self->blendAnimation->sortKey = 1;
    }
    // The blend composes the rotations of the hand that holds the cane instead of averaging their angles.
    BaseObject* caneHand = FindDescendantById(self->world, RIGHT_HAND_ID, self->rootObject);
    if (caneHand) {
        SetBlendRotationsComposed(self->blendAnimation, caneHand);
    }
    f32 weights[AIM_GRID_SLOT_COUNT];
    ComputeAimGridWeights(self, weights, self->restCoordX, self->restCoordY, self->restCoordZ);
    for (i = 0; i < AIM_GRID_SLOT_COUNT; i++) {
        self->slots[i].weight = weights[i];
    }
    SampleAimedPoint(self, &self->restPoint);
    self->unusedSampleTime = self->blendAnimation->sequences->ranges[AIM_GRID_RANGE_SECOND_PART].start;
    if (self->hasOriginCoord) {
        ComputeAimGridWeights(self, weights, self->originCoordX, self->originCoordY, self->originCoordZ);
        for (i = 0; i < AIM_GRID_SLOT_COUNT; i++) {
            self->slots[i].weight = weights[i];
        }
        SampleAimedPoint(self, &self->originPoint);
    } else {
        self->originPoint = self->restPoint;
    }
    self->started = 1;
}

// Blends the pose for an aim point inside a cell of the grid. Each corner's weight is the point's
// barycentric coordinate: its distance from the face opposite the corner as a share of the corner's
// own distance from it.
void BlendAimGridCell(AimBlendGrid* self, AimGridCell* cell, Vec4* point)
{
    s32 faceCorners[AIM_GRID_CELL_CORNER_COUNT - 1];
    Vec4 side1;
    Vec4 side2;
    Vec4 normal;
    f32 cornerWeights[AIM_GRID_CELL_CORNER_COUNT];
    s32 i;
    for (i = 0; i < AIM_GRID_CELL_CORNER_COUNT; i++) {
        for (s32 j = 0; j < AIM_GRID_CELL_CORNER_COUNT - 1; j++) {
            faceCorners[j] = cell->corner[(i + j + 1) % AIM_GRID_CELL_CORNER_COUNT];
        }
        Vec4* gridPoints = self->mesh.verts;
        Vu0::Q(side1) = Vu0::Sub(Vu0::Q(gridPoints[faceCorners[1]]), Vu0::Q(gridPoints[faceCorners[0]]));
        Vu0::Q(side2) = Vu0::Sub(Vu0::Q(gridPoints[faceCorners[2]]), Vu0::Q(gridPoints[faceCorners[0]]));
        Vu0::Q(normal) = Vu0::Cross(Vu0::Q(side1), Vu0::Q(side2));
        Vu0::Q(normal) = Vu0::Normalize(Vu0::Q(normal));
        f32 pointDist = Vu0::ToFloat(Vu0::Dot(Vu0::Q(*point), Vu0::Q(normal)));
        f32 faceDist = Vu0::ToFloat(Vu0::Dot(Vu0::Q(gridPoints[faceCorners[0]]), Vu0::Q(normal)));
        f32 cornerDist = Vu0::ToFloat(Vu0::Dot(Vu0::Q(gridPoints[cell->corner[i]]), Vu0::Q(normal)));
        cornerWeights[i] = (pointDist - faceDist) / (cornerDist - faceDist);
    }
    // The poses' weights: the corners' own, summed by the corners' weights.
    for (s32 slot = 0; slot < AIM_GRID_SLOT_COUNT; slot++) {
        self->slots[slot].weight = 0.0f;
    }
    for (i = 0; i < AIM_GRID_CELL_CORNER_COUNT; i++) {
        f32 cornerWeight = cornerWeights[i];
        f32* poseWeights = self->pointWeights[cell->corner[i]].weights;
        for (s32 slot = 0; slot < AIM_GRID_SLOT_COUNT; slot++) {
            self->slots[slot].weight += poseWeights[slot] * cornerWeight;
        }
    }
    SetBlendItemWeights(self->blendAnimation, sizeof(AimGridSlot), AIM_GRID_SLOT_COUNT, self->slots);
}

// Computes the poses' weights for a grid coordinate (x in -1 to 1, left to right; y in 0 to 1,
// low to high; z in 0 to 3, the four levels): the products of the weights along each axis, linear
// between neighboring poses. Pose i is 8 * side + 4 * height + level.
void ComputeAimGridWeights(AimBlendGrid* self, f32* out, f32 x, f32 y, f32 z)
{
    f32 xLeft, xMid;
    f32 level0, level2, level3;
    f32 yLow = 1.0f - y;
    f32 xRight = x;
    if (x < 0.0f) {
        xMid = x + 1.0f;
        xLeft = -x;
        xRight = 0.0f;
    } else {
        xMid = 1.0f - x;
        xLeft = 0.0f;
    }
    f32 level1 = z;
    if (z < 1.0f) {
        level0 = 1.0f - z;
        level2 = 0.0f;
        level3 = 0.0f;
    } else if (z < 2.0f) {
        level1 = 2.0f - z;
        level2 = 1.0f - level1;
        level3 = 0.0f;
        level0 = 0.0f;
    } else {
        level2 = 3.0f - z;
        level3 = 1.0f - level2;
        level1 = 0.0f;
        level0 = 0.0f;
    }
    out[0] = level0 * yLow * xLeft;
    out[4] = level0 * y * xLeft;
    out[8] = level0 * yLow * xMid;
    out[1] = level1 * yLow * xLeft;
    out[5] = level1 * y * xLeft;
    out[12] = level0 * y * xMid;
    out[9] = level1 * yLow * xMid;
    out[13] = level1 * y * xMid;
    out[2] = level2 * yLow * xLeft;
    out[6] = level2 * y * xLeft;
    out[3] = level3 * yLow * xLeft;
    out[10] = level2 * yLow * xMid;
    out[14] = level2 * y * xMid;
    out[11] = level3 * yLow * xMid;
    out[16] = level0 * yLow * xRight;
    out[20] = level0 * y * xRight;
    out[17] = level1 * yLow * xRight;
    out[21] = level1 * y * xRight;
    out[7] = level3 * y * xLeft;
    out[15] = level3 * y * xMid;
    out[18] = level2 * yLow * xRight;
    out[22] = level2 * y * xRight;
    out[19] = level3 * yLow * xRight;
    out[23] = level3 * y * xRight;
}

// Turns a grid point's index into its grid coordinate (as ComputeAimGridWeights takes it): with
// resolution n the grid has 2n + 1 points in x by n + 1 in y by 3n + 1 in z, numbered z fastest.
void DecodeAimGridPointIndex(AimBlendGrid* self, s32 index, f32* x, f32* y, f32* z)
{
    s32 rowSize = 3 * self->resolution + 1;
    s32 column = index / ((self->resolution + 1) * rowSize);
    s32 inColumn = index - column * (self->resolution + 1) * rowSize;
    s32 row = inColumn / rowSize;
    s32 level = inColumn - row * rowSize;
    *x = (f32)(column - self->resolution) / self->resolution;
    *y = (f32)row / self->resolution;
    *z = (f32)level / self->resolution;
}

// Sets the rest coordinate (a level property).
void SetAimBlendGridRestCoord(AimBlendGrid* self, f32 x, f32 y, f32 z)
{
    self->restCoordX = x;
    self->restCoordY = y;
    self->restCoordZ = z;
}

// Sets the grid's origin coordinate (a level property).
// Bug: stores it as the rest coordinate, so the origin is always (0, 0, 0).
void SetAimBlendGridOriginCoord(AimBlendGrid* self, f32 x, f32 y, f32 z)
{
    self->hasOriginCoord = 1;
    self->restCoordX = x;
    self->restCoordY = y;
    self->restCoordZ = z;
}

// Finds where a transform object will be t seconds from now.
void PredictTransformObjectPosition(AimBlendGrid* self, TransformObject* target, Vec4* out, f32 t)
{
    Vec4 pos;
    Mat3 rot;
    ComputeObjectFrameAhead(target->parent, NULL, t, &pos, &rot, NULL, NULL);
    Vu0::Q(*out) = Vu0::Add(Vu0::Rotate(rot, Vu0::Q(target->pos)), Vu0::Q(pos));
}

// Finds where a transform object will be t seconds from now, in the frame of the grid's root object.
void PredictTransformObjectInGridFrame(AimBlendGrid* self, TransformObject* target, Vec4* out, f32 t)
{
    Vec4 rootPos;
    Vec4 point;
    Mat3 rootRot;
    PredictTransformObjectPosition(self, target, &point, t);
    ComputeObjectFrameAhead(self->rootObject, NULL, t, &rootPos, &rootRot, NULL, NULL);
    Vu0::Q(point) = Vu0::Sub(Vu0::Q(point), Vu0::Q(rootPos));
    Vu0::Q(*out) = Vu0::RotateTransposed(rootRot, Vu0::Q(point));
}

// A point closer than this to a node's plane counts as on it.
#define AIM_PLANE_EPSILON 0.0001f

// Finds the cell that holds a point, or null outside the grid, down the plane tree from node (the
// root if null). A point on a node's plane tries the front, then the back.
AimGridCell* FindAimGridCellAtPoint(AimBlendGrid* self, AimPlaneNode* node, Vec4* point)
{
    if (!node) {
        node = self->nodes;
    }
    for (;;) {
        MeshFace* plane = node->face;
        f32 d = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(*point), Vu0::Q(plane->normal))) - plane->dist;
        if (d < -AIM_PLANE_EPSILON) {
            if (!node->behind) {
                return self->leaves[node - self->nodes].behindCell;
            }
            node = node->behind;
        } else if (d > AIM_PLANE_EPSILON) {
            if (!node->front) {
                return self->leaves[node - self->nodes].frontCell;
            }
            node = node->front;
        } else {
            AimGridCell* cell;
            if (!node->front) {
                cell = self->leaves[node - self->nodes].frontCell;
            } else {
                cell = FindAimGridCellAtPoint(self, node->front, point);
            }
            if (cell) {
                return cell;
            }
            if (!node->behind) {
                return self->leaves[node - self->nodes].behindCell;
            }
            node = node->behind;
        }
    }
}

#define AIM_GRID_BISECTIONS 10

// Limits an aim point to the grid. A point outside is drawn back toward the grid's origin point, to
// the farthest point still inside (AIM_GRID_BISECTIONS halvings), or replaced by the rest point when none is.
// Returns the point, its cell and its distance from target, each optional. The cell is null when the rest point is
// outside too.
void LimitPointToAimGrid(AimBlendGrid* self, Vec4* target, Vec4* out, AimGridCell** cellOut, f32* distOut)
{
    Vec4 point;
    Vec4 best;
    AimGridCell* targetCell = FindAimGridCellAtPoint(self, NULL, target);
    if (targetCell) {
        if (out) {
            *out = *target;
        }
        if (cellOut) {
            *cellOut = targetCell;
        }
        if (distOut) {
            *distOut = 0.0f;
        }
        return;
    }
    AimGridCell* found = NULL;
    f32 inside = 0.0f;
    f32 outside = 1.0f;
    for (s32 i = 0; i < AIM_GRID_BISECTIONS; i++) {
        f32 t = (inside + outside) * 0.5f;
        Vu0::Q(point) = Vu0::PointBetween(self->originPoint, *target, t);
        AimGridCell* cell = FindAimGridCellAtPoint(self, NULL, &point);
        if (cell) {
            found = cell;
            inside = t;
            best = point;
        } else {
            outside = t;
        }
    }
    if (!found) {
        best = self->restPoint;
        found = FindAimGridCellAtPoint(self, NULL, &best);
    }
    if (out) {
        *out = best;
    }
    if (cellOut) {
        *cellOut = found;
    }
    if (distOut) {
        Vu0::StoreX(*distOut, Vu0::Length(Vu0::Sub(Vu0::Q(*target), Vu0::Q(best))));
    }
}

// Poses the reach at an aim spot, at the place it will have when the cane move ends (at least one
// frame ahead).
void PoseAimGridAtSpot(Player* self, AimBlendGrid* grid, AimSpot* target)
{
    Vec4 targetPoint;
    Vec4 aimPoint;
    AimGridCell* cell;
    f32 dist;
    if (!target) {
        return;
    }
    f32 timeLeft = self->caneModeEndTime - g_gameClock.time;
    if (timeLeft < g_gameClock.dt) {
        timeLeft = g_gameClock.dt;
    }
    PredictTransformObjectInGridFrame(grid, target, &targetPoint, timeLeft);
    LimitPointToAimGrid(grid, &targetPoint, &aimPoint, &cell, &dist);
    BlendAimGridCell(grid, cell, &aimPoint);
}

// Poses the reach at the point of a climbable's curve nearest the player. The search starts at the
// length *curvePos along the curve, which is then set to the point found.
void PoseAimGridAtClimbable(Player* self, AimBlendGrid* grid, PathCurveObject* path, f32* curvePos)
{
    Vec4 local;
    Vec4 onCurve;
    Vec4 targetPoint;
    Vec4 aimPoint;
    AimGridCell* cell;
    f32 dist;
    TransformPointBetweenFrames(NULL, path->parent, &self->worldPos, &local);
    FIND_NEAREST_CURVE_POINT_NEAR_LENGTH(path->curve, &local, *curvePos, NULL, &onCurve, NULL, NULL, curvePos);
    TransformPointBetweenFrames(path->parent, self, &onCurve, &targetPoint);
    LimitPointToAimGrid(grid, &targetPoint, &aimPoint, &cell, &dist);
    BlendAimGridCell(grid, cell, &aimPoint);
}
