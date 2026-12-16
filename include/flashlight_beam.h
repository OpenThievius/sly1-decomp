// SPDX-License-Identifier: CC0-1.0
// CLASS_FLASHLIGHT_BEAM (descriptor 0x300 bytes, parent PlacedObject): a flashlight guard's beam.
// Only the flashlight guard (switched_collider.h) uses the class: it takes the one of its group
// whose id is its beamId, aims it (AimFlashlightBeam), sets its target scale by its alert state,
// and sees what lies inside the beam's face tree (IsPointInsideObjectFaces). The beam is a volume
// of face meshes (ReadMeshTables) whose uniform scale eases toward that target
// (UpdateFlashlightBeam), drawn with that scale.
//
// Fields follow the parent's and end at the size the descriptor gives; the pads keep every
// field at its offset.
#ifndef FLASHLIGHT_BEAM_H
#define FLASHLIGHT_BEAM_H

#include "placed_object.h"
#include "ramp_profile.h"
struct BufferedStream;
struct FaceTreePlane;  // collider.h
struct FlashlightBeam;

struct FlashlightBeam : PlacedObject {
    s32 pointCount;         // written by ReadMeshTables (the load method): the point count,
    FaceTreePlane* points;  // the planes (ReadMeshTables), which no code reads but through the links,
    s32 linkCount;          // the link count
    FaceTreeNode* links;    // and the links (the face tree IsPointInsideFaceTree walks)
    RampProfileHead scaleRamp; // the ramp currentScale eases to targetScale by: 1.0, 0.2, 0.1 at setup
    f32 currentScale;       // 1.0 at setup; read by the update and draw methods
    f32 targetScale;        // 1.0 at setup; read by the update method
    u8 reserved[12];
};

typedef char check_FlashlightBeam[sizeof(FlashlightBeam) == 0x300 ? 1 : -1];

#endif
