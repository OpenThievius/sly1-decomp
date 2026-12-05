// SPDX-License-Identifier: CC0-1.0
// The pools that follow value.cpp: the entry pool, the keyed values and the five payload pools,
// 0x11C128-0x11CBB8. Its .data, the payload pools' slot counts, starts where value.cpp's ends
// (0x25C2F0) and ends where the IOP command file's starts (0x25C340).
#include "common.h"
#include "asm_func.h"
#include "entry_pool.h"
#include "script_value.h"
#include "functions/script_machine.h"
#include "functions/state_walker.h"
#include "functions/value_pools.h"
#include "functions/heap.h"

// The header of every entry of an entry pool, 8 bytes before the entry's payload: the link of the
// free or live list, and the state word the collector marks (MarkPoolEntryUsed) and the sweep tests
// (ReleaseDeadPoolEntries).
struct PoolEntryHeader {
    PoolEntryHeader* next;  // 0x00: the next entry of the free or live list
    s32 state;              // 0x04: 1 once marked, 0 when cleared (ClearPoolLiveStates)
};

#define POOL_ENTRY_HEADER_SIZE ((s32)sizeof(PoolEntryHeader))

// The collector's state word of a pool entry.
enum PoolEntryState {
    POOL_ENTRY_UNMARKED = 0,    // not reached yet: the sweep frees it
    POOL_ENTRY_MARKED = 1,      // reached by the collector: the sweep keeps it
};

// A slot pool's head (the layout of FreeListPool, state_walker.cpp): the slot size, then the first
// slot's address, from which the Release functions index the reference counts.
struct SlotPool {
    s32 slotSize;           // 0x00
    u8* origin;             // 0x04
};

// The slot sizes of the five payload pools: a vector, a 4x4 matrix, a second kind of vector, a
// pair and a triple of floats.
enum PayloadSlotSize {
    PAYLOAD_VECTOR_A_SIZE = 0x10,
    PAYLOAD_MATRIX_SIZE = 0x40,
    PAYLOAD_VECTOR_B_SIZE = 0x10,
    PAYLOAD_PAIR_SIZE = 0x08,
    PAYLOAD_TRIPLE_SIZE = 0x0C,
};

extern u8 g_markStacks[];

// The payload pools (a slot pool's head each), their first slots and their reference counts (one
// byte per slot).
extern SlotPool g_vectorAPayloadPool;
extern SlotPool g_matrixPayloadPool;
extern SlotPool g_vectorBPayloadPool;
extern SlotPool g_pairPayloadPool;
extern SlotPool g_triplePayloadPool;
extern u8* g_vectorAPayloadBase;
extern u8* g_matrixPayloadBase;
extern u8* g_vectorBPayloadBase;
extern u8* g_pairPayloadBase;
extern u8* g_triplePayloadBase;
extern u8* g_payloadRefCounts[];
extern u8* g_matrixPayloadRefCounts;
extern u8* g_vectorBPayloadRefCounts;
extern u8* g_pairPayloadRefCounts;
extern u8* g_triplePayloadRefCounts;

extern "C" void* FillMemory(void* p, s32 value, s32 size);

// Drops one reference of the payload whose count is refCount and gives its slot back to the pool
// when none is left.
static inline void ReleasePayloadSlot(SlotPool* pool, u8* refCount, void* payload)
{
    *refCount = *refCount - 1;
    if (*refCount == 0) {
        PushFreeSlot((FreeListPool*)pool, payload);
    }
}

// Takes a cleared slot from a payload pool; if the pool is empty it runs the script value collector
// and takes from what that frees.
static inline f32* AcquirePayloadSlot(SlotPool* pool)
{
    void* payload = PopFreeSlot((FreeListPool*)pool);
    if (payload != 0) {
        FillMemory(payload, 0, pool->slotSize);
    } else {
        CollectScriptPools((MarkStacks*)g_markStacks);
        payload = PopZeroedFreeSlot((FreeListPool*)pool);
    }
    return (f32*)payload;
}

// Adds one reference to the payload whose count is refCount and gives the new count.
static inline s32 AddPayloadRef(u8* refCount)
{
    s32 count = *refCount;
    count++;
    *refCount = count;
    return count;
}

s32 g_vectorAPayloadCapacity = 256;
s32 g_matrixPayloadCapacity = 256;
s32 g_vectorBPayloadCapacity = 64;
s32 g_pairPayloadCapacity = 64;
s32 g_triplePayloadCapacity[16] = { 32 };

// Allocates the pool's memory (entryCount entries of payloadSize bytes plus each entry's 8-byte
// header) from front memory and chains all entries into the free list.
void InitEntryPool(EntryPool* pool, s32 payloadSize, s32 entryCount)
{
    pool->stride = payloadSize + POOL_ENTRY_HEADER_SIZE;
    pool->count = entryCount;
    pool->mem = (u8*)AllocateFrontMemory((payloadSize + POOL_ENTRY_HEADER_SIZE) * entryCount);
    // Link each entry to the next one; the last ends the free list.
    void* entry = GetPoolEntry(pool, 0);
    pool->freeList = entry;
    for (s32 i = 1; i < entryCount; i++) {
        void* prev = entry;
        entry = GetPoolEntry(pool, i);
        *(void**)prev = entry;
    }
    *(void**)entry = 0;
    pool->live = 0;
    pool->high = 0;
}

// Shutting an entry pool down: nothing to do (its memory is the level's front memory).
void ShutDownEntryPool(EntryPool* pool)
{
}

// Takes an entry from the free list (running the collector first if it is empty), puts it at the
// head of the live list and gives back its payload; 0 if still none.
void* PopPoolFreeEntry(EntryPool* self)
{
    if (self->freeList == 0) {
        CollectScriptPools((MarkStacks*)g_markStacks);
    }
    PoolEntryHeader* entry = (PoolEntryHeader*)self->freeList;
    if (entry != 0) {
        self->freeList = entry->next;
        entry->next = (PoolEntryHeader*)self->liveHead;
        self->liveHead = entry;
        return GetPoolEntryPayload(entry);
    }
    return 0;
}

// Takes an entry (PopPoolFreeEntry) and clears its payload.
void* TakePoolEntry(EntryPool* self)
{
    void* payload = PopPoolFreeEntry(self);
    FillMemory(payload, 0, self->stride - POOL_ENTRY_HEADER_SIZE);
    return payload;
}

// The address of entry number index in the pool's memory.
void* GetPoolEntry(EntryPool* self, s32 index)
{
    return self->mem + index * self->stride;
}

// Remembers the current head of the live list as the pool's mark; the sweep only looks past it.
void MarkPoolLiveEnd(EntryPool* self)
{
    self->liveMark = self->liveHead;
}

// Unmarks every live entry, the start of a collection.
void ClearPoolLiveStates(EntryPool* self)
{
    PoolEntryHeader* entry = (PoolEntryHeader*)self->liveHead;
    if (entry == 0) return;
    do {
        entry->state = POOL_ENTRY_UNMARKED;
        entry = entry->next;
    } while (entry != 0);
}

// The sweep of the pool's collector: walks the live entries from the mark (MarkPoolLiveEnd) on
// and moves each one still unmarked back to the free list, calling the pool's remove callback on
// its payload first; the marked ones stay, and the mark moves to the new end.
void ReleaseDeadPoolEntries(EntryPool* self)
{
    // Find the last entry before the mark: the newer entries ahead of it are not swept. The list
    // head itself stands in as the entry before the first (its link is the header's first word).
    PoolEntryHeader* prev = (PoolEntryHeader*)&self->liveHead;
    PoolEntryHeader* cur = (PoolEntryHeader*)self->liveHead;
    if (cur != 0 && cur != self->liveMark) {
        prev = cur;
        for (;;) {
            cur = cur->next;
            if (cur == 0 || cur == self->liveMark) {
                break;
            }
            prev = cur;
        }
    }
    PoolEntryHeader* lastLive = prev;
    cur = lastLive->next;
    // Free each unmarked entry from there on.
    while (cur != 0) {
        if (cur->state != POOL_ENTRY_UNMARKED) {
            prev = cur;
        } else {
            prev->next = cur->next;
            cur->next = (PoolEntryHeader*)self->freeList;
            self->freeList = cur;
            if (self->removeCallback != 0) {
                self->removeCallback(GetPoolEntryPayload(cur));
            }
        }
        cur = prev->next;
    }
    self->liveMark = lastLive->next;
}

// The payload of a pool entry: the bytes after its 8-byte header.
void* GetPoolEntryPayload(PoolEntryHeader* entry)
{
    return (u8*)entry + POOL_ENTRY_HEADER_SIZE;
}

// The header of the pool entry whose payload starts at base.
PoolEntryHeader* GetPoolEntryHeader(u8* base)
{
    return (PoolEntryHeader*)(base - POOL_ENTRY_HEADER_SIZE);
}

// Whether the collector has not marked this payload's entry as used.
s32 IsPoolEntryUnmarked(void* payload)
{
    return GetPoolEntryHeader((u8*)payload)->state == POOL_ENTRY_UNMARKED;
}

// Marks the payload's entry as used so the sweep keeps it.
void MarkPoolEntryUsed(void* payload)
{
    GetPoolEntryHeader((u8*)payload)->state = POOL_ENTRY_MARKED;
}

// Copies a chain of keyed values: each node's key and value (the value cloned with cloneMode),
// making a new node for each next link.
void CopyKeyedValueChain(KeyedScriptValue* source, KeyedScriptValue* dest, s32 cloneMode)
{
    dest->key = source->key;
    CloneScriptValue(&source->value, &dest->value, cloneMode);
    if (source->next != 0) {
        KeyedScriptValue* nextCopy = NewKeyedValue();
        CopyKeyedValueChain(source->next, nextCopy, cloneMode);
        dest->next = nextCopy;
    }
}

// Takes a node from the keyed value pool, clears it and leaves its value unset.
KeyedScriptValue* NewKeyedValue(void)
{
    KeyedScriptValue* node = (KeyedScriptValue*)TakePoolEntry(&g_keyedValuePool);
    FillMemory(node, 0, sizeof(KeyedScriptValue));
    InitScriptValue(&node->value);
    node->value.tag = SCRIPT_TAG_UNSET;
    return node;
}

// Releases the node's value (its payload; the node stays in its pool for the collector).
void DestroyKeyedValue(KeyedScriptValue* node)
{
    DestroyScriptValue(&node->value, SCRIPT_VALUE_LOCAL);
}

// Takes a cleared slot from the vector A payload pool; if the pool is empty it runs the script
// value collector and takes from what that frees.
f32* AcquireVectorAPayload(void)
{
    return AcquirePayloadSlot(&g_vectorAPayloadPool);
}

// Adds one reference to a vector A payload (counted per 16-byte slot) and gives the new count.
s32 AddRefVectorAPayload(void* payload)
{
    u8* refCount = g_payloadRefCounts[0] + (u32)((u8*)payload - g_vectorAPayloadBase) / PAYLOAD_VECTOR_A_SIZE;
    return AddPayloadRef(refCount);
}

// Drops one reference of a vector A payload (16-byte slots) and frees its slot when none is left.
void ReleaseVectorAPayload(void* payload)
{
    SlotPool* pool = &g_vectorAPayloadPool;
    u8* refCount = g_payloadRefCounts[0] + (u32)((u8*)payload - pool->origin) / PAYLOAD_VECTOR_A_SIZE;
    ReleasePayloadSlot(pool, refCount, payload);
}

LINKER_REMNANT(func_0011C610);

// The same as AcquireVectorAPayload, for the matrix payload pool.
f32* AcquireMatrixPayload(void)
{
    return AcquirePayloadSlot(&g_matrixPayloadPool);
}

// Adds one reference to a matrix payload (counted per 64-byte slot) and gives the new count.
s32 AddRefMatrixPayload(void* payload)
{
    u8* refCount = g_payloadRefCounts[1] + (u32)((u8*)payload - g_matrixPayloadBase) / PAYLOAD_MATRIX_SIZE;
    return AddPayloadRef(refCount);
}

// Drops one reference of a matrix payload (64-byte slots) and frees its slot when none is left.
void ReleaseMatrixPayload(void* payload)
{
    SlotPool* pool = &g_matrixPayloadPool;
    u8* refCount = g_payloadRefCounts[1] + (u32)((u8*)payload - pool->origin) / PAYLOAD_MATRIX_SIZE;
    ReleasePayloadSlot(pool, refCount, payload);
}

// Returns a matrix payload slot to its pool without touching its reference count.
void FreeMatrixPayload(void* payload)
{
    PushFreeSlot((FreeListPool*)&g_matrixPayloadPool, payload);
}

// The same as AcquireVectorAPayload, for the vector B payload pool.
f32* AcquireVectorBPayload(void)
{
    return AcquirePayloadSlot(&g_vectorBPayloadPool);
}

// Adds one reference to a vector B payload (counted per 16-byte slot) and gives the new count.
s32 AddRefVectorBPayload(void* payload)
{
    u8* refCount = g_payloadRefCounts[2] + (u32)((u8*)payload - g_vectorBPayloadBase) / PAYLOAD_VECTOR_B_SIZE;
    return AddPayloadRef(refCount);
}

// Drops one reference of a vector B payload (16-byte slots) and frees its slot when none is left.
void ReleaseVectorBPayload(void* payload)
{
    SlotPool* pool = &g_vectorBPayloadPool;
    u8* refCount = g_payloadRefCounts[2] + (u32)((u8*)payload - pool->origin) / PAYLOAD_VECTOR_B_SIZE;
    ReleasePayloadSlot(pool, refCount, payload);
}

LINKER_REMNANT(func_0011C850);

// The same as AcquireVectorAPayload, for the pair payload pool.
f32* AcquirePairPayload(void)
{
    return AcquirePayloadSlot(&g_pairPayloadPool);
}

// Adds one reference to a pair payload (counted per 8-byte slot) and gives the new count.
s32 AddRefPairPayload(void* payload)
{
    u8* refCount = g_payloadRefCounts[3] + (u32)((u8*)payload - g_pairPayloadBase) / PAYLOAD_PAIR_SIZE;
    return AddPayloadRef(refCount);
}

// Drops one reference of a pair payload (8-byte slots) and frees its slot when none is left.
void ReleasePairPayload(void* payload)
{
    SlotPool* pool = &g_pairPayloadPool;
    u8* refCount = g_payloadRefCounts[3] + (u32)((u8*)payload - pool->origin) / PAYLOAD_PAIR_SIZE;
    ReleasePayloadSlot(pool, refCount, payload);
}

LINKER_REMNANT(func_0011C960);

// The same as AcquireVectorAPayload, for the triple payload pool (12-byte slots).
f32* AcquireTriplePayload(void)
{
    return AcquirePayloadSlot(&g_triplePayloadPool);
}

// Adds one reference to a triple payload (counted per 12-byte slot) and gives the new count.
s32 AddRefTriplePayload(void* payload)
{
    u8* refCount = g_triplePayloadRefCounts
        + (u32)((u8*)payload - g_triplePayloadBase) / PAYLOAD_TRIPLE_SIZE;
    return AddPayloadRef(refCount);
}

// Drops one reference of a triple payload and, when none is left, gives its slot back to the
// pool.
void ReleaseTriplePayload(void* payload)
{
    SlotPool* pool = &g_triplePayloadPool;
    u32 index = (u32)((u8*)payload - pool->origin) / PAYLOAD_TRIPLE_SIZE;
    u8* refCount = g_triplePayloadRefCounts + index;
    ReleasePayloadSlot(pool, refCount, payload);
}

// Sets up one slot pool of the given slot size and capacity, and its zeroed reference counts.
static inline void InitPayloadPool(SlotPool* pool, s32 slotSize, s32* capacity, u8** refCounts)
{
    InitSlotPool((FreeListPool*)pool, slotSize, *capacity);
    *refCounts = (u8*)AllocateZeroedFrontMemory(*capacity);
}

// Initialises the five pools that hold the script values' payloads, each with its capacity and
// reference counts.
void InitPayloadPools(void)
{
    InitPayloadPool(&g_vectorAPayloadPool, PAYLOAD_VECTOR_A_SIZE, &g_vectorAPayloadCapacity, &g_payloadRefCounts[0]);
    InitPayloadPool(&g_matrixPayloadPool, PAYLOAD_MATRIX_SIZE, &g_matrixPayloadCapacity, &g_matrixPayloadRefCounts);
    InitPayloadPool(&g_vectorBPayloadPool, PAYLOAD_VECTOR_B_SIZE, &g_vectorBPayloadCapacity, &g_vectorBPayloadRefCounts);
    InitPayloadPool(&g_pairPayloadPool, PAYLOAD_PAIR_SIZE, &g_pairPayloadCapacity, &g_pairPayloadRefCounts);
    InitPayloadPool(&g_triplePayloadPool, PAYLOAD_TRIPLE_SIZE, g_triplePayloadCapacity, &g_triplePayloadRefCounts);
}

// Shutting the payload pools down: nothing to do.
void ShutDownPayloadPools(void)
{
}
