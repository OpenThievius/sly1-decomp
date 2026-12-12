// SPDX-License-Identifier: CC0-1.0
// What a message carries to class 0x05's slot 13 (HandleSwitchedColliderNotification, switched_collider.h) and its overrides
// (HandleJetpackNotification, HandleTurretVanNotification, HandleHoverBlasterNotification, HandleTurretNotification,
// HandlePlayerNotification): three words, built on the
// senders' stacks. Written for this project from what retail's code does (g2027).
// HandlePathFollowerNotification also receives an object there (a kind at 0x08 and a link at
// 0x6CC), which is a class's object, not this record.
#ifndef MESSAGE_BODY_H
#define MESSAGE_BODY_H

#include "common.h"

struct MessageBody {
    union {
        s32 sourceId;       // 0x00
        void* source;       // 0x00: the sender: the animation player of an animation's message, the
                            //       collider entered or left (HandlePlayerNotification)
    };
    union {
        f32 markerTime;     // 0x04: the time of the marker in its clip (an animation marker's message, placed_object.cpp ANIM_EVENT_MARKER)
        void* object;       // 0x04: the object that entered or left the sender (HandlePlayerNotification)
    };
    s32 code;               // 0x08
};

#endif
