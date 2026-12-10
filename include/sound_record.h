// SPDX-License-Identifier: CC0-1.0
// The 0x24-byte record at PlacedObject::soundRecord (placed_object.h): EnsureSoundRecord has InitSoundParams make it when the
// field is empty, class 0x02's slot 9 (CopyPlacedObject) copies it with CopyToFrontMemory(0x24, src),
// and HandlePlacedObjectNotification (slot 13) and SetPlacedObjectFrozen (slot 20) read it. Written for this project from
// what retail's code does (matching/build/swarm/st3/groups.tsv, g885). InitSoundParams makes it with its
// defaults.
#ifndef SOUND_RECORD_H
#define SOUND_RECORD_H

#include "common.h"
#include "shapes.h"   // U64P
struct PlayingSound;    // playing_sound.h

struct SoundRecord {
    union {
        s32 soundId;        // 0x00: HandlePlacedObjectNotification
        void* p00;          // 0x00: SetPlacedObjectFrozen
    };
    f32 outerRange;         // 0x04: HandlePlacedObjectNotification, SetPlacedObjectFrozen
    f32 innerRange;         // 0x08
    f32 baseVolume;         // 0x0C
    f32 pitch;              // 0x10
    union {
        U64P interval;      // 0x14: intervalMin and intervalMax as one pair, moved with ldl/ldr
                            // (SetSoundRecordPair, GetSoundRecordPair, StartSoundWithParams)
        struct {
            f32 intervalMin;  // 0x14: the low and high seconds between a repeating sound's plays
            s32 intervalMax;  // 0x18  (StartSoundEffect's interval pair); -1.0 at set-up for none
                              // (InitSoundParams)
        };
    };
    union {
        s32 soundWord;      // 0x1C: HandlePlacedObjectNotification
        PlayingSound* sound; // 0x1C: SetPlacedObjectFrozen
    };
    f32 startParam;         // 0x20
};

typedef char check_SoundRecord[sizeof(SoundRecord) == 0x24 ? 1 : -1];

#endif
