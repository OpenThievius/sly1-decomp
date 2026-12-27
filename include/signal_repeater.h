// SPDX-License-Identifier: CC0-1.0
// Bentley's signal repeaters, the checkpoints of the levels (signal_repeater.cpp). Sly activates one by
// passing it, when it snaps his picture, or by hitting it; after a lost life he comes back there.
#ifndef SIGNAL_REPEATER_H
#define SIGNAL_REPEATER_H

#include "collider.h"

struct Animation;       // animation.h
struct ZoneShape;       // transform_object.h
struct StateGraph;      // state_graph.h
struct StateWalker;     // state_walker.h

#define SIGNAL_REPEATER_ANIMATION_CAPACITY 4
#define SIGNAL_REPEATER_TRIGGER_CAPACITY 4

struct SignalRepeater : Collider {
    s32 animationIdCount;
    s32 animationIds[SIGNAL_REPEATER_ANIMATION_CAPACITY]; // the animations the level names by id
    s32 animationCount;
    Animation* animations[SIGNAL_REPEATER_ANIMATION_CAPACITY]; // played as it activates
    s32 triggerIdCount;
    s32 triggerIds[SIGNAL_REPEATER_TRIGGER_CAPACITY]; // the trigger shapes the level names by id
    s32 triggerCount;
    ZoneShape* triggers[SIGNAL_REPEATER_TRIGGER_CAPACITY]; // the shapes Sly activates it by entering
    s32 arrivalId;          // the id of arrivalPoint, or OBJECT_ID_NONE for the one among its children
    BaseObject* arrivalPoint; // where Sly comes back
    StateGraph* stateGraph;
    StateWalker* walker;    // SIGNAL_REPEATER_KEY_INACTIVE and the following keys
    s32 flagIndex;          // its flag in g_flagTable: it was activated
    s32 ordinal;            // its place among the level's repeaters, a mark of progress (LowerAssistForProgress)
    u8 reserved[8];
};

typedef char check_SignalRepeater[sizeof(SignalRepeater) == 0x5C0 ? 1 : -1];

#endif
