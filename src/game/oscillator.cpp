// SPDX-License-Identifier: CC0-1.0
// Objects of the level that are not visible themselves: oscillators, places (transform objects), arrival points,
// level exits, camera shots and hazards.
#include "common.h"
#include "animation.h"
#include "camera.h"
#include "camera_shot.h"
#include "class_id.h"
#include "contact_hazard.h"
#include "fpu.h"
#include "game_clock.h"
#include "game_progress.h"
#include "hit_kind.h"
#include "level_exit.h"
#include "level_data_ids.h"
#include "libm.h"
#include "list_iter.h"
#include "list_walk.h"
#include "math_constants.h"
#include "mesh_collision.h"
#include "model_build.h"
#include "model_part.h"
#include "object_event.h"
#include "object_finder.h"
#include "oscillator.h"
#include "placed_model_parts.h"
#include "player_state.h"
#include "rat.h"
#include "scalar_math.h"
#include "screen_element.h"
#include "screen_fade.h"
#include "shapes.h"
#include "controllable.h"
#include "target_hit.h"
#include "transform_object.h"
#include "value_range.h"
#include "vu0.h"
#include "world.h"
#include "world_load_request.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/camera.h"
#include "functions/camera_zone.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/sprint_commentary.h"
#include "functions/effect_spawner.h"
#include "functions/explosive_hat.h"
#include "functions/game_clock.h"
#include "functions/game_progress.h"
#include "functions/global_tables.h"
#include "functions/heap.h"
#include "functions/math_helpers.h"
#include "functions/matrix.h"
#include "functions/memory_set.h"
#include "functions/object_list.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/pose_source.h"
#include "functions/screen_element.h"
#include "functions/screen_element_set.h"
#include "functions/screen_fade.h"
#include "functions/switch.h"
#include "functions/controllable.h"
#include "functions/player_leap.h"
#include "functions/world.h"

// The most objects of a class looked at in a level (GatherObjectsOfClass).
#define GATHER_CAPACITY 64

// Notes a contact with a rat, unless the rat is caught already or there is no room.
static inline void AddRatContact(ContactHazard* self, Rat* rat, Vec4* point, Vec4* normal)
{
    if (self->ratContactCount < ARRAY_COUNT(self->ratContacts) && rat->state != RAT_STATE_CAUGHT) {
        RatContact* contact = &self->ratContacts[self->ratContactCount++];
        contact->rat = rat;
        contact->point = *point;
        contact->normal = *normal;
    }
}

void InitOscillator(Oscillator* self)
{
    InitObject(self);
    self->halfUsedFrame = -1;
    self->lastTime = -1.0f;
    self->currentEntry = -1;
}

// Has an oscillator move a model part: its strips' packets take the oscillator's frames from then on.
void AttachPartToOscillator(Oscillator* self, void* object, ModelPart* part)
{
    OscillatedPart* link = part->oscillated;
    link->oscillatorNext = self->partList;
    self->partList = link;
    link->oscillator = self;
    for (s32 i = 0; i < part->stripCount; i++) {
        ModelStrip* strip = part->strips + i;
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

// A Mat4A as rows.
struct Mat4R {
    Vec4 r[4];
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
        Mat4A toPart;
        QuadraticCurve ramp;
        ValueRange rampClamp;
        u128 pivotInPart;
        if (link->weightMode == OSC_WEIGHT_MODE_NONE) {
            InitIdentityMatrix(&toPart);
            pivotInPart = Vu0::Q(g_zeroVector);
        } else {
            toPart = link->frame;
            rampClamp.lo = Lesser(link->endWeight, link->startWeight);
            rampClamp.hi = Greater(link->endWeight, link->startWeight);
            ramp.c[1] = (link->endWeight - link->startWeight) / (link->endDistance - link->startDistance);
            ramp.c[0] = link->endWeight - ramp.c[1] * link->endDistance;
            ramp.c[2] = 0.0f;
            // The pivot is the center of the distance modes, and halfway along the ramp of the others.
            switch (link->weightMode) {
            case OSC_WEIGHT_MODE_ALONG_X:
                pivotInPart = RampMiddleAlong(link, g_unitXVector);
                break;
            case OSC_WEIGHT_MODE_ALONG_Y:
                pivotInPart = RampMiddleAlong(link, g_unitYVector);
                break;
            case OSC_WEIGHT_MODE_ALONG_Z:
                pivotInPart = RampMiddleAlong(link, g_unitZVector);
                break;
            default:
                pivotInPart = Vu0::Q(g_zeroVector);
                break;
            }
            Mat4R fromPart;
            InvertMatrix4x4(&toPart, &fromPart);
            pivotInPart = Vu0::TransformRows(Vu0::Q(fromPart.r[0]), Vu0::Q(fromPart.r[1]), Vu0::Q(fromPart.r[2]),
                                             Vu0::Q(fromPart.r[3]), pivotInPart, 1.0f);
            if (part->matrix) {
                toPart = MultiplyMatrices(link->frame, *part->matrix);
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
                Vec4 inPart;
                f32 distance;
                Vu0::Q(inPart) = Vu0::Transform(toPart, Vu0::Q(*vert), 1.0f);
                switch (link->weightMode) {
                case OSC_WEIGHT_MODE_NONE:
                default:
                    *weight = 1.0f;
                    continue;
                case OSC_WEIGHT_MODE_DISTANCE:
                    distance = Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(inPart)));
                    break;
                case OSC_WEIGHT_MODE_DISTANCE_XY:
                    inPart.z = 0.0f;
                    distance = Vu0::ToFloat(Vu0::Length(Vu0::Q(inPart)));
                    break;
                case OSC_WEIGHT_MODE_DISTANCE_XZ:
                    inPart.y = 0.0f;
                    distance = Vu0::ToFloat(Vu0::Length(Vu0::Q(inPart)));
                    break;
                case OSC_WEIGHT_MODE_DISTANCE_YZ:
                    inPart.x = 0.0f;
                    distance = Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(inPart)));
                    break;
                case OSC_WEIGHT_MODE_ALONG_X:
                    distance = inPart.x;
                    break;
                case OSC_WEIGHT_MODE_ALONG_Y:
                    distance = inPart.y;
                    break;
                case OSC_WEIGHT_MODE_ALONG_Z:
                    distance = inPart.z;
                    break;
                }
                *weight = rampClamp.Clamp(ramp.Eval(distance));
            }
            Mat4A toWorld;
            BuildMatrixFromRotationAndTranslation(&obj->worldPos, &obj->worldRot, &toWorld);
            if (part->matrix) {
                toWorld = MultiplyMatrices(toWorld, *part->matrix);
            }
            u128 pivot = Vu0::Add(Vu0::Q(obj->worldPos), Vu0::RotateXyz(obj->worldRot, pivotInPart));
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
                        out->f[row++] = cs * *weight;
                        out->f[row] = sn * *weight;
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

// A weight vector as a Vec, by way of memory.
static inline Vu0::Vec WeightOf(u128 w)
{
    Vec4 slot;
    Vu0::Q(slot) = w;
    Vu0::Vec r;
    r.q = Vu0::Q(slot);
    return r;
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
        u128 cosine = Vu0::LoadX(cs);
        moved = Vu0::MulAddX2(moved, Vu0::Vec::Of(wave->positionCosine), WeightOf(cosine), Vu0::Vec::Of(wave->positionSine),
                              Vu0::Vec::Scalar(sn));
        if (outSlope) {
            slope = Vu0::MulAddX2(slope, Vu0::Vec::Of(wave->positionCosine), Vu0::Vec::FromFloat(-sn),
                                  Vu0::Vec::Of(wave->positionSine), WeightOf(cosine));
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
    Vec4 sum;
    Vec4 amplitude;
    sum = g_zeroVector;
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
    f32 t = (2.0f * frequency) * g_gameTime + offset;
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
            u128 cosine = Vu0::LoadX(cs);
            Vec4 position;
            Vec4 texCoord;
            s32 row = entry->row;
            Vu0::Set(position, Vu0::MulXSum(Vu0::Vec::Of(entry->positionCosine), WeightOf(cosine),
                                            Vu0::Vec::Of(entry->positionSine), Vu0::Vec::Scalar(sn)).q);
            positionFrame->r[row].x = position.x;
            positionFrame->r[row].y = position.y;
            positionFrame->r[row].z = position.z;
            Vu0::Set(position, Vu0::MulXSum(Vu0::Vec::Of(entry->positionCosine), Vu0::Vec::FromFloat(-sn),
                                            Vu0::Vec::Of(entry->positionSine), WeightOf(cosine)).q);
            positionFrame->r[row + 1].x = position.x;
            positionFrame->r[row + 1].y = position.y;
            positionFrame->r[row + 1].z = position.z;
            Vu0::Set(texCoord, Vu0::MulXSum(Vu0::Vec::Of(entry->texCoordCosine), WeightOf(cosine),
                                            Vu0::Vec::Of(entry->texCoordSine), Vu0::Vec::Scalar(sn)).q);
            texCoordFrame->r[row].x = texCoord.x;
            texCoordFrame->r[row].y = texCoord.y;
            Vu0::Vec texCoordCosine = Vu0::Vec::Of(entry->texCoordCosine);
            Vu0::Vec cosineWeight = WeightOf(cosine);
            Vu0::Set(texCoord, Vu0::MulXSum(texCoordCosine, Vu0::Vec::FromFloat(-sn), Vu0::Vec::Of(entry->texCoordSine),
                                            cosineWeight).q);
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

// Adds a wave, along x until told otherwise, and makes it the current entry.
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

// Adds a wobble about y, tilted about z, until told otherwise, and makes it the current entry.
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

// Returns the current entry, null when there are none. With forWrite, as for a caller that will change it, the
// vertices' terms are marked out of date.
OscillatorEntry* GetCurrentOscillatorEntry(Oscillator* self, s32 forWrite, s32 kind)
{
    if (self->entryCount == 0) {
        return NULL;
    }
    if (forWrite == 1) {
        self->vertexTermsDirty = forWrite;
    }
    return &self->entries[self->currentEntry];
}

OscillatorEntry* GetCurrentOscillatorWave(Oscillator* self, s32 forWrite)
{
    return GetCurrentOscillatorEntry(self, forWrite, OSC_ENTRY_KIND_WAVE);
}

OscillatorEntry* GetCurrentOscillatorWobble(void* self, s32 forWrite)
{
    return GetCurrentOscillatorEntry((Oscillator*)self, forWrite, OSC_ENTRY_KIND_WOBBLE);
}

void SetOscillatorWavelength(Oscillator* self, f32 wavelength)
{
    OscillatorEntry* entry = GetCurrentOscillatorWave(self, 1);
    if (wavelength == 0.0f) {
        entry->waveNumber = 0.0f;
    } else {
        entry->waveNumber = 1.0f / wavelength;
    }
}

// Bug: it asks for the entry as if to change it, so the vertices' terms are worked out again for nothing.
void GetOscillatorWavelength(Oscillator* self, f32* out)
{
    OscillatorEntry* entry = GetCurrentOscillatorWave(self, 1);
    f32 waveNumber = entry->waveNumber;
    if (waveNumber == 0.0f) {
        *out = 0.0f;
    } else {
        *out = 1.0f / waveNumber;
    }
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

void AddWobbleTurnOctave(void* self, f32 weight, f32 frequency, f32 offset, f32 damping)
{
    OscillatorEntry* entry = GetCurrentOscillatorWobble(self, 1);
    AppendNoiseOctave(&entry->angleNoise, weight, frequency, offset, damping);
}

void AddWobbleTiltOctave(void* self, f32 weight, f32 frequency, f32 offset, f32 damping)
{
    OscillatorEntry* entry = GetCurrentOscillatorWobble(self, 1);
    AppendNoiseOctave(&entry->tiltNoise, weight, frequency, offset, damping);
}

void InitTransformObject(TransformObject* self)
{
    InitObject(self);
    Mat3* rotation = &self->rot;
    *rotation = g_identityMatrix;
}

void ReadTransformObject(TransformObject* self, BufferedStream* stream)
{
    ReadStreamRotation(stream, &self->rot);
    ReadStreamVector3(stream, &self->pos);
    ReadPropertyRecords(self, stream);
}

// Puts the object under another parent without moving it in the world.
void ReparentObjectKeepingTransform(TransformObject* self, BaseObject* newParent)
{
    TransformPointBetweenFrames(self->parent, (PlacedObject*)newParent, &self->pos, &self->pos);
    TransformRotationBetweenFrames(self->parent, (PlacedObject*)newParent, &self->rot, &self->rot);
    ReparentObject(self, newParent);
}

// TransformObject's reframe method: converts the object's position and rotation from frame's coordinates to the
// world's.
void ReframeTransformObject(TransformObject* self, PlacedObject* frame)
{
    TransformPointBetweenFrames(frame, NULL, &self->pos, &self->pos);
    TransformRotationBetweenFrames(frame, NULL, &self->rot, &self->rot);
}

// Converts a point in the world to the object's frame.
void ConvertPointIntoObjectFrame(TransformObject* self, Vec4* point, Vec4* out)
{
    Vec4 inParent;
    TransformPointBetweenFrames(NULL, self->parent, point, &inParent);
    Vu0::Q(inParent) = Vu0::Sub(Vu0::Q(inParent), Vu0::Q(self->pos));
    Vu0::Q(*out) = Vu0::RotateTransposed(self->rot, Vu0::Q(inParent));
}

void GetObjectWorldPosition(BaseObject* self, Vec4* out)
{
    TransformPointBetweenFrames(self->parent, NULL, &((TransformObject*)self)->pos, out);
}

void GetObjectWorldRotation(BaseObject* self, Mat3* out)
{
    TransformRotationBetweenFrames(self->parent, NULL, &((TransformObject*)self)->rot, out);
}

// Finds the arrival point the player comes to: the object with the id under the one with the scope id, or an
// arrival point that has it as its arrivalId. Without either it is the level's map arrival when he comes by the
// map, or its fallback one.
ArrivalPoint* FindArrivalPoint(s32 id, s32 scopeId)
{
    ArrivalPoint* found = NULL;
    ArrivalPoint* points[GATHER_CAPACITY];
    ArrivalPoint* mapArrival;
    ArrivalPoint* fallback;
    s32 count;

    if (id != OBJECT_ID_NONE) {
        BaseObject* scope = FindFirstObjectById(g_currentWorld, OBJECT_SEARCH_DESCENDANTS | OBJECT_SEARCH_UNATTACHED,
                                                scopeId, NULL);
        found = (ArrivalPoint*)FindFirstObjectById(g_currentWorld, OBJECT_SEARCH_DESCENDANTS | OBJECT_SEARCH_UNATTACHED, id,
                                                   scope);
    }
    if (!found) {
        fallback = NULL;
        mapArrival = NULL;
        // Bug: the capacity passed is the array's size in bytes, so more than GATHER_CAPACITY arrival points
        // in a level are written past its end.
        count = GatherObjectsOfClass(g_currentWorld, OBJECT_SEARCH_WORLD | OBJECT_SEARCH_TRUE_COUNT, CLASS_ARRIVAL_POINT,
                                     NULL, sizeof(points), points);
        count = MinInt(count, GATHER_CAPACITY);
        for (s32 i = 0; i < count; i++) {
            ArrivalPoint* point = points[i];
            if (id != OBJECT_ID_NONE && id == point->arrivalId) {
                found = point;
                break;
            }
            if (g_screenFade.mode != SCREEN_FADE_MODE_IDLE && g_screenFade.style == SCREEN_FADE_STYLE_MAP
                && point->isMapArrival != 0) {
                mapArrival = point;
            }
            if (point->isFallback != 0) {
                fallback = point;
            }
        }
        if (!found) {
            found = mapArrival;
        }
        if (!found) {
            found = fallback;
        }
    }
    return found;
}

void LoadArrivalPoint(ArrivalPoint* self, BufferedStream* stream)
{
    ReadStreamRotation(stream, &self->rot);
    ReadStreamVector3(stream, &self->pos);
    ReadPropertyRecords(self, stream);
    self->animationCount = ReadStreamS16(stream);
    self->animations = (Animation**)AllocateFrontMemory(self->animationCount * sizeof(Animation*));
    for (s32 i = 0; i < self->animationCount; i++) {
        s32 classId = ReadStreamS16(stream);
        s32 id = ReadStreamS16(stream);
        s32 scriptId = ReadStreamS16(stream);
        BaseObject* animation = CreateObject(classId, self->world, NULL, id, scriptId);
        self->animations[i] = (Animation*)animation;
        animation->desc->load(animation, stream);
    }
    SkipStreamString(stream);
    self->removedObjectCount = ReadStreamS16(stream);
    self->removedObjectIds = (s32*)AllocateFrontMemory(self->removedObjectCount * sizeof(s32));
    for (s32 i = 0; i < self->removedObjectCount; i++) {
        self->removedObjectIds[i] = ReadStreamS16(stream);
    }
}

void CopyArrivalPoint(ArrivalPoint* self, ArrivalPoint* source)
{
    CopyObjectData(self, source);
    self->animations = (Animation**)AllocateFrontMemory(self->animationCount * sizeof(Animation*));
    for (s32 i = 0; i < self->animationCount; i++) {
        self->animations[i] = (Animation*)CreateObjectCopy(source->animations[i], self->world, NULL);
    }
}

void StartArrivalPoint(ArrivalPoint* self)
{
    StartObject(self);
    for (s32 i = 0; i < self->animationCount; i++) {
        Animation* animation = self->animations[i];
        animation->desc->reparent(animation, self->parent);
        StartAndDetachObject(animation);
    }
}

// How far behind the arrival point the camera stands when there is no player.
#define ARRIVAL_CAMERA_DISTANCE 300.0f

// Puts the player at an arrival point, facing as it does, plays its animations and has the level as it should be
// when he comes: its walkers' states, the objects it removes, and the exits, which must not take him until he has
// left them. The camera is put behind him. Without a player only the camera goes there.
void PlacePlayerAtArrivalPoint(ArrivalPoint* self)
{
    Vec4 pos;
    Mat3 rot;
    Vec4 cameraPos;
    Vec4 distance;
    LevelExit* exits[GATHER_CAPACITY];
    f32 heading;
    Controllable* player = GetCurrentControllable();
    GetObjectWorldPosition(self, &pos);
    GetObjectWorldRotation(self, &rot);
    if (!player) {
        Vu0::Q(distance) = Vu0::FromFloat(-ARRIVAL_CAMERA_DISTANCE);
        Vu0::Q(cameraPos) = Vu0::MulAddX(Vu0::Q(pos), Vu0::Q(rot.r[0]), Vu0::Q(distance));
        PlaceCameraLookingAt(g_camera, &cameraPos, &pos);
        SnapCamera(g_camera, NULL);
        return;
    }
    player->descriptor()->setRotation(player, &rot);
    PlaceColliderClearOfContacts(player, &pos, &g_unitZVector);
    player->descriptor()->setVelocity(player, &self->arrivalVelocity);
    player->descriptor()->setSpin(player, &g_zeroVector);
    ActivateControllable(player);
    for (s32 i = 0; i < self->animationCount; i++) {
        CreateAnimationPlayerForObject(self->animations[i], NULL, 0.0f, 1.0f, 0, NULL);
    }
    SendWalkersToTargets(self->world, self->walkerTargetCount, self->walkerTargets, self, 1);
    for (s32 i = 0; i < self->removedObjectCount; i++) {
        BaseObject* removed = FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST | OBJECT_SEARCH_UNATTACHED,
                                                  self->removedObjectIds[i], self);
        if (removed) {
            removed->desc->removeFromParent(removed);
        }
    }
    s32 n = GatherObjectsOfClass(self->world, OBJECT_SEARCH_WORLD | OBJECT_SEARCH_TRUE_COUNT, CLASS_LEVEL_EXIT, NULL,
                                 GATHER_CAPACITY, exits);
    n = MinInt(n, GATHER_CAPACITY);
    for (n -= 1; n >= 0; n--) {
        if (exits[n]->state != LEVEL_EXIT_STATE_FINISHED) {
            SetLevelExitState(exits[n], LEVEL_EXIT_STATE_STARTED_INSIDE);
        }
    }
    if (player->colliderFlags & COLLIDER_FLAG_ACTIVE_CONTROLLABLE) {
        if (self->hasHeading != 0) {
            heading = WrapAngle(ArctangentOfRatio(rot.r[0].y, rot.r[0].x) + self->headingOffset);
            SnapCamera(g_camera, &heading);
        } else {
            SnapCamera(g_camera, NULL);
        }
    }
    TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
}

// Adds or changes a state the arrival sends a state walker to (SetWalkerTarget).
s32 SetArrivalPointWalkerTarget(ArrivalPoint* self, s32 isOn, s32 id, s32 key, s32 state)
{
    return SetWalkerTarget(self->walkerTargets, ARRIVAL_POINT_WALKER_TARGET_CAPACITY, &self->walkerTargetCount, isOn, id,
                           key, state);
}

void SetArrivalPointHeadingOffset(ArrivalPoint* self, f32 offset)
{
    self->headingOffset = offset;
    self->hasHeading = 1;
}

// Puts the player at the arrival point with these ids (FindArrivalPoint). In a level that has none he starts
// where the level data put him.
void PlacePlayerAtArrivalId(World* world, s32 id, s32 scopeId)
{
    ArrivalPoint* arrivalPoint = FindArrivalPoint(id, scopeId);
    if (arrivalPoint) {
        PlacePlayerAtArrivalPoint(arrivalPoint);
    } else if (!GetActiveControllable()) {
        Controllable* current = GetCurrentControllable();
        if (current) {
            ActivateControllable(current);
        }
    }
}

LevelExit* FindDefaultLevelExit(void)
{
    LevelExit* exits[GATHER_CAPACITY];
    LevelExit* found = NULL;
    // Bug: as in FindArrivalPoint, more than GATHER_CAPACITY exits are written past the array's end.
    s32 count = GatherObjectsOfClass(g_currentWorld, OBJECT_SEARCH_WORLD | OBJECT_SEARCH_TRUE_COUNT, CLASS_LEVEL_EXIT, NULL,
                                     sizeof(exits), exits);
    count = MinInt(count, GATHER_CAPACITY);
    for (s32 i = 0; i < count; i++) {
        if (exits[i]->isDefaultExit != 0) {
            found = exits[i];
            break;
        }
    }
    return found;
}

// Leaves the level for the one above it (the pause menu's Exit Level): a level for its hub, by the level's
// default exit, whose animations can be skipped; an episode's intro for the hub, or for the hideout while the hub
// has not been visited; and the last episode for the hideout. A level with no default exit starts again.
void BeginLevelExit(s32 skipAnimations, s32 fadeStyle)
{
    GameProgress* progress = g_saveData;
    if (progress->episodeIndex == EPISODE_LAST
        || (progress->levelIndex == LEVEL_INDEX_INTRO
            && (g_currentEpisode->levels[LEVEL_INDEX_HUB].flags & LEVEL_FLAG_VISITED) == 0)) {
#ifdef VERSION_EU
        StartLevelFade(&g_hideoutLevelKey[g_languageIndex], -1, fadeStyle);
#else
        StartLevelFade(&g_hideoutLevelKey, -1, fadeStyle);
#endif
    } else if (progress->levelIndex == LEVEL_INDEX_INTRO) {
        const DiscFileKey* hubKey = GetLevelFileKey(LEVEL_ID(progress->episodeIndex, LEVEL_INDEX_HUB));
        StartLevelFade(hubKey, HUB_ARRIVAL_FROM_INTRO, fadeStyle);
    } else {
        LevelExit* defaultExit = FindDefaultLevelExit();
        if (defaultExit) {
            if (skipAnimations != 0) {
                defaultExit->animationCount = 0;
            }
            TakeLevelExit(defaultExit);
        } else {
            FadeRequest reload;
            reload.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
            reload.key = &g_worldLoadRequest.current;
            reload.arrivalPointId = OBJECT_ID_NONE;
            reload.arrivalScopeId = OBJECT_ID_NONE;
            reload.flags = 0;
            StartScreenFade(&g_screenFade, &reload, fadeStyle);
        }
    }
}

void LoadLevelExit(LevelExit* self, BufferedStream* stream)
{
    ReadOptionalDiscFileKey(stream, &self->destinationKey);
    ReadOptionalDiscFileKey(stream, &self->keyFoundDestinationKey);
    ReadStreamRotation(stream, &self->rot);
    ReadStreamVector3(stream, &self->pos);
    if (self->desc->recomputeFrame) {
        self->desc->recomputeFrame(self);
    }
    self->state = LEVEL_EXIT_STATE_STARTED_INSIDE;
    ReadVolumeTree(stream, &self->facePlaneCount, &self->facePlanes, &self->faceTreeNodeCount, &self->faceTree);
    ReadPropertyRecords(self, stream);
    s32 count = ReadStreamS16(stream);
    self->animationCount = count;
    self->animations = (Animation**)AllocateFrontMemory(count * sizeof(Animation*));
    for (s32 i = 0; i < self->animationCount; i++) {
        s32 classId = ReadStreamS16(stream);
        s32 id = ReadStreamS16(stream);
        s32 scriptId = ReadStreamS16(stream);
        BaseObject* animation = CreateObject(classId, self->world, self->parent, id, scriptId);
        self->animations[i] = (Animation*)animation;
        animation->desc->load(animation, stream);
        animation->desc->removeFromParent(animation);
    }
}

void StartLevelExit(LevelExit* self)
{
    StartPlacedObject(self);
    for (s32 i = 0; i < self->animationCount; i++) {
        if (self->animations[i]->desc->postLoad) {
            self->animations[i]->desc->postLoad(self->animations[i]);
        }
        self->animations[i]->desc->start(self->animations[i]);
    }
    // Without its key the exit is not there, nor is anything it is part of.
    if (self->requiresKey != 0 && (g_currentLevel->flags & LEVEL_FLAG_KEY) == 0) {
        BaseObject* root = self;
        while (root->parent) {
            root = root->parent;
        }
        root->desc->removeFromParent(root);
    }
}

void SetLevelExitState(LevelExit* self, s32 state)
{
    if (state != self->state) {
        if (self->state == LEVEL_EXIT_STATE_ANNOUNCING && state != LEVEL_EXIT_STATE_LEAVING) {
            g_locationCaption.vt->hide(&g_locationCaption);
        }
        if (state == LEVEL_EXIT_STATE_LEAVING) {
            // Keep it running, and the controls with it, until the level is gone.
            self->flags = (self->flags & ~PLACED_FLAG_GROUP_MODE_MASK) | PLACED_FLAG_GROUP_FORCE_ON;
            AcquirePadSelectFlag(self->world);
            self->state = state;
        } else {
            self->state = state;
        }
        self->stateStartTime = g_gameTime;
    }
}

// The player takes an exit. If a Master Thief Sprint is under way and this is its finish, the sprint is won and he
// stays; otherwise the sprint is lost and he leaves.
void TakeLevelExit(LevelExit* self)
{
    BaseObject* player = GetActiveControllable();
    s32 animationFades = 0;
    if (g_sprintCaption.state == SPRINT_CAPTION_STATE_RUNNING
        && (self->finishesSprint != 0 || self->requiresKey != 0
            || (g_saveData->levelIndex == LEVEL_INDEX_INTRO && (u8)GetLevelIdByKey(self->destinationKey) == LEVEL_INDEX_HUB))) {
        FinishSprint(&g_sprintCaption);
        SetLevelExitState(self, LEVEL_EXIT_STATE_FINISHED);
    } else {
        if (g_sprintCaption.state >= SPRINT_CAPTION_STATE_RUNNING) {
            SetSprintCaptionState(&g_sprintCaption, SPRINT_CAPTION_STATE_LEFT_LEVEL);
        }
        if (self->usesDefaultExit != 0) {
            BeginLevelExit(1, self->exitFadeStyle);
            SetLevelExitState(self, LEVEL_EXIT_STATE_STARTED_INSIDE);
            return;
        }
        // The exit's animations take the camera, unless he leaves in a turret, which keeps it.
        if (!player || !IsObjectOfKind(player, CLASS_TURRET)) {
            RemoveCameraControllers(g_camera, CAMERA_MATCH_CONTROLLER, 0, &g_camera->targetController, NULL, NULL);
        }
        SetLevelExitState(self, LEVEL_EXIT_STATE_LEAVING);
        for (s32 i = 0; i < self->animationCount; i++) {
            Animation* animation = self->animations[i];
            CreateAnimationPlayerForObject(animation, NULL, 0.0f, 1.0f, 0, NULL);
            animationFades = animationFades != 0 || HasAnimationScreenFade(animation);
        }
        if (animationFades == 0) {
            if (self->fadeDelay > 0.0f) {
                self->fadeTime = g_gameTime + self->fadeDelay;
            } else if (self->animationCount > 0) {
                self->fadeTime = g_gameTime + self->animations[0]->length;
            } else {
                self->fadeTime = g_gameTime;
            }
        }
    }
    TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
}

// Fades out and loads the exit's destination.
void StartLevelExitFade(LevelExit* self)
{
    FadeRequest request;
    s32 keyFound = 0;
    request.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
    switch (self->keySource) {
    case LEVEL_EXIT_KEY_OF_DESTINATION:
        keyFound = (GetLevelProgressFlags(GetLevelIdByKey(self->destinationKey)) & LEVEL_FLAG_KEY) != 0;
        break;
    case LEVEL_EXIT_KEY_OF_CURRENT_LEVEL:
        keyFound = (g_currentLevel->flags & LEVEL_FLAG_KEY) != 0;
        break;
    }
    if (keyFound) {
        request.key = self->keyFoundDestinationKey;
        request.arrivalPointId = self->keyFoundArrivalPointId;
    } else {
        request.key = self->destinationKey;
        request.arrivalPointId = self->arrivalPointId;
    }
    request.arrivalScopeId = OBJECT_ID_NONE;
    request.flags = 0;
    StartScreenFade(&g_screenFade, &request, self->exitFadeStyle);
}

// An exit's destination is announced while the player is within these distances of it, along the ground and in
// height, once a sphere of this radius around the exit is in view.
#define EXIT_NEAR_DISTANCE 1000.0f
#define EXIT_NEAR_HEIGHT 300.0f
#define EXIT_VIEW_RADIUS 100.0f

void UpdateLevelExit(LevelExit* self, f32 dt)
{
    Vec4 local;
    Vec4 radius;
    UpdatePlacedObject(self, dt);
    switch (self->state) {
    case LEVEL_EXIT_STATE_LEAVING:
        if (self->fadeTime > 0.0f && self->fadeTime < g_gameClock.time) {
            StartLevelExitFade(self);
            self->fadeTime = 0.0f;
        }
        return;
    case LEVEL_EXIT_STATE_ANNOUNCING:
        if (g_warpMenu.open == 0) {
            // The pause menu and the Binocucom's texts are in the caption's place.
            if (g_pauseMenuElement.open != 0 || g_binocucomScreen.state == BINOCUCOM_STATE_LOOK
                || g_binocucomScreen.state == BINOCUCOM_STATE_CONVERSATION
                || (g_binocucomScreen.state == BINOCUCOM_STATE_FRAMED_CAPTION && g_binocucomScreen.text[0] != 0)) {
                g_locationCaption.vt->hide(&g_locationCaption);
            } else {
                SetScreenElementHoldTime(&g_locationCaption, 0.0f);
                SetElementTextToLevelId(&g_locationCaption, GetLevelIdByKey(self->destinationKey));
                g_locationCaption.announcing = 0;
                g_locationCaption.vt->show(&g_locationCaption);
            }
        }
        break;
    case LEVEL_EXIT_STATE_STARTED_INSIDE:
    case LEVEL_EXIT_STATE_STEPPED_OUT:
    case LEVEL_EXIT_STATE_ARMED:
        break;
    default:
        return;
    }
    Collider* player = GetActiveControllable();
    if (!player) {
        return;
    }
    TransformPointBetweenFrames(NULL, self, &player->worldPos, &local);
    s32 inside = IsPointInsideFaceTree(self->faceTree, &local);
    s32 near = 0;
    if (inside == 0 && self->announcesDestination != 0 && fabsf(local.z) < EXIT_NEAR_HEIGHT) {
        if (Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(local), Vu0::Q(local)))) <= EXIT_NEAR_DISTANCE) {
            near = 1;
        }
    }
    switch (self->state) {
    case LEVEL_EXIT_STATE_ARMED:
        if (inside != 0) {
            TakeLevelExit(self);
        } else if (near != 0) {
            // Announce it once it is in view, unless another caption is still there.
            if (g_locationCaption.mode == SCREEN_ELEMENT_MODE_HIDDEN) {
                Camera* camera = g_camera;
                u128 fromCamera = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(camera->position));
                u128 ones = Vu0::Ones();
                Vu0::Q(radius) = Vu0::FromFloat(EXIT_VIEW_RADIUS);
                if ((Vu0::PlaneSigns(Vu0::Q(camera->planes[0]), Vu0::Q(camera->planes[1]), Vu0::Q(camera->planes[2]),
                                     fromCamera, ones, Vu0::Q(radius)) ^ CAMERA_ALL_PLANES_INSIDE) == 0) {
                    SetLevelExitState(self, LEVEL_EXIT_STATE_ANNOUNCING);
                }
            }
        }
        break;
    case LEVEL_EXIT_STATE_ANNOUNCING:
        if (inside != 0) {
            TakeLevelExit(self);
        } else if (near == 0) {
            SetLevelExitState(self, LEVEL_EXIT_STATE_ARMED);
        }
        break;
    case LEVEL_EXIT_STATE_STEPPED_OUT:
        if (inside != 0) {
            SetLevelExitState(self, LEVEL_EXIT_STATE_STARTED_INSIDE);
        } else if (self->armDelay < g_gameClock.time - self->stateStartTime) {
            SetLevelExitState(self, LEVEL_EXIT_STATE_ARMED);
        }
        break;
    case LEVEL_EXIT_STATE_STARTED_INSIDE:
        if (inside == 0) {
            SetLevelExitState(self, LEVEL_EXIT_STATE_STEPPED_OUT);
        }
        break;
    }
}

void InitCameraShot(CameraShot* self)
{
    InitPlacedObject(self);
    self->lookTargetId = OBJECT_ID_NONE;
}

void StartCameraShot(CameraShot* self)
{
    StartPlacedObject(self);
    if (self->lookTargetId != OBJECT_ID_NONE) {
        BaseObject* found = FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST | OBJECT_SEARCH_UNATTACHED,
                                                self->lookTargetId, self);
        if (found) {
            if (found->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
                self->lookObject = (PlacedObject*)found;
            } else if (IsObjectOfKind(found, CLASS_POINT_OBJECT)) {
                self->lookPoint = found;
            }
        }
    }
}

void StartCameraShotView(CameraShot* self)
{
    if (!self->cameraPushed) {
        PushCameraController(g_camera, CAMERA_PRIORITY_SHOT, &g_camera->shotController, NULL, self);
        self->cameraPushed = 1;
    }
}

void StopCameraShotView(CameraShot* self)
{
    if (self->cameraPushed) {
        RemoveCameraControllers(g_camera, CAMERA_MATCH_PRIORITY | CAMERA_MATCH_CONTROLLER | CAMERA_MATCH_ARGUMENT,
                                CAMERA_PRIORITY_SHOT, &g_camera->shotController, NULL, self);
        self->cameraPushed = 0;
    }
}

void InitContactHazard(ContactHazard* self)
{
    InitCollider(self);
    InitHazardReturnPoints(&self->returnPoints, self);
    self->partMode = PART_MODE_COPY;
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAG_LEDGE_CLASS_MASK) | COLLIDER_FLAG_LEDGE_CLASS_NO_HANG;
}

void StartContactHazard(ContactHazard* self)
{
    StartPlacedObject(self);
    FillHazardReturnPoints(&self->returnPoints);
}

// Updates the hazard and sends the rats that touch it an object event, which catches them. Sly's touch is dealt
// with by his own update, which asks for the hit (PrepareContactHazardHit).
void UpdateContactHazard(ContactHazard* self, f32 dt)
{
    ObjectEvent event;
    Rat* rat;
    UpdateCollider(self, dt);
    self->ratContactCount = 0;
    Collider* body = self->body();
    for (ContactRow* row = body->contacts->head; row; row = row->next) {
        for (BodyContact* contact = row->head; contact; contact = contact->next) {
            s32 side = (body != contact->end[0].body);
            Collider* ownPart = contact->end[side].part;
            if (IsObjectDescendantOf(ownPart, self)) {
                ContactEnd* other = &contact->end[1 - side];
                Collider* otherPart = other->part;
                if (IsObjectOfKind(otherPart, CLASS_RAT)) {
                    rat = (Rat*)otherPart;
                    AddRatContact(self, rat, &other->point, &contact->normal);
                }
            }
        }
    }
    FillMemory(&event, 0, sizeof(event));
    for (s32 i = 0; i < self->ratContactCount; i++) {
        RatContact* contact = &self->ratContacts[i];
        rat = contact->rat;
        event.source = self;
        event.target = rat;
        event.pos = rat->worldPos;
        event.velocity = rat->velocity;
        DeliverObjectEvent(&event, 0, NULL);
    }
}

void CopyContactHazard(ContactHazard* self, ContactHazard* source)
{
    CopyCollider(self, source);
    self->returnPoints.owner = self;
}

void ApplyContactHazardTransform(ContactHazard* self, Camera* camera, FadedTransform* transform)
{
    DrawPlacedObjectTree(self, camera, transform);
}

int PrepareContactHazardHit(ContactHazard* self, void* source, HitRequest* offer)
{
    PrepareHazardHit(&self->returnPoints, source, offer);
    return 1;
}

void* GetHazardReturnPoints(void* self)
{
    return &((ContactHazard*)self)->returnPoints;
}

void ClearHazardReturnPoints(ContactHazard* self)
{
    self->returnPoints.pointCount = 0;
}

void InitHazardZone(HazardZone* self)
{
    InitContactHazard(self);
    self->colliderFlags |= COLLIDER_FLAG_PART_UNTOUCHABLE;
    SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
}

// Hits the player when he is in the zone and the hit can hurt him. A pit waits until he is wholly inside and no
// longer rising; any other zone takes him as soon as they touch.
void UpdateHazardZone(HazardZone* self, f32 dt)
{
    UpdateCollider(self, dt);
    Controllable* player = GetActiveControllable();
    if (!player) {
        return;
    }
    if (self->partMode != PART_MODE_COPY && self->partMode != PART_MODE_MOVE) {
        return;
    }
    if (player->descriptor()->isImmuneToHit(player, self->returnPoints.hitKind) != 0) {
        return;
    }
    s32 apart = 1;
    f32 radius = self->sphereRadius;
    f32 reach = radius + player->sphereRadius;
    Vec4* playerPos = &player->worldPos;
    u128 ownPos = Vu0::Q(self->worldPos);
    u128 gap = Vu0::Sub(ownPos, Vu0::Q(player->worldPos));
    if (!(reach * reach < Vu0::ToFpuFloat(Vu0::Dot(gap, gap)))) {
        apart = 0;
    }
    if (apart != 0) {
        return;
    }
    BodyContact* contacts = NULL;
    if (self->returnPoints.hitKind == HIT_KIND_PIT) {
        MeshHitEntry surfaceHit;
        ColliderSpan span;
        if (player->velocity.z > 0.0f) {
            return;
        }
        if (FindFaceTreeNodeForPoint(playerPos, self->tree.nodes) == 0) {
            return;
        }
        // Wholly inside: his sphere, or every edge of his mesh, is clear of the zone's faces.
        if ((player->colliderFlags & COLLIDER_FLAG_SPHERE) != 0) {
            if (CollectSphereMeshHits(playerPos, player->sphereRadius, self->tree.cutNodeCapacity, self->tree.nodes, NULL,
                                      &self->meshCopy, 1, &surfaceHit) > 0) {
                return;
            }
        } else {
            for (s32 i = 0; i < player->meshCopy.edgeCount; i++) {
                MeshEdge* edge = player->meshCopy.edges + i;
                Vec4* verts = player->meshCopy.verts;
                if (CollectFaceTreeSpans(self->tree.nodes, &verts[edge->v[0]], &verts[edge->v[1]], NULL, 1, &span) == 0) {
                    return;
                }
                if (span.entryFace) {
                    return;
                }
                if (span.exitFace) {
                    return;
                }
            }
        }
    } else {
        sptr inside;
        if ((self->colliderFlags & COLLIDER_FLAG_SPHERE) != 0) {
            u128 fromCenter = Vu0::Sub(Vu0::Q(player->worldPos), ownPos);
            inside = 1;
            if (!(Vu0::ToFloat(Vu0::Length(fromCenter)) < radius)) {
                inside = 0;
            }
        } else {
            inside = (sptr)FindFaceTreeNodeForPoint(playerPos, self->tree.nodes);
        }
        if (inside == 0) {
            if ((player->colliderFlags & COLLIDER_FLAG_SPHERE) != 0) {
                if ((self->colliderFlags & COLLIDER_FLAG_SPHERE) != 0) {
                    AddSphereSphereContact(player, self, &contacts);
                } else {
                    AddSphereMeshContacts(player, player->sphereRadius, playerPos, self, self->tree.cutNodeCapacity,
                                          self->tree.nodes, NULL, &contacts);
                }
            } else if ((self->colliderFlags & COLLIDER_FLAG_SPHERE) != 0) {
                AddSphereMeshContacts(self, self->sphereRadius, &self->worldPos, player, player->tree.cutNodeCapacity,
                                      player->tree.nodes, NULL, &contacts);
            } else {
                FaceTreeNode* nodes = self->tree.nodes;
                if (nodes) {
                    AddMeshMeshContacts(player, self, self->tree.cutNodeCapacity, nodes, nodes, &contacts);
                }
            }
            if (!contacts) {
                return;
            }
        }
    }
    HitRequest hit;
    InitHitRequest(&hit, self->returnPoints.hitKind, self);
    PrepareHazardHit(&self->returnPoints, contacts, &hit);
    player->descriptor()->applyHit(player, &hit);
    FreePooledContactChain(self->world, contacts);
}

void InitHazardReturnPoints(HazardReturnPoints* self, Collider* owner)
{
    self->owner = owner;
    self->hitKind = HIT_KIND_KNOCKBACK;
    self->unusedProperty = 150.0f;
}

// Finds the return points when the hazard starts.
void FillHazardReturnPoints(HazardReturnPoints* self)
{
    ListFrame walk;
    BaseObject* object;

    BeginListWalk(&walk, &self->owner->children);
    while ((object = NextInList<BaseObject>(&walk))) {
        s32 classId = object->desc->head.id;
        if ((classId == CLASS_POINT_OBJECT || classId == CLASS_PATH_CURVE_OBJECT)
            && self->pointCount < ARRAY_COUNT(self->points)) {
            self->points[self->pointCount++] = object;
        }
    }
    for (s32 i = 0; i < self->idCount; i++) {
        object = FindFirstObjectById(self->owner->world, OBJECT_SEARCH_NEAREST | OBJECT_SEARCH_UNATTACHED, self->ids[i],
                                     self->owner);
        if (object) {
            AddHazardReturnPoint(self, object);
        }
    }
    EndListWalk(&walk);
}

// Puts Sly back once he has been hurt (HitRequest::onPlayerHit).
void ReturnPlayerFromHazard(HazardReturnPoints* self, Player* player)
{
    TargetHit target;
    Vec4 landing;
    Mat3 rotation;
    f32 distance;
    ChooseBestTargetCandidate(player, self->pointCount, self->points, &target, &distance);
    if (self->dropsPlayer != 0) {
        ComputeTargetArc(player, &target, 0.0f, NULL, &landing, NULL);
        player->descriptor()->setPosition(player, &landing);
        player->descriptor()->setVelocity(player, &g_zeroVector);
        player->descriptor()->setSpin(player, &g_zeroVector);
        BuildAxisAngleMatrix(&g_unitZVector, player->heading, &rotation);
        player->descriptor()->setRotation(player, &rotation);
        SetPlayerState(player, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
    } else {
        TossPlayerAtTarget(player, &target, distance);
    }
}

// Fills in the hit the hazard deals to the player.
void PrepareHazardHit(HazardReturnPoints* self, void* source, HitRequest* out)
{
    GetActiveControllable();
    s32 kind = self->hitKind;
    out->context = self;
    out->kind = kind;
    out->onPlayerHit = (void (*)(void*, Player*))ReturnPlayerFromHazard;
    TriggerScriptEvent(self->owner, SCRIPT_EVENT_ACTIVATED, 0, NULL);
}

void AddHazardReturnPointId(HazardReturnPoints* self, s32 id)
{
    if (self->idCount < ARRAY_COUNT(self->ids)) {
        self->ids[self->idCount++] = id;
    }
}

// Adds a return point, if there is room and it is something Sly can be put back on.
void AddHazardReturnPoint(HazardReturnPoints* self, BaseObject* object)
{
    if (self->pointCount < ARRAY_COUNT(self->points)) {
        if (IsObjectOfKind(object, CLASS_POINT_OBJECT) || IsObjectOfKind(object, CLASS_PATH_CURVE_OBJECT)
            || IsObjectOfKind(object, CLASS_HOOK_SPOT) || IsObjectOfKind(object, CLASS_CLIMBABLE)
            || IsObjectOfKind(object, CLASS_RAIL) || IsObjectOfKind(object, CLASS_SPIRE_POINT)) {
            self->points[self->pointCount++] = object;
        }
    }
}

void RemoveHazardReturnPoint(HazardReturnPoints* self, BaseObject* object)
{
    s32 i;
    for (i = 0; i < self->pointCount; i++) {
        if (self->points[i] == object) {
            break;
        }
    }
    if (i < self->pointCount) {
        BaseObject** slot = &self->points[i];
        CopyMemory(slot, slot + 1, (self->pointCount - i - 1) * sizeof(BaseObject*));
        self->pointCount--;
    }
}
