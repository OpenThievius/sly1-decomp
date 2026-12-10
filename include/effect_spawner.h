// SPDX-License-Identifier: CC0-1.0
// Class 0x50 (descriptor 0x350 bytes, parent 0x02), an object that owns a 0x200-byte record
// (+0x2D0) shared with its copies and resolves the objects its ids name after loading. Written
// for this project from what retail's code does (matching/config/us/classes.tsv).
//
// Fields follow the parent's and end at the size the descriptor gives; the pads keep every
// field at its retail offset. Class 0x4D's slot 23 also copies class 0x02's float at 0x80
// (include/placed_object.h) from it.
#ifndef EFFECT_SPAWNER_H
#define EFFECT_SPAWNER_H

#include "placed_object.h"
#include "path_curve.h"
#include "transform_object.h"
#include "shapes.h"   // Quad16

struct SpawnFrame;      // effect_spawner.cpp
struct BufferedStream;

// Two floats a random value is taken between (RandomFloatInRange), copied as one unaligned doubleword.
struct ParticleRange {
    f32 lo;
    f32 hi;
};

struct RecordMember;   // transform_object.h

// The record the object points to (LoadEffectSpawner makes it, GetOwnSpawnRecord makes it the object's
// own before a change, ResolveEffectSpawnerLinks fills it from the ids).
struct __attribute__((aligned(16))) EffectSpawnerRecord {
    s32 uses;               // 0x00: objects sharing it
    u8 pad04[0x10 - 0x04];
    s32 kind;               // 0x10: 3, 4 seen
    u8 pad14[0x20 - 0x14];
    union {
        struct {
            union {
                PathCurve* keyCurve;     // 0x20: the key-frame curve found by index (LoadEffectSpawner)
                s32 linkCount;           // 0x20: a value taken from another object (ResolveEffectSpawnerLinks)
            };
            void* links;            // 0x24: the kind 3 link records
            u8 pad28[0x40 - 0x28];
        };
        Vec4 sourcePoint;   // 0x20: a point (PlaceEffectAtSource)
        f32 box20[8];       // 0x20: kind 1's box: two corners (WrapSpawnerParticlesIntoBox)
    };
    u8 pad40[0x78 - 0x40];
    SpawnFrame* frame;      // 0x78: a frame the record's points are placed in (GenerateSpawnSetupPair)
    BaseObject* target;     // 0x7C
    s32 secondVelocityMode; // 0x80: how the second end of a setup pair takes its velocity (1, 2 or 3)
    u8 pad84[0x110 - 0x84];
    Quad16 effectAlphaCurve; // 0x110: copied into the alpha curve of each effect it makes (SpawnRecordEffects)
    s32 effectMode;         // 0x120: 1 when the record spawns individual effects
    u8 pad124[0x130 - 0x124];
    union {
        struct {
            s32 motionMode;         // 0x130: what the listed object its particles go to takes as its mode (ApplyLookSourceToListedObject): 0 they move (their look direction is filled), 1 still, 2 each has a second end (GenerateSpawnSetupPair) and needs a render slot (EmitParticleChunk, SpawnEffectsFromRecord)
            u8 pad134[0x178 - 0x134];
            s32 randomSecondFrame;  // 0x178: set, each particle gets a random second frame
            u8 pad17C[0x188 - 0x17C];
            s32 memberId;           // 0x188: the id of the member object (0x18C) ResolveSpawnRecordTargets looks up while effectMode is 0; -1 for none
        };
        CappedWordList streamIds;    // 0x130: the ids the record reads from the stream
    };
    RecordMember* member;   // 0x18C: the member object the record belongs to (its rec at 0x90 is this record)
    u8 pad190[0x198 - 0x190];
    s32 skipCameraFacing;   // 0x198: clear, a particle's second frame turns toward the camera (EmitParticleChunk)
    ParticleRange range19C; // 0x19C: the range of a particle's second frame
    s32 randomTurn;         // 0x1A4: set, each particle gets a random turn
    u8 pad1A8[0x1B0 - 0x1A8];
    s32 effectKind;         // 0x1B0: -1 or a value; set, starting the spawner sets effectMode (StartEffectSpawner); with
                            // effectMode 1, a record member's point events are kind 0x14 for 4 and 0x24 for 2
                            // (BroadcastPointEvent, NotifyPlayerGroundObject)
    u8 pad1B4[0x1C0 - 0x1B4];
    f32 poly1C0[3];         // 0x1C0: a quadratic (AimEffectAtNearestObject)
    u8 pad1CC[0x1D8 - 0x1CC];
    BaseObject* found[3];   // 0x1D8: objects named by the ids
    u8 pad1E4[0x1E8 - 0x1E4];
    f32 boundsMargin;       // 0x1E8
    u8 pad1EC[0x1F0 - 0x1EC];
    union {
        f32 radius;         // 0x1F0: kind 24's radius, the effect's own (RandomizeEffectSpin); 25 by default (SetSpawnRecordKind)
        s32 kindFlag;       // 0x1F0: kinds 19 and 23: the effect's facesCamera or strikes (CopyEffectSourceIds, PlaceEffectAtSource)
        s32 targetId;       // 0x1F0: kind 27: the id of the object it sends messages to (ResolveEffectTarget); -1 by default
    };
    union {
        s32 placedMode;     // 0x1F4: kind 23: the effect's mode (PlaceEffectAtSource)
        f32 bounce;         // 0x1F4: kind 24's bounce, the effect's own (RandomizeEffectSpin); 0.8 by default
        f32 messageRate;    // 0x1F4: kind 27's messages per unit of time, the effect's own (ResolveEffectTarget); 10 by default
    };
    f32 friction;           // 0x1F8: kind 24's friction, the effect's own (RandomizeEffectSpin); 0.8 by default
    u8 pad1FC[0x200 - 0x1FC];
};

typedef char check_Rec50[sizeof(EffectSpawnerRecord) == 0x200 ? 1 : -1];

struct EffectSpawner : PlacedObject {
    EffectSpawnerRecord* rec; // 0x2D0
    s32 mode;               // 0x2D4: -1 at setup; the mode, 0 to 3, chosen when it starts (StartEffectSpawner)
    s32 remaining;          // 0x2D8: -1 at setup
    union {
        struct {
            f32 delayMin;   // 0x2DC: 10.0 at setup
            f32 delayMax;   // 0x2E0: 10.0 at setup
        };
        ParticleRange delay;      // 0x2DC: where the first delay is taken from
    };
    s32 scaleByVolume;      // 0x2E4: set, the volume of the record's box scales the rate
    f32 chance;             // 0x2E8: the chance a burst is followed by a hold (StartEffectSpawner, UpdateEffectSpawner)
    ParticleRange holdTime; // 0x2EC: how long such a hold lasts
    f32 targetCount;        // 0x2F4
    union {
        s64 key2F8;         // 0x2F8: the two ids, tested together against -1
        s32 linkIds[2];     // 0x2F8, 0x2FC
    };
    s32 id300;              // 0x300
    s32 id304;              // 0x304
    s32 triggered;          // 0x308: set, a burst spawner starts stopped and stops again after each burst, so it bursts once per ResumeEffectSpawner
    s32 id30C;              // 0x30C
    s32 sharedId;           // 0x310: -1 at setup
    ObjectList feeders;     // 0x314: the spawners that feed this shared one (StartEffectSpawner), linked through feederLink
    EffectSpawner* feederLink[2]; // 0x320: this spawner's link in a shared spawner's feeder list: next, previous
    f32 rate;               // 0x328: a random delay (StartEffectSpawner)
    f32 rateInterval;       // 0x32C
    f32 nextRateTime;       // 0x330
    f32 rateScale;          // 0x334: the spawn rate's factor: 1.0, the volume of the record's box scaled, or a path follower's nitro fade (EmitPathFollowerWheelParticles)
    f32 margin;             // 0x338: half the side of the box around the target its points wrap in (WrapSpawnerParticlesIntoBox)
    f32 spawnRemainder;     // 0x33C: the fraction of a spawn carried to the next frame (UpdateEffectSpawner)
    f32 heldUntil;          // 0x340: the game time it spawns nothing until (IsEffectSpawnerHeld); -1.0 at setup
    BaseObject* effectOwner; // 0x344: objects it must let go of when told (slot 13)
    BaseObject* particleOwner; // 0x348
    s32 changed;            // 0x34C
};

typedef char check_EffectSpawner[sizeof(EffectSpawner) == 0x350 ? 1 : -1];

void InitEffectSpawner(EffectSpawner* self);                       // slot 0
void CopyEffectSpawner(EffectSpawner* self, EffectSpawner* src);   // slot 9
void LoadEffectSpawner(EffectSpawner* self, BufferedStream* stream); // slot 10
void ReleaseEffectSpawnerHeld(EffectSpawner* self, s32 mode, BaseObject* p); // slot 13
void ResolveEffectSpawnerLinks(EffectSpawner* self);               // slot 15

#endif
