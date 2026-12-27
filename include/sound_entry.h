// SPDX-License-Identifier: CC0-1.0
#ifndef SOUND_ENTRY_H
#define SOUND_ENTRY_H

#include "common.h"

// A sound effect: the bank that holds it and its index there.
struct SoundEntry {
    s32 bank;
    s32 index;
};

#endif
