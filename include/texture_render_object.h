// SPDX-License-Identifier: CC0-1.0
// A shadow caster, the model that casts Sly's shadow: it is drawn from the light into a texture
// (BuildShadowPackets), which a projector (range_record.h) projects onto the ground.
#ifndef TEXTURE_RENDER_OBJECT_H
#define TEXTURE_RENDER_OBJECT_H

#include "placed_object.h"

struct ShadowCaster : PlacedObject {
    TextureProjector* targetProjector; // what projects its texture; it is drawn only with one
    s32 beginPacketQwc;     // the packet sent before its parts are drawn
    u8* beginPacket;
    s32 softenPacketQwc;    // and the one after
    u8* softenPacket;
    u8 reserved[12];
};

typedef char check_ShadowCaster[sizeof(ShadowCaster) == 0x2F0 ? 1 : -1];

#endif
