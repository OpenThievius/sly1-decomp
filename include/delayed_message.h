// SPDX-License-Identifier: CC0-1.0
// The delayed message: a spawn message held back for a record member.
#ifndef DELAYED_MESSAGE_H
#define DELAYED_MESSAGE_H

#include "common.h"
#include "base_object.h"
#include "object_message.h"

struct HoldingMember;   // transform_object.h

// Taken from World::delayedMessagePool by SendMessageAfterDelay, queued in World::delayedMessages and
// given to HandleSpawnMessage when it is due (DispatchDelayedMessages).
struct DelayedMessage {
    HoldingMember* receiver;
    SlotMessage body;
    f32 due;                // the game time to send it at
    ListLink link;          // in World::delayedMessages
};

#endif
