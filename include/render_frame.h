// SPDX-License-Identifier: CC0-1.0
// The two render frames (g_renderFrames, render_frame.cpp): the game builds one (g_buildFrame, from
// BeginRenderFrame to SubmitRenderFrame) while the render thread draws the other (g_drawingFrame). A frame is
// two packets, the world's for the VIF and then the screen elements' for the GS, and what has to outlive the
// drawing of it.
#ifndef RENDER_FRAME_H
#define RENDER_FRAME_H

#include "base_object.h"

struct MeshRangeCache;  // model_part.h
struct Vu1LitVertex;    // render_frame.cpp
struct Vu1Color;        // render_frame.cpp

// Colors to copy out of VU1 memory while the frame is drawn. A strip's static lights are worked out once, by
// the lighting microprogram; CaptureStaticLighting then keeps the colors in the strip's cache, for later frames
// to draw instead of lighting the strip again.
struct LightCaptureRecord {
    Vu1LitVertex* begin;    // the lit vertices
    Vu1LitVertex* end;
    Vu1Color* run;          // a further color for each of them
    MeshRangeCache* out;
};

struct RenderFrame {
    s32 gsPacketSize;       // in quadwords
    u8* gsPacket;           // the screen elements, drawn after the world
    s32 vifPacketSize;      // in quadwords
    u8* vifPacket;          // the world
    LightCaptureRecord* lightCaptures;
    u8 reserved[4];
    u32 uploadedFonts;      // a bit for each font whose images gsPacket uploads already
    s32 hasMaskedImages;    // g_maskedImagesPacket is to be sent while vifPacket is drawn
    // What the packets still use, given back to the world once the frame is drawn (RecycleFrameObjects)
    ObjectList releasedParticleSystems;
    ObjectList detachedParticleChunks;
    ObjectList releasedProjectors;
    s32 imageMask;          // the areas the camera sees, whose images are drawn with (SwitchActiveImageMask)
};

typedef char check_RenderFrame[sizeof(RenderFrame) == 0x48 ? 1 : -1];

#endif
