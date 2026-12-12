// SPDX-License-Identifier: CC0-1.0
// Class 0x8D (descriptor g_oscillatorClass, 0x8F0 bytes), a direct child of 0x01: an oscillator.
// Written for this project from what retail's code does (matching/config/us/classes.tsv). Fields follow
// the parent's 0x34 bytes; pads keep each at its retail offset.
#ifndef OSCILLATOR_H
#define OSCILLATOR_H

#include "base_object.h"
#include "placed_object.h"

// Four rows an oscillator entry writes (EvaluateOscillator): a kind-1 entry the three of a matrix.
struct OscillatorFrame {
    Vec4 r[4];
};

struct Oscillator;
struct OscMesh;

// A part an oscillator moves (the list at +0x8E0, AttachPartToOscillator): the object, its mesh, how
// the vertices' weights are taken (mode: -1 all 1, 0 to 3 the distance from the part's frame with
// an axis left out, 4 to 6 one axis), the distances between which the weight goes from
// startWeight to endWeight, and the frame. A placed object an oscillator moves holds its
// part at PlacedObject::oscillatorPart, and its readers take the oscillator from the part's owner.
struct OscPart {
    PlacedObject* obj;      // 0x00
    OscMesh* mesh;          // 0x04
    u8 pad08[0x0C - 0x08];
    Oscillator* owner;      // 0x0C: the oscillator whose list holds the part (AttachPartToOscillator)
    u8 pad10[0x20 - 0x10];
    s32 mode;               // 0x20
    f32 endDistance;        // 0x24: the distance at which the vertex weight is endWeight
    f32 endWeight;          // 0x28: the weight at endDistance
    f32 startDistance;      // 0x2C: the distance at which the vertex weight is startWeight
    f32 startWeight;        // 0x30: the weight at startDistance
    u8 pad34[0x40 - 0x34];
    Vec4 frame[4];          // 0x40: the part's frame, a 4x4 matrix: the weight axis is taken back through its inverse, and with the mesh's matrix it gives the vertices' frame (RefreshOscillatorFrames)
    u8 pad80[0x84 - 0x80];
    OscPart* next;          // 0x84
};

// 0x8D: a mesh deformer. Its entries (0xD0 bytes each, at +0x50) are waves and wobbles; the level
// data adds them and sets their properties (AddOscillatorWave, AddOscillatorWobble and the
// entry's property records, FillObjectPropertyTable). The model parts attached to it
// (AttachPartToOscillator) draw their vertices displaced: each part's vertices get a weight and, per
// wave, their own phase along its axis (RefreshOscillatorFrames), and once a clock time
// EvaluateOscillator writes each entry's frame rows from the clock. The objects that float or
// stand on such a surface ask where its waves put a point (ComputeOscillatorDisplacement), so
// colliders, effects and the swamp skiff move with the drawn surface. It moves no object itself.
// InitOscillator (slot 0) sets the pending id, the current entry and the last time to -1.
struct Oscillator : BaseObject {
    f32 lastTime;           // 0x34: the clock time EvaluateOscillator last ran at (-1.0 at set-up)
    s32 entryCount;         // 0x38: the entries
    s32 nextId;             // 0x3C: the next entry id (an X entry takes it, a YZ entry uses one up)
    s32 pendingId;          // 0x40: the id the next X entry takes as its pair (-1 for none)
    u8 pad44[0x50 - 0x44];
    u8 entries[8 * 0xD0];   // 0x50: the entries, 0xD0 bytes each (viewed as the entry kind each function works on)
    s32 currentEntry;       // 0x6D0: the index of the current entry (-1 for none)
    u8 pad6D4[0x6E0 - 0x6D4];
    OscillatorFrame framesA[4]; // 0x6E0: per frame id, the rows the parts' strips read (AttachPartToOscillator): a wave's
                            //        three-component offset and rate rows, a wobble's turn matrix less the identity
    OscillatorFrame framesB[4]; // 0x7E0: a wave's second set of rows, two components each (the entry's pairs at
                            //        +0x30 and +0x50 [inference: a texture-coordinate offset])
    OscPart* partList;      // 0x8E0: the parts the oscillator moves, linked by next (AttachPartToOscillator)
    s32 framesDirty;        // 0x8E4: set when an entry changed (RefreshOscillatorFrames)
    u8 pad8E8[0x8F0 - 0x8E8];
};

typedef char check_Oscillator[sizeof(Oscillator) == 0x8F0 ? 1 : -1];

void InitOscillator(Oscillator* self);   // slot 0

#endif
