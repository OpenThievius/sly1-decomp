// SPDX-License-Identifier: CC0-1.0
// The sound level: how alarmed the music sounds. Objects and scripts push a level and hold it until
// they give it back (ReleaseSoundLevel, RemoveSoundLevelAndRecompute): an alerted guard squad, a
// sounding alarm and a hunting Carmelita push the top one, a flashlight guard near its target and the
// player in a sneak, vault or invisibility move the bottom one. The highest pushed is the current
// one. UpdateSoundSystem takes the IOP toward it, at once when it rises above 0, otherwise one notch
// every three frames; below 0 the music fades (VOLUME_ROW_SOUND_LEVEL) and Sly's footsteps play the
// sneaking notes (PlaySneakNote). A script can also set World::soundLevel, which goes to the IOP as
// it is and overrides the stepping.
#ifndef SOUND_LEVEL_H
#define SOUND_LEVEL_H

#include "base_object.h"

// A level someone holds.
struct SoundLevelEntry {
    s32 level;              // SOUND_LEVEL_MIN to SOUND_LEVEL_MAX
    ListLink link;          // on World::soundLevelEntries
};

// The lowest and highest level.
#define SOUND_LEVEL_MIN (-20)
#define SOUND_LEVEL_MAX 107

typedef char check_SoundLevelEntry[sizeof(SoundLevelEntry) == 0xC ? 1 : -1];

// g_previousSoundLevel, below any real level, once the IOP's level has caught up with the wanted
// one, so that UpdateSoundSystem stops stepping it.
#define SOUND_LEVEL_SETTLED (-100)

#endif
