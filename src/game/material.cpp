// SPDX-License-Identifier: CC0-1.0
// The level's graphics: its images, palettes and materials, the GS packets that set up each material's
// passes, and the cursors that pick a material's frame or texture coordinates.
#include "common.h"
#include "game_clock.h"
#include "material.h"
#include "packet_writer.h"
#include "font.h"
#include "shapes.h"
#include "base_object.h"
#include "camera.h"
#include "vu0.h"
#include "texture_set.h"
#include "texture_upload_packet.h"
#include "bump_allocator.h"
#include "gs_color.h"
#include "functions/material.h"
#include "functions/material_animator.h"
#include "functions/buffered_stream.h"
#include "functions/font.h"
#include "functions/heap.h"
#include "functions/screen_element_set.h"
#include "functions/gif_writer.h"
#include "functions/packet_writer.h"
#include "functions/texture_upload.h"
#include "functions/particle_system.h"
#include "functions/camera.h"
#include "functions/display.h"
#include "functions/memory_set.h"
#include "functions/round_down.h"
#include "functions/world.h"
#include "model_part.h"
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

// The palette index of an image without a palette, in the level data's texture sets.
#define TEXTURE_PALETTE_NONE 0xFFFF

// The passes of the materials drawn in more than one (Material::passCount). A lit material's are also
// the palettes its texture sets hold for each image.
#define LIT_MATERIAL_PASS_COUNT 3
#define VOLUME_MATERIAL_PASS_COUNT 4

// The quadwords of the packets BuildFramePackets builds: their GIF tags, and the registers under them.
#define TEXTURE_REGISTER_COUNT 3    // AddTextureRegisters
#define UNLIT_PACKET_QUADWORDS (2 + 3 + TEXTURE_REGISTER_COUNT)
#define LIT_PACKET_QUADWORDS (2 + 3 + TEXTURE_REGISTER_COUNT)
#define VOLUME_MARK_PACKET_QUADWORDS (2 + 3)
#define VOLUME_COLOR_PACKET_QUADWORDS (2 + 5)
#define VOLUME_FAN_PACKET_QUADWORDS 4
#define PROJECTED_PACKET_QUADWORDS (1 + 2 + TEXTURE_REGISTER_COUNT)
#define RENDER_TO_TEXTURE_PACKET_QUADWORDS (2 + 2 + TEXTURE_REGISTER_COUNT)
#define DEST_ALPHA_MASK_PACKET_QUADWORDS (2 + 2)

// The alpha test's reference value in the textured packets' TEST registers.
#define MATERIAL_ALPHA_REF 0x7E

// The value of a GS texture register, with the fields of TEX1 and CLAMP that are set here.
union GifWord {
    u64 bits;
    struct {
        u64 lcm : 1;    // the level of detail from K alone
        u64 : 4;
        u64 mmag : 1;   // the filter of a magnified texture
        u64 mmin : 3;   // the filter of a minified texture
    } tex1Fields;
    struct {
        u64 wms : 2;    // how u wraps
        u64 wmt : 2;    // how v wraps
    } clampFields;

    GifWord() { FillMemory(this, 0, sizeof(*this)); }
};

// The texture registers of a drawing context, all zero at first.
struct TextureRegisters {
    GifWord tex0;
    GifWord tex1;
    GifWord tex2;       // unused
    GifWord miptbp1;    // unused
    GifWord clamp;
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

// Returns the one of a texture register's two addresses that belongs to the drawing context a kind of material is drawn
// in: the second for one that draws to a texture, else the first.
static inline s32 GetContextRegister(s32 materialKind, s32 context1Register, s32 context2Register)
{
    return materialKind != MATERIAL_KIND_RENDER_TO_TEXTURE ? context1Register : context2Register;
}

// Adds to a packet the texture set-up of a material's frame and pass: TEX0, TEX1 (bilinear) and CLAMP,
// in the drawing context the kind of material is drawn in.
void AddTextureRegisters(TextureSet* textures, s32 frame, s32 pass, s32 materialKind, GifWriter* packet)
{
    TextureRegisters registers;

    // TEX0: the image and its palette.
    registers.tex0.bits = GetTextureTex0(textures, frame, pass);
    AddGifRegisterWrite(packet, GetContextRegister(materialKind, GS_TEX0_1, GS_TEX0_2), registers.tex0.bits);

    // TEX1: a fixed level of detail, bilinear both ways.
    registers.tex1.tex1Fields.lcm = 1;
    registers.tex1.tex1Fields.mmag = GS_FILTER_LINEAR;
    registers.tex1.tex1Fields.mmin = GS_FILTER_LINEAR;
    AddGifRegisterWrite(packet, GetContextRegister(materialKind, GS_TEX1_1, GS_TEX1_2), registers.tex1.bits);

    // CLAMP: each axis clamps when the set says so, else repeats.
    if (textures->flags & TEXTURE_SET_CLAMP_U) {
        registers.clamp.clampFields.wms = GS_WRAP_CLAMP;
    }
    if (textures->flags & TEXTURE_SET_CLAMP_V) {
        registers.clamp.clampFields.wmt = GS_WRAP_CLAMP;
    }
    AddGifRegisterWrite(packet, GetContextRegister(materialKind, GS_CLAMP_1, GS_CLAMP_2), registers.clamp.bits);
}

// The quadwords that hold a number of bytes.
static inline u32 BytesToQuadwords(u32 bytes)
{
    return ALIGN_UP(bytes, sizeof(Quad16)) / sizeof(Quad16);
}

// Reads a palette: its data offset becomes an address in the level's texture data, and its size is
// worked out in quadwords (four bytes a color).
void ReadPalette(BufferedStream* stream, PaletteRecord* palette)
{
    ReadStreamBytes(stream, PALETTE_STREAM_SIZE, palette);
    palette->data = g_levelImageData + palette->dataOffset;
    palette->blockCount = BytesToQuadwords(palette->colorCount * sizeof(Rgba));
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
    image->blockCount = BytesToQuadwords(image->bytes);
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

// Reads a material's texture sets. Its frames are the images of the first.
static inline void ReadMaterialTextureSets(BufferedStream* stream, Material* material)
{
    material->textureSets = (TextureSet*)AllocateZeroedFrontMemory(material->textureSetCount * sizeof(TextureSet));
    for (s32 i = 0; i < material->textureSetCount; i++) {
        TextureSet* textures = &material->textureSets[i];
        ReadTextureSet(stream, textures);
        textures->material = material;
    }
    material->frameCount = material->textureSets->imageCount;
}

// Makes room for a pass's packets, one for each of the material's frames.
static inline void AllocatePassFrames(Material* material, MaterialPass* pass, s32 frameQuadwords)
{
    pass->frameQuadwords = frameQuadwords;
    pass->frames = (Quad16*)AllocateZeroedFrontMemory(material->frameCount * frameQuadwords * sizeof(Quad16));
}

// Makes room for the packets of a material's passes: each has the quadwords BuildFramePackets writes in it.
static inline void AllocateMaterialPasses(Material* material)
{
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

    MaterialPass* pass = material->passes;
    switch (material->kind) {
    case MATERIAL_KIND_UNLIT:
    case MATERIAL_KIND_SKY:
    case MATERIAL_KIND_OVERLAY:
    case MATERIAL_KIND_WARP_PAGE:
    case MATERIAL_KIND_DEST_ALPHA_BLEND:
        AllocatePassFrames(material, pass, UNLIT_PACKET_QUADWORDS);
        break;
    case MATERIAL_KIND_VOLUME: {
        s32 textureQuadwords = (material->flags & MATERIAL_FLAG_TEXTURED) ? TEXTURE_REGISTER_COUNT : 0;
        AllocatePassFrames(material, pass, textureQuadwords + VOLUME_MARK_PACKET_QUADWORDS);
        pass++;
        AllocatePassFrames(material, pass, VOLUME_MARK_PACKET_QUADWORDS);
        pass++;
        AllocatePassFrames(material, pass, VOLUME_COLOR_PACKET_QUADWORDS);
        pass++;
        AllocatePassFrames(material, pass, VOLUME_FAN_PACKET_QUADWORDS);
        break;
    }
    case MATERIAL_KIND_PROJECTED_SHADOW:
    case MATERIAL_KIND_PROJECTED_LIGHT:
        AllocatePassFrames(material, pass, PROJECTED_PACKET_QUADWORDS);
        break;
    case MATERIAL_KIND_LIT:
        AllocatePassFrames(material, pass, LIT_PACKET_QUADWORDS);
        pass++;
        AllocatePassFrames(material, pass, LIT_PACKET_QUADWORDS);
        pass++;
        AllocatePassFrames(material, pass, LIT_PACKET_QUADWORDS);
        break;
    case MATERIAL_KIND_RENDER_TO_TEXTURE:
        AllocatePassFrames(material, pass, RENDER_TO_TEXTURE_PACKET_QUADWORDS);
        break;
    case MATERIAL_KIND_DEST_ALPHA_MASK:
        // Room for one frame, the only one of a mask, which shows no image.
        pass->frameQuadwords = DEST_ALPHA_MASK_PACKET_QUADWORDS;
        pass->frames = (Quad16*)AllocateZeroedFrontMemory(DEST_ALPHA_MASK_PACKET_QUADWORDS * sizeof(Quad16));
        break;
    }
}

// Gives the resident images their places at the start of GS memory, whose rest is for the visibility areas' images, and
// builds their materials' packets; uploads the fonts' images and sets up the screen elements; and builds the packets
// that send the images of the warp pages and the sky.
static inline void SetUpLevelImages(void)
{
    BumpAllocator residentBlocks;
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

// Loads the level's graphics (LoadWorld): palettes, images, materials with their animators, and fonts. Then sets up
// what GS memory holds; the resident images are sent there later (SendResidentImages).
void LoadGraphics(BufferedStream* stream)
{
    LoadPalettes(stream);
    LoadImages(stream);
    g_materialCount = ReadStreamU16(stream);
    g_materials = (Material*)AllocateZeroedFrontMemory(g_materialCount * sizeof(Material));
    g_materialAnimatorCount = ReadStreamU16(stream);
    g_materialAnimators = (MaterialAnimator**)AllocateZeroedFrontMemory(g_materialAnimatorCount * sizeof(MaterialAnimator*));
    MaterialAnimator** nextAnimator = g_materialAnimators;
    for (s32 i = 0; i < g_materialCount; i++) {
        Material* material = &g_materials[i];
        ReadStreamBytes(stream, MATERIAL_STREAM_SIZE, material);
        material->animator = ReadAnimator(stream);
        if (material->animator) {
            material->animator->cursor.material = material;
            *nextAnimator++ = material->animator;
        }
        ReadMaterialTextureSets(stream, material);
        AllocateMaterialPasses(material);
    }

    LoadFonts(stream);
    // The animators look up the materials they move, now that all are read.
    for (s32 i = 0; i < g_materialAnimatorCount; i++) {
        g_materialAnimators[i]->methods->bind(g_materialAnimators[i]);
    }

    SetUpLevelImages();
}

// Sends the resident images to the GS, as a level is loaded and again after a movie has overwritten them (with a
// scratch allocator over the image blocks), and forgets the active image mask, so the next SwitchActiveImageMask
// sends its images too.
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
    StartFramePacket(packet, pass, frame);
}

// The primitives the vertices are drawn as: Gouraud-shaded, blended strips and fans, ORed with their
// texture, fog or context flags.
#define FRAME_STRIP (GS_PRIM_TRIANGLE_STRIP | GS_PRIM_GOURAUD | GS_PRIM_BLEND)
#define FRAME_FAN (GS_PRIM_TRIANGLE_FAN | GS_PRIM_GOURAUD | GS_PRIM_BLEND)
// The register lists of a textured vertex, and of a position after two unused entries.
#define TEXTURED_VERTEX GIF_REGS3(GIF_REG_ST, GIF_REG_RGBAQ, GIF_REG_XYZF2)
#define POSITION_VERTEX GIF_REGS3(GIF_REG_NOP, GIF_REG_NOP, GIF_REG_XYZF2)
// ALPHA's (Cs - Cs) * As + Cs: the source alone, not blended.
#define GS_ALPHA_SOURCE_ONLY GS_ALPHA(GS_BLEND_SOURCE, GS_BLEND_SOURCE, GS_BLEND_SOURCE, GS_BLEND_SOURCE)
// ALPHA's (0 - 0) * FIX + Cd: the destination's color kept (only the alpha is drawn).
#define GS_ALPHA_KEEP_DEST GS_ALPHA(GS_BLEND_ZERO, GS_BLEND_ZERO, GS_BLEND_FIX, GS_BLEND_DEST)

// The colors of the vertices of a volume's mark passes, which draw only the alpha: none, and full.
#define VOLUME_MARK_CLEAR GS_RGBAQ_BITS(0x20, 0, 0, 0, 1)
#define VOLUME_MARK_SET GS_RGBAQ_BITS(0, 0x20, 0, GS_ALPHA_ONE, 1)

// The alpha and depth test of a lit surface that is not opaque.
static inline u64 GetLitSurfaceTest(const Material* material)
{
    if (material->flags & MATERIAL_FLAG_KEEP_DEST_ALPHA) {
        return GS_TEST(1, GS_ATEST_GEQUAL, MATERIAL_ALPHA_REF, GS_AFAIL_RGB_ONLY, 0, 0, 1, GS_ZTEST_GREATER);
    }
    return GS_TEST(1, GS_ATEST_GEQUAL, MATERIAL_ALPHA_REF, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_GREATER);
}

// The alpha and depth test of a blended surface of the kinds that share the unlit case: MATERIAL_KIND_UNLIT tests
// its image's alpha and the depth, the others (sky, overlay, warp page) neither.
static inline u64 GetBlendedSurfaceTest(const Material* material)
{
    return GS_TEST(1, (material->kind == MATERIAL_KIND_UNLIT) ? GS_ATEST_GEQUAL : GS_ATEST_NEVER, MATERIAL_ALPHA_REF,
                   (u64)((material->flags & MATERIAL_FLAG_KEEP_DEST_ALPHA) ? GS_AFAIL_RGB_ONLY : GS_AFAIL_FRAME_ONLY),
                   0, 0, 1, (material->kind == MATERIAL_KIND_UNLIT) ? GS_ZTEST_GREATER : GS_ZTEST_ALWAYS);
}

// The same for a surface that leaves the depth buffer alone: no pixel passes the alpha test, and one that fails
// writes the frame only.
static inline u64 GetNoDepthWriteTest(const Material* material)
{
    return GS_TEST(1, GS_ATEST_NEVER, 0,
                   (u64)((material->flags & MATERIAL_FLAG_KEEP_DEST_ALPHA) ? GS_AFAIL_RGB_ONLY : GS_AFAIL_FRAME_ONLY),
                   0, 0, 1, (material->kind != MATERIAL_KIND_UNLIT) ? GS_ZTEST_ALWAYS : GS_ZTEST_GREATER);
}

// The blend of a surface drawn over what is there: (Cs - B) * As + Cd, B the destination (a mix) or
// (additive) zero.
static inline u64 GetSurfaceBlend(const Material* material)
{
    u64 blendB = (material->flags & MATERIAL_FLAG_ADDITIVE) ? GS_BLEND_ZERO : GS_BLEND_DEST;
    return GS_ALPHA(GS_BLEND_SOURCE, blendB, GS_BLEND_SOURCE, GS_BLEND_DEST);
}

// Builds the packet of a surface drawn in one pass: its image, in the vertices' colors alone.
static inline void BuildUnlitSurfacePacket(Material* material, MaterialPass* pass, s32 frame)
{
    GifWriter packet;
    StartFramePacket(&packet, pass, frame);
    ReserveGifPackedData(&packet, FRAME_STRIP | GS_PRIM_TEXTURED | GS_PRIM_FOG, 0, 3, TEXTURED_VERTEX, NULL);
    BeginGifTag(&packet, 0, 1, GIF_REG_AD);
    if (material->kind == MATERIAL_KIND_DEST_ALPHA_BLEND) {
        AddGifRegisterWrite(&packet, GS_TEST_1, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_RGB_ONLY, 0, 0, 1, GS_ZTEST_GEQUAL));
        AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA(GS_BLEND_DEST, GS_BLEND_SOURCE, GS_BLEND_DEST, GS_BLEND_SOURCE));
    } else if (material->flags & MATERIAL_FLAG_OPAQUE) {
        AddGifRegisterWrite(&packet, GS_TEST_1, GS_TEST(1, GS_ATEST_GEQUAL, 1, GS_AFAIL_KEEP, 0, 0, 1, GS_ZTEST_GREATER));
        AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA_SOURCE_ONLY);
    } else if (material->flags & MATERIAL_FLAG_NO_DEPTH_WRITE) {
        AddGifRegisterWrite(&packet, GS_TEST_1, GetNoDepthWriteTest(material));
        AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA_SOURCE_ONLY);
    } else if (material->flags & MATERIAL_FLAG_INVERSE_BLEND) {
        AddGifRegisterWrite(&packet, GS_TEST_1, GetBlendedSurfaceTest(material));
        // (Cd - B) * As + Cs, B the source or (additive) zero.
        u64 blendB = (material->flags & MATERIAL_FLAG_ADDITIVE) ? GS_BLEND_ZERO : GS_BLEND_SOURCE;
        AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA(GS_BLEND_DEST, blendB, GS_BLEND_SOURCE, GS_BLEND_SOURCE));
    } else {
        AddGifRegisterWrite(&packet, GS_TEST_1, GetBlendedSurfaceTest(material));
        AddGifRegisterWrite(&packet, GS_ALPHA_1, GetSurfaceBlend(material));
    }
    AddGifRegisterWrite(&packet, GS_FOGCOL, g_camera->fogColor.word);
    AddTextureRegisters(material->textureSets, frame, 0, material->kind, &packet);
    CloseDmaTag(&packet);
}

// Adds the tags of a volume's pass that writes only the frame's alpha: color is one of the marks.
static inline void AddVolumeMarkPass(GifWriter* packet, u64 color)
{
    ReserveGifPackedData(packet, FRAME_STRIP, 0, 3, POSITION_VERTEX, NULL);
    BeginGifTag(packet, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(packet, GS_TEST_1, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_GREATER));
    AddGifRegisterWrite(packet, GS_ALPHA_1, GS_ALPHA_KEEP_DEST);
    AddGifRegisterWrite(packet, GS_RGBAQ, color);
}

// Adds the tags of a volume's pass that lays its color where the frame's alpha is clear.
static inline void AddVolumeColorPass(GifWriter* packet, const Material* material)
{
    ReserveGifPackedData(packet, FRAME_STRIP | GS_PRIM_FOG, 0, 3, POSITION_VERTEX, NULL);
    BeginGifTag(packet, 0, 5, GIF_REGS5(GIF_REG_AD, GIF_REG_AD, GIF_REG_AD, GIF_REG_ST, GIF_REG_RGBAQ));
    AddGifRegisterWrite(packet, GS_TEST_1, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 1, 0, 1, GS_ZTEST_GREATER));
    AddGifRegisterWrite(packet, GS_ALPHA_1, GetSurfaceBlend(material));
    AddGifRegisterWrite(packet, GS_FOGCOL, g_camera->fogColor.word);
    AddGifStEntry(packet, 0.0f, 0.0f, 1.0f);
    Rgba halfColor;
    halfColor.r = HalveColorLevel(material->volumeColor[0]);
    halfColor.g = HalveColorLevel(material->volumeColor[1]);
    halfColor.b = HalveColorLevel(material->volumeColor[2]);
    halfColor.a = HalveColorLevel(material->volumeColor[3]);
    AddGifRgbaEntry(packet, halfColor.word);
}

// Builds the packet of a projected image. No tags are reserved: the image is drawn with the vertices of what it falls
// on, where the frame's alpha lets it.
static inline void BuildProjectedImagePacket(Material* material, MaterialPass* pass, s32 frame)
{
    GifWriter packet;
    StartFramePacket(&packet, pass, frame);
    BeginGifTag(&packet, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&packet, GS_TEST_1, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_RGB_ONLY, 1, 1, 1, GS_ZTEST_GEQUAL));
    if (material->kind == MATERIAL_KIND_PROJECTED_SHADOW) {
        AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA_NORMAL);
    } else {
        AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA(GS_BLEND_DEST, GS_BLEND_ZERO, GS_BLEND_SOURCE, GS_BLEND_DEST));
    }
    AddTextureRegisters(material->textureSets, frame, 0, material->kind, &packet);
    packet.Close(1);
}

// Begins the registers of a pass a lit material adds over its first, with their test and their blend: Cs * 1.0 + Cd
// when opaque, else Cs * As + Cd.
static inline void BeginLitAddedPass(GifWriter* packet, const Material* material)
{
    BeginGifTag(packet, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(packet, GS_TEST_1, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_RGB_ONLY, 0, 0, 1, GS_ZTEST_GEQUAL));
    if (material->flags & MATERIAL_FLAG_OPAQUE) {
        AddGifRegisterWrite(packet, GS_ALPHA_1,
                            GS_ALPHA_FIX(GS_BLEND_SOURCE, GS_BLEND_ZERO, GS_BLEND_FIX, GS_BLEND_DEST, GS_ALPHA_ONE));
    } else {
        AddGifRegisterWrite(packet, GS_ALPHA_1, GS_ALPHA(GS_BLEND_SOURCE, GS_BLEND_ZERO, GS_BLEND_SOURCE, GS_BLEND_DEST));
    }
}

// Builds the packet of an image drawn into a texture.
static inline void BuildRenderToTexturePacket(Material* material, MaterialPass* pass, s32 frame)
{
    GifWriter packet;
    StartFramePacket(&packet, pass, frame);
    ReserveGifPackedData(&packet, FRAME_STRIP | GS_PRIM_CONTEXT2, 0, 3, TEXTURED_VERTEX, NULL);
    BeginGifTag(&packet, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&packet, GS_TEST_2, GS_TEST_COLOR_ONLY);
    AddGifRegisterWrite(&packet, GS_ALPHA_2, GS_ALPHA_NORMAL);
    AddTextureRegisters(material->textureSets, frame, 0, material->kind, &packet);
    CloseDmaTag(&packet);
}

// Builds the packet of an alpha mask: only the vertices' alpha is drawn; the color there stays.
static inline void BuildDestAlphaMaskPacket(MaterialPass* pass, s32 frame)
{
    GifWriter packet;
    StartFramePacket(&packet, pass, frame);
    ReserveGifPackedData(&packet, FRAME_STRIP, 0, 3, GIF_REGS3(GIF_REG_NOP, GIF_REG_RGBAQ, GIF_REG_XYZF2), NULL);
    BeginGifTag(&packet, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&packet, GS_TEST_1, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_GEQUAL));
    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA_KEEP_DEST);
    CloseDmaTag(&packet);
}

// Builds the packets of a material's frame, one for each of its passes.
static inline void BuildFramePackets(Material* material, s32 frame)
{
    MaterialPass* pass = material->passes;
    switch (material->kind) {
    case MATERIAL_KIND_UNLIT:
    case MATERIAL_KIND_SKY:
    case MATERIAL_KIND_OVERLAY:
    case MATERIAL_KIND_WARP_PAGE:
    case MATERIAL_KIND_DEST_ALPHA_BLEND:
        BuildUnlitSurfacePacket(material, pass, frame);
        break;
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
            AddGifRegisterWrite(&packet, GS_ALPHA_1, GetSurfaceBlend(material));
            AddGifRegisterWrite(&packet, GS_FOGCOL, g_camera->fogColor.word);
            AddTextureRegisters(material->textureSets, frame, 0, material->kind, &packet);
        } else {
            AddVolumeMarkPass(&packet, VOLUME_MARK_CLEAR);
        }

        pass++;
        StartNextFramePacket(&packet, pass, frame);
        AddVolumeMarkPass(&packet, VOLUME_MARK_SET);

        pass++;
        StartNextFramePacket(&packet, pass, frame);
        AddVolumeColorPass(&packet, material);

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
    case MATERIAL_KIND_PROJECTED_SHADOW:
    case MATERIAL_KIND_PROJECTED_LIGHT:
        BuildProjectedImagePacket(material, pass, frame);
        break;
    // The image, fogged; then the image with its other two palettes added over it, which the fog fades to
    // black. The last pass can take another material's images.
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
            AddGifRegisterWrite(&packet, GS_TEST_1, GetLitSurfaceTest(material));
            AddGifRegisterWrite(&packet, GS_ALPHA_1, GetSurfaceBlend(material));
        }
        AddGifRegisterWrite(&packet, GS_FOGCOL, g_camera->fogColor.word);
        AddTextureRegisters(material->textureSets, frame, 0, material->kind, &packet);

        pass++;
        StartNextFramePacket(&packet, pass, frame);
        ReserveGifPackedData(&packet, FRAME_STRIP | GS_PRIM_TEXTURED | GS_PRIM_FOG, 0, 4,
                             GIF_REGS4(GIF_REG_ST, GIF_REG_NOP, GIF_REG_RGBAQ, GIF_REG_XYZF2), NULL);
        BeginLitAddedPass(&packet, material);
        AddGifRegisterWrite(&packet, GS_FOGCOL, 0);
        AddTextureRegisters(material->textureSets, frame, 1, material->kind, &packet);

        pass++;
        StartNextFramePacket(&packet, pass, frame);
        ReserveGifPackedData(&packet, FRAME_STRIP | GS_PRIM_TEXTURED | GS_PRIM_FOG, 0, 4,
                             GIF_REGS4(GIF_REG_ST, GIF_REG_RGBAQ, GIF_REG_NOP, GIF_REG_XYZF2), NULL);
        BeginLitAddedPass(&packet, material);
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
    case MATERIAL_KIND_RENDER_TO_TEXTURE:
        BuildRenderToTexturePacket(material, pass, frame);
        break;
    case MATERIAL_KIND_DEST_ALPHA_MASK:
        BuildDestAlphaMaskPacket(pass, frame);
        break;
    }
}

// Builds the packets of the materials whose images the mask puts in GS memory: for each frame of each
// pass, the alpha and depth test, the blend, the fog color and the texture, with GIF tags reserved for
// the vertices drawn after them.
void BuildMaterialPackets(s32 mask)
{
    if (mask == 0) {
        return;
    }
    for (s32 i = 0; i < g_materialCount; i++) {
        Material* material = &g_materials[i];
        if ((material->imageMask & mask) != mask) {
            continue;
        }
        for (s32 frame = 0; frame < material->frameCount; frame++) {
            BuildFramePackets(material, frame);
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
    scaled.y *= LEVEL_255_TO_UNIT;
    scaled.z *= LEVEL_255_TO_UNIT;
    ConvertHsvToRgb(&scaled, rgb);
    rgb->x *= 255.0f;
    rgb->y *= 255.0f;
    rgb->z *= 255.0f;
}

// ConvertRgbToHsv with the color, saturation and value 0 to 255.
void ConvertRgb255ToHsv255(Vec4* rgb, Vec4* hsv)
{
    Vec4 scaled;
    Vu0::Q(scaled) = Vu0::MulX(Vu0::Q(*rgb), Vu0::Scalar(LEVEL_255_TO_UNIT));
    ConvertRgbToHsv(&scaled, hsv);
    hsv->y *= 255.0f;
    hsv->z *= 255.0f;
}

// The material with this key; null for MATERIAL_KEY_NONE or no match.
Material* FindMaterial(s32 key)
{
    if (key == MATERIAL_KEY_NONE) {
        return NULL;
    }
    for (s32 i = 0; i < g_materialCount; i++) {
        if (g_materials[i].key == key) {
            return &g_materials[i];
        }
    }
    return NULL;
}

// Queues a cursor for the next FlushCursors, once. g_lastPendingCursor is the end of the queue, whose next
// is null like that of a cursor not in it.
static inline void QueueCursor(MaterialCursor* cursor)
{
    if (cursor->next || cursor == g_lastPendingCursor) {
        return;
    }
    if (!g_lastPendingCursor) {
        g_lastPendingCursor = cursor;
    }
    cursor->next = g_pendingCursors;
    g_pendingCursors = cursor;
}

// Moves the cursor to a frame (clamped to its material's) and, if it changed, queues it.
void SetCursorFrame(MaterialCursor* cursor, s32 frame)
{
    if (cursor->material) {
        frame = ClampInt(frame, 0, cursor->material->frameCount - 1);
        if (cursor->frame != frame) {
            cursor->frame = frame;
            QueueCursor(cursor);
        }
    }
}

// Moves the cursor's texture coordinates and, if they changed, queues it.
void SetCursorCoords(MaterialCursor* cursor, f32 u, f32 v)
{
    if (!cursor->material) {
        return;
    }
    if (cursor->u == u && cursor->v == v) {
        return;
    }
    cursor->u = u;
    cursor->v = v;
    QueueCursor(cursor);
}

// Copies what each cursor moved since the last flush shows, its frame's packets or its texture
// coordinates, to wherever it is drawn.
void FlushCursors(void)
{
    MaterialCursor* cursor = g_pendingCursors;
    while (cursor) {
        for (CursorLink* link = cursor->links; link; link = link->next) {
            if (cursor->flags & MATERIAL_CURSOR_FRAMES) {
                link->copy->source = (u8*)(link->pass->frames + cursor->frame * link->pass->frameQuadwords);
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
