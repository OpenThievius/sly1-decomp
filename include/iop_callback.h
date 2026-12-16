// SPDX-License-Identifier: CC0-1.0
// A callback of an IOP command (src/game/iop_commands.cpp): the reply, and the argument it was
// queued with. Written for this project from what the game's code does.
#ifndef IOP_CALLBACK_H
#define IOP_CALLBACK_H

#include "common.h"

typedef void (*IopCallbackFn)(s32 reply, s64 callbackArg);

#ifdef VERSION_EU
// PAL's InitIopCommandChannels flags, which it also sends the IOP with the shared packet's address.
enum IopChannelsFlag {
    IOP_CHANNELS_DEBUG_PRINTS_OFF = 0x2,    // iop_commands.cpp prints none of its debug messages
};
#endif

#endif
