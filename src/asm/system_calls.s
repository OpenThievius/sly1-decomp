# SPDX-License-Identifier: CC0-1.0
# The build's kernel call stubs of src/sdk/system_calls.cpp: the 68 stubs that file
# holds as original assembly (layout/us/original_asm.tsv), each under its address name, with its
# readable name (include/names.h) and call number beside it. The four C wrappers of that file
# (DisableInterruptCause and the like) stay in its own unit.

	.set noreorder
	.text

# One kernel call: the call number goes into $v1 and `syscall` enters the kernel, which takes
# the arguments from $4-$11 ($a0-$a7 in the EABI's names), runs the call and leaves its result
# in $v0. The stub itself changes nothing else and returns to its caller. Assembly is needed: C
# cannot issue `syscall` or choose the register the kernel reads the number from. A negative
# number is the form of a call meant for an interrupt handler (the kernel's own convention).
	.macro SYSCALL_STUB name, number
	.globl \name
	.type \name, @function
	.align 3
\name:
	li	$v1, \number
	syscall
	jr	$ra
	nop
	.size \name, . - \name
	.endm

	SYSCALL_STUB Syscall00, 0x00
	SYSCALL_STUB SetVideoModeSyscall, 0x02
	SYSCALL_STUB ExitProgramSyscall, 0x04
	SYSCALL_STUB Syscall08, 0x08
	SYSCALL_STUB Syscall0C, 0x0C
	SYSCALL_STUB AddInterruptHandler, 0x10
	SYSCALL_STUB RemoveInterruptHandler, 0x11
	SYSCALL_STUB AddDmaHandler, 0x12
	SYSCALL_STUB AddDmaHandlerAlt, 0x12
	SYSCALL_STUB RemoveDmaHandler, 0x13
	SYSCALL_STUB EnableInterruptCauseSyscall, 0x14
	SYSCALL_STUB DisableInterruptCauseSyscall, 0x15
	SYSCALL_STUB EnableDmaInterruptSyscall, 0x16
	SYSCALL_STUB DisableDmaInterruptSyscall, 0x17
	SYSCALL_STUB ScheduleAlarm, 0xFC
	SYSCALL_STUB SyscallFromInterrupt1A, -0x1A
	SYSCALL_STUB SyscallFromInterruptFE, -0xFE
	SYSCALL_STUB MakeThread, 0x20
	SYSCALL_STUB RunThread, 0x22
	SYSCALL_STUB EndOwnThread, 0x24
	SYSCALL_STUB SyscallFromInterrupt26, -0x26
	SYSCALL_STUB SetThreadPriority, 0x29
	SYSCALL_STUB SyscallFromInterrupt2A, -0x2A
	SYSCALL_STUB RotateReadyThreads, 0x2B
	SYSCALL_STUB SyscallFromInterrupt2E, -0x2E
	SYSCALL_STUB GetCurrentThreadId, 0x2F
	SYSCALL_STUB QueryThreadStatus, 0x30
	SYSCALL_STUB SleepCurrentThread, 0x32
	SYSCALL_STUB WakeThread, 0x33
	SYSCALL_STUB WakeThreadFromInterrupt, -0x34
	SYSCALL_STUB SyscallFromInterrupt36, -0x36
	SYSCALL_STUB PauseThread, 0x37
	SYSCALL_STUB SyscallFromInterrupt3A, -0x3A
	SYSCALL_STUB Syscall3E, 0x3E
	SYSCALL_STUB NewSemaphore, 0x40
	SYSCALL_STUB FreeSemaphore, 0x41
	SYSCALL_STUB PostSemaphore, 0x42
	SYSCALL_STUB PostSemaphoreFromInterrupt, -0x43
	SYSCALL_STUB AwaitSemaphore, 0x44
	SYSCALL_STUB TrySemaphore, 0x45
	SYSCALL_STUB SyscallFromInterrupt46, -0x46
	SYSCALL_STUB WriteSystemConfig, 0x4A
	SYSCALL_STUB ReadSystemConfig, 0x4B
	SYSCALL_STUB Syscall4E, 0x4E
	SYSCALL_STUB Syscall52, 0x52
	SYSCALL_STUB WriteTlbEntrySyscall, 0x56
	SYSCALL_STUB SyscallFromInterrupt5A, -0x5A
	SYSCALL_STUB Syscall5D, 0x5D
	SYSCALL_STUB Syscall5F, 0x5F
	SYSCALL_STUB Syscall62, 0x62
	SYSCALL_STUB SyncDataCache, 0x64
	SYSCALL_STUB SyscallFromInterrupt67, -0x67
	SYSCALL_STUB StopIopDma, 0x6B
	SYSCALL_STUB Syscall6C, 0x6C
	SYSCALL_STUB ReadGsInterruptMask, 0x70
	SYSCALL_STUB WriteGsInterruptMask, 0x71
	SYSCALL_STUB Syscall72, 0x72
	SYSCALL_STUB GetIopDmaStatus, 0x76
	SYSCALL_STUB StartIopDma, 0x77
	SYSCALL_STUB StartIopDmaFromInterrupt, -0x77
	SYSCALL_STUB ArmIopDmaChain, 0x78
	SYSCALL_STUB ArmIopDmaChainFromInterrupt, -0x78
	SYSCALL_STUB WriteIopRegister, 0x79
	SYSCALL_STUB ReadIopRegister, 0x7A
	SYSCALL_STUB Syscall7B, 0x7B
	SYSCALL_STUB CallDebugService, 0x7C
	SYSCALL_STUB QueryMemorySize, 0x7F
	SYSCALL_STUB SetUpTlbSyscall, 0x82
