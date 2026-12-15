// SPDX-License-Identifier: CC0-1.0
// A client of a service on the IOP, reached through the remote calls of src/sdk/remote_call.cpp:
// BindRemoteService binds it to a service id and CallRemoteService sends its requests. Each
// library keeps one for every service it uses (the disc, pad, memory card, file and module
// loader clients). Written for this project from the game's code.
#ifndef REMOTE_CALL_CLIENT_H
#define REMOTE_CALL_CLIENT_H

#include "common.h"

struct RemoteCallPacket;

// The request packet in flight, NULL when none.
typedef union RemoteCallPacketRef {
    struct RemoteCallPacket* ptr;
    u32 word;
} RemoteCallPacketRef;

// What CallRemoteService runs when a request without a wait ends, with its argument.
typedef void (*RemoteCallEndFn)(void* arg);

typedef struct RemoteCallClient {
    RemoteCallPacketRef packet;      // the request packet in flight, NULL when none
    s32 id;                          // that packet's id, to tell a reused packet
    s32 sema;                        // the semaphore a waiting request sleeps on, -1 when none
    u8 reserved[4];
    s32 bindStatus;                  // cleared by BindRemoteService, never read
    s32 callAddr;                    // the bind reply's call address, where a request's data goes
    s32 bindReplyWord;               // the bind reply's third word, never read
    u32 callback;                    // a RemoteCallEndFn, run when the reply arrives
    s32 callbackArg;
    s32 server;                      // the service's record on the IOP, 0 until bound
} RemoteCallClient;

// src/sdk/remote_call.cpp defines them, with C linkage; every client library declares them here.
#ifdef __cplusplus
extern "C" {
#endif
s32 CallRemoteService(RemoteCallClient* self, s32 cmd, s32 mode, void* send, s32 sendSize, void* recv, s32 recvSize,
                      RemoteCallEndFn callback, void* callbackArg);
#ifdef __cplusplus
}
#endif

#endif
