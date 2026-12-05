// SPDX-License-Identifier: CC0-1.0
// Kind t219c: the records of class 0x1E's list (EffectOwner::effects) -- the effects a part with
// collision shows: a spark, a flash, a ring that follows a body. Written for this project from
// what retail's code does (config/us/tables.tsv, src/main/class_descriptors.cpp, effect.cpp).
//
// CreateEffect(kind, owner) takes a record from the world's pool at World+0x1B2C (0x180 records
// of 0x140 bytes), zeroes it, stores the kind's table (GetEffectKindTable: kind 0 is g_basicEffectMethods, kind
// 2 on g_fallingEffectMethods and the next 26 tables, 0x20 bytes apart; no kind 1) at +0, the kind at +4 and
// the 1E object at +0xC, links it into the list (link at +0x10) and counts a use (+8).
// RemoveEffect takes it out again and, when the last use goes, ReleaseEffect runs its end
// hooks and gives it back to the pool.
//
// The kinds, by what their own slots do (config/names.tsv names each table g_<kind>EffectMethods):
// 0 basic (the shared slots only), 2 falling, 3 rising, 4 impact, 5 growing, 6 shrinking fall,
// 7 dropping, 8 streak, 9 scaled, 10 trail segment, 11 spawning, 12 follow-up, 13 wide trail
// segment, 14 short falling, 15 emitter, 16 camera space, 17 long streak, 18 phased, 19
// projectile, 20 hit mark, 21 tumbling, 22 aimed, 23 streaked, 24 spinning, 25 facing, 26 delayed
// and 27 message.
//
// The 27 kinds share one layout: the header and the fields the shared slots read are the same
// for all, and each kind's own fields sit in the span from +0x28 to +0x140 where the others
// leave it free. Where two kinds read one offset differently (a float, an integer, a pointer),
// a union holds them. The tables are defined in src/main/class_descriptors.cpp as arrays of function
// pointers; EffectKindMethods gives their slots types.
#ifndef EFFECT_H
#define EFFECT_H

#include "common.h"
#include "placed_object.h"

struct EffectOwner;     // the owner (include/effect_owner.h)
struct Collider;        // the body some records follow (include/collider.h)
struct Effect;
struct Oscillator;  // class 0x8D (include/oscillator.h)

// A 16-byte, 16-aligned block moved as one quadword.
struct __attribute__((aligned(16))) EffectQuad {
    s32 a, b, c, d;
};

// The 8 slots of a kind's table. Slot 0 is the kind's set-up (the creator calls it right after
// CreateEffect with the place); 3, 4, 5, 6 and 7 are mostly the shared MoveEffect,
// UpdateEffect, DrawEffect, EndEffect and HandleEffectContact.
struct EffectKindMethods {
    void (*init)(Effect* self, void* pos, f32 scale, s32 flags);         // 0x00: set-up
    void (*applySpawnerRecord)(Effect* self, void* other);               // 0x04: SpawnRecordEffects calls it with the spawner's record after the set-up (CopyEffectSourceIds, RandomizeEffectSpin, ResolveEffectTarget, ...)
    void (*release)(Effect* self);                                       // 0x08: ReleaseEffect calls it when the last use goes (DetachTrailSegment)
    void (*move)(Effect* self, f32 dt);                                  // 0x0C: moves it (MoveEffectsAndBounds; MoveEffectsAndBounds)
    void (*update)(Effect* self, f32 dt);                                // 0x10: every frame (UpdateEffectOwner)
    void (*draw)(Effect* self, void* other);                             // 0x14: DrawEffects
    void (*end)(Effect* self, s32 flag);                                 // 0x18: end (UpdateEffect; UpdateEffect)
    s32 (*handleContact)(Effect* self, void* other, void* a2, void* a3); // 0x1C: contact (CollideEffects; HandleEffectContact)
};

// What a record runs when it ends (+0x118, the list ReleaseEffect walks).
struct EffectEndHook {
    void (*fn)(void* payload, s32 kind, Effect* owner);     // 0x00
    void* payload;                                          // 0x04
    u8 pad08[0x10 - 0x08];                                  // 0x08
    EffectEndHook* next;                                    // 0x10
};

// The parameter block a kind-0x10 record points to (+0x130): g_coinCollectEffectParams, g_extraLifeCollectEffectParams and
// g_clueBottleEffectParams, 0x70 bytes each, const data of the three owners that create such a record
// (SetCoinPickupState, SetExtraLifePickupState, CollectClueBottle). Six rows of floats, then the function the
// record runs with its owner (+0x134) when it ends (RunEffectEndCallback). The block is 16-aligned:
// InitCameraSpaceEffect copies its sixth row (+0x50) with one lq. So g_clueBottleEffectParams
// starts object_gatherer.cpp's .data on 16, 8 bytes after swamp_skiff.cpp's ends (the
// linker's padding).
struct __attribute__((aligned(16))) T219C_Params {
    f32 rows[24];                   // 0x00
    void (*fn60)(void* owner);      // 0x60
    u8 pad64[0x70 - 0x64];          // 0x64
};

struct Effect {
    const EffectKindMethods* vt; // 0x00
    s32 kind;               // 0x04
    s32 uses;               // 0x08: CountEffectUse counts one, ReleaseEffect ends at 0
    EffectOwner* owner;     // 0x0C: the 0x1E object whose list holds it
    Effect* next;           // 0x10: the link in EffectOwner::effects
    Effect* prev;           // 0x14
    f32 start;              // 0x18: the time it began (g_gameTime)
    f32 life;               // 0x1C: how long it lasts (UpdateEffect)
    union {
        s32 objectBits;     // 0x20: the same object, stored from the world's keyed objects (g_currentWorld + 0x1CEC ..)
        void* object;       // 0x20: the object it shows: drawn at its place (DrawEffectAt, DrawStreakEffect), its bound radius and mesh used at a contact (HandleEffectContact)
    };
    Collider* target;       // 0x24: the body it follows (UpdateEffect, EndEffectWithImpact)
    u8 pad28[0x30 - 0x28];  // 0x28
    union {
        EffectQuad scaleCurveQuad; // 0x30
        f32 scaleCurve[3];  // 0x30: its scale, a quadratic of the fraction of its life gone (DrawEffectAt, HandleEffectContact, SplitTrailSegment)
    };
    EffectQuad alphaCurve;    // 0x40
    Vec4 rotation[3];         // 0x50: the placement (DrawEffect reads it with the one at +0x80)
    EffectQuad pos;           // 0x80: the effect's current point
    EffectQuad prevPos;       // 0x90: the point it was at last frame
    union {
        EffectQuad velocity;       // 0xA0
        u8 padA0[0xB0 - 0xA0];     // 0xA0
    };
    union {
        f32 drag;           // 0xB0: its velocity's drag, per second (MoveTrailSegment, MoveTumblingEffect); with acceleration, the block TurnMatrixBySpin reads (MoveEffect)
        s32 dragBits;       // 0xB0
    };
    u8 padB4[0xC0 - 0xB4];  // 0xB4
    union {
        EffectQuad accelerationQuad; // 0xC0
        Vec4 acceleration;  // 0xC0: added to the velocity each second (MoveTrailSegment, IsAccelerationNegligible); the world's gravity for kinds 3, 7 and 26
    };
    u8 padD0[0x100 - 0xD0]; // 0xD0
    Vec4 spin;             // 0x100: a spin the effect turns by (MoveEffect)
    union {
        s32 spinDragBits;   // 0x110
        f32 spinDrag;       // 0x110: its drag, per second (MoveEffect)
    };
    Oscillator* oscillator;     // 0x114: the oscillator of the object it hit (OscPart::owner), which moves it
    EffectEndHook* hooks;       // 0x118: run at its end (ReleaseEffect)
    u8 pad11C[0x120 - 0x11C];   // 0x11C
    union {
        f32 radius;         // 0x120: kind 24's radius at a contact (HandleEffectContact) and how far along Z from its point it is drawn (DrawSpinningEffect)
        f32 tailTime;       // 0x120: kinds 8 and 17: the longest time back along its velocity its streak starts (0.05, 0.15; DrawStreakEffect)
        f32 cameraPoint;    // 0x120: kind 16: its point in the camera's frame, four floats to 0x12C (InitCameraSpaceEffect, MoveCameraSpaceEffect)
        f32 turnAxis;       // 0x120: kind 26: the axis it turns about, four floats to 0x12C, by turnAngle over its life (TakeDelayedEffectSourcePose, MoveDelayedEffect)
        s32 mode;           // 0x120
        void* host;         // 0x120: the object it is tied to: kinds 15, 20 and 25 sit in its frame (DrawEmitterEffect, DrawHitMarkEffect, DrawFacingEffect), kind 27 sends it messages (SendEffectMessagesAtRate); UpdateEffectUntilDetached ends it when the object is detached
    };
    union {
        f32 bounce;         // 0x124: kind 24's bounce at a contact (HandleEffectContact; 0.7 for the others)
        f32 phase;          // 0x124: kind 18's cycling phase, 0 to 1 (AdvanceEffectPhases, DrawPhasedEffect)
        f32 messageRate;    // 0x124: kind 27's messages per unit of time (SendEffectMessagesAtRate)
        s32 flashesLeft;    // 0x124: kind 15's camera-space flashes still to make (UpdateEmitterEffect)
        s32 facesCamera;    // 0x124: kind 19: drawn with its up toward the camera (DrawProjectileEffect)
        s32 strikes;        // 0x124: kind 23: sends what it hits an attack event (HandleStreakedEffectImpact)
        Effect* anchorEffect; // 0x124: a trail segment's anchor of kinds 1 and 3: the effect its far end follows (SetTrailSegmentAnchor)
    };
    union {
        f32 friction;       // 0x128: kind 24's friction at a contact (HandleEffectContact; 0.8 for the others)
        f32 messageCarry;   // 0x128: kind 27's fraction of a message carried to the next update (SendEffectMessagesAtRate)
        s32 pieceCount;     // 0x128
        Effect* anchorObject; // 0x128: a trail segment's anchor of kind 2: the placed object its far end follows (SetTrailSegmentAnchor), held under the effect's type as SplitTrailSegment passes either anchor on
    };
    s32 startPointId;               // 0x12C: kind 18's point the strip starts at (DrawPhasedEffect)
    union {
        const T219C_Params* params; // 0x130: kind 16's block
        s32 (*points)(void* src, s32 max, void* out); // 0x130: kind 18's points, from source (DrawPhasedEffect)
        f32 turnAngle;      // 0x130: kind 26: the angle it turns by over its life, about turnAxis (TakeDelayedEffectSourcePose)
    };
    union {
        void* source;       // 0x134: the object it comes from: kind 16's owner its block's function gets at the end (RunEffectEndCallback), kind 18's source of points (DrawPhasedEffect), kind 26's object whose pose it takes and then removes (TakeDelayedEffectSourcePose)
        s32 sourceBits;     // 0x134
    };
    u8 pad138[0x140 - 0x138];   // 0x138
};

typedef char check_EffectQuad[sizeof(EffectQuad) == 0x10 ? 1 : -1];
typedef char check_EffectEndHook[sizeof(EffectEndHook) == 0x14 ? 1 : -1];
typedef char check_T219C_Params[sizeof(T219C_Params) == 0x70 && __alignof__(T219C_Params) == 16 ? 1 : -1];
typedef char check_Effect[sizeof(Effect) == 0x140 ? 1 : -1];

#endif
