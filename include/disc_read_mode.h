// SPDX-License-Identifier: CC0-1.0
// How the disc library reads sectors (ReadDiscSectors, src/sdk/cdvd.c, copies the three bytes into
// its request): the tries, the speed and the sector pattern (2048, 2328 or 2340 bytes a sector).
// The game passes g_discReadMode (global_tables.cpp: 0x7F tries, speed 1, 2048-byte sectors)
// as one (disc_access.cpp, StartDiscRead in iop_commands.cpp). C and C++. Written for
// this project from the game's code.
#ifndef DISC_READ_MODE_H
#define DISC_READ_MODE_H

#include "common.h"

typedef struct __attribute__((aligned(4))) DiscReadMode {
    u8 tries;       // 0x00
    u8 speed;       // 0x01
    u8 pattern;     // 0x02
    u8 reserved;    // 0x03
} DiscReadMode;

#endif
