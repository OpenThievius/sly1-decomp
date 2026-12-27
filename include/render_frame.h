// SPDX-License-Identifier: CC0-1.0
// The two render frames (g_renderFrames, render_frame.cpp): the game builds one (g_buildFrame, from
// BeginRenderFrame to SubmitRenderFrame) while the render thread draws the other (g_drawingFrame). A frame is
// two packets, the world's for the VIF and then the screen elements' for the GS, and what has to outlive the
// drawing of it.
#ifndef RENDER_FRAME_H
#define RENDER_FRAME_H

#include "base_object.h"

struct StripDrawCache;  // model_part.h
struct Vu1LitVertex;    // render_frame.cpp
struct Vu1Color;        // render_frame.cpp

// A strip's vertex colors, to copy out of VU1 memory while the frame is drawn. The lighting microprogram works a
// strip's static lights out once; CaptureStaticLighting then keeps the colors in the strip's cache, and later
// frames draw those instead of lighting the strip again.
struct LightCaptureRecord {
    Vu1LitVertex* begin;    // the lit vertices
    Vu1LitVertex* end;
    Vu1Color* accumulatedLight; // what the lights add up to, a color for each of them
    StripDrawCache* cache;
};

struct RenderFrame {
    s32 gsPacketSize;       // in quadwords
    u8* gsPacket;           // the screen elements, drawn after the world
    s32 vifPacketSize;      // in quadwords
    u8* vifPacket;          // the world
    LightCaptureRecord* lightCaptures;
    u8 reserved[4];
    u32 uploadedFonts;      // a bit for each font whose images gsPacket uploads already
    s32 needsSkyImages;     // set, g_skyImagesPacket is sent while vifPacket is drawn
    // What the packets still use, put back in the world's pools once the frame is drawn (RecycleFrameObjects)
    ObjectList releasedParticleSystems;
    ObjectList detachedParticleChunks;
    ObjectList releasedProjectors;
    s32 imageMask;          // the camera's areas, whose images the frame draws with (SwitchActiveImageMask)
};

typedef char check_RenderFrame[sizeof(RenderFrame) == 0x48 ? 1 : -1];

#endif
