// SPDX-License-Identifier: CC0-1.0
// The command channel to the IOP (src/sdk/command_channel.cpp): its packets, the numbers of its own
// commands, the registers it shares with the IOP, and the handler type SetCommandHandler takes.
#ifndef COMMAND_CHANNEL_H
#define COMMAND_CHANNEL_H

#include "common.h"

// A command number's top bit: set for the system's commands, clear for the program's own.
#define COMMAND_SYSTEM 0x80000000
#define COMMAND_SET_ADDRESS (COMMAND_SYSTEM | 0)    // the sender's receive buffer, for the packets sent to it
#define COMMAND_SET_WORD (COMMAND_SYSTEM | 1)       // stores a value in the receiver's table of words
#define COMMAND_INIT (COMMAND_SYSTEM | 2)           // the EE is up (CommandPacketHeader::option: a CommandInitStage)
#define COMMAND_RESET_IOP (COMMAND_SYSTEM | 3)      // restarts the IOP with a command line

// What COMMAND_INIT announces.
enum CommandInitStage {
    COMMAND_INIT_CHANNEL = 0,       // the command channel, with its receive buffer
    COMMAND_INIT_REMOTE_CALLS = 1   // the remote calls
};

// The registers ReadIopRegister and WriteIopRegister reach: two of the hardware's, then the words
// the kernel keeps for the two processors while a program runs.
#define IOP_REGISTER_IOP_ADDRESS 2                  // the IOP's receive buffer, once it is up
#define IOP_REGISTER_IOP_FLAGS 4                    // the IOP_FLAG_ bits; writing one clears it
#define IOP_REGISTER_SAVED_IOP_ADDRESS 0x80000000   // the IOP's receive buffer, kept across EE programs
#define IOP_REGISTER_SAVED_EE_ADDRESS 0x80000001    // the EE's control record
#define IOP_REGISTER_REMOTE_CALLS_READY 0x80000002  // nonzero once the remote calls are set up

#define IOP_FLAG_LINK_READY 0x10000
#define IOP_FLAG_CHANNEL_READY 0x20000
#define IOP_FLAG_RESET_DONE 0x40000

// The transfer mode of a command packet: its arrival interrupts the IOP.
#define IOP_TRANSFER_MODE_PACKET 0x44

// The first words of every command packet. A packet may bring a block of data, which a transfer of
// its own puts in the receiver's memory first.
typedef struct CommandPacketHeader {
    u32 packetSize : 8;     // in bytes, the header included
    u32 dataSize : 24;
    s32 dataAddress;        // where the data went, 0 for none
    s32 command;
    s32 option;             // a value for the command
} CommandPacketHeader;

// A packet of COMMAND_SET_ADDRESS, which uses the first word alone, or COMMAND_SET_WORD.
typedef struct CommandPacket {
    CommandPacketHeader header;
    s32 index;
    s32 value;
} CommandPacket;

// Runs a command when its packet arrives, in the interrupt: the packet, and the argument installed
// with the handler (the control record, for the channel's own commands).
struct CommandChannel;
typedef void (*CommandHandler)(CommandPacket* packet, struct CommandChannel* channel);

#endif
