// SPDX-License-Identifier: CC0-1.0
// Folds the next word of the code into the code checksum and flags a failure when it ends wrong
// (AdvanceCodeChecksum in movie_player.cpp). PAL: crc, cur and remain sit at 0x14C, 0x150 and
// 0x154 (not 0x138, 0x13C and 0x140).
void AdvanceCodeChecksum(MoviePlayer* self)
{
    if (self->remain > 0) {
        s32 remain = self->remain - 4;
        const u8* table = g_movieCrcTable;
        u8* bytes = self->cur;
        u8* next = bytes + 4;
        u32 crc0 = self->crc;
        u32 crc1, crc2, crc3;

        // (in retail's order, as US's)
        crc1 = Crc32AddByte(table, crc0, bytes[0]);
        self->crc = crc1;
        crc2 = Crc32AddByte(table, crc1, bytes[1]);
        self->crc = crc2;
        self->remain = remain;
        crc3 = Crc32AddByte(table, crc2, bytes[2]);
        self->crc = crc3;
        u32 entry = *(u32*)(table + (((crc3 ^ bytes[3]) & 0xFF) << 2));
        self->cur = next;
        u32 crc = entry ^ (crc3 >> 8);
        self->crc = crc;
        if (remain == 0 && crc != 0) {
            g_movieChecksumFailed = 1;
        }
    }
}
