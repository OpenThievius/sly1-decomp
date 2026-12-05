// SPDX-License-Identifier: CC0-1.0
// The kernel library's code from 0x1FA068 to 0x1FA890, built whole as one file between two exact
// edges (config/us/files.tsv); it could be several objects (the leftovers of stripped functions
// between its groups are no evidence either way). It holds the small calls SetUpTlb to
// SignalProcess (TerminateProgram runs the TLB set-up SetUpTlbForMemory through SetUpTlb, then the
// system call stub 4, ExitProgramSyscall) and the request PrintToDebugConsole, then the command channel to
// the IOP: InitCommandChannel sets it up once (the flag g_commandChannelReady: the control record g_commandChannel,
// the table of 32 handler slots g_commandSystemSlots and the 32 words g_commandChannelWords, the receive buffers
// g_commandReceiveBuffer and g_commandReceiveBuffer2, the interrupt handler HandleCommandInterrupt), SetCommandHandler and
// ClearCommandHandler set and clear a command's handler, and SendCommandPacket (through SendCommand and
// SendCommandFromInterrupt) sends a packet by DMA. WriteBackDataCacheRange is original assembly, and the six
// leftovers are LINKER_REMNANT (config/us/original_asm.tsv).
#include "common.h"
#include "asm_func.h"
#include "system.h"
#include "functions/system_calls.h"
#include "functions/tlb.h"
#include "ee_registers.h"

// A command number's top bit: set for the channel's own system commands (their slot number in the
// low bits), clear for the user commands the remote-call layer installs.
#define COMMAND_SYSTEM 0x80000000
#define COMMAND_SYSTEM_SET_IOP_ADDRESS 0   // StoreIopChannelAddress
#define COMMAND_SYSTEM_SET_WORD 1          // StoreChannelWord
#define COMMAND_SYSTEM_SLOT_COUNT 32
#define COMMAND_CHANNEL_WORD_COUNT 32
// The two commands InitCommandChannel sends the IOP [inference: their meaning from the two paths
// that send them]: the IOP's channel already known, or the first contact with the receive buffer.
#define COMMAND_ANNOUNCE (COMMAND_SYSTEM | 0)
#define COMMAND_INIT_CHANNEL (COMMAND_SYSTEM | 2)

// The IOP registers ReadIopRegister and WriteIopRegister reach: 2 holds the IOP's channel address
// once it publishes it, 4 the IOP's flags, and the top-bit ones are kept across an EE restart
// (InitCommandChannel reads the first back to reuse the IOP's address).
#define IOP_REGISTER_IOP_ADDRESS 2
#define IOP_REGISTER_IOP_FLAGS 4
#define IOP_FLAG_CHANNEL_READY 0x20000
#define IOP_REGISTER_SAVED_IOP_ADDRESS 0x80000000
#define IOP_REGISTER_SAVED_EE_ADDRESS 0x80000001

// The packet sizes SendCommandPacket accepts, and its flags.
#define COMMAND_PACKET_MIN_SIZE 0x10
#define COMMAND_PACKET_MAX_SIZE 0x70
#define SEND_FROM_INTERRUPT 1             // start the DMA with the interrupt-handler call
#define SEND_WRITE_BACK_DATA 4            // write the data back from the cache first
// The mode word of the packet's transfer [inference: the IOP is told of its arrival].
#define DMA_TRANSFER_MODE_PACKET 0x44

// The kernel debug service's request that prints a line.
#define DEBUG_SERVICE_PRINT 0x10

struct CommandPacket {
    s32 head[4];
    s32 index;
    s32 value;
};

struct CommandChannel;
typedef void (*CommandHandler)(CommandPacket* packet, CommandChannel* channel);

struct HandlerSlot {
    CommandHandler handler;
    void* arg;
};

// The channel's control record: the receive buffers' uncached addresses, the IOP's address, the
// system and user handler tables, the table of words, and two words no code reads (its label
// is 0x28 bytes).
struct CommandChannel {
    u32 buffer;
    u32 buffer2;
    s32 iop;
    HandlerSlot* system;
    s32 systemCount;
    HandlerSlot* user;
    s32 userCount;
    s32* words;
    s32 f20;
    s32 f24;
};

struct ChannelRequest {
    s32 head[3];
    s32 opt;
    void* buffer;
};

// One transfer of the DMA chain to the IOP: its source, its destination, its size and its mode word.
struct DmaTransfer { s32 src; s32 dst; s32 size; s32 mode; };

// The first words of a command packet: its size in the low byte (and the length of the data that
// goes with it above), the data's address, and the command.
struct PacketHeader { s32 sizeCount; s32 addr; s32 cmd; };

struct ImageEndRecord { s32 word; void* imageEnd; };

// A quadword, moved with lq and sq.
typedef unsigned int Quadword __attribute__((mode(TI)));

extern u8 g_imageEndMarker[];

void ExitProgramSyscall(s32 status);
void CallDebugService(s32 req, void* arg);
extern "C" s32 DisableInterrupts(void);
extern "C" s32 EnableInterrupts(void);
extern "C" void SyncDataCache(s32 a);
void ArmIopDmaChain(void);
s32 ArmIopDmaChainFromInterrupt(void);
s32 AddDmaHandler(s32 cause, void* handler, s32 arg);
s32 RemoveDmaHandler(s32 cause, s32 id);
s32 ReadIopRegister(u32 reg);
u32 WriteIopRegister(u32 reg, u32 value);
s32 StartIopDmaFromInterrupt(DmaTransfer* transfers, s32 n);
extern "C" s32 StartIopDma(DmaTransfer* transfers, s32 n);
s32 SendCommand(u32 cmd, void* packet, s32 size, void* data, s32 addr, s32 count);
s32 HandleCommandInterrupt(s32 cause);
extern "C" void WriteBackDataCacheRange(void* data, s32 size);

static ImageEndRecord g_imageEndRecord = { 0, g_imageEndMarker };
static s32 g_commandChannelReady[2] = { 0, 0 };

static u8 g_commandReceiveBuffer[0x80];
static u8 g_commandReceiveBuffer2[0x40];
static ChannelRequest g_commandRequest;
static s32 g_commandDmaHandlerId;
static CommandChannel g_commandChannel;
static HandlerSlot g_commandSystemSlots[32];
static s32 g_commandChannelWords[32];

// Runs the kernel's TLB set-up (SetUpTlbForMemory); TerminateProgram and the exit path call it
// before leaving.
void SetUpTlb(void)
{
    SetUpTlbForMemory();
}

LINKER_REMNANT(func_001FA070);

// Ends the program with a status: the TLB set-up first, then the kernel's exit call.
extern "C" void TerminateProgram(s32 status)
{
    SetUpTlb();
    ExitProgramSyscall(status);
}

// Clears the first word of a two-word record whose second word points at the end of the program
// image; nothing reads that word, and IsIopResetDone calls this when the IOP has come back from a
// reset.
void ClearImageEndRecordWord(void)
{
    g_imageEndRecord.word = 0;
}

LINKER_REMNANT(func_001FA0B0);

// The program's process id, always 1.
extern "C" s32 GetProcessId(void)
{
    return 1;
}

// Mode 1 terminates the program with status; any other mode does nothing. Returns 0.
extern "C" s32 SignalProcess(s32 mode, s32 status)
{
    if (mode == 1) {
        TerminateProgram(status);
    }
    return 0;
}

LINKER_REMNANT(func_001FA108);

// Hands a NUL-terminated line to the kernel's debug service (its print request, the pointer passed
// by address); BufferOutputChar calls it when a line is complete.
void PrintToDebugConsole(const u8* text)
{
    const u8* textRef = text;
    CallDebugService(DEBUG_SERVICE_PRINT, &textRef);
}

LINKER_REMNANT(func_001FA168);

// Command handler for system command 1: stores the packet's value into the channel's table of 32
// words at the packet's index; the IOP uses these to pass numbers to the EE.
void StoreChannelWord(CommandPacket* packet, CommandChannel* channel)
{
    channel->words[packet->index] = packet->value;
}

// Command handler for system command 0: stores the IOP's address of its channel (the packet's index
// word) in the channel record, where SendCommandPacket takes its DMA destination from.
s32 StoreIopChannelAddress(CommandPacket* packet, CommandChannel* channel)
{
    s32 value = packet->index;
    channel->iop = value;
    return value;
}

// The command channel's word at an index (0 to 31), as the IOP last stored it with command 1;
// InitRemoteCalls reads one.
s32 GetChannelWord(s32 index)
{
    return g_commandChannelWords[index];
}

LINKER_REMNANT(func_001FA1D8);

// Sets up the command channel to the IOP, once (a flag guards it, tested with interrupts off):
// clears the handler table and the 32 words, installs handlers for system commands 0 and 1, clears
// the SIF0 DMA channel's interrupt state, arms the receive chain, installs HandleCommandInterrupt
// on that channel's DMA cause, and then either reuses the IOP's address when it is already known
// (sending COMMAND_ANNOUNCE) or waits for the IOP to publish it, writes both addresses back
// through the IOP registers and sends COMMAND_INIT_CHANNEL with the receive buffer's address.
void InitCommandChannel(void)
{
    s32 i;
    DisableInterrupts();
    if (g_commandChannelReady[0] != 0) {
        EnableInterrupts();
        return;
    }
    g_commandChannelReady[0] = 1;
    // The control record, with uncached addresses of the receive buffers, and the system handlers
    // for commands 0 and 1.
    g_commandChannel.buffer = (u32)g_commandReceiveBuffer | EE_UNCACHED;
    g_commandChannel.buffer2 = (u32)g_commandReceiveBuffer2 | EE_UNCACHED;
    g_commandChannel.systemCount = COMMAND_SYSTEM_SLOT_COUNT;
    g_commandChannel.iop = 0;
    g_commandChannel.system = g_commandSystemSlots;
    g_commandChannel.user = 0;
    g_commandChannel.userCount = 0;
    g_commandChannel.words = g_commandChannelWords;
    for (i = 0; i < COMMAND_SYSTEM_SLOT_COUNT; i++) {
        g_commandSystemSlots[i].handler = 0;
        g_commandSystemSlots[i].arg = 0;
    }
    for (i = 0; i < COMMAND_CHANNEL_WORD_COUNT; i++) {
        g_commandChannelWords[i] = 0;
    }
    g_commandSystemSlots[COMMAND_SYSTEM_SET_IOP_ADDRESS].handler = (CommandHandler)StoreIopChannelAddress;
    g_commandSystemSlots[COMMAND_SYSTEM_SET_WORD].handler = StoreChannelWord;
    g_commandSystemSlots[COMMAND_SYSTEM_SET_IOP_ADDRESS].arg = &g_commandChannel;
    g_commandSystemSlots[COMMAND_SYSTEM_SET_WORD].arg = &g_commandChannel;
    EnableInterrupts();
    // Clear the DMA channel's pending interrupt, arm the receive chain unless it is running, and
    // take its interrupt.
    SyncDataCache(0);
    if ((*(volatile u32*)DMA_STAT & (1 << DMA_CHANNEL_FROM_SIF0)) != 0) {
        *(volatile u32*)DMA_STAT = 1 << DMA_CHANNEL_FROM_SIF0;
    }
    if ((*(volatile u32*)DMA_FROM_SIF0_CHCR & DMA_CHCR_STR) == 0) {
        ArmIopDmaChain();
    }
    g_commandDmaHandlerId = AddDmaHandler(DMA_CHANNEL_FROM_SIF0, (void*)HandleCommandInterrupt, 0);
    EnableDmaInterrupt(DMA_CHANNEL_FROM_SIF0);
    // When the IOP's address is already in its register, reuse it and announce ourselves...
    g_commandChannel.iop = ReadIopRegister(IOP_REGISTER_SAVED_IOP_ADDRESS);
    if (g_commandChannel.iop != 0) {
        g_commandRequest.buffer = g_commandReceiveBuffer;
        SendCommand(COMMAND_ANNOUNCE, &g_commandRequest, sizeof(g_commandRequest), 0, 0, 0);
        return;
    }
    // ...otherwise wait for the IOP to publish it, and give it ours.
    while ((ReadIopRegister(IOP_REGISTER_IOP_FLAGS) & IOP_FLAG_CHANNEL_READY) == 0) {
    }
    g_commandChannel.iop = ReadIopRegister(IOP_REGISTER_IOP_ADDRESS);
    WriteIopRegister(IOP_REGISTER_SAVED_IOP_ADDRESS, g_commandChannel.iop);
    WriteIopRegister(IOP_REGISTER_SAVED_EE_ADDRESS, (u32)&g_commandChannel);
    g_commandRequest.buffer = g_commandReceiveBuffer;
    g_commandRequest.opt = 0;
    SendCommand(COMMAND_INIT_CHANNEL, &g_commandRequest, sizeof(g_commandRequest), 0, 0, 0);
}

// Disables the SIF0 channel's DMA interrupt, removes the channel's handler for it and clears the
// ready flag so InitCommandChannel can run again.
void ShutDownCommandChannel(void)
{
    (void)DisableDmaInterrupt(DMA_CHANNEL_FROM_SIF0);
    (void)RemoveDmaHandler(DMA_CHANNEL_FROM_SIF0, g_commandDmaHandlerId);
    g_commandChannelReady[0] = 0;
}

// Stores a handler and its argument for a command number: a number with the top bit set
// (COMMAND_SYSTEM | N) picks slot N of the system table, any other the user table. The top bit
// falls out of the slot's byte offset (N * 8 in 32 bits). The command's variable then holds the
// table's address: retail adds the two in the argument's register, which `table[cmd]` and a
// separate table pointer (u8* or u32 offset sums) do not give.
extern "C" void SetCommandHandler(s32 cmd, CommandHandler handler, void* arg)
{
    s32 slotOffset = cmd << 3;
    if (cmd < 0) {
        cmd = (s32)g_commandChannel.system;
    } else {
        cmd = (s32)g_commandChannel.user;
    }
    slotOffset += cmd;
    HandlerSlot* slot = (HandlerSlot*)slotOffset;
    slot->handler = handler;
    slot->arg = arg;
}

// Clears a command's handler (top bit set: system table, else user table; the same form as
// SetCommandHandler's); the slot's argument is left as it was.
extern "C" void ClearCommandHandler(s32 cmd)
{
    s32 slotOffset = cmd << 3;
    if (cmd < 0) {
        cmd = (s32)g_commandChannel.system;
    } else {
        cmd = (s32)g_commandChannel.user;
    }
    slotOffset += cmd;
    ((HandlerSlot*)slotOffset)->handler = 0;
}

// Sends a command packet (16 to 0x70 bytes, else returns 0) to the IOP by DMA: stamps the command
// number and size into the packet header, optionally adds a second transfer of count bytes of data
// to the IOP address addr (written back from the cache first with SEND_WRITE_BACK_DATA), and
// starts both transfers in one chain, from an interrupt handler with SEND_FROM_INTERRUPT. Returns
// what the DMA start returns.
s32 SendCommandPacket(u32 cmd, s32 flags, PacketHeader* header, s32 size, void* data, s32 addr, s32 count)
{
    DmaTransfer transfers[2];
    s32 transferCount;
    s32 result;

    if ((u32)(size - COMMAND_PACKET_MIN_SIZE) > COMMAND_PACKET_MAX_SIZE - COMMAND_PACKET_MIN_SIZE) {
        return 0;
    }
    // The data, when there is any, goes first; the header records its size and address.
    transferCount = 0;
    if (count > 0) {
        u8 sizeByte = ((u8*)header)[0];
        transferCount = 1;
        transfers[0].src = (s32)data;
        transfers[0].dst = addr;
        header->addr = addr;
        header->sizeCount = sizeByte | (count << 8);
        transfers[0].size = count;
        transfers[0].mode = 0;
        if (flags & SEND_WRITE_BACK_DATA) {
            WriteBackDataCacheRange(data, count);
        }
    } else {
        header->addr = 0;
        header->sizeCount = ((u8*)header)[0];
    }
    // The packet itself, to the IOP's channel address.
    transfers[transferCount].src = (s32)header;
    transfers[transferCount].dst = g_commandChannel.iop;
    transfers[transferCount].size = size;
    header->cmd = cmd;
    ((u8*)header)[0] = (u8)size;
    transfers[transferCount].mode = DMA_TRANSFER_MODE_PACKET;
    WriteBackDataCacheRange(header, size);
    transferCount++;
    if (flags & SEND_FROM_INTERRUPT) {
        result = StartIopDmaFromInterrupt(transfers, transferCount);
    } else {
        result = StartIopDma(transfers, transferCount);
    }
    return result;
}

// Sends a command packet from normal code, without data being flagged for write-back
// (SendCommandPacket with no flags). BindRemoteService and CallRemoteService send through it.
s32 SendCommand(u32 cmd, void* packet, s32 size, void* data, s32 addr, s32 count)
{
    return SendCommandPacket(cmd, 0, (PacketHeader*)packet, size, data, addr, count);
}

// Sends a command packet from an interrupt handler (SendCommandPacket with SEND_FROM_INTERRUPT);
// AnswerIopCall and AnswerServiceLookup send their replies through it.
s32 SendCommandFromInterrupt(u32 cmd, void* packet, s32 size, void* data, s32 addr, s32 count)
{
    return SendCommandPacket(cmd, SEND_FROM_INTERRUPT, (PacketHeader*)packet, size, data, addr, count);
}

// The DMA interrupt handler of the command channel: with interrupts enabled again, takes the
// packet from the receive buffer (the low byte of its first word is its size; zero when none
// came), frees the buffer, re-arms the DMA chain and runs the handler of the packet's command,
// a system command (the top bit set) or a user one, then ends the handler.
// The receive buffer is written by the DMA channel, so its quadwords are volatile, and the
// stack copy is declared with the same volatile quadword type: retail loads the copy's command
// word again at each use (three `lw 8(sp)`) and leaves the branch's delay slot empty, which
// only a volatile read gives (docs/toolchain/alias-classes.md, "A stack word loaded at each
// use beside an empty branch slot is a volatile read"). The maintainer accepted this placement
// on 2026-11-12: the qualifier belongs to the type of DMA-written data. One
// int holds the size in bytes, then in quadwords, then the command's index, and one pointer
// the handler of either table: each is a variable set several times, which is global-alloc's
// ($a1 and $a2 throughout). As the index it lives beside the table's count in $a0, so the
// quadword count cannot take $a0 and the loop's counter is a copy of it
// (docs/toolchain/alias-classes.md, "One int for a size, a count and an index").
s32 HandleCommandInterrupt(s32 cause)
{
    volatile Quadword copy[7];
    CommandChannel* channel;
    volatile u8* buffer;
    volatile CommandPacket* packet;
    volatile Quadword* source;
    CommandHandler handler;
    s32 sizeOrIndex;
    s32 i;

    EnableInterrupts();
    channel = &g_commandChannel;
    buffer = (volatile u8*)channel->buffer;
    // Copy the packet out of the receive buffer (whole quadwords) and free the buffer.
    sizeOrIndex = buffer[0];
    if (sizeOrIndex == 0) {
        return 0;
    }
    sizeOrIndex = (sizeOrIndex + 15) / 16;
    buffer[0] = 0;
    source = (volatile Quadword*)buffer;
    for (i = 0; i < sizeOrIndex; i++) {
        copy[i] = *source++;
    }
    ArmIopDmaChainFromInterrupt();
    // Run the handler of its command: a system one (top bit set) or a user one.
    packet = (volatile CommandPacket*)copy;
    if (packet->head[2] < 0) {
        sizeOrIndex = packet->head[2] & ~COMMAND_SYSTEM;
        if (sizeOrIndex < channel->systemCount) {
            handler = channel->system[sizeOrIndex].handler;
            if (handler != 0) {
                handler((CommandPacket*)packet, (CommandChannel*)channel->system[sizeOrIndex].arg);
            }
        }
    } else {
        sizeOrIndex = packet->head[2];
        if (sizeOrIndex < channel->userCount) {
            handler = channel->user[sizeOrIndex].handler;
            if (handler != 0) {
                handler((CommandPacket*)packet, (CommandChannel*)channel->user[sizeOrIndex].arg);
            }
        }
    }
    SyncAndEnableInterrupts();
    return 0;
}

ASM_FUNC(func_001FA7D8);

LINKER_REMNANT(func_001FA884);
