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

extern u8 g_markStacks[];

// The payload pools (a slot pool's head each), their first slots and their reference counts.
extern s32 g_vectorAPayloadPool;
extern u8 g_matrixPayloadPool[];
extern u8 g_vectorBPayloadPool[];
extern u8 g_pairPayloadPool[];
extern s32 g_triplePayloadPool[];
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

s32 g_vectorAPayloadCapacity = 256;
s32 g_matrixPayloadCapacity = 256;
s32 g_vectorBPayloadCapacity = 64;
s32 g_pairPayloadCapacity = 64;
s32 g_triplePayloadCapacity[16] = { 32 };

// Allocates the pool's memory (size entries of count + 8 bytes, the 8 being each entry's header)
// from front memory and chains all entries into the free list.
void InitEntryPool(EntryPool* p, s32 count, s32 size)
{
    p->stride = count + 8;
    p->count = size;
    p->mem = (u8*)AllocateFrontMemory((count + 8) * size);
    void* node = GetPoolEntry(p, 0);
    p->freeList = node;
    s32 i = 1;
    if (i < size) {
        void* prev;
        do {
            prev = node;
            node = GetPoolEntry(p, i);
            i++;
            *(void**)prev = node;
        } while (i < size);
    }
    *(void**)node = 0;
    p->live = 0;
    p->high = 0;
}

// Shutting an entry pool down: nothing to do (its memory is the level's front memory).
void ShutDownEntryPool(EntryPool* p)
{
}

// Takes an entry from the free list (running the collector first if it is empty), puts it at the
// head of the live list and gives back its payload; 0 if still none.
void* PopPoolFreeEntry(EntryPool* self)
{
    if (self->freeList == 0) {
        CollectScriptPools((MarkStacks*)g_markStacks);
    }
    PoolEntryHeader* n = (PoolEntryHeader*)self->freeList;
    if (n != 0) {
        self->freeList = n->next;
        n->next = (PoolEntryHeader*)self->liveHead;
        self->liveHead = n;
        return GetPoolEntryPayload(n);
    }
    return 0;
}

// Takes an entry (PopPoolFreeEntry) and clears its payload.
void* TakePoolEntry(EntryPool* self)
{
    void* result = PopPoolFreeEntry(self);
    FillMemory(result, 0, self->stride - 8);
    return result;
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

// Sets the state word of every live entry to 0 (unmarked), the start of a collection.
void ClearPoolLiveStates(EntryPool* self)
{
    PoolEntryHeader* node = (PoolEntryHeader*)self->liveHead;
    if (node == 0) return;
    do {
        node->state = 0;
        node = node->next;
    } while (node != 0);
}

// The sweep of the pool's collector: walks the live entries from the mark (MarkPoolLiveEnd) on
// and moves each one still unmarked back to the free list, calling the pool's remove callback on
// its payload first; the marked ones stay, and the mark moves to the new end.
void ReleaseDeadPoolEntries(EntryPool* self)
{
    // Find the last entry before the mark: the newer entries ahead of it are not swept.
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
        if (cur->state != 0) {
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
    return (u8*)entry + 8;
}

// The header of the pool entry whose payload starts at base.
PoolEntryHeader* GetPoolEntryHeader(u8* base)
{
    return (PoolEntryHeader*)(base - 8);
}

// Whether the collector has not marked this payload's entry as used.
s32 IsPoolEntryUnmarked(void* payload)
{
    return GetPoolEntryHeader((u8*)payload)->state == 0;
}

// Marks the payload's entry as used (state 1) so the sweep keeps it.
void MarkPoolEntryUsed(void* payload)
{
    GetPoolEntryHeader((u8*)payload)->state = 1;
}

// Copies a chain of keyed values: each node's key and value (the value cloned with c), making a
// new node for each next link.
void CopyKeyedValueChain(KeyedScriptValue* a, KeyedScriptValue* b, s32 c)
{
    b->key = a->key;
    CloneScriptValue(&a->value, &b->value, c);
    if (a->next != 0) {
        KeyedScriptValue* n = NewKeyedValue();
        CopyKeyedValueChain(a->next, n, c);
        b->next = n;
    }
}

// Takes a node from the keyed value pool, clears its 16 bytes and gives its value the tag -1
// (empty).
KeyedScriptValue* NewKeyedValue(void)
{
    KeyedScriptValue* n = (KeyedScriptValue*)TakePoolEntry(&g_keyedValuePool);
    FillMemory(n, 0, 16);
    InitScriptValue(&n->value);
    n->value.tag = -1;
    return n;
}

// Destroys the node's value (mode 2).
void DestroyKeyedValue(KeyedScriptValue* a)
{
    DestroyScriptValue(&a->value, 2);
}

// Takes a cleared slot from the vector A payload pool; if the pool is empty it runs the script
// value collector and takes from what that frees.
f32* AcquireVectorAPayload(void)
{
    void* p = PopFreeSlot((FreeListPool*)&g_vectorAPayloadPool);
    if (p != 0) {
        FillMemory(p, 0, g_vectorAPayloadPool);
    } else {
        CollectScriptPools((MarkStacks*)g_markStacks);
        p = PopZeroedFreeSlot((FreeListPool*)&g_vectorAPayloadPool);
    }
    return (f32*)p;
}

// Adds one reference to a vector A payload (counted per 16-byte slot) and gives the new count.
s32 AddRefVectorAPayload(void* payload)
{
    u8* p = g_payloadRefCounts[0] + ((u32)((u8*)payload - g_vectorAPayloadBase) >> 4);
    s32 v = *p;
    v++;
    *p = v;
    return v;
}

// Drops one reference of a vector A payload (16-byte slots) and frees its slot when none is left.
void ReleaseVectorAPayload(void* payload)
{
    u8* pool = (u8*)&g_vectorAPayloadPool;
    u8* p = g_payloadRefCounts[0] + ((u32)((u8*)payload - *(u8**)(pool + 4)) >> 4);
    s32 v = *p - 1;
    *p = v;
    if ((u8)v == 0) {
        PushFreeSlot((FreeListPool*)pool, payload);
    }
}

LINKER_REMNANT(func_0011C610);

// The same as AcquireVectorAPayload, for the matrix payload pool.
f32* AcquireMatrixPayload(void)
{
    void* payload = PopFreeSlot((FreeListPool*)g_matrixPayloadPool);
    if (payload != 0) {
        FillMemory(payload, 0, *(u32*)g_matrixPayloadPool);
    } else {
        CollectScriptPools((MarkStacks*)g_markStacks);
        payload = PopZeroedFreeSlot((FreeListPool*)g_matrixPayloadPool);
    }
    return (f32*)payload;
}

// Adds one reference to a matrix payload (counted per 64-byte slot) and gives the new count.
s32 AddRefMatrixPayload(void* payload)
{
    u8* p = g_payloadRefCounts[1] + ((u32)((u8*)payload - g_matrixPayloadBase) >> 6);
    s32 v = *p;
    v++;
    *p = v;
    return v;
}

// Drops one reference of a matrix payload (64-byte slots) and frees its slot when none is left.
void ReleaseMatrixPayload(void* payload)
{
    u8* base = g_matrixPayloadPool;
    s32 idx = (s32)((u32)((u8*)payload - *(u8**)(base + 4)) >> 6);
    u8* p = (u8*)(*(s32*)((u8*)g_payloadRefCounts + 4) + idx);
    *p = *p - 1;
    if (*p == 0) {
        PushFreeSlot((FreeListPool*)base, payload);
    }
}

// Returns a matrix payload slot to its pool without touching its reference count.
void FreeMatrixPayload(void* item)
{
    PushFreeSlot((FreeListPool*)g_matrixPayloadPool, item);
}

// The same as AcquireVectorAPayload, for the vector B payload pool.
f32* AcquireVectorBPayload(void)
{
    void* payload = PopFreeSlot((FreeListPool*)g_vectorBPayloadPool);
    if (payload != 0) {
        FillMemory(payload, 0, *(u32*)g_vectorBPayloadPool);
    } else {
        CollectScriptPools((MarkStacks*)g_markStacks);
        payload = PopZeroedFreeSlot((FreeListPool*)g_vectorBPayloadPool);
    }
    return (f32*)payload;
}

// Adds one reference to a vector B payload (counted per 16-byte slot) and gives the new count.
s32 AddRefVectorBPayload(void* payload)
{
    u8* p = g_payloadRefCounts[2] + ((u32)((u8*)payload - g_vectorBPayloadBase) >> 4);
    s32 v = *p;
    v++;
    *p = v;
    return v;
}

// Drops one reference of a vector B payload (16-byte slots) and frees its slot when none is left.
void ReleaseVectorBPayload(void* payload)
{
    u8* pool = g_vectorBPayloadPool;
    u8* p = g_payloadRefCounts[2] + ((u32)((u8*)payload - *(u8**)(pool + 4)) >> 4);
    s32 v = *p - 1;
    *p = v;
    if ((u8)v == 0) {
        PushFreeSlot((FreeListPool*)pool, payload);
    }
}

LINKER_REMNANT(func_0011C850);

// The same as AcquireVectorAPayload, for the pair payload pool.
f32* AcquirePairPayload(void)
{
    void* payload = PopFreeSlot((FreeListPool*)g_pairPayloadPool);
    if (payload != 0) {
        FillMemory(payload, 0, *(u32*)g_pairPayloadPool);
    } else {
        CollectScriptPools((MarkStacks*)g_markStacks);
        payload = PopZeroedFreeSlot((FreeListPool*)g_pairPayloadPool);
    }
    return (f32*)payload;
}

// Adds one reference to a pair payload (counted per 8-byte slot) and gives the new count.
s32 AddRefPairPayload(void* payload)
{
    u8* p = g_payloadRefCounts[3] + ((u32)((u8*)payload - g_pairPayloadBase) >> 3);
    s32 v = *p;
    v++;
    *p = v;
    return v;
}

// Drops one reference of a pair payload (8-byte slots) and frees its slot when none is left.
void ReleasePairPayload(void* payload)
{
    u8* pool = g_pairPayloadPool;
    u8* p = g_payloadRefCounts[3] + ((u32)((u8*)payload - *(u8**)(pool + 4)) >> 3);
    s32 v = *p - 1;
    *p = v;
    if ((u8)v == 0) {
        PushFreeSlot((FreeListPool*)pool, payload);
    }
}

LINKER_REMNANT(func_0011C960);

// The same as AcquireVectorAPayload, for the triple payload pool (12-byte slots).
f32* AcquireTriplePayload(void)
{
    f32* p = (f32*)PopFreeSlot((FreeListPool*)g_triplePayloadPool);
    if (p) {
        FillMemory(p, 0, g_triplePayloadPool[0]);
    } else {
        CollectScriptPools((MarkStacks*)g_markStacks);
        p = (f32*)PopZeroedFreeSlot((FreeListPool*)g_triplePayloadPool);
    }
    return p;
}

// Adds one reference to a triple payload (counted per 12-byte slot) and gives the new count.
s32 AddRefTriplePayload(void* payload)
{
    u32 n = 12;
    u8* p = g_triplePayloadRefCounts + (u32)((u8*)payload - g_triplePayloadBase) / n;
    s32 v = *p + 1;
    *p = v;
    return v;
}

// A slot pool's head: the slot size, then the first slot's address (ReleaseTriplePayload indexes by it).
struct SlotPool {
    s32 slotSize;           // 0x00
    u8* origin;             // 0x04
};

// Drops one reference of a triple payload and, when none is left, gives its slot back to the
// pool.
void ReleaseTriplePayload(void* payload)
{
    SlotPool* t = (SlotPool*)((u8*)&g_triplePayloadPool);
    u32 index = (u32)((u8*)payload - t->origin) / 12;
    u8* cell = g_triplePayloadRefCounts + index;
    *cell = (u8)(*cell - 1);
    if (*cell != 0) {
        return;
    }
    PushFreeSlot((FreeListPool*)t, payload);
}

// Sets up one slot pool of the given slot size and capacity, and its zeroed reference counts.
struct PayloadPoolInit {
    static void Load(void* buf, s32 size, s32* id, u8** out)
    {
        InitSlotPool((FreeListPool*)buf, size, *id);
        *out = (u8*)AllocateZeroedFrontMemory(*id);
    }
};

// Initialises the five pools that hold the script values' payloads (vectors of 0x10 bytes, matrices
// of 0x40, vectors of 0x10, pairs of 8 and triples of 0xC), each with its capacity and reference
// counts.
void InitPayloadPools(void)
{
    PayloadPoolInit::Load(((u8*)&g_vectorAPayloadPool), 0x10, &g_vectorAPayloadCapacity, &g_payloadRefCounts[0]);
    PayloadPoolInit::Load(g_matrixPayloadPool, 0x40, &g_matrixPayloadCapacity, &g_matrixPayloadRefCounts);
    PayloadPoolInit::Load(g_vectorBPayloadPool, 0x10, &g_vectorBPayloadCapacity, &g_vectorBPayloadRefCounts);
    PayloadPoolInit::Load(g_pairPayloadPool, 0x08, &g_pairPayloadCapacity, &g_pairPayloadRefCounts);
    PayloadPoolInit::Load(((u8*)&g_triplePayloadPool), 0x0C, g_triplePayloadCapacity, &g_triplePayloadRefCounts);
}

// Shutting the payload pools down: nothing to do.
void ShutDownPayloadPools(void)
{
}
