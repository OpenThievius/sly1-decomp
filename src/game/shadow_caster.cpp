// SPDX-License-Identifier: CC0-1.0
// The shadow caster (shadow_caster.h) and the packets that draw its shadow into a texture.
#include "common.h"
#include "packet_writer.h"
#include "shadow_caster.h"
#include "font.h"
#include "texture_projector.h"
#include "deferred_request.h"
#include "material.h"
#include "texture_set.h"
#include "functions/active_set_solver.h"
#include "draw_requests.h"
#include "functions/draw_requests.h"
#include "functions/packet_writer.h"
#include "functions/placed_object.h"
#include "functions/texture_upload.h"
#include "gs_registers.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/vif_writer.h"
#include "functions/memory_set.h"
#include "functions/shadow_caster.h"
#include "vu_programs.h"

// The projection constants' float-to-integer form: a coordinate scaled by
// PROJECTION_BIAS_UNIT plus PROJECTION_BIAS (2^33, whose unit in the last place is 1024) is a
// float whose mantissa's low bits hold the coordinate as an integer.
#define PROJECTION_BIAS 8589934592.0f
#define PROJECTION_BIAS_UNIT 1024.0f

// Initializer of the shadow caster.
void InitShadowCaster(ShadowCaster* self)
{
    InitPlacedObject(self);
}

// Builds the packets that go before and after the shadow caster's parts to draw them into its projector's
// texture: the first makes the texture the render target, the second softens the shadow.
void BuildShadowPackets(ShadowCaster* self, TextureProjector* projector)
{
    self->targetProjector = projector;
    if (!projector) {
        return;
    }
    ImageRecord* image = projector->image->textureSets->images[0];
    // Clear the texture to black; its outermost pixels stay so.
    GifWriter gifWriter;
    VifWriter vifWriter;
    Vec4U projectionScale;
    Vec4U projectionOffset;
    Quad4 gifTag;
    PushBackMemoryMark();
    AllocateBackPacketBuffer(&gifWriter, 0x40);
    AllocateBackPacketBuffer(&vifWriter, 0x40);
    WriteVifFlushE(&vifWriter);
    SetupTextureRenderTarget(image, &gifWriter);
    BeginGifTag(&gifWriter, GS_PRIM_SPRITE | GS_PRIM_BLEND | GS_PRIM_CONTEXT2, 3,
                GIF_REGS3(GIF_REG_RGBAQ, GIF_REG_XYZ2, GIF_REG_XYZ2));
    AddGifRgbaEntry(&gifWriter, 0);
    AddGifXyzEntry(&gifWriter, 0, 0, 0);
    AddGifXyzEntry(&gifWriter, image->width << 4, image->height << 4, 0);
    BeginGifTag(&gifWriter, GS_PRIM_CONTEXT2, 1, GIF_REG_AD);
    AddGifRegisterWrite(&gifWriter, GS_SCISSOR_2, GS_SCISSOR(1, image->width - 2, 1, image->height - 2));
    EndGifPacket(&gifWriter);
    WriteVifDirectFromWriter(&vifWriter, &gifWriter);
    // The projection constants of the VU1 programs, for the texture instead of the screen.
    projectionScale.x = (f32)((image->width - 1) * 8) * PROJECTION_BIAS_UNIT;
    projectionScale.y = (f32)((image->height - 1) * 8) * PROJECTION_BIAS_UNIT;
    projectionScale.z = 0;
    projectionOffset.x = (f32)(image->width * 8) * PROJECTION_BIAS_UNIT + PROJECTION_BIAS;
    projectionOffset.y = (f32)(image->height * 8) * PROJECTION_BIAS_UNIT + PROJECTION_BIAS;
    projectionOffset.z = 0;
    WriteVifBaseOffset(&vifWriter, 0, 0);
    WriteVifUnpack(&vifWriter, VIF_UNPACK_V3_32, 1, &projectionScale, VU1_PROJECTION_SCALE);
    WriteVifUnpack(&vifWriter, VIF_UNPACK_V3_32, 1, &projectionOffset, VU1_PROJECTION_OFFSET);
    ClearPacketBuffer(&gifWriter);
    UsePacketBufferMemory(&gifWriter, 1, &gifTag);
    ReserveGifPackedData(&gifWriter, GS_PRIM_TRIANGLE_FAN | GS_PRIM_GOURAUD | GS_PRIM_BLEND | GS_PRIM_CONTEXT2, 0, 3,
                         GIF_REGS3(GIF_REG_ST, GIF_REG_RGBAQ, GIF_REG_XYZF2), NULL);
    WriteVifUnpack(&vifWriter, VIF_UNPACK_V4_32, 1, &gifTag, VU1_CLIP_GIF_TAG);
    DetachPacketBufferCopy(&vifWriter, &self->beginPacketQwc, NULL, &self->beginPacket, PACKET_MEMORY_MODEL);
    PopBackMemoryMark();
    // Soften the shadow: draw the texture over itself, shifted by half and whole texels.
    PushBackMemoryMark();
    ClearPacketBuffer(&gifWriter);
    ClearPacketBuffer(&vifWriter);
    AllocateBackPacketBuffer(&gifWriter, 0x80);
    AllocateBackPacketBuffer(&vifWriter, 0x80);
    u64 tex0 = (image->texWord & ~GS_TEX0(0, 0, 0, 0, 0, 0, GS_TFX_FIELD_MASK)) | GS_TEX0(0, 0, 0, 0, 0, 0, GS_TFX_DECAL);
    BeginGifTag(&gifWriter, GS_PRIM_CONTEXT2, 1, GIF_REG_AD);
    AddGifRegisterWrite(&gifWriter, GS_TEXFLUSH, 0);
    AddGifRegisterWrite(&gifWriter, GS_TEX0_2, tex0);
    AddGifRegisterWrite(&gifWriter, GS_TEX1_2, GS_TEX1_LCM_FIXED | GS_TEX1_FILTER(GS_FILTER_LINEAR, GS_FILTER_LINEAR));
    AddGifRegisterWrite(&gifWriter, GS_TEST_2, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS));
    BeginGifTag(&gifWriter, GS_PRIM_SPRITE | GS_PRIM_TEXTURED | GS_PRIM_UV | GS_PRIM_CONTEXT2, 5,
                GIF_REGS5(GIF_REG_UV, GIF_REG_XYZ2, GIF_REG_UV, GIF_REG_XYZ2, GIF_REG_AD));
    s32 right = image->width << 4;
    s32 bottom = image->height << 4;
    s32 rightHalf = right + HALF_TEXEL_GS_UNITS;
    s32 bottomHalf = bottom + HALF_TEXEL_GS_UNITS;
    for (s32 i = 0; i < 2; i++) {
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
    DetachPacketBufferCopy(&vifWriter, &self->softenPacketQwc, NULL, &self->softenPacket, PACKET_MEMORY_MODEL);
    PopBackMemoryMark();
}

// The shadow caster's draw method: queues the draw of its parts into the texture
// (DrawPlacedObjectParts).
void QueueShadowCasterDraw(ShadowCaster* self, Camera*, FadedTransform* transform)
{
    if (self->targetProjector) {
        self->descriptor()->updateBoneMatrices(self, (ParentFrame*)transform);
        DeferredRequest request;
        FillMemory(&request, 0, sizeof(request));
        request.callback = DrawPlacedObjectParts;
        request.group = DRAW_GROUP_TEXTURE_TARGETS;
        BuildPlacedObjectTransform(self, transform, &request.transform);
        request.shadowCaster = self;
        QueueDeferredRequest(&request);
    }
}
