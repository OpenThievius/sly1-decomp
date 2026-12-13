// SPDX-License-Identifier: CC0-1.0
// The build's original-assembly function of src/sdk/global_constructors.cpp:
// ResumeFromSavedContext (ResumeFromSavedContext), and RunConstructorList, the second entry retail's
// assembly holds, which RunConstructorsOnce calls to run the constructor list.
//
// RunConstructorList is ordinary code and is written in C below. ResumeFromSavedContext returns from
// the kernel into a saved register context with eret; it writes COP0 registers, the 128-bit
// general registers and the R5900's special registers (HI1, LO1, SA), none of which C can
// express, so its code is a file-scope assembly block, generated from the C layout of the
// saved context below. Written for this project from what retail's function does.
#include "common.h"

extern void* g_constructorList[];

// Calls the program's global constructors, from the last to the first. g_constructorList[0] is
// their count, or -1 when the list instead ends with a null entry; the constructors are
// g_constructorList[1] to g_constructorList[count]. The count is compared with zero only, as
// retail does (a negative count other than -1 never occurs: the list is the linker's).
extern "C" void RunConstructorList(void)
{
    s32 count = (s32)g_constructorList[0];
    if (count == -1) {
        count = 0;
        while (g_constructorList[count + 1] != NULL)
            count++;
    }
    while (count != 0) {
        ((void (*)(void))g_constructorList[count])();
        count--;
    }
}

// ResumeFromSavedContext.
//
// The saved context, in a layout of our own: nothing outside this file reads or writes it (no
// code of retail's executable stores to retail's frame, so it holds zeros, and so does this one;
// its writer would be outside the program [inference]). The resume address and the special
// registers come first, then one quadword per general register, slot n holding register n as
// `sq` stores it (slots 0, 26 and 27, for $zero, $k0 and $k1, are not read).
typedef unsigned int u128 __attribute__((mode(TI)));

struct SavedContext {
    u32 resumeAddress;  // EPC: where eret resumes
    u32 unused[3];
    u64 lo;
    u64 lo1;
    u64 hi;
    u64 hi1;
    u64 shiftAmount;    // SA
    u64 unused2;
    u128 gpr[32];
};

// The offsets the assembly below uses, checked against the structure (an array of size -1 does
// not compile).
#define CONTEXT_RESUME_ADDRESS 0x00
#define CONTEXT_LO 0x10
#define CONTEXT_LO1 0x18
#define CONTEXT_HI 0x20
#define CONTEXT_HI1 0x28
#define CONTEXT_SHIFT_AMOUNT 0x30
#define CONTEXT_GPR 0x40
#define CHECK_OFFSET(field, offset) \
    typedef char check_##offset[offsetof(SavedContext, field) == offset ? 1 : -1];
CHECK_OFFSET(resumeAddress, CONTEXT_RESUME_ADDRESS)
CHECK_OFFSET(lo, CONTEXT_LO)
CHECK_OFFSET(lo1, CONTEXT_LO1)
CHECK_OFFSET(hi, CONTEXT_HI)
CHECK_OFFSET(hi1, CONTEXT_HI1)
CHECK_OFFSET(shiftAmount, CONTEXT_SHIFT_AMOUNT)
CHECK_OFFSET(gpr, CONTEXT_GPR)

static SavedContext s_savedContext;

// COP0 Status ($12) bits the restore changes: IE (interrupts enabled), EXL (exception level)
// and KSU (bits 3-4, the mode: 0 kernel, 2 user).
#define STATUS_IE 0x01
#define STATUS_EXL 0x02
#define STATUS_KSU 0x18
#define STATUS_KSU_USER 0x10

#define STRINGIFY_(x) #x
#define STRINGIFY(x) STRINGIFY_(x)

// The general registers the restore loads: all but $zero, $k0 and $k1, which are the kernel's
// and serve it as scratch ($k0 the context's address and Status, $k1 every other value). As
// neither is restored, the registers' order is free; this loads them by number.
#define RESTORED_GPRS(X) \
    X(1) X(2) X(3) X(4) X(5) X(6) X(7) X(8) X(9) X(10) X(11) X(12) X(13) X(14) X(15) X(16) \
    X(17) X(18) X(19) X(20) X(21) X(22) X(23) X(24) X(25) X(28) X(29) X(30) X(31)
#define RESTORE_GPR(n) "\tlq $" #n ", " STRINGIFY(CONTEXT_GPR) " + 16 * " #n "($26)\n"
// A special register from its doubleword, through $k1: `move` is mthi, mthi1, mtlo, mtlo1 or
// mtsa.
#define RESTORE_SPECIAL(move, offset) "\tld $27, " STRINGIFY(offset) "($26)\n\t" #move " $27\n"

// Offset 0, the entry: calls the function whose address is the word at address 0, on a stack
// whose top is 0x1000, and when it returns issues system call -0x54. Nothing in the program
// calls the entry; it is kept because the restore must sit at offset 0x40 (see below) and
// because it is the restore's caller: whether system call -0x54 reaches the restore as its
// handler or returns, it runs the restore (it falls through the zeros, nops, before it), as
// retail's does.
//
// Offset 0x40, the restore: the handler of system call 0x54 (InstallThirdKernelPatch installs
// ResumeFromSavedContext + 0x40, src/sdk/patch_installer_3.cpp), so it must stay exactly at
// that offset. Running in kernel mode, it
//   1. clears Status's IE, EXL and KSU: interrupts off and kernel mode while it restores. This
//      comes first, as the hardware requires: an exception taken later would overwrite EPC
//      and the registers being restored. (Why EXL is cleared too, rather than left set, retail
//      does not show; it is kept.)
//   2. loads the general registers;
//   3. loads LO, LO1, HI, HI1 and SA (any order works; none depends on another);
//   4. sets EPC (COP0 $14) to the resume address: after step 1, so that no exception can
//      overwrite it, and before eret, which reads it;
//   5. sets Status's IE, EXL and KSU = user, last, and returns with eret. With EXL set, the
//      user mode and the enabled interrupts take effect only as eret clears EXL and jumps to
//      EPC, so nothing runs between the switch and the resumed code.
// After each write of a COP0 register, and after the special registers, sync.p waits for the
// write to take effect before what depends on it, as retail does.
//
// Retail's assembly has, after the eret, a variant of the entry (a call through a word indexed
// by $v0, then `break`) and four bytes no path reaches; nothing refers to them, and they are
// left out.
//
// The assembler the compiler runs (GNU as 2.9-ee-991111b) knows registers by number only: $3 is
// $v1, $25 $t9, $26 $k0, $27 $k1 and $29 $sp.
__asm__(
    "\t.text\n"
    "\t.set noreorder\n"
    "\t.set noat\n"
    "\t.globl ResumeFromSavedContext\n"
    "\t.type ResumeFromSavedContext, @function\n"
    "\t.align 3\n"
    "ResumeFromSavedContext:\n"
    "\tli $29, 0x1000\n"                  // the stack's top
    "\tlw $25, 0($0)\n"                   // the function to call: the word at address 0
    "\tjalr $25\n"
    "\tnop\n"
    "\tli $3, -0x54\n"
    "\tsyscall\n"                         // reaches the restore below as its handler
    "\t.fill (0x40 - (. - ResumeFromSavedContext)) / 4, 4, 0\n"
    "resume_restore:\n"
    "\tmfc0 $26, $12\n"                   // 1. kernel mode, interrupts off
    "\tli $27, ~(" STRINGIFY(STATUS_IE | STATUS_EXL | STATUS_KSU) ")\n"
    "\tand $26, $26, $27\n"
    "\tmtc0 $26, $12\n"
    "\tsync.p\n"
    "\tla $26, s_savedContext\n"
    RESTORED_GPRS(RESTORE_GPR)            // 2. the general registers
    RESTORE_SPECIAL(mtlo, CONTEXT_LO)     // 3. the special registers
    RESTORE_SPECIAL(mtlo1, CONTEXT_LO1)
    RESTORE_SPECIAL(mthi, CONTEXT_HI)
    RESTORE_SPECIAL(mthi1, CONTEXT_HI1)
    RESTORE_SPECIAL(mtsa, CONTEXT_SHIFT_AMOUNT)
    "\tsync.p\n"
    "\tlw $27, " STRINGIFY(CONTEXT_RESUME_ADDRESS) "($26)\n" // 4. EPC
    "\tmtc0 $27, $14\n"
    "\tsync.p\n"
    "\tmfc0 $26, $12\n"                   // 5. user mode, interrupts on, then return
    "\tori $26, $26, " STRINGIFY(STATUS_IE | STATUS_EXL | STATUS_KSU_USER) "\n"
    "\tmtc0 $26, $12\n"
    "\tsync.p\n"
    "\teret\n"
    "\t.size ResumeFromSavedContext, . - ResumeFromSavedContext\n"
    "\t.set at\n"
    "\t.set reorder\n");
