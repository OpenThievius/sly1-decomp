// SPDX-License-Identifier: CC0-1.0
// An object of the kernel library from 0x1F7BE8 to 0x1F84D8, built whole (layout/us/files.tsv):
// a client of the command channel to the IOP. InitRemoteCalls sets it up once (the flag
// g_remoteCallsReady, cleared again by ShutDownRemoteCalls): the record g_remoteCallState with its three pools of
// 0x40-byte packets in .bss (g_remoteRequestPackets, g_remoteReplyPackets, g_remoteThirdPackets, used through their uncached
// addresses) and the handlers of the commands 0x80000008 to 0x8000000C. TakeRequestPacket takes a
// free packet of the first pool and FreeRequestPacket frees it; NextReplyPacket takes the next packet of
// the reply ring; HandleRemoteCallReply, AnswerIopCall, AnswerServiceLookup and QueueServerRequest are the command
// handlers; BindRemoteService and CallRemoteService open a client and send its request; IsRemoteCallPending
// checks that a client's packet is still its own. The leftover func_001F84C0 ends the object.
#include "common.h"
#include "remote_call_client.h"
#include "semaphore_params.h"
#include "command_channel.h"
#include "asm_func.h"
#include "functions/command_channel.h"
#include "functions/request_thread.h"
#include "ee_registers.h"

// The commands of the remote calls on the command channel.
#define REMOTE_CMD_EE_READY 0x80000002      // this side's remote calls are up (also the IOP register that says so)
#define REMOTE_CMD_REPLY 0x80000008         // a reply to the other side's request
#define REMOTE_CMD_BIND 0x80000009          // look a service up by its id
#define REMOTE_CMD_CALL 0x8000000A          // a request to a service
#define REMOTE_CMD_IOP_CALL 0x8000000C      // a call from the IOP that only needs an answer

// RemoteCallPacket::flags: bit 0 the packet is in use; bits 16 up its index in the pool.
#define REMOTE_PACKET_IN_USE 0x1
#define REMOTE_PACKET_TAKEN 0x5             // what TakeRequestPacket sets beside the index (bit 2 [inference: the request kind])
#define REMOTE_PACKET_INDEX_SHIFT 16
#define REMOTE_PACKET_SIZE 0x40
#define REMOTE_POOL_PACKETS 0x20            // packets in each pool (0x800 bytes)

// The mode bits of BindRemoteService and CallRemoteService.
#define REMOTE_MODE_NO_WAIT 0x1             // return once sent; a call's callback runs on the reply
#define REMOTE_MODE_NO_WRITEBACK 0x2        // the buffers are already out of the data cache

// What BindRemoteService and CallRemoteService return.
enum RemoteCallResult {
    REMOTE_CALL_OK = 0,
    REMOTE_CALL_NO_PACKET = -1,
    REMOTE_CALL_NOT_SENT = -2,
    REMOTE_CALL_NO_SEMAPHORE = -3,
};

// A packet of the command channel: the channel's header, then the request. This is a request of
// this side, taken from the pool of TakeRequestPacket: its self word is its own address.
struct RemoteCallPacket {
    CommandPacketHeader header;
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
    s32 f38;                // 0x38: never written; 0 in every request sent, the pool being .bss
    s32 f3C;                // 0x3C: the same
};

// A packet the IOP sent, and the reply to one: the same layout, with the sender's self and
// client words, which are the IOP's addresses. From 0x20 its words serve two commands: an IOP
// call (REMOTE_CMD_IOP_CALL) names a block of this side's memory and where the IOP wants it, and
// a lookup (REMOTE_CMD_BIND) names a service id, which the reply answers with three words. A
// reply's cmd is the command it answers.
struct IopCallPacket {
    CommandPacketHeader header;
    u32 flags;
    u32 self;
    s32 id;
    u32 client;
    u32 cmd;                // 0x20: a call's address of the data here; a lookup's service id
    s32 iopAddrOrRecord;    // 0x24: a call's IOP address for the data; a lookup reply's record
    s32 countOrCallAddr;    // 0x28: a call's byte count; a lookup reply's call address
    s32 f2C;                // 0x2C: a lookup reply's copy of the record's word 0x14
    s32 f30;                // 0x30 to 0x3C: never written or read here; 0 in every reply sent
    s32 f34;
    s32 f38;
    s32 f3C;
};

struct ServiceGroup;

// A service this side serves: the list of them, which the IOP's lookup (REMOTE_CMD_BIND)
// searches, is made of groups of records, each record keyed by its first word. Nothing in retail
// writes g_remoteCallState.serviceGroups, so the list stays empty and every lookup is answered
// with zeros. A record is also what a call from the IOP (REMOTE_CMD_CALL) is queued on: a lookup
// reply gives the IOP the record's address (AnswerServiceLookup), and a call carries that address
// in its word 0x34, as CallRemoteService sends the record its own lookup got. QueueServerRequest
// copies the call's words into the record and queues it on its group [inference: see ServiceGroup].
struct ServiceRecord {
    u32 key;                // 0x00: the service id a lookup asks for (FindRemoteService)
    s32 f4;                 // 0x04
    s32 callAddr;           // 0x08: where the IOP sends a call's data (the lookup reply's call address)
    s32 sendBytes;          // 0x0C: the queued call's byte count of that data
    s32 f10;                // 0x10
    s32 f14;                // 0x14: sent as a lookup reply's third word (IopCallPacket::f2C)
    s32 f18;                // 0x18
    s32 client;             // 0x1C: the queued call's client
    s32 senderPacket;       // 0x20: the queued call's self word, the sender's packet
    s32 cmd;                // 0x24: the queued call's command
    s32 recvAddr;           // 0x28
    s32 recvBytes;          // 0x2C
    s32 wantsReply;         // 0x30
    s32 flags;              // 0x34: the queued call's flags word
    ServiceRecord* next;    // 0x38: the next record of its group (FindRemoteService)
    s32 nextQueued;         // 0x3C: the next record queued after it (QueueServerRequest)
    ServiceGroup* group;    // 0x40: the queue QueueServerRequest uses, its group [inference: see ServiceGroup]
};

// A group of service records and the thread that serves their calls. FindRemoteService reads its
// records and its link; QueueServerRequest queues a call on the group a record's word 0x40 points
// to and wakes its thread. [inference: that both are one record rests on their layout: the words
// QueueServerRequest uses (0x00, 0x04, 0x0C, 0x10) and those FindRemoteService uses (0x08, 0x14)
// fill 0x00 to 0x17 without overlapping, and no code of retail makes either.]
struct ServiceGroup {
    s32 threadId;           // 0x00: the thread QueueServerRequest wakes, negative for none
    s32 threadBusy;         // 0x04: set while the thread is busy, which is then not woken
    ServiceRecord* entries; // 0x08: the group's first record (FindRemoteService)
    s32 firstQueued;        // 0x0C: the first record with a queued call, 0 when none
    s32 lastQueued;         // 0x10: the last one
    ServiceGroup* next;     // 0x14: the next group (FindRemoteService)
};

// The client's state: the next packet id, the pool of request packets, the reply ring and the
// groups of services this side serves (never set in retail).
struct RemoteCallState {
    s32 nextId;
    RemoteCallPacket* packets;
    s32 packetCount;
    s32 fC;                 // 0x0C: cleared by InitRemoteCalls, never read
    s32 f10;                // 0x10: the same
    IopCallPacket* replies;
    s32 replyCount;
    RemoteCallPacket* thirdPool;
    s32 thirdPoolCount;
    s32 replyCursor;
    ServiceGroup* serviceGroups;
    s32 f2C;                // 0x2C to 0x3C: never written or read
    s32 f30;
    s32 f34;
    s32 f38;
    s32 f3C;
};

// The request packet QueueServerRequest handles: RemoteCallPacket's layout, with the service
// record it calls at 0x34.
struct ServerRequestPacket {
    CommandPacketHeader header;     // 0x00
    s32 flags;              // 0x10
    s32 self;               // 0x14: the sender's own address of the packet
    s32 id;                 // 0x18
    s32 client;             // 0x1C
    s32 cmd;                // 0x20
    s32 sendBytes;
    s32 recvAddr;
    s32 recvBytes;
    s32 wantsReply;
    ServiceRecord* serverRecord;
};

// The kernel's system calls.
extern "C" s32 DisableInterrupts(void);
extern "C" s32 EnableInterrupts(void);
extern "C" s32 NewSemaphore(SemaphoreParams* params);
extern "C" s32 FreeSemaphore(s32 sema);
extern "C" void PostSemaphoreFromInterrupt(s32 sema);
extern "C" s32 AwaitSemaphore(s32 sema);
extern "C" void WriteBackDataCacheRange(void* data, s32 size);

// The IOP's registers, and this file's handlers, which InitRemoteCalls installs.
s32 ReadIopRegister(u32 reg);
u32 WriteIopRegister(u32 reg, u32 value);
void HandleRemoteCallReply(RemoteCallPacket* reply);
void AnswerServiceLookup(IopCallPacket* src, RemoteCallState* pools);
void QueueServerRequest(ServerRequestPacket* self);
void AnswerIopCall(IopCallPacket* src, RemoteCallState* pools);

s32 g_remoteCallsReady = 0;

static u8 g_remoteRequestPackets[0x800];
static u8 g_remoteReplyPackets[0x800];
static u8 g_remoteThirdPackets[0x800];
static RemoteCallState g_remoteCallState;

// Sets the remote calls up once: the command channel, the three packet pools (32 packets of 0x40
// bytes each, used uncached) and the four command handlers, then tells the IOP this side is
// ready (REMOTE_CMD_EE_READY) unless it already knows.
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
    state->packets = (RemoteCallPacket*)((u32)g_remoteRequestPackets | EE_UNCACHED);
    state->packetCount = REMOTE_POOL_PACKETS;
    state->fC = 0;
    state->f10 = 0;
    state->replies = (IopCallPacket*)((u32)g_remoteReplyPackets | EE_UNCACHED);
    state->replyCount = REMOTE_POOL_PACKETS;
    state->thirdPool = (RemoteCallPacket*)((u32)g_remoteThirdPackets | EE_UNCACHED);
    state->thirdPoolCount = REMOTE_POOL_PACKETS;
    state->replyCursor = 0;
    state->nextId = 1;
    SetCommandHandler(REMOTE_CMD_REPLY, (CommandHandler)HandleRemoteCallReply, state);
    SetCommandHandler(REMOTE_CMD_BIND, (CommandHandler)AnswerServiceLookup, state);
    SetCommandHandler(REMOTE_CMD_CALL, (CommandHandler)QueueServerRequest, state);
    SetCommandHandler(REMOTE_CMD_IOP_CALL, (CommandHandler)AnswerIopCall, state);
    EnableInterrupts();
    // First time since the IOP started: announce, and wait for its answer.
    if (ReadIopRegister(REMOTE_CMD_EE_READY) != 0) {
        return;
    }
    RemoteCallPacket* packet = (RemoteCallPacket*)g_remoteRequestPackets + 1;
    packet->header.senderWord = 1;
    SendCommand(REMOTE_CMD_EE_READY, packet, sizeof(packet->header), 0, 0, 0);
    while (GetChannelWord(0) == 0) {
    }
    WriteIopRegister(REMOTE_CMD_EE_READY, 1);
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
    RemoteCallPacket* packet = self->packets;
    for (; index < count; index++, packet++) {
        if ((packet->flags & REMOTE_PACKET_IN_USE) == 0) {
            packet->flags = (index << REMOTE_PACKET_INDEX_SHIFT) | REMOTE_PACKET_TAKEN;
            // The next id (the counter steps once more when it comes round to 1).
            s32 id;
            self->nextId++;
            if (self->nextId == 1) {
                id = self->nextId++;
            } else {
                id = self->nextId;
            }
            packet->self = packet;
            packet->id = id;
            EnableInterrupts();
            return packet;
        }
    }
    EnableInterrupts();
    return 0;
}

// Clears a packet's id and its in-use bit.
void FreeRequestPacket(RemoteCallPacket* packet)
{
    packet->id = 0;
    packet->flags &= ~(u32)REMOTE_PACKET_IN_USE;
}

// Returns the next packet of the reply ring, wrapping at its count.
IopCallPacket* NextReplyPacket(RemoteCallState* state)
{
    s32 index = state->replyCursor % state->replyCount;
    IopCallPacket* packet = &state->replies[index];
    state->replyCursor = index + 1;
    return packet;
}

// The handler of REMOTE_CMD_REPLY, the IOP's answer to a request: runs the client's callback for a
// call, keeps the service found for a lookup, then signals the waiting client's semaphore and
// frees its packet.
void HandleRemoteCallReply(RemoteCallPacket* reply)
{
    RemoteCallClient* client;
    // By the command answered: a call (run its end callback), a lookup (keep the service found),
    // or another.
    u32 cmd = reply->cmd;
    if (cmd == REMOTE_CMD_CALL) goto answered_call;
    if (cmd > REMOTE_CMD_CALL) {
        client = (RemoteCallClient*)reply->client;
        goto wake_client;
    }
    if (cmd == REMOTE_CMD_BIND) goto answered_lookup;
    client = (RemoteCallClient*)reply->client;
    goto wake_client;
answered_call:
    client = (RemoteCallClient*)reply->client;
    if (client->callback != 0) {
        ((RemoteCallEndFn)client->callback)((void*)client->callbackArg);
        client = (RemoteCallClient*)reply->client;
    }
    goto wake_client;
answered_lookup:
    client = (RemoteCallClient*)reply->client;
    client->server = reply->sendBytes;
    client->callAddr = reply->recvAddr;
    client->f18 = reply->recvBytes;
wake_client:
    // Wake the waiting client and give its packet back.
    s32 sema = client->sema;
    if (sema >= 0) PostSemaphoreFromInterrupt(sema);
    FreeRequestPacket(client->packet.ptr);
    client->packet.ptr = 0;
}

// The handler of REMOTE_CMD_IOP_CALL: answers the IOP's call with a packet from the reply ring,
// sent from the interrupt together with the block the call names (countOrCallAddr bytes at the
// address in cmd here, to iopAddrOrRecord on the IOP).
void AnswerIopCall(IopCallPacket* src, RemoteCallState* pools)
{
    IopCallPacket* reply = NextReplyPacket(pools);
    u32 sender = src->self;
    u32 client = src->client;
    reply->self = sender;
    reply->client = client;
    reply->cmd = REMOTE_CMD_IOP_CALL;
    SendCommandFromInterrupt(REMOTE_CMD_REPLY, reply, REMOTE_PACKET_SIZE, (void*)src->cmd, src->iopAddrOrRecord, src->countOrCallAddr);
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

// The handler of REMOTE_CMD_BIND from the IOP: answers the lookup with the service this side
// serves under that id (its record, call address and word 0x14), or zeros.
void AnswerServiceLookup(IopCallPacket* src, RemoteCallState* pools)
{
    IopCallPacket* reply = NextReplyPacket(pools);
    u32 sender = src->self;
    u32 client = src->client;
    reply->self = sender;
    reply->client = client;
    reply->cmd = REMOTE_CMD_BIND;
    ServiceRecord* service = FindRemoteService(src->cmd, pools);
    if (service == 0) {
        reply->iopAddrOrRecord = 0;
        reply->countOrCallAddr = 0;
        reply->f2C = 0;
    } else {
        reply->iopAddrOrRecord = (s32)service;
        reply->countOrCallAddr = service->callAddr;
        reply->f2C = service->f14;
    }
    SendCommandFromInterrupt(REMOTE_CMD_REPLY, reply, REMOTE_PACKET_SIZE, 0, 0, 0);
}

// Binds a client to the IOP service cmd: sends the lookup (REMOTE_CMD_BIND) and, unless the mode
// has REMOTE_MODE_NO_WAIT, waits on a semaphore for the reply (HandleRemoteCallReply fills the
// client in). Returns a RemoteCallResult.
extern "C" s32 BindRemoteService(RemoteCallClient* self, u32 cmd, s32 mode)
{
    self->f10 = 0;
    self->server = 0;
    RemoteCallPacket* packet = TakeRequestPacket(&g_remoteCallState);
    if (packet == 0) return REMOTE_CALL_NO_PACKET;
    s32 id = packet->id;
    self->packet.ptr = packet;
    self->id = id;
    packet->cmd = cmd;
    packet->self = packet;
    packet->client = (u32)self;
    if ((mode & REMOTE_MODE_NO_WAIT) == 0) {
        SemaphoreParams params;
        params.initCount = 0;
        params.maxCount = 1;
        s32 sema = NewSemaphore(&params);
        self->sema = sema;
        if (sema < 0) {
            FreeRequestPacket(packet);
            return REMOTE_CALL_NO_SEMAPHORE;
        }
        if (SendCommand(REMOTE_CMD_BIND, packet, REMOTE_PACKET_SIZE, 0, 0, 0) == 0) {
            FreeRequestPacket(packet);
            FreeSemaphore(self->sema);
            return REMOTE_CALL_NOT_SENT;
        }
        AwaitSemaphore(self->sema);
        FreeSemaphore(self->sema);
        return REMOTE_CALL_OK;
    }
    self->sema = -1;
    if (SendCommand(REMOTE_CMD_BIND, packet, REMOTE_PACKET_SIZE, 0, 0, 0) != 0) {
        return REMOTE_CALL_OK;
    }
    FreeRequestPacket(packet);
    return REMOTE_CALL_NOT_SENT;
}

// Queues an incoming call on its service record's group and, when the group's thread is idle,
// wakes it with WakeThreadOrQueueWake.
void QueueServerRequest(ServerRequestPacket* self)
{
    ServiceRecord* entry = self->serverRecord;
    ServiceGroup* group = entry->group;
    if (group->firstQueued == 0) {
        group->firstQueued = (s32)entry;
    } else {
        ((ServiceRecord*)group->lastQueued)->nextQueued = (s32)entry;
    }
    group->lastQueued = (s32)entry;
    s32 sender = self->self;
    s32 client = self->client;
    entry->senderPacket = sender;
    entry->client = client;
    entry->cmd = self->cmd;
    entry->sendBytes = self->sendBytes;
    entry->recvAddr = self->recvAddr;
    entry->recvBytes = self->recvBytes;
    entry->wantsReply = self->wantsReply;
    entry->flags = self->flags;
    if (group->threadId < 0) {
        return;
    }
    if (group->threadBusy != 0) {
        return;
    }
    WakeThreadOrQueueWake(group->threadId);
}

// Calls the client's service with the command cmd: sendSize bytes of send go out, recvSize bytes
// come back to recv. REMOTE_MODE_NO_WRITEBACK skips writing the buffers out of the data cache;
// REMOTE_MODE_NO_WAIT returns once sent (callback runs on the reply), else it waits on a
// semaphore. Returns a RemoteCallResult.
extern "C" s32 CallRemoteService(RemoteCallClient* self, s32 cmd, s32 mode, void* send, s32 sendSize, void* recv, s32 recvSize,
                      RemoteCallEndFn callback, void* callbackArg)
{
    RemoteCallPacket* packet = TakeRequestPacket(&g_remoteCallState);
    if (packet == 0) return REMOTE_CALL_NO_PACKET;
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
    if ((mode & REMOTE_MODE_NO_WRITEBACK) == 0) {
        // Make the buffers visible to the IOP's DMA.
        if (send == recv) {
            WriteBackDataCacheRange(send, sendSize < recvSize ? recvSize : sendSize);
        } else {
            if (sendSize > 0) WriteBackDataCacheRange(send, sendSize);
            if (recvSize > 0) WriteBackDataCacheRange(recv, recvSize);
        }
    }
    if (mode & REMOTE_MODE_NO_WAIT) {
        if (callback == 0) {
            packet->wantsReply = 0;
        } else {
            packet->wantsReply = 1;
        }
        self->sema = -1;
        if (SendCommand(REMOTE_CMD_CALL, packet, REMOTE_PACKET_SIZE, send, self->callAddr, sendSize) != 0) {
            return REMOTE_CALL_OK;
        }
        FreeRequestPacket(packet);
        return REMOTE_CALL_NOT_SENT;
    }
    SemaphoreParams params;
    params.initCount = 0;
    params.maxCount = 1;
    s32 sema = NewSemaphore(&params);
    self->sema = sema;
    if (sema < 0) {
        FreeRequestPacket(packet);
        return REMOTE_CALL_NO_SEMAPHORE;
    }
    packet->wantsReply = 1;
    if (SendCommand(REMOTE_CMD_CALL, packet, REMOTE_PACKET_SIZE, send, self->callAddr, sendSize) == 0) {
        FreeSemaphore(self->sema);
        FreeRequestPacket(packet);
        return REMOTE_CALL_NOT_SENT;
    }
    AwaitSemaphore(self->sema);
    FreeSemaphore(self->sema);
    return REMOTE_CALL_OK;
}

// Whether the client's call is still in flight: its packet is still its own and still in use.
extern "C" s32 IsRemoteCallPending(RemoteCallClient* self)
{
    RemoteCallPacket* packet = self->packet.ptr;
    if (packet != 0 && self->id == packet->id) {
        u32 inUse = packet->flags & REMOTE_PACKET_IN_USE;
        if (inUse != 0) goto pending;
    }
    return 0;
pending:
    return 1;
}

LINKER_REMNANT(func_001F84C0);
