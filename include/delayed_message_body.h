// SPDX-License-Identifier: CC0-1.0
// The delayed message body record.
#ifndef DELAYED_MESSAGE_BODY_H
#define DELAYED_MESSAGE_BODY_H

#include "common.h"

struct DelayedMessageBody { Quad16 q[5]; };
struct DelayedMessage { void* owner; u8 pad0[0xC]; DelayedMessageBody body; f32 due; };

#endif
