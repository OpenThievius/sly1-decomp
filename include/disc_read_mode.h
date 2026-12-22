// SPDX-License-Identifier: CC0-1.0
// How the disc library reads sectors (ReadDiscSectors, src/sdk/cdvd.c). C and C++.
#ifndef DISC_READ_MODE_H
#define DISC_READ_MODE_H

#include "common.h"

typedef struct __attribute__((aligned(4))) DiscReadMode {
    u8 tries;
    u8 speed;
    u8 pattern;             // which of a sector's bytes are read: 2048, 2328 or 2340 of them
    u8 reserved;
} DiscReadMode;

#endif
