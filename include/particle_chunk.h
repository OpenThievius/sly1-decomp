// SPDX-License-Identifier: CC0-1.0
// A particle chunk: up to 0x2C particles of a particle system (ParticleSystem::chunks), the
// 0x10C0-byte record AcquireParticleChunk takes from the world's pool World::particleChunkPool
// (0x80 of them, InitWorldPools) and clears, with a 0x580-byte record of second ends from the pool
// World::particleSecondEndPool (0x20 of them) for a curved system. Each frame moves the particles
// from one bank into the other (MoveParticleSystem, StepMovingParticles), which also drops the
// expired ones.
#ifndef PARTICLE_CHUNK_H
#define PARTICLE_CHUNK_H

#include "placed_object.h"
#include "shapes.h"

struct ParticleSystem; // particle_system.h

// The particles one chunk holds.
#define PARTICLE_CHUNK_CAPACITY 44
// The banks of a chunk: the particles move from the one in use into the other each frame.
#define PARTICLE_CHUNK_BANK_COUNT 2

// One quadword of a particle: four words, read as integers or floats by what it holds.
union ParticleQuad {
    Quad16 q;
    s32 w[4];
    f32 f[4];
};

// A bank of a particle chunk: three arrays of PARTICLE_CHUNK_CAPACITY quadwords, as EmitParticleChunk
// writes them.
struct ParticleBank {
    ParticleQuad pos[PARTICLE_CHUNK_CAPACITY];  // w: the time the particle was born (its start)
    ParticleQuad vel[PARTICLE_CHUNK_CAPACITY];  // w: the time it ends
    ParticleQuad look[PARTICLE_CHUNK_CAPACITY]; // x: its color index, y: its first texture frame,
                                                // z: its turn rate, w: its angle
};

// The second end of a particle of a curved system (motion mode 2), where its Hermite segment ends
// (GenerateSpawnSetupPair makes it, StepMovingParticles moves along the segment).
struct ParticleSecondEnd {
    Vec4 pos;
    Vec4 vel;
};

struct ParticleChunk {
    union {
        Vec4 points[PARTICLE_CHUNK_BANK_COUNT][3 * PARTICLE_CHUNK_CAPACITY]; // the two banks as vectors, as particle_system.cpp walks them
                                // (PARTICLE_CHUNK_VELOCITIES and _LOOKS index the arrays)
        ParticleBank banks[PARTICLE_CHUNK_BANK_COUNT]; // the same, as EmitParticleChunk writes them
    };
    s32 bank;               // the bank in use
    s32 count;              // the particles in use
    ParticleSecondEnd* secondEnds; // a curved system's second ends, one per particle (pool World::particleSecondEndPool)
    ParticleSystem* owner; // the particle system that keeps the chunk
    ParticleChunk* next;      // the next in the system's list (ParticleSystem::chunks)
    u8 reserved[44];
};

typedef char check_ParticleChunk[sizeof(ParticleChunk) == 0x10C0 ? 1 : -1];

#endif
