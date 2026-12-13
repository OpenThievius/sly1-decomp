// SPDX-License-Identifier: CC0-1.0
// The 0x2E0-byte record a placed object keeps at PlacedObject::rangeRecord (placed_object.h): EnsureRangeRecord takes it from
// the world's pool World::rangeRecordPool (PopZeroedFreeSlot), sets it up with InitRangeRecord and puts it in
// World::rangeRecords. Written for this project from what the game's code does.
//
// The size is the pool's: InitWorldPools sets rangeRecordPool up with InitSlotPool(pool, 0x2E0, 0x20).
// Its readers are StartPlacedObject (PlacedObject's start method), SetRangeRecordCode,
// BuildTexturePackets and the functions
// PrepareRangeRecord..ScaleRangeRecordByAngle of src/game/range_record.cpp.
#ifndef RANGE_RECORD_H
#define RANGE_RECORD_H

#include "placed_object.h"

struct TextureRenderObject; // texture_render_object.h
struct AnimRecord;
struct FrameTarget;

struct RangeRecord {
    AnimRecord* link;       // 0x00: what FindAnimRecord finds for a key (LinkRangeRecord; 0x2C when -1); PrepareRangeRecord reads its word 0xC
    f32 nearRange;          // 0x04: the slab's half-width at innerDistance (ScaleRangeRecordByAngle: tan(angle / 2) innerDistance); -1 at set-up (InitRangeRecord); HasRangeRecordRanges tests it, StoreRangeRecordNear sets it
    f32 farRange;           // 0x08: its half-width at outerDistance; -1 at set-up; StoreRangeRecordNear copies nearRange into it while negative, StoreRangeRecordFar sets it
    u8 pad0C[0x10 - 0x0C];
    Vec4 origin;            // 0x10: the point the range is measured from (UpdateRangeRecordBounds)
    Vec4 direction;         // 0x20: the direction it is measured along: g_unitZVector scaled by -1
                            // (InitRangeRecord); the x axis of the packet's basis
    Vec4 upHint;            // 0x30: g_unitYVector (InitRangeRecord), StoreRangeRecordVector sets it: the z hint
                            // of the packet's basis (BuildBasisFromXAndZHint)
    f32 innerDistance;      // 0x40: 100 at set-up; StoreRangeRecordInner, ScaleRangeRecordByAngle
    f32 outerDistance;      // 0x44: 400 at set-up; StoreRangeRecordOuter, ScaleRangeRecordByAngle
    u8 pad48[0x50 - 0x48];
    Vec4 boundsCenter;      // 0x50: the center of the sphere UpdateRangeRecordBounds puts around the slab, on its axis
    f32 boundsRadius;       // 0x60: that sphere's radius: half the slab's length for equal ranges, else the center's distance to the outer rim
    u8 pad64[0x70 - 0x64];
    u8 viewProjection[0x40]; // 0x70: the matrix BuildRangeRecordPacket builds and copies into the packet
    s32 textureObjectId;    // 0xB0: -1 at set-up; StartPlacedObject, SetRangeRecordCode
    TextureRenderObject* textureObject; // 0xB4: StartPlacedObject
    RangeRecord* next;      // 0xB8: in World::rangeRecords (CollectRangeRecordsInReach walks it)
    u8 padBC[0xC0 - 0xBC];
    s32 packetQuads;        // 0xC0: the quadwords of the built packet (BuildRangeRecordPacket); 0 when it must be
                            // built again (InvalidateRangeRecordPacket, whenever a value above changes)
    u8 padC4[0xD0 - 0xC4];
    u8 packetBlock[0x200];  // 0xD0: the 0x20 quadwords the record's packet is built in (BuildRangeRecordPacket)
    FrameTarget* meshQueueEntry;    // 0x2D0: its entry of g_meshQueueEntries (PrepareRangeRecord)
    u8 pad2D4[0x2E0 - 0x2D4];
};

typedef char check_RangeRecord[sizeof(RangeRecord) == 0x2E0 ? 1 : -1];

#endif
