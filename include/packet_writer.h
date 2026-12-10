// SPDX-License-Identifier: CC0-1.0
// The packet writer (PacketWriter), the display-list writer (a C++ object with one virtual, vptr at +0x18), two GCC
// vtables: g_packetWriterVtable (the base: InitPacketBuffer and InitPacketWriter store it) and g_gifPacketMethods (the
// writer InitGifPacket makes). Written for this project from what retail's code does
// (matching/config/us/tables.tsv, kinds.tsv).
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
#include "ee_registers.h"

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

// VIF codes: the command in bits 24-31 of a code word, the code's immediate value below it.
enum VifCode {
    VIF_CODE_STCYCL = 0x01000000,    // the unpacks' cycle: write length, cycle length
    VIF_CODE_OFFSET = 0x02000000,    // the second buffer starts at BASE plus this
    VIF_CODE_BASE = 0x03000000,      // the double buffer's base in VU1 memory
    VIF_CODE_FLUSHE = 0x10000000,    // wait for the microprogram to end
    VIF_CODE_FLUSH = 0x11000000,
    VIF_CODE_FLUSHA = 0x13000000,
    VIF_CODE_MSCAL = 0x14000000,     // start the microprogram at the address / 8
    VIF_CODE_MSCALF = 0x15000000,    // the same after waiting for the GIF
    VIF_CODE_STMASK = 0x20000000,
    VIF_CODE_STROW = 0x30000000,
    VIF_CODE_DIRECT = 0x50000000,
    VIF_CODE_UNPACK = 0x60000000,    // its format in bits 24-27 (VifUnpackFormat)
};
#define VIF_CODE_INTERRUPT 0x80000000 // a code's interrupt bit

// An UNPACK's format (its vn/vl bits; ReserveVifUnpack's format), and its flags.
enum VifUnpackFormat {
    VIF_UNPACK_S_32 = 0x0,          // one word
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

#endif
