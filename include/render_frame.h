// SPDX-License-Identifier: CC0-1.0
// The two 0x48-byte records at D_00262320 (render_frame.cpp defines both as zeros) and the
// pointer D_002622D8 to the one in use: three lists and the words func_0015E810,
// func_0015E9F0, func_0015ED50, func_0015EE80 and func_0015EFE8 (render_frame.cpp) keep. Written
// for this project from what retail's code does (build/swarm/st3/groups.tsv, g1808).
//
// The size: D_00262320 runs 0x90 bytes to the next label, two records.
//
// A frame is built in one record while a thread (func_0015EE80) draws the other one:
// func_0015E9F0 takes the next record and points the two buffer writers at its buffers,
// func_0015EC68 hands the lists over and wakes the thread.
#ifndef RENDER_FRAME_H
#define RENDER_FRAME_H

#include "base_object.h"

struct Quad4;           // a quadword (shapes.h)

struct RenderFrame {
    u8 pad00[0x04];
    u8* bufA;               // 0x04: render_frame.cpp (g_renderFrames), func_0015E810, func_0015EE80
    u8 pad08[0x0C - 0x08];
    u8* bufB;               // 0x0C: render_frame.cpp, func_0015E810, func_0015EE80
    union {
        u8* frameData;      // 0x10: render_frame.cpp, func_0015E810
        s32 frameDataWord;  // 0x10: func_0015ED50
    };
    u8 pad14[0x18 - 0x14];
    u32 flags;              // 0x18: func_0015E9F0
    s32 hasMaskedImages;    // 0x1C: func_0015ED50
    ObjectList releasedObjects; // 0x20: func_0015E810, func_0015EFE8
    ObjectList detachedRecords; // 0x2C
    ObjectList deferredReleases; // 0x38
    s32 imageMask;          // 0x44: func_0015E9F0, func_0015ED50
};

typedef char check_RenderFrame[sizeof(RenderFrame) == 0x48 ? 1 : -1];

extern RenderFrame g_renderFrames[2];   // render_frame.cpp
extern RenderFrame* g_buildFrame;     // render_frame.cpp
// Where the frame being built writes its next quadword of frame data (BeginRenderFrame points it
// at the frame's data; the model drawing advances it a quadword at a time).
extern Quad4* g_buildFrameData;     // render_frame.cpp
extern s32 g_frameCount;            // the frames run so far (render_frame.cpp; main_loop.cpp counts)
extern s32 g_lightingChangeFrame;   // g_frameCount when the lighting last changed (main_loop.cpp)
// The memory of the frames' GS packet buffers (bufA, 0x80000 bytes each, func_0015E810), which
// no C defines. func_0015E810 first writes the CRC-32 table func_0015EDB8 reads into it; the
// movie player (func_0018F198) and the world loader (func_001E4EA8) use it as a stream buffer.
extern u8 g_packetBufferMemory[];

#endif
