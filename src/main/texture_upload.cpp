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
#include "texture_upload_packet.h"
#include "dma_chain_block.h"
#include "functions/game_progress.h"
#include "functions/warp_menu.h"
#include "gs_registers.h"

// The GS register TEX0 an image or palette record keeps (GsTex0, include/texture_upload_packet.h;
// ImageRecord at 0x18, PaletteRecord at 0x10), as BuildPaletteTexRegister and BuildImageTexRegister
// fill it: the base, width and format, the size as powers of two, then the palette's base, format
// and load mode.

struct TexturePacketBuffer : PacketWriter { u8* packet; };

// GS memory in 256-byte blocks (as anim_record.cpp): the level's images from
// GS_IMAGE_BLOCK_START to the end, the masked-image uploads below them from TEXTURE_UPLOAD_BLOCK_START.
#define GS_IMAGE_BLOCK_START 0x1E00
#define GS_MEMORY_BLOCKS 0x4000
#define TEXTURE_UPLOAD_BLOCK_START 0x1400
// The alignments PlaceMaskedImages keeps in GS memory, in blocks: the images start on a four-page
// boundary after the palettes, and a 32-bit image on a page (8 KB).
#define GS_PAGE_BLOCKS 0x20
#define TEXTURE_IMAGES_ALIGN 0x80
// A packet of masked images: room for 3 * 8 quadwords per palette slot and 8 per image slot, and
// the tags around them.
#define MASKED_IMAGES_PACKET_SIZE(paletteSlots, imageSlots) ((((paletteSlots) * 2 + (paletteSlots) + (imageSlots)) * 8) | 4)
// StripMesh::flags: a mesh shared between instances [inference: its strips are copied through a
// local entry unless a frame cursor links them].
#define STRIP_MESH_SHARED 0x10000000
// The image masks: bits of the image records' flags (as anim_record.cpp).
#define IMAGE_MASK_UPLOADED 0x40000000      // with one of the six low bits: an upload of its own
// FrameTarget::value of a node link: the cursor's words from +0xC.
#define CURSOR_LINK_DATA_OFFSET 0xC
// The size of a cursor's FrameLink (AllocateZeroedFrontMemory).
#define FRAME_LINK_SIZE 12

extern s32 g_imageSlotsB;
extern s32 g_imageSlotsA;
extern s32 g_imageRecordCountA;
extern s32 g_imageRecordCountB;
extern DmaChannel* g_gifChannel;

// The file's .data (0x2626D0 to 0x2626E8): the mesh queue's count and the bump allocator.
s32 g_meshQueueCount = 0;
BumpAllocator g_bumpAllocator = { 0 };

// Sets up the bump allocator over the level's image blocks and empties the mesh queue.
void InitMeshQueue()
{
    InitBumpAllocator(&g_bumpAllocator, GS_IMAGE_BLOCK_START, GS_MEMORY_BLOCKS);
    g_meshQueueCount = 0;
}

// The smallest n (at most 31) with 1 << n not below the argument; used for texture width and height
// exponents.
u32 CeilLog2(u32 n)
{
    u32 count = 0;
    u32 value = 1;
    while (value < n && count < 31) {
        value <<= 1;
        count++;
    }
    return count;
}

// Sets the allocator's start and cursor to start and its limit to limit.
void InitBumpAllocator(BumpAllocator* self, s32 start, s32 limit)
{
    self->next = start;
    self->start = start;
    self->limit = limit;
}

// Puts the cursor back at the start.
void ResetBumpAllocator(BumpAllocator* self) { self->next = self->start; }

// Returns the allocator's cursor and moves it on by size. (It takes the allocator's words: every
// caller passes a BumpAllocator cast to s32*, the type that keeps the function's symbol.)
s32 AllocateBump(s32* self, s32 size)
{
    BumpAllocator* allocator = (BumpAllocator*)self;
    s32 address = allocator->next;
    allocator->next = address + size;
    return address;
}

// Starts an image transfer from the EE to GS memory: the destination buffer (base block, width
// in 64 pixels, pixel format) at corner 0, 0, the image's width and height in pixels, the
// direction (which starts it), then the IMAGE tag for the quadwords of pixels that follow.
void BeginImageTransfer(u32 destBase, u32 destWidth, u32 pixelFormat, u64 width, u32 height, s32 quadwords, void* writer)
{
    BeginGifTag((PacketWriter*)writer, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite((PacketWriter*)writer, GS_BITBLTBUF, GS_BITBLTBUF_DEST(destBase, destWidth, pixelFormat));
    AddGifRegisterWrite((PacketWriter*)writer, GS_TRXPOS, GS_TRXPOS_DEST(0, 0));
    AddGifRegisterWrite((PacketWriter*)writer, GS_TRXREG, GS_TRXREG(width, height));
    AddGifRegisterWrite((PacketWriter*)writer, GS_TRXDIR, GS_TRXDIR_HOST_TO_LOCAL);
    AddGifImageTag((PacketWriter*)writer, quadwords);
}

// Sets a palette's TEX0 fields: its base block in GS memory, the format of the images that use it
// (4-bit indices for up to 16 colours, else 8-bit), a 32-bit palette of the first storage mode
// at entry 0, loaded whenever the register is written.
void BuildPaletteTexRegister(PaletteRecord* self, u32 address)
{
    GsTex0* bits = (GsTex0*)&self->texWordBits;
    bits->cbp = address;
    bits->psm = (self->colorCount <= 16) ? GS_PSMT4 : GS_PSMT8;
    bits->cpsm = GS_PSMCT32;
    bits->csm = 0;
    bits->csa = 0;
    bits->cld = 1;
}

// Starts uploading a palette to GS block address, as a 32-bit image 16 colours wide (8 for a
// 16-colour one) with as many rows as its colours fill.
void StartPaletteUpload(PaletteRecord* palette, s32 address, void* writer)
{
    s32 rowWidth = (palette->colorCount > 16) ? 16 : 8;
    s32 lastColor = palette->colorCount - 1;
    s32 rows = ((lastColor + rowWidth) & -rowWidth) / rowWidth;
    BeginImageTransfer(address, 1, GS_PSMCT32, rowWidth, rows, palette->blockCount, writer);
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

// Starts uploading an image record to GS block address with its format, buffer width and size.
void StartImageUpload(ImageRecord* image, u32 address, void* writer)
{
    BeginImageTransfer(address, image->bufferWidth, image->pixelFormat, image->width, image->height, image->blockCount, writer);
}

// Gives every palette and image record whose mask contains mask its place in the bump allocator
// (builds its texture register) and, when the packet is given, adds each one's upload to it.
// Returns whether anything was added to the packet (0 without one).
s32 PlaceMaskedImages(s32 mask, BumpAllocator* allocator, PacketWriter* packet)
{
    s32 packetStart;

    if (packet != 0) {
        packetStart = packet->curS;
    } else {
        packetStart = 0;
    }
    // Palettes first, then align the allocator to TEXTURE_IMAGES_ALIGN for the images.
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
    if ((allocator->next & (TEXTURE_IMAGES_ALIGN - 1)) != 0) {
        AllocateBump((s32*)allocator, TEXTURE_IMAGES_ALIGN - (allocator->next & (TEXTURE_IMAGES_ALIGN - 1)));
    }
    // The images; a 32-bit one starts on a page.
    for (s32 i = 0; i < g_imageRecordCountA; i++) {
        ImageRecord* record = &g_imageRecordsA[i];
        if ((record->flags & mask) == mask) {
            s32 address;
            if (record->pixelFormat == GS_PSMCT32 && (allocator->next & (GS_PAGE_BLOCKS - 1)) != 0) {
                AllocateBump((s32*)allocator, GS_PAGE_BLOCKS - (allocator->next & (GS_PAGE_BLOCKS - 1)));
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
    return packet->curS != packetStart;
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
    AllocateTempPacketBuffer(&writer, MASKED_IMAGES_PACKET_SIZE(g_imageSlotsB, g_imageSlotsA));
    BeginDmaTag(&writer);
    if (PlaceMaskedImages(mask, allocator, &writer) != 0) {
        // Flush the texture cache and raise FINISH, which SendGsPacketAndWait waits for.
        BeginGifTag(&writer, 0, 1, GIF_REG_AD);
        AddGifRegisterWrite(&writer, GS_TEXFLUSH, 0);
        AddGifRegisterWrite(&writer, GS_FINISH, 0);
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
    InitBumpAllocator((BumpAllocator*)packet.span, TEXTURE_UPLOAD_BLOCK_START, GS_IMAGE_BLOCK_START);
    PushBackMemoryMark();
    AllocateTempPacketBuffer(&packet, MASKED_IMAGES_PACKET_SIZE(g_imageSlotsB, g_imageSlotsA));
    BeginDmaTag(&packet);
    if (PlaceMaskedImages(mask, (BumpAllocator*)packet.span, &packet) != 0) {
        BeginGifTag(&packet, 0, 1, GIF_REG_AD);
        AddGifRegisterWrite(&packet, GS_TEXFLUSH, 0);
        EndGifPacket(&packet);
        AddDmaEndTag(&packet);
        DetachPacketBufferCopy(&packet, 0, 0, &packet.out, 7);
        BuildAnimRecordGifPackets(mask);
    }
    PopBackMemoryMark();
    return packet.out;
}

// Copies the entry's source block to its destination and, when it has a flag, marks both GIF tags
// of the copy as ending the packet and adds the flag to the first.
void SubmitMeshQueueEntry(FrameTarget* self)
{
    CopyMemory(self->dst, (void*)self->value, self->count);
    s32 flag = self->flag;
    if (flag != 0) {
        QueuedGifTags* tags = self->dst;
        s32 firstTag = tags->firstTag;
        s32 secondTag = tags->secondTag;
        // One statement per OR, the flag after the EOP bit: one expression orders the code differently.
        firstTag |= GIF_TAG_EOP;
        firstTag |= flag;
        secondTag |= GIF_TAG_EOP;
        tags->firstTag = firstTag;
        tags->secondTag = secondTag;
    }
}

// Queues one mesh strip for the vector unit: picks a queue entry (from the pool, or a local one for
// a shared mesh's strip that no frame cursor moves) and fills it with the size, destination
// address, flag and the strip's data at the cursor's frame, submits it and, when a frame cursor
// moves the strip, links the entry to the cursor so FlushCursors can repoint it.
void QueueMeshStrip(StripMesh* mesh, FrameSource* source, u8* dstAddr, s32 size, s32 flag, AnimCursor* cursor)
{
    FrameTarget localEntry;
    FrameTarget* entry;
    s32 link;
    s32 queued;

    // A strip of a shared mesh that no frame cursor moves, or any strip once the pool is full, is
    // copied through a local entry (and never linked); the others take a pool entry.
    link = 0;
    if (cursor != 0) {
        link = cursor->flags & ANIM_CURSOR_FRAMES;
    }
    queued = g_meshQueueCount;
    if (queued >= MESH_QUEUE_CAPACITY || (mesh != 0 && (mesh->flags & STRIP_MESH_SHARED) != 0 && link == 0)) {
        link = (queued < MESH_QUEUE_CAPACITY) ? link : 0;
        entry = &localEntry;
    } else {
        // The count read again (not queued) and stepped in place: retail's loads and order.
        s32 slot = g_meshQueueCount;
        entry = &g_meshQueueEntries[slot];
        slot++;
        g_meshQueueCount = slot;
    }
    // The data of the cursor's frame (the first frame without a cursor), stride quadwords apart.
    entry->count = size;
    s32 frame = 0;
    if (cursor != 0) {
        frame = cursor->frame;
    }
    // The source read before the two stores, as retail orders them.
    s32 stride = source->stride;
    s32 base = source->base;
    s32 offset = frame * stride;
    entry->dstAddr = dstAddr;
    entry->flag = flag;
    entry->value = base + (offset << 4);
    SubmitMeshQueueEntry(entry);
    if (link != 0) {
        FrameLink* frameLink = (FrameLink*)AllocateZeroedFrontMemory(FRAME_LINK_SIZE);
        if (frameLink != 0) {
            frameLink->src = source;
            frameLink->dst = entry;
            frameLink->next = cursor->links;
            cursor->links = frameLink;
        }
    }
}

// Queues a copy of size quadwords of the cursor's own words (from +0xC) to dstAddr: a pool entry,
// or a local one when the pool is full, submitted at once and, while the pool has room, linked to
// the cursor with no frame source.
void QueueNodeLink(u8* dstAddr, s32 size, AnimCursor* cursor)
{
    FrameTarget localEntry;
    FrameTarget* entry;
    s32 queued = g_meshQueueCount;

    if (queued >= MESH_QUEUE_CAPACITY) {
        entry = &localEntry;
    } else {
        entry = &g_meshQueueEntries[queued];
        g_meshQueueCount = queued + 1;
    }
    entry->count = size;
    entry->value = (s32)cursor + CURSOR_LINK_DATA_OFFSET;
    entry->dstAddr = dstAddr;
    entry->flag = 0;
    SubmitMeshQueueEntry(entry);
    if (g_meshQueueCount < MESH_QUEUE_CAPACITY) {
        FrameLink* frameLink = (FrameLink*)AllocateZeroedFrontMemory(FRAME_LINK_SIZE);
        frameLink->dst = entry;
        frameLink->src = 0;
        frameLink->next = cursor->links;
        cursor->links = frameLink;
    }
}

// For the queue entries from first on, moves the destinations inside the size bytes at oldBase to
// the same offset from newBase (a packet that was moved).
void RemapMeshQueueValues(s32 first, u32 size, u8* oldBase, u8* newBase)
{
    u8* oldEnd = oldBase + size;

    for (s32 i = first; i < g_meshQueueCount; i++) {
        FrameTarget* entry = &g_meshQueueEntries[i];
        if (entry->dstAddr >= oldBase && entry->dstAddr < oldEnd) {
            entry->dstAddr = newBase + (entry->dstAddr - oldBase);
        }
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

// Builds a VIF packet that uploads every palette and image record whose mask bits include mask:
// for each it gives the record space in a bump allocator (the upload blocks below the level's
// images), builds its texture register and an upload of its data, sent to the GIF through VIF
// DIRECT codes. A record with IMAGE_MASK_UPLOADED keeps that bit alone. Returns the packet (kept, not sent), or 0 when nothing was placed.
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

    InitBumpAllocator(&span, TEXTURE_UPLOAD_BLOCK_START, GS_IMAGE_BLOCK_START);
    InitGifPacket(&gifWriter);
    result = 0;
    InitPacketWriter(&vifWriter);
    PushBackMemoryMark();
    AllocateTempPacketBuffer(&vifWriter, (g_imageSlotsB * 2 + g_imageSlotsB + g_imageSlotsA) * 10 + 4);
    BeginDmaTag(&vifWriter);
    WriteVifFlush(&vifWriter);
    // The palettes.
    for (i = 0; i < g_imageRecordCountB; i++) {
        PaletteRecord* record = &g_imageRecordsB[i];
        if ((record->flags & mask) == mask) {
            RewindPacketBuffer(&gifWriter);
            UsePacketBufferMemory(&gifWriter, sizeof(scratch) / 16, scratch);
            s32 address = AllocateBump((s32*)&span, record->bumpSize);
            BuildPaletteTexRegister(record, address);
            StartPaletteUpload(record, address, &gifWriter);
            *(u64*)(gifWriter.curS - 0x10) |= GIF_TAG_EOP; // the image tag ends its packet
            DetachPacketBuffer(&gifWriter, (u32*)&packetCount, &packetBegin);
            WriteVifDirect(&vifWriter, packetCount, packetBegin, 0);
            WriteVifDirectRef(&vifWriter, record->blockCount, record->data, 0);
            if (record->flags & IMAGE_MASK_UPLOADED) {
                record->flags = IMAGE_MASK_UPLOADED;
            }
        }
    }
    // The images.
    for (i = 0; i < g_imageRecordCountA; i++) {
        ImageRecord* record = &g_imageRecordsA[i];
        if ((record->flags & mask) == mask) {
            RewindPacketBuffer(&gifWriter);
            UsePacketBufferMemory(&gifWriter, sizeof(scratch) / 16, scratch);
            s32 address = AllocateBump((s32*)&span, record->bumpSize);
            BuildImageTexRegister(record, address);
            StartImageUpload(record, address, &gifWriter);
            *(u64*)(gifWriter.curS - 0x10) |= GIF_TAG_EOP; // the image tag ends its packet
            DetachPacketBuffer(&gifWriter, (u32*)&packetCount, &packetBegin);
            WriteVifDirect(&vifWriter, packetCount, packetBegin, 0);
            WriteVifDirectRef(&vifWriter, record->blockCount, record->data, 0);
            if (record->flags & IMAGE_MASK_UPLOADED) {
                record->flags = IMAGE_MASK_UPLOADED;
            }
        }
    }
    // Close the packet with a texture flush and keep a copy of it.
    if (span.next > span.start) {
        RewindPacketBuffer(&gifWriter);
        UsePacketBufferMemory(&gifWriter, sizeof(scratch) / 16, scratch);
        BeginGifTag(&gifWriter, 0, 1, GIF_REG_AD);
        AddGifRegisterWrite(&gifWriter, GS_TEXFLUSH, 0);
        EndGifPacket(&gifWriter);
        DetachPacketBuffer(&gifWriter, (u32*)&packetCount, &packetBegin);
        WriteVifDirect(&vifWriter, packetCount, packetBegin, 0);
        WriteVifFlush(&vifWriter);
        CloseDmaTag(&vifWriter);
        *(u64*)vifWriter.curS = DMA_TAG_RET;
        vifWriter.curS += 0x10;
        DetachPacketBufferCopy(&vifWriter, 0, 0, &result, 7);
        BuildAnimRecordGifPackets(mask);
    }
    PopBackMemoryMark();
    return result;
}

// Makes a texture the render target of drawing context 2: the frame buffer at the texture's base
// page (at least 64 pixels wide), the z buffer there too with z writes off, no offset, the scissor
// over the texture, a test that writes only the frame (depth test always passing) and the usual
// blend. The texture's base, width and height come from its TEX0 word.
void SetupTextureRenderTarget(TextureHeader* src, void* writer)
{
    GsTex0* tex0 = (GsTex0*)&src->tex0;
    s32 width = 1 << tex0->tw;
    s32 bufferWidth = 64;
    if (bufferWidth < width) bufferWidth = width;
    s32 page = (s32)tex0->tbp >> 5; // 32 blocks to a page
    s32 height = 1 << tex0->th;
    BeginGifTag((PacketWriter*)writer, GS_PRIM_CONTEXT2, 1, GIF_REG_AD);
    AddGifRegisterWrite((PacketWriter*)writer, GS_FRAME_2, GS_FRAME(page, bufferWidth / 64));
    AddGifRegisterWrite((PacketWriter*)writer, GS_ZBUF_2, GS_ZBUF(page, GS_PSMZ32, 1));
    AddGifRegisterWrite((PacketWriter*)writer, GS_XYOFFSET_2, 0);
    AddGifRegisterWrite((PacketWriter*)writer, GS_SCISSOR_2, GS_SCISSOR(0, width - 1, 0, height - 1));
    AddGifRegisterWrite((PacketWriter*)writer, GS_TEST_2, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS));
    AddGifRegisterWrite((PacketWriter*)writer, GS_ALPHA_2, GS_ALPHA_NORMAL);
}
