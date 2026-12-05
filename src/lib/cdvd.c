/* SPDX-License-Identifier: CC0-1.0 */
/* The CD/DVD library, one object in retail from 0x202D08 to the pad library (0x203FD0), as its
 * identification string names it: the remote calls to the IOP's CD/DVD modules (bind, the
 * commands of its two clients, the read and its end callback), the semaphores that keep one
 * command of each kind at a time, the wait on an alarm, and the handler of the interrupt it
 * installs. Its .data begins with the identification string, then the library's state words and
 * the buffers it sends and receives (on 64 bytes); its .bss holds the callback, the thread's
 * status and the other clients. Its .rodata holds the messages of its functions, after those of
 * functions the linker stripped (their remnants are here too). C, built by the cc1 of
 * 2.9-ee-991111 (config/cflags.tsv, docs/TOOLCHAIN.md). Written for this project from retail's
 * code. */
#include "common.h"
#include "remote_call_client.h"
#include "semaphore_params.h"
#include "asm_func.h"
#include "system.h"
#include "ee_registers.h"

/* The IOP's disc services the clients bind to (the init, the second (S) and the first (N)
 * client's commands, and the ready wait), and the IOP command whose handler runs the game's
 * disc callback. */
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

/* The library's result word: a read is running, a stop is running, and the end status that only
 * clears the busy flag [inference: a callback-less end]. */
#define DISC_RESULT_READ 1
#define DISC_RESULT_STOP 8
#define DISC_RESULT_QUIET_END 11

/* The drive's "not ready" answer, and the ready wait's mode that fails with -1 instead. */
#define DISC_NOT_READY 6
#define DISC_READY_MODE_NONBLOCKING 8

/* InitDiscLibrary's mode that closes the library; its reply's status words. */
#define DISC_INIT_MODE_EXIT 5
#define DISC_INIT_STATUS_PLAIN 0xFF
#define DISC_INIT_STATUS_MESSAGES 0xFE

/* g_discReadFlags: skip the drive-state check, skip writing the buffer back from the cache. */
#define DISC_READ_FLAG_NO_STATE_CHECK 1
#define DISC_READ_FLAG_NO_WRITEBACK 2

/* The read mode's sector patterns and their sector sizes. */
#define DISC_PATTERN_2048 0
#define DISC_PATTERN_2328 1
#define DISC_PATTERN_2340 2
#define DISC_SECTOR_SHIFT_2048 11
#define DISC_SECTOR_SIZE_2328 0x918
#define DISC_SECTOR_SIZE_2340 0x924

/* What the read's end callback receives, in uncached memory: two byte counts, where each
 * goes and the bytes. */
typedef struct ReadTail {
    s32 count0;
    s32 count1;
    u8* dst0;
    u8* dst1;
    u8 src0[0x40];
    u8 src1[0x40];
} ReadTail;

/* A read's request: where and how many sectors, the buffer, the read mode's three bytes, and
 * where the IOP puts the tail and the result. */
typedef struct ReadRequest {
    s32 lsn;
    s32 sectors;
    void* buffer;
    u8 tries;
    u8 speed;
    u8 pattern;
    u8 pad0F;
    u8* tail;
    u32* result;
} ReadRequest;

/* The read mode: tries, speed and the sector pattern (2048, 2328 or 2340 bytes). */
typedef struct ReadMode {
    u8 tries;
    u8 speed;
    u8 pattern;
} ReadMode;

struct CommandPacket;
struct CommandChannel;
typedef void (*CommandHandler)(struct CommandPacket* packet, struct CommandChannel* channel);

s32 ScheduleAlarm(u16 ticks, void (*handler)(s32, u16, s32), s32 arg);
s32 GetCurrentThreadId(void);
s32 QueryThreadStatus(s32 thread, void* status);
s32 NewSemaphore(SemaphoreParams* param);
s32 FreeSemaphore(s32 sema);
s32 PostSemaphore(s32 sema);
s32 PostSemaphoreFromInterrupt(s32 sema);
s32 AwaitSemaphore(s32 sema);
s32 TrySemaphore(s32 sema);
void PrintBuffered(const char* fmt, ...);
void InitRemoteCalls(s32 mode);
s32 DisableInterrupts(void);
s32 EnableInterrupts(void);
void SetCommandHandler(s32 cmd, CommandHandler handler, void* arg);
void ClearCommandHandler(s32 cmd);
void WriteBackDataCacheRange(void* start, s32 size);

void WakeDiscWaiter(s32 id, u16 time, s32 sema);
void EndDiscCommand(s32* code);
void CopyDiscReadTail(ReadTail* tail);
void CreateDiscSemaphores(void);
void RunDiscCallback(void);
s32 BeginDiscNCommand(s32 command);
s32 SyncDiscNCommand(s32 mode);
s32 SyncDiscSCommand(s32 mode);
s32 BeginDiscSCommand(s32 command);

/* The .data starts on 64 bytes (0x14 bytes of padding after the DMA library's); the words the
 * end callback writes in the interrupt (whether a command is busy, its status) are volatile. */
char g_discLibraryIdentification[16] __attribute__((aligned(64))) = "PsIIlibcdvd 2420";
s32 g_discMessagesEnabled = 0;
s32 D_00279414 = 0;
u32 g_discSLastCommand = 0;
u32 g_discNLastCommand = 0;
s32 g_discCallbackSemaphore = -1;
s32 g_discCallbackSuppressed = 0;
s32 g_discNSemaphore = -1;
s32 g_discSSemaphore = -1;
volatile s32 g_discNCommandBusy = 0;
volatile u32 g_discReadFlags = 0;
s32 g_discNBindState = -1;
s32 D_0027943C = -1;
s32 D_00279440 = -1;
s32 g_discModeBindState = -1;
s32 g_discSBindState = -1;
s32 D_0027944C = -1;
u32 g_discInitCount = 0;
volatile s32 g_discCommandResult = 0;
volatile s32 g_discLastCommandResult = 0;
u8 g_discNReceiveBuffer[128] __attribute__((aligned(64))) = { 0 };
u8 g_discReadRequest[0x1000] __attribute__((aligned(64))) = { 0 };
u8 g_discReadTail[192] __attribute__((aligned(64))) = { 0 };
u32 g_discReadResult[4] __attribute__((aligned(64))) = { 0 };
RemoteCallClient g_discNClient = { 0 };
u8 g_discReceiveBuffer[1088] __attribute__((aligned(64))) = { 0 };
u32 g_discSendBuffer[0x102] __attribute__((aligned(64))) = { 0 };
RemoteCallClient g_discSClient = { 0 };

static s32 D_0062A7C0;
static void (*g_discCallback)(s32);
/* The callback's argument: 8 bytes in retail, of which only the first word is read. */
static s32 g_discCallbackArguments[2];
static s32 g_discThreadId;
static u8 g_discThreadStatus[0x210];
static RemoteCallClient g_discInitClient;
static RemoteCallClient g_discModeClient;
static s32 g_discInitModeBuffer[4] __attribute__((aligned(64)));
/* What WaitDiscReady sends: its one word, in a buffer that runs to the pad library's .bss. */
static s32 g_discModeBuffer[12];

/* The alarm handler of WaitDiscTicks: posts the waiter's semaphore and ends the handler. */
void WakeDiscWaiter(s32 id, u16 time, s32 sema)
{
    PostSemaphoreFromInterrupt(sema);
    SyncAndEnableInterrupts();
}

/* Sleeps the calling thread for ticks (1/60 s ticks as ScheduleAlarm counts them): makes a one-
 * count semaphore, arms an alarm whose handler (WakeDiscWaiter) posts it, waits on it and frees
 * it. The disc waits poll with it, 60 ticks at a time. */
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

LINKER_REMNANT(func_00202D98);

/* The end of a command: called from the remote call's end callback, in the interrupt, with the
 * status it received. It releases the command's semaphore, and the callback's when one is set;
 * the words it reads and writes are shared with the threads, read and written as volatile. */
void EndDiscCommand(s32* code)
{
    g_discCommandResult = *code;
    g_discLastCommandResult = g_discCommandResult;
    if (g_discCommandResult == DISC_RESULT_QUIET_END) {
        g_discCommandResult = 0;
        g_discNCommandBusy = 0;
    } else {
        PostSemaphoreFromInterrupt(*(volatile s32*)&g_discNSemaphore);
        if (D_00279414 && D_0062A7C0) {
            PostSemaphoreFromInterrupt(*(volatile s32*)&g_discCallbackSemaphore);
        } else {
            g_discNCommandBusy = 0;
        }
        g_discCommandResult = 0;
    }
}

LINKER_REMNANT(func_00202E40);

/* The read's end callback, run from the remote call's completion: the IOP cannot DMA the
 * unaligned head and tail of a read, so it leaves up to two pieces of 0x40 bytes in uncached
 * memory; this copies each (count, destination, bytes) to where it belongs and then ends the
 * command. */
void CopyDiscReadTail(ReadTail* tail)
{
    ReadTail* uncached = (ReadTail*)((u32)tail | EE_UNCACHED);
    s32 i;

    if (uncached->count0 > 0) {
        u8* dst = uncached->dst0;
        for (i = 0; i < uncached->count0; i++) {
            dst[i] = uncached->src0[i];
        }
    }
    if (uncached->count1 > 0) {
        u8* dst = uncached->dst1;
        for (i = 0; i < uncached->count1; i++) {
            dst[i] = uncached->src1[i];
        }
    }
    EndDiscCommand((s32*)&g_discCommandResult);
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
    if (D_00279414) {
        /* A bare do/while(0), allowed for this function alone by the project's decision: retail
         * stores -1 here before loading g_discCallbackSemaphore, and only this keeps the compiler from moving
         * the load first. */
        do { g_discCommandResult = -1; } while (0);
        PostSemaphore(g_discCallbackSemaphore);
    }
    FreeSemaphore(g_discNSemaphore);
    FreeSemaphore(g_discSSemaphore);
    FreeSemaphore(g_discCallbackSemaphore);
    DisableInterrupts();
    ClearCommandHandler(DISC_CALLBACK_COMMAND);
    EnableInterrupts();
}

LINKER_REMNANT(func_00203008);

/* The handler of the callback command, run in the interrupt: calls the game's disc callback with
 *  its stored argument, unless there is none or the library is installing it. */
void RunDiscCallback(void)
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
    SetCommandHandler(DISC_CALLBACK_COMMAND, (CommandHandler)RunDiscCallback, 0);
    EnableInterrupts();
    g_discCallbackSuppressed = 0;
    D_0027943C = 1;
    return 1;
}

LINKER_REMNANT(func_002030B8);

/* The messages of functions the linker stripped, which no code reads. */
const char D_0024F560[] = "sceCdCbfunc= %d sceCdCbfunc_num= %d\n";
const char D_0024F588[] = "Libcdvd bind err CdSearchFile\n";
const char D_0024F5A8[] = "ee call cmd search %s\n";
const char D_0024F5C0[] = "search name %s\n";
const char D_0024F5D0[] = "search size %d\n";
const char D_0024F5E0[] = "search loc lbn %d\n";

/* Takes the semaphore of the first client's commands for `command` and binds the client once,
 * retrying after a busy wait (cc1 pads the one-instruction wait loop with four nops, for the
 * R5900's short-loop erratum). The semaphore word is read as volatile, as the end callback
 * releases it. */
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
    if (SyncDiscNCommand(1)) {
        PostSemaphore(*(volatile s32*)&g_discNSemaphore);
        return 0;
    }
    /* Bind the client to its IOP service once, spinning until the server answers */
    InitRemoteCalls(0);
    if (g_discNBindState < 0) {
        while (1) {
            if (BindRemoteService(&g_discNClient, DISC_SERVICE_N_COMMANDS, 0) < 0) {
                if (g_discMessagesEnabled > 0) {
                    PrintBuffered("Libcdvd bind err N CMD\n");
                }
                SpinBeforeRebind();
                continue;
            }
            if (g_discNClient.server != 0)
                break;
            SpinBeforeRebind();
        }
        g_discNBindState = 0;
    }
    return 1;
}

/* First client command 0xE (no arguments, a 4-byte reply read uncached): the drive state word, 0
 * when the client is busy or the call fails. ReadDiscSectors refuses to start a read when it is
 * 6. */
s32 GetDiscDriveState(void)
{
    u32 recv;

    if (BeginDiscNCommand(2) == 0) {
        return 0;
    }
    recv = (u32)g_discNReceiveBuffer;
    if (CallRemoteService(&g_discNClient, 0xE, 0, 0, 0, (void*)recv, 4, 0, 0) < 0) {
        PostSemaphore(g_discNSemaphore);
        return 0;
    }
    recv = *(u32*)(recv | EE_UNCACHED);
    PostSemaphore(g_discNSemaphore);
    return recv;
}

/* Waits for the first client's command to end (mode 0: polls every 60 ticks) or, in mode 1,
 * returns 1 while one is still running and 0 when it is not. Prints "N cmd wait" when messages
 * are enabled. */
s32 SyncDiscNCommand(s32 mode)
{
    if (mode == 0) {
        if (g_discMessagesEnabled > 0) {
            PrintBuffered("N cmd wait\n");
        }
        while (g_discNCommandBusy != 0 || IsRemoteCallPending(&g_discNClient) != 0) {
            WaitDiscTicks(DISC_POLL_TICKS);
        }
        return 0;
    }
    if (g_discNCommandBusy != 0 || IsRemoteCallPending(&g_discNClient)) {
        return 1;
    }
    return 0;
}

/* The same for the second client's commands (mode 0 waits, polling every 60 ticks; mode 1 returns
 * whether one is pending). Prints "S cmd wait" when messages are enabled. */
s32 SyncDiscSCommand(s32 mode)
{
    if (mode == 0) {
        if (g_discMessagesEnabled > 0) {
            PrintBuffered("S cmd wait\n");
        }
        while (IsRemoteCallPending(&g_discSClient) != 0) {
            WaitDiscTicks(DISC_POLL_TICKS);
        }
        return 0;
    }
    return IsRemoteCallPending(&g_discSClient);
}

/* The same for the second client's commands. */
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
    if (SyncDiscSCommand(1)) {
        PostSemaphore(*(volatile s32*)&g_discSSemaphore);
        return 0;
    }
    /* Bind the client to its IOP service once, spinning until the server answers */
    InitRemoteCalls(0);
    if (g_discSBindState < 0) {
        while (1) {
            if (BindRemoteService(&g_discSClient, DISC_SERVICE_S_COMMANDS, 0) < 0) {
                if (g_discMessagesEnabled > 0) {
                    PrintBuffered("Libcdvd bind err S cmd\n");
                }
                SpinBeforeRebind();
                continue;
            }
            if (g_discSClient.server != 0)
                break;
            SpinBeforeRebind();
        }
        g_discSBindState = 0;
    }
    return 1;
}

/* Binds the first client to the IOP's disc service and sends it the mode; mode 5 ends the library
 * (its semaphores and handler), the others set them up. The callback's busy flag, which the
 * interrupt's callback reads, and the semaphore ids, which the end callback posts in the
 * interrupt, are written as volatile, as CreateDiscSemaphores writes them. */
s32 InitDiscLibrary(s32 mode)
{
    s32 bindResult;
    s32 result;
    s32 status;
    s32 firstReply;
    s32 secondReply;
    u32 recv;

    if (SyncDiscSCommand(1) != 0) {
        return 0;
    }
    /* Mark every client unbound, so each binds again on its next command */
    InitRemoteCalls(0);
    g_discThreadId = GetCurrentThreadId();
    *(volatile s32*)&g_discCallbackSuppressed = 1;
    D_00279440 = -1;
    g_discNBindState = -1;
    g_discSBindState = -1;
    g_discModeBindState = -1;
    D_0027944C = -1;
    D_0027943C = -1;
    g_discReadFlags = 0;
    g_discInitCount++;
    /* Bind the init client and send it the mode, spinning until the server answers */
    while (1) {
        bindResult = BindRemoteService(&g_discInitClient, DISC_SERVICE_INIT, 0);
        if (bindResult < 0) {
            if (g_discMessagesEnabled > 0) {
                PrintBuffered("Libcdvd bind err %d CD_Init %d\n", bindResult, g_discInitCount);
            }
            SpinBeforeRebind();
            continue;
        }
        if (g_discInitClient.server != 0) {
            g_discInitModeBuffer[0] = mode;
            D_0027944C = 0;
            WriteBackDataCacheRange(g_discInitModeBuffer, 4);
            recv = (u32)g_discReceiveBuffer;
            if (CallRemoteService(&g_discInitClient, 0, 0, g_discInitModeBuffer, 4, (void*)recv, 0x10, 0, 0) < 0) {
                *(volatile s32*)&g_discCallbackSuppressed = 0;
                return 0;
            }
            break;
        }
        SpinBeforeRebind();
    }
    /* The reply: status 0xFE turns the messages on; otherwise a reply word below 0x200 gives 2
     * [inference: an old IOP module] */
    firstReply = *(s32*)((recv + 4) | EE_UNCACHED);
    secondReply = *(s32*)((recv + 8) | EE_UNCACHED);
    status = *(s32*)((recv + 12) | EE_UNCACHED);
    result = 1;
    if (status != DISC_INIT_STATUS_PLAIN) {
        if (status == DISC_INIT_STATUS_MESSAGES) {
            g_discMessagesEnabled = 1;
        } else if (firstReply / 256 < 2 || secondReply / 256 < 2) {
            result = 2;
        }
    }
    *(volatile s32*)&g_discCallbackSuppressed = 0;
    /* Mode 5 tears the library down; every other mode sets it up */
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
    case 0:
    case 1:
    default:
        CreateDiscSemaphores();
        InstallDiscCallbackHandler();
        break;
    }
    return result;
}

/* Waits until the drive is ready: binds the first client's ready service once (the flag set
 * inside the retry loop, which is written as an endless do-while), sends it the mode and returns
 * the reply's word, read uncached; 6 (or -1 for mode 8) when the semaphore is taken or a call
 * fails. */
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
    if (SyncDiscSCommand(1)) {
        PostSemaphore(*(volatile s32*)&g_discSSemaphore);
        return mode != DISC_READY_MODE_NONBLOCKING ? DISC_NOT_READY : -1;
    }
    /* Bind the ready service once */
    InitRemoteCalls(0);
    if (g_discModeBindState < 0) {
        do {
            if (BindRemoteService(&g_discModeClient, DISC_SERVICE_READY, 0) < 0) {
                if (g_discMessagesEnabled > 0) {
                    PrintBuffered("Libcdvd bind err CdDiskReady\n");
                }
                SpinBeforeRebind();
                continue;
            }
            if (g_discModeClient.server != 0) {
                g_discModeBindState = 0;
                break;
            }
            SpinBeforeRebind();
        } while (1);
    }
    /* Send the mode and return the drive's answer */
    g_discModeBuffer[0] = mode;
    WriteBackDataCacheRange(g_discModeBuffer, 4);
    recv = (s32)g_discReceiveBuffer;
    if (CallRemoteService(&g_discModeClient, 0, 0, g_discModeBuffer, 4, (void*)recv, 4, 0, 0) < 0) {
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

/* Second client command 0x22 with one word (the value, 4 bytes, written back from the cache
 * first): returns the 4-byte reply read uncached, or 0 if busy or the call fails. */
u32 SendDiscSCommand22(u32 value)
{
    u32* send = g_discSendBuffer;
    u32 recv;
    s32 callResult;

    if (BeginDiscSCommand(0x22) != 0) {
        g_discSendBuffer[0] = value;
    } else {
        return 0;
    }
    WriteBackDataCacheRange(send, 4);
    recv = (u32)g_discReceiveBuffer;
    callResult = CallRemoteService(&g_discSClient, 0x22, 0, send, 4, g_discReceiveBuffer, 4, 0, 0);
    if (callResult < 0) {
        PostSemaphore(g_discSSemaphore);
        return 0;
    }
    recv = *(u32*)(recv | EE_UNCACHED);
    PostSemaphore(g_discSSemaphore);
    return recv;
}

/* While a read is the running command (the result word is 1), the word the IOP keeps in
 * g_discReadResult, read uncached; 0 otherwise. The buffered streams poll it to see how far a
 * read has got. */
s32 GetDiscReadPosition(void)
{
    if (g_discCommandResult == DISC_RESULT_READ)
        return *(u32*)((u32)g_discReadResult | EE_UNCACHED);
    return 0;
}

/* Starts a read of sectors into a buffer, the buffer and the request written back from the
 * data cache first; the end callback copies the tail. */
s32 ReadDiscSectors(s32 lsn, s32 sectors, void* buffer, ReadMode* mode)
{
    ReadRequest* request = (ReadRequest*)g_discReadRequest;
    s32 size;

    /* Unless the flag skips the check, refuse while the drive is not ready */
    if (!(g_discReadFlags & DISC_READ_FLAG_NO_STATE_CHECK)) {
        if (GetDiscDriveState() == DISC_NOT_READY)
            return 0;
    }
    if (BeginDiscNCommand(4) == 0)
        return 0;
    /* Fill the request; the buffer's size follows the sector pattern */
    request->lsn = lsn;
    request->sectors = sectors;
    request->buffer = buffer;
    request->tries = mode->tries;
    request->speed = mode->speed;
    request->pattern = mode->pattern;
    request->tail = g_discReadTail;
    request->result = g_discReadResult;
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
    g_discReadResult[0] = 0;
    if (!(g_discReadFlags & DISC_READ_FLAG_NO_WRITEBACK))
        WriteBackDataCacheRange(buffer, size);
    WriteBackDataCacheRange(g_discReadTail, 0x90);
    WriteBackDataCacheRange(request, 0x18);
    WriteBackDataCacheRange(g_discReadResult, 4);
    if (g_discMessagesEnabled > 0)
        PrintBuffered("call cdread cmd\n");
    g_discCommandResult = DISC_RESULT_READ;
    g_discNCommandBusy = 1;
    if (CallRemoteService(&g_discNClient, 1, 1, request, 0x18, 0, 0, (void (*)(void*))CopyDiscReadTail, g_discReadTail) < 0) {
        g_discCommandResult = 0;
        g_discNCommandBusy = 0;
        PostSemaphore(*(volatile s32*)&g_discNSemaphore);
        return 0;
    }
    if (g_discMessagesEnabled > 0)
        PrintBuffered("cdread end\n");
    return 1;
}

/* Second client command 3 (no arguments, a 4-byte reply): the drive's status word, or 0 when the
 * client is busy or the call fails. */
s32 GetDiscStatus(void)
{
    u32 base;
    s32 reply;

    if (!BeginDiscSCommand(1))
        return 0;
    base = (u32)g_discReceiveBuffer;
    if (CallRemoteService(&g_discSClient, 3, 0, 0, 0, (void*)base, 4, 0, 0) < 0) {
        PostSemaphore(g_discSSemaphore);
        return 0;
    }
    reply = *(s32*)(base | EE_UNCACHED);
    PostSemaphore(g_discSSemaphore);
    return reply;
}

/* Second client command 4 (a 4-byte reply): the drive's last error word, or -1 when the client is
 * busy or the call fails. */
s32 GetDiscError(void)
{
    u32 base;
    s32 reply;

    if (!BeginDiscSCommand(3))
        return -1;
    base = (u32)g_discReceiveBuffer;
    if (CallRemoteService(&g_discSClient, 4, 0, 0, 0, (void*)base, 4, 0, 0) < 0) {
        PostSemaphore(g_discSSemaphore);
        return -1;
    }
    reply = *(s32*)(base | EE_UNCACHED);
    PostSemaphore(g_discSSemaphore);
    return reply;
}

/* Second client command 0x16 (a 4-byte reply): stops the read in progress; the library's result
 * word is 8 during the call and 0 after. Returns the reply, or 0 when the client is busy or the
 * call fails. */
s32 StopDiscRead(void)
{
    s32 reply;

    if (BeginDiscSCommand(0x1E) == 0) {
        return 0;
    }
    *(volatile s32*)&g_discCommandResult = DISC_RESULT_STOP;
    if (CallRemoteService(&g_discSClient, 0x16, 0, 0, 0, g_discReceiveBuffer, 4, 0, 0) < 0) {
        PostSemaphore(*(volatile s32*)&g_discSSemaphore);
        *(volatile s32*)&g_discCommandResult = 0;
        return 0;
    }
    *(volatile s32*)&g_discCommandResult = 0;
    reply = *(s32*)((u32)g_discReceiveBuffer | EE_UNCACHED);
    PostSemaphore(*(volatile s32*)&g_discSSemaphore);
    return reply;
}

/* Second client command 5 with one word (the value) and an 8-byte reply: returns the first reply
 * word and stores the second in *out when out is not 0; -1 when the client is busy or the call
 * fails. */
s32 CheckDiscChanged(s32 value, s32* out)
{
    s32 base;
    s32 callResult;
    u32* send = g_discSendBuffer;

    if (BeginDiscSCommand(0x1A) != 0) {
        g_discSendBuffer[0] = value;
    } else {
        return -1;
    }
    WriteBackDataCacheRange(send, 4);
    base = (s32)g_discReceiveBuffer;
    callResult = CallRemoteService(&g_discSClient, 5, 0, send, 4, (void*)base, 8, 0, 0);
    if (callResult < 0) {
        PostSemaphore(*(volatile s32*)&g_discSSemaphore);
        return -1;
    }
    if (out != 0) {
        *out = *(s32*)((u32)(base + 4) | EE_UNCACHED);
    }
    base = *(s32*)((u32)base | EE_UNCACHED);
    PostSemaphore(*(volatile s32*)&g_discSSemaphore);
    return base;
}
