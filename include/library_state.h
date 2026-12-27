// SPDX-License-Identifier: CC0-1.0
// The state the C library's functions keep between calls (src/sdk/library_state.c). C and C++.
#ifndef LIBRARY_STATE_H
#define LIBRARY_STATE_H

#include "common.h"

// A standard stream. The game uses none.
typedef struct LibraryStream {
    u8 reserved[88];
} LibraryStream;

#define LIBRARY_STREAM_COUNT 3

typedef void (*SignalHandler)(s32 signal);

typedef struct LibraryState {
    s32 error;                                      // errno
    LibraryStream* streams[LIBRARY_STREAM_COUNT];   // the standard input, output and error
    u32 reserved4[9];
    const char* currentLocale;                      // the locale's name
    u32 reserved14[8];
    u32 randomSeed;
    u32 reserved23[94];
    SignalHandler* signalHandlers;                  // null until a signal is raised
    u32 reserved118[3];
    LibraryStream streamRecords[LIBRARY_STREAM_COUNT];
} LibraryState;

typedef char check_LibraryState[sizeof(LibraryState) == 0x2EC ? 1 : -1];

#endif
