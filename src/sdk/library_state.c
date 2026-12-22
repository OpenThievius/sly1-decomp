/* SPDX-License-Identifier: CC0-1.0 */
/* The C library's state. */
#include "library_state.h"

LibraryState g_libraryStateStorage = {
    0,
    { &g_libraryStateStorage.streamRecords[0], &g_libraryStateStorage.streamRecords[1], &g_libraryStateStorage.streamRecords[2] },
    { 0 },
    "C",
    { 0 },
    1,
};
LibraryState* g_libraryState = &g_libraryStateStorage;
