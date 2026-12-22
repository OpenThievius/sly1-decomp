// SPDX-License-Identifier: CC0-1.0
// VertexBatch: draws triangles the code gives vertex by vertex, as the trail ribbons do
// (DrawTrailRibbon). A caller sets the transform, the record to draw with and the lights, then for
// each vertex the position, color and texture coordinates before AddVertex; FlushVertexBatch sends
// what has been added (game_progress.cpp).
#ifndef VERTEX_BATCH_H
#define VERTEX_BATCH_H

#include "shapes.h"
#include "point2.h"

struct Material;      // cursor_animator.h
struct Light;

// A vertex as the packet builders read it.
struct BatchVertex {
    Vec3 pos;
    f32 nx, ny, nz;         // the normal, read by the lit packet alone
    u8 color[4];            // times the record's color
    f32 u, v;               // texture coordinates
    s32 flag;               // nonzero starts a new strip

    BatchVertex() {}
};

// The camera's four fog terms (Camera::fogTerms), moved as bytes.
struct FogTermBytes { u8 b[16]; };

// How a draw is lit (PartHeaderBatch::mode, VertexBatch::lightingMode), which g_startLightingProgram
// starts by.
enum LightingMode {
    LIGHTING_MODE_UNLIT = -1,               // no lights
    LIGHTING_MODE_CACHED = 0,               // the strip's cached lit colors, and no dynamic light reaches it
    LIGHTING_MODE_CACHED_AND_DYNAMIC = 1,   // the cached colors, with the dynamic lights added over them
    LIGHTING_MODE_COLLECTED = 2,            // the lights collected afresh, with no cache to keep
    LIGHTING_MODE_RECOLLECTED = 3,          // the cache is stale: collected again, with the static lights' colors
                                            // captured into it
    LIGHTING_MODE_GROUPED = 4,              // collected for the sphere and applied to four normals at a time (a
                                            // skinned part, a portrait window's speaker, a vertex batch)
};

#define VERTEX_BATCH_LIGHT_CAPACITY 16
#define VERTEX_BATCH_VERTEX_CAPACITY 148

struct VertexBatch {
    // The header the VU programs read, sent as it is.
    Mat4A transform;
    Mat4A rigidInverse;     // the transform's inverse
    union {
        FogTermBytes fogTerms;
        f32 fogBase;        // the first term, which the packet builders add the strip flags to in each position's w
    };
    f32 alphaScale;         // multiplies each vertex's alpha; 1.0 at set-up
    s32 lightingMode;       // LIGHTING_MODE_UNLIT, or _GROUPED once lights are selected
    s32 cullBackfaces;      // 1 drops the triangles facing away; set at set-up
    s32 brightestTone;      // the brightest LightTone among the lights
    u8 reserved[12];
    f32 worldBrightness;    // multiplies each vertex's color (World::brightness for a model part); 1.0 at set-up
    // The EE's own part.
    s32 staticLightCount;
    s32 lightCount;
    Light* lights[VERTEX_BATCH_LIGHT_CAPACITY];
    Material* record;     // the record the batch draws with, or 0
    f32 x;                  // the position, normal, color and texture coordinates of the next vertex
    f32 y;
    f32 z;
    f32 nx, ny, nz;
    Rgba color;
    Point2 texCoord;
    s32 flag;
    s32 vertexCount;
    BatchVertex vertex[VERTEX_BATCH_VERTEX_CAPACITY];

    VertexBatch();
    ~VertexBatch();
};

#endif
