// SPDX-License-Identifier: CC0-1.0
// An object of the kernel library from 0x1F84D8 to 0x1F9690, built whole (config/us/files.tsv):
// the client of the IOP's file service over the command channel. OpenFileClient opens it once
// (the flag g_fileClientOpen): the reply handler HandleFileReply and the command handler RunFileClientCallback
// are set for the commands 0x80000011 and 0x80000013, the client g_fileClient is bound to the
// service, the table of 32 open handles g_fileHandleTable is cleared and the reply buffer g_fileReplyBuffer is
// handed over. CreateFileTableLock and CreateFileRequestLock create the two semaphores (g_fileHandleTableSemaphore and
// g_fileReplySemaphore, g_fileRequestSemaphore) that guard the table and the requests; LockFileRequests and UnlockFileRequests
// take and release the request lock. CloseFile, ReadFile, WriteFile and ControlFile
// send a request on a handle and wait for its reply; FindFileHandle gives a handle's entry. The
// reply handler copies the reply out of g_fileReplyBuffer's uncached address and frees the waiter's
// slot in g_semaphoreSlots. Its .data ends with the pointer D_002771C8 to its string "....",
// which no code reads.
#include "common.h"
#include "remote_call_client.h"
#include "semaphore_params.h"
#include "asm_func.h"
#include "system.h"

#define UNCACHED(p) ((void*)((u32)(p) | 0x20000000))

// An open handle of the table g_fileHandleTable: the IOP's handle and whether it is in use.
struct FileHandleEntry {
    s32 id;       // 0x00
    s32 used;     // 0x04: 0 when free, else the open flags
    u8 pad08[8];
};

// The request CloseFile sends.
struct FileCloseRequest {
    s32 sema;
    s32 result;
    s32 resultSize;
    s32 id;
    s32 index;
};

// The request ControlFile sends: the control block goes with it.
struct FileControlBlock {
    u8 bytes[0x400];
};

struct FileControlRequest {
    s32 sema;
    s32 result;
    s32 resultSize;
    s32 id;
    s32 mode;
    FileControlBlock blk;
    s32 f414;
    s32 f418;
    s32 size;
};

// The request ReadFile sends.
struct FileReadRequest {
    s32 sema;
    s32 result;
    s32 resultSize;
    s32 id;
    void* buf;
    s32 size;
    s32 f18;
    s32 index;
};

// The request WriteFile sends: the bytes before the buffer's first 16-byte boundary go with it.
struct FileWriteRequest {
    s32 sema;
    s32 result;
    s32 resultSize;
    s32 id;
    void* buf;
    s32 size;
    s32 head;
    u8 bytes[16];
    s32 index;
};

// The request buffer of the file client: each call fills the layout of its own request in it,
// which all begin with the reply slot (the semaphore it waits on, where the result goes and its
// size) and the IOP's handle.
union FileRequest {
    FileCloseRequest close;
    FileReadRequest read;
    FileWriteRequest write;
    FileControlRequest control;
    u8 bytes[0xC40];
};

// What the handler of the command 0x80000013 is given with a command: a function and its argument.
struct FileCommandCall {
    void (*fn)(void* arg);  // 0x00: run when set
    void* arg;              // 0x04
};

struct CommandPacket;
struct CommandChannel;
typedef void (*CommandHandler)(CommandPacket* packet, CommandChannel* channel);

extern "C" s32 NewSemaphore(SemaphoreParams* params);
extern "C" s32 FreeSemaphore(s32 sema);
extern "C" s32 PostSemaphore(s32 sema);
extern "C" void PostSemaphoreFromInterrupt(s32 sema);
extern "C" s32 AwaitSemaphore(s32 sema);
extern "C" void* CopyBytes(void* dst, const void* src, s32 n);
extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" void InitRemoteCalls(s32 mode);
extern "C" s32 DisableInterrupts(void);
extern "C" s32 EnableInterrupts(void);
extern "C" void SetCommandHandler(s32 cmd, CommandHandler handler, void* arg);
extern "C" void WriteBackDataCacheRange(void* data, s32 size);
void RunFileClientCallback(void* packet, FileCommandCall* call);

volatile s32 g_semaphoreSlots[32] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
                                -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
s32 g_fileClientOpen = 0;
s32 g_fileRequestSemaphore = -1;
s32 g_fileHandleTableSemaphore = -1;
s32 g_fileReplySemaphore = -1;

static u8* g_fileReplyBufferAddress;
static u32* g_fileControlOutput;
static FileRequest g_fileRequestBuffer __attribute__((aligned(64)));
static u8 g_fileCallResult[0x40] __attribute__((aligned(64)));
static u8 g_fileReplyBuffer[0x440] __attribute__((aligned(64)));
static FileHandleEntry g_fileHandleTable[32] __attribute__((aligned(64)));
static RemoteCallClient g_fileClient __attribute__((aligned(64)));
static s32 g_fileClientResult;
static u8 g_fileReplyHandlerArgument[0x40] __attribute__((aligned(64)));
static FileCommandCall g_fileCommandCallback __attribute__((aligned(64)));

// Creates the two semaphores that guard the file client's handle table and its replies
// (OpenFileClient and FindFileHandle call it).
void CreateFileTableLock(void)
{
    if (g_fileHandleTableSemaphore == -1) {
        SemaphoreParams params;
        params.initCount = 1;
        params.option = 0;
        params.maxCount = 1;
        g_fileHandleTableSemaphore = NewSemaphore(&params);
        g_fileReplySemaphore = NewSemaphore(&params);
    }
}

// Returns the entry of the file client's table of 32 open handles for a handle, or 0.
s32 FindFileHandle(s32 fd)
{
    s32 index = fd;
    CreateFileTableLock();
    AwaitSemaphore(g_fileHandleTableSemaphore);
    if ((u32)fd >= 0x20u) {
        PostSemaphore(g_fileHandleTableSemaphore);
        return 0;
    }
    s32 entry = index << 4;
    entry += (s32)g_fileHandleTable;
    PostSemaphore(g_fileHandleTableSemaphore);
    return entry;
}

struct __attribute__((packed)) UnalignedWord {
    u32 value;
    static void Read(void* dst, void* src) { *(UnalignedWord*)dst = *(UnalignedWord*)UNCACHED(src); }
};

struct FileReplyCopy {
    s32 count0;
    s32 count1;
    u8 *dst0;
    u8 *dst1;
    u8 buf0[0x40];
    u8 buf1[0x40];
};

// The block a reply of type 11 carries (0x144 bytes, copied whole to where the request asked): a
// status block of type 12's size and 0x104 bytes after it [inference: a name, as a directory
// entry has].
struct NamedFileStatusReply {
    u8 bytes[0x144];
};

// The status block a reply of type 12 carries (0x40 bytes, copied whole to where the request
// asked).
struct FileStatusReply {
    u8 bytes[0x40];
};

// The handler of the IOP file service's replies (command 0x80000011): copies the reply out of the
// reply buffer's uncached address into the waiting request's result and wakes the thread blocked
// in CloseFile, ReadFile, WriteFile or ControlFile, or, for a request that does not wait, frees its
// slot in g_semaphoreSlots.
void HandleFileReply(void)
{
    s32 sema;
    s32 type;
    void *dst;
    s32 size;
    void *replyDst;
    u32 replySize;
    s32 i;

    // The reply's header: the waiter's semaphore (negative for a request that does not wait), the
    // request type, and where its result goes.
    UnalignedWord::Read(&sema, g_fileReplyBuffer);
    UnalignedWord::Read(&type, g_fileReplyBuffer + 4);
    UnalignedWord::Read(&dst, g_fileReplyBuffer + 8);
    UnalignedWord::Read(&size, g_fileReplyBuffer + 12);
    if (sema >= 0) {
        CopyBytes(dst, UNCACHED(g_fileReplyBuffer + 16), size);
    }
    // Extra data by request type: a read's unaligned head and tail bytes (2), status blocks (11,
    // 12), or up to 0x400 bytes of control data (23, 25, 26).
    switch (type) {
    case 2: {
        struct FileReplyCopy *copy = (struct FileReplyCopy *)UNCACHED(g_fileReplyBuffer + 20);
        if (copy->count0 > 0) {
            u8 *target = copy->dst0;
            for (i = 0; i < copy->count0; i++) {
                target[i] = copy->buf0[i];
            }
        }
        if (copy->count1 > 0) {
            u8 *target = copy->dst1;
            for (i = 0; i < copy->count1; i++) {
                target[i] = copy->buf1[i];
            }
        }
        break;
    }
    case 11:
        UnalignedWord::Read(&replyDst, g_fileReplyBuffer + 20);
        *(struct NamedFileStatusReply *)replyDst = *(struct NamedFileStatusReply *)UNCACHED(g_fileReplyBuffer + 24);
        break;
    case 12:
        UnalignedWord::Read(&replyDst, g_fileReplyBuffer + 20);
        *(struct FileStatusReply *)replyDst = *(struct FileStatusReply *)UNCACHED(g_fileReplyBuffer + 24);
        break;
    case 23:
    case 25:
    case 26:
        UnalignedWord::Read(&replyDst, g_fileReplyBuffer + 20);
        UnalignedWord::Read(&replySize, g_fileReplyBuffer + 24);
        if (replySize > 0x400) {
            replySize = 0x400;
        }
        CopyBytes(replyDst, UNCACHED(g_fileReplyBuffer + 28), replySize);
        break;
    }
    // Free the slot of a request that does not wait, or wake the waiter.
    if (sema < 0) {
        sema = -sema;
        i = 0;
        for (;;) {
            if (g_semaphoreSlots[i] == sema) {
                g_semaphoreSlots[i] = -1;
                break;
            }
            if (++i >= 32) return;
        }
    } else {
        PostSemaphoreFromInterrupt(sema);
    }
}

// Creates the semaphore that keeps one file request at a time (LockFileRequests calls it first).
void CreateFileRequestLock(void)
{
    if (g_fileRequestSemaphore == -1) {
        SemaphoreParams params;
        params.initCount = 1;
        params.maxCount = 1;
        params.option = 0;
        g_fileRequestSemaphore = NewSemaphore(&params);
    }
}

// Waits on the file client's request semaphore, creating it first when needed.
s32 LockFileRequests(s32 request)
{
    CreateFileRequestLock();
    AwaitSemaphore(g_fileRequestSemaphore);
    return 0;
}

// Lets the next file request through.
void UnlockFileRequests() { PostSemaphore(g_fileRequestSemaphore); }

// The handler of command 0x80000013: runs the call it is given, if any, and ends the handler.
void RunFileClientCallback(void* packet, FileCommandCall* call)
{
    if (call->fn != 0) {
        call->fn(call->arg);
    }
    SyncAndEnableInterrupts();
}

// Once, installs HandleFileReply and RunFileClientCallback for the commands 0x80000011 and
// 0x80000013, binds the client to the IOP's file service, clears the handle table and hands the
// reply buffer over.
s32 OpenFileClient(void)
{
    s32 i;
    RemoteCallClient* client;
    FileCommandCall* call = &g_fileCommandCallback;
    InitRemoteCalls(0);
    g_fileCommandCallback.fn = 0;
    call->arg = 0;
    DisableInterrupts();
    SetCommandHandler(0x80000011, (CommandHandler)&HandleFileReply, g_fileReplyHandlerArgument);
    SetCommandHandler(0x80000013, (CommandHandler)&RunFileClientCallback, (void*)call);
    (s32)EnableInterrupts();
    for (;;) {
        client = &g_fileClient;
        if (BindRemoteService(client, 0x80000001, 0) < 0) return -1;
        if (client->server != 0) break;
        for (i = 0x100000; i != -1; ) i--;
    }
    CreateFileTableLock();
    AwaitSemaphore(g_fileHandleTableSemaphore);
    for (FileHandleEntry* entry = g_fileHandleTable; entry < g_fileHandleTable + 32; entry++) entry->used = 0;
    PostSemaphore(g_fileHandleTableSemaphore);
    g_fileReplyBufferAddress = g_fileReplyBuffer;
    if (CallRemoteService(&g_fileClient, 0xFF, 0, &g_fileReplyBufferAddress, 4, g_fileCallResult, 4, 0, 0) < 0) return 0xFFFEFFFF;
    *(UnalignedWord*)&g_fileClientResult = *(UnalignedWord*)UNCACHED(g_fileCallResult);
    g_fileClientOpen = 1;
    return 0;
}

LINKER_REMNANT(func_001F8BF0);

// Clears the file client's opened flag and its binding (LoadIopModules calls it before it resets
// the IOP).
s32 ForgetFileClient(void)
{
    g_fileClientOpen = 0;
    FillMemory(&g_fileClientResult, 0, 4);
    return 0;
}

LINKER_REMNANT(func_001F8C30);

struct FileRequestGate { static s32 Ready(s32 request) { LockFileRequests(request); return ((s32*)&g_fileClientOpen)[0]; } };
struct MinOf { static s32 Of(s32 a, s32 b) { return a < b ? a : b; } };

// Sends the close request for a handle and waits for its reply (CloseStreamReader and
// CloseBufferedStream call it).
s32 CloseFile(s32 fd)
{
    FileCloseRequest* request = &g_fileRequestBuffer.close;
    FileHandleEntry* entry;
    s32 sema;
    s32 out;
    s32 reply;
    SemaphoreParams params;
    u8* callResult;

    // The handle, once the client is open.
    entry = (FileHandleEntry*)FindFileHandle(fd);
    if (FileRequestGate::Ready(1) == 0) {
        UnlockFileRequests();
        return -1;
    }
    if (entry == 0 || entry->used == 0) {
        UnlockFileRequests();
        return -9;
    }
    // The request, with a semaphore the reply posts.
    request->id = entry->id;
    request->index = ((s32)entry - (s32)g_fileHandleTable) >> 4;
    params.maxCount = 1;
    params.initCount = 0;
    params.option = 0;
    sema = NewSemaphore(&params);
    request->sema = sema;
    request->result = (s32)&out;
    request->resultSize = 4;
    callResult = g_fileCallResult;
    // Send it; a refused call or a zero result fails, otherwise wait for the reply.
    reply = CallRemoteService(&g_fileClient, 1, 0, request, 0x14, callResult, 4, 0, 0);
    if (reply >= 0) {
        entry->used = 0;
    } else {
        FreeSemaphore(sema);
        UnlockFileRequests();
        return -0xB;
    }
    reply = *(s32*)((s32)callResult | 0x20000000);
    UnlockFileRequests();
    if (reply == 0) {
        FreeSemaphore(sema);
        return -0xB;
    }
    AwaitSemaphore(sema);
    FreeSemaphore(sema);
    return MinOf::Of(out, 0);
}

// Sends a read request for a handle into a buffer and waits for its reply (StartChunkRead and
// RefillBufferedStreamFromFile call it).
s32 ReadFile(s32 fd, void* buf, s32 size)
{
    FileReadRequest* request = &g_fileRequestBuffer.read;
    FileHandleEntry* entry;
    s32 mode;
    s32 sema;
    s32 reply;
    s32 i;
    SemaphoreParams params;
    s32 out;

    // The handle, once the client is open.
    entry = (FileHandleEntry*)FindFileHandle(fd);
    if (FileRequestGate::Ready(2) == 0) {
        UnlockFileRequests();
        return -1;
    }
    if (entry == 0 || entry->used == 0) {
        UnlockFileRequests();
        return -9;
    }
    // The request, with a semaphore the reply posts.
    mode = entry->used;
    request->id = entry->id;
    request->index = ((s32)entry - (s32)g_fileHandleTable) >> 4;
    request->buf = buf;
    request->size = size;
    params.maxCount = 1;
    params.initCount = 0;
    params.option = 0;
    sema = NewSemaphore(&params);
    request->sema = sema;
    request->result = (s32)&out;
    request->resultSize = 4;
    // A handle opened not to wait (0x8000) parks the semaphore, negated, in a free slot that the
    // reply clears.
    if (mode & 0x8000) {
        AwaitSemaphore(g_fileReplySemaphore);
        for (i = 0; i < 32; i++) {
            if (g_semaphoreSlots[i] == -1) {
                g_semaphoreSlots[i] = request->sema;
                request->sema = -request->sema;
                break;
            }
        }
        PostSemaphore(g_fileReplySemaphore);
    }
    // The buffer and the request go to memory before the IOP's DMA reads or writes it.
    if (!(mode & 0x20000000)) {
        WriteBackDataCacheRange(buf, size);
    }
    WriteBackDataCacheRange(g_fileReplyBuffer, 0xA4);
    WriteBackDataCacheRange(request, 0x20);
    // Send it; a refused call or a zero result fails; a request that does not wait returns at once.
    if (CallRemoteService(&g_fileClient, 2, 0, &g_fileRequestBuffer, 0x20, g_fileCallResult, 4, 0, 0) < 0) {
        FreeSemaphore(sema);
        UnlockFileRequests();
        return -0xB;
    }
    reply = *(s32*)((u32)g_fileCallResult | 0x20000000);
    UnlockFileRequests();
    if (reply == 0) {
        FreeSemaphore(sema);
        return -0xB;
    }
    if (mode & 0x8000) {
        FreeSemaphore(sema);
        return 0;
    }
    AwaitSemaphore(sema);
    FreeSemaphore(sema);
    return out;
}

// Sends a write request of a buffer to a handle and waits for its reply (FlushOutputBuffer calls
// it).
s32 WriteFile(s32 fd, void* buf, s32 size)
{
    FileWriteRequest* request = &g_fileRequestBuffer.write;
    FileHandleEntry* entry;
    s32 mode;
    s32 sema;
    s32 reply;
    s32 i;
    SemaphoreParams params;
    s32 out;
    s32 head;

    // The handle, once the client is open.
    entry = (FileHandleEntry*)FindFileHandle(fd);
    if (FileRequestGate::Ready(3) == 0) {
        UnlockFileRequests();
        return -1;
    }
    if (entry == 0 || entry->used == 0) {
        UnlockFileRequests();
        return -9;
    }
    // The request, with a semaphore the reply posts.
    mode = entry->used;
    request->id = entry->id;
    request->index = ((s32)entry - (s32)g_fileHandleTable) >> 4;
    request->size = size;
    request->buf = buf;
    params.maxCount = 1;
    params.initCount = 0;
    params.option = 0;
    sema = NewSemaphore(&params);
    request->sema = sema;
    request->result = (s32)&out;
    request->resultSize = 4;
    // A handle opened not to wait (0x8000) parks the semaphore, negated, in a free slot that the
    // reply clears.
    if (mode & 0x8000) {
        AwaitSemaphore(g_fileReplySemaphore);
        for (i = 0; i < 32; i++) {
            if (g_semaphoreSlots[i] == -1) {
                g_semaphoreSlots[i] = request->sema;
                request->sema = -request->sema;
                break;
            }
        }
        PostSemaphore(g_fileReplySemaphore);
    }
    // The bytes up to the buffer's first 16-byte boundary travel inside the request itself.
    if (((u32)buf & 0xF) == 0)
        head = 0;
    else
        head = (((u32)buf >> 4) << 4) + 16 - (u32)buf;
    if (size < head)
        head = size;
    if (!(mode & 0x20000000))
        WriteBackDataCacheRange(buf, size);
    buf = UNCACHED(buf);
    request->head = head;
    for (s32 j = 0; j < head; j++)
        request->bytes[j] = ((u8*)buf)[j];
    // Send it; a refused call or a zero result fails; a request that does not wait returns at once.
    if (CallRemoteService(&g_fileClient, 3, 0, &g_fileRequestBuffer, 0x30, g_fileCallResult, 4, 0, 0) < 0) {
        FreeSemaphore(sema);
        UnlockFileRequests();
        return -0xB;
    }
    reply = *(s32*)((u32)g_fileCallResult | 0x20000000);
    UnlockFileRequests();
    if (reply == 0) {
        FreeSemaphore(sema);
        return -0xB;
    }
    if (mode & 0x8000) {
        FreeSemaphore(sema);
        return 0;
    }
    AwaitSemaphore(sema);
    FreeSemaphore(sema);
    return out;
}

// Sends request 5 with a mode and a block of data for a handle, answering modes 1 to 3 from the
// client's own state (PollChunkRead asks whether a read finished with it).
s32 ControlFile(s32 fd, s32 mode, u32* out)
{
    FileControlRequest* request = &g_fileRequestBuffer.control;
    s32 ret = 1;
    FileHandleEntry* ent = (FileHandleEntry*)FindFileHandle(fd);
    (void)LockFileRequests(5);
    g_fileControlOutput = out;
    if (g_fileClientOpen == 0) {
        (void)OpenFileClient();
    }
    if (ent == 0 || ent->used == 0) {
        UnlockFileRequests();
        return -9;
    }
    request->f414 = 0;
    request->f418 = 0;
    // Modes answered here: 1 whether a request that does not wait is still pending, 2 and 3 the
    // last reply's result word or doubleword.
    switch (mode) {
    case 1: {
        (void)AwaitSemaphore(g_fileReplySemaphore);
        s32 i = 0;
        while (i < 32 && g_semaphoreSlots[i] == -1) {
            i++;
        }
        if (i == 32) {
            *g_fileControlOutput = 0;
        } else {
            *g_fileControlOutput = 1;
        }
        (void)PostSemaphore(g_fileReplySemaphore);
        UnlockFileRequests();
        return 0;
    }
    case 2:
        *out = *(u32*)((u32)(g_fileReplyBuffer + 0x10) | 0x20000000);
        UnlockFileRequests();
        return 0;
    case 3:
        *(u64*)out = *(u64*)((u32)(g_fileReplyBuffer + 0x10) | 0x20000000);
        UnlockFileRequests();
        return 0;
    default:
        break;
    }
    // Other modes go to the IOP with up to 0x400 bytes of data, and wait for the reply.
    request->id = ent->id;
    request->mode = mode;
    SemaphoreParams params;
    s32 controlResult;
    if (out == 0) {
        request->size = 0;
    } else {
        request->size = 0x400;
        request->blk = *(FileControlBlock*)out;
    }
    params.maxCount = 1;
    params.initCount = 0;
    params.option = 0;
    s32 sema = NewSemaphore(&params);
    request->sema = sema;
    request->result = (s32)&controlResult;
    request->resultSize = 4;
    WriteBackDataCacheRange(&g_fileRequestBuffer, 0x420);
    if (CallRemoteService(&g_fileClient, 5, 0, &g_fileRequestBuffer, 0x420, g_fileCallResult, 4, 0, 0) < 0) {
        FreeSemaphore(sema);
        UnlockFileRequests();
        return -0xB;
    }
    u32 res = *(u32*)((u32)g_fileCallResult | 0x20000000);
    UnlockFileRequests();
    if (res == 0) {
        FreeSemaphore(sema);
        return -0xB;
    }
    (void)AwaitSemaphore(sema);
    FreeSemaphore(sema);
    ret = controlResult;
    return ret;
}

LINKER_REMNANT(func_001F9638);

// Its last word of .data, after the reply handler's jump table in .rodata: no code reads it.
const char* D_002771C8 = "....";
