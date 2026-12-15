// SPDX-License-Identifier: CC0-1.0
// The unwinder's record of a registered block of exception frame information (src/sdk/unwind.c,
// RegisterFrameInfo fills it): the code it covers, its frame description records, its sorted
// table of them, how many there are, and the next registered block. The program's own block
// (g_programFrameTable, src/sdk/frame_info_registration.cpp) is registered at startup. C and C++.
// Written for this project from the game's code.
#ifndef FRAME_TABLE_H
#define FRAME_TABLE_H

#include "common.h"

// A frame description record: its length, the distance back to its common record, the code it
// covers.
typedef struct FrameDesc {
    u32 length;
    s32 commonDelta;
    void* codeStart;            // the first code address it covers, 0 for none (CountFrameDescriptions skips
                                //       it); compared with and copied into the unwinder's void* pc
                                //       (FindFrameDescription, FindFrameUnwindState), never dereferenced; the sort
                                //       reads it as KeyedElem::key
    u32 range;                  // the length of that code in bytes
} FrameDesc;

typedef struct FrameTable {
    u32 start;
    u32 end;
    FrameDesc* records;
    FrameDesc** sorted;
    u32 count;
    struct FrameTable* next;
} FrameTable;

#endif
