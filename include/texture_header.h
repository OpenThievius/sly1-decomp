// SPDX-License-Identifier: CC0-1.0
// A texture's header as SetupTextureRenderTarget (texture_upload.cpp) and BuildTexturePackets (texture_render_object.cpp) read it:
// the width and height, and a doubleword of GS bits at 0x18 (the layout of the GS's TEX0
// register: SetupTextureRenderTarget takes the width and height exponents out of bits 26 to 33). Written
// for this project from what retail's code does (matching/build/swarm/st3/groups.tsv, g1697).
#ifndef TEXTURE_HEADER_H
#define TEXTURE_HEADER_H

#include "common.h"

struct TextureHeader {
    u16 w;                  // 0x00: BuildTexturePackets
    u16 h;                  // 0x02
    u8 pad04[0x18 - 0x04];
    u64 tex0;               // 0x18: BuildTexturePackets, SetupTextureRenderTarget
};

#endif
