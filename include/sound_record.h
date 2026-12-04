// SPDX-License-Identifier: CC0-1.0
// The 0x24-byte record at PlacedObject::soundRecord (placed_object.h): func_0012ABA8 has func_001BE4D8 make it when the
// field is empty, class 0x02's slot 9 (func_00127048) copies it with func_0018D568(0x24, src),
// and func_00127378 (slot 13) and func_0015FBB8 (slot 20) read it. Written for this project from
// what retail's code does (build/swarm/st3/groups.tsv, g885). func_001BE4D8 makes it with its
// defaults.
#ifndef SOUND_RECORD_H
#define SOUND_RECORD_H

#include "common.h"
#include "shapes.h"   // U64P

struct SoundRecord {
    union {
        s32 soundId;        // 0x00: func_00127378
        void* p00;          // 0x00: func_0015FBB8
    };
    f32 outerRange;         // 0x04: func_00127378, func_0015FBB8
    f32 innerRange;         // 0x08
    f32 baseVolume;         // 0x0C
    f32 pitch;              // 0x10
    union {
        U64P b14;           // 0x14: an eight-byte pair, moved with ldl/ldr (func_0012AD30, func_0012AF00)
                            // and handed on as a block (func_001BFCD8)
        struct {
            f32 intervalMin;  // 0x14: the low and high seconds between a repeating sound's plays
            s32 intervalMax;  // 0x18  (StartSoundEffect's interval pair); -1.0 at set-up for none
                              // (InitSoundParams)
        };
    };
    union {
        s32 soundWord;      // 0x1C: func_00127378
        void* sound;        // 0x1C: func_0015FBB8
    };
    f32 startParam;         // 0x20
};

typedef char check_SoundRecord[sizeof(SoundRecord) == 0x24 ? 1 : -1];

#endif
