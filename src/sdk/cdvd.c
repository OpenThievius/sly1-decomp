/* SPDX-License-Identifier: CC0-1.0 */
/* The CD/DVD library: the remote calls to the IOP's CD/DVD modules (bind, the commands of its two
 * clients, the read and its end callback), the semaphores that keep one command of each kind at a
 * time, the wait on an alarm, and the handler of the interrupt it installs. The drive's own terms
 * name the two kinds of command: N-commands read the disc and end later, S-commands answer at
 * once. */
#include "common.h"
#include "remote_call_client.h"
#include "semaphore_params.h"
#include "read_head_tail.h"
#include "disc_read_mode.h"
#include "disc_sync.h"
#include "command_channel.h"
#include "system.h"
#include "ee_registers.h"
#include "functions/iop_reset.h"

/* The IOP's disc services the clients bind to (the init, the S-commands, the N-commands and the
 * ready wait), and the IOP command whose handler runs the game's disc callback. */
#define DISC_SERVICE_INIT 0x80000592
#define DISC_SERVICE_S_COMMANDS 0x80000593
#define DISC_SERVICE_N_COMMANDS 0x80000595
#define DISC_SERVICE_READY 0x8000059A
#define DISC_CALLBACK_COMMAND 0x80000012

/* The busy-wait between two tries at binding a service. */
#define DISC_BIND_RETRY_SPINS 0x100000
/* Busy-waits between two tries at binding a service. */
static inline void SpinBeforeRebind(void)
{
    s32 i;

    for (i = DISC_BIND_RETRY_SPINS; i != -1; i--) {
    }
}

/* The ticks between two polls of a pending command (one second). */
#define DISC_POLL_TICKS 60
/* g_discCommandResult: a read is running, a stop is running, and the end status that wakes
 * neither the command's waiter nor the callback's. */
#define DISC_RESULT_READ 1
#define DISC_RESULT_STOP 8
#define DISC_RESULT_QUIET_END 11

/* The mode of WaitDiscReady that fails with -1 instead of DISC_NOT_READY. */
#define DISC_READY_MODE_NONBLOCKING 8

/* The remote call numbers of the N-commands' service: start a read, tell whether the drive is
 * ready. */
#define DISC_N_CALL_READ 1
#define DISC_N_CALL_READY 0xE
/* The remote call numbers of the S-commands' service: the disc's type, the last error, the tray,
 * stop the read, the kind of medium to read. */
#define DISC_S_CALL_DISC_TYPE 3
#define DISC_S_CALL_ERROR 4
#define DISC_S_CALL_TRAY 5
#define DISC_S_CALL_STOP 0x16
#define DISC_S_CALL_MEDIA_MODE 0x22
/* The command numbers BeginDiscNCommand and BeginDiscSCommand record for each function (the
 * "cur_cmd" of their messages). */
#define DISC_N_COMMAND_READY 2
#define DISC_N_COMMAND_READ 4
#define DISC_S_COMMAND_DISC_TYPE 1
#define DISC_S_COMMAND_ERROR 3
#define DISC_S_COMMAND_TRAY 0x1A
#define DISC_S_COMMAND_STOP 0x1E
#define DISC_S_COMMAND_MEDIA_MODE 0x22

/* InitDiscLibrary's modes: set the library up, set it up without checking the disc, close it. */
#define DISC_INIT_MODE_INIT 0
#define DISC_INIT_MODE_NO_CHECK 1
#define DISC_INIT_MODE_EXIT 5
/* Its reply's status words (any other has the modules' versions checked), and its answer when one
 * of the IOP's modules is older than version 2. */
#define DISC_INIT_STATUS_PLAIN 0xFF
#define DISC_INIT_STATUS_MESSAGES 0xFE
#define DISC_INIT_OLD_MODULE 2

/* g_discReadFlags: skip the drive's ready check, skip writing the buffer back from the cache. */
#define DISC_READ_FLAG_NO_READY_CHECK 1
#define DISC_READ_FLAG_NO_WRITEBACK 2

/* The read mode's sector patterns and their sector sizes. */
#define DISC_PATTERN_2048 0
#define DISC_PATTERN_2328 1
#define DISC_PATTERN_2340 2
#define DISC_SECTOR_SHIFT_2048 11
#define DISC_SECTOR_SIZE_2328 0x918
#define DISC_SECTOR_SIZE_2340 0x924

/* A read's request. */
typedef struct ReadRequest {
    s32 lsn;            /* the first sector */
    s32 sectors;        /* how many */
    void* buffer;
    u8 tries;           /* the read mode's three bytes (DiscReadMode) */
    u8 speed;
    u8 pattern;
    u8* headTail;       /* where the IOP puts the read's unaligned ends (ReadHeadTail) */
    u32* position;      /* where it keeps how far the read has got */
} ReadRequest;

#include "functions/formatted_output.h"
#include "functions/remote_call.h"
#include "functions/command_channel.h"
#include "functions/cdvd.h"
#include "kernel_calls.h"

/* The words the end callback writes in the interrupt (whether a command is busy, its status) are
 * volatile. */
char g_discLibraryIdentification[16] = "PsIIlibcdvd 2420";
s32 g_discMessagesEnabled = 0;
s32 g_discCallbackPending = 0;
u32 g_discSLastCommand = 0;
u32 g_discNLastCommand = 0;
s32 g_discCallbackSemaphore = -1;
s32 g_discCallbackSuppressed = 0;
s32 g_discNSemaphore = -1;
s32 g_discSSemaphore = -1;
volatile s32 g_discNCommandBusy = 0;
volatile u32 g_discReadFlags = 0;
s32 g_discNBindState = -1;
s32 g_discCallbackHandlerState = -1;
s32 g_discUnusedBindState = -1;
s32 g_discReadyBindState = -1;
s32 g_discSBindState = -1;
s32 g_discInitBindState = -1;
u32 g_discInitCount = 0;
volatile s32 g_discCommandResult = 0;
volatile s32 g_discLastCommandResult = 0;
u8 g_discNReceiveBuffer[128] __attribute__((aligned(64))) = { 0 };
u8 g_discReadRequest[0x1000] __attribute__((aligned(64))) = { 0 };
u8 g_discReadHeadTail[192] __attribute__((aligned(64))) = { 0 };
u32 g_discReadPosition[4] __attribute__((aligned(64))) = { 0 };
RemoteCallClient g_discNClient = { NULL };
u8 g_discReceiveBuffer[1088] __attribute__((aligned(64))) = { 0 };
u32 g_discSendBuffer[258] __attribute__((aligned(64))) = { 0 };
RemoteCallClient g_discSClient = { NULL };

static s32 g_discCallbackEnabled;
static void (*g_discCallback)(s32);
static s32 g_discCallbackArguments[2];  /* the callback's argument, in the first word */
static s32 g_discThreadId;
static u8 g_discThreadStatus[528];
static RemoteCallClient g_discInitClient;
static RemoteCallClient g_discReadyClient;
static s32 g_discInitModeBuffer[4] __attribute__((aligned(64)));
/* What WaitDiscReady sends: its one word. */
static s32 g_discReadyModeBuffer[12];

/* The alarm handler of WaitDiscTicks: posts the waiter's semaphore. */
void WakeDiscWaiter(s32 id, u16 time, s32 sema)
{
    PostSemaphoreFromInterrupt(sema);
    SyncAndEnableInterrupts();
}

/* Sleeps the calling thread for a number of ticks (1/60 s, as ScheduleAlarm counts them), on a
 * semaphore that an alarm posts (WakeDiscWaiter). */
void WaitDiscTicks(u16 ticks)
{
    SemaphoreParams param;
    s32 sema;

    param.maxCount = 1;
    param.initCount = 0;
    param.option = 0;
    sema = NewSemaphore(&param);
    ScheduleAlarm(ticks, WakeDiscWaiter, sema);
    AwaitSemaphore(sema);
    FreeSemaphore(sema);
}

/* The end of a command, run in the interrupt with the status it ended with: releases the command's
 * semaphore, and the callback's when one is set. */
void EndDiscCommand(volatile s32* code)
{
    g_discCommandResult = *code;
    g_discLastCommandResult = g_discCommandResult;
    if (g_discCommandResult == DISC_RESULT_QUIET_END) {
        g_discCommandResult = 0;
        g_discNCommandBusy = 0;
    } else {
        PostSemaphoreFromInterrupt(*(volatile s32*)&g_discNSemaphore);
        if (g_discCallbackPending && g_discCallbackEnabled) {
            PostSemaphoreFromInterrupt(*(volatile s32*)&g_discCallbackSemaphore);
        } else {
            g_discNCommandBusy = 0;
        }
        g_discCommandResult = 0;
    }
}

/* The read's end callback, run in the interrupt: the IOP cannot DMA the unaligned head and tail of
 * a read, so it leaves up to two pieces of 0x40 bytes in uncached memory; this copies each to where
 * it belongs and then ends the command. */
void CopyDiscReadEnds(ReadHeadTail* reply)
{
    ReadHeadTail* uncached = (ReadHeadTail*)((u32)reply | EE_UNCACHED);
    s32 i;

    if (uncached->headSize > 0) {
        u8* dst = uncached->headDst;
        for (i = 0; i < uncached->headSize; i++) {
            dst[i] = uncached->head[i];
        }
    }
    if (uncached->tailSize > 0) {
        u8* dst = uncached->tailDst;
        for (i = 0; i < uncached->tailSize; i++) {
            dst[i] = uncached->tail[i];
        }
    }
    EndDiscCommand(&g_discCommandResult);
}

/* Creates the semaphores of the two clients' commands and of the callback, once. */
void CreateDiscSemaphores(void)
{
    SemaphoreParams param;

    if (*(volatile s32*)&g_discNSemaphore == -1 || *(volatile s32*)&g_discSSemaphore == -1) {
        param.option = 0;
        param.initCount = 1;
        param.maxCount = 1;
        *(volatile s32*)&g_discNSemaphore = NewSemaphore(&param);
        *(volatile s32*)&g_discSSemaphore = NewSemaphore(&param);
        param.initCount = 0;
        *(volatile s32*)&g_discCallbackSemaphore = NewSemaphore(&param);
        g_discNCommandBusy = 0;
    }
}

/* Closes the library down: when a callback is pending, marks the result -1 and wakes its waiter,
 * then frees the three semaphores and, with interrupts off, removes the handler of the callback
 * command. */
void DeleteDiscSemaphores(void)
{
    if (g_discCallbackPending) {
        g_discCommandResult = -1;
        PostSemaphore(*(volatile s32*)&g_discCallbackSemaphore);
    }
    FreeSemaphore(g_discNSemaphore);
    FreeSemaphore(g_discSSemaphore);
    FreeSemaphore(g_discCallbackSemaphore);
    DisableInterrupts();
    ClearCommandHandler(DISC_CALLBACK_COMMAND);
    EnableInterrupts();
}

/* The handler of the callback command, run in the interrupt: calls the game's disc callback with
 * its stored argument, unless there is none or the library is being set up. */
void RunDiscCallback(CommandPacket* packet, struct CommandChannel* channel)
{
    if (g_discCallback && !g_discCallbackSuppressed) {
        g_discCallback(g_discCallbackArguments[0]);
    }
}

/* Installs RunDiscCallback as the handler of the callback command (with interrupts off and the
 * callback suppressed meanwhile); always returns 1. */
s32 InstallDiscCallbackHandler(void)
{
    g_discCallbackSuppressed = 1;
    DisableInterrupts();
    SetCommandHandler(DISC_CALLBACK_COMMAND, RunDiscCallback, NULL);
    EnableInterrupts();
    g_discCallbackSuppressed = 0;
    g_discCallbackHandlerState = 1;
    return 1;
}

/* Unused messages of the callback and the file search. */
const char g_discCallbackReportFormat[] = "sceCdCbfunc= %d sceCdCbfunc_num= %d\n";
const char g_discSearchBindErrorText[] = "Libcdvd bind err CdSearchFile\n";
const char g_discSearchCallFormat[] = "ee call cmd search %s\n";
const char g_discSearchNameFormat[] = "search name %s\n";
const char g_discSearchSizeFormat[] = "search size %d\n";
const char g_discSearchLocationFormat[] = "search loc lbn %d\n";

/* Takes the N-commands' semaphore for a command and binds their client the first time. Returns 0
 * when another command holds the semaphore or still runs. */
s32 BeginDiscNCommand(s32 command)
{
    /* Fail at once when another command holds the client */
    CreateDiscSemaphores();
    if (*(volatile s32*)&g_discNSemaphore != TrySemaphore(*(volatile s32*)&g_discNSemaphore)) {
        if (g_discMessagesEnabled > 0) {
            PrintBuffered("Ncmd fail sema cur_cmd:%d keep_cmd:%d\n", command, g_discNLastCommand);
        }
        return 0;
    }
    g_discNLastCommand = command;
    /* Give the semaphore back while the previous command still runs */
    QueryThreadStatus(g_discThreadId, g_discThreadStatus);
    if (SyncDiscNCommand(DISC_SYNC_POLL)) {
        PostSemaphore(*(volatile s32*)&g_discNSemaphore);
        return 0;
    }
    /* Bind the client to its IOP service once, spinning until the server answers */
    InitRemoteCalls(0);
    if (g_discNBindState < 0) {
        while (1) {
            if (BindRemoteService(&g_discNClient, DISC_SERVICE_N_COMMANDS, REMOTE_CALL_WAIT) < 0) {
                if (g_discMessagesEnabled > 0) {
                    PrintBuffered("Libcdvd bind err N CMD\n");
                }
                SpinBeforeRebind();
                continue;
            }
            if (g_discNClient.server != 0) {
                break;
            }
            SpinBeforeRebind();
        }
        g_discNBindState = 0;
    }
    return 1;
}

/* Tells, without waiting, whether the drive is ready (DISC_READY or DISC_NOT_READY); 0 when the
 * client is busy or the call fails. */
s32 PollDiscReady(void)
{
    u32 recv;

    if (BeginDiscNCommand(DISC_N_COMMAND_READY) == 0) {
        return 0;
    }
    recv = (u32)g_discNReceiveBuffer;
    if (CallRemoteService(&g_discNClient, DISC_N_CALL_READY, REMOTE_CALL_WAIT, NULL, 0, (void*)recv, 4, NULL, NULL) < 0) {
        PostSemaphore(g_discNSemaphore);
        return 0;
    }
    recv = *(u32*)(recv | EE_UNCACHED);
    PostSemaphore(g_discNSemaphore);
    return recv;
}

/* Waits for the running N-command to end (DISC_SYNC_WAIT) or returns whether one is still running
 * (DISC_SYNC_POLL). */
s32 SyncDiscNCommand(s32 mode)
{
    if (mode == DISC_SYNC_WAIT) {
        if (g_discMessagesEnabled > 0) {
            PrintBuffered("N cmd wait\n");
        }
        while (g_discNCommandBusy != 0 || IsRemoteCallPending(&g_discNClient)) {
            WaitDiscTicks(DISC_POLL_TICKS);
        }
        return 0;
    }
    if (g_discNCommandBusy != 0 || IsRemoteCallPending(&g_discNClient)) {
        return 1;
    }
    return 0;
}

/* The same for the S-commands. */
s32 SyncDiscSCommand(s32 mode)
{
    if (mode == DISC_SYNC_WAIT) {
        if (g_discMessagesEnabled > 0) {
            PrintBuffered("S cmd wait\n");
        }
        while (IsRemoteCallPending(&g_discSClient)) {
            WaitDiscTicks(DISC_POLL_TICKS);
        }
        return 0;
    }
    return IsRemoteCallPending(&g_discSClient);
}

/* Takes the S-commands' semaphore for a command and binds their client the first time, as
 * BeginDiscNCommand does for the N-commands. */
s32 BeginDiscSCommand(s32 command)
{
    /* Fail at once when another command holds the client */
    CreateDiscSemaphores();
    if (*(volatile s32*)&g_discSSemaphore != TrySemaphore(*(volatile s32*)&g_discSSemaphore)) {
        if (g_discMessagesEnabled > 0) {
            PrintBuffered("Scmd fail sema cur_cmd:%d keep_cmd:%d\n", command, g_discSLastCommand);
        }
        return 0;
    }
    g_discSLastCommand = command;
    /* Give the semaphore back while the previous command still runs */
    QueryThreadStatus(g_discThreadId, g_discThreadStatus);
    if (SyncDiscSCommand(DISC_SYNC_POLL)) {
        PostSemaphore(*(volatile s32*)&g_discSSemaphore);
        return 0;
    }
    /* Bind the client to its IOP service once, spinning until the server answers */
    InitRemoteCalls(0);
    if (g_discSBindState < 0) {
        while (1) {
            if (BindRemoteService(&g_discSClient, DISC_SERVICE_S_COMMANDS, REMOTE_CALL_WAIT) < 0) {
                if (g_discMessagesEnabled > 0) {
                    PrintBuffered("Libcdvd bind err S cmd\n");
                }
                SpinBeforeRebind();
                continue;
            }
            if (g_discSClient.server != 0) {
                break;
            }
            SpinBeforeRebind();
        }
        g_discSBindState = 0;
    }
    return 1;
}

/* Sends the IOP's disc service the mode, then sets the library's semaphores and callback handler
 * up, or takes them down for DISC_INIT_MODE_EXIT. Returns 1, 0 when an S-command still runs or the
 * call fails, or DISC_INIT_OLD_MODULE. */
s32 InitDiscLibrary(s32 mode)
{
    s32 bindResult;
    s32 result;
    s32 status;
    s32 firstVersion;
    s32 secondVersion;
    u32 reply;

    if (SyncDiscSCommand(DISC_SYNC_POLL) != 0) {
        return 0;
    }
    /* Mark every client unbound, so each binds again on its next command */
    InitRemoteCalls(0);
    g_discThreadId = GetCurrentThreadId();
    *(volatile s32*)&g_discCallbackSuppressed = 1;
    g_discUnusedBindState = -1;
    g_discNBindState = -1;
    g_discSBindState = -1;
    g_discReadyBindState = -1;
    g_discInitBindState = -1;
    g_discCallbackHandlerState = -1;
    g_discReadFlags = 0;
    g_discInitCount++;
    /* Bind the init client and send it the mode, spinning until the server answers */
    while (1) {
        bindResult = BindRemoteService(&g_discInitClient, DISC_SERVICE_INIT, REMOTE_CALL_WAIT);
        if (bindResult < 0) {
            if (g_discMessagesEnabled > 0) {
                PrintBuffered("Libcdvd bind err %d CD_Init %d\n", bindResult, g_discInitCount);
            }
            SpinBeforeRebind();
            continue;
        }
        if (g_discInitClient.server != 0) {
            g_discInitModeBuffer[0] = mode;
            g_discInitBindState = 0;
            WriteBackDataCacheRange(g_discInitModeBuffer, 4);
            reply = (u32)g_discReceiveBuffer;
            if (CallRemoteService(&g_discInitClient, 0, REMOTE_CALL_WAIT, g_discInitModeBuffer, 4, (void*)reply, 0x10, NULL,
                                  NULL) < 0) {
                *(volatile s32*)&g_discCallbackSuppressed = 0;
                return 0;
            }
            break;
        }
        SpinBeforeRebind();
    }
    /* The reply: the versions of two of the IOP's modules (the major part in the second byte) and
     * the status */
    firstVersion = *(s32*)((reply + 4) | EE_UNCACHED);
    secondVersion = *(s32*)((reply + 8) | EE_UNCACHED);
    status = *(s32*)((reply + 12) | EE_UNCACHED);
    result = 1;
    if (status != DISC_INIT_STATUS_PLAIN) {
        if (status == DISC_INIT_STATUS_MESSAGES) {
            g_discMessagesEnabled = 1;
        } else if (firstVersion / 256 < 2 || secondVersion / 256 < 2) {
            result = DISC_INIT_OLD_MODULE;
        }
    }
    *(volatile s32*)&g_discCallbackSuppressed = 0;
    /* DISC_INIT_MODE_EXIT tears the library down; every other mode sets it up */
    switch (mode) {
    case DISC_INIT_MODE_EXIT:
        if (g_discMessagesEnabled > 0) {
            PrintBuffered("Libcdvd Exit\n");
        }
        DeleteDiscSemaphores();
        *(volatile s32*)&g_discNSemaphore = -1;
        *(volatile s32*)&g_discSSemaphore = -1;
        *(volatile s32*)&g_discCallbackSemaphore = -1;
        break;
    case DISC_INIT_MODE_INIT:
    case DISC_INIT_MODE_NO_CHECK:
    default:
        CreateDiscSemaphores();
        InstallDiscCallbackHandler();
        break;
    }
    return result;
}

/* Asks the IOP whether the drive can take a command, waiting until it can when mode is 0. Returns
 * its answer, DISC_READY or DISC_NOT_READY; when the client is busy or the call fails,
 * DISC_NOT_READY, or -1 for DISC_READY_MODE_NONBLOCKING. */
s32 WaitDiscReady(s32 mode)
{
    s32 recv;
    s32 reply;

    if (g_discMessagesEnabled > 0) {
        PrintBuffered("DiskReady 0\n");
    }
    /* Fail with "not ready" when the second client is taken or still busy */
    CreateDiscSemaphores();
    if (*(volatile s32*)&g_discSSemaphore != TrySemaphore(*(volatile s32*)&g_discSSemaphore)) {
        return DISC_NOT_READY;
    }
    if (SyncDiscSCommand(DISC_SYNC_POLL)) {
        PostSemaphore(*(volatile s32*)&g_discSSemaphore);
        return mode != DISC_READY_MODE_NONBLOCKING ? DISC_NOT_READY : -1;
    }
    /* Bind the ready service once */
    InitRemoteCalls(0);
    if (g_discReadyBindState < 0) {
        do {
            if (BindRemoteService(&g_discReadyClient, DISC_SERVICE_READY, REMOTE_CALL_WAIT) < 0) {
                if (g_discMessagesEnabled > 0) {
                    PrintBuffered("Libcdvd bind err CdDiskReady\n");
                }
                SpinBeforeRebind();
                continue;
            }
            if (g_discReadyClient.server != 0) {
                g_discReadyBindState = 0;
                break;
            }
            SpinBeforeRebind();
        } while (1);
    }
    /* Send the mode and return the drive's answer */
    g_discReadyModeBuffer[0] = mode;
    WriteBackDataCacheRange(g_discReadyModeBuffer, 4);
    recv = (s32)g_discReceiveBuffer;
    if (CallRemoteService(&g_discReadyClient, 0, REMOTE_CALL_WAIT, g_discReadyModeBuffer, 4, (void*)recv, 4, NULL, NULL) < 0) {
        PostSemaphore(*(volatile s32*)&g_discSSemaphore);
        return mode != DISC_READY_MODE_NONBLOCKING ? DISC_NOT_READY : -1;
    }
    if (g_discMessagesEnabled > 0) {
        PrintBuffered("DiskReady ended\n");
    }
    reply = *(s32*)((u32)recv | EE_UNCACHED);
    PostSemaphore(g_discSSemaphore);
    return reply;
}

/* Tells the drive which kind of medium to read (DISC_MEDIA_DVD). Returns the drive's answer, 0 when
 * the client is busy or the call fails. */
u32 SetDiscMediaMode(u32 media)
{
    u32* send = g_discSendBuffer;
    u32 recv;
    s32 callResult;

    if (BeginDiscSCommand(DISC_S_COMMAND_MEDIA_MODE) != 0) {
        g_discSendBuffer[0] = media;
    } else {
        return 0;
    }
    WriteBackDataCacheRange(send, 4);
    recv = (u32)g_discReceiveBuffer;
    callResult = CallRemoteService(&g_discSClient, DISC_S_CALL_MEDIA_MODE, REMOTE_CALL_WAIT, send, 4, g_discReceiveBuffer, 4,
                                   NULL, NULL);
    if (callResult < 0) {
        PostSemaphore(g_discSSemaphore);
        return 0;
    }
    recv = *(u32*)(recv | EE_UNCACHED);
    PostSemaphore(g_discSSemaphore);
    return recv;
}

/* How far the running read has got, as the IOP reports it; 0 when none runs. */
s32 GetDiscReadPosition(void)
{
    if (g_discCommandResult == DISC_RESULT_READ) {
        return *(u32*)((u32)g_discReadPosition | EE_UNCACHED);
    }
    return 0;
}

/* Starts a read of sectors into a buffer. Returns 1, or 0 when the drive is not ready or still
 * busy. CopyDiscReadEnds runs when it ends. */
s32 ReadDiscSectors(s32 lsn, s32 sectors, void* buffer, const DiscReadMode* mode)
{
    ReadRequest* request = (ReadRequest*)g_discReadRequest;
    s32 size;

    /* Unless the flag skips the check, refuse while the drive is not ready */
    if (!(g_discReadFlags & DISC_READ_FLAG_NO_READY_CHECK)) {
        if (PollDiscReady() == DISC_NOT_READY) {
            return 0;
        }
    }
    if (BeginDiscNCommand(DISC_N_COMMAND_READ) == 0) {
        return 0;
    }
    /* Fill the request; the buffer's size follows the sector pattern */
    request->lsn = lsn;
    request->sectors = sectors;
    request->buffer = buffer;
    request->tries = mode->tries;
    request->speed = mode->speed;
    request->pattern = mode->pattern;
    request->headTail = g_discReadHeadTail;
    request->position = g_discReadPosition;
    switch (mode->pattern) {
    case DISC_PATTERN_2328:
        size = sectors * DISC_SECTOR_SIZE_2328;
        break;
    case DISC_PATTERN_2048:
        size = sectors << DISC_SECTOR_SHIFT_2048;
        break;
    case DISC_PATTERN_2340:
        size = sectors * DISC_SECTOR_SIZE_2340;
        break;
    default:
        size = sectors << DISC_SECTOR_SHIFT_2048;
        break;
    }
    /* Write everything the IOP reads or fills back from the cache, then start the read with the
     * tail copy as its end callback */
    g_discReadPosition[0] = 0;
    if (!(g_discReadFlags & DISC_READ_FLAG_NO_WRITEBACK)) {
        WriteBackDataCacheRange(buffer, size);
    }
    WriteBackDataCacheRange(g_discReadHeadTail, sizeof(ReadHeadTail));
    WriteBackDataCacheRange(request, sizeof(ReadRequest));
    WriteBackDataCacheRange(g_discReadPosition, 4);
    if (g_discMessagesEnabled > 0) {
        PrintBuffered("call cdread cmd\n");
    }
    g_discCommandResult = DISC_RESULT_READ;
    g_discNCommandBusy = 1;
    if (CallRemoteService(&g_discNClient, DISC_N_CALL_READ, REMOTE_CALL_NO_WAIT, request, sizeof(ReadRequest), NULL, 0,
                          (void (*)(void*))CopyDiscReadEnds, g_discReadHeadTail) < 0) {
        g_discCommandResult = 0;
        g_discNCommandBusy = 0;
        PostSemaphore(*(volatile s32*)&g_discNSemaphore);
        return 0;
    }
    if (g_discMessagesEnabled > 0) {
        PrintBuffered("cdread end\n");
    }
    return 1;
}

/* The type of the disc in the drive (DISC_TYPE_PS2_DVD for the game's), 0 when there is none, the
 * client is busy or the call fails. */
s32 GetDiscType(void)
{
    u32 base;
    s32 reply;

    if (!BeginDiscSCommand(DISC_S_COMMAND_DISC_TYPE)) {
        return 0;
    }
    base = (u32)g_discReceiveBuffer;
    if (CallRemoteService(&g_discSClient, DISC_S_CALL_DISC_TYPE, REMOTE_CALL_WAIT, NULL, 0, (void*)base, 4, NULL, NULL) < 0) {
        PostSemaphore(g_discSSemaphore);
        return 0;
    }
    reply = *(s32*)(base | EE_UNCACHED);
    PostSemaphore(g_discSSemaphore);
    return reply;
}

/* The error of the last command, 0 for none; -1 when the client is busy or the call fails. */
s32 GetDiscError(void)
{
    u32 base;
    s32 reply;

    if (!BeginDiscSCommand(DISC_S_COMMAND_ERROR)) {
        return -1;
    }
    base = (u32)g_discReceiveBuffer;
    if (CallRemoteService(&g_discSClient, DISC_S_CALL_ERROR, REMOTE_CALL_WAIT, NULL, 0, (void*)base, 4, NULL, NULL) < 0) {
        PostSemaphore(g_discSSemaphore);
        return -1;
    }
    reply = *(s32*)(base | EE_UNCACHED);
    PostSemaphore(g_discSSemaphore);
    return reply;
}

/* Stops the read in progress. Returns the drive's answer, 0 when the client is busy or the call
 * fails. */
s32 StopDiscRead(void)
{
    s32 reply;

    if (BeginDiscSCommand(DISC_S_COMMAND_STOP) == 0) {
        return 0;
    }
    g_discCommandResult = DISC_RESULT_STOP;
    if (CallRemoteService(&g_discSClient, DISC_S_CALL_STOP, REMOTE_CALL_WAIT, NULL, 0, g_discReceiveBuffer, 4, NULL, NULL) < 0) {
        PostSemaphore(*(volatile s32*)&g_discSSemaphore);
        g_discCommandResult = 0;
        return 0;
    }
    g_discCommandResult = 0;
    reply = *(s32*)((u32)g_discReceiveBuffer | EE_UNCACHED);
    PostSemaphore(*(volatile s32*)&g_discSSemaphore);
    return reply;
}

/* Sends the drive a tray request (DISC_TRAY_CHECK) and stores in *opened, unless it is null, whether
 * the tray has been opened since the last request. Returns the drive's answer, -1 when the client
 * is busy or the call fails. */
s32 RequestDiscTray(s32 request, s32* opened)
{
    s32 base;
    s32 callResult;
    u32* send = g_discSendBuffer;

    if (BeginDiscSCommand(DISC_S_COMMAND_TRAY) != 0) {
        g_discSendBuffer[0] = request;
    } else {
        return -1;
    }
    WriteBackDataCacheRange(send, 4);
    base = (s32)g_discReceiveBuffer;
    callResult = CallRemoteService(&g_discSClient, DISC_S_CALL_TRAY, REMOTE_CALL_WAIT, send, 4, (void*)base, 8, NULL, NULL);
    if (callResult < 0) {
        PostSemaphore(*(volatile s32*)&g_discSSemaphore);
        return -1;
    }
    if (opened) {
        *opened = *(s32*)((u32)(base + 4) | EE_UNCACHED);
    }
    base = *(s32*)((u32)base | EE_UNCACHED);
    PostSemaphore(*(volatile s32*)&g_discSSemaphore);
    return base;
}
