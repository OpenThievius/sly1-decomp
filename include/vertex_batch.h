// SPDX-License-Identifier: CC0-1.0
// The 0x1850-byte builder DrawTrailRibbon (trail_ribbon.cpp) keeps on its stack and hands to
// InitVertexBatch, DestroyVertexBatch, SetVertexBatchTransform, SelectVertexBatchLights, SetVertexBatchMode, FlushVertexBatch,
// SetVertexPosition, SetVertexColor, SetVertexTexCoord and AddVertex (game_progress.cpp). Written for this
// project from what retail's code does (matching/build/swarm/st3/groups.tsv, g4664). Only a few of its
// words are known; the frame gives the size, no code checks it.
#ifndef VERTEX_BATCH_H
#define VERTEX_BATCH_H

#include "shapes.h"

struct LightObject;

// The camera's four fog terms (Camera::fogTerms, ComputeCameraFogTerms' result for strength 1) as
// InitVertexBatch copies them in: sixteen bytes, moved as bytes.
struct FogTermBytes { u8 b[16]; };

struct VertexBatch {
    u8 pad000[0x40];        // 0x00: the transform SetVertexBatchTransform builds
    u8 rigidInverse[0x40];  // 0x40: its rigid inverse
    FogTermBytes fogTerms;  // 0x80: a copy of the camera's fog terms (+0x208)
    f32 alphaScale;         // 0x90: what the VU programs multiply each vertex's alpha by (TOP+9.x); 1.0 at set-up
    s32 lightingMode;       // 0x94: the header's lighting mode (PartHeaderBatch::mode): -1 unlit, 4 lights
                            // collected for the sphere (SelectVertexBatchLights)
    s32 cullBackfaces;      // 0x98: TOP+9.z: 1 drops the triangles facing away (B_CullBackface);
                            // InitVertexBatch sets it, DrawTrailRibbon clears it
    s32 strongestLight;     // 0x9C: what CollectLightsForSphere gives
    u8 pad0A0[0xAC - 0xA0];
    f32 worldValue;         // 0xAC: 1.0 at set-up; where a model part's header has the world's value
                            // (World::value, PartHeaderBatch::w.worldValue)
    s32 flaggedLightCount;  // 0xB0
    s32 lightCount;         // 0xB4
    LightObject* lights[16]; // 0xB8: the lights CollectLightsForSphere gives
    u8* mode;               // 0xF8: the batch's mode (SetVertexBatchMode); 0 for none
    f32 x;                  // 0xFC: SetVertexPosition
    f32 y;                  // 0x100
    f32 z;                  // 0x104
    u8 pad108[0x114 - 0x108];
    U32P color;             // 0x114: the color of the vertices that follow (SetVertexColor)
    U64P texCoord;          // 0x118: SetVertexTexCoord (ldl/ldr; the pair of floats the caller copies in)
    u8 pad120[0x124 - 0x120];
    s32 vertexCount;        // 0x124: the vertices in the area below
    u8 vertices[0x1850 - 0x128]; // 0x128: the vertex area (0x1720 bytes) ResetVertexBatch clears
};

#endif
