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
#include "dma_chain_block.h"
#include "functions/game_progress.h"
#include "functions/pooled_object.h"

struct GsOffset;
struct GsDBuff;

extern u8 g_screenClearPacketC[];
extern DmaChannel* g_gifChannel;
extern u8 g_screenClearPacketA[];
extern u8 g_screenClearPacketB[];

void SendDisplayResetPacket(void);
void SignalDisplaySync(void);
extern "C" void ResetGs(s16 mode, s16 interlace, s16 videoMode, s16 fieldMode);
extern "C" void SetFieldDrawOffset(GsOffset* self, s16 centreX, s16 centreY, s16 oddField);
extern "C" void SyncDataCache(s32 mode);
extern "C" s32 SwapDoubleBuffer(void* self, s32 field);
void SendGsPacketAndWait(DmaChannel* channel, void* chain);
extern "C" void SetUpDoubleBuffer(GsDBuff* self, s16 psm, s16 w, s16 h, s16 ztest, s16 zpsm, s16 clear);
void FillScreenColor(u8* buffer, Rgba4* color, s32 alphaTest);
void AddInterruptHandler(s32 cause, void (*fn)(void), s32 next);
void ResetDisplayBuffers(void);
s32 HandleVblankStart(s32 cause);
s32 HandleGsFinish(s32 cause);
extern "C" s32 SendDrawEnvironment(void* self);
extern "C" void StartDmaChain(DmaChannel* ch, void* tadr);
extern "C" s32 WaitDmaChannel(DmaChannel* ch, s32 mode, s32 timeout);
s32 WaitGsPaths(s32 a0, s32 a1);
void FlipDisplayFrame(void);
extern "C" s32 GetGsInterruptMask(void);
extern "C" s32 SwapGsInterruptMask(s32 mask);
extern "C" s32 AwaitSemaphore(s32 sema);
extern "C" void PostSemaphoreFromInterrupt(s32 sema);
extern "C" void WriteDisplayRegisters(void* self);

// The file's .data, in retail's order (0x262480 to 0x2626D0): the word HandleVblankStart reads,
// the display's two records (0x28 bytes each, read by ApplyFieldDisplayOffset; retail puts them on 16
// after the 4-byte g_displayFieldCountdown) and its two pairs of packets, the frame counter and modes. Then
// its .bss (0x2BE460 to 0x2BE478), the statics the display code shares with HandleVblankStart and
// HandleGsFinish.
s32 g_displayFieldReload = 0xF;
s32 g_displayFieldCountdown = 0;
u8 g_displayRegisters[0x50] __attribute__((aligned(16))) = { 0 };
u8 g_drawEnvPacket0[16] = { 0 };
u8 g_fieldOffsetPacket0[16] = { 0 };
u8 g_drawEnvBlockEven[208] = { 0 };
u8 g_drawEnvPacket1[16] = { 0 };
u8 g_fieldOffsetPacket1[16] = { 0 };
u8 g_drawEnvBlockOdd[208] = { 0 };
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

// Used when the field being shown is not the one the draw field parity expects: writes to the GS
// display registers a display rectangle one line shorter and shifted by one line (the display
// position for one parity, the frame buffer offset for the other) and enables the first read
// circuit, so interlaced output stays aligned. Otherwise it just rewrites PMODE unchanged.
void ApplyFieldDisplayOffset(void)
{
    s32 buffer = g_displayFrameCounter & 1;
    s32 field = g_displayFieldParity;
    GsPmode pm = ((DisplayRegs*)&g_displayRegisters)[buffer].pmode;

    if (field != (s32)((((GsPrivRegs*)0x12000000)->csr >> 13) & 1)) {
        GsDisplay display = ((DisplayRegs*)&g_displayRegisters)[buffer].display;
        GsDispFb fb = ((DisplayRegs*)&g_displayRegisters)[buffer].dispfb;
        display.dh = display.dh - 1;
        if (field != 0) {
            display.dy = display.dy + 1;
        } else {
            fb.dby = fb.dby + 1;
        }
        ((GsPrivRegs*)0x12000000)->display2 = display;
        ((GsPrivRegs*)0x12000000)->dispfb2 = fb;
        pm.en1 = 1;
    }
    ((GsPrivRegs*)0x12000000)->pmode = pm;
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
    case 1:
        if (g_displayFlipBusy == 0) {
            g_displayFieldCountdown = g_displayFieldReload;
            ApplyFieldDisplayOffset();
        }
        break;
    // The same, without re-arming the countdown
    case 2:
        if (g_displayFlipBusy == 0) {
            ApplyFieldDisplayOffset();
        }
        break;
    // Flip here: show the next buffer now; ApplyPendingDisplayFlip finishes the flip
    case 3: {
        s32 frame = g_displayFrameCounter + 1;
        g_displayFlipPending = 1;
        g_displayFrameCounter = frame;
        WriteDisplayRegisters(g_displayRegisters + (frame & 1) * 0x28);
        break;
    }
    }
    SyncAndEnableInterrupts();
    return 0;
}

// Sets the vertical-blank wait flag and sleeps on the vertical-blank semaphore until the interrupt
// handler posts it.
void SignalDisplaySync(void)
{
    g_vblankWaiting = 1;
    AwaitSemaphore(g_vblankSemaphore);
}

// Ends a frame: waits for the display sync, picks the next draw field parity (0 for a few frames
// after a reset, then opposite to the GS's current field), sets the field draw offset packet of the
// buffer pair, advances the frame counter and swaps the double buffer, applying the field display
// offset while g_fieldOffsetMode is 1 or 2. Ends by waiting for the GS paths.
void FlipDisplayFrame(void)
{
    g_displayFlipBusy = 1;
    SignalDisplaySync();
    // Choose the field the next frame is drawn for: even for a few frames after a reset, then
    // the one the GS is not showing
    s32 parity = g_drawFieldParity;
    s32 countdown = g_displayFieldCountdown;
    g_displayFieldParity = parity;
    g_displayFlipBusy = 0;
    if (countdown > 0) {
        g_drawFieldParity = 0;
        g_displayFieldCountdown = countdown - 1;
    } else {
        u32 field = (*(u32*)0x12001000 >> 13) & 1;
        g_drawFieldParity = (field == 0);
    }
    // Shift the next buffer's drawing by half a line on an odd field, then show the frame just
    // drawn
    u8* packet;
    if (g_displayFrameCounter & 1) {
        packet = g_fieldOffsetPacket0;
    } else {
        packet = g_fieldOffsetPacket1;
    }
    s16 oddField = *(s16*)&g_drawFieldParity;
    SetFieldDrawOffset((GsOffset*)packet, 0x800, 0x800, oddField);
    SyncDataCache(0);
    g_displayFrameCounter = g_displayFrameCounter + 1;
    SwapDoubleBuffer(g_displayRegisters, g_displayFrameCounter);
    if ((u32)(g_fieldOffsetMode - 1) < 2) {
        ApplyFieldDisplayOffset();
    }
    WaitGsPaths(0, 0);
}

// Applies a display flip that the vertical-blank handler left pending: reads the GS field bit,
// stores the draw-field parity, rebuilds the field draw-offset packet and sends the
// draw-environment packet of the current frame buffer. Also moves display state 3 to 2.
void ApplyPendingDisplayFlip(void)
{
    if (g_fieldOffsetMode == 3) {
        g_fieldOffsetMode = 2;
    }
    if (g_displayFlipPending != 0) {
        // The handler showed the next buffer: set its drawing up for the field the GS is not
        // showing
        u32 field = (*(u32*)0x12001000 >> 13) & 1;
        s32 frame = g_displayFrameCounter;
        g_displayFlipPending = 0;
        g_drawFieldParity = (field == 0);
        u8* packet;
        if (frame & 1) {
            packet = g_fieldOffsetPacket1;
        } else {
            packet = g_fieldOffsetPacket0;
        }
        s16 oddField = *(s16*)&g_drawFieldParity;
        SetFieldDrawOffset((GsOffset*)packet, 0x800, 0x800, oddField);
        SyncDataCache(0);
        u8* drawEnv;
        if (g_displayFrameCounter & 1) {
            drawEnv = g_drawEnvPacket1;
        } else {
            drawEnv = g_drawEnvPacket0;
        }
        SendDrawEnvironment(drawEnv);
    }
}

// Sends the display reset packet, waits for the sync, resets the GS, and restarts the frame
// counting: field parity from the GS's current field, countdown and g_fieldOffsetMode cleared, the field
// draw offset set and the double buffer swapped once.
void ResetDisplayBuffers(void)
{
    g_displayFlipBusy = 1;
    SendDisplayResetPacket();
    SignalDisplaySync();
    g_displayFlipBusy = 0;
    ResetGs(0, 1, 2, 1);
    // Count fields again from the one the GS shows now, and show the cleared buffer
    u32 field = (*(u32*)0x12001000 >> 13) & 1;
    s32 frame = g_displayFrameCounter;
    g_fieldOffsetMode = 0;
    g_displayFieldCountdown = 0;
    g_displayFieldParity = field;
    g_drawFieldParity = (field == 0);
    u8* packet;
    if (frame & 1) {
        packet = g_fieldOffsetPacket0;
    } else {
        packet = g_fieldOffsetPacket1;
    }
    s16 oddField = *(s16*)&g_drawFieldParity;
    SetFieldDrawOffset((GsOffset*)packet, 0x800, 0x800, oddField);
    SyncDataCache(0);
    g_displayFrameCounter = g_displayFrameCounter + 1;
    SwapDoubleBuffer(g_displayRegisters, g_displayFrameCounter);
}

// The GS FINISH interrupt handler: when SendGsPacketAndWait is waiting and the CSR shows FINISH,
// clears the wait and posts its semaphore; then ends the handler.
s32 HandleGsFinish(s32 cause)
{
    if (g_gsFinishWaiting != 0 && (*(volatile u64*)0x12001000 & 2)) {
        g_gsFinishWaiting = 0;
        PostSemaphoreFromInterrupt(g_gsFinishSemaphore);
    }
    SyncAndEnableInterrupts();
    return -1;
}

// Starts a DMA chain on the given channel and sleeps on the GS FINISH semaphore; HandleGsFinish
// posts it once the GS reports FINISH (CSR bit 1).
void SendGsPacketAndWait(DmaChannel* channel, void* chain)
{
    g_gsFinishWaiting = 1;
    *(volatile u64*)0x12001000 |= 2;
    s32 mask = GetGsInterruptMask();
    SwapGsInterruptMask(mask & -0x201);
    SyncDataCache(0);
    StartDmaChain(channel, chain);
    AwaitSemaphore(g_gsFinishSemaphore);
}

// Builds a GIF packet in buffer that clears the screen to the colour (r, g, b, a): it writes the
// fill colour, then a column of sprites 32 pixels wide across the 640-pixel width, and finishes
// with a register write. alphaTest picks one of two values of the second register (0x32001 or 0x32000),
// and the alpha's top bit picks the first GIF tag's flags.
void FillScreenColor(u8* buffer, Rgba4* color, s32 alphaTest)
{
    PacketWriter packet;
    s32 x;

    InitGifPacket(&packet);
    UsePacketBufferMemory(&packet, 0x2C, buffer);
    BeginGifTag(&packet, (s8)color->a >= 0 ? 0x46 : 6, 1, 0xE);
    AddGifRegisterWrite(&packet, 1, (u64)color->r | ((u64)color->g << 8) | ((u64)color->b << 16) | ((u64)color->a << 24));
    AddGifRegisterWrite(&packet, 0x47, alphaTest != 0 ? 0x32001 : 0x32000);
    for (x = 0; x < 0x280; x += 0x20) {
        AddGifRegisterWrite(&packet, 5, (u64)((0x6C0 + x) << 4) | ((u64)(0x790 << 4) << 16));
        AddGifRegisterWrite(&packet, 5, (u64)((0x6E0 + x) << 4) | ((u64)(0x870 << 4) << 16));
    }
    AddGifRegisterWrite(&packet, 0x47, 0x70000);
    EndGifPacket(&packet);
}

// Resets the GS and sets up a 640x224 double buffer, prepares three screen-clear packets (black,
// alpha 0x80), creates the vblank and GS-finish semaphores, hooks the interrupt handlers for vblank
// start (cause 2) and GS finish (cause 0), initialises the mesh queue and resets the display
// buffers.
void InitDisplay(void)
{
    Rgba4 black;
    Rgba4 color;

    ResetGs(0, 1, 2, 1);
    u8* registers = g_displayRegisters;
    SetUpDoubleBuffer((GsDBuff*)registers, 0, 0x280, 0xE0, 3, 0x30, 0);
    // Both display buffers show circuit 2 only, with the fixed alpha 0x80 that applies when
    // ApplyFieldDisplayOffset turns circuit 1 on
    u8* display = registers;
    s32 end = (s32)registers + 0x50;
    do {
        *(s32*)display &= -2;
        display[1] = 0x80;
        *(s32*)display |= 0x20;
        display += 0x28;
    } while ((s32)display < end);
    // Three black screen-clear packets, the last with its alpha test on
    black.r = 0;
    black.g = 0;
    black.b = 0;
    black.a = 0x80;
    color = black;
    FillScreenColor(g_screenClearPacketA, &color, 0);
    color = black;
    FillScreenColor(g_screenClearPacketC, &color, 0);
    color = black;
    FillScreenColor(g_screenClearPacketB, &color, 1);
    // The vertical blank and the GS's FINISH signal wake the waits of this file
    g_vblankSemaphore = CreateLockSemaphore(0, 1);
    g_gsFinishSemaphore = CreateLockSemaphore(0, 1);
    AddInterruptHandler(2, (void (*)(void))HandleVblankStart, 0);
    EnableInterruptCause(2);
    AddInterruptHandler(0, (void (*)(void))HandleGsFinish, 0);
    EnableInterruptCause(0);
    InitMeshQueue();
    ResetDisplayBuffers();
}

// Sends the draw-environment packet and then the DMA chain once for each of the two frame buffers,
// waiting on the GIF channel at the end.
void SendPacketToBothBuffers(void* chain)
{
    s32 i = 0;
    SyncDataCache(0);
    do {
        void* drawEnv;
        if (((i + g_displayFrameCounter) & 1) != 0) {
            drawEnv = g_drawEnvPacket0;
        } else {
            drawEnv = g_drawEnvPacket1;
        }
        SendDrawEnvironment(drawEnv);
        i++;
        StartDmaChain(g_gifChannel, chain);
    } while (i < 2);
    WaitDmaChannel(g_gifChannel, 0, 0);
}

// Builds a small packet of one 0x2C-quadword block (g_screenClearPacketC) and sends it to both
// frame buffers.
void SendDisplayResetPacket(void)
{
    DmaChainBlock writer;
    DmaChainBlock chain;

    InitPacketBuffer((PacketWriter*)&writer);
    UsePacketBufferMemory((PacketWriter*)&writer, 2, &chain);
    AddDmaRefTag((PacketWriter*)&writer, 0x2C, g_screenClearPacketC);
    AddDmaEndTag((PacketWriter*)&writer);
    DetachPacketBuffer((PacketWriter*)&writer, 0, 0);
    SendPacketToBothBuffers(&chain);
}

// Fades the screen to black over t seconds (about 60 steps per second) by drawing, in each step, a
// black full-screen sprite whose alpha grows with the square of the step's fraction (up to 255) and
// flipping the display; it blocks until done. Clears the field-offset mode g_fieldOffsetMode first.
void FadeScreenToBlack(f32 seconds)
{
    FadePacket packet;
    s32 i = 0;
    s32 steps;

    InitGifPacket(&packet);
    steps = (s32)(seconds * 59.999996f);
    SignalDisplaySync();
    g_fieldOffsetMode = 0;
    // Each step draws a black sprite over the screen, more opaque each time, and shows it
    if (steps > 0) {
        do {
            f32 fraction = ((f32)i + 1.0f) / (f32)steps;
            f32 scaled = fraction * 255.0f;
            s32 alpha = (s32)(fraction * scaled);
            i++;
            UsePacketBufferMemory(&packet, 0x40, &packet.value);
            BeginDmaTag(&packet);
            WriteColoredSpritePacket(0, 0, 0, alpha, 0.0f, 0.0f, 640.0f, 492.80002f, &packet);
            BeginGifTag(&packet, 0, 1, 0xE);
            AddGifRegisterWrite(&packet, 0x61, 0);
            EndGifPacket(&packet);
            AddDmaEndTag(&packet);
            DetachPacketBuffer(&packet, 0, 0);
            SendGsPacketAndWait(g_gifChannel, &packet.value);
            FlipDisplayFrame();
        } while (i < steps);
    }
}
