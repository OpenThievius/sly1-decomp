// SPDX-License-Identifier: CC0-1.0
// The 0x1850-byte builder DrawTrailRibbon (trail_ribbon.cpp) keeps on its stack and hands to
// InitVertexBatch, DestroyVertexBatch, SetVertexBatchTransform, SelectVertexBatchLights, SetVertexBatchMode, FlushVertexBatch,
// SetVertexPosition, SetVertexColor, SetVertexTexCoord and AddVertex (game_progress.cpp). Written for this
// project from what the game's code does. Only a few of its
// words are known; the frame gives the size, no code checks it.
#ifndef VERTEX_BATCH_H
#define VERTEX_BATCH_H

#include "shapes.h"

struct AnimRecord;     // cursor_animator.h
struct Light;

// A vertex of the batch's vertex area (0x28 bytes), as BuildUnlitVertexPacket and
// BuildLitVertexPacket read it; AddVertex copies one whole as BatchVertexWords
// (placed_model_parts.h). The unlit packet does not read the normal.
struct BatchVertex {
    Vec3 pos;               // 0x00
    f32 nx, ny, nz;         // 0x0C: the normal (BuildLitVertexPacket)
    u8 color[4];            // 0x18: times the record's rangeColor
    f32 u, v;               // 0x1C: texture coordinates
    s32 flag;               // 0x24: AddVertex's flag; nonzero puts 0x8000 over the fog base in the position's w
};

// The camera's four fog terms (Camera::fogTerms, ComputeCameraFogTerms' result for strength 1) as
// InitVertexBatch copies them in: sixteen bytes, moved as bytes.
struct FogTermBytes { u8 b[16]; };

struct VertexBatch {
    u8 transform[0x40];     // 0x00: the transform SetVertexBatchTransform builds
    u8 rigidInverse[0x40];  // 0x40: its rigid inverse
    union {
        FogTermBytes fogTerms; // 0x80: a copy of the camera's fog terms (+0x208)
        f32 fogBase;        // 0x80: the first term, which the packet builders add 0x7000 or 0x8000 to in each
                            // position's w (as ModelPart::fogTerms[0])
    };
    f32 alphaScale;         // 0x90: what the VU programs multiply each vertex's alpha by (TOP+9.x); 1.0 at set-up
    s32 lightingMode;       // 0x94: the header's lighting mode (PartHeaderBatch::mode): -1 unlit, 4 lights
                            // collected for the sphere (SelectVertexBatchLights)
    s32 cullBackfaces;      // 0x98: TOP+9.z: 1 drops the triangles facing away (B_CullBackface);
                            // InitVertexBatch sets it, DrawTrailRibbon clears it
    s32 strongestLight;     // 0x9C: what CollectLightsForSphere gives: the highest LightShape among the lights
    u8 reserved[0xAC - 0xA0];
    f32 worldValue;         // 0xAC: 1.0 at set-up; where a model part's header has the world's value
                            // (World::value, PartHeaderBatch::w.worldValue)
    s32 flaggedLightCount;  // 0xB0: how many of `lights` are static (LIGHT_GROUP_STATIC)
    s32 lightCount;         // 0xB4
    Light* lights[16];      // 0xB8: the lights CollectLightsForSphere gives; BuildLitVertexPacket sends their packets
    AnimRecord* record;     // 0xF8: the record the batch draws with (SetVertexBatchMode), its kind picking the
                            // packet (FlushVertexBatch); 0 for none
    f32 x;                  // 0xFC: SetVertexPosition
    f32 y;                  // 0x100
    f32 z;                  // 0x104
    f32 nx, ny, nz;         // 0x108: the normal of the vertex being built, which nothing sets
    U32P color;             // 0x114: the color of the vertices that follow (SetVertexColor)
    U64P texCoord;          // 0x118: SetVertexTexCoord (ldl/ldr; the pair of floats the caller copies in)
    s32 flag;               // 0x120: the flag of the vertex being built (AddVertex)
    s32 vertexCount;        // 0x124: the vertices in the area below
    union {
        u8 vertices[0x1850 - 0x128]; // 0x128: the vertex area (0x1720 bytes) ResetVertexBatch clears
        BatchVertex vertex[0x94]; // 0x128: the vertices AddVertex has added
    };
};

#endif
