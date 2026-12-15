// SPDX-License-Identifier: CC0-1.0
// The 0x14-byte texture table an AnimRecord keeps nelem of (ReadTextureTable reads them; GetTextureRegisterBits
// and SendTextureRegisters, src/game/anim_record.cpp, take one as the first parameter): flags, two counts,
// the record it belongs to, then the entries (first image records) and cells (second image records). DrawTitleElement hands one on. Written for this project from what
// the game's code does.
#ifndef TEXTURE_TABLE_H
#define TEXTURE_TABLE_H

#include "common.h"

struct AnimRecord;
struct ImageRecord;        // font.h
struct PaletteRecord;      // font.h

struct TextureTable {
    u8 reserved[2];         // 0x00
    u16 flags;              // 0x02: SendTextureRegisters
    u8 entryCount;          // 0x04: the entries at 0x0C (ReadTextureTable)
    u8 cellCount;           // 0x05: the cells at 0x10 (ReadTextureTable)
    u8 reserved2[2];        // 0x06
    AnimRecord* record;     // 0x08: the record it belongs to; of kind 0, three cells per entry, else one (GetTextureRegisterBits)
    ImageRecord** entries;  // 0x0C: entryCount image records of g_imageRecordsA (ReadTextureTable); GetTextureRegisterBits,
                            //       DrawTitleElement reads the first entry's image, BuildTexturePackets it as a TextureHeader
    PaletteRecord** cells;  // 0x10: cellCount palette records of g_imageRecordsB, or 0 (ReadTextureTable); GetTextureRegisterBits
};

#endif
