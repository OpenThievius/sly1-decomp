// SPDX-License-Identifier: CC0-1.0
// The effects: short-lived records (0x140 bytes) that each draw a model, one of the world's keyed
// template objects or an object of their own (Effect::object), moved, scaled and faded by
// quadratics of the fraction of their life gone (DrawEffectAt), or a beam between two points
// (DrawBeamBetweenPoints: streaks, trails, shots). An effect owner (class 0x1E, include/effect_owner.h)
// keeps a list of them, moves, updates and draws them, and for an exclusive owner collides them
// with what it touches (CollideEffects). Written for this project from what retail's code does
// (matching/config/us/tables.tsv, src/game/class_descriptors.cpp, effect.cpp).
//
// CreateEffect(kind, owner) takes a record from the world's pool at World+0x1B2C (0x180 records
// of 0x140 bytes), zeroes it, stores the kind's table (GetEffectKindTable: kind 0 is g_basicEffectMethods, kind
// 2 on g_fallingEffectMethods and the next 26 tables, 0x20 bytes apart; no kind 1) at +0, the kind at +4 and
// the 1E object at +0xC, links it into the list (link at +0x10) and counts a use (+8).
// RemoveEffect takes it out again and, when the last use goes, ReleaseEffect runs its end
// hooks and gives it back to the pool. They are made one at a time by the code that needs them
// (pickups, the Binocucom, the key scene) or in numbers by an effect spawner's record
// (SpawnRecordEffects, include/effect_spawner.h); particles are another system (class 0x4D,
// include/particle_system.h).
//
// The kinds, by what their own slots do (config/names/data.tsv names each table g_<kind>EffectMethods),
// are listed in EffectKind below. The 27 kinds share one layout: the header and the fields the
// shared slots read are the same for all, and each kind's own fields sit in the span from +0x28
// to +0x140 where the others leave it free. Where two kinds read one offset differently (a float,
// an integer, a pointer), a union holds them. The tables are defined in
// src/game/class_descriptors.cpp as arrays of function pointers; EffectKindMethods gives their
// slots types.
#ifndef EFFECT_H
#define EFFECT_H

#include "common.h"
#include "placed_object.h"

struct EffectOwner;     // the owner (include/effect_owner.h)
struct Collider;        // the body some records follow (include/collider.h)
struct Effect;
struct Oscillator;  // class 0x8D (include/oscillator.h)

// The phases of a phased effect (kind 18; mode, SetEffectPhase).
enum EffectPhase {
    EFFECT_PHASE_NONE = -1,         // not started yet (InitPhasedEffect)
    EFFECT_PHASE_FADE_IN = 0,       // 0.25 s
    EFFECT_PHASE_STEADY = 1,        // for as long as its source keeps it
    EFFECT_PHASE_FADE_OUT = 2,      // 0.5 s, then it is removed
};

// The effect kinds, the numbers CreateEffect and a spawn record's effectKind take, named after
// their tables (GetEffectKindTable). There is no kind 1. Where the code shows a use, it is given.
enum EffectKind {
    EFFECT_KIND_BASIC = 0,              // the shared slots only
    EFFECT_KIND_FALLING = 2,            // falls with gravity for 5 s and, back inside its collider, leaves an impact
                                        // (EndEffectWithImpact): the burst a fast body throws up from a liquid
                                        // volume's surface (SpawnSurfaceContactEffects) [inference: droplets]
    EFFECT_KIND_RISING = 3,             // rises (-0.2 gravity, drag -8), wobbling, and leaves an impact when it
                                        // comes out of its collider [inference: a bubble]
    EFFECT_KIND_IMPACT = 4,             // grows and fades where something meets a surface: a falling effect's landing,
                                        // the splash of a body in a liquid volume (SpawnSurfaceContactEffects),
                                        // an effect touching a liquid volume (SpawnBriefEffectAt)
    EFFECT_KIND_GROWING = 5,
    EFFECT_KIND_SHRINKING_FALL = 6,
    EFFECT_KIND_DROPPING = 7,
    EFFECT_KIND_STREAK = 8,             // a beam behind it along its velocity
    EFFECT_KIND_SCALED = 9,
    EFFECT_KIND_TRAIL_SEGMENT = 10,     // one piece of a trail (SplitTrailSegment makes the next)
    EFFECT_KIND_SPAWNING = 11,          // makes a follow-up effect 0.15 s after it starts
    EFFECT_KIND_FOLLOW_UP = 12,
    EFFECT_KIND_WIDE_TRAIL_SEGMENT = 13,
    EFFECT_KIND_SHORT_FALLING = 14,
    EFFECT_KIND_EMITTER = 15,           // turns and makes camera-space flashes as it faces the camera
    EFFECT_KIND_CAMERA_SPACE = 16,      // the flash that flies from a collected coin, extra life or clue bottle to
                                        // its place on the screen (CollectFlightParams)
    EFFECT_KIND_LONG_STREAK = 17,
    EFFECT_KIND_PHASED = 18,            // the Binocucom's markers: a strip of dashes around an object (DrawPhasedEffect)
    EFFECT_KIND_PROJECTILE = 19,        // flies along its velocity and leaves a hit mark where it hits
    EFFECT_KIND_HIT_MARK = 20,          // a mark held on the object hit
    EFFECT_KIND_TUMBLING = 21,          // flips end over end and leaves a hit mark
    EFFECT_KIND_AIMED = 22,             // a beam shot to the nearest collider in its way
    EFFECT_KIND_STREAKED = 23,          // a shot that may strike (ATTACK_KIND_PROJECTILE) and bounce
    EFFECT_KIND_SPINNING = 24,          // a spinning piece that bounces with its own radius, bounce and friction:
                                        // the Lucky Charm Sly loses when hit (FinishSwitchedCollider)
    EFFECT_KIND_FACING = 25,            // a model turned to the camera: a pickup's glint (UpdatePickup)
    EFFECT_KIND_DELAYED = 26,           // carries an object from its source's pose to its own place: the effects that
                                        // fly between Sly and the keys in the key scene (HandlePlayerNotification)
    EFFECT_KIND_MESSAGE = 27,           // sends its host its position at a rate (SendEffectMessagesAtRate)
};

// The 8 slots of a kind's table. Slot 0 is the kind's set-up (the creator calls it right after
// CreateEffect with the place); 3, 4, 5, 6 and 7 are mostly the shared MoveEffect,
// UpdateEffect, DrawEffect, EndEffect and HandleEffectContact.
struct EffectKindMethods {
    void (*init)(Effect* self, void* pos, f32 scale, Collider* target);  // 0x00: set-up
    void (*applySpawnerRecord)(Effect* self, void* other);               // 0x04: SpawnRecordEffects calls it with the spawner's record after the set-up (CopyEffectSourceIds, RandomizeEffectSpin, ResolveEffectTarget, ...)
    void (*release)(Effect* self);                                       // 0x08: ReleaseEffect calls it when the last use goes (DetachTrailSegment)
    void (*move)(Effect* self, f32 dt);                                  // 0x0C: moves it (MoveEffectsAndBounds)
    void (*update)(Effect* self, f32 dt);                                // 0x10: every frame (UpdateEffectOwner)
    void (*draw)(Effect* self, void* other);                             // 0x14: DrawEffects
    void (*end)(Effect* self, s32 flag);                                 // 0x18: end (UpdateEffect)
    s32 (*handleContact)(Effect* self, void* hitPart, void* hitPoint, void* hitNormal); // 0x1C: contact (CollideEffects; HandleEffectContact)
};

// What a record runs when it ends (+0x118, the list ReleaseEffect walks).
struct EffectEndHook {
    void (*fn)(void* payload, s32 kind, Effect* owner);     // 0x00
    void* payload;                                          // 0x04: what fn is called with, of the kind fn takes: the listening object (AddEffectListener) or AddEffectCallback's payload
    u8 pad08[0x10 - 0x08];                                  // 0x08
    EffectEndHook* next;                                    // 0x10
};

// The parameter block a kind-16 effect (EFFECT_KIND_CAMERA_SPACE) points to (+0x130):
// g_coinCollectEffectParams, g_extraLifeCollectEffectParams and g_clueBottleEffectParams, 0x70
// bytes each, const data of the three owners that create such an effect (SetCoinPickupState,
// SetExtraLifePickupState, CollectClueBottle). Six rows of four floats, all in the camera's frame
// but the last: rows[0..3] the point the flash ends at (its place on the screen), rows[4..7] its
// velocity there, rows[8..11] and rows[12..15] the least and most of its random start velocity
// (InitCameraSpaceEffect), rows[16..19] the axis it spins about (DrawCameraSpaceEffect) and
// rows[20..23] its size curve; then the function run with its owner (+0x134) when it arrives
// (RunEffectEndCallback). The block is 16-aligned: InitCameraSpaceEffect copies its sixth row
// (+0x50) with one lq. So g_clueBottleEffectParams starts object_gatherer.cpp's .data on 16, 8
// bytes after swamp_skiff.cpp's ends (the linker's padding).
struct __attribute__((aligned(16))) CollectFlightParams {
    f32 rows[24];                   // 0x00
    void (*onArrive)(void* owner);  // 0x60: hands the player what was collected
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
    BaseObject* object;     // 0x20: the object it shows, one of the world's keyed objects (g_currentWorld + 0x1CEC ..): drawn at its place (DrawEffectAt, DrawStreakEffect), its bound radius and mesh used at a contact (HandleEffectContact)
    Collider* target;       // 0x24: the body it follows (UpdateEffect, EndEffectWithImpact)
    u8 pad28[0x30 - 0x28];  // 0x28
    union {
        Vec4 scaleCurveQuad;  // 0x30
        f32 scaleCurve[3];  // 0x30: its scale, a quadratic of the fraction of its life gone (DrawEffectAt, HandleEffectContact, SplitTrailSegment)
    };
    Vec4 alphaCurve;          // 0x40: its alpha, a quadratic of the fraction of its life gone (DrawEffectAt)
    Vec4 rotation[3];         // 0x50: the placement (DrawEffect reads it with the one at +0x80)
    Vec4 pos;                 // 0x80: the effect's current point
    Vec4 prevPos;             // 0x90: the point it was at last frame
    Vec4 velocity;            // 0xA0
    union {
        f32 drag;           // 0xB0: its velocity's drag, per second (MoveTrailSegment, MoveTumblingEffect); with acceleration, the block BuildVelocityStepMatrix reads (MoveEffect)
        s32 dragBits;       // 0xB0
    };
    u8 padB4[0xC0 - 0xB4];  // 0xB4
    Vec4 acceleration;      // 0xC0: added to the velocity each second (MoveTrailSegment, IsAccelerationNegligible); the world's gravity for kinds 2, 6, 14 and 26, half of it for 7, -0.2 of it for 3
    f32 swirlRate;          // 0xD0: with drag and acceleration, the VelocityStep BuildVelocityStepMatrix reads
                            // (MoveEffect): the turn of the velocity about swirlAxis, radians a second
    u8 padD4[0xE0 - 0xD4];  // 0xD4
    Vec4 swirlAxis;         // 0xE0
    s32 swirlMode;          // 0xF0: 1 takes swirlAxis in swirlFrame's axes
    BaseObject* swirlFrame; // 0xF4
    u8 padF8[0x100 - 0xF8]; // 0xF8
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
        s32 mode;           // 0x120: kind 18's EffectPhase (SetEffectPhase); the trail segments' anchor (SetTrailSegmentAnchor)
        PlacedObject* host; // 0x120: the object it is tied to: kinds 15, 20 and 25 sit in its frame (DrawEmitterEffect, DrawHitMarkEffect, DrawFacingEffect), kind 27 sends it messages (SendEffectMessagesAtRate); UpdateEffectUntilDetached ends it when the object is detached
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
        const CollectFlightParams* params; // 0x130: kind 16's block
        s32 (*points)(void* src, s32 max, void* out); // 0x130: kind 18's points, from source (DrawPhasedEffect)
        f32 turnAngle;      // 0x130: kind 26: the angle it turns by over its life, about turnAxis (TakeDelayedEffectSourcePose)
    };
    union {
        BaseObject* source; // 0x134: the object it comes from: kind 16's owner its block's function gets at the end (RunEffectEndCallback), kind 18's source of points (DrawPhasedEffect), kind 26's object whose pose it takes and then removes (TakeDelayedEffectSourcePose)
        s32 sourceBits;     // 0x134
    };
    u8 pad138[0x140 - 0x138];   // 0x138
};

// A point of a convex hull seen from the camera (ComputeHullSeenFromCamera, ComputeProjectedHull,
// 0x30 bytes): where it is, where it projects (x and y over z), and its angle about the lowest
// one, which CompareByFloatKeyAscending sorts by. A marker's points callback
// (ReadMarkerEffectPoint, binocucom.cpp) hands its buffer of points over as these.
struct HullPoint {
    Vec4 world;             // 0x00
    Vec4 screen;            // 0x10
    f32 angle;              // 0x20
    u8 pad24[0x30 - 0x24];
};

typedef char check_EffectEndHook[sizeof(EffectEndHook) == 0x14 ? 1 : -1];
typedef char check_CollectFlightParams[sizeof(CollectFlightParams) == 0x70 && __alignof__(CollectFlightParams) == 16 ? 1 : -1];
typedef char check_Effect[sizeof(Effect) == 0x140 ? 1 : -1];

#endif
