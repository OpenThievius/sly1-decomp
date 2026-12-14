// SPDX-License-Identifier: CC0-1.0
// A request for a sound level: a 12-byte record of the pool at World::soundLevelEntryPool, kept on
// World::soundLevelEntries (PushSoundLevel makes one). The highest level among them is the current
// one (RecomputeSoundLevel); the IOP is sent the level plus 20 (IOP command 0x27, so 0 to 127): at
// once when it rises above 0, otherwise one notch every three frames (UpdateSoundEmitters).
// Objects and scripts (PushSoundLevelBuiltin) hold the one they pushed and give it back with
// RemoveSoundLevelAndRecompute or ReleaseSoundLevel: an alerted guard squad, a sounding alarm and a
// Carmelita chaser with a tune push the top, 0x6B; a flashlight guard near its target and the
// player in a sneak, vault or invisibility context mode push the bottom, -20. Below 0 the music
// fades toward two thirds (VOLUME_ROW_SOUND_LEVEL) and the player's footsteps add a drone
// (PlaySoundWithWanderingPitch). A script can also set World::soundLevel, which SetWorldSoundLevel
// sends to the IOP as it is (no +20), overriding the stepping. Written for this project from what
// the game's code does.
#ifndef SOUND_LEVEL_H
#define SOUND_LEVEL_H

#include "common.h"

struct SoundLevelEntry {
    s32 level;              // 0x00: -20 to 0x6B (PushSoundLevel)
    u8 pad4[8];
};

typedef char check_SoundLevelEntry[sizeof(SoundLevelEntry) == 0xC ? 1 : -1];

// The level the current one replaced (PushSoundLevel, RemoveSoundLevelAndRecompute), or -100 for none
// (SetElementStackState sets it so); sound_system.cpp defines it.
extern s32 g_previousSoundLevel;

#endif
