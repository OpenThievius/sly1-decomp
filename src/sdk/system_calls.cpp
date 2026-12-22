// SPDX-License-Identifier: CC0-1.0
// The kernel library's switches of the interrupt causes and the DMA channels' interrupts: the kernel's
// calls, made with interrupts off. The stubs of the calls are in src/asm/system_calls.s.
#include "common.h"
#include "system.h"
#include "kernel_calls.h"
#include "functions/iop_reset.h"

// Makes a system call with interrupts off, and turns them on again if they were.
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

// Turns an interrupt cause (INTC_CAUSE_) off.
extern "C" s32 DisableInterruptCause(s32 cause)
{
    return CallWithInterruptsHeld<DisableInterruptCauseSyscall>(cause);
}

// Turns an interrupt cause on.
s32 EnableInterruptCause(s32 cause)
{
    return CallWithInterruptsHeld<EnableInterruptCauseSyscall>(cause);
}

// Turns a DMA channel's interrupt off.
s32 DisableDmaInterrupt(s32 channel)
{
    return CallWithInterruptsHeld<DisableDmaInterruptSyscall>(channel);
}

// Turns a DMA channel's interrupt on.
s32 EnableDmaInterrupt(s32 channel)
{
    return CallWithInterruptsHeld<EnableDmaInterruptSyscall>(channel);
}

// The library's name and version, 16 characters without a terminator (KERNEL_LIBRARY_VERSION_OFFSET).
char g_kernelLibraryId[] = { 'P', 's', 'I', 'I', 'l', 'i', 'b', 'k', 'e', 'r', 'n', 'l', '2', '4', '3', '0' };
