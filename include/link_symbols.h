// SPDX-License-Identifier: CC0-1.0
// The symbols the linker script defines (link/sly1.ld). None is an object: a length or a size is the
// symbol's address.
#ifndef LINK_SYMBOLS_H
#define LINK_SYMBOLS_H

#include "common.h"

extern u8 g_codeChecksumLength[];       // the code the checksum when a level loads covers
extern u8 g_codeChecksumSize[];
extern u8 g_memoryChecksumLength[];     // the code the background checksum covers (StepMemoryChecksum)
extern u8 g_movieChecksumLength[];
extern u8 g_globalPointer[];
extern u8 g_heapBase[];                 // where the memory above the program starts
extern u8 g_heapBaseRoundUp[];          // the same plus 15, to be rounded down to a quadword

#endif
