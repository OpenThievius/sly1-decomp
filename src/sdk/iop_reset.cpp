// SPDX-License-Identifier: CC0-1.0
// The kernel library's reset of the IOP, its interrupt switches, and its set-up before the program
// starts (InitKernelLibrary).
#include "common.h"
#include "system.h"
#include "semaphore_params.h"
#include "iop_dma_transfer.h"
#include "command_channel.h"
#include "functions/command_channel.h"
#include "functions/formatted_output.h"
#include "functions/patch_installer_1.h"
#include "functions/patch_installer_2.h"
#include "functions/patch_installer_3.h"
#include "functions/remote_call.h"
#include "functions/request_thread.h"
#include "functions/iop_reset.h"
#include "kernel_calls.h"

#define IOP_RESET_LOADER "rom0:UDNL " // the IOP's loader, the start of a reset's command line
#define KERNEL_MEMORY_START 0x80000000 // where FindKernelWord starts looking
#define KERNEL_WORD_SEARCH_SYSCALL 0x83 // the system call FindKernelWord is installed as

// The packet of COMMAND_RESET_IOP.
struct IopResetPacket {
    CommandPacketHeader header;
    s32 commandLineLength;
    s32 option;
    char commandLine[80];
};

// The word search as a system call: its number and its handler.
struct WordSearchCall {
    s32 number;
    s32* (*handler)(s32 value);
    s32 reserved;
};

WordSearchCall g_kernelWordSearchCall = { KERNEL_WORD_SEARCH_SYSCALL, FindKernelWord };
// Two locks, free at first; nothing in the game takes them.
s32 g_librarySemaphore0;
s32 g_librarySemaphore1;

static IopResetPacket g_iopResetPacket __attribute__((aligned(64)));
static u8 g_ttyBuffer[1024] __attribute__((aligned(64)));

// Sends the IOP the command that restarts it with a command line. Returns whether it was sent;
// IsIopResetDone tells when the IOP is back.
s32 SendIopReset(char* commandLine, s32 option)
{
    IopDmaTransfer transfer;
    s32 length;

    StopIopDma();
    s32 iopReceiveBuffer = ReadIopRegister(IOP_REGISTER_SAVED_IOP_ADDRESS);
    g_iopResetPacket.option = option;
    for (length = 0; commandLine[length] != 0; length++) {
        g_iopResetPacket.commandLine[length] = commandLine[length];
    }
    g_iopResetPacket.header.dataAddress = 0;
    g_iopResetPacket.commandLineLength = length;
    g_iopResetPacket.header.command = COMMAND_RESET_IOP;
    g_iopResetPacket.header.dataSize = 0;
    g_iopResetPacket.header.packetSize = sizeof(g_iopResetPacket);
    transfer.src = (s32)&g_iopResetPacket;
    transfer.dst = iopReceiveBuffer;
    transfer.size = sizeof(g_iopResetPacket);
    transfer.mode = IOP_TRANSFER_MODE_PACKET;
    WriteBackDataCacheRange(&g_iopResetPacket, sizeof(g_iopResetPacket));
    WriteIopRegister(IOP_REGISTER_IOP_FLAGS, IOP_FLAG_RESET_DONE);
    if (StartIopDma(&transfer, 1) != 0) {
        // Forget the IOP that is going away: everything is set up again with the new one.
        WriteIopRegister(IOP_REGISTER_IOP_FLAGS, IOP_FLAG_LINK_READY);
        WriteIopRegister(IOP_REGISTER_IOP_FLAGS, IOP_FLAG_CHANNEL_READY);
        WriteIopRegister(IOP_REGISTER_REMOTE_CALLS_READY, 0);
        WriteIopRegister(IOP_REGISTER_SAVED_IOP_ADDRESS, 0);
        return 1;
    }
    return 0;
}

// Whether the IOP is back from its reset.
s32 IsIopResetDone(void)
{
    if ((ReadIopRegister(IOP_REGISTER_IOP_FLAGS) & IOP_FLAG_RESET_DONE) != 0) {
        ClearHeapBaseRecordWord();
        return 1;
    }
    return 0;
}

// Resets the IOP with its loader and the loader's argument, up to 69 characters (the IOP image to
// start). Returns whether the reset was sent.
s32 ResetIop(char* argument)
{
    char commandLine[80];
    char* end = argument;
    const char* prefix = IOP_RESET_LOADER;

    while (*end != 0) {
        end++;
    }
    // Where the whole line would start, its prefix and terminator counted before the argument.
    char* lineStart = argument - sizeof(IOP_RESET_LOADER);
    if ((u32)(end - lineStart) > sizeof(commandLine)) {
        PrintBuffered("too long parameter '%s'\n", argument);
        return 0;
    }
    // Shut the remote calls down before the IOP they talk to goes away.
    InitRemoteCalls(0);
    ShutDownRemoteCalls();
    char* out = commandLine;
    while (*prefix != 0) {
        *out++ = *prefix++;
    }
    while (*argument != 0) {
        *out++ = *argument++;
    }
    *out = 0;
    return SendIopReset(commandLine, 0);
}

// The messages of the IOP's terminal, unused.
extern const char g_ttyPacketSizeText[] = "TTY: packet size larger than expect\n";
extern const char g_ttyReceiveErrorText[] = "TTY: receive error";
extern const char g_ttySendErrorText[] = "TTY: send err %d\n";
extern const char g_ttyWordLengthErrorText[] = "TTY: err ti->wlen=%08x\n";

// Disables interrupts; returns whether they were enabled. An interrupt taken with the di can leave
// them enabled, so it is repeated until Status shows them off.
extern "C" s32 DisableInterrupts(void)
{
    u32 enabled = ReadCop0Status();
    enabled &= COP0_STATUS_EIE;
    if (enabled) {
        do {
            ClearStatusEie();
            SyncPipeline();
        } while (ReadCop0Status() & COP0_STATUS_EIE);
    }
    return enabled != 0;
}

// Enables interrupts; returns whether they already were enabled.
extern "C" s32 EnableInterrupts(void)
{
    u32 enabled = ReadCop0Status() & COP0_STATUS_EIE;
    SetStatusEie();
    return enabled != 0;
}

// Creates the library's two locks.
void CreateLibrarySemaphores(void)
{
    SemaphoreParams first;
    SemaphoreParams second;
    first.maxCount = 1;
    first.initCount = 1;
    second.maxCount = 1;
    second.initCount = 1;
    g_librarySemaphore0 = NewSemaphore(&first);
    g_librarySemaphore1 = NewSemaphore(&second);
}

// Returns the address of the kernel's first word equal to a value.
s32* FindKernelWord(s32 value)
{
    s32* word = (s32*)KERNEL_MEMORY_START;
    while (*word != value) {
        word++;
    }
    return word;
}

// Finds the kernel's table of system call handlers. Installing FindKernelWord as a system call puts
// its address in the table; run as that call, with the kernel's rights, it looks for that very
// entry.
s32 FindSystemCallTable(void)
{
    SetSystemCallHandlerForWordSearch(g_kernelWordSearchCall.number, g_kernelWordSearchCall.handler);
    s32 entry = RunKernelWordSearchSyscall(FindKernelWord);
    return entry - KERNEL_WORD_SEARCH_SYSCALL * (s32)sizeof(s32*);
}

// Sets up the kernel library, before the program's main loop.
extern "C" void InitKernelLibrary()
{
    CreateLibrarySemaphores();
    FindSystemCallTable();
    InstallAlarmPatch();
    StartRequestThread();
    InstallLaunchPatch();
    InstallTlbPatch();
}
