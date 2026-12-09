// SPDX-License-Identifier: CC0-1.0
// The clean build's original-assembly function of src/lib/command_channel.cpp:
// WriteBackDataCacheRange, which writes back and invalidates the data cache lines that hold a
// buffer, so that a DMA transfer out of the buffer reads what the CPU wrote and a later read of
// it misses the cache. The callers use it before handing a buffer to the IOP.
//
// The cache operation is one `cache` instruction, which C cannot emit; it is a one-instruction
// helper below, and the loop around it is plain C. Retail surrounds every cache operation with
// `sync` (sync.l: all earlier loads and stores complete), which this keeps.
#include "common.h"
#include "names.h"
#include "system.h"

// The EE's data cache line: 64 bytes (retail steps its cache operations by 0x40).
#define DATA_CACHE_LINE_SIZE 64
#define DATA_CACHE_LINE_SHIFT 6

// cache 0x18 (DHWBIN, data cache hit writeback invalidate): if the line holding the address is
// in the data cache, writes it back to memory when dirty and invalidates it; otherwise does
// nothing (operation 0x18, as retail issues it). The memory clobber keeps the
// compiler's own stores to the buffer before it.
static __inline__ void WriteBackInvalidateDataLine(u32 address)
{
    __asm__ volatile("cache 0x18, 0(%0)" : : "r"(address) : "memory");
}

// Writes back and invalidates every data cache line that holds a byte of [data, data + size).
// Nothing happens for a size of 0 or less. Retail processes the lines eight at a time after a
// remainder; one line per pass is the same sequence of operations, a little slower.
extern "C" void WriteBackDataCacheRange(void* data, s32 size)
{
    if (size <= 0)
        return;
    u32 line = (u32)data & ~(DATA_CACHE_LINE_SIZE - 1);
    u32 last = ((u32)data + size - 1) & ~(DATA_CACHE_LINE_SIZE - 1);
    u32 count = ((last - line) >> DATA_CACHE_LINE_SHIFT) + 1;
    do {
        Sync();
        WriteBackInvalidateDataLine(line);
        Sync();
        line += DATA_CACHE_LINE_SIZE;
    } while (--count != 0);
}
