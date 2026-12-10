// SPDX-License-Identifier: CC0-1.0
// An object of the kernel library from 0x1FAC00 to 0x1FAE38, built whole (config/us/files.tsv):
// ResumeFromSavedContext, original assembly (config/us/original_asm.tsv), which calls through the word at
// address 0 on a stack at 0x1000, returns from an exception with the registers saved in
// g_constructorSavedRegisters and the special registers after it, and holds a second entry,
// func_001FAD68, which calls the functions of the constructor list g_constructorList from the
// last to the first; and RunConstructorsOnce, which calls func_001FAD68 once. Its .bss, 0x62A540 to 0x62A770, is the saved
// registers and the flag of RunConstructorsOnce. Its name is ours, after its role: its C and its
// assembly's second entry run the constructor list.
#include "common.h"
#include "asm_func.h"

extern "C" void func_001FAD68(void);

static u8 g_constructorSavedRegisters[0x200];
static u64 g_constructorSavedHi;
static u64 g_constructorSavedHi1;
static u64 g_constructorSavedLo;
static u64 g_constructorSavedLo1;
static u64 g_constructorSavedShiftAmount;
static s32 g_constructorSavedEpc;
static s32 g_constructorsRun;

ASM_FUNC(func_001FAC00);

// Runs the program's global constructors the first time it is called (the second entry of the
// original assembly walks the list g_constructorList backwards); later calls do nothing.
void RunConstructorsOnce(void)
{
    if (g_constructorsRun == 0) {
        g_constructorsRun = 1;
        func_001FAD68();
    }
}
