// SPDX-License-Identifier: CC0-1.0
// The C library's state record, which g_libraryState points to (src/sdk/library_state.c defines
// both): the error number GetErrorNumberAddress gives the address of (errno.c) and the signals set
// (signal.c, signal_calls.c), the random seed (random.cpp) and the signal handlers' table
// (signal.c), with the three stream records at its end. C and C++. Written for this project from
// the game's code and data.
#ifndef LIBRARY_STATE_H
#define LIBRARY_STATE_H

#include "common.h"

// One of the three stream records at the state record's end (0x58 bytes each). No code of the
// game reads their fields and they start as zeros: a byte array of each one's size.
typedef struct LibraryStream {
    u8 b[0x58];
} LibraryStream;

typedef struct LibraryState {
    s32 error;                          // 0x000: the error number
    LibraryStream* streams[3];          // 0x004: streamRecords' three records
    u32 pad010[9];                      // 0x010
    const char* currentLocale;          // 0x034: the locale's name, "C"; no code of the game reads it
    u32 pad038[8];                      // 0x038
    u32 randomSeed;                     // 0x058: SeedRandom's, 1 at first
    u32 pad05C[0x5E];                   // 0x05C
    s32* signalHandlers;                // 0x1D4: the 32 signal handlers, made on first use (MakeSignalTable)
    u32 pad1D8[3];                      // 0x1D8
    LibraryStream streamRecords[3];     // 0x1E4
} LibraryState;

typedef char check_LibraryState[sizeof(LibraryState) == 0x2EC ? 1 : -1];

extern LibraryState* g_libraryState;

#endif
