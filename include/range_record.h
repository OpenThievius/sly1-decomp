// SPDX-License-Identifier: CC0-1.0
// The 0x2E0-byte record a placed object keeps at PlacedObject::rangeRecord (placed_object.h): func_001291D0 takes it from
// the world's pool World::rangeRecordPool (func_001B5EE0), sets it up with func_001B1AC8 and puts it in
// World::rangeRecords. Written for this project from what retail's code does.
//
// The size is the pool's: func_001DB4C8 sets rangeRecordPool up with func_001B5DD0(pool, 0x2E0, 0x20).
// Its readers are func_00124A48 (PlacedObject slot 16), func_001293D8, func_00152E48 and the functions
// func_001B1B38..func_001B2010 of src/main/range_record.cpp.
#ifndef RANGE_RECORD_H
#define RANGE_RECORD_H

#include "placed_object.h"
struct AnimRecord;
struct FrameTarget;

struct RangeRecord {
    AnimRecord* link;       // 0x00: what func_001B4688 finds for a key (func_001B1CF8; 0x2C when -1); func_001B1B38 reads its word 0xC
    f32 nearRange;          // 0x04: -1 at set-up (func_001B1AC8); func_001B1D38 tests it, func_001B1D70 sets it
    f32 farRange;           // 0x08: -1 at set-up; func_001B1D70 copies nearRange into it while negative, func_001B1DA8 sets it
    u8 pad0C[0x10 - 0x0C];
    Vec4 origin;           // 0x10: the point the range is measured from (func_001B1BF8)
    Vec4 direction;        // 0x20: the direction it is measured along: D_00248D20 scaled by -1
                            // (func_001B1AC8); the x axis of the packet's basis
    Vec4 upHint;           // 0x30: D_00248D10 (func_001B1AC8), StoreRangeRecordVector sets it: the z hint
                            // of the packet's basis (BuildBasisFromXAndZHint)
    f32 innerDistance;      // 0x40: 100 at set-up; func_001B1FB0, func_001B2010
    f32 outerDistance;      // 0x44: 400 at set-up; func_001B1FE0, func_001B2010
    u8 pad48[0x50 - 0x48];
    Vec4 boundsCenter;     // 0x50: the middle of the range, the centre of its bounding sphere (func_001B1BF8)
    f32 halfLength;         // 0x60: half its length (func_001B1BF8)
    u8 pad64[0x70 - 0x64];
    u8 viewProjection[0x40]; // 0x70: the matrix BuildRangeRecordPacket builds and copies into the packet
    s32 textureObjectId;    // 0xB0: -1 at set-up; func_00124A48, func_001293D8
    void* textureObject;    // 0xB4: func_00124A48
    RangeRecord* next;      // 0xB8: in World::rangeRecords (func_001B2790 walks it)
    u8 padBC[0xC0 - 0xBC];
    s32 packetValid;        // 0xC0: cleared by func_001B1BF0 whenever a value above changes
    u8 padC4[0xD0 - 0xC4];
    u8 packetBlock[0x20];   // 0xD0: the packet buffer memory the record's packet is built in
    u8 padF0[0x2D0 - 0xF0];
    FrameTarget* meshQueueEntry;    // 0x2D0: its entry of g_meshQueueEntries (func_001B1B38)
    u8 pad2D4[0x2E0 - 0x2D4];
};

typedef char check_RangeRecord[sizeof(RangeRecord) == 0x2E0 ? 1 : -1];

#endif
