// SPDX-License-Identifier: CC0-1.0
// The record an effect spawner shares with its copies (+0x2D0), as the code that reads its look
// (world_listed_object.cpp's ApplyLookSourceToListedObject, effect_spawner.cpp's
// FillLookDirectionBlock) sees it. Written for this project from what retail's code does.
#ifndef LOOK_SOURCE_H
#define LOOK_SOURCE_H

#include "shapes.h"

// The part of the record from +0x120 that ApplyLookSourceToListedObject reads through one pointer.
struct LookSourceTail {
    u8 pad00[0x10];
    s32 still;          // 0x130
    s32 anim;           // 0x134: the anim record's key (AssignAnimRecord)
    u8 pad18[0x20 - 0x18];
    Vec3 curve140;      // 0x140: quadratic coefficients (RemapQuadraticParameter)
    u8 pad2C[0x30 - 0x2C];
    Quad16 registerCurve; // 0x150: the texture register curve a listed object takes when no rate is set
    Vec3 curve160;      // 0x160
    u8 pad4C[0x50 - 0x4C];
    s32 rateOverDuration; // 0x170: non-zero: the rate is the register count over the source's duration
    f32 rateSpan;       // 0x174: the time the register count is spread over
    u8 pad58[0x5C - 0x58];
    s32 colorCount;     // 0x17C
    u8* colors;         // 0x180: colorCount colors of four bytes
    s32 pairedColors;   // 0x184: copied to WorldListedObject::pairedColors
    u8 pad68[0x70 - 0x68];
    s32 particleMode;   // 0x190: copied to WorldListedObject::particleMode
    f32 f194;           // 0x194
};

// The record ApplyLookSourceToListedObject copies a world-listed object's look from (an effect spawner's
// +0x2D0), as far as it reads it.
struct LookSource {
    u8 pad00[0x7C];
    void* spinFrame;        // 0x7C: the frame the spin is taken in (FillLookDirectionBlock); the
                            // same slot as EffectSpawnerRecord::target
    u8 pad80[0xB0 - 0x80];
    Vec4 acceleration;      // 0xB0: FillLookDirectionBlock copies it to the block's 0x10, an effect's
                            // Effect::acceleration (SpawnRecordEffects fills the block at Effect::drag);
                            // the source is still when it, drag and spinRate are 0
    f32 drag;               // 0xC0: copied to the block's 0x00, an effect's Effect::drag
    f32 spinRate;           // 0xC4: copied to the block's 0x20, the rate the spin block turns at
                            // (EffectSpinRecord::rate, TurnMatrixBySpin)
    u8 padC8[0xD0 - 0xC8];
    Quad16 spinAxis;        // 0xD0: the axis the spin turns about, made unit length (the z axis
                            // when too short) by FillLookDirectionBlock
    s32 spinMode;           // 0xE0: copied to the block's mode (EffectSpinRecord::mode)
    u8 padE4[0xF4 - 0xE4];
    f32 duration;           // 0xF4: a time the curves and the rate are taken over
    u8 padF8[0x110 - 0xF8];
    Vec3 curve110;          // 0x110: quadratic coefficients (RemapQuadraticParameter)
    u8 pad11C[0x120 - 0x11C];
    LookSourceTail tail;    // 0x120
};

#endif
