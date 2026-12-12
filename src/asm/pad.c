// SPDX-License-Identifier: CC0-1.0
// The build's original-assembly function of src/sdk/pad.c: WriteBackDataCacheRangeByTag,
// which writes back and invalidates every data cache line whose memory lies in a range, found
// by reading the tag of every line of the cache. The pad code uses it on the buffer the pad's DMA
// writes, so that the CPU's next reads come from memory.
//
// The cache operations and the read of the tag (COP0 TagLo) are single instructions C cannot
// emit; they are one-instruction helpers below, and the walk over the cache is plain C. Retail
// surrounds every cache operation with `sync` (sync.l), which this keeps.
#include "common.h"
#include "names.h"
#include "system.h"

// The EE's data cache: two ways of 64 sets of 64-byte lines, 4 KiB a way; an index operation
// selects the set by the address's bits 6-11 and the way by its bit 0 (as retail's loop steps
// them).
#define DATA_CACHE_LINE_SIZE 64
#define DATA_CACHE_WAY_SIZE 0x1000
// The physical address bits of a line, as TagLo holds them after an index load tag.
#define TAG_ADDRESS_MASK 0xFFFFF000

// cache 0x10 (DXLTG, data cache index load tag): copies the tag of the line the index (plus a
// constant offset, which selects the way) selects into COP0 TagLo.
static __inline__ void LoadDataLineTag(u32 index, s32 way)
{
    __asm__ volatile("cache 0x10, %1(%0)" : : "r"(index), "i"(way));
}

// mfc0 r, $28: COP0 TagLo.
static __inline__ u32 ReadTagLo(void)
{
    u32 tag;
    __asm__ volatile("mfc0 %0, $28" : "=r"(tag));
    return tag;
}

// cache 0x14 (DXWBIN, data cache index writeback invalidate): writes the line the index (plus a
// constant offset, which selects the way) selects back to memory if it is dirty, and invalidates
// it. The memory clobber keeps the compiler's own memory accesses on their side of it.
static __inline__ void WriteBackInvalidateDataIndex(u32 index, s32 way)
{
    __asm__ volatile("cache 0x14, %1(%0)" : : "r"(index), "i"(way) : "memory");
}

// For every line of both ways, reads its tag and, when the line's address (the tag's address
// bits plus the set's offset) lies in [start, end], writes it back and invalidates it. start
// and end are line addresses; the comparison is unsigned and includes both ends. A line's valid
// bit is not looked at, as in retail: an invalid line whose stale tag falls in the range is
// invalidated again, which changes nothing.
//
// The test is one unsigned comparison of the address's distance from start with the range's
// length, which needs start <= end (the caller's range never is empty); with start > end no line
// lies in the range, and the walk, which then changes nothing, is skipped. The two ways of a set
// are written out one after the other, as in retail.
void WriteBackDataCacheRangeByTag(u32 start, u32 end)
{
    u32 span = end - start;
    u32 shift = -start;   // set - start: added to a tag gives the line's distance from start
    s32 set;

    if (start > end)
        return;
    for (set = 0; set < DATA_CACHE_WAY_SIZE; set += DATA_CACHE_LINE_SIZE) {
        Sync();
        LoadDataLineTag(set, 0);
        Sync();
        if ((ReadTagLo() & TAG_ADDRESS_MASK) + shift <= span) {
            Sync();
            WriteBackInvalidateDataIndex(set, 0);
            Sync();
        }
        Sync();
        LoadDataLineTag(set, 1);
        Sync();
        if ((ReadTagLo() & TAG_ADDRESS_MASK) + shift <= span) {
            Sync();
            WriteBackInvalidateDataIndex(set, 1);
            Sync();
        }
        Sync();
        shift += DATA_CACHE_LINE_SIZE;
    }
}
