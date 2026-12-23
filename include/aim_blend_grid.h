// SPDX-License-Identifier: CC0-1.0
// The aim blend grid (AimBlendGrid): the poses of Sly reaching out with his cane, by where the cane's
// tip ends up. The level data gives the tip's position for the blends at a grid of points
// (left to right, low to high, and four levels), cells of four neighboring points, and a plane tree
// that finds the cell a point is in. Aiming at a point first limits it to the grid (LimitPointToAimGrid)
// and then blends the poses of its cell's corners (BlendAimGridCell).
#ifndef AIM_BLEND_GRID_H
#define AIM_BLEND_GRID_H

#include "base_object.h"
#include "animation.h"  // Animation, BlendAnimation

#include "collider.h"  // CollisionMesh

struct PlacedObject;
struct Vec4;
struct Mat3;

// Samples where an animation played at a speed puts the object at time t, in top's frame, and as many of its
// parents below top as depthCount asks for: their positions, rotations, velocities and spins, each output
// optional (animation.cpp).
void SampleAnimationFrameChain(Animation* self, f32 t, f32 speed, PlacedObject* object, PlacedObject* top, s32 depthCount,
                               Vec4* pos, Mat3* rot, Vec4* vel, Vec4* spin);

// A cell of the grid, a tetrahedron: its corners' indices among the grid's points.
#define AIM_GRID_CELL_CORNER_COUNT 4
struct AimGridCell { s32 corner[AIM_GRID_CELL_CORNER_COUNT]; };

// A node of the grid's plane tree: the mesh face whose plane splits space, and the child nodes
// behind and in front of it (0 where that side ends in a cell or outside the grid, AimPlaneLeaves).
struct AimPlaneNode { MeshFace* face; AimPlaneNode* behind; AimPlaneNode* front; };
// The cells a node's two sides end in where they have no child node; 0 outside the grid.
struct AimPlaneLeaves { AimGridCell* behindCell; AimGridCell* frontCell; };

// The poses a grid blends: left, middle and right, by low and high, by the four levels.
#define AIM_GRID_SLOT_COUNT 24

// The weights of the poses at a grid point.
struct AimGridPointWeights {
    s32 id;                 // unused
    f32 weights[AIM_GRID_SLOT_COUNT];
};

// One of the poses (an item of the grid's combined blend).
struct AimGridSlot {
    f32 weight;             // its weight in the blend
    Animation* clip;
    u8 reserved[4];
    s32 id;                 // the clip's id
    BlendKeyRange keyRanges[2]; // the clip's ranges between its markers (FillBlendItemKeyRanges)
};

struct AimBlendGrid : BaseObject {
    s32 rootObjectId;       // -1 by default
    s32 aimedObjectId;      // -1 by default
    Collider* rootObject;   // the object the poses animate (Sly), whose frame the grid is in
    PlacedObject* aimedObject; // the part of it whose position the points give (the cane's tip)
    s32 unusedWordProperty; // unused
    s32 resolution;         // the steps from one pose to the next along each axis
    s32 attackMask;         // unused: the AttackKind it serves (the cane in every level)
    s32 started;            // unused: set once started
    f32 restCoordX;         // the grid coordinate of restPoint
    f32 restCoordY;
    f32 restCoordZ;
    f32 unusedSampleTime;   // unused: the time restPoint and originPoint were sampled at
    Vec4 restPoint;         // where the aimed object is there; aimed at when no point toward the target is in the grid
    s32 hasOriginCoord;     // set, originPoint has a coordinate of its own
    f32 originCoordX;
    f32 originCoordY;
    f32 originCoordZ;
    Vec4 originPoint;       // the point inside the grid that points outside are drawn back toward
    CollisionMesh mesh;     // the grid's points (verts) and the faces of its cells
    AimGridPointWeights* pointWeights; // one per point of mesh
    s32 cellCount;
    AimGridCell* cells;
    s32 nodeCount;
    s32 unusedNodeCount;    // unused: a copy of nodeCount
    AimPlaneNode* nodes;    // the plane tree, its root first
    AimPlaneLeaves* leaves; // one per node
    f32 unusedFloat;        // unused: the last float of the grid's data
    AimGridSlot slots[AIM_GRID_SLOT_COUNT];
    BlendAnimation* blendAnimation; // the poses combined
};

typedef char check_AimBlendGrid[sizeof(AimBlendGrid) == 0x3F0 ? 1 : -1];

#endif
