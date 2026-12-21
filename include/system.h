// SPDX-License-Identifier: CC0-1.0
// The system instructions the libraries' C (and a few game functions) use, as inline-assembly
// helpers.
//
// Each helper is one __asm__ statement for a system instruction or a short sequence of them.
// Each reads or changes the processor's state (the COP0 registers, the interrupt enable, the
// order of memory operations). C and C++ both include it (the libraries have .c files), so the
// helpers are plain static inline functions.
#ifndef SYSTEM_H
#define SYSTEM_H

#include "common.h"

// sync: waits until every earlier load and store has completed. An interrupt handler ends with
// it before ei (SyncAndEnableInterrupts); alone it follows a write to a device or a system call
// whose effects the code must see (DisableInterruptCause's wrappers, FillDrawRegisterWrites, StartBlockChainToScratchpad).
static __inline__ void Sync(void)
{
    __asm__ volatile("sync");
}

// sync; ei: the end of an interrupt handler, which ran with interrupts disabled: the handler's
// stores complete, then interrupts are enabled again (eight handlers, game and library).
static __inline__ void SyncAndEnableInterrupts(void)
{
    __asm__ volatile("sync\n\tei");
}

// The COP0 Status register's EIE bit (16): interrupts are enabled.
#define COP0_STATUS_EIE 0x10000

// mfc0 r, $12: the COP0 Status register, read into the register of the value that keeps it
// (bit 16, EIE, says whether interrupts are enabled: the four wrappers of system_calls.cpp and
// RefreshPadFrames disable them around their call only when it is set).
static __inline__ u32 ReadCop0Status(void)
{
    u32 r;
    __asm__ volatile("mfc0 %0, $12" : "=r"(r));
    return r;
}

// ei: sets the COP0 Status register's EIE bit (16), enabling interrupts (EnableInterrupts; an
// interrupt handler's end is SyncAndEnableInterrupts).
static __inline__ void SetStatusEie(void)
{
    __asm__ volatile("ei");
}

// di: clears the COP0 Status register's EIE bit (16), disabling interrupts (DisableInterrupts).
static __inline__ void ClearStatusEie(void)
{
    __asm__ volatile("di");
}

// sync.p: the instructions before it complete before any after it issues (DisableInterrupts,
// after its di).
static __inline__ void SyncPipeline(void)
{
    __asm__ volatile("sync.p");
}

// The data cache's index operations, each between two `sync`s as the libraries issue them. index
// selects the set (address bits 6-11); `way`, a constant offset of 0 or 1, selects the way.
// cache 0x10 (index load tag): copies the selected line's tag into COP0 TagLo.
static __inline__ void LoadDataCacheTag(u32 index, s32 way)
{
    __asm__ volatile("sync\n\tcache 0x10, %1(%0)\n\tsync" : : "r"(index), "i"(way));
}

// cache 0x14 (index writeback invalidate): writes the selected line back if it is dirty and
// invalidates it.
static __inline__ void WriteBackInvalidateDataCacheIndex(u32 index, s32 way)
{
    __asm__ volatile("sync\n\tcache 0x14, %1(%0)\n\tsync" : : "r"(index), "i"(way));
}

// mfc0 r, $28: COP0 TagLo, the tag LoadDataCacheTag read (the line's physical address in bits
// 12-31).
static __inline__ u32 ReadCop0TagLo(void)
{
    u32 r;
    __asm__ volatile("mfc0 %0, $28" : "=r"(r));
    return r;
}

// mfc0 r, $9: the COP0 Count register, the processor's cycle counter (game_clock.cpp's start
// time). The same instruction as ReadCop0Status, on another register. mfc0 sign-extends the
// 32-bit register into the GPR, and the caller stores the result as a doubleword, so the value
// is a 64-bit one.
static __inline__ u64 ReadCop0Count(void)
{
    u64 r;
    __asm__ volatile("mfc0 %0, $9" : "=r"(r));
    return r;
}

// mtc0 n, $6; sync.p: sets the TLB's Wired register (COP0 $6), the number of entries a random
// replacement never overwrites, and waits for the pipeline. Only the TLB set-up SetUpTlbEntries
// uses it, once with 0 and once with the count it wrote.
static __inline__ void SetTlbWired(u32 n)
{
    __asm__ volatile("mtc0 %z0, $6\n\tsync.p" : : "dJ"(n));
}

// li $3, -0x2F; syscall: the kernel's call for the current thread's id from an interrupt
// handler (the negative number is the interrupt-context form). Its result is the thread id
// (WakeThreadOrQueueWake).
// The other of the two one-function system sequences (see SetTlbWired).
static __inline__ s32 CurrentThreadIdFromInterrupt(void)
{
    register s32 r __asm__("$2");
    __asm__ volatile("li $3, -0x2F\n\tsyscall" : "=r"(r) : : "$3");
    return r;
}

// cfc2 r, $vi29; nop: VPU-STAT, the VU status register among VU0's control registers (bit 8,
// VBS1, is set while VU1 runs a microprogram), and the nop retail puts after the read. Only the
// graphics library's WaitGsPaths reads it this way.
static __inline__ u32 ReadVpuStat(void)
{
    u32 r;
    __asm__ volatile("cfc2 %0, $vi29\n\tnop" : "=r"(r));
    return r;
}

// Resets VU1 through FBRST (VU0's control register 28): after a sync, sets FBRST's RS1 bit
// (0x200), then sync.p, waits until VPU-STAT's VBS1 bit (0x100) clears, and writes FBRST 0x404,
// both VUs' D bits (DE0, DE1). It clears its scratch register first, as retail's sequence does.
// It is one statement: its loop has none of the compiler's loop alignment, and three nops follow
// its read of VPU-STAT. Only the graphics library's ResetGsPaths does this.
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
