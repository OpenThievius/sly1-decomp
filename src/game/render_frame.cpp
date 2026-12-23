// SPDX-License-Identifier: CC0-1.0
// The render frames: building a frame's packets, the thread that draws them, and the checksum of the game's
// code that the thread begins with.
#include "common.h"
#include "particle_chunk.h"
#include "particle_system.h"
#include "texture_projector.h"
#include "crc32.h"
#include "system.h"
#include "shapes.h"
#include "list_iter.h"
#include "placed_object.h"
#include "world.h"
#include "base_object.h"
#include "packet_writer.h"
#include "camera.h"
#include "render_frame.h"
#include "model_part.h"
#include "list_walk.h"
#include "functions/material.h"
#include "functions/display.h"
#include "functions/game_progress.h"
#include "functions/point_graph.h"
#include "functions/state_walker.h"
#include "functions/system_calls.h"
#include "thread_params.h"
#include "functions/text_format.h"
#include "functions/object_list.h"
#include "functions/packet_writer.h"
#include "functions/vif_writer.h"
#include "functions/camera.h"
#include "functions/dma.h"
#include "dma_mode.h"
#include "functions/draw_requests.h"
#include "functions/render_frame.h"
#include "functions/world.h"
#include "gs_registers.h"
#include "ee_registers.h"
#include "screen_to_gs.h"
#include "screen_owner.h"
#include "gs_display.h"
#include "gs_double_buffer.h"
#include "shared_buffers.h"
#include "kernel_calls.h"
#include "link_symbols.h"
#include "vu_programs.h"

typedef u64 UQuadword128 __attribute__((mode(TI)));

// A color as the lighting microprograms leave it in VU1 memory: red, green, blue and alpha, 0 to 255 each.
struct __attribute__((aligned(16))) Vu1Color {
    s32 channel[4];
};

// A lit vertex in VU1 memory.
struct Vu1LitVertex {
    Vec4 normalOrUv;
    Vu1Color firstColor;
    Vu1Color secondColor;
    Vec4 position;
};

// Returns a color packed into one word, a byte a channel, red lowest.
static inline u32 PackColor(Vu1Color color)
{
    return color.channel[0] | color.channel[1] << 8 | color.channel[2] << 16 | color.channel[3] << 24;
}

// The VIF1's interrupt handler. The frame's packet stops the VIF1 once a strip has been lit; this copies the
// strip's colors to its cache (LightCaptureRecord) and lets the packet go on.
s32 CaptureStaticLighting(s32 cause)
{
    LightCaptureRecord* record = g_drawLightCaptures;
    Vu1LitVertex* begin = record->begin;
    Vu1LitVertex* end = record->end;
    StripDrawCache* cache = record->cache;
    Vu1LitVertex* vertex;
    u32* dst = cache->baseColors;
    for (vertex = begin; vertex < end; vertex++) {
        *dst++ = PackColor(vertex->firstColor);
    }
    dst = cache->lightColors;
    for (vertex = begin; vertex < end; vertex++) {
        *dst++ = PackColor(vertex->secondColor);
    }
    s32 vertexCount = end - begin;
    dst += 2;
    Vu1Color* accumulated = g_drawLightCaptures->accumulatedLight;
    Vu1Color* accumulatedEnd = accumulated + vertexCount;
    for (Vu1Color* color = accumulated; color < accumulatedEnd; color++) {
        *dst++ = PackColor(*color);
    }
    g_drawLightCaptures++;
    *(volatile u32*)VIF1_FBRST = VIF_FBRST_STC;
    SyncAndEnableInterrupts();
    return -1;
}

// Sets up the two render frames and starts the render thread.
void InitRenderFrames(void)
{
    for (u32 i = 0; i < RENDER_FRAME_COUNT; i++) {
        RenderFrame* frame = &g_renderFrames[i];
        frame->gsPacket = g_sharedBuffers.render.gsPackets[i];
        frame->vifPacket = g_sharedBuffers.render.vifPackets[i];
        frame->lightCaptures = (LightCaptureRecord*)g_sharedBuffers.render.lightCaptures[i];
        SetListLinkOffset(&frame->releasedParticleSystems, offsetof(ParticleSystem, next));
        SetListLinkOffset(&frame->detachedParticleChunks, offsetof(ParticleChunk, next));
        SetListLinkOffset(&frame->releasedProjectors, offsetof(TextureProjector, next));
    }
    SetListLinkOffset(&g_releasedParticleSystems, offsetof(ParticleSystem, next));
    SetListLinkOffset(&g_detachedParticleChunks, offsetof(ParticleChunk, next));
    SetListLinkOffset(&g_releasedProjectors, offsetof(TextureProjector, next));
    AddInterruptHandler(INTC_CAUSE_VIF1, (void (*)(void))CaptureStaticLighting, 0);
    EnableInterruptCause(INTC_CAUSE_VIF1);
    g_frameReadySemaphore = CreateLockSemaphore(0, 2);
    g_frameDoneSemaphore = CreateLockSemaphore(2, 2);
    // No packet is built before the render thread has checked the code, so the table can go there
    u32* table = (u32*)g_sharedBuffers.render.gsPackets[0];
    for (s32 byte = 0; byte < 256; byte++) {
        u32 crc = byte;
        s32 offset = byte * sizeof(u32);
        for (s32 bit = 0; bit < 8; bit++) {
            if (crc & 1) {
                crc = (crc >> 1) ^ CRC32_POLYNOMIAL;
            } else {
                crc >>= 1;
            }
        }
        *(u32*)((u8*)table + offset) = crc;
    }
    RunThread(g_threadIds.render, NULL);
}

// Starts building a frame, once the render thread has drawn it: everything drawn from here to SubmitRenderFrame
// goes into it, through g_gsPacketWriter and g_vifPacketWriter.
void BeginRenderFrame(void)
{
    SetScreenOwner(SCREEN_OWNER_RENDER_FRAMES);
    AwaitSemaphore(g_frameDoneSemaphore);
    g_buildFrame = &g_renderFrames[g_nextBuildFrameIndex++];
    if ((u32)g_nextBuildFrameIndex >= RENDER_FRAME_COUNT) {
        g_nextBuildFrameIndex = 0;
    }
    RecycleFrameObjects(g_buildFrame);
    RenderFrame* frame = g_buildFrame;
    s32 areaMask = g_camera->areaMask;
    frame->uploadedFonts = 0;
    frame->imageMask = areaMask;
    frame->needsSkyImages = 0;
    UsePacketBufferMemory(&g_gsPacketWriter, GS_PACKET_QUADWORDS, frame->gsPacket);
    UsePacketBufferMemory(&g_vifPacketWriter, VIF_PACKET_QUADWORDS, g_buildFrame->vifPacket);
    g_buildLightCaptures = g_buildFrame->lightCaptures;
    BeginDmaTag(&g_gsPacketWriter);
    BeginDmaTag(&g_vifPacketWriter);
}

// Sends the data from start to end by reference, unless it is what was sent this way last.
void AddDmaRefTagIfChanged(PacketWriter* writer, void* start, void* end)
{
    if (g_lastDmaRefStart != start) {
        g_lastDmaRefStart = start;
        AddDmaRefTag(writer, ((u32)((u8*)end - (u8*)start) + 15) >> 4, start);
    }
}

// Ends a frame's VIF packet with FINISH, which SendGsPacketAndWait waits for, and puts the mesh microprogram back
// for the next frame.
void EndVifFramePacket(VifWriter* self, s32* outCount, u8** outBegin)
{
    UQuadword128 mem[8];
    GifWriter gif;
    UsePacketBufferMemory(&gif, ARRAY_COUNT(mem), mem);
    BeginGifTag(&gif, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&gif, GS_FINISH, 0);
    EndGifPacket(&gif);
    WriteVifFlush(self);
    WriteVifDirectFromWriter(self, &gif);
    AddDmaRefTagIfChanged(self, g_meshMicroprogram, g_meshMicroprogramEnd);
    AddDmaEndTag(self);
    DetachPacketBuffer(self, outCount, outBegin);
}

// Ends a frame's GS packet with FINISH, which SendGsPacketAndWait waits for.
void EndGsFramePacket(GifWriter* writer, s32* outCount, u8** outBegin)
{
    BeginGifTag(writer, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(writer, GS_FINISH, 0);
    EndGifPacket(writer);
    AddDmaEndTag(writer);
    DetachPacketBuffer(writer, outCount, outBegin);
}

// Hands the frame just built to the render thread, along with the objects released meanwhile, which it may
// still draw.
void SubmitRenderFrame(void)
{
    EndVifFramePacket(&g_vifPacketWriter, &g_buildFrame->vifPacketSize, NULL);
    EndGsFramePacket(&g_gsPacketWriter, &g_buildFrame->gsPacketSize, NULL);
    g_buildFrame->releasedParticleSystems = g_releasedParticleSystems;
    ClearList(&g_releasedParticleSystems);
    g_buildFrame->detachedParticleChunks = g_detachedParticleChunks;
    ClearList(&g_detachedParticleChunks);
    g_buildFrame->releasedProjectors = g_releasedProjectors;
    ClearList(&g_releasedProjectors);
    g_buildLightCaptures = NULL;
    g_buildFrame = NULL;
    PostSemaphore(g_frameReadySemaphore);
}

// Gets a frame ready to be drawn: its light captures and its images.
void ActivateRenderFrame(RenderFrame* self)
{
    g_drawLightCaptures = self->lightCaptures;
    SwitchActiveImageMask(self->imageMask);
    if (self->needsSkyImages != 0 && g_skyImagesPacket) {
        // Let the images through in between the VIF1's packets
        *(volatile s32*)GIF_MODE = GIF_MODE_IMT;
        StartDmaChain(g_gifChannel, g_skyImagesPacket);
    }
}

// Sets g_codeChecksumFailed if the game's code has been changed. The code ends with a word that makes its
// CRC-32 0.
void VerifyCodeChecksum(void)
{
    const u8* table = g_sharedBuffers.render.gsPackets[0];
    s32 remaining = (s32)g_codeChecksumSize;
    u32 crc = CRC32_INITIAL;
    u32* cursor = (u32*)CODE_START_ADDRESS;
    while (remaining > 0) {
        u32 word = *cursor;
        remaining -= sizeof(*cursor);
        cursor++;
        crc = Crc32AddByte(table, crc, word);
        crc = Crc32AddByte(table, crc, word >> 8);
        crc = Crc32AddByte(table, crc, word >> 16);
        crc = Crc32AddByte(table, crc, word >> 24);
    }
    if (crc != 0) {
        g_codeChecksumFailed = 1;
    }
}

// The render thread: draws and shows the frames as they are submitted.
void RunRenderThread(void)
{
    VerifyCodeChecksum();
    for (;;) {
        g_renderThreadWaiting = 1;
        AwaitSemaphore(g_frameReadySemaphore);
        g_renderThreadWaiting = 0;
        g_drawingFrame = &g_renderFrames[g_renderFrameIndex];
        g_renderFrameIndex++;
        if (g_renderFrameIndex >= RENDER_FRAME_COUNT) {
            g_renderFrameIndex = 0;
        }
        ActivateRenderFrame(g_drawingFrame);
        ApplyPendingDisplayFlip();
        SendGsPacketAndWait(g_vif1Channel, g_drawingFrame->vifPacket);
        *(volatile s32*)GIF_MODE = 0;
        SendGsPacketAndWait(g_gifChannel, g_drawingFrame->gsPacket);
        BlendPreviousFrame();
        WaitDmaChannel(g_vif1Channel, DMA_WAIT_BLOCK, 0);
        PostSemaphore(g_frameDoneSemaphore);
        FlipDisplayFrame();
        g_displayFieldMode = DISPLAY_FIELD_MODE_REARM;
    }
}

// Draws a frame outside the render thread, its screen elements only if asked for.
void SendRenderFrameToDma(RenderFrame* self, s32 drawsScreenElements)
{
    ActivateRenderFrame(self);
    SendGsPacketAndWait(g_vif1Channel, self->vifPacket);
    if (drawsScreenElements != 0) {
        *(volatile s32*)GIF_MODE = 0;
        SendGsPacketAndWait(g_gifChannel, self->gsPacket);
    }
}

// Puts the objects released while a frame was built back in the world's pools, now that it has been drawn.
void RecycleFrameObjects(RenderFrame* self)
{
    ListFrame it;
    BaseObject* node;
    if (!IsListEmpty(&self->releasedParticleSystems)) {
        BeginListWalk(&it, &self->releasedParticleSystems);
        while ((node = NextInList<BaseObject>(&it))) {
            RemoveFromList(&self->releasedParticleSystems, node);
            AppendToList(&node->world->freeParticleSystems, node);
        }
        ClearList(&self->releasedParticleSystems);
        EndListWalk(&it);
    }
    if (!IsListEmpty(&self->detachedParticleChunks)) {
        BeginListWalk(&it, &self->detachedParticleChunks);
        ParticleChunk* chunk;
        while ((chunk = NextInList<ParticleChunk>(&it))) {
            if (chunk->secondEnds) {
                PushFreeSlot(&g_currentWorld->particleSecondEndPool, chunk->secondEnds);
            }
            RemoveFromList(&self->detachedParticleChunks, chunk);
            PushFreeSlot(&g_currentWorld->particleChunkPool, chunk);
        }
        ClearList(&self->detachedParticleChunks);
        EndListWalk(&it);
    }
    if (!IsListEmpty(&self->releasedProjectors)) {
        BeginListWalk(&it, &self->releasedProjectors);
        TextureProjector* projector;
        while ((projector = NextInList<TextureProjector>(&it))) {
            RemoveFromList(&self->releasedProjectors, projector);
            PushFreeSlot(&g_currentWorld->projectorPool, projector);
        }
        EndListWalk(&it);
    }
}

// Waits until the render thread has drawn everything, for something else to use the screen or the frames'
// buffers. With redraws the last frame is drawn a few times more, so that both buffers show it.
void DrainRenderFrames(s32 redraws)
{
    for (u32 i = 0; i < RENDER_FRAME_COUNT; i++) {
        AwaitSemaphore(g_frameDoneSemaphore);
    }
    for (u32 i = 0; i < RENDER_FRAME_COUNT; i++) {
        PostSemaphore(g_frameDoneSemaphore);
    }
    while (g_renderThreadWaiting == 0) {
    }
    if (redraws != 0 && g_drawingFrame) {
        for (s32 redraw = 0; redraw < 3; redraw++) {
            SendRenderFrameToDma(g_drawingFrame, 1);
            BlendPreviousFrame();
            FlipDisplayFrame();
        }
        g_displayFieldMode = DISPLAY_FIELD_MODE_FLIP_IN_VBLANK;
    }
    for (u32 i = 0; i < RENDER_FRAME_COUNT; i++) {
        RecycleFrameObjects(&g_renderFrames[i]);
    }
    ClearScreenOwner(SCREEN_OWNER_RENDER_FRAMES);
    g_drawingFrame = NULL;
}

// Returns a ZBUF value's base page and format, without its write mask.
static inline u64 GetZbufBaseAndFormat(const u64& zbuf)
{
    return (zbuf & 0x1FF) | (((zbuf >> 24) & 0xF) << 24);
}

// Returns the TEX0 value that reads the frame buffer of a FRAME value as a texture. A page is 32 of TEX0's blocks.
static inline u64 BuildTex0FromFrame(const u64& frame)
{
    return ((frame & 0x1FF) << 5) | (((frame >> 16) & 0x3F) << 14) | (((frame >> 24) & 0x3F) << 20)
         | GS_TEX0(0, 0, 0, 10, 10, 0, 0);
}

// BlendPreviousFrame's picture, copied in columns.
#define BLIT_WIDTH GS_FIELD_WIDTH
#define BLIT_HEIGHT GS_FIELD_HEIGHT
#define BLIT_COLUMN_WIDTH 32
#define GS_XY_CENTER 2048
#define GS_ZBUF_ZMSK ((u64)1 << 32)
// Its drawing settings: filtered, not depth tested, and 0x30 / 0x80 opaque.
#define BLIT_TEX1 (GS_TEX1_LCM_FIXED | GS_TEX1_FILTER(GS_FILTER_LINEAR, GS_FILTER_LINEAR))
#define BLIT_CLAMP GS_CLAMP(GS_WRAP_CLAMP, GS_WRAP_CLAMP)
#define BLIT_TEST GS_TEST(0, GS_ATEST_ALWAYS, 0, GS_AFAIL_KEEP, 0, 0, 1, GS_ZTEST_ALWAYS)
#define BLIT_ALPHA GS_ALPHA_FIX(GS_BLEND_SOURCE, GS_BLEND_DEST, GS_BLEND_FIX, GS_BLEND_DEST, 0x30)
#define BLIT_RGBAQ ((u64)0x3F800000 << 32 | 0x80808080)
#define BLIT_SPRITE_PRIM (GS_PRIM_SPRITE | GS_PRIM_TEXTURED | GS_PRIM_BLEND | GS_PRIM_UV)
#define BLIT_FIELD_HALF_LINE 8

// Blends the frame on display into the one just drawn, which softens motion and the flicker between fields. The
// old frame was drawn for the other field, so on an even one it is taken half a line down.
void BlendPreviousFrame(void)
{
    GifWriter writer;
    Quad16 packet[100];
    UsePacketBufferMemory(&writer, ARRAY_COUNT(packet), packet);
    BeginDmaTag(&writer);
    BeginGifTag(&writer, 0, 1, GIF_REG_AD);
    u64 zbuf = *((g_displayFrameCounter & 1) ? &g_displayDoubleBuffer.draw1.zbuf : &g_displayDoubleBuffer.draw0.writes.zbuf);
    AddGifRegisterWrite(&writer, GS_TEXFLUSH, 0);
    AddGifRegisterWrite(&writer, GS_ZBUF_1, GetZbufBaseAndFormat(zbuf) | GS_ZBUF_ZMSK);
    u64 sourceFrame =
        *((g_displayFrameCounter & 1) ? &g_displayDoubleBuffer.draw0.writes.frame : &g_displayDoubleBuffer.draw1.frame);
    AddGifRegisterWrite(&writer, GS_TEX0_1, BuildTex0FromFrame(sourceFrame));
    AddGifRegisterWrite(&writer, GS_TEX1_1, BLIT_TEX1);
    AddGifRegisterWrite(&writer, GS_CLAMP_1, BLIT_CLAMP);
    AddGifRegisterWrite(&writer, GS_TEST_1, BLIT_TEST);
    AddGifRegisterWrite(&writer, GS_ALPHA_1, BLIT_ALPHA);
    AddGifRegisterWrite(&writer, GS_RGBAQ, BLIT_RGBAQ);
    AddGifRegisterWrite(&writer, GS_SCISSOR_1, GS_SCISSOR(0, BLIT_WIDTH - 1, 1, BLIT_HEIGHT - 2));
    BeginGifTag(&writer, BLIT_SPRITE_PRIM, 2, GIF_REGS2(GIF_REG_UV, GIF_REG_XYZF2));
    s32 fieldV = (g_displayFieldParity & 1) ? 0 : BLIT_FIELD_HALF_LINE;
    for (s32 column = 0; column < BLIT_WIDTH; column += BLIT_COLUMN_WIDTH) {
        AddGifUvEntry(&writer, column << 4, fieldV);
        AddGifXyzfEntry(&writer, (column + GS_XY_CENTER - BLIT_WIDTH / 2) << 4, (GS_XY_CENTER - BLIT_HEIGHT / 2) << 4, 0, 0);
        AddGifUvEntry(&writer, (column + BLIT_COLUMN_WIDTH) << 4, fieldV + (BLIT_HEIGHT << 4));
        AddGifXyzfEntry(&writer, (column + BLIT_COLUMN_WIDTH + GS_XY_CENTER - BLIT_WIDTH / 2) << 4,
                        (GS_XY_CENTER + BLIT_HEIGHT / 2) << 4, 0, 0);
    }
    BeginGifTag(&writer, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&writer, GS_ZBUF_1, GetZbufBaseAndFormat(zbuf));
    AddGifRegisterWrite(&writer, GS_SCISSOR_1, GS_SCISSOR(0, BLIT_WIDTH - 1, 0, BLIT_HEIGHT - 1));
    BeginGifTag(&writer, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&writer, GS_FINISH, 0);
    EndGifPacket(&writer);
    AddDmaEndTag(&writer);
    CloseDmaTag(&writer);
    SendGsPacketAndWait(g_gifChannel, packet);
}

GifWriter g_gsPacketWriter;
VifWriter g_vifPacketWriter;
s32 g_frameCount = 1;
LightCaptureRecord* g_buildLightCaptures = NULL;
LightCaptureRecord* g_drawLightCaptures = NULL;
RenderFrame* g_buildFrame = NULL;
// Released since the last frame was submitted; SubmitRenderFrame gives them to the frame.
ObjectList g_releasedParticleSystems = {};
ObjectList g_detachedParticleChunks = {};
ObjectList g_releasedProjectors = {};
void* g_lastDmaRefStart = NULL;
s32 g_codeChecksumFailed = 0;
#ifdef VERSION_EU
s32 g_bootSwapWarningClosed = 0; // unused
#endif
u32 g_renderFrameIndex = 0;
s32 g_nextBuildFrameIndex = 0;
RenderFrame* g_drawingFrame = NULL;
RenderFrame g_renderFrames[RENDER_FRAME_COUNT] = {};
s32 g_frameReadySemaphore = 0;
s32 g_frameDoneSemaphore = 0;
volatile s32 g_renderThreadWaiting = 0;
