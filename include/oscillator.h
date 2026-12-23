// SPDX-License-Identifier: CC0-1.0
// Oscillators (CLASS_OSCILLATOR): waves and wobbles that move the vertices of model parts as they are drawn, a
// water surface or something swaying. The level data makes them and names the oscillator of each part that
// has one (OscillatedPart). What floats on such a surface asks where its waves have moved a point
// (ComputeOscillatorDisplacement).
//
// The work is split between the processors. When something changes, each vertex gets a few terms of its own
// (RefreshOscillatorVertexTerms); every frame, each entry fills a small matrix (EvaluateOscillator); and VU1
// multiplies the two to get the vertex's displacement.
#ifndef OSCILLATOR_H
#define OSCILLATOR_H

#include "base_object.h"
#include "placed_object.h"
#include "shapes.h"
#include "model_part.h"

#define OSCILLATOR_ENTRY_CAPACITY 8
#define OSCILLATOR_FRAME_CAPACITY 4
#define NOISE_OCTAVE_CAPACITY 4

// Waves shorter than this do not move what floats, stands or is drawn on the surface
// (ComputeOscillatorDisplacement).
#define MIN_WAVELENGTH_FELT 50.0f

// What the strength of the motion at a vertex depends on (OscillatedPart::weightMode): its distance from the
// part's pivot, in space or in a plane, or its coordinate along an axis.
enum OscillatorWeightMode {
    OSC_WEIGHT_MODE_NONE = -1,            // nothing: every vertex has weight 1
    OSC_WEIGHT_MODE_DISTANCE = 0,
    OSC_WEIGHT_MODE_DISTANCE_XY = 1,
    OSC_WEIGHT_MODE_DISTANCE_XZ = 2,
    OSC_WEIGHT_MODE_DISTANCE_YZ = 3,
    OSC_WEIGHT_MODE_ALONG_X = 4,
    OSC_WEIGHT_MODE_ALONG_Y = 5,
    OSC_WEIGHT_MODE_ALONG_Z = 6
};

enum OscillatorEntryKind {
    OSC_ENTRY_KIND_WAVE = 0,            // a sine wave running along an axis
    OSC_ENTRY_KIND_WOBBLE = 1           // a turn about the part's pivot by noisy angles
};

// The matrix a vertex's terms are multiplied by to give its displacement. A wave fills two rows, so that two
// waves share a frame; a wobble has one to itself.
struct OscillatorFrame {
    Vec4 r[4];
};

struct NoiseOctave {
    f32 weight;
    f32 frequency;
    f32 offset;
    f32 damping;
};

// A random value that changes smoothly over time: the mean of its octaves, bent by a bias (ApplyBiasCurve; 0.5
// leaves it as it is) and mapped into lo..hi.
struct NoiseBlend {
    f32 lo;
    f32 hi;
    f32 bias;
    s32 count;
    NoiseOctave octaves[NOISE_OCTAVE_CAPACITY];
};

// A wave displaces a point by cos(phase) * cosine + sin(phase) * sine, the phase being the point's own, how far
// it is along waveAxis, and the time's together. It moves positions and texture coordinates alike.
struct OscillatorEntry {
    s32 kind;                       // OscillatorEntryKind
    s32 frame;                      // of Oscillator::positionFrames and texCoordFrames
    union {
        Vec4 waveAxis;
        Vec4 turnAxis;              // before the tilt
    };
    union {
        struct {                    // OSC_ENTRY_KIND_WAVE
            Vec4 positionCosine;
            Vec4 texCoordCosine;    // x and y
            Vec4 positionSine;
            Vec4 texCoordSine;
            s32 row;                // the first of its two rows in the frame
            f32 waveNumber;         // the reciprocal of the wavelength
            f32 frequency;          // per second
            f32 phaseOffset;        // in turns
        };
        struct {                    // OSC_ENTRY_KIND_WOBBLE
            Vec4 tiltAxis;          // what turnAxis is tilted about
            NoiseBlend angleNoise;
        };
    };
    NoiseBlend tiltNoise;           // of a wobble: the tilt's angle
};

struct Oscillator : BaseObject {
    f32 lastTime;                   // the game time the frames are up to date with
    s32 entryCount;
    s32 frameCount;
    s32 halfUsedFrame;              // a frame with one wave in it, which the next wave joins, or -1
    OscillatorEntry entries[OSCILLATOR_ENTRY_CAPACITY];
    s32 currentEntry;               // the entry that properties and script calls set, -1 for none
    OscillatorFrame positionFrames[OSCILLATOR_FRAME_CAPACITY];
    OscillatorFrame texCoordFrames[OSCILLATOR_FRAME_CAPACITY];
    OscillatedPart* partList;       // the parts it moves (OscillatedPart::oscillatorNext)
    s32 vertexTermsDirty;           // an entry changed: the vertices' terms must be worked out again
};

typedef char check_OscillatorEntry[sizeof(OscillatorEntry) == 0xD0 ? 1 : -1];
typedef char check_Oscillator[sizeof(Oscillator) == 0x8F0 ? 1 : -1];

#endif
