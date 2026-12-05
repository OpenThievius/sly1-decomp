// SPDX-License-Identifier: CC0-1.0
// The 0x30-byte hit CollectMeshHits gives (collider_contact.cpp's MeshHitEntry), as the camera's push-out
// and the player's probe read it: the normal at 0x10 and the depth at 0x20.
#ifndef MESH_HIT_SAMPLE_H
#define MESH_HIT_SAMPLE_H

#include "common.h"
#include "placed_object.h"

struct MeshHitSample {
    u8 pad00[0x10];
    Vec4 normal;            // 0x10
    f32 depth;              // 0x20: how deep the hit is (ComputeCameraHitClearance ramps from it)
    u8 pad24[0x30 - 0x24];
};

#endif
