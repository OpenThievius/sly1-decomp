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

// cache 0x18 (DHWBIN, data cache hit writeback invalidate): if the line holding the address
// (plus a constant offset) is in the data cache, writes it back to memory when dirty and
// invalidates it; otherwise does nothing (operation 0x18, as retail issues it). The memory
// clobber keeps the compiler's own stores to the buffer before it.
static __inline__ void WriteBackInvalidateDataLine(u32 address, s32 offset)
{
    __asm__ volatile("cache 0x18, %1(%0)" : : "r"(address), "i"(offset) : "memory");
}

// Writes back and invalidates every data cache line that holds a byte of [data, data + size).
// Nothing happens for a size of 0 or less. Every cache operation has a sync right before and
// after it. Groups of eight lines go first, one sync between two operations serving as both (as
// in retail's groups of eight); the rest go one at a time. The usual buffer spans one to three
// lines: the groups' code is placed after, out of its way.
extern "C" void WriteBackDataCacheRange(void* data, s32 size)
{
    if (size <= 0)
        return;
    u32 line = (u32)data & ~(DATA_CACHE_LINE_SIZE - 1);
    u32 stop = (((u32)data + size - 1) & ~(DATA_CACHE_LINE_SIZE - 1)) + DATA_CACHE_LINE_SIZE;
    u32 groups = (stop - line) & ~(8 * DATA_CACHE_LINE_SIZE - 1);
    if (groups != 0)
        goto groups;
lines:
    do {
        Sync();
        WriteBackInvalidateDataLine(line, 0);
        Sync();
        line += DATA_CACHE_LINE_SIZE;
    } while (line != stop);
    return;

groups:
    groups += line;
    Sync();
    do {
        WriteBackInvalidateDataLine(line, 0);
        Sync();
        WriteBackInvalidateDataLine(line, DATA_CACHE_LINE_SIZE);
        Sync();
        WriteBackInvalidateDataLine(line, 2 * DATA_CACHE_LINE_SIZE);
        Sync();
        WriteBackInvalidateDataLine(line, 3 * DATA_CACHE_LINE_SIZE);
        Sync();
        WriteBackInvalidateDataLine(line, 4 * DATA_CACHE_LINE_SIZE);
        Sync();
        WriteBackInvalidateDataLine(line, 5 * DATA_CACHE_LINE_SIZE);
        Sync();
        WriteBackInvalidateDataLine(line, 6 * DATA_CACHE_LINE_SIZE);
        Sync();
        WriteBackInvalidateDataLine(line, 7 * DATA_CACHE_LINE_SIZE);
        Sync();
        line += 8 * DATA_CACHE_LINE_SIZE;
    } while (line != groups);
    if (line != stop)
        goto lines;
}
