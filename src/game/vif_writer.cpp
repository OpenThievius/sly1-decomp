// SPDX-License-Identifier: CC0-1.0
// The packet writer's set-up and the VIF codes it writes (base and offset, MSCAL, the flushes,
// STCYCL, STROW, STMASK, UNPACK, DIRECT), with the unpack sizes g_unpackBytesPerElement.
#include "common.h"
#include "packet_writer.h"
#include "ee_registers.h"
#include "functions/packet_writer.h"

// MSCAL's address counts VU micro memory in 8-byte instructions.
#define VU_MICRO_INSTRUCTION_BYTES 8
// The last word of a quadword: a DIRECT or UNPACK code there has its data start on the next
// quadword.
#define VIF_CODE_LAST_SLOT 3
// How far back from the count tag AddDmaRefTag reopens the reference tag's address word is: the
// tag's 16 bytes, less its first word.
#define REF_TAG_ADDRESS_BACK 0xC

s32 g_unpackBytesPerElement[] = { 4, 2, 1, -1, 8, 4, 2, -1, 12, 6, 3, -1, 16, 8, 4, 2 };

// A VIF writer: closing a DMA tag pads its data to a quadword; no mask set.
VifWriter::VifWriter()
{
    padsOnClose = 1;
    mask = 0;
    registerCount = 0;
}

// Zero-fills words from the packet cursor until it sits at word target (0 to 3) of a quadword.
void PadPacketToQuadSlot(VifWriter* writer, s32 target)
{
    u8* cursor = writer->cur;
    s32 idx = (s32)(((uptr)cursor & 0xC) >> 2);
    u32* p = (u32*)cursor;
    while (idx != target) {
        *p = 0;
        idx = (idx + 1) % 4;
        p++;
    }
    writer->cur = (u8*)p;
}

// Claims the next 32-bit word at the writer's cursor and returns it for the caller to fill.
static inline u32* TakePacketWord(PacketWriter* writer)
{
    u32* slot = (u32*)writer->cur;
    writer->cur = (u8*)(slot + 1);
    return slot;
}

// Appends the VIF BASE and OFFSET codes with the given double-buffer base and offset.
void WriteVifBaseOffset(VifWriter* writer, u32 base, u32 offset)
{
    *TakePacketWord(writer) = base | VIF_CODE_BASE;
    *TakePacketWord(writer) = offset | VIF_CODE_OFFSET;
}

// Appends a VIF MSCAL code starting the microprogram at its byte address in VU micro memory
// (stored in units of 8 bytes).
void WriteVifMscal(VifWriter* writer, void* program)
{
    *TakePacketWord(writer) = (u32)(((s32)program / VU_MICRO_INSTRUCTION_BYTES) | VIF_CODE_MSCAL);
}

// Appends a VIF MSCALF code, as WriteVifMscal.
void WriteVifMscalf(VifWriter* writer, void* program)
{
    *TakePacketWord(writer) = (u32)(((s32)program / VU_MICRO_INSTRUCTION_BYTES) | VIF_CODE_MSCALF);
}

// Appends a VIF FLUSH code.
void WriteVifFlush(VifWriter* writer)
{
    *TakePacketWord(writer) = VIF_CODE_FLUSH;
}

// Appends a VIF FLUSHA code.
void WriteVifFlushA(VifWriter* writer)
{
    *TakePacketWord(writer) = VIF_CODE_FLUSHA;
}

// Appends a VIF FLUSHE code.
void WriteVifFlushE(VifWriter* writer)
{
    *TakePacketWord(writer) = VIF_CODE_FLUSHE;
}

// Appends a VIF STCYCL code with write cycle length writeLength and cycle length cycleLength.
void WriteVifStcycl(VifWriter* writer, u32 cycleLength, u32 writeLength)
{
    *TakePacketWord(writer) = writeLength | (cycleLength << 8) | VIF_CODE_STCYCL;
}

// Appends a VIF STROW code with the four words of row, the row register.
void WriteVifStrow(VifWriter* writer, u32* row)
{
    *TakePacketWord(writer) = VIF_CODE_STROW;
    *TakePacketWord(writer) = row[0];
    *TakePacketWord(writer) = row[1];
    *TakePacketWord(writer) = row[2];
    *TakePacketWord(writer) = row[3];
}

// Appends a VIF STMASK code with the mask when it is nonzero, and remembers the mask in the
// writer.
void WriteVifStmask(VifWriter* self, s32 value)
{
    if (value != 0) {
        *TakePacketWord(self) = VIF_CODE_STMASK;
        *TakePacketWord(self) = (u32)value;
    }
    self->mask = value;
}

// Appends a VIF UNPACK word for a format, a count and an address (its mask bit when the writer has
// a mask set) and returns the data size in bytes (per-format size times count).
s32 WriteVifUnpackHeader(VifWriter* self, s32 format, s32 count, s32 address)
{
    u32 lo = ((u32)count << 16) | VIF_CODE_UNPACK | VIF_UNPACK_TO_BUFFER | VIF_UNPACK_UNSIGNED;
    u32 head = ((u32)format << VIF_UNPACK_FORMAT_SHIFT) | lo;
    u32* code = TakePacketWord(self);
    u32 word = head | (u32)address;
    *code = word;
    if (self->mask != 0) {
        *code = word | VIF_UNPACK_MASKED;
    }
    return g_unpackBytesPerElement[format] * count;
}

// Writes a VIF unpack header and reserves its data in the packet; gives back the start of the data
// and its size (both 0 for an empty unpack).
void ReserveVifUnpack(VifWriter* writer, s32 format, s32 size, s32 address, s32* outSize, u8** outCursor)
{
    if (size == 0) {
        if (outCursor) *outCursor = NULL;
        if (outSize) *outSize = 0;
    } else {
        size = WriteVifUnpackHeader(writer, format, size, address);
        if (outCursor) *outCursor = writer->cur;
        writer->cur += ((size + 3) / 4) * 4;
        if (outSize) *outSize = size;
    }
}

// Reserves a VIF unpack in the packet writer and copies size bytes of words from src into it, the
// leftover words (count mod 4) first and then four at a time.
void CopyWordsToWriter(VifWriter* writer, s32 format, s32 size, u32* src, s32 address)
{
    s32 outSize;
    u8* outCursor;
    ReserveVifUnpack(writer, format, size, address, &outSize, &outCursor);
    u32* dst = (u32*)outCursor;
    s32 n = (outSize + 3) >> 2;
    s32 rem = n & 3;
    s32 full = n - rem;
    s32 i;
    // The odd words first, so the rest goes four at a time.
    if (rem != 0) {
        i = rem;
        do {
            *dst++ = *src++;
        } while (--i != 0);
    }
    i = 0;
    if (full > 0) {
        do {
            u32 w0 = src[0];
            u32 w1 = src[1];
            u32 w2 = src[2];
            u32 w3 = src[3];
            i += 4;
            dst[0] = w0;
            dst[1] = w1;
            dst[2] = w2;
            dst[3] = w3;
            src += 4;
            dst += 4;
        } while (i < full);
    }
}

// Writes a VIF unpack header for count items, pads to quad slot 3, adds the data as a DMA reference tag
// of its length in quadwords and optionally returns the offset of the header; nothing is written
// for a count of zero.
void WriteVifUnpack(VifWriter* self, s32 format, s32 count, void* data, s32 address, DmaRefAddress** out)
{
    if (count != 0) {
        PadPacketToQuadSlot(self, VIF_CODE_LAST_SLOT);
        s32 bytes = WriteVifUnpackHeader(self, format, count, address);
        // Round the size up to whole quadwords.
        AddDmaRefTag(self, (bytes + 15) / 16, data);
        if (out) {
            *out = (DmaRefAddress*)((u8*)self->openHeader - REF_TAG_ADDRESS_BACK);
        }
    }
}

// Writes a VIF DIRECT code for count quadwords, with the interrupt bit when interrupt is set, and
// copies the quadwords from data behind it.
void WriteVifDirect(VifWriter* self, s32 count, void* data, s32 interrupt)
{
    PadPacketToQuadSlot(self, VIF_CODE_LAST_SLOT);
    *TakePacketWord(self) = (u32)count | VIF_CODE_DIRECT | ((u32)interrupt << 31);
    AppendPacketQuadwords(self, count, data);
}

// As WriteVifDirect, but the data is not copied: a DMA reference tag to it is added to the packet.
void WriteVifDirectRef(VifWriter* self, s32 count, void* data, s32 interrupt)
{
    PadPacketToQuadSlot(self, VIF_CODE_LAST_SLOT);
    *TakePacketWord(self) = (u32)count | VIF_CODE_DIRECT | ((u32)interrupt << 31);
    AddDmaRefTag(self, count, data);
}

// Appends a DIRECT packet holding everything the second writer has written so far (its span in
// quadwords).
void WriteVifDirectFromWriter(VifWriter* self, PacketWriter* source)
{
    u32 span = source->cur - source->begin;
    WriteVifDirect(self, span >> 4, (void*)source->begin, 0);
}
