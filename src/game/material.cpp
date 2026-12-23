// SPDX-License-Identifier: CC0-1.0
// The level's graphics: its images, palettes and materials, the GS packets that set up each material's
// passes, the cursors that pick a material's frame or texture coordinates, and the eight types of
// animator that move them.
#include "common.h"
#include "game_clock.h"
#include "material.h"
#include "packet_writer.h"
#include "font.h"
#include "shapes.h"
#include "base_object.h"
#include "placed_object.h"
#include "camera.h"
#include "vu0.h"
#include "texture_set.h"
#include "texture_upload_packet.h"
#include "bump_allocator.h"
#include "functions/material.h"
#include "functions/buffered_stream.h"
#include "functions/font.h"
#include "functions/heap.h"
#include "functions/screen_element_set.h"
#include "functions/placed_object_model.h"
#include "functions/packet_writer.h"
#include "functions/texture_upload.h"
#include "functions/math_helpers.h"
#include "functions/particle_system.h"
#include "functions/game_progress.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/camera.h"
#include "functions/class_descriptors.h"
#include "functions/display.h"
#include "functions/float_remainder.h"
#include "functions/memory_set.h"
#include "functions/round_down.h"
#include "functions/world.h"
#include "model_part.h"
#include "model_part_request.h"
#include "gs_registers.h"
#include "gs_display.h"
#include "math_constants.h"
#include "scalar_math.h"

// The image groups of the warp pages, one for each episode (WarpPage::episode): bits of an image mask
// with IMAGE_MASK_WARP_PAGE.
#define WARP_PAGE_IMAGE_GROUP_COUNT 6

// The bytes of each record in the level data (LoadGraphics fills in the rest).
#define PALETTE_STREAM_SIZE 12
#define IMAGE_STREAM_SIZE 20
#define MATERIAL_STREAM_SIZE 20
#define TEXTURE_SET_STREAM_SIZE 6
#define ANIMATOR_PARAMS_STREAM_SIZE 28

// The palette index of an image without a palette, in the level data's texture sets.
#define TEXTURE_PALETTE_NONE 0xFFFF

// The passes of the materials drawn in more than one (Material::passCount). A lit material's are also
// the palettes its texture sets hold for each image.
#define LIT_MATERIAL_PASS_COUNT 3
#define VOLUME_MATERIAL_PASS_COUNT 4

// The alpha test's reference value in the textured packets' TEST registers.
#define MATERIAL_ALPHA_REF 0x7E
// A FIX blend factor of 1.0 (the GS reads alpha 0x80 as one).
#define BLEND_FIX_ONE 0x80

// AnimatorParams::phase of an angle-frame animator that starts at a random phase (the largest float).
#define ANGLE_PHASE_RANDOM F32_MAX

// RGBAQ's value written whole: the color and the bits of q.
#define GS_RGBAQ_BITS(r, g, b, a, qBits) \
    ((u64)(r) | (u64)(g) << 8 | (u64)(b) << 16 | (u64)(a) << 24 | (u64)(qBits) << 32)

// The value of a GS texture register, with the fields of TEX1 and CLAMP that are set here.
union GifWord {
    u64 bits;
    struct {
        u64 lcm : 1;    // the level of detail from K alone
        u64 : 4;
        u64 mmag : 1;   // the filter of a magnified texture
        u64 mmin : 3;   // the filter of a minified texture
    } tex1;
    struct {
        u64 wms : 2;    // how u wraps
        u64 wmt : 2;    // how v wraps
    } clamp;
};

// The level's materials, images and palettes.
s32 g_materialCount = 0;
Material* g_materials = NULL;
s32 g_imageCount = 0;
ImageRecord* g_images = NULL;
s32 g_paletteCount = 0;
PaletteRecord* g_palettes = NULL;
s32 g_imageSlotCount = 0;
s32 g_paletteSlotCount = 0;
s32 g_activeImageMask = 0;
MaterialCursor* g_pendingCursors = NULL;
void* g_warpPageImageUploads[WARP_PAGE_IMAGE_GROUP_COUNT] = {NULL};
void* g_skyImagesPacket = NULL;
s32 g_materialAnimatorCount = 0;
MaterialAnimator** g_materialAnimators = NULL;
MaterialCursor* g_lastPendingCursor = NULL;

// The TEX0 value of a texture set's image with the palette of a pass, when it has one.
u64 GetTextureTex0(TextureSet* textures, s32 frame, s32 pass)
{
    ImageRecord* image = textures->images[frame];
    s32 palettesPerImage = (textures->material->kind == MATERIAL_KIND_LIT) ? LIT_MATERIAL_PASS_COUNT : 1;
    PaletteRecord* palette = textures->palettes[frame * palettesPerImage + pass];
    u64 bits = image->texWord;
    if (palette) {
        bits |= palette->texWord;
    }
    return bits;
}

// Adds to a packet the texture set-up of a material's frame and pass: TEX0, TEX1 (bilinear) and CLAMP,
// in the drawing context the kind of material is drawn in.
void AddTextureRegisters(TextureSet* textures, s32 frame, s32 pass, s32 materialKind, GifWriter* packet)
{
    GifWord tex0;
    GifWord tex1;
    GifWord tex2;       // unused
    GifWord miptbp1;    // unused
    GifWord clamp;
    s32 inContext1 = materialKind ^ MATERIAL_KIND_RENDER_TO_TEXTURE;

    FillMemory(&tex0, 0, sizeof(tex0));
    FillMemory(&tex1, 0, sizeof(tex1));
    FillMemory(&tex2, 0, sizeof(tex2));
    FillMemory(&miptbp1, 0, sizeof(miptbp1));
    FillMemory(&clamp, 0, sizeof(clamp));

    // TEX0: the image and its palette.
    tex0.bits = GetTextureTex0(textures, frame, pass);
    AddGifRegisterWrite(packet, inContext1 ? GS_TEX0_1 : GS_TEX0_2, tex0.bits);

    // TEX1: a fixed level of detail, bilinear both ways.
    tex1.tex1.lcm = 1;
    tex1.tex1.mmag = GS_FILTER_LINEAR;
    tex1.tex1.mmin = GS_FILTER_LINEAR;
    AddGifRegisterWrite(packet, inContext1 ? GS_TEX1_1 : GS_TEX1_2, tex1.bits);

    // CLAMP: each axis clamps when the set says so, else repeats.
    if (textures->flags & TEXTURE_SET_CLAMP_U) {
        clamp.clamp.wms = GS_WRAP_CLAMP;
    }
    if (textures->flags & TEXTURE_SET_CLAMP_V) {
        clamp.clamp.wmt = GS_WRAP_CLAMP;
    }
    AddGifRegisterWrite(packet, inContext1 ? GS_CLAMP_1 : GS_CLAMP_2, clamp.bits);
}

// Reads a palette: its data offset becomes an address in the level's texture data, and its size is
// worked out in quadwords (four bytes a color).
void ReadPalette(BufferedStream* stream, PaletteRecord* palette)
{
    ReadStreamBytes(stream, PALETTE_STREAM_SIZE, palette);
    palette->data = g_levelImageData + palette->dataOffset;
    palette->blockCount = (palette->colorCount * 4u + 15) >> 4;
}

// Reads the level's palettes and finds how many an upload packet needs room for: the resident ones are
// sent apart from the others.
void LoadPalettes(BufferedStream* stream)
{
    g_paletteCount = ReadStreamU16(stream);
    g_palettes = (PaletteRecord*)AllocateZeroedFrontMemory(g_paletteCount * sizeof(PaletteRecord));
    g_paletteSlotCount = 0;
    for (s32 i = 0; i < g_paletteCount; i++) {
        ReadPalette(stream, &g_palettes[i]);
        if (g_palettes[i].flags & IMAGE_MASK_RESIDENT) {
            g_paletteSlotCount++;
        }
    }
    if (g_paletteSlotCount < g_paletteCount - g_paletteSlotCount) {
        g_paletteSlotCount = g_paletteCount - g_paletteSlotCount;
    }
}

// Reads an image, as ReadPalette does a palette.
void ReadImage(BufferedStream* stream, ImageRecord* image)
{
    ReadStreamBytes(stream, IMAGE_STREAM_SIZE, image);
    image->data = g_levelImageData + image->dataOffset;
    image->blockCount = (image->bytes + 0xF) >> 4;
}

// Reads the level's images, as LoadPalettes does the palettes.
void LoadImages(BufferedStream* stream)
{
    g_imageCount = ReadStreamU16(stream);
    g_images = (ImageRecord*)AllocateZeroedFrontMemory(g_imageCount * sizeof(ImageRecord));
    g_imageSlotCount = 0;
    for (s32 i = 0; i < g_imageCount; i++) {
        ReadImage(stream, &g_images[i]);
        if (g_images[i].flags & IMAGE_MASK_RESIDENT) {
            g_imageSlotCount++;
        }
    }
    if (g_imageSlotCount < g_imageCount - g_imageSlotCount) {
        g_imageSlotCount = g_imageCount - g_imageSlotCount;
    }
}

// Reads the level's fonts.
void LoadFonts(BufferedStream* stream)
{
    g_fontCount = ReadStreamU16(stream);
    g_fontRecords = new Font[g_fontCount];
    for (s32 i = 0; i < g_fontCount; i++) {
        LoadFont(&g_fontRecords[i], stream);
        g_fontRecords[i].uploadMask = 1 << i;
    }
    g_defaultFont = GetFontById(FONT_ID_DEFAULT);
}

// Reads a texture set of a material: a 6-byte header, then its images and palettes, each an index.
void ReadTextureSet(BufferedStream* stream, TextureSet* textures)
{
    ReadStreamBytes(stream, TEXTURE_SET_STREAM_SIZE, textures);
    if (textures->imageCount != 0) {
        textures->images = (ImageRecord**)AllocateFrontMemory(textures->imageCount * sizeof(ImageRecord*));
        for (s32 i = 0; i < textures->imageCount; i++) {
            textures->images[i] = &g_images[ReadStreamU16(stream)];
        }
    }
    if (textures->paletteCount != 0) {
        textures->palettes = (PaletteRecord**)AllocateFrontMemory(textures->paletteCount * sizeof(PaletteRecord*));
        for (s32 i = 0; i < textures->paletteCount; i++) {
            const s32 index = ReadStreamU16(stream);
            if (index == TEXTURE_PALETTE_NONE) {
                textures->palettes[i] = NULL;
            } else {
                textures->palettes[i] = &g_palettes[index];
            }
        }
    }
}

// Makes room for a pass's packets, one for each of the material's frames.
static inline void AllocatePassFrames(Material* material, MaterialPass* pass, s32 frameQuadwords)
{
    pass->frameQuadwords = frameQuadwords;
    pass->frames = (Quad16*)AllocateZeroedFrontMemory(material->frameCount * frameQuadwords * sizeof(Quad16));
}

// Loads the level's graphics (LoadWorld): palettes, images, materials with their animators, and fonts;
// then sends what stays in GS memory and builds the packets that send the rest.
void LoadGraphics(BufferedStream* stream)
{
    BumpAllocator residentBlocks;

    LoadPalettes(stream);
    LoadImages(stream);
    g_materialCount = ReadStreamU16(stream);
    g_materials = (Material*)AllocateZeroedFrontMemory(g_materialCount * sizeof(Material));
    g_materialAnimatorCount = ReadStreamU16(stream);
    g_materialAnimators = (MaterialAnimator**)AllocateZeroedFrontMemory(g_materialAnimatorCount * sizeof(MaterialAnimator*));
    MaterialAnimator** nextAnimator = g_materialAnimators;
    for (s32 i = 0; i < g_materialCount; i++) {
        // The material, its animator (if it has one) and its texture sets.
        Material* material = &g_materials[i];
        ReadStreamBytes(stream, MATERIAL_STREAM_SIZE, material);
        material->animator = ReadAnimator(stream);
        if (material->animator) {
            material->animator->cursor.material = material;
            *nextAnimator++ = material->animator;
        }
        material->textureSets = (TextureSet*)AllocateZeroedFrontMemory(material->textureSetCount * sizeof(TextureSet));
        for (s32 j = 0; j < material->textureSetCount; j++) {
            TextureSet* textures = &material->textureSets[j];
            ReadTextureSet(stream, textures);
            textures->material = material;
        }
        material->frameCount = material->textureSets->imageCount;

        switch (material->kind) {
        case MATERIAL_KIND_LIT:
            material->passCount = LIT_MATERIAL_PASS_COUNT;
            break;
        case MATERIAL_KIND_UNLIT:
        case MATERIAL_KIND_PROJECTED_SHADOW:
        case MATERIAL_KIND_PROJECTED_LIGHT:
        case MATERIAL_KIND_RENDER_TO_TEXTURE:
        case MATERIAL_KIND_SKY:
        case MATERIAL_KIND_OVERLAY:
        case MATERIAL_KIND_WARP_PAGE:
        case MATERIAL_KIND_DEST_ALPHA_MASK:
        case MATERIAL_KIND_DEST_ALPHA_BLEND:
            material->passCount = 1;
            break;
        case MATERIAL_KIND_VOLUME:
            material->passCount = VOLUME_MATERIAL_PASS_COUNT;
            break;
        }
        material->passes = (MaterialPass*)AllocateZeroedFrontMemory(material->passCount * sizeof(MaterialPass));

        // Each packet has the quadwords BuildMaterialPackets writes in it.
        MaterialPass* pass = material->passes;
        switch (material->kind) {
        case MATERIAL_KIND_UNLIT:
        case MATERIAL_KIND_SKY:
        case MATERIAL_KIND_OVERLAY:
        case MATERIAL_KIND_WARP_PAGE:
        case MATERIAL_KIND_DEST_ALPHA_BLEND:
            AllocatePassFrames(material, pass, 8);
            break;
        case MATERIAL_KIND_VOLUME: {
            s32 textureQuadwords = (material->flags & MATERIAL_FLAG_TEXTURED) ? 3 : 0;
            AllocatePassFrames(material, pass, textureQuadwords + 5);
            pass++;
            AllocatePassFrames(material, pass, 5);
            pass++;
            AllocatePassFrames(material, pass, 7);
            pass++;
            AllocatePassFrames(material, pass, 4);
            break;
        }
        case MATERIAL_KIND_PROJECTED_SHADOW:
        case MATERIAL_KIND_PROJECTED_LIGHT:
            AllocatePassFrames(material, pass, 6);
            break;
        case MATERIAL_KIND_LIT:
            AllocatePassFrames(material, pass, 8);
            pass++;
            AllocatePassFrames(material, pass, 8);
            pass++;
            AllocatePassFrames(material, pass, 8);
            break;
        case MATERIAL_KIND_RENDER_TO_TEXTURE:
            AllocatePassFrames(material, pass, 7);
            break;
        case MATERIAL_KIND_DEST_ALPHA_MASK:
            // It shows no image, so it has one frame.
            pass->frameQuadwords = 4;
            pass->frames = (Quad16*)AllocateZeroedFrontMemory(4 * sizeof(Quad16));
            break;
        }
    }

    LoadFonts(stream);
    // The animators look up the materials they move, now that all are read.
    for (s32 k = 0; k < g_materialAnimatorCount; k++) {
        g_materialAnimators[k]->methods->bind(g_materialAnimators[k]);
    }

    // The resident images go first in GS memory; the rest of it is for the visibility areas' images.
    InitBumpAllocator(&residentBlocks, GS_IMAGE_BLOCK_START, GS_MEMORY_BLOCKS);
    PlaceMaskedImages(IMAGE_MASK_RESIDENT, &residentBlocks, NULL);
    BuildMaterialPackets(IMAGE_MASK_RESIDENT);
    InitBumpAllocator(&g_levelImageAllocator, residentBlocks.next, GS_MEMORY_BLOCKS);
    UploadAllFontImages();
    SetUpScreenElements();
    for (s32 group = 0; group < WARP_PAGE_IMAGE_GROUP_COUNT; group++) {
        g_warpPageImageUploads[group] = BuildMaskedImagesVifPacket((1 << group) | IMAGE_MASK_WARP_PAGE);
    }
    g_skyImagesPacket = BuildMaskedImagesGifPacket(IMAGE_MASK_SKY);
}

// Sends the resident images to the GS again (with a scratch allocator over the image blocks) and
// forgets the active image mask, so the next SwitchActiveImageMask sends its images too.
void SendResidentImages(void)
{
    BumpAllocator scratch;
    InitBumpAllocator(&scratch, GS_IMAGE_BLOCK_START, GS_MEMORY_BLOCKS);
    UploadMaskedImages(IMAGE_MASK_RESIDENT, &scratch);
    g_activeImageMask = 0;
}

// Applies the moved cursors; then, when the camera has come to other visibility areas, sends their
// images to GS memory in place of the last ones' and rebuilds the packets that point at them.
void SwitchActiveImageMask(s32 mask)
{
    FlushCursors();
    if (mask != g_activeImageMask) {
        ResetBumpAllocator(&g_levelImageAllocator);
        UploadMaskedImages(mask, &g_levelImageAllocator);
        BuildMaterialPackets(mask);
        RemakePacketCopies();
        RebuildParticleTexturesInAreas(mask);
        g_displayFieldMode = DISPLAY_FIELD_MODE_CORRECT;
        g_activeImageMask = mask;
    }
}

// Starts the packet of a pass's frame, in its place.
static inline void StartFramePacket(GifWriter* packet, MaterialPass* pass, s32 frame)
{
    UsePacketBufferMemory(packet, pass->frameQuadwords, pass->frames + frame * pass->frameQuadwords);
}

// Closes the packet and starts the same frame's of the next pass.
static inline void StartNextFramePacket(GifWriter* packet, MaterialPass* pass, s32 frame)
{
    CloseDmaTag(packet);
    ClearPacketBuffer(packet);
    UsePacketBufferMemory(packet, pass->frameQuadwords, pass->frames + frame * pass->frameQuadwords);
}

// The primitives the vertices are drawn as: Gouraud-shaded, blended strips and fans, ORed with their
// texture, fog or context flags.
#define FRAME_STRIP (GS_PRIM_TRIANGLE_STRIP | GS_PRIM_GOURAUD | GS_PRIM_BLEND)
#define FRAME_FAN (GS_PRIM_TRIANGLE_FAN | GS_PRIM_GOURAUD | GS_PRIM_BLEND)
// The register lists of a textured vertex, and of a position after two unused words.
#define TEXTURED_VERTEX GIF_REGS3(GIF_REG_ST, GIF_REG_RGBAQ, GIF_REG_XYZF2)
#define POSITION_VERTEX GIF_REGS3(GIF_REG_NOP, GIF_REG_NOP, GIF_REG_XYZF2)
// ALPHA's (Cs - Cs) * As + Cs: the source alone, not blended.
#define GS_ALPHA_SOURCE_ONLY GS_ALPHA(GS_BLEND_SOURCE, GS_BLEND_SOURCE, GS_BLEND_SOURCE, GS_BLEND_SOURCE)
// ALPHA's (0 - 0) * FIX + Cd: the destination's color kept (only alpha and depth are drawn).
#define GS_ALPHA_KEEP_DEST GS_ALPHA(GS_BLEND_ZERO, GS_BLEND_ZERO, GS_BLEND_FIX, GS_BLEND_DEST)

// Builds the packets of the materials whose images the mask puts in GS memory: for each frame of each
// pass, the alpha and depth test, the blend, the fog color and the texture, with GIF tags reserved for
// the vertices drawn after them.
void BuildMaterialPackets(s32 mask)
{
    u64 test;
    u64 blendB;

    if (mask == 0) {
        return;
    }
    for (s32 i = 0; i < g_materialCount; i++) {
        Material* material = &g_materials[i];
        if ((material->imageMask & mask) != mask) {
            continue;
        }
        for (s32 frame = 0; frame < material->frameCount; frame++) {
            MaterialPass* pass = material->passes;
            switch (material->kind) {
            case MATERIAL_KIND_UNLIT:
            case MATERIAL_KIND_SKY:
            case MATERIAL_KIND_OVERLAY:
            case MATERIAL_KIND_WARP_PAGE:
            case MATERIAL_KIND_DEST_ALPHA_BLEND: {
                GifWriter packet;
                StartFramePacket(&packet, pass, frame);
                ReserveGifPackedData(&packet, FRAME_STRIP | GS_PRIM_TEXTURED | GS_PRIM_FOG, 0, 3, TEXTURED_VERTEX, NULL);
                BeginGifTag(&packet, 0, 1, GIF_REG_AD);
                if (material->kind == MATERIAL_KIND_DEST_ALPHA_BLEND) {
                    AddGifRegisterWrite(&packet, GS_TEST_1,
                                        GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_RGB_ONLY, 0, 0, 1, GS_ZTEST_GEQUAL));
                    AddGifRegisterWrite(&packet, GS_ALPHA_1,
                                        GS_ALPHA(GS_BLEND_DEST, GS_BLEND_SOURCE, GS_BLEND_DEST, GS_BLEND_SOURCE));
                } else if (material->flags & MATERIAL_FLAG_OPAQUE) {
                    AddGifRegisterWrite(&packet, GS_TEST_1,
                                        GS_TEST(1, GS_ATEST_GEQUAL, 1, GS_AFAIL_KEEP, 0, 0, 1, GS_ZTEST_GREATER));
                    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA_SOURCE_ONLY);
                } else if (material->flags & MATERIAL_FLAG_NO_DEPTH_WRITE) {
                    test = GS_TEST(1, GS_ATEST_NEVER, 0,
                                   (u64)((material->flags & MATERIAL_FLAG_KEEP_DEST_ALPHA) ? GS_AFAIL_RGB_ONLY
                                                                                          : GS_AFAIL_FRAME_ONLY),
                                   0, 0, 1, (material->kind != MATERIAL_KIND_UNLIT) ? GS_ZTEST_ALWAYS : GS_ZTEST_GREATER);
                    AddGifRegisterWrite(&packet, GS_TEST_1, test);
                    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA_SOURCE_ONLY);
                } else if (material->flags & MATERIAL_FLAG_INVERSE_BLEND) {
                    test = GS_TEST(1, (material->kind == MATERIAL_KIND_UNLIT) ? GS_ATEST_GEQUAL : GS_ATEST_NEVER,
                                   MATERIAL_ALPHA_REF,
                                   (u64)((material->flags & MATERIAL_FLAG_KEEP_DEST_ALPHA) ? GS_AFAIL_RGB_ONLY
                                                                                          : GS_AFAIL_FRAME_ONLY),
                                   0, 0, 1,
                                   (material->kind == MATERIAL_KIND_UNLIT) ? GS_ZTEST_GREATER : GS_ZTEST_ALWAYS);
                    AddGifRegisterWrite(&packet, GS_TEST_1, test);
                    // (Cd - B) * As + Cs, B the source or (additive) zero.
                    blendB = (material->flags & MATERIAL_FLAG_ADDITIVE) ? GS_BLEND_ZERO : GS_BLEND_SOURCE;
                    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA(GS_BLEND_DEST, blendB, GS_BLEND_SOURCE, GS_BLEND_SOURCE));
                } else {
                    test = GS_TEST(1, (material->kind == MATERIAL_KIND_UNLIT) ? GS_ATEST_GEQUAL : GS_ATEST_NEVER,
                                   MATERIAL_ALPHA_REF,
                                   (u64)((material->flags & MATERIAL_FLAG_KEEP_DEST_ALPHA) ? GS_AFAIL_RGB_ONLY
                                                                                          : GS_AFAIL_FRAME_ONLY),
                                   0, 0, 1,
                                   (material->kind == MATERIAL_KIND_UNLIT) ? GS_ZTEST_GREATER : GS_ZTEST_ALWAYS);
                    AddGifRegisterWrite(&packet, GS_TEST_1, test);
                    // (Cs - B) * As + Cd, B the destination (a mix) or (additive) zero.
                    blendB = (material->flags & MATERIAL_FLAG_ADDITIVE) ? GS_BLEND_ZERO : GS_BLEND_DEST;
                    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA(GS_BLEND_SOURCE, blendB, GS_BLEND_SOURCE, GS_BLEND_DEST));
                }
                AddGifRegisterWrite(&packet, GS_FOGCOL, g_camera->fogColor.word);
                AddTextureRegisters(material->textureSets, frame, 0, material->kind, &packet);
                CloseDmaTag(&packet);
                break;
            }
            // A volume is drawn through marks in the frame's alpha: the first pass clears the alpha
            // (drawing the image, if the volume has one), the second sets it, and the third lays the
            // volume's color where it is clear. The last has the tags of the fans clipping makes.
            case MATERIAL_KIND_VOLUME: {
                GifWriter packet;
                StartFramePacket(&packet, pass, frame);
                if (material->flags & MATERIAL_FLAG_TEXTURED) {
                    ReserveGifPackedData(&packet, FRAME_STRIP | GS_PRIM_TEXTURED | GS_PRIM_FOG, 0, 3, TEXTURED_VERTEX, NULL);
                    BeginGifTag(&packet, 0, 1, GIF_REG_AD);
                    AddGifRegisterWrite(&packet, GS_TEST_1,
                                        GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_GREATER));
                    blendB = (material->flags & MATERIAL_FLAG_ADDITIVE) ? GS_BLEND_ZERO : GS_BLEND_DEST;
                    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA(GS_BLEND_SOURCE, blendB, GS_BLEND_SOURCE, GS_BLEND_DEST));
                    AddGifRegisterWrite(&packet, GS_FOGCOL, g_camera->fogColor.word);
                    AddTextureRegisters(material->textureSets, frame, 0, material->kind, &packet);
                } else {
                    ReserveGifPackedData(&packet, FRAME_STRIP, 0, 3, POSITION_VERTEX, NULL);
                    BeginGifTag(&packet, 0, 1, GIF_REG_AD);
                    AddGifRegisterWrite(&packet, GS_TEST_1,
                                        GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_GREATER));
                    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA_KEEP_DEST);
                    AddGifRegisterWrite(&packet, GS_RGBAQ, GS_RGBAQ_BITS(0x20, 0, 0, 0, 1));
                }
                pass++;
                StartNextFramePacket(&packet, pass, frame);
                ReserveGifPackedData(&packet, FRAME_STRIP, 0, 3, POSITION_VERTEX, NULL);
                BeginGifTag(&packet, 0, 1, GIF_REG_AD);
                AddGifRegisterWrite(&packet, GS_TEST_1,
                                    GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_GREATER));
                AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA_KEEP_DEST);
                AddGifRegisterWrite(&packet, GS_RGBAQ, GS_RGBAQ_BITS(0, 0x20, 0, 0x80, 1));
                pass++;
                StartNextFramePacket(&packet, pass, frame);
                ReserveGifPackedData(&packet, FRAME_STRIP | GS_PRIM_FOG, 0, 3, POSITION_VERTEX, NULL);
                BeginGifTag(&packet, 0, 5, GIF_REGS5(GIF_REG_AD, GIF_REG_AD, GIF_REG_AD, GIF_REG_ST, GIF_REG_RGBAQ));
                AddGifRegisterWrite(&packet, GS_TEST_1,
                                    GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 1, 0, 1, GS_ZTEST_GREATER));
                blendB = (material->flags & MATERIAL_FLAG_ADDITIVE) ? GS_BLEND_ZERO : GS_BLEND_DEST;
                AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA(GS_BLEND_SOURCE, blendB, GS_BLEND_SOURCE, GS_BLEND_DEST));
                AddGifRegisterWrite(&packet, GS_FOGCOL, g_camera->fogColor.word);
                AddGifStEntry(&packet, 0.0f, 0.0f, 1.0f);
                Rgba halfColor;
                halfColor.r = (material->volumeColor[0] + 1) >> 1;
                halfColor.g = (material->volumeColor[1] + 1) >> 1;
                halfColor.b = (material->volumeColor[2] + 1) >> 1;
                halfColor.a = (material->volumeColor[3] + 1) >> 1;
                AddGifRgbaEntry(&packet, halfColor.word);
                pass++;
                StartNextFramePacket(&packet, pass, frame);
                if (material->flags & MATERIAL_FLAG_TEXTURED) {
                    ReserveGifPackedData(&packet, FRAME_FAN | GS_PRIM_TEXTURED | GS_PRIM_FOG, 0, 3, TEXTURED_VERTEX, NULL);
                } else {
                    ReserveGifPackedData(&packet, FRAME_FAN, 0, 3, POSITION_VERTEX, NULL);
                }
                ReserveGifPackedData(&packet, FRAME_FAN | GS_PRIM_FOG, 0, 3, POSITION_VERTEX, NULL);
                if (material->flags & MATERIAL_FLAG_TEXTURED) {
                    ReserveGifPackedData(&packet, FRAME_FAN | GS_PRIM_TEXTURED, 0, 1, GIF_REG_XYZF2, NULL);
                } else {
                    ReserveGifPackedData(&packet, FRAME_FAN, 0, 1, GIF_REG_XYZF2, NULL);
                }
                ReserveGifPackedData(&packet, FRAME_FAN, 0, 1, GIF_REG_XYZF2, NULL);
                CloseDmaTag(&packet);
                break;
            }
            // No tags are reserved: the projected image is drawn with the vertices of what it falls on,
            // where the frame's alpha lets it.
            case MATERIAL_KIND_PROJECTED_SHADOW:
            case MATERIAL_KIND_PROJECTED_LIGHT: {
                GifWriter packet;
                StartFramePacket(&packet, pass, frame);
                BeginGifTag(&packet, 0, 1, GIF_REG_AD);
                AddGifRegisterWrite(&packet, GS_TEST_1,
                                    GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_RGB_ONLY, 1, 1, 1, GS_ZTEST_GEQUAL));
                if (material->kind == MATERIAL_KIND_PROJECTED_SHADOW) {
                    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA_NORMAL);
                } else {
                    AddGifRegisterWrite(&packet, GS_ALPHA_1,
                                        GS_ALPHA(GS_BLEND_DEST, GS_BLEND_ZERO, GS_BLEND_SOURCE, GS_BLEND_DEST));
                }
                AddTextureRegisters(material->textureSets, frame, 0, material->kind, &packet);
                packet.Close(1);
                break;
            }
            // The image, fogged; then the image with its other two palettes added over it, unfogged. The
            // last pass can take another material's images.
            case MATERIAL_KIND_LIT: {
                GifWriter packet;
                StartFramePacket(&packet, pass, frame);
                ReserveGifPackedData(&packet, FRAME_STRIP | GS_PRIM_TEXTURED | GS_PRIM_FOG, 0, 4,
                                     GIF_REGS4(GIF_REG_ST, GIF_REG_RGBAQ, GIF_REG_NOP, GIF_REG_XYZF2), NULL);
                BeginGifTag(&packet, 0, 1, GIF_REG_AD);
                if (material->flags & MATERIAL_FLAG_OPAQUE) {
                    AddGifRegisterWrite(&packet, GS_TEST_1, GS_TEST(0, 0, 0, 0, 0, 0, 1, GS_ZTEST_GREATER));
                    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA_SOURCE_ONLY);
                } else {
                    AddGifRegisterWrite(&packet, GS_TEST_1,
                                        (material->flags & MATERIAL_FLAG_KEEP_DEST_ALPHA)
                                            ? GS_TEST(1, GS_ATEST_GEQUAL, MATERIAL_ALPHA_REF, GS_AFAIL_RGB_ONLY, 0, 0, 1,
                                                      GS_ZTEST_GREATER)
                                            : GS_TEST(1, GS_ATEST_GEQUAL, MATERIAL_ALPHA_REF, GS_AFAIL_FRAME_ONLY, 0, 0, 1,
                                                      GS_ZTEST_GREATER));
                    blendB = (material->flags & MATERIAL_FLAG_ADDITIVE) ? GS_BLEND_ZERO : GS_BLEND_DEST;
                    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA(GS_BLEND_SOURCE, blendB, GS_BLEND_SOURCE, GS_BLEND_DEST));
                }
                AddGifRegisterWrite(&packet, GS_FOGCOL, g_camera->fogColor.word);
                AddTextureRegisters(material->textureSets, frame, 0, material->kind, &packet);
                pass++;
                StartNextFramePacket(&packet, pass, frame);
                ReserveGifPackedData(&packet, FRAME_STRIP | GS_PRIM_TEXTURED | GS_PRIM_FOG, 0, 4,
                                     GIF_REGS4(GIF_REG_ST, GIF_REG_NOP, GIF_REG_RGBAQ, GIF_REG_XYZF2), NULL);
                BeginGifTag(&packet, 0, 1, GIF_REG_AD);
                AddGifRegisterWrite(&packet, GS_TEST_1,
                                    GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_RGB_ONLY, 0, 0, 1, GS_ZTEST_GEQUAL));
                // Added: Cs * 1.0 + Cd when opaque, else Cs * As + Cd.
                if (material->flags & MATERIAL_FLAG_OPAQUE) {
                    AddGifRegisterWrite(&packet, GS_ALPHA_1,
                                        GS_ALPHA_FIX(GS_BLEND_SOURCE, GS_BLEND_ZERO, GS_BLEND_FIX, GS_BLEND_DEST, BLEND_FIX_ONE));
                } else {
                    AddGifRegisterWrite(&packet, GS_ALPHA_1,
                                        GS_ALPHA(GS_BLEND_SOURCE, GS_BLEND_ZERO, GS_BLEND_SOURCE, GS_BLEND_DEST));
                }
                AddGifRegisterWrite(&packet, GS_FOGCOL, 0);
                AddTextureRegisters(material->textureSets, frame, 1, material->kind, &packet);
                pass++;
                StartNextFramePacket(&packet, pass, frame);
                ReserveGifPackedData(&packet, FRAME_STRIP | GS_PRIM_TEXTURED | GS_PRIM_FOG, 0, 4,
                                     GIF_REGS4(GIF_REG_ST, GIF_REG_RGBAQ, GIF_REG_NOP, GIF_REG_XYZF2), NULL);
                BeginGifTag(&packet, 0, 1, GIF_REG_AD);
                AddGifRegisterWrite(&packet, GS_TEST_1,
                                    GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_RGB_ONLY, 0, 0, 1, GS_ZTEST_GEQUAL));
                if (material->flags & MATERIAL_FLAG_OPAQUE) {
                    AddGifRegisterWrite(&packet, GS_ALPHA_1,
                                        GS_ALPHA_FIX(GS_BLEND_SOURCE, GS_BLEND_ZERO, GS_BLEND_FIX, GS_BLEND_DEST, BLEND_FIX_ONE));
                } else {
                    AddGifRegisterWrite(&packet, GS_ALPHA_1,
                                        GS_ALPHA(GS_BLEND_SOURCE, GS_BLEND_ZERO, GS_BLEND_SOURCE, GS_BLEND_DEST));
                }
                AddGifRegisterWrite(&packet, GS_FOGCOL, 0);
                Material* thirdPassMaterial = FindMaterial(material->thirdPassMaterialKey);
                if (thirdPassMaterial) {
                    AddTextureRegisters(thirdPassMaterial->textureSets, frame, 0, material->kind, &packet);
                } else {
                    AddTextureRegisters(material->textureSets, frame, 2, material->kind, &packet);
                }
                CloseDmaTag(&packet);
                break;
            }
            case MATERIAL_KIND_RENDER_TO_TEXTURE: {
                GifWriter packet;
                StartFramePacket(&packet, pass, frame);
                ReserveGifPackedData(&packet, FRAME_STRIP | GS_PRIM_CONTEXT2, 0, 3, TEXTURED_VERTEX, NULL);
                BeginGifTag(&packet, 0, 1, GIF_REG_AD);
                AddGifRegisterWrite(&packet, GS_TEST_2,
                                    GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS));
                AddGifRegisterWrite(&packet, GS_ALPHA_2, GS_ALPHA_NORMAL);
                AddTextureRegisters(material->textureSets, frame, 0, material->kind, &packet);
                CloseDmaTag(&packet);
                break;
            }
            // Only the vertices' alpha is drawn; the color there stays.
            case MATERIAL_KIND_DEST_ALPHA_MASK: {
                GifWriter packet;
                StartFramePacket(&packet, pass, frame);
                ReserveGifPackedData(&packet, FRAME_STRIP, 0, 3, GIF_REGS3(GIF_REG_NOP, GIF_REG_RGBAQ, GIF_REG_XYZF2), NULL);
                BeginGifTag(&packet, 0, 1, GIF_REG_AD);
                AddGifRegisterWrite(&packet, GS_TEST_1,
                                    GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_GEQUAL));
                AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA_KEEP_DEST);
                CloseDmaTag(&packet);
                break;
            }
            }
        }
    }
}

// Forgets the level's graphics when it is unloaded.
void ResetGraphics(void)
{
    g_materialCount = 0;
    g_materials = NULL;
    g_imageCount = 0;
    g_images = NULL;
    g_paletteCount = 0;
    g_palettes = NULL;
    g_defaultFont = NULL;
    g_fontCount = 0;
    g_fontRecords = NULL;
    FillMemory(g_fonts, 0, sizeof(g_fonts));
    g_activeImageMask = 0;
    g_materialAnimatorCount = 0;
    g_materialAnimators = NULL;
    g_pendingCursors = NULL;
    g_lastPendingCursor = NULL;
    FillMemory(g_warpPageImageUploads, 0, sizeof(g_warpPageImageUploads));
    g_skyImagesPacket = NULL;
    InitPacketCopies();
}

// Converts a color from red, green and blue (0 to 1, clamped) to hue (degrees, -1 for a gray),
// saturation and value (0 to 1).
void ConvertRgbToHsv(Vec4* rgb, Vec4* hsv)
{
    f32 r = ClampBetween(rgb->x, 0.0f, 1.0f);
    f32 g = ClampBetween(rgb->y, 0.0f, 1.0f);
    f32 b = ClampBetween(rgb->z, 0.0f, 1.0f);
    f32 max = (r > g) ? MaxF(b, r) : MaxF(b, g);
    f32 min = (r < g) ? MinF(b, r) : MinF(b, g);
    f32 delta = max - min;
    f32 saturation = (max == 0.0f) ? 0.0f : delta / max;
    f32 hue;
    if (saturation == 0.0f) {
        hue = -1.0f;
    } else {
        if (r == max) {
            hue = (g - b) / delta;
        } else if (g == max) {
            hue = 2.0f + (b - r) / delta;
        } else if (b == max) {
            hue = 4.0f + (r - g) / delta;
        }
        hue *= 60.0f;
        if (hue < 0.0f) {
            hue += 360.0f;
        }
    }
    Vu0::Q(*hsv) = Vu0::FromFloats(hue, saturation, max);
}

// Converts a color from hue (degrees, negative for a gray), saturation and value (0 to 1) to red,
// green and blue (0 to 1).
void ConvertHsvToRgb(Vec4* hsv, Vec4* rgb)
{
    f32 hue = (hsv->x >= 0.0f) ? ClampBetween(hsv->x, 0.0f, 360.0f) : -1.0f;
    f32 saturation = ClampBetween(hsv->y, 0.0f, 1.0f);
    f32 value = ClampBetween(hsv->z, 0.0f, 1.0f);
    if (saturation == 0.0f) {
        Vu0::Q(*rgb) = Vu0::FromFloats(value, value, value);
        return;
    }
    // Six sectors of 60 degrees. Across each, one component holds the value, one holds p, and one
    // falls (q) or rises (t) between them.
    if (hue == 360.0f) {
        hue = 0.0f;
    }
    hue *= 1.0f / 60.0f;
    s32 sector = (s32)RoundDown(hue);
    f32 fraction = hue - (f32)sector;
    f32 p = value * (1.0f - saturation);
    f32 q = value * (1.0f - saturation * fraction);
    f32 t = value * (1.0f - saturation * (1.0f - fraction));
    switch (sector) {
    case 0:
    case 6:
        Vu0::Q(*rgb) = Vu0::FromFloats(value, t, p);
        break;
    case 1:
        Vu0::Q(*rgb) = Vu0::FromFloats(q, value, p);
        break;
    case 2:
        Vu0::Q(*rgb) = Vu0::FromFloats(p, value, t);
        break;
    case 3:
        Vu0::Q(*rgb) = Vu0::FromFloats(p, q, value);
        break;
    case 4:
        Vu0::Q(*rgb) = Vu0::FromFloats(t, p, value);
        break;
    case 5:
        Vu0::Q(*rgb) = Vu0::FromFloats(value, p, q);
        break;
    }
}

// ConvertHsvToRgb with saturation, value and the result 0 to 255.
void ConvertHsv255ToRgb255(Vec4* hsv, Vec4* rgb)
{
    Vec4 scaled = *hsv;
    scaled.y *= (1.0f / 255.0f);
    scaled.z *= (1.0f / 255.0f);
    ConvertHsvToRgb(&scaled, rgb);
    rgb->x *= 255.0f;
    rgb->y *= 255.0f;
    rgb->z *= 255.0f;
}

// ConvertRgbToHsv with the color, saturation and value 0 to 255.
void ConvertRgb255ToHsv255(Vec4* rgb, Vec4* hsv)
{
    Vec4 scaled;
    Vec4 scale;
    Vu0::Q(scale) = Vu0::FromFloat(1.0f / 255.0f);
    Vu0::Q(scaled) = Vu0::MulX(Vu0::Q(*rgb), Vu0::Q(scale));
    ConvertRgbToHsv(&scaled, hsv);
    hsv->y *= 255.0f;
    hsv->z *= 255.0f;
}

// The material with this key; null for the key -1 (none) or no match.
Material* FindMaterial(s32 key)
{
    if (key == -1) {
        return NULL;
    }
    for (s32 i = 0; i < g_materialCount; i++) {
        if (g_materials[i].key == key) {
            return &g_materials[i];
        }
    }
    return NULL;
}

// Moves the cursor to a frame (clamped to its material's) and, if it changed, queues it for the next
// FlushCursors. g_lastPendingCursor is the end of the queue, whose next is null like that of a cursor
// not in it.
void SetCursorFrame(MaterialCursor* cursor, s32 frame)
{
    if (cursor->material) {
        s32 lastFrame = cursor->material->frameCount - 1;
        if (frame < 0) {
            frame = 0;
        } else {
            frame = (lastFrame < frame) ? lastFrame : frame;
        }
        if (cursor->frame != frame) {
            MaterialCursor* next = cursor->next;
            cursor->frame = frame;
            if (!next && cursor != g_lastPendingCursor) {
                if (!g_lastPendingCursor) {
                    g_lastPendingCursor = cursor;
                }
                cursor->next = g_pendingCursors;
                g_pendingCursors = cursor;
            }
        }
    }
}

// Moves the cursor's texture coordinates and, if they changed, queues it as SetCursorFrame does.
void SetCursorCoords(MaterialCursor* cursor, f32 u, f32 v)
{
    if (!cursor->material) {
        return;
    }
    if (cursor->u == u && cursor->v == v) {
        return;
    }
    cursor->u = u;
    MaterialCursor* next = cursor->next;
    cursor->v = v;
    if (next) {
        return;
    }
    if (cursor == g_lastPendingCursor) {
        return;
    }
    if (!g_lastPendingCursor) {
        g_lastPendingCursor = cursor;
    }
    cursor->next = g_pendingCursors;
    g_pendingCursors = cursor;
}

// Copies what each cursor moved since the last flush shows, its frame's packets or its texture
// coordinates, to wherever it is drawn.
void FlushCursors(void)
{
    MaterialCursor* cursor = g_pendingCursors;
    while (cursor) {
        for (CursorLink* link = cursor->links; link; link = link->next) {
            if (cursor->flags & MATERIAL_CURSOR_FRAMES) {
                link->copy->source = (u8*)link->pass->frames + ((cursor->frame * link->pass->frameQuadwords) << 4);
            }
            MakePacketCopy(link->copy);
        }
        MaterialCursor* next = cursor->next;
        cursor->next = NULL;
        cursor = next;
    }
    g_pendingCursors = NULL;
    g_lastPendingCursor = NULL;
}

// Steps every material's animator, each at most once per game tick.
void StepAnimators(f32 dt)
{
    for (s32 i = 0; i < g_materialAnimatorCount; i++) {
        MaterialAnimator* animator = g_materialAnimators[i];
        if (ClaimAnimatorStep(animator) != 0) {
            void (*step)(MaterialAnimator*, f32) = animator->methods->step;
            if (step) {
                step(animator, dt);
            }
        }
    }
}

// The size of a type of animator (MaterialAnimatorType), 0 for an unknown one.
s32 GetAnimatorSize(s32 type)
{
    switch (type) {
    case ANIMATOR_FRAME_RUN:
        return sizeof(FrameRunAnimator);
    case ANIMATOR_FRAME_PING_PONG:
        return sizeof(FramePingPongAnimator);
    case ANIMATOR_RANDOM_JUMP:
        return sizeof(RandomJumpAnimator);
    case ANIMATOR_ANGLE_FRAME:
        return sizeof(AngleFrameAnimator);
    case ANIMATOR_CROSSFADE:
        return sizeof(CrossfadeAnimator);
    case ANIMATOR_SCROLL:
        return sizeof(ScrollAnimator);
    case ANIMATOR_CIRCLE:
        return sizeof(CircleAnimator);
    case ANIMATOR_EYE:
        return sizeof(EyeAnimator);
    }
    return 0;
}

// The methods of a type of animator, or null for an unknown one.
const MaterialAnimatorMethods* GetAnimatorMethods(s32 type)
{
    switch (type) {
    case ANIMATOR_FRAME_RUN: return &g_frameRunAnimatorMethods;
    case ANIMATOR_FRAME_PING_PONG: return &g_framePingPongAnimatorMethods;
    case ANIMATOR_RANDOM_JUMP: return &g_randomJumpAnimatorMethods;
    case ANIMATOR_ANGLE_FRAME: return &g_angleFrameAnimatorMethods;
    case ANIMATOR_CROSSFADE: return &g_crossfadeAnimatorMethods;
    case ANIMATOR_SCROLL: return &g_scrollAnimatorMethods;
    case ANIMATOR_CIRCLE: return &g_circleAnimatorMethods;
    case ANIMATOR_EYE: return &g_eyeAnimatorMethods;
    }
    return NULL;
}

// Reads an animator from the level data: a type, then its parameters. Null for ANIMATOR_NONE.
MaterialAnimator* ReadAnimator(BufferedStream* stream)
{
    s32 type = ReadStreamU16(stream);
    if (type != ANIMATOR_NONE) {
        MaterialAnimator* animator = (MaterialAnimator*)AllocateZeroedFrontMemory(GetAnimatorSize(type));
        animator->methods = GetAnimatorMethods(type);
        animator->type = type;
        AnimatorParams params;
        ReadStreamBytes(stream, ANIMATOR_PARAMS_STREAM_SIZE, &params);
        animator->methods->load(animator, &params);
        return animator;
    }
    return NULL;
}

// The load methods' shared part. The cursor starts as a frame cursor.
void LoadMaterialAnimator(MaterialAnimator* self, const AnimatorParams* params)
{
    self->materialKey = params->materialKey;
    self->cursor.flags |= MATERIAL_CURSOR_FRAMES;
    if (params->perInstance) {
        self->cursor.flags |= MATERIAL_CURSOR_PER_INSTANCE;
    }
}

// The bind methods' shared part: finds the material by its key, unless it was read with the animator.
void BindAnimatorMaterial(MaterialAnimator* self)
{
    if (!self->cursor.material) {
        self->cursor.material = FindMaterial(self->materialKey);
    }
}

// True the first time it is called in a game tick, so an animator is stepped only once per tick.
s32 ClaimAnimatorStep(MaterialAnimator* animator)
{
    if (animator->lastStepTime != g_gameTime) {
        animator->lastStepTime = g_gameTime;
        return 1;
    }
    return 0;
}

// The getProgress method of an animator with no cycle.
f32 GetAnimatorZeroProgress(void)
{
    return 0.0f;
}

// The findCursor method of an animator with one cursor.
MaterialCursor* FindAnimatorCursor(MaterialAnimator* self, const Material* material)
{
    if (material->key == self->materialKey) {
        return &self->cursor;
    }
    return NULL;
}

// Draws the next run at random: how long it takes and the wait before it.
static inline void ChooseFrameRun(FrameRunAnimator* animator)
{
    f32 duration = RandomFloatInRange(animator->runTimeMin, animator->runTimeMax);
    animator->rate = (f32)animator->cursor.material->frameCount / duration;
    f32 wait = RandomFloatInRange(animator->waitMin, animator->waitMax);
    animator->drawnWait = wait;
    animator->waitLeft = wait;
}

void LoadFrameRunAnimator(FrameRunAnimator* self, const AnimatorParams* params)
{
    LoadMaterialAnimator(self, params);
    self->runTimeMin = params->runTimeMin;
    self->runTimeMax = params->runTimeMax;
    self->waitMin = params->waitMin;
    self->waitMax = params->waitMax;
    self->framePosition = (f32)params->startFrame;
}

void BindFrameRunAnimator(FrameRunAnimator* self)
{
    BindAnimatorMaterial(self);
    if (self->cursor.material) {
        ChooseFrameRun(self);
    }
}

// Waits out the wait, then plays the frames through; at the end draws the next run.
void StepFrameRunAnimator(FrameRunAnimator* self, f32 dt)
{
    if (!self->cursor.material) {
        return;
    }
    if (self->cursor.material->frameCount < 2) {
        return;
    }
    if (self->waitLeft > 0.0f) {
        self->waitLeft -= dt;
        return;
    }
    self->framePosition += self->rate * dt;
    if ((f32)self->cursor.material->frameCount <= self->framePosition) {
        ChooseFrameRun(self);
    }
    f32 wrapped = WrapModulo(self->framePosition, (f32)self->cursor.material->frameCount);
    self->framePosition = wrapped;
    SetCursorFrame(&self->cursor, (s32)wrapped);
}

// The time played over the run's time and its wait.
f32 GetFrameRunProgress(FrameRunAnimator* self)
{
    return (self->framePosition / self->rate) / ((f32)self->cursor.material->frameCount / self->rate + self->drawnWait);
}

// Draws the next run, forward and back, at random: how long it takes and the wait before it.
static inline void ChoosePingPongRun(FramePingPongAnimator* animator)
{
    f32 duration = RandomFloatInRange(animator->runTimeMin, animator->runTimeMax);
    animator->rate = (f32)(animator->cursor.material->frameCount * 2) / duration;
    f32 wait = RandomFloatInRange(animator->waitMin, animator->waitMax);
    animator->drawnWait = wait;
    animator->waitLeft = wait;
}

void LoadFramePingPongAnimator(FramePingPongAnimator* self, const AnimatorParams* params)
{
    LoadMaterialAnimator(self, params);
    self->runTimeMin = params->runTimeMin;
    self->runTimeMax = params->runTimeMax;
    self->waitMin = params->waitMin;
    self->waitMax = params->waitMax;
    self->framePosition = (f32)params->startFrame;
}

void BindFramePingPongAnimator(FramePingPongAnimator* self)
{
    BindAnimatorMaterial(self);
    if (self->cursor.material) {
        ChoosePingPongRun(self);
    }
}

// Waits out the wait, then plays the frames forward and back; back at the first draws the next run.
void StepFramePingPongAnimator(FramePingPongAnimator* self, f32 dt)
{
    Material* material = self->cursor.material;
    if (!material) {
        return;
    }
    if (material->frameCount < 2) {
        return;
    }
    if (self->waitLeft > 0.0f) {
        self->waitLeft -= dt;
        return;
    }
    f32 advance = self->rate * dt;
    f32 pos = self->framePosition + advance;
    self->framePosition = pos;
    if ((f32)material->frameCount <= pos) {
        self->framePosition = pos - advance;
        self->rate = -self->rate;
    }
    if (self->framePosition < 0.0f) {
        self->framePosition = 0.0f;
        ChoosePingPongRun(self);
    }
    SetCursorFrame(&self->cursor, (s32)self->framePosition);
}

// The time played over the run's time and its wait.
f32 GetFramePingPongProgress(FramePingPongAnimator* self)
{
    f32 speed = self->rate;
    f32 played;
    if (speed < 0.0f) {
        speed = -speed;
        played = (f32)(self->cursor.material->frameCount << 1) - self->framePosition;
    } else {
        played = self->framePosition;
    }
    return (played / speed) / ((f32)(self->cursor.material->frameCount << 1) / speed + self->drawnWait);
}

void LoadRandomJumpAnimator(RandomJumpAnimator* self, const AnimatorParams* params)
{
    LoadMaterialAnimator(self, params);
    self->waitMin = params->jumpWaitMin;
    self->waitMax = params->jumpWaitMax;
}

// Waits out the wait, then jumps to a random other frame and draws the next wait.
void StepRandomJumpAnimator(RandomJumpAnimator* self, f32 dt)
{
    Material* material = self->cursor.material;
    if (!material) {
        return;
    }
    s32 count = material->frameCount;
    if (count < 2) {
        return;
    }
    if (self->waitLeft > 0.0f) {
        self->waitLeft -= dt;
        return;
    }
    s32 jump = RandomIntInRange(1, count - 1);
    s32 frame = (self->cursor.frame + jump) % self->cursor.material->frameCount;
    SetCursorFrame(&self->cursor, frame);
    self->waitLeft = RandomFloatInRange(self->waitMin, self->waitMax);
}

void LoadAngleFrameAnimator(AngleFrameAnimator* self, const AnimatorParams* params)
{
    LoadMaterialAnimator(self, params);
    self->phase = params->phase;
    f32 sector = TWO_PI / (f32)(u32)params->sectorCount;
    self->sectorAngle = sector;
    if (self->phase == ANGLE_PHASE_RANDOM) {
        self->phase = RandomFloatInRange(0.0f, sector);
    }
}

void BindAngleFrameAnimator(AngleFrameAnimator* self)
{
    BindAnimatorMaterial(self);
    if (self->cursor.material) {
        s32 frameCount = self->cursor.material->frameCount;
        if (frameCount >= 2) {
            self->frameAngle = self->sectorAngle / (f32)frameCount;
        }
    }
}

// The followObject method of an angle frame: shows the frame of the camera's heading, or, on a part
// that is turned to the camera, of the part's own.
void FollowObjectAngle(AngleFrameAnimator* self, PlacedObject* object, ModelPartRequest* drawn)
{
    if (!self->cursor.material) {
        return;
    }
    if (self->cursor.material->frameCount < 2) {
        return;
    }
    if (drawn->callback != DrawModelPart) {
        return;
    }
    const Vec4* facing;
    if (drawn->part->cameraFacing != 0) {
        facing = (const Vec4*)drawn->transform.matrix.m[0];
    } else {
        facing = &g_camera->forward;
    }
    f32 angle = ArctangentOfRatio(facing->y, facing->x);
    f32 intoSector = WrapModulo(self->phase - angle, self->sectorAngle);
    s32 frame = (s32)(intoSector / self->frameAngle);
    SetCursorFrame(&self->cursor, frame);
}

void LoadScrollAnimator(ScrollAnimator* self, const AnimatorParams* params)
{
    LoadMaterialAnimator(self, params);
    self->velocityU = params->velocityU;
    self->velocityV = params->velocityV;
    self->wrapU = params->wrapU;
    self->wrapV = params->wrapV;
    self->scaleV = 1.0f;
    self->scaleU = 1.0f;
    self->cursor.flags = (self->cursor.flags & ~MATERIAL_CURSOR_FRAMES) | MATERIAL_CURSOR_COORDS;
}

void StepScrollAnimator(ScrollAnimator* self, f32 dt)
{
    if (self->cursor.material) {
        f32 u = FloatRemainder(self->cursor.u + self->velocityU * self->scaleU * dt, self->wrapU);
        f32 v = FloatRemainder(self->cursor.v + self->velocityV * self->scaleV * dt, self->wrapV);
        SetCursorCoords(&self->cursor, u, v);
    }
}

// The mean of how far the two axes are to their wrap; one that does not move counts as half way.
f32 GetScrollProgress(ScrollAnimator* self)
{
    f32 progress = 0.0f;
    if (self->velocityU != 0.0f) {
        progress = self->cursor.u / self->wrapU * 0.5f;
    } else {
        progress = 0.5f;
    }
    if (self->velocityV != 0.0f) {
        progress += self->cursor.v / self->wrapV * 0.5f;
    } else {
        progress += 0.5f;
    }
    return progress;
}

// Changes the scroll's speed: scales of the velocities it was loaded with.
void SetScrollScale(ScrollAnimator* self, f32 scaleU, f32 scaleV)
{
    self->scaleU = scaleU;
    self->scaleV = scaleV;
}

void LoadCircleAnimator(CircleAnimator* self, const AnimatorParams* params)
{
    LoadMaterialAnimator(self, params);
    self->angularSpeed = params->angularSpeed;
    self->radius = params->radius;
    self->centerU = params->centerU;
    self->centerV = params->centerV;
    self->cursor.flags = (self->cursor.flags & ~MATERIAL_CURSOR_FRAMES) | MATERIAL_CURSOR_COORDS;
}

void StepCircleAnimator(CircleAnimator* self, f32 dt)
{
    if (self->cursor.material) {
        f32 coords[2];
        f32 angle = WrapAngle(g_gameTime * self->angularSpeed);
        ComputeSinCos(angle, &coords[0], &coords[1]);
        coords[0] = coords[0] * self->radius + self->centerU;
        coords[1] = coords[1] * self->radius + self->centerV;
        SetCursorCoords(&self->cursor, coords[0], coords[1]);
    }
}

f32 GetCircleProgress(CircleAnimator* self)
{
    f32 angle = WrapModulo(g_gameTime * self->angularSpeed, TWO_PI);
    return angle * (1.0f / TWO_PI);
}

void LoadEyeAnimator(EyeAnimator* self, const AnimatorParams* params)
{
    LoadMaterialAnimator(self, params);
    self->uOrigin = params->uOrigin;
    self->vOrigin = params->vOrigin;
    self->uMin = params->uLow - params->uOrigin;
    self->uMax = params->uHigh - params->uOrigin;
    self->vMin = params->vLow - params->vOrigin;
    self->vMax = params->vHigh - params->vOrigin;
    self->cursor.flags = (self->cursor.flags & ~MATERIAL_CURSOR_FRAMES) | MATERIAL_CURSOR_COORDS;
}

// The getOutputs method of an eye: the strip's points are kept in the animator.
void GetEyeStripOutputs(EyeAnimator* self, StripOutputs* outputs)
{
    outputs->count = &self->count;
    outputs->points = &self->points;
    outputs->coords = &self->coords;
}
