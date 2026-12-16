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

#endif
