// SPDX-License-Identifier: CC0-1.0
// The spawn record an effect spawner shares with its copies (+0x2D0, EffectSpawnerRecord), as the
// code that reads the look and motion of its particles (particle_system.cpp's
// ApplySpawnRecordLook, effect_spawner.cpp's FillVelocityStep) sees it. Written for this
// project from what the game's code does.
//
// The four curves are quadratics k0 + k1 t + k2 t^2 of the fraction t of a particle's life gone;
// ApplySpawnRecordLook remaps them to its age in seconds (t = age / life), the form the
// particle microprograms evaluate (src/vu/alternate.vsm).
#ifndef LOOK_SOURCE_H
#define LOOK_SOURCE_H

#include "shapes.h"

struct BaseObject;      // base_object.h

// The part of the record from +0x120 that ApplySpawnRecordLook reads through one pointer.
struct LookSourceTail {
    u8 effectModeWords[0x10]; // 0x120: effectMode and the bytes after it (EffectSpawnerRecord)
    s32 motionMode;         // 0x130: the particle system's motionMode (EffectSpawnerRecord::motionMode)
    s32 textureKey;         // 0x134: the key of the particles' texture record (SetParticleTextureRecord)
    u8 textureKeyPadding[0x20 - 0x18];
    Vec3 sizeCurve;         // 0x140: a particle's size over its life
    u8 sizeCurvePadding[0x30 - 0x2C];
    Quad16 frameCurve;      // 0x150: the texture frame added to a particle's first frame over its age, in
                            // seconds, taken as it is when neither frame rate is set
    Vec3 colorWeightCurve;  // 0x160: the weight of a particle's color when pairedColors is set
    u8 colorWeightCurvePadding[0x50 - 0x4C];
    s32 framesOverLife;     // 0x170: nonzero, the texture frames run through once over the particle's life
    f32 frameCycleTime;     // 0x174: nonzero, the time the texture frames run through once in (first choice)
    s32 randomFirstFrame;     // 0x178: EffectSpawnerRecord::randomFirstFrame (EmitParticleChunk)
    s32 colorCount;         // 0x17C
    u8* colors;             // 0x180: colorCount colors of four bytes, one picked at random for each particle
    s32 pairedColors;       // 0x184: nonzero, the colors go in pairs (ParticleSystem::pairedColors)
    u8 memberWords[0x70 - 0x68]; // 0x188: EffectSpawnerRecord::memberId and member
    s32 spriteKind;         // 0x190: how each particle is drawn (ParticleSpriteKind: plain, stretched, spinning)
    f32 stretchScale;       // 0x194: a stretched particle spans its velocity times this times the frame step
};

// The record ApplySpawnRecordLook copies a particle system's look from (an effect
// spawner's +0x2D0), as far as it reads it.
struct LookSource {
    u8 shapeWords[0x7C];     // 0x00: EffectSpawnerRecord's uses and shape, read by other views
    BaseObject* swirlFrame; // 0x7C: the object the swirl axis is given in (FillVelocityStep); the
                            // same slot as EffectSpawnerRecord::target
    u8 placementHead[0xB0 - 0x80]; // 0x80: anchorMotionMode, then the spawn block's speed and flatten (SpawnPlacement)
    Vec4 acceleration;      // 0xB0: added to the velocity per second (VelocityStep); the world's gravity
                            // makes particles fall. The particles are still when it, drag and swirlRate are 0
    f32 drag;               // 0xC0: the velocity's change per second as a share of it (VelocityStep::drag)
    f32 swirlRate;          // 0xC4: the turn of the velocity about swirlAxis, radians a second (VelocityStep)
    u8 swirlRatePadding[0xD0 - 0xC8];
    Vec4 swirlAxis;         // 0xD0: made unit length (the z axis when too short) by FillVelocityStep
    s32 swirlMode;          // 0xE0: 1 takes the axis in swirlFrame's axes (VelocityStep::swirlMode)
    u8 ringWords[0xF4 - 0xE4]; // 0xE4: the spawn block's ring span, ring size and jitter (SpawnPlacement)
    f32 life;               // 0xF4: how long each spawn lives (SpawnPlacement::life): the curves run over it
    u8 travelWords[0x110 - 0xF8]; // 0xF8: the spawn block's travel time and age (SpawnPlacement) and 8 bytes no code reads
    Vec3 opacityCurve;      // 0x110: a particle's opacity over its life (EffectSpawnerRecord::effectAlphaCurve)
    u8 opacityCurvePadding[0x120 - 0x11C];
    LookSourceTail tail;    // 0x120
};

#endif
