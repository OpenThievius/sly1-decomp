// SPDX-License-Identifier: CC0-1.0
// The memory card library: a client of the IOP's memory card server. Each call sends the server one
// request and returns at once; SyncCardRequest then waits for its end or asks whether it is done.
// One request is in flight at a time.
#include "common.h"
#include "system.h"
#include "ee_registers.h"
#include "remote_call_client.h"
#include "semaphore_params.h"
#include "read_head_tail.h"
#include "functions/request_thread.h"

// The memory card server's service id on the IOP (mcserv.irx).
#define CARD_SERVICE_ID 0x80000400
// The oldest server (mcserv.irx) and card manager (mcman.irx) releases the client accepts.
#define CARD_MIN_SERVER_VERSION 0x20A
#define CARD_MIN_MANAGER_VERSION 0x20E
// The spins between two binding attempts while the IOP's server is not up yet.
#define CARD_BIND_RETRY_SPINS 0x100000
// The longest name a request carries (its buffer holds one more byte, the terminator).
#define CARD_NAME_MAX 1023
// The open flag that makes a directory instead of a file.
#define CARD_OPEN_DIRECTORY 0x40
// The size of an entry a directory read writes, as a shift (64 bytes).
#define CARD_DIRECTORY_ENTRY_SHIFT 6
// The part of the transfer buffer a completion handler reads, in whole cache lines.
#define CARD_REPLY_COPY_SIZE 192
// SyncCardRequest's poll interval, in alarm ticks.
#define CARD_SYNC_POLL_TICKS 60

// The server's operations. The request in flight is known by its operation.
enum CardOperation {
    CARD_OP_NONE = 0,               // no request in flight
    CARD_OP_GET_INFO = 1,
    CARD_OP_OPEN = 2,
    CARD_OP_CLOSE = 3,
    CARD_OP_READ = 5,
    CARD_OP_WRITE = 6,
    CARD_OP_MAKE_DIRECTORY = 0xB,   // sent as CARD_OP_OPEN with CARD_OPEN_DIRECTORY
    CARD_OP_READ_DIRECTORY = 0xD,
    CARD_OP_FORMAT = 0x10,
    CARD_OP_GET_SPACE = 0x12,
    CARD_OP_GET_VERSIONS = 0xFE,
};

// The client's own errors; the server's are its replies' results.
#define CARD_ERROR_CALL_FAILED_BASE 100  // subtracted from the result of a versions call that failed
#define CARD_ERROR_UNBOUND (-100)        // not bound to the server
#define CARD_ERROR_SERVER_TOO_OLD (-120)
#define CARD_ERROR_MANAGER_TOO_OLD (-121)
#define CARD_ERROR_BUSY (-200)           // another request is in flight
#define CARD_ERROR_NO_NAME (-210)        // a null or empty name

// A request. Each operation fills the words it uses and leaves the others as they are.
struct CardRequest {
    s32 fd;
    s32 port;
    s32 slot;
    union {
        s32 size;           // a read's length; a write's after its head
        s32 wantFormatted;  // CARD_OP_GET_INFO: whether the caller wants each result
    };
    s32 wantFreeBlocks;
    union {
        u32 headSize;       // the bytes a write carries in head
        s32 wantType;
    };
    void* buffer;           // where a read goes, and where the rest of a write comes from
    void* transfer;         // where the server leaves what the completion handler copies
    u8 head[16];
};

// A request with a name.
struct CardNameRequest {
    s32 port;
    s32 slot;
    union {
        s32 openFlags;
        s32 continueListing; // CARD_OP_READ_DIRECTORY: go on after the last request's entries
    };
    s32 entryCount;         // the most entries a directory read gives
    void* entries;
    char name[CARD_NAME_MAX + 1];
};

// The server's reply.
struct CardReply {
    s32 result;
    s32 serverVersion;      // CARD_OP_GET_VERSIONS only
    s32 managerVersion;
    u8 reserved[52];
};

// What the server leaves for CARD_OP_GET_INFO.
struct CardInfo {
    s32 type;
    s32 freeBlocks;
    u8 reserved[136];
    s32 formatted;
};

// The server's results that do not fit its reply.
union CardTransfer {
    ReadHeadTail read;
    CardInfo info;
    u8 bytes[4288];
};

#include "functions/remote_call.h"
#include "functions/text_format.h"
#include "functions/command_channel.h"
#include "functions/memory_card_client.h"
#include "functions/strncpy.h"
#include "kernel_calls.h"

// The library's name and version, 16 characters without a terminator.
char g_cardLibraryIdentification[] = { 'P', 's', 'I', 'I', 'l', 'i', 'b', 'm', 'c', ' ', ' ', ' ', '2', '4', '3', '0' };

s32 g_cardRequestInFlight = CARD_OP_NONE;
s32 g_cardSemaphore = -1;                   // taken while a request is in flight

static RemoteCallClient g_cardClient __attribute__((aligned(64)));
// Where CopyCardInfoReply stores GetCardInfo's results, NULL for one the caller does not want.
static s32* g_cardInfoTypeOut;
static s32* g_cardInfoFreeBlocksOut;
static s32* g_cardInfoFormattedOut;
static u8 g_cardUnusedBuffer[64] __attribute__((aligned(64)));

static CardRequest g_cardRequest __attribute__((aligned(64)));
static CardNameRequest g_cardNameRequest;
static CardTransfer g_cardTransfer __attribute__((aligned(64)));
static CardReply g_cardReply __attribute__((aligned(64)));

// Binds the client to the server, waiting until the IOP has it up, and checks the versions of the
// server and the card manager. Returns the server's result or a CARD_ERROR_ value.
s32 InitMemoryCardClient(void)
{
    if (g_cardSemaphore < 0) {
        SemaphoreParams params;
        params.option = 0;
        params.initCount = 1;
        params.maxCount = 1;
        g_cardSemaphore = NewSemaphore(&params);
    }
    SyncCardRequest(0, NULL, NULL);
    AwaitSemaphore(g_cardSemaphore);
    InitRemoteCalls(0);
    for (;;) {
        if (BindRemoteService(&g_cardClient, CARD_SERVICE_ID, REMOTE_CALL_WAIT) < 0) {
            PrintFormatted("bind error libmc \n");
            for (;;) {
            }
        }
        if (g_cardClient.server != NULL) {
            break;
        }
        for (s32 spin = CARD_BIND_RETRY_SPINS; spin != 0; spin--) {
        }
    }
    s32 result = CallRemoteService(&g_cardClient, CARD_OP_GET_VERSIONS, REMOTE_CALL_WAIT, &g_cardRequest, sizeof(CardRequest),
                                   &g_cardReply, offsetof(CardReply, reserved), NULL, NULL);
    PostSemaphore(g_cardSemaphore);
    if (result < 0) {
        g_cardClient.server = NULL;
        return result - CARD_ERROR_CALL_FAILED_BASE;
    }
    if (g_cardReply.serverVersion < CARD_MIN_SERVER_VERSION) {
        PrintFormatted("libmc: too old release of mcserv.irx\n");
        g_cardClient.server = NULL;
        return CARD_ERROR_SERVER_TOO_OLD;
    }
    if (g_cardReply.managerVersion < CARD_MIN_MANAGER_VERSION) {
        PrintFormatted("libmc: too old release of mcman.irx\n");
        g_cardClient.server = NULL;
        return CARD_ERROR_MANAGER_TOO_OLD;
    }
    return g_cardReply.result;
}

// Unused.
extern const char g_cardNewCardFailureMessage[] = "sceMcUdCheckNewCard RPC faild\n";

// Keeps a request the remote call took as the one in flight: the semaphore its caller took stays
// taken until SyncCardRequest sees the reply. A refused request gives it back. Returns the call's
// result.
static inline s32 TrackCardRequest(s32 operation, s32 result)
{
    if (result == 0) {
        g_cardRequestInFlight = operation;
    } else {
        PostSemaphore(g_cardSemaphore);
    }
    return result;
}

// Sends a request whose results are all in the reply.
static inline s32 SendCardRequest(s32 operation, void* request, s32 requestSize)
{
    return TrackCardRequest(operation, CallRemoteService(&g_cardClient, operation, REMOTE_CALL_NO_WAIT, request, requestSize,
                                                         &g_cardReply, sizeof(g_cardReply.result), NULL, NULL));
}

// Opens a file. The reply's result is its descriptor.
s32 OpenCardFile(s32 port, s32 slot, const char* path, s32 openFlags)
{
    if (TrySemaphore(g_cardSemaphore) < 0) {
        return CARD_ERROR_BUSY;
    }
    if (g_cardClient.server == NULL) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_UNBOUND;
    }
    if (!path || *path == 0) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_NO_NAME;
    }
    CopyStringBounded(g_cardNameRequest.name, path, CARD_NAME_MAX);
    g_cardNameRequest.port = port;
    g_cardNameRequest.openFlags = openFlags;
    g_cardNameRequest.slot = slot;
    g_cardNameRequest.name[CARD_NAME_MAX] = 0;
    return SendCardRequest(CARD_OP_OPEN, &g_cardNameRequest, sizeof(CardNameRequest));
}

// Makes a directory, by opening its path with a flag.
s32 MakeCardDirectory(s32 port, s32 slot, const char* path)
{
    s32 result = OpenCardFile(port, slot, path, CARD_OPEN_DIRECTORY);
    if (result == 0) {
        g_cardRequestInFlight = CARD_OP_MAKE_DIRECTORY;
    }
    return result;
}

// Closes a file.
s32 CloseCardFile(s32 fd)
{
    if (TrySemaphore(g_cardSemaphore) < 0) {
        return CARD_ERROR_BUSY;
    }
    if (g_cardClient.server == NULL) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_UNBOUND;
    }
    g_cardRequest.fd = fd;
    return SendCardRequest(CARD_OP_CLOSE, &g_cardRequest, sizeof(CardRequest));
}

// The completion handler of a read: copies the unaligned head and tail of the data from the
// transfer buffer to the caller's.
void CopyCardReadReply(void* transfer)
{
    ReadHeadTail* read = (ReadHeadTail*)((u32)transfer | EE_UNCACHED);
    if (read->headSize != 0) {
        u8* dst = read->headDst;
        for (s32 i = 0; i < read->headSize; i++) {
            *dst++ = read->head[i];
        }
    }
    if (read->tailSize != 0) {
        u8* dst = read->tailDst;
        for (s32 i = 0; i < read->tailSize; i++) {
            *dst++ = read->tail[i];
        }
    }
}

// Reads size bytes of a file into a buffer.
s32 ReadCardFile(s32 fd, void* buffer, s32 size)
{
    if (TrySemaphore(g_cardSemaphore) < 0) {
        return CARD_ERROR_BUSY;
    }
    if (g_cardClient.server == NULL) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_UNBOUND;
    }
    g_cardRequest.fd = fd;
    g_cardRequest.transfer = &g_cardTransfer;
    g_cardRequest.buffer = buffer;
    g_cardRequest.size = size;
    // Out of the data cache with what the IOP writes to.
    WriteBackDataCacheRange(buffer, size);
    WriteBackDataCacheRange(&g_cardTransfer, CARD_REPLY_COPY_SIZE);
    return TrackCardRequest(CARD_OP_READ,
                            CallRemoteService(&g_cardClient, CARD_OP_READ, REMOTE_CALL_NO_WAIT, &g_cardRequest,
                                              sizeof(CardRequest), &g_cardReply, sizeof(g_cardReply.result),
                                              CopyCardReadReply, &g_cardTransfer));
}

// Writes size bytes to a file.
s32 WriteCardFile(s32 fd, const void* src, s32 size)
{
    if (TrySemaphore(g_cardSemaphore) < 0) {
        return CARD_ERROR_BUSY;
    }
    if (g_cardClient.server == NULL) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_UNBOUND;
    }
    g_cardRequest.fd = fd;
    // Up to 16 bytes travel inside the request: all of a short write, or the bytes before the
    // source's next 16-byte boundary (16 when it is aligned), so that the IOP reads aligned data.
    if (size <= (s32)sizeof(g_cardRequest.head)) {
        g_cardRequest.headSize = size;
        g_cardRequest.size = 0;
        g_cardRequest.buffer = NULL;
    } else {
        s32 headSize = (((u32)src - 1) & ~0xF) + 16 - (u32)src;
        g_cardRequest.size = size - headSize;
        g_cardRequest.headSize = headSize;
        g_cardRequest.buffer = (u8*)src + headSize;
    }
    for (u32 i = 0; i < g_cardRequest.headSize; i++) {
        g_cardRequest.head[i] = ((const u8*)src)[i];
    }
    SyncCache(CACHE_WRITE_BACK_DATA);
    return SendCardRequest(CARD_OP_WRITE, &g_cardRequest, sizeof(CardRequest));
}

// The alarm handler of WaitCardTicks.
void WakeCardWaiter(s32 id, u16 time, s32 thread)
{
    WakeThreadOrQueueWake(thread);
    SyncAndEnableInterrupts();
}

// Puts the current thread to sleep for a number of alarm ticks.
void WaitCardTicks(u16 ticks)
{
    ScheduleAlarm(ticks, WakeCardWaiter, GetCurrentThreadId());
    SleepCurrentThread();
}

// Returns 1 when the request in flight is done, 0 while it is not, -1 when there is none; waits for
// its end first unless noWait. Gives the request's operation and, once done, the server's result.
s32 SyncCardRequest(s32 noWait, s32* outOperation, s32* outResult)
{
    if (g_cardRequestInFlight == CARD_OP_NONE) {
        return -1;
    }
    s32 status = IsRemoteCallPending(&g_cardClient);
    if (!noWait && status != 0) {
        while (IsRemoteCallPending(&g_cardClient)) {
            WaitCardTicks(CARD_SYNC_POLL_TICKS);
        }
        status = 0;
    }
    status = (status == 0);     // from "pending" to "done"
    if (outOperation) {
        *outOperation = g_cardRequestInFlight;
    }
    if (status != 0) {
        g_cardRequestInFlight = CARD_OP_NONE;
        if (outResult) {
            *outResult = g_cardReply.result;
        }
        PostSemaphore(g_cardSemaphore);
    }
    return status;
}

// The completion handler of CARD_OP_GET_INFO: stores the results GetCardInfo's caller wants.
void CopyCardInfoReply(void* transfer)
{
    const CardInfo* info = (const CardInfo*)((u32)transfer | EE_UNCACHED);
    if (g_cardInfoTypeOut) {
        *g_cardInfoTypeOut = info->type;
    }
    if (g_cardInfoFreeBlocksOut) {
        *g_cardInfoFreeBlocksOut = info->freeBlocks;
    }
    if (g_cardInfoFormattedOut) {
        *g_cardInfoFormattedOut = info->formatted;
    }
}

// Asks for a card's type, its free blocks and whether it is formatted; a null pointer asks for none.
extern "C" s32 GetCardInfo(s32 port, s32 slot, s32* outType, s32* outFreeBlocks, s32* outFormatted)
{
    if (TrySemaphore(g_cardSemaphore) < 0) {
        return CARD_ERROR_BUSY;
    }
    if (g_cardClient.server == NULL) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_UNBOUND;
    }
    g_cardRequest.port = port;
    g_cardRequest.slot = slot;
    g_cardRequest.transfer = &g_cardTransfer;
    if (outType) {
        g_cardRequest.wantType = 1;
    } else {
        g_cardRequest.wantType = 0;
    }
    if (outFreeBlocks) {
        g_cardRequest.wantFreeBlocks = 1;
    } else {
        g_cardRequest.wantFreeBlocks = 0;
    }
    if (outFormatted) {
        g_cardRequest.wantFormatted = 1;
    } else {
        g_cardRequest.wantFormatted = 0;
    }
    g_cardInfoTypeOut = outType;
    g_cardInfoFreeBlocksOut = outFreeBlocks;
    g_cardInfoFormattedOut = outFormatted;
    WriteBackDataCacheRange(&g_cardTransfer, CARD_REPLY_COPY_SIZE);
    return TrackCardRequest(CARD_OP_GET_INFO,
                            CallRemoteService(&g_cardClient, CARD_OP_GET_INFO, REMOTE_CALL_NO_WAIT, &g_cardRequest,
                                              sizeof(CardRequest), &g_cardReply, sizeof(g_cardReply.result),
                                              CopyCardInfoReply, &g_cardTransfer));
}

// Lists the files a path names, up to entryCount of them; continueListing asks for those after the
// last request's. The reply's result is the number of entries.
s32 ReadCardDirectory(s32 port, s32 slot, const char* path, s32 continueListing, s32 entryCount, void* entries)
{
    if (TrySemaphore(g_cardSemaphore) < 0) {
        return CARD_ERROR_BUSY;
    }
    if (g_cardClient.server == NULL) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_UNBOUND;
    }
    if (!path || *path == 0) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_NO_NAME;
    }
    g_cardNameRequest.port = port;
    g_cardNameRequest.slot = slot;
    g_cardNameRequest.continueListing = continueListing;
    g_cardNameRequest.entryCount = entryCount;
    g_cardNameRequest.entries = entries;
    CopyStringBounded(g_cardNameRequest.name, path, CARD_NAME_MAX);
    g_cardNameRequest.name[CARD_NAME_MAX] = 0;
    if (entryCount >= 0) {
        WriteBackDataCacheRange(entries, entryCount << CARD_DIRECTORY_ENTRY_SHIFT);
    }
    return SendCardRequest(CARD_OP_READ_DIRECTORY, &g_cardNameRequest, sizeof(CardNameRequest));
}

// Formats a card.
s32 RequestCardFormat(s32 port, s32 slot)
{
    if (TrySemaphore(g_cardSemaphore) < 0) {
        return CARD_ERROR_BUSY;
    }
    if (g_cardClient.server == NULL) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_UNBOUND;
    }
    g_cardRequest.slot = slot;
    g_cardRequest.port = port;
    return SendCardRequest(CARD_OP_FORMAT, &g_cardRequest, sizeof(CardRequest));
}

// Asks how many more entries fit in a directory. The reply's result is their number.
s32 RequestCardSpaceForPath(s32 port, s32 slot, const char* path)
{
    if (TrySemaphore(g_cardSemaphore) < 0) {
        return CARD_ERROR_BUSY;
    }
    if (g_cardClient.server == NULL) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_UNBOUND;
    }
    if (!path || *path == 0) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_NO_NAME;
    }
    g_cardNameRequest.port = port;
    g_cardNameRequest.slot = slot;
    CopyStringBounded(g_cardNameRequest.name, path, CARD_NAME_MAX);
    g_cardNameRequest.name[CARD_NAME_MAX] = 0;
    return SendCardRequest(CARD_OP_GET_SPACE, &g_cardNameRequest, sizeof(CardNameRequest));
}
