// SPDX-License-Identifier: CC0-1.0
// The render frames, 0x15E6A8 to 0x15F678 (its .data from 0x262280; no .rodata or .bss of its
// own): the two render frames and their lists, building, closing and submitting a frame's GS
// and VIF buffers, the code checksum, the render thread and the blit to the display, ending with
// the static initialiser that sets up the GS and VIF packet writers, g_gsPacketWriter and g_vifPacketWriter,
// this file's first .data. Its end is exact (the constructor list names ResetPacketWriters); its start
// is not proved by retail, only by the change of role from the fonts and text (font.cpp): the
// font's .data ends before g_gsPacketWriter and its functions read this file's packet writers only as
// globals, so the cut could lie from 0x15E5F0 to 0x15E6A8. The name is ours, after its role.
#include "common.h"
#include "asm_functions.h"
#include "effect_spawner.h"
#include "vu0.h"
#include "asm_func.h"
#include "system.h"
#include "effect_owner.h"
#include "effect.h"
#include "shapes.h"
#include "active_set_solver.h"
#include "list_iter.h"
#include "transform_object.h"
#include "object_group.h"
#include "cursor_animator.h"
#include "object_cycler.h"
#include "scaling_volume.h"
#include "world.h"
#include "deferred_request.h"
#include "color_fade.h"
#include "base_object.h"
#include "packet_writer.h"
#include "camera.h"
#include "font.h"
#include "render_frame.h"
#include "text_reader.h"
#include "text_box_layout.h"
#include "scope_marker.h"
#include "list_walk.h"
#include "functions/anim_record.h"
#include "functions/display.h"
#include "functions/game_progress.h"
#include "functions/point_graph.h"
#include "functions/state_walker.h"
#include "functions/system_calls.h"
#include "thread_params.h"
#include "functions/text_format.h"
#include "functions/pooled_object.h"
#include "functions/warp_menu.h"
// A message held back by SendMessageAfterDelay (a slot of the world's pool at +0x1BD0, in its
// list at +0x1BDC, linked at +0x64): the receiver, the 0x50-byte message, the time it is due.
#include "delayed_message_body.h"
#include "gs_registers.h"
#include "ee_registers.h"

// The two render frames: the game builds one while the render thread draws the other.
#define RENDER_FRAME_COUNT 2
// Each frame's buffers in their memory blocks: the GS packet (in quadwords and in bytes), the VIF
// packet and the frame data.
#define GS_PACKET_QUADWORDS 0x8000
#define VIF_PACKET_QUADWORDS 0x10000
#define GS_PACKET_BYTES (GS_PACKET_QUADWORDS * 16)
#define VIF_PACKET_BYTES (VIF_PACKET_QUADWORDS * 16)
#define FRAME_DATA_BYTES 0x10600
// The link offsets of the three release lists' items: released objects, detached records and
// deferred range records.
#define RELEASED_OBJECT_LINK 0x630
#define DETACHED_RECORD_LINK 0x1090
#define DEFERRED_RELEASE_LINK 0xB8
// The screen owner the render frames take while they build and drain [inference: SetScreenOwner's
// codes are not named elsewhere].
#define SCREEN_OWNER_RENDER_FRAMES 3
// The reflected CRC-32 polynomial of the code checksum, and where the checked code starts.
#define CRC32_POLYNOMIAL 0xEDB88320
#define CODE_START_ADDRESS 0x00100000

// The world and the camera (globals.h, which this file does not include: it defines the packet
// writers that header declares as PacketWriter, at their own sizes, below).

// The two packet writers this file defines, as retail lays them out: labels of 0x28 and 0x24
// bytes. The GS writer is a GIF writer: InitGifPacket sets its fields through the entry count at
// 0x24 (CountGifEntry, CloseGifTag). The VIF writer ends with the count at 0x20 (InitPacketWriter
// sets it, SubmitDeferredRequests sets it to 1). The other files and the functions take both as
// PacketWriter (packet_writer.h), which has the stack frames' 0x30 bytes (UploadFontImages,
// FadeScreenToBlack, the masked-image packets); these are its first 0x28 and 0x24 bytes.
struct GsWriterState {
    u8* end;                    // 0x00
    u8* begin;                  // 0x04
    s32* packetHeader;          // 0x08
    u8* cur;                    // 0x0C
    s32 padsOnClose;            // 0x10
    s32 callsCloseHook;         // 0x14
    const PacketWriterVt* vt;   // 0x18
    u32* openHeader;            // 0x1C
    u32 elementCount;           // 0x20
    u32 entryCount;             // 0x24: the GIF entry count
};

struct VifWriterState {
    u8* end;                    // 0x00
    u8* begin;                  // 0x04
    s32* packetHeader;          // 0x08
    u8* cur;                    // 0x0C
    s32 padsOnClose;            // 0x10
    s32 callsCloseHook;         // 0x14
    const PacketWriterVt* vt;   // 0x18
    u32* openHeader;            // 0x1C
    u32 elementCount;           // 0x20
};

typedef char check_GsWriterState[sizeof(GsWriterState) == 0x28 ? 1 : -1];
typedef char check_VifWriterState[sizeof(VifWriterState) == 0x24 ? 1 : -1];

// The packet memory a GIF writer fills: quadwords.
typedef u64 UQuadword128 __attribute__((mode(TI)));

struct FrameNode {
    u8 pad0[0x14];
    World* owner;
    u8 pad18[0x1088 - 0x18];
    void* pooledSlot;
};

extern GsWriterState g_gsPacketWriter;
extern VifWriterState g_vifPacketWriter;
extern u8 g_groupMicroprogram[];
extern u8 g_groupMicroprogramEnd[];
extern DmaChannel* g_vif1Channel;
extern DmaChannel* g_gifChannel;
extern void* g_lastDmaRefStart;
extern ObjectList g_deferredReleaseListA;
extern ObjectList g_deferredReleaseListB;
extern ObjectList g_deferredReleaseListC;
extern s32 g_frameReadySemaphore;
extern s32 g_drawFrameData;
extern void* g_maskedImagesPacket;
extern u8 g_codeChecksumSize[];
extern s32 g_codeChecksumFailed;
extern s32 g_frameDoneSemaphore;
extern volatile s32 g_renderThreadWaiting;
extern void* g_drawingFrame;
extern s32 g_fieldOffsetMode;
extern u8 g_vifPacketMemory[], g_renderFrameDataMemory[];
extern u32 g_renderFrameIndex;
extern s32 g_nextBuildFrameIndex;
extern s32 g_displayFrameCounter;
extern s32 g_displayFieldParity;
// The two display buffers' register records (display.cpp): FRAME at +0 and DISPFB-style
// words chosen by the frame counter's parity.
extern u8 g_fieldOffsetPacket0[];
extern u8 g_drawEnvBlockEven[];
extern u8 g_fieldOffsetPacket1[];
extern u8 g_drawEnvBlockOdd[];

extern "C" s32 PostSemaphore(s32 sema);
extern "C" void StartDmaChain(DmaChannel* ch, void* tadr);
extern "C" s32 AwaitSemaphore(s32 sema);
extern "C" s32 WaitDmaChannel(DmaChannel* ch, s32 mode, s32 timeout);
void AddInterruptHandler(s32 cause, void (*fn)(void), s32 next);
void func_0015E678(void);
void BlitFrameToDisplay(void);
void ReleaseFrameNodes(RenderFrame* self);

// A walk of a list that RemoveFromList keeps valid: the frame is pushed on g_activeListFrames
// (list_iter.h) and each step reads the next item through the link.
template <class T> struct NextInList {
    static T* Of(ListFrame* it)
    {
        T* item = *(T**)it->link;
        it->link = (u8*)item + it->offset;
        return item;
    }
};

// A frame's colour record, as PackFrameColors reads it: 64-byte entries whose quadwords at +0x10
// and +0x20 hold colours as four words, a run of colour quadwords, and where the packed colours go.
struct FrameColorEntry {
    u8 pad00[0x10];
    Quad16 firstColor;             // 0x10
    Quad16 secondColor;            // 0x20
    u8 pad30[0x40 - 0x30];
};

struct FrameColorOutput {
    u8 pad00[0x08];
    u32* firstPacked;             // 0x08: the packed firstColor of each entry
    u8 pad0C[0x14 - 0x0C];
    u32* secondPacked;             // 0x14: the packed secondColor, then two words on, the packed run
};

struct FrameColorRecord {
    FrameColorEntry* begin;   // 0x00
    FrameColorEntry* end;     // 0x04
    Quad16* run;              // 0x08: one quadword for each entry
    FrameColorOutput* out;    // 0x0C
};

// A colour as four words, packed into one: each word a byte, the first lowest.
static inline u32 PackColor(Quad16 color)
{
    return color.w[0] | color.w[1] << 8 | color.w[2] << 16 | color.w[3] << 24;
}

// The VIF1 interrupt handler (a VIFcode's interrupt bit stalls the VIF1 in the frame's packet):
// packs the colours of the frame's current record (g_drawFrameData) into the words the packet
// reads next, moves on to the next record, then lets the VIF1 go on (FBRST's STC).
s32 PackFrameColors(s32 cause)
{
    FrameColorRecord* record = (FrameColorRecord*)g_drawFrameData;
    FrameColorEntry* begin = record->begin;
    FrameColorEntry* end = record->end;
    FrameColorOutput* output = record->out;
    FrameColorEntry* entry;
    u32* dst = output->firstPacked;
    for (entry = begin; entry < end; entry++) {
        *dst++ = PackColor(entry->firstColor);
    }
    dst = output->secondPacked;
    for (entry = begin; entry < end; entry++) {
        *dst++ = PackColor(entry->secondColor);
    }
    s32 entryCount = end - begin;
    dst += 2;
    Quad16* run = ((FrameColorRecord*)g_drawFrameData)->run;
    Quad16* runEnd = run + entryCount;
    for (Quad16* quad = run; quad < runEnd; quad++) {
        *dst++ = PackColor(*quad);
    }
    g_drawFrameData += sizeof(FrameColorRecord);
    *(volatile u32*)VIF1_FBRST = VIF_FBRST_STC;
    SyncAndEnableInterrupts();
    return -1;
}

// Sets up double-buffered rendering: gives each of the two render frames its GS and VIF packet
// buffers and release lists, installs the VIF1 interrupt handler (PackFrameColors), creates the
// frame-ready and frame-done semaphores, writes a CRC-32 table (polynomial 0xEDB88320) into the
// packet buffer memory and starts the render thread.
void InitRenderFrames(void)
{
    // Each frame's packet buffers, frame data and the lists of what it holds back until drawn.
    for (u32 i = 0; i < RENDER_FRAME_COUNT; i++) {
        RenderFrame* frame = &g_renderFrames[i];
        frame->bufA = g_packetBufferMemory + i * GS_PACKET_BYTES;
        frame->bufB = g_vifPacketMemory + i * VIF_PACKET_BYTES;
        frame->frameData = g_renderFrameDataMemory + i * FRAME_DATA_BYTES;
        SetListLinkOffset(&frame->releasedObjects, RELEASED_OBJECT_LINK);
        SetListLinkOffset(&frame->detachedRecords, DETACHED_RECORD_LINK);
        SetListLinkOffset(&frame->deferredReleases, DEFERRED_RELEASE_LINK);
    }
    SetListLinkOffset(&g_deferredReleaseListA, RELEASED_OBJECT_LINK);
    SetListLinkOffset(&g_deferredReleaseListB, DETACHED_RECORD_LINK);
    SetListLinkOffset(&g_deferredReleaseListC, DEFERRED_RELEASE_LINK);
    // code address: the handler starts 0x30 bytes into func_0015E678 (the entry that saves the
    // registers and calls PackFrameColors)
    AddInterruptHandler(INTC_CAUSE_VIF1, (void (*)(void))((u8*)func_0015E678 + 0x30), 0);
    EnableInterruptCause(INTC_CAUSE_VIF1);
    g_frameReadySemaphore = CreateLockSemaphore(0, 2);
    g_frameDoneSemaphore = CreateLockSemaphore(2, 2);
    // The CRC-32 table VerifyCodeChecksum uses, in the GS packet memory before any packet.
    u32* table = (u32*)g_packetBufferMemory;
    // The entry's byte offset is computed before the bit loop: indexing table[byte] after it (in
    // a for or a do loop) schedules the store's address differently from retail.
    s32 byte = 0;
    do {
        u32 crc = byte;
        s32 offset = byte * 4;
        for (s32 bit = 7; bit >= 0; bit--) {
            if (crc & 1) crc = (crc >> 1) ^ CRC32_POLYNOMIAL;
            else crc >>= 1;
        }
        *(u32*)((u8*)table + offset) = crc;
        byte++;
    } while (byte < 256);
    RunThread(g_mainAndRenderThreads.render, 0);
}

// Starts building a frame: waits until a frame is free (the done semaphore), takes the next of
// the two render frames, releases the nodes it held (ReleaseFrameNodes), resets its flags and
// image mask from the camera and points the GS and VIF packet writers at its buffers.
void BeginRenderFrame(void)
{
    s32 frameIndex;

    SetScreenOwner(SCREEN_OWNER_RENDER_FRAMES);
    AwaitSemaphore(g_frameDoneSemaphore);
    frameIndex = g_nextBuildFrameIndex;
    g_nextBuildFrameIndex = frameIndex + 1;
    g_buildFrame = &g_renderFrames[frameIndex];
    if ((u32)(frameIndex + 1) >= RENDER_FRAME_COUNT) {
        g_nextBuildFrameIndex = 0;
    }
    ReleaseFrameNodes(g_buildFrame);
    {
        RenderFrame* frame = g_buildFrame;
        s32 areaMask = g_camera->areaMask;
        frame->flags = 0;
        frame->imageMask = areaMask;
        frame->hasMaskedImages = 0;
        UsePacketBufferMemory((PacketWriter*)&g_gsPacketWriter, GS_PACKET_QUADWORDS, frame->bufA);
    }
    UsePacketBufferMemory((PacketWriter*)&g_vifPacketWriter, VIF_PACKET_QUADWORDS, g_buildFrame->bufB);
    g_buildFrameData = (Quad4*)g_buildFrame->frameData;
    BeginDmaTag((PacketWriter*)&g_gsPacketWriter);
    BeginDmaTag((PacketWriter*)&g_vifPacketWriter);
}

// Adds a DMA reference tag for the data from value to end (in quadwords) unless it is the same
// start as the last one added.
void AddDmaRefTagIfChanged(void* list, void* value, void* end)
{
    if (g_lastDmaRefStart != value) {
        g_lastDmaRefStart = value;
        // The list is passed as an untyped word (a physical address among them), so the call
        // views it as a packet writer.
        AddDmaRefTag((PacketWriter*)list, ((u32)((u8*)end - (u8*)value) + 15) >> 4, value);
    }
}

// Builds a small GIF packet that writes FINISH, puts it in the VIF stream after
// a flush, adds the group microprogram's DMA reference when it changed and an end tag, then
// detaches the packet buffer.
void WriteGsFinishPacket(void* self, void* outCount, u8** outBegin)
{
    UQuadword128 mem[8];
    PacketWriter gif;
    void* gifWriter = &gif;
    InitGifPacket((PacketWriter*)gifWriter);
    UsePacketBufferMemory((PacketWriter*)gifWriter, 8, mem);
    BeginGifTag((PacketWriter*)gifWriter, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite((PacketWriter*)gifWriter, GS_FINISH, 0);
    EndGifPacket((PacketWriter*)gifWriter);
    WriteVifFlush((PacketWriter*)self);
    WriteVifDirectFromWriter((PacketWriter*)self, (PacketWriter*)gifWriter);
    AddDmaRefTagIfChanged(self, g_groupMicroprogram, g_groupMicroprogramEnd);
    AddDmaEndTag((PacketWriter*)self);
    DetachPacketBuffer((PacketWriter*)self, (u32*)outCount, outBegin);
}

// Ends a draw packet: a one-register tag writing FINISH, the packet end, a DMA
// end tag, and detaches the buffer.
void CloseDrawBuffer(void* writer, void* outCount, u8** outBegin)
{
    BeginGifTag((PacketWriter*)writer, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite((PacketWriter*)writer, GS_FINISH, 0);
    EndGifPacket((PacketWriter*)writer);
    AddDmaEndTag((PacketWriter*)writer);
    DetachPacketBuffer((PacketWriter*)writer, (u32*)outCount, outBegin);
}

// Finishes the frame being built: closes the GS and VIF packets, moves the objects released
// during the frame into the frame's own release lists, and posts the frame-ready semaphore for
// the render thread.
void SubmitRenderFrame(void)
{
    // the frame's word at 0x8 has no field of RenderFrame (it lies in pad08)
    WriteGsFinishPacket((PacketWriter*)&g_vifPacketWriter, (u8*)g_buildFrame + 8, 0);
    CloseDrawBuffer((PacketWriter*)&g_gsPacketWriter, g_buildFrame, 0);
    g_buildFrame->releasedObjects = g_deferredReleaseListA;
    ClearList(&g_deferredReleaseListA);
    g_buildFrame->detachedRecords = g_deferredReleaseListB;
    ClearList(&g_deferredReleaseListB);
    g_buildFrame->deferredReleases = g_deferredReleaseListC;
    ClearList(&g_deferredReleaseListC);
    g_buildFrameData = 0;
    g_buildFrame = 0;
    PostSemaphore(g_frameReadySemaphore);
}

// Makes the frame the one drawn from: takes its frame data and image mask and, if it has masked
// images, starts their DMA chain.
void ActivateRenderFrame(RenderFrame* self)
{
    g_drawFrameData = self->frameDataWord;
    SwitchActiveImageMask(self->imageMask);
    if (self->hasMaskedImages != 0 && g_maskedImagesPacket != 0) {
        // PATH3 intermittent, so the images flow between the VIF1's packets
        *(volatile s32*)GIF_MODE = GIF_MODE_IMT;
        StartDmaChain(g_gifChannel, g_maskedImagesPacket);
    }
}

// One byte (the low 8 bits of byte) added to a reflected CRC-32 through InitRenderFrames' table.
static inline u32 Crc32AddByte(const u8* table, u32 crc, u32 byte)
{
    return *(u32*)(table + (((crc ^ byte) & 0xFF) << 2)) ^ (crc >> 8);
}

// Runs a table-driven CRC-32 over the program's code in memory from 0x100000
// (g_codeChecksumSize bytes, a byte at a time, lowest first) and sets the failure flag if the
// result is not 0 (the code ends with the word that brings a whole CRC to 0).
void VerifyCodeChecksum(void)
{
    const u8* table = g_packetBufferMemory;
    s32 remaining = (s32)g_codeChecksumSize;
    u32 crc = 0xFFFFFFFF;
    u32* cursor = (u32*)CODE_START_ADDRESS;
    if (remaining > 0) {
        do {
            u32 word = *cursor;
            remaining -= 4;
            cursor++;
            crc = Crc32AddByte(table, crc, word);
            crc = Crc32AddByte(table, crc, word >> 8);
            crc = Crc32AddByte(table, crc, word >> 16);
            crc = Crc32AddByte(table, crc, word >> 24);
        } while (remaining > 0);
    }
    if (crc != 0) {
        g_codeChecksumFailed = 1;
    }
}

// The render thread's loop: waits for a frame to be ready, sends its VIF and GIF packets to the
// hardware, blits the result to the display (BlitFrameToDisplay), signals the frame is done and
// flips the displayed frame. It first verifies a checksum of the game code (VerifyCodeChecksum).
void RunRenderThread(void)
{
    VerifyCodeChecksum();
    for (;;) {
        g_renderThreadWaiting = 1;
        AwaitSemaphore(g_frameReadySemaphore);
        g_renderThreadWaiting = 0;
        g_drawingFrame = &g_renderFrames[g_renderFrameIndex];
        g_renderFrameIndex++;
        if (g_renderFrameIndex >= RENDER_FRAME_COUNT) {
            g_renderFrameIndex = 0;
        }
        ActivateRenderFrame((RenderFrame*)g_drawingFrame);
        ApplyPendingDisplayFlip();
        SendGsPacketAndWait(g_vif1Channel, ((RenderFrame*)g_drawingFrame)->bufB);
        *(volatile s32*)GIF_MODE = 0;
        SendGsPacketAndWait(g_gifChannel, ((RenderFrame*)g_drawingFrame)->bufA);
        BlitFrameToDisplay();
        WaitDmaChannel(g_vif1Channel, 0, 0);
        PostSemaphore(g_frameDoneSemaphore);
        FlipDisplayFrame();
        g_fieldOffsetMode = 1;
    }
}

// Activates the frame, sends its VIF1 buffer and waits, and with flag set also sends its GIF
// buffer.
void SendRenderFrameToDma(RenderFrame* self, s32 flag)
{
    ActivateRenderFrame(self);
    SendGsPacketAndWait(g_vif1Channel, self->bufB);
    if (flag != 0) {
        *(volatile s32*)GIF_MODE = 0;
        SendGsPacketAndWait(g_gifChannel, self->bufA);
    }
}

// Returns what a finished frame held back: released objects go back to their owner's list,
// detached records and their pooled slots back to the world's pools, and the deferred releases to
// the pool they came from.
void ReleaseFrameNodes(RenderFrame* self)
{
    ListFrame it;
    FrameNode* node;
    // Released objects go back to their owner's unregistered list.
    if (IsListEmpty(&self->releasedObjects) == 0) {
        BeginListWalk::Of(&it, &self->releasedObjects);
        while ((node = NextInList<FrameNode>::Of(&it)) != 0) {
            RemoveFromList(&self->releasedObjects, node);
            AppendToList(&node->owner->unregisteredListedObjects, node);
        }
        ClearList(&self->releasedObjects);
        g_activeListFrames = it.prev;
    }
    // Detached records and their render slots go back to the world's pools.
    if (IsListEmpty(&self->detachedRecords) == 0) {
        BeginListWalk::Of(&it, &self->detachedRecords);
        while ((node = NextInList<FrameNode>::Of(&it)) != 0) {
            if (node->pooledSlot != 0) {
                PushFreeSlot(&g_currentWorld->renderSlotPool, node->pooledSlot);
            }
            RemoveFromList(&self->detachedRecords, node);
            PushFreeSlot(&g_currentWorld->listedRecordPool, node);
        }
        ClearList(&self->detachedRecords);
        g_activeListFrames = it.prev;
    }
    // Deferred range records go back to their pool.
    if (IsListEmpty(&self->deferredReleases) == 0) {
        BeginListWalk::Of(&it, &self->deferredReleases);
        while ((node = NextInList<FrameNode>::Of(&it)) != 0) {
            RemoveFromList(&self->deferredReleases, node);
            PushFreeSlot(&g_currentWorld->rangeRecordPool, node);
        }
        g_activeListFrames = it.prev;
    }
}

// Waits until both render frames are done and the render thread is idle; when flag is set and a
// frame is on screen it redraws and flips it three times, then releases the nodes of both frames
// and gives the screen back.
void DrainRenderFrames(s32 flag)
{
    for (s32 i = 0; (u32)i < RENDER_FRAME_COUNT; i++) {
        AwaitSemaphore(g_frameDoneSemaphore);
    }
    for (s32 i = 0; (u32)i < RENDER_FRAME_COUNT; i++) {
        PostSemaphore(g_frameDoneSemaphore);
    }
    while (g_renderThreadWaiting == 0) {
    }
    if (flag != 0 && g_drawingFrame != 0) {
        s32 redrawsLeft = 2;
        do {
            SendRenderFrameToDma((RenderFrame*)g_drawingFrame, 1);
            BlitFrameToDisplay();
            FlipDisplayFrame();
        } while (--redrawsLeft >= 0);
        g_fieldOffsetMode = 3;
    }
    RenderFrame* frame = g_renderFrames;
    RenderFrame* end = frame + RENDER_FRAME_COUNT;
    do {
        ReleaseFrameNodes(frame);
        frame++;
    } while (frame < end);
    ClearScreenOwner(SCREEN_OWNER_RENDER_FRAMES);
    g_drawingFrame = 0;
}

// ZBUF_1's z buffer base and format, without its write mask (bit 32, ZMSK).
static inline u64 ZbufBaseAndFormat(const u64& zbuf)
{
    return (zbuf & 0x1FF) | (((zbuf >> 24) & 0xF) << 24);
}

// TEX0_1 for reading a frame buffer as a texture: FRAME's base page (in blocks, 32 to a page),
// width and pixel format, the texture 1024 x 1024 (log2 sizes of 10).
static inline u64 TextureFromFrame(const u64& frame)
{
    return ((frame & 0x1FF) << 5) | (((frame >> 16) & 0x3F) << 14) | (((frame >> 24) & 0x3F) << 20) | GS_TEX0(0, 0, 0, 10, 10, 0, 0);
}

// The picture the blit copies: 640 x 224 pixels in columns of 32, centred on the GS's primitive
// coordinate 2048 (coordinates and texels in sixteenths).
#define BLIT_WIDTH 640
#define BLIT_HEIGHT 224
#define BLIT_COLUMN_WIDTH 32
#define GS_XY_CENTER 2048
#define GS_ZBUF_ZMSK ((u64)1 << 32)
// The settings both versions' blits share: bilinear, clamped, no depth test, the copy blended at
// a fixed alpha of 0x30 over the destination, from a neutral grey vertex (q 1.0).
#define BLIT_TEX1 (GS_TEX1_LCM_FIXED | GS_TEX1_FILTER(GS_FILTER_LINEAR, GS_FILTER_LINEAR))
#define BLIT_CLAMP GS_CLAMP(GS_WRAP_CLAMP, GS_WRAP_CLAMP)
#define BLIT_TEST GS_TEST(0, GS_ATEST_ALWAYS, 0, GS_AFAIL_KEEP, 0, 0, 1, GS_ZTEST_ALWAYS)
#define BLIT_ALPHA GS_ALPHA_FIX(GS_BLEND_SOURCE, GS_BLEND_DEST, GS_BLEND_FIX, GS_BLEND_DEST, 0x30)
#define BLIT_RGBAQ ((u64)0x3F800000 << 32 | 0x80808080)
#define BLIT_SPRITE_PRIM (GS_PRIM_SPRITE | GS_PRIM_TEXTURED | GS_PRIM_BLEND | GS_PRIM_UV)
#define BLIT_FIELD_HALF_LINE 8

// Writes a GS packet that copies the finished frame buffer onto the displayed one, blended, as a
// strip of 32-pixel-wide sprites over the whole 640 x 224 picture, sampling half a line down on
// the even field, and waits for the DMA to send it. RunRenderThread runs it after each frame.
void BlitFrameToDisplay(void)
{
    PacketWriter writer;
    Quad16 packet[100];
    InitGifPacket(&writer);
    UsePacketBufferMemory(&writer, 100, packet);
    BeginDmaTag(&writer);
    // Set up a textured copy between the two buffers: z writes masked, the other buffer's FRAME
    // as the texture, bilinear filtering, the depth test always passing, the top and bottom lines
    // left out of the scissor.
    BeginGifTag(&writer, 0, 1, GIF_REG_AD);
    u64 zbuf = *(u64*)((g_displayFrameCounter & 1) ? g_drawEnvBlockOdd : g_drawEnvBlockEven);
    AddGifRegisterWrite(&writer, GS_TEXFLUSH, (u64)0);
    AddGifRegisterWrite(&writer, GS_ZBUF_1, ZbufBaseAndFormat(zbuf) | GS_ZBUF_ZMSK);
    u64 sourceFrame = *(u64*)((g_displayFrameCounter & 1) ? g_fieldOffsetPacket0 : g_fieldOffsetPacket1);
    AddGifRegisterWrite(&writer, GS_TEX0_1, TextureFromFrame(sourceFrame));
    AddGifRegisterWrite(&writer, GS_TEX1_1, (u64)BLIT_TEX1);
    AddGifRegisterWrite(&writer, GS_CLAMP_1, (u64)BLIT_CLAMP);
    AddGifRegisterWrite(&writer, GS_TEST_1, (u64)BLIT_TEST);
    AddGifRegisterWrite(&writer, GS_ALPHA_1, BLIT_ALPHA);
    AddGifRegisterWrite(&writer, GS_RGBAQ, BLIT_RGBAQ);
    AddGifRegisterWrite(&writer, GS_SCISSOR_1, GS_SCISSOR(0, BLIT_WIDTH - 1, 1, BLIT_HEIGHT - 2));
    BeginGifTag(&writer, BLIT_SPRITE_PRIM, 2, GIF_REGS2(GIF_REG_UV, GIF_REG_XYZF2));
    // 640 pixels in 20 columns of 32, taking the lines of the current field.
    s32 fieldV = (g_displayFieldParity & 1) ? 0 : BLIT_FIELD_HALF_LINE;
    for (s32 column = 0; column < BLIT_WIDTH; column += BLIT_COLUMN_WIDTH) {
        AddGifUvEntry(&writer, column << 4, fieldV);
        AddGifXyzfEntry(&writer, (column + GS_XY_CENTER - BLIT_WIDTH / 2) << 4, (GS_XY_CENTER - BLIT_HEIGHT / 2) << 4, 0, 0);
        AddGifUvEntry(&writer, (column + BLIT_COLUMN_WIDTH) << 4, fieldV + (BLIT_HEIGHT << 4));
        AddGifXyzfEntry(&writer, (column + BLIT_COLUMN_WIDTH + GS_XY_CENTER - BLIT_WIDTH / 2) << 4, (GS_XY_CENTER + BLIT_HEIGHT / 2) << 4, 0, 0);
    }
    // Restore the z buffer's writes and the full scissor, then finish.
    BeginGifTag(&writer, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&writer, GS_ZBUF_1, ZbufBaseAndFormat(zbuf));
    AddGifRegisterWrite(&writer, GS_SCISSOR_1, GS_SCISSOR(0, BLIT_WIDTH - 1, 0, BLIT_HEIGHT - 1));
    BeginGifTag(&writer, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&writer, GS_FINISH, (u64)0);
    EndGifPacket(&writer);
    AddDmaEndTag(&writer);
    CloseDmaTag(&writer);
    SendGsPacketAndWait(g_gifChannel, packet);
}

// Constructs the GS packet writer and the VIF packet writer when called with flag set and code
// 0xFFFF.
void ConstructPacketWriters(s32 flag, s32 code)
{
    if (code == 0xFFFF && flag != 0) {
        InitGifPacket((PacketWriter*)&g_gsPacketWriter);
        InitPacketWriter((PacketWriter*)&g_vifPacketWriter);
    }
}

// Constructs the two packet writers again.
void ResetPacketWriters(void)
{
    ConstructPacketWriters(1, 0xFFFF);
}

// The file's .data, 0x262280 to 0x2623C0, in retail's order.
GsWriterState g_gsPacketWriter = {0};
VifWriterState g_vifPacketWriter = {0};
s32 g_frameCount = 1;
// size: pointer (lw/sw), 4-byte label
Quad4* g_buildFrameData = 0;
// size: s32 (lw/sw), 4-byte label
s32 g_drawFrameData = 0;
// size: pointer (lw/sw), 4 bytes before an 8-aligned next label
RenderFrame* g_buildFrame = 0;
// size: 12-byte record copied into Slot r20 by SubmitRenderFrame, 4 bytes pad before 16-aligned next label
ObjectList g_deferredReleaseListA = {};
// size: 12-byte record copied into Slot r2C by SubmitRenderFrame, 4 bytes pad before 16-aligned next label
ObjectList g_deferredReleaseListB = {};
// size: 12-byte record copied into Slot r38 by SubmitRenderFrame
ObjectList g_deferredReleaseListC = {};
void* g_lastDmaRefStart = 0;
// size: s32 (sw), 4-byte label
s32 g_codeChecksumFailed = 0;
u32 g_renderFrameIndex = 0;
// size: s32 (lw/sw), 4-byte label
s32 g_nextBuildFrameIndex = 0;
void* g_drawingFrame = 0;
// size: InitRenderFrames loops 2 records of stride 0x48 (end = base + 0x90)
RenderFrame g_renderFrames[2] = {};
s32 g_frameReadySemaphore = 0;
// size: pointer (lw/sw), 4-byte label
s32 g_frameDoneSemaphore = 0;
volatile s32 g_renderThreadWaiting = 0;
