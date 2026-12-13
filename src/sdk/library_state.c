/* SPDX-License-Identifier: CC0-1.0 */
/* The C library's state record and the pointer to it (g_libraryState), which the
 * library's functions read: the error number (errno.c), the random seed (random.cpp), the signal
 * table (signal.c). A file with no code: the record, and the string "C" it points to at +0x34.
 * C, built by the Linux cc1 of 2.9-ee-991111-01 like the C library's other files
 * (config/cflags.tsv, docs/TOOLCHAIN.md). */
#include "common.h"
#include "library_state.h"

/* The record (include/library_state.h): its words at +4, +8 and +0xC point at the three stream
 * records at its end (+0x1E4, +0x23C and +0x294), +0x34 at the string "C", and the random seed
 * starts at 1. */
LibraryState g_libraryStateStorage = { 0,
                                       { &g_libraryStateStorage.streamRecords[0], &g_libraryStateStorage.streamRecords[1],
                                         &g_libraryStateStorage.streamRecords[2] },
                                       { 0 }, "C", { 0 }, 1 };
LibraryState* g_libraryState = &g_libraryStateStorage;
