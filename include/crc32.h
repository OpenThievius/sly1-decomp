// SPDX-License-Identifier: CC0-1.0
// The reflected CRC-32 (zlib's) the game checks its own code with, in several places: the code checksum
// object (code_checksum.cpp), the background check (world_update.cpp), the movie player
// (movie_player.cpp) and the frame's draw (render_frame.cpp). Each has its own table and starts at its
// own address; a whole range of code ends with the word that brings the CRC to 0. The disc check takes
// a sector's CRC with it too (disc_access.cpp).
#ifndef CRC32_H
#define CRC32_H

#include "common.h"

#define CRC32_POLYNOMIAL 0xEDB88320     // the reflected CRC-32 polynomial
#define CRC32_INITIAL 0xFFFFFFFF        // a running CRC's start
#define CRC32_TABLE_COUNT 256           // the entries of a table, one for each byte value
#define CODE_START_ADDRESS 0x00100000   // where the executable is loaded: the checksummed code's base

// Fills in a table: at each byte value, its CRC after eight shifts. A table's words are passed as bytes, here and below.
static inline void BuildCrc32Table(u8* table)
{
    for (s32 byte = 0; byte < CRC32_TABLE_COUNT; byte++) {
        u32 crc = byte;
        for (s32 bit = 0; bit < 8; bit++) {
            if (crc & 1) {
                crc = (crc >> 1) ^ CRC32_POLYNOMIAL;
            } else {
                crc >>= 1;
            }
        }
        *(u32*)(table + (byte << 2)) = crc;
    }
}

// Adds a byte (the low 8 bits of byte) to a CRC through its table (BuildCrc32Table).
static inline u32 Crc32AddByte(const u8* table, u32 crc, u32 byte)
{
    return *(u32*)(table + (((crc ^ byte) & 0xFF) << 2)) ^ (crc >> 8);
}

// Adds a word to crc, its low byte first.
static inline void Crc32AddWord(const u8* table, u32& crc, u32 word)
{
    crc = Crc32AddByte(table, crc, word);
    crc = Crc32AddByte(table, crc, word >> 8);
    crc = Crc32AddByte(table, crc, word >> 16);
    crc = Crc32AddByte(table, crc, word >> 24);
}

#endif
