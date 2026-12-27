// SPDX-License-Identifier: CC0-1.0
// The vertex batch: triangle strips built a vertex at a time (AddVertex) and sent to VU1 by the
// hundred (FlushVertexBatch), for what has no model, such as a trail's ribbon.
#ifndef VERTEX_BATCH_H
#define VERTEX_BATCH_H

#include "shapes.h"
#include "point2.h"

struct Material;      // material.h
struct Light;

struct BatchVertex {
    Vec3 pos;
    Vec3 normal;            // of a lit batch only, and nothing sets it
    Rgba color;             // times the material's color
    Point2 texCoord;
    s32 noDraw;             // nonzero: no triangle ends at it, as at the first two of a new strip

    BatchVertex() {}
};

// The camera's four fog terms (Camera::fogTerms).
struct FogTermBytes { u8 b[16]; };

// How a draw is lit (PartBatchHeader::lightingMode, VertexBatch::lightingMode), which g_startLightingProgram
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
    Mat4A transform;
    Mat4A rigidInverse;     // of the transform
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
    s32 staticLightCount;
    s32 lightCount;
    Light* lights[VERTEX_BATCH_LIGHT_CAPACITY];
    Material* material;     // what the batch is drawn with
    BatchVertex current;    // the vertex being built
    s32 vertexCount;
    BatchVertex vertex[VERTEX_BATCH_VERTEX_CAPACITY];

    VertexBatch();
    ~VertexBatch();
};

#endif
