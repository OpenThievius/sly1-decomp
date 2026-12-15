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
    RemoteCallPacketRef packet;      // 0x00: the request packet in flight, NULL when none
    s32 id;                          // 0x04: that packet's id, to tell a reused packet
    s32 sema;                        // 0x08: the semaphore a waiting request sleeps on, -1 when none
    u8 pad0C[0x10 - 0x0C];           // 0x0C
    s32 bindStatus;                  // 0x10: cleared by BindRemoteService, never read
    s32 callAddr;                    // 0x14: the bind reply's call address, where a request's data goes
    s32 bindReplyWord;               // 0x18: the bind reply's third word, never read
    u32 callback;                    // 0x1C: a RemoteCallEndFn, run when the reply arrives
    s32 callbackArg;                 // 0x20
    s32 server;                      // 0x24: the service's record on the IOP, 0 until bound
} RemoteCallClient;

// src/sdk/remote_call.cpp defines them, with C linkage; every client library declares them here.
#ifdef __cplusplus
extern "C" {
#endif
s32 BindRemoteService(RemoteCallClient* self, u32 cmd, s32 mode);
s32 CallRemoteService(RemoteCallClient* self, s32 cmd, s32 mode, void* send, s32 sendSize, void* recv, s32 recvSize,
                      RemoteCallEndFn callback, void* callbackArg);
s32 IsRemoteCallPending(RemoteCallClient* self);
#ifdef __cplusplus
}
#endif

#endif
