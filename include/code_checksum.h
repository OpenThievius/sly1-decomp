// SPDX-License-Identifier: CC0-1.0
// Class 0x6B (descriptor g_codeChecksumClass, 0x6E0 bytes), an object that checks the game's own code
// with a CRC-32: InitCodeChecksum builds the table and sets the range to check, UpdateCodeChecksum
// folds up to 64 words of the range into the sum each time it runs. Written for this project
// from what retail's code does (matching/config/us/classes.tsv).
//
// Its fields follow class 0x02's and end at the size its descriptor gives; the pads keep every
// field at its retail offset.
#ifndef CODE_CHECKSUM_H
#define CODE_CHECKSUM_H

#include "placed_object.h"

struct CodeChecksum : PlacedObject {
    u32 crc;                // 0x2D0: the running sum, 0xFFFFFFFF at the start
    union {
        s32 start;          // 0x2D4: where the range starts (InitCodeChecksum sets it)
        u32* cursor;        // 0x2D4: the next word to fold in (UpdateCodeChecksum)
    };
    union {
        s32 length;         // 0x2D8: the range's byte count, which InitCodeChecksum sets (g_codeChecksumLength)
        s32 remaining;      // 0x2D8: the bytes left (UpdateCodeChecksum)
    };
    u32 table[256];         // 0x2DC: the CRC-32 table (polynomial 0xEDB88320)
    u8 pad6DC[0x6E0 - 0x6DC];
};

typedef char check_CodeChecksum[sizeof(CodeChecksum) == 0x6E0 ? 1 : -1];

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void InitCodeChecksum(CodeChecksum* self);                       // class 0x6B's init method
void UpdateCodeChecksum(CodeChecksum* self, f32 dt);             // class 0x6B's update method

#endif
