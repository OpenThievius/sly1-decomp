// SPDX-License-Identifier: CC0-1.0
// What the strip and outline builders read from the level stream and write for VU1 (placed_object_model.cpp),
// the bones of a skinned model, and the vertex batch's vertex as packed words.
#ifndef PLACED_MODEL_PARTS_H
#define PLACED_MODEL_PARTS_H

#include "common.h"
#include "placed_object.h"
#include "shapes.h"
#include "cursor_animator.h"
#include "model_part.h"
#include "functions/memory_set.h"

// A vertex as the vertex batch builds it (VertexBatch from x on; AddVertex appends it): the same
// 0x28 bytes as a BatchVertex (vertex_batch.h), held as words to be copied whole.
struct __attribute__((packed)) BatchVertexWords {
    u64 posXY;              // x and y (SetVertexPosition)
    u64 posZ;               // z, then an unused word
    u64 unused10;
    u64 colorTexU;          // the color (SetVertexColor), then texture u (SetVertexTexCoord)
    s32 texV;               // texture v
    s32 value;
    BatchVertexWords() {}
};
struct CopiedGifTags { u32 w[8]; };
struct ByteSpan { u8 b[1]; };

// A texture coordinate of a strip.
struct MeshUv {
    f32 u;
    f32 v;
};

// A vertex of a strip: where its position, normal, texture coordinates and tint are in the strip's lists.
struct VertexRefs {
    u8 pos;
    u8 nrm;                 // VERTEX_REF_NONE for none
    u8 uv;                  // VERTEX_REF_NONE for none
    u8 flags;               // the tint's index (VERTEX_REF_TINT_MASK), and the strip-start bit
};
// VertexRefs::nrm and uv: the vertex has none.
#define VERTEX_REF_NONE 0xFF
// VertexRefs::flags: the low bits index the strip's tints, all set meaning no tint (the mesh
// color alone); the top bit, read by shifting, starts a new strip (the vertex is not drawn).
#define VERTEX_REF_TINT_MASK 0x7F
#define VERTEX_REF_NO_TINT 0x7F
#define VERTEX_REF_STRIP_START_SHIFT 7

// A morph target of a strip or an outline: for each vertex, the index of its position and of its
// normal among the morph positions and normals (an outline has no normals).
struct MorphTargetIndices {
    u16* pos;
    u16* nrm;
};

// The header the group programs read in a batch buffer (VERTEX_PACKET_HEADER_ADDR): where each block of the
// strip is, in quadwords from TOP. Written into the strip's first packet (ModelStrip::unpack).
struct StripUnpackHeader {
    u16 arrayOffset;        // the interleaved vertex arrays
    u16 arraysEnd;
    u16 boneMatrices;       // a skinned strip's, four quadwords each
    u16 weights;            // a quadword of bone weights a vertex; else the morph weights, or an oscillator frame's vertex terms
    u16 frameOffsets[3];    // the GIF data of the mesh's texture passes
    u16 vertexScratch;      // a quadword a vertex: the morph deltas being added, then the light accumulators
    u16 arrayStride;        // the quadwords of a vertex (VERTEX_PACKET_UNLIT_STRIDE, _LIT_STRIDE)
    u16 litScale;           // ModelStrip::litScale scaled from 0..255 to 0..0x7FA6
    u16 reserved[2];
};
typedef char check_StripUnpackHeader[sizeof(StripUnpackHeader) == 0x18 ? 1 : -1];

// The same for an outline (OUTLINE_VU_HEADER_ADDR, alternate.vsm; ModelOutline::unpack).
struct OutlineUnpackHeader {
    u16 vertices;           // a quadword a vertex
    u16 verticesEnd;
    u16 edges;              // a quadword an edge: the indices of its two ends and of its faces' far corners
    u16 edgesEnd;
    u16 boneMatrices;
    u16 weights;            // the bone weights, or the morph weights
    u16 morphDeltas;
    u16 reserved;
};
typedef char check_OutlineUnpackHeader[sizeof(OutlineUnpackHeader) == 0x10 ? 1 : -1];

// A bone of a skinned model (PlacedObjectModel::bones, 0x90 bytes): the object that moves it
// (BindModelBones) and the matrix that takes a vertex from the model's rest pose to where the bone has it
// (UpdateModelBoneMatrices).
struct ModelBone {
    PlacedObject* object;
    Mat4A bindMatrix;       // from the model's space at rest to the bone's
    Mat4A skinMatrix;       // the bone's frame in the model's space, times bindMatrix
};
typedef char check_ModelBone[sizeof(ModelBone) == 0x90 ? 1 : -1];

// Four normals by coordinate, as the light programs take them.
struct NormalGroup {
    f32 x[4];
    f32 y[4];
    f32 z[4];
    f32 w[4];               // zero
};

#endif
