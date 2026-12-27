// SPDX-License-Identifier: CC0-1.0
// The DMA channels the game uses, and the plain packet writer (PacketWriter, packet_writer.h): its buffer and
// the DMA tags it opens and closes.
#include "common.h"
#include "packet_writer.h"
#include "ee_registers.h"
#include "dma_channel.h"
#include "functions/heap.h"
#include "functions/dma.h"
#include "functions/graph.h"
#include "functions/packet_writer.h"
#include "kernel_calls.h"

#define QUADWORD_SIZE 16

// Resets the DMA controller and the GS paths, and looks up the channels the game uses.
void InitDmaChannels()
{
    ResetDmaController(DMA_RESET_ENABLE);
    ResetGsPaths();
    g_vif0Channel = GetDmaChannel(DMA_CHANNEL_VIF0);
    g_vif1Channel = GetDmaChannel(DMA_CHANNEL_VIF1);
    g_gifChannel = GetDmaChannel(DMA_CHANNEL_GIF);
    g_fromSprChannel = GetDmaChannel(DMA_CHANNEL_FROM_SPR);
    g_toSprChannel = GetDmaChannel(DMA_CHANNEL_TO_SPR);
}

// A writer without a buffer.
PacketWriter::PacketWriter()
{
    padsOnClose = 0;
    closesOwnPacket = 0;
    ClearPacketBuffer(this);
}

// Lets go of the buffer.
void ClearPacketBuffer(PacketWriter* self)
{
    self->end = NULL;
    self->begin = NULL;
    self->openDmaTag = NULL;
    self->cur = NULL;
}

// Goes back to the buffer's start, dropping what was written.
void RewindPacketBuffer(PacketWriter* self)
{
    self->openDmaTag = NULL;
    self->cur = self->begin;
}

// Has the writer write into size bytes of memory from now on.
static inline void SetPacketBuffer(PacketWriter* self, void* memory, u32 size)
{
    u8* buffer = (u8*)memory;
    self->begin = buffer;
    self->cur = buffer;
    self->end = buffer + size;
}

// Gives the writer a buffer of quadwordCount quadwords of permanent memory.
void AllocatePermanentPacketBuffer(PacketWriter* self, s32 quadwordCount)
{
    s32 size = quadwordCount * QUADWORD_SIZE;
    SetPacketBuffer(self, ReservePermanentMemory(size), size);
}

// The same in front memory, which lasts as long as the level (memoryTag: a PacketMemoryTag, unused).
void AllocateFrontPacketBuffer(PacketWriter* self, s32 quadwordCount, s32 memoryTag)
{
    s32 size = quadwordCount * QUADWORD_SIZE;
    SetPacketBuffer(self, AllocateFrontMemory(size), size);
}

// The same in back memory, which lasts until its mark is popped.
void AllocateBackPacketBuffer(PacketWriter* self, s32 quadwordCount)
{
    s32 size = quadwordCount * QUADWORD_SIZE;
    SetPacketBuffer(self, AllocateBackMemory(size), size);
}

// The same in memory of the caller's.
void UsePacketBufferMemory(PacketWriter* self, s32 quadwordCount, void* memory)
{
    SetPacketBuffer(self, memory, quadwordCount * QUADWORD_SIZE);
}

// Closes the packet and lets go of the buffer. The packet's size in quadwords and its start go to
// *outQuadwordCount and *outPacket (both optional).
void DetachPacketBuffer(PacketWriter* self, s32* outQuadwordCount, u8** outPacket)
{
    CloseDmaTag(self);
    if (outQuadwordCount) {
        *outQuadwordCount = (u32)(self->cur - self->begin) / QUADWORD_SIZE;
    }
    if (outPacket) {
        *outPacket = self->begin;
    }
    ClearPacketBuffer(self);
}

// The same, and with outCopy also copies the packet into front memory (memoryTag: a PacketMemoryTag, unused).
void DetachPacketBufferCopy(PacketWriter* self, s32* outQuadwordCount, u8** outPacket, u8** outCopy, s32 memoryTag)
{
    CloseDmaTag(self);
    u32 quadwordCount = (u32)(self->cur - self->begin) / QUADWORD_SIZE;
    if (outQuadwordCount) {
        *outQuadwordCount = quadwordCount;
    }
    if (outPacket) {
        *outPacket = self->begin;
    }
    if (outCopy) {
        *outCopy = (u8*)CopyToFrontMemory(quadwordCount * QUADWORD_SIZE, self->begin);
    }
    ClearPacketBuffer(self);
}

// Closes the packet and starts sending it, a DMA chain, on a channel; the writer goes back to the buffer's
// start.
void SubmitPacketBuffer(PacketWriter* self, DmaChannel* channel)
{
    CloseDmaTag(self);
    SyncCache(CACHE_WRITE_BACK_DATA);
    StartDmaChain(channel, self->begin);
    self->cur = self->begin;
}

// Appends a DMA tag of one doubleword, the other zero.
static inline void AppendDmaTag(PacketWriter* self, u64 value)
{
    u64* tag = (u64*)self->cur;
    self->cur = (u8*)(tag + 2);
    tag[0] = value;
    tag[1] = 0;
}

// Opens a count tag at the cursor (its data follows it); CloseDmaTag fills in its size later.
static inline void OpenCountTag(PacketWriter* self)
{
    u64* tag = (u64*)self->cur;
    self->openDmaTag = tag;
    self->cur = (u8*)(tag + 2);
    tag[0] = DMA_TAG_CNT;
    self->openDmaTag[1] = 0;
}

// Opens a count tag for the data that follows, closing any open one.
void BeginDmaTag(PacketWriter* self)
{
    CloseDmaTag(self);
    OpenCountTag(self);
}

// Closes the open count tag, if there is one. Returns whether there was.
static inline s32 CloseCountTag(PacketWriter* self)
{
    s32 wasOpen = 0;
    if (self->openDmaTag) {
        CloseDmaTag(self);
        wasOpen = 1;
    }
    return wasOpen;
}

// Appends a reference tag, which sends quadwordCount quadwords from address. An open count tag is closed and
// opened again after it.
void AddDmaRefTag(PacketWriter* self, s32 quadwordCount, void* address)
{
    s32 reopen = CloseCountTag(self);
    AppendDmaTag(self, DMA_TAG(DMA_TAG_REFS, quadwordCount, address));
    if (reopen) {
        OpenCountTag(self);
    }
}

// Appends a call tag, which sends the chain at address up to its return tag. An open count tag is
// closed and opened again after it.
void AddDmaCallTag(PacketWriter* self, void* address)
{
    s32 reopen = CloseCountTag(self);
    AppendDmaTag(self, DMA_TAG(DMA_TAG_CALL, 0, address));
    if (reopen) {
        OpenCountTag(self);
    }
}

// Ends a called chain.
void AddDmaReturnTag(PacketWriter* self)
{
    CloseDmaTag(self);
    AppendDmaTag(self, DMA_TAG_RET);
}

// Appends a copy of quadwordCount quadwords.
void AppendPacketQuadwords(PacketWriter* self, s32 quadwordCount, void* data)
{
    CopyQuadwords(self->cur, data, quadwordCount);
    self->cur += quadwordCount * QUADWORD_SIZE;
}

// Ends the chain.
void AddDmaEndTag(PacketWriter* self)
{
    CloseDmaTag(self);
    AppendDmaTag(self, DMA_TAG_END);
}

// Closes the open DMA tag and fills in its size. First a VIF writer (padsOnClose) pads the data to a quadword
// with zeros, and a GIF writer (closesOwnPacket) closes its GIF tag, which leaves the data aligned.
void CloseDmaTag(PacketWriter* self)
{
    if (self->padsOnClose) {
        u32* cursor = (u32*)self->cur;
        while ((uptr)cursor & (QUADWORD_SIZE - 1)) {
            *cursor++ = 0;
        }
        self->cur = (u8*)cursor;
    } else if (self->closesOwnPacket) {
        self->Close(0);
    }
    if (self->openDmaTag) {
        *(u32*)self->openDmaTag |= ((self->cur - (u8*)self->openDmaTag) >> 4) - 1;
        self->openDmaTag = NULL;
    }
}

// The plain writer has no packet of its own to end.
void PacketWriter::Close(s32 endPacket) {}

// The DMA channels (InitDmaChannels).
DmaChannel* g_vif0Channel = NULL;
DmaChannel* g_vif1Channel = NULL;
DmaChannel* g_gifChannel = NULL;
DmaChannel* g_fromSprChannel = NULL;
DmaChannel* g_toSprChannel = NULL;
