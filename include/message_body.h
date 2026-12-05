// SPDX-License-Identifier: CC0-1.0
// What a message carries to class 0x05's slot 13 (HandleSwitchedColliderNotification, switched_collider.h) and its overrides
// (HandleJetpackNotification, HandleModeWalkerNotification, HandleTintBlendColliderNotification, HandlePlayerLinkedColliderNotification): three words, built on the
// senders' stacks. Written for this project from what retail's code does (g2027).
// HandlePathFollowerNotification also receives an object there (a kind at 0x08 and a link at
// 0x6CC), which is a class's object, not this record.
#ifndef MESSAGE_BODY_H
#define MESSAGE_BODY_H

#include "common.h"

struct MessageBody {
    s32 sourceId;               // 0x00
    s32 f4;                 // 0x04: HandleJetpackNotification, HandleTintBlendColliderNotification, HandlePlayerLinkedColliderNotification
    s32 code;               // 0x08
};

#endif
