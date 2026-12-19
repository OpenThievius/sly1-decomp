// SPDX-License-Identifier: CC0-1.0
// CodeChecksum (descriptor g_codeChecksumClass, 0x6E0 bytes), an object that checks the game's own
// code with a CRC-32: InitCodeChecksum builds the table and sets the range to check,
// UpdateCodeChecksum folds up to 64 words of the range into the sum each time it runs.
//
// Its fields follow PlacedObject's and end at the size its descriptor gives; the pads keep every
// field at its offset.
#ifndef CODE_CHECKSUM_H
#define CODE_CHECKSUM_H

#include "placed_object.h"

#define CODE_CHECKSUM_TABLE_COUNT 256       // CodeChecksum::table: one entry per byte value

struct CodeChecksum : PlacedObject {
    u32 crc;                // the running sum, 0xFFFFFFFF at the start
    union {
        s32 start;          // where the range starts (InitCodeChecksum sets it)
        u32* cursor;        // the next word to fold in (UpdateCodeChecksum)
    };
    union {
        s32 length;         // the range's byte count, which InitCodeChecksum sets (g_codeChecksumLength)
        s32 remaining;      // the bytes left (UpdateCodeChecksum)
    };
    u32 table[CODE_CHECKSUM_TABLE_COUNT]; // the CRC-32 table (polynomial 0xEDB88320)
    u8 reserved[4];
};

typedef char check_CodeChecksum[sizeof(CodeChecksum) == 0x6E0 ? 1 : -1];

#endif
