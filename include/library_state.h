// SPDX-License-Identifier: CC0-1.0
// The C library's state record, which g_libraryState points to (src/sdk/library_state.c defines
// both): the error number GetErrorNumberAddress gives the address of (errno.c) and the signals set
// (signal.c, signal_calls.c), the random seed (random.cpp) and the signal handlers' table
// (signal.c), with the three stream records at its end. C and C++.
#ifndef LIBRARY_STATE_H
#define LIBRARY_STATE_H

#include "common.h"

// One of the three stream records at the state record's end (0x58 bytes each). No code of the
// game reads their fields and they start as zeros: a byte array of each one's size.
typedef struct LibraryStream {
    u8 b[88];
} LibraryStream;

// The stream records of the state record (LibraryState::streamRecords).
#define LIBRARY_STREAM_COUNT 3

typedef struct LibraryState {
    s32 error;                          // the error number
    LibraryStream* streams[LIBRARY_STREAM_COUNT]; // streamRecords' three records
    u32 reservedAfterStreams[9];
    const char* currentLocale;          // the locale's name, "C"; no code of the game reads it
    u32 reservedAfterLocale[8];
    u32 randomSeed;                     // SeedRandom's, 1 at first
    u32 reservedAfterSeed[94];
    s32* signalHandlers;                // the 32 signal handlers, made on first use (MakeSignalTable)
    u32 reservedAfterSignals[3];
    LibraryStream streamRecords[LIBRARY_STREAM_COUNT];
} LibraryState;

typedef char check_LibraryState[sizeof(LibraryState) == 0x2EC ? 1 : -1];

#endif
