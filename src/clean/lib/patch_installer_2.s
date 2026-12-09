# SPDX-License-Identifier: CC0-1.0
# The clean build's kernel call stubs of src/lib/patch_installer_2.cpp: the second kernel patch
# installer's own copies of the calls 0x74 (sets a system call's handler), 0x5A (the word copy
# the installer installs) and 0x5B (returns the handler the copied code holds for a number),
# which only that installer calls. Each is a stub of the same shape as those of
# src/clean/lib/system_calls.s.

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

	SYSCALL_STUB func_001F9EE8, 0x74   # SetSystemCallHandlerSecondPatch
	SYSCALL_STUB func_001F9EF8, 0x5A   # CopyKernelWordsSyscallSecondPatch
	SYSCALL_STUB func_001F9F40, 0x5B   # RunSyscall5BSecondPatch
