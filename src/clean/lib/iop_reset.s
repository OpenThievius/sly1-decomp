# SPDX-License-Identifier: CC0-1.0
# The clean build's original-assembly functions of src/lib/iop_reset.cpp: the interrupt switches
# DisableInterrupts and EnableInterrupts, and the file's two kernel call stubs.
#
# The switches work on the COP0 Status register ($12): bit 16, EIE, enables interrupts as a
# whole; `di` clears it and `ei` sets it (as retail's switches read it back). C cannot read
# COP0 or issue di/ei, and the whole of each switch is those instructions, so they are written
# here in assembly rather than as C around helpers.
#
# Status.EIE as an interrupt-enable mask (also include/system.h).
	.equ	STATUS_EIE, 0x10000

	.set noreorder
	.text

# s32 DisableInterrupts(void): disables interrupts and returns 1 if they were enabled, 0 if
# they already were not. Like retail, it does not trust a single `di`: it repeats di, waits for
# it with sync.p and reads Status again until EIE reads clear [inference: a di can be lost when an
# interrupt is taken at the same moment; retail's loop exists only for that]. The loop's branch
# keeps a nop in its delay slot, the safe form of a short loop on the R5900 (the short-loop
# erratum GNU binutils' -mfix-r5900 works around).
	.globl	func_001F9D60
	.type	func_001F9D60, @function
	.align	3
func_001F9D60:
	mfc0	$v1, $12
	li	$v0, STATUS_EIE
	and	$v1, $v1, $v0
	beqz	$v1, 2f			# already disabled: return 0
	move	$v0, $zero		# (delay slot) result 0 for that path
1:	di
	sync.p
	mfc0	$v1, $12
	li	$v0, STATUS_EIE
	and	$v1, $v1, $v0
	bnez	$v1, 1b			# di did not take yet: again
	nop
	li	$v0, 1			# they were enabled
2:	jr	$ra
	nop
	.size	func_001F9D60, . - func_001F9D60

# s32 EnableInterrupts(void): enables interrupts and returns 1 if they already were enabled,
# 0 if they were not (Status.EIE read just before the ei).
	.globl	func_001F9DA8
	.type	func_001F9DA8, @function
	.align	3
func_001F9DA8:
	mfc0	$v0, $12
	li	$v1, STATUS_EIE
	and	$v0, $v0, $v1
	ei
	jr	$ra
	sltu	$v0, $zero, $v0		# (delay slot) EIE was set -> 1, else 0
	.size	func_001F9DA8, . - func_001F9DA8

# The file's two kernel call stubs: the call number into $v1, syscall, return with the kernel's
# result in $v0 (see src/clean/lib/system_calls.s). C cannot issue syscall.
#
# RunKernelWordSearchSyscall(finder): system call 0x83, the word search InstallKernelWordSearch
# installs (g_kernelWordSearchCall's number).
	.globl	func_001F9E40
	.type	func_001F9E40, @function
	.align	3
func_001F9E40:
	li	$v1, 0x83
	syscall
	jr	$ra
	nop
	.size	func_001F9E40, . - func_001F9E40

# SetSystemCallHandlerForWordSearch(number, handler): system call 0x74, which sets the handler
# of a system call.
	.globl	func_001F9E90
	.type	func_001F9E90, @function
	.align	3
func_001F9E90:
	li	$v1, 0x74
	syscall
	jr	$ra
	nop
	.size	func_001F9E90, . - func_001F9E90
