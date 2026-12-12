// SPDX-License-Identifier: CC0-1.0
// Role: renders its model parts into a texture: BuildTexturePackets makes the DMA packets that set the texture as the render target and the ones that draw its edge quads, and QueuePlacedObjectDraw sends the parts between them.
// Class 0x61 (descriptor g_textureRenderObjectClass, 0x2F0 bytes), a placed object (under 0x02) that keeps one
// pointer after the common block; its slot 0 (InitTextureRenderObject) only runs the common
// constructor, slot 37 (QueuePlacedObjectDraw) draws it when the pointer is set. Written for this
// project from what retail's code does (matching/config/us/classes.tsv).
#ifndef TEXTURE_RENDER_OBJECT_H
#define TEXTURE_RENDER_OBJECT_H

#include "placed_object.h"

struct TextureRenderObject : PlacedObject {
    RangeRecord* drawRange; // 0x2D0: the range record BuildTexturePackets builds for; QueuePlacedObjectDraw tests it before drawing
    s32 firstPacketQwc;     // 0x2D4: the size in quadwords of firstPacket
    void* firstPacket;      // 0x2D8: a copy in front memory of the first DMA packet BuildTexturePackets builds, which
                            // DetachPacketBufferCopy fills through its void** for any packet (DrawPlacedObjectParts sends it)
    s32 secondPacketQwc;    // 0x2DC: the size in quadwords of secondPacket
    void* secondPacket;     // 0x2E0: the same for the second packet
    u8 pad2E4[0x2F0 - 0x2E4];
};

typedef char check_TextureRenderObject[sizeof(TextureRenderObject) == 0x2F0 ? 1 : -1];

void InitTextureRenderObject(TextureRenderObject* self);                          // 0x61 slot 0
void QueuePlacedObjectDraw(TextureRenderObject* self, s32 unused, void* matrix);  // 0x61 slot 37

#endif
