// SPDX-License-Identifier: CC0-1.0
// The first object of the game's code, from 0x100000 to 0x1000C8, built whole
// (layout/us/files.tsv): the program's entry (EnterProgram: it clears .bss from g_payloadRefCounts,
// sets up the main thread and the heap through two system calls, runs InitKernelLibrary and
// SyncDataCache, enables interrupts, calls RunMainLoop with D_0027B380's count and words
// and leaves through TerminateProgram with its result), the exit ExitProgram (TerminateProgram
// with 0) and EndMainThread, the thread's return address set up by the entry, which ends it
// with a system call. All of it is original assembly (layout/us/original_asm.tsv), with the
// two words of padding before the entry (func_00100000). No .rodata or .data of its own.
// Named after what it holds: the program's entry.
#include "asm_func.h"

LINKER_REMNANT(func_00100000);

ASM_FUNC(func_00100008);

ASM_FUNC(func_001000B8);

ASM_FUNC(func_001000C0);
