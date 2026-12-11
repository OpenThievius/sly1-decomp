// SPDX-License-Identifier: CC0-1.0
// Class 0x4D (descriptor 0x640 bytes, parent 0x02), the particle system: the particles of one
// effect spawner (EffectSpawner::particleOwner), kept in chunks of 0x2C (OwnedRecord, from the
// world's pool at +0x1B40), moved each frame (MoveWorldListedObject) and drawn as camera-facing
// sprites by the VU1 particle microprograms (WriteListedObjectParticlePacket). Its look (texture
// frames, colors, the curves of size, opacity, frame and color weight over a particle's age, the
// sprite kind) comes from the spawner's record (ApplyLookSourceToListedObject). The unused ones wait
// on the world's list at +0x1CC0, the ones in use on the list at +0x1CB4. Written for this project
// from what retail's code does (matching/config/us/classes.tsv).
//
// Fields follow the parent's and end at the size the descriptor gives; the pads keep every
// field at its retail offset. Its methods also use two of class 0x02's fields (include/placed_object.h):
// the float at 0x80 and the flags word at 0x2C8.
#ifndef WORLD_LISTED_OBJECT_H
#define WORLD_LISTED_OBJECT_H

#include "placed_object.h"
#include "shapes.h"
struct EffectSpawner;   // effect_spawner.h

struct AnimRecord;      // cursor_animator.h

// A register write of the object's texture setting (RebuildAnimRecordEntries): the value and the GS
// register it goes to (6), as a 16-byte record.
struct __attribute__((aligned(16))) TextureRegWrite {
    u64 value;              // 0x00
    s32 reg;                // 0x08
    s32 pad0C;              // 0x0C
};

// The list at +0x624: first element, a pad, and the offset of the link inside an element
// (ReleaseWorldListedObject walks it).
struct OffsetList {
    sptr head;              // 0x00
    u8 pad04[4];
    s32 link;               // 0x08
};

struct WorldListedObject : PlacedObject {
    EffectSpawner* spawner; // 0x2D0: the spawner it was copied from (CopyWorldListedObject); drawn at each of its feeders
    u8 pad2D4[0x2E0 - 0x2D4];
    u8 sizeCurve[0x10];     // 0x2E0: a particle's size over its age in seconds (the spawn record's +0x140, remapped)
    u8 opacityCurve[0x10];  // 0x2F0: its opacity, likewise (+0x110)
    union {
        Quad16 frameCurve;  // 0x300: the texture frame added to a particle's first frame over its age: zeroed, then
                            // the record's (LookSourceTail::frameCurve) or a rate (ApplyLookSourceToListedObject)
        struct {
            f32 frameStart; // 0x300: its constant term
            f32 frameRate;  // 0x304: its rate: frames a second
        };
    };
    u8 colorWeightCurve[0x10]; // 0x310: the weight of a particle's color with pairedColors (+0x160, remapped)
    s32 motionMode;         // 0x320: how its particles move (ParticleMotionMode): 2 gives each chunk an extra record
                            // (AcquireOwnedRecord); 1 when the record's motion is still
    u8 pad324[0x330 - 0x324];
    u8 velocityStep[0x50];  // 0x330: the VelocityStep its moving particles take each step: zeroed, then filled from
                            // the record (FillVelocityStep) for PARTICLE_MOTION_MOVING
    AnimRecord* textureRecord; // 0x380: the record of its particles' textures and blend (AssignAnimRecord);
                            // UpdateWorldListedObject and UpdateMatchingListedObjects test its area mask
    s32 frameCount;         // 0x384: the texture frames, a power of two up to 16 (RebuildAnimRecordEntries)
    u8 pad388[0x390 - 0x388];
    TextureRegWrite frames[32]; // 0x390: one TEX0 write for each texture entry, the first ones doubled to fill frameCount
    s32 colorCount;         // 0x590: the colors in colors: the record's (ApplyLookSourceToListedObject), or 1 taken from
                            // the texture record (AssignAnimRecord)
    u8 colors[32][4];       // 0x594: halved bytes (the GS's 0x80 is full): the record's colors last first, or the
                            // texture record's bytes 4..7
    s32 pairedColors;       // 0x614: the colors go in pairs: each particle takes an even index and is drawn with
                            // the next color, scaled by colorWeightCurve (the microprograms' flag bit 0)
    s32 spriteKind;         // 0x618: the microprogram its particles are drawn with (ParticleSpriteKind)
    f32 stretchScale;       // 0x61C: a stretched particle spans its velocity times this times the frame step
    s32 particleCount;      // 0x620: the live particles of all its chunks; cleared by ResetFirstListedObject
    OffsetList chunks;      // 0x624: its particle chunks (OwnedRecord), linked at OwnedRecord::next
    WorldListedObject* next; // 0x630: in World::registeredListedObjects (UpdateMatchingListedObjects)
    u8 pad634[0x640 - 0x634];
};

typedef char check_WorldListedObject[sizeof(WorldListedObject) == 0x640 ? 1 : -1];

void InitWorldListedObject(WorldListedObject* self);                       // slot 0
void LeaveWorldLists(WorldListedObject* self);                             // slot 6
void ReleaseWorldListedObject(WorldListedObject* self);                    // slot 7
void UpdateWorldListedObject(WorldListedObject* self, f32 dt);             // slot 17
void CopyWorldListedObject(WorldListedObject* self, BaseObject* src);      // slot 23
struct ScaledBlockSource;
void SubmitWorldListedObjectBlock(WorldListedObject* owner, s32 unused, ScaledBlockSource* src); // slot 37

#endif
