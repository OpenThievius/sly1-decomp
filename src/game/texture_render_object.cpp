// SPDX-License-Identifier: CC0-1.0
// The texture render object (texture_render_object.h), which renders its model parts
// into a texture.
#include "common.h"
#include "packet_writer.h"
#include "texture_render_object.h"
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
#include "functions/memory_set.h"
#include "functions/texture_render_object.h"
#include "vu_programs.h"

// The projection constants' float-to-integer form: a coordinate scaled by
// PROJECTION_BIAS_UNIT plus PROJECTION_BIAS (2^33, whose unit in the last place is 1024) is a
// float whose mantissa's low bits hold the coordinate as an integer.
#define PROJECTION_BIAS 8589934592.0f
#define PROJECTION_BIAS_UNIT 1024.0f

// A texture render object's initializer: a placed object's.
void InitTextureRenderObject(TextureRenderObject* self)
{
    InitPlacedObject(self);
}

// Builds, for a texture render object, the two DMA packets that draw into the projector's
// texture: the first makes the texture the render target of drawing context 2, clears it and
// points the VU1 programs' projection at it; the second, sent after the object's parts are drawn,
// draws the texture over itself (GIF register writes, tags and vertices for a texture of tex->w
// by tex->h). They are kept in the object and sent when it renders, in the texture targets'
// draw group, which runs before the frame's own projection constants are uploaded.
void BuildTexturePackets(TextureRenderObject* self, TextureProjector* range)
{

    self->targetProjector = range;
    if (!range) {
        return;
    }
    TextureHeader* tex = (TextureHeader*)*range->image->textureSets->images;
    // First packet: the texture as the target, cleared to black, then the projection constants
    // UploadProjectionConstants otherwise writes (VU1 addresses 0 and 1: the scale and offset onto
    // GS coordinates, centered on the texture rather than the screen; 0xC: the clipper's GIF tag,
    // here for context 2).
    GifWriter gifWriter;
    VifWriter vifWriter;
    Vec4U projectionScale;
    Vec4U projectionOffset;
    Quad4 gifTag;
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
    projectionScale.x = (f32)((tex->w - 1) * 8) * PROJECTION_BIAS_UNIT;
    projectionScale.y = (f32)((tex->h - 1) * 8) * PROJECTION_BIAS_UNIT;
    projectionScale.z = 0;
    projectionOffset.x = (f32)(tex->w * 8) * PROJECTION_BIAS_UNIT + PROJECTION_BIAS;
    projectionOffset.y = (f32)(tex->h * 8) * PROJECTION_BIAS_UNIT + PROJECTION_BIAS;
    projectionOffset.z = 0;
    WriteVifBaseOffset(&vifWriter, 0, 0);
    CopyWordsToWriter(&vifWriter, VIF_UNPACK_V3_32, 1, (u32*)&projectionScale, VU1_PROJECTION_SCALE);
    CopyWordsToWriter(&vifWriter, VIF_UNPACK_V3_32, 1, (u32*)&projectionOffset, VU1_PROJECTION_OFFSET);
    ClearPacketBuffer(&gifWriter);
    UsePacketBufferMemory(&gifWriter, 1, &gifTag);
    // The clipper's GIF tag: blended gouraud fans of ST, RGBAQ and XYZF2 in context 2.
    ReserveGifPackedData(&gifWriter, GS_PRIM_TRIANGLE_FAN | GS_PRIM_GOURAUD | GS_PRIM_BLEND | GS_PRIM_CONTEXT2, 0, 3, GIF_REGS3(GIF_REG_ST, GIF_REG_RGBAQ, GIF_REG_XYZF2), NULL);
    CopyWordsToWriter(&vifWriter, VIF_UNPACK_V4_32, 1, (u32*)&gifTag, VU1_CLIP_GIF_TAG);
    DetachPacketBufferCopy(&vifWriter, &self->firstPacketQwc, NULL, &self->firstPacket, PACKET_MEMORY_MODEL);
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
    u64 bits = (tex->tex0 & ~GS_TEX0(0, 0, 0, 0, 0, 0, GS_TFX_FIELD_MASK)) | GS_TEX0(0, 0, 0, 0, 0, 0, GS_TFX_DECAL);
    BeginGifTag(&gifWriter, GS_PRIM_CONTEXT2, 1, GIF_REG_AD);
    AddGifRegisterWrite(&gifWriter, GS_TEXFLUSH, 0);
    AddGifRegisterWrite(&gifWriter, GS_TEX0_2, bits);
    AddGifRegisterWrite(&gifWriter, GS_TEX1_2, GS_TEX1_LCM_FIXED | GS_TEX1_FILTER(GS_FILTER_LINEAR, GS_FILTER_LINEAR));
    AddGifRegisterWrite(&gifWriter, GS_TEST_2, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS));
    BeginGifTag(&gifWriter, GS_PRIM_SPRITE | GS_PRIM_TEXTURED | GS_PRIM_UV | GS_PRIM_CONTEXT2, 5, GIF_REGS5(GIF_REG_UV, GIF_REG_XYZ2, GIF_REG_UV, GIF_REG_XYZ2, GIF_REG_AD));
    s32 right = tex->w << 4;
    s32 bottom = tex->h << 4;
    s32 rightHalf = right + HALF_TEXEL_GS_UNITS;
    s32 bottomHalf = bottom + HALF_TEXEL_GS_UNITS;
    for (s32 i = 1; i >= 0; i--) {
        AddGifUvEntry(&gifWriter, TEXEL_GS_UNITS, HALF_TEXEL_GS_UNITS);
        AddGifXyzEntry(&gifWriter, 0, 0, 0);
        AddGifUvEntry(&gifWriter, right + TEXEL_GS_UNITS, bottomHalf);
        AddGifXyzEntry(&gifWriter, right, bottom, 0);
        AddGifRegisterWrite(&gifWriter, GS_TEXFLUSH, 0);
        AddGifUvEntry(&gifWriter, HALF_TEXEL_GS_UNITS, TEXEL_GS_UNITS);
        AddGifXyzEntry(&gifWriter, 0, 0, 0);
        AddGifUvEntry(&gifWriter, rightHalf, bottom + TEXEL_GS_UNITS);
        AddGifXyzEntry(&gifWriter, right, bottom, 0);
        AddGifRegisterWrite(&gifWriter, GS_TEXFLUSH, 0);
        AddGifUvEntry(&gifWriter, HALF_TEXEL_GS_UNITS, HALF_TEXEL_GS_UNITS);
        AddGifXyzEntry(&gifWriter, HALF_TEXEL_GS_UNITS, HALF_TEXEL_GS_UNITS, 0);
        AddGifUvEntry(&gifWriter, rightHalf, bottomHalf);
        AddGifXyzEntry(&gifWriter, rightHalf, bottomHalf, 0);
        AddGifRegisterWrite(&gifWriter, GS_TEXFLUSH, 0);
    }
    EndGifPacket(&gifWriter);
    WriteVifFlush(&vifWriter);
    WriteVifDirectFromWriter(&vifWriter, &gifWriter);
    DetachPacketBufferCopy(&vifWriter, &self->secondPacketQwc, NULL, &self->secondPacket, PACKET_MEMORY_MODEL);
    PopBackMemoryMark();
}

// CLASS_TEXTURE_RENDER_OBJECT's draw method, when the world is drawn: once BuildTexturePackets has
// a range to draw into, updates the object's attachment frames and queues a deferred request that
// draws its parts (DrawPlacedObjectParts, which sends the two packets) with a transform built from
// the given matrix.
void QueuePlacedObjectDraw(TextureRenderObject* self, void* unused, ScaledTransform* matrix)
{
    if (self->targetProjector) {
        self->descriptor()->updateAttachmentFrames(self, (ParentFrame*)matrix);
        DeferredRequest request;
        FillMemory(&request, 0, sizeof(request));
        request.callback = DrawPlacedObjectParts;
        request.group = DRAW_GROUP_TEXTURE_TARGETS;
        BuildPlacedObjectTransform(self, matrix, &request.block);
        request.textureObject = self;
        QueueDeferredRequest(&request);
    }
}
