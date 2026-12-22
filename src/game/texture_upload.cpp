// SPDX-License-Identifier: CC0-1.0
// Uploads of images and palettes to GS memory, the queue of packets that change with an animation's
// frame, and rendering into a texture.
#include "common.h"
#include "globals.h"
#include "packet_writer.h"
#include "ee_registers.h"
#include "cursor_animator.h"
#include "bump_allocator.h"
#include "font.h"
#include "functions/anim_record.h"
#include "functions/display.h"
#include "functions/heap.h"
#include "functions/packet_writer.h"
#include "functions/texture_upload.h"
#include "texture_upload_packet.h"
#include "functions/game_progress.h"
#include "functions/vif_writer.h"
#include "gs_registers.h"

// The packets copied into place every frame.
MeshQueueEntry g_meshQueueEntries[MESH_QUEUE_CAPACITY];

// GS memory in 256-byte blocks: the level's images from GS_IMAGE_BLOCK_START to the end, and below them the
// uploads made during a frame, over the z buffer's pages, which are free then.
#define GS_IMAGE_BLOCK_START 0x1E00
#define GS_MEMORY_BLOCKS 0x4000
#define TEXTURE_UPLOAD_BLOCK_START 0x1400
// Images start on a four-page boundary after the palettes, and a 32-bit one on a page (8 KB).
#define GS_PAGE_BLOCKS 0x20
#define TEXTURE_IMAGES_ALIGN 128
// The quadwords of a packet of masked images: for a GIF packet 8 a record, for a VIF packet 10 (its transfer set-up
// sent DIRECT and the DIRECT reference to its data), and the tags around them. A palette slot is counted three times.
#define MASKED_IMAGES_PACKET_SIZE(paletteSlots, imageSlots) ((((paletteSlots) * 2 + (paletteSlots) + (imageSlots)) * 8) | 4)
#define IMAGE_UPLOAD_PACKET_SIZE(paletteSlots, imageSlots) (((paletteSlots) * 2 + (paletteSlots) + (imageSlots)) * 10 + 4)
// A palette of up to PALETTE_4BIT_COLORS is for 4-bit indices, a longer one for 8-bit. It is uploaded as an image
// PALETTE_ROW_WIDTH colors wide (PALETTE_4BIT_ROW_WIDTH for a 4-bit one).
#define PALETTE_4BIT_COLORS 16
#define PALETTE_ROW_WIDTH 16
#define PALETTE_4BIT_ROW_WIDTH 8
// FRAME's buffer width counts 64 pixels: the narrowest buffer, and the unit.
#define GS_BUFFER_WIDTH_UNIT 64
// In a record's flags, with one of the six low bits: uploaded by a packet of its own.
#define IMAGE_MASK_WARP_PAGE 0x40000000

s32 g_meshQueueCount = 0;
BumpAllocator g_levelImageAllocator = { 0 };

// Empties the queue and GS memory's part for the level's images.
void InitMeshQueue()
{
    InitBumpAllocator(&g_levelImageAllocator, GS_IMAGE_BLOCK_START, GS_MEMORY_BLOCKS);
    g_meshQueueCount = 0;
}

// The smallest n, at most 31, with 1 << n not below the argument.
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

void InitBumpAllocator(BumpAllocator* self, s32 start, s32 limit)
{
    self->next = start;
    self->start = start;
    self->limit = limit;
}

// Frees everything.
void ResetBumpAllocator(BumpAllocator* self) { self->next = self->start; }

// Takes the next size units.
s32 AllocateBump(BumpAllocator* self, s32 size)
{
    s32 address = self->next;
    self->next = address + size;
    return address;
}

// Starts an image transfer to GS memory; quadwords of pixels follow.
void BeginImageTransfer(u32 destBase, u32 destWidth, u32 pixelFormat, u64 width, u32 height, s32 quadwords, GifWriter* writer)
{
    BeginGifTag(writer, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(writer, GS_BITBLTBUF, GS_BITBLTBUF_DEST(destBase, destWidth, pixelFormat));
    AddGifRegisterWrite(writer, GS_TRXPOS, GS_TRXPOS_DEST(0, 0));
    AddGifRegisterWrite(writer, GS_TRXREG, GS_TRXREG(width, height));
    AddGifRegisterWrite(writer, GS_TRXDIR, GS_TRXDIR_HOST_TO_LOCAL);
    AddGifImageTag(writer, quadwords);
}

// Fills the palette's fields of TEX0: loaded whenever the register is written.
void BuildPaletteTexRegister(PaletteRecord* self, u32 address)
{
    GsTex0* bits = (GsTex0*)&self->texWord;
    bits->cbp = address;
    bits->psm = (self->colorCount <= PALETTE_4BIT_COLORS) ? GS_PSMT4 : GS_PSMT8;
    bits->cpsm = GS_PSMCT32;
    bits->csm = 0;
    bits->csa = 0;
    bits->cld = 1;
}

// Starts uploading a palette to a GS block, as a 32-bit image.
void StartPaletteUpload(PaletteRecord* palette, s32 address, GifWriter* writer)
{
    s32 rowWidth = (palette->colorCount > PALETTE_4BIT_COLORS) ? PALETTE_ROW_WIDTH : PALETTE_4BIT_ROW_WIDTH;
    s32 lastColor = palette->colorCount - 1;
    s32 rows = ((lastColor + rowWidth) & -rowWidth) / rowWidth;
    BeginImageTransfer(address, 1, GS_PSMCT32, rowWidth, rows, palette->blockCount, writer);
}

// Fills the image's fields of TEX0.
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

// Starts uploading an image to a GS block.
void StartImageUpload(ImageRecord* image, u32 address, GifWriter* writer)
{
    BeginImageTransfer(address, image->bufferWidth, image->pixelFormat, image->width, image->height, image->blockCount, writer);
}

// Gives every palette and image whose flags have all of mask a place in GS memory and, with a packet,
// adds its upload to it. Returns whether anything was added.
s32 PlaceMaskedImages(s32 mask, BumpAllocator* allocator, GifWriter* packet)
{
    u8* packetStart;

    if (packet) {
        packetStart = packet->cur;
    } else {
        packetStart = NULL;
    }
    for (s32 i = 0; i < g_paletteCount; i++) {
        PaletteRecord* record = &g_palettes[i];
        if ((record->flags & mask) == mask) {
            s32 address = AllocateBump(allocator, record->bumpSize);
            BuildPaletteTexRegister(record, address);
            if (packet) {
                StartPaletteUpload(record, address, packet);
                AddDmaRefTag(packet, record->blockCount, record->data);
            }
        }
    }
    if ((allocator->next & (TEXTURE_IMAGES_ALIGN - 1)) != 0) {
        AllocateBump(allocator, TEXTURE_IMAGES_ALIGN - (allocator->next & (TEXTURE_IMAGES_ALIGN - 1)));
    }
    for (s32 i = 0; i < g_imageCount; i++) {
        ImageRecord* record = &g_images[i];
        if ((record->flags & mask) == mask) {
            if (record->pixelFormat == GS_PSMCT32 && (allocator->next & (GS_PAGE_BLOCKS - 1)) != 0) {
                AllocateBump(allocator, GS_PAGE_BLOCKS - (allocator->next & (GS_PAGE_BLOCKS - 1)));
            }
            s32 address = AllocateBump(allocator, record->bumpSize);
            BuildImageTexRegister(record, address);
            if (packet) {
                StartImageUpload(record, address, packet);
                AddDmaRefTag(packet, record->blockCount, record->data);
            }
        }
    }
    if (!packet) {
        return 0;
    }
    return packet->cur != packetStart;
}

// Uploads the images of a mask now and waits for it.
void SendMaskedImagesToGif(s32 mask, BumpAllocator* allocator)
{
    u8* packet;

    if (mask == 0) {
        return;
    }
    GifWriter writer;
    PushBackMemoryMark();
    AllocateTempPacketBuffer(&writer, MASKED_IMAGES_PACKET_SIZE(g_paletteSlotCount, g_imageSlotCount));
    BeginDmaTag(&writer);
    if (PlaceMaskedImages(mask, allocator, &writer) != 0) {
        // Flush the texture cache and raise FINISH, which SendGsPacketAndWait waits for.
        BeginGifTag(&writer, 0, 1, GIF_REG_AD);
        AddGifRegisterWrite(&writer, GS_TEXFLUSH, 0);
        AddGifRegisterWrite(&writer, GS_FINISH, 0);
        EndGifPacket(&writer);
        AddDmaEndTag(&writer);
        DetachPacketBuffer(&writer, NULL, &packet);
        SendGsPacketAndWait(g_gifChannel, packet);
    }
    PopBackMemoryMark();
}

// Makes a GIF packet, kept in front memory, that uploads the images of a mask; null when there is none.
void* BuildMaskedImagesGifPacket(s32 mask)
{
    GifWriter packet;
    BumpAllocator span;

    u8* out = NULL;
    InitBumpAllocator(&span, TEXTURE_UPLOAD_BLOCK_START, GS_IMAGE_BLOCK_START);
    PushBackMemoryMark();
    AllocateTempPacketBuffer(&packet, MASKED_IMAGES_PACKET_SIZE(g_paletteSlotCount, g_imageSlotCount));
    BeginDmaTag(&packet);
    if (PlaceMaskedImages(mask, &span, &packet) != 0) {
        BeginGifTag(&packet, 0, 1, GIF_REG_AD);
        AddGifRegisterWrite(&packet, GS_TEXFLUSH, 0);
        EndGifPacket(&packet);
        AddDmaEndTag(&packet);
        DetachPacketBufferCopy(&packet, NULL, NULL, &out, PACKET_MEMORY_TEXTURE);
        BuildMaterialPackets(mask);
    }
    PopBackMemoryMark();
    return out;
}

// Copies the entry's data into place. With a flag, the copy starts with two GIF tags: both are marked as
// ending the packet, and the flag is added to the first.
void SubmitMeshQueueEntry(MeshQueueEntry* self)
{
    CopyMemory(self->dst, self->source, self->count);
    s32 flag = self->flag;
    if (flag != 0) {
        QueuedGifTags* tags = self->dst;
        tags->firstTag |= GIF_TAG_EOP | flag;
        tags->secondTag |= GIF_TAG_EOP;
    }
}

// Copies a strip's packet at the cursor's frame into place, now and every frame the queue is flushed,
// and has the cursor point the entry at its frame. A strip drawn in all areas that no frame cursor moves
// is copied once, as is any once the queue is full.
void QueueMeshStrip(Material* mesh, MaterialPass* source, u8* dstAddr, s32 size, s32 flag, MaterialCursor* cursor)
{
    MeshQueueEntry localEntry;
    MeshQueueEntry* entry;

    s32 link = 0;
    if (cursor) {
        link = cursor->flags & MATERIAL_CURSOR_FRAMES;
    }
    s32 queued = g_meshQueueCount;
    if (queued >= MESH_QUEUE_CAPACITY || (mesh && (mesh->imageMask & IMAGE_MASK_RESIDENT) != 0 && link == 0)) {
        link = (queued < MESH_QUEUE_CAPACITY) ? link : 0;
        entry = &localEntry;
    } else {
        entry = &g_meshQueueEntries[g_meshQueueCount++];
    }
    entry->count = size;
    s32 frame = 0;
    if (cursor) {
        frame = cursor->frame;
    }
    s32 stride = source->frameQuadwords;
    u8* base = (u8*)source->frames;
    s32 offset = frame * stride * 16;
    entry->dstAddr = dstAddr;
    entry->flag = flag;
    entry->source = base + offset;
    SubmitMeshQueueEntry(entry);
    if (link != 0) {
        CursorLink* frameLink = (CursorLink*)AllocateZeroedFrontMemory(sizeof(CursorLink));
        if (frameLink) {
            frameLink->pass = source;
            frameLink->entry = entry;
            frameLink->next = cursor->links;
            cursor->links = frameLink;
        }
    }
}

// The same for the texture offset a cursor scrolls.
void QueueTexCoordOffset(u8* dstAddr, s32 size, MaterialCursor* cursor)
{
    MeshQueueEntry localEntry;
    MeshQueueEntry* entry;
    s32 queued = g_meshQueueCount;

    if (queued >= MESH_QUEUE_CAPACITY) {
        entry = &localEntry;
    } else {
        entry = &g_meshQueueEntries[queued];
        g_meshQueueCount = queued + 1;
    }
    entry->count = size;
    entry->source = (u8*)&cursor->u;
    entry->dstAddr = dstAddr;
    entry->flag = 0;
    SubmitMeshQueueEntry(entry);
    if (g_meshQueueCount < MESH_QUEUE_CAPACITY) {
        CursorLink* frameLink = (CursorLink*)AllocateZeroedFrontMemory(sizeof(CursorLink));
        frameLink->entry = entry;
        frameLink->pass = NULL;
        frameLink->next = cursor->links;
        cursor->links = frameLink;
    }
}

// Moves the destinations of the entries from first on with a packet that was moved.
void RebaseMeshQueueEntries(s32 first, u32 size, u8* oldBase, u8* newBase)
{
    u8* oldEnd = oldBase + size;

    for (s32 i = first; i < g_meshQueueCount; i++) {
        MeshQueueEntry* entry = &g_meshQueueEntries[i];
        if (entry->dstAddr >= oldBase && entry->dstAddr < oldEnd) {
            entry->dstAddr = newBase + (entry->dstAddr - oldBase);
        }
    }
}

// Copies every entry of the queue into place.
void FlushMeshQueue(void)
{
    for (s32 i = 0; i < g_meshQueueCount; i++) {
        SubmitMeshQueueEntry(&g_meshQueueEntries[i]);
    }
}

// Marks the GIF tag just written as the last of its packet.
static inline void MarkLastGifTag(GifWriter* writer)
{
    *(u64*)((uptr)writer->cur - 16) |= GIF_TAG_EOP;
}

// The same as a VIF packet to call from a chain. A record with IMAGE_MASK_WARP_PAGE keeps that flag
// alone.
void* BuildMaskedImagesVifPacket(u32 mask)
{
    BumpAllocator span;
    s32 packetCount;
    u8* packetBegin;

    InitBumpAllocator(&span, TEXTURE_UPLOAD_BLOCK_START, GS_IMAGE_BLOCK_START);
    GifWriter gifWriter;
    u8* result = NULL;
    VifWriter vifWriter;
    u8 scratch[160];
    PushBackMemoryMark();
    AllocateTempPacketBuffer(&vifWriter, IMAGE_UPLOAD_PACKET_SIZE(g_paletteSlotCount, g_imageSlotCount));
    BeginDmaTag(&vifWriter);
    WriteVifFlush(&vifWriter);
    for (s32 i = 0; i < g_paletteCount; i++) {
        PaletteRecord* record = &g_palettes[i];
        if ((record->flags & mask) == mask) {
            RewindPacketBuffer(&gifWriter);
            UsePacketBufferMemory(&gifWriter, sizeof(scratch) / 16, scratch);
            s32 address = AllocateBump(&span, record->bumpSize);
            BuildPaletteTexRegister(record, address);
            StartPaletteUpload(record, address, &gifWriter);
            MarkLastGifTag(&gifWriter);
            DetachPacketBuffer(&gifWriter, &packetCount, &packetBegin);
            WriteVifDirect(&vifWriter, packetCount, packetBegin, 0);
            WriteVifDirectRef(&vifWriter, record->blockCount, record->data, 0);
            if (record->flags & IMAGE_MASK_WARP_PAGE) {
                record->flags = IMAGE_MASK_WARP_PAGE;
            }
        }
    }
    for (s32 i = 0; i < g_imageCount; i++) {
        ImageRecord* record = &g_images[i];
        if ((record->flags & mask) == mask) {
            RewindPacketBuffer(&gifWriter);
            UsePacketBufferMemory(&gifWriter, sizeof(scratch) / 16, scratch);
            s32 address = AllocateBump(&span, record->bumpSize);
            BuildImageTexRegister(record, address);
            StartImageUpload(record, address, &gifWriter);
            MarkLastGifTag(&gifWriter);
            DetachPacketBuffer(&gifWriter, &packetCount, &packetBegin);
            WriteVifDirect(&vifWriter, packetCount, packetBegin, 0);
            WriteVifDirectRef(&vifWriter, record->blockCount, record->data, 0);
            if (record->flags & IMAGE_MASK_WARP_PAGE) {
                record->flags = IMAGE_MASK_WARP_PAGE;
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
        DetachPacketBuffer(&gifWriter, &packetCount, &packetBegin);
        WriteVifDirect(&vifWriter, packetCount, packetBegin, 0);
        WriteVifFlush(&vifWriter);
        CloseDmaTag(&vifWriter);
        *(u64*)vifWriter.cur = DMA_TAG_RET;
        vifWriter.cur += 0x10;
        DetachPacketBufferCopy(&vifWriter, NULL, NULL, &result, PACKET_MEMORY_TEXTURE);
        BuildMaterialPackets(mask);
    }
    PopBackMemoryMark();
    return result;
}

// Makes a texture the render target of drawing context 2: everything is drawn, blended, without depth.
void SetupTextureRenderTarget(ImageRecord* image, GifWriter* writer)
{
    GsTex0* tex0 = (GsTex0*)&image->texWord;
    s32 width = 1 << tex0->tw;
    s32 bufferWidth = GS_BUFFER_WIDTH_UNIT;
    if (bufferWidth < width) bufferWidth = width;
    s32 page = (s32)tex0->tbp >> 5; // 32 blocks to a page
    s32 height = 1 << tex0->th;
    BeginGifTag(writer, GS_PRIM_CONTEXT2, 1, GIF_REG_AD);
    AddGifRegisterWrite(writer, GS_FRAME_2, GS_FRAME(page, bufferWidth / GS_BUFFER_WIDTH_UNIT));
    AddGifRegisterWrite(writer, GS_ZBUF_2, GS_ZBUF(page, GS_PSMZ32, 1));
    AddGifRegisterWrite(writer, GS_XYOFFSET_2, 0);
    AddGifRegisterWrite(writer, GS_SCISSOR_2, GS_SCISSOR(0, width - 1, 0, height - 1));
    AddGifRegisterWrite(writer, GS_TEST_2, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS));
    AddGifRegisterWrite(writer, GS_ALPHA_2, GS_ALPHA_NORMAL);
}
