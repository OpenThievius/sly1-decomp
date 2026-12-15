// SPDX-License-Identifier: CC0-1.0
// The texture upload packet records.
#ifndef TEXTURE_UPLOAD_PACKET_H
#define TEXTURE_UPLOAD_PACKET_H

#include "common.h"
#include "packet_writer.h"

// The GS register TEX0 an image or palette record keeps (ImageRecord at 0x18, PaletteRecord at
// 0x10), as BuildPaletteTexRegister and BuildImageTexRegister fill it: the base, width and format,
// the size as powers of two, then the palette's base, format and load mode.
struct GsTex0 {
    u64 tbp : 14;
    u64 tbw : 6;
    u64 psm : 6;
    u64 tw : 4;
    u64 th : 4;
    u64 tcc : 1;
    u64 tfx : 2;
    u64 cbp : 14;
    u64 cpsm : 4;
    u64 csm : 1;
    u64 csa : 5;
    u64 cld : 3;
};
struct TextureUploadPacket : PacketWriter { u8 span[0x10]; u8* out; };
// The start of a queued mesh strip's packet: two GIF tags, whose first words SubmitMeshQueueEntry
// marks as ending the packet (bit 15, EOP) when the entry has a flag, adding the flag to the first.
struct QueuedGifTags {
    s32 firstTag;           // 0x00: the first GIF tag's first word
    u8 pad0[0xC];
    s32 secondTag;          // 0x10: the second GIF tag's first word
};

#endif
