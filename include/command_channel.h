// SPDX-License-Identifier: CC0-1.0
// The command channel to the IOP (src/sdk/command_channel.cpp): the header every command packet
// begins with, a packet as the handlers of the channel's own commands read it, and the type of a
// handler, which SetCommandHandler installs for a command number (the disc library, the file
// client and the remote calls install theirs: cdvd.c, iop_file_client.cpp, remote_call.cpp).
// C and C++. Written for this project from the game's code.
#ifndef COMMAND_CHANNEL_H
#define COMMAND_CHANNEL_H

#include "common.h"

// The first words of every command packet: its size in the low byte with the length of the data
// sent with it above, the data's IOP address, the command, and a word the sender sets
// (InitCommandChannel's request clears it, InitRemoteCalls' announcement sets it to 1).
typedef struct CommandPacketHeader {
    s32 sizeCount;  // 0x00
    s32 addr;       // 0x04
    s32 cmd;        // 0x08
    s32 option;     // 0x0C: a value the sender sets
} CommandPacketHeader;

// A packet of one of the channel's own commands: the header, then an index and a value
// (StoreChannelWord, StoreIopChannelAddress).
typedef struct CommandPacket {
    CommandPacketHeader header;     // 0x00
    s32 index;                      // 0x10
    s32 value;                      // 0x14
} CommandPacket;

// What runs a command when its packet arrives: the packet and the argument installed with the
// handler (for the channel's own commands its control record).
struct CommandChannel;
typedef void (*CommandHandler)(CommandPacket* packet, struct CommandChannel* channel);

#endif
