// SPDX-License-Identifier: CC0-1.0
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

// The GS TEST and ALPHA register values, from their fields (public GS documentation).
#define GS_TEST_REG(ate, atst, aref, afail, date, datm, zte, ztst) \
    ((u64)(ate) | ((u64)(atst) << 1) | ((u64)(aref) << 4) | ((u64)(afail) << 12) | ((u64)(date) << 14) | \
     ((u64)(datm) << 15) | ((u64)(zte) << 16) | ((u64)(ztst) << 17))
#define GS_ALPHA_REG(a, b, c, d, fix) \
    ((u64)(a) | ((u64)(b) << 2) | ((u64)(c) << 4) | ((u64)(d) << 6) | ((u64)(fix) << 32))

// A GIF register word, built from a zeroed doubleword.
struct GifWord {
    u64 bits;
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

// ORs the image's texture word with the palette cell's bits (if there is one) for an entry and a
// cell; the cell table has three cells per entry for records of kind 0.
u64 GetTextureRegisterBits(TextureTable* t, s32 entry, s32 cell)
{
    ImageRecord* e = ((ImageRecord**)t->entries)[entry];
    s32 stride = 1;
    if (t->record->kind == 0) stride = 3;
    PaletteRecord* c = ((PaletteRecord**)t->cells)[entry * stride + cell];
    u64 r = e->texWord;
    if (c != 0) r |= c->texWordBits;
    return r;
}

// Adds to a GIF packet the three texture register writes (the TEX0 and TEX1 pair and the CLAMP one,
// each for context 1 or 2 by the record's kind) of a texture table's image entry and palette cell, with
// the clamp bits from the table's two flags.
void SendTextureRegisters(TextureTable* obj, s32 entry, s32 cell, s32 flag, void* ctx)
{
    GifWord a;
    GifWord b;
    GifWord c;
    GifWord d;
    GifWord e;
    s32 sel = flag ^ 5;
    u64 one = 1;

    FillMemory(&a, 0, 8);
    FillMemory(&b, 0, 8);
    FillMemory(&c, 0, 8);
    FillMemory(&d, 0, 8);
    FillMemory(&e, 0, 8);

    // TEX0: the image and palette (context 2 for kind 5, else context 1).
    a.bits = GetTextureRegisterBits(obj, entry, cell);
    s32 kindA = 7;
    if (sel != 0) {
        kindA = 6;
    }
    AddGifRegisterWrite((PacketWriter*)ctx, kindA, a.bits);

    // TEX1: fixed level of detail, bilinear filtering.
    b.bits = ((b.bits | one | 0x20) & ~0x1C0ULL) | 0x40;
    s32 kindB = 0x15;
    if (sel != 0) {
        kindB = 0x14;
    }
    AddGifRegisterWrite((PacketWriter*)ctx, kindB, b.bits);

    // CLAMP: clamp in u (flag 1) and in v (flag 2), else repeat.
    if (obj->flags & 1) {
        e.bits = (e.bits & ~3ULL) | one;
    }
    if (obj->flags & 2) {
        e.bits = (e.bits & ~0xCULL) | 4;
    }
    s32 kindC = 9;
    if (sel != 0) {
        kindC = 8;
    }
    AddGifRegisterWrite((PacketWriter*)ctx, kindC, e.bits);
}

// Reads a 12-byte palette record, makes its data an address from the image base and computes its
// size in 16-byte blocks.
void ReadImageRecordB(void* stream, PaletteRecord* record)
{
    ReadBufferedStreamBytes((BufferedStream*)stream, 12, record);
    record->data = g_bufferedBlockData + record->dataOffset;
    record->blockCount = (u32)((record->colorCount << 2) + 15) >> 4;
}

// Reads the table of B image records (0x18 bytes each, the palettes) from a stream and works out
// the number of slots it needs: the records flagged 0x10000000 count as already placed, and the
// slot count is raised to the number of the others if that is larger.
void LoadImageRecordsB(void* self)
{
    s32 i;
    s32 count = ReadBufferedU16((BufferedStream*)self);
    g_imageRecordCountB = count;
    g_imageRecordsB = (PaletteRecord*)AllocateZeroedFrontMemory(count * 0x18);
    g_imageSlotsB = 0;
    for (i = 0; i < g_imageRecordCountB; i++) {
        ReadImageRecordB(self, &g_imageRecordsB[i]);
        if (g_imageRecordsB[i].flags & 0x10000000) {
            g_imageSlotsB++;
        }
    }
    {
        s32 done = g_imageSlotsB;
        s32 left = g_imageRecordCountB - done;
        if (done < left) {
            g_imageSlotsB = left;
        }
    }
}

// Reads a 0x14-byte image record, makes its data an address from the image base and computes its
// size in 16-byte blocks.
void ReadImageRecordA(void* self, ImageRecord* obj)
{
    ReadBufferedStreamBytes((BufferedStream*)self, 0x14, obj);
    u8* base = g_bufferedBlockData;
    u32 bytes = obj->bytes;
    s32 off = obj->dataOffset;
    obj->blockCount = (bytes + 0xF) >> 4;
    obj->data = base + off;
}

// Reads the table of A image records (0x20 bytes each) from a stream and works out the number of
// slots needed in the same way as LoadImageRecordsB, counting the records flagged 0x10000000
// against the rest.
void LoadImageRecordsA(void* self)
{
    s32 i;
    s32 count = ReadBufferedU16((BufferedStream*)self);
    g_imageRecordCountA = count;
    g_imageRecordsA = (ImageRecord*)AllocateZeroedFrontMemory(count * 0x20);
    g_imageSlotsA = 0;
    for (i = 0; i < g_imageRecordCountA; i++) {
        ReadImageRecordA(self, &g_imageRecordsA[i]);
        if (g_imageRecordsA[i].flags & 0x10000000) {
            g_imageSlotsA++;
        }
    }
    {
        s32 done = g_imageSlotsA;
        s32 left = g_imageRecordCountA - done;
        if (done < left) {
            g_imageSlotsA = left;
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

// Reads a texture table from a stream: its 6-byte header, then its entries (u16 indexes into the A
// image records) and its cells (u16 indexes into the B image records, 0xFFFF for none) as arrays of
// pointers.
void ReadTextureTable(void* self, TextureTable* o)
{
    ReadBufferedStreamBytes((BufferedStream*)self, 6, o);
    if (o->entryCount != 0) {
        o->entries = (void**)AllocateFrontMemory(o->entryCount * 4);
        for (s32 i = 0; i < o->entryCount; i++) {
            u16 idx = ReadBufferedU16((BufferedStream*)self);
            o->entries[i] = (void*)((u32)g_imageRecordsA + (idx << 5));
        }
    }
    if (o->cellCount != 0) {
        o->cells = (void**)AllocateFrontMemory(o->cellCount * 4);
        for (s32 i = 0; i < o->cellCount; i++) {
            u16 idx = ReadBufferedU16((BufferedStream*)self);
            if (idx == 0xFFFF) {
                o->cells[i] = 0;
            } else {
                o->cells[i] = (void*)((u32)g_imageRecordsB + idx * 0x18);
            }
        }
    }
}

// Loads the screen's image resources from a stream: the two image record tables, the animated image
// records (each with its animator, texture tables and zeroed packet buffers sized by kind) and the
// fonts, and binds the cursor animators. It then places, packs and uploads the images of the masks
// 0x10000000, the fonts and six more masks, and builds the masked-images packet (0x20000000).
void LoadScreenResources(BufferedStream* self)
{
    s32 i;
    s32 j;
    AnimRecord* rec;
    CursorAnimator** out;
    BumpAllocator f;

    LoadImageRecordsB(self);
    LoadImageRecordsA(self);
    g_animRecordCount = ReadBufferedU16((BufferedStream*)self);
    g_animRecords = (AnimRecord*)AllocateZeroedFrontMemory(g_animRecordCount * 0x28);
    g_cursorAnimatorCount = ReadBufferedU16((BufferedStream*)self);
    g_cursorAnimators = (CursorAnimator**)AllocateZeroedFrontMemory(g_cursorAnimatorCount * 4);
    out = g_cursorAnimators;
    // Each animated record: its animator (a cursor), its texture tables and, by kind, the
    // packet buffers its frames need.
    for (i = 0; i < g_animRecordCount; i++) {
        rec = &g_animRecords[i];
        ReadBufferedStreamBytes((BufferedStream*)self, 0x14, rec);
        rec->owner = ReadAnimator(self);
        if (rec->owner) {
            rec->owner->cursor.record = rec;
            *out++ = rec->owner;
        }
        rec->elems = (TextureTable*)AllocateZeroedFrontMemory(rec->nelem * 0x14);
        for (j = 0; j < rec->nelem; j++) {
            TextureTable* e = (TextureTable*)((u8*)rec->elems + j * 0x14);
            ReadTextureTable(self, e);
            e->record = rec;
        }
        rec->count = rec->elems->entryCount;
        switch (rec->kind) {
        case 0:
            rec->entCount = 3;
            break;
        case 1:
        case 2:
        case 3:
        case 5:
        case 6:
        case 7:
        case 8:
        case 9:
        case 10:
            rec->entCount = 1;
            break;
        case 4:
            rec->entCount = 4;
            break;
        }
        rec->ents = (AnimRecordEntry*)AllocateZeroedFrontMemory(rec->entCount * 8);
        AnimRecordEntry* arr = rec->ents;
        AnimRecordEntry* e;
        switch (rec->kind) {
        case 1:
        case 6:
        case 7:
        case 8:
        case 10:
            arr[0].type = 8;
            arr[0].addr = (s32)AllocateZeroedFrontMemory(rec->count << 7);
            break;
        case 4: {
            s32 n = (rec->flags & 2) ? 3 : 0;
            n += 5;
            e = arr + 1;
            arr[0].type = n;
            arr[0].addr = (s32)AllocateZeroedFrontMemory((rec->count * arr[0].type) << 4);
            e->type = 5;
            e->addr = (s32)AllocateZeroedFrontMemory((rec->count * e->type) << 4);
            e = arr + 2;
            e->type = 7;
            e->addr = (s32)AllocateZeroedFrontMemory((rec->count * e->type) << 4);
            e = arr + 3;
            e->type = 4;
            e->addr = (s32)AllocateZeroedFrontMemory(rec->count << 6);
            break;
        }
        case 2:
        case 3:
            arr[0].type = 6;
            arr[0].addr = (s32)AllocateZeroedFrontMemory((rec->count * arr[0].type) << 4);
            break;
        case 0:
            e = arr + 1;
            arr[0].type = 8;
            arr[0].addr = (s32)AllocateZeroedFrontMemory(rec->count << 7);
            e->type = 8;
            e->addr = (s32)AllocateZeroedFrontMemory(rec->count << 7);
            e = arr + 2;
            e->type = 8;
            e->addr = (s32)AllocateZeroedFrontMemory(rec->count << 7);
            break;
        case 5:
            arr[0].type = 7;
            arr[0].addr = (s32)AllocateZeroedFrontMemory((rec->count * arr[0].type) << 4);
            break;
        case 9:
            arr[0].type = 4;
            arr[0].addr = (s32)AllocateZeroedFrontMemory(0x40);
            break;
        }
    }
    // Then the fonts and the cursors, and the images: placed, packed and uploaded by mask.
    LoadFonts(self);
    for (s32 k = 0; k < g_cursorAnimatorCount; k++) {
        g_cursorAnimators[k]->methods->bind(g_cursorAnimators[k]);
    }
    InitBumpAllocator(&f, 0x1E00, 0x4000);
    PlaceMaskedImages(0x10000000, &f, 0);
    BuildAnimRecordGifPackets(0x10000000);
    InitBumpAllocator(&g_bumpAllocator, f.next, 0x4000);
    UploadAllFontImages();
    InitScreenElements();
    for (s32 m = 0; m < 6; m++) {
        g_maskImageUploads[m] = UploadImagesByMask((1 << m) | 0x40000000);
    }
    g_maskedImagesPacket = BuildMaskedImagesPacket(0x20000000);
}

// Sends the resident images (mask 0x10000000) to the GIF with a small temporary allocator and
// resets the active mask to 0.
void SendResidentImages(void)
{
    s32 scratch[4];
    InitBumpAllocator((BumpAllocator*)scratch, 0x1E00, 0x4000);
    SendMaskedImagesToGif(0x10000000, (BumpAllocator*)scratch);
    g_activeImageMask = 0;
}

// Flushes the cursors, and when the mask changes sends the images of the new mask to the GIF,
// rebuilds the animated records' packets and the mesh queue, and updates the listed objects.
void SwitchActiveImageMask(s32 self)
{
    FlushCursors();
    if (self != g_activeImageMask) {
        ResetBumpAllocator(&g_bumpAllocator);
        SendMaskedImagesToGif(self, (BumpAllocator*)&g_bumpAllocator);
        BuildAnimRecordGifPackets(self);
        FlushMeshQueue();
        UpdateMatchingListedObjects(self);
        g_fieldOffsetMode = 2;
        g_activeImageMask = self;
    }
}

// Builds the GS packets of every animated image record whose mask holds all the bits of mask: for
// each frame of the record, by its kind (0 to 10), the TEST and ALPHA register writes from the
// record's flags, the fog colour and the texture registers (SendTextureRegisters); kinds 0 and 4
// build several packets per frame. Does nothing for a mask of 0.
void BuildAnimRecordGifPackets(s32 mask)
{
    PacketWriter buf;
    u8 col[4];
    s32 i;
    s32 j;
    AnimRecord* rec;
    AnimRecordEntry* ents;
    u64 test;
    u64 sel;

    if (mask == 0) {
        return;
    }
    for (i = 0; i < g_animRecordCount; i++) {
        rec = &g_animRecords[i];
        if ((rec->maskC & mask) != (u32)mask) {
            continue;
        }
        for (j = 0; j < rec->count; j++) {
            ents = rec->ents;
            // One packet per frame: TEST and ALPHA by the record's flags (kind 10 and flag 8 fixed
            // settings, flag 0x20 and 0x10 test variants), the fog colour and the texture.
            switch (rec->kind) {
            case 1:
            case 6:
            case 7:
            case 8:
            case 10:
                InitGifPacket(&buf);
                UsePacketBufferMemory(&buf, ents->type, ents->data + j * ents->type);
                ReserveGifPackedData(&buf, 0x7C, 0, 3, 0x412, 0);
                BeginGifTag(&buf, 0, 1, 0xE);
                if (rec->kind == 10) {
                    AddGifRegisterWrite(&buf, 0x47, 0x53001);
                    AddGifRegisterWrite(&buf, 0x42, 0x11);
                } else if (rec->flags & 8) {
                    AddGifRegisterWrite(&buf, 0x47, 0x7001B);
                    AddGifRegisterWrite(&buf, 0x42, 0);
                } else if (rec->flags & 0x20) {
                    test = (rec->flags & 4) ? 0x13001 : 0x11001;
                    test |= (rec->kind != 1) ? 0x20000 : 0x60000;
                    AddGifRegisterWrite(&buf, 0x47, test);
                    AddGifRegisterWrite(&buf, 0x42, 0);
                } else if (rec->flags & 0x10) {
                    test = GS_TEST_REG(1, (rec->kind == 1) ? 5 : 0, 0x7E, (rec->flags & 4) ? 3 : 1, 0, 0, 1, (rec->kind == 1) ? 3 : 1);
                    AddGifRegisterWrite(&buf, 0x47, test);
                    sel = (rec->flags & 1) ? 2 : 0;
                    AddGifRegisterWrite(&buf, 0x42, GS_ALPHA_REG(1, sel, 0, 0, 0));
                } else {
                    test = GS_TEST_REG(1, (rec->kind == 1) ? 5 : 0, 0x7E, (rec->flags & 4) ? 3 : 1, 0, 0, 1, (rec->kind == 1) ? 3 : 1);
                    AddGifRegisterWrite(&buf, 0x47, test);
                    sel = (rec->flags & 1) ? 2 : 1;
                    AddGifRegisterWrite(&buf, 0x42, GS_ALPHA_REG(0, sel, 0, 1, 0));
                }
                AddGifRegisterWrite(&buf, 0x3D, g_camera->fogColor);
                SendTextureRegisters(rec->elems, j, 0, rec->kind, &buf);
                CloseDmaTag(&buf);
                break;
            // Four packets per frame: the textured pass (or a plain one), two untextured setup
            // passes, a colour pass at half the record's colour, and the reserved draw data.
            case 4:
                InitGifPacket(&buf);
                UsePacketBufferMemory(&buf, ents->type, ents->data + j * ents->type);
                if (rec->flags & 2) {
                    ReserveGifPackedData(&buf, 0x7C, 0, 3, 0x412, 0);
                    BeginGifTag(&buf, 0, 1, 0xE);
                    AddGifRegisterWrite(&buf, 0x47, 0x71001);
                    sel = (rec->flags & 1) ? 2 : 1;
                    AddGifRegisterWrite(&buf, 0x42, GS_ALPHA_REG(0, sel, 0, 1, 0));
                    AddGifRegisterWrite(&buf, 0x3D, g_camera->fogColor);
                    SendTextureRegisters(rec->elems, j, 0, rec->kind, &buf);
                } else {
                    ReserveGifPackedData(&buf, 0x4C, 0, 3, 0x4FF, 0);
                    BeginGifTag(&buf, 0, 1, 0xE);
                    AddGifRegisterWrite(&buf, 0x47, 0x71001);
                    AddGifRegisterWrite(&buf, 0x42, 0x6A);
                    AddGifRegisterWrite(&buf, 1, 0x100000020);
                }
                ents++;
                CloseDmaTag(&buf);
                ClearPacketBuffer(&buf);
                UsePacketBufferMemory(&buf, ents->type, ents->data + j * ents->type);
                ents++;
                ReserveGifPackedData(&buf, 0x4C, 0, 3, 0x4FF, 0);
                BeginGifTag(&buf, 0, 1, 0xE);
                AddGifRegisterWrite(&buf, 0x47, 0x71001);
                AddGifRegisterWrite(&buf, 0x42, 0x6A);
                AddGifRegisterWrite(&buf, 1, 0x180002000);
                CloseDmaTag(&buf);
                ClearPacketBuffer(&buf);
                UsePacketBufferMemory(&buf, ents->type, ents->data + j * ents->type);
                ents++;
                ReserveGifPackedData(&buf, 0x6C, 0, 3, 0x4FF, 0);
                BeginGifTag(&buf, 0, 5, 0x12EEE);
                AddGifRegisterWrite(&buf, 0x47, 0x75001);
                sel = (rec->flags & 1) ? 2 : 1;
                AddGifRegisterWrite(&buf, 0x42, GS_ALPHA_REG(0, sel, 0, 1, 0));
                AddGifRegisterWrite(&buf, 0x3D, g_camera->fogColor);
                AddGifStEntry(&buf, 0.0f, 0.0f, 1.0f);
                col[0] = (rec->color[0] + 1) >> 1;
                col[1] = (rec->color[1] + 1) >> 1;
                col[2] = (rec->color[2] + 1) >> 1;
                col[3] = (rec->color[3] + 1) >> 1;
                AddGifRgbaEntry(&buf, *(u32*)col);
                CloseDmaTag(&buf);
                ClearPacketBuffer(&buf);
                UsePacketBufferMemory(&buf, ents->type, ents->data + j * ents->type);
                if (rec->flags & 2) {
                    ReserveGifPackedData(&buf, 0x7D, 0, 3, 0x412, 0);
                } else {
                    ReserveGifPackedData(&buf, 0x4D, 0, 3, 0x4FF, 0);
                }
                ReserveGifPackedData(&buf, 0x6D, 0, 3, 0x4FF, 0);
                if (rec->flags & 2) {
                    ReserveGifPackedData(&buf, 0x5D, 0, 1, 4, 0);
                } else {
                    ReserveGifPackedData(&buf, 0x4D, 0, 1, 4, 0);
                }
                ReserveGifPackedData(&buf, 0x4D, 0, 1, 4, 0);
                CloseDmaTag(&buf);
                break;
            // A plain textured setup, alpha by kind.
            case 2:
            case 3:
                InitGifPacket(&buf);
                UsePacketBufferMemory(&buf, ents->type, ents->data + j * ents->type);
                BeginGifTag(&buf, 0, 1, 0xE);
                AddGifRegisterWrite(&buf, 0x47, 0x5F001);
                if (rec->kind == 2) {
                    AddGifRegisterWrite(&buf, 0x42, 0x44);
                } else {
                    AddGifRegisterWrite(&buf, 0x42, 0x49);
                }
                SendTextureRegisters(rec->elems, j, 0, rec->kind, &buf);
                CloseGifTag(&buf, 1);
                break;
            // Three textured passes per frame: the image, then palette cells 1 and 2 (or the linked
            // record's image) without fog.
            case 0: {
                InitGifPacket(&buf);
                UsePacketBufferMemory(&buf, ents->type, ents->data + j * ents->type);
                ReserveGifPackedData(&buf, 0x7C, 0, 4, 0x4F12, 0);
                BeginGifTag(&buf, 0, 1, 0xE);
                if (rec->flags & 8) {
                    AddGifRegisterWrite(&buf, 0x47, 0x70000);
                    AddGifRegisterWrite(&buf, 0x42, 0);
                } else {
                    AddGifRegisterWrite(&buf, 0x47, (rec->flags & 4) ? 0x737EB : 0x717EB);
                    sel = (rec->flags & 1) ? 2 : 1;
                    AddGifRegisterWrite(&buf, 0x42, GS_ALPHA_REG(0, sel, 0, 1, 0));
                }
                ents++;
                AddGifRegisterWrite(&buf, 0x3D, g_camera->fogColor);
                SendTextureRegisters(rec->elems, j, 0, rec->kind, &buf);
                CloseDmaTag(&buf);
                ClearPacketBuffer(&buf);
                UsePacketBufferMemory(&buf, ents->type, ents->data + j * ents->type);
                ReserveGifPackedData(&buf, 0x7C, 0, 4, 0x41F2, 0);
                BeginGifTag(&buf, 0, 1, 0xE);
                AddGifRegisterWrite(&buf, 0x47, 0x53001);
                if (rec->flags & 8) {
                    AddGifRegisterWrite(&buf, 0x42, 0x8000000068);
                } else {
                    AddGifRegisterWrite(&buf, 0x42, 0x48);
                }
                ents++;
                AddGifRegisterWrite(&buf, 0x3D, 0);
                SendTextureRegisters(rec->elems, j, 1, rec->kind, &buf);
                CloseDmaTag(&buf);
                ClearPacketBuffer(&buf);
                UsePacketBufferMemory(&buf, ents->type, ents->data + j * ents->type);
                ReserveGifPackedData(&buf, 0x7C, 0, 4, 0x4F12, 0);
                BeginGifTag(&buf, 0, 1, 0xE);
                AddGifRegisterWrite(&buf, 0x47, 0x53001);
                if (rec->flags & 8) {
                    AddGifRegisterWrite(&buf, 0x42, 0x8000000068);
                } else {
                    AddGifRegisterWrite(&buf, 0x42, 0x48);
                }
                AddGifRegisterWrite(&buf, 0x3D, 0);
                AnimRecord* found = (AnimRecord*)FindAnimRecord(rec->linkKey);
                if (found) {
                    SendTextureRegisters(found->elems, j, 0, rec->kind, &buf);
                } else {
                    SendTextureRegisters(rec->elems, j, 2, rec->kind, &buf);
                }
                CloseDmaTag(&buf);
                break;
            }
            // Context 2's TEST and ALPHA with the texture.
            case 5:
                InitGifPacket(&buf);
                UsePacketBufferMemory(&buf, ents->type, ents->data + j * ents->type);
                ReserveGifPackedData(&buf, 0x24C, 0, 3, 0x412, 0);
                BeginGifTag(&buf, 0, 1, 0xE);
                AddGifRegisterWrite(&buf, 0x48, 0x31001);
                AddGifRegisterWrite(&buf, 0x43, 0x44);
                SendTextureRegisters(rec->elems, j, 0, rec->kind, &buf);
                CloseDmaTag(&buf);
                break;
            // Untextured, fixed TEST and ALPHA.
            case 9:
                InitGifPacket(&buf);
                UsePacketBufferMemory(&buf, ents->type, ents->data + j * ents->type);
                ReserveGifPackedData(&buf, 0x4C, 0, 3, 0x41F, 0);
                BeginGifTag(&buf, 0, 1, 0xE);
                AddGifRegisterWrite(&buf, 0x47, 0x51001);
                AddGifRegisterWrite(&buf, 0x42, 0x6A);
                CloseDmaTag(&buf);
                break;
            }
        }
    }
}

// Clears the level's screen resources: its record tables, fonts, animators and image masks.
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
    FillMemory(g_fonts, 0, 0x14);
    g_activeImageMask = 0;
    g_cursorAnimatorCount = 0;
    g_cursorAnimators = 0;
    g_pendingCursors = 0;
    g_lastPendingCursor = 0;
    FillMemory(g_maskImageUploads, 0, 0x18);
    g_maskedImagesPacket = 0;
    InitMeshQueue();
}

LINKER_REMNANT(func_001B4180);

ASM_FUNC(func_001B4188);

// A value clamped to [lo, hi], as an inline function of its own: each clamp of ConvertHsvToRgb
// sets its 0 and 1 again.
static inline f32 ClampTo(f32 v, f32 lo, f32 hi)
{
    if (v < lo) {
        return lo;
    }
    if (hi < v) {
        return hi;
    }
    return v;
}

// Converts a colour from hue (degrees, 0 to 360, negative for none), saturation and value (0 to 1)
// in hsv to red, green and blue (0 to 1) in rgb. With no saturation the result is the grey of the
// value.
void ConvertHsvToRgb(ColorQuad* hsv, ColorQuad* rgb)
{
    f32 h;
    if (0.0f <= hsv->v[0]) {
        h = ClampTo(hsv->v[0], 0.0f, 360.0f);
    } else {
        h = -1.0f;
    }
    f32 s = ClampTo(hsv->v[1], 0.0f, 1.0f);
    f32 v = ClampTo(hsv->v[2], 0.0f, 1.0f);
    if (s == 0.0f) {
        Vu0::Q(*rgb) = Vu0::FromFloats(v, v, v);
        return;
    }
    // Six sectors of 60 degrees: i the sector, f the way through it.
    if (h == 360.0f) h = 0.0f;
    h *= 0.016666668f;
    s32 i = (s32)RoundDown(h);
    f32 f = h - (f32)i;
    f32 p = v * (1.0f - s);
    f32 q = v * (1.0f - s * f);
    f32 t = v * (1.0f - s * (1.0f - f));
    switch (i) {
    case 0:
    case 6:
        Vu0::Q(*rgb) = Vu0::FromFloats(v, t, p);
        break;
    case 1:
        Vu0::Q(*rgb) = Vu0::FromFloats(q, v, p);
        break;
    case 2:
        Vu0::Q(*rgb) = Vu0::FromFloats(p, v, t);
        break;
    case 3:
        Vu0::Q(*rgb) = Vu0::FromFloats(p, q, v);
        break;
    case 4:
        Vu0::Q(*rgb) = Vu0::FromFloats(t, p, v);
        break;
    case 5:
        Vu0::Q(*rgb) = Vu0::FromFloats(v, p, q);
        break;
    }
}

// Converts a colour from hue, saturation, value (the last two 0 to 255) to red, green, blue (0 to
// 255).
void ConvertHsv255ToRgb255(ColorQuad* src, f32* dst)
{
    ColorQuad scaled = *src;
    scaled.v[1] = scaled.v[1] * 0.003921569f;
    scaled.v[2] = scaled.v[2] * 0.003921569f;
    ConvertHsvToRgb(&scaled, (ColorQuad*)dst);
    dst[0] = dst[0] * 255.0f;
    dst[1] = dst[1] * 255.0f;
    dst[2] = dst[2] * 255.0f;
}

// Converts a colour from red, green, blue (0 to 255) to hue, saturation, value with the last two
// scaled to 0 to 255.
void ConvertRgb255ToHsv255(ColorQuad* src, f32* dst)
{
    ColorQuad scaled;
    ColorQuad k;
    Vu0::Q(k) = Vu0::FromFloat(0.003921569f);
    Vu0::Q(scaled) = Vu0::MulX(Vu0::Q(*src), Vu0::Q(k));
    ConvertRgbToHsv(&scaled, dst);
    dst[1] = dst[1] * 255.0f;
    dst[2] = dst[2] * 255.0f;
}

LINKER_REMNANT(func_001B4670);

// Looks up the animation record with this key in the table; null for -1 or no match.
AnimRecord* FindAnimRecord(s32 key)
{
    if (key == -1) {
        return 0;
    }
    s32 i = 0;
    if (i < g_animRecordCount) {
        AnimRecord* p = g_animRecords;
        do {
            if (p->key == key) {
                return p;
            }
            i++;
            p++;
        } while (i < g_animRecordCount);
    }
    return 0;
}

// Moves the cursor to a frame (clamped to its record) and, if it changed, queues it for the next
// flush.
void SetCursorFrame(AnimCursor* cursor, s32 frame)
{
    if (cursor->record != 0) {
        s32 hi = cursor->record->count - 1;
        if (frame < 0) {
            frame = 0;
        } else {
            frame = (hi < frame) ? hi : frame;
        }
        if (cursor->frame != frame) {
            AnimCursor* n = cursor->next;
            cursor->frame = frame;
            if (n == 0) {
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

// Moves the cursor's texture coordinates and, if they changed, queues it for the next flush.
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

// Applies every cursor changed since the last flush: for each link of a cursor with flag 1 the
// destination's data pointer is moved to the current frame, and the destination mesh queue entry is
// resubmitted. The pending list is then emptied.
void FlushCursors(void)
{
    AnimCursor* n = g_pendingCursors;
    while (n != 0) {
        for (FrameLink* e = n->links; e != 0; e = e->next) {
            if (n->flags & 1) {
                e->dst->value = e->src->base + ((n->frame * e->src->stride) << 4);
            }
            SubmitMeshQueueEntry(e->dst);
        }
        AnimCursor* nx = n->next;
        n->next = 0;
        n = nx;
    }
    g_pendingCursors = 0;
    g_lastPendingCursor = 0;
}

// Runs the step method of each cursor animator, at most once per game tick (ClaimAnimatorStep).
void StepAnimators(f32 t)
{
    for (s32 i = 0; i < g_cursorAnimatorCount; i++) {
        CursorAnimator* o = g_cursorAnimators[i];
        if (ClaimAnimatorStep(o) != 0) {
            void (*fn)(CursorAnimator*, f32) = o->methods->step;
            if (fn != 0) {
                fn(o, t);
            }
        }
    }
}

// Gives the size in bytes of an animator of type 1 to 8, 0 for another.
s32 GetAnimatorSize(s32 k)
{
    switch (k) {
    case 1:
    case 2:
        return 0x4C;
    case 3:
    case 4:
        return 0x38;
    case 5:
        return 0x78;
    case 6:
        return 0x44;
    case 7:
        return 0x3C;
    case 8:
        return 0x50;
    }
    return 0;
}

// Gives the method table of animator type 1 to 8 (frame run, ping-pong, random jump, angle frame,
// crossfade, scroll, circle, triangle), null otherwise.
void* GetAnimatorMethods(s32 n)
{
    switch (n) {
    case 1: return ((u8*)g_frameRunAnimatorMethods);
    case 2: return ((u8*)g_framePingPongAnimatorMethods);
    case 3: return ((u8*)g_randomJumpAnimatorMethods);
    case 4: return ((u8*)g_angleFrameAnimatorMethods);
    case 5: return g_crossfadeAnimatorMethods;
    case 6: return ((u8*)g_scrollAnimatorMethods);
    case 7: return ((u8*)g_circleAnimatorMethods);
    case 8: return ((u8*)g_triangleAnimatorMethods);
    }
    return 0;
}

// Reads an animator type from the stream (0 means none), allocates the animator of that size, sets
// its method table and has it load its 0x1C bytes of parameters.
CursorAnimator* ReadAnimator(void* stream)
{
    s32 type = ReadBufferedU16((BufferedStream*)stream);
    CursorAnimator* result = 0;
    if (type != 0) {
        CursorAnimator* o = (CursorAnimator*)AllocateZeroedFrontMemory(GetAnimatorSize(type));
        void* vt = GetAnimatorMethods(type);
        o->type = type;
        o->methods = (const CursorAnimatorMethods*)vt;
        u32 buf[8];
        ReadBufferedStreamBytes((BufferedStream*)stream, 0x1C, buf);
        o->methods->load(o, (AnimatorParams*)buf);
        result = o;
    }
    return result;
}

// Stores the record key and sets cursor flag 1 (and 4 when the parameters ask for it).
void LoadAnimatorBase(CursorAnimator* self, const AnimatorParams* src)
{
    s32 old = self->cursor.flags;
    self->recordKey = src->recordKey;
    self->cursor.flags = old | 1;
    if (src->flag != 0) {
        self->cursor.flags = old | 5;
    }
}

// Looks up the animator's record by its key if it has none yet.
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

// Progress of an animator that has none: always 0.
f32 GetAnimatorZeroProgress(void)
{
    return 0.0f;
}

// Gives the animator's cursor if the record has its key, else null.
AnimCursor* FindAnimatorCursor(CursorAnimator* self, const AnimRecord* key)
{
    if (key->key == self->recordKey) {
        return &self->cursor;
    }
    return 0;
}

// Loads the base, then the play length and wait ranges and the starting position.
void LoadFrameRunAnimator(FrameRunAnimator* p, AnimatorParams* s)
{
    LoadAnimatorBase(p, s);
    p->durMin = s->f4;
    p->durMax = s->f8;
    p->waitMin = s->fC;
    p->waitMax = s->f10;
    p->pos = (f32)s->startFrame;
}

// Binds the record, then draws the play length and wait from their ranges: the rate is the frame
// count over the length, and the starting wait is the one drawn.
void BindFrameRunAnimator(FrameRunAnimator* p)
{
    BindAnimatorRecord(p);
    if (p->cursor.record != 0) {
        f32 a = RandomFloatInRange(p->durMin, p->durMax);
        p->rate = (f32)p->cursor.record->count / a;
        f32 b = RandomFloatInRange(p->waitMin, p->waitMax);
        p->chosenWait = b;
        p->wait = b;
    }
}

// The per-frame step of an animator that plays its record's frames through in a loop: waits for its
// random wait to pass, advances the position by the rate, and at the end of the frames picks a new
// random duration and wait, wraps the position and sets the cursor frame.
void StepFrameRunAnimator(FrameRunAnimator* p, f32 dt)
{
    if (p->cursor.record == 0) {
        return;
    }
    if (p->cursor.record->count < 2) {
        return;
    }
    if (p->wait > 0.0f) {
        p->wait = p->wait - dt;
        return;
    }
    p->pos = p->pos + p->rate * dt;
    if ((f32)p->cursor.record->count <= p->pos) {
        f32 a = RandomFloatInRange(p->durMin, p->durMax);
        p->rate = (f32)p->cursor.record->count / a;
        f32 b = RandomFloatInRange(p->waitMin, p->waitMax);
        p->chosenWait = b;
        p->wait = b;
    }
    f32 t = WrapModulo(p->pos, (f32)p->cursor.record->count);
    p->pos = t;
    SetCursorFrame(&p->cursor, (s32)t);
}

// How far through a play and its wait the animator is, 0 to 1.
f32 GetFrameRunProgress(FrameRunAnimator* p)
{
    return (p->pos / p->rate) / ((f32)p->cursor.record->count / p->rate + p->chosenWait);
}

// Loads the base, then the play length and wait ranges and the starting position.
void LoadFramePingPongAnimator(FramePingPongAnimator* p, AnimatorParams* s)
{
    LoadAnimatorBase(p, s);
    p->durMin = s->f4;
    p->durMax = s->f8;
    p->waitMin = s->fC;
    p->waitMax = s->f10;
    p->pos = (f32)s->startFrame;
}

// Binds the record, then draws the play length and wait from their ranges: the rate is twice the
// frame count over the length, and the starting wait is the one drawn.
void BindFramePingPongAnimator(FramePingPongAnimator* p)
{
    BindAnimatorRecord(p);
    if (p->cursor.record != 0) {
        f32 a = RandomFloatInRange(p->durMin, p->durMax);
        p->rate = (f32)(p->cursor.record->count * 2) / a;
        f32 b = RandomFloatInRange(p->waitMin, p->waitMax);
        p->chosenWait = b;
        p->wait = b;
    }
}

// The per-frame step of an animator that plays its record's frames forward and back: waits for its
// random wait to pass, advances the position by the rate and turns around at the last frame; back
// at 0 it picks a new random duration (setting the rate) and wait, and sets the cursor frame to the
// position.
void StepFramePingPongAnimator(FramePingPongAnimator* p, f32 dt)
{
    AnimRecord* d = p->cursor.record;
    if (d == 0) return;
    if (d->count < 2) return;
    if (0.0f < p->wait) {
        p->wait = p->wait - dt;
        return;
    }
    f32 prod = p->rate * dt;
    f32 sum = p->pos + prod;
    p->pos = sum;
    if ((f32)d->count <= sum) {
        p->pos = sum - prod;
        p->rate = -p->rate;
    }
    if (p->pos < 0.0f) {
        p->pos = 0.0f;
        f32 a = RandomFloatInRange(p->durMin, p->durMax);
        p->rate = (f32)(p->cursor.record->count * 2) / a;
        f32 b = RandomFloatInRange(p->waitMin, p->waitMax);
        p->chosenWait = b;
        p->wait = b;
    }
    SetCursorFrame(&p->cursor, (s32)p->pos);
}

// How far through a play and its wait the animator is, 0 to 1 (the position counted back from the
// end on the way back).
f32 GetFramePingPongProgress(FramePingPongAnimator* p)
{
    f32 x = p->rate;
    f32 a;
    if (x < 0.0f) {
        x = -x;
        a = (f32)(p->cursor.record->count << 1) - p->pos;
    } else {
        a = p->pos;
    }
    return (a / x) / ((f32)(p->cursor.record->count << 1) / x + p->chosenWait);
}

// Loads the base and the shortest and longest wait.
void LoadRandomJumpAnimator(RandomJumpAnimator* p, AnimatorParams* s)
{
    LoadAnimatorBase(p, s);
    p->waitMin = s->f4;
    p->waitMax = s->f8;
}

// Counts down the wait; when over, jumps the cursor by a random 1 to count-1 frames (wrapping) and
// draws the next wait. Does nothing with fewer than two frames.
void StepRandomJumpAnimator(RandomJumpAnimator* self, f32 x)
{
    AnimRecord* p = self->cursor.record;
    if (p == 0)
        return;
    s32 count = p->count;
    if (count < 2)
        return;
    if (0.0f < self->wait) {
        self->wait = self->wait - x;
        return;
    }
    s32 v = RandomIntInRange(1, count - 1);
    s32 rem = (self->cursor.frame + v) % self->cursor.record->count;
    SetCursorFrame(&self->cursor, rem);
    self->wait = RandomFloatInRange(self->waitMin, self->waitMax);
}

// Loads the base, then the start phase (the largest float means a random one) and the size of one
// sector, 2 pi divided by the sector count.
void LoadAngleFrameAnimator(AngleFrameAnimator* self, AnimatorParams* key)
{
    LoadAnimatorBase(self, key);
    self->phase = key->f4;
    f32 d = (f32)(u32)key->i8;
    f32 q = 6.2831855f / d;
    self->sector = q;
    if (self->phase == 3.4028234663852886e+38f) {
        self->phase = RandomFloatInRange(0.0f, q);
    }
}

// Binds the record and sets the step to one sector divided by the frame count (two frames or more).
void BindAngleFrameAnimator(AngleFrameAnimator* p)
{
    BindAnimatorRecord(p);
    if (p->cursor.record != 0) {
        s32 n = p->cursor.record->count;
        if (n >= 2) {
            p->step = p->sector / (f32)n;
        }
    }
}

// For a part drawn with the model draw function, turns the angle of its facing (or the camera's
// when the part has no own facing) into the frame of the cursor: the angle taken from the start
// phase, wrapped to one sector, then divided by the step.
void FollowObjectAngle(AngleFrameAnimator* p, void* object, DrawnPart* q)
{
    if (p->cursor.record == 0) {
        return;
    }
    if (p->cursor.record->count < 2) {
        return;
    }
    if (*(void**)q != (void*)DrawModelPart) {
        return;
    }
    FacingXY* vv;
    if (q->part->cameraFacing != 0) {
        vv = &q->vec;
    } else {
        vv = (FacingXY*)g_camera->forward;
    }
    f32 t = ArctangentOfRatio(vv->y, vv->x);
    f32 r = WrapModulo(p->phase - t, p->sector);
    s32 k = (s32)(r / p->step);
    SetCursorFrame(&p->cursor, k);
}

// Loads the base, then the two velocities and wrap sizes; both scales start at 1 and the cursor is
// set to the coordinate mode.
void LoadScrollAnimator(ScrollAnimator* p, AnimatorParams* s)
{
    LoadAnimatorBase(p, s);
    p->velU = s->f4;
    p->velV = s->f8;
    p->wrapU = s->fC;
    p->wrapV = s->f10;
    p->mulV = 1.0f;
    p->mulU = 1.0f;
    p->cursor.flags = (p->cursor.flags & ~1) | 2;
}

// Advances the cursor's texture coordinates by velocity times scale times t, wrapped.
void StepScrollAnimator(ScrollAnimator* p, f32 t)
{
    if (p->cursor.record != 0) {
        f32 u = FloatRemainder(p->cursor.u + p->velU * p->mulU * t, p->wrapU);
        f32 v = FloatRemainder(p->cursor.v + p->velV * p->mulV * t, p->wrapV);
        SetCursorCoords(&p->cursor, u, v);
    }
}

// How far the scroll has gone, 0 to 1: the mean of the two axes' fractions of their wrap (an axis
// with no velocity counts as half).
f32 GetScrollProgress(ScrollAnimator* p) { f32 result=0.0f; if (p->velU != 0.0f) result=(p->cursor.u/p->wrapU)*0.5f; else result=0.5f; if (p->velV != 0.0f) result += (p->cursor.v/p->wrapV)*0.5f; else result += 0.5f; return result; }

// Sets the scale of the scroll's two axes.
void SetScrollScale(ScrollAnimator* p, f32 a, f32 b)
{
    p->mulU = a;
    p->mulV = b;
}

// Loads the base, then omega, radius and circle centre; the cursor is set to the coordinate mode.
void LoadCircleAnimator(CircleAnimator* p, AnimatorParams* s)
{
    LoadAnimatorBase(p, s);
    p->omega = s->f4; p->radius = s->f8; p->centerU = s->fC; p->centerV = s->f10; p->cursor.flags = (p->cursor.flags & ~1) | 2;
}

// Moves the cursor's texture coordinates on a circle: angle from the game time and omega, scaled by
// the radius around the centre.
void StepCircleAnimator(CircleAnimator* self)
{
    if (self->cursor.record != 0) {
        f32 t[2];
        f32 ang = WrapAngle(g_gameTime * self->omega);
        ComputeSinCos(ang, &t[0], &t[1]);
        t[0] = t[0] * self->radius + self->centerU;
        t[1] = t[1] * self->radius + self->centerV;
        SetCursorCoords(&self->cursor, t[0], t[1]);
    }
}

// How far round the circle the animator is, 0 to 1.
f32 GetCircleProgress(CircleAnimator* p)
{
    f32 a = WrapModulo(g_gameTime * p->omega, 6.2831855f);
    return a * 0.15915494f;
}

// Loads the base, then the origin and the four limits (stored relative to the origin) of the
// triangle's coordinates, and sets the cursor to the coordinate mode.
void LoadTriangleAnimator(TriangleAnimator* self, AnimatorParams* src)
{
    LoadAnimatorBase(self, src);
    s32 fl = self->cursor.flags;
    self->uOffset = src->f4;
    self->vOffset = src->f8;
    self->uMin = src->fC - src->f4;
    self->uMax = src->f10 - src->f4;
    self->vMin = src->vLow - src->f8;
    f32 d = src->vHigh - src->f8;
    self->cursor.flags = (fl & -2) | 2;
    self->vMax = d;
}

// Gives the addresses of the animator's count, points and coordinates.
void GetTriangleOutputs(TriangleAnimator* self, void** out) { out[0] = &self->count; out[1] = &self->points; out[2] = &self->coords; }
