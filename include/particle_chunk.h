// SPDX-License-Identifier: CC0-1.0
// A particle chunk: up to 0x2C particles of a particle system (ParticleSystem::chunks), the
// 0x10C0-byte record AcquireParticleChunk takes from the world's pool at World+0x1B40 (0x80 of them,
// InitWorldPools) and clears, with a 0x580-byte record of second ends from the pool at +0x1B4C (0x20
// of them) for a curved system. Each frame moves the particles from one bank into the other
// (MoveParticleSystem, StepMovingParticles), which also drops the expired ones. Written
// for this project from what the game's code does.
#ifndef PARTICLE_CHUNK_H
#define PARTICLE_CHUNK_H

#include "placed_object.h"
#include "shapes.h"

struct ParticleSystem; // particle_system.h

// The particles one chunk holds.
#define PARTICLE_CHUNK_CAPACITY 0x2C

// One quadword of a particle: four words, read as integers or floats by what it holds.
union ParticleQuad {
    Quad16 q;
    s32 w[4];
    f32 f[4];
};

// A bank of a particle chunk: three arrays of PARTICLE_CHUNK_CAPACITY quadwords, as EmitParticleChunk
// writes them.
struct ParticleBank {
    ParticleQuad pos[PARTICLE_CHUNK_CAPACITY];  // 0x000: w: the time the particle was born (its start)
    ParticleQuad vel[PARTICLE_CHUNK_CAPACITY];  // 0x2C0: w: the time it ends
    ParticleQuad look[PARTICLE_CHUNK_CAPACITY]; // 0x580: x: its color index, y: its first texture frame,
                                                // z: its turn rate, w: its angle
};

// The second end of a particle of a curved system (motion mode 2), where its Hermite segment ends
// (GenerateSpawnSetupPair makes it, StepMovingParticles moves along the segment).
struct ParticleSecondEnd {
    Vec4 pos;               // 0x00
    Vec4 vel;               // 0x10
};

struct ParticleChunk {
    union {
        Vec4 points[2][0x84];   // 0x0000: the two banks as vectors, as particle_system.cpp walks them
                                // (PARTICLE_CHUNK_VELOCITIES and _LOOKS index the arrays)
        ParticleBank banks[2];  // 0x0000: the same, as EmitParticleChunk writes them
    };
    s32 bank;               // 0x1080: the bank in use
    s32 count;              // 0x1084: the particles in use
    ParticleSecondEnd* secondEnds; // 0x1088: a curved system's second ends, one per particle (pool World+0x1B4C)
    ParticleSystem* owner; // 0x108C: the particle system that keeps the chunk
    ParticleChunk* next;      // 0x1090: the next in the system's list (ParticleSystem::chunks)
    u8 reserved[0x10C0 - 0x1094];
};

typedef char check_ParticleChunk[sizeof(ParticleChunk) == 0x10C0 ? 1 : -1];

#endif
