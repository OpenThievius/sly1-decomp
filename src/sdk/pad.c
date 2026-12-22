/* SPDX-License-Identifier: CC0-1.0 */
/* The pad library: opens the slots of the two pad ports, reads what the IOP's pad module reports of
 * their controllers and sends the module requests. */
#include "common.h"
#include "remote_call_client.h"
#include "system.h"
#include "pad_library.h"
#include "iop_dma_transfer.h"
#include "functions/iop_reset.h"
#include "functions/text_format.h"
#include "functions/memory_copy.h"
#include "functions/memory_set.h"
#include "functions/pad.h"
#include "functions/remote_call.h"
#include "kernel_calls.h"

/* A slot of a port. */
typedef struct PadSlot {
    u8* buffer;             /* its two frames (PadFrame) */
    u32* dma;               /* its DMA words (PadDmaWord), */
    u32* iopBuffer;         /* where they go in the IOP's memory, */
    s32 dmaId;              /* and their last transfer, 0 for none */
    s32 open;
    s32 unused[2];
} PadSlot;

/* What the IOP's pad module tells of a slot. It writes the two frames of a slot's buffer in turn. */
typedef struct PadFrame {
    u8 report[32];            /* the controller's last report */
    u8 unused0[16];
    u8 actuators[8][4];       /* what each actuator is (PadActuatorInfo) */
    u16 modeIds[4];           /* the ids of the controller's modes */
    s32 count;                /* counts the frames written */
    u8 unused1[4];
    s32 size;                 /* the report's size, in bytes */
    u8 infoLevel;             /* how much of the controller is known (PadInfoLevel) */
    u8 typeByte;              /* its type in the high nibble */
    u8 maskLevel;             /* the same for its report mask */
    u8 unused2;
    u8 modeCount;             /* the entries of modeIds */
    u8 currentMode;           /* the index of the mode the controller is in */
    u8 actuatorCount;         /* the entries of actuators */
    u8 unused3[5];
    u8 state;                 /* a PadSlotState */
    u8 requestState;          /* a PadRequestState */
    u8 valid;                 /* 1 once the controller has replied */
    u8 unused4[6];
    u8 maskByte0;             /* the report mask, least significant byte first */
    u8 maskByte1;
    u8 maskByte2;
    u8 maskByte3;
} PadFrame;
typedef char check_PadFrame[sizeof(PadFrame) == 0x80 ? 1 : -1];

/* How much the pad module has learned of a controller. */
enum PadInfoLevel {
    PAD_INFO_LEVEL_TYPE = 1,  /* only its type: its modes are 0 */
    PAD_INFO_LEVEL_FULL = 2,  /* and more: its modes and actuators too */
};

/* The commands of the IOP's pad module. */
enum PadModuleCommand {
    PAD_COMMAND_OPEN = 1,           /* opens a port's slot on a frame buffer */
    PAD_COMMAND_SET_MODE = 6,       /* puts the controller in a mode */
    PAD_COMMAND_SET_ACTUATORS = 8,  /* tells the controller which bytes drive its actuators */
    PAD_COMMAND_SET_MASK = 10,      /* tells the controller which bytes to report */
    PAD_COMMAND_RESET = 0x10,       /* closes everything */
    PAD_COMMAND_VERSION = 0x12,     /* returns the module's version */
};

/* The remote services of the pad module, and the major version the library needs. */
#define PAD_SERVICE_COMMANDS 0x80000100
#define PAD_SERVICE_SECOND 0x80000101
#define PAD_MODULE_MAJOR_VERSION 4

/* The size of a request, which the reply overwrites. */
#define PAD_REQUEST_SIZE 128
/* The remote call every request goes through. */
#define PAD_CALL_REQUEST 1
/* PadFrame::typeByte while the type is not known. */
#define PAD_TYPE_BYTE_UNKNOWN 0xF3
/* A DualShock 2's report mask, a bit for each byte it can report: the two button bytes, the four of the
 * sticks and the twelve pressures; and the mask of its twelve pressures, as it is requested. */
#define PAD_REPORT_MASK_FULL 0x3FFFF
#define PAD_REPORT_MASK_PRESSURES 0xFFF
/* The offset within a line of the EE's data cache. */
#define DATA_CACHE_LINE_MASK 0x3F

/* A request to the pad module. The ones below share its first three fields. */
typedef struct PadRequest {
    s32 command;
    s32 port;
    s32 slot;
    s32 result;
    u8* buffer;     /* the slot's frames, to open it with */
    u32* iopBuffer; /* where to send the slot's DMA words, in the reply */
} PadRequest;

/* PAD_COMMAND_SET_ACTUATORS. */
typedef struct PadActuatorMapRequest {
    s32 command;
    s32 port;
    s32 slot;
    u8 bytes[PAD_ACTUATOR_BYTES]; /* the actuator each vibration byte drives */
    s32 result;
} PadActuatorMapRequest;

/* PAD_COMMAND_SET_MODE. */
typedef struct PadModeRequest {
    s32 command;
    s32 port;
    s32 slot;
    s32 mode;
    s32 lock;
    s32 result;
} PadModeRequest;

/* PAD_COMMAND_SET_MASK. */
typedef struct PadMaskRequest {
    s32 command;
    s32 port;
    s32 slot;
    s32 mask;
    s32 result;
} PadMaskRequest;

/* The ports, and the slots of each (a multitap has four). */
#define PAD_PORT_COUNT 2
#define PAD_SLOT_COUNT 4

/* The words of a slot's DMA buffer, which are sent to the IOP whole. */
enum PadDmaWord {
    PAD_DMA_COUNT = 0,      /* counts the transfers */
    PAD_DMA_KIND = 1,       /* what the words carry: PAD_DMA_KIND_ACTUATORS */
    PAD_DMA_SIZE = 2,       /* how many bytes of it */
    PAD_DMA_DATA = 3,       /* the bytes */
    PAD_DMA_WORDS = 8,
};
#define PAD_DMA_KIND_ACTUATORS 1

char g_padLibraryVersion[16] = "PsIIlibpad  2410";
s32 g_padLibraryInitialized = 0;
s32 g_padDiagnosticsEnabled = 1;

static RemoteCallClient g_padClients[2] __attribute__((aligned(64)));
static PadSlot g_padSlots[PAD_PORT_COUNT][PAD_SLOT_COUNT];
static u32 g_padDmaBuffers[PAD_PORT_COUNT][PAD_SLOT_COUNT][PAD_DMA_WORDS] __attribute__((aligned(64)));
static u8 g_padRequest[PAD_REQUEST_SIZE] __attribute__((aligned(64)));

/* The busy-wait between two tries at binding a pad service. */
#define PAD_BIND_RETRY_SPIN 0x10000

/* Sends the pad module the request, which its reply overwrites; whether it went through. */
static inline s32 SendPadRequest(void* request)
{
    return CallRemoteService(g_padClients, PAD_CALL_REQUEST, REMOTE_CALL_WAIT, request, PAD_REQUEST_SIZE, request,
                             PAD_REQUEST_SIZE, NULL, NULL) >= 0;
}

/* Sends a slot's DMA words to the IOP, unless its last transfer is still running. */
s32 SendPadDma(s32 port, s32 slot)
{
    IopDmaTransfer transfers[16];
    u32* dma = g_padSlots[port][slot].dma;
    u32* dst;
    s32 id;
    u32 count;

    if (g_padSlots[port][slot].dmaId != 0 && GetIopDmaStatus(g_padSlots[port][slot].dmaId) >= 0) {
        if (g_padDiagnosticsEnabled != 0) {
            PrintFormatted("libpad: sceSifSetDma faild\n");
        }
        return 0;
    }
    /* The two halves of the IOP's buffer take turns. */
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
        if (g_padDiagnosticsEnabled != 0) {
            PrintFormatted("libpad: sceSifSetDma faild\n");
        }
        return 0;
    }
    g_padSlots[port][slot].dmaId = id;
    return 1;
}

/* Unused. */
const char g_padDmaInvalidMessage[] = "libpad: tPadDma Structure Invalid\n";

/* Connects to the IOP's pad module, checks its version and resets it. */
s32 InitPadLibrary(s32 mode)
{
    s32 spin;
    s32 version;
    s32 major;

    g_padLibraryInitialized = 1;
    for (;;) {
        BindRemoteService(&g_padClients[0], PAD_SERVICE_COMMANDS, REMOTE_CALL_WAIT);
        if (g_padClients[0].server != 0) {
            break;
        }
        for (spin = PAD_BIND_RETRY_SPIN; spin != -1; spin--) {
        }
    }
    for (;;) {
        BindRemoteService(&g_padClients[1], PAD_SERVICE_SECOND, REMOTE_CALL_WAIT);
        if (g_padClients[1].server != 0) {
            break;
        }
        for (spin = PAD_BIND_RETRY_SPIN; spin != -1; spin--) {
        }
    }
    version = GetPadModuleVersion();
    major = version >> 8;
    if (major != PAD_MODULE_MAJOR_VERSION) {
        if (g_padDiagnosticsEnabled != 0) {
            PrintFormatted("libpad: Module version mismatch ");
            PrintFormatted("[libpad.a = %d.%d, padman.irx = %d.%d]\n", PAD_MODULE_MAJOR_VERSION, 0, major,
                           version & 0xFF);
        }
        return 0;
    }
    return ResetPadModule(mode);
}

/* Closes every slot and resets the pad module. */
s32 ResetPadModule(s32 mode)
{
    s32 i;

    for (i = 0; i < PAD_SLOT_COUNT; i++) {
        g_padSlots[0][i].open = 0;
        g_padSlots[0][i].unused[1] = 0;
        g_padSlots[0][i].unused[0] = 0;
        g_padSlots[1][i].open = 0;
        g_padSlots[1][i].unused[1] = 0;
        g_padSlots[1][i].unused[0] = 0;
    }
    ((PadRequest*)g_padRequest)->command = PAD_COMMAND_RESET;
    ((PadRequest*)g_padRequest)->buffer = NULL;
    if (!SendPadRequest(g_padRequest)) {
        return 0;
    }
    return ((PadRequest*)g_padRequest)->result;
}

/* Opens a port's slot, with a 64-byte aligned buffer for its two frames. */
s32 OpenPadPort(s32 port, s32 slot, u8* buffer)
{
    PadRequest* request;
    PadFrame* frame;
    u32* dma;
    s32 i;

    if ((u32)buffer & DATA_CACHE_LINE_MASK) {
        if (g_padDiagnosticsEnabled != 0) {
            PrintFormatted("libpad: buffer addr is not 64 byte align. %08x\n", buffer);
        }
        return 0;
    }
    if (g_padSlots[port][slot].open == 1) {
        if (g_padDiagnosticsEnabled != 0) {
            PrintFormatted("libpad: pad port is already open [%d][%d]\n", port, slot);
        }
        return 0;
    }
    /* Until the module writes the frames: a request running and no report. */
    frame = (PadFrame*)buffer;
    for (i = 0; i < 2; i++) {
        frame->count = 0;
        frame->state = PAD_SLOT_STATE_EXECCMD;
        frame->requestState = PAD_REQUEST_BUSY;
        frame->unused2 = 0;
        FillMemory(frame, 0xFF, sizeof(frame->report));
        frame->size = 0;
        frame++;
    }
    request = (PadRequest*)g_padRequest;
    request->command = PAD_COMMAND_OPEN;
    request->port = port;
    request->slot = slot;
    request->buffer = buffer;
    if (!SendPadRequest(request)) {
        return 0;
    }
    dma = g_padDmaBuffers[port][slot];
    g_padSlots[port][slot].open = 1;
    g_padSlots[port][slot].iopBuffer = request->iopBuffer;
    g_padSlots[port][slot].buffer = buffer;
    g_padSlots[port][slot].dma = dma;
    dma[PAD_DMA_COUNT] = 0;
    g_padSlots[port][slot].dmaId = 0;
    return request->result;
}

/* Returns the frame of a slot that the module wrote last. */
PadFrame* GetNewerPadFrame(s32 port, s32 slot)
{
    PadFrame* frames = (PadFrame*)g_padSlots[port][slot].buffer;
    s32 newer;

    RefreshPadFrames(frames, frames + 2);
    newer = frames[0].count < frames[1].count;
    return &frames[newer];
}

/* Copies the last report of a slot's controller into dst and returns its size. */
s32 ReadPadReport(s32 port, s32 slot, u8* dst)
{
    PadFrame* frame;

    if (g_padSlots[port][slot].open == 0) {
        return 0;
    }
    frame = GetNewerPadFrame(port, slot);
    CopyBytes(dst, frame, frame->size);
    return frame->size;
}

/* Returns a slot's state (PadSlotState). */
s32 GetPadSlotState(s32 port, s32 slot)
{
    PadFrame* frame;

    if (g_padSlots[port][slot].open == 0) {
        return PAD_SLOT_STATE_CLOSED;
    }
    frame = GetNewerPadFrame(port, slot);
    if (frame->state == PAD_SLOT_STATE_STABLE) {
        if (frame->requestState == PAD_REQUEST_BUSY) {
            return PAD_SLOT_STATE_EXECCMD;
        }
    }
    return frame->state;
}

/* Sets the state of a slot's last request (PadRequestState). */
s32 SetPadRequestState(s32 port, s32 slot, s32 result)
{
    if (g_padSlots[port][slot].open == 0) {
        return 0;
    }
    GetNewerPadFrame(port, slot)->requestState = result;
    return 1;
}

/* Returns the state of a slot's last request (PadRequestState). */
s32 GetPadRequestState(s32 port, s32 slot)
{
    if (g_padSlots[port][slot].open == 0) {
        return 0;
    }
    return GetNewerPadFrame(port, slot)->requestState;
}

/* Tells of an actuator of a slot's controller what kind asks (PadActuatorInfo), or with index -1 how many
 * it has; 0 for what is not known. */
s32 GetPadActuatorInfo(s32 port, s32 slot, s32 index, s32 kind)
{
    PadFrame* frame;
    s32 count;

    if (g_padSlots[port][slot].open == 0) {
        return 0;
    }
    frame = GetNewerPadFrame(port, slot);
    if (frame->valid != 1) {
        return 0;
    }
    if (frame->infoLevel < PAD_INFO_LEVEL_FULL) {
        return 0;
    }
    count = frame->actuatorCount;
    if (index >= count) {
        return 0;
    }
    if (index == -1) {
        return count;
    }
    switch (kind) {
    case PAD_ACTUATOR_FUNCTION:
        return frame->actuators[index][0];
    case PAD_ACTUATOR_SUBFUNCTION:
        return frame->actuators[index][1];
    case PAD_ACTUATOR_DATA_SIZE:
        return frame->actuators[index][2];
    case PAD_ACTUATOR_CURRENT:
        return frame->actuators[index][3];
    }
    return 0;
}

/* Tells of the type and modes of a slot's controller what kind asks (PadModeInfo); 0 for what is not
 * known, or while a request runs. */
s32 GetPadModeInfo(s32 port, s32 slot, s32 kind, s32 index)
{
    PadFrame* frame;

    if (g_padSlots[port][slot].open == 0) {
        return 0;
    }
    frame = GetNewerPadFrame(port, slot);
    if (frame->valid != 1) {
        return 0;
    }
    if (frame->requestState == PAD_REQUEST_BUSY) {
        return 0;
    }
    switch (kind) {
    case PAD_MODE_INFO_TYPE:
        if (frame->typeByte == PAD_TYPE_BYTE_UNKNOWN) {
            return 0;
        }
        return frame->typeByte >> 4;
    case PAD_MODE_INFO_CURRENT_ID:
        if (frame->infoLevel == PAD_INFO_LEVEL_TYPE) {
            return 0;
        }
        return frame->modeIds[frame->currentMode];
    case PAD_MODE_INFO_CURRENT_INDEX:
        if (frame->infoLevel == PAD_INFO_LEVEL_TYPE) {
            return 0;
        }
        return frame->currentMode;
    case PAD_MODE_INFO_ID_AT_INDEX:
        if (frame->infoLevel == PAD_INFO_LEVEL_TYPE) {
            return 0;
        }
        if (index == -1) {
            return frame->modeCount;
        }
        if (index < frame->modeCount) {
            return frame->modeIds[index];
        }
        return 0;
    }
    return 0;
}

/* Asks for a mode (PadMainMode) of a slot's controller. Returns 1 when the request is on its way, as do
 * the other requests below. */
s32 RequestPadMode(s32 port, s32 slot, s32 mode, s32 lock)
{
    PadModeRequest* request = (PadModeRequest*)g_padRequest;
    s32 result;

    request->mode = mode;
    request->lock = lock;
    request->command = PAD_COMMAND_SET_MODE;
    request->port = port;
    request->slot = slot;
    if (!SendPadRequest(request)) {
        return 0;
    }
    result = request->result;
    if (result == 1) {
        SetPadRequestState(port, slot, PAD_REQUEST_BUSY);
        result = request->result;
    }
    return result;
}

/* Sends the bytes that drive the actuators of a slot's controller. */
s32 SetPadActuatorBytes(s32 port, s32 slot, u8* src)
{
    u32* dma;
    u8* bytes;
    s32 i;
    s32 ok;

    if (GetNewerPadFrame(port, slot)->valid != 1) {
        return 0;
    }
    dma = g_padSlots[port][slot].dma;
    bytes = (u8*)(dma + PAD_DMA_DATA);
    for (i = 0; i < PAD_ACTUATOR_BYTES; i++) {
        bytes[i] = src[i];
    }
    ok = 1;
    dma[PAD_DMA_KIND] = PAD_DMA_KIND_ACTUATORS;
    dma[PAD_DMA_SIZE] = PAD_ACTUATOR_BYTES;
    if (SendPadDma(port, slot) != 1) {
        ok = 0;
    }
    return ok;
}

/* Asks for the vibration bytes to drive the given actuators of a slot's controller. */
s32 RequestPadActuatorMap(s32 port, s32 slot, u8* src)
{
    PadActuatorMapRequest* request = (PadActuatorMapRequest*)g_padRequest;
    s32 i;

    request->command = PAD_COMMAND_SET_ACTUATORS;
    request->port = port;
    request->slot = slot;
    for (i = 0; i < PAD_ACTUATOR_BYTES; i++) {
        request->bytes[i] = src[i];
    }
    if (!SendPadRequest(request)) {
        return 0;
    }
    if (request->result == 1) {
        SetPadRequestState(port, slot, PAD_REQUEST_BUSY);
    }
    return request->result;
}

/* Returns which bytes a slot's controller can report, or 0 while that is not known. */
s32 GetPadReportMask(s32 port, s32 slot)
{
    PadFrame* frame;

    if (g_padSlots[port][slot].open == 0) {
        return 0;
    }
    frame = GetNewerPadFrame(port, slot);
    if (frame->valid != 1) {
        return 0;
    }
    if (frame->infoLevel < PAD_INFO_LEVEL_FULL) {
        return 0;
    }
    if (frame->maskLevel < PAD_INFO_LEVEL_FULL) {
        return 0;
    }
    return frame->maskByte0 + ((u64)frame->maskByte1 << 8) + ((u64)frame->maskByte2 << 16)
           + ((u64)frame->maskByte3 << 24);
}

/* Asks for the bytes of a mask in the reports of a slot's controller. */
s32 RequestPadReportMask(s32 port, s32 slot, s32 mask)
{
    PadMaskRequest* request = (PadMaskRequest*)g_padRequest;
    s32 result;

    request->mask = mask;
    request->command = PAD_COMMAND_SET_MASK;
    request->port = port;
    request->slot = slot;
    if (!SendPadRequest(request)) {
        return 0;
    }
    result = request->result;
    if (result == 1) {
        SetPadRequestState(port, slot, PAD_REQUEST_BUSY);
        result = request->result;
    }
    return result;
}

/* Whether a slot's controller has pressure-sensitive buttons. */
s32 SupportsPadPressure(s32 port, s32 slot)
{
    if (g_padSlots[port][slot].open == 0) {
        return 0;
    }
    return GetPadReportMask(port, slot) == PAD_REPORT_MASK_FULL;
}

/* Asks for the buttons' pressures in the reports of a slot's controller. */
s32 RequestPadPressure(s32 port, s32 slot)
{
    if (g_padSlots[port][slot].open == 0) {
        return 0;
    }
    return RequestPadReportMask(port, slot, PAD_REPORT_MASK_PRESSURES);
}

/* Returns the pad module's version, the major one in the second byte. */
s32 GetPadModuleVersion(void)
{
    PadRequest* request = (PadRequest*)g_padRequest;

    request->command = PAD_COMMAND_VERSION;
    if (!SendPadRequest(request)) {
        return 0;
    }
    return request->result;
}

/* The address bits of a data cache line's tag. */
#define DATA_CACHE_TAG_ADDRESS 0xFFFFF000
/* The size of one way of the data cache: 64 sets of 64-byte lines. */
#define DATA_CACHE_WAY_SIZE 0x1000

/* Writes back and invalidates the lines of the data cache, in both its ways, whose address is in
 * [start, end]. */
void WriteBackDataCacheRangeByTag(u32 start, u32 end)
{
    s32 set;

    for (set = 0; set < DATA_CACHE_WAY_SIZE; set += DATA_CACHE_LINE_MASK + 1) {
        u32 line;

        LoadDataCacheTag(set, 0);
        line = (ReadCop0TagLo() & DATA_CACHE_TAG_ADDRESS) + set;
        if (line >= start && line <= end) {
            WriteBackInvalidateDataCacheIndex(set, 0);
        }
        LoadDataCacheTag(set, 1);
        line = (ReadCop0TagLo() & DATA_CACHE_TAG_ADDRESS) + set;
        if (line >= start && line <= end) {
            WriteBackInvalidateDataCacheIndex(set, 1);
        }
        Sync();
    }
}

/* Writes back and invalidates the data cache over a range that the IOP's DMA reads or writes. */
void RefreshPadFrames(void* start, void* end)
{
    u32 enabled = ReadCop0Status();

    enabled &= COP0_STATUS_EIE;
    if (enabled) {
        DisableInterrupts();
    }
    WriteBackDataCacheRangeByTag((u32)start & ~DATA_CACHE_LINE_MASK, (u32)end & ~DATA_CACHE_LINE_MASK);
    if (enabled) {
        EnableInterrupts();
    }
}

/* The names of a slot's states and of a request's (PadSlotState, PadRequestState); unused. */
const char* g_padSlotStateNames[] = { "DISCONNECT", "", "FINDCTP1", "", "", "EXECCMD", "STABLE", "ERROR" };
const char* g_padRequestStateNames[] = { "COMPLETE", "FAILED", "BUSY" };
