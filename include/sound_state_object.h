// SPDX-License-Identifier: CC0-1.0
// Class 0x44 (descriptor g_soundStateObjectClass, 0x570 bytes), a direct child of class 0x03: a state
// (0x550) with a sound (0x560). Written for this project from what retail's code does
// (matching/config/us/classes.tsv); one struct. Its descriptor
// has class 0x03's slots (desc03()).
#ifndef SOUND_STATE_OBJECT_H
#define SOUND_STATE_OBJECT_H

#include "collider.h"

// Eight bytes its copy method keeps across the copy, read as one unaligned doubleword.
struct __attribute__((packed)) PackedWord8 {
    u64 v;
};

struct ChestHuntManager;  // chest_hunt_manager.h

struct SoundStateObject : Collider {
    s32 state;      // 0x550: -1 at set-up (InitSoundStateObject)
    f32 stateTime;  // 0x554: the time of the last state change (SetSoundStateObjectState)
    ChestHuntManager* controller; // 0x558: the chest hunt manager that keeps it in its lists (ResolveChestHuntManagerLinks); no reader
    StateGraph* soundGraph; // 0x55C: the graph of its sound states (the start method starts a walker on it)
    StateWalker* soundWalker; // 0x560: that walker (CreateStateWalker); SetSoundStateObjectState moves it to each state's sound
    BaseObject* anchorChild; // 0x564: the first child of kind 0x7E (the start method)
    union {
        PackedWord8 keptBytes;  // 0x568: kept across the copy method (CopySoundStateObject)
        SoundStateObject* listNext; // 0x568: the link in the gauge collider's lists (RaiseAssistForSwampSkiffResult)
    };
};

typedef char check_SoundStateObject[sizeof(SoundStateObject) == 0x570 ? 1 : -1];

#endif
