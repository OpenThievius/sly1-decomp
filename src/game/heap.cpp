// SPDX-License-Identifier: CC0-1.0
// The game's memory. The heap is all of main memory above the program and the main thread's stack,
// and has no free list, only cursors:
//  - permanent memory, at the bottom, is never given back;
//  - front memory grows up from there and holds a level's data and objects: all of it is freed at
//    once when the next world loads;
//  - back memory grows down from the top: scratch space a function takes after PushBackMemoryMark
//    and gives back with PopBackMemoryMark.
// Bug: nothing notices when the front and the back meet.
// Also the copy routines, and the allocation hooks the libraries call.
#include "common.h"
#include "disc_file_range.h"
#include "recursive_lock.h"
#include "functions/heap.h"
#include "functions/text_format.h"
#include "functions/memory_set.h"
#include "link_symbols.h"

typedef u64 Quadword __attribute__((mode(TI)));

#define HEAP_TOP 0x2000000          // the end of the EE's 32 MB
#define HEAP_ALIGNMENT 16           // every block starts and ends on a quadword
#define HEAP_BACK_MARK_COUNT 50

u8* g_heapBottom;
u8* g_permanentCursor;
u8* g_frontResetMark;               // where the front starts over, just above the permanent memory
u8* g_frontCursor;
u8* g_backCursor;
u8* g_heapTop;
RecursiveLock g_heapLock;           // held while back memory is in use
s32 g_backMarkIndex;                // the last mark pushed; -1 for none
u8* g_backMarks[HEAP_BACK_MARK_COUNT];

u8* g_heapStart = NULL;
u8* g_heapEnd;

// A block size rounded up to HEAP_ALIGNMENT.
static inline s32 RoundToHeapAlignment(s32 size)
{
    return (size + (HEAP_ALIGNMENT - 1)) & -HEAP_ALIGNMENT;
}

// Clears a disc file's place to no file.
void ClearDiscFileRange(DiscFileRange* range)
{
    FillMemory(range, 0, sizeof(DiscFileRange));
}

// Sets up the heap, empty.
void InitHeap(void)
{
    g_heapStart = (u8*)((s32)g_heapBaseRoundUp & -HEAP_ALIGNMENT);
    g_heapEnd = (u8*)HEAP_TOP;
    g_heapBottom = g_permanentCursor = g_frontResetMark = g_frontCursor = g_heapStart;
    g_backCursor = g_heapTop = g_heapEnd;
    g_backMarkIndex = -1;
    InitRecursiveLock(&g_heapLock);
}

// Takes a block that is never freed, and starts the front memory over above it. null for no bytes.
void* ReservePermanentMemory(s32 size)
{
    if (size == 0) {
        return NULL;
    }
    u8* result = g_permanentCursor;
    u8* next = result + RoundToHeapAlignment(size);
    g_permanentCursor = next;
    g_frontResetMark = g_frontCursor = next;
    return result;
}

// Checks nothing: a block of any size is taken as fitting.
void CheckAllocationSize(s32 size)
{
}

// Takes a block of front memory. null for no bytes.
void* AllocateFrontMemory(s32 size)
{
    if (size == 0) {
        return NULL;
    }
    CheckAllocationSize(size);
    u8* result = g_frontCursor;
    g_frontCursor = result + RoundToHeapAlignment(size);
    return result;
}

// Frees all the front memory.
void ResetFrontMemory(void)
{
    g_frontCursor = g_frontResetMark;
}

// Puts a copy of size bytes in front memory. null for no bytes.
void* CopyToFrontMemory(s32 size, void* src)
{
    void* block = AllocateFrontMemory(size);
    if (block) {
        CopyMemory(block, src, size);
    }
    return block;
}

// Takes a block of front memory filled with zeros. null for no bytes.
void* AllocateZeroedFrontMemory(s32 size)
{
    void* block = AllocateFrontMemory(size);
    if (block) {
        FillMemory(block, 0, size);
    }
    return block;
}

// Begins a use of back memory, which PopBackMemoryMark ends; uses nest. Holds the heap lock between.
void PushBackMemoryMark(void)
{
    EnterRecursiveLock(&g_heapLock);
    g_backMarks[++g_backMarkIndex] = g_backCursor;
}

// Takes a block of back memory. null for no bytes.
void* AllocateBackMemory(s32 size)
{
    if (size == 0) {
        return NULL;
    }
    CheckAllocationSize(size);
    u8* result = g_backCursor - RoundToHeapAlignment(size);
    g_backCursor = result;
    return result;
}

// Takes a block of back memory filled with zeros. null for no bytes.
void* AllocateZeroedBackMemory(s32 size)
{
    void* block = AllocateBackMemory(size);
    if (block) {
        FillMemory(block, 0, size);
    }
    return block;
}

// Frees the back memory taken since the matching PushBackMemoryMark.
void PopBackMemoryMark(void)
{
    g_backCursor = g_backMarks[g_backMarkIndex--];
    LeaveRecursiveLock(&g_heapLock);
}

// The C++ runtime's allocator, for its exceptions: it never has any memory, so a throw terminates.
extern "C" void* AllocateRuntimeMemory(u32 size)
{
    return NULL;
}

// The C library's allocator for its signal table: none.
extern "C" void* AllocateSignalTable(LibraryState* state, s32 size)
{
    return NULL;
}

// The C++ runtime's way to free memory; it was never given any.
extern "C" void FreeRuntimeMemory(void* block)
{
}

// Operator new: front memory, filled with zeros.
void* AllocateObjectMemory(u32 size)
{
    return AllocateZeroedFrontMemory(size);
}

// Operator delete: nothing, front memory is freed all at once.
void FreeObjectMemory(void* object)
{
}

// Copies count quadwords, four at a time after the odd ones.
void CopyQuadwords(void* dst, const void* src, s32 count)
{
    Quadword* to = (Quadword*)dst;
    const Quadword* from = (const Quadword*)src;
    s32 leftover = count & 3;
    s32 blockTotal = count - leftover;
    s32 done;
    if (leftover != 0) {
        done = leftover;
        do {
            *to++ = *from++;
        } while (--done != 0);
    }
    for (done = 0; done < blockTotal; done += 4) {
        Quadword q0 = from[0];
        Quadword q1 = from[1];
        Quadword q2 = from[2];
        Quadword q3 = from[3];
        from += 4;
        to[0] = q0;
        to[1] = q1;
        to[2] = q2;
        to[3] = q3;
        to += 4;
    }
}

// Copies size bytes between blocks that do not overlap: by quadwords, by words or by bytes, whichever
// the addresses and the size are all multiples of.
void CopyMemory(void* dst, const void* src, u32 size)
{
    u32 alignment = (u32)dst | (u32)src | size;
    if (alignment & 3) {
        u8* to = (u8*)dst;
        const u8* from = (const u8*)src;
        for (u32 i = 0; i < size; i++) {
            *to++ = *from++;
        }
    } else if (alignment & 0xF) {
        u32* to = (u32*)dst;
        const u32* from = (const u32*)src;
        s32 words = size >> 2;
        s32 leftover = words & 3;
        s32 blockWords = words - leftover;
        s32 i;
        if (leftover != 0) {
            i = leftover;
            do {
                *to++ = *from++;
                i--;
            } while (i != 0);
        }
        for (i = 0; i < blockWords; i += 4) {
            u32 w0 = from[0];
            u32 w1 = from[1];
            u32 w2 = from[2];
            u32 w3 = from[3];
            from += 4;
            to[0] = w0;
            to[1] = w1;
            to[2] = w2;
            to[3] = w3;
            to += 4;
        }
    } else {
        CopyQuadwords(dst, src, size >> 4);
    }
}
