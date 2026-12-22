// SPDX-License-Identifier: CC0-1.0
// The kernel library's program and signal calls, its debug console, and the command channel: the
// EE and the IOP send each other small counted packets by DMA, and an interrupt handler runs the
// function installed for each packet that arrives. The remote calls (remote_call.cpp) and the
// disc, file and memory card clients are built on it.
#include "common.h"
#include "system.h"
#include "functions/system_calls.h"
#include "functions/tlb.h"
#include "functions/command_channel.h"
#include "functions/iop_reset.h"
#include "ee_registers.h"
#include "iop_dma_transfer.h"
#include "command_channel.h"
#include "kernel_calls.h"
#include "link_symbols.h"

#define COMMAND_SYSTEM_SLOT_COUNT 32
#define COMMAND_CHANNEL_WORD_COUNT 32
#define COMMAND_NUMBER(command) ((command) & ~COMMAND_SYSTEM)   // a command's index in its handler table

// The packet sizes SendCommandPacket accepts, and its flags.
#define COMMAND_PACKET_MIN_SIZE 16
#define COMMAND_PACKET_MAX_SIZE 112
#define SEND_FROM_INTERRUPT 1             // start the DMA with the interrupt handlers' call
#define SEND_WRITE_BACK_DATA 4            // write the data back from the cache first

// The kernel debug service's request that prints a line.
#define DEBUG_SERVICE_PRINT 0x10

// One slot of a handler table: the handler of a command and the argument it is given.
struct HandlerSlot {
    CommandHandler handler;
    void* arg;
};

// The channel's control record. Its address is given to the IOP.
struct CommandChannel {
    u32 receiveBuffer;          // uncached address of g_commandReceiveBuffer
    u32 unusedBuffer;           // uncached address of g_unusedCommandBuffer
    s32 iopReceiveBuffer;       // where packets for the IOP go
    HandlerSlot* systemHandlers;
    s32 systemHandlerCount;
    HandlerSlot* userHandlers;
    s32 userHandlerCount;
    s32* words;                 // what the IOP stored with COMMAND_SET_WORD
    s32 reserved[2];
};

// The packet of COMMAND_SET_ADDRESS and COMMAND_INIT: the header and the EE's receive buffer.
struct ChannelAddressPacket {
    CommandPacketHeader header;
    void* receiveBuffer;
};

// The heap's record: a word cleared when the IOP comes back from a reset, and the heap's base.
struct HeapBaseRecord { s32 word; void* heapBase; };

// A quadword, moved with lq and sq.
typedef unsigned int Quadword __attribute__((mode(TI)));

static HeapBaseRecord g_heapBaseRecord = { 0, g_heapBase };
static s32 g_commandChannelReady = 0;

static u8 g_commandReceiveBuffer[128];
static u8 g_unusedCommandBuffer[64];
static ChannelAddressPacket g_channelAddressPacket;
static s32 g_commandDmaHandlerId;
static CommandChannel g_commandChannel;
static HandlerSlot g_commandSystemHandlers[COMMAND_SYSTEM_SLOT_COUNT];
static s32 g_commandChannelWords[COMMAND_CHANNEL_WORD_COUNT];

// Sets the TLB up for the machine's memory.
void SetUpTlb(void)
{
    SetUpTlbForMemory();
}

// Ends the program with a status.
extern "C" void TerminateProgram(s32 status)
{
    SetUpTlb();
    ExitProgramSyscall(status);
}

// Clears the heap record's word, once the IOP is back from a reset.
void ClearHeapBaseRecordWord(void)
{
    g_heapBaseRecord.word = 0;
}

// The program is the only process.
#define PROGRAM_PROCESS_ID 1

// The program's process id.
extern "C" s32 GetProcessId(void)
{
    return PROGRAM_PROCESS_ID;
}

// Sends a signal to a process: the program ends with the signal as its status, any other process
// id does nothing. Returns 0.
extern "C" s32 SignalProcess(s32 processId, s32 signal)
{
    if (processId == PROGRAM_PROCESS_ID) {
        TerminateProgram(signal);
    }
    return 0;
}

// Prints a line through the kernel's debug service, which takes the pointer by address.
void PrintToDebugConsole(const u8* text)
{
    CallDebugService(DEBUG_SERVICE_PRINT, &text);
}

// The handler of COMMAND_SET_WORD.
void StoreChannelWord(CommandPacket* packet, CommandChannel* channel)
{
    channel->words[packet->index] = packet->value;
}

// The handler of COMMAND_SET_ADDRESS: where SendCommandPacket sends its packets from now on.
void StoreIopChannelAddress(CommandPacket* packet, CommandChannel* channel)
{
    channel->iopReceiveBuffer = packet->index;
}

// The word at an index (0 to 31) of the channel's table, as the IOP last stored it.
s32 GetChannelWord(s32 index)
{
    return g_commandChannelWords[index];
}

// Sets up the command channel to the IOP; later calls do nothing. Waits for the IOP's side to come
// up unless an earlier program already met it.
void InitCommandChannel(void)
{
    s32 i;
    DisableInterrupts();
    if (g_commandChannelReady != 0) {
        EnableInterrupts();
        return;
    }
    g_commandChannelReady = 1;
    g_commandChannel.receiveBuffer = (u32)g_commandReceiveBuffer | EE_UNCACHED;
    g_commandChannel.unusedBuffer = (u32)g_unusedCommandBuffer | EE_UNCACHED;
    g_commandChannel.systemHandlerCount = COMMAND_SYSTEM_SLOT_COUNT;
    g_commandChannel.iopReceiveBuffer = 0;
    g_commandChannel.systemHandlers = g_commandSystemHandlers;
    g_commandChannel.userHandlers = NULL;
    g_commandChannel.userHandlerCount = 0;
    g_commandChannel.words = g_commandChannelWords;
    for (i = 0; i < COMMAND_SYSTEM_SLOT_COUNT; i++) {
        g_commandSystemHandlers[i].handler = NULL;
        g_commandSystemHandlers[i].arg = NULL;
    }
    for (i = 0; i < COMMAND_CHANNEL_WORD_COUNT; i++) {
        g_commandChannelWords[i] = 0;
    }
    g_commandSystemHandlers[COMMAND_NUMBER(COMMAND_SET_ADDRESS)].handler = StoreIopChannelAddress;
    g_commandSystemHandlers[COMMAND_NUMBER(COMMAND_SET_WORD)].handler = StoreChannelWord;
    g_commandSystemHandlers[COMMAND_NUMBER(COMMAND_SET_ADDRESS)].arg = &g_commandChannel;
    g_commandSystemHandlers[COMMAND_NUMBER(COMMAND_SET_WORD)].arg = &g_commandChannel;
    EnableInterrupts();
    // Clear the receiving DMA channel's pending interrupt, arm the channel unless it is running, and
    // take its interrupt.
    SyncCache(CACHE_WRITE_BACK_DATA);
    if ((EE_REGISTER(DMA_STAT) & (1 << DMA_CHANNEL_FROM_SIF0)) != 0) {
        EE_REGISTER(DMA_STAT) = 1 << DMA_CHANNEL_FROM_SIF0;
    }
    if ((EE_REGISTER(DMA_FROM_SIF0_CHCR) & DMA_CHCR_STR) == 0) {
        ArmIopDmaChain();
    }
    g_commandDmaHandlerId = AddDmaHandler(DMA_CHANNEL_FROM_SIF0, (void*)HandleCommandInterrupt, 0);
    EnableDmaInterrupt(DMA_CHANNEL_FROM_SIF0);
    // An IOP that an earlier program met only needs this program's receive buffer.
    g_commandChannel.iopReceiveBuffer = ReadIopRegister(IOP_REGISTER_SAVED_IOP_ADDRESS);
    if (g_commandChannel.iopReceiveBuffer != 0) {
        g_channelAddressPacket.receiveBuffer = g_commandReceiveBuffer;
        SendCommand(COMMAND_SET_ADDRESS, &g_channelAddressPacket, sizeof(g_channelAddressPacket), NULL, 0, 0);
        return;
    }
    // Otherwise wait for its receive buffer's address, keep it, and announce this side.
    while ((ReadIopRegister(IOP_REGISTER_IOP_FLAGS) & IOP_FLAG_CHANNEL_READY) == 0) {
    }
    g_commandChannel.iopReceiveBuffer = ReadIopRegister(IOP_REGISTER_IOP_ADDRESS);
    WriteIopRegister(IOP_REGISTER_SAVED_IOP_ADDRESS, g_commandChannel.iopReceiveBuffer);
    WriteIopRegister(IOP_REGISTER_SAVED_EE_ADDRESS, (u32)&g_commandChannel);
    g_channelAddressPacket.receiveBuffer = g_commandReceiveBuffer;
    g_channelAddressPacket.header.option = COMMAND_INIT_CHANNEL;
    SendCommand(COMMAND_INIT, &g_channelAddressPacket, sizeof(g_channelAddressPacket), NULL, 0, 0);
}

// Stops receiving packets, so that InitCommandChannel can run again.
void ShutDownCommandChannel(void)
{
    DisableDmaInterrupt(DMA_CHANNEL_FROM_SIF0);
    RemoveDmaHandler(DMA_CHANNEL_FROM_SIF0, g_commandDmaHandlerId);
    g_commandChannelReady = 0;
}

// Installs a command's handler and the argument it is given.
extern "C" void SetCommandHandler(s32 command, CommandHandler handler, void* arg)
{
    if (command < 0) {
        g_commandChannel.systemHandlers[COMMAND_NUMBER(command)].handler = handler;
        g_commandChannel.systemHandlers[COMMAND_NUMBER(command)].arg = arg;
    } else {
        g_commandChannel.userHandlers[command].handler = handler;
        g_commandChannel.userHandlers[command].arg = arg;
    }
}

// Removes a command's handler; its argument stays.
extern "C" void ClearCommandHandler(s32 command)
{
    if (command < 0) {
        g_commandChannel.systemHandlers[COMMAND_NUMBER(command)].handler = NULL;
    } else {
        g_commandChannel.userHandlers[command].handler = NULL;
    }
}

// Sends a command packet to the IOP, and before it dataSize bytes of data to the IOP address
// iopAddress when there are any. Fills in the packet's header. Returns the transfer's id, or 0 for
// a packet too small or too large.
s32 SendCommandPacket(u32 command, s32 flags, CommandPacketHeader* header, s32 packetSize, void* data, s32 iopAddress,
                      s32 dataSize)
{
    IopDmaTransfer transfers[2];

    if (packetSize < COMMAND_PACKET_MIN_SIZE || packetSize > COMMAND_PACKET_MAX_SIZE) {
        return 0;
    }
    s32 transferCount = 0;
    if (dataSize > 0) {
        transferCount = 1;
        transfers[0].src = (s32)data;
        transfers[0].dst = iopAddress;
        header->dataAddress = iopAddress;
        header->dataSize = dataSize;
        transfers[0].size = dataSize;
        transfers[0].mode = 0;
        if (flags & SEND_WRITE_BACK_DATA) {
            WriteBackDataCacheRange(data, dataSize);
        }
    } else {
        header->dataAddress = 0;
        header->dataSize = 0;
    }
    transfers[transferCount].src = (s32)header;
    transfers[transferCount].dst = g_commandChannel.iopReceiveBuffer;
    transfers[transferCount].size = packetSize;
    header->command = command;
    header->packetSize = packetSize;
    transfers[transferCount].mode = IOP_TRANSFER_MODE_PACKET;
    WriteBackDataCacheRange(header, packetSize);
    transferCount++;
    if (flags & SEND_FROM_INTERRUPT) {
        return StartIopDmaFromInterrupt(transfers, transferCount);
    }
    return StartIopDma(transfers, transferCount);
}

// Sends a command packet from a thread; the data is not written back from the cache.
s32 SendCommand(u32 command, void* packet, s32 packetSize, void* data, s32 iopAddress, s32 dataSize)
{
    return SendCommandPacket(command, 0, (CommandPacketHeader*)packet, packetSize, data, iopAddress, dataSize);
}

// Sends a command packet from an interrupt handler.
s32 SendCommandFromInterrupt(u32 command, void* packet, s32 packetSize, void* data, s32 iopAddress, s32 dataSize)
{
    return SendCommandPacket(command, SEND_FROM_INTERRUPT, (CommandPacketHeader*)packet, packetSize, data, iopAddress, dataSize);
}

// The receiving DMA channel's interrupt handler: takes the packet out of the receive buffer, frees
// the buffer for the next one and runs the handler of the packet's command. The buffer is written
// by the DMA, so it and the copy are volatile.
s32 HandleCommandInterrupt(s32 cause)
{
    volatile Quadword copy[COMMAND_PACKET_MAX_SIZE / sizeof(Quadword)];

    EnableInterrupts();
    CommandChannel* channel = &g_commandChannel;
    // Copy the packet out of the buffer, and free it by clearing its size.
    volatile u8* buffer = (volatile u8*)channel->receiveBuffer;
    s32 n = buffer[0];      // the packet's size, in bytes then in quadwords, then its command's number
    if (n == 0) {
        return 0;
    }
    n = (n + 15) / 16;
    buffer[0] = 0;
    volatile Quadword* source = (volatile Quadword*)buffer;
    for (s32 i = 0; i < n; i++) {
        copy[i] = *source++;
    }
    ArmIopDmaChainFromInterrupt();

    CommandHandler handler;
    volatile CommandPacket* packet = (volatile CommandPacket*)copy;
    if (packet->header.command < 0) {
        n = COMMAND_NUMBER(packet->header.command);
        if (n < channel->systemHandlerCount) {
            handler = channel->systemHandlers[n].handler;
            if (handler) {
                handler((CommandPacket*)packet, (CommandChannel*)channel->systemHandlers[n].arg);
            }
        }
    } else {
        n = packet->header.command;
        if (n < channel->userHandlerCount) {
            handler = channel->userHandlers[n].handler;
            if (handler) {
                handler((CommandPacket*)packet, (CommandChannel*)channel->userHandlers[n].arg);
            }
        }
    }
    SyncAndEnableInterrupts();
    return 0;
}
