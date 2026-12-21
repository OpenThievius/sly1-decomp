// SPDX-License-Identifier: CC0-1.0
// The 0x2E0-byte record a placed object keeps at PlacedObject::rangeRecord (placed_object.h):
// EnsureRangeRecord takes it from the world's pool World::rangeRecordPool (PopZeroedFreeSlot), sets
// it up with InitRangeRecord and puts it in World::rangeRecords.
//
// The size is the pool's: InitWorldPools sets rangeRecordPool up with InitSlotPool(pool, 0x2E0, 0x20).
// Its readers are StartPlacedObject (PlacedObject's start method), SetRangeRecordCode,
// BuildTexturePackets and the functions
// PrepareRangeRecord..ScaleRangeRecordByAngle of src/game/range_record.cpp.
#ifndef RANGE_RECORD_H
#define RANGE_RECORD_H

#include "placed_object.h"
#include "shapes.h"

struct TextureRenderObject; // texture_render_object.h
struct AnimRecord;
struct FrameTarget;

// The quadwords a range record's packet is built in (RangeRecord::packetBlock).
#define RANGE_RECORD_PACKET_CAPACITY 32

struct RangeRecord {
    AnimRecord* link;       // what FindAnimRecord finds for a key (LinkRangeRecord; 0x2C when -1); PrepareRangeRecord reads its maskC
    f32 nearRange;          // the slab's half-width at innerDistance (ScaleRangeRecordByAngle: tan(angle / 2) innerDistance); -1 at set-up (InitRangeRecord); HasRangeRecordRanges tests it, StoreRangeRecordNear sets it
    f32 farRange;           // its half-width at outerDistance; -1 at set-up; StoreRangeRecordNear copies nearRange into it while negative, StoreRangeRecordFar sets it
    Vec4 origin;            // the point the range is measured from (UpdateRangeRecordBounds)
    Vec4 direction;         // the direction it is measured along: g_unitZVector scaled by -1
                            // (InitRangeRecord); the x axis of the packet's basis
    Vec4 upHint;            // g_unitYVector (InitRangeRecord), StoreRangeRecordVector sets it: the z hint
                            // of the packet's basis (BuildBasisFromXAndZHint)
    f32 innerDistance;      // 100 at set-up; StoreRangeRecordInner, ScaleRangeRecordByAngle
    f32 outerDistance;      // 400 at set-up; StoreRangeRecordOuter, ScaleRangeRecordByAngle
    Vec4 boundsCenter;      // the center of the sphere UpdateRangeRecordBounds puts around the slab, on its axis
    f32 boundsRadius;       // that sphere's radius: half the slab's length for equal ranges, else the center's distance to the outer rim
    Mat4A viewProjection;   // the matrix BuildRangeRecordPacket builds and copies into the packet
    s32 textureObjectId;    // -1 at set-up; StartPlacedObject, SetRangeRecordCode
    TextureRenderObject* textureObject; // StartPlacedObject
    RangeRecord* next;      // in World::rangeRecords (CollectRangeRecordsInReach walks it)
    u8 reserved[4];
    s32 packetQuads;        // the quadwords of the built packet (BuildRangeRecordPacket); 0 when it must be
                            // built again (InvalidateRangeRecordPacket, whenever a value above changes)
    Quad16 packetBlock[RANGE_RECORD_PACKET_CAPACITY]; // the quadwords the record's packet is built in (BuildRangeRecordPacket)
    FrameTarget* meshQueueEntry;    // its entry of g_meshQueueEntries (PrepareRangeRecord)
};

typedef char check_RangeRecord[sizeof(RangeRecord) == 0x2E0 ? 1 : -1];

#endif
