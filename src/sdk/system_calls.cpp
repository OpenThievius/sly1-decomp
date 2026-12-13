// SPDX-License-Identifier: CC0-1.0
// The kernel library's system call stubs, their own object from 0x1F6900 to 0x1F6EE0, built whole
// (layout/us/files.tsv): 68 stubs of four instructions each (the call number into $v1, syscall,
// return), Syscall00 to SetUpTlbSyscall, and four wrappers, DisableInterruptCause to EnableDmaInterrupt,
// which call a stub between DisableInterrupts and EnableInterrupts when the status register's bit 16
// is set. The stubs are original assembly (layout/us/original_asm.tsv); the wrappers are C around
// the system helpers (include/system.h). Its .data is the library's
// identification string, which IsModuleLoaderMismatched compares with the IOP's.
#include "common.h"
#include "system.h"

// The COP0 Status register's EIE bit: interrupts are enabled (public EE documentation).
#define COP0_STATUS_EIE 0x10000

extern "C" s32 DisableInterrupts(void);
extern "C" s32 EnableInterrupts(void);
extern "C" s32 DisableInterruptCauseSyscall(s32 cause);
extern "C" s32 EnableInterruptCauseSyscall(s32 cause);
extern "C" s32 DisableDmaInterruptSyscall(s32 channel);
extern "C" s32 EnableDmaInterruptSyscall(s32 channel);

// Calls a system call with interrupts held off while it runs, if they were on (the Status
// register's EIE bit), then turns them back on; the four wrappers below are this around their call.
template <s32 (*SystemCall)(s32)>
inline s32 CallWithInterruptsHeld(s32 argument)
{
    u32 enabled = ReadCop0Status();
    enabled &= COP0_STATUS_EIE;
    if (enabled) {
        DisableInterrupts();
    }
    s32 result = SystemCall(argument);
    Sync();
    if (enabled) {
        EnableInterrupts();
    }
    return result;
}

// Disables an interrupt cause (DisableInterruptCauseSyscall) with interrupts held off.
extern "C" s32 DisableInterruptCause(s32 cause)
{
    return CallWithInterruptsHeld<DisableInterruptCauseSyscall>(cause);
}

// Enables an interrupt cause (EnableInterruptCauseSyscall, 0x14) with interrupts held off;
// InitDisplay and InitRenderFrames call it after AddInterruptHandler.
s32 EnableInterruptCause(s32 cause)
{
    return CallWithInterruptsHeld<EnableInterruptCauseSyscall>(cause);
}

// Disables a DMA channel's interrupt (DisableDmaInterruptSyscall, 0x17) with interrupts held off;
// ShutDownCommandChannel and the color conversion's set-ups call it.
s32 DisableDmaInterrupt(s32 channel)
{
    return CallWithInterruptsHeld<DisableDmaInterruptSyscall>(channel);
}

// Enables a DMA channel's interrupt (EnableDmaInterruptSyscall, 0x16) with interrupts held off;
// InitCommandChannel and the color conversion's set-ups call it.
s32 EnableDmaInterrupt(s32 channel)
{
    return CallWithInterruptsHeld<EnableDmaInterruptSyscall>(channel);
}

char g_kernelLibraryId[16] = { 'P', 's', 'I', 'I', 'l', 'i', 'b', 'k', 'e', 'r', 'n', 'l', '2', '4', '3', '0' };
