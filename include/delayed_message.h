// SPDX-License-Identifier: CC0-1.0
// The delayed message: a spawn message held back for a record member.
#ifndef DELAYED_MESSAGE_H
#define DELAYED_MESSAGE_H

#include "common.h"
#include "base_object.h"
#include "object_message.h"

struct HoldingMember;   // transform_object.h

// A message held back by SendMessageAfterDelay (a slot of World::delayedMessagePool, queued in
// World::delayedMessages): the member it goes to, the 0x50-byte message, the time it is due.
// DispatchDelayedMessages hands the member and the message to HandleSpawnMessage when it is due.
struct DelayedMessage {
    HoldingMember* receiver; // 0x00: SendMessageAfterDelay's member
    u8 receiverPadding[0xC]; // to the 16-aligned message
    SlotMessage body;       // 0x10: a copy of the spawn message
    f32 due;                // 0x60
    ListLink link;          // 0x64: the link in World::delayedMessages
};

#endif
