// SPDX-License-Identifier: CC0-1.0
// The kernel library's patch that gives the kernel calls on the TLB, and the call
// ResumeFromSavedContext ends with.
#include "common.h"
#include "syscall_patch_slot.h"
#include "kernel_calls.h"

// Where the patch goes in the kernel's memory, and the bytes copied there: g_tlbPatchCode less the
// zeros at its end.
#define TLB_PATCH_CODE_ADDRESS 0x80075000
#define TLB_PATCH_CODE_SIZE 808

// The system calls the patch adds.
#define SYSCALL_TLB_WRITE_RANDOM 0x55       // writes an entry where the TLB has room
#define SYSCALL_TLB_WRITE_INDEXED 0x56      // writes the entry at an index
#define SYSCALL_TLB_READ 0x57               // reads the entry at an index
#define SYSCALL_TLB_PROBE 0x58              // finds a page's entry and reads it
#define SYSCALL_TLB_EXTEND_SCRATCHPAD 0x59  // maps memory right after the scratchpad

// This file's own stubs (src/asm/patch_installer_3.s).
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

// The patch, linked at TLB_PATCH_CODE_ADDRESS. It begins with the handler of
// SYSCALL_FIND_PATCHED_HANDLER and ends with the numbers and handlers that one looks through.
u32 g_tlbPatchCode[] = {
    0x3C028007, 0x0000282D, 0x24435300, 0x00000000, 0x8C620000, 0x14820003, 0x24A50001, 0x03E00008,
    0x8C620004, 0x2CA20005, 0x1440FFF9, 0x24630008, 0x03E00008, 0x0000102D, 0x00051602, 0x304300F0,
    0x24020030, 0x10620014, 0x2C620031, 0x10400009, 0x24020010, 0x1062000E, 0x2C620011, 0x1040000A,
    0x24020020, 0x1060000C, 0x2402FFFF, 0x10000014, 0x00000000, 0x24020050, 0x10620005, 0x2C620051,
    0x10400003, 0x24020040, 0x10620003, 0x00000000, 0x03E00008, 0x2402FFFF, 0x40842800, 0x40855000,
    0x40861000, 0x40871800, 0x0000040F, 0x42000006, 0x0000040F, 0x42000008, 0x0000040F, 0x40020000,
    0x03E00008, 0x00000000, 0x2C820030, 0x1040000B, 0x2402FFFF, 0x40840000, 0x40852800, 0x40865000,
    0x40871000, 0x40881800, 0x0000040F, 0x42000002, 0x0000040F, 0x03E00008, 0x0080102D, 0x03E00008,
    0x00000000, 0x00000000, 0x2C820030, 0x14400003, 0x00000000, 0x03E00008, 0x2402FFFF, 0x40840000,
    0x0000040F, 0x42000001, 0x0000040F, 0x40022800, 0xACA20000, 0x40035000, 0xACC30000, 0x40021000,
    0xACE20000, 0x40031800, 0xAD030000, 0x03E00008, 0x0080102D, 0x00000000, 0x40845000, 0x0000040F,
    0x42000008, 0x0000040F, 0x40040000, 0x04810003, 0x00000000, 0x10000009, 0x2404FFFF, 0x42000001,
    0x0000040F, 0x40022800, 0xACA20000, 0x40031000, 0xACC30000, 0x40021800, 0xACE20000, 0x03E00008,
    0x0080102D, 0x00000000, 0x27BDFFD0, 0xFFB00010, 0x0080802D, 0x32020FFF, 0x14400007, 0xFFBF0020,
    0x3C02000F, 0x2603FFFF, 0x3442FFFE, 0x0043102B, 0x14400003, 0x3C047000, 0x1000003B, 0x2402FFFF,
    0x03A0282D, 0x34844000, 0x37A60004, 0x0C01D456, 0x37A70008, 0x0040282D, 0x04A10009, 0x00000000,
    0x12000031, 0x0000102D, 0x40053000, 0x24A20001, 0x40823000, 0x0000040F, 0x10000013, 0x00000000,
    0x16000011, 0x24A2FFFF, 0x3C03E001, 0x00021340, 0x00433021, 0x40023000, 0x2442FFFF, 0x40823000,
    0x40850000, 0x40802800, 0x40865000, 0x40801000, 0x40801800, 0x0000040F, 0x42000002, 0x0000040F,
    0x10000019, 0x0000102D, 0x3C02FFFF, 0x26041000, 0x3442F000, 0x3C067000, 0x00822024, 0xAFA00000,
    0x02021024, 0x00042182, 0x00021182, 0x3484001F, 0x3442001F, 0x34C64000, 0xAFA20004, 0xAFA40008,
    0x40850000, 0x0000182D, 0x40832800, 0x40865000, 0x40821000, 0x40841800, 0x0000040F, 0x42000002,
    0x0000040F, 0x00A0102D, 0xDFBF0020, 0xDFB00010, 0x03E00008, 0x27BD0030, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000055, 0x80075038, 0x00000056, 0x800750C8, 0x00000057, 0x80075108, 0x00000058, 0x80075158,
    0x00000059, 0x800751A8, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000
};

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
