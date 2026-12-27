// SPDX-License-Identifier: CC0-1.0
// A chunk of a particle system's particles, from the world's pool. Moving the particles takes them from one bank
// to the other, which drops the ones that have ended.
#ifndef PARTICLE_CHUNK_H
#define PARTICLE_CHUNK_H

#include "placed_object.h"

struct ParticleSystem; // particle_system.h

#define PARTICLE_CHUNK_CAPACITY 44
#define PARTICLE_CHUNK_BANK_COUNT 2

// How a particle is drawn.
struct __attribute__((aligned(16))) ParticleLook {
    s32 color;              // its index in ParticleSystem::colors
    s32 firstFrame;         // the texture frame it starts at
    f32 turnRate;           // a spinning sprite's, in radians a second
    f32 angle;
};

// The particles of a chunk, one array for each quadword of a particle.
struct ParticleBank {
    Vec4 pos[PARTICLE_CHUNK_CAPACITY];  // w: the time the particle was born
    Vec4 vel[PARTICLE_CHUNK_CAPACITY];  // w: the time it ends
    ParticleLook look[PARTICLE_CHUNK_CAPACITY];
};

// Where a curved particle ends, and the velocity it arrives with.
struct ParticleSecondEnd {
    Vec4 pos;
    Vec4 vel;
};

struct ParticleChunk {
    ParticleBank banks[PARTICLE_CHUNK_BANK_COUNT];
    s32 bank;               // the bank in use
    s32 count;              // the particles in use
    ParticleSecondEnd* secondEnds; // a curved system's, one a particle; else null
    ParticleSystem* owner;
    ParticleChunk* next;    // in ParticleSystem::chunks
    u8 reserved[44];
};

typedef char check_ParticleChunk[sizeof(ParticleChunk) == 0x10C0 ? 1 : -1];

#endif
