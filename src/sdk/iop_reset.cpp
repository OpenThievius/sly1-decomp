// SPDX-License-Identifier: CC0-1.0
// The kernel library's reset of the IOP and its set-ups. SendIopReset sends the IOP a reset
// command (0x80000003) with its argument in the packet g_iopResetPacket and waits for the IOP to come
// back; IsIopResetDone tells whether it has; ResetIop resets it with "rom0:UDNL " followed by
// an argument of up to 69 characters. DisableInterrupts and EnableInterrupts
// disable and enable the interrupts. CreateLibrarySemaphores creates two semaphores (g_librarySemaphore0,
// g_librarySemaphore1); FindSystemCallTable installs FindKernelWord, which finds a word in the kernel's memory,
// as the system call g_kernelWordSearchCall names (0x83), through the file-local system call stubs
// SetSystemCallHandlerForWordSearch (0x74) and RunKernelWordSearchSyscall (0x83), and uses it to find the kernel's
// table of system call handlers; InitKernelLibrary runs the library's set-ups. Its data includes
// four "TTY:" messages no code reads.
#include "common.h"
#include "system.h"
#include "semaphore_params.h"
#include "iop_dma_transfer.h"
#include "functions/command_channel.h"
#include "functions/formatted_output.h"
#include "functions/patch_installer_1.h"
#include "functions/patch_installer_2.h"
#include "functions/patch_installer_3.h"
#include "functions/remote_call.h"
#include "functions/request_thread.h"
#include "functions/iop_reset.h"
#include "kernel_calls.h"

// The registers this file shares with the IOP, their status bits, the reset command and the
// transfer's flags, named for what this file does with them.
enum {
    IOP_REG_STATUS = 4,                        // status bits the IOP sets (IsIopResetDone polls it)
    IOP_REG_RECEIVE_BUFFER = (s32)0x80000000,  // where the IOP receives commands
    IOP_REG_CALLS_READY = (s32)0x80000002      // nonzero once the remote calls are set up
};
enum {
    IOP_STATUS_LINK_READY = 0x10000,     // cleared after a reset so the link is set up again
    IOP_STATUS_COMMANDS_READY = 0x20000, // likewise for the command channel
    IOP_STATUS_RESET_DONE = 0x40000      // the IOP is back from the reset
};
#define IOP_COMMAND_RESET ((s32)0x80000003)
#define IOP_TRANSFER_MODE_RESET 0x44 // the flags the reset packet's transfer is sent with
#define IOP_RESET_PACKET_SIZE 104  // the header, the length, the option and 80 bytes of text
#define IOP_RESET_LOADER "rom0:UDNL " // the IOP's loader, the start of a reset's command line
#define KERNEL_MEMORY_START 0x80000000 // where FindKernelWord starts looking
#define KERNEL_WORD_SEARCH_SYSCALL 0x83 // the system call FindKernelWord is installed as
#define COMMAND_HEADER_WITHOUT_DATA_SIZE 0xFFFFFFFF000000FFULL // the header doubleword less bytes 1 to 3, the data's length

// The reset command: the channel's header, the command, the argument's length and the argument
// (the 0x68 bytes sent), then the rest of the label, which no code reads. Its header is
// include/command_channel.h's CommandPacketHeader, kept here as one doubleword with its words and
// its size byte: SendIopReset clears the data length in a read-modify-write of the doubleword.
struct IopResetCommand {
    union {
        u64 hdr;
        s32 words[2];
        u8 packetSize; // the header's first byte
    };
    s32 cmd;
    s32 reserved;
    s32 len;      // the argument's length
    void* option; // the second argument
    u8 text[80];
    u8 rest[1048];
};

// Two semaphore parameter records declared together, eight words apart.
struct SemaphoreParamsPair {
    SemaphoreParams first;
    u8 reserved[8];
    SemaphoreParams second;
};

// A system call to install: its number and its handler.
struct SyscallEntry {
    s32 num;
    s32* (*handler)(s32 value);
    u8 reserved[4];
};

SyscallEntry g_kernelWordSearchCall = { KERNEL_WORD_SEARCH_SYSCALL, FindKernelWord };
s32 g_librarySemaphore0;
s32 g_librarySemaphore1;

static IopResetCommand g_iopResetPacket __attribute__((aligned(64)));

// Sends the IOP the reset command 0x80000003 with its argument in a packet by DMA and waits for the
// IOP to come back.
s32 SendIopReset(char* text, void* option)
{
    IopDmaTransfer transfer;
    s32 textLength;

    // Stop the transfers to the IOP and find the IOP's receive buffer
    StopIopDma(text, option);
    s32 iopBuffer = ReadIopRegister(IOP_REG_RECEIVE_BUFFER);
    // Build the packet: the option, the text and its length, the reset command, a size of 0x68
    g_iopResetPacket.option = option;
    for (textLength = 0; text[textLength] != 0; textLength++) {
        g_iopResetPacket.text[textLength] = (u8)text[textLength];
    }
    g_iopResetPacket.words[1] = 0;
    g_iopResetPacket.len = textLength;
    g_iopResetPacket.cmd = IOP_COMMAND_RESET;
    // The header's packet size (byte 0) and no extra data (bytes 1 to 3)
    g_iopResetPacket.hdr &= COMMAND_HEADER_WITHOUT_DATA_SIZE;
    g_iopResetPacket.packetSize = IOP_RESET_PACKET_SIZE;
    // Clear the flag IsIopResetDone polls and send the packet to the IOP's buffer in one DMA
    // transfer; once it is queued, clear the ready flags so the links are set up again
    transfer.src = (s32)&g_iopResetPacket;
    transfer.dst = iopBuffer;
    transfer.size = IOP_RESET_PACKET_SIZE;
    transfer.mode = IOP_TRANSFER_MODE_RESET;
    WriteBackDataCacheRange(&g_iopResetPacket, IOP_RESET_PACKET_SIZE);
    WriteIopRegister(IOP_REG_STATUS, IOP_STATUS_RESET_DONE);
    if (StartIopDma(&transfer, 1) != 0) {
        WriteIopRegister(IOP_REG_STATUS, IOP_STATUS_LINK_READY);
        WriteIopRegister(IOP_REG_STATUS, IOP_STATUS_COMMANDS_READY);
        WriteIopRegister(IOP_REG_CALLS_READY, 0);
        WriteIopRegister(IOP_REG_RECEIVE_BUFFER, 0);
        return 1;
    }
    return 0;
}

// Tells whether the IOP has come back from a reset, from a register shared with it (LoadIopModules
// polls it).
s32 IsIopResetDone(void)
{
    if ((ReadIopRegister(IOP_REG_STATUS) & IOP_STATUS_RESET_DONE) != 0) {
        ClearHeapBaseRecordWord();
        return 1;
    }
    return 0;
}

// Resets the IOP with "rom0:UDNL " followed by an argument of up to 69 characters after shutting
// the remote calls down (LoadIopModules resets it with the IOP image).
s32 ResetIop(char* argument)
{
    char commandLine[80];
    char* end = argument;
    const char* prefix = IOP_RESET_LOADER;

    // The command line is the prefix and the argument: refuse one too long for the buffer
    while (*end != 0) {
        end++;
    }
    char* base = argument - sizeof(IOP_RESET_LOADER);
    if ((u32)(end - base) > sizeof(commandLine)) {
        PrintBuffered("too long parameter '%s'\n", argument);
        return 0;
    }
    // Shut the remote calls down before the IOP they talk to goes away
    InitRemoteCalls(0);
    ShutDownRemoteCalls();
    char* write = commandLine;
    while (*prefix != 0) {
        *write++ = *prefix++;
    }
    while (*argument != 0) {
        *write++ = *argument++;
    }
    *write = 0;
    return SendIopReset(commandLine, NULL);
}

// The messages of the IOP's terminal, which no code reads.
extern const char g_ttyPacketSizeText[] = "TTY: packet size larger than expect\n";
extern const char g_ttyReceiveErrorText[] = "TTY: receive error";
extern const char g_ttySendErrorText[] = "TTY: send err %d\n";
extern const char g_ttyWordLengthErrorText[] = "TTY: err ti->wlen=%08x\n";

// Disables interrupts and returns 1 if they were enabled, 0 if they already were not. It repeats
// di, waits for it with sync.p and reads Status again until EIE reads clear [inference: a di can
// be lost when an interrupt is taken at the same moment].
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

// Enables interrupts and returns 1 if they already were enabled, 0 if they were not.
extern "C" s32 EnableInterrupts(void)
{
    u32 enabled = ReadCop0Status() & COP0_STATUS_EIE;
    SetStatusEie();
    return enabled != 0;
}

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
    s32* word = (s32*)KERNEL_MEMORY_START;
    while (*word != value)
        word++;
    return word;
}

// Installs FindKernelWord as the system call g_kernelWordSearchCall names (0x83), runs it on its
// own address and returns the word found less 0x20C (0x83 four-byte entries); InitKernelLibrary
// ignores it. [inference: the first kernel word holding that address is call 0x83's entry in
// the kernel's table of system call handlers, which the kernel has just written, so the result
// is the start of that table.]
s32 FindSystemCallTable(void)
{
    SetSystemCallHandlerForWordSearch(g_kernelWordSearchCall.num, g_kernelWordSearchCall.handler);
    s32 found = RunKernelWordSearchSyscall(FindKernelWord);
    return found - KERNEL_WORD_SEARCH_SYSCALL * (s32)sizeof(s32*);
}

// Sets up the EE kernel library: its two semaphores, the word-search system call, the three kernel
// patches and the request thread. The program's entry runs it once, before RunMainLoop.
extern "C" void InitKernelLibrary()
{
    CreateLibrarySemaphores();
    FindSystemCallTable();
    InstallFirstKernelPatch();
    StartRequestThread();
    InstallSecondKernelPatch();
    InstallThirdKernelPatch();
}
