// SPDX-License-Identifier: CC0-1.0
// CodeChecksum (descriptor g_codeChecksumClass, 0x6E0 bytes), an object that checks the game's own code
// with a CRC-32, a few words a frame.
#ifndef CODE_CHECKSUM_H
#define CODE_CHECKSUM_H

#include "placed_object.h"

#define CODE_CHECKSUM_TABLE_COUNT 256       // an entry for each value of a byte

struct CodeChecksum : PlacedObject {
    u32 crc;                // of the words so far
    u32* cursor;            // the next word to add
    s32 remaining;          // the bytes left
    u32 table[CODE_CHECKSUM_TABLE_COUNT]; // of CRC32_POLYNOMIAL
    u8 reserved[4];
};

typedef char check_CodeChecksum[sizeof(CodeChecksum) == 0x6E0 ? 1 : -1];

#endif
