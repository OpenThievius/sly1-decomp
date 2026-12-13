// SPDX-License-Identifier: CC0-1.0
// An object of the kernel library from 0x1F84D8 to 0x1F9690, built whole (layout/us/files.tsv):
// the client of the IOP's file service over the command channel. OpenFileClient opens it once
// (the flag g_fileClientOpen): the reply handler HandleFileReply and the command handler RunFileClientCallback
// are set for the commands 0x80000011 and 0x80000013, the client g_fileClient is bound to the
// service, the table of 32 open handles g_fileHandleTable is cleared and the reply buffer g_fileReplyBuffer is
// handed over. CreateFileTableLock and CreateFileRequestLock create the two semaphores (g_fileHandleTableSemaphore and
// g_fileReplySemaphore, g_fileRequestSemaphore) that guard the table and the requests; LockFileRequests and UnlockFileRequests
// take and release the request lock. CloseFile, ReadFile, WriteFile and ControlFile
// send a request on a handle and wait for its reply; FindFileHandle gives a handle's entry. The
// reply handler copies the reply out of g_fileReplyBuffer's uncached address and frees the waiter's
// slot in g_semaphoreSlots. Its .data ends with the pointer g_fileClientAnyVersion to the string
// "....", the file service's version this client accepts besides the kernel library's own (only
// PAL's IsFileServiceVersionUnknown reads it).
#include "common.h"
#include "remote_call_client.h"
#include "semaphore_params.h"
#include "asm_func.h"
#include "system.h"
#include "unaligned_word.h"
#include "read_head_tail.h"
#include "command_channel.h"
#ifdef VERSION_EU
#include "asm_functions.h"
// What PAL's IsFileServiceVersionUnknown compares the file service's answer with: the kernel
// library's version digits ("2430", the end of g_kernelLibraryId) and the string at the end of
// this file.
extern char g_kernelLibraryId[16];
extern const char* g_fileClientAnyVersion;
#endif

#define UNCACHED(p) ((void*)((u32)(p) | 0x20000000))

// The command channel's ids: the IOP's file service, the command its replies come with, and the
// command that runs a callback.
#define FILE_SERVICE_ID 0x80000001
#define FILE_COMMAND_REPLY 0x80000011
#define FILE_COMMAND_CALLBACK 0x80000013

// The requests the file service takes (the remote call's function number; a reply carries it as
// its type). 11 and 12 return a status block, 23, 25 and 26 control data [inference: the
// service's stat calls and its device controls].
enum FileRequestCode {
    FILE_REQUEST_OPEN = 0,
    FILE_REQUEST_CLOSE = 1,
    FILE_REQUEST_READ = 2,
    FILE_REQUEST_WRITE = 3,
    FILE_REQUEST_CONTROL = 5,
    FILE_REQUEST_NAMED_STATUS = 11,
    FILE_REQUEST_STATUS = 12,
    FILE_REQUEST_CONTROL_23 = 23,
    FILE_REQUEST_CONTROL_25 = 25,
    FILE_REQUEST_CONTROL_26 = 26,
    FILE_REQUEST_INIT = 0xFF       // hands the reply buffer over (OpenFileClient)
};

// The open flags a handle keeps in FileHandleEntry::used.
#define FILE_MODE_NO_WAIT 0x8000             // requests return at once; the reply frees the slot
#define FILE_MODE_NO_WRITEBACK 0x20000000    // the caller's buffer needs no data-cache write-back

// What the requests return on failure [inference: the IOP's errno values].
#define FILE_ERROR_NOT_OPEN (-1)       // the client could not be opened
#define FILE_ERROR_BAD_HANDLE (-9)     // no such open handle
#define FILE_ERROR_CALL_FAILED (-0xB)  // the remote call was refused or not accepted
#define FILE_ERROR_INIT_FAILED 0xFFFEFFFF // OpenFileClient could not hand the reply buffer over

#define FILE_HANDLE_COUNT 32           // g_fileHandleTable's entries
#define FILE_SEMAPHORE_SLOT_COUNT 32   // g_semaphoreSlots' entries
#define FILE_CONTROL_DATA_SIZE 0x400   // the most control data a request or reply carries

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
    u8 bytes[FILE_CONTROL_DATA_SIZE];
};

// The request ControlFile sends for the modes it does not answer itself: the reply slot and the
// handle, the mode, the control block, and the room for the reply's data (0 when the caller wants
// none).
struct FileControlRequest {
    s32 sema;
    s32 result;
    s32 resultSize;
    s32 id;
    s32 mode;
    FileControlBlock blk;
    s32 f414;           // 0x414: cleared by ControlFile before each request, never read
    s32 f418;           // 0x418: the same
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
    s32 f18;            // 0x18: not set by ReadFile; sent as an earlier request left it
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

// A semaphore for one request's reply: it starts taken, and the reply handler posts it.
static inline s32 NewReplySemaphore(void)
{
    SemaphoreParams params;
    params.maxCount = 1;
    params.initCount = 0;
    params.option = 0;
    return NewSemaphore(&params);
}

volatile s32 g_semaphoreSlots[FILE_SEMAPHORE_SLOT_COUNT] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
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
static FileHandleEntry g_fileHandleTable[FILE_HANDLE_COUNT] __attribute__((aligned(64)));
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

#ifdef VERSION_EU
// The mark of a handle claimed but not yet opened (OpenFile adds the open flags to it).
#define FILE_HANDLE_CLAIMED 0x10000000

// Only in PAL: claims the first free handle of the file table (marking it used) and returns it, or 0
// when all 32 are in use.
FileHandleEntry* ClaimFreeFileHandle(void)
{
    CreateFileTableLock();
    AwaitSemaphore(g_fileHandleTableSemaphore);
    for (FileHandleEntry* entry = g_fileHandleTable; entry < g_fileHandleTable + FILE_HANDLE_COUNT; entry++) {
        if (entry->used == 0) {
            entry->used = FILE_HANDLE_CLAIMED;
            PostSemaphore(g_fileHandleTableSemaphore);
            return entry;
        }
    }
    PostSemaphore(g_fileHandleTableSemaphore);
    return NULL;
}
#endif

// Returns the entry of the file client's table of 32 open handles for a handle, or 0.
s32 FindFileHandle(s32 fd)
{
    CreateFileTableLock();
    AwaitSemaphore(g_fileHandleTableSemaphore);
    if ((u32)fd >= FILE_HANDLE_COUNT) {
        PostSemaphore(g_fileHandleTableSemaphore);
        return 0;
    }
    FileHandleEntry* entry = &g_fileHandleTable[fd];
    PostSemaphore(g_fileHandleTableSemaphore);
    return (s32)entry;
}

// Copies the word at src's uncached address to dst, byte by byte where either may be unaligned.
static inline void ReadUncachedWord(void* dst, void* src) { *(UnalignedWord*)dst = *(UnalignedWord*)UNCACHED(src); }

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

// Where the parts of a reply lie in g_fileReplyBuffer: the waiter's semaphore, the request type,
// where its result word goes and its size, the result, then what the type adds (an address, then
// data or a size and data).
enum FileReplyOffset {
    FILE_REPLY_SEMA = 0,
    FILE_REPLY_TYPE = 4,
    FILE_REPLY_RESULT_DEST = 8,
    FILE_REPLY_RESULT_SIZE = 12,
    FILE_REPLY_RESULT = 16,
    FILE_REPLY_EXTRA = 20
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
    ReadUncachedWord(&sema, g_fileReplyBuffer + FILE_REPLY_SEMA);
    ReadUncachedWord(&type, g_fileReplyBuffer + FILE_REPLY_TYPE);
    ReadUncachedWord(&dst, g_fileReplyBuffer + FILE_REPLY_RESULT_DEST);
    ReadUncachedWord(&size, g_fileReplyBuffer + FILE_REPLY_RESULT_SIZE);
    if (sema >= 0) {
        CopyBytes(dst, UNCACHED(g_fileReplyBuffer + FILE_REPLY_RESULT), size);
    }
    // Extra data by request type: a read's unaligned head and tail bytes (2), status blocks (11,
    // 12), or up to 0x400 bytes of control data (23, 25, 26).
    switch (type) {
    case FILE_REQUEST_READ: {
        ReadHeadTail *copy = (ReadHeadTail *)UNCACHED(g_fileReplyBuffer + FILE_REPLY_EXTRA);
        if (copy->headSize > 0) {
            u8 *target = copy->headDst;
            for (i = 0; i < copy->headSize; i++) {
                target[i] = copy->head[i];
            }
        }
        if (copy->tailSize > 0) {
            u8 *target = copy->tailDst;
            for (i = 0; i < copy->tailSize; i++) {
                target[i] = copy->tail[i];
            }
        }
        break;
    }
    case FILE_REQUEST_NAMED_STATUS:
        ReadUncachedWord(&replyDst, g_fileReplyBuffer + FILE_REPLY_EXTRA);
        *(struct NamedFileStatusReply *)replyDst = *(struct NamedFileStatusReply *)UNCACHED(g_fileReplyBuffer + FILE_REPLY_EXTRA + 4);
        break;
    case FILE_REQUEST_STATUS:
        ReadUncachedWord(&replyDst, g_fileReplyBuffer + FILE_REPLY_EXTRA);
        *(struct FileStatusReply *)replyDst = *(struct FileStatusReply *)UNCACHED(g_fileReplyBuffer + FILE_REPLY_EXTRA + 4);
        break;
    case FILE_REQUEST_CONTROL_23:
    case FILE_REQUEST_CONTROL_25:
    case FILE_REQUEST_CONTROL_26:
        ReadUncachedWord(&replyDst, g_fileReplyBuffer + FILE_REPLY_EXTRA);
        ReadUncachedWord(&replySize, g_fileReplyBuffer + FILE_REPLY_EXTRA + 4);
        if (replySize > FILE_CONTROL_DATA_SIZE) {
            replySize = FILE_CONTROL_DATA_SIZE;
        }
        CopyBytes(replyDst, UNCACHED(g_fileReplyBuffer + FILE_REPLY_EXTRA + 8), replySize);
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
            if (++i >= FILE_SEMAPHORE_SLOT_COUNT) return;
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
    if (call->fn != NULL) {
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
    FileCommandCall* call = &g_fileCommandCallback;
    InitRemoteCalls(0);
    call->fn = NULL;
    call->arg = NULL;
    DisableInterrupts();
    SetCommandHandler(FILE_COMMAND_REPLY, (CommandHandler)&HandleFileReply, g_fileReplyHandlerArgument);
    SetCommandHandler(FILE_COMMAND_CALLBACK, (CommandHandler)&RunFileClientCallback, call);
    EnableInterrupts();
    // Bind to the file service, spinning a while between tries until the IOP has it up.
    for (;;) {
        if (BindRemoteService(&g_fileClient, FILE_SERVICE_ID, 0) < 0) return -1;
        if (g_fileClient.server != 0) break;
        i = 0x100000;
        while (i-- != 0) {
        }
    }
    CreateFileTableLock();
    AwaitSemaphore(g_fileHandleTableSemaphore);
    for (FileHandleEntry* entry = g_fileHandleTable; entry < g_fileHandleTable + FILE_HANDLE_COUNT; entry++) entry->used = 0;
    PostSemaphore(g_fileHandleTableSemaphore);
    g_fileReplyBufferAddress = g_fileReplyBuffer;
    if (CallRemoteService(&g_fileClient, FILE_REQUEST_INIT, 0, &g_fileReplyBufferAddress, 4, g_fileCallResult, 4, NULL, NULL) < 0) return FILE_ERROR_INIT_FAILED;
    ReadUncachedWord(&g_fileClientResult, g_fileCallResult);
    g_fileClientOpen = 1;
    return 0;
}

#ifdef VERSION_EU
// Only in PAL; US keeps a word of it, the remnant below [inference]. True when the file service's
// answer (g_fileClientResult, the word the client got from the IOP) differs from both words this
// client knows: the kernel library's version digits and the string g_fileClientAnyVersion points
// at, which also differ from each other, as IsModuleLoaderMismatched tests the module loader's.
// CompareMemory returns 0 for equal words, so a known answer gives 0.
s32 IsFileServiceVersionUnknown(void)
{
    const void* version = &g_kernelLibraryId[12];
    const void* reply = &g_fileClientResult;
    s32 ok = 0;
    if (CompareMemory(reply, version, 4) != 0) {
        if (CompareMemory(reply, g_fileClientAnyVersion, 4) != 0) {
            ok = CompareMemory(version, g_fileClientAnyVersion, 4) != 0;
        }
    }
    return ok;
}
#else
LINKER_REMNANT(func_001F8BF0);
#endif

// Clears the file client's opened flag and its binding (LoadIopModules calls it before it resets
// the IOP).
s32 ForgetFileClient(void)
{
    g_fileClientOpen = 0;
    FillMemory(&g_fileClientResult, 0, 4);
    return 0;
}

#ifdef VERSION_EU
// The bits of the open flags the IOP is sent: not the client's own claimed-handle bit (28) nor
// the top bit.
#define FILE_OPEN_FLAGS_SENT 0x6FFFFFFF
#define FILE_NAME_SIZE 0x400         // the longest name sent, its terminator included
#define FILE_ERROR_UNKNOWN_SERVICE 0xFFFEFFFC // the file service answered with a version this client does not know
#define FILE_ERROR_NO_HANDLE (-0x13)   // all FILE_HANDLE_COUNT handles are in use [inference: errno]

// The request OpenFile sends.
struct FileOpenRequest {
    s32 sema;
    s32 result;
    s32 resultSize;
    s32 flags;
    s32 mode;
    char name[FILE_NAME_SIZE];
    s32 index;
};

// Only in PAL; US keeps a word of it, the remnant below [inference]. Opens a file on the IOP:
// claims a handle of the file table (ClaimFreeFileHandle), sends the open request (the flags
// without their top bits, the mode, the name up to 0x400 bytes) and waits for the reply; the
// handle's id and flags are set under the table's lock (g_fileHandleTableSemaphore, the one
// ClaimFreeFileHandle takes). Returns the handle's index, or a negative error.
s32 OpenFile(const char* name, u32 flags, ...)
{
    FileOpenRequest* request = (FileOpenRequest*)&g_fileRequestBuffer;
    FileHandleEntry* entry;
    s32 mode;
    s32 sema;
    s32 i;
    s32 result;
    s32 index;
    s32 out;

    // One request at a time, to a file service of a known version, with a free handle.
    LockFileRequests(0);
    if (g_fileClientOpen == 0) {
        OpenFileClient();
    }
    if (IsFileServiceVersionUnknown() != 0) {
        UnlockFileRequests();
        return FILE_ERROR_UNKNOWN_SERVICE;
    }
    entry = ClaimFreeFileHandle();
    if (entry == NULL) {
        UnlockFileRequests();
        return FILE_ERROR_NO_HANDLE;
    }
    // The request: the name (cut at 0x400 bytes), the flags without their top bits, the mode and
    // the handle's index, with a semaphore the reply posts.
    mode = *(s32*)((char*)__builtin_next_arg(flags) - 48);
    for (i = 0; i < FILE_NAME_SIZE; i++) {
        if ((request->name[i] = name[i]) == 0) {
            break;
        }
    }
    if (i == FILE_NAME_SIZE) {
        request->name[FILE_NAME_SIZE - 1] = 0;
    }
    index = entry - g_fileHandleTable;
    request->flags = flags & FILE_OPEN_FLAGS_SENT;
    request->mode = mode;
    request->index = index;
    sema = NewReplySemaphore();
    request->result = (s32)&out;
    request->sema = sema;
    request->resultSize = 4;
    // Send it; a refused call or a zero result fails, otherwise wait for the reply.
    if (CallRemoteService(&g_fileClient, FILE_REQUEST_OPEN, 0, &g_fileRequestBuffer, sizeof(FileOpenRequest), g_fileCallResult, 4, NULL, NULL) < 0) {
        FreeSemaphore(sema);
        UnlockFileRequests();
        return FILE_ERROR_CALL_FAILED;
    }
    result = *(s32*)UNCACHED(g_fileCallResult);
    UnlockFileRequests();
    if (result == 0) {
        FreeSemaphore(sema);
        return FILE_ERROR_CALL_FAILED;
    }
    AwaitSemaphore(sema);
    FreeSemaphore(sema);
    // A failed open frees the handle; a good one records the IOP's file id and the flags.
    if (out < 0) {
        AwaitSemaphore(g_fileHandleTableSemaphore);
        entry->used = 0;
        PostSemaphore(g_fileHandleTableSemaphore);
        return out;
    }
    result = index;
    AwaitSemaphore(g_fileHandleTableSemaphore);
    entry->id = out;
    entry->used |= flags;
    PostSemaphore(g_fileHandleTableSemaphore);
    return result;
}
#else
LINKER_REMNANT(func_001F8C30);
#endif

// The smaller of two values.
static inline s32 MinS32(s32 a, s32 b) { return a < b ? a : b; }

// Sends the close request for a handle and waits for its reply (CloseStreamReader and
// CloseBufferedStream call it).
s32 CloseFile(s32 fd)
{
    FileCloseRequest* request = &g_fileRequestBuffer.close;
    FileHandleEntry* entry;
    s32 sema;
    s32 closeResult;
    s32 reply;

    // The handle, once the client is open.
    entry = (FileHandleEntry*)FindFileHandle(fd);
    LockFileRequests(FILE_REQUEST_CLOSE);
    if (g_fileClientOpen == 0) {
        UnlockFileRequests();
        return FILE_ERROR_NOT_OPEN;
    }
    if (entry == NULL || entry->used == 0) {
        UnlockFileRequests();
        return FILE_ERROR_BAD_HANDLE;
    }
    // The request, with a semaphore the reply posts.
    request->id = entry->id;
    request->index = entry - g_fileHandleTable;
    sema = NewReplySemaphore();
    request->sema = sema;
    request->result = (s32)&closeResult;
    request->resultSize = 4;
    // Send it; a refused call or a zero result fails, otherwise wait for the reply.
    reply = CallRemoteService(&g_fileClient, FILE_REQUEST_CLOSE, 0, request, sizeof(FileCloseRequest), g_fileCallResult, 4, NULL, NULL);
    if (reply >= 0) {
        entry->used = 0;
    } else {
        FreeSemaphore(sema);
        UnlockFileRequests();
        return FILE_ERROR_CALL_FAILED;
    }
    reply = *(s32*)UNCACHED(g_fileCallResult);
    UnlockFileRequests();
    if (reply == 0) {
        FreeSemaphore(sema);
        return FILE_ERROR_CALL_FAILED;
    }
    AwaitSemaphore(sema);
    FreeSemaphore(sema);
    // The service's result, success read as 0.
    return MinS32(closeResult, 0);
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
    s32 bytesRead;

    // The handle, once the client is open.
    entry = (FileHandleEntry*)FindFileHandle(fd);
    LockFileRequests(FILE_REQUEST_READ);
    if (g_fileClientOpen == 0) {
        UnlockFileRequests();
        return FILE_ERROR_NOT_OPEN;
    }
    if (entry == NULL || entry->used == 0) {
        UnlockFileRequests();
        return FILE_ERROR_BAD_HANDLE;
    }
    // The request, with a semaphore the reply posts.
    mode = entry->used;
    request->id = entry->id;
    request->index = entry - g_fileHandleTable;
    request->buf = buf;
    request->size = size;
    sema = NewReplySemaphore();
    request->sema = sema;
    request->result = (s32)&bytesRead;
    request->resultSize = 4;
    // A handle opened not to wait parks the semaphore, negated, in a free slot that the
    // reply clears.
    if (mode & FILE_MODE_NO_WAIT) {
        AwaitSemaphore(g_fileReplySemaphore);
        for (i = 0; i < FILE_SEMAPHORE_SLOT_COUNT; i++) {
            if (g_semaphoreSlots[i] == -1) {
                g_semaphoreSlots[i] = request->sema;
                request->sema = -request->sema;
                break;
            }
        }
        PostSemaphore(g_fileReplySemaphore);
    }
    // The buffer and the request go to memory before the IOP's DMA reads or writes it.
    if (!(mode & FILE_MODE_NO_WRITEBACK)) {
        WriteBackDataCacheRange(buf, size);
    }
    WriteBackDataCacheRange(g_fileReplyBuffer, FILE_REPLY_EXTRA + sizeof(ReadHeadTail));
    WriteBackDataCacheRange(request, sizeof(FileReadRequest));
    // Send it; a refused call or a zero result fails; a request that does not wait returns at once.
    if (CallRemoteService(&g_fileClient, FILE_REQUEST_READ, 0, &g_fileRequestBuffer, sizeof(FileReadRequest), g_fileCallResult, 4, NULL, NULL) < 0) {
        FreeSemaphore(sema);
        UnlockFileRequests();
        return FILE_ERROR_CALL_FAILED;
    }
    reply = *(s32*)UNCACHED(g_fileCallResult);
    UnlockFileRequests();
    if (reply == 0) {
        FreeSemaphore(sema);
        return FILE_ERROR_CALL_FAILED;
    }
    if (mode & FILE_MODE_NO_WAIT) {
        FreeSemaphore(sema);
        return 0;
    }
    AwaitSemaphore(sema);
    FreeSemaphore(sema);
    return bytesRead;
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
    s32 bytesWritten;
    s32 head;

    // The handle, once the client is open.
    entry = (FileHandleEntry*)FindFileHandle(fd);
    LockFileRequests(FILE_REQUEST_WRITE);
    if (g_fileClientOpen == 0) {
        UnlockFileRequests();
        return FILE_ERROR_NOT_OPEN;
    }
    if (entry == NULL || entry->used == 0) {
        UnlockFileRequests();
        return FILE_ERROR_BAD_HANDLE;
    }
    // The request, with a semaphore the reply posts.
    mode = entry->used;
    request->id = entry->id;
    request->index = entry - g_fileHandleTable;
    request->size = size;
    request->buf = buf;
    sema = NewReplySemaphore();
    request->sema = sema;
    request->result = (s32)&bytesWritten;
    request->resultSize = 4;
    // A handle opened not to wait parks the semaphore, negated, in a free slot that the
    // reply clears.
    if (mode & FILE_MODE_NO_WAIT) {
        AwaitSemaphore(g_fileReplySemaphore);
        for (i = 0; i < FILE_SEMAPHORE_SLOT_COUNT; i++) {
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
    if (!(mode & FILE_MODE_NO_WRITEBACK))
        WriteBackDataCacheRange(buf, size);
    buf = UNCACHED(buf);
    request->head = head;
    for (s32 j = 0; j < head; j++)
        request->bytes[j] = ((u8*)buf)[j];
    // Send it; a refused call or a zero result fails; a request that does not wait returns at once.
    if (CallRemoteService(&g_fileClient, FILE_REQUEST_WRITE, 0, &g_fileRequestBuffer, sizeof(FileWriteRequest), g_fileCallResult, 4, NULL, NULL) < 0) {
        FreeSemaphore(sema);
        UnlockFileRequests();
        return FILE_ERROR_CALL_FAILED;
    }
    reply = *(s32*)UNCACHED(g_fileCallResult);
    UnlockFileRequests();
    if (reply == 0) {
        FreeSemaphore(sema);
        return FILE_ERROR_CALL_FAILED;
    }
    if (mode & FILE_MODE_NO_WAIT) {
        FreeSemaphore(sema);
        return 0;
    }
    AwaitSemaphore(sema);
    FreeSemaphore(sema);
    return bytesWritten;
}

// Sends request 5 with a mode and a block of data for a handle, answering modes 1 to 3 from the
// client's own state (PollChunkRead asks whether a read finished with it).
s32 ControlFile(s32 fd, s32 mode, u32* out)
{
    FileControlRequest* request = &g_fileRequestBuffer.control;
    s32 result = 1;
    FileHandleEntry* entry = (FileHandleEntry*)FindFileHandle(fd);
    LockFileRequests(FILE_REQUEST_CONTROL);
    g_fileControlOutput = out;
    if (g_fileClientOpen == 0) {
        OpenFileClient();
    }
    if (entry == NULL || entry->used == 0) {
        UnlockFileRequests();
        return FILE_ERROR_BAD_HANDLE;
    }
    request->f414 = 0;
    request->f418 = 0;
    // Modes answered here: 1 whether a request that does not wait is still pending, 2 and 3 the
    // last reply's result word or doubleword.
    switch (mode) {
    case 1: {
        AwaitSemaphore(g_fileReplySemaphore);
        s32 slot = 0;
        while (slot < FILE_SEMAPHORE_SLOT_COUNT && g_semaphoreSlots[slot] == -1) {
            slot++;
        }
        if (slot == FILE_SEMAPHORE_SLOT_COUNT) {
            *g_fileControlOutput = 0;
        } else {
            *g_fileControlOutput = 1;
        }
        PostSemaphore(g_fileReplySemaphore);
        UnlockFileRequests();
        return 0;
    }
    case 2:
        *out = *(u32*)UNCACHED(g_fileReplyBuffer + FILE_REPLY_RESULT);
        UnlockFileRequests();
        return 0;
    case 3:
        *(u64*)out = *(u64*)UNCACHED(g_fileReplyBuffer + FILE_REPLY_RESULT);
        UnlockFileRequests();
        return 0;
    default:
        break;
    }
    // Other modes go to the IOP with up to 0x400 bytes of data, and wait for the reply.
    request->id = entry->id;
    request->mode = mode;
    s32 controlResult;
    if (out == NULL) {
        request->size = 0;
    } else {
        request->size = FILE_CONTROL_DATA_SIZE;
        request->blk = *(FileControlBlock*)out;
    }
    s32 sema = NewReplySemaphore();
    request->sema = sema;
    request->result = (s32)&controlResult;
    request->resultSize = 4;
    WriteBackDataCacheRange(&g_fileRequestBuffer, sizeof(FileControlRequest));
    if (CallRemoteService(&g_fileClient, FILE_REQUEST_CONTROL, 0, &g_fileRequestBuffer, sizeof(FileControlRequest), g_fileCallResult, 4, NULL, NULL) < 0) {
        FreeSemaphore(sema);
        UnlockFileRequests();
        return FILE_ERROR_CALL_FAILED;
    }
    u32 accepted = *(u32*)UNCACHED(g_fileCallResult);
    UnlockFileRequests();
    if (accepted == 0) {
        FreeSemaphore(sema);
        return FILE_ERROR_CALL_FAILED;
    }
    AwaitSemaphore(sema);
    FreeSemaphore(sema);
    result = controlResult;
    return result;
}

LINKER_REMNANT(func_001F9638);

// Its last word of .data, after the reply handler's jump table in .rodata: the version string the
// client accepts besides the kernel library's own, read only by PAL's IsFileServiceVersionUnknown.
const char* g_fileClientAnyVersion = "....";
