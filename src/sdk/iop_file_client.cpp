// SPDX-License-Identifier: CC0-1.0
// The kernel library's file calls: a client of the IOP's file service. Each call sends one request
// and sleeps on a semaphore until the reply comes back as a command of the command channel, or
// returns at once for a file opened with FILE_OPEN_NO_WAIT.
#include "common.h"
#include "remote_call_client.h"
#include "semaphore_params.h"
#include "system.h"
#include "unaligned_word.h"
#include "read_head_tail.h"
#include "file_control.h"
#include "command_channel.h"
#include "ee_registers.h"
#include "scalar_math.h"
#include "varargs.h"
#include "functions/iop_reset.h"

#define UNCACHED(p) ((void*)((u32)(p) | EE_UNCACHED))

// The IOP's file service, the command its replies come with, and the command that runs the client's
// callback.
#define FILE_SERVICE_ID 0x80000001
#define FILE_COMMAND_REPLY (COMMAND_SYSTEM | 0x11)
#define FILE_COMMAND_CALLBACK (COMMAND_SYSTEM | 0x13)

// The spins between two tries at binding the file service.
#define FILE_BIND_RETRY_SPINS 0x100000

// The file service's functions; a reply carries its request's as its type. The client has no calls
// for those from FILE_REQUEST_READ_DIRECTORY on, only their replies' handling.
enum FileRequestCode {
    FILE_REQUEST_OPEN = 0,
    FILE_REQUEST_CLOSE = 1,
    FILE_REQUEST_READ = 2,
    FILE_REQUEST_WRITE = 3,
    FILE_REQUEST_CONTROL = 5,
    FILE_REQUEST_READ_DIRECTORY = 11,   // replies with an entry's status and name
    FILE_REQUEST_GET_STATUS = 12,       // replies with a status
    FILE_REQUEST_CONTROL_23 = 23,       // these three reply with a block of data
    FILE_REQUEST_CONTROL_25 = 25,
    FILE_REQUEST_CONTROL_26 = 26,
    FILE_REQUEST_INIT = 0xFF            // hands the reply buffer over
};

// The open flags the client itself uses.
#define FILE_OPEN_NO_WAIT 0x8000             // requests return at once; ControlFile tells when they are done
#define FILE_OPEN_NO_WRITE_BACK 0x20000000   // the caller writes its buffers back from the data cache

// The calls' errors: the IOP's error numbers, and the client's own.
#define FILE_ERROR_NOT_OPEN (-1)            // the client is not open
#define FILE_ERROR_BAD_HANDLE (-9)          // no such open file
#define FILE_ERROR_CALL_FAILED (-11)        // the service did not take the request
#define FILE_ERROR_INIT_FAILED (-0x10001)

#define FILE_HANDLE_COUNT 32
#define FILE_PENDING_COUNT 32
#define FILE_NAME_SIZE 1024                 // the longest name, its terminator included
#define FILE_CONTROL_DATA_SIZE 1024         // the most control data a request or reply carries

// An open file.
struct FileHandleEntry {
    s32 id;             // the IOP's handle
    s32 flags;          // the open flags, 0 for a free entry
    s32 reserved[2];
};

// What every request begins with: how its reply finds the caller.
struct FileRequestHeader {
    s32 semaphore;      // posted by the reply; negated for a request that does not wait
    void* resultDest;
    s32 resultSize;
};

struct FileOpenRequest : FileRequestHeader {
    s32 flags;
    s32 mode;
    char name[FILE_NAME_SIZE];
    s32 handle;
};

struct FileCloseRequest : FileRequestHeader {
    s32 id;
    s32 handle;
};

struct FileReadRequest : FileRequestHeader {
    s32 id;
    void* buffer;
    s32 size;
    s32 reserved;
    s32 handle;
};

// The bytes before the buffer's first 16-byte boundary go with the request.
struct FileWriteRequest : FileRequestHeader {
    s32 id;
    void* buffer;
    s32 size;
    s32 headSize;
    u8 head[16];
    s32 handle;
};

struct FileControlData {
    u8 bytes[FILE_CONTROL_DATA_SIZE];
};

struct FileControlRequest : FileRequestHeader {
    s32 id;
    s32 mode;
    FileControlData data;
    s32 reserved[2];
    s32 replySize;      // the room for the reply's data, 0 when the caller wants none
};

union FileRequest {
    FileOpenRequest open;
    FileCloseRequest close;
    FileReadRequest read;
    FileWriteRequest write;
    FileControlRequest control;
    u8 bytes[3136];
};

struct FileStatus {
    u8 bytes[64];
};

struct FileDirectoryEntry {
    FileStatus status;
    char name[260];
};

// A reply: the request's header, the result, and what some requests add to it.
struct FileReply {
    s32 semaphore;
    s32 type;           // a FileRequestCode
    void* resultDest;
    s32 resultSize;
    s32 result;         // a doubleword for some requests
    union {
        ReadHeadTail read;
        struct {
            void* dest;
            FileStatus status;
        } getStatus;
        struct {
            void* dest;
            FileDirectoryEntry entry;
        } readDirectory;
        struct {
            void* dest;
            u32 size;
            u8 data[FILE_CONTROL_DATA_SIZE];
        } control;
    } extra;
} __attribute__((aligned(64)));

// What FILE_COMMAND_CALLBACK runs.
struct FileCallback {
    void (*function)(void* arg);
    void* arg;
};

#include "functions/remote_call.h"
#include "functions/command_channel.h"
#include "functions/iop_file_client.h"
#include "functions/memory_compare.h"
#include "functions/memory_copy.h"
#include "functions/memory_set.h"
#include "functions/system_calls.h"
#include "kernel_calls.h"

// A semaphore for one request's reply: it starts taken, and the reply posts it.
static inline s32 NewReplySemaphore(void)
{
    SemaphoreParams params;
    params.maxCount = 1;
    params.initCount = 0;
    params.option = 0;
    return NewSemaphore(&params);
}

// The semaphores of the requests that did not wait and have no reply yet, -1 in a free slot.
volatile s32 g_filePendingSemaphores[FILE_PENDING_COUNT] = {
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
};
s32 g_fileClientOpen = 0;
s32 g_fileRequestLock = -1;         // held while the request buffer is in use
s32 g_fileHandleTableLock = -1;
s32 g_filePendingLock = -1;         // guards g_filePendingSemaphores

static FileReply* g_fileReplyAddress;
static u32* g_fileControlOutput;
static FileRequest g_fileRequest __attribute__((aligned(64)));
static s32 g_fileCallResult __attribute__((aligned(64)));   // nonzero when the service took the request
static FileReply g_fileReply;
static FileHandleEntry g_fileHandleTable[FILE_HANDLE_COUNT] __attribute__((aligned(64)));
static RemoteCallClient g_fileClient __attribute__((aligned(64)));
static char g_fileServiceVersion[4];
static s32 g_fileReplyHandlerArgument __attribute__((aligned(64)));
static FileCallback g_fileCallback __attribute__((aligned(64)));

// Creates the locks of the handle table and the pending requests, the first time.
void CreateFileTableLocks(void)
{
    if (g_fileHandleTableLock == -1) {
        SemaphoreParams params;
        params.initCount = 1;
        params.option = 0;
        params.maxCount = 1;
        g_fileHandleTableLock = NewSemaphore(&params);
        g_filePendingLock = NewSemaphore(&params);
    }
}

#ifdef VERSION_EU
// The flag that keeps a handle whose file is not open yet.
#define FILE_HANDLE_CLAIMED 0x10000000

// Claims a free handle; NULL when all are in use.
FileHandleEntry* ClaimFreeFileHandle(void)
{
    CreateFileTableLocks();
    AwaitSemaphore(g_fileHandleTableLock);
    for (FileHandleEntry* entry = g_fileHandleTable; entry < g_fileHandleTable + FILE_HANDLE_COUNT; entry++) {
        if (entry->flags == 0) {
            entry->flags = FILE_HANDLE_CLAIMED;
            PostSemaphore(g_fileHandleTableLock);
            return entry;
        }
    }
    PostSemaphore(g_fileHandleTableLock);
    return NULL;
}
#endif

// The entry of a handle, NULL for a number that is none.
FileHandleEntry* FindFileHandle(s32 handle)
{
    CreateFileTableLocks();
    AwaitSemaphore(g_fileHandleTableLock);
    if ((u32)handle >= FILE_HANDLE_COUNT) {
        PostSemaphore(g_fileHandleTableLock);
        return NULL;
    }
    FileHandleEntry* entry = &g_fileHandleTable[handle];
    PostSemaphore(g_fileHandleTableLock);
    return entry;
}

// Copies a word the IOP wrote, past the data cache.
static inline void ReadUncachedWord(void* dst, void* src)
{
    *(UnalignedWord*)dst = *(UnalignedWord*)UNCACHED(src);
}

// The handler of FILE_COMMAND_REPLY: hands the reply's result and data over to the request's caller
// and wakes it, or frees the slot of a request that does not wait.
void HandleFileReply(CommandPacket* packet, CommandChannel* channel)
{
    s32 semaphore;
    s32 type;
    void* resultDest;
    s32 resultSize;
    void* dest;
    u32 size;
    s32 i;

    ReadUncachedWord(&semaphore, &g_fileReply.semaphore);
    ReadUncachedWord(&type, &g_fileReply.type);
    ReadUncachedWord(&resultDest, &g_fileReply.resultDest);
    ReadUncachedWord(&resultSize, &g_fileReply.resultSize);
    if (semaphore >= 0) {
        CopyBytes(resultDest, UNCACHED(&g_fileReply.result), resultSize);
    }
    switch (type) {
    case FILE_REQUEST_READ: {
        ReadHeadTail* read = (ReadHeadTail*)UNCACHED(&g_fileReply.extra.read);
        if (read->headSize > 0) {
            u8* headDst = read->headDst;
            for (i = 0; i < read->headSize; i++) {
                headDst[i] = read->head[i];
            }
        }
        if (read->tailSize > 0) {
            u8* tailDst = read->tailDst;
            for (i = 0; i < read->tailSize; i++) {
                tailDst[i] = read->tail[i];
            }
        }
        break;
    }
    case FILE_REQUEST_READ_DIRECTORY:
        ReadUncachedWord(&dest, &g_fileReply.extra.readDirectory.dest);
        *(FileDirectoryEntry*)dest = *(FileDirectoryEntry*)UNCACHED(&g_fileReply.extra.readDirectory.entry);
        break;
    case FILE_REQUEST_GET_STATUS:
        ReadUncachedWord(&dest, &g_fileReply.extra.getStatus.dest);
        *(FileStatus*)dest = *(FileStatus*)UNCACHED(&g_fileReply.extra.getStatus.status);
        break;
    case FILE_REQUEST_CONTROL_23:
    case FILE_REQUEST_CONTROL_25:
    case FILE_REQUEST_CONTROL_26:
        ReadUncachedWord(&dest, &g_fileReply.extra.control.dest);
        ReadUncachedWord(&size, &g_fileReply.extra.control.size);
        if (size > FILE_CONTROL_DATA_SIZE) {
            size = FILE_CONTROL_DATA_SIZE;
        }
        CopyBytes(dest, UNCACHED(g_fileReply.extra.control.data), size);
        break;
    }
    if (semaphore < 0) {
        semaphore = -semaphore;
        for (i = 0; i < FILE_PENDING_COUNT; i++) {
            if (g_filePendingSemaphores[i] == semaphore) {
                g_filePendingSemaphores[i] = -1;
                break;
            }
        }
    } else {
        PostSemaphoreFromInterrupt(semaphore);
    }
}

// Creates the lock of the request buffer, the first time.
void CreateFileRequestLock(void)
{
    if (g_fileRequestLock == -1) {
        SemaphoreParams params;
        params.initCount = 1;
        params.maxCount = 1;
        params.option = 0;
        g_fileRequestLock = NewSemaphore(&params);
    }
}

// Takes the request buffer; one request is built and sent at a time. The request's code is unused.
s32 LockFileRequests(s32 code)
{
    CreateFileRequestLock();
    AwaitSemaphore(g_fileRequestLock);
    return 0;
}

// Gives the request buffer back.
void UnlockFileRequests()
{
    PostSemaphore(g_fileRequestLock);
}

// The handler of FILE_COMMAND_CALLBACK.
void RunFileCallback(void* packet, FileCallback* callback)
{
    if (callback->function) {
        callback->function(callback->arg);
    }
    SyncAndEnableInterrupts();
}

// Binds the client to the IOP's file service, waiting until the IOP has it up, and gives it the
// reply buffer. All handles are free again. Returns 0, or an error.
s32 OpenFileClient(void)
{
    s32 i;
    FileCallback* callback = &g_fileCallback;
    InitRemoteCalls(0);
    callback->function = NULL;
    callback->arg = NULL;
    DisableInterrupts();
    SetCommandHandler(FILE_COMMAND_REPLY, HandleFileReply, &g_fileReplyHandlerArgument);
    SetCommandHandler(FILE_COMMAND_CALLBACK, (CommandHandler)RunFileCallback, callback);
    EnableInterrupts();
    for (;;) {
        if (BindRemoteService(&g_fileClient, FILE_SERVICE_ID, REMOTE_CALL_WAIT) < 0) {
            return -1;
        }
        if (g_fileClient.server != NULL) {
            break;
        }
        i = FILE_BIND_RETRY_SPINS;
        while (i-- != 0) {
        }
    }
    CreateFileTableLocks();
    AwaitSemaphore(g_fileHandleTableLock);
    for (FileHandleEntry* entry = g_fileHandleTable; entry < g_fileHandleTable + FILE_HANDLE_COUNT; entry++) {
        entry->flags = 0;
    }
    PostSemaphore(g_fileHandleTableLock);
    g_fileReplyAddress = &g_fileReply;
    if (CallRemoteService(&g_fileClient, FILE_REQUEST_INIT, REMOTE_CALL_WAIT, &g_fileReplyAddress, sizeof(g_fileReplyAddress),
                          &g_fileCallResult, sizeof(g_fileCallResult), NULL, NULL) < 0) {
        return FILE_ERROR_INIT_FAILED;
    }
    ReadUncachedWord(g_fileServiceVersion, &g_fileCallResult);
    g_fileClientOpen = 1;
    return 0;
}

#ifdef VERSION_EU
// Whether the file service is of another version than this library. Either may accept any version.
s32 IsFileServiceMismatched(void)
{
    const void* libraryVersion = &g_kernelLibraryId[KERNEL_LIBRARY_VERSION_OFFSET];
    const void* serviceVersion = g_fileServiceVersion;
    s32 mismatched = 0;
    if (CompareMemory(serviceVersion, libraryVersion, 4) != 0 && CompareMemory(serviceVersion, g_fileClientAnyVersion, 4) != 0) {
        mismatched = CompareMemory(libraryVersion, g_fileClientAnyVersion, 4) != 0;
    }
    return mismatched;
}
#endif

// Forgets the file service, which goes away with a reset of the IOP.
s32 ForgetFileClient(void)
{
    g_fileClientOpen = 0;
    FillMemory(g_fileServiceVersion, 0, sizeof(g_fileServiceVersion));
    return 0;
}

#ifdef VERSION_EU
// The open flags the IOP is given: all but the client's own.
#define FILE_OPEN_FLAGS_SENT 0x6FFFFFFF
#define FILE_ERROR_NO_HANDLE (-19)          // all handles are in use
#define FILE_ERROR_MISMATCHED (-0x10004)    // the file service is of another version

// Opens a file on the IOP; a third argument gives the mode of a file it creates. Returns the
// handle, or an error.
extern "C" s32 OpenFile(const char* name, u32 flags, ...)
{
    FileOpenRequest* request = &g_fileRequest.open;
    FileHandleEntry* entry;
    s32 mode;
    s32 semaphore;
    s32 i;
    s32 result;
    s32 handle;
    s32 openResult;

    LockFileRequests(FILE_REQUEST_OPEN);
    if (g_fileClientOpen == 0) {
        OpenFileClient();
    }
    if (IsFileServiceMismatched()) {
        UnlockFileRequests();
        return FILE_ERROR_MISMATCHED;
    }
    entry = ClaimFreeFileHandle();
    if (!entry) {
        UnlockFileRequests();
        return FILE_ERROR_NO_HANDLE;
    }
    mode = *(s32*)VA_START(flags);
    for (i = 0; i < FILE_NAME_SIZE; i++) {
        if ((request->name[i] = name[i]) == 0) {
            break;
        }
    }
    if (i == FILE_NAME_SIZE) {
        request->name[FILE_NAME_SIZE - 1] = 0;
    }
    handle = entry - g_fileHandleTable;
    request->flags = flags & FILE_OPEN_FLAGS_SENT;
    request->mode = mode;
    request->handle = handle;
    semaphore = NewReplySemaphore();
    request->resultDest = &openResult;
    request->semaphore = semaphore;
    request->resultSize = sizeof(openResult);
    if (CallRemoteService(&g_fileClient, FILE_REQUEST_OPEN, REMOTE_CALL_WAIT, &g_fileRequest, sizeof(FileOpenRequest),
                          &g_fileCallResult, sizeof(g_fileCallResult), NULL, NULL) < 0) {
        FreeSemaphore(semaphore);
        UnlockFileRequests();
        return FILE_ERROR_CALL_FAILED;
    }
    result = *(s32*)UNCACHED(&g_fileCallResult);
    UnlockFileRequests();
    if (result == 0) {
        FreeSemaphore(semaphore);
        return FILE_ERROR_CALL_FAILED;
    }
    AwaitSemaphore(semaphore);
    FreeSemaphore(semaphore);
    if (openResult < 0) {
        AwaitSemaphore(g_fileHandleTableLock);
        entry->flags = 0;
        PostSemaphore(g_fileHandleTableLock);
        return openResult;
    }
    result = handle;
    AwaitSemaphore(g_fileHandleTableLock);
    entry->id = openResult;
    entry->flags |= flags;
    PostSemaphore(g_fileHandleTableLock);
    return result;
}
#endif

// Closes a file. Returns 0, or an error.
extern "C" s32 CloseFile(s32 handle)
{
    FileCloseRequest* request = &g_fileRequest.close;
    s32 closeResult;

    FileHandleEntry* entry = FindFileHandle(handle);
    LockFileRequests(FILE_REQUEST_CLOSE);
    if (g_fileClientOpen == 0) {
        UnlockFileRequests();
        return FILE_ERROR_NOT_OPEN;
    }
    if (!entry || entry->flags == 0) {
        UnlockFileRequests();
        return FILE_ERROR_BAD_HANDLE;
    }
    request->id = entry->id;
    request->handle = entry - g_fileHandleTable;
    s32 semaphore = NewReplySemaphore();
    request->semaphore = semaphore;
    request->resultDest = &closeResult;
    request->resultSize = sizeof(closeResult);
    if (CallRemoteService(&g_fileClient, FILE_REQUEST_CLOSE, REMOTE_CALL_WAIT, request, sizeof(FileCloseRequest),
                          &g_fileCallResult, sizeof(g_fileCallResult), NULL, NULL) < 0) {
        FreeSemaphore(semaphore);
        UnlockFileRequests();
        return FILE_ERROR_CALL_FAILED;
    }
    entry->flags = 0;
    s32 taken = *(s32*)UNCACHED(&g_fileCallResult);
    UnlockFileRequests();
    if (taken == 0) {
        FreeSemaphore(semaphore);
        return FILE_ERROR_CALL_FAILED;
    }
    AwaitSemaphore(semaphore);
    FreeSemaphore(semaphore);
    return MinInt(closeResult, 0);
}

// Makes a request one that does not wait: the reply will find its semaphore, negated, in a slot of
// g_filePendingSemaphores and free the slot instead of posting the semaphore. The caller holds
// g_filePendingLock.
static inline void KeepPendingRequest(FileRequestHeader* request)
{
    for (s32 i = 0; i < FILE_PENDING_COUNT; i++) {
        if (g_filePendingSemaphores[i] == -1) {
            g_filePendingSemaphores[i] = request->semaphore;
            request->semaphore = -request->semaphore;
            break;
        }
    }
}

// Reads size bytes of a file into a buffer. Returns the number of bytes read, 0 for a file that
// does not wait, or an error.
extern "C" s32 ReadFile(s32 handle, void* buffer, s32 size)
{
    FileReadRequest* request = &g_fileRequest.read;
    s32 bytesRead;

    FileHandleEntry* entry = FindFileHandle(handle);
    LockFileRequests(FILE_REQUEST_READ);
    if (g_fileClientOpen == 0) {
        UnlockFileRequests();
        return FILE_ERROR_NOT_OPEN;
    }
    if (!entry || entry->flags == 0) {
        UnlockFileRequests();
        return FILE_ERROR_BAD_HANDLE;
    }
    s32 flags = entry->flags;
    request->id = entry->id;
    request->handle = entry - g_fileHandleTable;
    request->buffer = buffer;
    request->size = size;
    s32 semaphore = NewReplySemaphore();
    request->semaphore = semaphore;
    request->resultDest = &bytesRead;
    request->resultSize = sizeof(bytesRead);
    if (flags & FILE_OPEN_NO_WAIT) {
        AwaitSemaphore(g_filePendingLock);
        KeepPendingRequest(request);
        PostSemaphore(g_filePendingLock);
    }
    // Out of the data cache with what the IOP's DMA reads or writes.
    if (!(flags & FILE_OPEN_NO_WRITE_BACK)) {
        WriteBackDataCacheRange(buffer, size);
    }
    WriteBackDataCacheRange(&g_fileReply, offsetof(FileReply, extra) + sizeof(ReadHeadTail));
    WriteBackDataCacheRange(request, sizeof(FileReadRequest));
    if (CallRemoteService(&g_fileClient, FILE_REQUEST_READ, REMOTE_CALL_WAIT, &g_fileRequest, sizeof(FileReadRequest),
                          &g_fileCallResult, sizeof(g_fileCallResult), NULL, NULL) < 0) {
        FreeSemaphore(semaphore);
        UnlockFileRequests();
        return FILE_ERROR_CALL_FAILED;
    }
    s32 taken = *(s32*)UNCACHED(&g_fileCallResult);
    UnlockFileRequests();
    if (taken == 0) {
        FreeSemaphore(semaphore);
        return FILE_ERROR_CALL_FAILED;
    }
    if (flags & FILE_OPEN_NO_WAIT) {
        FreeSemaphore(semaphore);
        return 0;
    }
    AwaitSemaphore(semaphore);
    FreeSemaphore(semaphore);
    return bytesRead;
}

// Writes size bytes of a buffer to a file. Returns the number of bytes written, 0 for a file that
// does not wait, or an error.
s32 WriteFile(s32 handle, void* buffer, s32 size)
{
    FileWriteRequest* request = &g_fileRequest.write;
    s32 bytesWritten;
    s32 headSize;

    FileHandleEntry* entry = FindFileHandle(handle);
    LockFileRequests(FILE_REQUEST_WRITE);
    if (g_fileClientOpen == 0) {
        UnlockFileRequests();
        return FILE_ERROR_NOT_OPEN;
    }
    if (!entry || entry->flags == 0) {
        UnlockFileRequests();
        return FILE_ERROR_BAD_HANDLE;
    }
    s32 flags = entry->flags;
    request->id = entry->id;
    request->handle = entry - g_fileHandleTable;
    request->size = size;
    request->buffer = buffer;
    s32 semaphore = NewReplySemaphore();
    request->semaphore = semaphore;
    request->resultDest = &bytesWritten;
    request->resultSize = sizeof(bytesWritten);
    if (flags & FILE_OPEN_NO_WAIT) {
        AwaitSemaphore(g_filePendingLock);
        KeepPendingRequest(request);
        PostSemaphore(g_filePendingLock);
    }
    // The bytes up to the buffer's first 16-byte boundary travel inside the request.
    if (((u32)buffer & 0xF) == 0) {
        headSize = 0;
    } else {
        headSize = (((u32)buffer >> 4) << 4) + 16 - (u32)buffer;
    }
    if (size < headSize) {
        headSize = size;
    }
    if (!(flags & FILE_OPEN_NO_WRITE_BACK)) {
        WriteBackDataCacheRange(buffer, size);
    }
    buffer = UNCACHED(buffer);
    request->headSize = headSize;
    for (s32 i = 0; i < headSize; i++) {
        request->head[i] = ((u8*)buffer)[i];
    }
    if (CallRemoteService(&g_fileClient, FILE_REQUEST_WRITE, REMOTE_CALL_WAIT, &g_fileRequest, sizeof(FileWriteRequest),
                          &g_fileCallResult, sizeof(g_fileCallResult), NULL, NULL) < 0) {
        FreeSemaphore(semaphore);
        UnlockFileRequests();
        return FILE_ERROR_CALL_FAILED;
    }
    s32 taken = *(s32*)UNCACHED(&g_fileCallResult);
    UnlockFileRequests();
    if (taken == 0) {
        FreeSemaphore(semaphore);
        return FILE_ERROR_CALL_FAILED;
    }
    if (flags & FILE_OPEN_NO_WAIT) {
        FreeSemaphore(semaphore);
        return 0;
    }
    AwaitSemaphore(semaphore);
    FreeSemaphore(semaphore);
    return bytesWritten;
}

// Asks something of a file. The client answers the FileControlMode modes itself; any other goes to
// the file's device with the data at `out`, and gives the device's result.
s32 ControlFile(s32 handle, s32 mode, u32* out)
{
    FileControlRequest* request = &g_fileRequest.control;
    s32 result = 1;
    FileHandleEntry* entry = FindFileHandle(handle);
    LockFileRequests(FILE_REQUEST_CONTROL);
    g_fileControlOutput = out;
    if (g_fileClientOpen == 0) {
        OpenFileClient();
    }
    if (!entry || entry->flags == 0) {
        UnlockFileRequests();
        return FILE_ERROR_BAD_HANDLE;
    }
    request->reserved[0] = 0;
    request->reserved[1] = 0;
    switch (mode) {
    case FILE_CONTROL_PENDING: {
        AwaitSemaphore(g_filePendingLock);
        s32 i = 0;
        while (i < FILE_PENDING_COUNT && g_filePendingSemaphores[i] == -1) {
            i++;
        }
        if (i == FILE_PENDING_COUNT) {
            *g_fileControlOutput = 0;
        } else {
            *g_fileControlOutput = 1;
        }
        PostSemaphore(g_filePendingLock);
        UnlockFileRequests();
        return 0;
    }
    case FILE_CONTROL_LAST_RESULT_WORD:
        *out = *(u32*)UNCACHED(&g_fileReply.result);
        UnlockFileRequests();
        return 0;
    case FILE_CONTROL_LAST_RESULT_DOUBLEWORD:
        *(u64*)out = *(u64*)UNCACHED(&g_fileReply.result);
        UnlockFileRequests();
        return 0;
    default:
        break;
    }
    request->id = entry->id;
    request->mode = mode;
    s32 controlResult;
    if (!out) {
        request->replySize = 0;
    } else {
        request->replySize = FILE_CONTROL_DATA_SIZE;
        request->data = *(FileControlData*)out;
    }
    s32 semaphore = NewReplySemaphore();
    request->semaphore = semaphore;
    request->resultDest = &controlResult;
    request->resultSize = sizeof(controlResult);
    WriteBackDataCacheRange(&g_fileRequest, sizeof(FileControlRequest));
    if (CallRemoteService(&g_fileClient, FILE_REQUEST_CONTROL, REMOTE_CALL_WAIT, &g_fileRequest, sizeof(FileControlRequest),
                          &g_fileCallResult, sizeof(g_fileCallResult), NULL, NULL) < 0) {
        FreeSemaphore(semaphore);
        UnlockFileRequests();
        return FILE_ERROR_CALL_FAILED;
    }
    s32 taken = *(s32*)UNCACHED(&g_fileCallResult);
    UnlockFileRequests();
    if (taken == 0) {
        FreeSemaphore(semaphore);
        return FILE_ERROR_CALL_FAILED;
    }
    AwaitSemaphore(semaphore);
    FreeSemaphore(semaphore);
    result = controlResult;
    return result;
}

// The version of a file service that any library accepts, and of a library that accepts any.
const char* g_fileClientAnyVersion = "....";
