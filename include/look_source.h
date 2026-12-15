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
    u8 effectModeWords[0x10]; // effectMode and the bytes after it (EffectSpawnerRecord)
    s32 motionMode;         // the particle system's motionMode (EffectSpawnerRecord::motionMode)
    s32 textureKey;         // the key of the particles' texture record (SetParticleTextureRecord)
    u8 textureKeyPadding[8];
    Vec3 sizeCurve;         // a particle's size over its life
    u8 sizeCurvePadding[4];
    Quad16 frameCurve;      // the texture frame added to a particle's first frame over its age, in
                            // seconds, taken as it is when neither frame rate is set
    Vec3 colorWeightCurve;  // the weight of a particle's color when pairedColors is set
    u8 colorWeightCurvePadding[4];
    s32 framesOverLife;     // nonzero, the texture frames run through once over the particle's life
    f32 frameCycleTime;     // nonzero, the time the texture frames run through once in (first choice)
    s32 randomFirstFrame;     // EffectSpawnerRecord::randomFirstFrame (EmitParticleChunk)
    s32 colorCount;
    u8* colors;             // colorCount colors of four bytes, one picked at random for each particle
    s32 pairedColors;       // nonzero, the colors go in pairs (ParticleSystem::pairedColors)
    u8 memberWords[8]; // EffectSpawnerRecord::memberId and member
    s32 spriteKind;         // how each particle is drawn (ParticleSpriteKind: plain, stretched, spinning)
    f32 stretchScale;       // a stretched particle spans its velocity times this times the frame step
};

// The record ApplySpawnRecordLook copies a particle system's look from (an effect
// spawner's +0x2D0), as far as it reads it.
struct LookSource {
    u8 shapeWords[0x7C];     // EffectSpawnerRecord's uses and shape, read by other views
    BaseObject* swirlFrame; // the object the swirl axis is given in (FillVelocityStep); the
                            // same slot as EffectSpawnerRecord::target
    u8 placementHead[48]; // anchorMotionMode, then the spawn block's speed and flatten (SpawnPlacement)
    Vec4 acceleration;      // added to the velocity per second (VelocityStep); the world's gravity
                            // makes particles fall. The particles are still when it, drag and swirlRate are 0
    f32 drag;               // the velocity's change per second as a share of it (VelocityStep::drag)
    f32 swirlRate;          // the turn of the velocity about swirlAxis, radians a second (VelocityStep)
    u8 swirlRatePadding[8];
    Vec4 swirlAxis;         // made unit length (the z axis when too short) by FillVelocityStep
    s32 swirlMode;          // 1 takes the axis in swirlFrame's axes (VelocityStep::swirlMode)
    u8 ringWords[16]; // the spawn block's ring span, ring size and jitter (SpawnPlacement)
    f32 life;               // how long each spawn lives (SpawnPlacement::life): the curves run over it
    u8 travelWords[24]; // the spawn block's travel time and age (SpawnPlacement) and 8 bytes no code reads
    Vec3 opacityCurve;      // a particle's opacity over its life (EffectSpawnerRecord::effectAlphaCurve)
    u8 opacityCurvePadding[4];
    LookSourceTail tail;
};

#endif
