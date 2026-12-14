// SPDX-License-Identifier: CC0-1.0
// Class 0x60 (descriptor 0x300 bytes, parent 0x02): a flashlight guard's beam. Only the
// flashlight guard (class 0x09, switched_collider.h) uses the class: it takes the one of its group
// whose id is its beamId, aims it (AimFlashlightBeam), sets its target scale by its alert state,
// and sees what lies inside the beam's face tree (IsPointInsideObjectFaces). The beam is a volume
// of face meshes (ReadMeshTables) whose uniform scale eases toward that target
// (UpdateFlashlightBeam), drawn with that scale. Written for this project from what the game's
// code does.
//
// Fields follow the parent's and end at the size the descriptor gives; the pads keep every
// field at its offset.
#ifndef FLASHLIGHT_BEAM_H
#define FLASHLIGHT_BEAM_H

#include "placed_object.h"
struct BufferedStream;
struct FaceTreePlane;  // collider.h
struct FlashlightBeam;

struct FlashlightBeam : PlacedObject {
    s32 pointCount;         // 0x2D0: written by ReadMeshTables (the load method): the point count,
    FaceTreePlane* points;  // 0x2D4: the planes (ReadMeshTables), which no code reads but through the links,
    s32 linkCount;          // 0x2D8: the link count
    FaceTreeNode* links;    // 0x2DC: and the links (the face tree IsPointInsideFaceTree walks)
    f32 v[3];               // 0x2E0: 1.0, 0.2, 0.1 at setup
    f32 currentScale;       // 0x2EC: 1.0 at setup; read by the update and draw methods
    f32 targetScale;        // 0x2F0: 1.0 at setup; read by the update method
    u8 pad2F4[0x300 - 0x2F4];
};

typedef char check_FlashlightBeam[sizeof(FlashlightBeam) == 0x300 ? 1 : -1];

void InitFlashlightBeam(FlashlightBeam* self);                       // init
void LoadFlashlightBeam(FlashlightBeam* self, BufferedStream* stream); // load
void UpdateFlashlightBeam(FlashlightBeam* self, f32 dt);             // update
void DrawFlashlightBeam(FlashlightBeam* self, void* camera, void* transform); // draw

#endif
