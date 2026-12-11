// SPDX-License-Identifier: CC0-1.0
// A particle chunk: up to 0x2C particles of a particle system (WorldListedObject::chunks), the
// 0x10C0-byte record AcquireOwnedRecord takes from the world's pool at World+0x1B40 (0x80 of them,
// LoadWorld) and clears, with a 0x580-byte record of second ends from the pool at +0x1B4C (0x20
// of them) for a curved system. Each frame moves the particles from one bank into the other
// (MoveWorldListedObject, StepListedObjectParticles), which also drops the expired ones. Written
// for this project from what retail's code does.
#ifndef OWNED_RECORD_H
#define OWNED_RECORD_H

#include "placed_object.h"

struct VecPair;         // world_listed_object.cpp
struct WorldListedObject; // world_listed_object.h

struct OwnedRecord {
    Vec4 points[2][0x84];   // 0x0000: two banks of three arrays of 0x2C (positions, velocities, looks;
                            // world_listed_object.cpp's PARTICLE_CHUNK_*); bank picks the one in use
    s32 bank;               // 0x1080
    s32 count;              // 0x1084: the particles in use
    VecPair* secondEnds;    // 0x1088: a curved system's second ends, one pair per particle (pool World+0x1B4C)
    WorldListedObject* owner; // 0x108C: the particle system that keeps the chunk
    OwnedRecord* next;      // 0x1090: the next in the system's list (WorldListedObject::chunks)
    u8 pad1094[0x10C0 - 0x1094];
};

typedef char check_OwnedRecord[sizeof(OwnedRecord) == 0x10C0 ? 1 : -1];

#endif
