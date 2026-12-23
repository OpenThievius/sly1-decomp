// SPDX-License-Identifier: CC0-1.0
// The VIF writer (VifWriter, packet_writer.h) and the VIF codes it writes: BASE and OFFSET, MSCAL, the
// flushes, STCYCL, STROW, STMASK, UNPACK and DIRECT.
#include "common.h"
#include "packet_writer.h"
#include "ee_registers.h"
#include "functions/packet_writer.h"

// MSCAL's address counts VU micro memory in 8-byte instructions.
#define VU_MICRO_INSTRUCTION_BYTES 8
// The last word of a quadword: a DIRECT or UNPACK code there has its data start on the next
// quadword.
#define VIF_CODE_LAST_SLOT 3
// AddDmaRefTag opens a new count tag right after the reference tag. This is how far before that count tag the
// reference tag's address word lies: the tag's 16 bytes, less its first word.
#define REF_TAG_ADDRESS_BACK 0xC

// The bytes of an element of each unpack format (VifUnpackFormat); -1 for the ones that do not exist.
s32 g_unpackBytesPerElement[] = { 4, 2, 1, -1, 8, 4, 2, -1, 12, 6, 3, -1, 16, 8, 4, 2 };

// A VIF writer: closing a DMA tag pads its data to a quadword; no mask set.
VifWriter::VifWriter()
{
    padsOnClose = 1;
    mask = 0;
    registerCount = 0;
}

// Zero-fills words from the packet cursor until it sits at word `slot` (0 to 3) of a quadword.
void PadPacketToQuadSlot(VifWriter* self, s32 slot)
{
    s32 cursorSlot = (s32)(((uptr)self->cur & 0xC) >> 2);
    u32* cursor = (u32*)self->cur;
    while (cursorSlot != slot) {
        *cursor = 0;
        cursorSlot = (cursorSlot + 1) % 4;
        cursor++;
    }
    self->cur = (u8*)cursor;
}

// Claims the next 32-bit word at the writer's cursor and returns it for the caller to fill.
static inline u32* TakePacketWord(PacketWriter* self)
{
    u32* word = (u32*)self->cur;
    self->cur = (u8*)(word + 1);
    return word;
}

// Appends the VIF BASE and OFFSET codes with the given double-buffer base and offset.
void WriteVifBaseOffset(VifWriter* self, u32 base, u32 offset)
{
    *TakePacketWord(self) = base | VIF_CODE_BASE;
    *TakePacketWord(self) = offset | VIF_CODE_OFFSET;
}

// Appends a VIF MSCAL code starting the microprogram at its byte address in VU micro memory
// (stored in units of 8 bytes).
void WriteVifMscal(VifWriter* self, void* program)
{
    *TakePacketWord(self) = (u32)(((s32)program / VU_MICRO_INSTRUCTION_BYTES) | VIF_CODE_MSCAL);
}

// The same with MSCALF, which first waits for the GIF paths to go idle.
void WriteVifMscalf(VifWriter* self, void* program)
{
    *TakePacketWord(self) = (u32)(((s32)program / VU_MICRO_INSTRUCTION_BYTES) | VIF_CODE_MSCALF);
}

// Appends a VIF FLUSH code: waits for the microprogram and for the GIF's paths 1 and 2.
void WriteVifFlush(VifWriter* self)
{
    *TakePacketWord(self) = VIF_CODE_FLUSH;
}

// Appends a VIF FLUSHA code: as FLUSH, and waits for path 3 too.
void WriteVifFlushA(VifWriter* self)
{
    *TakePacketWord(self) = VIF_CODE_FLUSHA;
}

// Appends a VIF FLUSHE code: waits for the microprogram.
void WriteVifFlushE(VifWriter* self)
{
    *TakePacketWord(self) = VIF_CODE_FLUSHE;
}

// Appends a VIF STCYCL code: an unpack writes writeLength quadwords of every cycleLength.
void WriteVifStcycl(VifWriter* self, u32 writeLength, u32 cycleLength)
{
    *TakePacketWord(self) = cycleLength | (writeLength << 8) | VIF_CODE_STCYCL;
}

// Appends a VIF STROW code with the four words of row, the row register.
void WriteVifStrow(VifWriter* self, u32* row)
{
    *TakePacketWord(self) = VIF_CODE_STROW;
    *TakePacketWord(self) = row[0];
    *TakePacketWord(self) = row[1];
    *TakePacketWord(self) = row[2];
    *TakePacketWord(self) = row[3];
}

// Sets the mask the unpacks after it are written with, two bits a field (0 for none), appending a VIF
// STMASK code unless it is 0.
void WriteVifStmask(VifWriter* self, s32 mask)
{
    if (mask != 0) {
        *TakePacketWord(self) = VIF_CODE_STMASK;
        *TakePacketWord(self) = (u32)mask;
    }
    self->mask = mask;
}

// Appends the VIF UNPACK code of count elements of a format (VifUnpackFormat) to an address in the current
// batch buffer, masked while a mask is set, and returns the bytes of data it takes.
s32 WriteVifUnpackHeader(VifWriter* self, s32 format, s32 count, s32 address)
{
    u32* code = TakePacketWord(self);
    *code = VIF_CODE_UNPACK | VIF_UNPACK_TO_BUFFER | VIF_UNPACK_UNSIGNED | (format << VIF_UNPACK_FORMAT_SHIFT) | (count << 16)
          | address;
    if (self->mask != 0) {
        *code |= VIF_UNPACK_MASKED;
    }
    return g_unpackBytesPerElement[format] * count;
}

// Appends a VIF UNPACK code and reserves its data in the packet for the caller to fill. Sets *outData to the data
// and *outSize to its size in bytes (null and 0 for an empty unpack); either may be null.
void ReserveVifUnpack(VifWriter* self, s32 format, s32 count, s32 address, s32* outSize, u8** outData)
{
    if (count == 0) {
        if (outData) {
            *outData = NULL;
        }
        if (outSize) {
            *outSize = 0;
        }
    } else {
        s32 size = WriteVifUnpackHeader(self, format, count, address);
        if (outData) {
            *outData = self->cur;
        }
        self->cur += ((size + 3) / 4) * 4;
        if (outSize) {
            *outSize = size;
        }
    }
}

// Appends a VIF UNPACK code with a copy of its data.
void WriteVifUnpack(VifWriter* self, s32 format, s32 count, const void* data, s32 address)
{
    s32 size;
    u8* copy;
    ReserveVifUnpack(self, format, count, address, &size, &copy);
    const u32* src = (const u32*)data;
    u32* dst = (u32*)copy;
    s32 words = (size + 3) >> 2;
    s32 odd = words & 3;
    s32 rest = words - odd;
    s32 i;
    // The odd words first, so the rest goes four at a time.
    for (i = 0; i < odd; i++) {
        *dst++ = *src++;
    }
    for (i = 0; i < rest; i += 4) {
        u32 w0 = src[0];
        u32 w1 = src[1];
        u32 w2 = src[2];
        u32 w3 = src[3];
        dst[0] = w0;
        dst[1] = w1;
        dst[2] = w2;
        dst[3] = w3;
        src += 4;
        dst += 4;
    }
}

// Appends a VIF UNPACK code whose data a DMA reference tag sends; does nothing for a count of 0. Sets *outAddress,
// unless outAddress is null, to the tag's address word, through which the data can be swapped later.
void WriteVifUnpackRef(VifWriter* self, s32 format, s32 count, void* data, s32 address, DmaRefAddress** outAddress)
{
    if (count != 0) {
        PadPacketToQuadSlot(self, VIF_CODE_LAST_SLOT);
        s32 size = WriteVifUnpackHeader(self, format, count, address);
        AddDmaRefTag(self, (size + 15) / 16, data);
        if (outAddress) {
            *outAddress = (DmaRefAddress*)((u8*)self->openDmaTag - REF_TAG_ADDRESS_BACK);
        }
    }
}

// Appends a VIF DIRECT code with a copy of count quadwords of GS data; with interrupt set the code raises
// the VIF1 interrupt.
void WriteVifDirect(VifWriter* self, s32 count, void* data, s32 interrupt)
{
    PadPacketToQuadSlot(self, VIF_CODE_LAST_SLOT);
    *TakePacketWord(self) = (u32)count | VIF_CODE_DIRECT | ((u32)interrupt << 31);
    AppendPacketQuadwords(self, count, data);
}

// The same with the data sent by a DMA reference tag.
void WriteVifDirectRef(VifWriter* self, s32 count, void* data, s32 interrupt)
{
    PadPacketToQuadSlot(self, VIF_CODE_LAST_SLOT);
    *TakePacketWord(self) = (u32)count | VIF_CODE_DIRECT | ((u32)interrupt << 31);
    AddDmaRefTag(self, count, data);
}

// Appends a VIF DIRECT code with a copy of everything another writer holds.
void WriteVifDirectFromWriter(VifWriter* self, PacketWriter* source)
{
    u32 size = source->cur - source->begin;
    WriteVifDirect(self, size >> 4, source->begin, 0);
}
