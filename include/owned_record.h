// SPDX-License-Identifier: CC0-1.0
// A record an owner object (WorldListedObject, list at +0x624) keeps: the 0x10C0-byte record AcquireOwnedRecord takes from the world's pool at World+0x1B40
// (PopFreeSlot) and clears (FillMemory, 0x10C0 bytes): it keeps a 0x580-byte record from the
// pool at +0x1B4C and its owner. Written for this project from what retail's code does
// (matching/build/swarm/st3/groups.tsv, g1340; the 0x70-byte record of SendMessageAfterDelay there is another pool's).
#ifndef OWNED_RECORD_H
#define OWNED_RECORD_H

#include "placed_object.h"

struct VecPair;         // world_listed_object.cpp
struct WorldListedObject; // world_listed_object.h

struct OwnedRecord {
    Vec4 points[2][0x84];   // 0x0000: two banks of points; bank picks the one in use (WrapSpawnerParticlesIntoBox wraps them)
    s32 bank;               // 0x1080
    s32 count;              // 0x1084: the points in use
    VecPair* extraRecord;   // 0x1088: the 0x580-byte record (pool World+0x1B4C), cleared too
    WorldListedObject* owner; // 0x108C: the object that keeps the record (AcquireOwnedRecord's first argument)
    OwnedRecord* next;      // 0x1090: the next in the owner's list (WorldListedObject::members)
    u8 pad1094[0x10C0 - 0x1094];
};

typedef char check_OwnedRecord[sizeof(OwnedRecord) == 0x10C0 ? 1 : -1];

#endif
