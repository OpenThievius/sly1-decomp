// SPDX-License-Identifier: CC0-1.0
// A buffered writer into memory, a file or the debug print, which the text formatting writes through
// (text_format.cpp).
#ifndef OUTPUT_BUFFER_H
#define OUTPUT_BUFFER_H

#include "common.h"

// The size of the staging area, which is written out each time it fills.
#define OUTPUT_BUFFER_STAGING_SIZE 1024

struct OutputBuffer {
    u8* target;             // the memory written to, null when writing to a file or the debug print
    s32 capacity;           // the size of target, 0 for no limit
    s32 used;               // the bytes written into target
    s32 file;               // the file written to, negative for none
    s32 count;              // all the bytes taken so far
    s32 pending;            // the bytes in the staging area
    u8 buf[OUTPUT_BUFFER_STAGING_SIZE]; // the staging area

    OutputBuffer(s32 file);
    OutputBuffer(u8* target, s32 capacity);
    ~OutputBuffer();
};

typedef char check_OutputBuffer[sizeof(OutputBuffer) == 0x418 ? 1 : -1];

#endif
