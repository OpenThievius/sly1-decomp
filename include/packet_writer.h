// SPDX-License-Identifier: CC0-1.0
// The packet writers. The plain one (PacketWriter) fills a buffer with a DMA chain; a GIF writer (GifWriter)
// writes GS data under GIF tags into it, a VIF writer (VifWriter) VIF codes. Either can also build data that
// is no chain, when no DMA tag is opened.
#ifndef PACKET_WRITER_H
#define PACKET_WRITER_H

#include "common.h"

// The address word of a DMA reference tag in a packet. WriteVifUnpackRef can return where it is, so that
// the data the tag sends can later be swapped for other data (an oscillator's frames).
typedef void* DmaRefAddress;

class PacketWriter {
public:
    PacketWriter();

    u8* end;                // the end of the buffer
    u8* begin;
    u64* openDmaTag;        // the count tag being filled, whose size CloseDmaTag writes; null when none is open
    u8* cur;                // where the next word goes
    s32 padsOnClose;        // set in a VIF writer: closing a DMA tag pads its data to a quadword
    s32 closesOwnPacket;    // set in a GIF writer: closing a DMA tag calls Close first

    // Closes the writer's own tag before the DMA tag around it; endPacket marks it as the packet's last.
    // The plain writer has none.
    virtual void Close(s32 endPacket);
};

// A writer of GS data under GIF tags.
class GifWriter : public PacketWriter {
public:
    GifWriter();

    u32* openGifTag;        // the GIF tag being filled, whose loop count Close writes
    u32 registerCount;      // the registers of one of its loops
    u32 entryCount;         // the registers written under it

    void Close(s32 endPacket);
};

// A writer of VIF codes.
class VifWriter : public PacketWriter {
public:
    VifWriter();

    s32 mask;               // the STMASK mask in effect, 0 for none (WriteVifStmask)
    u32 registerCount;      // unused
};

typedef char check_GifWriter[sizeof(GifWriter) == 0x28 ? 1 : -1];
typedef char check_VifWriter[sizeof(VifWriter) == 0x24 ? 1 : -1];

// The format of an UNPACK's elements: the fields of one and their bits.
enum VifUnpackFormat {
    VIF_UNPACK_S_32 = 0x0,          // one word
    VIF_UNPACK_V2_32 = 0x4,         // two words
    VIF_UNPACK_V3_32 = 0x8,         // three words
    VIF_UNPACK_V3_16 = 0x9,         // three halfwords
    VIF_UNPACK_V4_32 = 0xC,         // four words
    VIF_UNPACK_V4_16 = 0xD,         // four halfwords
    VIF_UNPACK_V4_8 = 0xE,          // four bytes
};
// Where an UNPACK code has its count and its format, and any code the bit that raises the VIF1 interrupt.
#define VIF_UNPACK_COUNT_SHIFT 16
#define VIF_UNPACK_FORMAT_SHIFT 24
#define VIF_CODE_INTERRUPT_SHIFT 31
#define VIF_UNPACK_UNSIGNED 0x4000
#define VIF_UNPACK_TO_BUFFER 0x8000  // the address is relative to the current buffer (TOPS)
#define VIF_UNPACK_MASKED 0x10000000u // bit 28, M: the unpack applies the STMASK mask

// What a packet kept in front memory draws (DetachPacketBufferCopy, AllocateFrontPacketBuffer). Unused.
enum PacketMemoryTag {
    PACKET_MEMORY_TEXTURE = 7,          // image and palette uploads
    PACKET_MEMORY_MODEL = 19,           // a model's strips and outlines, a shadow caster's packets
    PACKET_MEMORY_SCREEN = 21,          // a screen element's packet
    PACKET_MEMORY_PART_CHAIN = 25,      // a model part's prebuilt DMA chains
    PACKET_MEMORY_LIGHT_CACHE = 26,     // a lit strip's cached lighting
};

#endif
