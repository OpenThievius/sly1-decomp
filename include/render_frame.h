// SPDX-License-Identifier: CC0-1.0
// The two 0x48-byte records at g_renderFrames (render_frame.cpp defines both as zeros) and the
// pointer g_buildFrame to the one in use: three lists and the words InitRenderFrames,
// BeginRenderFrame, ActivateRenderFrame, RunRenderThread and ReleaseFrameNodes (render_frame.cpp) keep. Written
// for this project from what the game's code does.
//
// The size: g_renderFrames runs 0x90 bytes to the next label, two records.
//
// A frame is built in one record while a thread (RunRenderThread) draws the other one:
// BeginRenderFrame takes the next record and points the two buffer writers at its buffers,
// SubmitRenderFrame hands the lists over and wakes the thread. The VIF packet holds the world
// (the deferred requests, drawn through VU1 and DIRECT codes on PATH1 and PATH2), the GS packet
// what is drawn after it (the screen elements, on PATH3).
#ifndef RENDER_FRAME_H
#define RENDER_FRAME_H

#include "base_object.h"

struct Quad4;           // a quadword (shapes.h)
struct Quad16;          // a quadword (shapes.h)
struct MeshRangeCache;  // a strip's cache (model_part.h)
struct Vu1LitVertex;    // a lit vertex in VU1 data memory (render_frame.cpp)

// The static lighting a strip's cache keeps. When DrawModelPart recollects a lit strip's lights
// (lighting mode 3), it adds a light capture record to the frame and starts g_litBatchSecondProgram
// for the static lights alone with a FLUSHE carrying the interrupt bit; the VIF1 then stalls and
// CaptureStaticLighting (render_frame.cpp) copies the lit colors out of VU1 data memory into the
// strip's cache, whose packets a later frame sends (modes 0 and 1) instead of lighting the strip again.

// A light capture record: VU1 data memory addresses (from 0x1100C000) of the strip's lit vertices
// and of a run of color quadwords, one a vertex, and the strip's cache.
struct LightCaptureRecord {
    Vu1LitVertex* begin;    // 0x00
    Vu1LitVertex* end;      // 0x04
    Quad16* run;            // 0x08: one quadword for each vertex
    MeshRangeCache* out;    // 0x0C
};

struct RenderFrame {
    u32 gsPacketSize;       // 0x00: the GS packet's quadwords (SubmitRenderFrame, CloseDrawBuffer)
    u8* gsPacket;           // 0x04: the GS packet's buffer (GS_PACKET_BYTES), sent to the GIF after the VIF packet
    u32 vifPacketSize;      // 0x08: the VIF packet's quadwords (SubmitRenderFrame, WriteGsFinishPacket)
    u8* vifPacket;          // 0x0C: the VIF packet's buffer (VIF_PACKET_BYTES), sent to VIF1 first
    union {
        u8* lightCaptures;      // 0x10: the frame's light capture records (LightCaptureRecord)
        s32 lightCapturesWord;  // 0x10: the same, as ActivateRenderFrame hands it to g_drawLightCaptures
    };
    u8 pad14[0x18 - 0x14];
    u32 uploadedFonts;      // 0x18: the mask bits of the fonts whose images the GS packet already
                            //       uploads (AddFontImagesToFrame); BeginRenderFrame clears it
    s32 hasMaskedImages;    // 0x1C: set by the background group (PrepareBackgroundGroup): ActivateRenderFrame
                            //       then sends g_maskedImagesPacket on PATH3 while the VIF packet runs
    ObjectList releasedObjects; // 0x20: InitRenderFrames, ReleaseFrameNodes
    ObjectList detachedRecords; // 0x2C
    ObjectList deferredReleases; // 0x38
    s32 imageMask;          // 0x44: BeginRenderFrame, ActivateRenderFrame
};

typedef char check_RenderFrame[sizeof(RenderFrame) == 0x48 ? 1 : -1];

extern RenderFrame g_renderFrames[2]; // render_frame.cpp
extern RenderFrame* g_buildFrame;   // render_frame.cpp
// Where the frame being built writes its next light capture record (BeginRenderFrame points it at
// the frame's records; DrawModelPart adds one for each strip whose lights it recollects).
extern LightCaptureRecord* g_buildLightCaptures; // render_frame.cpp
extern s32 g_frameCount;            // the frames run so far (render_frame.cpp; main_loop.cpp counts)
extern s32 g_lightingChangeFrame;   // g_frameCount when the lighting last changed (main_loop.cpp)
// The memory of the frames' GS packet buffers (gsPacket, 0x80000 bytes each, InitRenderFrames), which
// no C defines. InitRenderFrames first writes the CRC-32 table VerifyCodeChecksum reads into it; the
// movie player (PlayMovie) and the world loader (RunPendingWorldLoad) use it as a stream buffer.
extern u8 g_packetBufferMemory[];

#endif
