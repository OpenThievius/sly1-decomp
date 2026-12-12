// SPDX-License-Identifier: CC0-1.0
// The kernel library's TLB set-up, its own object from 0x1FA9B0 to 0x1FAC00, built whole
// (layout/us/files.tsv): a file-local copy of the system call stub 0x56 (WriteTlbEntryForSetUp,
// which only SetUpTlbEntries calls; the public one is WriteTlbEntrySyscall), the entry
// SetUpTlbForMemory, which sets the TLB up through SetUpTlbEntries when QueryMemorySize reports
// 0x2000000 and calls SetUpTlbSyscall otherwise, and SetUpTlbEntries itself, which reports the entry
// counts and writes the three tables of entries g_tlbSetup points to (C with a register variable
// and the TLB's system sequence: matching/docs/ASM_CLASSIFICATION.md, "Two kernel-library functions
// examined"). Its .rodata (the four messages) and .data (the three tables and the record pointing
// to them) are this object's.
#include "common.h"
#include "asm_func.h"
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

s32 QueryMemorySize(void);
s32 SetUpTlbSyscall(void);
s32 SetUpTlbEntries(void);
void WriteTlbEntryForSetUp(s32 index, u32 mask, u32 hi, u32 lo0, u32 lo1);

ASM_FUNC(func_001FA9B0);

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

// The three tables, as public MIPS and EE documentation reads EntryLo: the page frame from bit 6,
// the cache mode in bits 3 to 5 (2 uncached, 3 cached, 7 uncached accelerated), then the dirty
// (writable), valid and global bits; EntryLo0's bit 31 maps the scratchpad.
// The kernel's entries: the scratchpad at 0x70000000; 0xFFFF8000 to 0xFFFFFFFF onto physical
// 0x78000 to 0x7FFFF, cached; the hardware registers 0x10000000 to 0x1000FFFF, uncached, in
// 4 KB pages (those at 0x10001000 and 0x1000C000 without the writable bit); 64 KB at
// 0x11000000 and at 0x12000000, uncached, their odd halves invalid; and 0x1E000000 to
// 0x1FFFFFFF, uncached.
TlbEntry g_tlbKernelEntries[13] = {
    { 0x0, 0x70000000, 0x80000007, 0x7 },
    { 0x6000, 0xFFFF8000, 0x1E1F, 0x1F1F },
    { 0x0, 0x10000000, 0x400017, 0x400053 },
    { 0x0, 0x10002000, 0x400097, 0x4000D7 },
    { 0x0, 0x10004000, 0x400117, 0x400157 },
    { 0x0, 0x10006000, 0x400197, 0x4001D7 },
    { 0x0, 0x10008000, 0x400217, 0x400257 },
    { 0x0, 0x1000A000, 0x400297, 0x4002D7 },
    { 0x0, 0x1000C000, 0x400313, 0x400357 },
    { 0x0, 0x1000E000, 0x400397, 0x4003D7 },
    { 0x1E000, 0x11000000, 0x440017, 0x440415 },
    { 0x1E000, 0x12000000, 0x480017, 0x480415 },
    { 0x1FFE000, 0x1E000000, 0x780017, 0x7C0017 }
};
// The defaults: main memory from 0x80000 to 0x1FFFFFF at its own addresses, cached, and the
// same memory again from 0x20080000, uncached.
TlbEntry g_tlbDefaultEntries[18] = {
    { 0x7E000, 0x80000, 0x201F, 0x301F },
    { 0x7E000, 0x100000, 0x401F, 0x501F },
    { 0x7E000, 0x180000, 0x601F, 0x701F },
    { 0x1FE000, 0x200000, 0x801F, 0xC01F },
    { 0x1FE000, 0x400000, 0x1001F, 0x1401F },
    { 0x1FE000, 0x600000, 0x1801F, 0x1C01F },
    { 0x7FE000, 0x800000, 0x2001F, 0x3001F },
    { 0x7FE000, 0x1000000, 0x4001F, 0x5001F },
    { 0x7FE000, 0x1800000, 0x6001F, 0x7001F },
    { 0x7E000, 0x20080000, 0x2017, 0x3017 },
    { 0x7E000, 0x20100000, 0x4017, 0x5017 },
    { 0x7E000, 0x20180000, 0x6017, 0x7017 },
    { 0x1FE000, 0x20200000, 0x8017, 0xC017 },
    { 0x1FE000, 0x20400000, 0x10017, 0x14017 },
    { 0x1FE000, 0x20600000, 0x18017, 0x1C017 },
    { 0x7FE000, 0x20800000, 0x20017, 0x30017 },
    { 0x7FE000, 0x21000000, 0x40017, 0x50017 },
    { 0x7FE000, 0x21800000, 0x60017, 0x70017 }
};
// The extended entries: main memory from 0x100000 again from 0x30100000, uncached accelerated.
TlbEntry g_tlbExtendedEntries[8] = {
    { 0x7E000, 0x30100000, 0x403F, 0x503F },
    { 0x7E000, 0x30180000, 0x603F, 0x703F },
    { 0x1FE000, 0x30200000, 0x803F, 0xC03F },
    { 0x1FE000, 0x30400000, 0x1003F, 0x1403F },
    { 0x1FE000, 0x30600000, 0x1803F, 0x1C03F },
    { 0x7FE000, 0x30800000, 0x2003F, 0x3003F },
    { 0x7FE000, 0x31000000, 0x4003F, 0x5003F },
    { 0x7FE000, 0x31800000, 0x6003F, 0x7003F }
};

TlbSetup g_tlbSetup = { 0xD, 0x12, 8, 0, g_tlbKernelEntries, g_tlbDefaultEntries, g_tlbExtendedEntries, g_destructorFunctions };
