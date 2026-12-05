// SPDX-License-Identifier: CC0-1.0
// A request for a sound level: a 12-byte record of the pool at World::soundLevelEntryPool, kept on
// World::soundLevelEntries (PushSoundLevel makes one). The highest level among them is the current one
// (RecomputeSoundLevel); the IOP is sent the level plus 20. Objects hold the one they pushed and
// give it back with RemoveSoundLevelAndRecompute. Written for this project from
// what retail's code does.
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
