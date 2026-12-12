// SPDX-License-Identifier: CC0-1.0
// The delayed message body record, and the delayed message that holds it.
#ifndef DELAYED_MESSAGE_BODY_H
#define DELAYED_MESSAGE_BODY_H

#include "common.h"
#include "base_object.h"

struct DelayedMessageBody { Quad16 q[5]; };

// A message held back by SendMessageAfterDelay (a slot of World::delayedMessagePool, queued in
// World::delayedMessages): the receiver, the 0x50-byte message, the time it is due.
struct DelayedMessage {
    void* owner;            // 0x00
    u8 pad0[0xC];
    DelayedMessageBody body; // 0x10
    f32 due;                // 0x60
    ListLink link;          // 0x64: the link in World::delayedMessages
};

#endif
