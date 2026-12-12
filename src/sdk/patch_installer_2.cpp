// SPDX-License-Identifier: CC0-1.0
// The kernel library's second patch installer, its own object from 0x1F9EE8 to 0x1FA068, built
// whole (layout/us/files.tsv): file-local copies of the system call stubs 0x74, 0x5A and 0x5B
// (SetSystemCallHandlerSecondPatch, CopyKernelWordsSyscallSecondPatch, FindPatchedHandlerSecondPatch, original assembly: layout/us/original_asm.tsv),
// which only InstallSecondKernelPatch calls; the word copy CopyKernelWordsSecondPatch that the table g_secondKernelPatchHandlers hands
// the kernel; IsSecondKernelPatchNeeded, which checks a field of a kernel word through the stubs 0x4B and
// 0x4A; and the installer InstallSecondKernelPatch, which, when that check passes, copies the code
// g_secondKernelPatchCode to 0x80074000 and sets the handlers g_secondKernelPatchHandlers lists. Its .data is the code and the
// table.
#include "common.h"
#include "asm_func.h"
#include "syscall_patch_slot.h"

// The system configuration as ReadSystemConfig and WriteSystemConfig read and write it here: its
// first word. PAL's src/eu/only/sdk/system_configuration.c gives the record four words
// (SystemConfig); IsSecondKernelPatchNeeded's frame holds this word alone, which a four-word
// record does not give.
struct ConfigWord { u32 value; };

void ReadSystemConfig(ConfigWord* word);
void WriteSystemConfig(ConfigWord* word);
void SetSystemCallHandlerSecondPatch(s32 number, s32 handler);
void CopyKernelWordsSyscallSecondPatch(s32 dst, void* src, s32 bytes);
extern "C" void SyncDataCache(s32 mode);
s32 FindPatchedHandlerSecondPatch(s32 key);

ASM_FUNC(func_001F9EE8);

ASM_FUNC(func_001F9EF8);

// Copies bytes / 4 words from src to dst and returns 0; the second patch installer installs it as
// system call 0x5A and copies its code through it.
s32 CopyKernelWordsSecondPatch(s32* dst, s32* src, u32 bytes)
{
    u32 wordCount = bytes >> 2;
    u32 i;
    for (i = 0; i < wordCount; i++) {
        *dst++ = *src++;
    }
    return 0;
}

ASM_FUNC(func_001F9F40);

// The 3-bit field of the system configuration word IsSecondKernelPatchNeeded probes (bits 13-15).
#define CONFIG_PROBED_FIELD_SHIFT 13
#define CONFIG_PROBED_FIELD_MASK 7

// Writes the system configuration word back with its bits 13 to 15 set to 1 (WriteSystemConfig),
// reads it again (ReadSystemConfig), restores the original and returns whether the field came
// back 0, i.e. the kernel ignores it and wants the patch [inference] (InstallSecondKernelPatch's
// test).
s32 IsSecondKernelPatchNeeded(void)
{
    ConfigWord original;
    ConfigWord probe;
    ReadSystemConfig(&original);
    probe.value = (original.value & ~(CONFIG_PROBED_FIELD_MASK << CONFIG_PROBED_FIELD_SHIFT))
                | (1 << CONFIG_PROBED_FIELD_SHIFT);
    WriteSystemConfig(&probe);
    ReadSystemConfig(&probe);
    WriteSystemConfig(&original);
    return ((probe.value >> CONFIG_PROBED_FIELD_SHIFT) & CONFIG_PROBED_FIELD_MASK) == 0;
}

// The patch's code, copied to 0x80074000. Its first routine, which system call 0x5B is pointed
// at, makes a call of its own, then looks a key up in the five (key, handler) pairs at
// 0x80074780 and returns the handler, or 0; for the key 0xFFFFC402 it returns a jal instruction
// to the handler (0x0C000000 with the handler's word address) instead.
u32 g_secondKernelPatchCode[490] = {
    0x27BDFFE0, 0x24050026, 0xFFB00000, 0x0080802D, 0xFFBF0010, 0x3C048007, 0x0C01D07A, 0x24844700,
    0x3C028007, 0x3C05FFFF, 0x3C0603FF, 0x3C070C00, 0x24434780, 0x0000202D, 0x34A5C402, 0x34C6FFFF,
    0x8C620000, 0x56020007, 0x24840001, 0x16050009, 0x8C620004, 0x00021082, 0x00461024, 0x10000005,
    0x00471025, 0x2C820005, 0x1440FFF5, 0x24630008, 0x0000102D, 0xDFBF0010, 0xDFB00000, 0x03E00008,
    0x27BD0020, 0x00000000, 0x3C058007, 0x8C830000, 0x8CA247A8, 0x2406FFFE, 0x00661824, 0x2407FFF9,
    0x30420001, 0x2408FFF7, 0x00621825, 0x2409FFEF, 0xAC830000, 0x240AE01F, 0x00671824, 0x3C06FFFF,
    0x8CA247A8, 0x34C61FFF, 0x24A747A8, 0x30420006, 0x00621825, 0xAC830000, 0x00681824, 0x8CA247A8,
    0x30420008, 0x00621825, 0xAC830000, 0x00691824, 0x8CA247A8, 0x30420010, 0x00621825, 0xAC830000,
    0x006A1824, 0x8CA247A8, 0x30421FE0, 0x00621825, 0xAC830000, 0x00661824, 0x8CA247A8, 0x3042E000,
    0x00621825, 0xAC830000, 0x94E20002, 0x03E00008, 0xA4820002, 0x00000000, 0x3C058007, 0x8C820000,
    0x8CA347A8, 0x2406FFFE, 0x30420001, 0x2407FFF9, 0x00661824, 0x2408FFF7, 0x00621825, 0x2409FFEF,
    0xACA347A8, 0x240AE01F, 0x00671824, 0x3C06FFFF, 0x8C820000, 0x34C61FFF, 0x24A747A8, 0x30420006,
    0x00621825, 0xACA347A8, 0x00681824, 0x8C820000, 0x30420008, 0x00621825, 0xACA347A8, 0x00691824,
    0x8C820000, 0x30420010, 0x00621825, 0xACA347A8, 0x006A1824, 0x8C820000, 0x30421FE0, 0x00621825,
    0xACA347A8, 0x00661824, 0x8C820000, 0x3042E000, 0x00621825, 0xACA347A8, 0x94820002, 0x03E00008,
    0xA4E20002, 0x00000000, 0x3C06BC00, 0x8CC603C0, 0x10C00011, 0x3C088007, 0x3C02BC00, 0x00C23021,
    0x25074700, 0x24C6000F, 0x0000282D, 0x00000000, 0x00C51021, 0x00E52021, 0x90430000, 0x24A50001,
    0x28A20026, 0xA0830000, 0x1440FFF9, 0x00000000, 0x10000002, 0xDD034700, 0xDD034700, 0x000316B8,
    0x0002103F, 0x30420007, 0x14400015, 0x00000000, 0x2402FEFF, 0x00021438, 0x3442FFFF, 0x00021438,
    0x3442FFFF, 0x2404F3FF, 0x00042438, 0x3484FFFF, 0x00042438, 0x3484FFFF, 0x00621024, 0x3C03FFFF,
    0x34630FFF, 0x00031C38, 0x3463FFFF, 0x00031C38, 0x3463FFFF, 0x00441024, 0x00431024, 0xFD024700,
    0x03E00008, 0x00000000, 0x00A63821, 0x2CE20081, 0x14400008, 0x0080502D, 0x2CC20080, 0x10400003,
    0x24020080, 0x10000003, 0x00462823, 0x24060080, 0x0000282D, 0x00A62821, 0x00C5102B, 0x1040000F,
    0x0000402D, 0x00A0382D, 0x3C098007, 0x3C058007, 0x24A247B0, 0x01482021, 0x00C21021, 0x25080001,
    0x90430000, 0x24C60001, 0x00C7102B, 0x1440FFF8, 0xA0830000, 0x10000003, 0xDD234700, 0x3C098007,
    0xDD234700, 0x000316B8, 0x0002103F, 0x30420007, 0x14400003, 0x00000000, 0x03E00008, 0x0000102D,
    0x0003133E, 0x03E00008, 0x3042000F, 0x00000000, 0x00A0182D, 0x00662821, 0x2CA20081, 0x14400009,
    0x0080482D, 0x2CC20080, 0x10400003, 0x24020080, 0x10000003, 0x00461823, 0x24060080, 0x0000182D,
    0x00662821, 0x00C5102B, 0x1040000C, 0x0000382D, 0x3C088007, 0x00000000, 0x01271021, 0x250347B0,
    0x00C31821, 0x90440000, 0x24C60001, 0x24E70001, 0x00C5102B, 0x1440FFF8, 0xA0640000, 0x03E00008,
    0x00000000, 0x00000000, 0x27BDFFF0, 0x3C021000, 0xFFBF0000, 0x24030004, 0x3442F000, 0x3C041000,
    0xAC430000, 0x3484F000, 0x8C820000, 0x30420004, 0x00000000, 0x00000000, 0x00000000, 0x1040FFFA,
    0x00000000, 0x3C021000, 0x24040004, 0x3442F000, 0x3C038007, 0xAC440000, 0x8C624760, 0x0040F809,
    0x00000000, 0x3C028007, 0x24050002, 0x8C434764, 0x24060001, 0x0060F809, 0x24040001, 0x3C028007,
    0x8C43474C, 0x0060F809, 0x3404DFFD, 0x3C028007, 0x8C434750, 0x0060F809, 0x00000000, 0x3C028007,
    0x8C43475C, 0x0060F809, 0x2404007F, 0x3C028007, 0x8C434754, 0x0060F809, 0x00000000, 0x3C028007,
    0x8C434758, 0x0060F809, 0x00000000, 0xDFBF0000, 0x03E00008, 0x27BD0010, 0x27BDFF50, 0x3C028007,
    0xFFBE0090, 0x3C038007, 0xFFB70080, 0x241E0010, 0xFFB60070, 0x3C178007, 0xFFB50060, 0x3C168007,
    0xFFB40050, 0x0080A82D, 0xFFB20030, 0x00C0A02D, 0xFFB10020, 0x3C128007, 0xFFB00010, 0x2411004C,
    0x8C484728, 0x24100001, 0xFFBF00A0, 0xAFA50000, 0xFFB30040, 0x8D130000, 0x8C624730, 0xAFA70004,
    0x0040F809, 0x0260202D, 0x3C038007, 0x0260202D, 0x8C624734, 0x0040F809, 0x0000282D, 0x00000000,
    0x8EC24748, 0x02221021, 0x8C420008, 0x50400010, 0x26100001, 0x5213000E, 0x26100001, 0x145E0006,
    0x8EE24744, 0x8E424740, 0x0040F809, 0x0200202D, 0x10000007, 0x26100001, 0x0040F809, 0x0200202D,
    0x8E424740, 0x0040F809, 0x0200202D, 0x26100001, 0x2A020100, 0x1440FFEA, 0x2631004C, 0x3C038007,
    0x8C62473C, 0x0040F809, 0x0000802D, 0x3C038007, 0x8C624738, 0x0040F809, 0x00000000, 0x3C038007,
    0x8C62472C, 0x0C01D0F2, 0xAC400000, 0x3C028007, 0x1A80000D, 0x8C444778, 0x3C118007, 0x8FA50004,
    0x00101880, 0x8E224770, 0x26100001, 0x00651821, 0x0040F809, 0x8C650000, 0x0040202D, 0x0214102A,
    0x1440FFF7, 0x8FA50004, 0x2402004C, 0x3C038007, 0x02621018, 0x8EC54748, 0x8C644778, 0x3C038007,
    0x8C66476C, 0x00451021, 0xAC440038, 0x8FA50000, 0xAC540034, 0xAC55000C, 0xAC550030, 0xAC450014,
    0xA440001A, 0xA4400018, 0xAC400024, 0xAC40001C, 0x00C0F809, 0xAC400020, 0x3C028007, 0x8C434768,
    0x0060F809, 0x00000000, 0x02A0102D, 0xDFBF00A0, 0xDFBE0090, 0xDFB70080, 0xDFB60070, 0xDFB50060,
    0xDFB40050, 0xDFB30040, 0xDFB20030, 0xDFB10020, 0xDFB00010, 0x03E00008, 0x27BD00B0, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000040, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x800125EC, 0x800125F4, 0x80004970, 0x80004288, 0x800021B0, 0x80004E68,
    0x80003F00, 0x80003E00, 0x80017400, 0x8000B8D0, 0x8000B900, 0x8000B7A8, 0x8000B840, 0x8000AD68,
    0x8000AA60, 0x8000A060, 0x80002A80, 0x80002AC0, 0x80005560, 0x80012600, 0x80012608, 0x00000000,
    0x0000004A, 0x80074138, 0x0000004B, 0x80074088, 0x0000006E, 0x80074350, 0x0000006F, 0x800742A8,
    0xFFFFC402, 0x80074498
};

SyscallPatchSlot g_secondKernelPatchHandlers[3] = { { 0x5A, (s32)CopyKernelWordsSecondPatch }, { 0x5B, 0x80074000 }, { (s32)0xFFFFC402, 0 } };

// The kernel address the installer's code is copied to (g_secondKernelPatchHandlers' second entry).
#define SECOND_PATCH_CODE_ADDRESS 0x80074000

// When IsSecondKernelPatchNeeded passes, copies g_secondKernelPatchCode to 0x80074000 and sets the
// system calls g_secondKernelPatchHandlers lists (InitKernelLibrary calls it): first the word copy
// as system call 0x5A, used to copy the code, then the code itself as 0x5B, and last the remaining
// entries, each set to what system call 0x5B gives for its key.
void InstallSecondKernelPatch(void)
{
    SyscallPatchSlot* slot;
    u32 i;
    if (IsSecondKernelPatchNeeded() != 0) {
        SetSystemCallHandlerSecondPatch(g_secondKernelPatchHandlers[0].key, g_secondKernelPatchHandlers[0].value);
        CopyKernelWordsSyscallSecondPatch(SECOND_PATCH_CODE_ADDRESS, g_secondKernelPatchCode, sizeof(g_secondKernelPatchCode));
        SyncDataCache(0);
        SyncDataCache(2);
        SetSystemCallHandlerSecondPatch(g_secondKernelPatchHandlers[1].key, g_secondKernelPatchHandlers[1].value);
        // The remaining entries (one)
        slot = &g_secondKernelPatchHandlers[2];
        for (i = 2; i < 3; i++, slot++) {
            SetSystemCallHandlerSecondPatch(slot->key, FindPatchedHandlerSecondPatch(slot->key));
        }
    }
}
