// SPDX-License-Identifier: CC0-1.0
// The EE kernel's calls, through the stubs of src/asm/system_calls.s (each loads its call number
// and enters the kernel; the kernel's result comes back as the stub's). C and C++ both include
// it.
#ifndef KERNEL_CALLS_H
#define KERNEL_CALLS_H

#include "common.h"
#include "iop_dma_transfer.h"
#include "semaphore_params.h"

struct ConfigWord;
struct ThreadParams;

#ifdef __cplusplus
extern "C" {
#endif

// Threads.
s32 MakeThread(struct ThreadParams* params);
void RunThread(s32 thread, void* arg);
s32 EndOwnThread(void);
s32 GetCurrentThreadId(void);
void SetThreadPriority(s32 thread, s32 priority);
void RotateReadyThreads(s32 operand);
void SleepCurrentThread(void);
void WakeThread(s32 thread);
s32 WakeThreadFromInterrupt(s32 thread);
void PauseThread(s32 thread);
s32 QueryThreadStatus(s32 thread, void* status);
void ScheduleAlarm(s32 id, void (*callback)(s32 id, u16 time, s32 thread), s32 context);

// Semaphores.
s32 NewSemaphore(SemaphoreParams* params);
s32 FreeSemaphore(s32 sema);
s32 AwaitSemaphore(s32 sema);
s32 TrySemaphore(s32 sema);
s32 PostSemaphore(s32 sema);
s32 PostSemaphoreFromInterrupt(s32 sema);

// Interrupts and DMA handlers.
s32 DisableInterruptCauseSyscall(s32 cause);
s32 EnableInterruptCauseSyscall(s32 cause);
s32 DisableDmaInterruptSyscall(s32 channel);
s32 EnableDmaInterruptSyscall(s32 channel);
void AddInterruptHandler(s32 cause, void (*handler)(void), s32 next);
void RemoveInterruptHandler(s32 cause, s32 id);
s32 AddDmaHandler(s32 cause, void* handler, s32 arg);
s32 AddDmaHandlerAlt(s32 channel, s32 (*handler)(s32, void*), s32 next, void* arg);
s32 RemoveDmaHandler(s32 channel, s32 id);

// Transfers to the IOP.
s32 StartIopDma(IopDmaTransfer* transfers, s32 count);
s32 StartIopDmaFromInterrupt(IopDmaTransfer* transfers, s32 count);
s32 GetIopDmaStatus(s32 transfer);
void ArmIopDmaChain(void);
s32 ArmIopDmaChainFromInterrupt(void);
void StopIopDma(char* text, void* option);
s32 ReadIopRegister(u32 reg);
u32 WriteIopRegister(u32 reg, u32 value);

// The display and the graphics synthesizer's interrupt mask.
void SetVideoModeSyscall(s32 interlace, s32 mode, s32 field);
s32 ReadGsInterruptMask(void);
s32 WriteGsInterruptMask(u64 mask);

// The machine.
void ExitProgramSyscall(s32 status);
void SyncDataCache(s32 unused);
s32 QueryMemorySize(void);
void ReadSystemConfig(struct ConfigWord* word);
void WriteSystemConfig(struct ConfigWord* word);
s32 SetUpTlbSyscall(void);
void CallDebugService(s32 request, void* arg);
s32 RunKernelWordSearchSyscall(s32* (*handler)(s32 value));
void SetSystemCallHandlerForWordSearch(s32 number, s32* (*handler)(s32 value));

#ifdef __cplusplus
}
#endif

#endif
