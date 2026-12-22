// SPDX-License-Identifier: CC0-1.0
// The key that names a file of the disc (a level, a movie, a sound bank, a stream) in the
// program's tables and in the level data. It holds the file's first sector, its size in bytes and
// its id, each XORed with a mask kept beside it, with two random words among them.
#ifndef DISC_FILE_KEY_H
#define DISC_FILE_KEY_H

#include "common.h"

struct DiscFileKey {
    u32 maskedSector;       // the file's first sector ^ sectorMask
    u32 maskedSize;         // its size in bytes ^ sizeMask; a size of 0 names no file
    u32 maskedId;           // its id ^ idMask, what two keys of one file share (IsSameDiscFile)
    u32 noise[2];           // random, unused
    u32 sectorMask;
    u32 idMask;
    u32 sizeMask;
};

typedef char check_DiscFileKey[sizeof(DiscFileKey) == 0x20 ? 1 : -1];

#endif
