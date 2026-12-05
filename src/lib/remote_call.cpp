// SPDX-License-Identifier: CC0-1.0
// An object of the kernel library from 0x1F7BE8 to 0x1F84D8, built whole (config/us/files.tsv):
// a client of the command channel to the IOP. InitRemoteCalls sets it up once (the flag
// g_remoteCallsReady, cleared again by ShutDownRemoteCalls): the record g_remoteCallState with its three pools of
// 0x40-byte packets in .bss (D_00626000, D_00626800, D_00627000, used through their uncached
// addresses) and the handlers of the commands 0x80000008 to 0x8000000C. TakeRequestPacket takes a
// free packet of the first pool and FreeRequestPacket frees it; NextReplyPacket takes the next packet of
// the reply ring; HandleRemoteCallReply, AnswerIopCall, AnswerServiceLookup and QueueServerRequest are the command
// handlers; BindRemoteService and CallRemoteService open a client and send its request; IsRemoteCallPending
// checks that a client's packet is still its own. The leftover func_001F84C0 ends the object.
#include "common.h"
#include "remote_call_client.h"
#include "semaphore_params.h"
#include "asm_func.h"
#include "functions/command_channel.h"
#include "functions/request_thread.h"

// A packet of the command channel: the channel's header, then the request. This is a request of
// this side, taken from the pool of TakeRequestPacket: its self word is its own address, and a
// pointer (CallRemoteService's code needs that store in a class of its own:
// docs/toolchain/alias-classes.md, "A store that conflicts with two classes").
struct RemoteCallPacket {
    u32 head[4];
    u32 flags;
    RemoteCallPacket* self;
    s32 id;
    u32 client;
    u32 cmd;
    s32 sendBytes;
    s32 recvAddr;
    s32 recvBytes;
    s32 wantsReply;
    s32 serverRecord;
    s32 f38;
    s32 f3C;
};

// A packet the IOP sent, and the reply to one: the same layout, with the sender's self and
// client words, which are the IOP's and plain words here (AnswerIopCall's and
// AnswerServiceLookup's code needs them in the int class).
struct IopCallPacket {
    u32 head[4];
    u32 flags;
    u32 self;
    s32 id;
    u32 client;
    u32 cmd;
    s32 f24;
    s32 f28;
    s32 f2C;
    s32 f30;
    s32 f34;
    s32 f38;
    s32 f3C;
};

// An IOP-side list the command 0x80000009 searches: groups of entries, each entry keyed by its
// first word.
struct ServiceRecord {
    u32 key;
    s32 f4;
    s32 callAddr;
    s32 fC;
    s32 f10;
    s32 f14;
    u8 f18[0x20];
    ServiceRecord* next;
};

struct ServiceGroup {
    s32 f0;
    s32 f4;
    ServiceRecord* entries;
    s32 fC;
    s32 f10;
    ServiceGroup* next;
};

// The client's state: the next packet id, the pool of request packets, the reply ring and the
// service groups of the IOP.
struct RemoteCallState {
    s32 nextId;
    RemoteCallPacket* packets;
    s32 packetCount;
    s32 fC;
    s32 f10;
    IopCallPacket* replies;
    s32 replyCount;
    RemoteCallPacket* thirdPool;
    s32 thirdPoolCount;
    s32 replyCursor;
    ServiceGroup* serviceGroups;
    s32 f2C;
    s32 f30;
    s32 f34;
    s32 f38;
    s32 f3C;
};

// A queued request of the server (QueueServerRequest): the packet's words, and at 0x40 the list it is
// queued on (its first and last entries at 0x0C and 0x10, the thread to wake at 0x00).
struct ServerRequestEntry {
    s32 threadId;
    s32 threadBusy;
    s32 f08;
    s32 firstQueued;
    s32 lastQueued;
    s32 f14;
    s32 f18;
    s32 client;             // 0x1C: the request packet's client (QueueServerRequest copies it)
    s32 senderPacket;       // 0x20: the request packet's self word, the sender's packet
    s32 cmd;                // 0x24: the request packet's command
    s32 recvAddr;
    s32 recvBytes;
    s32 wantsReply;
    s32 flags;              // 0x34: the request packet's flags word
    s32 f38;
    s32 next;
    ServerRequestEntry* list;
};

// The request packet QueueServerRequest handles: RemoteCallPacket's layout, with the entry it was
// assigned at 0x34.
struct ServerRequestPacket {
    u32 head[4];            // 0x00: the channel's header
    s32 flags;              // 0x10
    s32 self;               // 0x14: the sender's own address of the packet
    s32 id;                 // 0x18
    s32 client;             // 0x1C
    s32 cmd;                // 0x20
    s32 sendBytes;
    s32 recvAddr;
    s32 recvBytes;
    s32 wantsReply;
    ServerRequestEntry* serverEntry;
};

typedef void (*CommandHandler)(CommandPacket* packet, CommandChannel* channel);

// The kernel's system calls.
extern "C" s32 DisableInterrupts(void);
extern "C" s32 EnableInterrupts(void);
extern "C" s32 NewSemaphore(SemaphoreParams* params);
extern "C" s32 FreeSemaphore(s32 sema);
extern "C" void PostSemaphoreFromInterrupt(s32 sema);
extern "C" s32 AwaitSemaphore(s32 sema);
extern "C" void WriteBackDataCacheRange(void* data, s32 size);

// The command channel's, and this file's handlers, which InitRemoteCalls installs.
extern "C" void SetCommandHandler(s32 cmd, CommandHandler handler, void* arg);
s32 ReadIopRegister(u32 reg);
u32 WriteIopRegister(u32 reg, u32 value);
void HandleRemoteCallReply(RemoteCallPacket* reply);
void AnswerServiceLookup(IopCallPacket* src, RemoteCallState* pools);
void QueueServerRequest(ServerRequestPacket* self);
void AnswerIopCall(IopCallPacket* src, RemoteCallState* pools);

s32 g_remoteCallsReady = 0;

static u8 D_00626000[0x800];
static u8 D_00626800[0x800];
static u8 D_00627000[0x800];
static RemoteCallState g_remoteCallState;

// Sets the remote calls up once: the command channel, the three packet pools (32 packets of 0x40
// bytes each, used uncached) and the four command handlers, then tells the IOP this side is
// ready (command 0x80000002) unless it already knows.
extern "C" void InitRemoteCalls(s32 mode)
{
    DisableInterrupts();
    if (g_remoteCallsReady != 0) {
        EnableInterrupts();
        return;
    }
    g_remoteCallsReady = 1;
    EnableInterrupts();
    InitCommandChannel();
    DisableInterrupts();
    RemoteCallState* state = &g_remoteCallState;
    state->packets = (RemoteCallPacket*)((u32)D_00626000 | 0x20000000);
    state->packetCount = 0x20;
    state->fC = 0;
    state->f10 = 0;
    state->replies = (IopCallPacket*)((u32)D_00626800 | 0x20000000);
    state->replyCount = 0x20;
    state->thirdPool = (RemoteCallPacket*)((u32)D_00627000 | 0x20000000);
    state->thirdPoolCount = 0x20;
    state->replyCursor = 0;
    // The id counter is set after the pools: Sony's compiler then stores it after the pool
    // sizes (docs/TOOLCHAIN.md, "A run of stores in two alias classes").
    state->nextId = 1;
    SetCommandHandler(0x80000008, (CommandHandler)HandleRemoteCallReply, state);
    SetCommandHandler(0x80000009, (CommandHandler)AnswerServiceLookup, state);
    SetCommandHandler(0x8000000A, (CommandHandler)QueueServerRequest, state);
    SetCommandHandler(0x8000000C, (CommandHandler)AnswerIopCall, state);
    EnableInterrupts();
    // First time since the IOP started: announce, and wait for its answer.
    if (ReadIopRegister(0x80000002) != 0) {
        return;
    }
    RemoteCallPacket* packet = (RemoteCallPacket*)D_00626000 + 1;
    packet->head[3] = 1;
    SendCommand(0x80000002, packet, 0x10, 0, 0, 0);
    while (GetChannelWord(0) == 0) {
    }
    WriteIopRegister(0x80000002, 1);
}

// Shuts the command channel down (ShutDownCommandChannel) and clears g_remoteCallsReady (ResetIop
// calls it).
void ShutDownRemoteCalls(void)
{
    ShutDownCommandChannel();
    g_remoteCallsReady = 0;
}

// With interrupts disabled, marks the first free packet of the pool in use, gives it the next id
// and returns it, or 0 when none is free.
RemoteCallPacket* TakeRequestPacket(RemoteCallState* self)
{
    DisableInterrupts();
    s32 count = self->packetCount;
    s32 index = 0;
    RemoteCallPacket* item = self->packets;
    if (count > 0) {
        do {
            if ((item->flags & 1) == 0) {
                item->flags = (index << 16) | 5;
                s32 id;
                self->nextId++;
                if (self->nextId == 1) {
                    id = self->nextId++;
                } else {
                    id = self->nextId;
                }
                item->self = item;
                item->id = id;
                EnableInterrupts();
                return item;
            }
            index++;
            item++;
        } while (index < count);
    }
    EnableInterrupts();
    return 0;
}

// Clears a packet's id and its in-use bit.
void FreeRequestPacket(RemoteCallPacket* packet)
{
    packet->id = 0;
    packet->flags &= ~1u;
}

// Returns the next packet of the reply ring, wrapping at its count.
IopCallPacket* NextReplyPacket(RemoteCallState* state)
{
    s32 index = state->replyCursor % state->replyCount;
    s32 off = index << 6;
    state->replyCursor = index + 1;
    return (IopCallPacket*)((u8*)state->replies + off);
}

// The handler of the IOP's replies: runs the client's callback for 0x8000000A, copies the found
// service for 0x80000009, signals the waiting client's semaphore and frees its packet.
void HandleRemoteCallReply(RemoteCallPacket* reply)
{
    RemoteCallClient* client;
    u32 cmd = reply->cmd;
    // By the command answered: a call (run its end callback), a lookup (keep the service found),
    // or another.
    if (cmd == 0x8000000A) goto call_path;
    if (cmd > 0x8000000A) {
        client = (RemoteCallClient*)reply->client;
        goto after;
    }
    if (cmd == 0x80000009) goto set_fields;
    client = (RemoteCallClient*)reply->client;
    goto after;
call_path:
    client = (RemoteCallClient*)reply->client;
    if (client->callback != 0) {
        ((RemoteCallEndFn)client->callback)((void*)client->callbackArg);
        client = (RemoteCallClient*)reply->client;
    }
    goto after;
set_fields:
    client = (RemoteCallClient*)reply->client;
    client->server = reply->sendBytes;
    client->callAddr = reply->recvAddr;
    client->f18 = reply->recvBytes;
after:
    s32 sema = client->sema;
    if (sema >= 0) PostSemaphoreFromInterrupt(sema);
    FreeRequestPacket(client->packet.ptr);
    client->packet.ptr = 0;
}

// Answers an IOP call with a 0x8000000C packet from the reply ring through
// SendCommandFromInterrupt.
void AnswerIopCall(IopCallPacket* src, RemoteCallState* pools)
{
    IopCallPacket* reply = NextReplyPacket(pools);
    u32 sender = src->self;
    u32 client = src->client;
    reply->self = sender;
    reply->client = client;
    reply->cmd = 0x8000000C;
    SendCommandFromInterrupt(0x80000008, reply, 0x40, (void*)src->cmd, src->f24, src->f28);
}

// Walks the groups of services in g_remoteCallState and returns the entry whose first word is the
// key, or 0.
ServiceRecord* FindRemoteService(u32 key, RemoteCallState* pools)
{
    ServiceGroup* group = pools->serviceGroups;
    while (group) {
        ServiceRecord* entry = group->entries;
        while (entry) {
            if (entry->key == key) return entry;
            entry = entry->next;
        }
        group = group->next;
    }
    return 0;
}

// Answers a 0x80000009 lookup with the entry FindRemoteService finds (or zeros) through
// SendCommandFromInterrupt.
void AnswerServiceLookup(IopCallPacket* src, RemoteCallState* pools)
{
    IopCallPacket* reply = NextReplyPacket(pools);
    u32 sender = src->self;
    u32 client = src->client;
    reply->self = sender;
    reply->client = client;
    reply->cmd = 0x80000009;
    ServiceRecord* service = FindRemoteService(src->cmd, pools);
    if (service == 0) {
        reply->f24 = 0;
        reply->f28 = 0;
        reply->f2C = 0;
    } else {
        reply->f24 = (s32)service;
        reply->f28 = service->callAddr;
        reply->f2C = service->f14;
    }
    SendCommandFromInterrupt(0x80000008, reply, 0x40, 0, 0, 0);
}

// Binds a client to the IOP service cmd: sends the lookup (0x80000009) and, unless mode bit 1
// asks for no waiting, waits on a semaphore for the reply. 0, or -1 no packet, -2 not sent,
// -3 no semaphore.
extern "C" s32 BindRemoteService(RemoteCallClient* self, u32 cmd, s32 mode)
{
    SemaphoreParams params;
    RemoteCallPacket* packet;
    s32 sema;

    self->f10 = 0;
    self->server = 0;
    packet = TakeRequestPacket(&g_remoteCallState);
    if (packet == 0) return -1;
    // The id is read before the client's packet word is written: that word is a union member,
    // whose store holds every later load (docs/toolchain/alias-classes.md, "A store that
    // conflicts with two classes").
    s32 id = packet->id;
    self->packet.ptr = packet;
    self->id = id;
    packet->cmd = cmd;
    packet->self = packet;
    packet->client = (u32)self;
    if ((mode & 1) == 0) {
        params.initCount = 0;
        params.maxCount = 1;
        sema = NewSemaphore(&params);
        self->sema = sema;
        if (sema < 0) {
            FreeRequestPacket(packet);
            return -3;
        }
        if (SendCommand(0x80000009, packet, 0x40, 0, 0, 0) == 0) {
            FreeRequestPacket(packet);
            FreeSemaphore(self->sema);
            return -2;
        }
        AwaitSemaphore(self->sema);
        FreeSemaphore(self->sema);
        return 0;
    }
    self->sema = -1;
    if (SendCommand(0x80000009, packet, 0x40, 0, 0, 0) != 0) {
        return 0;
    }
    FreeRequestPacket(packet);
    return -2;
}

// Appends an incoming request to its server's list and, when the server's thread is idle, wakes it
// with QueueThreadRequest.
void QueueServerRequest(ServerRequestPacket* self)
{
    ServerRequestEntry* entry = self->serverEntry;
    ServerRequestEntry* list = entry->list;
    if (list->firstQueued == 0) {
        list->firstQueued = (s32)entry;
    } else {
        ((ServerRequestEntry*)list->lastQueued)->next = (s32)entry;
    }
    list->lastQueued = (s32)entry;
    s32 sender = self->self;
    s32 client = self->client;
    entry->senderPacket = sender;
    entry->client = client;
    entry->cmd = self->cmd;
    entry->firstQueued = self->sendBytes;
    entry->recvAddr = self->recvAddr;
    entry->recvBytes = self->recvBytes;
    entry->wantsReply = self->wantsReply;
    entry->flags = self->flags;
    if (list->threadId < 0) {
        return;
    }
    if (list->threadBusy != 0) {
        return;
    }
    QueueThreadRequest(list->threadId);
}

// Calls the client's service with the command cmd: send bytes go out, recv bytes come back. Mode
// bit 2 skips writing the data cache back; mode bit 1 returns at once (callback runs on the
// reply), else it waits on a semaphore. Returns as BindRemoteService does.
extern "C" s32 CallRemoteService(RemoteCallClient* self, s32 cmd, s32 mode, void* send, s32 sendSize, void* recv, s32 recvSize,
                      RemoteCallEndFn callback, void* callbackArg)
{
    SemaphoreParams params;
    RemoteCallPacket* packet;
    s32 sema;

    packet = TakeRequestPacket(&g_remoteCallState);
    if (packet == 0) return -1;
    // As in BindRemoteService, the id is read before the client's packet word is written.
    s32 id = packet->id;
    self->packet.ptr = packet;
    self->id = id;
    self->callback = (u32)callback;
    self->callbackArg = (s32)callbackArg;
    packet->cmd = cmd;
    packet->sendBytes = sendSize;
    packet->recvAddr = (s32)recv;
    packet->recvBytes = recvSize;
    packet->self = packet;
    packet->serverRecord = self->server;
    packet->client = (u32)self;
    if ((mode & 2) == 0) {
        // Make the buffers visible to the IOP's DMA.
        if (send == recv) {
            WriteBackDataCacheRange(send, sendSize < recvSize ? recvSize : sendSize);
        } else {
            if (sendSize > 0) WriteBackDataCacheRange(send, sendSize);
            if (recvSize > 0) WriteBackDataCacheRange(recv, recvSize);
        }
    }
    if (mode & 1) {
        if (callback == 0) {
            packet->wantsReply = 0;
        } else {
            packet->wantsReply = 1;
        }
        self->sema = -1;
        if (SendCommand(0x8000000A, packet, 0x40, send, self->callAddr, sendSize) != 0) {
            return 0;
        }
        FreeRequestPacket(packet);
        return -2;
    }
    params.initCount = 0;
    params.maxCount = 1;
    sema = NewSemaphore(&params);
    self->sema = sema;
    if (sema < 0) {
        FreeRequestPacket(packet);
        return -3;
    }
    packet->wantsReply = 1;
    if (SendCommand(0x8000000A, packet, 0x40, send, self->callAddr, sendSize) == 0) {
        FreeSemaphore(self->sema);
        FreeRequestPacket(packet);
        return -2;
    }
    AwaitSemaphore(self->sema);
    FreeSemaphore(self->sema);
    return 0;
}

// Whether the client's call is still in flight: its packet is still its own and still in use.
extern "C" s32 IsRemoteCallPending(RemoteCallClient* self)
{
    RemoteCallPacket* packet = self->packet.ptr;
    if (packet != 0 && self->id == packet->id) {
        u32 inUse = packet->flags & 1;
        if (inUse != 0) goto yes;
    }
    return 0;
yes:
    return 1;
}

LINKER_REMNANT(func_001F84C0);
