// SPDX-License-Identifier: CC0-1.0
// The kernel library's set-up of the TLB: the entries that map memory, the hardware and the
// scratchpad for the program.
#include "common.h"
#include "system.h"
#include "functions/command_channel.h"
#include "functions/formatted_output.h"
#include "functions/tlb.h"
#include "kernel_calls.h"

// One TLB entry: its page size, and the even and the odd page of a pair.
struct TlbEntry {
    u32 pageMask;
    u32 entryHi;
    u32 entryLo0;
    u32 entryLo1;
};

// The entries to write, in the TLB's order. The kernel's and the defaults are wired: a write at a
// random index never replaces them.
struct TlbSetup {
    s32 kernelCount;
    s32 defaultCount;
    s32 extendedCount;
    s32 wiredCount;         // set by SetUpTlbEntries
    TlbEntry* kernelEntries;
    TlbEntry* defaultEntries;
    TlbEntry* extendedEntries;
    void* unused;           // the list of destructors
};

extern TlbSetup g_tlbSetup;
extern u8 g_destructorFunctions[];

// This file's own stub (src/asm/tlb.s).
extern "C" void WriteTlbEntryForSetUp(s32 index, u32 pageMask, u32 entryHi, u32 entryLo0, u32 entryLo1);

#define TLB_ENTRY_COUNT 48
// The memory of a console sold to the public. A developer's has more, and the kernel sets its TLB up.
#define TLB_MEMORY_SIZE_32MB 0x2000000
// The unused entries map nothing, each at an address of its own.
#define TLB_UNUSED_BASE 0xE0000000
#define TLB_PAGE_PAIR_SHIFT 13

// Sets the TLB up for the memory the console has.
s32 SetUpTlbForMemory(void)
{
    if (QueryMemorySize() == TLB_MEMORY_SIZE_32MB) {
        return SetUpTlbEntries();
    }
    return SetUpTlbSyscall();
}

// Writes the entries of g_tlbSetup and empties the rest of the TLB. Ends the program when they do not
// fit. Returns the number of entries written.
s32 SetUpTlbEntries(void)
{
    register s32 index __asm__("$25");
    TlbEntry* entry;
    PrintToOutputHook(g_tlbReportFormat, g_tlbSetup.kernelCount - 1, g_tlbSetup.kernelCount,
                      g_tlbSetup.kernelCount + g_tlbSetup.defaultCount - 1,
                      g_tlbSetup.kernelCount + g_tlbSetup.defaultCount,
                      g_tlbSetup.kernelCount + g_tlbSetup.defaultCount + g_tlbSetup.extendedCount - 1);
    SetTlbWired(0);
    index = 0;
    s32 end = g_tlbSetup.kernelCount;
    if (end > TLB_ENTRY_COUNT) {
        PrintToOutputHook(g_tlbKernelOverflowText);
        TerminateProgram(1);
    }
    for (entry = g_tlbSetup.kernelEntries; index < end; index++, entry++) {
        WriteTlbEntryForSetUp(index, entry->pageMask, entry->entryHi, entry->entryLo0, entry->entryLo1);
    }
    end = index + g_tlbSetup.defaultCount;
    if (end > TLB_ENTRY_COUNT) {
        PrintToOutputHook(g_tlbDefaultOverflowText);
        TerminateProgram(1);
    }
    for (entry = g_tlbSetup.defaultEntries; index < end; index++, entry++) {
        WriteTlbEntryForSetUp(index, entry->pageMask, entry->entryHi, entry->entryLo0, entry->entryLo1);
    }
    g_tlbSetup.wiredCount = index;
    SetTlbWired(index);
    if (g_tlbSetup.extendedCount > 0) {
        end = index + g_tlbSetup.extendedCount;
        if (end > TLB_ENTRY_COUNT) {
            PrintToOutputHook(g_tlbExtendedOverflowText);
            TerminateProgram(1);
        }
        for (entry = g_tlbSetup.extendedEntries; index < end; index++, entry++) {
            WriteTlbEntryForSetUp(index, entry->pageMask, entry->entryHi, entry->entryLo0, entry->entryLo1);
        }
    }
    for (s32 unused = index; unused < TLB_ENTRY_COUNT; unused++) {
        WriteTlbEntryForSetUp(unused, 0, TLB_UNUSED_BASE + (unused << TLB_PAGE_PAIR_SHIFT), 0, 0);
    }
    return index;
}

extern const char g_tlbReportFormat[] = "# TLB spad=0 kernel=1:%d default=%d:%d extended=%d:%d\n";
extern const char g_tlbKernelOverflowText[] = "# TLB over flow (1)";
extern const char g_tlbDefaultOverflowText[] = "# TLB over flow (2)";
extern const char g_tlbExtendedOverflowText[] = "# TLB over flow (3)";

// The page mask of a page size, 4 KB to 16 MB by powers of four.
#define TLB_PAGE_MASK(pageSize) ((((pageSize) >> 12) - 1) << TLB_PAGE_PAIR_SHIFT)
// An EntryLo: the physical page from bit 6 up, how the data cache treats it in bits 3 to 5, and three
// flags. The scratchpad has a flag of its own in EntryLo0.
#define TLB_UNCACHED 2
#define TLB_CACHED 3
#define TLB_UNCACHED_ACCELERATED 7
#define TLB_DIRTY 0x4                   // may be written
#define TLB_VALID 0x2
#define TLB_GLOBAL 0x1
#define TLB_MAPPED (TLB_DIRTY | TLB_VALID | TLB_GLOBAL)
#define TLB_SCRATCHPAD 0x80000000
#define TLB_LO(physical, cache, flags) (((physical) >> 6) | ((cache) << 3) | (flags))
// An entry that maps two pages at an address to the physical memory at another.
#define TLB_MAP(address, physical, pageSize, cache) \
    { TLB_PAGE_MASK(pageSize), address, TLB_LO(physical, cache, TLB_MAPPED), \
      TLB_LO((physical) + (pageSize), cache, TLB_MAPPED) }

#define KB 1024
#define MB (1024 * KB)

// The scratchpad; 32 KB of the kernel's at the top of the address space; the hardware registers,
// two pages of them read-only; the vector units' memories; the GS's registers; and the ROM and the
// IOP's memory.
TlbEntry g_tlbKernelEntries[] = {
    { TLB_PAGE_MASK(4 * KB), 0x70000000, TLB_SCRATCHPAD | TLB_MAPPED, TLB_MAPPED },
    TLB_MAP(0xFFFF8000, 0x78000, 16 * KB, TLB_CACHED),
    { TLB_PAGE_MASK(4 * KB), 0x10000000, TLB_LO(0x10000000, TLB_UNCACHED, TLB_MAPPED),
      TLB_LO(0x10001000, TLB_UNCACHED, TLB_VALID | TLB_GLOBAL) },
    TLB_MAP(0x10002000, 0x10002000, 4 * KB, TLB_UNCACHED),
    TLB_MAP(0x10004000, 0x10004000, 4 * KB, TLB_UNCACHED),
    TLB_MAP(0x10006000, 0x10006000, 4 * KB, TLB_UNCACHED),
    TLB_MAP(0x10008000, 0x10008000, 4 * KB, TLB_UNCACHED),
    TLB_MAP(0x1000A000, 0x1000A000, 4 * KB, TLB_UNCACHED),
    { TLB_PAGE_MASK(4 * KB), 0x1000C000, TLB_LO(0x1000C000, TLB_UNCACHED, TLB_VALID | TLB_GLOBAL),
      TLB_LO(0x1000D000, TLB_UNCACHED, TLB_MAPPED) },
    TLB_MAP(0x1000E000, 0x1000E000, 4 * KB, TLB_UNCACHED),
    { TLB_PAGE_MASK(64 * KB), 0x11000000, TLB_LO(0x11000000, TLB_UNCACHED, TLB_MAPPED),
      TLB_LO(0x11010000, TLB_UNCACHED, TLB_DIRTY | TLB_GLOBAL) },
    { TLB_PAGE_MASK(64 * KB), 0x12000000, TLB_LO(0x12000000, TLB_UNCACHED, TLB_MAPPED),
      TLB_LO(0x12010000, TLB_UNCACHED, TLB_DIRTY | TLB_GLOBAL) },
    TLB_MAP(0x1E000000, 0x1E000000, 16 * MB, TLB_UNCACHED)
};

// Main memory from 0x80000 at its own addresses, and again uncached from 0x20000000 up.
TlbEntry g_tlbDefaultEntries[] = {
    TLB_MAP(0x80000, 0x80000, 256 * KB, TLB_CACHED),
    TLB_MAP(0x100000, 0x100000, 256 * KB, TLB_CACHED),
    TLB_MAP(0x180000, 0x180000, 256 * KB, TLB_CACHED),
    TLB_MAP(0x200000, 0x200000, 1 * MB, TLB_CACHED),
    TLB_MAP(0x400000, 0x400000, 1 * MB, TLB_CACHED),
    TLB_MAP(0x600000, 0x600000, 1 * MB, TLB_CACHED),
    TLB_MAP(0x800000, 0x800000, 4 * MB, TLB_CACHED),
    TLB_MAP(0x1000000, 0x1000000, 4 * MB, TLB_CACHED),
    TLB_MAP(0x1800000, 0x1800000, 4 * MB, TLB_CACHED),
    TLB_MAP(0x20080000, 0x80000, 256 * KB, TLB_UNCACHED),
    TLB_MAP(0x20100000, 0x100000, 256 * KB, TLB_UNCACHED),
    TLB_MAP(0x20180000, 0x180000, 256 * KB, TLB_UNCACHED),
    TLB_MAP(0x20200000, 0x200000, 1 * MB, TLB_UNCACHED),
    TLB_MAP(0x20400000, 0x400000, 1 * MB, TLB_UNCACHED),
    TLB_MAP(0x20600000, 0x600000, 1 * MB, TLB_UNCACHED),
    TLB_MAP(0x20800000, 0x800000, 4 * MB, TLB_UNCACHED),
    TLB_MAP(0x21000000, 0x1000000, 4 * MB, TLB_UNCACHED),
    TLB_MAP(0x21800000, 0x1800000, 4 * MB, TLB_UNCACHED)
};

// Main memory once more from 0x30000000 up, uncached but accelerated.
TlbEntry g_tlbExtendedEntries[] = {
    TLB_MAP(0x30100000, 0x100000, 256 * KB, TLB_UNCACHED_ACCELERATED),
    TLB_MAP(0x30180000, 0x180000, 256 * KB, TLB_UNCACHED_ACCELERATED),
    TLB_MAP(0x30200000, 0x200000, 1 * MB, TLB_UNCACHED_ACCELERATED),
    TLB_MAP(0x30400000, 0x400000, 1 * MB, TLB_UNCACHED_ACCELERATED),
    TLB_MAP(0x30600000, 0x600000, 1 * MB, TLB_UNCACHED_ACCELERATED),
    TLB_MAP(0x30800000, 0x800000, 4 * MB, TLB_UNCACHED_ACCELERATED),
    TLB_MAP(0x31000000, 0x1000000, 4 * MB, TLB_UNCACHED_ACCELERATED),
    TLB_MAP(0x31800000, 0x1800000, 4 * MB, TLB_UNCACHED_ACCELERATED)
};

TlbSetup g_tlbSetup = { ARRAY_COUNT(g_tlbKernelEntries), ARRAY_COUNT(g_tlbDefaultEntries),
                        ARRAY_COUNT(g_tlbExtendedEntries), 0, g_tlbKernelEntries, g_tlbDefaultEntries,
                        g_tlbExtendedEntries, g_destructorFunctions };
