// SPDX-License-Identifier: CC0-1.0
// The two 0x48-byte records at g_renderFrames (render_frame.cpp defines both as zeros) and the
// pointer g_buildFrame to the one in use: three lists and the words InitRenderFrames,
// BeginRenderFrame, ActivateRenderFrame, RunRenderThread and ReleaseFrameNodes (render_frame.cpp) keep. Written
// for this project from what retail's code does (matching/build/swarm/st3/groups.tsv, g1808).
//
// The size: g_renderFrames runs 0x90 bytes to the next label, two records.
//
// A frame is built in one record while a thread (RunRenderThread) draws the other one:
// BeginRenderFrame takes the next record and points the two buffer writers at its buffers,
// SubmitRenderFrame hands the lists over and wakes the thread.
#ifndef RENDER_FRAME_H
#define RENDER_FRAME_H

#include "base_object.h"

struct Quad4;           // a quadword (shapes.h)

struct RenderFrame {
    u32 gsPacketSize;       // 0x00: the GS packet's quadwords (SubmitRenderFrame, CloseDrawBuffer)
    u8* bufA;               // 0x04: render_frame.cpp (g_renderFrames), InitRenderFrames, RunRenderThread
    u32 vifPacketSize;      // 0x08: the VIF packet's quadwords (SubmitRenderFrame, WriteGsFinishPacket)
    u8* bufB;               // 0x0C: render_frame.cpp, InitRenderFrames, RunRenderThread
    union {
        u8* frameData;      // 0x10: render_frame.cpp, InitRenderFrames
        s32 frameDataWord;  // 0x10: ActivateRenderFrame
    };
    u8 pad14[0x18 - 0x14];
    u32 flags;              // 0x18: BeginRenderFrame
    s32 hasMaskedImages;    // 0x1C: ActivateRenderFrame
    ObjectList releasedObjects; // 0x20: InitRenderFrames, ReleaseFrameNodes
    ObjectList detachedRecords; // 0x2C
    ObjectList deferredReleases; // 0x38
    s32 imageMask;          // 0x44: BeginRenderFrame, ActivateRenderFrame
};

typedef char check_RenderFrame[sizeof(RenderFrame) == 0x48 ? 1 : -1];

extern RenderFrame g_renderFrames[2]; // render_frame.cpp
extern RenderFrame* g_buildFrame;   // render_frame.cpp
// Where the frame being built writes its next quadword of frame data (BeginRenderFrame points it
// at the frame's data; the model drawing advances it a quadword at a time).
extern Quad4* g_buildFrameData;     // render_frame.cpp
extern s32 g_frameCount;            // the frames run so far (render_frame.cpp; main_loop.cpp counts)
extern s32 g_lightingChangeFrame;   // g_frameCount when the lighting last changed (main_loop.cpp)
// The memory of the frames' GS packet buffers (bufA, 0x80000 bytes each, InitRenderFrames), which
// no C defines. InitRenderFrames first writes the CRC-32 table VerifyCodeChecksum reads into it; the
// movie player (PlayMovie) and the world loader (RunPendingWorldLoad) use it as a stream buffer.
extern u8 g_packetBufferMemory[];

#endif
