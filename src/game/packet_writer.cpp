// SPDX-License-Identifier: CC0-1.0
// 0x152810 to 0x152E28: the DMA channels the game keeps (InitDmaChannels) and the display-list
// writer (PacketWriter, packet_writer.h): its buffers and the DMA tags it opens and closes. Its
// .rodata (0x24A0E0 to 0x24A100) is the writer's base vtable g_packetWriterVtable, whose one method
// SkipDisplayListWriterSlot is here; its .data (0x261F14 to 0x261F28) is the five channel words.
// Evidence: its .rodata ends the range's (active_set_solver.cpp says why). That argument takes
// g_packetWriterVtable as the compiler's vtable of PacketWriter, which the compiler writes in the
// file of its one method, so this file reaches SkipDisplayListWriterSlot's end at 0x152E20; it
// ends at 0x152E20 or 0x152E28, as the stripped function's leftover at 0x152E20 belongs here or
// after.
// Choice: cut by role out of pooled_object.cpp on 2026-12-10 (pooled_object.cpp says why no signal
// shows the cuts). Its start could be any function start from 0x151D28 to 0x152810 (it is at
// InitDmaChannels, the first reader of its .data); it ends at 0x152E28, after the leftover.
// Its name is ours, after the writer.
#include "common.h"
#include "asm_func.h"
#include "packet_writer.h"
#include "globals.h"
#include "dma_channel.h"
#include "functions/heap.h"
// An entry of a vtable as this file defines g_packetWriterVtable (packet_writer.h).
#include "vtable_entry.h"

// This file's data, defined at its end.
extern DmaChannel* g_vif0Channel;
extern DmaChannel* g_vif1Channel;
extern DmaChannel* g_gifChannel;

// Other files' functions.
extern "C" s32 ResetDmaController(s32 mode);
extern "C" DmaChannel* GetDmaChannel(u32 index);
extern "C" void SyncDataCache(s32 unused);
extern "C" void StartDmaChain(DmaChannel* ch, void* tadr);
extern void ResetGsPaths();

// This file's functions, called before their definitions.
void ClearPacketBuffer(PacketWriter* self);
void CloseDmaTag(PacketWriter* self);
void SkipDisplayListWriterSlot();

// Resets the DMA controller and GS paths and keeps the channel records of VIF0, VIF1, GIF, from-SPR
// and to-SPR (channels 0, 1, 2, 8 and 9).
void InitDmaChannels()
{
    ResetDmaController(1);
    ResetGsPaths();
    g_vif0Channel = GetDmaChannel(DMA_CHANNEL_VIF0);
    g_vif1Channel = GetDmaChannel(DMA_CHANNEL_VIF1);
    g_gifChannel = GetDmaChannel(DMA_CHANNEL_GIF);
    g_fromSprChannel = GetDmaChannel(DMA_CHANNEL_FROM_SPR);
    g_toSprChannel = GetDmaChannel(DMA_CHANNEL_TO_SPR);
}

extern const VtableEntry g_packetWriterVtable[4] = {{0, NULL}, {0, SkipDisplayListWriterSlot}, {0, NULL}, {0, NULL}};

// Clears the buffer and installs the packet writer's method table.
PacketWriter* InitPacketBuffer(PacketWriter* self)
{
    self->padsOnClose = 0;
    self->closesThroughTable = 0;
    self->vt = (const PacketWriterVt*)g_packetWriterVtable;
    ClearPacketBuffer(self);
    return self;
}

// Forgets the buffer's memory: begin, cursor, end and open tag are zeroed.
void ClearPacketBuffer(PacketWriter* self)
{
    self->end = NULL;
    self->begin = NULL;
    self->openHeader = NULL;
    self->cur = NULL;
}

// Moves the cursor back to the start and forgets the open tag.
void RewindPacketBuffer(PacketWriter* self)
{
    self->openHeader = NULL;
    self->cur = self->begin;
}

// Reserves count quadwords of permanent memory for the buffer.
void AllocatePacketBuffer(PacketWriter* self, s32 count)
{
    s32 size = count << 4;
    u8* base = (u8*)ReservePermanentMemory(size);
    self->cur = base;
    self->end = base + size;
    self->begin = base;
}

// Takes count quadwords from front memory for the buffer.
void AllocateQuadwordBuffer(PacketWriter* buffer, u32 count, u32 kind)
{
    u32 bytes = count << 4;
    u8* memory = (u8*)AllocateFrontMemory(bytes);
    buffer->cur = memory;
    buffer->end = memory + bytes;
    buffer->begin = memory;
}

// Takes count quadwords from back (temporary) memory for the buffer.
void AllocateTempPacketBuffer(PacketWriter* buffer, u32 count)
{
    u32 bytes = count << 4;
    u8* memory = (u8*)AllocateBackMemory(bytes);
    buffer->cur = memory;
    buffer->end = memory + bytes;
    buffer->begin = memory;
}

// Points the buffer at count quadwords of caller-provided memory.
void UsePacketBufferMemory(PacketWriter* self, s32 count, void* memory)
{
    u8* base = (u8*)memory;
    self->begin = base;
    self->cur = base;
    self->end = base + count * 16;
}

// Closes the buffer's tag, gives its quadword count and start address, and clears the buffer
// without freeing it.
void DetachPacketBuffer(PacketWriter* self, u32* outCount, u8** outBegin)
{
    CloseDmaTag(self);
    if (outCount != NULL) {
        *outCount = ((u32)self->cur - (u32)self->begin) >> 4;
    }
    if (outBegin != NULL) {
        *outBegin = self->begin;
    }
    ClearPacketBuffer(self);
}

// Closes the buffer's tag and gives its quadword count and start; with copy non-null a copy of the
// data in front memory. The buffer is then cleared.
void DetachPacketBufferCopy(PacketWriter* self, s32* count, u8** begin, u8** copy, s32 flags)
{
    CloseDmaTag(self);
    u32 n = (self->curU - (u32)self->begin) >> 4;
    if (count != NULL) {
        *count = n;
    }
    if (begin != NULL) {
        *begin = self->begin;
    }
    if (copy != NULL) {
        *copy = (u8*)CopyToFrontMemory(n << 4, self->begin);
    }
    ClearPacketBuffer(self);
}

// Closes the buffer's tag, flushes the data cache, starts the DMA chain from the buffer's start on
// the given channel and rewinds the cursor.
void SubmitPacketBuffer(PacketWriter* self, DmaChannel* dma)
{
    CloseDmaTag(self);
    SyncDataCache(0);
    StartDmaChain(dma, self->begin);
    self->cur = self->begin;
}

LINKER_REMNANT(func_00152B30);

// Opens a count tag at the cursor (its data follows it); CloseDmaTag fills in its size later.
static inline void OpenCountTag(PacketWriter* self)
{
    u8* tag = self->cur;
    self->openHeader = (s32*)tag;
    self->cur = tag + 16;
    *(u64*)tag = DMA_TAG_CNT;
    ((u64*)self->openHeader)[1] = 0;
}

// Closes any open tag and opens a new count tag at the cursor.
void BeginDmaTag(PacketWriter* self)
{
    CloseDmaTag(self);
    OpenCountTag(self);
}

// Appends a DMA REFS tag: qwc quadwords taken from address. If a tag was open it is closed first
// and a fresh count tag is opened after it.
void AddDmaRefTag(PacketWriter* self, s32 qwc, void* address)
{
    s32 reopen = 0;
    if (self->openHeader != NULL) {
        CloseDmaTag(self);
        reopen = 1;
    }
    u8* tag = self->cur;
    self->cur = tag + 16;
    *(u64*)tag = (u64)qwc | DMA_TAG_REFS | ((u64)(u32)address << 32);
    *(u64*)(tag + 8) = 0;
    if (reopen != 0) {
        OpenCountTag(self);
    }
}

// Appends a DMA CALL tag to the chain at address; an open tag is closed first and reopened after
// it.
void AddDmaCallTag(PacketWriter* self, void* address)
{
    s32 reopen = 0;
    if (self->openHeader != NULL) {
        CloseDmaTag(self);
        reopen = 1;
    }
    u8* tag = self->cur;
    self->cur = tag + 16;
    *(u64*)tag = ((u64)(u32)address << 32) | DMA_TAG_CALL;
    *(u64*)(tag + 8) = 0;
    if (reopen != 0) {
        OpenCountTag(self);
    }
}

// Closes the open tag and appends a DMA RET tag (the end of a called chain).
void AddDmaReturnTag(PacketWriter* self)
{
    CloseDmaTag(self);
    u64* tag = (u64*)self->cur;
    self->cur = (u8*)tag + 16;
    tag[0] = DMA_TAG_RET;
    tag[1] = 0;
}

// Copies n quadwords from src at the write cursor and advances it.
void AppendPacketQuadwords(PacketWriter* self, s32 n, void* src)
{
    CopyQuadwords(self->cur, src, n);
    self->cur += n * 16;
}

// Closes the open tag and appends a DMA END tag (the end of the chain).
void AddDmaEndTag(PacketWriter* self)
{
    CloseDmaTag(self);
    u8* tag = self->cur;
    self->cur = tag + 16;
    *(u64*)tag = DMA_TAG_END;
    *(u64*)(tag + 8) = 0;
}

// Ends the open DMA tag: pads the write cursor with zero words to a quadword, then stores in the
// tag the quadwords written after it and forgets it. A GIF writer (closesThroughTable) closes
// through its virtual method instead of padding.
void CloseDmaTag(PacketWriter* self)
{
    if (self->padsOnClose != 0) {
        s32 cursor = self->curS;
        if ((cursor & 0xF) != 0) {
            *(s32*)cursor = 0;
            cursor += 4;
            while ((cursor & 0xF) != 0) { *(s32*)cursor = 0; cursor += 4; }
        }
        self->curS = cursor;
    } else if (self->closesThroughTable != 0) {
        self->Close(0);
    }
    s32* header = self->openHeader;
    if (header != NULL) {
        *header = *header | (((self->curS - (s32)header) >> 4) - 1);
        self->openHeader = NULL;
    }
}

// An empty method.
void SkipDisplayListWriterSlot() {}

LINKER_REMNANT(func_00152E20);

// The DMA channel records InitDmaChannels keeps.
DmaChannel* g_vif0Channel = NULL;
DmaChannel* g_vif1Channel = NULL;
DmaChannel* g_gifChannel = NULL;
DmaChannel* g_fromSprChannel = NULL;
// The file's last .data: the 8 zero bytes after it are the linker's padding before
// active_set_solver.cpp's 16-aligned .data (g_unitSquareToClipMatrix).
DmaChannel* g_toSprChannel = NULL;
