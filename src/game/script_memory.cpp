// SPDX-License-Identifier: CC0-1.0
// The script machine's memory: the garbage-collected entry pools (entry_pool.h), the bindings made
// in one, and the pools of the payloads that vector, matrix, quadratic, pair and triple values
// share. A payload has no header: its reference count is in an array of bytes beside its pool,
// indexed by its slot.
#include "common.h"
#include "entry_pool.h"
#include "script_value.h"
#include "shapes.h"
#include "world.h"
#include "functions/heap.h"
#include "functions/memory_set.h"
#include "functions/script_machine.h"
#include "functions/state_walker.h"
#include "functions/script_value.h"
#include "functions/script_memory.h"

#define POOL_ENTRY_HEADER_SIZE ((s32)sizeof(PoolEntryHeader))

FreeListPool g_vectorPayloadPool;
FreeListPool g_matrixPayloadPool;
FreeListPool g_quadraticPayloadPool;
FreeListPool g_pairPayloadPool;
FreeListPool g_triplePayloadPool;
u8* g_vectorPayloadRefCounts;
u8* g_matrixPayloadRefCounts;
u8* g_quadraticPayloadRefCounts;
u8* g_pairPayloadRefCounts;
u8* g_triplePayloadRefCounts;

// Takes a cleared slot from a payload pool, collecting the script machine's garbage first when none
// is free.
static inline void* AcquirePayloadSlot(FreeListPool* pool)
{
    void* payload = PopFreeSlot(pool);
    if (payload) {
        FillMemory(payload, 0, pool->size);
    } else {
        CollectScriptGarbage(&g_scriptCollector);
        payload = PopZeroedFreeSlot(pool);
    }
    return payload;
}

// Adds a reference to a payload and returns the new count.
static inline s32 AddPayloadRef(u8* refCount)
{
    s32 count = *refCount + 1;
    *refCount = count;
    return count;
}

// Drops a reference to a payload and frees its slot when none is left.
static inline void ReleasePayloadRef(FreeListPool* pool, u8* refCount, void* payload)
{
    if (--*refCount == 0) {
        PushFreeSlot(pool, payload);
    }
}

// How many payloads each pool holds.
s32 g_vectorPayloadCapacity = 256;
s32 g_matrixPayloadCapacity = 256;
s32 g_quadraticPayloadCapacity = 64;
s32 g_pairPayloadCapacity = 64;
s32 g_triplePayloadCapacity[16] = { 32 };    // the first is the capacity, the others are unused

// Allocates a pool of entryCount entries from front memory, all of them free.
void InitEntryPool(EntryPool* pool, s32 payloadSize, s32 entryCount)
{
    pool->stride = payloadSize + POOL_ENTRY_HEADER_SIZE;
    pool->count = entryCount;
    pool->mem = (u8*)AllocateFrontMemory((payloadSize + POOL_ENTRY_HEADER_SIZE) * entryCount);
    PoolEntryHeader* entry = GetPoolEntry(pool, 0);
    pool->freeList = entry;
    for (s32 i = 1; i < entryCount; i++) {
        PoolEntryHeader* prev = entry;
        entry = GetPoolEntry(pool, i);
        prev->next = entry;
    }
    entry->next = NULL;
    pool->liveList = NULL;
    pool->sweepStart = NULL;
}

// Nothing to do: the pool's memory goes with the rest of the front memory.
void ShutDownEntryPool(EntryPool* pool)
{
}

// Takes a free entry, collecting garbage first when there is none, and returns its payload, or null
// when the pool is full.
void* PopFreePoolEntry(EntryPool* self)
{
    if (!self->freeList) {
        CollectScriptGarbage(&g_scriptCollector);
    }
    PoolEntryHeader* entry = self->freeList;
    if (entry) {
        self->freeList = entry->next;
        entry->next = self->liveList;
        self->liveList = entry;
        return GetPoolEntryPayload(entry);
    }
    return NULL;
}

// Takes a free entry (PopFreePoolEntry) and clears its payload.
// Bug: when the pool is full it clears the memory at a null pointer.
void* PopZeroedPoolEntry(EntryPool* self)
{
    void* payload = PopFreePoolEntry(self);
    FillMemory(payload, 0, self->stride - POOL_ENTRY_HEADER_SIZE);
    return payload;
}

// The entry at index in the pool's memory.
PoolEntryHeader* GetPoolEntry(EntryPool* self, s32 index)
{
    return (PoolEntryHeader*)(self->mem + index * self->stride);
}

// Lets the sweep free the entries in use now, but none taken after this.
void SetPoolSweepStart(EntryPool* self)
{
    self->sweepStart = self->liveList;
}

// Unmarks every entry in use, the start of a collection.
void ClearPoolMarks(EntryPool* self)
{
    PoolEntryHeader* entry = self->liveList;
    while (entry) {
        entry->marked = 0;
        entry = entry->next;
    }
}

// The end of a collection: finalizes and frees every unmarked entry from sweepStart on.
void SweepPool(EntryPool* self)
{
    // The last entry ahead of sweepStart. The pool's own link to the first entry stands in for a
    // header when there is none.
    PoolEntryHeader* prev = (PoolEntryHeader*)&self->liveList;
    PoolEntryHeader* cur = self->liveList;
    if (cur && cur != self->sweepStart) {
        prev = cur;
        for (;;) {
            cur = cur->next;
            if (!cur || cur == self->sweepStart) {
                break;
            }
            prev = cur;
        }
    }
    PoolEntryHeader* lastKept = prev;
    cur = lastKept->next;
    while (cur) {
        if (cur->marked) {
            prev = cur;
        } else {
            prev->next = cur->next;
            cur->next = self->freeList;
            self->freeList = cur;
            if (self->finalizer) {
                self->finalizer(GetPoolEntryPayload(cur));
            }
        }
        cur = prev->next;
    }
    self->sweepStart = lastKept->next;
}

void* GetPoolEntryPayload(PoolEntryHeader* entry)
{
    return entry + 1;
}

PoolEntryHeader* GetPoolEntryHeader(void* payload)
{
    return (PoolEntryHeader*)payload - 1;
}

s32 IsPoolEntryUnmarked(void* payload)
{
    return GetPoolEntryHeader(payload)->marked == 0;
}

void MarkPoolEntry(void* payload)
{
    GetPoolEntryHeader(payload)->marked = 1;
}

// Copies the bindings from src on into dst and new ones after it. The closures among their values
// get scope as their own, unless it is null (CloneScriptValue).
void CopyScriptBindings(ScriptBinding* src, ScriptBinding* dst, ScriptScope* scope)
{
    dst->key = src->key;
    CloneScriptValue(&src->value, &dst->value, scope);
    if (src->next) {
        ScriptBinding* copy = NewScriptBinding();
        CopyScriptBindings(src->next, copy, scope);
        dst->next = copy;
    }
}

// Takes a binding from the pool, its value unset.
ScriptBinding* NewScriptBinding(void)
{
    return new (&g_scriptBindingPool) ScriptBinding;
}

// The binding pool's finalizer: destroys the binding's value.
void DestroyScriptBinding(ScriptBinding* binding)
{
    binding->~ScriptBinding();
}

// The payloads of each kind of value: Acquire takes a zeroed one with no references yet, AddRef adds
// a reference and returns the new count, and Release drops one and frees the payload with the last.
Vec4* AcquireVectorPayload(void)
{
    return (Vec4*)AcquirePayloadSlot(&g_vectorPayloadPool);
}

s32 AddRefVectorPayload(void* payload)
{
    return AddPayloadRef(g_vectorPayloadRefCounts + (u32)((u8*)payload - g_vectorPayloadPool.base) / sizeof(Vec4));
}

void ReleaseVectorPayload(void* payload)
{
    FreeListPool* pool = &g_vectorPayloadPool;
    ReleasePayloadRef(pool, g_vectorPayloadRefCounts + (u32)((u8*)payload - pool->base) / sizeof(Vec4), payload);
}

Mat4A* AcquireMatrixPayload(void)
{
    return (Mat4A*)AcquirePayloadSlot(&g_matrixPayloadPool);
}

s32 AddRefMatrixPayload(void* payload)
{
    return AddPayloadRef(g_matrixPayloadRefCounts + (u32)((u8*)payload - g_matrixPayloadPool.base) / sizeof(Mat4A));
}

void ReleaseMatrixPayload(void* payload)
{
    FreeListPool* pool = &g_matrixPayloadPool;
    ReleasePayloadRef(pool, g_matrixPayloadRefCounts + (u32)((u8*)payload - pool->base) / sizeof(Mat4A), payload);
}

// Frees a matrix payload that no value references yet.
void FreeMatrixPayload(void* payload)
{
    PushFreeSlot(&g_matrixPayloadPool, payload);
}

PaddedQuadratic* AcquireQuadraticPayload(void)
{
    return (PaddedQuadratic*)AcquirePayloadSlot(&g_quadraticPayloadPool);
}

s32 AddRefQuadraticPayload(void* payload)
{
    return AddPayloadRef(g_quadraticPayloadRefCounts
                         + (u32)((u8*)payload - g_quadraticPayloadPool.base) / sizeof(PaddedQuadratic));
}

void ReleaseQuadraticPayload(void* payload)
{
    FreeListPool* pool = &g_quadraticPayloadPool;
    ReleasePayloadRef(pool, g_quadraticPayloadRefCounts + (u32)((u8*)payload - pool->base) / sizeof(PaddedQuadratic),
                      payload);
}

ScriptFloatPair* AcquirePairPayload(void)
{
    return (ScriptFloatPair*)AcquirePayloadSlot(&g_pairPayloadPool);
}

s32 AddRefPairPayload(void* payload)
{
    return AddPayloadRef(g_pairPayloadRefCounts + (u32)((u8*)payload - g_pairPayloadPool.base) / sizeof(ScriptFloatPair));
}

void ReleasePairPayload(void* payload)
{
    FreeListPool* pool = &g_pairPayloadPool;
    ReleasePayloadRef(pool, g_pairPayloadRefCounts + (u32)((u8*)payload - pool->base) / sizeof(ScriptFloatPair), payload);
}

ScriptFloatTriple* AcquireTriplePayload(void)
{
    return (ScriptFloatTriple*)AcquirePayloadSlot(&g_triplePayloadPool);
}

s32 AddRefTriplePayload(void* payload)
{
    return AddPayloadRef(g_triplePayloadRefCounts + (u32)((u8*)payload - g_triplePayloadPool.base) / sizeof(ScriptFloatTriple));
}

void ReleaseTriplePayload(void* payload)
{
    FreeListPool* pool = &g_triplePayloadPool;
    ReleasePayloadRef(pool, g_triplePayloadRefCounts + (u32)((u8*)payload - pool->base) / sizeof(ScriptFloatTriple), payload);
}

// Sets up a pool of *capacity payloads and their reference counts, all zero.
static inline void InitPayloadPool(FreeListPool* pool, s32 slotSize, s32* capacity, u8** refCounts)
{
    InitSlotPool(pool, slotSize, *capacity);
    *refCounts = (u8*)AllocateZeroedFrontMemory(*capacity);
}

void InitPayloadPools(void)
{
    InitPayloadPool(&g_vectorPayloadPool, sizeof(Vec4), &g_vectorPayloadCapacity, &g_vectorPayloadRefCounts);
    InitPayloadPool(&g_matrixPayloadPool, sizeof(Mat4A), &g_matrixPayloadCapacity, &g_matrixPayloadRefCounts);
    InitPayloadPool(&g_quadraticPayloadPool, sizeof(PaddedQuadratic), &g_quadraticPayloadCapacity, &g_quadraticPayloadRefCounts);
    InitPayloadPool(&g_pairPayloadPool, sizeof(ScriptFloatPair), &g_pairPayloadCapacity, &g_pairPayloadRefCounts);
    InitPayloadPool(&g_triplePayloadPool, sizeof(ScriptFloatTriple), g_triplePayloadCapacity, &g_triplePayloadRefCounts);
}

// Nothing to do, as for the entry pools.
void ShutDownPayloadPools(void)
{
}
