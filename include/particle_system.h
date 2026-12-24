// SPDX-License-Identifier: CC0-1.0
// The particle system: particles that move and are drawn alike, as an effect spawner or a burst spawned them.
#ifndef PARTICLE_SYSTEM_H
#define PARTICLE_SYSTEM_H

#include "placed_object.h"
#include "shapes.h"
#include "velocity_step.h"
struct EffectSpawner;   // effect_spawner.h

struct Material;      // material.h

// A write to a GS register in a GIF packet.
struct __attribute__((aligned(16))) TextureRegWrite {
    u64 value;
    s32 reg;
    s32 reserved;
};

// How the particles move.
enum ParticleMotionMode {
    PARTICLE_MOTION_MOVING = 0,     // accelerated, dragged and swirled by the system's velocity step
    PARTICLE_MOTION_STEADY = 1,      // at a velocity that does not change
    PARTICLE_MOTION_CURVED = 2,     // along a curve to a second end (ParticleSecondEnd)
};

// How the particles are drawn: always facing the screen.
enum ParticleSpriteKind {
    PARTICLE_SPRITE_PLAIN = 0,
    PARTICLE_SPRITE_STRETCHED = 1,  // along its velocity, stretchScale times a frame's travel long
    PARTICLE_SPRITE_SPINNING = 2,   // turned by its angle
};

// The room for a particle system's texture frames. At most half of it is used (BuildParticleTextureFrames).
#define PARTICLE_TEXTURE_FRAME_LIMIT 32
// The most colors it has.
#define PARTICLE_COLOR_CAPACITY 32

// The curves are quadratics of a particle's age in seconds.
struct ParticleSystem : PlacedObject {
    EffectSpawner* spawner; // a shared spawner's particles are drawn at each of its instances
    u8 spawnerPadding[12];
    QuadraticCurve sizeCurve;
    u8 sizeCurvePadding[4];
    QuadraticCurve opacityCurve;
    union {
        PaddedQuadratic frameCurve; // added to a particle's first texture frame
        struct {
            f32 frameStart;
            f32 frameRate;  // frames a second
        };
    };
    QuadraticCurve colorWeightCurve; // the weight of the second color of a particle's pair, with pairedColors
    u8 colorWeightCurvePadding[4];
    s32 motionMode;         // ParticleMotionMode
    VelocityStep velocityStep; // for PARTICLE_MOTION_MOVING
    Material* material; // the particles' textures and blending
    s32 frameCount;         // the texture frames, a power of two
    TextureRegWrite frames[PARTICLE_TEXTURE_FRAME_LIMIT]; // a TEX0 write for each
    s32 colorCount;
    Rgba colors[PARTICLE_COLOR_CAPACITY]; // halved, as the GS takes 0x80 for full
    s32 pairedColors;       // set, the colors go in pairs
    s32 spriteKind;         // ParticleSpriteKind
    f32 stretchScale;
    s32 particleCount;      // in all its chunks
    ObjectList chunks;      // of ParticleChunks
    ParticleSystem* next;   // in the world's list of free systems or of those in use
};

typedef char check_ParticleSystem[sizeof(ParticleSystem) == 0x640 ? 1 : -1];

#endif
