// SPDX-License-Identifier: CC0-1.0
// The kernel library's patch of the kernel's start of a program, for the oldest consoles.
#include "common.h"
#include "syscall_patch_slot.h"
#include "kernel_calls.h"

// Where the patch goes in the kernel's memory, and the bytes copied there.
#define LAUNCH_PATCH_CODE_ADDRESS 0x80074000
#define LAUNCH_PATCH_CODE_SIZE 1960

// The "system call" that starts a program: an index before the table of system calls, which makes the
// kernel store into its own code. The patch gives a jump to its routine for it, not an address.
#define SYSCALL_LAUNCH_PROGRAM ((s32)0xFFFFC402)

// The patch, and this file's own stubs. The build links none of them: src/asm/launch_patch.cpp stands
// in for this whole file. The patch begins with the handler of SYSCALL_FIND_PATCHED_HANDLER.
extern u32 g_launchPatchCode[];
extern "C" void SetSystemCallHandlerForLaunchPatch(s32 number, u32 handler);
extern "C" void CopyIntoKernelForLaunchPatch(u32 dst, void* src, s32 size);
extern "C" u32 FindHandlerForLaunchPatch(s32 number);

// Copies size bytes of words; the handler of SYSCALL_COPY_KERNEL_WORDS. Returns 0.
s32 CopyWordsForLaunchPatch(s32* dst, const s32* src, u32 size)
{
    u32 wordCount = size >> 2;
    for (u32 i = 0; i < wordCount; i++) {
        *dst++ = *src++;
    }
    return 0;
}

// Whether the console is one of the oldest: their kernel does not keep the format of its settings.
// The settings are put back as they were.
s32 IsLaunchPatchNeeded(void)
{
    SystemConfig original;
    SystemConfig probe;
    ReadSystemConfig(&original);
    probe = original;
    probe.format = 1;
    WriteSystemConfig(&probe);
    ReadSystemConfig(&probe);
    WriteSystemConfig(&original);
    return (s32)probe.format == 0;
}

SyscallPatchSlot g_launchPatchCalls[] = {
    { SYSCALL_COPY_KERNEL_WORDS, (u32)CopyWordsForLaunchPatch },
    { SYSCALL_FIND_PATCHED_HANDLER, LAUNCH_PATCH_CODE_ADDRESS },
    { SYSCALL_LAUNCH_PROGRAM, 0 },
};

// Installs the patch on a console that needs it.
void InstallLaunchPatch(void)
{
    if (IsLaunchPatchNeeded()) {
        SetSystemCallHandlerForLaunchPatch(g_launchPatchCalls[0].number, g_launchPatchCalls[0].handler);
        CopyIntoKernelForLaunchPatch(LAUNCH_PATCH_CODE_ADDRESS, g_launchPatchCode, LAUNCH_PATCH_CODE_SIZE);
        SyncCache(CACHE_WRITE_BACK_DATA);
        SyncCache(CACHE_INVALIDATE_INSTRUCTIONS);
        SetSystemCallHandlerForLaunchPatch(g_launchPatchCalls[1].number, g_launchPatchCalls[1].handler);
        for (u32 i = 2; i < ARRAY_COUNT(g_launchPatchCalls); i++) {
            SetSystemCallHandlerForLaunchPatch(g_launchPatchCalls[i].number,
                                               FindHandlerForLaunchPatch(g_launchPatchCalls[i].number));
        }
    }
}
