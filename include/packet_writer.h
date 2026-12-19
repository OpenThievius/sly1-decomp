// SPDX-License-Identifier: CC0-1.0
// The packet writers: the display-list writer (PacketWriter), which fills a buffer with a DMA
// chain, and its two kinds, the GIF writer (GifWriter), which writes GS data under GIF tags, and
// the VIF writer (VifWriter), which writes VIF codes.
//
// The writer appends 64-bit words at `cur`; a packet starts with a header word whose count
// CloseDmaTag patches when the packet is closed. Closing a DMA tag first ends the writer's own
// packet: a VIF writer pads its data to a quadword, a GIF writer closes its open GIF tag (Close).
#ifndef PACKET_WRITER_H
#define PACKET_WRITER_H

#include "common.h"

// The address word of a DMA reference tag in a packet. WriteVifUnpack can give its place, so that
// the data the tag sends can later be swapped for other data (an oscillator's frames).
typedef void* DmaRefAddress;

class PacketWriter {
public:
    PacketWriter();

    u8* end;                // end of the buffer (UsePacketBufferMemory sets begin and cur to its base)
    u8* begin;              // start of the buffer
    u64* openHeader;        // the open packet's DMA tag (CloseDmaTag fills in its size)
    u8* cur;                // where the next word goes
    s32 padsOnClose;        // nonzero: closing pads `cur` to 16 bytes (CloseDmaTag)
    s32 closesOwnPacket;    // nonzero (a GIF writer): closing a DMA tag calls Close first

    // Ends the writer's own packet before its DMA tag is closed; endPacket marks it as the last.
    // The plain writer has none.
    virtual void Close(s32 endPacket);
};

// A writer of GS data under GIF tags (the GS writer, and the packets the drawing code builds).
class GifWriter : public PacketWriter {
public:
    GifWriter();

    u32* openTag;           // the open GIF tag's first word (Close)
    u32 registerCount;      // the open tag's registers (Close's divisor)
    u32 entryCount;         // the entries written under it

    // Closes the open GIF tag: its loop count, and with endPacket the end of the packet.
    void Close(s32 endPacket);
};

// A writer of VIF codes (the VIF writer, and the model packets).
class VifWriter : public PacketWriter {
public:
    VifWriter();

    s32 mask;               // the mask WriteVifStmask set, which WriteVifUnpackHeader marks its unpacks with
    u32 registerCount;      // 0 here, 1 from SubmitDeferredRequests; nothing reads it
};

typedef char check_GifWriter[sizeof(GifWriter) == 0x28 ? 1 : -1];
typedef char check_VifWriter[sizeof(VifWriter) == 0x24 ? 1 : -1];

// The address a DMA tag takes for a buffer: the physical address, the low 28 bits of the pointer.
// The cast between a pointer and an integer is the operation itself (a mask on the address).
#define DMA_PHYSICAL_ADDRESS(p) ((void*)((uptr)(p) & 0xFFFFFFF))

// An UNPACK's format (its vn/vl bits; ReserveVifUnpack's format), and its flags.
enum VifUnpackFormat {
    VIF_UNPACK_S_32 = 0x0,          // one word
    VIF_UNPACK_V2_32 = 0x4,         // two words
    VIF_UNPACK_V3_32 = 0x8,         // three words
    VIF_UNPACK_V3_16 = 0x9,         // three halfwords
    VIF_UNPACK_V4_32 = 0xC,         // four words
    VIF_UNPACK_V4_16 = 0xD,         // four halfwords
    VIF_UNPACK_V4_8 = 0xE,          // four bytes
};
#define VIF_UNPACK_FORMAT_SHIFT 24
#define VIF_UNPACK_UNSIGNED 0x4000
#define VIF_UNPACK_TO_BUFFER 0x8000  // the address is relative to the current buffer (TOPS)
#define VIF_UNPACK_MASKED 0x10000000u // bit 28, M: the unpack applies the STMASK mask

// The memory tag a packet's front-memory copy is made under (DetachPacketBufferCopy's memoryTag,
// AllocateQuadwordBuffer's): by what the packet draws. Neither function reads it.
enum PacketMemoryTag {
    PACKET_MEMORY_TEXTURE = 7,          // texture and font image and palette uploads (texture_upload.cpp, font.cpp)
    PACKET_MEMORY_MODEL = 19,           // a model's strip and outline packets, a texture render object's packets
    PACKET_MEMORY_SCREEN = 21,          // a screen element's packet (binocucom.cpp's lens mask)
    PACKET_MEMORY_PART_CHAIN = 25,      // a model part's cached DMA chains (BuildAttachmentDmaChain)
    PACKET_MEMORY_LIGHT_CACHE = 26,     // a lit strip's cached lighting packets (BuildPartVifPackets)
};

#endif
