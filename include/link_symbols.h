// SPDX-License-Identifier: CC0-1.0
// The symbols link/sly1.ld defines: the global pointer, the heap's start (and the same rounded
// up), and the sizes and lengths the code checksums cover. Each is an address the linker
// gives, not an object: the C takes its address (a length is the symbol's address).
#ifndef LINK_SYMBOLS_H
#define LINK_SYMBOLS_H

#include "common.h"

extern u8 g_codeChecksumLength[];
extern u8 g_codeChecksumSize[];
extern u8 g_globalPointer[];
extern u8 g_heapBase[];
extern u8 g_heapBaseRoundUp[];
extern u8 g_memoryChecksumLength[];
extern u8 g_movieChecksumLength[];

#endif
