// SPDX-License-Identifier: CC0-1.0
// Records of the texture uploads (texture_upload.cpp).
#ifndef TEXTURE_UPLOAD_PACKET_H
#define TEXTURE_UPLOAD_PACKET_H

#include "common.h"
#include "packet_writer.h"

// The GS register TEX0: the texture's base block, width, format and size, how it is applied, then its palette's base,
// format and load mode.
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

// The start of a queued strip's packet: two GIF tags.
struct QueuedGifTags {
    s32 firstTag;           // its first word
    u8 firstTagRest[12];
    s32 secondTag;
};

#endif
