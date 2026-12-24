# SPDX-License-Identifier: CC0-1.0
# The kernel patch src/sdk/tlb_patch.cpp installs, which adds the system calls on the TLB, and
# that file's kernel call stubs.
#
# The patch is code the installer copies into the kernel's memory, so it is data of the program:
# g_tlbPatchCode, TLB_PATCH_CODE_SIZE bytes for TLB_PATCH_CODE_ADDRESS (both as tlb_patch.cpp has
# them). It runs there, not where it is linked: its branches are relative, and its table holds the
# kernel's addresses. Assembly is needed: C has no form for the TLB's instructions and COP0's
# registers.
#
# Each routine is a system call's handler. The kernel calls it in kernel mode with the call's
# arguments in $4-$8 and gives $2 back. They change no register but $2 to $7 and COP0's, and use no
# stack. After a write of a COP0 register, and after a TLB instruction, sync.p waits for it to
# take effect before what depends on it.
#
# COP0's registers for the TLB: Index ($0) is the entry the instructions work on (negative after
# a tlbp that finds none); EntryLo0 ($2) and EntryLo1 ($3) are the even and the odd page,
# PageMask ($5) their size and EntryHi ($10) their address; Wired ($6) is how many entries, from
# the first, tlbwr never replaces.

	.set noreorder
	.set noat

	.equ TLB_PATCH_CODE_ADDRESS, 0x80075000
	.equ TLB_PATCH_CODE_SIZE, 808
	.equ FIRST_CALL, 0x55			# the calls are 0x55 to 0x59, in the table's order
	.equ TLB_ENTRY_COUNT, 48
	.equ NOT_DONE, -1			# what a call that refuses, or finds nothing, returns

	.equ PAGE_SIZE, 0x1000
	.equ LOWEST_PAGE, 0x100000		# below it the memory is the kernel's
	.equ AFTER_SCRATCHPAD, 0x70004000	# the address right after the scratchpad
	.equ CACHED_PAGE, 0x1F			# an EntryLo's low bits: cached, writable, valid, global
	.equ UNMAPPED_BASE, 0xE000E000		# where an emptied entry maps nothing: 8 KB an index

	.data
	.align 4
	.globl g_tlbPatchCode
	.type g_tlbPatchCode, @object
g_tlbPatchCode:
	b	find_handler
	nop

# The kernel's address of a routine of the patch.
	.macro HANDLER routine
	.word	TLB_PATCH_CODE_ADDRESS + (\routine - g_tlbPatchCode)
	.endm
handlers:
	HANDLER write_random
	HANDLER write_indexed
	HANDLER read_entry
	HANDLER probe
	HANDLER extend_scratchpad
handlers_end:
	.equ HANDLERS, TLB_PATCH_CODE_ADDRESS + (handlers - g_tlbPatchCode)
	.equ CALL_COUNT, (handlers_end - handlers) / 4

# The handler of call 0x5B (SYSCALL_FIND_PATCHED_HANDLER), at the patch's start: returns the
# handler of the call of a number, 0 for a number the patch has none for.
#   $4 the number
find_handler:
	addiu	$3, $4, -FIRST_CALL
	sltiu	$2, $3, CALL_COUNT
	beqz	$2, 1f
	 sll	$3, $3, 2
	lui	$2, %hi(HANDLERS)
	addu	$2, $2, $3
	lw	$2, %lo(HANDLERS)($2)
1:	jr	$31
	 nop

# Call 0x55: writes an entry at a random index past the wired ones, and returns the index it has.
# The entry has to be for a program's memory: an address from 0 (cached), 0x20000000 (uncached),
# 0x30000000 (uncached accelerated) or 0x40000000, each up to the next 0x10000000.
#   $4 PageMask, $5 EntryHi, $6 EntryLo0, $7 EntryLo1
write_random:
	srl	$3, $5, 28
	li	$2, 1 << 0 | 1 << 2 | 1 << 3 | 1 << 4
	srlv	$2, $2, $3			# the address's top digit picks its bit
	andi	$2, $2, 1
	beqz	$2, refuse
	 nop
	mtc0	$4, $5
	mtc0	$5, $10
	mtc0	$6, $2
	mtc0	$7, $3
	sync.p
	tlbwr
	sync.p
	tlbp
	sync.p
	jr	$31
	 mfc0	$2, $0

# Call 0x56: writes the entry at an index, and returns the index.
#   $4 the index, $5 PageMask, $6 EntryHi, $7 EntryLo0, $8 EntryLo1
write_indexed:
	sltiu	$2, $4, TLB_ENTRY_COUNT
	beqz	$2, refuse
	 nop
	mtc0	$4, $0
	mtc0	$5, $5
	mtc0	$6, $10
	mtc0	$7, $2
	mtc0	$8, $3
	sync.p
	tlbwi
	sync.p
	jr	$31
	 move	$2, $4

# Call 0x57: reads the entry at an index, and returns the index.
#   $4 the index; where to store: $5 PageMask, $6 EntryHi, $7 EntryLo0, $8 EntryLo1
read_entry:
	sltiu	$2, $4, TLB_ENTRY_COUNT
	beqz	$2, refuse
	 nop
	mtc0	$4, $0
	sync.p
	tlbr
	sync.p
	mfc0	$2, $5
	sw	$2, 0($5)
	mfc0	$2, $10
	sw	$2, 0($6)
	mfc0	$2, $2
	sw	$2, 0($7)
	mfc0	$2, $3
	sw	$2, 0($8)
	jr	$31
	 move	$2, $4

# Call 0x58: finds the entry that maps an address, reads it, and returns its index.
#   $4 EntryHi; where to store: $5 PageMask, $6 EntryLo0, $7 EntryLo1
probe:
	mtc0	$4, $10
	sync.p
	tlbp
	sync.p
	mfc0	$3, $0
	bltz	$3, refuse
	 nop
	tlbr
	sync.p
	mfc0	$2, $5
	sw	$2, 0($5)
	mfc0	$2, $2
	sw	$2, 0($6)
	mfc0	$2, $3
	sw	$2, 0($7)
	jr	$31
	 move	$2, $3

# What a routine that does nothing returns.
refuse:
	jr	$31
	 li	$2, NOT_DONE

# Call 0x59: maps the two pages of memory from a physical address right after the scratchpad, in a
# wired entry, and returns its index. Address 0 takes the mapping away, and returns 0. An address
# that is not a page's, or is in the kernel's memory, is refused.
#   $4 the physical address
extend_scratchpad:
	andi	$2, $4, PAGE_SIZE - 1
	bnez	$2, refuse
	 lui	$3, LOWEST_PAGE >> 16
	sltu	$2, $4, $3
	beqz	$2, 1f
	 lui	$6, AFTER_SCRATCHPAD >> 16
	bnez	$4, refuse
	 nop
1:	ori	$6, $6, AFTER_SCRATCHPAD & 0xFFFF
	mtc0	$6, $10
	sync.p
	tlbp
	sync.p
	mfc0	$5, $0				# $5: the mapping's index, negative without one
	mfc0	$7, $6				# $7: how many entries are wired
	beqz	$4, take_away
	 nop
	bgez	$5, map				# mapped already: the same entry takes the new pages
	 nop
	move	$5, $7				# else the first entry that is not wired, wired now
	addiu	$7, $7, 1
	mtc0	$7, $6
	sync.p
map:
	addiu	$3, $4, PAGE_SIZE
	srl	$2, $4, 6			# EntryLo has the physical page from bit 6 up
	srl	$3, $3, 6
	ori	$2, $2, CACHED_PAGE
	ori	$3, $3, CACHED_PAGE
write_page_pair:				# $5 index, $6 EntryHi, $2 EntryLo0, $3 EntryLo1
	mtc0	$5, $0
	mtc0	$0, $5
	mtc0	$6, $10
	mtc0	$2, $2
	mtc0	$3, $3
	sync.p
	tlbwi
	sync.p
	move	$2, $5
	jr	$31
	 movz	$2, $0, $4			# 0 for a mapping taken away

take_away:
	bltz	$5, 1f				# nothing to take away
	 addiu	$7, $7, -1
	mtc0	$7, $6
	sll	$6, $5, 13
	lui	$2, UNMAPPED_BASE >> 16
	ori	$2, $2, UNMAPPED_BASE & 0xFFFF
	addu	$6, $6, $2
	move	$2, $0
	b	write_page_pair
	 move	$3, $0
1:	jr	$31
	 move	$2, $0

	.org	g_tlbPatchCode + TLB_PATCH_CODE_SIZE
	.size g_tlbPatchCode, . - g_tlbPatchCode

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

	SYSCALL_STUB CopyIntoKernelForTlbPatch, 0x5A
	SYSCALL_STUB FindHandlerForTlbPatch, 0x5B
	SYSCALL_STUB SetSystemCallHandlerForTlbPatch, 0x74
