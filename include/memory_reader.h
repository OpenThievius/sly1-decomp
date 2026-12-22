// SPDX-License-Identifier: CC0-1.0
// Where a ring buffer's bytes come from (FillRingBuffer).
#ifndef MEMORY_READER_H
#define MEMORY_READER_H

#include "common.h"

// A source of bytes. Read copies up to count bytes to dst and gives back how many it copied, 0 once
// the source has no more.
class ByteSource {
public:
    virtual s32 Read(s32 count, void* dst) = 0;
};

// The bytes of a block of memory, read from its start.
class MemoryReader : public ByteSource {
public:
    u8* base;               // the bytes
    s32 size;               // how many bytes it was made with
    s32 pos;                // how far it has read
    s32 remain;             // bytes left

    s32 Read(s32 count, void* dst);
};

// A source with no bytes: Read always gives back 0.
class EmptySource : public ByteSource {
public:
    s32 Read(s32 count, void* dst);
};

#endif
