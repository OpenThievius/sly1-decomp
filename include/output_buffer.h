// SPDX-License-Identifier: CC0-1.0
// A buffered writer: AppendToOutputBuffer(w, text, n) writes into it, FlushOutputBuffer flushes the
// 0x400-byte staging area at 0x18, and DestroyOutputBuffer(w, flags) is its destructor (it flushes, and with
// flags & 1 frees it with FreeObjectMemory). FormatStringArg, FormatIntegerArg, FormatFloatArg,
// FormatConversionArg and FormatToOutputBuffer (text_format.cpp) write through it. Written for this project
// from what the game's code does.
#ifndef OUTPUT_BUFFER_H
#define OUTPUT_BUFFER_H

#include "common.h"

struct OutputBuffer {
    union {
        u8* target;         // 0x00: AppendToOutputBuffer (memory written to directly when set)
        s32 targetWord;     // 0x00: FlushOutputBuffer tests it
    };
    s32 capacity;           // 0x04: AppendToOutputBuffer (limit of target)
    s32 used;               // 0x08: AppendToOutputBuffer (bytes written into target)
    s32 handle;             // 0x0C: FlushOutputBuffer (negative: no output)
    s32 count;              // 0x10: FormatConversionArg, FormatToOutputBuffer
    s32 pending;            // 0x14: FlushOutputBuffer, AppendToOutputBuffer (bytes buffered)
    u8 buf[0x400];          // 0x18: the staging area (AppendToOutputBuffer, FlushOutputBuffer)
};

typedef char check_OutputBuffer[sizeof(OutputBuffer) == 0x418 ? 1 : -1];

#endif
