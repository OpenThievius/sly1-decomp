// SPDX-License-Identifier: CC0-1.0
// The kernel library's third patch installer, its own object from 0x1FA890 to 0x1FA9B0, built
// whole (layout/us/files.tsv): file-local copies of the system call stubs 0x5A, 0x5B and 0x74
// (CopyKernelWordsSyscallThirdPatch, FindPatchedHandlerThirdPatch, SetSystemCallHandlerThirdPatch, original assembly: layout/us/original_asm.tsv),
// which only InstallThirdKernelPatch calls; the word copy CopyKernelWordsThirdPatch that the table g_thirdKernelPatchHandlers hands
// the kernel; and the installer InstallThirdKernelPatch, which copies the code g_thirdKernelPatchCode to 0x80075000
// and sets the handlers g_thirdKernelPatchHandlers lists. Its .data is the code and the table.
#include "common.h"
#include "asm_func.h"

// The file's system call stubs (original assembly, below), and the cache flush it calls.
void CopyKernelWordsSyscallThirdPatch(u32 dst, void* src, s32 bytes);
u32 FindPatchedHandlerThirdPatch(u32 call);
void SetSystemCallHandlerThirdPatch(u32 call, u32 handler);
extern "C" void SyncDataCache(s32 mode);
// Original assembly in global_constructors.cpp; the restoring half, at +0x40, is the handler of
// system call 0x54.
extern "C" void ResumeFromSavedContext(void);
#define RESUME_FROM_SAVED_CONTEXT_RESTORE 0x40

#define THIRD_PATCH_CODE_ADDRESS 0x80075000 // kernel memory the patch code is copied to
#define THIRD_PATCH_CODE_BYTES 0x328        // the code part of g_thirdKernelPatchCode
// SyncDataCache's two modes [inference, from its callers: 0 before buffers go to DMA, 0 then 2
// after code is copied]: write the data cache back, and invalidate the instruction cache.
#define CACHE_WRITE_BACK_DATA 0
#define CACHE_INVALIDATE_INSTRUCTIONS 2
#define THIRD_PATCH_HANDLER_SLOTS 8         // (call, handler) pairs in g_thirdKernelPatchHandlers

ASM_FUNC(func_001FA890);

// Copies bytes / 4 words from src to dst and returns 0; the third patch installer installs it as
// system call 0x5A and copies its code through it.
s32 CopyKernelWordsThirdPatch(s32* dst, s32* src, u32 bytes)
{
    u32 words = bytes >> 2;
    u32 i;
    for (i = 0; i < words; i++) {
        *dst++ = *src++;
    }
    return 0;
}

ASM_FUNC(func_001FA8D8);

ASM_FUNC(func_001FA8E8);

// The patch's code; its first THIRD_PATCH_CODE_BYTES are copied to THIRD_PATCH_CODE_ADDRESS.
// Its first routine, which system call 0x5B is pointed at, looks a call number up in the five
// (number, handler) pairs at 0x80075300 and returns the handler, or 0. Those handlers, for the
// calls 0x55 to 0x59, work on the TLB through COP0's PageMask, EntryHi, EntryLo0, EntryLo1 and
// Index registers: 0x55 writes an entry at a random index (tlbwr) when its virtual page lies in
// 0x00000000-0x0FFFFFFF or 0x20000000-0x4FFFFFFF and returns the index tlbp finds it at, else
// -1; 0x56 writes the entry at an index below 48 (tlbwi), the call WriteTlbEntrySyscall and
// SetUpTlbEntries make; 0x57 reads the entry at an index (tlbr) into four words; 0x58 finds the
// entry of a virtual page (tlbp) and reads it; 0x59, a longer routine, calls 0x58's and writes
// entries with tlbwi.
u32 g_thirdKernelPatchCode[220] = {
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

// Its handlers by address, so that they follow the code wherever it is linked.
u32 g_thirdKernelPatchHandlers[16] = {
    0x5A, (u32)CopyKernelWordsThirdPatch, 0x5B, THIRD_PATCH_CODE_ADDRESS,
    0x54, (u32)ResumeFromSavedContext + RESUME_FROM_SAVED_CONTEXT_RESTORE,
    0x55, 0, 0x56, 0, 0x57, 0, 0x58, 0, 0x59, 0,
};

// Copies g_thirdKernelPatchCode to THIRD_PATCH_CODE_ADDRESS and sets the system calls that
// g_thirdKernelPatchHandlers lists; InitKernelLibrary calls it.
void InstallThirdKernelPatch()
{
    u32* handlers = g_thirdKernelPatchHandlers;
    // The word copy first, as system call 0x5A, to copy the code into the kernel.
    SetSystemCallHandlerThirdPatch(handlers[0], handlers[1]);
    CopyKernelWordsSyscallThirdPatch(THIRD_PATCH_CODE_ADDRESS, g_thirdKernelPatchCode, THIRD_PATCH_CODE_BYTES);
    SyncDataCache(CACHE_WRITE_BACK_DATA);
    SyncDataCache(CACHE_INVALIDATE_INSTRUCTIONS);
    SetSystemCallHandlerThirdPatch(handlers[2], handlers[3]);
    SetSystemCallHandlerThirdPatch(handlers[4], handlers[5]);
    // Each remaining call (0x55 to 0x59) gets the handler system call 0x5B finds for it in the
    // copied code's table.
    u32* pair = handlers + 6;
    for (u32 slot = 3; slot < THIRD_PATCH_HANDLER_SLOTS; slot++, pair += 2) {
        SetSystemCallHandlerThirdPatch(pair[0], FindPatchedHandlerThirdPatch(pair[0]));
    }
}
