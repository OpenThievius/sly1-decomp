// SPDX-License-Identifier: CC0-1.0
// Uploads of images and palettes to GS memory, the copies of the materials' packets in the models', and
// rendering into a texture.
#include "common.h"
#include "packet_writer.h"
#include "ee_registers.h"
#include "font.h"
#include "material.h"
#include "bump_allocator.h"
#include "functions/material.h"
#include "functions/display.h"
#include "functions/heap.h"
#include "functions/packet_writer.h"
#include "functions/texture_upload.h"
#include "texture_upload_packet.h"
#include "functions/game_progress.h"
#include "functions/vif_writer.h"
#include "gs_registers.h"

// The copies kept. Each is made again when the materials' packets are built again and, if a cursor animates it, as
// the cursor moves.
PacketCopy g_packetCopies[PACKET_COPY_CAPACITY];

// Images start on a four-page boundary after the palettes, and a 32-bit one on a page (8 KB).
#define GS_PAGE_BLOCKS 0x20
#define TEXTURE_IMAGES_ALIGN 128
// The quadwords of a packet of masked images: for a GIF packet 8 a record, for a VIF packet 10 (its transfer set-up
// sent DIRECT and the DIRECT reference to its data), and the tags around them. A palette slot is counted three times.
#define MASKED_IMAGES_GIF_PACKET_SIZE(paletteSlots, imageSlots) ((((paletteSlots) * 2 + (paletteSlots) + (imageSlots)) * 8) | 4)
#define MASKED_IMAGES_VIF_PACKET_SIZE(paletteSlots, imageSlots) (((paletteSlots) * 2 + (paletteSlots) + (imageSlots)) * 10 + 4)
// A palette of up to PALETTE_4BIT_COLORS is for 4-bit indices, a longer one for 8-bit. It is uploaded as an image
// PALETTE_ROW_WIDTH colors wide (PALETTE_4BIT_ROW_WIDTH for a 4-bit one).
#define PALETTE_4BIT_COLORS 16
#define PALETTE_ROW_WIDTH 16
#define PALETTE_4BIT_ROW_WIDTH 8
// FRAME's buffer width counts 64 pixels: the narrowest buffer, and the unit.
#define GS_BUFFER_WIDTH_UNIT 64

s32 g_packetCopyCount = 0;
BumpAllocator g_levelImageAllocator = { 0 };

// Forgets the packet copies and empties GS memory's part for the level's images.
void InitPacketCopies()
{
    InitBumpAllocator(&g_levelImageAllocator, GS_IMAGE_BLOCK_START, GS_MEMORY_BLOCKS);
    g_packetCopyCount = 0;
}

// Returns the smallest exponent, at most 31, whose power of 2 is not below n.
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

// Takes the next size units and returns where they start.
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
void UploadMaskedImages(s32 mask, BumpAllocator* allocator)
{
    u8* packet;

    if (mask == 0) {
        return;
    }
    GifWriter writer;
    PushBackMemoryMark();
    AllocateBackPacketBuffer(&writer, MASKED_IMAGES_GIF_PACKET_SIZE(g_paletteSlotCount, g_imageSlotCount));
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
    BumpAllocator blocks;

    u8* out = NULL;
    InitBumpAllocator(&blocks, TEXTURE_UPLOAD_BLOCK_START, GS_IMAGE_BLOCK_START);
    PushBackMemoryMark();
    AllocateBackPacketBuffer(&packet, MASKED_IMAGES_GIF_PACKET_SIZE(g_paletteSlotCount, g_imageSlotCount));
    BeginDmaTag(&packet);
    if (PlaceMaskedImages(mask, &blocks, &packet) != 0) {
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

// Copies the source into place. A pass's packet starts with two GIF tags: both are marked as ending the GS
// packet, and the first takes the vertex count.
void MakePacketCopy(PacketCopy* self)
{
    CopyMemory(self->dst, self->source, self->size);
    s32 vertexCount = self->vertexCount;
    if (vertexCount != 0) {
        PassGifTags* tags = self->dst;
        tags->firstTag |= GIF_TAG_EOP | vertexCount;
        tags->secondTag |= GIF_TAG_EOP;
    }
}

// Copies the packet of a material's pass, at the cursor's frame, into place, and keeps the copy, linked to a
// cursor that moves the frame. The packet of a material whose images are resident and that no cursor
// animates never changes: it is copied once, as is any once there is no room to keep it.
void AddMaterialPassCopy(Material* material, MaterialPass* pass, u8* dstAddr, s32 size, s32 vertexCount, MaterialCursor* cursor)
{
    PacketCopy localCopy;
    PacketCopy* copy;

    s32 movesFrame = 0;
    if (cursor) {
        movesFrame = cursor->flags & MATERIAL_CURSOR_FRAMES;
    }
    s32 kept = g_packetCopyCount;
    if (kept >= PACKET_COPY_CAPACITY || (material && (material->imageMask & IMAGE_MASK_RESIDENT) != 0 && movesFrame == 0)) {
        movesFrame = (kept < PACKET_COPY_CAPACITY) ? movesFrame : 0;
        copy = &localCopy;
    } else {
        copy = &g_packetCopies[g_packetCopyCount++];
    }
    copy->size = size;
    s32 frame = 0;
    if (cursor) {
        frame = cursor->frame;
    }
    s32 stride = pass->frameQuadwords;
    u8* frames = (u8*)pass->frames;
    s32 offset = frame * stride * 16;
    copy->dstAddr = dstAddr;
    copy->vertexCount = vertexCount;
    copy->source = frames + offset;
    MakePacketCopy(copy);
    if (movesFrame != 0) {
        CursorLink* link = (CursorLink*)AllocateZeroedFrontMemory(sizeof(CursorLink));
        if (link) {
            link->pass = pass;
            link->copy = copy;
            link->next = cursor->links;
            cursor->links = link;
        }
    }
}

// Copies the texture coordinate offsets of a cursor into place, and keeps the copy, linked to the cursor.
// Bug: the copy that takes the last free place gets no link, so its offsets follow the cursor only when
// RemakePacketCopies makes every copy again.
void AddTexCoordOffsetCopy(u8* dstAddr, s32 size, MaterialCursor* cursor)
{
    PacketCopy localCopy;
    PacketCopy* copy;
    s32 kept = g_packetCopyCount;

    if (kept >= PACKET_COPY_CAPACITY) {
        copy = &localCopy;
    } else {
        copy = &g_packetCopies[kept];
        g_packetCopyCount = kept + 1;
    }
    copy->size = size;
    copy->source = (u8*)&cursor->u;
    copy->dstAddr = dstAddr;
    copy->vertexCount = 0;
    MakePacketCopy(copy);
    if (g_packetCopyCount < PACKET_COPY_CAPACITY) {
        CursorLink* link = (CursorLink*)AllocateZeroedFrontMemory(sizeof(CursorLink));
        link->copy = copy;
        link->pass = NULL;
        link->next = cursor->links;
        cursor->links = link;
    }
}

// Moves the destinations of the copies from first on along with a packet that was moved.
void RebasePacketCopies(s32 first, u32 size, u8* oldBase, u8* newBase)
{
    u8* oldEnd = oldBase + size;

    for (s32 i = first; i < g_packetCopyCount; i++) {
        PacketCopy* copy = &g_packetCopies[i];
        if (copy->dstAddr >= oldBase && copy->dstAddr < oldEnd) {
            copy->dstAddr = newBase + (copy->dstAddr - oldBase);
        }
    }
}

// Makes every copy again.
void RemakePacketCopies(void)
{
    for (s32 i = 0; i < g_packetCopyCount; i++) {
        MakePacketCopy(&g_packetCopies[i]);
    }
}

// Marks the GIF tag just written as the last of its packet.
static inline void MarkLastGifTag(GifWriter* writer)
{
    *(u64*)((uptr)writer->cur - 16) |= GIF_TAG_EOP;
}

// Makes a VIF packet, to call from a chain, that uploads the images of a mask; null when there is none. The images
// and palettes of a warp page keep only IMAGE_MASK_WARP_PAGE afterwards.
void* BuildMaskedImagesVifPacket(u32 mask)
{
    BumpAllocator blocks;
    s32 packetCount;
    u8* packetBegin;

    InitBumpAllocator(&blocks, TEXTURE_UPLOAD_BLOCK_START, GS_IMAGE_BLOCK_START);
    GifWriter gifWriter;
    u8* result = NULL;
    VifWriter vifWriter;
    u8 scratch[160];
    PushBackMemoryMark();
    AllocateBackPacketBuffer(&vifWriter, MASKED_IMAGES_VIF_PACKET_SIZE(g_paletteSlotCount, g_imageSlotCount));
    BeginDmaTag(&vifWriter);
    WriteVifFlush(&vifWriter);
    for (s32 i = 0; i < g_paletteCount; i++) {
        PaletteRecord* record = &g_palettes[i];
        if ((record->flags & mask) == mask) {
            RewindPacketBuffer(&gifWriter);
            UsePacketBufferMemory(&gifWriter, sizeof(scratch) / 16, scratch);
            s32 address = AllocateBump(&blocks, record->bumpSize);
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
            s32 address = AllocateBump(&blocks, record->bumpSize);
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
    if (blocks.next > blocks.start) {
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
    if (bufferWidth < width) {
        bufferWidth = width;
    }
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
