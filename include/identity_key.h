// SPDX-License-Identifier: CC0-1.0
// Comparing the keys of files of the disc (disc_file_key.h).
#ifndef IDENTITY_KEY_H
#define IDENTITY_KEY_H

#include "common.h"
#include "disc_file_key.h"
#ifdef VERSION_EU
#include "pal_language.h"
#endif

// Whether two keys name the same file: they are one key, or both exist and hold the same id.
inline s32 IsSameDiscFile(const DiscFileKey* a, const DiscFileKey* b)
{
    if (a == b) return 1;
    if (!a) return 0;
    if (!b) return 0;
    return ((a->maskedId ^ a->idMask) ^ (b->maskedId ^ b->idMask)) == 0;
}

#endif
