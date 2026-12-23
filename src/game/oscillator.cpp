// SPDX-License-Identifier: CC0-1.0
// The oscillators (oscillator.h), which move the vertices of model parts in waves and wobbles, and the noise they are made of.
#include "common.h"
#include "fpu.h"
#include "math_constants.h"
#include "model_build.h"
#include "model_part.h"
#include "oscillator.h"
#include "placed_model_parts.h"
#include "scalar_math.h"
#include "shapes.h"
#include "value_range.h"
#include "vu0.h"
#include "functions/base_object.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/heap.h"
#include "functions/math_helpers.h"
#include "functions/matrix.h"
#include "functions/oscillator.h"

void InitOscillator(Oscillator* self)
{
    InitObject(self);
    self->halfUsedFrame = -1;
    self->lastTime = -1.0f;
    self->currentEntry = -1;
}

// Has an oscillator move a model part: its strips' packets take the oscillator's frames from then on.
void AttachPartToOscillator(Oscillator* self, PlacedObject* object, ModelPart* part)
{
    OscillatedPart* link = part->oscillated;
    link->oscillatorNext = self->partList;
    self->partList = link;
    link->oscillator = self;
    for (s32 i = 0; i < part->stripCount; i++) {
        ModelStrip* strip = &part->strips[i];
        StripOscillation* oscillation = strip->oscillation;
        for (s32 frame = 0; frame < self->frameCount; frame++) {
            if (oscillation->positionFrameTags[frame]) {
                *oscillation->positionFrameTags[frame] = &self->positionFrames[frame];
            }
            if (oscillation->texCoordFrameTags[frame]) {
                *oscillation->texCoordFrameTags[frame] = &self->texCoordFrames[frame];
            }
        }
    }
}

// What the rows of a frame are multiplied by for a vertex (StripOscillation::vertexTerms), its weight in them already:
// the cosine and sine of each of two waves' phases, or a wobble's offset from the pivot.
struct VertexTerms {
    f32 f[4];
};

#define STRIP_VERTEX_CAPACITY 256

// The point on an axis halfway between the ends of a part's weight ramp.
static inline u128 RampMiddleAlong(OscillatedPart* part, const Vec4& axis)
{
    return Vu0::MulX(Vu0::Q(axis), Vu0::Scalar((part->endDistance + part->startDistance) * 0.5f));
}

// Works out the terms of every vertex of the parts after a change: their weights, and from those, for each
// entry, what its frame is multiplied by (VertexTerms).
void RefreshOscillatorVertexTerms(Oscillator* self)
{
    for (OscillatedPart* link = self->partList; link; link = link->oscillatorNext) {
        PlacedObject* obj = link->object;
        ModelPart* part = link->part;
        Mat4A toRamp;
        QuadraticCurve ramp;
        ValueRange rampClamp;
        u128 pivotInObject;
        if (link->weightMode == OSC_WEIGHT_MODE_NONE) {
            InitIdentityMatrix(&toRamp);
            pivotInObject = Vu0::Q(g_zeroVector);
        } else {
            toRamp = link->frame;
            rampClamp.lo = Lesser(link->endWeight, link->startWeight);
            rampClamp.hi = Greater(link->endWeight, link->startWeight);
            ramp.c[1] = (link->endWeight - link->startWeight) / (link->endDistance - link->startDistance);
            ramp.c[0] = link->endWeight - ramp.c[1] * link->endDistance;
            ramp.c[2] = 0.0f;
            // The pivot, in the ramp's frame: the center of the distance modes, halfway along the ramp of the others.
            switch (link->weightMode) {
            case OSC_WEIGHT_MODE_ALONG_X:
                pivotInObject = RampMiddleAlong(link, g_unitXVector);
                break;
            case OSC_WEIGHT_MODE_ALONG_Y:
                pivotInObject = RampMiddleAlong(link, g_unitYVector);
                break;
            case OSC_WEIGHT_MODE_ALONG_Z:
                pivotInObject = RampMiddleAlong(link, g_unitZVector);
                break;
            default:
                pivotInObject = Vu0::Q(g_zeroVector);
                break;
            }
            Mat4A fromRamp;
            InvertMatrix4x4(&toRamp, &fromRamp);
            pivotInObject = Vu0::TransformRows(Vu0::Q(fromRamp.m[0]), Vu0::Q(fromRamp.m[1]), Vu0::Q(fromRamp.m[2]),
                                               Vu0::Q(fromRamp.m[3]), pivotInObject, 1.0f);
            if (part->matrix) {
                toRamp = MultiplyMatrices(link->frame, *part->matrix);
            }
        }
        for (s32 i = 0; i < part->stripCount; i++) {
            ModelStrip* strip = &part->strips[i];
            StripOscillation* oscillation = strip->oscillation;
            StripUnpackHeader* vertexRange = strip->unpack;
            Vec4 verts[STRIP_VERTEX_CAPACITY];
            f32 weights[STRIP_VERTEX_CAPACITY];
            s32 vertexCount = (vertexRange->arraysEnd - vertexRange->arrayOffset) / vertexRange->arrayStride;
            Vec4* end = verts + vertexCount;
            CopyMemory(verts, oscillation->positions, vertexCount * sizeof(Vec4));
            Vec4* vert;
            f32* weight = weights;
            for (vert = verts; vert < end; vert++, weight++) {
                Vec4 inRamp;
                f32 distance;
                Vu0::Q(inRamp) = Vu0::Transform(toRamp, Vu0::Q(*vert), 1.0f);
                switch (link->weightMode) {
                case OSC_WEIGHT_MODE_NONE:
                default:
                    *weight = 1.0f;
                    continue;
                case OSC_WEIGHT_MODE_DISTANCE:
                    distance = Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(inRamp)));
                    break;
                case OSC_WEIGHT_MODE_DISTANCE_XY:
                    inRamp.z = 0.0f;
                    distance = Vu0::ToFloat(Vu0::Length(Vu0::Q(inRamp)));
                    break;
                case OSC_WEIGHT_MODE_DISTANCE_XZ:
                    inRamp.y = 0.0f;
                    distance = Vu0::ToFloat(Vu0::Length(Vu0::Q(inRamp)));
                    break;
                case OSC_WEIGHT_MODE_DISTANCE_YZ:
                    inRamp.x = 0.0f;
                    distance = Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(inRamp)));
                    break;
                case OSC_WEIGHT_MODE_ALONG_X:
                    distance = inRamp.x;
                    break;
                case OSC_WEIGHT_MODE_ALONG_Y:
                    distance = inRamp.y;
                    break;
                case OSC_WEIGHT_MODE_ALONG_Z:
                    distance = inRamp.z;
                    break;
                }
                *weight = rampClamp.Limit(ramp.Eval(distance));
            }
            Mat4A toWorld;
            BuildMatrixFromRotationAndTranslation(&obj->worldPos, &obj->worldRot, &toWorld);
            if (part->matrix) {
                toWorld = MultiplyMatrices(toWorld, *part->matrix);
            }
            u128 pivot = Vu0::Add(Vu0::Q(obj->worldPos), Vu0::RotateXyz(obj->worldRot, pivotInObject));
            for (s32 j = 0; j < self->entryCount; j++) {
                OscillatorEntry* entry = &self->entries[j];
                VertexTerms* out = (VertexTerms*)oscillation->vertexTerms[entry->frame];
                weight = weights;
                for (vert = verts; vert < end; vert++, out++, weight++) {
                    u128 world = Vu0::TransformRows(Vu0::Q(toWorld.m[0]), Vu0::Q(toWorld.m[1]), Vu0::Q(toWorld.m[2]),
                                                    Vu0::Q(toWorld.m[3]), Vu0::Q(*vert), 1.0f);
                    u128 worldCopy = Vu0::Copy(world);
                    switch (entry->kind) {
                    // The cosine and sine of the vertex's own phase. The frame has those of the time's, and the
                    // products add up to those of the two phases together.
                    case OSC_ENTRY_KIND_WAVE: {
                        f32 sn, cs;
                        f32 phase = Vu0::ToFpuFloat(Vu0::Dot(worldCopy, Vu0::Q(entry->waveAxis))) * (entry->waveNumber * TWO_PI);
                        s32 row = entry->row;
                        ComputeSinCos(phase, &sn, &cs);
                        out->f[row] = cs * *weight;
                        out->f[row + 1] = sn * *weight;
                        break;
                    }
                    // The vertex's offset from the pivot, which the frame turns.
                    case OSC_ENTRY_KIND_WOBBLE: {
                        Vec4 offset;
                        Vu0::Q(offset) = Vu0::Sub(world, pivot);
                        out->f[0] = *weight * offset.x;
                        out->f[1] = *weight * offset.y;
                        out->f[2] = *weight * offset.z;
                        out->f[3] = 1.0f;
                        break;
                    }
                    }
                }
            }
        }
    }
    self->vertexTermsDirty = 0;
}

// Where the waves have moved a point in the world, for what floats or stands on the surface: outPoint gets the
// moved point, outSlope how it changes with the phase, and outAxes the axes that start at the point, bent by the
// surface. Waves shorter than minWavelength are left out, since something large does not follow them. All but
// point may be null. This knows nothing of the parts, so their vertices' weights are not in it.
void ComputeOscillatorDisplacement(Oscillator* self, f32 minWavelength, Vec4* point, Vec4* axes, Vec4* outPoint,
                                   Vec4* outAxes, Vec4* outSlope)
{
    Vu0::Vec moved = Vu0::Vec::Of(*point);
    Vu0::Vec slope = Vu0::Vec::Of(g_zeroVector);
    Vu0::Vec start = moved;
    for (s32 i = 0; i < self->entryCount; i++) {
        OscillatorEntry* wave = &self->entries[i];
        if (wave->kind != OSC_ENTRY_KIND_WAVE) {
            continue;
        }
        f32 wavelength = wave->waveNumber == 0.0f ? 0.0f : 1.0f / wave->waveNumber;
        if (wavelength < minWavelength) {
            continue;
        }
        f32 phase = Vu0::ToFpuFloat(Vu0::Dot(start, Vu0::Vec::Of(wave->waveAxis))) * wave->waveNumber
                  + g_gameClock.time * wave->frequency + wave->phaseOffset;
        f32 sn, cs;
        ComputeSinCos(phase * TWO_PI, &sn, &cs);
        moved = Vu0::MulAddX2(moved, Vu0::Vec::Of(wave->positionCosine), Vu0::Vec::LoadScalar(cs),
                              Vu0::Vec::Of(wave->positionSine), Vu0::Vec::Scalar(sn));
        if (outSlope) {
            slope = Vu0::MulAddX2(slope, Vu0::Vec::Of(wave->positionCosine), Vu0::Vec::FromFloat(-sn),
                                  Vu0::Vec::Of(wave->positionSine), Vu0::Vec::LoadScalar(cs));
        }
    }
    if (outPoint) {
        Vu0::Q(*outPoint) = moved.q;
    }
    if (outSlope) {
        Vu0::Q(*outSlope) = slope.q;
    }
    if (axes && outAxes) {
        for (s32 k = 0; k < 3; k++) {
            Vec4 axisEnd;
            Vu0::Set(axisEnd, Vu0::Add(Vu0::Q(*point), Vu0::Q(axes[k])));
            ComputeOscillatorDisplacement(self, minWavelength, &axisEnd, NULL, &axisEnd, NULL, NULL);
            Vu0::Q(outAxes[k]) = Vu0::Sub(Vu0::Q(axisEnd), moved.q);
        }
    }
}

// The most the waves together can move a point along each axis. Wobbles are not counted: how far they move one
// depends on its distance from their pivot.
void ComputeOscillatorMaxDisplacement(Oscillator* self, Vec4* out)
{
    Vec4 sum = g_zeroVector;
    Vec4 amplitude;
    for (s32 i = 0; i < self->entryCount; i++) {
        OscillatorEntry* wave = &self->entries[i];
        switch (wave->kind) {
        case OSC_ENTRY_KIND_WAVE: {
            f32* axisAmplitude = &amplitude.x;
            f32* cosine = &wave->positionCosine.x;
            f32* sine = &wave->positionSine.x;
            for (s32 axis = 0; axis < 3; axis++) {
                axisAmplitude[axis] = Fpu::Sqrt(cosine[axis] * cosine[axis] + sine[axis] * sine[axis]);
            }
            Vu0::Q(sum) = Vu0::Add(Vu0::Q(sum), Vu0::Q(amplitude));
            break;
        }
        case OSC_ENTRY_KIND_WOBBLE:
            break;
        }
    }
    *out = sum;
}

// The constants of the hash, and 1 / 2^31, which takes its 31 bits to 0..1 (HashToUnitFloat).
#define NOISE_HASH_SQUARE_FACTOR 0x3D73
#define NOISE_HASH_LINEAR_FACTOR 0xC0AE5
#define NOISE_HASH_OFFSET 0x5208DD0D
#define NOISE_HASH_TO_UNIT 4.656613e-10f

// A pseudo-random float in 0..1, always the same for the same integer.
f32 HashToUnitFloat(s32 seed)
{
    seed ^= seed << 13;
    seed = (seed * (seed * seed * NOISE_HASH_SQUARE_FACTOR + NOISE_HASH_LINEAR_FACTOR) + NOISE_HASH_OFFSET) & 0x7FFFFFFF;
    return (f32)seed * NOISE_HASH_TO_UNIT;
}

// Smooth noise over the game time, in 0..1: random values, two for each period of the frequency, joined by a
// smoothstep. The values are lows and highs in turn; the smaller damping is, the closer they are to 0 and 1,
// and so the more regular the swing.
f32 SampleSmoothNoise(f32 frequency, f32 offset, f32 damping)
{
    f32 t = (2.0f * frequency) * g_gameClock.time + offset;
    s32 below = (s32)t;
    f32 low = HashToUnitFloat(below);
    f32 high = HashToUnitFloat(below + 1);
    if (below & 1) {
        low *= damping;
        high = damping * (high - 1.0f) + 1.0f;
    } else {
        high *= damping;
        low = damping * (low - 1.0f) + 1.0f;
    }
    f32 fraction = t - (f32)below;
    fraction = (fraction * fraction) * (3.0f - (2.0f * fraction));
    return low + fraction * (high - low);
}

// Bends a value in 0..1, keeping both ends, so that 0.5 becomes bias.
f32 ApplyBiasCurve(f32 value, f32 bias)
{
    return value / (1.0f + (1.0f / bias - 2.0f) * (1.0f - value));
}

f32 EvaluateNoiseBlend(NoiseBlend* blend)
{
    f32 weightedSum = 0.0f;
    f32 totalWeight = 0.0f;
    for (s32 i = 0; i < blend->count; i++) {
        NoiseOctave* octave = &blend->octaves[i];
        f32 noise = SampleSmoothNoise(octave->frequency, octave->offset, octave->damping);
        weightedSum += octave->weight * noise;
        totalWeight += octave->weight;
    }
    f32 t = ApplyBiasCurve(weightedSum / totalWeight, blend->bias);
    return blend->lo + t * (blend->hi - blend->lo);
}

// Brings the frames up to the game time. It does nothing more if that was done this frame, so every part that is
// drawn can ask for it.
void EvaluateOscillator(Oscillator* self)
{
    if (g_gameClock.time == self->lastTime) {
        return;
    }
    if (self->vertexTermsDirty != 0) {
        RefreshOscillatorVertexTerms(self);
    }
    for (s32 i = 0; i < self->entryCount; i++) {
        OscillatorEntry* entry = &self->entries[i];
        OscillatorFrame* positionFrame = &self->positionFrames[entry->frame];
        OscillatorFrame* texCoordFrame = &self->texCoordFrames[entry->frame];
        switch (entry->kind) {
        // The wave's displacement at the phase of the time alone and, in the next row, its slope there.
        case OSC_ENTRY_KIND_WAVE: {
            f32 phase = g_gameClock.time * entry->frequency + entry->phaseOffset;
            f32 sn, cs;
            ComputeSinCos(phase * TWO_PI, &sn, &cs);
            Vec4 position;
            Vec4 texCoord;
            s32 row = entry->row;
            Vu0::Q(position) = Vu0::MulXSum(Vu0::Q(entry->positionCosine), Vu0::LoadScalar(cs),
                                             Vu0::Q(entry->positionSine), Vu0::Scalar(sn));
            positionFrame->r[row].x = position.x;
            positionFrame->r[row].y = position.y;
            positionFrame->r[row].z = position.z;
            Vu0::Q(position) = Vu0::MulXSum(Vu0::Q(entry->positionCosine), Vu0::FromFloat(-sn),
                                             Vu0::Q(entry->positionSine), Vu0::LoadScalar(cs));
            positionFrame->r[row + 1].x = position.x;
            positionFrame->r[row + 1].y = position.y;
            positionFrame->r[row + 1].z = position.z;
            Vu0::Q(texCoord) = Vu0::MulXSum(Vu0::Q(entry->texCoordCosine), Vu0::LoadScalar(cs),
                                             Vu0::Q(entry->texCoordSine), Vu0::Scalar(sn));
            texCoordFrame->r[row].x = texCoord.x;
            texCoordFrame->r[row].y = texCoord.y;
            u128 texCoordCosine = Vu0::Q(entry->texCoordCosine);
            Vu0::Q(texCoord) = Vu0::MulXSum(texCoordCosine, Vu0::FromFloat(-sn),
                                             Vu0::Q(entry->texCoordSine), Vu0::LoadScalar(cs));
            texCoordFrame->r[row + 1].x = texCoord.x;
            texCoordFrame->r[row + 1].y = texCoord.y;
            break;
        }
        // The turn less the identity, which leaves how far it moves a point.
        case OSC_ENTRY_KIND_WOBBLE: {
            f32 angle = EvaluateNoiseBlend(&entry->angleNoise);
            Mat3 turn;
            Mat3 tilt;
            Vec4 axis;
            f32 tiltAngle = EvaluateNoiseBlend(&entry->tiltNoise);
            BuildAxisAngleMatrix(&entry->tiltAxis, tiltAngle, &tilt);
            Vu0::Set(axis, Vu0::Rotate(tilt, Vu0::Vec::Of(entry->turnAxis)).q);
            BuildAxisAngleMatrix(&axis, angle, &turn);
            positionFrame->r[0].x = turn.r[0].x - 1.0f;
            positionFrame->r[0].y = turn.r[0].y;
            positionFrame->r[0].z = turn.r[0].z;
            positionFrame->r[1].x = turn.r[1].x;
            positionFrame->r[1].y = turn.r[1].y - 1.0f;
            positionFrame->r[1].z = turn.r[1].z;
            positionFrame->r[2].x = turn.r[2].x;
            positionFrame->r[2].y = turn.r[2].y;
            positionFrame->r[2].z = turn.r[2].z - 1.0f;
            break;
        }
        }
    }
    self->lastTime = g_gameClock.time;
}

// Adds a wave, along x until told otherwise. It becomes the current entry if the last one was.
void AddOscillatorWave(Oscillator* self)
{
    OscillatorEntry* entry = &self->entries[self->entryCount++];
    self->currentEntry++;
    entry->kind = OSC_ENTRY_KIND_WAVE;
    entry->waveAxis = g_unitXVector;
    if (self->halfUsedFrame >= 0) {
        entry->frame = self->halfUsedFrame;
        self->halfUsedFrame = -1;
        entry->row = 2;
    } else {
        entry->frame = self->frameCount++;
        self->halfUsedFrame = entry->frame;
        entry->row = 0;
    }
}

// Adds a wobble about y, tilted about z, until told otherwise. It becomes the current entry if the last one was.
// Bug: the entry's frame is never set, so every wobble uses frame 0, even when another entry has it.
void AddOscillatorWobble(Oscillator* self)
{
    OscillatorEntry* entry = &self->entries[self->entryCount++];
    self->currentEntry++;
    entry->kind = OSC_ENTRY_KIND_WOBBLE;
    entry->turnAxis = g_unitYVector;
    entry->tiltAxis = g_unitZVector;
    entry->angleNoise.bias = 0.5f;
    entry->tiltNoise.bias = 0.5f;
    self->frameCount++;
}

// Returns the current entry, null when there are none; kind is not checked. With forWrite, as for a caller that
// will change it, the vertices' terms are marked out of date.
OscillatorEntry* GetCurrentOscillatorEntry(Oscillator* self, s32 forWrite, s32 kind)
{
    if (self->entryCount == 0) {
        return NULL;
    }
    if (forWrite == 1) {
        self->vertexTermsDirty = 1;
    }
    return &self->entries[self->currentEntry];
}

OscillatorEntry* GetCurrentOscillatorWave(Oscillator* self, s32 forWrite)
{
    return GetCurrentOscillatorEntry(self, forWrite, OSC_ENTRY_KIND_WAVE);
}

OscillatorEntry* GetCurrentOscillatorWobble(Oscillator* self, s32 forWrite)
{
    return GetCurrentOscillatorEntry(self, forWrite, OSC_ENTRY_KIND_WOBBLE);
}

void SetOscillatorWavelength(Oscillator* self, f32 wavelength)
{
    OscillatorEntry* entry = GetCurrentOscillatorWave(self, 1);
    entry->waveNumber = wavelength == 0.0f ? 0.0f : 1.0f / wavelength;
}

// Bug: it asks for the entry as if to change it, so the vertices' terms are worked out again for nothing.
void GetOscillatorWavelength(Oscillator* self, f32* out)
{
    OscillatorEntry* entry = GetCurrentOscillatorWave(self, 1);
    *out = entry->waveNumber == 0.0f ? 0.0f : 1.0f / entry->waveNumber;
}

// Adds an octave to a noise blend, if it has room.
void AppendNoiseOctave(NoiseBlend* blend, f32 weight, f32 frequency, f32 offset, f32 damping)
{
    if (blend->count < ARRAY_COUNT(blend->octaves)) {
        NoiseOctave* octave = &blend->octaves[blend->count++];
        octave->weight = weight;
        octave->frequency = frequency;
        octave->offset = offset;
        octave->damping = damping;
    }
}

void AddWobbleTurnOctave(Oscillator* self, f32 weight, f32 frequency, f32 offset, f32 damping)
{
    OscillatorEntry* entry = GetCurrentOscillatorWobble(self, 1);
    AppendNoiseOctave(&entry->angleNoise, weight, frequency, offset, damping);
}

void AddWobbleTiltOctave(Oscillator* self, f32 weight, f32 frequency, f32 offset, f32 damping)
{
    OscillatorEntry* entry = GetCurrentOscillatorWobble(self, 1);
    AppendNoiseOctave(&entry->tiltNoise, weight, frequency, offset, damping);
}
