// SPDX-License-Identifier: CC0-1.0
// The kernel library's TLB set-up: a file-local copy of the system call stub 0x56
// (WriteTlbEntryForSetUp, which only SetUpTlbEntries calls; the public one is
// WriteTlbEntrySyscall), the entry SetUpTlbForMemory, which sets the TLB up through
// SetUpTlbEntries when QueryMemorySize reports 0x2000000 and calls SetUpTlbSyscall otherwise, and
// SetUpTlbEntries itself, which reports the entry counts and writes the three tables of entries
// g_tlbSetup points to (C with a register variable and the TLB's system sequence). Its data is
// the four messages, the three tables and the record pointing to them.
#include "common.h"
#include "system.h"
#include "functions/command_channel.h"
#include "functions/formatted_output.h"

// One TLB entry as the kernel's call takes it: the page mask, the virtual page (EntryHi) and
// the two physical pages (EntryLo0, EntryLo1).
struct TlbEntry {
    u32 mask;
    u32 hi;
    u32 lo0;
    u32 lo1;
};

// The set-up's record: how many entries each of the three tables holds (the message reports
// them as the kernel, default and extended ranges), the wired count written back, and the
// tables.
struct TlbSetup {
    s32 kernelCount;
    s32 defaultCount;
    s32 extendedCount;
    s32 wiredCount;
    TlbEntry* kernel;
    TlbEntry* defaults;
    TlbEntry* extended;
    void* destructorFunctions; // 0x1C: the address of the destructor list's first function (g_destructorFunctions); nothing reads it
};

extern TlbSetup g_tlbSetup;
extern const char g_tlbReportFormat[], g_tlbOverflowMessage1[], g_tlbOverflowMessage2[], g_tlbOverflowMessage3[];
extern u8 g_destructorFunctions[];

extern "C" s32 QueryMemorySize(void);
extern "C" s32 SetUpTlbSyscall(void);
s32 SetUpTlbEntries(void);
extern "C" void WriteTlbEntryForSetUp(s32 index, u32 mask, u32 hi, u32 lo0, u32 lo1);

// The EE's TLB has 48 entries; each maps an even/odd pair of pages.
#define TLB_ENTRY_COUNT 48
// The main memory size (32 MB) for which the library writes its own tables.
#define TLB_MEMORY_SIZE_32MB 0x2000000
// The unused entries map an empty pair of 4 KB pages each (8 KB apart) from this address.
#define TLB_UNUSED_BASE 0xE0000000
#define TLB_PAGE_PAIR_SHIFT 13

// Sets the TLB up through SetUpTlbEntries when QueryMemorySize reports 32 MB, and calls the
// system call stub SetUpTlbSyscall otherwise.
s32 SetUpTlbForMemory(void)
{
    if (QueryMemorySize() == TLB_MEMORY_SIZE_32MB) {
        return SetUpTlbEntries();
    }
    return SetUpTlbSyscall();
}

// Reports the three ranges, writes the kernel and default entries and wires them, then the
// extended ones, and maps every entry left with an empty page from TLB_UNUSED_BASE. Returns the
// entry count.
s32 SetUpTlbEntries(void)
{
    register s32 index __asm__("$25");
    TlbEntry* entry;
    s32 end;
    s32 unused;
    PrintToOutputHook(g_tlbReportFormat, g_tlbSetup.kernelCount - 1, g_tlbSetup.kernelCount,
                      g_tlbSetup.kernelCount + g_tlbSetup.defaultCount - 1,
                      g_tlbSetup.kernelCount + g_tlbSetup.defaultCount,
                      g_tlbSetup.kernelCount + g_tlbSetup.defaultCount + g_tlbSetup.extendedCount - 1);
    SetTlbWired(0);
    // The kernel's entries, then the defaults, which are wired; a group that would pass the 48
    // entries stops the program
    index = 0;
    end = g_tlbSetup.kernelCount;
    if (end > TLB_ENTRY_COUNT) {
        PrintToOutputHook(g_tlbOverflowMessage1);
        TerminateProgram(1);
    }
    for (entry = g_tlbSetup.kernel; index < end; index++, entry++) {
        WriteTlbEntryForSetUp(index, entry->mask, entry->hi, entry->lo0, entry->lo1);
    }
    end = index + g_tlbSetup.defaultCount;
    if (end > TLB_ENTRY_COUNT) {
        PrintToOutputHook(g_tlbOverflowMessage2);
        TerminateProgram(1);
    }
    for (entry = g_tlbSetup.defaults; index < end; index++, entry++) {
        WriteTlbEntryForSetUp(index, entry->mask, entry->hi, entry->lo0, entry->lo1);
    }
    g_tlbSetup.wiredCount = index;
    SetTlbWired(index);
    // The extended entries, not wired
    if (g_tlbSetup.extendedCount > 0) {
        end = index + g_tlbSetup.extendedCount;
        if (end > TLB_ENTRY_COUNT) {
            PrintToOutputHook(g_tlbOverflowMessage3);
            TerminateProgram(1);
        }
        for (entry = g_tlbSetup.extended; index < end; index++, entry++) {
            WriteTlbEntryForSetUp(index, entry->mask, entry->hi, entry->lo0, entry->lo1);
        }
    }
    // Every remaining entry maps an empty page pair
    for (unused = index; unused < TLB_ENTRY_COUNT; unused++) {
        WriteTlbEntryForSetUp(unused, 0, TLB_UNUSED_BASE + (unused << TLB_PAGE_PAIR_SHIFT), 0, 0);
    }
    return index;
}

extern const char g_tlbReportFormat[56] = "# TLB spad=0 kernel=1:%d default=%d:%d extended=%d:%d\n";
extern const char g_tlbOverflowMessage1[24] = "# TLB over flow (1)";
extern const char g_tlbOverflowMessage2[24] = "# TLB over flow (2)";
extern const char g_tlbOverflowMessage3[24] = "# TLB over flow (3)";

// The three tables' fields, as public MIPS and EE documentation reads them. A page mask by its page
// size (each entry maps an even and an odd page of that size):
#define TLB_PAGE_4KB 0x0
#define TLB_PAGE_16KB 0x6000
#define TLB_PAGE_64KB 0x1E000
#define TLB_PAGE_256KB 0x7E000
#define TLB_PAGE_1MB 0x1FE000
#define TLB_PAGE_4MB 0x7FE000
#define TLB_PAGE_16MB 0x1FFE000
// EntryLo: the page frame from bit 6, the cache mode in bits 3 to 5, then the dirty (writable),
// valid and global bits; EntryLo0's bit 31 maps the scratchpad.
#define TLB_UNCACHED 2
#define TLB_CACHED 3
#define TLB_UNCACHED_ACCELERATED 7
#define TLB_DIRTY 0x4
#define TLB_VALID 0x2
#define TLB_GLOBAL 0x1
#define TLB_MAPPED (TLB_DIRTY | TLB_VALID | TLB_GLOBAL)
#define TLB_SCRATCHPAD 0x80000000
#define TLB_LO(physical, cache, flags) (((physical) >> 6) | ((cache) << 3) | (flags))

// The kernel's entries: the scratchpad at 0x70000000; 0xFFFF8000 to 0xFFFFFFFF onto physical
// 0x78000 to 0x7FFFF, cached; the hardware registers 0x10000000 to 0x1000FFFF, uncached, in
// 4 KB pages (those at 0x10001000 and 0x1000C000 without the writable bit); 64 KB at
// 0x11000000 and at 0x12000000, uncached, their odd halves invalid; and 0x1E000000 to
// 0x1FFFFFFF, uncached.
TlbEntry g_tlbKernelEntries[13] = {
    { TLB_PAGE_4KB, 0x70000000, TLB_SCRATCHPAD | TLB_MAPPED, TLB_MAPPED },
    { TLB_PAGE_16KB, 0xFFFF8000, TLB_LO(0x78000, TLB_CACHED, TLB_MAPPED), TLB_LO(0x7C000, TLB_CACHED, TLB_MAPPED) },
    { TLB_PAGE_4KB, 0x10000000, TLB_LO(0x10000000, TLB_UNCACHED, TLB_MAPPED), TLB_LO(0x10001000, TLB_UNCACHED, TLB_VALID | TLB_GLOBAL) },
    { TLB_PAGE_4KB, 0x10002000, TLB_LO(0x10002000, TLB_UNCACHED, TLB_MAPPED), TLB_LO(0x10003000, TLB_UNCACHED, TLB_MAPPED) },
    { TLB_PAGE_4KB, 0x10004000, TLB_LO(0x10004000, TLB_UNCACHED, TLB_MAPPED), TLB_LO(0x10005000, TLB_UNCACHED, TLB_MAPPED) },
    { TLB_PAGE_4KB, 0x10006000, TLB_LO(0x10006000, TLB_UNCACHED, TLB_MAPPED), TLB_LO(0x10007000, TLB_UNCACHED, TLB_MAPPED) },
    { TLB_PAGE_4KB, 0x10008000, TLB_LO(0x10008000, TLB_UNCACHED, TLB_MAPPED), TLB_LO(0x10009000, TLB_UNCACHED, TLB_MAPPED) },
    { TLB_PAGE_4KB, 0x1000A000, TLB_LO(0x1000A000, TLB_UNCACHED, TLB_MAPPED), TLB_LO(0x1000B000, TLB_UNCACHED, TLB_MAPPED) },
    { TLB_PAGE_4KB, 0x1000C000, TLB_LO(0x1000C000, TLB_UNCACHED, TLB_VALID | TLB_GLOBAL), TLB_LO(0x1000D000, TLB_UNCACHED, TLB_MAPPED) },
    { TLB_PAGE_4KB, 0x1000E000, TLB_LO(0x1000E000, TLB_UNCACHED, TLB_MAPPED), TLB_LO(0x1000F000, TLB_UNCACHED, TLB_MAPPED) },
    { TLB_PAGE_64KB, 0x11000000, TLB_LO(0x11000000, TLB_UNCACHED, TLB_MAPPED), TLB_LO(0x11010000, TLB_UNCACHED, TLB_DIRTY | TLB_GLOBAL) },
    { TLB_PAGE_64KB, 0x12000000, TLB_LO(0x12000000, TLB_UNCACHED, TLB_MAPPED), TLB_LO(0x12010000, TLB_UNCACHED, TLB_DIRTY | TLB_GLOBAL) },
    { TLB_PAGE_16MB, 0x1E000000, TLB_LO(0x1E000000, TLB_UNCACHED, TLB_MAPPED), TLB_LO(0x1F000000, TLB_UNCACHED, TLB_MAPPED) }
};
// The defaults: main memory from 0x80000 to 0x1FFFFFF at its own addresses, cached, and the
// same memory again from 0x20080000, uncached.
TlbEntry g_tlbDefaultEntries[18] = {
    { TLB_PAGE_256KB, 0x80000, TLB_LO(0x80000, TLB_CACHED, TLB_MAPPED), TLB_LO(0xC0000, TLB_CACHED, TLB_MAPPED) },
    { TLB_PAGE_256KB, 0x100000, TLB_LO(0x100000, TLB_CACHED, TLB_MAPPED), TLB_LO(0x140000, TLB_CACHED, TLB_MAPPED) },
    { TLB_PAGE_256KB, 0x180000, TLB_LO(0x180000, TLB_CACHED, TLB_MAPPED), TLB_LO(0x1C0000, TLB_CACHED, TLB_MAPPED) },
    { TLB_PAGE_1MB, 0x200000, TLB_LO(0x200000, TLB_CACHED, TLB_MAPPED), TLB_LO(0x300000, TLB_CACHED, TLB_MAPPED) },
    { TLB_PAGE_1MB, 0x400000, TLB_LO(0x400000, TLB_CACHED, TLB_MAPPED), TLB_LO(0x500000, TLB_CACHED, TLB_MAPPED) },
    { TLB_PAGE_1MB, 0x600000, TLB_LO(0x600000, TLB_CACHED, TLB_MAPPED), TLB_LO(0x700000, TLB_CACHED, TLB_MAPPED) },
    { TLB_PAGE_4MB, 0x800000, TLB_LO(0x800000, TLB_CACHED, TLB_MAPPED), TLB_LO(0xC00000, TLB_CACHED, TLB_MAPPED) },
    { TLB_PAGE_4MB, 0x1000000, TLB_LO(0x1000000, TLB_CACHED, TLB_MAPPED), TLB_LO(0x1400000, TLB_CACHED, TLB_MAPPED) },
    { TLB_PAGE_4MB, 0x1800000, TLB_LO(0x1800000, TLB_CACHED, TLB_MAPPED), TLB_LO(0x1C00000, TLB_CACHED, TLB_MAPPED) },
    { TLB_PAGE_256KB, 0x20080000, TLB_LO(0x80000, TLB_UNCACHED, TLB_MAPPED), TLB_LO(0xC0000, TLB_UNCACHED, TLB_MAPPED) },
    { TLB_PAGE_256KB, 0x20100000, TLB_LO(0x100000, TLB_UNCACHED, TLB_MAPPED), TLB_LO(0x140000, TLB_UNCACHED, TLB_MAPPED) },
    { TLB_PAGE_256KB, 0x20180000, TLB_LO(0x180000, TLB_UNCACHED, TLB_MAPPED), TLB_LO(0x1C0000, TLB_UNCACHED, TLB_MAPPED) },
    { TLB_PAGE_1MB, 0x20200000, TLB_LO(0x200000, TLB_UNCACHED, TLB_MAPPED), TLB_LO(0x300000, TLB_UNCACHED, TLB_MAPPED) },
    { TLB_PAGE_1MB, 0x20400000, TLB_LO(0x400000, TLB_UNCACHED, TLB_MAPPED), TLB_LO(0x500000, TLB_UNCACHED, TLB_MAPPED) },
    { TLB_PAGE_1MB, 0x20600000, TLB_LO(0x600000, TLB_UNCACHED, TLB_MAPPED), TLB_LO(0x700000, TLB_UNCACHED, TLB_MAPPED) },
    { TLB_PAGE_4MB, 0x20800000, TLB_LO(0x800000, TLB_UNCACHED, TLB_MAPPED), TLB_LO(0xC00000, TLB_UNCACHED, TLB_MAPPED) },
    { TLB_PAGE_4MB, 0x21000000, TLB_LO(0x1000000, TLB_UNCACHED, TLB_MAPPED), TLB_LO(0x1400000, TLB_UNCACHED, TLB_MAPPED) },
    { TLB_PAGE_4MB, 0x21800000, TLB_LO(0x1800000, TLB_UNCACHED, TLB_MAPPED), TLB_LO(0x1C00000, TLB_UNCACHED, TLB_MAPPED) }
};
// The extended entries: main memory from 0x100000 again from 0x30100000, uncached accelerated.
TlbEntry g_tlbExtendedEntries[8] = {
    { TLB_PAGE_256KB, 0x30100000, TLB_LO(0x100000, TLB_UNCACHED_ACCELERATED, TLB_MAPPED), TLB_LO(0x140000, TLB_UNCACHED_ACCELERATED, TLB_MAPPED) },
    { TLB_PAGE_256KB, 0x30180000, TLB_LO(0x180000, TLB_UNCACHED_ACCELERATED, TLB_MAPPED), TLB_LO(0x1C0000, TLB_UNCACHED_ACCELERATED, TLB_MAPPED) },
    { TLB_PAGE_1MB, 0x30200000, TLB_LO(0x200000, TLB_UNCACHED_ACCELERATED, TLB_MAPPED), TLB_LO(0x300000, TLB_UNCACHED_ACCELERATED, TLB_MAPPED) },
    { TLB_PAGE_1MB, 0x30400000, TLB_LO(0x400000, TLB_UNCACHED_ACCELERATED, TLB_MAPPED), TLB_LO(0x500000, TLB_UNCACHED_ACCELERATED, TLB_MAPPED) },
    { TLB_PAGE_1MB, 0x30600000, TLB_LO(0x600000, TLB_UNCACHED_ACCELERATED, TLB_MAPPED), TLB_LO(0x700000, TLB_UNCACHED_ACCELERATED, TLB_MAPPED) },
    { TLB_PAGE_4MB, 0x30800000, TLB_LO(0x800000, TLB_UNCACHED_ACCELERATED, TLB_MAPPED), TLB_LO(0xC00000, TLB_UNCACHED_ACCELERATED, TLB_MAPPED) },
    { TLB_PAGE_4MB, 0x31000000, TLB_LO(0x1000000, TLB_UNCACHED_ACCELERATED, TLB_MAPPED), TLB_LO(0x1400000, TLB_UNCACHED_ACCELERATED, TLB_MAPPED) },
    { TLB_PAGE_4MB, 0x31800000, TLB_LO(0x1800000, TLB_UNCACHED_ACCELERATED, TLB_MAPPED), TLB_LO(0x1C00000, TLB_UNCACHED_ACCELERATED, TLB_MAPPED) }
};

TlbSetup g_tlbSetup = { sizeof(g_tlbKernelEntries) / sizeof(TlbEntry), sizeof(g_tlbDefaultEntries) / sizeof(TlbEntry),
                        sizeof(g_tlbExtendedEntries) / sizeof(TlbEntry), 0, g_tlbKernelEntries, g_tlbDefaultEntries,
                        g_tlbExtendedEntries, g_destructorFunctions };
