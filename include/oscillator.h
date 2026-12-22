// SPDX-License-Identifier: CC0-1.0
// Oscillator (descriptor g_oscillatorClass, 0x8F0 bytes), a direct child of BaseObject: an
// oscillator. Fields follow the parent's 0x34 bytes.
#ifndef OSCILLATOR_H
#define OSCILLATOR_H

#include "base_object.h"
#include "placed_object.h"
#include "shapes.h"
#include "model_part.h"

// Four rows an oscillator entry writes (EvaluateOscillator): a kind-1 entry the three of a matrix.
struct OscillatorFrame {
    Vec4 r[4];
};

struct Oscillator;
struct ModelPart;       // model_part.h

// How a part weighs its vertices (ModelLink::weightMode): by the distance from its pivot, in all three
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

// An entry of the oscillator (0xD0 bytes, in entries): a wave writes two rows of its frames A and
// B, the offset and the rate of change at its phase; a wobble writes its frame A's matrix (less
// the identity), a turn by one noisy angle about an axis tilted by another.
struct OscillatorEntry {
    s32 kind;               // OscillatorEntryKind
    s32 frame;              // the frames it writes (Oscillator's framesA and framesB)
    union {
        Vec4 waveAxis;      // wave: the axis along which a point's position adds to the phase
        Vec4 turnAxis;      // wobble: the axis it turns about, before the tilt
    };
    union {
        struct {
            Vec4 cosineA;   // wave: the cosine term's vector of the frames A rows
            Vec4 cosineB;   // wave: the cosine term's vector of the frames B rows
            Vec4 sineA;     // wave: the sine term's vector of the frames A rows
            Vec4 sineB;     // wave: the sine term's vector of the frames B rows
            s32 row;        // wave: the first of the two rows it writes
            f32 waveNumber; // wave: the waves per unit along waveAxis, the reciprocal of
                            //       its wavelength (SetOscillatorWavelength)
            f32 frequency;  // how fast the phase advances with the game clock
            f32 phaseOffset; // the phase added to the clock term
        };
        struct {
            Vec4 tiltAxis;  // wobble: the axis the tilt turns turnAxis about
            NoiseBlend angleNoise; // wobble: the turn's angle
        };
    };
    NoiseBlend tiltNoise;   // wobble: the tilt's angle
};
typedef char check_OscillatorEntry[sizeof(OscillatorEntry) == 0xD0 ? 1 : -1];

#define OSCILLATOR_ENTRY_CAPACITY 8     // the entries an oscillator holds
#define OSCILLATOR_FRAME_CAPACITY 4     // the frame ids its entries write, each one set of frames A and B

// 0x8D: a mesh deformer. Its entries (0xD0 bytes each) are waves and wobbles; the level
// data adds them and sets their properties (AddOscillatorWave, AddOscillatorWobble and the
// entry's property records, RegisterObjectProperties). The model parts attached to it
// (AttachPartToOscillator) draw their vertices displaced: each part's vertices get a weight and, per
// wave, their own phase along its axis (RefreshOscillatorFrames), and once a clock time
// EvaluateOscillator writes each entry's frame rows from the clock. The objects that float or
// stand on such a surface ask where its waves put a point (ComputeOscillatorDisplacement), so
// colliders, effects and the swamp skiff move with the drawn surface. It moves no object itself.
// InitOscillator (the init method) sets the pending id, the current entry and the last time to -1.
struct Oscillator : BaseObject {
    f32 lastTime;           // the clock time EvaluateOscillator last ran at (-1.0 at set-up)
    s32 entryCount;         // the entries
    s32 nextId;             // the next entry id (an X entry takes it, a YZ entry uses one up)
    s32 pendingId;          // the id the next X entry takes as its pair (-1 for none)
    OscillatorEntry entries[OSCILLATOR_ENTRY_CAPACITY]; // the entries
    s32 currentEntry;       // the index of the current entry (-1 for none)
    OscillatorFrame framesA[OSCILLATOR_FRAME_CAPACITY]; // per frame id, the rows the parts' strips read (AttachPartToOscillator): a wave's
                            //        three-component offset and rate rows, a wobble's turn matrix less the identity
    OscillatorFrame framesB[OSCILLATOR_FRAME_CAPACITY]; // a wave's second set of rows, two components each (the entry's pairs at
                            //        cosineB and sineB [inference: a texture-coordinate offset])
    ModelLink* partList;    // the parts the oscillator moves, linked by oscillatorNext (AttachPartToOscillator)
    s32 framesDirty;        // set when an entry changed (RefreshOscillatorFrames)
};

typedef char check_Oscillator[sizeof(Oscillator) == 0x8F0 ? 1 : -1];

#endif
