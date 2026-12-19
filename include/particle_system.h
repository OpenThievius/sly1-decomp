// SPDX-License-Identifier: CC0-1.0
// ParticleSystem (descriptor 0x640 bytes, parent PlacedObject), the particle system: the particles
// of one effect spawner (EffectSpawner::particleOwner), kept in chunks of 0x2C (ParticleChunk, from
// the pool World::particleChunkPool), moved each frame (MoveParticleSystem) and drawn as camera-facing
// sprites by the VU1 particle microprograms (WriteParticlePacket). Its look (texture frames,
// colors, the curves of size, opacity, frame and color weight over a particle's age, the sprite
// kind) comes from the spawner's record (ApplySpawnRecordLook). The unused ones wait on the world's
// list World::freeParticleSystems, the ones in use on World::activeParticleSystems.
//
// Fields follow the parent's and end at the size the descriptor gives; the pads keep every
// field at its offset. Its methods also use two of PlacedObject's fields (include/placed_object.h):
// fadeDistanceFar and flags.
#ifndef PARTICLE_SYSTEM_H
#define PARTICLE_SYSTEM_H

#include "placed_object.h"
#include "shapes.h"
#include "velocity_step.h"
struct EffectSpawner;   // effect_spawner.h

struct AnimRecord;      // cursor_animator.h

// A register write of the object's texture setting (BuildParticleTextureFrames): the value and the GS
// register it goes to (6), as a 16-byte record.
struct __attribute__((aligned(16))) TextureRegWrite {
    u64 value;
    s32 reg;
    s32 reserved;
};

// How a particle system's particles move each frame (ParticleSystem::motionMode).
enum ParticleMotionMode {
    PARTICLE_MOTION_MOVING = 0,     // their velocities turned, dragged and accelerated by the system's
                                    // velocity step, then the positions moved (StepMovingParticles)
    PARTICLE_MOTION_STILL = 1,      // each moves by its own velocity, which never changes
    PARTICLE_MOTION_CURVED = 2,     // each follows a Hermite segment to the second end its chunk's extra
                                    // record keeps (GenerateSpawnSetupPair), reached at its end time
};

// How a particle system's particles are drawn (ParticleSystem::spriteKind, from the spawn
// record): which of the three microprograms (src/vu/alternate.vsm) turns each into a sprite.
enum ParticleSpriteKind {
    PARTICLE_SPRITE_PLAIN = 0,      // a square facing the screen (g_plainParticleProgram)
    PARTICLE_SPRITE_STRETCHED = 1,  // drawn along its velocity, stretchScale times a frame's travel long
                                    // (the velocities are sent too; g_stretchedParticleProgram)
    PARTICLE_SPRITE_SPINNING = 2,   // a square turned by its angle, which turns by its rate every step
                                    // (g_spinningParticleProgram)
};

// The texture frames a particle system keeps at most (ParticleSystem::frames).
#define PARTICLE_TEXTURE_FRAME_LIMIT 32
// The colors a particle system holds (ParticleSystem::colors); a spawn record keeps as many
// (ReadSpawnRecordColors).
#define PARTICLE_COLOR_CAPACITY 32

struct ParticleSystem : PlacedObject {
    EffectSpawner* spawner; // the spawner it was copied from (AddParticleSystemListener); drawn at each of its feeders
    u8 spawnerPadding[12];
    Vec3 sizeCurve;         // a particle's size over its age in seconds (SpawnParticleParams::sizeCurve, remapped)
    u8 sizeCurvePadding[4];
    Vec3 opacityCurve;      // its opacity, likewise (EffectSpawnData::opacityCurve)
    union {
        PaddedQuadratic frameCurve; // the texture frame added to a particle's first frame over its age: zeroed, then
                            // the record's (SpawnParticleParams::frameCurve) or a rate (ApplySpawnRecordLook)
        struct {
            f32 frameStart; // its constant term
            f32 frameRate;  // its rate: frames a second
        };
    };
    Vec3 colorWeightCurve;  // the weight of a particle's color with pairedColors (EffectSpawnerRecord::colorWeightCurve, remapped)
    u8 colorWeightCurvePadding[4];
    s32 motionMode;         // how its particles move (ParticleMotionMode): PARTICLE_MOTION_CURVED gives each
                            // chunk an extra record (AcquireParticleChunk); PARTICLE_MOTION_STILL when the
                            // record's motion is still
    VelocityStep velocityStep; // the velocity step its moving particles take each step: zeroed, then filled from
                            // the record (FillVelocityStep) for PARTICLE_MOTION_MOVING
    AnimRecord* textureRecord; // the record of its particles' textures and blend (SetParticleTextureRecord);
                            // UpdateParticleSystem and RebuildParticleTexturesInAreas test its area mask
    s32 frameCount;         // the texture frames, a power of two up to 16 (BuildParticleTextureFrames)
    TextureRegWrite frames[PARTICLE_TEXTURE_FRAME_LIMIT]; // one TEX0 write for each texture entry, the first ones doubled to fill frameCount
    s32 colorCount;         // the colors in colors: the record's (ApplySpawnRecordLook), or 1 taken from
                            // the texture record (SetParticleTextureRecord)
    u8 colors[PARTICLE_COLOR_CAPACITY][4]; // halved bytes (the GS's 0x80 is full): the record's colors last first, or the
                            // texture record's bytes 4..7
    s32 pairedColors;       // the colors go in pairs: each particle takes an even index and is drawn with
                            // the next color, scaled by colorWeightCurve (the microprograms' flag bit 0)
    s32 spriteKind;         // the microprogram its particles are drawn with (ParticleSpriteKind)
    f32 stretchScale;       // a stretched particle spans its velocity times this times the frame step
    s32 particleCount;      // the live particles of all its chunks; cleared by AcquireParticleSystem
    ObjectList chunks;      // its particle chunks (ParticleChunk), linked at ParticleChunk::next
    ParticleSystem* next; // in World::activeParticleSystems (RebuildParticleTexturesInAreas)
};

typedef char check_ParticleSystem[sizeof(ParticleSystem) == 0x640 ? 1 : -1];

#endif
