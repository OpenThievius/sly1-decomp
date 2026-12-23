// SPDX-License-Identifier: CC0-1.0
// The checksum of the game's own code (code_checksum.h), added to a few words a frame.
#include "common.h"
#include "crc32.h"
#include "functions/base_object.h"
#include "code_checksum.h"
#include "base_object.h"
#include "functions/placed_object.h"
#include "functions/code_checksum.h"
#include "link_symbols.h"

#define CODE_CHECKSUM_START (CODE_START_ADDRESS + 0x18) // the first address checksummed
#define CODE_CHECKSUM_WORDS_PER_FRAME 64

// Whether the game's code was found changed (UpdateCodeChecksum); only the first word is used.
s32 g_checksumMismatch[4];

// Starts the checksum of the game's code (g_codeChecksumLength bytes of it) and builds its CRC table.
void InitCodeChecksum(CodeChecksum* self)
{
    InitPlacedObject(self);
    self->cursor = (u32*)CODE_CHECKSUM_START;
    self->remaining = (s32)g_codeChecksumLength;
    self->crc = CRC32_INITIAL;
    // The table entry of each byte value: its CRC after eight shifts
    for (s32 byte = 0; byte < CODE_CHECKSUM_TABLE_COUNT; byte++) {
        u32 crc = byte;
        for (s32 bit = 0; bit < 8; bit++) {
            if (crc & 1) {
                crc = (crc >> 1) ^ CRC32_POLYNOMIAL;
            } else {
                crc >>= 1;
            }
        }
        self->table[byte] = crc;
    }
}

// Adds more of the game's code to the checksum, a few words each frame. The range ends on the word that
// brings the CRC to 0, so any other result means the code was changed: the script is told.
void UpdateCodeChecksum(CodeChecksum* self, f32 dt)
{
    if (self->remaining) {
        s32 bytesLeft = self->remaining;
        u32* cursor = self->cursor;
        u32 crc = self->crc;
        const u8* table = (const u8*)self->table;
        s32 words = 0;
        // A byte at a time through the table, the low byte first
        while (bytesLeft > 0) {
            Crc32AddWord(table, crc, *cursor);
            words++;
            bytesLeft -= sizeof(*cursor);
            cursor++;
            if (words >= CODE_CHECKSUM_WORDS_PER_FRAME) {
                break;
            }
        }
        self->cursor = cursor;
        self->crc = crc;
        self->remaining = bytesLeft;
        // Done: a CRC other than 0 means the code was changed
        if (!bytesLeft && crc) {
            g_checksumMismatch[0] = 1;
            TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
        }
    }
}
