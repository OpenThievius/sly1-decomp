// SPDX-License-Identifier: CC0-1.0
// 0x152E28 to 0x1533A8: the texture render object (class 0x61, texture_render_object.h), which
// renders its model parts into a texture. It has no .rodata and no .data.
// Its start is 0x152E20 or 0x152E28 (packet_writer.cpp says why), and the choice is 0x152E28,
// after the stripped function's leftover; its end is the range's (active_set_solver.cpp). It was
// cut out of pooled_object.cpp on 2026-12-10 (pooled_object.cpp says why no signal shows the cuts
// inside the range).
// Its name is ours, after the class.
#include "common.h"
#include "packet_writer.h"
#include "texture_render_object.h"
#include "globals.h"
#include "texture_header.h"
#include "range_record.h"
#include "deferred_request.h"
#include "cursor_animator.h"
#include "texture_table.h"
#include "functions/active_set_solver.h"
#include "group_marker.h"
#include "functions/group_marker.h"
#include "functions/packet_writer.h"
#include "functions/placed_object.h"
#include "functions/texture_upload.h"
#include "gs_registers.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/vif_writer.h"

// Other files' functions.
extern "C" void* FillMemory(void* p, s32 value, s32 size);

// A texture render object's initializer: a placed object's.
void InitTextureRenderObject(TextureRenderObject* self)
{
    InitPlacedObject(self);
}

// Builds, for a texture render object, the two DMA packets that draw into the range record's
// texture: the first makes the texture the render target of drawing context 2, clears it and
// points the VU1 programs' projection at it; the second, sent after the object's parts are drawn,
// draws the texture over itself (GIF register writes, tags and vertices for a texture of tex->w
// by tex->h). They are kept in the object and sent when it renders, in the texture targets'
// draw group, which runs before the frame's own projection constants are uploaded.
void BuildTexturePackets(TextureRenderObject* self, RangeRecord* range)
{
    PacketWriter gifWriter;
    PacketWriter vifWriter;
    Vec4U projectionScale;
    Vec4U projectionOffset;
    Quad4 gifTag;
    TextureHeader* tex;
    s32 i;
    u64 bits;
    s32 right;
    s32 bottom;
    s32 rightHalf;
    s32 bottomHalf;

    self->drawRange = range;
    if (range == NULL) {
        return;
    }
    tex = (TextureHeader*)*range->link->elems->entries;
    // First packet: the texture as the target, cleared to black, then the projection constants
    // UploadProjectionConstants otherwise writes (VU1 addresses 0 and 1: the scale and offset onto
    // GS coordinates, centered on the texture rather than the screen; 0xC: the clipper's GIF tag,
    // here for context 2).
    InitGifPacket(&gifWriter);
    InitPacketWriter(&vifWriter);
    PushBackMemoryMark();
    AllocateTempPacketBuffer(&gifWriter, 0x40);
    AllocateTempPacketBuffer(&vifWriter, 0x40);
    WriteVifFlushE(&vifWriter);
    SetupTextureRenderTarget(tex, &gifWriter);
    // A black sprite over the whole texture (GS coordinates in 1/16 pixels), then the scissor
    // one pixel in from each edge.
    BeginGifTag(&gifWriter, GS_PRIM_SPRITE | GS_PRIM_BLEND | GS_PRIM_CONTEXT2, 3, GIF_REGS3(GIF_REG_RGBAQ, GIF_REG_XYZ2, GIF_REG_XYZ2));
    AddGifRgbaEntry(&gifWriter, 0);
    AddGifXyzEntry(&gifWriter, 0, 0, 0);
    AddGifXyzEntry(&gifWriter, tex->w << 4, tex->h << 4, 0);
    BeginGifTag(&gifWriter, GS_PRIM_CONTEXT2, 1, GIF_REG_AD);
    AddGifRegisterWrite(&gifWriter, GS_SCISSOR_2, GS_SCISSOR(1, tex->w - 2, 1, tex->h - 2));
    EndGifPacket(&gifWriter);
    WriteVifDirectFromWriter(&vifWriter, &gifWriter);
    projectionScale.x = (f32)((tex->w - 1) * 8) * 1024.0f;
    projectionScale.y = (f32)((tex->h - 1) * 8) * 1024.0f;
    projectionScale.z = 0;
    projectionOffset.x = (f32)(tex->w * 8) * 1024.0f + 8589934592.0f;
    projectionOffset.y = (f32)(tex->h * 8) * 1024.0f + 8589934592.0f;
    projectionOffset.z = 0;
    WriteVifBaseOffset(&vifWriter, 0, 0);
    CopyWordsToWriter(&vifWriter, 8, 1, (u32*)&projectionScale, 0);
    CopyWordsToWriter(&vifWriter, 8, 1, (u32*)&projectionOffset, 1);
    ClearPacketBuffer(&gifWriter);
    UsePacketBufferMemory(&gifWriter, 1, &gifTag);
    // The clipper's GIF tag: blended gouraud fans of ST, RGBAQ and XYZF2 in context 2.
    ReserveGifPackedData(&gifWriter, GS_PRIM_TRIANGLE_FAN | GS_PRIM_GOURAUD | GS_PRIM_BLEND | GS_PRIM_CONTEXT2, 0, 3, GIF_REGS3(GIF_REG_ST, GIF_REG_RGBAQ, GIF_REG_XYZF2), NULL);
    CopyWordsToWriter(&vifWriter, 0xC, 1, (u32*)&gifTag, 0xC);
    DetachPacketBufferCopy(&vifWriter, &self->firstPacketQwc, NULL, &self->firstPacket, 0x13);
    PopBackMemoryMark();
    // Second packet: draw the texture over itself three times per pass, shifted by half and
    // whole texels, two passes [inference: a soften].
    PushBackMemoryMark();
    ClearPacketBuffer(&gifWriter);
    ClearPacketBuffer(&vifWriter);
    AllocateTempPacketBuffer(&gifWriter, 0x80);
    AllocateTempPacketBuffer(&vifWriter, 0x80);
    // The texture itself as the source, decal (its colors as they are), filtered linearly; an
    // alpha test that never passes writes the color only.
    bits = (tex->tex0 & ~GS_TEX0(0, 0, 0, 0, 0, 0, 3)) | GS_TEX0(0, 0, 0, 0, 0, 0, GS_TFX_DECAL);
    BeginGifTag(&gifWriter, GS_PRIM_CONTEXT2, 1, GIF_REG_AD);
    AddGifRegisterWrite(&gifWriter, GS_TEXFLUSH, 0);
    AddGifRegisterWrite(&gifWriter, GS_TEX0_2, bits);
    AddGifRegisterWrite(&gifWriter, GS_TEX1_2, GS_TEX1_LCM_FIXED | GS_TEX1_FILTER(GS_FILTER_LINEAR, GS_FILTER_LINEAR));
    AddGifRegisterWrite(&gifWriter, GS_TEST_2, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS));
    BeginGifTag(&gifWriter, GS_PRIM_SPRITE | GS_PRIM_TEXTURED | GS_PRIM_UV | GS_PRIM_CONTEXT2, 5, GIF_REGS5(GIF_REG_UV, GIF_REG_XYZ2, GIF_REG_UV, GIF_REG_XYZ2, GIF_REG_AD));
    right = tex->w << 4;
    bottom = tex->h << 4;
    rightHalf = right + 8;
    bottomHalf = bottom + 8;
    for (i = 1; i >= 0; i--) {
        AddGifUvEntry(&gifWriter, 0x10, 8);
        AddGifXyzEntry(&gifWriter, 0, 0, 0);
        AddGifUvEntry(&gifWriter, right + 0x10, bottomHalf);
        AddGifXyzEntry(&gifWriter, right, bottom, 0);
        AddGifRegisterWrite(&gifWriter, GS_TEXFLUSH, 0);
        AddGifUvEntry(&gifWriter, 8, 0x10);
        AddGifXyzEntry(&gifWriter, 0, 0, 0);
        AddGifUvEntry(&gifWriter, rightHalf, bottom + 0x10);
        AddGifXyzEntry(&gifWriter, right, bottom, 0);
        AddGifRegisterWrite(&gifWriter, GS_TEXFLUSH, 0);
        AddGifUvEntry(&gifWriter, 8, 8);
        AddGifXyzEntry(&gifWriter, 8, 8, 0);
        AddGifUvEntry(&gifWriter, rightHalf, bottomHalf);
        AddGifXyzEntry(&gifWriter, rightHalf, bottomHalf, 0);
        AddGifRegisterWrite(&gifWriter, GS_TEXFLUSH, 0);
    }
    EndGifPacket(&gifWriter);
    WriteVifFlush(&vifWriter);
    WriteVifDirectFromWriter(&vifWriter, &gifWriter);
    DetachPacketBufferCopy(&vifWriter, &self->secondPacketQwc, NULL, &self->secondPacket, 0x13);
    PopBackMemoryMark();
}

// Class 0x61's draw method, when the world is drawn: once BuildTexturePackets has a range to draw
// into, updates the object's attachment frames and queues a deferred request that draws its parts
// (DrawPlacedObjectParts, which sends the two packets) with a transform built from the given matrix.
void QueuePlacedObjectDraw(TextureRenderObject* self, void* unused, void* matrix)
{
    if (self->drawRange != NULL) {
        self->desc02()->updateAttachmentFrames(self, matrix);
        DeferredRequest request;
        FillMemory(&request, 0, sizeof(request));
        request.callback = DrawPlacedObjectParts;
        request.group = DRAW_GROUP_TEXTURE_TARGETS;
        BuildPlacedObjectTransform(self, (Quad16*)matrix, (ScaledTransform*)&request.block);
        request.textureObject = self;
        QueueDeferredRequest(&request);
    }
}
