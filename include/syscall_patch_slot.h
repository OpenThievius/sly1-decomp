// SPDX-License-Identifier: CC0-1.0
// What the three installers of kernel patches (alarm_patch.cpp, launch_patch.cpp and tlb_patch.cpp in
// src/sdk) share. Each installs a word copy as a system call, copies its patch into the kernel's memory
// through it, points a second system call at the patch, which then gives the handler of each call it
// replaces, and installs those.
#ifndef SYSCALL_PATCH_SLOT_H
#define SYSCALL_PATCH_SLOT_H

#include "common.h"

#define SYSCALL_COPY_KERNEL_WORDS 0x5A
#define SYSCALL_FIND_PATCHED_HANDLER 0x5B

// The system call whose handler is the second half of ResumeFromSavedContext
// (src/asm/global_constructors.cpp), and that half's offset.
#define SYSCALL_RESUME_SAVED_CONTEXT 0x54
#define RESUME_FROM_SAVED_CONTEXT_RESTORE 0x40

// A system call to install. The handler is 0 when the patch gives it.
struct SyscallPatchSlot {
    s32 number;
    u32 handler;
};

#endif
