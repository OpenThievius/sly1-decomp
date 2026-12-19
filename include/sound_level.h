// SPDX-License-Identifier: CC0-1.0
// A request for a sound level: a 12-byte record of the pool at World::soundLevelEntryPool, kept on
// World::soundLevelEntries (PushSoundLevel makes one). The highest level among them is the current
// one (RecomputeSoundLevel); the IOP is sent the level plus 20 (IOP command 0x27, so 0 to 127): at
// once when it rises above 0, otherwise one notch every three frames (UpdateSoundEmitters). Objects
// and scripts (PushSoundLevelBuiltin) hold the one they pushed and give it back with
// RemoveSoundLevelAndRecompute or ReleaseSoundLevel: an alerted guard squad, a sounding alarm and a
// Carmelita with a tune push the top, 0x6B; a flashlight guard near its target and the player in a
// sneak, vault or invisibility context mode push the bottom, -20. Below 0 the music fades toward
// two thirds (VOLUME_ROW_SOUND_LEVEL) and the player's footsteps add a drone
// (PlaySoundWithWanderingPitch). A script can also set World::soundLevel, which SetWorldSoundLevel
// sends to the IOP as it is (no +20), overriding the stepping.
#ifndef SOUND_LEVEL_H
#define SOUND_LEVEL_H

#include "base_object.h"

struct SoundLevelEntry {
    s32 level;              // SOUND_LEVEL_MIN to SOUND_LEVEL_MAX (PushSoundLevel)
    ListLink link;          // the link in World::soundLevelEntries
};

// The lowest and highest level an entry holds (PushSoundLevel clamps to them): the bottom pushed by
// a near flashlight guard and the player's sneak moves, the top by an alerted guard squad, a
// sounding alarm and Carmelita.
#define SOUND_LEVEL_MIN (-20)
#define SOUND_LEVEL_MAX 107

typedef char check_SoundLevelEntry[sizeof(SoundLevelEntry) == 0xC ? 1 : -1];

// g_previousSoundLevel when the IOP's level has caught up with the wanted one, so that
// UpdateSoundEmitters stops stepping it; SetWorldSoundLevel stores it too, below any real level.
#define SOUND_LEVEL_SETTLED (-100)

#endif
