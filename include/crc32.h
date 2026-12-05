// SPDX-License-Identifier: CC0-1.0
// The reflected CRC-32 (zlib's) the game checks its own code with: the code checksum object
// (placed_object.cpp), the warp menu's background memory checksum (warp_menu.cpp), the movie
// player's (movie_player.cpp) and the render frames' (render_frame.cpp). Each builds its own
// 256-entry table and runs over the executable's code from a start of its own; a whole code
// range ends with the word that brings the CRC to 0. Written for this project.
#ifndef CRC32_H
#define CRC32_H

#include "common.h"

#define CRC32_POLYNOMIAL 0xEDB88320     // the reflected CRC-32 polynomial
#define CRC32_INITIAL 0xFFFFFFFF        // a running CRC's start
#define CODE_START_ADDRESS 0x00100000   // where the executable is loaded: the checksummed code's base

// One byte (the low 8 bits of byte) added to a reflected CRC-32 through a 256-entry table of u32,
// read as bytes with the offsets scaled by hand (indexing the u32 table changes the code).
static inline u32 Crc32AddByte(const u8* table, u32 crc, u32 byte)
{
    return *(u32*)(table + (((crc ^ byte) & 0xFF) << 2)) ^ (crc >> 8);
}

#endif
