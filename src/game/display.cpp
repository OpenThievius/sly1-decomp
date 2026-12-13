// SPDX-License-Identifier: CC0-1.0
// The display, 0x168130 to 0x168D00 (its .data from 0x262480, its .bss from 0x2BE460): the
// field and flip handling, the vertical-blank and GS interrupt handlers with their semaphores,
// the GS packets sent and waited on, the screen fill and the fade to black. Its edges are not
// proved by retail, only by the change of role: the cone guard's methods before it
// (cone_guard.cpp) and the texture upload after it (texture_upload.cpp) read no .data of this
// file, and this file's .data and .bss (the display records, the flip state, the semaphores)
// are read by its functions only, in their order; the cut before lies at 0x168130 or a function
// before it, the one after from 0x168B68 to 0x168D00. The name is ours, after its role.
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
#include "functions/group_marker.h"
#include "functions/system_calls.h"
#include "functions/text_format.h"
#include "functions/texture_upload.h"
#include "gs_display.h"
#include "gs_registers.h"
#include "ee_registers.h"
#include "dma_chain_block.h"
#include "functions/game_progress.h"
#include "functions/packet_writer.h"
#include "screen_to_gs.h"

struct GsOffset;
struct DisplayDoubleBuffer;

// The size of a screen-clear packet (FillScreenColor), in quadwords.
#define SCREEN_CLEAR_PACKET_QWORDS 0x2C
// The width of each sprite of a screen clear: the GS fills narrow sprites faster [inference].
#define SCREEN_CLEAR_STRIP_WIDTH 32
// An XYZ2 value: x and y in the GS's 12.4 fixed point, depth 0.
#define GS_XYZ2_POINT(x, y) ((u64)((x) << 4) | ((u64)((y) << 4) << 16))

// The GS's privileged registers.
#define GS_PRIV ((GsPrivRegs*)GS_REG_PMODE)

// The field the GS is showing now (CSR's FIELD bit, 1 odd).
#define GS_SHOWN_FIELD() ((*(u32*)GS_REG_CSR >> GS_CSR_FIELD_SHIFT) & 1)

// The video mode ResetGs sets, and the fields a second it shows (FadeScreenToBlack's steps):
// interlaced NTSC at 59.999996 in US, PAL at 50.
#ifdef VERSION_EU
#define DISPLAY_VIDEO_MODE GS_VIDEO_MODE_PAL
#define DISPLAY_FIELD_RATE 50.0f
#else
#define DISPLAY_VIDEO_MODE GS_VIDEO_MODE_NTSC
#define DISPLAY_FIELD_RATE 59.999996f
#endif

extern u8 g_blackClearPacket[];
extern DmaChannel* g_gifChannel;
extern u8 g_frameClearPacket[];
extern u8 g_depthClearPacket[];

void SendDisplayResetPacket(void);
void SignalDisplaySync(void);
extern "C" void ResetGs(s16 mode, s16 interlace, s16 videoMode, s16 fieldMode);
extern "C" void SetFieldDrawOffset(GsOffset* self, s16 centerX, s16 centerY, s16 oddField);
extern "C" void SyncDataCache(s32 mode);
extern "C" s32 FlipDisplayDoubleBuffer(void* self, s32 field);
void SendGsPacketAndWait(DmaChannel* channel, void* chain);
extern "C" void FillDisplayDoubleBuffer(DisplayDoubleBuffer* self, s16 psm, s16 w, s16 h, s16 ztest, s16 zpsm, s16 clear);
void FillScreenColor(u8* buffer, Rgba4* color, s32 alphaTest);
void AddInterruptHandler(s32 cause, void (*fn)(void), s32 next);
void ResetDisplayBuffers(void);
s32 HandleVblankStart(s32 cause);
s32 HandleGsFinish(s32 cause);
extern "C" s32 SendDrawRegisterWrites(void* self);
extern "C" void StartDmaChain(DmaChannel* ch, void* tadr);
extern "C" s32 WaitDmaChannel(DmaChannel* ch, s32 mode, s32 timeout);
s32 WaitGsPaths(s32 unused0, s32 unused1); // src/asm/graph.c's definition takes no arguments
void FlipDisplayFrame(void);
extern "C" s32 GetGsInterruptMask(void);
extern "C" s32 SwapGsInterruptMask(s32 mask);
extern "C" s32 AwaitSemaphore(s32 sema);
extern "C" void PostSemaphoreFromInterrupt(s32 sema);
extern "C" void WriteDisplayRegisters(void* self);

// The file's .data (0x262480 to 0x2626D0): the word HandleVblankStart reads, then the double buffer
// FillDisplayDoubleBuffer fills (graph.c's DisplayDoubleBuffer, 0x230 bytes from g_displayRegisters, in retail's
// labels): the two display register records (0x28 bytes each, read by ApplyFieldDisplayOffset,
// aligned to 16 after the 4-byte g_displayFieldCountdown), then each drawing register packet: its GIF
// tag (what SendDrawRegisterWrites sends), its FRAME_1 write (the packet's start, which
// SetFieldDrawOffset is given) and the rest from its ZBUF_1 write on; then the frame counter and
// modes. Then its .bss (0x2BE460 to 0x2BE478), the statics the display code shares with
// HandleVblankStart and HandleGsFinish.
s32 g_displayFieldReload = 0xF;
s32 g_displayFieldCountdown = 0;
DisplayRegs g_displayRegisters[2] __attribute__((aligned(16))) = { { 0 } };
u8 g_drawRegistersTag0[16] = { 0 };
u8 g_drawRegisters0[16] = { 0 };
u8 g_drawRegisters0Zbuf[208] = { 0 };
u8 g_drawRegistersTag1[16] = { 0 };
u8 g_drawRegisters1[16] = { 0 };
u8 g_drawRegisters1Zbuf[208] = { 0 };
s32 g_displayFrameCounter = 0;
s32 g_drawFieldParity = 0;
s32 g_displayFieldParity = 0;
s32 g_fieldOffsetMode = 0;

static s32 g_vblankSemaphore;
static s32 g_gsFinishSemaphore;
static s32 g_gsFinishWaiting;
static s32 g_vblankWaiting;
static s32 g_displayFlipBusy;
static s32 g_displayFlipPending;

// Runs at each vertical blank in the field-correcting modes (HandleVblankStart, and FlipDisplayFrame
// after a flip). When the GS shows the other field than the frame was drawn for, read circuit 1
// shows the frame one line shorter and one line lower (by its screen position on an odd field,
// by its frame buffer line on an even one) over circuit 2, so interlaced output stays aligned;
// otherwise PMODE is rewritten as the frame's record has it.
void ApplyFieldDisplayOffset(void)
{
    s32 buffer = g_displayFrameCounter & 1;
    s32 field = g_displayFieldParity;
    GsPmode pmode = g_displayRegisters[buffer].pmode;

    if (field != (s32)((GS_PRIV->csr >> GS_CSR_FIELD_SHIFT) & 1)) {
        GsDisplay display = g_displayRegisters[buffer].display;
        GsDispFb frameBuffer = g_displayRegisters[buffer].dispfb;
        display.dh = display.dh - 1;
        if (field != 0) {
            display.dy = display.dy + 1;
        } else {
            frameBuffer.dby = frameBuffer.dby + 1;
        }
        GS_PRIV->display1 = display;
        GS_PRIV->dispfb1 = frameBuffer;
        pmode.en1 = 1;
    }
    GS_PRIV->pmode = pmode;
}

// The vertical blank start handler: wakes a waiter of the next blank, then by the display's
// mode puts the field offset or the next frame's display registers; then ends the handler.
s32 HandleVblankStart(s32 cause)
{
    if (g_vblankWaiting != 0) {
        g_vblankWaiting = 0;
        PostSemaphoreFromInterrupt(g_vblankSemaphore);
    }
    switch (g_fieldOffsetMode) {
    // Field offset: re-arm the countdown and shift the display by the field, unless a flip is
    // under way
    case DISPLAY_FIELD_MODE_REARM:
        if (g_displayFlipBusy == 0) {
            g_displayFieldCountdown = g_displayFieldReload;
            ApplyFieldDisplayOffset();
        }
        break;
    // The same, without re-arming the countdown
    case DISPLAY_FIELD_MODE_CORRECT:
        if (g_displayFlipBusy == 0) {
            ApplyFieldDisplayOffset();
        }
        break;
    // Flip here: show the next buffer now; ApplyPendingDisplayFlip finishes the flip
    case DISPLAY_FIELD_MODE_FLIP_IN_VBLANK: {
        s32 frame = g_displayFrameCounter + 1;
        g_displayFlipPending = 1;
        g_displayFrameCounter = frame;
        WriteDisplayRegisters(&g_displayRegisters[frame & 1]);
        break;
    }
    }
    SyncAndEnableInterrupts();
    return 0;
}

// Waits for the next vertical blank: sets the wait flag and sleeps on the vertical-blank semaphore
// until HandleVblankStart posts it.
void SignalDisplaySync(void)
{
    g_vblankWaiting = 1;
    AwaitSemaphore(g_vblankSemaphore);
}

// Ends a frame: waits for the vertical blank, picks the next draw field parity (even for a few
// frames after a reset, then opposite to the GS's current field), sets the field draw offset packet
// of the next buffer, advances the frame counter and swaps the double buffer, correcting the shown
// field in the field-correcting modes. Ends by waiting for the GS paths.
void FlipDisplayFrame(void)
{
    g_displayFlipBusy = 1;
    SignalDisplaySync();
    // Choose the field the next frame is drawn for: even for a few frames after a reset, then
    // the one the GS is not showing
    g_displayFieldParity = g_drawFieldParity;
    g_displayFlipBusy = 0;
    if (g_displayFieldCountdown > 0) {
        g_drawFieldParity = 0;
        g_displayFieldCountdown--;
    } else {
        u32 field = GS_SHOWN_FIELD();
        g_drawFieldParity = field == 0;
    }
    // Shift the next buffer's drawing by half a line on an odd field, then show the frame just
    // drawn
    u8* packet;
    if (g_displayFrameCounter & 1) {
        packet = g_drawRegisters0;
    } else {
        packet = g_drawRegisters1;
    }
    SetFieldDrawOffset((GsOffset*)packet, GS_DRAW_CENTER, GS_DRAW_CENTER, g_drawFieldParity);
    SyncDataCache(0);
    g_displayFrameCounter = g_displayFrameCounter + 1;
    FlipDisplayDoubleBuffer(g_displayRegisters, g_displayFrameCounter);
    if (g_fieldOffsetMode == DISPLAY_FIELD_MODE_REARM || g_fieldOffsetMode == DISPLAY_FIELD_MODE_CORRECT) {
        ApplyFieldDisplayOffset();
    }
    WaitGsPaths(0, 0);
}

// Finishes a flip HandleVblankStart made (mode 3, set by the movie player and the frame loop):
// sets the new draw buffer's field draw offset for the field the GS is not showing and sends its
// drawing register packet. Also moves mode 3 to 2, so later blanks only correct the field.
void ApplyPendingDisplayFlip(void)
{
    if (g_fieldOffsetMode == DISPLAY_FIELD_MODE_FLIP_IN_VBLANK) {
        g_fieldOffsetMode = DISPLAY_FIELD_MODE_CORRECT;
    }
    if (g_displayFlipPending != 0) {
        // The handler showed the next buffer: set its drawing up for the field the GS is not
        // showing
        u32 field = GS_SHOWN_FIELD();
        g_displayFlipPending = 0;
        g_drawFieldParity = (field == 0);
        u8* packet;
        if (g_displayFrameCounter & 1) {
            packet = g_drawRegisters1;
        } else {
            packet = g_drawRegisters0;
        }
        SetFieldDrawOffset((GsOffset*)packet, GS_DRAW_CENTER, GS_DRAW_CENTER, g_drawFieldParity);
        SyncDataCache(0);
        u8* drawEnv;
        if (g_displayFrameCounter & 1) {
            drawEnv = g_drawRegistersTag1;
        } else {
            drawEnv = g_drawRegistersTag0;
        }
        SendDrawRegisterWrites(drawEnv);
    }
}

// Clears both frame buffers, waits for the vertical blank, resets the GS (interlaced
// DISPLAY_VIDEO_MODE, field mode) and restarts the frame counting: field parity from the GS's
// current field, countdown and mode cleared, the field draw offset set and the double buffer
// swapped once (InitDisplay's last step).
void ResetDisplayBuffers(void)
{
    g_displayFlipBusy = 1;
    SendDisplayResetPacket();
    SignalDisplaySync();
    g_displayFlipBusy = 0;
    ResetGs(GS_RESET_FULL, 1, DISPLAY_VIDEO_MODE, 1);
    // Count fields again from the one the GS shows now, and show the cleared buffer
    u32 field = GS_SHOWN_FIELD();
    g_fieldOffsetMode = DISPLAY_FIELD_MODE_OFF;
    g_displayFieldCountdown = 0;
    g_displayFieldParity = field;
    g_drawFieldParity = (field == 0);
    u8* packet;
    if (g_displayFrameCounter & 1) {
        packet = g_drawRegisters0;
    } else {
        packet = g_drawRegisters1;
    }
    SetFieldDrawOffset((GsOffset*)packet, GS_DRAW_CENTER, GS_DRAW_CENTER, g_drawFieldParity);
    SyncDataCache(0);
    g_displayFrameCounter = g_displayFrameCounter + 1;
    FlipDisplayDoubleBuffer(g_displayRegisters, g_displayFrameCounter);
}

// The GS interrupt handler: when SendGsPacketAndWait is waiting and the CSR shows FINISH, clears
// the wait and posts its semaphore; then ends the handler.
s32 HandleGsFinish(s32 cause)
{
    if (g_gsFinishWaiting != 0 && (*(volatile u64*)GS_REG_CSR & GS_CSR_FINISH)) {
        g_gsFinishWaiting = 0;
        PostSemaphoreFromInterrupt(g_gsFinishSemaphore);
    }
    SyncAndEnableInterrupts();
    return -1;
}

// Sends a DMA chain that ends with a FINISH write and sleeps until the GS has drawn it: clears
// FINISH, unmasks its interrupt, starts the chain, and waits on the semaphore HandleGsFinish posts.
void SendGsPacketAndWait(DmaChannel* channel, void* chain)
{
    g_gsFinishWaiting = 1;
    *(volatile u64*)GS_REG_CSR |= GS_CSR_FINISH;
    s32 mask = GetGsInterruptMask();
    SwapGsInterruptMask(mask & ~GS_IMR_FINISH_MASK);
    SyncDataCache(0);
    StartDmaChain(channel, chain);
    AwaitSemaphore(g_gsFinishSemaphore);
}

// Builds in buffer a GIF packet that fills the screen with a color: the color, a depth test
// that always passes (with alphaTest, an alpha test that never passes and so writes depth only),
// a row of 32-pixel-wide sprites across the screen, then the depth test GREATER the game draws
// with. The color is blended when its alpha is below 0x80.
void FillScreenColor(u8* buffer, Rgba4* color, s32 alphaTest)
{
    PacketWriter packet;
    s32 x;

    InitGifPacket(&packet);
    UsePacketBufferMemory(&packet, SCREEN_CLEAR_PACKET_QWORDS, buffer);
    BeginGifTag(&packet, (s8)color->a >= 0 ? GS_PRIM_SPRITE | GS_PRIM_BLEND : GS_PRIM_SPRITE, 1, GIF_REG_AD);
    AddGifRegisterWrite(&packet, GS_RGBAQ, (u64)color->r | ((u64)color->g << 8) | ((u64)color->b << 16) | ((u64)color->a << 24));
    AddGifRegisterWrite(&packet, GS_TEST_1,
                        alphaTest != 0 ? GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_DEPTH_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS)
                                       : GS_TEST(0, GS_ATEST_NEVER, 0, GS_AFAIL_DEPTH_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS));
    for (x = 0; x < GS_FIELD_WIDTH; x += SCREEN_CLEAR_STRIP_WIDTH) {
        AddGifRegisterWrite(&packet, GS_XYZ2, GS_XYZ2_POINT(GS_DRAW_CENTER - GS_FIELD_WIDTH / 2 + x, GS_DRAW_CENTER - GS_FIELD_HEIGHT / 2));
        AddGifRegisterWrite(&packet, GS_XYZ2,
                            GS_XYZ2_POINT(GS_DRAW_CENTER - GS_FIELD_WIDTH / 2 + SCREEN_CLEAR_STRIP_WIDTH + x, GS_DRAW_CENTER + GS_FIELD_HEIGHT / 2));
    }
    AddGifRegisterWrite(&packet, GS_TEST_1, GS_TEST(0, GS_ATEST_NEVER, 0, 0, 0, 0, 1, GS_ZTEST_GREATER));
    EndGifPacket(&packet);
}

// Sets the display up once at start: resets the GS (interlaced, frame mode: each field shows every
// line of a buffer), sets up a 640x224 double buffer (PAL's 640x256) of 32-bit pixels with a
// 32-bit z buffer tested GREATER, prepares the three black screen-clear packets, creates the
// vertical-blank and GS FINISH semaphores and hooks their interrupt handlers, initializes the mesh
// queue and resets the display buffers.
// GS memory, in 8 KB pages: the two frame buffers at pages 0 and 70 (PAL 0 and 80), the z buffer
// at page 140 (PAL 160) up to 210 (PAL 240); the level's images from page 240 (block 0x1E00,
// texture_upload.cpp) to the end, and the masked-image uploads from page 160 (block 0x1400) up to
// the images, over the z buffer's pages.
void InitDisplay(void)
{
    Rgba4 black;
    Rgba4 color;

    ResetGs(GS_RESET_FULL, 1, DISPLAY_VIDEO_MODE, 1);
    FillDisplayDoubleBuffer((DisplayDoubleBuffer*)g_displayRegisters, 0, GS_FIELD_WIDTH, GS_FIELD_HEIGHT, 3, 0x30, 0);
    // Both display buffers show circuit 2 only, with the fixed alpha 0x80 that applies when
    // ApplyFieldDisplayOffset turns circuit 1 on (PMODE's ALP is its second byte)
    u8* pmode = (u8*)g_displayRegisters;
    s32 end = (s32)g_displayRegisters + sizeof(g_displayRegisters);
    do {
        *(s32*)pmode &= ~GS_PMODE_EN1;
        pmode[1] = 0x80;
        *(s32*)pmode |= GS_PMODE_MMOD;
        pmode += sizeof(DisplayRegs);
    } while ((s32)pmode < end);
    // Three black screen-clear packets, the last with its alpha test on
    black.r = 0;
    black.g = 0;
    black.b = 0;
    black.a = 0x80;
    color = black;
    FillScreenColor(g_frameClearPacket, &color, 0);
    color = black;
    FillScreenColor(g_blackClearPacket, &color, 0);
    color = black;
    FillScreenColor(g_depthClearPacket, &color, 1);
    // The vertical blank and the GS's FINISH signal wake the waits of this file
    g_vblankSemaphore = CreateLockSemaphore(0, 1);
    g_gsFinishSemaphore = CreateLockSemaphore(0, 1);
    AddInterruptHandler(INTC_CAUSE_VBLANK_START, (void (*)(void))HandleVblankStart, 0);
    EnableInterruptCause(INTC_CAUSE_VBLANK_START);
    AddInterruptHandler(INTC_CAUSE_GS, (void (*)(void))HandleGsFinish, 0);
    EnableInterruptCause(INTC_CAUSE_GS);
    InitMeshQueue();
    ResetDisplayBuffers();
}

// Draws a DMA chain into both frame buffers: for each, sends its drawing register packet and then the
// chain, and waits on the GIF channel at the end.
void SendPacketToBothBuffers(void* chain)
{
    s32 i = 0;
    SyncDataCache(0);
    do {
        void* drawEnv;
        if (((i + g_displayFrameCounter) & 1) != 0) {
            drawEnv = g_drawRegistersTag0;
        } else {
            drawEnv = g_drawRegistersTag1;
        }
        SendDrawRegisterWrites(drawEnv);
        i++;
        StartDmaChain(g_gifChannel, chain);
    } while (i < 2);
    WaitDmaChannel(g_gifChannel, 0, 0);
}

// Clears both frame buffers to black: a DMA chain that refers to the screen-clear packet
// g_blackClearPacket, sent to both buffers (ResetDisplayBuffers calls it).
void SendDisplayResetPacket(void)
{
    DmaChainBlock writer;
    DmaChainBlock chain;

    InitPacketBuffer((PacketWriter*)&writer);
    UsePacketBufferMemory((PacketWriter*)&writer, 2, &chain);
    AddDmaRefTag((PacketWriter*)&writer, SCREEN_CLEAR_PACKET_QWORDS, g_blackClearPacket);
    AddDmaEndTag((PacketWriter*)&writer);
    DetachPacketBuffer((PacketWriter*)&writer, NULL, NULL);
    SendPacketToBothBuffers(&chain);
}

// Fades the screen to black over the given seconds, one step a field (DISPLAY_FIELD_RATE fields a
// second): each step draws a black sprite over the screen whose alpha grows with the square of the
// step's fraction (up to 255), waits for the GS and flips the display; it blocks until done. Turns
// the field correction off first.
void FadeScreenToBlack(f32 seconds)
{
    FadePacket packet;
    s32 i = 0;
    s32 steps;

    InitGifPacket(&packet);
    steps = (s32)(seconds * DISPLAY_FIELD_RATE);
    SignalDisplaySync();
    g_fieldOffsetMode = DISPLAY_FIELD_MODE_OFF;
    // Each step draws a black sprite over the screen, more opaque each time, and shows it
    if (steps > 0) {
        do {
            f32 fraction = ((f32)i + 1.0f) / (f32)steps;
            f32 scaled = fraction * 255.0f;
            s32 alpha = (s32)(fraction * scaled);
            i++;
            UsePacketBufferMemory(&packet, 0x40, &packet.value);
            BeginDmaTag(&packet);
            // The sprite is taller than the screen, so it covers it whole
            WriteColoredSpritePacket(0, 0, 0, alpha, 0.0f, 0.0f, SCREEN_WIDTH, SCREEN_HEIGHT, &packet);
            BeginGifTag(&packet, 0, 1, GIF_REG_AD);
            AddGifRegisterWrite(&packet, GS_FINISH, 0);
            EndGifPacket(&packet);
            AddDmaEndTag(&packet);
            DetachPacketBuffer(&packet, NULL, NULL);
            SendGsPacketAndWait(g_gifChannel, &packet.value);
            FlipDisplayFrame();
        } while (i < steps);
    }
}
