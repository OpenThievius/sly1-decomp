# SPDX-License-Identifier: CC0-1.0
# The clean build's kernel call stub of src/lib/tlb.cpp: its own copy of call 0x56, which writes
# one TLB entry and which only the TLB set-up of that file calls. A stub of the same shape as
# those of src/clean/lib/system_calls.s.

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

	SYSCALL_STUB func_001FA9B0, 0x56   # WriteTlbEntryForSetUp
