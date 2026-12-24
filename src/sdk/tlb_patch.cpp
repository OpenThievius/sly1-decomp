// SPDX-License-Identifier: CC0-1.0
// The kernel library's patch that gives the kernel calls on the TLB, and the call
// ResumeFromSavedContext ends with.
#include "common.h"
#include "syscall_patch_slot.h"
#include "kernel_calls.h"

// Where the patch goes in the kernel's memory, and the bytes copied there.
#define TLB_PATCH_CODE_ADDRESS 0x80075000
#define TLB_PATCH_CODE_SIZE 808

// The system calls the patch adds.
#define SYSCALL_TLB_WRITE_RANDOM 0x55       // writes an entry where the TLB has room
#define SYSCALL_TLB_WRITE_INDEXED 0x56      // writes the entry at an index
#define SYSCALL_TLB_READ 0x57               // reads the entry at an index
#define SYSCALL_TLB_PROBE 0x58              // finds a page's entry and reads it
#define SYSCALL_TLB_EXTEND_SCRATCHPAD 0x59  // maps memory right after the scratchpad

// The patch, and this file's own stubs (src/asm/tlb_patch.s). The patch begins with the handler of
// SYSCALL_FIND_PATCHED_HANDLER, which gives those of the calls it adds.
extern u32 g_tlbPatchCode[];
extern "C" void CopyIntoKernelForTlbPatch(u32 dst, void* src, s32 size);
extern "C" u32 FindHandlerForTlbPatch(s32 number);
extern "C" void SetSystemCallHandlerForTlbPatch(s32 number, u32 handler);
extern "C" void ResumeFromSavedContext(void);

// Copies size bytes of words; the handler of SYSCALL_COPY_KERNEL_WORDS. Returns 0.
s32 CopyWordsForTlbPatch(s32* dst, const s32* src, u32 size)
{
    u32 wordCount = size >> 2;
    for (u32 i = 0; i < wordCount; i++) {
        *dst++ = *src++;
    }
    return 0;
}

SyscallPatchSlot g_tlbPatchCalls[] = {
    { SYSCALL_COPY_KERNEL_WORDS, (u32)CopyWordsForTlbPatch },
    { SYSCALL_FIND_PATCHED_HANDLER, TLB_PATCH_CODE_ADDRESS },
    { SYSCALL_RESUME_SAVED_CONTEXT, (u32)ResumeFromSavedContext + RESUME_FROM_SAVED_CONTEXT_RESTORE },
    { SYSCALL_TLB_WRITE_RANDOM, 0 },
    { SYSCALL_TLB_WRITE_INDEXED, 0 },
    { SYSCALL_TLB_READ, 0 },
    { SYSCALL_TLB_PROBE, 0 },
    { SYSCALL_TLB_EXTEND_SCRATCHPAD, 0 },
};

// Installs the patch.
void InstallTlbPatch()
{
    SetSystemCallHandlerForTlbPatch(g_tlbPatchCalls[0].number, g_tlbPatchCalls[0].handler);
    CopyIntoKernelForTlbPatch(TLB_PATCH_CODE_ADDRESS, g_tlbPatchCode, TLB_PATCH_CODE_SIZE);
    SyncCache(CACHE_WRITE_BACK_DATA);
    SyncCache(CACHE_INVALIDATE_INSTRUCTIONS);
    SetSystemCallHandlerForTlbPatch(g_tlbPatchCalls[1].number, g_tlbPatchCalls[1].handler);
    SetSystemCallHandlerForTlbPatch(g_tlbPatchCalls[2].number, g_tlbPatchCalls[2].handler);
    for (u32 i = 3; i < ARRAY_COUNT(g_tlbPatchCalls); i++) {
        SetSystemCallHandlerForTlbPatch(g_tlbPatchCalls[i].number, FindHandlerForTlbPatch(g_tlbPatchCalls[i].number));
    }
}
