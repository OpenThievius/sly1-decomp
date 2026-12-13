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
    u32 length;                 // 0x00
    s32 commonDelta;            // 0x04
    void* codeStart;            // 0x08: the first code address it covers, 0 for none (CountFrameDescriptions skips
                                //       it); compared with and copied into the unwinder's void* pc
                                //       (FindFrameDescription, FindFrameUnwindState), never dereferenced; the sort
                                //       reads it as KeyedElem::key
    u32 range;                  // 0x0C: the length of that code in bytes
} FrameDesc;

typedef struct FrameTable {
    u32 start;                  // 0x00
    u32 end;                    // 0x04
    FrameDesc* records;         // 0x08
    FrameDesc** sorted;         // 0x0C
    u32 count;                  // 0x10
    struct FrameTable* next;    // 0x14
} FrameTable;

#endif
