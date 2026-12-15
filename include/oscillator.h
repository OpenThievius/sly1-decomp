// SPDX-License-Identifier: CC0-1.0
// Class 0x8D (descriptor g_oscillatorClass, 0x8F0 bytes), a direct child of 0x01: an oscillator.
// Written for this project from what the game's code does. Fields follow
// the parent's 0x34 bytes.
#ifndef OSCILLATOR_H
#define OSCILLATOR_H

#include "base_object.h"
#include "placed_object.h"
#include "shapes.h"

// Four rows an oscillator entry writes (EvaluateOscillator): a kind-1 entry the three of a matrix.
struct OscillatorFrame {
    Vec4 r[4];
};

struct Oscillator;
struct ModelPart;       // model_part.h
struct ModelLink;       // model_part.h

// How a part weighs its vertices (OscPart::mode): by the distance from its pivot, in all three
// axes or in a plane, or by the coordinate along one axis; none gives every vertex weight 1.
enum OscillatorPartMode {
    OSC_PART_MODE_NONE = -1,
    OSC_PART_MODE_DISTANCE = 0,
    OSC_PART_MODE_DISTANCE_XY = 1,
    OSC_PART_MODE_DISTANCE_XZ = 2,
    OSC_PART_MODE_DISTANCE_YZ = 3,
    OSC_PART_MODE_ALONG_X = 4,
    OSC_PART_MODE_ALONG_Y = 5,
    OSC_PART_MODE_ALONG_Z = 6
};

// What an oscillator entry does (OscillatorEntry::kind).
enum OscillatorEntryKind {
    OSC_ENTRY_KIND_WAVE = 0,            // a sine wave along a direction
    OSC_ENTRY_KIND_WOBBLE = 1           // a turn by noisy angles
};

// The most octaves a noise blend holds (AppendNoiseOctave).
#define NOISE_OCTAVE_CAPACITY 4

// One octave of a noise blend: its weight in the blend and SampleSmoothNoise's three arguments.
struct NoiseOctave { f32 weight; f32 frequency; f32 offset; f32 damping; };
// A blend of noise octaves mapped into lo..hi, bent by the bias curve of `bias` (0.5 is straight)
// (EvaluateNoiseBlend; AppendNoiseOctave adds the octaves).
struct NoiseBlend { f32 lo; f32 hi; f32 bias; s32 count; NoiseOctave octaves[NOISE_OCTAVE_CAPACITY]; };

// An entry of the oscillator (0xD0 bytes at +0x50): a wave writes two rows of its frames A and
// B, the offset and the rate of change at its phase; a wobble writes its frame A's matrix (less
// the identity), a turn by one noisy angle about an axis tilted by another.
struct OscillatorEntry {
    s32 kind;               // 0x00: OscillatorEntryKind
    s32 frame;              // 0x04: the frames it writes (Oscillator's framesA and framesB)
    union {
        Vec4 waveAxis;      // 0x10: wave: the axis along which a point's position adds to the phase
        Vec4 turnAxis;      // 0x10: wobble: the axis it turns about, before the tilt
    };
    union {
        struct {
            Vec4 cosineA;   // 0x20: wave: the cosine term's vector of the frames A rows
            Vec4 cosineB;   // 0x30: wave: the cosine term's vector of the frames B rows
            Vec4 sineA;     // 0x40: wave: the sine term's vector of the frames A rows
            Vec4 sineB;     // 0x50: wave: the sine term's vector of the frames B rows
            s32 row;        // 0x60: wave: the first of the two rows it writes
            f32 waveNumber; // 0x64: wave: the waves per unit along waveAxis, the reciprocal of
                            //       its wavelength (SetOscillatorWavelength)
            f32 frequency;  // 0x68: how fast the phase advances with the game clock
            f32 phaseOffset; // 0x6C: the phase added to the clock term
        };
        struct {
            Vec4 tiltAxis;  // 0x20: wobble: the axis the tilt turns turnAxis about
            NoiseBlend angleNoise; // 0x30: wobble: the turn's angle
        };
    };
    NoiseBlend tiltNoise;   // 0x80: wobble: the tilt's angle
};
typedef char check_OscillatorEntry[sizeof(OscillatorEntry) == 0xD0 ? 1 : -1];

// A part an oscillator moves (the list at +0x8E0, AttachPartToOscillator): the object, its mesh, how
// the vertices' weights are taken (mode: -1 all 1, 0 to 3 the distance from the part's frame with
// an axis left out, 4 to 6 one axis), the distances between which the weight goes from
// startWeight to endWeight, and the frame. A placed object an oscillator moves holds its
// part at PlacedObject::oscillatorPart, and its readers take the oscillator from the part's owner.
struct OscPart {
    PlacedObject* obj;      // 0x00
    ModelPart* mesh;        // 0x04: the part it moves (ModelPart::link is this record)
    s32 id;                 // 0x08: ModelLink::id, the oscillator's id
    Oscillator* owner;      // 0x0C: the oscillator whose list holds the part (AttachPartToOscillator)
    s32 extraCount;         // 0x10: ModelLink::extraCount
    s32 secondStream;       // 0x14: ModelLink::secondStream
    s32 firstStream;        // 0x18: ModelLink::firstStream
    u8 reserved[4];         // 0x1C
    s32 mode;               // 0x20: OscillatorPartMode
    f32 endDistance;        // 0x24: the distance at which the vertex weight is endWeight
    f32 endWeight;          // 0x28: the weight at endDistance
    f32 startDistance;      // 0x2C: the distance at which the vertex weight is startWeight
    f32 startWeight;        // 0x30: the weight at startDistance
    Mat4A frame;            // 0x40: the part's frame, a 4x4 matrix: the weight axis is taken back through its inverse, and with the mesh's matrix it gives the vertices' frame (RefreshOscillatorFrames)
    ModelLink* modelNext;   // 0x80: ModelLink::next, the model's own list of these records
    OscPart* next;          // 0x84: the oscillator's part list (AttachPartToOscillator, RefreshOscillatorFrames)
};

// 0x8D: a mesh deformer. Its entries (0xD0 bytes each, at +0x50) are waves and wobbles; the level
// data adds them and sets their properties (AddOscillatorWave, AddOscillatorWobble and the
// entry's property records, FillObjectPropertyTable). The model parts attached to it
// (AttachPartToOscillator) draw their vertices displaced: each part's vertices get a weight and, per
// wave, their own phase along its axis (RefreshOscillatorFrames), and once a clock time
// EvaluateOscillator writes each entry's frame rows from the clock. The objects that float or
// stand on such a surface ask where its waves put a point (ComputeOscillatorDisplacement), so
// colliders, effects and the swamp skiff move with the drawn surface. It moves no object itself.
// InitOscillator (the init method) sets the pending id, the current entry and the last time to -1.
struct Oscillator : BaseObject {
    f32 lastTime;           // 0x34: the clock time EvaluateOscillator last ran at (-1.0 at set-up)
    s32 entryCount;         // 0x38: the entries
    s32 nextId;             // 0x3C: the next entry id (an X entry takes it, a YZ entry uses one up)
    s32 pendingId;          // 0x40: the id the next X entry takes as its pair (-1 for none)
    OscillatorEntry entries[8]; // 0x50: the entries
    s32 currentEntry;       // 0x6D0: the index of the current entry (-1 for none)
    OscillatorFrame framesA[4]; // 0x6E0: per frame id, the rows the parts' strips read (AttachPartToOscillator): a wave's
                            //        three-component offset and rate rows, a wobble's turn matrix less the identity
    OscillatorFrame framesB[4]; // 0x7E0: a wave's second set of rows, two components each (the entry's pairs at
                            //        +0x30 and +0x50 [inference: a texture-coordinate offset])
    OscPart* partList;      // 0x8E0: the parts the oscillator moves, linked by next (AttachPartToOscillator)
    s32 framesDirty;        // 0x8E4: set when an entry changed (RefreshOscillatorFrames)
};

typedef char check_Oscillator[sizeof(Oscillator) == 0x8F0 ? 1 : -1];

#endif
