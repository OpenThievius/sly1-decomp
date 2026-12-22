// SPDX-License-Identifier: CC0-1.0
// A file's place on the disc: its first sector and its size in bytes, as unmasked from its key
// (key_record.h). OpenSectorStreamRange and OpenBufferedStreamForKey open one.
#ifndef KEY_ID_H
#define KEY_ID_H

#include "common.h"

struct DiscFileRange {
    s32 sector;
    s32 size;               // 0: no file
};

typedef char check_DiscFileRange[sizeof(DiscFileRange) == 8 ? 1 : -1];

#endif
