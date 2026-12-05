// SPDX-License-Identifier: CC0-1.0
// The source file from 0x1F2758 to 0x1F59C4, built whole (config/us/files.tsv): it starts where
// warp_menu.cpp's _GLOBAL_$I$ ends and ends where the libraries begin (config/us/layout.tsv).
// Its .rodata is the two jump tables of its assembly at 0x24E840 and 0x24E860; it has no .data
// or .bss. Its .rodata range runs to 0x24E980, where src/lib/library_state.c's begins, and holds
// after the jump tables the character class table (0x24E878 to 0x24E979, from the disassembly),
// which could be this file's, library_state.c's or a library file's of its own. Its name is ours,
// after its first and largest family, the oscillator; the transform objects, arrival points,
// object sub-groups and contact trackers after it are smaller.
#include "transform_object.h"
#include "asm_functions.h"
#include "warp_page.h"
#include "oscillator.h"
#include "object_event.h"
#include "camera.h"
#include "game_clock.h"
#include "list_iter.h"
#include "screen_element.h"
#include "shapes.h"
#include "globals.h"
#include "game_progress.h"
#include "screen_fade.h"
#include "pad_record.h"
#include "object_link.h"
#include "contact_tracker.h"
#include "lookup_object.h"
#include "object_sub_group.h"
#include "switched_collider.h"
#include "animation.h"
#include "object_gatherer.h"
#include "asm_func.h"
#include "vu0.h"
#include "fpu.h"
#include "hit_target.h"
#include "value_range.h"
#include "common.h"
#include "hit_kind.h"
#include "player_state.h"
#include "object_finder.h"
#include "list_walk.h"
#include "functions/buffered_stream.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/command_channel.h"
#include "functions/commentary_best_time.h"
#include "functions/on_off_object.h"
#include "functions/path_follower.h"
#include "functions/placed_object.h"
#include "functions/pose_source.h"
#include "functions/screen_element.h"
#include "functions/switched_collider.h"
#include "functions/warp_menu.h"
#include "functions/world.h"
#include "functions/zone_collider.h"
#include "functions/base_object.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/oscillator.h"
#include "functions/player.h"
#include "min_of.h"
#include "mesh_collision.h"

// The classes this file looks for (config/us/classes.tsv).
enum OscillatorFileClassId {
    CLASS_ID_PLAYER = 0x16,             // [inference: Sly; its slots 34 to 37 take a pose]
    CLASS_ID_OBJECT_GATHERER = 0x41,    // object_gatherer.h
    CLASS_ID_PATH_CURVE = 0x6E,         // path_curve_object.h
    CLASS_ID_TARGET_VECTOR = 0x70,
    CLASS_ID_RAIL = 0x71,
    CLASS_ID_ARRIVAL_POINT = 0x74,      // TransformSet (transform_object.h)
    CLASS_ID_HOOK = 0x76,
    CLASS_ID_OBJECT_SUB_GROUP = 0x7D,
    CLASS_ID_POINT_OBJECT = 0x7E,
    CLASS_ID_LISTED_POINT = 0x81
};

// The script event the arrival point, the sub-group's finish and a tracker's hit send.
#define SCRIPT_EVENT_ACTIVATED 2

// A full turn in radians: the phases are in turns.
#define OSC_TWO_PI 6.2831855f

// What an oscillator entry does (OscillatorEntry::kind).
enum OscillatorEntryKind {
    OSC_ENTRY_KIND_WAVE = 0,            // a sine wave along a direction
    OSC_ENTRY_KIND_WOBBLE = 1           // a turn by noisy angles
};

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

// The most entries a vector list (VectorList4), a tracker's keys and its nodes hold.
#define VECTOR_LIST_CAPACITY 4
#define TRACKER_CAPACITY 32
// The most objects a gather in this file looks at.
#define GATHER_CAPACITY 0x40

// One octave of a noise blend: its weight in the blend and SampleSmoothNoise's three arguments.
struct NoiseOctave { f32 weight; f32 frequency; f32 offset; f32 damping; };
// A blend of noise octaves mapped into lo..hi, bent by the bias curve of `bias` (0.5 is straight).
struct NoiseBlend { f32 lo; f32 hi; f32 bias; s32 count; NoiseOctave octaves[1]; };

struct VectorListItem { f32 x; f32 y; f32 z; f32 w; };
struct VectorList4 { u8 pad[0xC]; u32 count; VectorListItem items[VECTOR_LIST_CAPACITY]; };

// The wave number (the reciprocal of the wavelength) of an oscillator entry.
struct OscillatorEntryScale { u8 pad[0x64]; f32 waveNumber; };

// A model part as AttachNodeToOwner reads it (ModelPart, model_part.h): its link record, which the
// oscillator takes as its part, and its strips (ModelStrip) with their pointers into the packets
// (StripExtra) that are set to the oscillator's frames.
struct SlotPointers { u8 pad0[4]; void* listA[4]; void* listB[1]; };
struct AttachmentElement { u8 pad0[0x20]; SlotPointers* extra; u8 pad1[0x2C]; };
struct NodeAttachment { u8 pad0[0x54]; OscPart* link; s32 stripCount; AttachmentElement* strips; };

// A wave entry as AddOscillatorXEntry sets it up (OscillatorEntry).
struct OscillatorAxisEntry {
    s32 kind;
    s32 frame;
    u8 pad8[0x8];
    Quad16 waveAxis;
    u8 pad20[0x40];
    s32 row;
};

// A wobble entry as AddOscillatorYZEntry sets it up (OscillatorEntry): its axes and the bias of
// each noise blend (NoiseBlend::bias).
struct OscillatorPlaneEntry {
    s32 kind;
    u8 pad0[0x0C];
    Quad16 turnAxis;
    Quad16 tiltAxis;
    u8 pad1[0x08];
    f32 angleNoiseBias;     // 0x38
    u8 pad2[0x4C];
    f32 tiltNoiseBias;      // 0x88
};

// A value property with a set flag: its setter StoreValueAndMarkSet.
struct TimedValue { u8 pad[0x98]; s32 state; f32 value; };

// A tracker's record (ContactTrackerRecord) as the callback of its hit reads it.
struct TrackedTargetChoice {
    u8 pad00[0x0C];
    s32 dropsPlayer;    // 0x0C: nonzero: the player is set down at the target and falls; zero: he
                        // is tossed to it
    u8 pad10[0x84];
    s32 candidateCount; // 0x94: the record's nodes, the candidates ChooseBestTargetCandidate weighs
    BaseObject* bestTarget; // 0x98: the first of them; the best one ChooseBestTargetCandidate finds
};

// ReturnPlayerToTrackedNode's frame: the target chosen, where the player lands and how he is
// turned, and the target's distance.
struct TargetLaunchFrame {
    s32 target[4];      // 0x00: a TargetHit
    u8 pad10[0x10];
    s32 landing[4];     // 0x20: the arc's end (ComputeTargetArc)
    s32 rotation[4];    // 0x30: a Mat3, to 0x60
    u8 pad40[0x20];
    f32 distance;       // 0x60: the distance of the best target candidate
};

struct NextListed {
    static BaseObject* Of(ListFrame* it)
    {
        BaseObject* obj = *(BaseObject**)it->link;
        it->link = (u8*)obj + it->offset;
        return obj;
    }
};

// The most contacts a contact tracker holds (ContactTracker::slots).
#define TRACKER_CONTACT_CAPACITY 10

// Holds a contact with a gatherer (its point and normal) in the tracker's slots, unless they are
// full or the gatherer is caught.
struct AddGathererContact {
    static void Of(ContactTracker* self, ObjectGatherer* gatherer, Vec4* point, Vec4* normal)
    {
        s32 count = self->count;
        if ((u32)count < TRACKER_CONTACT_CAPACITY) {
            if (gatherer->state != GATHERER_STATE_CAUGHT) {
                HeldContact* slot = &self->slots[count];
                self->count = count + 1;
                slot->obj = (Collider*)gatherer;
                slot->point = *point;
                slot->normal = *normal;
            }
        }
    }
};

extern u8 g_hideoutLevelKey[];
extern s32 D_0026FA64;
extern s32 D_002701C4;
extern s32 D_0026F388;

extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
Mat4A MultiplyMatrices(const Mat4A& a, const Mat4A& b);

// Initialiser of the oscillator (class slot 0): no frame id waiting for a second wave, no entry
// current and no time evaluated yet.
void InitOscillator(Oscillator* self)
{
    InitObject(self);
    self->pendingId = -1;
    self->lastTime = -1.0f;
    self->currentEntry = -1;
}

// Attaches a model part to the oscillator: links the part into the oscillator's part list and
// points each strip's frame pointers (one list for frames A, one for frames B) at the
// oscillator's matching frames, so that the strips draw with the oscillator's motion.
void AttachNodeToOwner(Oscillator* self, void* object, NodeAttachment* attachment)
{
    OscPart* part = attachment->link;
    part->next = self->partList;
    self->partList = part;
    part->owner = self;
    for (s32 i = 0; i < attachment->stripCount; i++) {
        AttachmentElement* strip = attachment->strips + i;
        SlotPointers* framePointers = strip->extra;
        for (s32 frame = 0; frame < self->nextId; frame++) {
            if (framePointers->listA[frame]) {
                *(void**)framePointers->listA[frame] = &self->framesA[frame];
            }
            if (framePointers->listB[frame]) {
                *(void**)framePointers->listB[frame] = &self->framesB[frame];
            }
        }
    }
}

// A block of a mesh's vertices: the range of the vertex data and its stride (u16s).
struct OscVertexRange { u16 start; u16 end; u8 pad04[0x10 - 0x04]; u16 stride; };
// The vertex data and, for each oscillator entry's output, a pointer to the four floats a vertex.
// A vertex's output: four floats, the entries' cosine and sine weights at their index.
struct OscOut { f32 f[4]; };
struct OscVertexData { Vec4* verts; u8 pad04[0x24 - 0x04]; OscOut* outs[1]; };
struct OscBlock { u8 pad00[0x1C]; OscVertexRange* range; OscVertexData* data; u8 pad24[0x50 - 0x24]; };
struct OscMesh { u8 pad00[0x58]; s32 blockCount; OscBlock* blocks; u8 pad60[0x68 - 0x60]; void* matrix; };
// An oscillator entry as RefreshOscillatorFrames reads it (0xD0 bytes from +0x50).
struct OscEntry { s32 mode; s32 out; u8 pad08[0x10 - 0x08]; Vec4 axis; u8 pad20[0x60 - 0x20]; s32 index; f32 rate; u8 pad68[0xD0 - 0x68]; };
struct Mat4R { Vec4 r[4]; };

// The smaller and the larger of two floats (GCC's <? and >?, second operand first).
static inline f32 Lesser(f32 a, f32 b) { return b <? a; }
static inline f32 Greater(f32 a, f32 b) { return b >? a; }

// The point halfway between a part's ramp ends along an axis.
static inline u128 RampMiddleAlong(OscPart* part, const Vec4& axis)
{
    return Vu0::MulX(Vu0::Q(axis), Vu0::Scalar((part->endDistance + part->startDistance) * 0.5f));
}

// Rebuilds the oscillator's per-vertex tables after its parts or entries changed (framesDirty;
// EvaluateOscillator calls it): each vertex of a part's mesh blocks gets a weight (1, or the
// part's ramp of its distance from the pivot), and each entry stores, per vertex, its weighted
// phase terms (a wave's cosine and sine) or its weighted offset from the pivot.
void RefreshOscillatorFrames(Oscillator* self)
{
    for (OscPart* part = self->partList; part != 0; part = part->next) {
        PlacedObject* obj = part->obj;
        OscMesh* mesh = part->mesh;
        Mat4R toPart;
        TimePolynomial ramp;
        ValueRange rampClamp;
        u128 pivotInPart;
        // The part's weight ramp: its clamp, the line from start to end weight over distance, and
        // the pivot (the middle of the ramp on its axis) in the part's frame.
        if (part->mode == OSC_PART_MODE_NONE) {
            InitIdentityMatrix((Mat4*)&toPart);
            pivotInPart = Vu0::Q(g_zeroVector);
        } else {
            toPart = *(Mat4R*)part->frame;
            rampClamp.lo = Lesser(part->endWeight, part->startWeight);
            rampClamp.hi = Greater(part->endWeight, part->startWeight);
            ramp.y = (part->endWeight - part->startWeight) / (part->endDistance - part->startDistance);
            ramp.x = part->endWeight - ramp.y * part->endDistance;
            ramp.z = 0.0f;
            // The pivot: halfway between the ramp's ends along its axis (the origin for the
            // distance modes).
            switch (part->mode) {
            case OSC_PART_MODE_ALONG_X:
                pivotInPart = RampMiddleAlong(part, g_unitXVector);
                break;
            case OSC_PART_MODE_ALONG_Y:
                pivotInPart = RampMiddleAlong(part, g_unitYVector);
                break;
            case OSC_PART_MODE_ALONG_Z:
                pivotInPart = RampMiddleAlong(part, g_unitZVector);
                break;
            default:
                pivotInPart = Vu0::Q(g_zeroVector);
                break;
            }
            Mat4R fromPart;
            InvertMatrix4x4(&toPart, &fromPart);
            pivotInPart = Vu0::TransformRows(Vu0::Q(fromPart.r[0]), Vu0::Q(fromPart.r[1]), Vu0::Q(fromPart.r[2]), Vu0::Q(fromPart.r[3]), pivotInPart, 1.0f);
            if (mesh->matrix != 0) {
                *(Mat4A*)&toPart = MultiplyMatrices(*(Mat4A*)part->frame, *(Mat4A*)mesh->matrix);
            }
        }
        for (s32 i = 0; i < mesh->blockCount; i++) {
            OscBlock* block = &mesh->blocks[i];
            OscVertexData* data = block->data;
            OscVertexRange* vertexRange = block->range;
            Vec4 verts[0x100];
            f32 weights[0x100];
            s32 vertexCount = (vertexRange->end - vertexRange->start) / vertexRange->stride;
            Vec4* end = verts + vertexCount;
            CopyMemory(verts, data->verts, vertexCount * sizeof(Vec4));
            Vec4* vert;
            f32* weight = weights;
            // Each vertex's weight from its distance (whole, or in a plane, or along an axis).
            for (vert = verts; vert < end; vert++, weight++) {
                Vec4 inPart;
                f32 distance;
                Vu0::Q(inPart) = Vu0::Transform(toPart, Vu0::Q(*vert), 1.0f);
                switch (part->mode) {
                case OSC_PART_MODE_NONE:
                default:
                    *weight = 1.0f;
                    continue;
                case OSC_PART_MODE_DISTANCE:
                    distance = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(inPart)));
                    break;
                case OSC_PART_MODE_DISTANCE_XY:
                    inPart.z = 0.0f;
                    distance = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(inPart)));
                    break;
                case OSC_PART_MODE_DISTANCE_XZ:
                    inPart.y = 0.0f;
                    distance = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(inPart)));
                    break;
                case OSC_PART_MODE_DISTANCE_YZ:
                    inPart.x = 0.0f;
                    distance = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(inPart)));
                    break;
                case OSC_PART_MODE_ALONG_X:
                    distance = inPart.x;
                    break;
                case OSC_PART_MODE_ALONG_Y:
                    distance = inPart.y;
                    break;
                case OSC_PART_MODE_ALONG_Z:
                    distance = inPart.z;
                    break;
                }
                *weight = rampClamp.Clamp(ramp.Eval(distance));
            }
            // The part's world matrix (and its mesh's), and the pivot in the world.
            Mat4R toWorld;
            BuildMatrixFromRotationAndTranslation(&obj->worldPos, &obj->worldRot, (Mat4A*)&toWorld);
            if (mesh->matrix != 0) {
                *(Mat4A*)&toWorld = MultiplyMatrices(*(Mat4A*)&toWorld, *(Mat4A*)mesh->matrix);
            }
            u128 pivot = Vu0::Add(Vu0::Q(obj->worldPos), Vu0::RotateUntied(obj->worldRot, pivotInPart));
            // For each entry, each vertex's weighted terms: a wave's cosine and sine at the
            // vertex's phase, or a wobble's offset from the pivot.
            for (s32 j = 0; j < self->entryCount; j++) {
                OscEntry* entry = &((OscEntry*)self->entries)[j];
                OscOut* out = data->outs[entry->out];
                weight = weights;
                for (vert = verts; vert < end; vert++, out++, weight++) {
                    u128 world = Vu0::TransformRows(Vu0::Q(toWorld.r[0]), Vu0::Q(toWorld.r[1]), Vu0::Q(toWorld.r[2]), Vu0::Q(toWorld.r[3]), Vu0::Q(*vert), 1.0f);
                    u128 worldCopy = Vu0::Copy(world);
                    switch (entry->mode) {
                    case OSC_ENTRY_KIND_WAVE: {
                        f32 sn, cs;
                        s32 slot;
                        Vu0::Vec worldVec; worldVec.q = worldCopy;
                        f32 phase = Vu0::ToFloatMoved(Vu0::Dot(worldVec, Vu0::Vec::Of(entry->axis))) * (entry->rate * OSC_TWO_PI);
                        slot = entry->index;
                        ComputeSinCos(phase, &sn, &cs);
                        out->f[slot++] = cs * *weight;
                        out->f[slot] = sn * *weight;
                        break;
                    }
                    case OSC_ENTRY_KIND_WOBBLE: {
                        Vec4 offset;
                        Vu0::Vec worldVec, pivotVec; worldVec.q = world; pivotVec.q = pivot;
                        Vu0::Q(offset) = Vu0::Sub(worldVec, pivotVec).q;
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
    self->framesDirty = 0;
}

// A wave entry as ComputeOscillatorDisplacement and ComputeOscillatorMaxDisplacement read it (the
// first set of vectors of OscillatorEntry).
struct OscillatorSweepEntry {
    s32 kind;               // 0x00: OscillatorEntryKind
    u8 pad04[0x10 - 0x04];
    Vec4 waveAxis;          // 0x10: the axis along which the point's position adds to the phase
    Vec4 cosineA;           // 0x20: the amplitude of the cosine term (OscillatorEntry::cosineA)
    u8 pad30[0x40 - 0x30];
    Vec4 sineA;             // 0x40: and of the sine term
    u8 pad50[0x64 - 0x50];
    f32 waveNumber;         // 0x64: the waves per unit along waveAxis, the reciprocal of the
                            // wavelength (SetOscillatorEntryPeriod)
    f32 frequency;          // 0x68: how fast the phase advances with the game clock
    f32 phaseOffset;        // 0x6C: the phase added to the clock term
    u8 pad70[0xD0 - 0x70];
};

// A weight already in a VU0 register, stored to a slot of its own as Scalar's is.
static inline Vu0::Vec WeightOf(u128 w)
{
    Vu0::Slot slot;
    Vu0::Q(slot) = w;
    Vu0::Vec r;
    r.q = Vu0::Q(slot);
    return r;
}

// Where the oscillator's waves move a world point now, for the objects that ride a moving
// surface (colliders, effects, path followers and the skiff call it with minWavelength 50):
// outPoint gets the moved point, outSlope the waves' rate of change with the phase, and outAxes
// the three axes (each from point to point + axes[k]) as the waves bend them. Waves shorter than
// minWavelength are left out.
void ComputeOscillatorDisplacement(Oscillator* self, f32 minWavelength, Vec4* point, Vec4* axes, Vec4* outPoint, Vec4* outAxes, Vec4* outSlope)
{
    Vu0::Vec moved = Vu0::Vec::Of(*point);
    Vu0::Vec slope = Vu0::Vec::Of(g_zeroVector);
    Vu0::Vec start = moved;
    // Sum the waves at the point.
    for (s32 i = 0; i < self->entryCount; i++) {
        OscillatorSweepEntry* wave = (OscillatorSweepEntry*)self->entries + i;
        if (wave->kind != OSC_ENTRY_KIND_WAVE) {
            continue;
        }
        f32 wavelength = wave->waveNumber == 0.0f ? 0.0f : 1.0f / wave->waveNumber;
        if (wavelength < minWavelength) {
            continue;
        }
        f32 phase = Vu0::ToFloatMoved(Vu0::Dot(start, Vu0::Vec::Of(wave->waveAxis))) * wave->waveNumber + g_gameClock.time * wave->frequency + wave->phaseOffset;
        f32 sn, cs;
        ComputeSinCos(phase * OSC_TWO_PI, &sn, &cs);
        u128 cosine = Vu0::FromFloatAt(cs);
        moved = Vu0::MulAddX2(moved, Vu0::Vec::Of(wave->cosineA), WeightOf(cosine), Vu0::Vec::Of(wave->sineA), Vu0::Vec::Scalar(sn));
        if (outSlope != 0) {
            slope = Vu0::MulAddX2(slope, Vu0::Vec::Of(wave->cosineA), Vu0::Vec::FromFloat(-sn), Vu0::Vec::Of(wave->sineA), WeightOf(cosine));
        }
    }
    if (outPoint != 0) {
        Vu0::Q(*outPoint) = moved.q;
    }
    if (outSlope != 0) {
        Vu0::Q(*outSlope) = slope.q;
    }
    // The axes' far ends, moved the same way, less the moved point.
    if (axes != 0 && outAxes != 0) {
        for (s32 k = 0; k < 3; k++) {
            Vec4 axisEnd;
            Vu0::Set(axisEnd, Vu0::Add(Vu0::Q(*point), Vu0::Q(axes[k])));
            ComputeOscillatorDisplacement(self, minWavelength, &axisEnd, 0, &axisEnd, 0, 0);
            Vu0::Q(outAxes[k]) = Vu0::Sub(Vu0::Q(axisEnd), moved.q);
        }
    }
}

// The farthest the oscillator's waves can move a point, per axis: the sum of each wave's
// amplitude, sqrt(cosine^2 + sine^2); a wobble adds no fixed bound.
void ComputeOscillatorMaxDisplacement(Oscillator* self, Vec4* out)
{
    Vec4 sum;
    Vec4 amplitude;
    sum = g_zeroVector;
    for (s32 i = 0; i < self->entryCount; i++) {
        OscillatorSweepEntry* wave = (OscillatorSweepEntry*)self->entries + i;
        switch (wave->kind) {
        case OSC_ENTRY_KIND_WAVE: {
            f32* axisAmplitude = &amplitude.x;
            f32* cosine = &wave->cosineA.x;
            f32* sine = &wave->sineA.x;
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

// The integer hash's multipliers and offset, and 1 / 2^31, which takes its 31 bits to [0, 1).
#define NOISE_HASH_SQUARE_FACTOR 0x3D73
#define NOISE_HASH_LINEAR_FACTOR 0xC0AE5
#define NOISE_HASH_OFFSET 0x5208DD0D
#define NOISE_HASH_TO_UNIT 4.656612873077393e-10f

// A pseudo-random float in [0, 1) from an integer, by a fixed integer hash.
f32 HashToUnitFloat(s32 seed)
{
    s32 n = seed;
    n ^= n << 13;
    n = n * (n * n * NOISE_HASH_SQUARE_FACTOR + NOISE_HASH_LINEAR_FACTOR) + NOISE_HASH_OFFSET & 0x7FFFFFFF;
    return (f32)n * NOISE_HASH_TO_UNIT;
}

// Smooth noise of the game time: hashes the integers on each side of t = 2 * frequency * time +
// offset and blends them with a smoothstep. damping (0 to 1) scales the swing, pulling the odd
// integers' values toward 0 and the even ones' toward 1.
f32 SampleSmoothNoise(f32 frequency, f32 offset, f32 damping)
{
    f32 t = (frequency + frequency) * g_gameTime + offset;
    s32 below = (s32)t;
    f32 low = HashToUnitFloat(below);
    f32 high = HashToUnitFloat(below + 1);
    if (below & 1) {
        low = low * damping;
        high = damping * (high - 1.0f) + 1.0f;
    } else {
        high = high * damping;
        low = damping * (low - 1.0f) + 1.0f;
    }
    f32 fraction = t - (f32)below;
    fraction = (fraction * fraction) * (3.0f - (fraction + fraction));
    return low + fraction * (high - low);
}

// Bends a 0..1 value by a bias curve: value / (1 + (1/bias - 2) * (1 - value)), which maps 0 to 0,
// 1 to 1 and 0.5 to bias.
f32 ApplyBiasCurve(f32 value, f32 bias)
{
    return value / (1.0f + (1.0f / bias - 2.0f) * (1.0f - value));
}

// A noise blend's value now: the weighted mean of its octaves' smooth noise, bent by its bias
// curve and mapped into lo..hi.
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

// An entry of the oscillator (0xD0 bytes at +0x50): a wave writes two rows of its frames A and
// B, the offset and the rate of change at its phase; a wobble writes its frame A's matrix (less
// the identity), a turn by one noisy angle about an axis tilted by another.
struct OscillatorEntry {
    s32 kind;               // 0x00: OscillatorEntryKind
    s32 frame;              // 0x04: the frames it writes (Oscillator's framesA and framesB)
    u8 pad08[0x10 - 0x08];
    Vec4 turnAxis;          // 0x10: wobble: the axis it turns about, before the tilt
    union {
        Vec4 cosineA;       // 0x20: wave: the cosine term's vector of the frames A rows
        Vec4 tiltAxis;      // 0x20: wobble: the axis the tilt turns turnAxis about
    };
    union {
        Vec4 cosineB;       // 0x30: wave: the cosine term's vector of the frames B rows
        Vec4 angleNoise;    // 0x30: wobble: a NoiseBlend, the turn's angle
    };
    Vec4 sineA;             // 0x40: wave: the sine term's vector of the frames A rows
    Vec4 sineB;             // 0x50: wave: the sine term's vector of the frames B rows
    s32 row;                // 0x60: wave: the first of the two rows it writes
    f32 waveNumber;         // 0x64: wave: the reciprocal of its wavelength
    f32 frequency;          // 0x68: how fast the phase advances with the game clock
    f32 phaseOffset;        // 0x6C: the phase added to the clock term
    u8 pad70[0x80 - 0x70];
    u8 tiltNoise[0xD0 - 0x80]; // 0x80: wobble: a NoiseBlend, the tilt's angle
};

// Brings the oscillator's frames up to the game time (once per clock time; the parts that ride it
// draw from the frames): a wave writes two rows of each of its frames, its offset and its rate of
// change at its phase; a wobble writes its frame's turn matrix less the identity. Rebuilds the
// per-vertex tables first when an entry changed.
void EvaluateOscillator(Oscillator* self)
{
    if (g_gameClock.time == self->lastTime) {
        return;
    }
    if (self->framesDirty != 0) {
        RefreshOscillatorFrames(self);
    }
    for (s32 i = 0; i < self->entryCount; i++) {
        OscillatorEntry* entry = (OscillatorEntry*)self->entries + i;
        OscillatorFrame* frameA = &self->framesA[entry->frame];
        OscillatorFrame* frameB = &self->framesB[entry->frame];
        switch (entry->kind) {
        // A wave: its offset (cos * cosine + sin * sine) and its rate of change (-sin * cosine +
        // cos * sine) at the phase, into two rows of each frame (only x and y in frames B). The
        // rows' components are stored one by one: a helper taking the row, or a loop over the
        // axes, keeps the vector in memory and lengthens the code.
        case OSC_ENTRY_KIND_WAVE: {
            f32 phase = g_gameClock.time * entry->frequency + entry->phaseOffset;
            f32 sn, cs;
            ComputeSinCos(phase * OSC_TWO_PI, &sn, &cs);
            u128 cosine = Vu0::FromFloatAt(cs);
            Vec4 rowA;
            Vec4 rowB;
            s32 row = entry->row;
            Vu0::Set(rowA, Vu0::MulXSum(Vu0::Vec::Of(entry->cosineA), WeightOf(cosine), Vu0::Vec::Of(entry->sineA), Vu0::Vec::Scalar(sn)).q);
            frameA->r[row].x = rowA.x;
            frameA->r[row].y = rowA.y;
            frameA->r[row].z = rowA.z;
            Vu0::Set(rowA, Vu0::MulXSum(Vu0::Vec::Of(entry->cosineA), Vu0::Vec::FromFloat(-sn), Vu0::Vec::Of(entry->sineA), WeightOf(cosine)).q);
            frameA->r[row + 1].x = rowA.x;
            frameA->r[row + 1].y = rowA.y;
            frameA->r[row + 1].z = rowA.z;
            Vu0::Set(rowB, Vu0::MulXSum(Vu0::Vec::Of(entry->cosineB), WeightOf(cosine), Vu0::Vec::Of(entry->sineB), Vu0::Vec::Scalar(sn)).q);
            frameB->r[row].x = rowB.x;
            frameB->r[row].y = rowB.y;
            // The last term's two vectors taken into locals before the call: written inline as
            // the other three (or with only the cosine vector in a local), the loads are ordered
            // otherwise.
            Vu0::Vec cosineB = Vu0::Vec::Of(entry->cosineB);
            Vu0::Vec cosineWeight = WeightOf(cosine);
            Vu0::Set(rowB, Vu0::MulXSum(cosineB, Vu0::Vec::FromFloat(-sn), Vu0::Vec::Of(entry->sineB), cosineWeight).q);
            frameB->r[row + 1].x = rowB.x;
            frameB->r[row + 1].y = rowB.y;
            break;
        }
        // A wobble: a turn by a noisy angle about a noisily tilted axis.
        case OSC_ENTRY_KIND_WOBBLE: {
            f32 angle = EvaluateNoiseBlend((NoiseBlend*)&entry->angleNoise);
            Mat3 turn;
            Mat3 tilt;
            Vec4 axis;
            f32 tiltAngle = EvaluateNoiseBlend((NoiseBlend*)entry->tiltNoise);
            BuildAxisAngleMatrix(&entry->tiltAxis, tiltAngle, &tilt);
            Vu0::Set(axis, Vu0::Rotate(tilt, Vu0::Vec::Of(entry->turnAxis)).q);
            BuildAxisAngleMatrix(&axis, angle, &turn);
            frameA->r[0].x = turn.r[0].x - 1.0f;
            frameA->r[0].y = turn.r[0].y;
            frameA->r[0].z = turn.r[0].z;
            frameA->r[1].x = turn.r[1].x;
            frameA->r[1].y = turn.r[1].y - 1.0f;
            frameA->r[1].z = turn.r[1].z;
            frameA->r[2].x = turn.r[2].x;
            frameA->r[2].y = turn.r[2].y;
            frameA->r[2].z = turn.r[2].z - 1.0f;
            break;
        }
        }
    }
    self->lastTime = g_gameClock.time;
}

// Adds a wave entry along the X axis (a script call) and makes it current. Two wave entries share
// a frame: the first takes a new frame id and rows 0 and 1, the second the same id and rows 2 and
// 3.
void AddOscillatorXEntry(Oscillator* self)
{
    s32 index = self->entryCount;
    OscillatorAxisEntry* entry;

    self->entryCount = index + 1;
    self->currentEntry = self->currentEntry + 1;
    entry = (OscillatorAxisEntry*)((OscillatorEntry*)self->entries + index);
    entry->kind = OSC_ENTRY_KIND_WAVE;
    entry->waveAxis = *(Quad16*)&g_unitXVector;
    if (self->pendingId >= 0) {
        entry->frame = self->pendingId;
        self->pendingId = -1;
        entry->row = 2;
    } else {
        s32 id = self->nextId;
        entry->frame = id;
        id++;
        self->nextId = id;
        self->pendingId = entry->frame;
        entry->row = 0;
    }
}

// Adds a wobble entry (a script call), turning about Y with its tilt about Z and both noise
// blends straight (bias 0.5), and makes it current; it takes a frame id of its own.
void AddOscillatorYZEntry(Oscillator* self)
{
    // Both counts read into locals first and stepped there: the plain self->entryCount++ and
    // self->currentEntry++ (or the stores of index + 1 and current + 1) order the code otherwise.
    s32 current = self->currentEntry;
    s32 index = self->entryCount;
    OscillatorPlaneEntry* entry = (OscillatorPlaneEntry*)((OscillatorEntry*)self->entries + index);
    current = current + 1;
    index = index + 1;
    self->entryCount = index;
    self->currentEntry = current;
    entry->kind = OSC_ENTRY_KIND_WOBBLE;
    entry->turnAxis = *(Quad16*)&g_unitYVector;
    entry->tiltAxis = *(Quad16*)&g_unitZVector;
    entry->angleNoiseBias = 0.5f;
    entry->tiltNoiseBias = 0.5f;
    self->nextId = self->nextId + 1;
}

// The oscillator's current entry (0 when it has none). forWrite 1 means the caller will change
// it, so the per-vertex tables are rebuilt at the next evaluation.
void* GetOscillatorCurrentEntry(Oscillator* self, s32 forWrite, s32 unused)
{
    if (self->entryCount == 0) {
        return 0;
    }
    if (forWrite == 1) {
        self->framesDirty = forWrite;
    }
    return (OscillatorEntry*)self->entries + self->currentEntry;
}

// The current entry, for the period's property functions.
void* GetOscillatorEntryForPeriod(Oscillator* self, s32 forWrite)
{
    return GetOscillatorCurrentEntry(self, forWrite, 0);
}

// The current entry, for the noise blends' octave functions.
void* GetOscillatorEntryForVectors(void* self, s32 forWrite)
{
    return GetOscillatorCurrentEntry((Oscillator*)self, forWrite, 1);
}

// The setter of the current entry's period property: its wave number is the reciprocal of the
// wavelength (0 for 0).
void SetOscillatorEntryPeriod(void* self, f32 wavelength)
{
    OscillatorEntryScale* entry = (OscillatorEntryScale*)GetOscillatorEntryForPeriod((Oscillator*)self, 1);
    if (wavelength == 0.0f) entry->waveNumber = 0.0f;
    else entry->waveNumber = 1.0f / wavelength;
}

// The getter of the current entry's period property: the reciprocal of its wave number (0 for 0).
void GetOscillatorEntryPeriod(void* self, f32* out)
{
    OscillatorEntryScale* entry = (OscillatorEntryScale*)GetOscillatorEntryForPeriod((Oscillator*)self, 1);
    f32 waveNumber = entry->waveNumber;
    if (waveNumber == 0.0f) *out = 0.0f;
    else *out = 1.0f / waveNumber;
}

// Appends the octave (weight, frequency, offset, damping) to a noise blend's octaves, of which
// there are at most four.
void AppendVector4ToBuffer(VectorList4* blend, f32 weight, f32 frequency, f32 offset, f32 damping)
{
    u32 count = blend->count;
    if (count < VECTOR_LIST_CAPACITY) {
        VectorListItem* octave = &blend->items[count];
        blend->count = count + 1;
        octave->x = weight;
        octave->y = frequency;
        octave->z = offset;
        octave->w = damping;
    }
}

// A wobble entry's two noise blends as the octave functions see them (OscillatorEntry).
struct OscillatorListEntry {
    u8 pad00[0x30];
    VectorList4 listA;      // 0x30: the turn angle's blend (OscillatorEntry::angleNoise)
    VectorList4 listB;      // 0x80: the tilt angle's blend (OscillatorEntry::tiltNoise)
};

// Adds an octave to the current wobble entry's turn-angle noise (a script call).
void AddOscillatorEntryVectorA(void* self, f32 weight, f32 frequency, f32 offset, f32 damping)
{
    OscillatorListEntry* entry = (OscillatorListEntry*)GetOscillatorEntryForVectors(self, 1);
    AppendVector4ToBuffer(&entry->listA, weight, frequency, offset, damping);
}

// Adds an octave to the current wobble entry's tilt-angle noise (a script call).
void AddOscillatorEntryVectorB(void* self, f32 weight, f32 frequency, f32 offset, f32 damping)
{
    OscillatorListEntry* entry = (OscillatorListEntry*)GetOscillatorEntryForVectors(self, 1);
    AppendVector4ToBuffer(&entry->listB, weight, frequency, offset, damping);
}

// Initialiser of the transform object (class 0x73 slot 0): the identity rotation.
void InitTransformObject(TransformObject* self)
{
    InitObject(self);
    Mat3* rotation = &self->rot;
    *rotation = *(Mat3*)&g_identityMatrix;
}

// Reads a transform object from the level data (slot 10): a rotation, a position, then the
// property records.
void ReadTransformObject(TransformObject* self, void* stream)
{
    ReadBufferedRotation3((BufferedStream*)stream, &self->rot);
    ReadBufferedVector3((BufferedStream*)stream, &self->pos);
    ReadPropertyRecords(self, stream);
}

// Moves the object under another parent, converting its position and rotation from the old
// parent's frame to the new one's so that it stays where it is.
void ReparentObjectKeepingTransform(TransformObject* self, BaseObject* newParent)
{
    TransformPointBetweenFrames((PlacedObject*)self->parent, (PlacedObject*)newParent, &self->pos, &self->pos);
    TransformRotationBetweenFrames((PlacedObject*)self->parent, (PlacedObject*)newParent, &self->rot, &self->rot);
    ReparentObject(self, newParent);
}

// Converts the object's position and rotation from frame's coordinates to the world's (in
// place).
void TransformObjectIntoFrame(TransformObject* self, BaseObject* frame)
{
    TransformPointBetweenFrames((PlacedObject*)frame, 0, &self->pos, &self->pos);
    TransformRotationBetweenFrames((PlacedObject*)frame, 0, &self->rot, &self->rot);
}

// A world point in the object's own frame: into its parent's frame, less the position, through
// the transpose of the rotation.
void ConvertPointIntoObjectFrame(TransformObject* self, Vec4* point, Vec4* out)
{
    Vec4 inParent;
    TransformPointBetweenFrames(0, (PlacedObject*)self->parent, point, &inParent);
    Vu0::Q(inParent) = Vu0::Sub(Vu0::Q(inParent), Vu0::Q(self->pos));
    Vu0::Q(*out) = Vu0::RotateTransposed(self->rot, Vu0::Q(inParent));
}

// The transform object's position in world coordinates.
void GetObjectWorldPosition(BaseObject* self, Vec4* out)
{
    TransformPointBetweenFrames((PlacedObject*)self->parent, 0, (Vec4*)&((TransformObject*)self)->pos, out);
}

// The transform object's rotation in world coordinates.
void GetObjectWorldRotation(BaseObject* self, Mat3* out)
{
    TransformRotationBetweenFrames((PlacedObject*)self->parent, 0, (Mat3*)&((TransformObject*)self)->rot, out);
}

// The arrival point where a level loaded by a screen fade puts the player (its arrival keys):
// the object with the id under the object with the scope id; otherwise, among the level's
// arrival points, the one with the id, else one meant for a fade from the map while such a fade
// runs, else a fallback one.
TransformSet* FindArrivalPoint(s32 id, s32 scopeId)
{
    TransformSet* found = 0;
    TransformSet* points[GATHER_CAPACITY];
    TransformSet* mapArrival;
    TransformSet* fallback;
    s32 count;
    s32 i;

    if (id != -1) {
        BaseObject* scope = FindFirstObjectById(g_currentWorld, OBJECT_SEARCH_GROUP | OBJECT_SEARCH_UNATTACHED, scopeId, 0);
        found = (TransformSet*)FindFirstObjectById(g_currentWorld, OBJECT_SEARCH_GROUP | OBJECT_SEARCH_UNATTACHED, id, scope);
    }
    if (found == 0) {
        fallback = 0;
        mapArrival = 0;
        count = GatherObjectsById(g_currentWorld, OBJECT_SEARCH_WORLD | OBJECT_SEARCH_TRUE_COUNT, CLASS_ID_ARRIVAL_POINT, 0, 0x100, points);
        count = MinOf::Of(count, GATHER_CAPACITY);
        for (i = 0; i < count; i++) {
            TransformSet* point = points[i];
            if (id != -1 && id == point->arrivalId) {
                found = point;
                break;
            }
            if (g_screenFade.mode != SCREEN_FADE_MODE_IDLE && g_screenFade.style == SCREEN_FADE_STYLE_MAP && point->isMapArrival != 0) {
                mapArrival = point;
            }
            if (point->isFallback != 0) {
                fallback = point;
            }
        }
        if (found == 0) {
            found = mapArrival;
        }
        if (found == 0) {
            found = fallback;
        }
    }
    return found;
}

// Reads an arrival point from the level data (class 0x74 slot 10): rotation, position, its
// property records, the animations it plays (each created from a class and two ids, then loaded)
// and the ids of the objects it starts.
void LoadArrivalPoint(TransformSet* self, void* stream)
{
    ReadBufferedRotation3((BufferedStream*)stream, &self->rot);
    ReadBufferedVector3((BufferedStream*)stream, &self->pos);
    ReadPropertyRecords(self, stream);
    self->count = ReadBufferedS16((BufferedStream*)stream);
    self->objects = (BaseObject**)AllocateFrontMemory(self->count << 2);
    for (s32 i = 0; i < self->count; i++) {
        s32 classId = ReadBufferedS16((BufferedStream*)stream);
        s32 id = ReadBufferedS16((BufferedStream*)stream);
        s32 secondId = ReadBufferedS16((BufferedStream*)stream);
        BaseObject* object = (BaseObject*)CreateTypedRecord(classId, self->world, 0, id, secondId);
        self->objects[i] = object;
        object->desc->load(object, stream);
    }
    SkipBufferedBlock((BufferedStream*)stream);
    self->idCount = ReadBufferedS16((BufferedStream*)stream);
    self->ids = (s32*)AllocateFrontMemory(self->idCount << 2);
    for (s32 i = 0; i < self->idCount; i++) {
        self->ids[i] = ReadBufferedS16((BufferedStream*)stream);
    }
}

// Copies an arrival point (slot 9): the object's data, then a copy of its own of each object it
// holds.
void CopyArrivalPoint(TransformSet* self, TransformSet* source)
{
    CopyObjectData(self, source);
    self->objects = (BaseObject**)AllocateFrontMemory(self->count << 2);
    for (s32 i = 0; i < self->count; i++) {
        self->objects[i] = CreateObjectCopy(source->objects[i], self->world, 0);
    }
}

// Starts an arrival point (slot 16): the object itself, then each object it holds, under the
// point's parent.
void StartArrivalPoint(TransformSet* self)
{
    StartObject(self);
    for (s32 i = 0; i < self->count; i++) {
        BaseObject* object = self->objects[i];
        object->desc->reparent(object, self->parent);
        ResolveAndStartObject(object);
    }
}

// The player as PlaceAtArrivalPoint hands it the arrival point's pose (class 0x16's slots 34 to
// 37 take a rotation, a velocity, a position and a spin).
struct ArrivingObject {
    struct Vt {
        u8 pad0[0x88];
        void (*setRotation)(ArrivingObject* self, void* rotation); // 0x88
        u8 pad8C[4];
        void (*setVelocity)(ArrivingObject* self, void* velocity); // 0x90
        void (*setSpin)(ArrivingObject* self, void* spin);         // 0x94
    };
    const Vt* vt;
    u8 pad04[0x538 - 4];
    u64 colliderFlags;      // 0x538: Collider::colliderFlags
};
// An object an arrival point starts (slot 7).
struct ArrivalWatcher {
    struct Vt { u8 pad0[0x1C]; void (*start)(ArrivalWatcher* self); };
    const Vt* vt;
};

// How far behind the arrival point the camera stands when there is no player.
#define ARRIVAL_CAMERA_DISTANCE 300.0f

// Puts the player at an arrival point (a level's start, a fade's arrival, a script's move): sets
// him down at the point, turned as it is, with its velocity and no spin; plays its animations,
// sets its walker targets and starts the objects it names; sends every sub-group not finished
// back to its first state; snaps the camera behind him (to the point's heading when it has one)
// and sends the point's activated event. Without a player only the camera goes there.
void PlaceAtArrivalPoint(TransformSet* self)
{
    Vec4 pos;
    Mat3 rot;
    Vec4 cameraPos;
    Vec4 distance;
    ObjectSubGroup* subGroups[GATHER_CAPACITY];
    f32 heading;
    ArrivingObject* player = (ArrivingObject*)GetCurrentSwitchedCollider();
    GetObjectWorldPosition(self, &pos);
    GetObjectWorldRotation(self, &rot);
    // No player: only the camera goes there, behind the point and looking along it.
    if (player == 0) {
        Vu0::Q(distance) = Vu0::FromFloat(-ARRIVAL_CAMERA_DISTANCE);
        Vu0::Q(cameraPos) = Vu0::MulAddX(Vu0::Q(pos), Vu0::Q(rot.r[0]), Vu0::Q(distance));
        PlaceCameraLookingAt(g_camera, &cameraPos, &pos);
        RequestCameraSnap(g_camera, 0);
        return;
    }
    // Set the player down and wake what the point starts.
    player->vt->setRotation(player, &rot);
    PlaceColliderClearOfContacts((Collider*)player, &pos, (Vec4*)&g_unitZVector);
    player->vt->setVelocity(player, &self->arrivalVelocity);
    player->vt->setSpin(player, (void*)&g_zeroVector);
    ActivateSwitchedCollider(player);
    for (s32 i = 0; i < self->count; i++) {
        CreateAnimationPlayerWithoutPresetTargets((Animation*)self->objects[i], 0, 0.0f, 1.0f, 0, 0);
    }
    SetGatheredWalkerTargets(self->world, self->keyedCount, (ZoneTargetEntry*)self->keyed, self, 1);
    for (s32 i = 0; i < self->idCount; i++) {
        ArrivalWatcher* watcher = (ArrivalWatcher*)FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST | OBJECT_SEARCH_UNATTACHED, self->ids[i], self);
        if (watcher != 0) {
            watcher->vt->start(watcher);
        }
    }
    // Every sub-group not finished goes back to its first state.
    s32 n = GatherObjectsById(self->world, OBJECT_SEARCH_WORLD | OBJECT_SEARCH_TRUE_COUNT, CLASS_ID_OBJECT_SUB_GROUP, 0, GATHER_CAPACITY, subGroups);
    n = MinOf::Of(n, GATHER_CAPACITY);
    for (n = n - 1; n >= 0; n--) {
        if (subGroups[n]->state != OBJECT_SUB_GROUP_STATE_FINISHED) {
            SetObjectSubGroupState(subGroups[n], OBJECT_SUB_GROUP_STATE_STARTED_INSIDE);
        }
    }
    // The camera snaps behind the player, to the point's heading when it has one.
    if (player->colliderFlags & COLLIDER_FLAG_ACTIVE_SWITCHED) {
        if (self->hasHeading != 0) {
            heading = WrapAngle(ArctangentOfRatio(rot.r[0].y, rot.r[0].x) + self->headingOffset);
            RequestCameraSnap(g_camera, &heading);
        } else {
            RequestCameraSnap(g_camera, 0);
        }
    }
    TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, 0);
}

// Adds or updates one of the arrival point's four keyed values (UpsertKeyedEntry).
s32 SetTransformObjectKeyedValue(TransformObject* self, s32 isOn, s32 id, s32 key, s32 state) { return UpsertKeyedEntry((ZoneTargetEntry*)((TransformSet*)self)->keyed, 4, &((TransformSet*)self)->keyedCount, isOn, id, key, state); }

// Stores a value and marks it as set (state 1).
void StoreValueAndMarkSet(TimedValue* self, f32 value) { self->value = value; self->state = 1; }

// Puts the player at the arrival point (id, scope id) if there is one; otherwise, when no
// switched collider is in play, activates the current one where it is.
void FindOrActivateSwitchedCollider(World* world, s32 id, s32 scopeId)
{
    void* found = FindArrivalPoint(id, scopeId);
    if (found != 0) {
        PlaceAtArrivalPoint((TransformSet*)found);
    } else if (GetActiveSwitchedCollider() == 0) {
        found = GetCurrentSwitchedCollider();
        if (found != 0) {
            ActivateSwitchedCollider(found);
        }
    }
}

// The first exit (object sub-group) marked as the level's active one, or null.
ObjectSubGroup* FindActiveObjectSubGroup(void)
{
    void* found[GATHER_CAPACITY];
    ObjectSubGroup* active = 0;
    s32 count = GatherObjectsById(g_currentWorld, OBJECT_SEARCH_WORLD | OBJECT_SEARCH_TRUE_COUNT, CLASS_ID_OBJECT_SUB_GROUP, 0, 0x100, found);
    count = MinOf::Of(count, GATHER_CAPACITY);
    for (s32 i = 0; i < count; i++) {
        ObjectSubGroup* group = (ObjectSubGroup*)found[i];
        if (group->selected != 0) {
            active = group;
            break;
        }
    }
    return active;
}

// The last episode, the episode's levels BeginLevelExit tells apart, and the arrival point in
// the hub that its intro level leads to [inference: level 0 is an episode's intro, level 1 its
// hub, as pause_menu.cpp's Exit Level choice reads them].
#define EPISODE_LAST 5
#define LEVEL_INDEX_INTRO 0
#define LEVEL_INDEX_HUB 1
#define LEVEL_KEY(episode, level) (((episode) << 8) | (level))
#define HUB_ARRIVAL_FROM_INTRO 0x1BD

// Leaves the level (the pause menu's Exit Level, a script): the last episode, and an intro
// level while its hub is not visited yet, lead back to the hideout; an intro level otherwise
// leads to the hub; elsewhere the player leaves through the active exit (without its animations
// when skipAnimations is set), or the level reloads. The fade is in fadeStyle.
void BeginLevelExit(s32 skipAnimations, s32 fadeStyle)
{
    GameProgress* progress = g_saveData;
    if (progress->episodeIndex == EPISODE_LAST
        || (progress->levelIndex == LEVEL_INDEX_INTRO && (g_currentEpisode->levels[LEVEL_INDEX_HUB].flags & LEVEL_FLAG_VISITED) == 0)) {
        StartLevelFade((IdentityKey*)g_hideoutLevelKey, -1, fadeStyle);
    } else if (progress->levelIndex == LEVEL_INDEX_INTRO) {
        IdentityKey* hubKey = (IdentityKey*)LookupLevelInfo(LEVEL_KEY(progress->episodeIndex, LEVEL_INDEX_HUB));
        StartLevelFade(hubKey, HUB_ARRIVAL_FROM_INTRO, fadeStyle);
    } else {
        ObjectSubGroup* activeExit = FindActiveObjectSubGroup();
        if (activeExit != 0) {
            if (skipAnimations != 0) {
                activeExit->count = 0;
            }
            StartObjectSubGroupFinish(activeExit);
        } else {
            FadeRequest reload;
            reload.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
            reload.key = &g_loadedLevelKey;
            reload.arrivalKeyA = -1;
            reload.arrivalKeyB = -1;
            reload.flags = 0;
            StartScreenFade(&g_screenFade, &reload, fadeStyle);
        }
    }
}

// Reads an exit (object sub-group, class 0x7D slot 10) from the level data: the level entry it
// leads to and its alternative, rotation and position, its zone's mesh tables and its property
// records, then creates and loads each of its animations, outside any parent until it plays.
void LoadObjectSubGroup(ObjectSubGroup* self, void* stream)
{
    ReadOptionalBufferedBlock((BufferedStream*)stream, (u8**)&self->levelEntry);
    ReadOptionalBufferedBlock((BufferedStream*)stream, (u8**)&self->flaggedFadeText);
    ReadBufferedRotation3((BufferedStream*)stream, &self->rot);
    ReadBufferedVector3((BufferedStream*)stream, &self->pos);
    void (*recomputeFrame)(BaseObject* self) = self->desc->recomputeFrame;
    if (recomputeFrame != 0) {
        recomputeFrame(self);
    }
    self->state = OBJECT_SUB_GROUP_STATE_STARTED_INSIDE;
    ReadMeshTables(stream, &self->meshPointCount, &self->meshPoints, &self->meshLinkCount, &self->faceTree);
    ReadPropertyRecords(self, stream);
    s32 count = ReadBufferedS16((BufferedStream*)stream);
    self->count = count;
    self->items = (BaseObject**)AllocateFrontMemory(count * 4);
    for (s32 i = 0; i < self->count; i++) {
        s32 classId = ReadBufferedS16((BufferedStream*)stream);
        s32 id = ReadBufferedS16((BufferedStream*)stream);
        s32 secondId = ReadBufferedS16((BufferedStream*)stream);
        BaseObject* item = (BaseObject*)CreateTypedRecord(classId, self->world, self->parent, id, secondId);
        self->items[i] = item;
        item->desc->load(item, stream);
        item->desc->removeFromParent(item);
    }
}

// Starts an exit (slot 16): each of its animations (their post-load and start slots); an exit
// that needs the level's treasure key takes its whole tree out of play while the key is not found.
void StartObjectSubGroup(ObjectSubGroup* self)
{
    StartPlacedObject(self);
    for (s32 i = 0; i < self->count; i++) {
        BaseObject* item = self->items[i];
        const BaseObjectDescriptor* desc = item->desc;
        if (desc->postLoad != 0) {
            desc->postLoad(item);
        }
        // The item read again after its post-load (which retail's code allows to change it).
        BaseObject* started = self->items[i];
        started->desc->start(started);
    }
    if (self->requiresKey != 0) {
        if ((g_currentLevel->flags & LEVEL_FLAG_KEY) == 0) {
            BaseObject* root = self;
            while (root->parent != 0) {
                root = root->parent;
            }
            root->desc->removeFromParent(root);
        }
    }
}

// The two flag bits at 40 of a placed object, which leaving sets to 1 (as a cone volume's mode 0
// does, base_object.cpp; what they select is not known).
#define PLACED_FLAGS_BITS_40_MASK (3ULL << 40)
#define PLACED_FLAGS_BITS_40_ONE (1ULL << 40)

// Moves the exit to a new state and stamps the time: leaving the announcement for anything but
// leaving hides the caption; leaving sets the flag bits at 40 and takes the pad's select flag.
void SetObjectSubGroupState(ObjectSubGroup* self, s32 state)
{
    if (state != self->state) {
        if (self->state == OBJECT_SUB_GROUP_STATE_ANNOUNCING && state != OBJECT_SUB_GROUP_STATE_LEAVING)
            g_copiedTextCaption.vt->hide(&g_copiedTextCaption);
        if (state == OBJECT_SUB_GROUP_STATE_LEAVING) {
            self->flags = (self->flags & ~PLACED_FLAGS_BITS_40_MASK) | PLACED_FLAGS_BITS_40_ONE;
            AcquirePadSelectFlag(self->world);
            self->state = state;
        } else {
            self->state = state;
        }
        self->stateStartTime = g_gameTime;
    }
}

// The player reaches an exit: a running Master Thief Sprint ends there when it is the sprint's
// finish (an exit that finishes it, needs the key, or leads from the intro level to the hub);
// otherwise a sprint under way is lost, and the exit either leaves the level at once or plays
// its animations and times the fade (the leaving state). Sends the exit's activated event.
void StartObjectSubGroupFinish(ObjectSubGroup* self)
{
    BaseObject* player = (BaseObject*)GetActiveSwitchedCollider();
    s32 fadeByEvent = 0;
    if (g_timerCaption.state == SPRINT_CAPTION_STATE_RUNNING
        && (self->finishesTimedRun != 0 || self->requiresKey != 0
            || (g_saveData->levelIndex == LEVEL_INDEX_INTRO && (u8)GetLevelIdByKey(self->levelEntry) == LEVEL_INDEX_HUB))) {
        FinishBestTimeRun(&g_timerCaption);
        SetObjectSubGroupState(self, OBJECT_SUB_GROUP_STATE_FINISHED);
    } else {
        if (g_timerCaption.state >= SPRINT_CAPTION_STATE_RUNNING) {
            SetBestTimeState(&g_timerCaption, SPRINT_CAPTION_STATE_LEFT_LEVEL);
        }
        // An exit that leaves the level at once.
        if (self->exitsLevel != 0) {
            BeginLevelExit(1, self->exitFadeStyle);
            SetObjectSubGroupState(self, OBJECT_SUB_GROUP_STATE_STARTED_INSIDE);
            return;
        }
        // Otherwise play the exit's animations (the camera stops following anyone but the
        // player); without an animation that starts the fade with an event, it starts after the
        // delay, or after the first animation.
        if (player == 0 || IsObjectOfKind(player, CLASS_ID_PLAYER) == 0) {
            RemoveCameraControllers(g_camera, CAMERA_MATCH_CONTROLLER, 0, &g_camera->targetController, 0, 0);
        }
        SetObjectSubGroupState(self, OBJECT_SUB_GROUP_STATE_LEAVING);
        for (s32 i = 0; i < self->count; i++) {
            Animation* animation = (Animation*)self->items[i];
            CreateAnimationPlayerWithoutPresetTargets(animation, 0, 0.0f, 1.0f, 0, 0);
            s32 next = 0;
            if (fadeByEvent != 0 || HasAnimationEventKind19(animation) != 0) {
                next = 1;
            }
            fadeByEvent = next;
        }
        if (fadeByEvent == 0) {
            if (self->fadeDelay > 0.0f) {
                self->fadeTime = g_gameTime + self->fadeDelay;
            } else if (self->count > 0) {
                self->fadeTime = g_gameTime + ((Animation*)self->items[0])->length;
            } else {
                self->fadeTime = g_gameTime;
            }
        }
    }
    TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, 0);
}

// Starts the exit's fade to the level it leads to: with its level's treasure key found (the
// destination's or the current level's, by flagSource), to the alternative entry and arrival.
void StartObjectSubGroupFade(ObjectSubGroup* self)
{
    FadeRequest request;
    s32 keyFound = 0;
    request.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
    switch (self->flagSource) {
    case 0:
        keyFound = (GetLevelRecordFlags(GetLevelIdByKey(self->levelEntry)) & LEVEL_FLAG_KEY) != 0;
        break;
    case 1:
        keyFound = (g_currentLevel->flags & LEVEL_FLAG_KEY) != 0;
        break;
    }
    if (keyFound) {
        request.text = (u8*)self->flaggedFadeText;
        request.arrivalKeyA = self->flaggedFadeValue;
    } else {
        request.text = (u8*)self->levelEntry;
        request.arrivalKeyA = self->defaultFadeValue;
    }
    request.arrivalKeyB = -1;
    request.flags = 0;
    StartScreenFade(&g_screenFade, &request, self->exitFadeStyle);
}

// The zone around an exit where the player counts as near: within this distance across and this
// height above or below; and the radius of the exit seen by the camera to announce it.
#define EXIT_NEAR_DISTANCE 1000.0f
#define EXIT_NEAR_HEIGHT 300.0f
#define EXIT_VIEW_RADIUS 100.0f
// PlaneSigns' result when the sphere is inside all four planes of the view (camera.cpp's).
#define CAMERA_ALL_PLANES_INSIDE 0xF0

// Per-frame update of an exit (slot 17): a leaving exit starts its fade when its time comes; an
// announcing one shows its destination's caption unless a text box is in the way. Then, from where
// the player stands (inside its zone, or near it), it moves through its states: out of the zone
// after starting inside, armed after a while out, announcing when near and in view, and finished
// (StartObjectSubGroupFinish) when he enters while armed or announcing.
void UpdateObjectSubGroup(ObjectSubGroup* self, f32 dt)
{
    Vec4 local;
    Vec4 radius;
    UpdatePlacedObject(self, dt);
    switch (self->state) {
    case OBJECT_SUB_GROUP_STATE_LEAVING:
        if (0.0f < self->fadeTime && self->fadeTime < g_gameClock.time) {
            StartObjectSubGroupFade(self);
            self->fadeTime = 0.0f;
        }
        return;
    // Announcing: the caption shows (while D_0026FA64, whose role is not known, is clear) unless
    // the Binocucom or a conversation's text box is up; then on as the other states.
    case OBJECT_SUB_GROUP_STATE_ANNOUNCING:
        if (D_0026FA64 == 0) {
            if (D_002701C4 != 0 || g_binocucomScreen.state == BINOCUCOM_STATE_LOOK || g_binocucomScreen.state == BINOCUCOM_STATE_CONVERSATION
                || (g_binocucomScreen.state == BINOCUCOM_STATE_FRAMED_CAPTION && g_binocucomScreen.text[0] != 0)) {
                g_copiedTextCaption.vt->hide(&g_copiedTextCaption);
            } else {
                SetScreenElementHoldTime(&g_copiedTextCaption, 0.0f);
                SetElementTextFromPackedEntry(&g_copiedTextCaption, GetLevelIdByKey(self->levelEntry));
                g_copiedTextCaption.announce = 0;
                g_copiedTextCaption.vt->show(&g_copiedTextCaption);
            }
        }
    case OBJECT_SUB_GROUP_STATE_STARTED_INSIDE:
    case OBJECT_SUB_GROUP_STATE_STEPPED_OUT:
    case OBJECT_SUB_GROUP_STATE_ARMED:
        break;
    default:
        return;
    }
    // Where the player is, in the exit's frame: inside the zone, or near it.
    Collider* player = (Collider*)GetActiveSwitchedCollider();
    if (player == 0) {
        return;
    }
    TransformPointBetweenFrames(0, self, &player->worldPos, &local);
    s32 inside = IsPointInsideFaceTree((FaceTreeNode*)self->faceTree, (FacePoint*)&local);
    s32 near = 0;
    if (inside == 0 && self->nearCheck != 0 && __builtin_fabsf(local.z) < EXIT_NEAR_HEIGHT) {
        if (Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(local), Vu0::Q(local)))) <= EXIT_NEAR_DISTANCE) {
            near = 1;
        }
    }
    switch (self->state) {
    // Armed: entering leaves; coming near with the exit in view (while D_0026F388, whose role is
    // not known, is clear) announces.
    case OBJECT_SUB_GROUP_STATE_ARMED:
        if (inside != 0) {
            StartObjectSubGroupFinish(self);
        } else if (near != 0) {
            if (D_0026F388 == 0) {
                Camera* camera = g_camera;
                u128 fromCamera = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(camera->position));
                u128 ones = Vu0::Ones();
                Vu0::Q(radius) = Vu0::FromFloat(EXIT_VIEW_RADIUS);
                if ((Vu0::PlaneSigns(Vu0::Q(camera->planes[0]), Vu0::Q(camera->planes[1]), Vu0::Q(camera->planes[2]), fromCamera, ones, Vu0::Q(radius)) ^ CAMERA_ALL_PLANES_INSIDE) == 0) {
                    SetObjectSubGroupState(self, OBJECT_SUB_GROUP_STATE_ANNOUNCING);
                }
            }
        }
        break;
    // Announcing: entering leaves; going away arms it again.
    case OBJECT_SUB_GROUP_STATE_ANNOUNCING:
        if (inside != 0) {
            StartObjectSubGroupFinish(self);
        } else if (near == 0) {
            SetObjectSubGroupState(self, OBJECT_SUB_GROUP_STATE_ARMED);
        }
        break;
    // Just stepped out: stepping back in starts over; after a while outside it arms.
    case OBJECT_SUB_GROUP_STATE_STEPPED_OUT:
        if (inside != 0) {
            SetObjectSubGroupState(self, OBJECT_SUB_GROUP_STATE_STARTED_INSIDE);
        } else if (self->nearWaitTime < g_gameClock.time - self->stateStartTime) {
            SetObjectSubGroupState(self, OBJECT_SUB_GROUP_STATE_ARMED);
        }
        break;
    // Started inside (the player arrived in the zone): wait until he steps out.
    case OBJECT_SUB_GROUP_STATE_STARTED_INSIDE:
        if (inside == 0) {
            SetObjectSubGroupState(self, OBJECT_SUB_GROUP_STATE_STEPPED_OUT);
        }
        break;
    }
}

// Initialiser of the lookup object (class 0x4E slot 0): no id yet.
void InitLookupObject(LookupObject* self) { InitPlacedObject(self); self->id = -1; }

// A class descriptor's flag: its objects are placed objects (PlacedObject).
#define CLASS_FLAG_PLACED 0x1

// Starts the lookup object (slot 16): finds the object its id names and keeps it as what the
// camera looks at: a placed object, or a point (class 0x7E).
void StartLookupObject(LookupObject* self)
{
    StartPlacedObject(self);
    if (self->id != -1) {
        BaseObject* found = FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST | OBJECT_SEARCH_UNATTACHED, self->id, self);
        if (found) {
            if (found->desc->flags & CLASS_FLAG_PLACED) {
                self->lookObject = (PlacedObject*)found;
            } else if (IsObjectOfKind(found, CLASS_ID_POINT_OBJECT)) {
                self->lookPoint = found;
            }
        }
    }
}

// The camera's stack key of a lookup object's value controller (kind 7, UpdateValueCameraController).
#define CAMERA_KEY_LOOKUP_OBJECT 7

// Lets the lookup object place the camera (a script call): pushes the camera's value controller
// for it, once.
void PushObjectCameraController(LookupObject* self) { if (!self->cameraPushed) { PushCameraController(g_camera, CAMERA_KEY_LOOKUP_OBJECT, &g_camera->valueController, 0, self); self->cameraPushed = 1; } }

// Gives the camera back: removes the controller PushObjectCameraController pushed, if it did.
void RemoveObjectCameraController(LookupObject* self) { if (self->cameraPushed) { RemoveCameraControllers(g_camera, CAMERA_MATCH_KEY | CAMERA_MATCH_CONTROLLER | CAMERA_MATCH_ARGUMENT, CAMERA_KEY_LOOKUP_OBJECT, &g_camera->valueController, 0, self); self->cameraPushed = 0; } }

// Collider::partMode values (collider.cpp's ExtractContactsByPartMode): a copy of each contact
// is handed out, or the contact itself.
#define PART_MODE_COPY 1
#define PART_MODE_MOVE 4
// The 4-bit field at bit 36 of Collider::colliderFlags, which a contact tracker sets to 2 (what
// it selects is not known).
#define COLLIDER_FLAGS_FIELD_36_MASK (0xFULL << 36)
#define COLLIDER_FLAGS_FIELD_36_TWO (2ULL << 36)

// Initialiser of the contact tracker (class 0x36 slot 0): a collider whose tracked-node record
// points back to it, handing out copies of its contacts.
void InitContactTracker(ContactTracker* self)
{
    InitCollider(self);
    InitTrackedNodes(&self->rec, self);
    self->partMode = PART_MODE_COPY;
    self->colliderFlags = (self->colliderFlags & ~COLLIDER_FLAGS_FIELD_36_MASK) | COLLIDER_FLAGS_FIELD_36_TWO;
}

// Starts the contact tracker (slot 16): fills its list of nodes (FillTrackedNodes).
void StartContactTracker(ContactTracker* self) { StartPlacedObject(self); FillTrackedNodes(&self->rec); }

// Per-frame update of a contact tracker (slot 17): holds the gatherers (class 0x41) its body
// touches with it or its children (the contact's point and normal), then sends each an event.
void CollectTouchingObjects(ContactTracker* self, f32 dt)
{
    ObjectEvent event;
    ObjectGatherer* gatherer;
    UpdateCollider(self, dt);
    self->count = 0;
    Collider* body = self->root03();
    for (ContactRow* row = body->contacts->head; row; row = row->next) {
        for (BodyContact* contact = row->head; contact; contact = contact->next) {
            s32 side = (body != contact->end[0].body);
            Collider* ownPart = contact->end[side].part;
            if (IsObjectDescendantOf(ownPart, self)) {
                ContactEnd* other = &contact->end[1 - side];
                Collider* otherPart = other->part;
                if (IsObjectOfKind(otherPart, CLASS_ID_OBJECT_GATHERER)) {
                    gatherer = (ObjectGatherer*)otherPart; AddGathererContact::Of(self, gatherer, &other->point, &contact->normal);
                }
            }
        }
    }
    FillMemory(&event, 0, sizeof(event));
    for (s32 i = 0; i < self->count; i++) {
        HeldContact* held = &self->slots[i];
        gatherer = (ObjectGatherer*)held->obj;
        event.source = self;
        event.target = gatherer;
        event.pos = gatherer->worldPos;
        event.velocity = gatherer->velocity;
        DeliverObjectEvent(&event, 0, 0);
    }
}

// Copies a contact tracker (slot 9): the collider, with the tracked-node record pointing at the
// copy.
void CopyContactTracker(ContactTracker* self, ContactTracker* source) { CopyCollider(self, source); self->rec.owner = self; }

// The contact tracker's transform (slot 36): the placed object's.
void ApplyContactTrackerTransform(ContactTracker* self, Camera* cam, ScaledTransform* xf) { ApplyPlacedObjectTransform(self, cam, xf); }

// Prepares the tracker's hit (slot 71): its tracked nodes' (PrepareTrackedNodeHit), giving 1.
int PrepareContactTrackerHit(ContactTracker* self, void* source, HitRequest* offer) { PrepareTrackedNodeHit(&self->rec, source, offer); return 1; }

// The tracker's tracked-node record.
void* GetContactTrackerRecord(void* self) { return &((ContactTracker*)self)->rec; }

// Forgets all the tracker's found nodes.
void ClearTrackedNodes(ContactTracker* self) { self->rec.found = 0; }

// The anchor mode both of an overlap tracker's anchors take (SetColliderAnchors).
#define OVERLAP_TRACKER_ANCHOR_MODE 3

// Initialiser of the overlap tracker (class 0x37 slot 0): the contact tracker's, left out of the
// world's unfiltered queries, with both anchors in mode 3.
void InitOverlapTracker(OverlapTracker* self)
{
    InitContactTracker(self);
    self->colliderFlags |= COLLIDER_FLAG_PART_UNTOUCHABLE;
    SetColliderAnchors(self, OVERLAP_TRACKER_ANCHOR_MODE, 0, OVERLAP_TRACKER_ANCHOR_MODE, 0);
}

// UpdateOverlapTracker's frame, a hit request and, over it, the scratch of the pit's tests.
struct TrackerHit {
    u8 pad00[0x30];
    u8 span[0x50];          // 0x30: a ColliderSpan's first 0x50 bytes (CollectTreeNodeSpans)
    s32 spanEntryFace;      // 0x80: the span's entry face, 0 when the edge starts inside
    s32 spanExitFace;       // 0x84: the span's exit face, 0 when the edge ends inside
    u8 pad88[0x18];
};

// Per-frame update of the overlap tracker (slot 17): hits the player (the switched collider in
// play) with its kind when he overlaps it and is not immune. A pit takes him only when he is
// falling or at rest and wholly inside it; another kind when his centre is inside, or a contact
// between the two exists (sphere and sphere, sphere and mesh, or mesh and mesh).
void UpdateOverlapTracker(OverlapTracker* self, f32 dt)
{
    TrackerHit hit;
    PooledContact* contacts;
    UpdateCollider(self, dt);
    Collider* player = (Collider*)GetActiveSwitchedCollider();
    if (player == 0) {
        return;
    }
    if (self->partMode != PART_MODE_COPY && self->partMode != PART_MODE_MOVE) {
        return;
    }
    if (((SwitchedCollider*)player)->desc05()->isImmuneToHit((SwitchedCollider*)player, self->rec.hitKind) != 0) {
        return;
    }
    // Nothing unless the two bounding spheres meet. Written with a flag set first and cleared
    // when they meet: the plain `if (reach * reach < distance squared) return;` branches the
    // other way, and the flag without its first 1 moves its constant.
    s32 apart = 1;
    f32 radius = self->sphereRadius;
    f32 reach = radius + player->sphereRadius;
    Vec4* playerPos = &player->worldPos;
    u128 ownPos = Vu0::Q(self->worldPos);
    u128 gap = Vu0::Sub(ownPos, Vu0::Q(player->worldPos));
    if (!(reach * reach < Vu0::ToFloatMoved(Vu0::Dot(gap, gap)))) {
        apart = 0;
    }
    if (apart != 0) {
        return;
    }
    contacts = 0;
    // A pit: it takes only a player falling or at rest wholly inside it (his sphere, or every
    // edge of his mesh).
    if (self->rec.hitKind == HIT_KIND_PIT) {
        if (0.0f < player->velocity.z) {
            return;
        }
        if (FindPlaneTreeNodeForPoint((Vec4*)playerPos, self->tree.nodes) == 0) {
            return;
        }
        if ((player->colliderFlags & COLLIDER_FLAG_SPHERE) != 0) {
            if (CollectMeshHits(playerPos, player->sphereRadius, (s32)self->tree.count2, (FaceRef*)self->tree.nodes, 0, &self->meshCopy, 1, (MeshHitEntry*)&hit) > 0) {
                return;
            }
        } else {
            for (s32 i = 0; i < player->meshCopy.edgeCount; i++) {
                MeshEdge* edge = (MeshEdge*)player->meshCopy.edges + i;
                Quad16* verts = (Quad16*)player->meshCopy.verts;
                if (CollectTreeNodeSpans(self->tree.nodes, (Vec4*)&verts[edge->v[0]], (Vec4*)&verts[edge->v[1]], 0, 1, (ColliderSpan*)hit.span) == 0) {
                    return;
                }
                if (hit.spanEntryFace != 0) {
                    return;
                }
                if (hit.spanExitFace != 0) {
                    return;
                }
            }
        }
    } else {
        // Anything else: a player whose centre is outside needs a real contact with it.
        s32 inside;
        if ((self->colliderFlags & COLLIDER_FLAG_SPHERE) != 0) {
            u128 fromCentre = Vu0::Sub(Vu0::Q(player->worldPos), ownPos);
            inside = 1;
            if (!(Vu0::ToFloat(Vu0::Length(fromCentre)) < radius)) {
                inside = 0;
            }
        } else {
            inside = FindPlaneTreeNodeForPoint((Vec4*)playerPos, self->tree.nodes);
        }
        if (inside == 0) {
            if ((player->colliderFlags & COLLIDER_FLAG_SPHERE) != 0) {
                if ((self->colliderFlags & COLLIDER_FLAG_SPHERE) != 0) {
                    AddSphereSphereContact(player, self, &contacts);
                } else {
                    AddMeshContacts(player, player->sphereRadius, playerPos, self, self->tree.count2, (FaceRef*)self->tree.nodes, 0, &contacts);
                }
            } else if ((self->colliderFlags & COLLIDER_FLAG_SPHERE) != 0) {
                AddMeshContacts(self, self->sphereRadius, &self->worldPos, player, player->tree.count2, (FaceRef*)player->tree.nodes, 0, &contacts);
            } else {
                FaceRef* nodes = (FaceRef*)self->tree.nodes;
                if (nodes != 0) {
                    CreateMeshPairContacts(player, self, self->tree.count2, nodes, (u8*)nodes, &contacts);
                }
            }
            if (contacts == 0) {
                return;
            }
        }
    }
    // Hit the player with the tracker's kind.
    InitHitRequest((HitRequest*)&hit, self->rec.hitKind, self);
    PrepareTrackedNodeHit(&self->rec, (void*)contacts, (HitRequest*)&hit);
    ((SwitchedCollider*)player)->desc05()->applyHit((SwitchedCollider*)player, &hit);
    FreePooledContactChain((World*)self->world, (BodyContact*)contacts);
}

// Sets up a tracker's record: its owner, a knockback hit kind and f08 = 150.
void InitTrackedNodes(ContactTrackerRecord* record, ContactTracker* owner) { record->owner = owner; record->hitKind = HIT_KIND_KNOCKBACK; record->f08 = 150.0f; }

// Fills the tracker's node list when it starts: its owner's children that are points or path
// curves, then the objects its ids name (AddTrackedNode takes those of the accepted classes).
void FillTrackedNodes(ContactTrackerRecord* self)
{
    ListFrame walk;
    BaseObject* node;
    s32 i;

    BeginListWalk::Of(&walk, &self->owner->children);
    while ((node = NextListed::Of(&walk)) != 0) {
        s32 classId = node->desc->id;
        if (classId == CLASS_ID_POINT_OBJECT || classId == CLASS_ID_PATH_CURVE) {
            if (self->found < TRACKER_CAPACITY) {
                self->nodes[self->found++] = node;
            }
        }
    }
    for (i = 0; i < self->count; i++) {
        node = FindFirstObjectById(self->owner->world, OBJECT_SEARCH_NEAREST | OBJECT_SEARCH_UNATTACHED, self->keys[i], self->owner);
        if (node != 0) {
            AddTrackedNode(self, node);
        }
    }
    g_activeListFrames = walk.prev;
}

// The callback of a hit a tracker or a water body prepared (PrepareTrackedNodeHit): puts the player
// back at the best of the record's nodes. A record that drops the player sets him down at the
// end of the arc to it (ComputeTargetArc) with no velocity or spin, turned to his heading, and
// lets him fall; otherwise he is tossed to it (TossPlayerAtTarget).
void ReturnPlayerToTrackedNode(TrackedTargetChoice* record, Player* player)
{
    TargetLaunchFrame frame;
    ChooseBestTargetCandidate(player, record->candidateCount, &record->bestTarget, (TargetHit*)frame.target, &frame.distance);
    if (record->dropsPlayer != 0) {
        ComputeTargetArc(player, (TargetArcSource*)frame.target, 0.0f, 0, (Vec4*)frame.landing, 0);
        player->desc02()->setPosition(player, (Vec4*)frame.landing);
        player->desc02()->setVelocity(player, (Vec4*)&g_zeroVector);
        player->desc02()->setSpin(player, (Vec4*)&g_zeroVector);
        BuildAxisAngleMatrix((const Vec4*)&g_unitZVector, player->heading, (Mat3*)frame.rotation);
        player->desc02()->setRotation(player, (Mat3*)frame.rotation);
        SetPlayerState(player, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
    } else {
        TossPlayerAtTarget(player, (TargetHit*)frame.target, frame.distance);
    }
}

// Fills in a tracker's hit: its own kind, the record as the callback's context and
// ReturnPlayerToTrackedNode as the callback; sends the owner its activated event.
void PrepareTrackedNodeHit(ContactTrackerRecord* self, void* source, HitRequest* out)
{
    GetActiveSwitchedCollider();
    s32 kind = self->hitKind;
    out->context = self;
    out->kind = kind;
    out->callback = (void (*)(void))ReturnPlayerToTrackedNode;
    TriggerScriptEvent(self->owner, SCRIPT_EVENT_ACTIVATED, 0, 0);
}

// Adds an id to the tracker's list of ids (FillTrackedNodes finds their objects), if it has room.
void AddTrackedKey(ContactTrackerRecord* self, s32 id) { u32 count = self->count; if (count < TRACKER_CAPACITY) { self->keys[count] = id; self->count = count + 1; } }

// Adds an object to the tracker's nodes, if it has room and the object is a place the player can
// be put back at: a point (or a listed point), a path curve (a target vector or a rail) or a hook.
void AddTrackedNode(ContactTrackerRecord* self, BaseObject* object)
{
    if (self->found < TRACKER_CAPACITY) {
        if (IsObjectOfKind(object, CLASS_ID_POINT_OBJECT) || IsObjectOfKind(object, CLASS_ID_PATH_CURVE) || IsObjectOfKind(object, CLASS_ID_HOOK) ||
            IsObjectOfKind(object, CLASS_ID_TARGET_VECTOR) || IsObjectOfKind(object, CLASS_ID_RAIL) || IsObjectOfKind(object, CLASS_ID_LISTED_POINT)) {
            self->nodes[self->found++] = object;
        }
    }
}

// Removes an object from the tracker's nodes (moving the rest down), if it is there.
void RemoveTrackedNode(ContactTrackerRecord* self, s32 object)
{
    s32 i;
    // The count is unsigned in the record; the walk compares it signed.
    for (i = 0; i < (s32)self->found; i++) {
        if (self->nodes[i] == (void*)object) {
            break;
        }
    }
    if (i < (s32)self->found) {
        void** slot = &self->nodes[i];
        CopyMemory(slot, slot + 1, ((s32)self->found - i - 1) * sizeof(void*));
        self->found = (s32)self->found - 1;
    }
}
