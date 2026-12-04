// SPDX-License-Identifier: CC0-1.0
// Class 0x44 (descriptor D_0021D978, 0x570 bytes), a direct child of class 0x03: a state
// (0x550) with a sound (0x560). Written for this project from what retail's code does
// (config/us/classes.tsv); one struct. Its descriptor
// has class 0x03's slots (desc03()).
#ifndef SOUND_STATE_OBJECT_H
#define SOUND_STATE_OBJECT_H

#include "collider.h"

// Eight bytes slot 9 keeps across the copy, read as one unaligned doubleword.
struct __attribute__((packed)) PackedWord8 {
    u64 v;
};

struct PairController;  // pair_controller.h

struct SoundStateObject : Collider {
    s32 state;  // 0x550: -1 at set-up (func_001A7520)
    f32 stateTime;  // 0x554: the time of the last state change (func_001A76A0)
    PairController* controller;  // 0x558: the pair controller that keeps it in its lists (ResolvePairControllerLinks); no reader
    void* soundId;  // 0x55C: the sound's id (slot 16 starts it)
    void* soundHandle;  // 0x560: the sound's handle (func_001B6290)
    BaseObject* child7E;  // 0x564: the first child of kind 0x7E (slot 16)
    union {
        PackedWord8 keptBytes;  // 0x568: kept across slot 9 (func_001A7588)
        SoundStateObject* listNext; // 0x568: the link in the gauge collider's lists (func_001973D8)
    };
};

typedef char check_SoundStateObject[sizeof(SoundStateObject) == 0x570 ? 1 : -1];

#endif
