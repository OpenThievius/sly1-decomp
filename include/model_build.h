// SPDX-License-Identifier: CC0-1.0
// The records the placed objects' model builders and attachments read (placed_object_model.cpp,
// and the declarations of game_progress.cpp, whose range holds the same prototypes): the mesh
// build state, a strip's extra pointers, the attachment block and a part's packets. The parts,
// their strips, outlines and link records are model_part.h's.
#ifndef MODEL_BUILD_H
#define MODEL_BUILD_H

#include "common.h"
#include "placed_object.h"
#include "model_part.h"
struct Oscillator;      // oscillator.h

struct MeshBuildState {
    u8 pad00[0x40];
    s32 nweights;
};
// A linked part's pointers into a strip's packets (ModelStrip::extra), moved with the packets.
struct StripExtra {
    s32 positions;
    s32 secondStreamTags[4]; // 0x04: per extra stream, the DMA reference tag of its second stream's input (WriteVifUnpack); an oscillator points it at its framesA
    s32 firstStreamTags[4]; // 0x14: the same for the first stream; an oscillator points it at its framesB
    s32 streamData[4];      // 0x24: per extra stream, its unpacked vertex data (ReserveVifUnpack)
};

struct AttachmentBlock { u8 pad0[0xC]; s32 partCount; ModelPart* parts; u8* chainData; u8 pad1[0x4C - 0x18]; ModelLink* links; };

typedef void (*AnimatorStepFn)(void* self, f32 f);
struct AnimatorStep {
    AnimatorStepFn* vtbl;
    u8 pad4[0x8];
    Oscillator* oscillator;
    u8 pad10[0x70];
    AnimatorStep* nextStep;
};

struct PartPackets { void* firstQwc; void* firstBuffer; void* firstUnpackCursor; void* secondQwc; void* secondBuffer; void* secondUnpackCursor; };

struct ParentFrame { Mat3 rot; Vec4 pos; };

#endif
