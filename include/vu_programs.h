// SPDX-License-Identifier: CC0-1.0
// The labels of the VU section: the two VU1 programs, one for meshes (group_main.vsm, group_finish.vsm) and one for
// particles and outlines (particle_outline.vsm), their entry points, the DMA chains that upload them (section.vsm), and
// the layout of the batches the mesh program reads.
#ifndef VU_PROGRAMS_H
#define VU_PROGRAMS_H

#include "common.h"
#include "shapes.h"

// particle_outline.vsm
extern u8 g_outlineEdgeProgram[];
extern u8 g_outlineEndProgram[];
extern u8 g_outlineHeaderCopyProgram[];
extern u8 g_outlineMorphProgram[];
extern u8 g_outlineTransformProgram[];
extern u8 g_plainParticleProgram[];
extern u8 g_spinningParticleProgram[];
extern u8 g_stretchedParticleProgram[];

// group_finish.vsm
extern u8 g_litBatchFinishProgram[];
extern u8 g_litBatchLightLayersProgram[];
extern u8 g_textureProjectorProgram[];
extern u8 g_unlitBatchFinishProgram[];
extern u8 g_unlitFourPassBatchFinishProgram[];

// group_main.vsm
extern u8 g_batchHeaderCopyProgram[];
extern u8 g_directionalLightProgram[];
extern u8 g_texCoordOscillationProgram[];
extern u8 g_batchTransformProgram[];
extern u8 g_startLightingProgram[];
extern u8 g_finishLightingProgram[];
extern u8 g_litBatchProjectProgram[];
extern u8 g_litPositionOscillationProgram[];
extern u8 g_litSkinWeightProgram[];
extern u8 g_texCoordOffsetProgram[];
extern u8 g_normalizeNormalsProgram[];
extern u8 g_normalMorphProgram[];
extern u8 g_pointLightProgram[];
extern u8 g_positionMorphProgram[];
extern u8 g_skinWeightProgram[];
extern u8 g_spotLightProgram[];
extern u8 g_unlitBatchProjectProgram[];
extern u8 g_unlitPositionOscillationProgram[];
extern u8 g_unlitFourPassBatchProjectProgram[];

// section.vsm
extern u8 g_particleOutlineMicroprogram[];
extern u8 g_particleOutlineMicroprogramEnd[];
extern u8 g_meshMicroprogram[];
extern u8 g_meshMicroprogramEnd[];
extern u8 g_vu0ProgramChain[];
extern u8 g_vu1ProgramChain[];

// What is at a fixed place in VU1's data memory (quadword addresses, docs/VU_MICROCODE.md).
enum Vu1Address {
    VU1_PROJECTION_SCALE = 0x00,
    VU1_PROJECTION_OFFSET = 0x01,
    VU1_LIGHTING_PARAMS = 0x03,
    VU1_VIEW_PROJECTION = 0x04,
    VU1_INVERSE_VIEW_PROJECTION = 0x08,
    VU1_CLIP_GIF_TAG = 0x0C,       // of the clipped polygons
};

// The two VU1 buffers batches go in by turns, at the quadword addresses BASE takes. The other buffer's base is
// VU1_BUFFER_BASE_SUM less the current one's.
#define VU1_BUFFER_COUNT 2
#define VU1_BUFFER_FIRST_BASE 0x28
#define VU1_BUFFER_BASE_SUM 0x23C
#define VU1_BUFFER_SECOND_BASE (VU1_BUFFER_BASE_SUM - VU1_BUFFER_FIRST_BASE)

// Where the mesh program reads a batch in its buffer (quadword addresses relative to TOP, docs/VU_MICROCODE.md): the
// header (StripUnpackHeader), one pass's parameters, and the vertices.
#define VERTEX_PACKET_HEADER_ADDR 0xB
#define VERTEX_PACKET_PASS_PARAMS_ADDR 0x16
#define VERTEX_PACKET_ARRAYS_ADDR 0x24
// How many quadwords a vertex has, and what is in each. The texture coordinates of a lit one take the place of its normal
// once it is lit; its third quadword is light the programs work out, or a strip's cached light.
#define VERTEX_PACKET_UNLIT_STRIDE 3
#define VERTEX_PACKET_LIT_STRIDE 4

enum UnlitVertexQuad {
    UNLIT_VERTEX_TEX_COORD = 0,
    UNLIT_VERTEX_COLOR = 1,
    UNLIT_VERTEX_POSITION = 2,
};

enum LitVertexQuad {
    LIT_VERTEX_NORMAL = 0,
    LIT_VERTEX_TEX_COORD = 0,
    LIT_VERTEX_COLOR = 1,
    LIT_VERTEX_LIGHT = 2,
    LIT_VERTEX_POSITION = 3,
};

// A vertex's position or normal as the packets hold it. w is a position's fog term with the strip bit (VERTEX_W_DRAWN), and
// a normal's vertex color brightness.
struct VifPoint {
    Vec3 v;
    f32 w;
};

// What a vertex position's w adds to the fog term's base: the GS's XYZF2 takes the low bits as fog, and
// bit 15 keeps the vertex from closing a triangle (the first two of a strip).
#define VERTEX_W_DRAWN 28672.0f
#define VERTEX_W_NOT_DRAWN 32768.0f

// g_projectionScale and g_projectionOffset (draw_requests.cpp) also convert to integers: a coordinate times
// PROJECTION_BIAS_UNIT plus PROJECTION_BIAS (2^33, where neighboring floats are 1024 apart) is a float that holds the
// coordinate as an integer in its low bits.
#define PROJECTION_BIAS 8589934592.0f
#define PROJECTION_BIAS_UNIT 1024.0f

#endif
