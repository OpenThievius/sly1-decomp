// SPDX-License-Identifier: CC0-1.0
// The level's screen images: the image and palette records and the animated image records read
// from the level stream, the GS packets that set up each record's frames, the cursors that pick a
// record's frame or texture coordinates, and the eight kinds of cursor animator that move them.
#include "common.h"
#include "game_clock.h"
#include "path_curve_object.h"
#include "cursor_animator.h"
#include "world.h"
#include "packet_writer.h"
#include "font.h"
#include "list_iter.h"
#include "shapes.h"
#include "globals.h"
#include "range_record.h"
#include "vu0.h"
#include "texture_table.h"
#include "bump_allocator.h"
#include "buffered_stream.h"
#include "functions/anim_record.h"
#include "functions/buffered_stream.h"
#include "functions/font.h"
#include "functions/heap.h"
#include "functions/object_pool.h"
#include "functions/placed_object_model.h"
#include "functions/pooled_object.h"
#include "functions/texture_upload.h"
#include "functions/warp_menu.h"
#include "functions/world_listed_object.h"
#include "functions/game_progress.h"
#include "script_value.h"
#include "switched_collider.h"
#include "collider.h"
#include "state_graph.h"
#include "camera_positioned_object.h"
#include "attachment.h"
#include "state_walker.h"
#include "asm_func.h"
#include "color_quad.h"
#include "gs_registers.h"

// What an animated image record draws (AnimRecord::kind), named by the GS set-up
// BuildAnimRecordGifPackets gives its frames (the game-facing use of each is not known).
enum AnimRecordKind {
    ANIM_RECORD_LAYERED = 0,        // three textured passes: the image, then two layers added over it
    ANIM_RECORD_DEPTH_GREATER = 1,  // textured, drawn only in front of what is there
    ANIM_RECORD_BLENDED = 2,        // textured, blended over what is there
    ANIM_RECORD_BRIGHTENED = 3,     // textured, the destination brightened by the source's alpha
    ANIM_RECORD_FOUR_PASS = 4,      // an image or plain pass, two alpha set-ups and a coloured fan
    ANIM_RECORD_CONTEXT2 = 5,       // textured, in drawing context 2
    ANIM_RECORD_TEXTURED_A = 6,     // 6 to 8: textured like kind 1, without its depth test
    ANIM_RECORD_TEXTURED_B = 7,
    ANIM_RECORD_TEXTURED_C = 8,
    ANIM_RECORD_UNTEXTURED = 9,     // only the alpha and depth set-up
    ANIM_RECORD_FIXED_TEST = 10,    // textured, a fixed test and blend
};

// AnimRecord::flags: how its frames are blended and tested.
enum AnimRecordFlag {
    ANIM_RECORD_FLAG_ADDITIVE = 0x01,       // blends add the source (B = zero) instead of mixing
    ANIM_RECORD_FLAG_TEXTURED = 0x02,       // kind 4: its first pass is textured (and its fans too)
    ANIM_RECORD_FLAG_FAIL_RGB = 0x04,       // pixels failing the alpha test still write their RGB
    ANIM_RECORD_FLAG_OPAQUE = 0x08,         // no blending, a fixed test
    ANIM_RECORD_FLAG_INVERSE_BLEND = 0x10,  // the destination mixed over the source
    ANIM_RECORD_FLAG_NO_ALPHA_TEST = 0x20,  // every pixel fails the test, writing only the frame
};

// The image masks: bits of AnimRecord::maskC and of the image records' flags.
#define IMAGE_MASK_RESIDENT 0x10000000      // always in GS memory, uploaded once per level
#define IMAGE_MASK_PACKETED 0x20000000      // sent by the masked-images packet
#define IMAGE_MASK_UPLOADED 0x40000000      // with one of the six low bits: an upload of its own
#define IMAGE_MASK_UPLOAD_COUNT 6

// TextureTable::flags: the axes its textures clamp on (else they repeat).
#define TEXTURE_TABLE_CLAMP_U 0x1
#define TEXTURE_TABLE_CLAMP_V 0x2

// The bytes of each record the level stream holds (the rest of the record is filled in here).
#define PALETTE_RECORD_STREAM_SIZE 12
#define IMAGE_RECORD_STREAM_SIZE 0x14
#define ANIM_RECORD_STREAM_SIZE 0x14
#define TEXTURE_TABLE_STREAM_SIZE 6
#define ANIMATOR_PARAMS_STREAM_SIZE 0x1C

// A texture table's cell index of no palette.
#define TEXTURE_CELL_NONE 0xFFFF

// GS memory in 256-byte blocks: the level's images use it from GS_IMAGE_BLOCK_START to its end.
#define GS_IMAGE_BLOCK_START 0x1E00
#define GS_MEMORY_BLOCKS 0x4000

// A full turn in radians.
#define TWO_PI 6.2831855f
// AnimatorParams::f4 of an angle-frame animator that starts at a random phase (the largest float).
#define ANGLE_PHASE_RANDOM 3.4028235e+38f

// RGBAQ's value written whole: the colour and the bits of q.
#define GS_RGBAQ_BITS(r, g, b, a, qBits) \
    ((u64)(r) | (u64)(g) << 8 | (u64)(b) << 16 | (u64)(a) << 24 | (u64)(qBits) << 32)

// A GIF register word, built from a zeroed doubleword: TEX1's and CLAMP's fields (public GS
// documentation).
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

struct FacingXY { f32 x; f32 y; };
struct PartFacingSource { u8 pad0[0x34]; s32 cameraFacing; };

// A queued draw whose function is DrawModelPart, as its facing is read: PartDrawRequest's layout
// (placed_object_model.cpp), its matrix's first row at 0x10 and its part at 0x78.
struct DrawnPart {
    void* vt; u8 pad0[0xC]; FacingXY vec; u8 pad1[0x60];
    PartFacingSource* part; // 0x78: PartDrawRequest::part, the model part drawn
};

// An entry of a table of functions defined at the end of this file.
typedef void (*Fn_Table)();

// Other files' data.
extern u8* g_bufferedBlockData;
extern s32 g_fieldOffsetMode;
extern s32 g_fontCount;
extern Font* g_defaultFont;
extern Font* g_fonts[5];

// The animators' method tables.
extern const Fn_Table g_frameRunAnimatorMethods[];
extern const Fn_Table g_framePingPongAnimatorMethods[];
extern const Fn_Table g_randomJumpAnimatorMethods[];
extern const Fn_Table g_angleFrameAnimatorMethods[];
extern u8 g_crossfadeAnimatorMethods[];
extern const Fn_Table g_scrollAnimatorMethods[];
extern const Fn_Table g_circleAnimatorMethods[];
extern const Fn_Table g_triangleAnimatorMethods[];

extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
extern "C" f32 FloatRemainder(f32 x, f32 y);
extern "C" f32 RoundDown(f32 x);
void* AllocateOrThrow(u32 size);
void ConvertRgbToHsv(ColorQuad* p, f32* dst);

// A font of the level's table (g_fontRecords), built with the font's table in place.
struct LoadedFont : Font {
    LoadedFont() { vt = (const FontVt*)g_fontMethods; }
    void* operator new[](__SIZE_TYPE__ size) { return AllocateOrThrow(size); }
};

// The file's .data, in retail's order.
s32 g_animRecordCount = 0;
AnimRecord* g_animRecords = 0;
s32 g_imageRecordCountA = 0;
ImageRecord* g_imageRecordsA = 0;
s32 g_imageRecordCountB = 0;
PaletteRecord* g_imageRecordsB = 0;
s32 g_imageSlotsA = 0;
s32 g_imageSlotsB = 0;
s32 g_activeImageMask = 0;
AnimCursor* g_pendingCursors = 0;
void* g_maskImageUploads[6] = {0};
void* g_maskedImagesPacket = 0;
s32 g_cursorAnimatorCount = 0;
CursorAnimator** g_cursorAnimators = 0;
AnimCursor* g_lastPendingCursor = 0;

// The TEX0 value of a texture table's image entry: the image's word ORed with the palette cell's
// bits when the cell has a palette. A layered record's tables hold three cells (one per pass) for
// each entry, the others one.
u64 GetTextureRegisterBits(TextureTable* table, s32 entry, s32 cell)
{
    ImageRecord* image = ((ImageRecord**)table->entries)[entry];
    s32 cellsPerEntry = 1;
    if (table->record->kind == ANIM_RECORD_LAYERED) cellsPerEntry = 3;
    PaletteRecord* palette = ((PaletteRecord**)table->cells)[entry * cellsPerEntry + cell];
    u64 bits = image->texWord;
    if (palette != 0) bits |= palette->texWordBits;
    return bits;
}

// Adds to a GIF packet the texture set-up of a texture table's image entry and palette cell: TEX0,
// TEX1 (bilinear) and CLAMP (by the table's flags), in drawing context 2 for a record of kind
// ANIM_RECORD_CONTEXT2, else context 1. BuildAnimRecordGifPackets calls it for each frame.
void SendTextureRegisters(TextureTable* table, s32 entry, s32 cell, s32 kind, void* packet)
{
    GifWord tex0;
    GifWord tex1;
    GifWord unused1;    // retail zeroes two more words it never writes
    GifWord unused2;
    GifWord clamp;
    s32 inContext1 = kind ^ ANIM_RECORD_CONTEXT2;

    FillMemory(&tex0, 0, 8);
    FillMemory(&tex1, 0, 8);
    FillMemory(&unused1, 0, 8);
    FillMemory(&unused2, 0, 8);
    FillMemory(&clamp, 0, 8);

    // TEX0: the image and its palette.
    tex0.bits = GetTextureRegisterBits(table, entry, cell);
    s32 tex0Register = GS_TEX0_2;
    if (inContext1 != 0) {
        tex0Register = GS_TEX0_1;
    }
    AddGifRegisterWrite((PacketWriter*)packet, tex0Register, tex0.bits);

    // TEX1: a fixed level of detail, bilinear both ways.
    tex1.tex1.lcm = 1;
    tex1.tex1.mmag = GS_FILTER_LINEAR;
    tex1.tex1.mmin = GS_FILTER_LINEAR;
    s32 tex1Register = GS_TEX1_2;
    if (inContext1 != 0) {
        tex1Register = GS_TEX1_1;
    }
    AddGifRegisterWrite((PacketWriter*)packet, tex1Register, tex1.bits);

    // CLAMP: each axis clamps when the table says so, else repeats.
    if (table->flags & TEXTURE_TABLE_CLAMP_U) {
        clamp.clamp.wms = GS_WRAP_CLAMP;
    }
    if (table->flags & TEXTURE_TABLE_CLAMP_V) {
        clamp.clamp.wmt = GS_WRAP_CLAMP;
    }
    s32 clampRegister = GS_CLAMP_2;
    if (inContext1 != 0) {
        clampRegister = GS_CLAMP_1;
    }
    AddGifRegisterWrite((PacketWriter*)packet, clampRegister, clamp.bits);
}

// Reads a palette record's 12 bytes from the level stream, turns its data offset into an address
// in the level's image data and works out its size in quadwords (four bytes a colour).
void ReadImageRecordB(void* stream, PaletteRecord* record)
{
    ReadBufferedStreamBytes((BufferedStream*)stream, PALETTE_RECORD_STREAM_SIZE, record);
    record->data = g_bufferedBlockData + record->dataOffset;
    record->blockCount = (u32)((record->colorCount << 2) + 15) >> 4;
}

// Reads the level's palette records (LoadScreenResources) and sizes their GS slots: the larger of
// the resident palettes' count and the others' count.
void LoadImageRecordsB(void* stream)
{
    s32 i;
    s32 count = ReadBufferedU16((BufferedStream*)stream);
    g_imageRecordCountB = count;
    g_imageRecordsB = (PaletteRecord*)AllocateZeroedFrontMemory(count * sizeof(PaletteRecord));
    g_imageSlotsB = 0;
    for (i = 0; i < g_imageRecordCountB; i++) {
        ReadImageRecordB(stream, &g_imageRecordsB[i]);
        if (g_imageRecordsB[i].flags & IMAGE_MASK_RESIDENT) {
            g_imageSlotsB++;
        }
    }
    {
        s32 residentCount = g_imageSlotsB;
        s32 otherCount = g_imageRecordCountB - residentCount;
        if (residentCount < otherCount) {
            g_imageSlotsB = otherCount;
        }
    }
}

// Reads an image record's 0x14 bytes from the level stream, works out its size in quadwords and
// turns its data offset into an address in the level's image data.
void ReadImageRecordA(void* stream, ImageRecord* record)
{
    ReadBufferedStreamBytes((BufferedStream*)stream, IMAGE_RECORD_STREAM_SIZE, record);
    u8* imageData = g_bufferedBlockData;
    u32 bytes = record->bytes;
    s32 dataOffset = record->dataOffset;
    record->blockCount = (bytes + 0xF) >> 4;
    record->data = imageData + dataOffset;
}

// Reads the level's image records (LoadScreenResources) and sizes their GS slots as
// LoadImageRecordsB does: the larger of the resident images' count and the others' count.
void LoadImageRecordsA(void* stream)
{
    s32 i;
    s32 count = ReadBufferedU16((BufferedStream*)stream);
    g_imageRecordCountA = count;
    g_imageRecordsA = (ImageRecord*)AllocateZeroedFrontMemory(count * sizeof(ImageRecord));
    g_imageSlotsA = 0;
    for (i = 0; i < g_imageRecordCountA; i++) {
        ReadImageRecordA(stream, &g_imageRecordsA[i]);
        if (g_imageRecordsA[i].flags & IMAGE_MASK_RESIDENT) {
            g_imageSlotsA++;
        }
    }
    {
        s32 residentCount = g_imageSlotsA;
        s32 otherCount = g_imageRecordCountA - residentCount;
        if (residentCount < otherCount) {
            g_imageSlotsA = otherCount;
        }
    }
}

// Reads the font count and each font record from a stream (each gets the mask bit of its index) and
// sets the default font to font id 0.
void LoadFonts(BufferedStream* self)
{
    g_fontCount = ReadBufferedU16(self);
    g_fontRecords = new LoadedFont[g_fontCount];
    for (s32 i = 0; i < g_fontCount; i++) {
        LoadFont(&g_fontRecords[i], self);
        g_fontRecords[i].mask = 1 << i;
    }
    g_defaultFont = GetFontById(0);
}

// Reads a texture table of an animated image record from the level stream: its 6-byte header, then
// its entries (u16 indexes of image records) and its cells (u16 indexes of palette records,
// TEXTURE_CELL_NONE for none), stored as arrays of record pointers.
void ReadTextureTable(void* stream, TextureTable* table)
{
    ReadBufferedStreamBytes((BufferedStream*)stream, TEXTURE_TABLE_STREAM_SIZE, table);
    if (table->entryCount != 0) {
        table->entries = (void**)AllocateFrontMemory(table->entryCount * sizeof(void*));
        for (s32 i = 0; i < table->entryCount; i++) {
            u16 index = ReadBufferedU16((BufferedStream*)stream);
            table->entries[i] = &g_imageRecordsA[index];
        }
    }
    if (table->cellCount != 0) {
        table->cells = (void**)AllocateFrontMemory(table->cellCount * sizeof(void*));
        for (s32 i = 0; i < table->cellCount; i++) {
            u16 index = ReadBufferedU16((BufferedStream*)stream);
            if (index == TEXTURE_CELL_NONE) {
                table->cells[i] = 0;
            } else {
                table->cells[i] = &g_imageRecordsB[index];
            }
        }
    }
}

// Loads a level's screen images from the level stream: the palette and image records, the animated
// image records (each with its animator, its texture tables and a zeroed buffer for each packet of a
// frame, by kind) and the fonts, then binds the animators. Last it places and uploads the resident
// images and builds their packets, uploads the fonts, sets up the screen elements and builds the
// uploads of the six image masks and the masked-images packet.
void LoadScreenResources(BufferedStream* stream)
{
    s32 i;
    s32 j;
    AnimRecord* record;
    CursorAnimator** nextAnimator;
    BumpAllocator residentBlocks;

    LoadImageRecordsB(stream);
    LoadImageRecordsA(stream);
    g_animRecordCount = ReadBufferedU16((BufferedStream*)stream);
    g_animRecords = (AnimRecord*)AllocateZeroedFrontMemory(g_animRecordCount * sizeof(AnimRecord));
    g_cursorAnimatorCount = ReadBufferedU16((BufferedStream*)stream);
    g_cursorAnimators = (CursorAnimator**)AllocateZeroedFrontMemory(g_cursorAnimatorCount * sizeof(CursorAnimator*));
    nextAnimator = g_cursorAnimators;
    for (i = 0; i < g_animRecordCount; i++) {
        // The record, its animator (if it has one) and its texture tables.
        record = &g_animRecords[i];
        ReadBufferedStreamBytes((BufferedStream*)stream, ANIM_RECORD_STREAM_SIZE, record);
        record->owner = ReadAnimator(stream);
        if (record->owner) {
            record->owner->cursor.record = record;
            *nextAnimator++ = record->owner;
        }
        record->elems = (TextureTable*)AllocateZeroedFrontMemory(record->nelem * sizeof(TextureTable));
        for (j = 0; j < record->nelem; j++) {
            TextureTable* table = &record->elems[j];
            ReadTextureTable(stream, table);
            table->record = record;
        }
        record->count = record->elems->entryCount;

        // The packets of each frame: three for a layered record, four for a four-pass one.
        switch (record->kind) {
        case ANIM_RECORD_LAYERED:
            record->entCount = 3;
            break;
        case ANIM_RECORD_DEPTH_GREATER:
        case ANIM_RECORD_BLENDED:
        case ANIM_RECORD_BRIGHTENED:
        case ANIM_RECORD_CONTEXT2:
        case ANIM_RECORD_TEXTURED_A:
        case ANIM_RECORD_TEXTURED_B:
        case ANIM_RECORD_TEXTURED_C:
        case ANIM_RECORD_UNTEXTURED:
        case ANIM_RECORD_FIXED_TEST:
            record->entCount = 1;
            break;
        case ANIM_RECORD_FOUR_PASS:
            record->entCount = 4;
            break;
        }
        record->ents = (AnimRecordEntry*)AllocateZeroedFrontMemory(record->entCount * sizeof(AnimRecordEntry));

        // Each packet's buffer, sized for what BuildAnimRecordGifPackets writes in it: a packet's
        // quadwords (the entry's type) times the frames. Written out per entry: an inline helper
        // taking the quadwords (reading them back or not) changes the register allocation.
        AnimRecordEntry* entries = record->ents;
        AnimRecordEntry* entry;
        switch (record->kind) {
        case ANIM_RECORD_DEPTH_GREATER:
        case ANIM_RECORD_TEXTURED_A:
        case ANIM_RECORD_TEXTURED_B:
        case ANIM_RECORD_TEXTURED_C:
        case ANIM_RECORD_FIXED_TEST:
            entries[0].type = 8;
            entries[0].addr = (s32)AllocateZeroedFrontMemory(record->count << 7);
            break;
        case ANIM_RECORD_FOUR_PASS: {
            s32 quadwords = (record->flags & ANIM_RECORD_FLAG_TEXTURED) ? 3 : 0;
            quadwords += 5;
            entry = entries + 1;
            entries[0].type = quadwords;
            entries[0].addr = (s32)AllocateZeroedFrontMemory((record->count * entries[0].type) << 4);
            entry->type = 5;
            entry->addr = (s32)AllocateZeroedFrontMemory((record->count * entry->type) << 4);
            entry = entries + 2;
            entry->type = 7;
            entry->addr = (s32)AllocateZeroedFrontMemory((record->count * entry->type) << 4);
            entry = entries + 3;
            entry->type = 4;
            entry->addr = (s32)AllocateZeroedFrontMemory(record->count << 6);
            break;
        }
        case ANIM_RECORD_BLENDED:
        case ANIM_RECORD_BRIGHTENED:
            entries[0].type = 6;
            entries[0].addr = (s32)AllocateZeroedFrontMemory((record->count * entries[0].type) << 4);
            break;
        case ANIM_RECORD_LAYERED:
            entry = entries + 1;
            entries[0].type = 8;
            entries[0].addr = (s32)AllocateZeroedFrontMemory(record->count << 7);
            entry->type = 8;
            entry->addr = (s32)AllocateZeroedFrontMemory(record->count << 7);
            entry = entries + 2;
            entry->type = 8;
            entry->addr = (s32)AllocateZeroedFrontMemory(record->count << 7);
            break;
        case ANIM_RECORD_CONTEXT2:
            entries[0].type = 7;
            entries[0].addr = (s32)AllocateZeroedFrontMemory((record->count * entries[0].type) << 4);
            break;
        case ANIM_RECORD_UNTEXTURED:
            entries[0].type = 4;
            entries[0].addr = (s32)AllocateZeroedFrontMemory(0x40);  // one packet, whatever the frame
            break;
        }
    }

    // The fonts, then the animators find their records.
    LoadFonts(stream);
    for (s32 k = 0; k < g_cursorAnimatorCount; k++) {
        g_cursorAnimators[k]->methods->bind(g_cursorAnimators[k]);
    }

    // The resident images go first in GS memory, the rest of it is the shared allocator's.
    InitBumpAllocator(&residentBlocks, GS_IMAGE_BLOCK_START, GS_MEMORY_BLOCKS);
    PlaceMaskedImages(IMAGE_MASK_RESIDENT, &residentBlocks, 0);
    BuildAnimRecordGifPackets(IMAGE_MASK_RESIDENT);
    InitBumpAllocator(&g_bumpAllocator, residentBlocks.next, GS_MEMORY_BLOCKS);
    UploadAllFontImages();
    InitScreenElements();
    for (s32 upload = 0; upload < IMAGE_MASK_UPLOAD_COUNT; upload++) {
        g_maskImageUploads[upload] = UploadImagesByMask((1 << upload) | IMAGE_MASK_UPLOADED);
    }
    g_maskedImagesPacket = BuildMaskedImagesPacket(IMAGE_MASK_PACKETED);
}

// Sends the resident images to the GS again (with a scratch allocator over the image blocks) and
// forgets the active image mask, so the next SwitchActiveImageMask sends its images too.
void SendResidentImages(void)
{
    s32 scratch[4];     // a BumpAllocator's room
    InitBumpAllocator((BumpAllocator*)scratch, GS_IMAGE_BLOCK_START, GS_MEMORY_BLOCKS);
    SendMaskedImagesToGif(IMAGE_MASK_RESIDENT, (BumpAllocator*)scratch);
    g_activeImageMask = 0;
}

// Applies the moved cursors, then, when the image mask changes, sends the new mask's images to the
// GS, rebuilds the animated records' packets of it and the mesh queue, and updates the listed
// objects that use the mask.
void SwitchActiveImageMask(s32 mask)
{
    FlushCursors();
    if (mask != g_activeImageMask) {
        ResetBumpAllocator(&g_bumpAllocator);
        SendMaskedImagesToGif(mask, (BumpAllocator*)&g_bumpAllocator);
        BuildAnimRecordGifPackets(mask);
        FlushMeshQueue();
        UpdateMatchingListedObjects(mask);
        g_fieldOffsetMode = 2;  // the vertical blank shifts the display by the field (HandleVblankStart)
        g_activeImageMask = mask;
    }
}

// Starts a packet of an animated record's frame in the frame's slot of one of its packet buffers.
static inline void StartFramePacket(PacketWriter* packet, AnimRecordEntry* entry, s32 frame)
{
    InitGifPacket(packet);
    UsePacketBufferMemory(packet, entry->type, entry->data + frame * entry->type);
}

// Closes a frame's packet and starts its next one in the next packet buffer's slot.
static inline void StartNextFramePacket(PacketWriter* packet, AnimRecordEntry* entry, s32 frame)
{
    CloseDmaTag(packet);
    ClearPacketBuffer(packet);
    UsePacketBufferMemory(packet, entry->type, entry->data + frame * entry->type);
}

// The primitives of the animated records' reserved draw data: Gouraud-shaded, blended strips and
// fans, ORed with their texture, fog or context flags.
#define FRAME_STRIP (GS_PRIM_TRIANGLE_STRIP | GS_PRIM_GOURAUD | GS_PRIM_BLEND)
#define FRAME_FAN (GS_PRIM_TRIANGLE_FAN | GS_PRIM_GOURAUD | GS_PRIM_BLEND)
// Their vertices' register lists: a textured vertex, a position with two unused words, and the
// layered passes' textured vertices with an unused word.
#define TEXTURED_VERTEX GIF_REGS3(GIF_REG_ST, GIF_REG_RGBAQ, GIF_REG_XYZF2)
#define POSITION_VERTEX GIF_REGS3(GIF_REG_NOP, GIF_REG_NOP, GIF_REG_XYZF2)
// ALPHA's (Cs - Cs) * As + Cs: the source alone, not blended.
#define GS_ALPHA_SOURCE_ONLY GS_ALPHA(GS_BLEND_SOURCE, GS_BLEND_SOURCE, GS_BLEND_SOURCE, GS_BLEND_SOURCE)
// ALPHA's (0 - 0) * FIX + Cd: the destination's colour kept (only alpha and depth are drawn).
#define GS_ALPHA_KEEP_DEST GS_ALPHA(GS_BLEND_ZERO, GS_BLEND_ZERO, GS_BLEND_FIX, GS_BLEND_DEST)

// Builds the GS set-up packets of every frame of the animated image records whose image mask holds
// all the bits of mask (LoadScreenResources for the resident images, SwitchActiveImageMask for a new
// mask): by the record's kind and flags, the alpha and depth test, the blend, the fog colour and
// the frame's texture (SendTextureRegisters), with GIF tags reserved for the record's vertices.
// Layered records get three packets a frame, four-pass ones four. Does nothing for a mask of 0.
void BuildAnimRecordGifPackets(s32 mask)
{
    PacketWriter packet;
    u8 halfColor[4];
    s32 i;
    s32 frame;
    AnimRecord* record;
    AnimRecordEntry* entry;
    u64 test;
    u64 blendB;

    if (mask == 0) {
        return;
    }
    for (i = 0; i < g_animRecordCount; i++) {
        record = &g_animRecords[i];
        if ((record->maskC & mask) != (u32)mask) {
            continue;
        }
        for (frame = 0; frame < record->count; frame++) {
            entry = record->ents;
            switch (record->kind) {
            // One textured packet: the test and blend by the kind and flags, the fog colour and the
            // texture.
            case ANIM_RECORD_DEPTH_GREATER:
            case ANIM_RECORD_TEXTURED_A:
            case ANIM_RECORD_TEXTURED_B:
            case ANIM_RECORD_TEXTURED_C:
            case ANIM_RECORD_FIXED_TEST:
                StartFramePacket(&packet, entry, frame);
                ReserveGifPackedData(&packet, FRAME_STRIP | GS_PRIM_TEXTURED | GS_PRIM_FOG, 0, 3, TEXTURED_VERTEX, 0);
                BeginGifTag(&packet, 0, 1, GIF_REG_AD);
                if (record->kind == ANIM_RECORD_FIXED_TEST) {
                    AddGifRegisterWrite(&packet, GS_TEST_1, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_RGB_ONLY, 0, 0, 1, GS_ZTEST_GEQUAL));
                    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA(GS_BLEND_DEST, GS_BLEND_SOURCE, GS_BLEND_DEST, GS_BLEND_SOURCE));
                } else if (record->flags & ANIM_RECORD_FLAG_OPAQUE) {
                    AddGifRegisterWrite(&packet, GS_TEST_1, GS_TEST(1, GS_ATEST_GEQUAL, 1, GS_AFAIL_KEEP, 0, 0, 1, GS_ZTEST_GREATER));
                    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA_SOURCE_ONLY);
                } else if (record->flags & ANIM_RECORD_FLAG_NO_ALPHA_TEST) {
                    test = (record->flags & ANIM_RECORD_FLAG_FAIL_RGB) ? GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_RGB_ONLY, 0, 0, 1, 0)
                                                                      : GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, 0);
                    test |= (record->kind != ANIM_RECORD_DEPTH_GREATER) ? GS_TEST(0, 0, 0, 0, 0, 0, 0, GS_ZTEST_ALWAYS)
                                                                       : GS_TEST(0, 0, 0, 0, 0, 0, 0, GS_ZTEST_GREATER);
                    AddGifRegisterWrite(&packet, GS_TEST_1, test);
                    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA_SOURCE_ONLY);
                } else if (record->flags & ANIM_RECORD_FLAG_INVERSE_BLEND) {
                    // The fields chosen at run time are doublewords: as ints the code differs.
                    test = GS_TEST(1, (u64)((record->kind == ANIM_RECORD_DEPTH_GREATER) ? GS_ATEST_GEQUAL : GS_ATEST_NEVER), 0x7E,
                                   (u64)((record->flags & ANIM_RECORD_FLAG_FAIL_RGB) ? GS_AFAIL_RGB_ONLY : GS_AFAIL_FRAME_ONLY), 0, 0, 1,
                                   (u64)((record->kind == ANIM_RECORD_DEPTH_GREATER) ? GS_ZTEST_GREATER : GS_ZTEST_ALWAYS));
                    AddGifRegisterWrite(&packet, GS_TEST_1, test);
                    // (Cd - B) * As + Cs, B the source or (additive) zero.
                    blendB = (record->flags & ANIM_RECORD_FLAG_ADDITIVE) ? GS_BLEND_ZERO : GS_BLEND_SOURCE;
                    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA(GS_BLEND_DEST, blendB, GS_BLEND_SOURCE, GS_BLEND_SOURCE));
                } else {
                    test = GS_TEST(1, (u64)((record->kind == ANIM_RECORD_DEPTH_GREATER) ? GS_ATEST_GEQUAL : GS_ATEST_NEVER), 0x7E,
                                   (u64)((record->flags & ANIM_RECORD_FLAG_FAIL_RGB) ? GS_AFAIL_RGB_ONLY : GS_AFAIL_FRAME_ONLY), 0, 0, 1,
                                   (u64)((record->kind == ANIM_RECORD_DEPTH_GREATER) ? GS_ZTEST_GREATER : GS_ZTEST_ALWAYS));
                    AddGifRegisterWrite(&packet, GS_TEST_1, test);
                    // (Cs - B) * As + Cd, B the destination (a mix) or (additive) zero.
                    blendB = (record->flags & ANIM_RECORD_FLAG_ADDITIVE) ? GS_BLEND_ZERO : GS_BLEND_DEST;
                    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA(GS_BLEND_SOURCE, blendB, GS_BLEND_SOURCE, GS_BLEND_DEST));
                }
                AddGifRegisterWrite(&packet, GS_FOGCOL, g_camera->fogColor);
                SendTextureRegisters(record->elems, frame, 0, record->kind, &packet);
                CloseDmaTag(&packet);
                break;
            // Four packets: the textured pass (or a plain one that sets the destination's colour),
            // a second plain one, a fogged pass in half the record's colour, and the reserved
            // tags of the strips and fans drawn with them.
            case ANIM_RECORD_FOUR_PASS:
                StartFramePacket(&packet, entry, frame);
                if (record->flags & ANIM_RECORD_FLAG_TEXTURED) {
                    ReserveGifPackedData(&packet, FRAME_STRIP | GS_PRIM_TEXTURED | GS_PRIM_FOG, 0, 3, TEXTURED_VERTEX, 0);
                    BeginGifTag(&packet, 0, 1, GIF_REG_AD);
                    AddGifRegisterWrite(&packet, GS_TEST_1, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_GREATER));
                    blendB = (record->flags & ANIM_RECORD_FLAG_ADDITIVE) ? GS_BLEND_ZERO : GS_BLEND_DEST;
                    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA(GS_BLEND_SOURCE, blendB, GS_BLEND_SOURCE, GS_BLEND_DEST));
                    AddGifRegisterWrite(&packet, GS_FOGCOL, g_camera->fogColor);
                    SendTextureRegisters(record->elems, frame, 0, record->kind, &packet);
                } else {
                    ReserveGifPackedData(&packet, FRAME_STRIP, 0, 3, POSITION_VERTEX, 0);
                    BeginGifTag(&packet, 0, 1, GIF_REG_AD);
                    AddGifRegisterWrite(&packet, GS_TEST_1, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_GREATER));
                    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA_KEEP_DEST);
                    AddGifRegisterWrite(&packet, GS_RGBAQ, GS_RGBAQ_BITS(0x20, 0, 0, 0, 1));
                }
                entry++;
                StartNextFramePacket(&packet, entry, frame);
                entry++;
                ReserveGifPackedData(&packet, FRAME_STRIP, 0, 3, POSITION_VERTEX, 0);
                BeginGifTag(&packet, 0, 1, GIF_REG_AD);
                AddGifRegisterWrite(&packet, GS_TEST_1, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_GREATER));
                AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA_KEEP_DEST);
                AddGifRegisterWrite(&packet, GS_RGBAQ, GS_RGBAQ_BITS(0, 0x20, 0, 0x80, 1));
                StartNextFramePacket(&packet, entry, frame);
                entry++;
                ReserveGifPackedData(&packet, FRAME_STRIP | GS_PRIM_FOG, 0, 3, POSITION_VERTEX, 0);
                BeginGifTag(&packet, 0, 5, GIF_REGS5(GIF_REG_AD, GIF_REG_AD, GIF_REG_AD, GIF_REG_ST, GIF_REG_RGBAQ));
                AddGifRegisterWrite(&packet, GS_TEST_1, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 1, 0, 1, GS_ZTEST_GREATER));
                blendB = (record->flags & ANIM_RECORD_FLAG_ADDITIVE) ? GS_BLEND_ZERO : GS_BLEND_DEST;
                AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA(GS_BLEND_SOURCE, blendB, GS_BLEND_SOURCE, GS_BLEND_DEST));
                AddGifRegisterWrite(&packet, GS_FOGCOL, g_camera->fogColor);
                AddGifStEntry(&packet, 0.0f, 0.0f, 1.0f);
                halfColor[0] = (record->color[0] + 1) >> 1;
                halfColor[1] = (record->color[1] + 1) >> 1;
                halfColor[2] = (record->color[2] + 1) >> 1;
                halfColor[3] = (record->color[3] + 1) >> 1;
                AddGifRgbaEntry(&packet, *(u32*)halfColor);
                StartNextFramePacket(&packet, entry, frame);
                if (record->flags & ANIM_RECORD_FLAG_TEXTURED) {
                    ReserveGifPackedData(&packet, FRAME_FAN | GS_PRIM_TEXTURED | GS_PRIM_FOG, 0, 3, TEXTURED_VERTEX, 0);
                } else {
                    ReserveGifPackedData(&packet, FRAME_FAN, 0, 3, POSITION_VERTEX, 0);
                }
                ReserveGifPackedData(&packet, FRAME_FAN | GS_PRIM_FOG, 0, 3, POSITION_VERTEX, 0);
                if (record->flags & ANIM_RECORD_FLAG_TEXTURED) {
                    ReserveGifPackedData(&packet, FRAME_FAN | GS_PRIM_TEXTURED, 0, 1, GIF_REG_XYZF2, 0);
                } else {
                    ReserveGifPackedData(&packet, FRAME_FAN, 0, 1, GIF_REG_XYZF2, 0);
                }
                ReserveGifPackedData(&packet, FRAME_FAN, 0, 1, GIF_REG_XYZF2, 0);
                CloseDmaTag(&packet);
                break;
            // One textured packet without reserved tags: the destination-alpha test, and a normal
            // blend (kind 2) or the destination brightened by the source's alpha (kind 3).
            case ANIM_RECORD_BLENDED:
            case ANIM_RECORD_BRIGHTENED:
                StartFramePacket(&packet, entry, frame);
                BeginGifTag(&packet, 0, 1, GIF_REG_AD);
                AddGifRegisterWrite(&packet, GS_TEST_1, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_RGB_ONLY, 1, 1, 1, GS_ZTEST_GEQUAL));
                if (record->kind == ANIM_RECORD_BLENDED) {
                    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA_NORMAL);
                } else {
                    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA(GS_BLEND_DEST, GS_BLEND_ZERO, GS_BLEND_SOURCE, GS_BLEND_DEST));
                }
                SendTextureRegisters(record->elems, frame, 0, record->kind, &packet);
                CloseGifTag(&packet, 1);
                break;
            // Three textured packets: the image (fogged), then palette cells 1 and 2 (or the
            // linked record's image) added over it without fog.
            case ANIM_RECORD_LAYERED: {
                StartFramePacket(&packet, entry, frame);
                ReserveGifPackedData(&packet, FRAME_STRIP | GS_PRIM_TEXTURED | GS_PRIM_FOG, 0, 4,
                                     GIF_REGS4(GIF_REG_ST, GIF_REG_RGBAQ, GIF_REG_NOP, GIF_REG_XYZF2), 0);
                BeginGifTag(&packet, 0, 1, GIF_REG_AD);
                if (record->flags & ANIM_RECORD_FLAG_OPAQUE) {
                    AddGifRegisterWrite(&packet, GS_TEST_1, GS_TEST(0, 0, 0, 0, 0, 0, 1, GS_ZTEST_GREATER));
                    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA_SOURCE_ONLY);
                } else {
                    AddGifRegisterWrite(&packet, GS_TEST_1,
                                        (record->flags & ANIM_RECORD_FLAG_FAIL_RGB)
                                            ? GS_TEST(1, GS_ATEST_GEQUAL, 0x7E, GS_AFAIL_RGB_ONLY, 0, 0, 1, GS_ZTEST_GREATER)
                                            : GS_TEST(1, GS_ATEST_GEQUAL, 0x7E, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_GREATER));
                    blendB = (record->flags & ANIM_RECORD_FLAG_ADDITIVE) ? GS_BLEND_ZERO : GS_BLEND_DEST;
                    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA(GS_BLEND_SOURCE, blendB, GS_BLEND_SOURCE, GS_BLEND_DEST));
                }
                entry++;
                AddGifRegisterWrite(&packet, GS_FOGCOL, g_camera->fogColor);
                SendTextureRegisters(record->elems, frame, 0, record->kind, &packet);
                StartNextFramePacket(&packet, entry, frame);
                ReserveGifPackedData(&packet, FRAME_STRIP | GS_PRIM_TEXTURED | GS_PRIM_FOG, 0, 4,
                                     GIF_REGS4(GIF_REG_ST, GIF_REG_NOP, GIF_REG_RGBAQ, GIF_REG_XYZF2), 0);
                BeginGifTag(&packet, 0, 1, GIF_REG_AD);
                AddGifRegisterWrite(&packet, GS_TEST_1, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_RGB_ONLY, 0, 0, 1, GS_ZTEST_GEQUAL));
                // Added: Cs * 1.0 + Cd when opaque, else Cs * As + Cd.
                if (record->flags & ANIM_RECORD_FLAG_OPAQUE) {
                    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA_FIX(GS_BLEND_SOURCE, GS_BLEND_ZERO, GS_BLEND_FIX, GS_BLEND_DEST, 0x80));
                } else {
                    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA(GS_BLEND_SOURCE, GS_BLEND_ZERO, GS_BLEND_SOURCE, GS_BLEND_DEST));
                }
                entry++;
                AddGifRegisterWrite(&packet, GS_FOGCOL, 0);
                SendTextureRegisters(record->elems, frame, 1, record->kind, &packet);
                StartNextFramePacket(&packet, entry, frame);
                ReserveGifPackedData(&packet, FRAME_STRIP | GS_PRIM_TEXTURED | GS_PRIM_FOG, 0, 4,
                                     GIF_REGS4(GIF_REG_ST, GIF_REG_RGBAQ, GIF_REG_NOP, GIF_REG_XYZF2), 0);
                BeginGifTag(&packet, 0, 1, GIF_REG_AD);
                AddGifRegisterWrite(&packet, GS_TEST_1, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_RGB_ONLY, 0, 0, 1, GS_ZTEST_GEQUAL));
                if (record->flags & ANIM_RECORD_FLAG_OPAQUE) {
                    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA_FIX(GS_BLEND_SOURCE, GS_BLEND_ZERO, GS_BLEND_FIX, GS_BLEND_DEST, 0x80));
                } else {
                    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA(GS_BLEND_SOURCE, GS_BLEND_ZERO, GS_BLEND_SOURCE, GS_BLEND_DEST));
                }
                AddGifRegisterWrite(&packet, GS_FOGCOL, 0);
                AnimRecord* linked = (AnimRecord*)FindAnimRecord(record->linkKey);
                if (linked) {
                    SendTextureRegisters(linked->elems, frame, 0, record->kind, &packet);
                } else {
                    SendTextureRegisters(record->elems, frame, 2, record->kind, &packet);
                }
                CloseDmaTag(&packet);
                break;
            }
            // One textured packet in drawing context 2, blended normally.
            case ANIM_RECORD_CONTEXT2:
                StartFramePacket(&packet, entry, frame);
                ReserveGifPackedData(&packet, FRAME_STRIP | GS_PRIM_CONTEXT2, 0, 3, TEXTURED_VERTEX, 0);
                BeginGifTag(&packet, 0, 1, GIF_REG_AD);
                AddGifRegisterWrite(&packet, GS_TEST_2, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS));
                AddGifRegisterWrite(&packet, GS_ALPHA_2, GS_ALPHA_NORMAL);
                SendTextureRegisters(record->elems, frame, 0, record->kind, &packet);
                CloseDmaTag(&packet);
                break;
            // One untextured packet that keeps the destination's colour. Its buffer holds one
            // packet (LoadScreenResources) [inference: such records have one frame].
            case ANIM_RECORD_UNTEXTURED:
                StartFramePacket(&packet, entry, frame);
                ReserveGifPackedData(&packet, FRAME_STRIP, 0, 3, GIF_REGS3(GIF_REG_NOP, GIF_REG_RGBAQ, GIF_REG_XYZF2), 0);
                BeginGifTag(&packet, 0, 1, GIF_REG_AD);
                AddGifRegisterWrite(&packet, GS_TEST_1, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_GEQUAL));
                AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA_KEEP_DEST);
                CloseDmaTag(&packet);
                break;
            }
        }
    }
}

// Forgets the level's screen resources when it is unloaded: its record tables, fonts, animators,
// pending cursors and image uploads, and empties the mesh queue.
void ResetScreenResources(void)
{
    g_animRecordCount = 0;
    g_animRecords = 0;
    g_imageRecordCountA = 0;
    g_imageRecordsA = 0;
    g_imageRecordCountB = 0;
    g_imageRecordsB = 0;
    g_defaultFont = 0;
    g_fontCount = 0;
    g_fontRecords = 0;
    FillMemory(g_fonts, 0, sizeof(g_fonts));
    g_activeImageMask = 0;
    g_cursorAnimatorCount = 0;
    g_cursorAnimators = 0;
    g_pendingCursors = 0;
    g_lastPendingCursor = 0;
    FillMemory(g_maskImageUploads, 0, sizeof(g_maskImageUploads));
    g_maskedImagesPacket = 0;
    InitMeshQueue();
}

LINKER_REMNANT(func_001B4180);

ASM_FUNC(func_001B4188);

// A value clamped to [low, high], as an inline function of its own: each clamp of ConvertHsvToRgb
// sets its 0 and 1 again.
static inline f32 ClampTo(f32 value, f32 low, f32 high)
{
    if (value < low) {
        return low;
    }
    if (high < value) {
        return high;
    }
    return value;
}

// Converts a colour from hue (degrees, 0 to 360, negative for none), saturation and value (0 to 1)
// in hsv to red, green and blue (0 to 1) in rgb. With no saturation the result is the grey of the
// value.
void ConvertHsvToRgb(ColorQuad* hsv, ColorQuad* rgb)
{
    f32 hue;
    if (0.0f <= hsv->v[0]) {
        hue = ClampTo(hsv->v[0], 0.0f, 360.0f);
    } else {
        hue = -1.0f;
    }
    f32 saturation = ClampTo(hsv->v[1], 0.0f, 1.0f);
    f32 value = ClampTo(hsv->v[2], 0.0f, 1.0f);
    if (saturation == 0.0f) {
        Vu0::Q(*rgb) = Vu0::FromFloats(value, value, value);
        return;
    }
    // Six sectors of 60 degrees, and the fraction of the way through the sector. The usual
    // formula's p, q and t: the value lowered by the saturation, falling and rising across it.
    if (hue == 360.0f) hue = 0.0f;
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

// Converts a colour from hue, saturation, value (the last two 0 to 255) to red, green, blue (0 to
// 255).
void ConvertHsv255ToRgb255(ColorQuad* hsv, f32* rgb)
{
    ColorQuad scaled = *hsv;
    scaled.v[1] = scaled.v[1] * (1.0f / 255.0f);
    scaled.v[2] = scaled.v[2] * (1.0f / 255.0f);
    ConvertHsvToRgb(&scaled, (ColorQuad*)rgb);
    rgb[0] = rgb[0] * 255.0f;
    rgb[1] = rgb[1] * 255.0f;
    rgb[2] = rgb[2] * 255.0f;
}

// Converts a colour from red, green, blue (0 to 255) to hue, saturation, value with the last two
// scaled to 0 to 255.
void ConvertRgb255ToHsv255(ColorQuad* rgb, f32* hsv)
{
    ColorQuad scaled;
    ColorQuad scale;
    Vu0::Q(scale) = Vu0::FromFloat(1.0f / 255.0f);
    Vu0::Q(scaled) = Vu0::MulX(Vu0::Q(*rgb), Vu0::Q(scale));
    ConvertRgbToHsv(&scaled, hsv);
    hsv[1] = hsv[1] * 255.0f;
    hsv[2] = hsv[2] * 255.0f;
}

LINKER_REMNANT(func_001B4670);

// Looks up the animated image record with this key; null for the key -1 (none) or no match.
AnimRecord* FindAnimRecord(s32 key)
{
    if (key == -1) {
        return 0;
    }
    s32 i = 0;
    if (i < g_animRecordCount) {
        AnimRecord* record = g_animRecords;
        do {
            if (record->key == key) {
                return record;
            }
            i++;
            record++;
        } while (i < g_animRecordCount);
    }
    return 0;
}

// Moves the cursor to a frame (clamped to its record's frames) and, if it changed, queues it for
// the next FlushCursors: pushed at the head of g_pendingCursors, g_lastPendingCursor being the
// list's last (the first pushed).
void SetCursorFrame(AnimCursor* cursor, s32 frame)
{
    if (cursor->record != 0) {
        s32 lastFrame = cursor->record->count - 1;
        if (frame < 0) {
            frame = 0;
        } else {
            frame = (lastFrame < frame) ? lastFrame : frame;
        }
        if (cursor->frame != frame) {
            AnimCursor* next = cursor->next;
            cursor->frame = frame;
            // Queued unless it is already: it has a next one, or it is the list's last.
            if (next == 0) {
                if (cursor != g_lastPendingCursor) {
                    if (g_lastPendingCursor == 0) {
                        g_lastPendingCursor = cursor;
                    }
                    cursor->next = g_pendingCursors;
                    g_pendingCursors = cursor;
                }
            }
        }
    }
}

// Moves the cursor's texture coordinates and, if they changed, queues it for the next
// FlushCursors as SetCursorFrame does.
void SetCursorCoords(AnimCursor* cursor, f32 u, f32 v)
{
    if (cursor->record == 0) return;
    if (cursor->u == u && cursor->v == v) return;
    cursor->u = u;
    AnimCursor* next = cursor->next;
    cursor->v = v;
    if (next != 0) return;
    if (cursor == g_lastPendingCursor) return;
    if (g_lastPendingCursor == 0) g_lastPendingCursor = cursor;
    cursor->next = g_pendingCursors;
    g_pendingCursors = cursor;
}

// Applies every cursor moved since the last flush (SwitchActiveImageMask, each frame): a frame
// cursor points each of its links' mesh queue entries at the frame's data, and every linked entry is
// sent again (SubmitMeshQueueEntry). The pending list is then emptied.
void FlushCursors(void)
{
    AnimCursor* cursor = g_pendingCursors;
    while (cursor != 0) {
        for (FrameLink* link = cursor->links; link != 0; link = link->next) {
            if (cursor->flags & ANIM_CURSOR_FRAMES) {
                link->dst->value = link->src->base + ((cursor->frame * link->src->stride) << 4);
            }
            SubmitMeshQueueEntry(link->dst);
        }
        AnimCursor* next = cursor->next;
        cursor->next = 0;
        cursor = next;
    }
    g_pendingCursors = 0;
    g_lastPendingCursor = 0;
}

// Steps every cursor animator by dt (slot 2), each at most once per game tick (ClaimAnimatorStep).
void StepAnimators(f32 dt)
{
    for (s32 i = 0; i < g_cursorAnimatorCount; i++) {
        CursorAnimator* animator = g_cursorAnimators[i];
        if (ClaimAnimatorStep(animator) != 0) {
            void (*step)(CursorAnimator*, f32) = animator->methods->step;
            if (step != 0) {
                step(animator, dt);
            }
        }
    }
}

// The size in bytes of an animator of a type, 0 for an unknown type.
s32 GetAnimatorSize(s32 type)
{
    switch (type) {
    case ANIMATOR_FRAME_RUN:
    case ANIMATOR_FRAME_PING_PONG:
        return sizeof(FrameRunAnimator);
    case ANIMATOR_RANDOM_JUMP:
    case ANIMATOR_ANGLE_FRAME:
        return sizeof(RandomJumpAnimator);
    case ANIMATOR_CROSSFADE:
        return sizeof(CrossfadeAnimator);
    case ANIMATOR_SCROLL:
        return sizeof(ScrollAnimator);
    case ANIMATOR_CIRCLE:
        return sizeof(CircleAnimator);
    case ANIMATOR_TRIANGLE:
        return sizeof(TriangleAnimator);
    }
    return 0;
}

// The method table of an animator type, null for an unknown type.
void* GetAnimatorMethods(s32 type)
{
    switch (type) {
    case ANIMATOR_FRAME_RUN: return (void*)g_frameRunAnimatorMethods;
    case ANIMATOR_FRAME_PING_PONG: return (void*)g_framePingPongAnimatorMethods;
    case ANIMATOR_RANDOM_JUMP: return (void*)g_randomJumpAnimatorMethods;
    case ANIMATOR_ANGLE_FRAME: return (void*)g_angleFrameAnimatorMethods;
    case ANIMATOR_CROSSFADE: return g_crossfadeAnimatorMethods;
    case ANIMATOR_SCROLL: return (void*)g_scrollAnimatorMethods;
    case ANIMATOR_CIRCLE: return (void*)g_circleAnimatorMethods;
    case ANIMATOR_TRIANGLE: return (void*)g_triangleAnimatorMethods;
    }
    return 0;
}

// Reads an animator from the level stream (LoadScreenResources, for each animated image record):
// its type (ANIMATOR_NONE for none), then an animator of that type's size with its method table,
// which loads itself (slot 0) from the parameters that follow. Null for none.
CursorAnimator* ReadAnimator(void* stream)
{
    s32 type = ReadBufferedU16((BufferedStream*)stream);
    CursorAnimator* result = 0;
    if (type != ANIMATOR_NONE) {
        CursorAnimator* animator = (CursorAnimator*)AllocateZeroedFrontMemory(GetAnimatorSize(type));
        void* methods = GetAnimatorMethods(type);
        animator->type = type;
        animator->methods = (const CursorAnimatorMethods*)methods;
        AnimatorParams params;
        ReadBufferedStreamBytes((BufferedStream*)stream, ANIMATOR_PARAMS_STREAM_SIZE, &params);
        animator->methods->load(animator, &params);
        result = animator;
    }
    return result;
}

// Slot 0's shared part: stores the record's key and makes the cursor a frame cursor (with the
// stream's flag when the parameters set it).
void LoadAnimatorBase(CursorAnimator* self, const AnimatorParams* params)
{
    s32 flags = self->cursor.flags;
    self->recordKey = params->recordKey;
    self->cursor.flags = flags | ANIM_CURSOR_FRAMES;
    if (params->flag != 0) {
        self->cursor.flags = flags | ANIM_CURSOR_FRAMES | ANIM_CURSOR_STREAM_FLAG;
    }
}

// Slot 1's shared part: looks up the animator's record by its key if it has none yet.
void BindAnimatorRecord(CursorAnimator* self)
{
    if (self->cursor.record == 0) {
        self->cursor.record = FindAnimRecord(self->recordKey);
    }
}

// True the first time it is called in a game tick, so an animator is stepped only once per tick.
s32 ClaimAnimatorStep(CursorAnimator* animator)
{
    if (animator->stamp != g_gameTime) {
        animator->stamp = g_gameTime;
        return 1;
    }
    return 0;
}

// Slot 3 of an animator without progress: always 0.
f32 GetAnimatorZeroProgress(void)
{
    return 0.0f;
}

// Slot 5: the animator's cursor if it animates this record, else null.
AnimCursor* FindAnimatorCursor(CursorAnimator* self, const AnimRecord* record)
{
    if (record->key == self->recordKey) {
        return &self->cursor;
    }
    return 0;
}

// Draws a frame-run animator's next run: its length (giving the rate, frames per second) and the
// wait before it, from their ranges.
static inline void ChooseFrameRun(FrameRunAnimator* animator)
{
    f32 duration = RandomFloatInRange(animator->durMin, animator->durMax);
    animator->rate = (f32)animator->cursor.record->count / duration;
    f32 wait = RandomFloatInRange(animator->waitMin, animator->waitMax);
    animator->chosenWait = wait;
    animator->wait = wait;
}

// Slot 0 of a frame run: the base, the run length and wait ranges and the starting frame.
void LoadFrameRunAnimator(FrameRunAnimator* self, AnimatorParams* params)
{
    LoadAnimatorBase(self, params);
    self->durMin = params->f4;
    self->durMax = params->f8;
    self->waitMin = params->fC;
    self->waitMax = params->f10;
    self->pos = (f32)params->startFrame;
}

// Slot 1 of a frame run: binds the record, then draws the first run.
void BindFrameRunAnimator(FrameRunAnimator* self)
{
    BindAnimatorRecord(self);
    if (self->cursor.record != 0) {
        ChooseFrameRun(self);
    }
}

// Slot 2 of a frame run: plays the record's frames through in a loop. It waits out its wait,
// advances the frame by the rate, draws the next run at the end of the frames, and shows the
// frame (wrapped).
void StepFrameRunAnimator(FrameRunAnimator* self, f32 dt)
{
    if (self->cursor.record == 0) {
        return;
    }
    if (self->cursor.record->count < 2) {
        return;
    }
    if (self->wait > 0.0f) {
        self->wait = self->wait - dt;
        return;
    }
    self->pos = self->pos + self->rate * dt;
    if ((f32)self->cursor.record->count <= self->pos) {
        ChooseFrameRun(self);
    }
    f32 wrapped = WrapModulo(self->pos, (f32)self->cursor.record->count);
    self->pos = wrapped;
    SetCursorFrame(&self->cursor, (s32)wrapped);
}

// Slot 3 of a frame run: how far through its run and wait it is, 0 to 1 (the time played over
// the run's time plus the wait).
f32 GetFrameRunProgress(FrameRunAnimator* self)
{
    return (self->pos / self->rate) / ((f32)self->cursor.record->count / self->rate + self->chosenWait);
}

// Draws a ping-pong animator's next run: its length (giving the rate, forward and back over the
// frames) and the wait before it, from their ranges.
static inline void ChoosePingPongRun(FramePingPongAnimator* animator)
{
    f32 duration = RandomFloatInRange(animator->durMin, animator->durMax);
    animator->rate = (f32)(animator->cursor.record->count * 2) / duration;
    f32 wait = RandomFloatInRange(animator->waitMin, animator->waitMax);
    animator->chosenWait = wait;
    animator->wait = wait;
}

// Slot 0 of a ping-pong: the base, the run length and wait ranges and the starting frame.
void LoadFramePingPongAnimator(FramePingPongAnimator* self, AnimatorParams* params)
{
    LoadAnimatorBase(self, params);
    self->durMin = params->f4;
    self->durMax = params->f8;
    self->waitMin = params->fC;
    self->waitMax = params->f10;
    self->pos = (f32)params->startFrame;
}

// Slot 1 of a ping-pong: binds the record, then draws the first run.
void BindFramePingPongAnimator(FramePingPongAnimator* self)
{
    BindAnimatorRecord(self);
    if (self->cursor.record != 0) {
        ChoosePingPongRun(self);
    }
}

// Slot 2 of a ping-pong: plays the record's frames forward and back. It waits out its wait,
// advances the frame by the rate, turns back at the end of the frames, and back below the first
// frame draws the next run; then it shows the frame.
void StepFramePingPongAnimator(FramePingPongAnimator* self, f32 dt)
{
    AnimRecord* record = self->cursor.record;
    if (record == 0) return;
    if (record->count < 2) return;
    if (0.0f < self->wait) {
        self->wait = self->wait - dt;
        return;
    }
    f32 advance = self->rate * dt;
    f32 pos = self->pos + advance;
    self->pos = pos;
    if ((f32)record->count <= pos) {
        self->pos = pos - advance;
        self->rate = -self->rate;
    }
    if (self->pos < 0.0f) {
        self->pos = 0.0f;
        ChoosePingPongRun(self);
    }
    SetCursorFrame(&self->cursor, (s32)self->pos);
}

// Slot 3 of a ping-pong: how far through its run and wait it is, 0 to 1 (on the way back the
// frames played are counted from the end of the run).
f32 GetFramePingPongProgress(FramePingPongAnimator* self)
{
    f32 speed = self->rate;
    f32 played;
    if (speed < 0.0f) {
        speed = -speed;
        played = (f32)(self->cursor.record->count << 1) - self->pos;
    } else {
        played = self->pos;
    }
    return (played / speed) / ((f32)(self->cursor.record->count << 1) / speed + self->chosenWait);
}

// Slot 0 of a random jump: the base and the shortest and longest wait.
void LoadRandomJumpAnimator(RandomJumpAnimator* self, AnimatorParams* params)
{
    LoadAnimatorBase(self, params);
    self->waitMin = params->f4;
    self->waitMax = params->f8;
}

// Slot 2 of a random jump: waits out its wait, then jumps the cursor forward by 1 to count - 1
// frames (wrapping, so always to another frame) and draws the next wait. Does nothing with fewer
// than two frames.
void StepRandomJumpAnimator(RandomJumpAnimator* self, f32 dt)
{
    AnimRecord* record = self->cursor.record;
    if (record == 0)
        return;
    s32 count = record->count;
    if (count < 2)
        return;
    if (0.0f < self->wait) {
        self->wait = self->wait - dt;
        return;
    }
    s32 jump = RandomIntInRange(1, count - 1);
    s32 frame = (self->cursor.frame + jump) % self->cursor.record->count;
    SetCursorFrame(&self->cursor, frame);
    self->wait = RandomFloatInRange(self->waitMin, self->waitMax);
}

// Slot 0 of an angle frame: the base, the start phase (ANGLE_PHASE_RANDOM for a random one) and
// the size of one sector, a full turn divided by the stream's sector count.
void LoadAngleFrameAnimator(AngleFrameAnimator* self, AnimatorParams* params)
{
    LoadAnimatorBase(self, params);
    self->phase = params->f4;
    f32 sectorCount = (f32)(u32)params->i8;
    f32 sector = TWO_PI / sectorCount;
    self->sector = sector;
    if (self->phase == ANGLE_PHASE_RANDOM) {
        self->phase = RandomFloatInRange(0.0f, sector);
    }
}

// Slot 1 of an angle frame: binds the record and sets the angle of one frame, the sector divided
// by the frames (with two frames or more).
void BindAngleFrameAnimator(AngleFrameAnimator* self)
{
    BindAnimatorRecord(self);
    if (self->cursor.record != 0) {
        s32 frameCount = self->cursor.record->count;
        if (frameCount >= 2) {
            self->step = self->sector / (f32)frameCount;
        }
    }
}

// Slot 4 of an angle frame: for a part drawn by DrawModelPart, shows the frame of the angle it
// faces (its own facing, or the camera's when it faces the camera): the angle from the start
// phase, wrapped to one sector, divided by one frame's angle.
void FollowObjectAngle(AngleFrameAnimator* self, void* unused, DrawnPart* drawn)
{
    if (self->cursor.record == 0) {
        return;
    }
    if (self->cursor.record->count < 2) {
        return;
    }
    if (drawn->vt != (void*)DrawModelPart) {
        return;
    }
    FacingXY* facing;
    if (drawn->part->cameraFacing != 0) {
        facing = &drawn->vec;
    } else {
        facing = (FacingXY*)g_camera->forward;
    }
    f32 angle = ArctangentOfRatio(facing->y, facing->x);
    f32 intoSector = WrapModulo(self->phase - angle, self->sector);
    s32 frame = (s32)(intoSector / self->step);
    SetCursorFrame(&self->cursor, frame);
}

// Slot 0 of a scroll: the base, the two axes' velocities and wrap sizes, both scales 1, and the
// cursor made a coordinates cursor.
void LoadScrollAnimator(ScrollAnimator* self, AnimatorParams* params)
{
    LoadAnimatorBase(self, params);
    self->velU = params->f4;
    self->velV = params->f8;
    self->wrapU = params->fC;
    self->wrapV = params->f10;
    self->mulV = 1.0f;
    self->mulU = 1.0f;
    self->cursor.flags = (self->cursor.flags & ~ANIM_CURSOR_FRAMES) | ANIM_CURSOR_COORDS;
}

// Slot 2 of a scroll: moves the cursor's texture coordinates by velocity times scale times dt,
// wrapped.
void StepScrollAnimator(ScrollAnimator* self, f32 dt)
{
    if (self->cursor.record != 0) {
        f32 u = FloatRemainder(self->cursor.u + self->velU * self->mulU * dt, self->wrapU);
        f32 v = FloatRemainder(self->cursor.v + self->velV * self->mulV * dt, self->wrapV);
        SetCursorCoords(&self->cursor, u, v);
    }
}

// Slot 3 of a scroll: how far it has gone, 0 to 1: the mean of the two axes' fractions of their
// wrap (an axis with no velocity counts as half).
f32 GetScrollProgress(ScrollAnimator* self)
{
    f32 result = 0.0f;
    if (self->velU != 0.0f)
        result = (self->cursor.u / self->wrapU) * 0.5f;
    else
        result = 0.5f;
    if (self->velV != 0.0f)
        result += (self->cursor.v / self->wrapV) * 0.5f;
    else
        result += 0.5f;
    return result;
}

// Sets the scales of the scroll's two axes.
void SetScrollScale(ScrollAnimator* self, f32 scaleU, f32 scaleV)
{
    self->mulU = scaleU;
    self->mulV = scaleV;
}

// Slot 0 of a circle: the base, the angular speed, radius and centre, and the cursor made a
// coordinates cursor.
void LoadCircleAnimator(CircleAnimator* self, AnimatorParams* params)
{
    LoadAnimatorBase(self, params);
    self->omega = params->f4;
    self->radius = params->f8;
    self->centerU = params->fC;
    self->centerV = params->f10;
    self->cursor.flags = (self->cursor.flags & ~ANIM_CURSOR_FRAMES) | ANIM_CURSOR_COORDS;
}

// Slot 2 of a circle: puts the cursor's texture coordinates on the circle, at the angle the game
// time and the angular speed give.
void StepCircleAnimator(CircleAnimator* self)
{
    if (self->cursor.record != 0) {
        f32 coords[2];
        f32 angle = WrapAngle(g_gameTime * self->omega);
        ComputeSinCos(angle, &coords[0], &coords[1]);
        coords[0] = coords[0] * self->radius + self->centerU;
        coords[1] = coords[1] * self->radius + self->centerV;
        SetCursorCoords(&self->cursor, coords[0], coords[1]);
    }
}

// Slot 3 of a circle: how far round the circle it is, 0 to 1.
f32 GetCircleProgress(CircleAnimator* self)
{
    f32 angle = WrapModulo(g_gameTime * self->omega, TWO_PI);
    return angle * (1.0f / TWO_PI);
}

// Slot 0 of a triangle: the base, the coordinates' origin and their four limits (stored relative
// to the origin), and the cursor made a coordinates cursor.
void LoadTriangleAnimator(TriangleAnimator* self, AnimatorParams* params)
{
    LoadAnimatorBase(self, params);
    s32 flags = self->cursor.flags;
    self->uOffset = params->f4;
    self->vOffset = params->f8;
    self->uMin = params->fC - params->f4;
    self->uMax = params->f10 - params->f4;
    self->vMin = params->vLow - params->f8;
    f32 vMax = params->vHigh - params->f8;
    self->cursor.flags = (flags & ~ANIM_CURSOR_FRAMES) | ANIM_CURSOR_COORDS;
    self->vMax = vMax;
}

// Slot 6 of a triangle: the addresses of the strip's point count, points and coordinates, which the
// caller fills in.
void GetTriangleOutputs(TriangleAnimator* self, void** outputs)
{
    outputs[0] = &self->count;
    outputs[1] = &self->points;
    outputs[2] = &self->coords;
}
