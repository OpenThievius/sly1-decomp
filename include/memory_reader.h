// SPDX-License-Identifier: CC0-1.0
// Where the ring buffer's bytes come from: a source of bytes (ByteSource) and its two kinds, a
// block of memory (MemoryReader) and a source with nothing in it (EmptySource). Written for this
// project from what the game's code does.
//
// FillRingBuffer asks its source for bytes through Read; FillRingBufferFromMemory builds a
// MemoryReader on its stack over a block. Nothing builds an EmptySource.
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
    u8* base;               // 0x04: the bytes
    s32 size;               // 0x08: how many bytes it was made with (set, never read)
    s32 pos;                // 0x0C: how far it has read
    s32 remain;             // 0x10: bytes left

    s32 Read(s32 count, void* dst);
};

// A source with no bytes: Read always gives back 0.
class EmptySource : public ByteSource {
public:
    s32 Read(s32 count, void* dst);
};

#endif
