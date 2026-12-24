# SPDX-License-Identifier: CC0-1.0
# The kernel patch src/sdk/alarm_patch.cpp installs, which replaces the kernel's alarms, and that
# file's kernel call stubs.
#
# The patch is code the installer copies into the kernel's memory, so it is data of the program:
# g_alarmPatchCode, ALARM_PATCH_CODE_SIZE bytes for ALARM_PATCH_CODE_ADDRESS, and
# g_alarmHandlerCallerCode, ALARM_HANDLER_CALLER_SIZE bytes for ALARM_HANDLER_CALLER_ADDRESS (all
# as alarm_patch.cpp has them). It runs there, not where it is linked: its branches are relative,
# and its table holds the kernel's addresses. Assembly is needed: C has no form for COP0's
# registers, ei and eret, and the compiler cannot place code for an address it is copied to.
#
# An alarm calls a function of the program once a number of ticks (horizontal blanks) of timer 3
# has gone by. Up to 64 are set at once. Each has a number, 0 to 63, and a slot of its number:
# when it is due, when it was set, the function, its argument and the program's $gp. The order
# they are due in is a list of their numbers, a byte each. Timer 3 counts to 0xFFFF and starts
# again, and interrupts when it is at its compare value, which is kept at the time the first alarm
# of the list is due. The time of an alarm behind the counter's is taken to be past the next start
# again.
#
# The kernel calls the handlers in kernel mode with interrupts off, with the call's arguments in
# $4-$6, and takes $2 back. They change no register a function has to keep.
#
# A loop is at least seven instructions long, with nops where it has less to do: the EE may leave
# a shorter one too early.

	.set noreorder
	.set noat

	.equ ALARM_PATCH_CODE_ADDRESS, 0x80076000
	.equ ALARM_PATCH_CODE_SIZE, 1856
	.equ ALARM_HANDLER_CALLER_ADDRESS, 0x82000
	.equ ALARM_HANDLER_CALLER_SIZE, 40
	.equ ALARM_HANDLER_STACK, 0x81FC0	# below the caller

	.equ CALL_SCHEDULE, 0xFC		# up to 0xFF: schedule and cancel, then both for interrupts
	.equ CALL_TIMER3_INTERRUPT, 0x12C
	.equ CALL_END_ALARM_HANDLER, 8
	.equ NOT_DONE, -1			# what a call that refuses returns

	.equ TIMER3, 0xB0001800			# timer 3's registers, uncached
	.equ TIMER_COUNT, 0x00
	.equ TIMER_MODE, 0x10
	.equ TIMER_COMPARE, 0x20
	.equ MODE_COUNTING, 0x83		# counts horizontal blanks
	.equ MODE_COMPARE_INTERRUPT, 0x100	# interrupts at the compare value
	.equ MODE_CLEAR_REACHED, 0x400		# written as 1, clears "the compare value was reached"
	.equ INTERRUPT_STATUS, 0xB000F000	# the interrupts that wait for the CPU
	.equ INTERRUPT_TIMER3, 1 << 12

	.equ STATUS_EXCEPTION, 0x02		# COP0 Status: EXL
	.equ STATUS_USER_MODE, 0x10		# and KSU
	.equ STATUS_RETURN_MASK, 0x1B		# IE, EXL and KSU

# What the patch keeps, near its start: $9 has its address in every handler.
	.equ STATE_OFFSET, 24
	.equ STATE, ALARM_PATCH_CODE_ADDRESS + STATE_OFFSET
	.equ USED, 0				# the numbers in use, a bit each
	.equ COUNT, 8				# how many alarms are set
	.equ KERNEL_SP, 12			# the kernel's $sp while an alarm's function runs
	.equ ORDER, 16				# the alarms' numbers, a byte each, the first due first
	.equ STATE_SIZE, 16 + 64

# A slot. The slots come right after the patch, and need not be cleared.
	.equ SLOT_SHIFT, 4
	.equ SLOTS, ALARM_PATCH_CODE_SIZE - STATE_OFFSET	# from STATE
	.equ SLOT_DUE, SLOTS + 0		# from STATE plus the slot's offset
	.equ SLOT_SET, SLOTS + 2
	.equ SLOT_FUNCTION, SLOTS + 4
	.equ SLOT_ARGUMENT, SLOTS + 8
	.equ SLOT_GP, SLOTS + 12

	.data
	.align 4
	.globl g_alarmPatchCode
	.type g_alarmPatchCode, @object
g_alarmPatchCode:
	b	find_handler
	 nop

# The kernel's address of a routine of the patch.
	.macro HANDLER routine
	.word	ALARM_PATCH_CODE_ADDRESS + (\routine - g_alarmPatchCode)
	.endm
handlers:
	HANDLER schedule
	HANDLER cancel
	HANDLER timer3_interrupt
	HANDLER end_alarm_handler
	.equ HANDLERS, ALARM_PATCH_CODE_ADDRESS + (handlers - g_alarmPatchCode)

	.org	g_alarmPatchCode + STATE_OFFSET
	.space	STATE_SIZE

	.macro LOAD_BASES			# $9 the state, $11 timer 3
	lui	$9, %hi(STATE)
	addiu	$9, $9, %lo(STATE)
	lui	$11, %hi(TIMER3)
	addiu	$11, $11, %lo(TIMER3)
	.endm

	.macro LOAD_DUE to, place		# when the alarm at a place of the order is due
	lbu	\to, 0(\place)
	sll	\to, \to, SLOT_SHIFT
	addu	\to, \to, $9
	lhu	\to, SLOT_DUE(\to)
	.endm

# The handler of call 0x5B (SYSCALL_FIND_PATCHED_HANDLER), at the patch's start: returns the
# handler of the call of a number, 0 for a number the patch has none for.
#   $4 the number
find_handler:
	addiu	$3, $4, -CALL_SCHEDULE
	sltiu	$2, $3, 4
	bnez	$2, 1f
	 andi	$3, $3, 1			# the odd ones cancel
	xori	$2, $4, CALL_TIMER3_INTERRUPT
	beqz	$2, 1f
	 li	$3, 2
	xori	$2, $4, CALL_END_ALARM_HANDLER
	bnez	$2, 2f
	 li	$3, 3
1:	sll	$3, $3, 2
	lui	$2, %hi(HANDLERS)
	addu	$2, $2, $3
	jr	$31
	 lw	$2, %lo(HANDLERS)($2)
2:	jr	$31
	 move	$2, $0

# Calls 0xFC and 0xFE: sets an alarm and returns its number, or refuses when 64 are set. It goes
# after those due at the same time.
#   $4 the ticks (the low 16 bits), $5 the function, $6 its argument
schedule:
	LOAD_BASES
	ld	$3, USED($9)
	nor	$3, $3, $0
	beqz	$3, refuse
	 move	$2, $0
1:	andi	$7, $3, 1			# $2: the lowest number not in use
	bnez	$7, 2f
	 dsrl	$3, $3, 1
	addiu	$2, $2, 1
	nop
	b	1b
	 nop

2:	lw	$7, TIMER_COUNT($11)
	andi	$4, $4, 0xFFFF
	addu	$8, $4, $7			# due, not wrapped
	lw	$12, COUNT($9)
	addiu	$10, $9, ORDER
	addu	$12, $12, $10			# the order's end
3:	beq	$10, $12, 5f			# $10: the place of the first due after it
	 nop
	LOAD_DUE $3, $10
	slt	$4, $3, $7			# behind the counter: past its next start
	sll	$4, $4, 16
	or	$3, $3, $4
	slt	$3, $8, $3
	beqzl	$3, 3b
	 addiu	$10, $10, 1

4:	lbu	$3, -1($12)			# those from there on go up a place
	sb	$3, 0($12)
	addiu	$12, $12, -1
	nop
	nop
	bne	$12, $10, 4b
	 nop
5:	sb	$2, 0($10)
	lw	$3, COUNT($9)
	addiu	$3, $3, 1
	sw	$3, COUNT($9)
	li	$3, 1
	dsllv	$3, $3, $2
	ld	$4, USED($9)
	or	$4, $4, $3
	sd	$4, USED($9)
	sll	$3, $2, SLOT_SHIFT
	addu	$3, $3, $9
	sh	$8, SLOT_DUE($3)
	sh	$7, SLOT_SET($3)
	sw	$5, SLOT_FUNCTION($3)
	sw	$6, SLOT_ARGUMENT($3)
	sw	$28, SLOT_GP($3)

# Has timer 3 interrupt when the first alarm of the order is due, or, from arm, at the time in $3.
# Changes $3 and $24 alone.
arm_first:
	addiu	$3, $9, ORDER
	LOAD_DUE $3, $3
arm:
	sw	$3, TIMER_COMPARE($11)
	sync					# the time before the interrupt at it
	li	$24, MODE_COUNTING | MODE_COMPARE_INTERRUPT | MODE_CLEAR_REACHED
	sw	$24, TIMER_MODE($11)
	sync
	jr	$31
	 nop

refuse:
	jr	$31
	 li	$2, NOT_DONE

# Calls 0xFD and 0xFF: takes an alarm away and returns the ticks since it was set. Refuses a
# number not in use, and an alarm that is due already: the interrupt that runs it is waiting.
#   $4 the number
cancel:
	sltiu	$2, $4, 64
	beqz	$2, refuse
	 nop
	LOAD_BASES
	ld	$3, USED($9)
	dsrlv	$2, $3, $4
	andi	$2, $2, 1
	beqz	$2, refuse
	 sll	$6, $4, SLOT_SHIFT
	addu	$6, $6, $9
	lhu	$5, SLOT_DUE($6)
	lw	$2, TIMER_COMPARE($11)
	bne	$2, $5, 1f
	 lui	$2, %hi(INTERRUPT_STATUS)
	lw	$2, %lo(INTERRUPT_STATUS)($2)
	andi	$2, $2, INTERRUPT_TIMER3
	bnez	$2, refuse
	 nop

1:	li	$2, 1
	dsllv	$2, $2, $4
	xor	$3, $3, $2
	sd	$3, USED($9)
	lhu	$6, SLOT_SET($6)
	lw	$2, TIMER_COUNT($11)
	slt	$5, $2, $6			# the counter has started again
	sll	$5, $5, 16
	or	$2, $2, $5
	subu	$2, $2, $6

	addiu	$8, $9, ORDER
	move	$5, $8
2:	lbu	$7, 0($5)			# $5: its place in the order
	nop
	nop
	nop
	nop
	bnel	$7, $4, 2b
	 addiu	$5, $5, 1
	xor	$10, $5, $8			# 0 for the first
	lw	$6, COUNT($9)
	addiu	$6, $6, -1
	sw	$6, COUNT($9)
	addu	$8, $8, $6
3:	beq	$5, $8, 4f			# those after it go down a place
	 nop
	lbu	$7, 1($5)
	sb	$7, 0($5)
	addiu	$5, $5, 1
	b	3b
	 nop
4:	bnez	$10, 5f
	 nop
	bnez	$6, arm_first
	 li	$3, MODE_COUNTING | MODE_CLEAR_REACHED
	sw	$3, TIMER_MODE($11)		# none is left to interrupt for
5:	sync
	jr	$31
	 nop

# The handler of timer 3's interrupt: runs the function of each alarm due at the time of the
# first, in their order. An alarm that one of them sets for that time runs too.
# The stack: 0 $ra, 8 $gp, 16 the time.
timer3_interrupt:
	addiu	$29, $29, -32
	sd	$31, 0($29)
	sd	$28, 8($29)
	LOAD_BASES
	lw	$4, COUNT($9)
	beqz	$4, none_left
	 addiu	$5, $9, ORDER
	addu	$4, $4, $5
	LOAD_DUE $6, $5
1:	addiu	$5, $5, 1			# the next time is set before any function runs
	beq	$5, $4, run_first
	 nop
	LOAD_DUE $3, $5
	beq	$3, $6, 1b
	 nop
	bal	arm
	 nop

# Takes the first alarm out and runs its function, in user mode and on a stack of its own, through
# g_alarmHandlerCallerCode: function(number, time, argument), with the $gp of who set it. Its
# number is free again by then.
run_first:
	addiu	$5, $9, ORDER
	lbu	$4, 0($5)
	lw	$2, COUNT($9)
	addiu	$2, $2, -1
	sw	$2, COUNT($9)
	addu	$6, $5, $2
1:	beq	$5, $6, 2f
	 nop
	lbu	$7, 1($5)
	sb	$7, 0($5)
	addiu	$5, $5, 1
	b	1b
	 nop
2:	li	$2, 1
	dsllv	$2, $2, $4
	ld	$3, USED($9)
	xor	$3, $3, $2
	sd	$3, USED($9)
	sll	$8, $4, SLOT_SHIFT
	addu	$8, $8, $9
	lhu	$5, SLOT_DUE($8)
	lw	$3, SLOT_FUNCTION($8)
	lw	$6, SLOT_ARGUMENT($8)
	lw	$28, SLOT_GP($8)
	sd	$5, 16($29)
	sw	$29, KERNEL_SP($9)
	mfc0	$2, $12				# Status: eret goes to user mode
	ori	$2, $2, STATUS_USER_MODE | STATUS_EXCEPTION
	mtc0	$2, $12
	sync.p
	lui	$2, %hi(ALARM_HANDLER_CALLER_ADDRESS)
	addiu	$2, $2, %lo(ALARM_HANDLER_CALLER_ADDRESS)
	mtc0	$2, $14				# EPC: where it goes
	sync.p
	eret
	nop

# Call -8, which g_alarmHandlerCallerCode makes once the function returns: goes on with
# timer3_interrupt, in kernel mode and on its stack. The function has kept the registers a
# function keeps.
end_alarm_handler:
	mfc0	$2, $12
	li	$3, ~STATUS_RETURN_MASK
	and	$2, $2, $3
	mtc0	$2, $12
	sync.p
	LOAD_BASES
	lw	$29, KERNEL_SP($9)
	ld	$28, 8($29)
	lw	$2, COUNT($9)
	beqz	$2, none_left
	 addiu	$5, $9, ORDER
	LOAD_DUE $3, $5
	ld	$6, 16($29)
	beq	$3, $6, run_first
	 nop
	bal	arm
	 nop
	b	1f
	 nop
none_left:
	li	$3, MODE_COUNTING | MODE_CLEAR_REACHED
	sw	$3, TIMER_MODE($11)
	sync
1:	ei
	ld	$31, 0($29)
	jr	$31
	 addiu	$29, $29, 32

	.org	g_alarmPatchCode + ALARM_PATCH_CODE_SIZE
	.size g_alarmPatchCode, . - g_alarmPatchCode

# Runs an alarm's function in user mode, for which it is outside the kernel's memory. Sets a stack
# up, calls the function in $3, which has its arguments already, and goes back to the kernel with
# call -8 (end_alarm_handler), which does not return here.
	.align 3
	.globl g_alarmHandlerCallerCode
	.type g_alarmHandlerCallerCode, @object
g_alarmHandlerCallerCode:
	lui	$29, ALARM_HANDLER_STACK >> 16
	ori	$29, $29, ALARM_HANDLER_STACK & 0xFFFF
	jalr	$3
	 nop
	li	$3, -CALL_END_ALARM_HANDLER
	syscall
	.org	g_alarmHandlerCallerCode + ALARM_HANDLER_CALLER_SIZE
	.size g_alarmHandlerCallerCode, . - g_alarmHandlerCallerCode

# The installer's own copies of three kernel calls: 0x5A (the word copy the installer installs),
# 0x5B (find_handler above, once installed) and 0x74 (sets a system call's handler). Each is a
# stub of the same shape as those of src/asm/system_calls.s.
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

	SYSCALL_STUB SetSystemCallHandlerForAlarmPatch, 0x74
	SYSCALL_STUB CopyIntoKernelForAlarmPatch, 0x5A
	SYSCALL_STUB FindHandlerForAlarmPatch, 0x5B
