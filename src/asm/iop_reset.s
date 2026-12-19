# SPDX-License-Identifier: CC0-1.0
# The assembly functions of src/sdk/iop_reset.cpp (DisableInterrupts and EnableInterrupts are C
# there).

	.set noreorder
	.text

# The file's two kernel call stubs: the call number into $v1, syscall, return with the kernel's
# result in $v0 (see src/asm/system_calls.s). C cannot issue syscall.
#
# RunKernelWordSearchSyscall(finder): system call 0x83, the word search FindSystemCallTable
# installs (g_kernelWordSearchCall's number).
	.globl	RunKernelWordSearchSyscall
	.type	RunKernelWordSearchSyscall, @function
	.align	3
RunKernelWordSearchSyscall:
	li	$v1, 0x83
	syscall
	jr	$ra
	nop
	.size	RunKernelWordSearchSyscall, . - RunKernelWordSearchSyscall

# SetSystemCallHandlerForWordSearch(number, handler): system call 0x74, which sets the handler
# of a system call.
	.globl	SetSystemCallHandlerForWordSearch
	.type	SetSystemCallHandlerForWordSearch, @function
	.align	3
SetSystemCallHandlerForWordSearch:
	li	$v1, 0x74
	syscall
	jr	$ra
	nop
	.size	SetSystemCallHandlerForWordSearch, . - SetSystemCallHandlerForWordSearch
