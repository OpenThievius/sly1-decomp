// SPDX-License-Identifier: CC0-1.0
// The game's memory: the heap's bounds, its permanent, front and back cursors (the back one
// with a stack of marks, under a lock), the copy routines, and the allocation hooks the
// libraries call.
#include "common.h"
#include "asm_func.h"
#include "key_id.h"
#include "functions/heap.h"
#include "functions/text_format.h"

struct RecursiveLock;
struct LibcState;
// A 16-byte value moved with one load and one store (lq/sq).
typedef u64 Quadword __attribute__((mode(TI)));

extern u8 g_imageEnd[];
extern s32 D_002C2A10;
extern u8* g_permanentCursor;
extern u8* g_frontResetMark;
extern u8* g_frontCursor;
extern u8* g_backCursor;
extern s32 D_002C2A24;
extern RecursiveLock g_heapLock;
extern s32 g_backMarkIndex;
extern u8* g_backMarks[];

extern "C" void* FillMemory(void* p, s32 value, s32 size);

s32 g_heapStart = 0;
s32 g_heapEnd;

// The top of the heap: the end of the EE's 32 MB of main memory.
#define HEAP_TOP 0x2000000
// Every heap block starts and ends on a quadword.
#define HEAP_ALIGNMENT 16

// A block size rounded up to HEAP_ALIGNMENT.
static inline s32 RoundToHeapAlignment(s32 size)
{
    return (size + (HEAP_ALIGNMENT - 1)) & -HEAP_ALIGNMENT;
}

// Zeroes an 8-byte key id.
void ClearKeyId(KeyId* keyId)
{
    FillMemory(keyId, 0, sizeof(KeyId));
}

// Sets up the main heap: the front, permanent and back cursors all start at the end of the loaded
// image (16-aligned) or at the 32 MB top, the back-mark stack is emptied and the heap lock is
// initialised.
void InitHeap(void)
{
    g_heapStart = (s32)g_imageEnd & -HEAP_ALIGNMENT;
    g_heapEnd = HEAP_TOP;
    // Every front cursor starts at the bottom and the back cursor at the top; D_002C2A10 and
    // D_002C2A24 keep the two ends and nothing reads them.
    D_002C2A10 = (s32)(g_permanentCursor = g_frontResetMark = g_frontCursor = (u8*)g_heapStart);
    g_backCursor = (u8*)(D_002C2A24 = g_heapEnd);
    g_backMarkIndex = -1;
    InitRecursiveLock(&g_heapLock);
}

// Takes size bytes (rounded up to 16) at the permanent cursor and moves the front cursor and its
// reset mark past them, so ResetFrontMemory no longer frees them.
void* ReservePermanentMemory(s32 size)
{
    u8* result;
    u8* next;

    if (size == 0) {
        return 0;
    }
    result = g_permanentCursor;
    next = result + RoundToHeapAlignment(size);
    g_permanentCursor = next;
    g_frontResetMark = g_frontCursor = next;
    return result;
}

LINKER_REMNANT(func_0018D4F0);

// Empty: the size check of the original allocator is compiled out of retail.
void CheckAllocationSize(s32 size)
{
    (void)size;
}

// Bump-allocates size bytes (rounded up to 16) at the heap's front cursor; gives back 0 for a size
// of 0. Never freed one by one: ResetFrontMemory drops all of them.
void* AllocateFrontMemory(s32 size)
{
    u8* result;

    if (size == 0) {
        return 0;
    }
    CheckAllocationSize(size);
    result = g_frontCursor;
    g_frontCursor = result + RoundToHeapAlignment(size);
    return result;
}

// Frees every front allocation made since the permanent reservations, by putting the front cursor
// back to its reset mark.
void ResetFrontMemory(void)
{
    g_frontCursor = g_frontResetMark;
}

// Allocates size bytes from the front of the heap and copies src into them; gives back the new
// block, or 0 for a zero size.
void* CopyToFrontMemory(s32 size, void* src)
{
    void* result = AllocateFrontMemory(size);

    if (result != 0) {
        CopyMemory(result, src, size);
    }
    return result;
}

// AllocateFrontMemory, then clears the size bytes; 0 if nothing was allocated.
void* AllocateZeroedFrontMemory(s32 size)
{
    void* block = AllocateFrontMemory(size);
    if (block) {
        FillMemory(block, 0, size);
    }
    return block;
}

// Takes the heap lock and records the back cursor on the mark stack, so PopBackMemoryMark can free
// what is allocated from the back after this.
void PushBackMemoryMark(void)
{
    EnterRecursiveLock(&g_heapLock);
    g_backMarkIndex = g_backMarkIndex + 1;
    g_backMarks[g_backMarkIndex] = g_backCursor;
}

// Bump-allocates size bytes (rounded up to 16) downward from the heap's top end; gives back 0 for a
// size of 0. PopBackMemoryMark releases everything allocated since the matching mark.
void* AllocateBackMemory(s32 size)
{
    u8* result;

    if (size == 0) {
        return 0;
    }
    CheckAllocationSize(size);
    result = g_backCursor;
    result = result - RoundToHeapAlignment(size);
    g_backCursor = result;
    return result;
}

// AllocateBackMemory, then clears the size bytes; 0 if nothing was allocated.
void* AllocateZeroedBackMemory(s32 size)
{
    void* block = AllocateBackMemory(size);
    if (block) {
        FillMemory(block, 0, size);
    }
    return block;
}

// Restores the back cursor to the last mark pushed (freeing every back allocation made since) and
// releases the heap lock PushBackMemoryMark took.
void PopBackMemoryMark(void)
{
    s32 index = g_backMarkIndex;
    u8** mark = &g_backMarks[index];
    index = index - 1;
    g_backMarkIndex = index;
    g_backCursor = *mark;
    LeaveRecursiveLock(&g_heapLock);
}

// The allocation hooks the C runtime calls (throw.c, unwind.c, signal.c): a size in, nothing
// allocated.
extern "C" void* EnterRuntimeLock(u32 size)
{
    return 0;
}

// The runtime's signal table allocation: none is made.
extern "C" void* AllocateSignalTable(LibcState* state, s32 size) { return 0; }

// Releases the runtime's lock: nothing to do.
extern "C" void LeaveRuntimeLock(void* p) {}

// The allocator for game objects: zeroed memory from the front of the heap.
void* AllocateObjectMemory(u32 size)
{
    return AllocateZeroedFrontMemory(size);
}

// Does nothing: front-heap memory is never freed one block at a time.
void FreeObjectMemory(void* self)
{
}

// Copies count quadwords (16 bytes each) from src to dst: the count % 4 leftovers first, one at
// a time, then the rest four quadwords per pass (all four loaded before any is stored).
void CopyQuadwords(void* dst, void* src, s32 count)
{
    Quadword* to = (Quadword*)dst;
    Quadword* from = (Quadword*)src;
    s32 leftover = count & 3;
    s32 blockTotal = count - leftover;
    s32 done;   // one counter for both loops: separate ones change the register allocation
    if (leftover != 0) {
        done = leftover;
        do {
            *to++ = *from++;
        } while (--done != 0);
    }
    if (blockTotal > 0) {
        done = 0;
        do {
            Quadword q0 = from[0];
            Quadword q1 = from[1];
            Quadword q2 = from[2];
            Quadword q3 = from[3];
            from += 4;
            done += 4;
            to[0] = q0;
            to[1] = q1;
            to[2] = q2;
            to[3] = q3;
            to += 4;
        } while (done < blockTotal);
    }
}

// memcpy of the game: byte by byte when the addresses or the size are not word aligned; word by
// word (the remainder first, then four words per step) when they are word aligned only; and
// CopyQuadwords when all three are 16-byte aligned.
void CopyMemory(void* dst, void* src, u32 size)
{
    u32 alignment = (u32)dst | (u32)src | size;
    if (alignment & 3) {
        u32 i = 0;
        if (size != 0) {
            u8* to = (u8*)dst;
            u8* from = (u8*)src;
            do {
                *to++ = *from++;
                i++;
            } while (i < size);
        }
    } else if (alignment & 0xF) {
        s32 words = size >> 2;
        u32* to = (u32*)dst;
        s32 leftover = words & 3;
        u32* from = (u32*)src;
        s32 i;
        s32 blockWords = words - leftover;
        if (leftover != 0) {
            i = leftover;
            do {
                *to++ = *from++;
                i--;
            } while (i != 0);
        }
        if (blockWords > 0) {
            i = 0;
            do {
                u32 w0 = from[0];
                i += 4;
                u32 w1 = from[1];
                u32 w2 = from[2];
                u32 w3 = from[3];
                to[0] = w0;
                from += 4;
                to[1] = w1;
                to[2] = w2;
                to[3] = w3;
                to += 4;
            } while (i < blockWords);
        }
    } else {
        CopyQuadwords(dst, src, size >> 4);
    }
}
