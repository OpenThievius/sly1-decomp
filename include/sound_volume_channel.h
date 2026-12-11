// SPDX-License-Identifier: CC0-1.0
// The IOP's volume channels the game sets by number (SetIopVolumeChannel, iop_commands.cpp).
// Written for this project from what retail's code does.
#ifndef SOUND_VOLUME_CHANNEL_H
#define SOUND_VOLUME_CHANNEL_H

// The master volume channel [inference: it covers all the game's sound]: SetIopVolumeChannel8
// sets it (ReloadLevel mutes it, ResetVolumeChannelFactors restores it), and a playing movie
// turns it down to half (StartMovieStream, StopMovieStream). Channel 8, PAL's 16.
#ifdef VERSION_EU
#define IOP_VOLUME_CHANNEL_MASTER 16
#else
#define IOP_VOLUME_CHANNEL_MASTER 8
#endif

#endif
