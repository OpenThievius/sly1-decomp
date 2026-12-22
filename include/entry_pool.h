// SPDX-License-Identifier: CC0-1.0
// The five pools of fixed-size entries at g_scriptCellPool .. g_scriptMethodPool (value.cpp defines
// them; the values of the script machine are taken from them, PopZeroedPoolEntry).
//
// InitEntryPool(pool, size, count) sets one up: the stride is the entry's size plus 8, the
// memory comes from AllocateFrontMemory, and the entries are chained into the free list through
// their first word (GetPoolEntry gives entry n: mem + n * stride). SetPoolSweepStart,
// ClearPoolMarks and SweepPool walk and unlink the live entries. The constructor and
// destructor are value.cpp's: its static initializer builds the five (ConstructValuePools, with
// ConstructValuePoolsAtStartup and DestroyValuePoolsAtExit).
#ifndef ENTRY_POOL_H
#define ENTRY_POOL_H

#include "common.h"
#include "placement.h"
#include "functions/value_pools.h"
#include "functions/memory_set.h"

// What a pool calls on an entry's payload when its collector frees the entry.
typedef void (*PoolFinalizerFn)(void* payload);

// PoolEntryHeader::state: the collector's mark (value_pools.cpp).
enum PoolEntryState {
    POOL_ENTRY_UNMARKED = 0,    // not reached yet: the sweep frees it
    POOL_ENTRY_MARKED = 1,      // reached by the collector: the sweep keeps it
};

// The header of every entry of an entry pool, 8 bytes before the entry's payload: the link of the
// free or live list, and the state word the collector marks (MarkPoolEntry) and the sweep tests
// (SweepPool).
struct PoolEntryHeader {
    PoolEntryHeader* next;  // the next entry of the free or live list
    s32 state;              // its PoolEntryState: marked once reached, unmarked when cleared (ClearPoolMarks)
};

struct EntryPool {
    s32 stride;             // size + 8 (InitEntryPool); GetPoolEntry multiplies by it
    s32 count;              // entries (InitEntryPool); never read
    u8* mem;                // InitEntryPool, GetPoolEntry
    PoolEntryHeader* freeList; // the first free entry (InitEntryPool, SweepPool)
    PoolEntryHeader* liveList; // the first live entry (SetPoolSweepStart, ClearPoolMarks, SweepPool)
    PoolEntryHeader* sweepStart; // the end mark of the live list: SetPoolSweepStart sets it to the head, SweepPool sweeps after it
    PoolFinalizerFn removeCallback; // set by InitScriptValuePools; SweepPool calls it on removal
    s32 reserved;           // no reader

    EntryPool() { removeCallback = NULL; }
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
