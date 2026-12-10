// SPDX-License-Identifier: CC0-1.0
// Kind v249d: a memory reader, a C++ object with one virtual (GCC vtable g_memoryReaderMethods). Written for
// this project from what retail's code does (matching/config/us/tables.tsv, kinds.tsv).
//
// FillRingBufferFromMemory builds one on its stack and hands it to FillRingBuffer, which asks it for bytes
// through entry 1 (ReadMemoryReader): `fn((u8*)port + delta, count, dst)`. A plain struct with an
// explicit vptr: the entries are GCC 2.95's {s16 delta; s16 index; fn}, entry 0 being
// {offset-to-top, rtti} = {0, 0, 0}. No `virtual`, so GCC emits nothing of its own (the table is
// defined in ring_buffer.cpp as a table of functions).
#ifndef MEMORY_READER_H
#define MEMORY_READER_H

#include "common.h"

struct MemoryReader;

struct MemoryReaderMethods {
    s16 adj0; s16 idx0; void* fn0;                                              // 0x00
    s16 adj1; s16 idx1; s32 (*read)(MemoryReader* self, s32 count, void* dst);  // 0x08
    s16 adj2; s16 idx2; void* fn2;                                              // 0x10
};

struct MemoryReader {
    const MemoryReaderMethods* methods; // 0x00
    u8* base;               // 0x04: the bytes
    s32 size;               // 0x08: how many bytes it was made with (set, never read)
    s32 pos;                // 0x0C: how far it has read
    s32 remain;             // 0x10: bytes left (ReadMemoryReader)
};

#endif
