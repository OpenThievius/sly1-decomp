// SPDX-License-Identifier: CC0-1.0
// A buffered writer: AppendToOutputBuffer(w, text, n) writes into it, FlushOutputBuffer flushes the
// 0x400-byte staging area buf, and its destructor flushes it. It writes through a file handle
// or into a memory target, one constructor each. FormatStringArg, FormatIntegerArg,
// FormatFloatArg, FormatConversionArg and FormatToOutputBuffer (text_format.cpp) write through it.
#ifndef OUTPUT_BUFFER_H
#define OUTPUT_BUFFER_H

#include "common.h"

// The size of the output buffer's staging area (AppendToOutputBuffer flushes when it holds this
// many bytes).
#define OUTPUT_BUFFER_STAGING_SIZE 1024

struct OutputBuffer {
    u8* target;             // AppendToOutputBuffer (memory written to directly when set)
    s32 capacity;           // AppendToOutputBuffer (limit of target)
    s32 used;               // AppendToOutputBuffer (bytes written into target)
    s32 handle;             // FlushOutputBuffer (negative: no output)
    s32 count;              // FormatConversionArg, FormatToOutputBuffer
    s32 pending;            // FlushOutputBuffer, AppendToOutputBuffer (bytes buffered)
    u8 buf[OUTPUT_BUFFER_STAGING_SIZE]; // the staging area (AppendToOutputBuffer, FlushOutputBuffer)

    OutputBuffer(s32 handle);
    OutputBuffer(u8* target, s32 capacity);
    ~OutputBuffer();
};

typedef char check_OutputBuffer[sizeof(OutputBuffer) == 0x418 ? 1 : -1];

#endif
