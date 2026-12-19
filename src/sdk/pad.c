/* SPDX-License-Identifier: CC0-1.0 */
/* The pad library: the remote calls to the IOP's pad module (bind, version, setup, opening a
 * port's slot and the commands on it), the readers of the two frames each open slot's buffer
 * holds, and their data cache write-back (assembly). Its data: the library's identification
 * string, the two tables of state names, the two clients, the slots' state, each slot's DMA
 * words and the request buffer. C, built by the cc1 of 2.9-ee-991111 (config/cflags.tsv,
 * docs/TOOLCHAIN.md). */
#include "common.h"
#include "remote_call_client.h"
#include "system.h"
#include "pad_library.h"
#include "iop_dma_transfer.h"
#include "functions/iop_reset.h"

/* A port's slot: the buffer of its two frames, its DMA words and the IOP's address they are
 * sent to (iopBuffer, from the open request's reply), whether it is open. */
typedef struct PadSlot {
    u8* buffer;
    u32* dma;
    u32* iopBuffer;
    s32 dmaId;
    s32 open;
    s32 reservedAfterOpen[2]; /* cleared by ResetPadModule; nothing reads them */
} PadSlot;

/* One of the two frames of a slot's buffer, 0x80 bytes, which the IOP's pad module writes: the
 * controller's report, what it told of itself when identified (its actuators, its modes, its
 * button mask), the slot's state and its last request's. */
typedef struct PadFrame {
    u8 report[32];          /* the controller's report (ReadPadFrame copies it out) */
    u8 reservedAfterReport[0x10];
    u8 actuators[8][4];       /* four bytes for each actuator (pad_input.cpp's PadActuatorInfo) */
    u16 modeIds[4];           /* the ids of the controller's modes */
    s32 count;                /* bumped each time the module rewrites the frame */
    u8 reservedAfterCount[4];
    s32 size;                 /* the report's size, in bytes */
    u8 infoLevel;             /* how much of the controller is known: a PadInfoLevel */
    u8 typeByte;              /* its type in the high nibble (0xF3: none known) */
    u8 maskLevel;             /* PAD_INFO_LEVEL_FULL and more: the button mask is known */
    u8 openCleared;           /* cleared by OpenPadPort before the module writes the frame; never read */
    u8 modeCount;             /* the entries of modeIds */
    u8 currentMode;           /* the index of the mode the controller is in */
    u8 actuatorCount;         /* the entries of actuators */
    u8 reservedAfterModes[5];
    u8 state;                 /* PadSlotState */
    u8 requestState;          /* PadRequestState */
    u8 valid;                 /* 1 once the controller has replied */
    u8 reservedAfterState[6];
    u8 maskByte0;             /* the button mask, least significant byte first */
    u8 maskByte1;
    u8 maskByte2;
    u8 maskByte3;
    u8 reservedAfterMask[3];
} PadFrame;
typedef char check_PadFrame[sizeof(PadFrame) == 0x80 ? 1 : -1];

/* PadFrame::infoLevel and maskLevel: how much the pad module has learned of the controller. */
enum PadInfoLevel {
    PAD_INFO_LEVEL_TYPE = 1,  /* only its type: its modes are 0 */
    PAD_INFO_LEVEL_FULL = 2,  /* and more: its modes and actuators too */
};

/* The commands of the IOP's pad module. */
enum PadModuleCommand {
    PAD_COMMAND_OPEN = 1,           /* opens a port's slot on a frame buffer */
    PAD_COMMAND_SET_MODE = 6,       /* puts the controller in a mode (two words: the mode, its lock) */
    PAD_COMMAND_SET_ACTUATORS = 8,  /* tells the controller which bytes drive its actuators */
    PAD_COMMAND_SET_MASK = 10,      /* sets the controller's button mask */
    PAD_COMMAND_RESET = 0x10,       /* closes everything */
    PAD_COMMAND_VERSION = 0x12,     /* returns the module's version */
};

/* The remote services of the pad module, and the module version (major part) the library needs. */
#define PAD_SERVICE_COMMANDS 0x80000100
#define PAD_SERVICE_SECOND 0x80000101
#define PAD_MODULE_MAJOR_VERSION 4

/* The size of the request buffer each call sends and receives back. */
#define PAD_REQUEST_SIZE 128
/* The remote call number every request goes through; the request's command word says what it is. */
#define PAD_CALL_REQUEST 1
/* The controller type byte for which the library reports no type (it returns 0). */
#define PAD_TYPE_BYTE_UNKNOWN 0xF3
/* The actuator bytes a slot's DMA words carry. */
#define PAD_ACTUATOR_BYTES 6
/* The full button mask: the sixteen buttons and the two analog sticks' clicks [inference], and
 * the mask SendFullPadMask sends. */
#define PAD_MASK_FULL 0x3FFFF
#define PAD_MASK_REQUESTED 0xFFF
/* The EE data cache's lines. */
#define DATA_CACHE_LINE_MASK 0x3F

/* The requests sent to the pad module, each a view of the request buffer. */
typedef struct PadRequest {
    s32 command;
    s32 port;
    s32 slot;
    s32 result;
    u8* buffer;     /* the slot's frame buffer, sent with the open request */
    u32* iopBuffer; /* the IOP's address for it, in the open request's reply */
} PadRequest;

/* The actuator map request: which bytes of the slot's DMA words drive each of the controller's
 * actuators. */
typedef struct PadActuatorMapRequest {
    s32 command;
    s32 port;
    s32 slot;
    u8 bytes[6];
    s32 result;
} PadActuatorMapRequest;

/* The mode request: the mode and its lock. */
typedef struct PadModeRequest {
    s32 command;
    s32 port;
    s32 slot;
    s32 mode;
    s32 lock;
    s32 result;
} PadModeRequest;

/* The mask request: the button mask. */
typedef struct PadMaskRequest {
    s32 command;
    s32 port;
    s32 slot;
    s32 data;
    s32 result;
} PadMaskRequest;

/* Other files' functions. */
#include "functions/text_format.h"
#include "functions/memory_copy.h"
#include "functions/memory_set.h"
#include "functions/pad.h"
#include "functions/remote_call.h"
#include "kernel_calls.h"

char g_padLibraryVersion[16] = "PsIIlibpad  2410";
s32 g_padLibraryInitialized = 0;
s32 g_padDiagnosticsEnabled = 1;

static RemoteCallClient g_padClients[2] __attribute__((aligned(64)));
static PadSlot g_padSlots[2][4];
static u32 g_padDmaBuffers[2][4][8] __attribute__((aligned(64)));
static u8 g_padRequest[128] __attribute__((aligned(64)));

/* The words of a slot's DMA buffer (g_padDmaBuffers), sent to the IOP whole. */
enum PadDmaWord {
    PAD_DMA_COUNT = 0,      /* bumped by each send; its low bit picks the half of the IOP buffer */
    PAD_DMA_KIND = 1,       /* what the words carry: 1, actuator bytes */
    PAD_DMA_SIZE = 2,       /* the bytes they carry */
    PAD_DMA_DATA = 3,       /* the bytes themselves */
    PAD_DMA_WORDS = 8,
};
#define PAD_DMA_KIND_ACTUATORS 1
/* The busy-wait between two tries at binding a pad service. */
#define PAD_BIND_RETRY_SPIN 0x10000

/* Sends a slot's DMA words to the IOP, into the half of its IOP buffer the new count selects,
 * refusing while the slot's previous transfer is still running. */
s32 SendPadDma(s32 port, s32 slot)
{
    IopDmaTransfer transfers[16];
    u32* dma = g_padSlots[port][slot].dma;
    u32* dst;
    s32 id;
    u32 count;

    /* One transfer at a time. */
    if (g_padSlots[port][slot].dmaId != 0 && GetIopDmaStatus(g_padSlots[port][slot].dmaId) >= 0) {
        if (g_padDiagnosticsEnabled != 0)
            PrintFormatted("libpad: sceSifSetDma faild\n");
        return 0;
    }
    /* Bump the count and send to the half of the IOP buffer it selects. */
    count = dma[PAD_DMA_COUNT] + 1;
    dst = g_padSlots[port][slot].iopBuffer + (count & 1) * PAD_DMA_WORDS;
    dma[PAD_DMA_COUNT] = count;
    RefreshPadFrames(dma, dma + PAD_DMA_WORDS);
    transfers[0].dst = (s32)dst;
    transfers[0].src = (s32)dma;
    transfers[0].size = PAD_DMA_WORDS * sizeof(u32);
    transfers[0].mode = 0;
    id = StartIopDma(transfers, 1);
    if (id == 0) {
        if (g_padDiagnosticsEnabled != 0)
            PrintFormatted("libpad: sceSifSetDma faild\n");
        return 0;
    }
    g_padSlots[port][slot].dmaId = id;
    return 1;
}

/* A message no code reads. */
const char g_padDmaInvalidMessage[] = "libpad: tPadDma Structure Invalid\n";

/* Binds the two pad clients to the pad module's services, retrying until bound, checks the
 * module's version and resets it (InitPadSystem calls it at start). */
s32 InitPadLibrary(s32 mode)
{
    s32 spin;
    s32 version;
    s32 major;

    g_padLibraryInitialized = 1;
    /* Bind both services, spinning between tries. */
    for (;;) {
        BindRemoteService(&g_padClients[0], PAD_SERVICE_COMMANDS, 0);
        if (g_padClients[0].server != 0)
            break;
        for (spin = PAD_BIND_RETRY_SPIN; spin != -1; spin--) {
        }
    }
    for (;;) {
        BindRemoteService(&g_padClients[1], PAD_SERVICE_SECOND, 0);
        if (g_padClients[1].server != 0)
            break;
        for (spin = PAD_BIND_RETRY_SPIN; spin != -1; spin--) {
        }
    }
    /* The module must be version 4.x. */
    version = GetPadModuleVersion();
    major = version >> 8;
    if (major != PAD_MODULE_MAJOR_VERSION) {
        if (g_padDiagnosticsEnabled != 0) {
            PrintFormatted("libpad: Module version mismatch ");
            PrintFormatted("[libpad.a = %d.%d, padman.irx = %d.%d]\n", PAD_MODULE_MAJOR_VERSION, 0, major, version & 0xFF);
        }
        return 0;
    }
    return ResetPadModule(mode);
}

/* Marks every slot of both ports closed, then has the module reset and returns its result
 * (InitPadLibrary's last step). */
s32 ResetPadModule(s32 mode)
{
    s32 i;

    for (i = 0; i < 4; i++) {
        g_padSlots[0][i].open = 0;
        g_padSlots[0][i].reservedAfterOpen[1] = 0;
        g_padSlots[0][i].reservedAfterOpen[0] = 0;
        g_padSlots[1][i].open = 0;
        g_padSlots[1][i].reservedAfterOpen[1] = 0;
        g_padSlots[1][i].reservedAfterOpen[0] = 0;
    }
    ((PadRequest*)g_padRequest)->command = PAD_COMMAND_RESET;
    ((PadRequest*)g_padRequest)->buffer = NULL;
    if (CallRemoteService(g_padClients, PAD_CALL_REQUEST, 0, g_padRequest, PAD_REQUEST_SIZE, g_padRequest, PAD_REQUEST_SIZE, NULL, NULL) < 0)
        return 0;
    return ((PadRequest*)g_padRequest)->result;
}

/* Opens a port's slot on a 64-byte aligned buffer of two frames, printing its messages on a bad
 * buffer or a slot already open (InitPadRecord calls it). */
s32 OpenPadPort(s32 port, s32 slot, u8* buffer)
{
    PadRequest* request;
    PadFrame* frame;
    u32* dma;
    s32 i;

    if ((u32)buffer & DATA_CACHE_LINE_MASK) {
        if (g_padDiagnosticsEnabled != 0)
            PrintFormatted("libpad: buffer addr is not 64 byte align. %08x\n", buffer);
        return 0;
    }
    if (g_padSlots[port][slot].open == 1) {
        if (g_padDiagnosticsEnabled != 0)
            PrintFormatted("libpad: pad port is already open [%d][%d]\n", port, slot);
        return 0;
    }
    /* Both frames: no count, a request running, a blank report (all buttons up) of no size. */
    frame = (PadFrame*)buffer;
    for (i = 0; i < 2; i++) {
        frame->count = 0;
        frame->state = PAD_SLOT_STATE_EXECCMD;
        frame->requestState = PAD_REQUEST_BUSY;
        frame->openCleared = 0;
        FillMemory(frame, 0xFF, sizeof(frame->report));
        frame->size = 0;
        frame++;
    }
    /* Ask the module to open the slot, then keep its IOP buffer and the slot's DMA words. */
    request = (PadRequest*)g_padRequest;
    request->command = PAD_COMMAND_OPEN;
    request->port = port;
    request->slot = slot;
    request->buffer = buffer;
    if (CallRemoteService(g_padClients, PAD_CALL_REQUEST, 0, request, PAD_REQUEST_SIZE, request, PAD_REQUEST_SIZE, NULL, NULL) < 0)
        return 0;
    dma = g_padDmaBuffers[port][slot];
    g_padSlots[port][slot].open = 1;
    g_padSlots[port][slot].iopBuffer = request->iopBuffer;
    g_padSlots[port][slot].buffer = buffer;
    g_padSlots[port][slot].dma = dma;
    dma[PAD_DMA_COUNT] = 0;
    g_padSlots[port][slot].dmaId = 0;
    return request->result;
}

/* Refreshes a slot's two frames from memory and returns the one with the higher count, the one
 * the module wrote last. */
PadFrame* GetNewerPadFrame(s32 port, s32 slot)
{
    PadFrame* frames = (PadFrame*)g_padSlots[port][slot].buffer;
    s32 newer;

    RefreshPadFrames(frames, frames + 2);
    newer = frames[0].count < frames[1].count;
    return &frames[newer];
}

/* Copies the controller's latest report of an open slot into dst and returns its size
 * (PollPadInput calls it each frame). */
s32 ReadPadFrame(s32 port, s32 slot, u8* dst)
{
    PadFrame* frame;

    if (g_padSlots[port][slot].open == 0)
        return 0;
    frame = GetNewerPadFrame(port, slot);
    CopyBytes(dst, frame, frame->size);
    return frame->size;
}

/* Returns an open slot's state, a stable slot with a request running counting as running, or
 * PAD_SLOT_STATE_CLOSED (UpdatePadConnection polls it). */
s32 GetPadSlotState(s32 port, s32 slot)
{
    PadFrame* frame;

    if (g_padSlots[port][slot].open == 0)
        return PAD_SLOT_STATE_CLOSED;
    frame = GetNewerPadFrame(port, slot);
    if (frame->state == PAD_SLOT_STATE_STABLE) {
        if (frame->requestState == PAD_REQUEST_BUSY)
            return PAD_SLOT_STATE_EXECCMD;
    }
    return frame->state;
}

/* Stores a PadRequestState as the result of an open slot's last command (busy once a command is
 * sent). */
s32 StorePadCommandResult(s32 port, s32 slot, s32 result)
{
    if (g_padSlots[port][slot].open == 0)
        return 0;
    GetNewerPadFrame(port, slot)->requestState = result;
    return 1;
}

/* Returns the result of an open slot's last command (UpdatePadConnection waits on it). */
s32 ReadPadCommandResult(s32 port, s32 slot)
{
    if (g_padSlots[port][slot].open == 0)
        return 0;
    return GetNewerPadFrame(port, slot)->requestState;
}

/* Tells of an open, identified controller's actuators: with index -1 how many it has, else byte
 * kind-1 (kind 1 to 4, PadActuatorInfo in pad_library.h) of actuator index; 0 for
 * anything unknown (the pad connection code reads them to set up vibration). */
s32 ReadPadActuatorTable(s32 port, s32 slot, s32 index, s32 kind)
{
    PadFrame* frame;
    s32 count;

    if (g_padSlots[port][slot].open == 0)
        return 0;
    frame = GetNewerPadFrame(port, slot);
    if (frame->valid != 1)
        return 0;
    if (frame->infoLevel < PAD_INFO_LEVEL_FULL)
        return 0;
    count = frame->actuatorCount;
    if (index >= count)
        return 0;
    if (index == -1)
        return count;
    switch (kind) {
    case PAD_ACTUATOR_BYTE_0:
        return frame->actuators[index][0];
    case PAD_ACTUATOR_BYTE_1:
        return frame->actuators[index][1];
    case PAD_ACTUATOR_BYTE_2:
        return frame->actuators[index][2];
    case PAD_ACTUATOR_BYTE_3:
        return frame->actuators[index][3];
    }
    return 0;
}

/* Tells of an open controller that has replied and has no request running, by kind (PadInfoKind):
 * 1 its type (0 when unknown), 2 the id of its current mode, 3 that mode's index, 4 the id of
 * mode index (index -1: how many modes); the modes are 0 while only its type is known. The pad
 * connection code reads kinds 1 and 2 to choose its next step. */
s32 ReadPadModeTable(s32 port, s32 slot, s32 kind, s32 index)
{
    PadFrame* frame;

    if (g_padSlots[port][slot].open == 0)
        return 0;
    frame = GetNewerPadFrame(port, slot);
    if (frame->valid != 1)
        return 0;
    if (frame->requestState == PAD_REQUEST_BUSY)
        return 0;
    switch (kind) {
    case PAD_INFO_ID:
        if (frame->typeByte == PAD_TYPE_BYTE_UNKNOWN)
            return 0;
        return frame->typeByte >> 4;
    case PAD_INFO_CURRENT_MODE_ID:
        if (frame->infoLevel == PAD_INFO_LEVEL_TYPE)
            return 0;
        return frame->modeIds[frame->currentMode];
    case PAD_INFO_MODE_INDEX:
        if (frame->infoLevel == PAD_INFO_LEVEL_TYPE)
            return 0;
        return frame->currentMode;
    case PAD_INFO_MODE_ID:
        if (frame->infoLevel == PAD_INFO_LEVEL_TYPE)
            return 0;
        if (index == -1)
            return frame->modeCount;
        if (index < frame->modeCount)
            return frame->modeIds[index];
        return 0;
    }
    return 0;
}

/* Asks the module to put a slot's controller in a mode (mode: a PadMainMode of
 * pad_library.h) and marks the request running when sent (UpdatePadConnection calls it). */
s32 SendPadSetModeCommand(s32 port, s32 slot, s32 mode, s32 lock)
{
    PadModeRequest* request = (PadModeRequest*)g_padRequest;
    s32 result;

    request->mode = mode;
    request->lock = lock;
    request->command = PAD_COMMAND_SET_MODE;
    request->port = port;
    request->slot = slot;
    if (CallRemoteService(g_padClients, PAD_CALL_REQUEST, 0, request, PAD_REQUEST_SIZE, request, PAD_REQUEST_SIZE, NULL, NULL) < 0)
        return 0;
    result = request->result;
    if (result == 1) {
        StorePadCommandResult(port, slot, PAD_REQUEST_BUSY);
        result = request->result;
    }
    return result;
}

/* Sends a slot's controller the six bytes that drive its actuators (the vibration), through the
 * slot's DMA words (UpdatePadPattern and StopPadPatternOutput call it). */
s32 SetPadActuatorBytes(s32 port, s32 slot, u8* src)
{
    u32* dma;
    u8* bytes;
    s32 i;
    s32 ok;

    if (GetNewerPadFrame(port, slot)->valid != 1)
        return 0;
    dma = g_padSlots[port][slot].dma;
    bytes = (u8*)(dma + PAD_DMA_DATA);
    for (i = 0; i < PAD_ACTUATOR_BYTES; i++)
        bytes[i] = src[i];
    ok = 1;
    dma[PAD_DMA_KIND] = PAD_DMA_KIND_ACTUATORS;
    dma[PAD_DMA_SIZE] = PAD_ACTUATOR_BYTES;
    if (SendPadDma(port, slot) != 1)
        ok = 0;
    return ok;
}

/* Tells the module which of the six actuator bytes drives which of a slot's actuators and marks
 * the request running when sent (UpdatePadConnection calls it). */
s32 SendPadActuatorTableCommand(s32 port, s32 slot, u8* src)
{
    PadActuatorMapRequest* request = (PadActuatorMapRequest*)g_padRequest;
    s32 i;

    request->command = PAD_COMMAND_SET_ACTUATORS;
    request->port = port;
    request->slot = slot;
    for (i = 0; i < PAD_ACTUATOR_BYTES; i++)
        request->bytes[i] = src[i];
    if (CallRemoteService(g_padClients, PAD_CALL_REQUEST, 0, request, PAD_REQUEST_SIZE, request, PAD_REQUEST_SIZE, NULL, NULL) < 0)
        return 0;
    if (request->result == 1)
        StorePadCommandResult(port, slot, PAD_REQUEST_BUSY);
    return request->result;
}

/* Returns the button mask of an open, identified controller whose mask is known, else 0
 * (HasFullPadMask compares it with the full mask). */
s32 GetPadButtonMask(s32 port, s32 slot)
{
    PadFrame* frame;

    if (g_padSlots[port][slot].open == 0)
        return 0;
    frame = GetNewerPadFrame(port, slot);
    if (frame->valid != 1)
        return 0;
    if (frame->infoLevel < PAD_INFO_LEVEL_FULL)
        return 0;
    if (frame->maskLevel < PAD_INFO_LEVEL_FULL)
        return 0;
    return frame->maskByte0 + ((u64)frame->maskByte1 << 8) + ((u64)frame->maskByte2 << 16) + ((u64)frame->maskByte3 << 24);
}

/* Asks the module to set a slot's button mask and marks the request running when sent. */
s32 SendPadMaskRequest(s32 port, s32 slot, s32 mask)
{
    PadMaskRequest* request = (PadMaskRequest*)g_padRequest;
    s32 result;

    request->data = mask;
    request->command = PAD_COMMAND_SET_MASK;
    request->port = port;
    request->slot = slot;
    if (CallRemoteService(g_padClients, PAD_CALL_REQUEST, 0, request, PAD_REQUEST_SIZE, request, PAD_REQUEST_SIZE, NULL, NULL) < 0)
        return 0;
    result = request->result;
    if (result == 1) {
        StorePadCommandResult(port, slot, PAD_REQUEST_BUSY);
        result = request->result;
    }
    return result;
}

/* Tells whether an open slot's controller reports the full button mask (UpdatePadConnection
 * calls it). */
s32 HasFullPadMask(s32 port, s32 slot)
{
    if (g_padSlots[port][slot].open == 0)
        return 0;
    return GetPadButtonMask(port, slot) == PAD_MASK_FULL;
}

/* Asks for the button mask 0xFFF on an open slot (UpdatePadConnection calls it). */
s32 SendFullPadMask(s32 port, s32 slot)
{
    if (g_padSlots[port][slot].open == 0)
        return 0;
    return SendPadMaskRequest(port, slot, PAD_MASK_REQUESTED);
}

/* Returns the module's version, major part in the second byte (InitPadLibrary checks it). */
s32 GetPadModuleVersion(void)
{
    PadRequest* request = (PadRequest*)g_padRequest;

    request->command = PAD_COMMAND_VERSION;
    if (CallRemoteService(g_padClients, PAD_CALL_REQUEST, 0, request, PAD_REQUEST_SIZE, request, PAD_REQUEST_SIZE, NULL, NULL) < 0)
        return 0;
    return request->result;
}

/* The physical address bits of a data cache line's tag (COP0 TagLo). */
#define DATA_CACHE_TAG_ADDRESS 0xFFFFF000
/* The size of one way of the data cache: 64 sets of 64-byte lines. */
#define DATA_CACHE_WAY_SIZE 0x1000

/* For every set of the data cache, reads the tag of each of its two ways and, when the line's
 * address (the tag's address bits plus the set's offset) lies in [start, end], writes the line
 * back and invalidates it. */
void WriteBackDataCacheRangeByTag(u32 start, u32 end)
{
    s32 set;

    for (set = 0; set < DATA_CACHE_WAY_SIZE; set += DATA_CACHE_LINE_MASK + 1) {
        u32 line;

        LoadDataCacheTag(set, 0);
        line = (ReadCop0TagLo() & DATA_CACHE_TAG_ADDRESS) + set;
        if (line >= start && line <= end)
            WriteBackInvalidateDataCacheIndex(set, 0);
        LoadDataCacheTag(set, 1);
        line = (ReadCop0TagLo() & DATA_CACHE_TAG_ADDRESS) + set;
        if (line >= start && line <= end)
            WriteBackInvalidateDataCacheIndex(set, 1);
        Sync();
    }
}

/* Writes the data cache back and invalidates it over a range (WriteBackDataCacheRangeByTag), its
 * ends rounded down to whole lines, with interrupts disabled around it when they are enabled, so
 * that the frames the IOP's DMA wrote are read from memory. */
void RefreshPadFrames(void* start, void* end)
{
    u32 enabled = ReadCop0Status();

    enabled &= COP0_STATUS_EIE;
    if (enabled)
        DisableInterrupts();
    WriteBackDataCacheRangeByTag((u32)start & ~DATA_CACHE_LINE_MASK, (u32)end & ~DATA_CACHE_LINE_MASK);
    if (enabled)
        EnableInterrupts();
}

/* The names of a slot's states and of a command's results, which no function of the game
 * reads. */
const char* g_padSlotStateNames[8] = { "DISCONNECT", "", "FINDCTP1", "", "", "EXECCMD", "STABLE", "ERROR" };
const char* g_padResultNames[3] = { "COMPLETE", "FAILED", "BUSY" };
