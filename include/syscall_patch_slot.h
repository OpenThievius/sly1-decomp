// SPDX-License-Identifier: CC0-1.0
// A system call a kernel patch installer sets: its number and its handler, the handler's address
// as a word (0 in the tables' later entries: the installer sets the handler system call 0x5B
// gives for the number, an address inside the copied code). The first and second installers'
// tables are arrays of them (g_firstKernelPatchHandlers in src/sdk/patch_installer_1.cpp,
// g_secondKernelPatchHandlers in patch_installer_2.cpp). Also the system call numbers and cache
// modes the three installers share. Written for this project from the game's code and data.
#ifndef SYSCALL_PATCH_SLOT_H
#define SYSCALL_PATCH_SLOT_H

#include "common.h"

// The system calls every installer sets first: the word copy into kernel memory, then the copied
// code's lookup, which gives the handler of a call number.
#define SYSCALL_COPY_KERNEL_WORDS 0x5A
#define SYSCALL_FIND_PATCHED_HANDLER 0x5B

// SyncDataCache's two modes [inference, from its callers: 0 before buffers go to DMA, 0 then 2
// after code is copied]: write the data cache back, and invalidate the instruction cache.
#define CACHE_WRITE_BACK_DATA 0
#define CACHE_INVALIDATE_INSTRUCTIONS 2

// The third installer's system call whose handler is ResumeFromSavedContext's restoring half
// (src/asm/global_constructors.cpp), and that half's offset in it.
#define SYSCALL_RESUME_SAVED_CONTEXT 0x54
#define RESUME_FROM_SAVED_CONTEXT_RESTORE 0x40

struct SyscallPatchSlot {
    s32 key;        // 0x00: the system call's number
    s32 value;      // 0x04: its handler
};

#endif
