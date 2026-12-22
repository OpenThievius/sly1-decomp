// SPDX-License-Identifier: CC0-1.0
// The kernel library's remote calls: requests to the services of the IOP, sent as packets of the
// command channel. A client looks a service up by its id (BindRemoteService) and then calls it
// (CallRemoteService); the reply comes back as a command, which wakes the waiting thread or runs
// the client's callback. The other direction is here too: the IOP may read the EE's memory and look
// up and call services of the EE.
#include "common.h"
#include "remote_call_client.h"
#include "semaphore_params.h"
#include "command_channel.h"
#include "functions/command_channel.h"
#include "functions/iop_reset.h"
#include "functions/request_thread.h"
#include "functions/remote_call.h"
#include "ee_registers.h"
#include "kernel_calls.h"

// The commands of the remote calls on the command channel.
#define REMOTE_COMMAND_REPLY (COMMAND_SYSTEM | 8)       // the answer to any of the others
#define REMOTE_COMMAND_LOOK_UP (COMMAND_SYSTEM | 9)     // finds a service by its id
#define REMOTE_COMMAND_CALL (COMMAND_SYSTEM | 10)       // a request to a service
#define REMOTE_COMMAND_READ (COMMAND_SYSTEM | 12)       // copies the receiver's memory to the sender's

// RemoteCallPacket::flags. The packet's index in its pool is in the bits from 16 up.
#define REMOTE_PACKET_IN_USE 0x1
#define REMOTE_PACKET_REQUEST 0x4
#define REMOTE_PACKET_INDEX_SHIFT 16

#define REMOTE_POOL_PACKET_COUNT 32

// What BindRemoteService and CallRemoteService return.
enum RemoteCallResult {
    REMOTE_CALL_OK = 0,
    REMOTE_CALL_NO_PACKET = -1,
    REMOTE_CALL_NOT_SENT = -2,
    REMOTE_CALL_NO_SEMAPHORE = -3
};

// A packet of the remote calls: a request or the reply to one, in either direction.
struct RemoteCallPacket {
    CommandPacketHeader header;
    u32 flags;                      // REMOTE_PACKET_ bits; the sender's own use
    RemoteCallPacket* request;      // the request's address on the side that sent it, repeated in the reply
    s32 id;                         // a new one for each request
    RemoteCallClient* client;       // the caller, on the side that sent the request; repeated in the reply
    union {
        struct {
            u32 command;            // the service's function
            s32 sendSize;
            void* receiveBuffer;
            s32 receiveSize;
            s32 wantsReply;
            ServiceRecord* server;
        } call;
        struct {
            u32 serviceId;
        } lookUp;
        struct {
            void* source;
            s32 destination;        // on the sender's side
            s32 size;
        } read;
        struct {
            u32 command;            // the REMOTE_COMMAND_ this answers
            ServiceRecord* server;  // for a lookup: the service found, or NULL
            s32 callAddress;
            s32 lookupWord;
        } reply;
    };
    s32 reserved[2];
};

typedef char check_RemoteCallPacket[sizeof(RemoteCallPacket) == 64 ? 1 : -1];

struct ServiceGroup;

// A service this side serves: what a lookup gives, and the call it is to carry out next. The game
// serves none.
struct ServiceRecord {
    u32 id;
    s32 reserved1;
    s32 callAddress;                // where a call's data goes
    s32 sendSize;                   // the queued call's packet, field by field
    s32 reserved4;
    s32 lookupWord;                 // a third word for the lookup's reply
    s32 reserved6;
    RemoteCallClient* client;
    RemoteCallPacket* request;
    u32 command;
    void* receiveBuffer;
    s32 receiveSize;
    s32 wantsReply;
    u32 flags;
    ServiceRecord* next;            // the next service of the group
    ServiceRecord* nextQueued;      // the next service of the group with a call to carry out
    ServiceGroup* group;
};

// The services one thread serves, and those of them with a call to carry out.
struct ServiceGroup {
    s32 threadId;                   // negative for none
    s32 threadBusy;                 // set while the thread carries calls out: it needs no waking
    ServiceRecord* services;
    ServiceRecord* firstQueued;
    ServiceRecord* lastQueued;
    ServiceGroup* next;
};

// The packet pools and the services. The packets are used through their uncached addresses.
struct RemoteCallState {
    s32 lastId;
    RemoteCallPacket* requests;
    s32 requestCount;
    s32 reserved3[2];
    RemoteCallPacket* replies;      // a ring
    s32 replyCount;
    RemoteCallPacket* sparePackets; // unused
    s32 sparePacketCount;
    s32 replyCursor;
    ServiceGroup* serviceGroups;
    s32 reserved11[5];
};

s32 g_remoteCallsReady = 0;

static u8 g_remoteRequestPackets[REMOTE_POOL_PACKET_COUNT * sizeof(RemoteCallPacket)];
static u8 g_remoteReplyPackets[REMOTE_POOL_PACKET_COUNT * sizeof(RemoteCallPacket)];
static u8 g_remoteSparePackets[REMOTE_POOL_PACKET_COUNT * sizeof(RemoteCallPacket)];
static RemoteCallState g_remoteCallState;

// Sets the remote calls up and waits for the IOP's side to be ready; later calls do nothing. mode
// is always 0.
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
    state->requests = (RemoteCallPacket*)((u32)g_remoteRequestPackets | EE_UNCACHED);
    state->requestCount = REMOTE_POOL_PACKET_COUNT;
    state->reserved3[0] = 0;
    state->reserved3[1] = 0;
    state->replies = (RemoteCallPacket*)((u32)g_remoteReplyPackets | EE_UNCACHED);
    state->replyCount = REMOTE_POOL_PACKET_COUNT;
    state->sparePackets = (RemoteCallPacket*)((u32)g_remoteSparePackets | EE_UNCACHED);
    state->sparePacketCount = REMOTE_POOL_PACKET_COUNT;
    state->replyCursor = 0;
    state->lastId = 1;
    SetCommandHandler(REMOTE_COMMAND_REPLY, (CommandHandler)HandleRemoteCallReply, state);
    SetCommandHandler(REMOTE_COMMAND_LOOK_UP, (CommandHandler)AnswerServiceLookup, state);
    SetCommandHandler(REMOTE_COMMAND_CALL, (CommandHandler)QueueServiceCall, state);
    SetCommandHandler(REMOTE_COMMAND_READ, (CommandHandler)AnswerMemoryRead, state);
    EnableInterrupts();
    // An IOP that an earlier program met is already serving calls.
    if (ReadIopRegister(IOP_REGISTER_REMOTE_CALLS_READY) != 0) {
        return;
    }
    RemoteCallPacket* packet = (RemoteCallPacket*)g_remoteRequestPackets + 1;
    packet->header.option = COMMAND_INIT_REMOTE_CALLS;
    SendCommand(COMMAND_INIT, packet, sizeof(packet->header), NULL, 0, 0);
    while (GetChannelWord(0) == 0) {
    }
    WriteIopRegister(IOP_REGISTER_REMOTE_CALLS_READY, 1);
}

// Shuts the remote calls down with the command channel, before the IOP is reset.
void ShutDownRemoteCalls(void)
{
    ShutDownCommandChannel();
    g_remoteCallsReady = 0;
}

// Takes a free packet of the request pool and gives it a new id; NULL when none is free.
RemoteCallPacket* TakeRequestPacket(RemoteCallState* state)
{
    DisableInterrupts();
    s32 count = state->requestCount;
    RemoteCallPacket* packet = state->requests;
    for (s32 index = 0; index < count; index++, packet++) {
        if ((packet->flags & REMOTE_PACKET_IN_USE) == 0) {
            packet->flags = (index << REMOTE_PACKET_INDEX_SHIFT) | REMOTE_PACKET_REQUEST | REMOTE_PACKET_IN_USE;
            s32 id = ++state->lastId == 1 ? state->lastId++ : state->lastId;
            packet->request = packet;
            packet->id = id;
            EnableInterrupts();
            return packet;
        }
    }
    EnableInterrupts();
    return NULL;
}

// Gives a packet back to the request pool.
void FreeRequestPacket(RemoteCallPacket* packet)
{
    packet->id = 0;
    packet->flags &= ~REMOTE_PACKET_IN_USE;
}

// The next packet of the reply ring.
RemoteCallPacket* NextReplyPacket(RemoteCallState* state)
{
    s32 index = state->replyCursor % state->replyCount;
    RemoteCallPacket* packet = &state->replies[index];
    state->replyCursor = index + 1;
    return packet;
}

// The handler of REMOTE_COMMAND_REPLY: runs a call's callback or keeps the service a lookup found,
// then wakes the waiting client and frees its packet.
void HandleRemoteCallReply(RemoteCallPacket* packet)
{
    switch (packet->reply.command) {
    case REMOTE_COMMAND_READ:
        break;
    case REMOTE_COMMAND_CALL:
        if (packet->client->callback) {
            packet->client->callback(packet->client->callbackArg);
        }
        break;
    case REMOTE_COMMAND_LOOK_UP:
        packet->client->server = packet->reply.server;
        packet->client->callAddress = packet->reply.callAddress;
        packet->client->lookupWord = packet->reply.lookupWord;
        break;
    }
    RemoteCallClient* client = packet->client;
    if (client->semaphore >= 0) {
        PostSemaphoreFromInterrupt(client->semaphore);
    }
    FreeRequestPacket(client->packet);
    client->packet = NULL;
}

// The handler of REMOTE_COMMAND_READ: sends the IOP the memory it asks for, with the reply.
void AnswerMemoryRead(RemoteCallPacket* packet, RemoteCallState* state)
{
    RemoteCallPacket* reply = NextReplyPacket(state);
    reply->request = packet->request;
    reply->client = packet->client;
    reply->reply.command = REMOTE_COMMAND_READ;
    SendCommandFromInterrupt(REMOTE_COMMAND_REPLY, reply, sizeof(RemoteCallPacket), packet->read.source,
                             packet->read.destination, packet->read.size);
}

// The service this side serves under an id, or NULL.
ServiceRecord* FindRemoteService(u32 id, RemoteCallState* state)
{
    for (ServiceGroup* group = state->serviceGroups; group; group = group->next) {
        for (ServiceRecord* service = group->services; service; service = service->next) {
            if (service->id == id) {
                return service;
            }
        }
    }
    return NULL;
}

// The handler of REMOTE_COMMAND_LOOK_UP: answers with the service this side serves under the id.
void AnswerServiceLookup(RemoteCallPacket* packet, RemoteCallState* state)
{
    RemoteCallPacket* reply = NextReplyPacket(state);
    reply->request = packet->request;
    reply->client = packet->client;
    reply->reply.command = REMOTE_COMMAND_LOOK_UP;
    ServiceRecord* service = FindRemoteService(packet->lookUp.serviceId, state);
    if (!service) {
        reply->reply.server = NULL;
        reply->reply.callAddress = 0;
        reply->reply.lookupWord = 0;
    } else {
        reply->reply.server = service;
        reply->reply.callAddress = service->callAddress;
        reply->reply.lookupWord = service->lookupWord;
    }
    SendCommandFromInterrupt(REMOTE_COMMAND_REPLY, reply, sizeof(RemoteCallPacket), NULL, 0, 0);
}

// Binds a client to the IOP's service with an id. client->server stays NULL when the IOP has no
// such service yet. Returns a RemoteCallResult.
extern "C" s32 BindRemoteService(RemoteCallClient* client, u32 serviceId, s32 mode)
{
    client->reserved[1] = 0;
    client->server = NULL;
    RemoteCallPacket* packet = TakeRequestPacket(&g_remoteCallState);
    if (!packet) {
        return REMOTE_CALL_NO_PACKET;
    }
    client->packet = packet;
    client->packetId = packet->id;
    packet->lookUp.serviceId = serviceId;
    packet->request = packet;
    packet->client = client;
    if ((mode & REMOTE_CALL_NO_WAIT) == 0) {
        SemaphoreParams params;
        params.initCount = 0;
        params.maxCount = 1;
        client->semaphore = NewSemaphore(&params);
        if (client->semaphore < 0) {
            FreeRequestPacket(packet);
            return REMOTE_CALL_NO_SEMAPHORE;
        }
        if (SendCommand(REMOTE_COMMAND_LOOK_UP, packet, sizeof(RemoteCallPacket), NULL, 0, 0) == 0) {
            FreeRequestPacket(packet);
            FreeSemaphore(client->semaphore);
            return REMOTE_CALL_NOT_SENT;
        }
        AwaitSemaphore(client->semaphore);
        FreeSemaphore(client->semaphore);
        return REMOTE_CALL_OK;
    }
    client->semaphore = -1;
    if (SendCommand(REMOTE_COMMAND_LOOK_UP, packet, sizeof(RemoteCallPacket), NULL, 0, 0) == 0) {
        FreeRequestPacket(packet);
        return REMOTE_CALL_NOT_SENT;
    }
    return REMOTE_CALL_OK;
}

// The handler of REMOTE_COMMAND_CALL: queues the call on its service and wakes the thread of the
// service's group when it is idle.
void QueueServiceCall(RemoteCallPacket* packet)
{
    ServiceRecord* service = packet->call.server;
    ServiceGroup* group = service->group;
    if (group->firstQueued == NULL) {
        group->firstQueued = service;
        group->lastQueued = service;
    } else {
        group->lastQueued->nextQueued = service;
        group->lastQueued = service;
    }
    service->request = packet->request;
    service->client = packet->client;
    service->command = packet->call.command;
    service->sendSize = packet->call.sendSize;
    service->receiveBuffer = packet->call.receiveBuffer;
    service->receiveSize = packet->call.receiveSize;
    service->wantsReply = packet->call.wantsReply;
    service->flags = packet->flags;
    if (group->threadId >= 0 && group->threadBusy == 0) {
        WakeThreadOrQueueWake(group->threadId);
    }
}

// Calls a function of the client's service: sends sendSize bytes, and receives receiveSize bytes
// back. The callback is for a call that does not wait (NULL for none, and then no reply is asked
// for). Returns a RemoteCallResult.
extern "C" s32 CallRemoteService(RemoteCallClient* client, s32 command, s32 mode, void* send, s32 sendSize, void* receive,
                                 s32 receiveSize, RemoteCallEndFn callback, void* callbackArg)
{
    RemoteCallPacket* packet = TakeRequestPacket(&g_remoteCallState);
    if (!packet) {
        return REMOTE_CALL_NO_PACKET;
    }
    client->packet = packet;
    client->packetId = packet->id;
    client->callback = callback;
    client->callbackArg = callbackArg;
    packet->call.command = command;
    packet->call.sendSize = sendSize;
    packet->call.receiveBuffer = receive;
    packet->call.receiveSize = receiveSize;
    packet->request = packet;
    packet->call.server = client->server;
    packet->client = client;
    if ((mode & REMOTE_CALL_NO_WRITE_BACK) == 0) {
        // The IOP's DMA goes past the data cache.
        if (send == receive) {
            WriteBackDataCacheRange(send, sendSize < receiveSize ? receiveSize : sendSize);
        } else {
            if (sendSize > 0) {
                WriteBackDataCacheRange(send, sendSize);
            }
            if (receiveSize > 0) {
                WriteBackDataCacheRange(receive, receiveSize);
            }
        }
    }
    if (mode & REMOTE_CALL_NO_WAIT) {
        if (!callback) {
            packet->call.wantsReply = 0;
        } else {
            packet->call.wantsReply = 1;
        }
        client->semaphore = -1;
        if (SendCommand(REMOTE_COMMAND_CALL, packet, sizeof(RemoteCallPacket), send, client->callAddress, sendSize) != 0) {
            return REMOTE_CALL_OK;
        }
        FreeRequestPacket(packet);
        return REMOTE_CALL_NOT_SENT;
    }
    SemaphoreParams params;
    params.initCount = 0;
    params.maxCount = 1;
    client->semaphore = NewSemaphore(&params);
    if (client->semaphore < 0) {
        FreeRequestPacket(packet);
        return REMOTE_CALL_NO_SEMAPHORE;
    }
    packet->call.wantsReply = 1;
    if (SendCommand(REMOTE_COMMAND_CALL, packet, sizeof(RemoteCallPacket), send, client->callAddress, sendSize) == 0) {
        FreeSemaphore(client->semaphore);
        FreeRequestPacket(packet);
        return REMOTE_CALL_NOT_SENT;
    }
    AwaitSemaphore(client->semaphore);
    FreeSemaphore(client->semaphore);
    return REMOTE_CALL_OK;
}

// Whether the client's last request is still in flight: its packet is in use, and still its own.
extern "C" s32 IsRemoteCallPending(RemoteCallClient* client)
{
    RemoteCallPacket* packet = client->packet;
    if (!packet || client->packetId != packet->id || (packet->flags & REMOTE_PACKET_IN_USE) == 0) {
        return 0;
    }
    return 1;
}
