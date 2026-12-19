// SPDX-License-Identifier: CC0-1.0
// The 0x1850-byte builder DrawTrailRibbon (trail_ribbon.cpp) keeps on its stack and hands to
// SetVertexBatchTransform, SelectVertexBatchLights,
// SetVertexBatchMode, FlushVertexBatch, SetVertexPosition, SetVertexColor, SetVertexTexCoord and
// AddVertex (game_progress.cpp). Only a few of its words are known; the frame gives the size, no
// code checks it.
#ifndef VERTEX_BATCH_H
#define VERTEX_BATCH_H

#include "shapes.h"
#include "point2.h"

struct AnimRecord;     // cursor_animator.h
struct Light;

// A vertex of the batch's vertex area (0x28 bytes), as BuildUnlitVertexPacket and
// BuildLitVertexPacket read it; AddVertex copies one whole as BatchVertexWords
// (placed_model_parts.h). The unlit packet does not read the normal.
struct BatchVertex {
    Vec3 pos;
    f32 nx, ny, nz;         // the normal (BuildLitVertexPacket)
    u8 color[4];            // times the record's color
    f32 u, v;               // texture coordinates
    s32 flag;               // AddVertex's flag; nonzero puts 0x8000 over the fog base in the position's w

    BatchVertex() {}
};

// The camera's four fog terms (Camera::fogTerms, ComputeCameraFogTerms' result for strength 1) as
// the batch's constructor copies them in: sixteen bytes, moved as bytes.
struct FogTermBytes { u8 b[16]; };

// The lighting mode of a draw's header (PartHeaderBatch::mode, VertexBatch::lightingMode, TOP+9.y),
// which DrawModelPart picks from the part and its light cache and g_litBatchProgram starts by.
enum LightingMode {
    LIGHTING_MODE_UNLIT = -1,               // no lights
    LIGHTING_MODE_CACHED = 0,               // the strip's cached lit colors, and no dynamic light reaches it
    LIGHTING_MODE_CACHED_AND_DYNAMIC = 1,   // the cached colors, with the dynamic lights added over them
    LIGHTING_MODE_COLLECTED = 2,            // the lights collected afresh, with no cache to keep
    LIGHTING_MODE_RECOLLECTED = 3,          // the cache is stale: the lights collected again and the static ones' colors captured into it
    LIGHTING_MODE_GROUPED = 4,              // the lights collected for the sphere, applied to four normals at a time (a skinned part, a portrait arc's speaker, a vertex batch)
};

#define VERTEX_BATCH_LIGHT_CAPACITY 16      // VertexBatch::lights
#define VERTEX_BATCH_VERTEX_CAPACITY 148    // VertexBatch::vertex

struct VertexBatch {
    Mat4A transform;        // the transform SetVertexBatchTransform builds
    Mat4A rigidInverse;     // its rigid inverse
    union {
        FogTermBytes fogTerms; // a copy of the camera's fog terms (Camera::fogTerms)
        f32 fogBase;        // the first term, which the packet builders add 0x7000 or 0x8000 to in each
                            // position's w (as ModelPart::fogTerms[0])
    };
    f32 alphaScale;         // what the VU programs multiply each vertex's alpha by (TOP+9.x); 1.0 at set-up
    s32 lightingMode;       // the header's LightingMode: UNLIT, or GROUPED with lights
                            // collected for the sphere (SelectVertexBatchLights)
    s32 cullBackfaces;      // TOP+9.z: 1 drops the triangles facing away (B_CullBackface);
                            // the constructor sets it, DrawTrailRibbon clears it
    s32 strongestLight;     // what CollectLightsForSphere gives: the highest LightShape among the lights
    u8 reserved[12];
    f32 worldValue;         // 1.0 at set-up; where a model part's header has the world's value
                            // (World::value, PartHeaderBatch::w.worldValue)
    s32 flaggedLightCount;  // how many of `lights` are static (LIGHT_GROUP_STATIC)
    s32 lightCount;
    Light* lights[VERTEX_BATCH_LIGHT_CAPACITY]; // the lights CollectLightsForSphere gives; BuildLitVertexPacket sends their packets
    AnimRecord* record;     // the record the batch draws with (SetVertexBatchMode), its kind picking the
                            // packet (FlushVertexBatch); 0 for none
    f32 x;                  // SetVertexPosition
    f32 y;
    f32 z;
    f32 nx, ny, nz;         // the normal of the vertex being built, which nothing sets
    Rgba color;             // the color of the vertices that follow (SetVertexColor)
    Point2 texCoord;        // the texture coordinates (u, v) of the vertex being built (SetVertexTexCoord)
    s32 flag;               // the flag of the vertex being built (AddVertex)
    s32 vertexCount;        // the vertices in the area below
    BatchVertex vertex[VERTEX_BATCH_VERTEX_CAPACITY];  // the vertices AddVertex has added; ResetVertexBatch clears them all

    VertexBatch();
    ~VertexBatch();
};

#endif
