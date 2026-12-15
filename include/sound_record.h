// SPDX-License-Identifier: CC0-1.0
// The 0x24-byte record at PlacedObject::soundRecord (placed_object.h): EnsureSoundRecord has InitSoundParams make it when the
// field is empty, class 0x02's copy method (CopyPlacedObject) copies it with CopyToFrontMemory(0x24, src),
// and the notification handler (HandlePlacedObjectNotification) and the freeze method (SetPlacedObjectFrozen) read it. Written for this project from
// what the game's code does. InitSoundParams makes it with its
// defaults.
#ifndef SOUND_RECORD_H
#define SOUND_RECORD_H

#include "common.h"
#include "shapes.h"   // U64P
#include "value_range.h"
struct PlayingSound;    // playing_sound.h

struct SoundRecord {
    s32 soundId;            // 0x00: HandlePlacedObjectNotification, SetPlacedObjectFrozen
    f32 outerRange;         // 0x04: HandlePlacedObjectNotification, SetPlacedObjectFrozen
    f32 innerRange;         // 0x08
    f32 baseVolume;         // 0x0C
    f32 pitch;              // 0x10
    ValueRange interval;    // 0x14: the low and high seconds between a repeating sound's plays
                            // (StartSoundEffect's interval pair); a low of -1.0 at set-up for none
                            // (InitSoundParams)
    PlayingSound* sound;    // 0x1C: the sound playing (HandlePlacedObjectNotification, SetPlacedObjectFrozen)
    f32 startParam;         // 0x20
};

typedef char check_SoundRecord[sizeof(SoundRecord) == 0x24 ? 1 : -1];

#endif
