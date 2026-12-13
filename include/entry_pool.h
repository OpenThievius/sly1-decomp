// SPDX-License-Identifier: CC0-1.0
// The five pools of fixed-size entries at g_valueNodePool .. g_hostCallPool (value.cpp defines them;
// the values of the script machine are taken from them, TakePoolEntry). Written for this
// project from what retail's code does.
//
// InitEntryPool(pool, size, count) sets one up: the stride is the entry's size plus 8, the
// memory comes from AllocateFrontMemory, and the entries are chained into the free list through
// their first word (GetPoolEntry gives entry n: mem + n * stride). MarkPoolLiveEnd,
// ClearPoolLiveStates and ReleaseDeadPoolEntries walk and unlink the live entries. The constructor and
// destructor are value.cpp's: its static initializer builds the five (ConstructValuePools, with
// ConstructValuePoolsAtStartup and DestroyValuePoolsAtExit, layout/us/generated.tsv), so they stay as it has them.
#ifndef ENTRY_POOL_H
#define ENTRY_POOL_H

#include "common.h"
#include "placement.h"
#include "functions/value_pools.h"

extern "C" void* FillMemory(void* p, s32 value, s32 size);

// What a pool calls on an entry's payload when its collector frees the entry.
typedef void (*PoolRemoveFn)(void* payload);

// PoolEntryHeader::state: the collector's mark (value_pools.cpp).
enum PoolEntryState {
    POOL_ENTRY_UNMARKED = 0,    // not reached yet: the sweep frees it
    POOL_ENTRY_MARKED = 1,      // reached by the collector: the sweep keeps it
};

// The header of every entry of an entry pool, 8 bytes before the entry's payload: the link of the
// free or live list, and the state word the collector marks (MarkPoolEntryUsed) and the sweep tests
// (ReleaseDeadPoolEntries).
struct PoolEntryHeader {
    PoolEntryHeader* next;  // 0x00: the next entry of the free or live list
    s32 state;              // 0x04: its PoolEntryState: marked once reached, unmarked when cleared (ClearPoolLiveStates)
};

struct EntryPool {
    s32 stride;             // 0x00: size + 8 (InitEntryPool); GetPoolEntry multiplies by it
    s32 count;              // 0x04: entries (InitEntryPool)
    u8* mem;                // 0x08: InitEntryPool, GetPoolEntry
    PoolEntryHeader* freeList; // 0x0C: the first free entry (InitEntryPool, ReleaseDeadPoolEntries)
    PoolEntryHeader* liveHead; // 0x10: the first live entry (MarkPoolLiveEnd, ClearPoolLiveStates, ReleaseDeadPoolEntries)
    PoolEntryHeader* liveMark; // 0x14: the end mark of the live list: MarkPoolLiveEnd sets it to the head, ReleaseDeadPoolEntries sweeps after it
    PoolRemoveFn removeCallback; // 0x18: set by InitScriptValuePools; ReleaseDeadPoolEntries calls it on removal
    s32 pad1C;              // 0x1C

    EntryPool() { removeCallback = NULL; }
    ~EntryPool() {}
};

typedef char check_EntryPool[sizeof(EntryPool) == 0x20 ? 1 : -1];

extern EntryPool g_valueNodePool;
extern EntryPool g_scopePool;
extern EntryPool g_keyedValuePool;
extern EntryPool g_functionRecordPool;
extern EntryPool g_hostCallPool;

// An object made in a pool: `new (&pool) T` takes an entry and clears it before T's constructor
// runs.
inline void* operator new(size_t size, EntryPool* pool)
{
    void* entry = TakePoolEntry(pool);
    FillMemory(entry, 0, size);
    return entry;
}

#endif
