// SPDX-License-Identifier: CC0-1.0
// Where a file is on the disc: its first sector and its size in bytes, as unmasked from its key
// (disc_file_key.h).
#ifndef DISC_FILE_RANGE_H
#define DISC_FILE_RANGE_H

#include "common.h"
#include "disc_file_key.h"
#include "functions/heap.h"

struct DiscFileRange {
    s32 sector;
    s32 size;               // 0: no file
    DiscFileRange() { ClearDiscFileRange(this); }
};

typedef char check_DiscFileRange[sizeof(DiscFileRange) == 8 ? 1 : -1];

// Unmasks the place on the disc of the file a key, which may be null, names. Returns whether it names one.
inline s32 LocateDiscFile(DiscFileRange* location, const DiscFileKey* key)
{
    if (!key) {
        return 0;
    }
    s32 size = key->maskedSize ^ key->sizeMask;
    location->size = size;
    location->sector = key->maskedSector ^ key->sectorMask;
    return size != 0;
}

#endif
