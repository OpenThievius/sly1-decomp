// SPDX-License-Identifier: CC0-1.0
// The run of the program's global constructors, before its main loop, and room for a saved context's
// registers, which nothing uses: ResumeFromSavedContext (src/asm/global_constructors.cpp) restores
// one of its own.
#include "common.h"
#include "functions/global_constructors.h"

static u8 g_constructorSavedRegisters[512];
static u64 g_constructorSavedHi;
static u64 g_constructorSavedHi1;
static u64 g_constructorSavedLo;
static u64 g_constructorSavedLo1;
static u64 g_constructorSavedShiftAmount;
static s32 g_constructorSavedEpc;
static s32 g_constructorsRun;

// Runs the global constructors; later calls do nothing.
void RunConstructorsOnce(void)
{
    if (g_constructorsRun == 0) {
        g_constructorsRun = 1;
        RunConstructorList();
    }
}
