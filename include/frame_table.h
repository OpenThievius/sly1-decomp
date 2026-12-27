// SPDX-License-Identifier: CC0-1.0
// The frame tables the compiler writes, which say how to undo the stack frames of the functions of an
// object, and the runtime's record of a table (src/sdk/unwind.c). C and C++.
#ifndef FRAME_TABLE_H
#define FRAME_TABLE_H

#include "common.h"

// A frame description: how to undo the frame of one function. A table is a list of them, with the
// common records they share between, up to a length of 0.
typedef struct FrameDesc {
    u32 length;                 // of what follows it
    s32 commonDelta;            // from the common record to this field; 0 marks a common record itself
    void* codeStart;            // the function, null for one the linker left out
    u32 codeSize;
} FrameDesc;

// A registered table. It is sorted, for a binary search, when an address is first looked up in it.
typedef struct FrameTable {
    u32 codeStart;              // the code it covers, 0 until it is sorted
    u32 codeEnd;
    FrameDesc* records;         // the table as it was registered
    FrameDesc** sorted;         // its descriptions, by their code; until then the table's, as registered
    u32 count;
    struct FrameTable* next;
} FrameTable;

#endif
