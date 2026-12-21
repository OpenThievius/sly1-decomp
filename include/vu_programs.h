// SPDX-License-Identifier: CC0-1.0
// The VU microprograms' labels the C uses: the start and end of the two VU1 programs and the
// DMA chains that upload them (src/vu/section.vsm), and the entries of the group program
// (group_main.vsm, group_finish.vsm) and the alternate program (alternate.vsm) that MSCAL and
// the packets name. Each is a label in the VU section, not an object: the C takes its address.
#ifndef VU_PROGRAMS_H
#define VU_PROGRAMS_H

#include "common.h"

// alternate.vsm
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
extern u8 g_litBatchSecondFinishProgram[];
extern u8 g_rangeRecordProgram[];
extern u8 g_unlitBatchFinishProgram[];
extern u8 g_unlitFourPassBatchFinishProgram[];

// group_main.vsm
extern u8 g_batchHeaderCopyProgram[];
extern u8 g_directionalLightProgram[];
extern u8 g_extraStreamFirstProgram[];
extern u8 g_flushBatchProgram[];
extern u8 g_litBatchProgram[];
extern u8 g_litBatchSecondProgram[];
extern u8 g_litBatchThirdProgram[];
extern u8 g_litExtraStreamSecondProgram[];
extern u8 g_litSkinWeightProgram[];
extern u8 g_nodeLinkProgram[];
extern u8 g_normalDeltaFinishProgram[];
extern u8 g_normalDeltaProgram[];
extern u8 g_pointLightProgram[];
extern u8 g_positionDeltaProgram[];
extern u8 g_skinWeightProgram[];
extern u8 g_spotLightProgram[];
extern u8 g_unlitBatchProgram[];
extern u8 g_unlitExtraStreamSecondProgram[];
extern u8 g_unlitFourPassBatchProgram[];

// section.vsm
extern u8 g_alternateMicroprogram[];
extern u8 g_alternateMicroprogramEnd[];
extern u8 g_groupMicroprogram[];
extern u8 g_groupMicroprogramEnd[];
extern u8 g_vu0ProgramChain[];
extern u8 g_vu1ProgramChain[];

// The constants at fixed places in VU1's data memory (quadword addresses, sent with BASE 0 and
// OFFSET 0, docs/VU_MICROCODE.md): the projection's scale and offset and the world's lightingParamB
// (UploadProjectionConstants), the camera's view-projection matrix and its inverse
// (WriteCameraMatricesPacket), and the GIF tag of the clipped polygons (g_projectionExtraConstants).
enum Vu1Address {
    VU1_PROJECTION_SCALE = 0x00,
    VU1_PROJECTION_OFFSET = 0x01,
    VU1_LIGHTING_PARAMS = 0x03,
    VU1_VIEW_PROJECTION = 0x04,
    VU1_INVERSE_VIEW_PROJECTION = 0x08,
    VU1_CLIP_GIF_TAG = 0x0C,
};

// The two VU1 batch buffers the draws alternate between (quadword addresses, the VIF BASE): their
// bases sum to VU1_BUFFER_BASE_SUM, so the other buffer's base is that minus the current one
// (g_vu1BufferBase).
#define VU1_BUFFER_FIRST_BASE 0x28
#define VU1_BUFFER_BASE_SUM 0x23C
#define VU1_BUFFER_SECOND_BASE (VU1_BUFFER_BASE_SUM - VU1_BUFFER_FIRST_BASE)

// Where the vertex packets of the group program unpack in a batch buffer (quadword addresses
// relative to TOP, docs/VU_MICROCODE.md): the unpack header (StripUnpack, UnlitUnpackHeader,
// LitUnpackHeader), one pass's parameters (the node link's offset, a morph weight's index, an
// extra stream's matrix), and the first vertex array.
#define VERTEX_PACKET_HEADER_ADDR 0xB
#define VERTEX_PACKET_PASS_ADDR 0x16
#define VERTEX_PACKET_ARRAYS_ADDR 0x24
// The quadwords of one vertex in the arrays, interleaved with STCYCL (the header's array stride):
// unlit three (UV, color, position), lit four (normal or UV, color, second color, position).
#define VERTEX_PACKET_UNLIT_STRIDE 3
#define VERTEX_PACKET_LIT_STRIDE 4

#endif
