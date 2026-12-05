// SPDX-License-Identifier: CC0-1.0
// The kernel library from 0x1F9AD8 to 0x1F9EE8, built whole (config/us/files.tsv) as one file
// between two exact edges; it could be several objects. SendIopReset sends the IOP a reset
// command (0x80000003) with its argument in the packet g_iopResetPacket and waits for the IOP to come
// back; IsIopResetDone tells whether it has; ResetIop resets it with "rom0:UDNL " followed by
// an argument of up to 69 characters. The original assembly DisableInterrupts and EnableInterrupts
// disable and enable the interrupts. CreateLibrarySemaphores creates two semaphores (g_librarySemaphore0,
// g_librarySemaphore1); InstallKernelWordSearch installs FindKernelWord, which finds a word in the kernel's memory,
// as the system call g_kernelWordSearchCall names (0x83), through the file-local system call stubs
// SetSystemCallHandlerForWordSearch (0x74) and RunKernelWordSearchSyscall (0x83); InitKernelLibrary runs the library's set-ups. Its
// .rodata holds four "TTY:" messages no code reads.
#include "common.h"
#include "asm_func.h"
#include "semaphore_params.h"
#include "functions/command_channel.h"
#include "functions/formatted_output.h"
#include "functions/patch_installer_1.h"
#include "functions/patch_installer_2.h"
#include "functions/patch_installer_3.h"
#include "functions/remote_call.h"
#include "functions/request_thread.h"

// A transfer to the IOP: the data, where it goes, its size and its flags (the command channel's
// DmaTransfer, which holds the address as a word).
struct IopTransfer {
    void* src;
    s32 dst;
    s32 size;
    s32 mode;
};

// The reset command: the channel's header, the command, the argument's length and the argument
// (the 0x68 bytes sent), then the rest of the label, which no code reads.
struct IopResetCommand {
    union {
        u64 hdr;
        s32 words[2];
    };
    s32 cmd;      // 0x08
    s32 padC;
    s32 len;      // 0x10: the argument's length
    void* option; // 0x14: the second argument
    u8 text[0x50];
    u8 rest[0x418];
};

// Two semaphore parameter records side by side, eight words apart: kept as one frame, which is
// what the compiler gives the two records declared together.
struct SemaphoreParamsPair {
    SemaphoreParams first;
    u8 pad18[8];
    SemaphoreParams second;
};

// A system call to install: its number and its handler.
struct SyscallEntry {
    s32 num;
    s32* (*handler)(s32 value);
    s32 f8;
};

s32* FindKernelWord(s32 value);

void StopIopDma(char* text, void* option);
s32 ReadIopRegister(u32 reg);
u32 WriteIopRegister(u32 reg, u32 value);
extern "C" s32 StartIopDma(IopTransfer* span, s32 n);
extern "C" s32 NewSemaphore(SemaphoreParams* params);
void SetSystemCallHandlerForWordSearch(s32 num, s32* (*handler)(s32 value));
s32 RunKernelWordSearchSyscall(s32* (*handler)(s32 value));
extern "C" void WriteBackDataCacheRange(IopResetCommand* start, s32 size);

SyscallEntry g_kernelWordSearchCall = { 0x83, FindKernelWord, 0 };
s32 g_librarySemaphore0;
s32 g_librarySemaphore1;

static IopResetCommand g_iopResetPacket __attribute__((aligned(64)));

// Sends the IOP the reset command 0x80000003 with its argument in a packet by DMA and waits for the
// IOP to come back.
s32 SendIopReset(char* text, void* option)
{
    IopTransfer span;
    s32 len;
    s32 iopBuffer;

    // Stop the transfers to the IOP and find the IOP's receive buffer
    StopIopDma(text, option);
    iopBuffer = ReadIopRegister(0x80000000);
    // Build the packet: the option, the text and its length, the reset command, a size of 0x68
    g_iopResetPacket.option = option;
    len = 0;
    if (text[0] != 0) {
        do {
            g_iopResetPacket.text[len] = (u8)text[len];
            len++;
        } while (text[len] != 0);
    }
    g_iopResetPacket.words[1] = 0;
    g_iopResetPacket.len = len;
    g_iopResetPacket.cmd = (s32)0x80000003;
    g_iopResetPacket.hdr = g_iopResetPacket.hdr & 0xFFFFFFFF000000FFULL;
    *(u8*)&g_iopResetPacket = 0x68;
    // Clear the flag IsIopResetDone polls and send the packet to the IOP's buffer in one DMA
    // transfer; once it is queued, clear the ready flags so the links are set up again
    span.src = &g_iopResetPacket;
    span.dst = iopBuffer;
    span.size = 0x68;
    span.mode = 0x44;
    WriteBackDataCacheRange(&g_iopResetPacket, 0x68);
    WriteIopRegister(4, 0x40000);
    if (StartIopDma(&span, 1) != 0) {
        WriteIopRegister(4, 0x10000);
        WriteIopRegister(4, 0x20000);
        WriteIopRegister(0x80000002, 0);
        WriteIopRegister(0x80000000, 0);
        return 1;
    }
    return 0;
}

// Tells whether the IOP has come back from a reset, from a register shared with it (LoadIopModules
// polls it).
s32 IsIopResetDone(void)
{
    if ((ReadIopRegister(4) & 0x40000) != 0) {
        ClearImageEndRecordWord();
        return 1;
    }
    return 0;
}

// Resets the IOP with "rom0:UDNL " followed by an argument of up to 69 characters after shutting
// the remote calls down (LoadIopModules resets it with the IOP image).
s32 ResetIop(char* argument)
{
    char buf[80];
    char* end = argument;
    const char* pre = "rom0:UDNL ";
    char* dst;
    char* base;

    // The command line is the prefix and the argument: refuse one too long for the buffer
    while (*end != 0) {
        end++;
    }
    base = argument - 11;
    if ((u32)(end - base) > 80) {
        PrintBuffered("too long parameter '%s'\n", argument);
        return 0;
    }
    // Shut the remote calls down before the IOP they talk to goes away
    InitRemoteCalls(0);
    ShutDownRemoteCalls();
    dst = buf;
    while (*pre != 0) {
        *dst++ = *pre++;
    }
    while (*argument != 0) {
        *dst++ = *argument++;
    }
    *dst = 0;
    return SendIopReset(buf, 0);
}

// The messages of the IOP's terminal, which no code reads.
extern const char g_ttyPacketSizeText[] = "TTY: packet size larger than expect\n";
extern const char g_ttyReceiveErrorText[] = "TTY: receive error";
extern const char g_ttySendErrorText[] = "TTY: send err %d\n";
extern const char g_ttyWordLengthErrorText[] = "TTY: err ti->wlen=%08x\n";

ASM_FUNC(func_001F9D60);

ASM_FUNC(func_001F9DA8);

// Creates the two semaphores g_librarySemaphore0 and g_librarySemaphore1 (InitKernelLibrary calls
// it first).
void CreateLibrarySemaphores(void)
{
    SemaphoreParamsPair params;
    params.first.maxCount = 1;
    params.first.initCount = 1;
    params.second.maxCount = 1;
    params.second.initCount = 1;
    g_librarySemaphore0 = NewSemaphore(&params.first);
    g_librarySemaphore1 = NewSemaphore(&params.second);
}

// Returns the address of the first word equal to a value from 0x80000000 on.
s32* FindKernelWord(s32 value)
{
    s32* word = (s32*)0x80000000;
    while (*word != value)
        word++;
    return word;
}

ASM_FUNC(func_001F9E40);

// Installs FindKernelWord as the system call g_kernelWordSearchCall names (0x83).
s32 InstallKernelWordSearch(void)
{
    SetSystemCallHandlerForWordSearch(g_kernelWordSearchCall.num, g_kernelWordSearchCall.handler);
    s32 found = RunKernelWordSearchSyscall(FindKernelWord);
    return found - 0x20C;
}

ASM_FUNC(func_001F9E90);

LINKER_REMNANT(func_001F9EA0);

// Sets up the EE kernel library: its two semaphores, the word-search system call, the three kernel
// patches and the request thread. The program's entry runs it once, before RunMainLoop.
extern "C" void InitKernelLibrary()
{
    CreateLibrarySemaphores();
    InstallKernelWordSearch();
    InstallFirstKernelPatch();
    StartRequestThread();
    InstallSecondKernelPatch();
    InstallThirdKernelPatch();
}
