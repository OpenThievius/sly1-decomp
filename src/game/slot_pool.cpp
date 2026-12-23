// SPDX-License-Identifier: CC0-1.0
// The pools of fixed-size slots (FreeListPool): one block of memory, its free slots linked in a list.
#include "common.h"
#include "world.h"
#include "functions/slot_pool.h"
#include "functions/heap.h"
#include "functions/memory_set.h"

// Links count slots of slotSize bytes from the pool's base into its free list.
void BuildFreeList(FreeListPool* pool, s32 slotSize, s32 count)
{
    FreeSlot* slot = (FreeSlot*)pool->base;
    pool->size = slotSize;
    pool->head = slot;
    for (s32 i = 1; i < count; i++) {
        FreeSlot* prev = slot;
        slot = (FreeSlot*)(pool->base + i * pool->size);
        prev->next = slot;
    }
    slot->next = NULL;
}

// Allocates count slots of size rounded up to 8 and builds the free list.
void InitSlotPool(FreeListPool* pool, s32 size, s32 count)
{
    s32 stride = (size + 7) & ~7;
    pool->base = (u8*)AllocateFrontMemory(stride * count);
    BuildFreeList(pool, stride, count);
}

#define ALIGNED_POOL_ALIGNMENT 64           // a cache line; front memory comes aligned to 16

// Allocates a pool whose first slot starts on a cache line, for records of a multiple of that size.
void InitAlignedSlotPool(FreeListPool* pool, s32 size, s32 count)
{
    sptr block = (sptr)AllocateFrontMemory(size * count + ALIGNED_POOL_ALIGNMENT - 16);
    pool->base = (u8*)((block + ALIGNED_POOL_ALIGNMENT - 1) & -ALIGNED_POOL_ALIGNMENT);
    BuildFreeList(pool, size, count);
}

// Takes the first slot off the pool's free list. Returns null when the list is empty.
void* PopFreeSlot(FreeListPool* pool)
{
    FreeSlot* slot = pool->head;
    if (slot) {
        pool->head = slot->next;
    }
    return slot;
}

// Takes a slot from the pool. Returns null when the pool is empty.
void* TakePoolSlot(FreeListPool* pool)
{
    return PopFreeSlot(pool);
}

// Takes a slot from the pool's free list, zeroed.
// Bug: with an empty pool it zeroes the memory at address 0 instead.
void* PopZeroedFreeSlot(FreeListPool* pool)
{
    void* slot = PopFreeSlot(pool);
    FillMemory(slot, 0, pool->size);
    return slot;
}

// Puts a slot back at the head of the pool's free list; does nothing for null.
void PushFreeSlot(FreeListPool* pool, void* slot)
{
    if (slot) {
        ((FreeSlot*)slot)->next = pool->head;
        pool->head = (FreeSlot*)slot;
    }
}
