// SPDX-License-Identifier: CC0-1.0
// The memory card library's client, the whole object, 0x2093F0-0x20A190 (layout/us/files.tsv):
// the binding to the IOP's memory card server and its version checks (InitMemoryCardClient), the calls
// that each send one request to the server through the SIF remote call (CallRemoteService) and record
// it as the one in flight (g_cardRequestInFlight), the wait for its end (SyncCardRequest), and the two
// completion handlers that copy the server's results out of uncached memory (CopyCardReadReply,
// CopyCardInfoReply). Its .rodata is the binding's three messages and a fourth no code reads (the
// message of a function the linker stripped); its .data the library's identification string, the
// request in flight and the semaphore; its .bss the client record, the result pointers, and the
// 64-byte aligned request, name, transfer and reply buffers. The bytes of the stripped functions'
// last words (func_002095A8, ...) are linker remnants. Written for
// this project from retail's code.
#include "common.h"
#include "asm_functions.h"
#include "asm_func.h"
#include "system.h"
#include "ee_registers.h"
#include "remote_call_client.h"
#include "semaphore_params.h"
#include "functions/request_thread.h"

// The memory card server's service id on the IOP (mcserv.irx).
#define CARD_SERVICE_ID 0x80000400
// The oldest server (mcserv.irx) and card manager (mcman.irx) releases the client accepts.
#define CARD_MIN_SERVER_VERSION 0x20A
#define CARD_MIN_MANAGER_VERSION 0x20E
// The spins between two binding attempts while the IOP's server is not up yet.
#define CARD_BIND_RETRY_SPINS 0x100000
// The longest name a request carries (its buffer holds one more byte, the terminator).
#define CARD_NAME_MAX 0x3FF
// The open flag that makes a directory instead of a file.
#define CARD_OPEN_DIRECTORY 0x40
// The size of an entry a directory read writes, as a shift (64 bytes).
#define CARD_DIRECTORY_ENTRY_SHIFT 6
// The transfer buffer's part a completion handler reads (written back before each request).
#define CARD_REPLY_COPY_SIZE 0xC0
// SyncCardRequest's poll interval, in alarm ticks.
#define CARD_SYNC_POLL_TICKS 60

// The server's operations; the tag each call records in g_cardRequestInFlight (SyncCardRequest's
// outRequest) is its operation, but for the directory made through the open operation.
enum CardOperation {
    CARD_OP_NONE = 0,               // no request in flight
    CARD_OP_GET_INFO = 1,
    CARD_OP_OPEN = 2,
    CARD_OP_CLOSE = 3,
    CARD_OP_READ = 5,
    CARD_OP_WRITE = 6,
    CARD_OP_MAKE_DIRECTORY = 0xB,   // a tag only: sent as CARD_OP_OPEN
    CARD_OP_READ_DIRECTORY = 0xD,
    CARD_OP_FORMAT = 0x10,
    CARD_OP_GET_SPACE = 0x12,
    CARD_OP_GET_VERSIONS = 0xFE,
};

// CallRemoteService's modes: wait for the reply, or return at once and let the reply end later.
#define CARD_CALL_WAIT 0
#define CARD_CALL_NO_WAIT 1

// The client's own results (the server's are its replies' result words).
#define CARD_ERROR_CALL_FAILED_BASE 100  // subtracted from a failed binding call's result
#define CARD_ERROR_UNBOUND (-100)        // not bound to the server
#define CARD_ERROR_SERVER_TOO_OLD (-120)
#define CARD_ERROR_MANAGER_TOO_OLD (-121)
#define CARD_ERROR_BUSY (-200)           // another request holds the semaphore
#define CARD_ERROR_NO_NAME (-210)        // a null or empty name

// The request sent to the server: 0x30 bytes, of which each command fills the words it uses.
// The read and close commands send the file's descriptor first; the read adds its length and the
// buffer and reply table.
struct CardReadRequest {
    s32 fd;           // 0x00
    u8 pad04[8];
    s32 size;         // 0x0C: the length asked for
    u8 pad10[8];
    void* buf;        // 0x18: the buffer the IOP fills
    void* tab;        // 0x1C: the reply table the completion handler reads
};
// The write sends the first bytes (up to 16, to align the rest) inside the request, and the
// address and length of the rest.
struct CardWriteRequest {
    s32 fd;           // 0x00
    u8 pad04[8];
    s32 restSize;     // 0x0C: the bytes after the head
    u8 pad10[4];
    u32 headSize;     // 0x14: the bytes carried in head
    s32 restAddr;     // 0x18: the address the IOP reads the rest from
    u8 pad1C[4];
    u8 head[16];      // 0x20
};
// The query of a card's information: which of its three results (the card's type, its free
// blocks, whether it is formatted; PollMemoryCard's names) the caller wants, and where the server
// writes them.
struct CardInfoRequest {
    s32 f00;          // 0x00: not set here; sent as an earlier request left it
    s32 port;         // 0x04
    s32 slot;         // 0x08
    s32 wantFormatted;  // 0x0C: 1 when the caller gave a destination for the formatted flag
    s32 wantFreeBlocks; // 0x10: the same for the free block count
    s32 wantType;       // 0x14: the same for the card's type
    s32 f18;          // 0x18: the same
    s32 table;        // 0x1C: the address of the transfer buffer
};
struct CardFormatRequest {
    s32 f0;           // 0x00: not set here; sent as an earlier request left it
    s32 port;         // 0x04
    s32 slot;         // 0x08
};
union CardRequest {
    CardReadRequest read;
    CardWriteRequest write;
    CardInfoRequest info;
    CardFormatRequest format;
    u8 bytes[0x30];
};

// A request that carries a name: five words, then the name.
struct CardNameRequest {
    s32 port;         // 0x00
    s32 slot;         // 0x04
    s32 openFlags;    // 0x08: the open flags; for a directory read, 1 to go on with the previous
                      // listing (ListMemoryCardDirectory)
    s32 entryCount;   // 0x0C: the entries a directory read asks for
    s32 entries;      // 0x10: the address the IOP writes the entries to
    char name[0x400]; // 0x14
};

// The server's reply: the result of the call, then the versions in the binding's reply.
struct CardReply {
    s32 result;           // 0x00
    s32 serverVersion;    // 0x04
    s32 managerVersion;   // 0x08
    u8 pad0C[0x34];
};

// What the server leaves in the transfer buffer for a read's completion handler: the bytes of the
// destination's unaligned head and tail, which the IOP cannot write to cached memory itself, each
// with its length and the address it is copied to.
struct CardReplyCopy {
    s32 headSize;
    s32 tailSize;
    u8* headDst;
    u8* tailDst;
    u8 head[0x40];
    u8 tail[0x40];
};

// The kernel and library calls the client makes, and its own wait, called before its definition.
extern "C" s32 NewSemaphore(SemaphoreParams* r);
extern "C" s32 AwaitSemaphore(s32 sema);
extern "C" s32 TrySemaphore(s32 sema);
extern "C" s32 PostSemaphore(s32 sema);
extern "C" void InitRemoteCalls(s32 mode);
extern "C" s32 PrintFormatted(const char* fmt, ...);
extern "C" void WriteBackDataCacheRange(void* a, s32 b);
extern "C" void SyncDataCache(s32 a);
extern "C" s32 GetCurrentThreadId(void);
extern "C" void ScheduleAlarm(s32 id, void (*cb)(s32 id, u16 time, s32 thread), s32 ctx);
void SleepCurrentThread(void);
s32 SyncCardRequest(s32 noWait, s32* outRequest, s32* outResult);

// The library's identification string, 16 characters without a terminator.
char g_cardLibraryIdentification[16] = { 'P', 's', 'I', 'I', 'l', 'i', 'b', 'm', 'c', ' ', ' ', ' ', '2', '4', '3', '0' };

// The request in flight (0 when none) and the semaphore that serializes the requests.
s32 g_cardRequestInFlight = 0;
s32 g_cardSemaphore = -1;

// The remote call's client record, bound to the server.
static RemoteCallClient g_cardClient __attribute__((aligned(64)));
// Where CopyCardInfoReply stores the results of the request GetCardInfo sent: the card's type,
// its free blocks and its formatted flag.
static u32* g_cardInfoTypeOut;
static u32* g_cardInfoFreeBlocksOut;
static u32* g_cardInfoFormattedOut;
// A 64-byte aligned buffer no code reads: the data of a function the linker stripped.
static u8 D_0062AD80[0x40] __attribute__((aligned(64)));

// The request sent to the server.
static CardRequest g_cardRequestBuffer __attribute__((aligned(64)));

// The request that carries a name.
static CardNameRequest g_cardPathRequestBuffer;

// The transfer buffer the completion handlers read: a read's unaligned head and tail bytes
// (CopyCardReadReply), the card information's words (CopyCardInfoReply).
static u8 g_cardTransferBuffer[0x10C0] __attribute__((aligned(64)));

// The server's reply.
static CardReply g_cardReplyBuffer __attribute__((aligned(64)));

// Binds the memory card client to the IOP's server and checks the server's and the card manager's
// versions, printing its messages (InitMemoryCardSystem calls it). Gives the versions call's
// result, or a CARD_ERROR_* value.
s32 InitMemoryCardClient(void)
{
    // The semaphore lets one request at a time through; it is made on the first call only.
    if (g_cardSemaphore < 0) {
        SemaphoreParams params;
        params.option = 0;
        params.initCount = 1;
        params.maxCount = 1;
        g_cardSemaphore = NewSemaphore(&params);
    }
    // End any request still in flight, then bind, polling until the IOP's server is up.
    SyncCardRequest(0, 0, 0);
    AwaitSemaphore(g_cardSemaphore);
    InitRemoteCalls(0);
    for (;;) {
        if (BindRemoteService(&g_cardClient, CARD_SERVICE_ID, 0) < 0) {
            PrintFormatted("bind error libmc \n");
            for (;;) {
            }
        }
        if (g_cardClient.server != 0) {
            break;
        }
        for (s32 spin = CARD_BIND_RETRY_SPINS; spin != 0; spin--) {
        }
    }
    // Ask the server and the card manager for their versions (a reply of three words).
    s32 result = CallRemoteService(&g_cardClient, CARD_OP_GET_VERSIONS, CARD_CALL_WAIT, &g_cardRequestBuffer, sizeof(CardRequest), &g_cardReplyBuffer, 3 * sizeof(s32), 0, 0);
    PostSemaphore(g_cardSemaphore);
    if (result < 0) {
        g_cardClient.server = 0;
        return result - CARD_ERROR_CALL_FAILED_BASE;
    }
    if (g_cardReplyBuffer.serverVersion < CARD_MIN_SERVER_VERSION) {
        PrintFormatted("libmc: too old release of mcserv.irx\n");
        g_cardClient.server = 0;
        return CARD_ERROR_SERVER_TOO_OLD;
    }
    if (g_cardReplyBuffer.managerVersion < CARD_MIN_MANAGER_VERSION) {
        PrintFormatted("libmc: too old release of mcman.irx\n");
        g_cardClient.server = 0;
        return CARD_ERROR_MANAGER_TOO_OLD;
    }
    return g_cardReplyBuffer.result;
}

// The message of a function the linker stripped.
extern const char g_cardNewCardFailureMessage[] = "sceMcUdCheckNewCard RPC faild\n";

LINKER_REMNANT(func_002095A8);

// Sends the card server the open request for a path with a port, slot and open flags and records
// it in flight (OpenMemoryCardFile calls it). Each request takes the semaphore without waiting;
// it stays held until SyncCardRequest sees the reply, or is given back at once when the request
// is refused.
s32 OpenCardFile(s32 port, s32 slot, const char* path, s32 openFlags)
{
    if (TrySemaphore(g_cardSemaphore) < 0) {
        return CARD_ERROR_BUSY;
    }
    RemoteCallClient* client = &g_cardClient;
    if (client->server == 0) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_UNBOUND;
    }
    if (path == 0 || *path == 0) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_NO_NAME;
    }
    // Copy the name, then fill the five words before it.
    char* name = g_cardPathRequestBuffer.name;
    CopyStringBounded(name, path, CARD_NAME_MAX);
    CardNameRequest* request = (CardNameRequest*)(name - offsetof(CardNameRequest, name));
    request->port = port;
    request->openFlags = openFlags;
    request->slot = slot;
    request->name[CARD_NAME_MAX] = 0;
    s32 result = CallRemoteService(client, CARD_OP_OPEN, CARD_CALL_NO_WAIT, request, sizeof(CardNameRequest), &g_cardReplyBuffer, sizeof(s32), 0, 0);
    if (result == 0) {
        g_cardRequestInFlight = CARD_OP_OPEN;
    } else {
        PostSemaphore(g_cardSemaphore);
    }
    return result;
}

// Opens the path with the directory flag, which makes a directory (CreateMemoryCardDirectory calls
// it), and records the request as a directory's.
s32 MakeCardDirectory(s32 port, s32 slot, const char* path)
{
    s32 result = OpenCardFile(port, slot, path, CARD_OPEN_DIRECTORY);
    if (result == 0) {
        g_cardRequestInFlight = CARD_OP_MAKE_DIRECTORY;
    }
    return result;
}

// Sends the card server the close request for a file descriptor (CloseMemoryCardFile calls it).
s32 CloseCardFile(s32 fd)
{
    if (TrySemaphore(g_cardSemaphore) < 0) {
        return CARD_ERROR_BUSY;
    }
    RemoteCallClient* client = &g_cardClient;
    if (client->server == 0) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_UNBOUND;
    }
    g_cardRequestBuffer.read.fd = fd;
    s32 result = CallRemoteService(client, CARD_OP_CLOSE, CARD_CALL_NO_WAIT, &g_cardRequestBuffer, sizeof(CardRequest), &g_cardReplyBuffer, sizeof(s32), 0, 0);
    if (result == 0) {
        g_cardRequestInFlight = CARD_OP_CLOSE;
    } else {
        PostSemaphore(g_cardSemaphore);
    }
    return result;
}

LINKER_REMNANT(func_002097D8);

// A read's completion handler: copies the destination's unaligned head and tail bytes, which the
// server leaves in the transfer buffer, into the caller's buffer, reading them through uncached
// memory.
void CopyCardReadReply(CardReplyCopy* reply)
{
    CardReplyCopy* uncached = (CardReplyCopy*)((u32)reply | EE_UNCACHED);
    if (uncached->headSize) {
        u8* dst = uncached->headDst;
        for (s32 i = 0; i < uncached->headSize; i++) {
            *dst++ = uncached->head[i];
        }
    }
    if (uncached->tailSize) {
        u8* dst = uncached->tailDst;
        for (s32 i = 0; i < uncached->tailSize; i++) {
            *dst++ = uncached->tail[i];
        }
    }
}

// Sends the card server a read request of size bytes into buf for a file descriptor
// (ReadMemoryCardFile calls it); CopyCardReadReply finishes it.
s32 ReadCardFile(s32 fd, void* buf, s32 size)
{
    if (TrySemaphore(g_cardSemaphore) < 0) {
        return CARD_ERROR_BUSY;
    }
    RemoteCallClient* client = &g_cardClient;
    if (client->server == 0) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_UNBOUND;
    }
    void* replyCopy = g_cardTransferBuffer;
    CardReadRequest* request = &g_cardRequestBuffer.read;
    request->fd = fd;
    request->tab = replyCopy;
    request->buf = buf;
    request->size = size;
    // Write the destination and the reply table back to memory before the IOP writes to them.
    WriteBackDataCacheRange(buf, size);
    WriteBackDataCacheRange(replyCopy, CARD_REPLY_COPY_SIZE);
    s32 result = CallRemoteService(client, CARD_OP_READ, CARD_CALL_NO_WAIT, request, sizeof(CardRequest), &g_cardReplyBuffer, sizeof(s32), (RemoteCallEndFn)CopyCardReadReply, replyCopy);
    if (result == 0) {
        g_cardRequestInFlight = CARD_OP_READ;
    } else {
        PostSemaphore(g_cardSemaphore);
    }
    return result;
}

// Sends the card server a write request of size bytes from src for a file descriptor
// (WriteMemoryCardFile calls it).
s32 WriteCardFile(s32 fd, const void* src, s32 size)
{
    if (TrySemaphore(g_cardSemaphore) < 0) {
        return CARD_ERROR_BUSY;
    }
    if (g_cardClient.server == 0) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_UNBOUND;
    }
    g_cardRequestBuffer.write.fd = fd;
    // Up to 16 bytes travel inside the request. A longer write puts the bytes up to the source's
    // next 16-byte boundary there and leaves the aligned rest for the IOP to read by address.
    if (size <= (s32)sizeof(g_cardRequestBuffer.write.head)) {
        g_cardRequestBuffer.write.headSize = size;
        g_cardRequestBuffer.write.restSize = 0;
        g_cardRequestBuffer.write.restAddr = 0;
    } else {
        // The head runs from src to the next multiple of 16 above src - 1 (16 bytes when src is
        // aligned).
        u32 lo = (u32)src - 16;
        s32 headSize = (((u32)src - 1) & ~0xF) - lo;
        g_cardRequestBuffer.write.restSize = size - headSize;
        g_cardRequestBuffer.write.headSize = headSize;
        g_cardRequestBuffer.write.restAddr = (u32)src + headSize;
    }
    for (u32 i = 0; i < g_cardRequestBuffer.write.headSize; i++) {
        g_cardRequestBuffer.write.head[i] = ((const u8*)src)[i];
    }
    // Write the cache back so that the IOP reads the rest from memory.
    SyncDataCache(0);
    s32 result = CallRemoteService(&g_cardClient, CARD_OP_WRITE, CARD_CALL_NO_WAIT, &g_cardRequestBuffer, sizeof(CardRequest), &g_cardReplyBuffer, sizeof(s32), 0, 0);
    if (result == 0) {
        g_cardRequestInFlight = CARD_OP_WRITE;
    } else {
        PostSemaphore(g_cardSemaphore);
    }
    return result;
}

// The alarm handler of WaitCardTicks: wakes the waiting thread and ends the handler.
void WakeCardWaiter(s32 id, u16 time, s32 thread)
{
    WakeThreadOrQueueWake(thread);
    SyncAndEnableInterrupts();
}

// Arms an alarm of a number of ticks that wakes the current thread and sleeps until it does.
void WaitCardTicks(u16 ticks)
{
    ScheduleAlarm(ticks, WakeCardWaiter, GetCurrentThreadId());
    SleepCurrentThread();
}

// Tells whether the request in flight is done (1) or not (0), -1 when there is none; with noWait
// zero it first waits for it, polling every CARD_SYNC_POLL_TICKS. Gives the request's tag in
// outRequest and, once done, the server's result in outResult and the semaphore back.
s32 SyncCardRequest(s32 noWait, s32* outRequest, s32* outResult)
{
    s32 done;
    if (g_cardRequestInFlight == CARD_OP_NONE) {
        return -1;
    }
    // The variable holds "pending" until the comparison turns it into "done".
    done = IsRemoteCallPending(&g_cardClient);
    if (noWait == 0 && done != 0) {
        while (IsRemoteCallPending(&g_cardClient) != 0) {
            WaitCardTicks(CARD_SYNC_POLL_TICKS);
        }
        done = 0;
    }
    done = (done == 0);
    if (outRequest != 0) {
        *outRequest = g_cardRequestInFlight;
    }
    if (done != 0) {
        g_cardRequestInFlight = CARD_OP_NONE;
        if (outResult != 0) {
            *outResult = g_cardReplyBuffer.result;
        }
        PostSemaphore(g_cardSemaphore);
    }
    return done;
}

// The information request's completion handler: copies the card information's words out of
// uncached memory to where GetCardInfo was asked to put them.
void CopyCardInfoReply(u32 base)
{
    const u32* reply = (const u32*)(base | EE_UNCACHED);
    if (g_cardInfoTypeOut) *g_cardInfoTypeOut = reply[0];
    if (g_cardInfoFreeBlocksOut) *g_cardInfoFreeBlocksOut = reply[1];
    if (g_cardInfoFormattedOut) *g_cardInfoFormattedOut = reply[0x24];
}

// Sends the card server the information request for a port and slot with three pointers for its
// results, the card's type, its free blocks and its formatted flag (PollMemoryCard and
// GetMemoryCardFreeBytes call it); CopyCardInfoReply stores them. A null pointer asks for none.
s32 GetCardInfo(s32 port, s32 slot, s32* outType, s32* outFreeBlocks, s32* outFormatted)
{
    if (TrySemaphore(g_cardSemaphore) < 0) {
        return CARD_ERROR_BUSY;
    }
    if (g_cardClient.server == 0) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_UNBOUND;
    }
    // Ask only for the results the caller has somewhere to put.
    g_cardRequestBuffer.info.port = port;
    g_cardRequestBuffer.info.slot = slot;
    g_cardRequestBuffer.info.table = (s32)g_cardTransferBuffer;
    if (outType) {
        g_cardRequestBuffer.info.wantType = 1;
    } else {
        g_cardRequestBuffer.info.wantType = 0;
    }
    if (outFreeBlocks) {
        g_cardRequestBuffer.info.wantFreeBlocks = 1;
    } else {
        g_cardRequestBuffer.info.wantFreeBlocks = 0;
    }
    if (outFormatted) {
        g_cardRequestBuffer.info.wantFormatted = 1;
    } else {
        g_cardRequestBuffer.info.wantFormatted = 0;
    }
    g_cardInfoTypeOut = (u32*)outType;
    g_cardInfoFreeBlocksOut = (u32*)outFreeBlocks;
    g_cardInfoFormattedOut = (u32*)outFormatted;
    WriteBackDataCacheRange(g_cardTransferBuffer, CARD_REPLY_COPY_SIZE);
    s32 result = CallRemoteService(&g_cardClient, CARD_OP_GET_INFO, CARD_CALL_NO_WAIT, &g_cardRequestBuffer, sizeof(CardRequest), &g_cardReplyBuffer, sizeof(s32), (RemoteCallEndFn)CopyCardInfoReply, g_cardTransferBuffer);
    if (result == 0) {
        g_cardRequestInFlight = CARD_OP_GET_INFO;
    } else {
        PostSemaphore(g_cardSemaphore);
    }
    return result;
}

LINKER_REMNANT(func_00209E40);

// Sends the card server the directory request for a path into a table of entryCount entries
// (ListMemoryCardDirectory and LoadMemoryCardSaveSlots call it); continueListing asks for the
// entries after those the previous request gave. The reply's result is the number of entries.
s32 ReadCardDirectory(s32 port, s32 slot, const char* name, s32 continueListing, s32 entryCount, void* entries)
{
    if (TrySemaphore(g_cardSemaphore) < 0) {
        return CARD_ERROR_BUSY;
    }
    RemoteCallClient* client = &g_cardClient;
    if (g_cardClient.server == 0) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_UNBOUND;
    }
    if (name == 0 || *name == 0) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_NO_NAME;
    }
    // The request with its name; the entries are written back so the IOP fills them in memory.
    CardNameRequest* request = &g_cardPathRequestBuffer;
    request->port = port;
    request->slot = slot;
    request->openFlags = continueListing;
    request->entryCount = entryCount;
    request->entries = (s32)entries;
    CopyStringBounded(request->name, name, CARD_NAME_MAX);
    request->name[CARD_NAME_MAX] = 0;
    if (entryCount >= 0) {
        WriteBackDataCacheRange(entries, entryCount << CARD_DIRECTORY_ENTRY_SHIFT);
    }
    s32 result = CallRemoteService(client, CARD_OP_READ_DIRECTORY, CARD_CALL_NO_WAIT, request, sizeof(CardNameRequest), &g_cardReplyBuffer, sizeof(s32), 0, 0);
    if (result == 0) {
        g_cardRequestInFlight = CARD_OP_READ_DIRECTORY;
    } else {
        PostSemaphore(g_cardSemaphore);
    }
    return result;
}

LINKER_REMNANT(func_00209FA0);

// Sends the card server the format request for a port and slot (FormatMemoryCard calls it).
s32 RequestCardFormat(s32 port, s32 slot)
{
    if (TrySemaphore(g_cardSemaphore) < 0) {
        return CARD_ERROR_BUSY;
    }
    if (g_cardClient.server == 0) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_UNBOUND;
    }
    g_cardRequestBuffer.format.slot = slot;
    g_cardRequestBuffer.format.port = port;
    s32 result = CallRemoteService(&g_cardClient, CARD_OP_FORMAT, CARD_CALL_NO_WAIT, &g_cardRequestBuffer, sizeof(CardRequest), &g_cardReplyBuffer, sizeof(s32), 0, 0);
    if (result == 0) {
        g_cardRequestInFlight = CARD_OP_FORMAT;
    } else {
        PostSemaphore(g_cardSemaphore);
    }
    return result;
}

LINKER_REMNANT(func_0020A070);

// Sends the card server the space request for a port, slot and path, the blocks a file there
// needs (CreateMemoryCardSaveFiles calls it).
s32 RequestCardSpaceForPath(s32 port, s32 slot, const char* path)
{
    if (TrySemaphore(g_cardSemaphore) < 0) {
        return CARD_ERROR_BUSY;
    }
    RemoteCallClient* client = &g_cardClient;
    if (client->server == 0) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_UNBOUND;
    }
    if (path == 0 || *path == 0) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_NO_NAME;
    }
    // The request with its name, cut at CARD_NAME_MAX characters.
    CardNameRequest* request = &g_cardPathRequestBuffer;
    request->port = port;
    request->slot = slot;
    CopyStringBounded(request->name, path, CARD_NAME_MAX);
    request->name[CARD_NAME_MAX] = 0;
    s32 result = CallRemoteService(client, CARD_OP_GET_SPACE, CARD_CALL_NO_WAIT, request, sizeof(CardNameRequest), &g_cardReplyBuffer, sizeof(s32), 0, 0);
    if (result == 0) {
        g_cardRequestInFlight = CARD_OP_GET_SPACE;
    } else {
        PostSemaphore(g_cardSemaphore);
    }
    return result;
}
