// SPDX-License-Identifier: CC0-1.0
// A garbage-collected pool of fixed-size entries, the script machine's memory for its cells,
// scopes, bindings, closures and bound methods (script_value.cpp defines the five pools, script_memory.cpp
// the functions). Each entry is a header, which links it into the pool's free or live list and
// holds its mark, followed by its payload.
#ifndef ENTRY_POOL_H
#define ENTRY_POOL_H

#include "common.h"
#include "placement.h"
#include "functions/script_memory.h"
#include "functions/memory_set.h"

// Called on an entry's payload when the sweep frees the entry.
typedef void (*PoolFinalizerFn)(void* payload);

// The header in front of every entry's payload.
struct PoolEntryHeader {
    PoolEntryHeader* next;  // the next entry of the free or live list
    s32 marked;             // set once the collector has reached the entry; the sweep frees the others
};

struct EntryPool {
    s32 stride;             // the bytes from one entry to the next: header and payload
    s32 count;              // how many entries the pool holds
    u8* mem;                // the entries' memory, count * stride bytes
    PoolEntryHeader* freeList;
    PoolEntryHeader* liveList; // the entries in use, newest first
    PoolEntryHeader* sweepStart; // the newest entry the sweep may free: a running script may hold later ones unrooted
    PoolFinalizerFn finalizer; // null when the payload needs none
    s32 reserved;

    EntryPool() { finalizer = NULL; }
    ~EntryPool() {}
};

typedef char check_EntryPool[sizeof(EntryPool) == 0x20 ? 1 : -1];

// An object made in a pool: `new (&pool) T` takes an entry and clears it before T's constructor
// runs.
inline void* operator new(size_t size, EntryPool* pool)
{
    void* entry = PopZeroedPoolEntry(pool);
    FillMemory(entry, 0, size);
    return entry;
}

#endif
