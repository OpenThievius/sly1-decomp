// SPDX-License-Identifier: CC0-1.0
// The five pools of fixed-size entries at g_valueNodePool .. g_propertyRefPool (value.cpp defines them;
// the values of the script machine are taken from them, TakePoolEntry). Written for this
// project from what retail's code does (build/swarm/st3/groups.tsv, g793).
//
// InitEntryPool(pool, size, count) sets one up: the stride is the entry's size plus 8, the
// memory comes from AllocateFrontMemory, and the entries are chained into the free list through
// their first word (GetPoolEntry gives entry n: mem + n * stride). MarkPoolLiveEnd,
// ClearPoolLiveStates and ReleaseDeadPoolEntries walk and unlink the live entries. The constructor and
// destructor are value.cpp's: its static initialiser builds the five (ConstructValuePools, with
// ConstructValuePoolsAtStartup and DestroyValuePoolsAtExit, config/us/generated.tsv), so they stay as it has them.
#ifndef ENTRY_POOL_H
#define ENTRY_POOL_H

#include "common.h"

// What a pool calls on an entry's payload when its collector frees the entry.
typedef void (*PoolRemoveFn)(void* payload);

struct EntryPool {
    s32 stride;             // 0x00: size + 8 (InitEntryPool); GetPoolEntry multiplies by it
    s32 count;              // 0x04: entries (InitEntryPool)
    u8* mem;                // 0x08: InitEntryPool, GetPoolEntry
    void* freeList;         // 0x0C: the first free entry (InitEntryPool, ReleaseDeadPoolEntries)
    union {
        s32 live;           // 0x10: cleared by InitEntryPool
        void* liveHead;     // 0x10: the first live entry (MarkPoolLiveEnd, ClearPoolLiveStates, ReleaseDeadPoolEntries)
    };
    union {
        s32 high;           // 0x14: cleared by InitEntryPool
        void* liveMark;     // 0x14: the end mark of the live list: MarkPoolLiveEnd sets it to the head, ReleaseDeadPoolEntries sweeps after it
    };
    PoolRemoveFn removeCallback; // 0x18: set by InitScriptValuePools; ReleaseDeadPoolEntries calls it on removal
    s32 pad1C;              // 0x1C

    EntryPool() { removeCallback = 0; }
    ~EntryPool() {}
};

typedef char check_EntryPool[sizeof(EntryPool) == 0x20 ? 1 : -1];

extern EntryPool g_valueNodePool;
extern EntryPool g_scopePool;
extern EntryPool g_keyedValuePool;
extern EntryPool g_payloadPool;
extern EntryPool g_propertyRefPool;

#endif
