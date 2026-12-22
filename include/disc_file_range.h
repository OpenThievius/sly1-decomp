// SPDX-License-Identifier: CC0-1.0
// Where a file is on the disc: its first sector and its size in bytes, as unmasked from its key
// (disc_file_key.h).
#ifndef DISC_FILE_RANGE_H
#define DISC_FILE_RANGE_H

#include "common.h"

struct DiscFileRange {
    s32 sector;
    s32 size;               // 0: no file
};

typedef char check_DiscFileRange[sizeof(DiscFileRange) == 8 ? 1 : -1];

#endif
