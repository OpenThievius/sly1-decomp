// SPDX-License-Identifier: CC0-1.0
// The GIF writer (GifWriter, packet_writer.h): the GIF tags and the GS data under them.
#include "common.h"
#include "float_bits.h"
#include "packet_writer.h"
#include "functions/gif_writer.h"
#include "gs_registers.h"

GifWriter::GifWriter()
{
    closesOwnPacket = 1;
    openGifTag = NULL;
    registerCount = 0;
    entryCount = 0;
}

// Ends the packet. With no tag open it writes an empty one to carry the end-of-packet bit.
void EndGifPacket(GifWriter* self)
{
    if (self->openGifTag) {
        self->Close(1);
        return;
    }
    BeginGifTag(self, 0, 1, GIF_REG_AD);
    self->Close(1);
}

void GifWriter::Close(s32 endPacket)
{
    if (!openGifTag) {
        return;
    }
    u32 loops = entryCount / registerCount;
    if ((uptr)cur & 0xF) {
        u64* pad = (u64*)cur;
        cur = (u8*)(pad + 1);
        *pad = 0;
    }
    u32* tag = openGifTag;
    u32 word;
    if (endPacket) {
        word = *tag | GIF_TAG_EOP;
    } else {
        word = *tag;
    }
    *tag = word | loops;
    openGifTag = NULL;
}

enum GifEntryFormat {
    GIF_ENTRY_REGLIST = 0,
    GIF_ENTRY_PACKED = 1,
};

// Counts an entry of the open tag. The format and register it is written for are not used.
void CountGifEntry(GifWriter* self, s32 format, s32 reg)
{
    ++self->entryCount;
}

// Takes room for count items at the end of the packet.
template <class T> static inline T* TakePacketSpace(GifWriter* self, s32 count)
{
    T* space = (T*)self->cur;
    self->cur = (u8*)(space + count);
    return space;
}

// Writes a GIF tag: its first doubleword, of fields, then its register descriptors. Returns where it is.
static inline u64* WriteGifTag(GifWriter* self, u64 fields, u64 registers)
{
    u64* tag = TakePacketSpace<u64>(self, 2);
    tag[0] = fields;
    tag[1] = registers;
    return tag;
}

// Writes a PACKED GIF tag with loopCount loops of registerCount registers and leaves room for its
// data, whose start goes to out.
void ReserveGifPackedData(GifWriter* self, u64 prim, s32 loopCount, s32 registerCount, u64 registers, u8** out)
{
    self->Close(0);
    u64 fields = (prim << GIF_TAG_PRIM_SHIFT) | (1ULL << GIF_TAG_PRE_SHIFT) | (u64)loopCount
        | ((u64)registerCount << GIF_TAG_NREG_SHIFT);
    WriteGifTag(self, fields, registers);
    if (out) {
        *out = self->cur;
    }
    self->cur += loopCount * registerCount * 16;
}

// Starts a PACKED GIF tag, whose loop count Close fills in.
void BeginGifTag(GifWriter* self, s32 prim, s32 registerCount, u64 registers)
{
    self->Close(0);
    u64 fields = ((u64)prim << GIF_TAG_PRIM_SHIFT) | ((u64)1 << GIF_TAG_PRE_SHIFT) | ((u64)registerCount << GIF_TAG_NREG_SHIFT);
    self->openGifTag = (u32*)WriteGifTag(self, fields, registers);
    self->registerCount = registerCount;
    self->entryCount = 0;
}

// Adds a color, each of its bytes in a word of its own.
void AddGifRgbaEntry(GifWriter* self, u32 color)
{
    CountGifEntry(self, GIF_ENTRY_PACKED, GIF_REG_RGBAQ);
    u32* entry = TakePacketSpace<u32>(self, 4);
    entry[0] = color & 0xFF;
    entry[1] = (color & 0xFF00) >> 8;
    entry[2] = (color & 0xFF0000) >> 16;
    entry[3] = color >> 24;
}

void AddGifUvEntry(GifWriter* self, s32 u, s32 v)
{
    CountGifEntry(self, GIF_ENTRY_PACKED, GIF_REG_UV);
    s32* entry = TakePacketSpace<s32>(self, 4);
    entry[0] = u;
    entry[1] = v;
}

void AddGifStEntry(GifWriter* self, f32 s, f32 t, f32 q)
{
    CountGifEntry(self, GIF_ENTRY_PACKED, GIF_REG_ST);
    f32* entry = TakePacketSpace<f32>(self, 4);
    entry[0] = s;
    entry[1] = t;
    entry[2] = q;
}

// A PACKED XYZ2 entry: x and y words, then z as a doubleword.
struct GifXyzEntry {
    s32 x;
    s32 y;
    u64 z;
};

void AddGifXyzEntry(GifWriter* self, s32 x, s32 y, u64 z)
{
    CountGifEntry(self, GIF_ENTRY_PACKED, GIF_REG_XYZ2);
    GifXyzEntry* entry = TakePacketSpace<GifXyzEntry>(self, 1);
    entry->x = x;
    entry->y = y;
    entry->z = z;
}

// Adds a vertex. z is taken as it stands in the entry, four bits up (GS_DEPTH_NEAREST).
void AddGifXyzfEntry(GifWriter* self, u32 x, u32 y, u32 z, u32 fog)
{
    CountGifEntry(self, GIF_ENTRY_PACKED, GIF_REG_XYZF2);
    u32* entry = TakePacketSpace<u32>(self, 4);
    entry[0] = x;
    entry[1] = y;
    entry[2] = z;
    entry[3] = (fog & 0xFF) << 4;
}

// The ADC bit of a PACKED XYZF2 entry, in its last word: the vertex draws nothing.
#define GIF_PACKED_XYZ_NO_KICK 0x8000

// Adds a vertex that draws nothing, with a plain 24-bit z, which it shifts itself.
void AddGifXyzfNoDrawEntry(GifWriter* self, u32 x, u32 y, u32 z, u32 fog)
{
    CountGifEntry(self, GIF_ENTRY_PACKED, GIF_REG_XYZF2);
    u32* entry = TakePacketSpace<u32>(self, 4);
    entry[0] = x;
    entry[1] = y;
    entry[2] = (z & 0xFFFFFF) << 4;
    entry[3] = ((fog & 0xFF) << 4) | GIF_PACKED_XYZ_NO_KICK;
}

// Adds a write of a GS register (GsRegister).
void AddGifRegisterWrite(GifWriter* self, u64 reg, u64 data)
{
    CountGifEntry(self, GIF_ENTRY_PACKED, GIF_REG_AD);
    u64* entry = TakePacketSpace<u64>(self, 2);
    entry[0] = data;
    entry[1] = reg;
}

// Starts a REGLIST GIF tag, whose entries are 64 bits each.
void BeginGifRegListTag(GifWriter* self, u32 registerCount, u64 registers)
{
    self->Close(0);
    u64 fields = ((u64)registerCount << GIF_TAG_NREG_SHIFT) | ((u64)GIF_FLG_REGLIST << GIF_TAG_FLG_SHIFT);
    self->openGifTag = (u32*)WriteGifTag(self, fields, registers);
    self->registerCount = registerCount;
    self->entryCount = 0;
}

// Adds an RGBAQ entry to a REGLIST tag: the color, then q.
void AddGifRgbaqRegListEntry(GifWriter* self, s32 color, f32 q)
{
    CountGifEntry(self, GIF_ENTRY_REGLIST, GIF_REG_RGBAQ);
    FloatBits bits;
    bits.f = q;
    u64* entry = TakePacketSpace<u64>(self, 1);
    *entry = (u64)(u32)color | ((u64)bits.i << 32);
}

void AddGifUvRegListEntry(GifWriter* self, s32 u, s32 v)
{
    CountGifEntry(self, GIF_ENTRY_REGLIST, GIF_REG_UV);
    u64* entry = TakePacketSpace<u64>(self, 1);
    *entry = (u64)u | (u64)(v << 16);
}

// Adds an XYZF2 entry to a REGLIST tag, with a 24-bit z.
// Bug: y << 16 is sign-extended to 64 bits, so from the middle of the screen down (y 0x8000 and more) all bits of z
// and fog are set.
void AddGifXyzfRegListEntry(GifWriter* self, s32 x, s32 y, u32 z, u32 fog)
{
    CountGifEntry(self, GIF_ENTRY_REGLIST, GIF_REG_XYZF2);
    u64* entry = TakePacketSpace<u64>(self, 1);
    *entry = (u64)x | (u64)(y << 16) | ((u64)(z & 0xFFFFFF) << 32) | ((u64)fog << 56);
}

// Writes an IMAGE GIF tag for count quadwords.
void AddGifImageTag(GifWriter* self, s32 count)
{
    self->Close(0);
    WriteGifTag(self, (u64)count | ((u64)GIF_FLG_IMAGE << GIF_TAG_FLG_SHIFT), 0);
}
