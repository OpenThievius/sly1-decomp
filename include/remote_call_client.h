// SPDX-License-Identifier: CC0-1.0
// A client of a service on the IOP, reached through the remote calls of src/sdk/remote_call.cpp:
// BindRemoteService finds the service by its id and CallRemoteService sends it requests. Each
// library keeps a client for every service it uses. C and C++.
#ifndef REMOTE_CALL_CLIENT_H
#define REMOTE_CALL_CLIENT_H

#include "common.h"

struct RemoteCallPacket;
struct ServiceRecord;

// The modes of BindRemoteService and CallRemoteService: 0 waits for the reply.
#define REMOTE_CALL_WAIT 0
#define REMOTE_CALL_NO_WAIT 1           // return once sent; a call's callback runs when the reply arrives
#define REMOTE_CALL_NO_WRITE_BACK 2     // the caller has written its buffers back from the data cache

// Runs when the reply to a request that does not wait arrives, in the interrupt.
typedef void (*RemoteCallEndFn)(void* arg);

typedef struct RemoteCallClient {
    struct RemoteCallPacket* packet;    // the request in flight, NULL when none
    s32 packetId;                       // that packet's id, to tell when the pool gave it to another client
    s32 semaphore;                      // what a waiting request sleeps on, -1 when it does not wait
    s32 reserved[2];
    s32 callAddress;                    // where the data of a request goes on the IOP
    s32 lookupWord;                     // the third word of the reply to the lookup, unused
    RemoteCallEndFn callback;
    void* callbackArg;
    struct ServiceRecord* server;       // the service's record on the IOP, NULL until it is bound
} RemoteCallClient;

// Declared here for the C libraries; include/functions/remote_call.h has the rest.
#ifdef __cplusplus
extern "C" {
#endif
s32 CallRemoteService(RemoteCallClient* client, s32 command, s32 mode, void* send, s32 sendSize, void* receive,
                      s32 receiveSize, RemoteCallEndFn callback, void* callbackArg);
#ifdef __cplusplus
}
#endif

#endif
