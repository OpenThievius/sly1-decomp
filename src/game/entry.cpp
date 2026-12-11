// SPDX-License-Identifier: CC0-1.0
// The first object of the game's code, from 0x100000 to 0x1000C8, built whole
// (layout/us/files.tsv): the program's entry, the exit ExitProgram (TerminateProgram with 0) and
// EndMainThread, the thread's return address set up by the entry, which ends it with a system
// call. EnterProgram, the ELF's entry point:
//   1. clears .sbss and .bss a quadword at a time, from 0x27B300 to the end of the main thread's
//      stack at 0x64C700 and one quadword past it;
//   2. makes the main thread (system call 0x3C) with the global pointer g_globalPointer, its
//      0x20000-byte stack at 0x62C700 in .bss, the argument block g_programArguments and
//      EndMainThread as its return address, and takes the stack pointer it gives back;
//   3. sets up the heap from 0x64C700 on (system call 0x3D, size -1);
//   4. runs InitKernelLibrary and SyncDataCache, then enables interrupts;
//   5. calls RunMainLoop with the argument block's count and the address of its words, and
//      leaves through TerminateProgram with what RunMainLoop returns (it never does).
// All of it is original assembly (layout/us/original_asm.tsv), with the two words of padding
// before the entry (func_00100000). No .rodata or .data of its own. Named after what it holds:
// the program's entry.
#include "asm_func.h"

LINKER_REMNANT(func_00100000);

ASM_FUNC(func_00100008);

ASM_FUNC(func_001000B8);

ASM_FUNC(func_001000C0);
