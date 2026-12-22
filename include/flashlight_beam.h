// SPDX-License-Identifier: CC0-1.0
// FlashlightBeam: the beam of a flashlight guard, a volume of planes he sees Sly inside of
// (IsPointInsideObjectFaces). The guard (flashlight_guard.cpp) finds his beam by id, aims it
// (AimFlashlightBeam) and sets its target scale by his alert state; it is drawn at a uniform scale
// that eases toward that target (UpdateFlashlightBeam).
#ifndef FLASHLIGHT_BEAM_H
#define FLASHLIGHT_BEAM_H

#include "placed_object.h"
#include "ramp_profile.h"

struct FaceTreePlane;       // collider.h
struct FaceTreeNode;        // collider.h

struct FlashlightBeam : PlacedObject {
    s32 planeCount;
    FaceTreePlane* planes;  // the volume's planes, which the tree's nodes point to
    s32 nodeCount;
    FaceTreeNode* nodes;    // the face tree over them
    RampProfileHead scaleRamp; // eases currentScale to targetScale; 1.0, 0.2, 0.1 at set-up
    f32 currentScale;       // 1.0 at set-up
    f32 targetScale;        // 1.0 at set-up
    u8 reserved[12];
};

typedef char check_FlashlightBeam[sizeof(FlashlightBeam) == 0x300 ? 1 : -1];

#endif
