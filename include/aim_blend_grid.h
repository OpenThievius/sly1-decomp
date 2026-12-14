// SPDX-License-Identifier: CC0-1.0
// Role: the player's aim blend grid: pose records on a grid of points, blended into 24 weights for the aimed point (BlendCellCornerRecords), with a plane tree that limits the aim (FindNearestAcceptedPointOnSegment).
// Class 0x8B (descriptor g_aimBlendGridClass, 0x3F0 bytes), a child of the root: an object read from a
// level stream (LoadAimBlendGrid) that is made of a grid of positions, a list of points on it, and
// triangles linked to their neighbors; after loading (StartAimBlendGrid) it finds its
// objects, fills a table of 24 slots, and measures it. Written for this project from what
// the game's code does.
//
// The slots are 0x20 bytes each from 0xE4; the stream's 24 ids land in their last word
// (0xF0, stride 0x20), so the loader's own fields (0xA0..0xE0) end where the first slot starts.
#ifndef AIM_BLEND_GRID_H
#define AIM_BLEND_GRID_H

#include "base_object.h"
#include "animation.h"  // Animation, BlendAnimation

#include "shapes.h"   // Quad16
#include "collider.h"  // CollisionMesh

struct SlotObject;
typedef void (*SlotObjectFn)(SlotObject* n);
struct SlotObject { SlotObjectFn* vtbl; };

// A node of the grid's plane tree: the mesh face whose plane splits space, and the child nodes
// behind and in front of it (0 where that side ends in a leaf cell, AimPlaneEdge).
struct AimPlaneNode { MeshFace* face; AimPlaneNode* behind; AimPlaneNode* front; };
// The leaf cells a node's two sides end in, when they have no child node.
struct AimPlaneEdge { u8* behindCell; u8* frontCell; };
// A grid point's record: its id and its 24 slot weights (ComputeGridBlendWeights). The id is a
// stream byte per point LoadAimBlendGrid stores; never read.
struct GridRecord { s32 id; f32 weights[24]; };

// A track of an animation (Animation::tracks, 0x1C bytes each, trackCount of them) as
// FindEntryByObjectId gives it: the target's id, the position curve, whose first method moves a
// body (UpdateAgentGoal), and the rotation curve, whose flag at 0x18 SetBlendRotationsComposed sets.
struct PoseSource;
typedef void (*PoseSourceFn)(PoseSource* m, void* body, f32 x, f32 y, s32 z, void* out, s32 w);
// The sequence a mover holds at 0x10 (UpdateMuggshotBossState): a BlendSequence, the key ranges
// FindCyclicRangeIndex searches.
struct CyclicRanges {
    u8 pad00[0x04];
    s32 rangeCount;         // 0x04
    BlendKeyRange* ranges;  // 0x08
};
struct PoseSource {
    PoseSourceFn* vtbl;
    u8 pad04[0x10 - 0x04];
    CyclicRanges* ranges;   // 0x10: of a clip's mover (UpdateMuggshotBossState)
};
struct FlaggedSource { u8 pad[0x18]; s32 flag; }; // flag: BlendedRotationCurve::multiplyRotations (EvaluateBlendedRotationCurve reads it)
struct BlendSourceEntry {
    s32 key;                // 0x00: the object id FindEntryByObjectId matches
    PoseSource* mover;      // 0x04
    FlaggedSource* sub;     // 0x08
    u8 pad0C[0x1C - 0x0C];
};

// Samples the chain of objects from o up to top (not included) at time t and scale: the n
// positions, rotations, velocities and spins, each output optional (placed_object.cpp). The
// floats come after self: SampleScriptAnimation's argument moves need that order.
struct PlacedObject;
struct Vec4;
struct Mat3;
void SampleAnimationFrameChain(Animation* self, f32 t, f32 scale, PlacedObject* o, PlacedObject* top, s32 n, Vec4* pos, Mat3* rot,
                   Vec4* vel, Vec4* spin);

// How many pose slots an aim blend grid blends (AimBlendGrid::slots, a GridRecord's weights).
#define AIM_BLEND_SLOT_COUNT 24

struct GridBlendSlot {
    f32 weight;                 // 0x00: the slot's blend weight
    SlotObject* object;         // 0x04: the object named by the id
    u8 pad8[4];
    s32 id;                 // 0x0C: the id read from the stream
    u8 keyRanges[0x10];     // 0x10: the slot clip's two key ranges between its markers (FillBlendItemKeyRanges)
};

struct AimBlendGrid : BaseObject {
    s32 rootObjectId;       // 0x34: -1 at construction
    s32 sampledObjectId;    // 0x38: -1 at construction
    Collider* rootObject;   // 0x3C
    PlacedObject* sampledObject; // 0x40
    u8 pad44[0x48 - 0x44];
    s32 resolution;         // 0x48: grid size, read from the stream
    u8 pad4C[0x50 - 0x4C];
    s32 started;            // 0x50: 1 once StartAimBlendGrid has run; never read
    f32 blendX;             // 0x54
    f32 blendY;             // 0x58
    f32 blendZ;             // 0x5C
    f32 sampleTime;         // 0x60: the time StartAimBlendGrid sampled the blend at (ranges[1].start); never read
    u8 pad64[0x70 - 0x64];
    Quad16 blendPoint;      // 0x70
    s32 hasSecondVector;    // 0x80
    f32 secondBlendX;       // 0x84
    f32 secondBlendY;       // 0x88
    f32 secondBlendZ;       // 0x8C
    Quad16 originPoint;     // 0x90
    CollisionMesh mesh;     // 0xA0: the grid's points (vertCount, verts at 0xA8) and faces (0xB0), as read by ReadMeshFromStream
    GridRecord* pointRecords; // 0xC4: one per mesh point
    s32 cellCount;          // 0xC8
    u8* cells;              // 0xCC: cellCount records of 16 bytes
    s32 nodeCount;          // 0xD0
    s32 loadedNodeCount;    // 0xD4: nodeCount as loaded (LoadAimBlendGrid); never read
    AimPlaneNode* nodes;    // 0xD8
    AimPlaneEdge* leaves;   // 0xDC
    f32 fE0;                // 0xE0: the stream's last float (LoadAimBlendGrid); never read
    GridBlendSlot slots[24]; // 0xE4
    BlendAnimation* blendAnimation; // 0x3E4
    u8 pad3E8[0x3F0 - 0x3E8];
};

typedef char check_AimBlendGrid[sizeof(AimBlendGrid) == 0x3F0 ? 1 : -1];

void InitAimBlendGrid(AimBlendGrid* self);                  // class 0x8B's init method
// LoadAimBlendGrid (its load method) takes the level stream the source file declares.
void StartAimBlendGrid(AimBlendGrid* self);                 // class 0x8B's start method

#endif
