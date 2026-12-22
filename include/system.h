// SPDX-License-Identifier: CC0-1.0
// The processor's system instructions. C and C++.
#ifndef SYSTEM_H
#define SYSTEM_H

#include "common.h"

// Waits until the loads and stores before it are complete.
static __inline__ void Sync(void)
{
    __asm__ volatile("sync");
}

// Ends an interrupt handler: its stores complete before interrupts are enabled.
static __inline__ void SyncAndEnableInterrupts(void)
{
    __asm__ volatile("sync\n\tei");
}

// The Status register's bit that enables interrupts.
#define COP0_STATUS_EIE 0x10000

// The Status register.
static __inline__ u32 ReadCop0Status(void)
{
    u32 r;
    __asm__ volatile("mfc0 %0, $12" : "=r"(r));
    return r;
}

// Enables interrupts.
static __inline__ void SetStatusEie(void)
{
    __asm__ volatile("ei");
}

// Disables interrupts.
static __inline__ void ClearStatusEie(void)
{
    __asm__ volatile("di");
}

// Waits until the instructions before it are complete.
static __inline__ void SyncPipeline(void)
{
    __asm__ volatile("sync.p");
}

// The data cache by index: bits 6-11 of `index` choose a set of two lines, and `way`, a constant 0 or 1,
// the line. This one loads the line's tag, for ReadCop0TagLo.
static __inline__ void LoadDataCacheTag(u32 index, s32 way)
{
    __asm__ volatile("sync\n\tcache 0x10, %1(%0)\n\tsync" : : "r"(index), "i"(way));
}

// Writes the line back to memory if it was changed, and empties it.
static __inline__ void WriteBackInvalidateDataCacheIndex(u32 index, s32 way)
{
    __asm__ volatile("sync\n\tcache 0x14, %1(%0)\n\tsync" : : "r"(index), "i"(way));
}

// The tag of a cache line: its physical address in bits 12-31.
static __inline__ u32 ReadCop0TagLo(void)
{
    u32 r;
    __asm__ volatile("mfc0 %0, $28" : "=r"(r));
    return r;
}

// The processor's cycle counter: 32 bits, sign extended.
static __inline__ u64 ReadCop0Count(void)
{
    u64 r;
    __asm__ volatile("mfc0 %0, $9" : "=r"(r));
    return r;
}

// Sets how many TLB entries, from the first, are never replaced at random.
static __inline__ void SetTlbWired(u32 n)
{
    __asm__ volatile("mtc0 %z0, $6\n\tsync.p" : : "dJ"(n));
}

// The current thread, from an interrupt handler (the kernel's call 0x2F).
static __inline__ s32 CurrentThreadIdFromInterrupt(void)
{
    register s32 r __asm__("$2");
    __asm__ volatile("li $3, -0x2F\n\tsyscall" : "=r"(r) : : "$3");
    return r;
}

// The status of both vector units; bit 8 is set while VU1 runs a program.
static __inline__ u32 ReadVpuStat(void)
{
    u32 r;
    __asm__ volatile("cfc2 %0, $vi29\n\tnop" : "=r"(r));
    return r;
}

// Resets VU1: sets the reset bit, waits until no program runs, and then lets both units stop at a D bit.
static __inline__ void ResetVu1(void)
{
    u32 r;
    __asm__ volatile("move %0, $0\n\tsync\n\tcfc2 %0, $vi28\n\tnop\n\tori %0, %0, 0x200\n\t"
                     "ctc2 %0, $vi28\n\tsync.p\n"
                     "1:\n\tcfc2 %0, $vi29\n\tnop\n\tnop\n\tnop\n\tandi %0, %0, 0x100\n\tbnez %0, 1b\n\t"
                     "li %0, 0x404\n\tctc2 %0, $vi28\n\tnop"
                     : "=r"(r));
}

#endif
