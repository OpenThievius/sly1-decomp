// SPDX-License-Identifier: CC0-1.0
// Role: a volume of face meshes (ReadMeshTables) whose uniform scale eases toward a target (UpdateScalingVolume); it draws with that scale and tests whether a point is inside its face tree (IsPointInsideObjectFaces).
// Class 0x60 (descriptor 0x300 bytes, parent 0x02), an object with a three-float value at
// +0x2E0 and two floats after it that its update and draw methods read. Written for this
// project from what retail's code does (matching/config/us/classes.tsv).
//
// Fields follow the parent's and end at the size the descriptor gives; the pads keep every
// field at its retail offset.
#ifndef SCALING_VOLUME_H
#define SCALING_VOLUME_H

#include "placed_object.h"
struct BufferedStream;
struct FaceTreePlane;  // collider.h
struct ScalingVolume;

struct ScalingVolume : PlacedObject {
    s32 pointCount;         // 0x2D0: written by ReadMeshTables (the load method): the point count,
    FaceTreePlane* points;  // 0x2D4: the planes (ReadMeshTables), which no code reads but through the links,
    s32 linkCount;          // 0x2D8: the link count
    FaceTreeNode* links;    // 0x2DC: and the links (the face tree IsPointInsideFaceTree walks)
    f32 v[3];               // 0x2E0: 1.0, 0.2, 0.1 at setup
    f32 currentScale;       // 0x2EC: 1.0 at setup; read by the update and draw methods
    f32 targetScale;        // 0x2F0: 1.0 at setup; read by the update method
    u8 pad2F4[0x300 - 0x2F4];
};

typedef char check_ScalingVolume[sizeof(ScalingVolume) == 0x300 ? 1 : -1];

void InitScalingVolume(ScalingVolume* self);                       // init
void LoadScalingVolume(ScalingVolume* self, BufferedStream* stream); // load
void UpdateScalingVolume(ScalingVolume* self, f32 dt);             // update
void DrawScalingVolume(ScalingVolume* self, void* camera, void* transform); // draw

#endif
