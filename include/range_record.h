// SPDX-License-Identifier: CC0-1.0
// A texture projector: throws an image from a placed object onto the model parts in front of it. Sly's
// drop shadow is one (a shadow image, straight down, smaller the higher he is), and a few levels hang
// one on a placed object to throw a patterned light. EnsureProjector takes one from
// World::projectorPool for PlacedObject::projector, and World::projectors lists those in use.
//
// It covers a slab of space along its direction, from nearDistance to farDistance, a square of
// nearHalfWidth to each side at the near end and farHalfWidth at the far end.
#ifndef RANGE_RECORD_H
#define RANGE_RECORD_H

#include "placed_object.h"
#include "shapes.h"

struct TextureRenderObject; // texture_render_object.h
struct AnimRecord;
struct FrameTarget;

// The quadwords a projector's draw packet is built in (TextureProjector::packet).
#define PROJECTOR_PACKET_CAPACITY 32

struct TextureProjector {
    AnimRecord* image;      // the image it throws: a shadow or a light (its kind)
    f32 nearHalfWidth;      // negative while unset
    f32 farHalfWidth;       // negative while unset
    Vec4 origin;            // the object's position
    Vec4 direction;         // down, or for a light the object's own down axis
    Vec4 up;                // which way the image's top points
    f32 nearDistance;       // from origin, along direction
    f32 farDistance;
    Vec4 boundsCenter;      // a sphere around the slab, centered on its axis
    f32 boundsRadius;
    Mat4A viewProjection;   // from the world to the image's texture coordinates
    s32 textureObjectId;    // the object textureObject is found by when its owner starts, or OBJECT_ID_NONE
    TextureRenderObject* textureObject; // draws its model into the image, or 0 for the image as it is
    TextureProjector* next; // in World::projectors
    u8 reserved[4];
    s32 packetQuadwords;    // the size of packet; 0 while it has to be built again
    Quad16 packet[PROJECTOR_PACKET_CAPACITY]; // the draw packet, sent by reference
    FrameTarget* meshQueueEntry; // copies the image's current frame into packet, for an image drawn in some areas only
};

typedef char check_TextureProjector[sizeof(TextureProjector) == 0x2E0 ? 1 : -1];

#endif
