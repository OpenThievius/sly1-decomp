# SPDX-License-Identifier: CC0-1.0
# The clean build's kernel call stubs of src/lib/system_calls.cpp: the 68 stubs that file
# holds as original assembly (config/us/original_asm.tsv), each under its address name, with its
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

	SYSCALL_STUB func_001F6900, 0x00   # Syscall00
	SYSCALL_STUB func_001F6910, 0x02   # SetVideoModeSyscall
	SYSCALL_STUB func_001F6920, 0x04   # ExitProgramSyscall
	SYSCALL_STUB func_001F6930, 0x08   # Syscall08
	SYSCALL_STUB func_001F6940, 0x0C   # Syscall0C
	SYSCALL_STUB func_001F6950, 0x10   # AddInterruptHandler
	SYSCALL_STUB func_001F6960, 0x11   # RemoveInterruptHandler
	SYSCALL_STUB func_001F6970, 0x12   # AddDmaHandler
	SYSCALL_STUB func_001F6980, 0x12   # AddDmaHandlerAlt
	SYSCALL_STUB func_001F6990, 0x13   # RemoveDmaHandler
	SYSCALL_STUB func_001F69A0, 0x14   # EnableInterruptCauseSyscall
	SYSCALL_STUB func_001F69B0, 0x15   # DisableInterruptCauseSyscall
	SYSCALL_STUB func_001F69C0, 0x16   # EnableDmaInterruptSyscall
	SYSCALL_STUB func_001F69D0, 0x17   # DisableDmaInterruptSyscall
	SYSCALL_STUB func_001F69E0, 0xFC   # ScheduleAlarm
	SYSCALL_STUB func_001F69F0, -0x1A  # SyscallFromInterrupt1A
	SYSCALL_STUB func_001F6A00, -0xFE  # SyscallFromInterruptFE
	SYSCALL_STUB func_001F6A10, 0x20   # MakeThread
	SYSCALL_STUB func_001F6A20, 0x22   # RunThread
	SYSCALL_STUB func_001F6A30, 0x24   # EndOwnThread
	SYSCALL_STUB func_001F6A40, -0x26  # SyscallFromInterrupt26
	SYSCALL_STUB func_001F6A50, 0x29   # SetThreadPriority
	SYSCALL_STUB func_001F6A60, -0x2A  # SyscallFromInterrupt2A
	SYSCALL_STUB func_001F6A70, 0x2B   # RotateReadyThreads
	SYSCALL_STUB func_001F6A80, -0x2E  # SyscallFromInterrupt2E
	SYSCALL_STUB func_001F6A90, 0x2F   # GetCurrentThreadId
	SYSCALL_STUB func_001F6AA0, 0x30   # QueryThreadStatus
	SYSCALL_STUB func_001F6AB0, 0x32   # SleepCurrentThread
	SYSCALL_STUB func_001F6AC0, 0x33   # WakeThread
	SYSCALL_STUB func_001F6AD0, -0x34  # WakeThreadFromInterrupt
	SYSCALL_STUB func_001F6AE0, -0x36  # SyscallFromInterrupt36
	SYSCALL_STUB func_001F6AF0, 0x37   # PauseThread
	SYSCALL_STUB func_001F6B00, -0x3A  # SyscallFromInterrupt3A
	SYSCALL_STUB func_001F6B10, 0x3E   # Syscall3E
	SYSCALL_STUB func_001F6B20, 0x40   # NewSemaphore
	SYSCALL_STUB func_001F6B30, 0x41   # FreeSemaphore
	SYSCALL_STUB func_001F6B40, 0x42   # PostSemaphore
	SYSCALL_STUB func_001F6B50, -0x43  # PostSemaphoreFromInterrupt
	SYSCALL_STUB func_001F6B60, 0x44   # AwaitSemaphore
	SYSCALL_STUB func_001F6B70, 0x45   # TrySemaphore
	SYSCALL_STUB func_001F6B80, -0x46  # SyscallFromInterrupt46
	SYSCALL_STUB func_001F6B90, 0x4A   # WriteSystemConfig
	SYSCALL_STUB func_001F6BA0, 0x4B   # ReadSystemConfig
	SYSCALL_STUB func_001F6BB0, 0x4E   # Syscall4E
	SYSCALL_STUB func_001F6BC0, 0x52   # Syscall52
	SYSCALL_STUB func_001F6BD0, 0x56   # WriteTlbEntrySyscall
	SYSCALL_STUB func_001F6BE0, -0x5A  # SyscallFromInterrupt5A
	SYSCALL_STUB func_001F6BF0, 0x5D   # Syscall5D
	SYSCALL_STUB func_001F6C00, 0x5F   # Syscall5F
	SYSCALL_STUB func_001F6C10, 0x62   # Syscall62
	SYSCALL_STUB func_001F6C20, 0x64   # SyncDataCache
	SYSCALL_STUB func_001F6C30, -0x67  # SyscallFromInterrupt67
	SYSCALL_STUB func_001F6C40, 0x6B   # StopIopDma
	SYSCALL_STUB func_001F6C50, 0x6C   # Syscall6C
	SYSCALL_STUB func_001F6C60, 0x70   # ReadGsInterruptMask
	SYSCALL_STUB func_001F6C70, 0x71   # WriteGsInterruptMask
	SYSCALL_STUB func_001F6C80, 0x72   # Syscall72
	SYSCALL_STUB func_001F6C90, 0x76   # GetIopDmaStatus
	SYSCALL_STUB func_001F6CA0, 0x77   # StartIopDma
	SYSCALL_STUB func_001F6CB0, -0x77  # StartIopDmaFromInterrupt
	SYSCALL_STUB func_001F6CC0, 0x78   # ArmIopDmaChain
	SYSCALL_STUB func_001F6CD0, -0x78  # ArmIopDmaChainFromInterrupt
	SYSCALL_STUB func_001F6CE0, 0x79   # WriteIopRegister
	SYSCALL_STUB func_001F6CF0, 0x7A   # ReadIopRegister
	SYSCALL_STUB func_001F6D00, 0x7B   # Syscall7B
	SYSCALL_STUB func_001F6D10, 0x7C   # CallDebugService
	SYSCALL_STUB func_001F6D20, 0x7F   # QueryMemorySize
	SYSCALL_STUB func_001F6D30, 0x82   # SetUpTlbSyscall
