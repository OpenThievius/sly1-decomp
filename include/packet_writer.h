// SPDX-License-Identifier: CC0-1.0
// The packet writer (PacketWriter), the display-list writer (a C++ object with one virtual, vptr at +0x18), two GCC
// vtables: g_packetWriterVtable (the base: InitPacketBuffer and InitPacketWriter store it) and g_gifPacketMethods (the
// writer InitGifPacket makes). Written for this project from what retail's code does
// (config/us/tables.tsv, kinds.tsv).
//
// A plain struct with an explicit vptr: the entries are GCC 2.95's {s16 delta; s16 index; fn},
// entry 0 being {offset-to-top, rtti} = {0, 0, 0}, so the one virtual is entry 1, called as
// `vt->close.fn((u8*)self + vt->adj1, flag)`. No `virtual`, so GCC emits no vtable of its own
// (the tables are defined in pooled_object.cpp and game_progress.cpp).
//
// The writer appends 64-bit words at `cur`; a packet starts with a header word whose count
// CloseGifTag patches when the packet is closed.
#ifndef PACKET_WRITER_H
#define PACKET_WRITER_H

#include "common.h"

struct PacketWriter;

struct PacketWriterVt {
    s16 adj0; s16 idx0; void* fn0;                                              // 0x00
    s16 adj1; s16 idx1; void (*close)(PacketWriter* self, s32 flag);            // 0x08
};

// Two of these sit on a caller's stack as 0x30 bytes (BuildTexturePackets and UploadFontImages), so the
// object is 0x30 bytes with the last 8 unused.
struct PacketWriter {
    u8* end;                // 0x00: end of the buffer (UsePacketBufferMemory sets begin and cur to its base)
    u8* begin;              // 0x04: start of the buffer
    s32* openHeader;        // 0x08: the open packet's header word (CloseDmaTag)
    union {
        u8* cur;            // 0x0C: where the next word goes
        u64* curDwords;
        u32 curU;           // (CloseGifTag pads it as an address)
        s32 curS;           // (CloseDmaTag)
    };
    s32 padsOnClose;        // 0x10: nonzero: closing pads `cur` to 16 bytes (CloseDmaTag)
    s32 closesThroughTable; // 0x14: nonzero (set by InitGifPacket): closing calls the virtual (CloseDmaTag)
    const PacketWriterVt* vt; // 0x18
    union {
        u32* openTag;       // 0x1C: the open packet's header word (CloseGifTag)
        u8* block;          // (BeginGifTag)
        u64* last;          // (BeginGifRegListTag)
        s32 mask;           // the VIF writer (g_packetWriterVtable): the mask WriteVifStmask set, which WriteVifUnpackHeader marks its unpacks with
    };
    u32 registerCount;      // 0x20: the packet's element count (CloseGifTag's divisor)
    u32 entryCount;         // 0x24: the words written
    u8 pad28[8];            // 0x28

    // The one virtual, through its table's entry 1 (AddGifImageTag calls it with 0).
    void Close(s32 flag) { vt->close((PacketWriter*)((u8*)this + vt->adj1), flag); }
};

typedef char check_PacketWriter[sizeof(PacketWriter) == 0x30 ? 1 : -1];

// The address a DMA tag takes for a buffer: the physical address, the low 28 bits of the pointer.
// The cast between a pointer and an integer is the operation itself (a mask on the address).
#define DMA_PHYSICAL_ADDRESS(p) ((void*)((uptr)(p) & 0xFFFFFFF))

// A DMA source-chain tag's id, in bits 28 to 30 of its first word (the quadword count in the low
// 16 bits, the address in the high word); the tag's second dword is zero or a VIF code.
#define DMA_TAG_CNT 0x10000000       // the data follows the tag
#define DMA_TAG_REFS 0x40000000      // the data is at the tag's address (stalls on the VIF)
#define DMA_TAG_CALL 0x50000000      // the tag's address holds a chain ending in a RET tag
#define DMA_TAG_RET 0x60000000       // back after the CALL tag
#define DMA_TAG_END 0x70000000       // the chain ends after this tag's data

#endif
