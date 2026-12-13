// SPDX-License-Identifier: CC0-1.0
// A system call a kernel patch installer sets: its number and its handler, the handler's address
// as a word (0 in the tables' later entries: the installer sets the handler system call 0x5B
// gives for the number, an address inside the copied code). The first and second installers'
// tables are arrays of them (g_firstKernelPatchHandlers in src/sdk/patch_installer_1.cpp,
// g_secondKernelPatchHandlers in patch_installer_2.cpp). Written for this project from the game's
// code and data.
#ifndef SYSCALL_PATCH_SLOT_H
#define SYSCALL_PATCH_SLOT_H

#include "common.h"

struct SyscallPatchSlot {
    s32 key;        // 0x00: the system call's number
    s32 value;      // 0x04: its handler
};

#endif
