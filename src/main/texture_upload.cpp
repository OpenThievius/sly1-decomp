// SPDX-License-Identifier: CC0-1.0
// The texture upload, 0x168D00 to 0x169C58 (its .data from 0x2626D0): the mesh queue and its
// bump allocator, the image and palette records' GS registers and transfers, the masked image
// packets, the mesh queue's entries and the texture render target. Its edges are not proved by
// retail, only by the change of role: the display before it (display.cpp) and the target lists
// after it (target_lists.cpp). Its .data (the mesh queue's count and the allocator) lies
// between theirs in the same order as the code, and none of the three reads another's, so the
// cut before could lie from 0x168B68 to 0x168D00 and the one after from 0x169B18 to 0x169C58.
// The name is ours, after its role.
#include "common.h"
#include "asm_func.h"
#include "system.h"
#include "listed_collision_part.h"
#include "pooled_object.h"
#include "path_curve_object.h"
#include "point_object.h"
#include "list_iter.h"
#include "attachment.h"
#include "globals.h"
#include "strip_mesh.h"
#include "bump_allocator.h"
#include "texture_header.h"
#include "shapes.h"
#include "vu0.h"
#include "functions/anim_record.h"
#include "functions/display.h"
#include "functions/heap.h"
#include "functions/pooled_object.h"
#include "functions/texture_upload.h"
struct FrameTarget;
struct ImageRecord;
#include "texture_upload_packet.h"
struct PaletteRecord;

#include "dma_chain_block.h"
#include "functions/game_progress.h"
#include "functions/warp_menu.h"

struct TexturePacketBuffer : PacketWriter { u8* packet; };

extern s32 g_imageSlotsB;
extern s32 g_imageSlotsA;
struct DmaChannel;
extern DmaChannel* g_gifChannel;

// The GS register TEX0 an image or palette record keeps (ImageRecord at 0x18, PaletteRecord
// at 0x10), as BuildPaletteTexRegister and BuildImageTexRegister fill it: the base, width and format, the size
// as powers of two, then the palette's base, format and load mode.

void BeginImageTransfer(u32 dbp, u32 dbw, u32 dpsm, u64 rrw, u32 rrh, s32 quadwords, void* writer);

// The file's .data (0x2626D0 to 0x2626E8): the mesh queue's count and the bump allocator.
s32 g_meshQueueCount = 0;
BumpAllocator g_bumpAllocator = { 0 };

struct DmaChannel;
extern DmaChannel* g_gifChannel;

extern s32 g_imageSlotsB;
extern s32 g_imageSlotsA;

struct DmaChannel;
extern DmaChannel* g_gifChannel;

extern s32 g_imageRecordCountA;
extern s32 g_imageRecordCountB;

// The start of what a queue entry copies: two GIF tags whose words SubmitMeshQueueEntry marks (bit
// 15) when the entry has a flag.

extern s32 g_imageRecordCountB;
extern s32 g_imageRecordCountA;
extern s32 g_imageSlotsB;
extern s32 g_imageSlotsA;

// Sets up the bump allocator (0x1E00 to 0x4000) and empties the mesh queue.
void InitMeshQueue()
{
    InitBumpAllocator(&g_bumpAllocator,0x1E00,0x4000);
    g_meshQueueCount=0;
}

// The smallest n (at most 31) with 1 << n not below the argument; used for texture width and height
// exponents.
u32 CeilLog2(u32 n) { u32 count = 0; u32 value = 1; while (value < n && count < 31) { value <<= 1; count++; } return count; }

// Sets the allocator's start and cursor to start and its limit to limit.
void InitBumpAllocator(BumpAllocator* self, s32 start, s32 limit) { self->next = start; self->start = start; self->limit = limit; }

// Puts the cursor back at the start.
void ResetBumpAllocator(BumpAllocator* self) { self->next = self->start; }

// Returns the allocator's cursor and moves it on by size.
s32 AllocateBump(s32* self,s32 size)
{
    s32 old=self[1];
    self[1]=old+size;
    return old;
}

// Starts an image transfer to the GS: writes the BITBLTBUF (destination base, width and pixel
// format), TRXPOS, TRXREG (width rrw, height rrh) and TRXDIR registers and the IMAGE tag for x
// quadwords.
void BeginImageTransfer(u32 dbp, u32 dbw, u32 dpsm, u64 rrw, u32 rrh, s32 quadwords, void* writer)
{
    BeginGifTag((PacketWriter*)writer, 0, 1, 0xE);
    AddGifRegisterWrite((PacketWriter*)writer, 0x50, ((u64)dbp << 32) | ((u64)dbw << 48) | ((u64)dpsm << 56));
    AddGifRegisterWrite((PacketWriter*)writer, 0x51, 0);
    AddGifRegisterWrite((PacketWriter*)writer, 0x52, rrw | ((u64)rrh << 32));
    AddGifRegisterWrite((PacketWriter*)writer, 0x53, 0);
    AddGifImageTag((PacketWriter*)writer, quadwords);
}

// Sets a palette's TEX0 fields: its VRAM address, a pixel format by whether it has at most 16
// colours, and the palette load flag.
void BuildPaletteTexRegister(PaletteRecord* self, u32 address)
{
 GsTex0* bits = (GsTex0*)&self->texWordBits;
 bits->cbp = address;
 bits->psm = (self->colorCount <= 0x10) ? 0x14 : 0x13;
 bits->cpsm=0; bits->csm=0; bits->csa=0; bits->cld=1;}

// Starts uploading a palette to VRAM address, as an image 16 or 8 wide by the colour count and
// tall enough to hold them.
void StartPaletteUpload(PaletteRecord* palette, s32 address, void* writer)
{
    s32 step = (palette->colorCount > 16) ? 16 : 8;
    s32 lastColor = palette->colorCount - 1;
    BeginImageTransfer(address, 1, 0, step, ((lastColor + step) & -step) / step, palette->blockCount, writer);
}

// Fills the image record's TEX0 word: the base at address, the buffer width and pixel format from the
// record, texture width and height as the log2 of its sizes, and the colour component bit set.
void BuildImageTexRegister(ImageRecord* self, u32 address)
{
    GsTex0* bits = (GsTex0*)&self->texWord;
    bits->tbp = address;
    bits->tbw = self->bufferWidth;
    bits->psm = self->pixelFormat;
    bits->tw = CeilLog2(self->width) & 0xF;
    bits->th = CeilLog2(self->height) & 0xF;
    bits->tcc = 1;
}

// Starts uploading an image record to VRAM address dbp with its format, buffer width and size.
void StartImageUpload(ImageRecord* image, u32 dbp, void* writer)
{
    BeginImageTransfer(dbp, image->bufferWidth, image->pixelFormat, image->width, image->height, image->blockCount, writer);
}

// Gives every palette and image record whose mask contains mask its place in the bump allocator
// (builds its texture register) and, when the packet is given, adds each one's upload to it.
// Returns whether anything was placed.
s32 PlaceMaskedImages(s32 mask, BumpAllocator* allocator, PacketWriter* packet)
{
    s32 saved;

    if (packet != 0) {
        saved = packet->curS;
    } else {
        saved = 0;
    }
    for (s32 i = 0; i < g_imageRecordCountB; i++) {
        PaletteRecord* record = &g_imageRecordsB[i];
        if ((record->flags & mask) == mask) {
            s32 address = AllocateBump((s32*)allocator, record->bumpSize);
            BuildPaletteTexRegister(record, address);
            if (packet != 0) {
                StartPaletteUpload(record, address, packet);
                AddDmaRefTag(packet, record->blockCount, record->data);
            }
        }
    }
    if ((allocator->next & 0x7F) != 0) {
        AllocateBump((s32*)allocator, 0x80 - (allocator->next & 0x7F));
    }
    for (s32 i = 0; i < g_imageRecordCountA; i++) {
        ImageRecord* record = &g_imageRecordsA[i];
        if ((record->flags & mask) == mask) {
            s32 address;
            if (record->pixelFormat == 0 && (allocator->next & 0x1F) != 0) {
                AllocateBump((s32*)allocator, 0x20 - (allocator->next & 0x1F));
            }
            address = AllocateBump((s32*)allocator, record->bumpSize);
            BuildImageTexRegister(record, address);
            if (packet != 0) {
                StartImageUpload(record, address, packet);
                AddDmaRefTag(packet, record->blockCount, record->data);
            }
        }
    }
    if (packet == 0) {
        return 0;
    }
    return (packet->curS ^ saved) != 0;
}

// Sends the images selected by mask to the GS: PlaceMaskedImages into the given bump allocator and
// a packet that the GIF reads (the closing register writes included). Nothing is done for a zero
// mask.
void SendMaskedImagesToGif(s32 mask, BumpAllocator* allocator)
{
    TexturePacketBuffer writer;

    if (mask == 0) {
        return;
    }
    InitGifPacket(&writer);
    PushBackMemoryMark();
    AllocateTempPacketBuffer(&writer, ((g_imageSlotsB * 2 + g_imageSlotsB + g_imageSlotsA) * 8) | 4);
    BeginDmaTag(&writer);
    if (PlaceMaskedImages(mask, allocator, &writer) != 0) {
        BeginGifTag(&writer, 0, 1, 0xE);
        AddGifRegisterWrite(&writer, 0x3F, 0);
        AddGifRegisterWrite(&writer, 0x61, 0);
        EndGifPacket(&writer);
        AddDmaEndTag(&writer);
        DetachPacketBuffer(&writer, 0, &writer.packet);
        SendGsPacketAndWait(g_gifChannel, writer.packet);
    }
    PopBackMemoryMark();
}

// Builds a stand-alone DMA packet that uploads the images selected by mask (PlaceMaskedImages in a
// fresh bump allocator, then a GS register write and the end tag) and keeps it in the frame's out
// pointer; returns that packet, or 0 when nothing was placed.
void* BuildMaskedImagesPacket(s32 mask)
{
    TextureUploadPacket packet;

    InitGifPacket(&packet);
    packet.out = 0;
    InitBumpAllocator((BumpAllocator*)packet.span, 0x1400, 0x1E00);
    PushBackMemoryMark();
    AllocateTempPacketBuffer(&packet, ((g_imageSlotsB * 2 + g_imageSlotsB + g_imageSlotsA) * 8) | 4);
    BeginDmaTag(&packet);
    if (PlaceMaskedImages(mask, (BumpAllocator*)packet.span, &packet) != 0) {
        BeginGifTag(&packet, 0, 1, 0xE);
        AddGifRegisterWrite(&packet, 0x3F, 0);
        EndGifPacket(&packet);
        AddDmaEndTag(&packet);
        DetachPacketBufferCopy(&packet, 0, 0, &packet.out, 7);
        BuildAnimRecordGifPackets(mask);
    }
    PopBackMemoryMark();
    return packet.out;
}

// Copies the entry's source block to its destination and, when it has a flag, ORs 0x8000 and the
// flag into two words of the destination.
void SubmitMeshQueueEntry(FrameTarget* self)
{
    CopyMemory(self->dst, (void*)self->value, self->count);
    s32 flag = self->flag;
    if (flag != 0) {
        QueuedGifTags* tags = self->dst;
        s32 firstTag = tags->firstTag;
        s32 secondTag = tags->secondTag;
        firstTag = firstTag | 0x8000;
        firstTag = firstTag | flag;
        secondTag = secondTag | 0x8000;
        tags->firstTag = firstTag;
        tags->secondTag = secondTag;
    }
}

// Queues one mesh strip for the vector unit: picks a queue entry (the pool of 0x4000, or a local
// one when the strip is shared with an animation cursor) and fills it with the size, destination
// address, flag and the strip's data pointer at the cursor's frame, submits it and, for a linked
// entry, records the link on the cursor.
void QueueMeshStrip(StripMesh* mesh, FrameSource* source, u8* dstAddr, s32 size, s32 flag, AnimCursor* cursor)
{
    FrameTarget localEntry;
    FrameTarget* entry;
    s32 link;
    s32 idx;
    s32 queued;
    s32 slot;
    s32 scale;
    s32 base;
    s32 offset;

    link = 0;
    if (cursor != 0) {
        link = cursor->flags & 1;
    }
    queued = g_meshQueueCount;
    if (queued >= 0x4000) {
        goto local_path;
    }
    if (mesh == 0) {
        goto pool_path;
    }
    if ((mesh->flags & 0x10000000) == 0) {
        goto pool_path;
    }
    if (link != 0) {
        goto pool_path;
    }
local_path:
    link = (queued < 0x4000) ? link : 0;
    entry = &localEntry;
    goto store;
pool_path:
    slot = g_meshQueueCount;
    entry = &g_meshQueueEntries[slot];
    slot++;
    g_meshQueueCount = slot;
store:
    entry->count = size;
    idx = 0;
    if (cursor != 0) {
        idx = cursor->frame;
    }
    scale = source->stride;
    base = source->base;
    offset = idx * scale;
    entry->dstAddr = dstAddr;
    entry->flag = flag;
    entry->value = base + (offset << 4);
    SubmitMeshQueueEntry(entry);
    if (link != 0) {
        FrameLink* frameLink = (FrameLink*)AllocateZeroedFrontMemory(12);
        if (frameLink != 0) {
            frameLink->src = source;
            frameLink->dst = entry;
            frameLink->next = cursor->links;
            cursor->links = frameLink;
        }
    }
}

// Adds a copy entry (size, source and destination address) to the mesh queue, or uses a local one
// when the queue is full, submits it and links the entry into the node's list.
void QueueNodeLink(u8* dstAddr, s32 size, AnimCursor* cursor)
{
    FrameTarget localEntry;
    FrameTarget* entry;
    s32 queued = g_meshQueueCount;

    if (queued >= 0x4000) {
        entry = &localEntry;
    } else {
        entry = &g_meshQueueEntries[queued];
        g_meshQueueCount = queued + 1;
    }
    entry->count = size;
    entry->value = (s32)cursor + 0xC;
    entry->dstAddr = dstAddr;
    entry->flag = 0;
    SubmitMeshQueueEntry(entry);
    if (g_meshQueueCount < 0x4000) {
        FrameLink* frameLink = (FrameLink*)AllocateZeroedFrontMemory(12);
        frameLink->dst = entry;
        frameLink->src = 0;
        frameLink->next = cursor->links;
        cursor->links = frameLink;
    }
}

// For the queue entries from idx on, moves destination addresses in [take, take + lo) to the same
// offset from give.
void RemapMeshQueueValues(s32 idx, u32 lo, u8* take, u8* give)
{
    u8* end = take + lo;

    if (idx < g_meshQueueCount) {
        FrameTarget* entry = &g_meshQueueEntries[idx];
        s32 n = g_meshQueueCount - idx;

        do {
            if (entry->dstAddr >= take && entry->dstAddr < end) {
                entry->dstAddr = give + (entry->dstAddr - take);
            }
            entry++;
            n--;
        } while (n != 0);
    }
}

// Submits every entry of the mesh queue.
void FlushMeshQueue(void)
{
    s32 i;

    for (i = 0; i < g_meshQueueCount; i++) {
        SubmitMeshQueueEntry(&g_meshQueueEntries[i]);
    }
}

// Uploads, by the DMA, every palette and image record whose mask bits include mask: for each it
// gives the record space in a bump allocator (0x1400 to 0x1E00), builds its texture register and an
// upload packet, and sends it together with the record's data. The records' masks are then reset to
// the loaded flag (0x40000000). Returns the result flag.
void* UploadImagesByMask(u32 mask)
{
    BumpAllocator span;
    PacketWriter gifWriter;
    PacketWriter vifWriter;
    u8 scratch[0xA0];
    s32 packetCount;
    u8* packetBegin;
    void* result;
    s32 i;

    InitBumpAllocator(&span, 0x1400, 0x1E00);
    InitGifPacket(&gifWriter);
    result = 0;
    InitPacketWriter(&vifWriter);
    PushBackMemoryMark();
    AllocateTempPacketBuffer(&vifWriter, (g_imageSlotsB * 2 + g_imageSlotsB + g_imageSlotsA) * 10 + 4);
    BeginDmaTag(&vifWriter);
    WriteVifFlush(&vifWriter);
    for (i = 0; i < g_imageRecordCountB; i++) {
        PaletteRecord* record = (PaletteRecord*)((*(u8**)&g_imageRecordsB) + i * 0x18);
        if ((record->flags & mask) == mask) {
            RewindPacketBuffer(&gifWriter);
            UsePacketBufferMemory(&gifWriter, 0xA, scratch);
            s32 address = AllocateBump((s32*)&span, record->bumpSize);
            BuildPaletteTexRegister(record, address);
            StartPaletteUpload(record, address, &gifWriter);
            *(u64*)(gifWriter.curS - 0x10) |= 0x8000;
            DetachPacketBuffer(&gifWriter, (u32*)&packetCount, &packetBegin);
            WriteVifDirect(&vifWriter, packetCount, packetBegin, 0);
            WriteVifDirectRef(&vifWriter, record->blockCount, record->data, 0);
            if (record->flags & 0x40000000) {
                record->flags = 0x40000000;
            }
        }
    }
    if (g_imageRecordCountA > 0) {
        i = 0;
        do {
            ImageRecord* record = (ImageRecord*)((*(u8**)&g_imageRecordsA) + i * 0x20);
            if ((record->flags & mask) == mask) {
                RewindPacketBuffer(&gifWriter);
                UsePacketBufferMemory(&gifWriter, 0xA, scratch);
                s32 address = AllocateBump((s32*)&span, record->bumpSize);
                BuildImageTexRegister(record, address);
                StartImageUpload(record, address, &gifWriter);
                *(u64*)(gifWriter.curS - 0x10) |= 0x8000;
                DetachPacketBuffer(&gifWriter, (u32*)&packetCount, &packetBegin);
                WriteVifDirect(&vifWriter, packetCount, packetBegin, 0);
                WriteVifDirectRef(&vifWriter, record->blockCount, record->data, 0);
                if (record->flags & 0x40000000) {
                    record->flags = 0x40000000;
                }
            }
            i++;
        } while (i < g_imageRecordCountA);
    }
    if (span.next > span.start) {
        RewindPacketBuffer(&gifWriter);
        UsePacketBufferMemory(&gifWriter, 0xA, scratch);
        BeginGifTag(&gifWriter, 0, 1, 0xE);
        AddGifRegisterWrite(&gifWriter, 0x3F, 0);
        EndGifPacket(&gifWriter);
        DetachPacketBuffer(&gifWriter, (u32*)&packetCount, &packetBegin);
        WriteVifDirect(&vifWriter, packetCount, packetBegin, 0);
        WriteVifFlush(&vifWriter);
        CloseDmaTag(&vifWriter);
        *(u64*)vifWriter.curS = 0x60000000;
        vifWriter.curS += 0x10;
        DetachPacketBufferCopy(&vifWriter, 0, 0, &result, 7);
        BuildAnimRecordGifPackets(mask);
    }
    PopBackMemoryMark();
    return result;
}

// Writes the GS registers that make a texture the render target: the frame and z buffers at the
// texture's base (in 64-word blocks), the scissor from its width and height, and the test and alpha
// state.
void SetupTextureRenderTarget(TextureHeader* src, void* writer)
{
    s32 width = 1 << (s32)((src->tex0 >> 26) & 0xF);
    s32 cap = 64;
    if (cap < width) cap = width;
    s32 base = (s32)(src->tex0 & 0x3FFF) >> 5;
    s32 height = 1 << (s32)((src->tex0 >> 30) & 0xF);
    BeginGifTag((PacketWriter*)writer, 0x200, 1, 0xE);
    AddGifRegisterWrite((PacketWriter*)writer, 0x4D, (u64)(cap / 64) << 16 | (u64)base);
    AddGifRegisterWrite((PacketWriter*)writer, 0x4F, 0x30000000 | (u64)base | (u64)0x8000 << 17);
    AddGifRegisterWrite((PacketWriter*)writer, 0x19, 0);
    AddGifRegisterWrite((PacketWriter*)writer, 0x41, (u64)(width - 1) << 16 | (u64)(height - 1) << 48);
    AddGifRegisterWrite((PacketWriter*)writer, 0x48, 0x31001);
    AddGifRegisterWrite((PacketWriter*)writer, 0x43, 0x44);
}
