// SPDX-License-Identifier: CC0-1.0
// 0x11E560 to 0x1233C0: the stream reader ApplyPropertyRecord (its three jump tables open the file's
// .rodata at 0x249870), the keyed curves (method tables g_scalarCurveKind0Methods to g_scaleCurveKind1Methods) and the
// attachments that give a placed object its position and orientation (method tables g_ownerPoseSourceMethods
// to g_aimPoseSourceBases and g_trackPoseSourceMethods), with the object methods GetPlacedObjectPositionAt and GetPlacedObjectRotationAt that
// read them. The alarm code at 0x1233C0 starts the next file.
//
// A pose source is one of those attachments: a record in the owner's list (PlacedObject::attachments,
// highest key first) that can give the owner's local pose (in its parent's frame) in parts, each
// with a mode byte: the position and velocity (getPos, positionMode), the rotation and spin with
// the chain twist of the owner's link record and its slope (getRot and getValue, rotationMode), a
// scale matrix (getMatrix, matrixMode) and the morph channel weights (getIndexed, valueMode). A
// part whose mode is POSE_SOURCE_MODE_UNSET is left to the next source down the list;
// ChooseActiveAttachments takes the first source that gives each part. Every frame
// MovePlacedObject moves the owner toward its position and orientation sources by their modes
// (ApplyPoseSourcePosition, ApplyPoseSourceRotation): snap, a spring, a speed-limited ramp that
// settles on arrival (a collider's default, ChoosePoseSourceModes; this is how a new clip takes
// over from the pose the old one left), a ramp due by endTime, or a Hermite blend arriving exactly
// at endTime. The draw multiplies the scale matrix into the object's transform, and the morph
// weights go to PlacedObject::currentValues (ApplyPoseSourceIndexedValue). The kinds: the owner's
// own pose (g_ownerPoseSourceMethods), a snapshot of it, pointers to it, an offset stacked on the
// next source, an aim along the velocity, an aim at a target, and an animation track
// (g_trackPoseSourceMethods: the track's curves at its player's time, GetTrackPosition and the
// functions after it).
#include "common.h"
#include "class_id.h"
#include "asm_functions.h"
#include "asm_func.h"
#include "property_descriptor.h"
#include "list_iter.h"
#include "placed_object.h"
#include "state_trigger.h"
#include "masked_collider.h"
#include "animation.h"
#include "attachment.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "game_clock.h"
#include "functions/base_object.h"
#include "functions/blend_animation.h"
#include "functions/collider.h"
#include "functions/curve_segment.h"
#include "functions/effect_spawner.h"
#include "functions/matrix.h"
#include "functions/object_host_functions.h"
#include "functions/object_properties.h"
#include "functions/placed_object.h"
#include "functions/object_list.h"
#include "functions/pose_source.h"
#include "functions/state_walker.h"
#include "functions/value_pools.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/world.h"

#include "anim_curve.h"

#include "world.h"

#include "entry_pool.h"

#include "buffered_stream.h"

#include "script_value.h"

#include "ramp_profile.h"
#include "globals.h"
#include "functions/buffered_stream.h"
#include "functions/heap.h"

// The owner's adjustAttachedPosition method is told what was asked.
typedef void (*VectorCurveToldFn)(PlacedObject* self, f32* values, f32* slopes);

// What FindCurveSegment gives back: the segment's length and the time into it,
// and the segment's first key.
struct CurveSegment { f32 diff; f32 delta; u8* ptr; };

// The owner's applyFrameOffsetToPose method is told the rotation and
// spin a rotation curve gave.
typedef void (*RotationToldFn)(PlacedObject* self, void* rotation, void* rate);

// The Euler angles and their rates a rotation curve's keys give (EvaluateAxisRotationCurve,
// EvaluateKeyedRotationCurve).
struct AngleSample { Vec4 angles; Vec4 rates; };

// The rotations at a rotation curve's first and last keys, the turn from one to the other as an
// axis and an angle (ReadAxisRotationCurve, and without the key times ReadKeyedRotationCurve).
struct AxisCurveClosure {
    Mat3 firstRotation;
    Mat3 lastRotation;
    Mat3 turn;
    Vec4 axis;
    s32 count;
    f32* times;
    f32 angle;
};

// A class's property list (PropertyEntry records) seen from its first descriptor pointer: the
// descriptor, then the id of the next entry. ApplyObjectClassDefaults walks it so.
struct PropertyFromDescriptor { PropertyDescriptor* prop; s32 nextId; };

// A property's setter method (ApplyPropertyRecord), called as the value's type wants.
typedef void (*PropertyMethodFn)(void);
typedef void (*PropertyIntSetter)(void* target, s32 value);
typedef void (*PropertyFloatSetter)(void* target, f32 value);
typedef void (*PropertyPointerSetter)(void* target, void* value);

// Gives the owner the position and the orientation this attachment gives (its setPosition,
// setRotation, setVelocity and setSpin methods).
struct PoseLocals {
    Vec4 pos;
    Vec4 vec;
    Mat3 rot;
};

// The owner's adjustAttachedPosition and applyFrameOffsetToPose methods are told what was asked.
typedef void (*PositionToldFn)(PlacedObject* self, Vec4* position, Vec4* velocity);

typedef void (*OrientationToldFn)(PlacedObject* self, Mat3* rotation, Vec4* spin);

typedef void (*OwnerToldFn)(PlacedObject* self);

struct KeyedCurveClosure {
    Mat3 firstRotation;
    Mat3 lastRotation;
    Mat3 turn;
    Vec4 axis;
    f32 angle;
};

typedef void (*PositionOutToldFn)(PlacedObject* self, Vec4* out);
typedef void (*FrameOutToldFn)(PlacedObject* self, Mat3* rotation, Vec4* spin);

extern u8 g_classDescriptorTable[];
extern f32 g_frameStep;

// The position curves' tables, defined at the end of this file.
extern const PositionCurveVt g_positionCurveKind0Methods;
extern const PositionCurveVt g_positionCurveKind1Methods;
extern const PositionCurveVt g_positionCurveKind2Methods;

extern const RotationCurveVt g_rotationCurveKind0Methods;
extern const RotationCurveVt g_rotationCurveKind1Methods;
extern const RotationCurveVt g_rotationCurveKind2Methods;

extern const ScaleCurveVt g_scaleCurveKind0Methods;
extern const ScaleCurveVt g_scaleCurveKind1Methods;

// The dispatch tables CreateScalarCurve gives each kind of curve: three functions, or one and a
// shared one, each table followed by a zero word.
extern const ScalarCurveVt g_scalarCurveKind0Methods;
extern const ScalarCurveVt g_scalarCurveKind1Methods;
extern const ScalarCurveVt g_scalarCurveKind2Methods;
extern const ScalarCurveVt g_scalarCurveKind3Methods;
extern const ScalarCurveVt g_scalarCurveKind4Methods;

extern "C" void* FillMemory(void* p, s32 value, s32 size);
void SortElements(void* base, u32 n, u32 size, s32 (*compare)(const void* x, const void* y));

// The keys a level's slot objects are stored under: 12 to 42, in World::keyedObjects[0..30].
#define FIRST_SLOT_KEY 12
#define SLOT_KEY_COUNT 31

// A weight key whose outKind has this value holds its value until the next key
// (HermiteScalarKey::outKind, BezierScalarKey::outKind).
#define SCALAR_KEY_HOLD 5

// A rotation curve whose last key's rotation is within this angle of its first one's is closed
// (it loops back where it began).
#define CURVE_CLOSED_ANGLE 0.01f

f32 g_valueRampProfile[4] = { 3.0f, 1.0f, 0.1f, 0.0f };

// Fills the object property table with the built-in entries.
void InitObjectBuiltinTable(void)
{
    FillObjectPropertyTable();
}

// Creates an object of the class with this index in the class table (ReadSlotObjects, and the
// spawners): a zeroed record of the class's size with its descriptor, id, parent, world and script
// scope set, added to the world's hash list by id and to the list of its class; then the class's
// init method runs. A world (CLASS_WORLD) is its own world.
BaseObject* CreateTypedRecord(s32 classIndex, void* world, BaseObject* parent, s32 id, s32 scriptId)
{
    BaseObjectDescriptor* classDesc = ((BaseObjectDescriptor**)g_classDescriptorTable)[classIndex];
    BaseObject* object = (BaseObject*)AllocateZeroedFrontMemory(classDesc->size);
    object->desc = classDesc;
    object->id = id;
    if (classIndex == CLASS_WORLD) {
        world = object;
        InitWorldHashLists((World*)object);
    }
    object->parent = parent;
    object->world = (World*)world;
    object->scriptScope = GetScriptEntryScope(scriptId, (World*)world);
    AppendToList(GetHashedSlot(object->world, object->id), object);
    // Push it on the front of its class's chain.
    object->nextOfClass = object->world->objectsByClass[classIndex];
    object->world->objectsByClass[classIndex] = object;
    object->desc->init(object);
    return object;
}

// Reads one property value from the stream as the descriptor says and applies it to obj
// (ReadPropertyRecords, ApplyObjectClassDefaults): as the arguments of a script call
// (PROP_LOAD_CALL), by storing it in the field at the descriptor's offset
// (PROP_LOAD_FIELD), or through a setter method.
void ApplyPropertyRecord(void* obj, PropertyDescriptor* desc, BufferedStream* stream)
{
    u32 flags = desc->flags;
    if (flags & PROP_LOAD_CALL) {
        ScriptValue args[32];
        // Each argument: its type, then its value.
        s32 argCount = desc->argCount;
        for (s32 index = 0; index < argCount; index++) {
            u32 type = ReadBufferedS16(stream);
            switch (type) {
            case ARG_BOOL:
                { s32 value = ReadBufferedU8(stream); SetScriptValueBool(&args[index], value); }
                break;
            case ARG_INT:
                { s32 value = ReadBufferedS32(stream); SetScriptValueInt(&args[index], value); }
                break;
            case ARG_FLOAT:
                { f32 value = ReadBufferedFloat(stream); SetScriptValueFloat(&args[index], value); }
                break;
            case ARG_ID:
            case ARG_CLASS_KIND:
            case ARG_SOUND_ID:
            case ARG_LEVEL:
            case 16:
            case 17:
            case ARG_PROPERTY_ID:
            {
                s32 value = ReadBufferedS16(stream);
                SetScriptValueInt(&args[index], value);
                break;
            }
            case ARG_QUADRATIC: {
                f32* value = (f32*)AcquireQuadraticPayload();
                value[0] = ReadBufferedFloat(stream);
                value[1] = ReadBufferedFloat(stream);
                value[2] = ReadBufferedFloat(stream);
                SetScriptValueQuadratic(&args[index], value);
                break;
            }
            case ARG_PAIR: {
                f32* value = (f32*)AcquirePairPayload();
                value[0] = ReadBufferedFloat(stream);
                value[1] = ReadBufferedFloat(stream);
                SetScriptValuePair(&args[index], value);
                break;
            }
            case ARG_VECTOR: {
                f32* value = (f32*)AcquireVectorPayload();
                value[0] = ReadBufferedFloat(stream);
                value[1] = ReadBufferedFloat(stream);
                value[2] = ReadBufferedFloat(stream);
                SetScriptValueVector(&args[index], value);
                break;
            }
            default:
                if (((type & 0x7FFFFFFF) >> 12) == (ARG_WORD >> 12)) {
                    s32 value = ReadBufferedS16(stream);
                    SetScriptValueInt(&args[index], value);
                }
                break;
            }
        }
        desc->setter(obj, argCount, args);
    } else if (flags & PROP_LOAD_FIELD) {
        u8* field;
        if (flags & PROP_IN_TARGET) {
            field = (u8*)desc->target(obj, 1) + desc->offset;
        } else {
            field = (u8*)obj + desc->offset;
        }
        switch (desc->type) {
        case ARG_BOOL:
            *field = ReadBufferedU8(stream);
            break;
        case ARG_INT:
            *(s32*)field = ReadBufferedS32(stream);
            break;
        case ARG_FLOAT:
            *(f32*)field = ReadBufferedFloat(stream);
            break;
        case ARG_PAIR:
            ((f32*)field)[0] = ReadBufferedFloat(stream);
            ((f32*)field)[1] = ReadBufferedFloat(stream);
            break;
        case ARG_VECTOR:
        case ARG_QUADRATIC:
        case ARG_TRIPLE:
            ((f32*)field)[0] = ReadBufferedFloat(stream);
            ((f32*)field)[1] = ReadBufferedFloat(stream);
            ((f32*)field)[2] = ReadBufferedFloat(stream);
            break;
        case ARG_VECTOR4_A:
        case ARG_RAMP_PROFILE:
            ((f32*)field)[0] = ReadBufferedFloat(stream);
            ((f32*)field)[1] = ReadBufferedFloat(stream);
            ((f32*)field)[2] = ReadBufferedFloat(stream);
            ((f32*)field)[3] = ReadBufferedFloat(stream);
            break;
        case ARG_NONE:
            *(s32*)field = ReadBufferedU32(stream);
            break;
        case ARG_MATRIX: {
            Vec4 angles;
            angles.x = ReadBufferedFloat(stream);
            angles.y = ReadBufferedFloat(stream);
            angles.z = ReadBufferedFloat(stream);
            BuildRotationFromVector(&angles, (Mat3*)field);
            break;
        }
        case ARG_ID:
        case ARG_CLASS_KIND:
        case 8:
        case ARG_SOUND_ID:
        case ARG_LEVEL:
        case 16:
        case 17:
        case ARG_FUNCTION:
        case 19:
        default:
            *(s32*)field = ReadBufferedS16(stream);
            break;
        }
    } else {
        // The setter: at the descriptor's offset in the object's method table, or given directly.
        void* target;
        PropertyMethodFn setter;
        if (flags & PROP_LOAD_FUNCTION) {
            setter = (PropertyMethodFn)(desc->offset);
            if (flags & PROP_IN_TARGET) {
                target = desc->target(obj, 1);
            } else {
                target = obj;
            }
        } else {
            setter = *(PropertyMethodFn*)(*(s32*)obj + desc->offset);
            target = obj;
        }
        switch (desc->type) {
        case ARG_BOOL:
            ((PropertyIntSetter)setter)(target, ReadBufferedU8(stream));
            break;
        case ARG_INT:
            ((PropertyIntSetter)setter)(target, ReadBufferedS32(stream));
            break;
        case ARG_FLOAT:
            ((PropertyFloatSetter)setter)(target, ReadBufferedFloat(stream));
            break;
        case ARG_PAIR: {
            f32 vec[2];
            vec[0] = ReadBufferedFloat(stream);
            vec[1] = ReadBufferedFloat(stream);
            ((PropertyPointerSetter)setter)(target, vec);
            break;
        }
        case ARG_VECTOR:
        case ARG_QUADRATIC:
        case ARG_TRIPLE: {
            f32 vec[3];
            vec[0] = ReadBufferedFloat(stream);
            vec[1] = ReadBufferedFloat(stream);
            vec[2] = ReadBufferedFloat(stream);
            ((PropertyPointerSetter)setter)(target, vec);
            break;
        }
        case ARG_VECTOR4_A:
        case ARG_RAMP_PROFILE: {
            f32 vec[4];
            vec[0] = ReadBufferedFloat(stream);
            vec[1] = ReadBufferedFloat(stream);
            vec[2] = ReadBufferedFloat(stream);
            vec[3] = ReadBufferedFloat(stream);
            ((PropertyPointerSetter)setter)(target, vec);
            break;
        }
        case ARG_NONE: {
            u32 word[2];
            word[0] = ReadBufferedU32(stream);
            ((PropertyPointerSetter)setter)(target, word);
            break;
        }
        case ARG_MATRIX: {
            Vec4 angles;
            Mat3 rotation;
            angles.x = ReadBufferedFloat(stream);
            angles.y = ReadBufferedFloat(stream);
            angles.z = ReadBufferedFloat(stream);
            BuildRotationFromVector(&angles, &rotation);
            ((PropertyPointerSetter)setter)(target, &rotation);
            break;
        }
        case ARG_ID:
        case ARG_CLASS_KIND:
        case ARG_SOUND_ID:
        case ARG_LEVEL:
        case 16:
        case 17:
            ((PropertyIntSetter)setter)(target, ReadBufferedS16(stream));
            break;
        default:
            ((PropertyIntSetter)setter)(target, ReadBufferedS16(stream));
            break;
        }
    }
}

// Reads property records from the stream and applies each to self until a negative index ends it.
void ReadPropertyRecords(void* self, void* stream)
{
    s32 index;
    while ((index = ReadBufferedS16((BufferedStream*)stream)) >= 0) {
        ApplyPropertyRecord(self, &g_objectPropertyDescriptors[index], (BufferedStream*)stream);
    }
}

// Maps an object's key FIRST_SLOT_KEY.. onto its slot in World::keyedObjects, or -1 for a key
// outside them.
s32 MapKeyToSlotIndex(s32 key)
{
    s32 slot = key - FIRST_SLOT_KEY;
    // One unsigned comparison catches keys below the range too.
    return ((u32)(SLOT_KEY_COUNT - 1) < (u32)slot) ? -1 : slot;
}

// Reads a level's objects (the world's load): a count, then for each a class index, a key and a
// script id; creates the object with CreateTypedRecord and lets it read its own data, and an
// object whose key maps to one of the world's slots is stored there and started.
void ReadSlotObjects(World* self, void* parent, void* stream)
{
    s32 count = ReadBufferedS16((BufferedStream*)stream);
    for (s32 i = 0; i < count; i++) {
        s32 classIndex = ReadBufferedS16((BufferedStream*)stream);
        s32 key = ReadBufferedS16((BufferedStream*)stream);
        s32 scriptId = ReadBufferedS16((BufferedStream*)stream);
        BaseObject* obj = CreateTypedRecord(classIndex, self, (BaseObject*)parent, key, scriptId);
        obj->desc->load(obj, stream);
        s32 slot = MapKeyToSlotIndex(key);
        if (slot >= 0) {
            self->keyedObjects[slot] = obj;
            StartAndDetachObject(obj);
        }
    }
}

// Applies the class defaults (PROP_CLASS_DEFAULT) of the object's class to it, reading each
// default value through a memory stream over the descriptor's four value bytes.
void ApplyObjectClassDefaults(BaseObject* self)
{
    BufferedStream stream;
    s32 classId = self->desc->id;
    s32 count = g_classPropertyLists.lists[classId].count;
    const PropertyEntry* entries = g_classPropertyLists.lists[classId].entries;
    if (count > 0) {
        const PropertyFromDescriptor* entry = (const PropertyFromDescriptor*)&entries->prop;
        s32 left = count;
        do {
            PropertyDescriptor* prop = entry->prop;
            if (prop->flags & PROP_CLASS_DEFAULT) {
                InitBufferedStream(&stream, 0, NULL, 0);
                OpenBufferedMemoryStream(&stream, 4, prop->value);
                ApplyPropertyRecord(self, prop, &stream);
                DestroyBufferedStream(&stream, 2);
            }
            entry++;
        } while (--left != 0);
    }
}

// Binary-searches the key array (records of stride bytes, time first) for the segment holding key.
// Gives the segment start in *outPtr, the time into it in *outDiff and its length in *outDelta
// (either may be null). With flags bit 0 set, a key exactly on a boundary uses the previous
// segment.
void FindCurveSegment(f32 key, s32 flags, s32 stride, s32 count, u8* base, f32* outDiff, f32* outDelta, u8** outPtr)
{
    s32 hi = count;
    s32 lo = 1;

    // The first key after key (at least the second key).
    if (count != 1)
    {
        do
        {
            s32 mid = (hi + lo) / 2;
            f32 time = *(f32*)(base + stride * mid);
            if (key < time)
            {
                hi = mid;
            }
            else
            {
                lo = mid + 1;
            }
        } while (lo != hi);
    }

    if (lo >= count)
    {
        lo = count - 1;
    }
    // On a boundary with flag 1, take the segment before (wrapping to the last).
    s32 exact = flags & 1;
    lo = lo - 1;
    u8* segment = base + stride * lo;

    if (exact)
    {
        if (*(f32*)segment == key)
        {
            segment = segment - stride;
            if (segment < base)
            {
                segment = segment + (count - 1) * stride;
                key = *(f32*)(segment + stride);
            }
        }
    }

    if (outDiff != NULL)
    {
        *outDiff = key - *(f32*)segment;
    }
    if (outDelta != NULL)
    {
        *outDelta = *(f32*)(segment + stride) - *(f32*)segment;
    }
    *outPtr = segment;
}

// Does nothing: the empty position curve's evaluation.
void EvaluateNoPositionCurve(void)
{
}

// The empty position curve has no keys: stores 0 as the count.
void GetNoPositionCurveTimes(PositionCurve* self, s32* outCount, s32* outTimes)
{
    *outCount = 0;
    if (outTimes != NULL) {
        *outTimes = 0;
    }
}

// Does nothing: the empty rotation curve's evaluation.
void EvaluateNoRotationCurve(void)
{
}

// Does nothing: the empty rotation curve's raw getter.
void GetNoRotationCurve(void)
{
}

// The empty rotation curve has no keys: stores 0 as the count.
void GetNoRotationCurveTimes(RotationCurve* self, s32* outCount, s32* outTimes)
{
    *outCount = 0;
    if (outTimes != NULL) {
        *outTimes = 0;
    }
}

// Does nothing: the empty scale curve's evaluation.
void EvaluateNoScaleCurve()
{
}

// The empty scale curve has no keys: stores 0 as the count.
void GetNoScaleCurveTimes(ScaleCurve* self, s32* outCount, s32* outTimes)
{
    *outCount = 0;
    if (outTimes != NULL) {
        *outTimes = 0;
    }
}

// Does nothing: the empty scalar curve's evaluation.
void EvaluateNoScalarCurve()
{
}

// The empty scalar curve has no keys: stores 0 as the count.
void GetNoScalarCurveTimes(ScalarCurve* self, s32* outCount, s32* outTimes)
{
    *outCount = 0;
    if (outTimes != NULL)
        *outTimes = 0;
}

// Reads the keys of a Hermite scalar curve (kind 0, the curve's read method): a count, then per
// key the time (in 1/60 s, stored in seconds), the value, two bytes (the second the key's kind)
// and the slopes into and out of the key.
void ReadHermiteScalarCurve(HermiteScalarCurve* self, BufferedStream* src)
{
    self->count = ReadBufferedU16(src);
    self->keys = (HermiteScalarKey*)AllocateFrontMemory(sizeof(HermiteScalarKey) * self->count);
    for (s32 i = 0; i < self->count; i++) {
        HermiteScalarKey* entry = self->keys + i;
        entry->time = (f32)ReadBufferedS16(src) * ANIMATION_SECONDS_PER_TICK;
        entry->value = ReadBufferedFloat(src);
        entry->inKind = ReadBufferedS8(src);
        entry->outKind = ReadBufferedS8(src);
        entry->inSlope = ReadBufferedFloat(src);
        entry->outSlope = ReadBufferedFloat(src);
    }
}

// Evaluates a Hermite scalar curve at key (its eval method): a segment whose first key is
// SCALAR_KEY_HOLD holds that key's value, any other is the Hermite curve between its two keys.
// Value to *outValue, slope to *outSlope (either may be null).
void EvaluateHermiteScalarCurve(HermiteScalarCurve* self, s32 owner, s32 flags, f32* outValue, f32* outSlope, f32 key, f32 scale)
{
    f32 diff;
    f32 delta;
    HermiteScalarKey* start;
    FindCurveSegment(key, flags, sizeof(HermiteScalarKey), self->count, (u8*)self->keys, &diff, &delta, (u8**)&start);
    if (start->outKind == SCALAR_KEY_HOLD) {
        if (outValue != NULL) {
            *outValue = start->value;
        }
        if (outSlope != NULL) {
            *outSlope = 0.0f;
        }
        return;
    }
    EvaluateHermiteSegment(delta, diff, scale, start->value, start->outSlope, start[1].value, start[1].inSlope, outValue, outSlope, NULL);
}

// Gives the key count, and with outTimes non-null a back-memory array of the keys' times (the
// times method).
void GetHermiteScalarCurveTimes(HermiteScalarCurve* self, s32* outCount, f32** outTimes)
{
    *outCount = self->count;
    if (outTimes != NULL) {
        *outTimes = (f32*)AllocateBackMemory(*outCount * sizeof(f32));
        for (s32 i = 0; i < *outCount; i++) {
            (*outTimes)[i] = self->keys[i].time;
        }
    }
}

// Reads the keys of a Bezier scalar curve (kind 1): a count, then per key the time (in 1/60 s,
// stored in seconds), the value, two bytes (the second the key's kind) and the two handles, each a
// time and a value offset (the in-handle's below the value, the out-handle's above).
void ReadBezierScalarCurve(BezierScalarCurve* self, BufferedStream* src)
{
    self->count = ReadBufferedU16(src);
    self->keys = (BezierScalarKey*)AllocateFrontMemory(sizeof(BezierScalarKey) * self->count);
    for (s32 i = 0; i < self->count; i++) {
        BezierScalarKey* entry = self->keys + i;
        entry->time = (f32)ReadBufferedS16(src) * ANIMATION_SECONDS_PER_TICK;
        entry->value = ReadBufferedFloat(src);
        entry->inKind = ReadBufferedS8(src);
        entry->outKind = ReadBufferedS8(src);
        entry->inHandleTime = ReadBufferedFloat(src);
        f32 inOffset = ReadBufferedFloat(src);
        entry->inHandleValue = entry->value - inOffset;
        entry->outHandleTime = ReadBufferedFloat(src);
        f32 outOffset = ReadBufferedFloat(src);
        entry->outHandleValue = entry->value + outOffset;
    }
}

// Evaluates a Bezier scalar curve at key: a segment whose first key is SCALAR_KEY_HOLD holds that
// key's value, any other is solved as the Bezier curve from the first key's out-handle to the
// second's in-handle. Value to *outValue, slope to *outSlope (either may be null).
void EvaluateBezierScalarCurve(BezierScalarCurve* self, s32 owner, s32 flags, f32* outValue, f32* outSlope, f32 key, f32 scale)
{
    f32 diff;
    f32 delta;
    BezierScalarKey* start;
    FindCurveSegment(key, flags, sizeof(BezierScalarKey), self->count, (u8*)self->keys, &diff, &delta, (u8**)&start);
    if (start->outKind == SCALAR_KEY_HOLD) {
        if (outValue != NULL) {
            *outValue = start->value;
        }
        if (outSlope != NULL) {
            *outSlope = 0.0f;
        }
        return;
    }
    SolveBezierSegment(delta, diff, scale, start->value, start->outHandleTime, start->outHandleValue,
                       start[1].value, start[1].inHandleTime, start[1].inHandleValue, outValue, outSlope, 0);
}

// Gives the key count, and with outTimes non-null a back-memory array of the keys' times.
void GetBezierScalarCurveTimes(BezierScalarCurve* self, s32* outCount, f32** outTimes)
{
    s32 count = self->count;
    *outCount = count;
    if (outTimes) {
        *outTimes = (f32*)AllocateBackMemory(count * sizeof(f32));
        for (s32 i = 0; i < *outCount; i++) {
            (*outTimes)[i] = self->keys[i].time;
        }
    }
}

// Evaluates a piecewise linear scalar curve (kind 2) at key: the value to outValue and the slope
// (the change to the next key's value over the segment's length, times scale) to outSlope; either
// may be null. A segment of almost no length gives its first key's value and slope 0.
void EvaluateLinearScalarCurve(LinearScalarCurve* self, s32 owner, s32 flags, f32* outValue, f32* outSlope, f32 key, f32 scale)
{
    f32 diff;
    f32 delta;
    LinearScalarKey* start;
    FindCurveSegment(key, flags, sizeof(LinearScalarKey), self->count, (u8*)self->keys, &diff, &delta, (u8**)&start);
    if (delta < 0.0001f) {
        if (outValue != NULL) {
            *outValue = start->value;
        }
        if (outSlope != NULL) {
            *outSlope = 0.0f;
        }
        return;
    }
    if (outValue != NULL) {
        f32 fraction = diff / delta;
        *outValue = (1.0f - fraction) * start->value + fraction * start[1].value;
    }
    if (outSlope != NULL) {
        *outSlope = scale * (start[1].value - start->value) / delta;
    }
}

// Reads a linear scalar curve's keys: a count, then per key the time (in 1/60 s, stored in
// seconds) and the value.
void ReadLinearScalarCurve(LinearScalarCurve* self, BufferedStream* src)
{
    self->count = ReadBufferedU16(src);
    self->keys = (LinearScalarKey*)AllocateFrontMemory(self->count * sizeof(LinearScalarKey));
    for (s32 i = 0; i < self->count; i++) {
        LinearScalarKey* entry = self->keys + i;
        entry->time = (f32)ReadBufferedS16(src) * ANIMATION_SECONDS_PER_TICK;
        entry->value = ReadBufferedFloat(src);
    }
}

// Gives the key count, and with outTimes non-null a back-memory array of the keys' times.
void GetLinearScalarCurveTimes(LinearScalarCurve* self, s32* outCount, f32** outTimes)
{
    s32 count = self->count;
    *outCount = count;
    if (outTimes != NULL) {
        *outTimes = (f32*)AllocateBackMemory(count * sizeof(f32));
        for (s32 i = 0; i < *outCount; i++) {
            (*outTimes)[i] = self->keys[i].time;
        }
    }
}

// Evaluates the three axis curves at key: the values start from base (and the slopes from 0), and
// each axis that has a curve overwrites its own component; outputs may be null.
void EvaluateAxisCurves(ScalarCurve** axis, PlacedObject* owner, s32 flags, Vec4* base, f32* outValues, f32* outSlopes, f32 key, f32 scale)
{
    if (outValues)
        *(Vec4*)outValues = *base;
    if (outSlopes)
        Vu0::Q(*(Vec4*)outSlopes) = Vu0::Zero();
    for (s32 i = 0; i < 3; i++) {
        ScalarCurve* curve = axis[i];
        if (curve)
            curve->vt->eval(curve, owner, key, scale, flags, outValues ? outValues + i : NULL, outSlopes ? outSlopes + i : NULL);
    }
}

// Reads an axis curve set (the axis kinds of position, rotation and scale curves): the base
// vector, then a mask of the axes that have a curve, and for each such axis its scalar curve
// (the kind byte, then the curve's own read) into curves[0..2].
void ReadAxisCurves(ScalarCurve** curves, Vec4* base, BufferedStream* src)
{
    s32 axisMask = ReadBufferedU8(src);
    ScalarCurve** slot = curves;
    ReadBufferedVector3(src, base);
    for (s32 axis = 0; axis < 3; axis++) {
        s32 present = axisMask & 1;
        axisMask >>= 1;
        if (present) {
            ScalarCurve* curve = CreateScalarCurve(ReadBufferedU8(src));
            void (*read)(ScalarCurve*, BufferedStream*) = curve->vt->read;
            if (read)
                read(curve, src);
            *slot = curve;
        }
        slot++;
    }
}

// Collects the key times of up to three curves (one per axis) into one sorted array without
// duplicates, allocated from back memory, and gives its length in outCount (0 and a null array if
// there are none).
void GatherAxisCurveTimes(ScalarCurve** curves, s32* outCount, f32** outTimes)
{
    s32 counts[3];
    f32* times[3];
    s32 i;
    // Concatenate the three axes' times, sort them and drop repeats.
    for (i = 0; i < 3; i++) {
        if (curves[i]) {
            curves[i]->vt->times(curves[i], &counts[i], &times[i]);
        } else {
            counts[i] = 0;
            times[i] = NULL;
        }
    }
    s32 total = counts[0] + counts[1] + counts[2];
    if (total == 0) {
        *outCount = 0;
        if (outTimes) *outTimes = NULL;
        return;
    }
    s32 timesAfterFirst = total - 1;
    f32* merged = (f32*)AllocateBackMemory(total * sizeof(f32));
    f32* write = merged;
    for (i = 0; i < 3; i++) {
        CopyMemory(write, times[i], counts[i] * sizeof(f32));
        write += counts[i];
    }
    write = merged + 1;
    SortElements(merged, total, sizeof(f32), (s32 (*)(const void*, const void*))CompareFloats);
    // Keep each time that differs from the last one kept.
    f32* read = write;
    for (total = timesAfterFirst - 1; total >= 0; total--) {
        if (*read != write[-1]) { *write = *read; write++; }
        read++;
    }
    *outCount = write - merged;
    if (outTimes) *outTimes = merged;
}

// Evaluates a curve of vector keys at key (the keyed position, rotation and scale curves): finds
// the segment and runs the Hermite vector evaluation from its first key's value and out-tangent to
// the second's value and in-tangent, giving values and slopes.
void EvaluateVectorKeyCurve(s32 count, VectorKey* keys, s32 flags, f32* values, f32* slopes, f32 key, f32 scale)
{
    CurveSegment segment;
    FindCurveSegment(key, flags, sizeof(VectorKey), count, (u8*)keys, &segment.diff, &segment.delta, &segment.ptr);
    VectorKey* start = (VectorKey*)segment.ptr;
    EvaluateHermiteVectorSegment(segment.delta, segment.diff, scale, &start[0].value, &start[0].outTangent, &start[1].value, &start[1].inTangent, (Vec4*)values, (Vec4*)slopes, NULL);
}

// Reads a list of vector keys from the stream: a count, then per key the time (in 1/60 s, stored in
// seconds), the value, the in-tangent and the out-tangent. Gives the count and the allocated array.
void ReadVectorKeys(s32* outCount, VectorKey** outItems, BufferedStream* src)
{
    s32 count = ReadBufferedU16(src);
    VectorKey* items = (VectorKey*)AllocateFrontMemory(count * sizeof(VectorKey));
    for (s32 i = 0; i < count; i++) {
        VectorKey* key = &items[i];
        key->time = (f32)ReadBufferedS16(src) * ANIMATION_SECONDS_PER_TICK;
        ReadBufferedVector3(src, &key->value);
        ReadBufferedVector3(src, &key->inTangent);
        ReadBufferedVector3(src, &key->outTangent);
    }
    *outCount = count;
    *outItems = items;
}

// Gives the key count, and with outTimes non-null a back-memory array of the keys' times.
void GetVectorKeyTimes(s32 count, VectorKey* keys, s32* outCount, f32** outTimes)
{
    *outCount = count;
    if (outTimes) {
        *outTimes = (f32*)AllocateBackMemory(count * sizeof(f32));
        for (s32 i = 0; i < *outCount; i++) {
            (*outTimes)[i] = keys[i].time;
        }
    }
}

// Evaluates the three per-axis curves, then tells the owner through its adjustAttachedPosition method if it has
// one.
void EvaluateAxisPositionCurve(AxisPositionCurve* self, PlacedObject* owner, s32 flags, f32* outValues, f32* outSlopes, f32 key, f32 scale)
{
    EvaluateAxisCurves(self->axis, owner, flags, &self->base, outValues, outSlopes, key, scale);
    if (owner && owner->desc02()->adjustAttachedPosition)
        ((VectorCurveToldFn)owner->desc02()->adjustAttachedPosition)(owner, outValues, outSlopes);
}

// Reads the three axis curves of a position curve from the stream and works out whether it is
// closed: the curve is marked closed when its first and last key positions are less than 1 unit
// apart (or it has no keys).
void ReadAxisPositionCurve(AxisPositionCurve* self, BufferedStream* stream)
{
    Vec4 ends[2];
    s32 count;
    f32* values;
    s32 result;

    ReadAxisCurves(self->axis, &self->base, stream);
    PushBackMemoryMark();
    self->vt->times(self, &count, &values);
    if (count != 0) {
        self->vt->eval(self, NULL, values[0], 1.0f, 0, &ends[0], NULL);
        self->vt->eval(self, NULL, values[count - 1], 1.0f, 0, &ends[1], NULL);
        result = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(ends[0]), Vu0::Q(ends[1])))) < 1.0f;
    } else {
        result = 1;
    }
    self->closed = result;
    PopBackMemoryMark();
}

// Gives the key times of the three per-axis position curves.
void GetAxisPositionCurveTimes(AxisPositionCurve* self, s32* outCount, f32** outTimes)
{
    GatherAxisCurveTimes(self->axis, outCount, outTimes);
}

// Evaluates the key curve, then tells the owner through its adjustAttachedPosition method if it has one.
void EvaluateVectorKeyPositionCurve(VectorKeyPositionCurve* self, PlacedObject* owner, s32 flags, f32* outValues, f32* outSlopes, f32 key, f32 scale)
{
    EvaluateVectorKeyCurve(self->count, self->keys, flags, outValues, outSlopes, key, scale);
    if (owner && owner->desc02()->adjustAttachedPosition)
        ((VectorCurveToldFn)owner->desc02()->adjustAttachedPosition)(owner, outValues, outSlopes);
}

// Reads the position keys from the stream and sets closed when the last key is within 1 unit of the
// first (a single key counts as closed).
void ReadVectorKeyPositionCurve(VectorKeyPositionCurve* self, BufferedStream* stream)
{
    ReadVectorKeys(&self->count, &self->keys, stream);
    if (self->count < 2) {
        self->closed = 1;
    } else {
        u128 gap = Vu0::Sub(Vu0::Q(self->keys->value), Vu0::Q(self->keys[self->count - 1].value));
        self->closed = (Vu0::ToFloat(Vu0::Dot(gap, gap)) < 1.0f) ? 1 : 0;
    }
}

// Gives the position curve's key count and times.
void GetVectorKeyPositionCurveTimes(VectorKeyPositionCurve* self, s32* outCount, f32** outTimes)
{
    GetVectorKeyTimes(self->count, self->keys, outCount, outTimes);
}

// Evaluates an axis rotation curve (kind 0, its eval method): the three per-axis curves give Euler
// angles and their rates, from which the rotation matrix and the spin are built; then the owner's
// applyFrameOffsetToPose method is told them.
void EvaluateAxisRotationCurve(AxisRotationCurve* self, PlacedObject* owner, s32 flags, void* outRotation, void* outRate, f32 key, f32 scale)
{
    AngleSample sample;
    EvaluateAxisCurves(self->axis, owner, flags, &self->base, outRotation ? (f32*)&sample.angles : NULL, outRate ? (f32*)&sample.rates : NULL, key, scale);
    if (outRotation)
        BuildEulerRotationMatrix((f32*)&sample.angles, (f32*)outRotation);
    if (outRate)
        ConvertEulerRatesToSpin((Vec3*)&sample.angles, (Vec3*)&sample.rates, (Vec3*)outRate);
    if (owner)
        ((RotationToldFn)owner->desc02()->applyFrameOffsetToPose)(owner, outRotation, outRate);
}

// The axis rotation curve's raw getter (the get a rotation blend calls): the Euler angles and
// their rates at key, without the matrix or the owner's notification.
void GetAxisRotationCurve(AxisRotationCurve* self, PlacedObject* owner, s32 flags, f32* values, f32* slopes, f32 key, f32 scale)
{
    EvaluateAxisCurves(self->axis, owner, flags, &self->base, values, slopes, key, scale);
}

// Reads an axis rotation curve's three axis curves from the stream and works out whether it is
// closed: the turn from the rotation at its first key to the one at its last is under
// CURVE_CLOSED_ANGLE (or it has no keys).
void ReadAxisRotationCurve(AxisRotationCurve* self, BufferedStream* stream)
{
    AxisCurveClosure ends;
    s32 result;

    ReadAxisCurves(self->axis, &self->base, stream);
    PushBackMemoryMark();
    self->vt->times(self, &ends.count, &ends.times);
    if (ends.count > 0) {
        self->vt->eval(self, NULL, 0, &ends.firstRotation, NULL, ends.times[0], 1.0f);
        self->vt->eval(self, NULL, 0, &ends.lastRotation, NULL, ends.times[ends.count - 1], 1.0f);
        MultiplyTransposedByMatrix3x3(&ends.firstRotation, &ends.lastRotation, &ends.turn);
        MatrixToAxisAngle(&ends.turn, &ends.angle, &ends.axis);
        result = (ends.angle < CURVE_CLOSED_ANGLE) ? 1 : 0;
    } else {
        result = 1;
    }
    self->closed = result;
    PopBackMemoryMark();
}

// Gives the key times of the three per-axis rotation curves.
void GetAxisRotationCurveKeyTimes(AxisRotationCurve* self, s32* outCount, f32** outTimes)
{
    GatherAxisCurveTimes(self->axis, outCount, outTimes);
}

// Evaluates a keyed rotation curve (kind 1, its eval method): the vector keys give Euler angles and
// their rates, from which the rotation matrix and the spin are built; then the owner's
// applyFrameOffsetToPose method is told them.
void EvaluateKeyedRotationCurve(KeyedRotationCurve* self, PlacedObject* owner, s32 flags,
                   void* outRotation, void* outRate, f32 key, f32 scale)
{
    AngleSample sample;
    EvaluateVectorKeyCurve(self->count, self->keys, flags,
                  outRotation ? (f32*)&sample.angles : NULL,
                  outRate ? (f32*)&sample.rates : NULL, key, scale);
    if (outRotation) {
        BuildEulerRotationMatrix((f32*)&sample.angles, (f32*)outRotation);
    }
    if (outRate) {
        ConvertEulerRatesToSpin((Vec3*)&sample.angles, (Vec3*)&sample.rates, (Vec3*)outRate);
    }
    if (owner) {
        ((RotationToldFn)owner->desc02()->applyFrameOffsetToPose)(owner, outRotation, outRate);
    }
}

// Evaluates the keyed rotation curve's raw vector keys at key, giving values and slopes.
void GetKeyedRotationCurve(KeyedRotationCurve* self, PlacedObject* owner, s32 flags, f32* values, f32* slopes, f32 key, f32 scale)
{
    EvaluateVectorKeyCurve(self->count, self->keys, flags, values, slopes, key, scale);
}

// Reads a keyed rotation curve's keys from the stream and works out whether it is closed: the turn
// from the first key's rotation to the last's is under CURVE_CLOSED_ANGLE (fewer than two keys
// count as closed).
void ReadKeyedRotationCurve(KeyedRotationCurve* self, BufferedStream* stream)
{
    KeyedCurveClosure ends;
    s32 result;

    ReadVectorKeys(&self->count, &self->keys, stream);
    if (self->count < 2) {
        result = 1;
    } else {
        BuildEulerRotationMatrix((f32*)&self->keys[0].value, (f32*)&ends.firstRotation);
        BuildEulerRotationMatrix((f32*)&self->keys[self->count - 1].value, (f32*)&ends.lastRotation);
        MultiplyTransposedByMatrix3x3(&ends.firstRotation, &ends.lastRotation, &ends.turn);
        MatrixToAxisAngle(&ends.turn, &ends.angle, &ends.axis);
        result = (ends.angle < CURVE_CLOSED_ANGLE) ? 1 : 0;
    }
    self->closed = result;
}

// Gives the key count and times of the keyed rotation curve.
void GetKeyedRotationCurveKeyTimes(KeyedRotationCurve* self, s32* outCount, f32** outTimes)
{
    GetVectorKeyTimes(self->count, self->keys, outCount, outTimes);
}

// Evaluates an axis scale curve (kind 0, its eval method) into a diagonal scale matrix (the rest
// zeroed).
void EvaluateAxisScaleCurve(AxisScaleCurve* self, PlacedObject* owner, s32 flags,
                   Mat3U* outScale, f32 key)
{
    Vec3 result;
    EvaluateAxisCurves(self->axis, owner, flags, &self->base,
                  outScale ? (f32*)&result : NULL, NULL, key, 1.0f);
    if (outScale) {
        FillMemory(outScale, 0, sizeof(Mat3U));
        outScale->m[0][0] = result.x;
        outScale->m[1][1] = result.y;
        outScale->m[2][2] = result.z;
    }
}

// Reads the three per-axis scale curves from the stream.
void ReadAxisScaleCurve(AxisScaleCurve* self, BufferedStream* stream)
{
    ReadAxisCurves(self->axis, &self->base, stream);
}

// Gives the key times of the three per-axis scale curves.
void GetAxisScaleCurveKeyTimes(AxisScaleCurve* self, s32* outCount, f32** outTimes)
{
    GatherAxisCurveTimes(self->axis, outCount, outTimes);
}

// Evaluates a keyed scale curve (kind 1, its eval method) into a diagonal scale matrix (the rest
// zeroed).
void EvaluateKeyedScaleCurve(KeyedScaleCurve* self, PlacedObject* owner, s32 flags,
                   Mat3U* outScale, f32 key)
{
    Vec3 result;
    EvaluateVectorKeyCurve(self->count, self->keys, flags,
                  outScale ? &result.x : NULL, NULL, key, 1.0f);
    if (outScale) {
        FillMemory(outScale, 0, sizeof(Mat3U));
        outScale->m[0][0] = result.x;
        outScale->m[1][1] = result.y;
        outScale->m[2][2] = result.z;
    }
}

// Reads the scale keys from the stream.
void ReadKeyedScaleCurve(KeyedScaleCurve* self, BufferedStream* stream)
{
    ReadVectorKeys(&self->count, &self->keys, stream);
}

// Gives the key count and times of the keyed scale curve.
void GetKeyedScaleCurveKeyTimes(KeyedScaleCurve* self, s32* outCount, f32** outTimes)
{
    GetVectorKeyTimes(self->count, self->keys, outCount, outTimes);
}

// Evaluates a weighted blend of position curves (kind 2, its eval method) at the blend's time:
// outPosition gets the weighted sum of the items' positions (in the target object's parent frame,
// as every track gives) and outVelocity of their velocities, per second of game time (each item's
// rate times scale, the player's speed); either may be null. Then the owner's
// adjustAttachedPosition method sees them.
// The weights are the items' own, used as they are (nothing here divides by their sum). A missing
// target stands in with the owner's initialPos. Each item's curve is played at its own time:
// without a key sequence, at the same fraction u = time / L of its own length L_i (t_i = u L_i,
// rate L_i / L, L the blend's length); with one, the blend's cycle is cut into key ranges
// (FindCyclicRangeIndex finds range r, start S_r, length D_r, and u = (time - S_r) / D_r) and the
// item plays its own range r (start s_ir, length d_ir: t_i = s_ir + u d_ir, less L_i once past
// it, rate d_ir / D_r), so every clip passes its markers (FillBlendItemKeyRanges) together.
void EvaluateBlendedPositionCurve(BlendedPositionCurve* self, PlacedObject* owner, s32 flags, Vec4* outPosition, Vec4* outVelocity, f32 time, f32 scale)
{
    Vec4 position;
    Vec4 velocity;
    Vec4 weightVector;
    f32 rangeTime;
    if (outPosition)
        Vu0::Q(*outPosition) = Vu0::Zero();
    if (outVelocity)
        Vu0::Q(*outVelocity) = Vu0::Zero();
    BlendSequence* sequence = self->sequence;
    BlendConfig* blend = self->blend;
    f32 phase;
    s32 rangeIndex;
    // How far through the blend: its whole length, or the current range of its cycle.
    if (!sequence) {
        phase = time / blend->length;
    } else {
        rangeIndex = FindCyclicRangeIndex(time, blend->length, sequence->rangeCount, sequence->ranges, &rangeTime);
        phase = rangeTime / sequence->ranges[rangeIndex].length;
    }
    // Add each weighted curve at its own time, scaled to its own length (or range).
    for (s32 i = 0; i < blend->itemCount; i++) {
        BlendEntry* entry = (BlendEntry*)(blend->items + i * blend->itemStride);
        Vec4* positionOut = outPosition ? &position : NULL;
        f32 entryWeight = entry->weight;
        if (entryWeight == 0.0f)
            continue;
        PositionCurve* target = self->targets[i];
        if (!target) {
            if (outPosition) {
                u128 weight = Vu0::FromFloat(entryWeight);
                u128 acc = Vu0::Q(*outPosition);
                Vu0::Q(weightVector) = weight;
                Vu0::Q(*outPosition) = Vu0::MulAddX(acc, Vu0::Q(owner ? owner->initialPos : g_zeroVector), weight);
            }
        } else {
            // When to play the curve: over a plain blend, at the same fraction of its own length
            // (so at the ratio of the lengths); with a sequence, from the entry's start of the
            // current range at its own pace for that range, wrapping past the curve's end.
            f32 targetTime, targetSpeed;
            if (!sequence) {
                f32 length = entry->clip->length;
                targetSpeed = length / blend->length;
                targetTime = phase * length;
            } else {
                // The entry's (start, length) ranges follow it at sequence->rangeOffset, one per range.
                BlendKeyRange* range = &((BlendKeyRange*)((u8*)entry + sequence->rangeOffset))[rangeIndex];
                targetSpeed = range->length;
                targetTime = range->start + phase * targetSpeed;
                if (entry->clip->length < targetTime)
                    targetTime -= entry->clip->length;
                targetSpeed = targetSpeed / sequence->ranges[rangeIndex].length;
            }
            target->vt->eval(target, owner, targetTime, targetSpeed * scale, flags, positionOut, outVelocity ? &velocity : NULL);
            if (outPosition) {
                u128 weight = Vu0::FromFloatAt(entry->weight);
                Vu0::Q(weightVector) = weight;
                Vu0::Q(*outPosition) = Vu0::MulAddX(Vu0::Q(*outPosition), Vu0::Q(position), weight);
            }
            if (outVelocity) {
                u128 weight = Vu0::FromFloatAt(entry->weight);
                Vu0::Q(weightVector) = weight;
                Vu0::Q(*outVelocity) = Vu0::MulAddX(Vu0::Q(*outVelocity), Vu0::Q(velocity), weight);
            }
        }
    }
    if (owner && owner->desc02()->adjustAttachedPosition)
        owner->desc02()->adjustAttachedPosition(owner, outPosition, outVelocity);
}

// The product b a of two rotations into out: b's rows each rotated by a, the rows of both read
// once (mul_rotation.h has the forms that read b's rows one by one).
static inline void MulRotationRowsOnce(Mat3* out, const Mat3& a, const Mat3& b)
{
    Mat3 product;
    Vec4 row0;
    Vec4 row1;
    Vec4 row2;
    const u128* aRows = (const u128*)&a;
    const u128* bRows = (const u128*)&b;
    u128 a0 = aRows[0], a1 = aRows[1], a2 = aRows[2];
    u128 b0 = bRows[0], b1 = bRows[1], b2 = bRows[2];
    Vu0::Q(row0) = Vu0::RotateRows(a0, a1, a2, b0);
    product.r[0] = row0;
    Vu0::Q(row1) = Vu0::RotateRows(a0, a1, a2, b1);
    product.r[1] = row1;
    Vu0::Q(row2) = Vu0::RotateRows(a0, a1, a2, b2);
    product.r[2] = row2;
    *out = product;
}

// Evaluates a weighted blend of rotation curves (kind 2, its eval method) at the blend's time,
// each item's curve played at its own time as in EvaluateBlendedPositionCurve: a rotation matrix
// (the target object's orientation in its parent's frame) to outRotation and a spin to outSpin
// (either may be null); then the owner's applyFrameOffsetToPose method is told them. Items of
// weight 0 are skipped and a missing curve stands in with the owner's initialAngles.
// Two mixes: by default the items' Euler angles are summed by weight (a = sum w_i a_i) and turned
// into the matrix once, which is right only while the angles stay close; with multiplyRotations
// the rotations are folded in one by one, item k turning from its own rotation R_k toward the mix
// so far by the fraction W / (W + w_k) of the angle between them (W the weights before it), a
// running weighted mean on rotations. The spin is the items' Euler rates summed by weight and
// turned into an angular velocity at the summed angles; under multiplyRotations those stay 0.
void EvaluateBlendedRotationCurve(BlendedRotationCurve* self, PlacedObject* owner, s32 flags, Mat3* outRotation, Vec4* outSpin, f32 time, f32 scale)
{
    Vec4 angles;
    Vec4 angleSum;
    Vec4 rate;
    Vec4 rateSum;
    f32 rangeTime;
    if (outRotation)
        Vu0::Q(angleSum) = Vu0::Zero();
    if (outSpin)
        Vu0::Q(rateSum) = Vu0::Zero();
    BlendSequence* sequence = self->sequence;
    BlendConfig* blend = self->blend;
    f32 phase;
    s32 rangeIndex;
    // How far through the blend: its whole length, or the current range of its cycle.
    if (!sequence) {
        phase = time / blend->length;
    } else {
        rangeIndex = FindCyclicRangeIndex(time, blend->length, sequence->rangeCount, sequence->ranges, &rangeTime);
        phase = rangeTime / sequence->ranges[rangeIndex].length;
    }
    f32 totalWeight = 0.0f;
    // Add each weighted curve at its own time: Euler angles summed, or rotations composed with
    // each new one's share of the weight so far.
    for (s32 i = 0; i < blend->itemCount; i++) {
        BlendEntry* entry = (BlendEntry*)(blend->items + i * blend->itemStride);
        if (entry->weight == 0.0f)
            continue;
        RotationCurve* target = self->targets[i];
        if (!target) {
            if (!outRotation)
                continue;
            Vu0::Set(angles, Vu0::Q(owner ? owner->initialAngles : g_zeroVector));
        } else {
            // When to play the curve, as in EvaluateBlendedPositionCurve.
            f32 targetTime, targetSpeed;
            if (!sequence) {
                f32 length = entry->clip->length;
                targetSpeed = length / blend->length;
                targetTime = phase * length;
            } else {
                BlendKeyRange* range = &((BlendKeyRange*)((u8*)entry + sequence->rangeOffset))[rangeIndex];
                targetSpeed = range->length;
                targetTime = range->start + phase * targetSpeed;
                if (entry->clip->length < targetTime)
                    targetTime -= entry->clip->length;
                targetSpeed = targetSpeed / sequence->ranges[rangeIndex].length;
            }
            target->vt->get(target, owner, flags, outRotation ? &angles : NULL, outSpin ? &rate : NULL, targetTime, targetSpeed * scale);
            if (outSpin)
                Vu0::Q(rateSum) = Vu0::MulAddX(Vu0::Q(rateSum), Vu0::Q(rate), Vu0::ScalarAt(entry->weight));
        }
        if (!outRotation)
            continue;
        if (self->multiplyRotations) {
            if (totalWeight == 0.0f) {
                BuildEulerRotationMatrix((f32*)&angles, (f32*)outRotation);
            } else {
                Vec4 axis;
                Mat3 entryRotation;
                Mat3 turn;
                f32 angle;
                BuildEulerRotationMatrix((f32*)&angles, (f32*)&entryRotation);
                // Turn from this curve's rotation toward the blend so far by the weight so far's
                // share of the new total.
                MultiplyTransposedByMatrix3x3(&entryRotation, outRotation, &turn);
                MatrixToAxisAngle(&turn, &angle, &axis);
                BuildAxisAngleMatrix(&axis, angle * totalWeight / (totalWeight + entry->weight), &turn);
                MulRotationRowsOnce(outRotation, turn, entryRotation);
            }
            totalWeight += entry->weight;
        } else {
            Vu0::Q(angleSum) = Vu0::MulAddX(Vu0::Q(angleSum), Vu0::Q(angles), Vu0::ScalarAt(entry->weight));
        }
    }
    if (outRotation && !self->multiplyRotations)
        BuildEulerRotationMatrix((f32*)&angleSum, (f32*)outRotation);
    if (outSpin)
        ConvertEulerRatesToSpin((Vec3*)&angleSum, (Vec3*)&rateSum, (Vec3*)outSpin);
    if (owner)
        ((RotationToldFn)owner->desc02()->applyFrameOffsetToPose)(owner, outRotation, outSpin);
}

// ReleasePoseSource flags: hand the owner the constrained current velocity / spin.
enum {
    RELEASE_KEEP_VELOCITY = 1,
    RELEASE_KEEP_SPIN = 2,
};
// Below this length a vector (or angle) counts as zero.
#define POSE_EPSILON 1e-4f

// Evaluates a weighted blend of the tracks' chain-twist curves (kind 3, the curve a combined
// track's chain twist gets) at the blend's time, each item's curve played at its own time as in
// EvaluateBlendedPositionCurve: outAngle gets the blended angle and outSlope the weighted sum of
// the slopes; either may be null. The angle is a running weighted mean on the circle: item k moves
// the mean toward its own angle by w_k / (W + w_k) of the wrapped difference (W the weights before
// it; the first item's angle is taken as it is), and the mean is wrapped again, so angles either
// side of +-pi average across it. A missing target stands in with the owner's link record angle.
void EvaluateAngleBlendCurve(AngleBlendScalarCurve* self, PlacedObject* owner, s32 flags, f32* outAngle, f32* outSlope, f32 time, f32 scale)
{
    f32 slopeSum = 0.0f;
    f32 angle = 0.0f;
    f32 value;
    f32 slope;
    f32 rangeTime;
    f32* valueOut;
    f32* slopeOut;
    if (outAngle) {
        valueOut = &value;
    } else {
        value = 0.0f;
        valueOut = NULL;
    }
    if (outSlope) {
        slopeOut = &slope;
    } else {
        slope = 0.0f;
        slopeOut = NULL;
    }
    BlendSequence* sequence = self->sequence;
    BlendConfig* blend = self->blend;
    f32 totalWeight = 0.0f;
    f32 phase;
    s32 rangeIndex;
    // How far through the blend: its whole length, or the current range of its cycle.
    if (!sequence) {
        phase = time / blend->length;
    } else {
        rangeIndex = FindCyclicRangeIndex(time, blend->length, sequence->rangeCount, sequence->ranges, &rangeTime);
        phase = rangeTime / sequence->ranges[rangeIndex].length;
    }
    // Blend each weighted curve's angle into the running mean by its share of the weight.
    for (s32 i = 0; i < blend->itemCount; i++) {
        BlendEntry* entry = (BlendEntry*)(blend->items + i * blend->itemStride);
        if (entry->weight == 0.0f)
            continue;
        ScalarCurve* target = self->targets[i];
        if (!target) {
            if (owner) {
                f32 turn = WrapAngle(((LinkRecord*)owner->linkRecord)->angle - angle);
                angle += turn * entry->weight / (totalWeight + entry->weight);
            }
        } else {
            f32 targetTime, targetSpeed;
            if (!sequence) {
                f32 length = entry->clip->length;
                targetSpeed = length / blend->length;
                targetTime = phase * length;
            } else {
                // This record's (start, length) range for the current range of the cycle.
                BlendKeyRange* range = &((BlendKeyRange*)((u8*)entry + sequence->rangeOffset))[rangeIndex];
                targetSpeed = range->length;
                targetTime = range->start + phase * targetSpeed;
                if (entry->clip->length < targetTime)
                    targetTime -= entry->clip->length;
                targetSpeed = targetSpeed / sequence->ranges[rangeIndex].length;
            }
            target->vt->eval(target, owner, targetTime, targetSpeed * scale, flags, valueOut, slopeOut);
            if (totalWeight == 0.0f) {
                angle = value;
            } else {
                f32 turn = WrapAngle(WrapAngle(value) - angle);
                angle += turn * entry->weight / (totalWeight + entry->weight);
            }
            slopeSum += entry->weight * slope;
        }
        totalWeight += entry->weight;
        angle = WrapAngle(angle);
    }
    if (outAngle)
        *outAngle = angle;
    if (outSlope)
        *outSlope = slopeSum;
}

// Evaluates a weighted blend of morph channel curves (kind 4, one per channel index of a combined
// track) at the blend's time, each item's curve played at its own time as in
// EvaluateBlendedPositionCurve: outValue gets the weighted sum of the values (a missing target
// stands in with the owner's defaultValues[index]) and outSlope the weighted sum of the slopes;
// either may be null.
void EvaluateValueBlendCurve(ValueBlendScalarCurve* self, PlacedObject* owner, s32 flags, f32* outValue, f32* outSlope, f32 time, f32 scale)
{
    f32 slopeSum = 0.0f;
    f32 valueSum = 0.0f;
    f32 value;
    f32 slope;
    f32 rangeTime;
    f32* valueOut;
    f32* slopeOut;
    if (outValue) {
        valueOut = &value;
    } else {
        value = 0.0f;
        valueOut = NULL;
    }
    if (outSlope) {
        slopeOut = &slope;
    } else {
        slope = 0.0f;
        slopeOut = NULL;
    }
    BlendSequence* sequence = self->sequence;
    BlendConfig* blend = self->blend;
    f32 phase;
    s32 rangeIndex;
    // How far through the blend: its whole length, or the current range of its cycle.
    if (!sequence) {
        phase = time / blend->length;
    } else {
        rangeIndex = FindCyclicRangeIndex(time, blend->length, sequence->rangeCount, sequence->ranges, &rangeTime);
        phase = rangeTime / sequence->ranges[rangeIndex].length;
    }
    // Add each weighted curve at its own time, scaled to its own length (or range).
    for (s32 i = 0; i < blend->itemCount; i++) {
        BlendEntry* entry = (BlendEntry*)(blend->items + i * blend->itemStride);
        if (entry->weight == 0.0f)
            continue;
        ScalarCurve* target = self->targets[i];
        if (!target) {
            if (owner)
                valueSum += entry->weight * owner->defaultValues[self->index];
        } else {
            f32 targetTime, targetSpeed;
            if (!sequence) {
                f32 length = entry->clip->length;
                targetSpeed = length / blend->length;
                targetTime = phase * length;
            } else {
                // This record's (start, length) range for the current range of the cycle.
                BlendKeyRange* range = &((BlendKeyRange*)((u8*)entry + sequence->rangeOffset))[rangeIndex];
                targetSpeed = range->length;
                targetTime = range->start + phase * targetSpeed;
                if (entry->clip->length < targetTime)
                    targetTime -= entry->clip->length;
                targetSpeed = targetSpeed / sequence->ranges[rangeIndex].length;
            }
            target->vt->eval(target, owner, targetTime, targetSpeed * scale, flags, valueOut, slopeOut);
            valueSum += entry->weight * value;
            slopeSum += entry->weight * slope;
        }
    }
    if (outValue)
        *outValue = valueSum;
    if (outSlope)
        *outSlope = slopeSum;
}

// Allocates a position curve of the given kind (0 per-axis curves, 1 keyed vectors, 2 a blend)
// and sets its method table; null for any other kind.
PositionCurve* CreatePositionCurve(s32 kind)
{
    PositionCurve* curve;
    switch (kind) {
    case 0:
        curve = (PositionCurve*)AllocateZeroedFrontMemory(sizeof(AxisPositionCurve));
        curve->vt = &g_positionCurveKind0Methods;
        break;
    case 1:
        curve = (PositionCurve*)AllocateZeroedFrontMemory(sizeof(VectorKeyPositionCurve));
        curve->vt = &g_positionCurveKind1Methods;
        break;
    case 2:
        curve = (PositionCurve*)AllocateZeroedFrontMemory(sizeof(BlendedPositionCurve));
        curve->vt = &g_positionCurveKind2Methods;
        break;
    default:
        curve = NULL;
        break;
    }
    if (curve != NULL) {
        curve->kind = kind;
    }
    return curve;
}

// Allocates a rotation curve of the given kind (0 per-axis angle curves, 1 keyed, 2 a blend) and
// sets its method table; null for any other kind.
RotationCurve* CreateRotationCurve(s32 kind)
{
    RotationCurve* curve;
    switch (kind) {
    case 0:
        curve = (RotationCurve*)AllocateZeroedFrontMemory(sizeof(AxisRotationCurve));
        curve->vt = &g_rotationCurveKind0Methods;
        break;
    case 1:
        curve = (RotationCurve*)AllocateZeroedFrontMemory(sizeof(KeyedRotationCurve));
        curve->vt = &g_rotationCurveKind1Methods;
        break;
    case 2:
        curve = (RotationCurve*)AllocateZeroedFrontMemory(sizeof(BlendedRotationCurve));
        curve->vt = &g_rotationCurveKind2Methods;
        break;
    default:
        curve = NULL;
        break;
    }
    if (curve) {
        curve->kind = kind;
    }
    return curve;
}

// Allocates a scale curve of the given kind (0 per-axis curves, 1 keyed) and sets its method
// table; null for any other kind.
ScaleCurve* CreateScaleCurve(s32 kind)
{
    ScaleCurve* curve;
    switch (kind) {
    case 0:
        curve = (ScaleCurve*)AllocateZeroedFrontMemory(sizeof(AxisScaleCurve));
        curve->vt = &g_scaleCurveKind0Methods;
        break;
    case 1:
        curve = (ScaleCurve*)AllocateZeroedFrontMemory(sizeof(KeyedScaleCurve));
        curve->vt = &g_scaleCurveKind1Methods;
        break;
    default:
        curve = NULL;
        break;
    }
    if (curve != NULL) {
        curve->kind = kind;
    }
    return curve;
}

// Allocates a scalar curve of the given kind (0 tangent keys, 1 control points, 2 linear keys,
// 3 an angle blend, 4 a value blend) and sets its method table; null for any other kind.
ScalarCurve* CreateScalarCurve(u32 kind)
{
    ScalarCurve* curve;
    switch (kind) {
    case 0:
        curve = (ScalarCurve*)AllocateZeroedFrontMemory(sizeof(HermiteScalarCurve));
        curve->vt = &g_scalarCurveKind0Methods;
        break;
    case 1:
        curve = (ScalarCurve*)AllocateZeroedFrontMemory(sizeof(BezierScalarCurve));
        curve->vt = &g_scalarCurveKind1Methods;
        break;
    case 3:
        curve = (ScalarCurve*)AllocateZeroedFrontMemory(sizeof(AngleBlendScalarCurve));
        curve->vt = &g_scalarCurveKind3Methods;
        break;
    case 4:
        curve = (ScalarCurve*)AllocateZeroedFrontMemory(sizeof(ValueBlendScalarCurve));
        curve->vt = &g_scalarCurveKind4Methods;
        break;
    case 2:
        curve = (ScalarCurve*)AllocateZeroedFrontMemory(sizeof(LinearScalarCurve));
        curve->vt = &g_scalarCurveKind2Methods;
        break;
    default:
        curve = NULL;
    }
    if (curve)
        curve->kind = kind;
    return curve;
}

// Takes a zeroed slot from the world's pose source pool, sets its method table and initializes it
// for the owner.
Attachment* CreatePoseSource(World* world, PlacedObject* owner, const AttachmentMethods* table)
{
    Attachment* source = (Attachment*)PopZeroedFreeSlot(&world->attachmentPool);
    source->vt = table;
    table->init(source, owner);
    return source;
}

// Creates an owner-type pose source on the given world and owner and copies this one into it.
Attachment* ClonePoseSource(Attachment* self, World* world, PlacedObject* owner)
{
    Attachment* source = CreatePoseSource(world, owner, &g_ownerPoseSourceMethods);
    source->vt->copy(source, self);
    return source;
}

// Copies a pose source's whole record over this one, keeping this one's list links and owner.
void CopyPoseSource(Attachment* self, Attachment* src)
{
    AttachmentListLink savedLink = self->link;
    PlacedObject* savedOwner = self->owner;
    CopyMemory(self, src, g_currentWorld->attachmentPool.size);
    self->link = savedLink;
    self->owner = savedOwner;
}

// Sets the owner and puts all four mode bytes at POSE_SOURCE_MODE_UNSET.
void InitPoseSource(Attachment* self, PlacedObject* owner)
{
    s8 unset = POSE_SOURCE_MODE_UNSET;
    self->owner = owner;
    self->matrixMode = unset;
    self->valueMode = POSE_SOURCE_MODE_UNSET;
    self->rotationMode = unset;
    self->positionMode = unset;
}

// Removes the pose source from its owner's list and lets the owner choose its active attachments
// again; if it was the position (or orientation) attachment and is not any more, and the flags ask
// for it, the owner keeps moving at its current velocity (or spin) constrained by its anchor for a
// collider, or stops for another object. The slot goes back to the world's pool.
void ReleasePoseSource(Attachment* self, s32 flags)
{
    PlacedObject* owner = self->owner;
    Vec4 constrained;
    RemoveFromList(&owner->attachments, self);
    Attachment* positionSource = owner->positionAttachment;
    Attachment* orientationSource = owner->orientationAttachment;
    owner->desc02()->chooseActiveAttachments(owner);
    if (self == positionSource && owner->positionAttachment == NULL && (flags & RELEASE_KEEP_VELOCITY) != 0) {
        if ((owner->desc->flags & CLASS_FLAG_COLLIDER) != 0) {
            ConstrainColliderVector(owner, &((Collider*)owner)->linearAnchor, &owner->velocity, &constrained, 0);
            owner->desc02()->setVelocity(owner, &constrained);
        } else {
            SetPlacedObjectVelocity(owner, &g_zeroVector);
        }
    }
    if (self == orientationSource && owner->orientationAttachment == NULL && (flags & RELEASE_KEEP_SPIN) != 0) {
        if ((owner->desc->flags & CLASS_FLAG_COLLIDER) != 0) {
            ConstrainColliderVector(owner, &((Collider*)owner)->angularAnchor, &owner->angularVelocity, &constrained, 0);
            owner->desc02()->setSpin(owner, &constrained);
        } else {
            SetPlacedObjectSpin(owner, &g_zeroVector);
        }
    }
    PushFreeSlot(&owner->world->attachmentPool, self);
}

// Gives the owner's position and a zero velocity, then lets the owner adjust the position (its
// adjustAttachedPosition method) if it has that method.
void GetOwnerPosition(Attachment* self, Vec4* outPosition, Vec4* outVelocity)
{
    *outPosition = self->owner->initialPos;
    *outVelocity = g_zeroVector;
    if (self->owner->desc02()->adjustAttachedPosition != NULL) {
        ((PositionOutToldFn)self->owner->desc02()->adjustAttachedPosition)(self->owner, outPosition);
    }
}

// Gives the owner's orientation and a zero spin, then lets the owner adjust them (its
// applyFrameOffsetToPose method).
void GetOwnerRotation(Attachment* self, Mat3* outRotation, Vec4* outSpin)
{
    *outRotation = self->owner->initialRot;
    *outSpin = g_zeroVector;
    ((FrameOutToldFn)self->owner->desc02()->applyFrameOffsetToPose)(self->owner, outRotation, outSpin);
}

// Gives the owner's link record chain twist and a slope of 0.
void GetOwnerValue(Attachment* self, f32* outValue, f32* outSlope)
{
    LinkRecord* link = (LinkRecord*)self->owner->linkRecord;
    *outValue = link->initialAngle;
    *outSlope = 0.0f;
}

// Copies the identity matrix into out.
void GetIdentityMatrix(Attachment* self, Mat3* out)
{
    *out = g_identityMatrix;
}

// Gives entry index of the owner's animation values.
f32 GetOwnerIndexedValue(Attachment* self, s32 index)
{
    return self->owner->defaultValues[index];
}

// Picks the source's position and rotation modes from the owner: its own defaultPositionMode and
// defaultOrientationMode unless they are unset, else snap for a non-collider (or a collider whose
// anchor is in mode 3) and ramp otherwise.
void ChoosePoseSourceModes(Attachment* self)
{
    PlacedObject* owner = self->owner;
    Collider* collider = (owner->desc->flags & CLASS_FLAG_COLLIDER) ? (Collider*)owner : NULL;
    s8 positionMode = owner->defaultPositionMode;
    if (positionMode != POSE_SOURCE_MODE_UNSET) {
        self->positionMode = positionMode;
    } else if (collider == NULL || collider->linearAnchorMode == 3) {
        self->positionMode = POSE_SOURCE_MODE_SNAP;
    } else {
        self->positionMode = POSE_SOURCE_MODE_RAMP;
    }
    s8 rotationMode = owner->defaultOrientationMode;
    if (rotationMode != POSE_SOURCE_MODE_UNSET) {
        self->rotationMode = rotationMode;
    } else if (collider == NULL || collider->angularAnchorMode == 3) {
        self->rotationMode = POSE_SOURCE_MODE_SNAP;
    } else {
        self->rotationMode = POSE_SOURCE_MODE_RAMP;
    }
}

// Sets the owner's position and velocity (when this is its position attachment) and its rotation
// and spin (when it is its orientation attachment) from the pose source at once, if force is set or
// the mode is snap.
void ApplyPoseSource(Attachment* self, s32 force)
{
    PoseLocals pose;
    PlacedObject* owner = self->owner;

    if (self == owner->positionAttachment) {
        if (force != 0 || self->positionMode == POSE_SOURCE_MODE_SNAP) {
            self->vt->getPos(self, 0.0f, &pose.pos, &pose.vec);
            owner->desc02()->setPosition(owner, &pose.pos);
            owner->desc02()->setVelocity(owner, &pose.vec);
        }
    }
    if (self == owner->orientationAttachment) {
        if (force != 0 || self->rotationMode == POSE_SOURCE_MODE_SNAP) {
            self->vt->getRot(self, 0.0f, &pose.rot, &pose.pos);
            owner->desc02()->setRotation(owner, &pose.rot);
            owner->desc02()->setSpin(owner, &pose.pos);
        }
    }
}

// Computes in out the acceleration that pulls the owner's position toward targetPos and its
// velocity toward targetVelocity: a spring term along the offset (quadratic coefficients from positionSpring, as
// k2*len + k1 + k0/len) and a damping term on the velocity difference (coefficients of velocitySpring,
// limited by 1 over the frame time).
void ComputePositionSpringAcceleration(PlacedObject* self, f32 dt, Vec4* targetPos, Vec4* targetVelocity, Vec4* out)
{
    Vec4 force = g_zeroVector;
    Vec4 offset;
    f32* spring = self->positionSpring->gains;
    f32* damping;
    if (spring != NULL) {
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*targetPos), Vu0::Q(self->pos));
        f32 len = Vu0::ToFloat(Vu0::Length(Vu0::Q(offset)));
        if (POSE_EPSILON < len) {
            f32 strength = spring[2] * len + spring[1] + spring[0] / len;
            Vu0::Q(force) = Vu0::MulX(Vu0::Q(offset), Vu0::Scalar(strength));
        }
    }
    damping = self->velocitySpring->gains;
    if (damping != NULL) {
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*targetVelocity), Vu0::Q(self->velocity));
        f32 len = Vu0::ToFloat(Vu0::Length(Vu0::Q(offset)));
        if (POSE_EPSILON < len) {
            f32 strength = damping[2] * len + damping[1] + damping[0] / len;
            f32 limit = 1.0f / dt;
            if (limit < strength) {
                strength = limit;
            }
            Vu0::Q(force) = Vu0::MulAddX(Vu0::Q(force), Vu0::Q(offset), Vu0::Scalar(strength));
        }
    }
    *out = force;
}

// Moves the owner's position toward what the pose source gives, once per frame, by the position
// mode: snap and settled copy it; spring integrates a spring acceleration; the ramp modes move
// toward it with a speed limited by the position ramp (ramp-by-end must also arrive by the end
// time) and settle once there; the timed blend follows a Hermite segment that ends exactly at the
// end time.
void ApplyPoseSourcePosition(TrackFollowAttachment* self)
{
    PlacedObject* owner = self->owner;
    f32 dt;
    f32 now;
    Vec4 sourcePos;
    Vec4 sourceVelocity;
    // The owner's clock: the frame-step clock or the game clock.
    if (owner->frameStepClock != 0) {
        dt = g_gameClock.step;
    } else {
        dt = g_gameClock.dt;
    }
    if (owner->frameStepClock != 0) {
        now = g_gameClock.elapsed;
    } else {
        now = g_gameClock.time;
    }
    self->vt->getPos(self, 0.0f, &sourcePos, &sourceVelocity);
    switch (self->positionMode) {
    // Snap to the source.
    case POSE_SOURCE_MODE_SNAP:
    case POSE_SOURCE_MODE_SETTLED:
        owner->pos = sourcePos;
        owner->velocity = sourceVelocity;
        break;
    // Spring toward the source: pos += v*dt + a*dt^2/2, v += a*dt.
    case POSE_SOURCE_MODE_SPRING: {
        Vec4 accel;
        ComputePositionSpringAcceleration(owner, dt, &sourcePos, &sourceVelocity, &accel);
        Vu0::Q(accel) = Vu0::Add(Vu0::Q(accel), Vu0::Q(owner->acceleration));
        Vu0::Q(owner->pos) = Vu0::MulAddX2WeightFirst(Vu0::Vec::Of(owner->pos), Vu0::Vec::Scalar(dt), Vu0::Vec::Of(owner->velocity), Vu0::Vec::Scalar(dt * (dt * 0.5f)), Vu0::Vec::Of(accel)).q;
        Vu0::Q(owner->velocity) = Vu0::MulAddX(Vu0::Vec::Of(owner->velocity), Vu0::Vec::Of(accel), Vu0::Vec::Scalar(dt)).q;
        break;
    }
    // Close the distance at a ramped speed (on top of the source's own speed along it); ramp-by-end
    // also keeps pace to arrive by the end time.
    case POSE_SOURCE_MODE_RAMP:
    case POSE_SOURCE_MODE_RAMP_BY_END:
    case POSE_SOURCE_MODE_RAMP_HOLD: {
        Vec4 offset;
        Vec4 dir;
        Vec4 sideVelocity;
        RampProfile ramp;
        f32 speed;
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(sourcePos), Vu0::Q(owner->pos));
        Vu0::Q(dir) = Vu0::Q(offset);
        // The unit direction to the source (+x when already there).
        Vu0::Vec fallback = Vu0::Vec::Of(g_unitXVector);
        Vu0::Vec len = Vu0::Length(Vu0::Vec::Of(offset));
        f32 dist = Vu0::ToFloat(len.q);
        Vu0::Vec direction;
        if (dist < POSE_EPSILON) {
            direction = fallback;
        } else {
            direction = Vu0::DivX(Vu0::Vec::Of(offset), len);
        }
        Vu0::Q(dir) = direction.q;
        f32 alongSpeed = SplitVectorAlongAxis(&sourceVelocity, &dir, NULL, &sideVelocity);
        // The owner's position ramp, raised by the source's own speed along the way.
        ramp.maxSpeed = owner->positionRamp->maxSpeed + alongSpeed;
        ramp.endSpeed = owner->positionRamp->endSpeed + alongSpeed;
        ramp.rampTime = owner->positionRamp->rampTime;
        f32 reach = ApproachValueWithRamp(0.0f, dist, dt, &ramp, &speed);
        if (self->positionMode == POSE_SOURCE_MODE_RAMP_BY_END) {
            // At least the share of the distance that arrives on time.
            f32 end = self->endTime;
            f32 minReach;
            if (now < end) {
                minReach = dist * dt / (end - now + dt);
            } else {
                minReach = dist;
            }
            if (reach < minReach) {
                reach = minReach;
                speed = reach / dt;
            }
        }
        if (dist <= reach) {
            owner->pos = sourcePos;
            owner->velocity = sourceVelocity;
            if (self->positionMode != POSE_SOURCE_MODE_RAMP_HOLD) {
                self->positionMode = POSE_SOURCE_MODE_SETTLED;
            }
        } else {
            Vu0::Q(owner->pos) = Vu0::MulAddX(Vu0::Vec::Of(owner->pos), Vu0::Vec::Of(dir), Vu0::Vec::Scalar(reach)).q;
            Vu0::Q(owner->velocity) = Vu0::MulAddX(Vu0::Vec::Of(sideVelocity), Vu0::Vec::Of(dir), Vu0::Vec::ScalarAt(speed)).q;
        }
        break;
    }
    // Hermite blend arriving exactly at the end time; past it, run on at the source's velocity.
    case POSE_SOURCE_MODE_TIMED_BLEND: {
        f32 end = self->endTime;
        f32 left = end - now;
        if (left < dt) {
            Vec4 overshoot;
            Vu0::Q(overshoot) = Vu0::FromFloat(now + dt - end);
            Vu0::Q(owner->pos) = Vu0::MulAddX(Vu0::Q(sourcePos), Vu0::Q(sourceVelocity), Vu0::Q(overshoot));
            owner->velocity = sourceVelocity;
        } else {
            Vec4 endPos;
            Vec4 endVelocity;
            EvaluateHermiteVectorSegment(left, dt, 1.0f, &owner->pos, &owner->velocity, &sourcePos, &sourceVelocity, &endPos, &endVelocity, NULL);
            owner->pos = endPos;
            owner->velocity = endVelocity;
        }
        break;
    }
    }
}

// Computes in out the angular acceleration that pulls the owner's rotation toward the target
// rotation and spin: a spring term along the axis of the remaining rotation (a quadratic in the
// angle with the coefficients of rotationSpring) and a damping term toward the target's spin (coefficients of
// spinSpring, limited by 1 over the frame time).
void ComputeRotationSpringAcceleration(PlacedObject* self, f32 dt, Mat3* targetRot, Vec4* targetSpin, Vec4* out)
{
    Vec4 force = g_zeroVector;
    if (self->rotationSpring != NULL) {
        Mat3 turn;
        Vec4 axis;
        f32 angle;
        MultiplyTransposedByMatrix3x3(&self->rot, targetRot, &turn);
        MatrixToAxisAngle(&turn, &angle, &axis);
        if (POSE_EPSILON < angle) {
            f32* spring = self->rotationSpring->gains;
            f32 strength = spring[2] * angle * angle + spring[1] * angle + spring[0];
            Vu0::Q(force) = Vu0::MulX(Vu0::Q(axis), Vu0::Scalar(strength));
        }
    }
    if (self->spinSpring != NULL) {
        Vec4 offset;
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*targetSpin), Vu0::Q(self->angularVelocity));
        f32 len = Vu0::ToFloat(Vu0::Length(Vu0::Q(offset)));
        if (POSE_EPSILON < len) {
            f32* spring = self->spinSpring->gains;
            f32 strength = spring[2] * len + spring[1] + spring[0] / len;
            f32 limit = 1.0f / dt;
            if (limit < strength) {
                strength = limit;
            }
            Vu0::Q(force) = Vu0::MulAddX(Vu0::Q(force), Vu0::Q(offset), Vu0::Scalar(strength));
        }
    }
    *out = force;
}

// Moves the owner's rotation toward the pose source's orientation and spin (and its link record's
// chain twist toward the source's value) once per frame, by the rotation mode: snap and settled
// copy; spring integrates a spring acceleration; the ramp modes turn at a rate limited by the
// rotation ramp (ramp-by-end must arrive by the end time) and settle once there; the timed blend
// ends exactly at the end time.
void ApplyPoseSourceRotation(Attachment* self)
{
    PlacedObject* owner = self->owner;
    f32 dt;
    f32 now;
    Mat3 sourceRot;
    Vec4 sourceSpin;
    f32 value;
    f32 slope;
    s32 hasValue;
    // The owner's clock, the source's rotation and spin, and the source's chain twist when the
    // owner's link record poses a two-segment chain.
    if (owner->frameStepClock != 0) {
        dt = g_gameClock.step;
    } else {
        dt = g_gameClock.dt;
    }
    if (owner->frameStepClock != 0) {
        now = g_gameClock.elapsed;
    } else {
        now = g_gameClock.time;
    }
    self->vt->getRot(self, 0.0f, &sourceRot, &sourceSpin);
    if (owner->linkRecord != NULL && (owner->linkRecord->flags & LINK_TWO_SEGMENT_CHAIN)) {
        self->vt->getValue(self, &value, &slope);
        hasValue = 1;
    } else {
        hasValue = 0;
    }
    switch (self->rotationMode) {
    // Snap to the source.
    case POSE_SOURCE_MODE_SNAP:
    case POSE_SOURCE_MODE_SETTLED:
        owner->rot = sourceRot;
        owner->angularVelocity = sourceSpin;
        if (hasValue) {
            owner->linkRecord->angle = value;
            owner->linkRecord->angleSlope = slope;
        }
        break;
    // Spring toward the source: turn by w*dt + a*dt^2/2, w += a*dt.
    case POSE_SOURCE_MODE_SPRING: {
        Vec4 accel;
        Vec4 step;
        Mat3 turn;
        ComputeRotationSpringAcceleration(owner, dt, &sourceRot, &sourceSpin, &accel);
        Vu0::Q(accel) = Vu0::Add(Vu0::Q(accel), Vu0::Q(owner->angularAcceleration));
        Vu0::Vec dtScalar;
        dtScalar.q = Vu0::ScalarInGpr(dt);
        Vu0::Q(step) = Vu0::MulXSum(Vu0::Vec::Of(owner->angularVelocity), dtScalar, Vu0::Vec::Of(accel), Vu0::Vec::Scalar(dt * (dt * 0.5f))).q;
        BuildRotationFromVector((Vec4*)&step, (Mat3*)&turn);
        MulRotationIntoRotX(owner, turn, owner->rot);
        OrthonormalizeMatrix(&owner->rot);
        Vu0::Q(owner->angularVelocity) = Vu0::MulAddX(Vu0::Vec::Of(owner->angularVelocity), Vu0::Vec::Of(accel), Vu0::Vec::ScalarInGpr(dt)).q;
        if (hasValue) {
            owner->linkRecord->angle = ApproachValueWithRamp(owner->linkRecord->angle, value, dt, owner->rotationRamp, &owner->linkRecord->angleSlope);
        }
        break;
    }
    // Turn at a ramped rate (ramp-by-end keeps pace to arrive by the end time); settle once both
    // the rotation and the chain twist arrive.
    case POSE_SOURCE_MODE_RAMP:
    case POSE_SOURCE_MODE_RAMP_BY_END:
    case POSE_SOURCE_MODE_RAMP_HOLD: {
        Mat3 turn;
        Vec4 axis;
        Vec4 sideSpin;
        RampProfile ramp;
        f32 angle;
        f32 rate;
        s32 settle = 0;
        MultiplyTransposedByMatrix3x3(&owner->rot, &sourceRot, &turn);
        MatrixToAxisAngle(&turn, &angle, &axis);
        f32 alongRate = SplitVectorAlongAxis(&sourceSpin, &axis, NULL, &sideSpin);
        // The owner's rotation ramp, raised by the source's own turning rate about the axis.
        ramp.maxSpeed = owner->rotationRamp->maxSpeed + alongRate;
        ramp.endSpeed = owner->rotationRamp->endSpeed + alongRate;
        ramp.rampTime = owner->rotationRamp->rampTime;
        f32 reach = ApproachValueWithRamp(0.0f, angle, dt, &ramp, &rate);
        if (self->rotationMode == POSE_SOURCE_MODE_RAMP_BY_END) {
            // At least the share of the angle that arrives on time.
            f32 end = ((TrackFollowAttachment*)self)->endTime;
            f32 minReach;
            if (now < end) {
                minReach = angle * dt / (end - now + dt);
            } else {
                minReach = angle;
            }
            if (reach < minReach) {
                reach = minReach;
                rate = reach / dt;
            }
        }
        if (angle <= reach) {
            owner->rot = sourceRot;
            owner->angularVelocity = sourceSpin;
            settle = self->rotationMode != POSE_SOURCE_MODE_RAMP_HOLD;
        } else {
            BuildAxisAngleMatrix(&axis, reach, &turn);
            MulRotationIntoRotX(owner, turn, owner->rot);
            OrthonormalizeMatrix(&owner->rot);
            Vu0::Q(owner->angularVelocity) = Vu0::MulAddX(Vu0::Q(sideSpin), Vu0::Q(axis), Vu0::ScalarAt(rate));
        }
        if (hasValue) {
            owner->linkRecord->angle = ApproachValueWithRamp(owner->linkRecord->angle, value, dt, owner->rotationRamp, &owner->linkRecord->angleSlope);
            if (owner->linkRecord->angle != value) {
                settle = 0;
            }
        }
        if (settle) {
            self->rotationMode = POSE_SOURCE_MODE_SETTLED;
        }
        break;
    }
    // Blend arriving exactly at the end time; past it, run on at the source's spin.
    case POSE_SOURCE_MODE_TIMED_BLEND: {
        f32 left = ((TrackFollowAttachment*)self)->endTime - now;
        if (left <= dt) {
            // Is the source still?
            s32 still = 0;
            if (__builtin_fabsf(Vu0::ToFloatMoved(Vu0::Q(sourceSpin))) < POSE_EPSILON
                && __builtin_fabsf(Vu0::ToFloatY(Vu0::Q(sourceSpin))) < POSE_EPSILON
                && __builtin_fabsf(Vu0::ToFloatZ(Vu0::Q(sourceSpin))) < POSE_EPSILON) {
                still = 1;
            }
            if (still) {
                // The source is not turning: take its rotation as it is.
                owner->rot = sourceRot;
                owner->angularVelocity = g_zeroVector;
            } else {
                // Turn the source's rotation on by its spin for the time overshot.
                Vec4 step;
                Mat3 turn;
                Vu0::Q(step) = Vu0::MulX(Vu0::Q(sourceSpin), Vu0::Scalar(now + dt - ((TrackFollowAttachment*)self)->endTime));
                BuildRotationFromVector((Vec4*)&step, (Mat3*)&turn);
                MulRotationIntoRotMatFirst(owner, turn, sourceRot);
                owner->angularVelocity = sourceSpin;
            }
            if (hasValue) {
                owner->linkRecord->angle = value;
                owner->linkRecord->angleSlope = 0.0f;
            }
        } else {
            Mat3 turn;
            Vec4 spin;
            BlendRotationsWithSpin(left, dt, 1.0f, &owner->rot, &owner->angularVelocity, &sourceRot, &sourceSpin, &turn, &spin, 0);
            owner->rot = turn;
            owner->angularVelocity = spin;
            if (hasValue) {
                EvaluateHermiteSegment(left, dt, 1.0f, owner->linkRecord->angle, owner->linkRecord->angleSlope, value, slope, &owner->linkRecord->angle, &owner->linkRecord->angleSlope, NULL);
            }
        }
        break;
    }
    }
}

// Reads the value at index from the pose source and writes it into the owner's value array: snap
// stores it directly, ramp eases the stored value toward it with the value ramp profile.
void ApplyPoseSourceIndexedValue(Attachment* self, s32 index)
{
    f32 target = self->vt->getIndexed(self, index);
    switch (self->valueMode) {
    case POSE_SOURCE_MODE_SNAP:
        self->owner->currentValues[index] = target;
        break;
    case POSE_SOURCE_MODE_RAMP: {
        f32 current = self->owner->currentValues[index];
        f32 dt = self->owner->frameStepClock ? g_frameStep : g_frameDt;
        self->owner->currentValues[index] = ApproachValueWithRamp(current, target, dt, (RampProfile*)g_valueRampProfile, NULL);
        break;
    }
    }
}

// Gives the object's position and velocity t seconds ahead: its own if t is 0, the position
// attachment's if it has one, else the plain linear extrapolation pos + velocity * t.
void GetPlacedObjectPositionAt(PlacedObject* self, f32 t, Vec4* pos, Vec4* velocity)
{
    Vec4 ahead;
    Attachment* source = self->positionAttachment;
    if (t == 0.0f) {
        *pos = self->pos;
        *velocity = self->velocity;
    } else if (source) {
        source->vt->getPos(source, t, pos, velocity);
    } else {
        u128 current = Vu0::Q(self->velocity);
        Vu0::Q(ahead) = Vu0::FromFloat(t);
        Vu0::Q(*velocity) = current;
        Vu0::Q(*pos) = Vu0::Add(Vu0::Q(self->pos), Vu0::MulX(current, Vu0::Q(ahead)));
    }
}

// Gives the placed object's rotation and spin at t seconds from now: now if t is zero, from its
// orientation attachment if it has one, otherwise by turning the current rotation by its spin times
// t.
void GetPlacedObjectRotationAt(PlacedObject* self, f32 t, Mat3* rot, Vec4* spin)
{
    Vec4 turn;
    Mat3 turnRotation;
    Vec4 ahead;
    Attachment* source = self->orientationAttachment;
    if (t == 0.0f) {
        *rot = self->rot;
        *spin = self->angularVelocity;
    } else if (source) {
        source->vt->getRot(source, t, rot, spin);
    } else {
        u128 current = Vu0::Q(self->angularVelocity);
        Vu0::Q(ahead) = Vu0::FromFloat(t);
        Vu0::Q(*spin) = current;
        Vu0::Q(turn) = Vu0::MulX(current, Vu0::Q(ahead));
        BuildRotationFromVector((Vec4*)&turn, (Mat3*)&turnRotation);
        MulRotationRowsIndexed(rot, turnRotation, self->rot);
    }
}

// Puts a settled position or rotation mode back to ramp, so the owner follows the source again.
void SettlePoseSourceModes(Attachment* self)
{
    if (self->positionMode == POSE_SOURCE_MODE_SETTLED) {
        self->positionMode = POSE_SOURCE_MODE_RAMP;
    }
    if (self->rotationMode == POSE_SOURCE_MODE_SETTLED) {
        self->rotationMode = POSE_SOURCE_MODE_RAMP;
    }
}

// Sets the pose source up as a copy of the owner's current position, orientation and animation
// values, with an identity matrix beside it.
void InitSnapshotPoseSource(OwnerSnapshotAttachment* self, PlacedObject* owner)
{
    InitPoseSource(self, owner);
    self->pos = owner->initialPos;
    self->rot = owner->initialRot;
    LinkRecord* link = (LinkRecord*)owner->linkRecord;
    if (link != NULL) {
        if (link->flags & LINK_TWO_SEGMENT_CHAIN) {
            self->value = link->initialAngle;
        }
    }
    self->matrix = g_identityMatrix;
    self->valueCount = owner->valueCount;
    self->values = owner->defaultValues;
}

// Gives the snapshot position and velocity, then lets the owner adjust them (its
// adjustAttachedPosition method) if it has that method.
void GetSnapshotPosition(OwnerSnapshotAttachment* self, Vec4* outPosition, Vec4* outVelocity)
{
    *outPosition = self->pos;
    *outVelocity = self->vec;
    PlacedObject* owner = self->owner;
    PositionToldFn fn = owner->desc02()->adjustAttachedPosition;
    if (fn != NULL) {
        fn(owner, outPosition, outVelocity);
    }
}

// Gives the snapshot orientation and spin, then lets the owner adjust them (its
// applyFrameOffsetToPose method).
void GetSnapshotRotation(OwnerSnapshotAttachment* self, Mat3* outRotation, Vec4* outSpin)
{
    *outRotation = self->rot;
    *outSpin = self->rotVec;
    PlacedObject* owner = self->owner;
    OrientationToldFn fn = (OrientationToldFn)owner->desc02()->applyFrameOffsetToPose;
    fn(owner, outRotation, outSpin);
}

// Gives the chain twist and slope saved in the snapshot.
void GetSnapshotValue(OwnerSnapshotAttachment* self, f32* outValue, f32* outSlope)
{
    *outValue = self->value;
    *outSlope = self->slope;
}

// Copies the snapshot's matrix (the identity set at init) into outMatrix.
void GetSnapshotMatrix(OwnerSnapshotAttachment* self, Mat3* outMatrix)
{
    *outMatrix = self->matrix;
}

// Gives entry index of the snapshot's animation values.
f32 GetSnapshotIndexedValue(OwnerSnapshotAttachment* self, s32 index)
{
    return self->values[index];
}

// Sets the pose source up to point at the owner's own position, orientation and animation values
// (and its link record's chain twist, with a zero slope, when it poses a two-segment chain)
// instead of copying them.
void InitLinkedPoseSource(OwnerPointerAttachment* self, PlacedObject* owner)
{
    InitPoseSource(self, owner);
    self->pos = &owner->initialPos;
    self->rot = &owner->initialRot;
    self->count = &owner->valueCount;
    self->vec = (Vec4*)&g_zeroVector;
    self->rotVec = (Vec4*)&g_zeroVector;
    self->values = owner->defaultValues;
    LinkRecord* link = (LinkRecord*)owner->linkRecord;
    if (link != NULL) {
        if (link->flags & LINK_TWO_SEGMENT_CHAIN) {
            self->slope = (f32*)&g_zeroVector;
            self->value = &link->initialAngle;
        }
    }
    self->ident = (Mat3*)&g_identityMatrix;
}

// Gives the linked position and velocity, then calls the owner's adjustAttachedPosition method
// if it has one.
void GetLinkedPosition(OwnerPointerAttachment* self, Vec4* outPosition, Vec4* outVelocity)
{
    *outPosition = *self->pos;
    *outVelocity = *self->vec;
    OwnerToldFn callback = (OwnerToldFn)self->owner->desc02()->adjustAttachedPosition;
    if (callback)
        callback(self->owner);
}

// Gives the linked orientation and spin, then lets the owner adjust them (its
// applyFrameOffsetToPose method).
void GetLinkedRotation(OwnerPointerAttachment* self, Mat3* outRotation, Vec4* outSpin)
{
    *outRotation = *self->rot;
    *outSpin = *self->rotVec;
    self->owner->desc02()->applyFrameOffsetToPose(self->owner, outRotation, outSpin);
}

// Gives the chain twist and slope, read through the linked pointers.
void GetLinkedValue(OwnerPointerAttachment* self, f32* outValue, f32* outSlope)
{
    *outValue = *self->value;
    *outSlope = *self->slope;
}

// Copies the linked matrix (the identity) into outMatrix.
void GetLinkedMatrix(OwnerPointerAttachment* self, Mat3* outMatrix)
{
    *outMatrix = *self->ident;
}

// Gives entry index of the owner's animation values, through the linked pointer.
f32 GetLinkedIndexedValue(OwnerPointerAttachment* self, s32 index)
{
    return self->values[index];
}

// Sets the pose source up with an identity rotation and an identity matrix.
void InitIdentityPoseSource(IdentityMatrixAttachment* self, PlacedObject* owner)
{
    InitPoseSource(self, owner);
    const Vec4* identity = g_identityMatrix.r;
    Vec4* rotRows = self->rot.r;
    Vec4* matrixRows = self->matrix.r;
    self->rot.r[0] = identity[0];
    rotRows[1] = identity[1];
    rotRows[2] = identity[2];
    self->matrix.r[0] = identity[0];
    matrixRows[1] = identity[1];
    matrixRows[2] = identity[2];
}

// The next pose source down the owner's attachment chain that gives this part of the pose (the
// mode field `mode` is set), or null when the chain ends (a mode of POSE_SOURCE_MODE_END_OF_CHAIN or the
// list's end) before one does.
static inline Attachment* FindNextGivingSource(Attachment* self, s8 Attachment::*mode)
{
    Attachment* next = self;
    while ((next = next->link.next) != NULL) {
        s8 nextMode = next->*mode;
        if (nextMode == POSE_SOURCE_MODE_END_OF_CHAIN) {
            next = NULL;
            break;
        }
        if (nextMode != POSE_SOURCE_MODE_UNSET)
            break;
    }
    return next;
}

// Gives the position and velocity at time t of the next pose source down the chain that gives a
// position (the owner's own if there is none), offset by this source's own position and velocity.
void GetIdentityPosePosition(OwnerSnapshotAttachment* self, f32 t, Vec4* pos, Vec4* velocity)
{
    Attachment* next = FindNextGivingSource(self, &Attachment::positionMode);
    if (next != NULL) {
        next->vt->getPos(next, t, pos, velocity);
    } else {
        GetOwnerPosition(self, pos, velocity);
    }
    Vu0::Q(*pos) = Vu0::Add(Vu0::Q(*pos), Vu0::Q(self->pos));
    Vu0::Q(*velocity) = Vu0::Add(Vu0::Q(*velocity), Vu0::Q(self->vec));
}

// Gives the rotation and spin of a pose source that stands on another one: the next source down
// the chain that gives a rotation (or the owner) is asked, the rotation is composed with this
// source's rotation, and the spin is turned by it and offset by this source's own spin.
void GetIdentityPoseRotation(OwnerSnapshotAttachment* self, f32 t, Mat3* rot, Vec4* spin)
{
    Attachment* next = FindNextGivingSource(self, &Attachment::rotationMode);
    if (next != NULL) {
        next->vt->getRot(next, t, rot, spin);
    } else {
        GetOwnerRotation(self, rot, spin);
    }
    MulRotationSetRows(rot, self->rot, *rot);
    Vu0::Q(*spin) = Vu0::Add(Vu0::RotateMembers(self->rot, Vu0::Q(*spin)), Vu0::Q(self->rotVec));
}

// Gives the value of the next pose source down the chain that gives a rotation (the owner's own
// value if there is none).
void GetNextPoseSourceValue(Attachment* self, f32* outValue, f32* outSlope)
{
    Attachment* next = FindNextGivingSource(self, &Attachment::rotationMode);
    if (next != NULL) {
        next->vt->getValue(next, outValue, outSlope);
    } else {
        GetOwnerValue(self, outValue, outSlope);
    }
}

// Gives the matrix of a pose source that stands on another one: the next source down the chain
// that gives a matrix (or the identity) is asked and the result is composed with this source's
// own matrix.
void GetIdentityPoseMatrix(OwnerSnapshotAttachment* self, Mat3* out)
{
    Mat3 base;
    Attachment* next = FindNextGivingSource(self, &Attachment::matrixMode);
    if (next != NULL) {
        next->vt->getMatrix(next, &base);
    } else {
        GetIdentityMatrix(NULL, &base);
    }
    MulRotationRowsOnce(out, self->matrix, base);
}

// The identity pose has no values: always 0.
f32 GetIdentityPoseIndexedValue(void)
{
    return 0.0f;
}

// Sets the aim pose source up: full tilt, sampling the position source a quarter second ahead.
void InitAimPoseSource(TiltValueAttachment* self, PlacedObject* owner)
{
    InitPoseSource(self, owner);
    self->tiltScale = 1.0f;
    self->sampleTime = 0.25f;
}

// Gives a rotation that points the owner along its velocity with up taken against gravity (the
// collider's or the world's), tilted toward the change in velocity of the position source over
// sampleTime seconds, scaled by tiltScale; the spin is zero.
void GetAimPoseRotation(TiltValueAttachment* self, Mat3* out, Vec4* spin)
{
    Vec4 up;
    Vec4 aheadVelocity;
    Vec4* upOut = &up;
    PlacedObject* owner = self->owner;
    Attachment* source = owner->positionAttachment;
    Vu0::Vec antiGravity;
    if ((owner->desc->flags & CLASS_FLAG_COLLIDER) != 0) {
        antiGravity = Vu0::MulX(Vu0::Vec::Of(((Collider*)owner)->gravity), Vu0::Vec::Scalar(-1.0f));
    } else {
        antiGravity = Vu0::MulX(Vu0::Vec::Of(owner->world->gravity), Vu0::Vec::Scalar(-1.0f));
    }
    Vu0::Q(*upOut) = antiGravity.q;
    // Lean up toward the acceleration the position source is about to give: up += tilt * dv / dt.
    if (source != NULL && self->sampleTime != 0.0f && self->tiltScale != 0.0f) {
        source->vt->getPos(source, self->sampleTime, NULL, &aheadVelocity);
        u128 tilt = Vu0::ScalarAt(self->tiltScale);
        Vu0::Q(up) = Vu0::MulAddX(Vu0::Q(up), Vu0::DivX(Vu0::Sub(Vu0::Q(aheadVelocity), Vu0::Q(owner->velocity)), Vu0::ScalarAt(self->sampleTime)), tilt);
    }
    BuildBasisFromXAndZHint(&owner->velocity, &up, out);
    *spin = g_zeroVector;
}

// Removes the track's pose source from its player's list, clears the player's driven pointer if it
// was this one, and releases it.
void ReleaseTrackPoseSource(TrackFollowAttachment* self, s32 flags)
{
    AnimationPlayer* player = self->player;
    RemoveFromList(&player->followers, self);
    if (player->driven == self) {
        player->driven = NULL;
    }
    ReleasePoseSource(self, flags);
}

// Copies a pose source over this track source, keeping its player and its link in the player's
// list of followers.
void CopyTrackPoseSource(TrackFollowAttachment* self, Attachment* src)
{
    AnimationPlayer* savedPlayer = self->player;
    S32PairP savedLink = self->playerLink;
    CopyPoseSource(self, src);
    self->playerLink = savedLink;
    self->player = savedPlayer;
}

// Gives the position and velocity of the pose source's animation track at the player's time (moved
// ahead by lead seconds, with the loop mode applied, and while in the timed blend further ahead by
// the time left to its end); if the track has no position curve it gives the owner's own.
void GetTrackPosition(TrackFollowAttachment* self, Vec4* outPosition, Vec4* outVelocity, f32 lead)
{
    AnimationPlayer* player = self->player;
    AnimationTrack* track = &player->anim->tracks[self->index];
    if (track->pos != NULL) {
        f32 sampleTime;
        f32 sampleSpeed;
        if (lead != 0.0f) {
            sampleSpeed = player->speed;
            sampleTime = player->time + lead * sampleSpeed;
            ApplyAnimationLoopMode(player, &sampleTime, &sampleSpeed);
        } else {
            sampleTime = player->time;
        }
        if (self->positionMode == POSE_SOURCE_MODE_TIMED_BLEND) {
            f32 remaining = self->endTime - g_gameClock.time - player->delay;
            if (0.0f < remaining) {
                sampleTime = sampleTime + remaining * player->speed;
            }
        }
        track->pos->vt->eval(track->pos, self->owner, sampleTime, player->speed, 0, outPosition, outVelocity);
        return;
    }
    GetOwnerPosition(self, outPosition, outVelocity);
}

// Gives the rotation and spin of the pose source's animation track at the player's time (moved
// ahead by lead seconds, with the loop mode applied, and while in the timed blend further ahead by
// the time left to its end); if the track has no rotation curve it gives the owner's own.
void GetTrackRotation(TrackFollowAttachment* self, Mat3* outRotation, Vec4* outSpin, f32 lead)
{
    PlacedObject* owner = self->owner;
    AnimationPlayer* player = self->player;
    AnimationTrack* track = &player->anim->tracks[self->index];
    if (track->rot != NULL) {
        f32 sampleTime;
        f32 sampleSpeed;
        if (lead != 0.0f) {
            sampleSpeed = player->speed;
            sampleTime = player->time + lead * sampleSpeed;
            ApplyAnimationLoopMode(player, &sampleTime, &sampleSpeed);
        } else {
            sampleTime = player->time;
        }
        if (self->rotationMode == POSE_SOURCE_MODE_TIMED_BLEND) {
            f32 remaining = self->endTime - g_gameClock.time - player->delay;
            if (0.0f < remaining) {
                sampleTime = sampleTime + remaining * player->speed;
            }
        }
        track->rot->vt->eval(track->rot, owner, 0, outRotation, outSpin, sampleTime, player->speed);
        return;
    }
    GetOwnerRotation(self, outRotation, outSpin);
}

// Gives the track's chain twist and its slope at the player's time (the twist of the owner's
// two-segment chain about the line from its upper joint to the target, LinkRecord::angle, which
// ApplyPoseSourceRotation moves toward it), or the owner's own initialAngle when the track has no
// chain-twist curve.
void GetTrackValue(TrackFollowAttachment* self, f32* outValue, f32* outSlope)
{
    PlacedObject* owner = self->owner;
    AnimationPlayer* player = self->player;
    AnimationTrack* track = &player->anim->tracks[self->index];
    ScalarCurve* curve = track->chainTwist;
    if (curve) {
        curve->vt->eval(curve, owner, player->time, player->speed, 0, outValue, outSlope);
    } else {
        GetOwnerValue(self, outValue, outSlope);
    }
}

// Gives the scale matrix of the animation track's scale curve at the player's time, or the identity
// when the track has none.
void GetTrackScaleMatrix(TrackFollowAttachment* self, Mat3* out)
{
    PlacedObject* owner = self->owner;
    AnimationPlayer* player = self->player;
    AnimationTrack* track = &player->anim->tracks[self->index];
    ScaleCurve* curve = track->scale;
    if (curve) {
        curve->vt->eval(curve, owner, NULL, out, player->time);
    } else {
        GetIdentityMatrix(self, out);
    }
}

// Gives the track's morph scalar curve number index, evaluated at the player's time.
f32 GetTrackIndexedValue(TrackFollowAttachment* self, s32 index)
{
    AnimationPlayer* player = self->player;
    AnimationTrack* track = &player->anim->tracks[self->index];
    ScalarCurve* curve = track->morph[index];
    f32 value;
    curve->vt->eval(curve, self->owner, player->time, player->speed, 0, &value, NULL);
    return value;
}
