// SPDX-License-Identifier: CC0-1.0
// The handle CreateStateWalker(owner, a, key, b) makes for an object: taken from the world's pool
// at World+0x1B88 (PopZeroedFreeSlot; InitWorldPools makes it of 0x100 entries of 0x40 bytes), its table
// g_stateWalkerMethods stored at +0, and put in the world's list at +0x1B94 and the owner's at +0x48.
// StateTrigger::walker holds one, and so do TintBlendCollider+0x75C, Vault+0x614, ModeWalker+0xBBC and PathSpeedCollider+0x6C8. GetStateWalkerTargetKey,
// TeleportStateWalker, StartNextStateWalkerEdge and NotifyStateWalkerChange (state_walker.cpp) read it. Written for this project
// from what retail's code does (matching/build/swarm/st3/groups.tsv, g1937).
#ifndef STATE_WALKER_H
#define STATE_WALKER_H

#include "common.h"

struct StateGraph;
struct StateEdge;
struct AnimationPlayer;
struct QueuedCall;

struct StateWalker {
    const void* vt;         // 0x00: g_stateWalkerMethods
    u8 pad04[0x08 - 0x04];
    StateWalker* next;      // 0x08: in its graph's list (FindListNodeByKey walks it)
    u8 pad0C[0x10 - 0x0C];
    StateWalker* worldNext; // 0x10: in World::walkerHandles (offset 0x10; FindObjectHandle walks it)
    u8 pad14[0x18 - 0x14];
    StateGraph* owner;      // 0x18: CreateStateWalker's first argument; GetStateWalkerTargetKey, TeleportStateWalker
    BaseObject* object;     // 0x1C: the second: the object it drives, its key in the graph's list
    s32 playerFlags;        // 0x20: the fourth
    AnimationPlayer* player; // 0x24: what plays the current edge's animation (StartNextStateWalkerEdge); a
                             // message from it names it as its source (HandleModeWalkerNotification)
    s32 currentEntry;       // 0x28: TeleportStateWalker
    s32 nextEntry;          // 0x2C: -1 at set-up; TeleportStateWalker
    s32 index;              // 0x30: GetStateWalkerTargetKey, TeleportStateWalker
    StateEdge* edge;        // 0x34: the edge it is on (StartNextStateWalkerEdge)
    f32 speed;              // 0x38: 1 at set-up; the speed along an edge
    QueuedCall* calls;      // 0x3C: told of each change (CallStateWalkerListeners), released with it
};

typedef char check_StateWalker[sizeof(StateWalker) == 0x40 ? 1 : -1];

#endif
