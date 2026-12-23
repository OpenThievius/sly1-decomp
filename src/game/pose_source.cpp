// SPDX-License-Identifier: CC0-1.0
// The objects of a level as they are created and read (CreateObject, LoadChildObjects, ApplyPropertyRecord),
// the curves of animations (anim_curve.h) and the pose sources (pose_source.h), whose kinds here are the
// owner's rest pose, a stored one, a linked one, an offset to the next source, an aim along the velocity and
// an animation's track. The aim at a target and the sum of layers are the player's (player_aim.cpp).
#include "common.h"
#include "libm.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "class_id.h"
#include "property_descriptor.h"
#include "script_value.h"
#include "buffered_stream.h"
#include "ramp_profile.h"
#include "placed_object.h"
#include "collider.h"
#include "world.h"
#include "animation.h"
#include "pose_source.h"
#include "anim_curve.h"
#include "functions/base_object.h"
#include "functions/blend_animation.h"
#include "functions/buffered_stream.h"
#include "functions/class_descriptors.h"
#include "functions/collider.h"
#include "functions/curve_segment.h"
#include "functions/effect_spawner.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/heap.h"
#include "functions/math_helpers.h"
#include "functions/matrix.h"
#include "functions/memory_set.h"
#include "functions/object_host_functions.h"
#include "functions/object_list.h"
#include "functions/object_properties.h"
#include "functions/placed_object.h"
#include "functions/pose_source.h"
#include "functions/property_registry.h"
#include "functions/sort.h"
#include "functions/state_walker.h"
#include "functions/script_value.h"
#include "functions/script_memory.h"
#include "functions/vector_math.h"
#include "functions/world.h"

// A property's setter, called as the type of its value wants (ApplyPropertyRecord).
typedef void (*PropertyMethodFn)(void);
typedef void (*PropertyIntSetter)(void* target, s32 value);
typedef void (*PropertyFloatSetter)(void* target, f32 value);
typedef void (*PropertyPointerSetter)(void* target, void* value);

// The id of the first of the world's keyed objects.
#define FIRST_KEYED_OBJECT_ID 12

// How near its first key a curve has to end to be closed, in units and in radians.
#define CURVE_CLOSED_DISTANCE 1.0f
#define CURVE_CLOSED_ANGLE 0.01f

// Below this a distance or an angle counts as zero.
#define POSE_EPSILON 1e-4f

RampProfile g_morphRampProfile = { 3.0f, 1.0f, 0.1f, 0.0f };

// Sets up the table of object properties when the game starts.
void InitObjectProperties(void)
{
    RegisterObjectProperties();
}

// Creates an object of a class: a zeroed record of the class's size, put in the world's lists by id and by
// class and then set up by the class's init method. scriptId names its script scope. A world is made with
// itself as its world.
BaseObject* CreateObject(s32 classIndex, void* world, PlacedObject* parent, s32 id, s32 scriptId)
{
    const BaseObjectDescriptor* classDesc = (const BaseObjectDescriptor*)g_classDescriptorTable[classIndex];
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
    AppendToList(GetObjectHashList(object->world, object->id), object);
    object->nextOfClass = object->world->objectsByClass[classIndex];
    object->world->objectsByClass[classIndex] = object;
    object->desc->init(object);
    return object;
}

// Reads the value of a property of obj from the level data and sets the property the way its descriptor says:
// as the arguments of a call, in a field, or through a setter.
void ApplyPropertyRecord(void* obj, PropertyDescriptor* desc, BufferedStream* stream)
{
    u32 flags = desc->flags;
    if (flags & PROP_LOAD_CALL) {
        ScriptValue args[32];
        s32 argCount = desc->argCount;
        for (s32 index = 0; index < argCount; index++) {
            // The level data gives each argument's type, the descriptor only their number.
            u32 type = ReadStreamS16(stream);
            switch (type) {
            case ARG_BOOL: {
                s32 value = ReadStreamU8(stream);
                SetScriptValueBool(&args[index], value);
                break;
            }
            case ARG_INT: {
                s32 value = ReadStreamS32(stream);
                SetScriptValueInt(&args[index], value);
                break;
            }
            case ARG_FLOAT: {
                f32 value = ReadStreamFloat(stream);
                SetScriptValueFloat(&args[index], value);
                break;
            }
            case ARG_ID:
            case ARG_CLASS_KIND:
            case ARG_SOUND_ID:
            case ARG_LEVEL:
            case 16:
            case 17:
            case ARG_PROPERTY_ID: {
                s32 value = ReadStreamS16(stream);
                SetScriptValueInt(&args[index], value);
                break;
            }
            case ARG_QUADRATIC: {
                PaddedQuadratic* value = AcquireQuadraticPayload();
                value->c[0] = ReadStreamFloat(stream);
                value->c[1] = ReadStreamFloat(stream);
                value->c[2] = ReadStreamFloat(stream);
                SetScriptValueQuadratic(&args[index], value);
                break;
            }
            case ARG_PAIR: {
                ScriptFloatPair* value = AcquirePairPayload();
                value->v[0] = ReadStreamFloat(stream);
                value->v[1] = ReadStreamFloat(stream);
                SetScriptValuePair(&args[index], value);
                break;
            }
            case ARG_VECTOR: {
                Vec4* value = AcquireVectorPayload();
                value->x = ReadStreamFloat(stream);
                value->y = ReadStreamFloat(stream);
                value->z = ReadStreamFloat(stream);
                SetScriptValueVector(&args[index], value);
                break;
            }
            default:
                if (((type & ~ARG_LIST) >> 12) == (ARG_ENUM >> 12)) {
                    s32 value = ReadStreamS16(stream);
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
            *field = ReadStreamU8(stream);
            break;
        case ARG_INT:
            *(s32*)field = ReadStreamS32(stream);
            break;
        case ARG_FLOAT:
            *(f32*)field = ReadStreamFloat(stream);
            break;
        case ARG_PAIR:
            ((f32*)field)[0] = ReadStreamFloat(stream);
            ((f32*)field)[1] = ReadStreamFloat(stream);
            break;
        case ARG_VECTOR:
        case ARG_QUADRATIC:
        case ARG_TRIPLE:
            ((f32*)field)[0] = ReadStreamFloat(stream);
            ((f32*)field)[1] = ReadStreamFloat(stream);
            ((f32*)field)[2] = ReadStreamFloat(stream);
            break;
        case ARG_VECTOR4:
        case ARG_RAMP_PROFILE:
            ((f32*)field)[0] = ReadStreamFloat(stream);
            ((f32*)field)[1] = ReadStreamFloat(stream);
            ((f32*)field)[2] = ReadStreamFloat(stream);
            ((f32*)field)[3] = ReadStreamFloat(stream);
            break;
        case ARG_COLOR:
            *(s32*)field = ReadStreamU32(stream);
            break;
        case ARG_MATRIX: {
            Vec4 angles;
            angles.x = ReadStreamFloat(stream);
            angles.y = ReadStreamFloat(stream);
            angles.z = ReadStreamFloat(stream);
            BuildRotationFromVector(&angles, (Mat3*)field);
            break;
        }
        case ARG_ID:
        case ARG_CLASS_KIND:
        case ARG_SOUND_ID:
        case ARG_LEVEL:
        case ARG_FUNCTION:
        case 19:
        default:
            *(s32*)field = ReadStreamS16(stream);
            break;
        }
    } else {
        // The setter is given itself, or by its offset among the methods of the object's class.
        void* target;
        PropertyMethodFn setter;
        if (flags & PROP_LOAD_FUNCTION) {
            setter = (PropertyMethodFn)desc->offset;
            if (flags & PROP_IN_TARGET) {
                target = desc->target(obj, 1);
            } else {
                target = obj;
            }
        } else {
            setter = *(PropertyMethodFn*)((u8*)((BaseObject*)obj)->desc + desc->offset);
            target = obj;
        }
        switch (desc->type) {
        case ARG_BOOL:
            ((PropertyIntSetter)setter)(target, ReadStreamU8(stream));
            break;
        case ARG_INT:
            ((PropertyIntSetter)setter)(target, ReadStreamS32(stream));
            break;
        case ARG_FLOAT:
            ((PropertyFloatSetter)setter)(target, ReadStreamFloat(stream));
            break;
        case ARG_PAIR: {
            f32 vec[2];
            vec[0] = ReadStreamFloat(stream);
            vec[1] = ReadStreamFloat(stream);
            ((PropertyPointerSetter)setter)(target, vec);
            break;
        }
        case ARG_VECTOR:
        case ARG_QUADRATIC:
        case ARG_TRIPLE: {
            f32 vec[3];
            vec[0] = ReadStreamFloat(stream);
            vec[1] = ReadStreamFloat(stream);
            vec[2] = ReadStreamFloat(stream);
            ((PropertyPointerSetter)setter)(target, vec);
            break;
        }
        case ARG_VECTOR4:
        case ARG_RAMP_PROFILE: {
            f32 vec[4];
            vec[0] = ReadStreamFloat(stream);
            vec[1] = ReadStreamFloat(stream);
            vec[2] = ReadStreamFloat(stream);
            vec[3] = ReadStreamFloat(stream);
            ((PropertyPointerSetter)setter)(target, vec);
            break;
        }
        case ARG_COLOR: {
            u32 word[2];
            word[0] = ReadStreamU32(stream);
            ((PropertyPointerSetter)setter)(target, word);
            break;
        }
        case ARG_MATRIX: {
            Vec4 angles;
            Mat3 rotation;
            angles.x = ReadStreamFloat(stream);
            angles.y = ReadStreamFloat(stream);
            angles.z = ReadStreamFloat(stream);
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
            ((PropertyIntSetter)setter)(target, ReadStreamS16(stream));
            break;
        default:
            ((PropertyIntSetter)setter)(target, ReadStreamS16(stream));
            break;
        }
    }
}

// Reads an object's properties from the level data and sets them: each is the index of its descriptor and
// the value; a negative index ends them.
void ReadPropertyRecords(void* self, BufferedStream* stream)
{
    s32 index;
    while ((index = ReadStreamS16(stream)) >= 0) {
        ApplyPropertyRecord(self, &g_objectPropertyDescriptors[index], stream);
    }
}

// The index in World::keyedObjects of the object with this id, -1 if the world does not keep it there.
s32 GetKeyedObjectIndex(s32 id)
{
    s32 index = id - FIRST_KEYED_OBJECT_ID;
    return (index < 0 || index >= KEYED_OBJECT_COUNT) ? -1 : index;
}

// Reads the objects under parent (null for the level's top ones) from the level data: a count, then for each
// its class, id and script scope and the data its load method reads. The world's keyed objects are started
// but taken out of the scene: they are used as patterns to draw and listeners, not seen themselves.
void LoadChildObjects(World* self, PlacedObject* parent, BufferedStream* stream)
{
    s32 count = ReadStreamS16(stream);
    for (s32 i = 0; i < count; i++) {
        s32 classIndex = ReadStreamS16(stream);
        s32 id = ReadStreamS16(stream);
        s32 scriptId = ReadStreamS16(stream);
        BaseObject* object = CreateObject(classIndex, self, parent, id, scriptId);
        object->desc->load(object, stream);
        s32 keyedIndex = GetKeyedObjectIndex(id);
        if (keyedIndex >= 0) {
            self->keyedObjects[keyedIndex] = object;
            StartAndDetachObject(object);
        }
    }
}

// Gives a new object the default values of its class's properties.
void ApplyObjectClassDefaults(BaseObject* self)
{
    s32 classId = self->desc->head.id;
    s32 count = g_propertyRegistry.lists[classId].count;
    const PropertyEntry* entries = g_propertyRegistry.lists[classId].entries;
    for (s32 i = 0; i < count; i++) {
        PropertyDescriptor* prop = entries[i].prop;
        if (prop->flags & PROP_CLASS_DEFAULT) {
            // The descriptor holds the value as the level data would.
            BufferedStream stream(0, NULL, 0);
            OpenBufferedMemoryStream(&stream, sizeof(prop->value), prop->value);
            ApplyPropertyRecord(self, prop, &stream);
        }
    }
}

// Finds the segment of a curve a time is in: *outKey is the key it starts at, and the outputs that are not
// null get the time into it and its length. The keys are records of stride bytes that begin with their
// times. A time before the first key or past the last one is taken in the first or the last segment. With
// CURVE_SAMPLE_BEFORE_KEY a time at a key is in the segment that ends there, at the first key in the last
// segment (the curve taken as a cycle).
void FindCurveSegment(f32 time, s32 flags, s32 stride, s32 count, u8* keys, f32* outSegmentTime, f32* outSegmentLength,
                      u8** outKey)
{
    s32 hi = count;
    s32 lo = 1;

    // The first key after the time, but never the very first.
    while (lo != hi) {
        s32 mid = (hi + lo) / 2;
        f32 keyTime = *(f32*)(keys + stride * mid);
        if (time < keyTime) {
            hi = mid;
        } else {
            lo = mid + 1;
        }
    }
    if (lo >= count) {
        lo = count - 1;
    }
    s32 beforeKey = flags & CURVE_SAMPLE_BEFORE_KEY;
    lo--;
    u8* segment = keys + stride * lo;

    if (beforeKey && *(f32*)segment == time) {
        segment -= stride;
        if (segment < keys) {
            segment += (count - 1) * stride;
            time = *(f32*)(segment + stride);
        }
    }

    if (outSegmentTime) {
        *outSegmentTime = time - *(f32*)segment;
    }
    if (outSegmentLength) {
        *outSegmentLength = *(f32*)(segment + stride) - *(f32*)segment;
    }
    *outKey = segment;
}

// The same over the keys of a curve.
template <class Key>
static inline void FindKeySegment(f32 time, s32 flags, s32 count, Key* keys, f32* outSegmentTime, f32* outSegmentLength,
                                  Key** outKey)
{
    FindCurveSegment(time, flags, sizeof(Key), count, (u8*)keys, outSegmentTime, outSegmentLength, (u8**)outKey);
}

// The methods of the families' base curves, which have no keys and set no value.
void EvaluateNoPositionCurve(PositionCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags, Vec4* outPosition,
                             Vec4* outVelocity)
{
}

void GetNoPositionCurveTimes(PositionCurve* self, s32* outCount, f32** outTimes)
{
    *outCount = 0;
    if (outTimes) {
        *outTimes = NULL;
    }
}

void EvaluateNoRotationCurve(RotationCurve* self, PlacedObject* owner, s32 flags, Mat3* outRotation, Vec4* outSpin,
                             f32 time, f32 speed)
{
}

void GetNoRotationCurveAngles(RotationCurve* self, PlacedObject* owner, s32 flags, Vec4* outAngles, Vec4* outRates,
                              f32 time, f32 speed)
{
}

void GetNoRotationCurveTimes(RotationCurve* self, s32* outCount, f32** outTimes)
{
    *outCount = 0;
    if (outTimes) {
        *outTimes = NULL;
    }
}

void EvaluateNoScaleCurve(ScaleCurve* self, PlacedObject* owner, s32 flags, Mat3* outScale, f32 time)
{
}

void GetNoScaleCurveTimes(ScaleCurve* self, s32* outCount, f32** outTimes)
{
    *outCount = 0;
    if (outTimes) {
        *outTimes = NULL;
    }
}

void EvaluateNoScalarCurve(ScalarCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags, f32* outValue, f32* outRate)
{
}

void GetNoScalarCurveTimes(ScalarCurve* self, s32* outCount, f32** outTimes)
{
    *outCount = 0;
    if (outTimes) {
        *outTimes = NULL;
    }
}

void ReadHermiteScalarCurve(HermiteScalarCurve* self, BufferedStream* stream)
{
    self->count = ReadStreamU16(stream);
    self->keys = (HermiteScalarKey*)AllocateFrontMemory(sizeof(HermiteScalarKey) * self->count);
    for (s32 i = 0; i < self->count; i++) {
        HermiteScalarKey* key = self->keys + i;
        key->time = (f32)ReadStreamS16(stream) * ANIMATION_SECONDS_PER_TICK;
        key->value = ReadStreamFloat(stream);
        key->inTangentType = ReadStreamS8(stream);
        key->outTangentType = ReadStreamS8(stream);
        key->inSlope = ReadStreamFloat(stream);
        key->outSlope = ReadStreamFloat(stream);
    }
}

void EvaluateHermiteScalarCurve(HermiteScalarCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags,
                                f32* outValue, f32* outRate)
{
    f32 segmentTime;
    f32 segmentLength;
    HermiteScalarKey* start;
    FindKeySegment(time, flags, self->count, self->keys, &segmentTime, &segmentLength, &start);
    if (start->outTangentType == SCALAR_KEY_TANGENT_HOLD) {
        if (outValue) {
            *outValue = start->value;
        }
        if (outRate) {
            *outRate = 0.0f;
        }
        return;
    }
    EvaluateHermiteSegment(segmentLength, segmentTime, speed, start->value, start->outSlope, start[1].value,
                           start[1].inSlope, outValue, outRate, NULL);
}

void GetHermiteScalarCurveTimes(HermiteScalarCurve* self, s32* outCount, f32** outTimes)
{
    *outCount = self->count;
    if (outTimes) {
        *outTimes = (f32*)AllocateBackMemory(*outCount * sizeof(f32));
        for (s32 i = 0; i < *outCount; i++) {
            (*outTimes)[i] = self->keys[i].time;
        }
    }
}

void ReadBezierScalarCurve(BezierScalarCurve* self, BufferedStream* stream)
{
    self->count = ReadStreamU16(stream);
    self->keys = (BezierScalarKey*)AllocateFrontMemory(sizeof(BezierScalarKey) * self->count);
    for (s32 i = 0; i < self->count; i++) {
        BezierScalarKey* key = self->keys + i;
        key->time = (f32)ReadStreamS16(stream) * ANIMATION_SECONDS_PER_TICK;
        key->value = ReadStreamFloat(stream);
        key->inTangentType = ReadStreamS8(stream);
        key->outTangentType = ReadStreamS8(stream);
        // The handles' values are stored as offsets, the in-handle's as how far below the key it is.
        key->inHandleTime = ReadStreamFloat(stream);
        f32 inOffset = ReadStreamFloat(stream);
        key->inHandleValue = key->value - inOffset;
        key->outHandleTime = ReadStreamFloat(stream);
        f32 outOffset = ReadStreamFloat(stream);
        key->outHandleValue = key->value + outOffset;
    }
}

void EvaluateBezierScalarCurve(BezierScalarCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags, f32* outValue,
                               f32* outRate)
{
    f32 segmentTime;
    f32 segmentLength;
    BezierScalarKey* start;
    FindKeySegment(time, flags, self->count, self->keys, &segmentTime, &segmentLength, &start);
    if (start->outTangentType == SCALAR_KEY_TANGENT_HOLD) {
        if (outValue) {
            *outValue = start->value;
        }
        if (outRate) {
            *outRate = 0.0f;
        }
        return;
    }
    EvaluateBezierSegment(segmentLength, segmentTime, speed, start->value, start->outHandleTime, start->outHandleValue,
                       start[1].value, start[1].inHandleTime, start[1].inHandleValue, outValue, outRate, NULL);
}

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

void EvaluateLinearScalarCurve(LinearScalarCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags, f32* outValue,
                               f32* outRate)
{
    f32 segmentTime;
    f32 segmentLength;
    LinearScalarKey* start;
    FindKeySegment(time, flags, self->count, self->keys, &segmentTime, &segmentLength, &start);
    if (segmentLength < 0.0001f) {
        if (outValue) {
            *outValue = start->value;
        }
        if (outRate) {
            *outRate = 0.0f;
        }
        return;
    }
    if (outValue) {
        f32 fraction = segmentTime / segmentLength;
        *outValue = (1.0f - fraction) * start->value + fraction * start[1].value;
    }
    if (outRate) {
        *outRate = speed * (start[1].value - start->value) / segmentLength;
    }
}

void ReadLinearScalarCurve(LinearScalarCurve* self, BufferedStream* stream)
{
    self->count = ReadStreamU16(stream);
    self->keys = (LinearScalarKey*)AllocateFrontMemory(self->count * sizeof(LinearScalarKey));
    for (s32 i = 0; i < self->count; i++) {
        LinearScalarKey* key = self->keys + i;
        key->time = (f32)ReadStreamS16(stream) * ANIMATION_SECONDS_PER_TICK;
        key->value = ReadStreamFloat(stream);
    }
}

void GetLinearScalarCurveTimes(LinearScalarCurve* self, s32* outCount, f32** outTimes)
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

// Samples the curves of kind AXIS of the vector families: each axis that has a scalar curve is sampled from
// it, and the others keep base's value. The outputs may be null.
void EvaluateAxisCurves(ScalarCurve** curves, PlacedObject* owner, s32 flags, Vec4* base, Vec4* outValue, Vec4* outRate,
                        f32 time, f32 speed)
{
    if (outValue) {
        *outValue = *base;
    }
    if (outRate) {
        Vu0::Q(*outRate) = Vu0::Zero();
    }
    for (s32 i = 0; i < 3; i++) {
        ScalarCurve* curve = curves[i];
        if (curve) {
            curve->vt->evaluate(curve, owner, time, speed, flags, outValue ? &outValue->x + i : NULL,
                                outRate ? &outRate->x + i : NULL);
        }
    }
}

// Reads the data of a curve of kind AXIS: a bit for each axis that has a curve, the base value, and the
// curves, each its kind and its keys.
void ReadAxisCurves(ScalarCurve** curves, Vec4* base, BufferedStream* stream)
{
    s32 axisMask = ReadStreamU8(stream);
    ReadStreamVector3(stream, base);
    for (s32 axis = 0; axis < 3; axis++) {
        s32 present = axisMask & 1;
        axisMask >>= 1;
        if (present) {
            ScalarCurve* curve = CreateScalarCurve(ReadStreamU8(stream));
            if (curve->vt->read) {
                curve->vt->read(curve, stream);
            }
            curves[axis] = curve;
        }
    }
}

// Collects the times of all the keys of a curve of kind AXIS, sorted and each once, in back memory.
void GatherAxisCurveTimes(ScalarCurve** curves, s32* outCount, f32** outTimes)
{
    s32 counts[3];
    f32* times[3];
    s32 i;
    for (i = 0; i < 3; i++) {
        if (curves[i]) {
            curves[i]->vt->getTimes(curves[i], &counts[i], &times[i]);
        } else {
            counts[i] = 0;
            times[i] = NULL;
        }
    }
    s32 total = counts[0] + counts[1] + counts[2];
    if (total == 0) {
        *outCount = 0;
        if (outTimes) {
            *outTimes = NULL;
        }
        return;
    }
    f32* merged = (f32*)AllocateBackMemory(total * sizeof(f32));
    f32* write = merged;
    for (i = 0; i < 3; i++) {
        CopyMemory(write, times[i], counts[i] * sizeof(f32));
        write += counts[i];
    }
    write = merged + 1;
    SortElements(merged, total, sizeof(f32), (ElementCompareFn)CompareFloats);
    f32* read = write;
    // The first time stays; keep each of the others that differs from the one before it.
    total--;
    while (--total >= 0) {
        if (*read != write[-1]) {
            *write = *read;
            write++;
        }
        read++;
    }
    *outCount = write - merged;
    if (outTimes) {
        *outTimes = merged;
    }
}

// Samples the curves of kind KEYED of the vector families. The outputs may be null.
void EvaluateVectorKeyCurve(s32 count, VectorKey* keys, s32 flags, Vec4* outValue, Vec4* outRate, f32 time, f32 speed)
{
    f32 segmentTime;
    f32 segmentLength;
    VectorKey* start;
    FindKeySegment(time, flags, count, keys, &segmentTime, &segmentLength, &start);
    EvaluateHermiteVectorSegment(segmentLength, segmentTime, speed, &start[0].value, &start[0].outTangent, &start[1].value,
                                 &start[1].inTangent, outValue, outRate, NULL);
}

void ReadVectorKeys(s32* outCount, VectorKey** outKeys, BufferedStream* stream)
{
    s32 count = ReadStreamU16(stream);
    VectorKey* keys = (VectorKey*)AllocateFrontMemory(count * sizeof(VectorKey));
    for (s32 i = 0; i < count; i++) {
        VectorKey* key = &keys[i];
        key->time = (f32)ReadStreamS16(stream) * ANIMATION_SECONDS_PER_TICK;
        ReadStreamVector3(stream, &key->value);
        ReadStreamVector3(stream, &key->inTangent);
        ReadStreamVector3(stream, &key->outTangent);
    }
    *outCount = count;
    *outKeys = keys;
}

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

void EvaluateAxisPositionCurve(AxisPositionCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags,
                               Vec4* outPosition, Vec4* outVelocity)
{
    EvaluateAxisCurves(self->axis, owner, flags, &self->base, outPosition, outVelocity, time, speed);
    if (owner && owner->descriptor()->adjustPosePosition) {
        owner->descriptor()->adjustPosePosition(owner, outPosition, outVelocity);
    }
}

void ReadAxisPositionCurve(AxisPositionCurve* self, BufferedStream* stream)
{
    Vec4 firstPosition;
    Vec4 lastPosition;
    s32 count;
    f32* times;

    ReadAxisCurves(self->axis, &self->base, stream);
    PushBackMemoryMark();
    self->vt->getTimes(self, &count, &times);
    if (count != 0) {
        self->vt->evaluate(self, NULL, times[0], 1.0f, 0, &firstPosition, NULL);
        self->vt->evaluate(self, NULL, times[count - 1], 1.0f, 0, &lastPosition, NULL);
        self->closed = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(firstPosition), Vu0::Q(lastPosition)))) < CURVE_CLOSED_DISTANCE;
    } else {
        self->closed = 1;
    }
    PopBackMemoryMark();
}

void GetAxisPositionCurveTimes(AxisPositionCurve* self, s32* outCount, f32** outTimes)
{
    GatherAxisCurveTimes(self->axis, outCount, outTimes);
}

void EvaluateKeyedPositionCurve(KeyedPositionCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags,
                                Vec4* outPosition, Vec4* outVelocity)
{
    EvaluateVectorKeyCurve(self->count, self->keys, flags, outPosition, outVelocity, time, speed);
    if (owner && owner->descriptor()->adjustPosePosition) {
        owner->descriptor()->adjustPosePosition(owner, outPosition, outVelocity);
    }
}

void ReadKeyedPositionCurve(KeyedPositionCurve* self, BufferedStream* stream)
{
    ReadVectorKeys(&self->count, &self->keys, stream);
    if (self->count < 2) {
        self->closed = 1;
    } else {
        u128 gap = Vu0::Sub(Vu0::Q(self->keys[0].value), Vu0::Q(self->keys[self->count - 1].value));
        self->closed = Vu0::ToFloat(Vu0::Dot(gap, gap)) < CURVE_CLOSED_DISTANCE * CURVE_CLOSED_DISTANCE;
    }
}

void GetKeyedPositionCurveTimes(KeyedPositionCurve* self, s32* outCount, f32** outTimes)
{
    GetVectorKeyTimes(self->count, self->keys, outCount, outTimes);
}

void EvaluateAxisRotationCurve(AxisRotationCurve* self, PlacedObject* owner, s32 flags, Mat3* outRotation, Vec4* outSpin,
                               f32 time, f32 speed)
{
    Vec4 angles;
    Vec4 rates;
    EvaluateAxisCurves(self->axis, owner, flags, &self->base, outRotation ? &angles : NULL, outSpin ? &rates : NULL, time, speed);
    if (outRotation) {
        BuildEulerRotationMatrix(&angles, outRotation);
    }
    if (outSpin) {
        ConvertEulerRatesToSpin((Vec3*)&angles, (Vec3*)&rates, (Vec3*)outSpin);
    }
    if (owner) {
        owner->descriptor()->applyFrameOffsetToPose(owner, outRotation, outSpin);
    }
}

void GetAxisRotationCurveAngles(AxisRotationCurve* self, PlacedObject* owner, s32 flags, Vec4* outAngles, Vec4* outRates,
                                f32 time, f32 speed)
{
    EvaluateAxisCurves(self->axis, owner, flags, &self->base, outAngles, outRates, time, speed);
}

void ReadAxisRotationCurve(AxisRotationCurve* self, BufferedStream* stream)
{
    Mat3 firstRotation;
    Mat3 lastRotation;
    Mat3 turn;
    Vec4 axis;
    s32 count;
    f32* times;
    f32 angle;

    ReadAxisCurves(self->axis, &self->base, stream);
    PushBackMemoryMark();
    self->vt->getTimes(self, &count, &times);
    if (count > 0) {
        self->vt->evaluate(self, NULL, 0, &firstRotation, NULL, times[0], 1.0f);
        self->vt->evaluate(self, NULL, 0, &lastRotation, NULL, times[count - 1], 1.0f);
        ComputeTurnBetweenRotations(&firstRotation, &lastRotation, &turn);
        ConvertMatrixToAxisAngle(&turn, &angle, &axis);
        self->closed = angle < CURVE_CLOSED_ANGLE;
    } else {
        self->closed = 1;
    }
    PopBackMemoryMark();
}

void GetAxisRotationCurveTimes(AxisRotationCurve* self, s32* outCount, f32** outTimes)
{
    GatherAxisCurveTimes(self->axis, outCount, outTimes);
}

void EvaluateKeyedRotationCurve(KeyedRotationCurve* self, PlacedObject* owner, s32 flags, Mat3* outRotation, Vec4* outSpin,
                                f32 time, f32 speed)
{
    Vec4 angles;
    Vec4 rates;
    EvaluateVectorKeyCurve(self->count, self->keys, flags, outRotation ? &angles : NULL, outSpin ? &rates : NULL, time, speed);
    if (outRotation) {
        BuildEulerRotationMatrix(&angles, outRotation);
    }
    if (outSpin) {
        ConvertEulerRatesToSpin((Vec3*)&angles, (Vec3*)&rates, (Vec3*)outSpin);
    }
    if (owner) {
        owner->descriptor()->applyFrameOffsetToPose(owner, outRotation, outSpin);
    }
}

void GetKeyedRotationCurveAngles(KeyedRotationCurve* self, PlacedObject* owner, s32 flags, Vec4* outAngles, Vec4* outRates,
                                 f32 time, f32 speed)
{
    EvaluateVectorKeyCurve(self->count, self->keys, flags, outAngles, outRates, time, speed);
}

void ReadKeyedRotationCurve(KeyedRotationCurve* self, BufferedStream* stream)
{
    Mat3 firstRotation;
    Mat3 lastRotation;
    Mat3 turn;
    Vec4 axis;
    f32 angle;

    ReadVectorKeys(&self->count, &self->keys, stream);
    if (self->count < 2) {
        self->closed = 1;
    } else {
        BuildEulerRotationMatrix(&self->keys[0].value, &firstRotation);
        BuildEulerRotationMatrix(&self->keys[self->count - 1].value, &lastRotation);
        ComputeTurnBetweenRotations(&firstRotation, &lastRotation, &turn);
        ConvertMatrixToAxisAngle(&turn, &angle, &axis);
        self->closed = angle < CURVE_CLOSED_ANGLE;
    }
}

void GetKeyedRotationCurveTimes(KeyedRotationCurve* self, s32* outCount, f32** outTimes)
{
    GetVectorKeyTimes(self->count, self->keys, outCount, outTimes);
}

void EvaluateAxisScaleCurve(AxisScaleCurve* self, PlacedObject* owner, s32 flags, Mat3* outScale, f32 time)
{
    Vec4 scale;
    EvaluateAxisCurves(self->axis, owner, flags, &self->base, outScale ? &scale : NULL, NULL, time, 1.0f);
    if (outScale) {
        FillMemory(outScale, 0, sizeof(Mat3));
        outScale->r[0].x = scale.x;
        outScale->r[1].y = scale.y;
        outScale->r[2].z = scale.z;
    }
}

void ReadAxisScaleCurve(AxisScaleCurve* self, BufferedStream* stream)
{
    ReadAxisCurves(self->axis, &self->base, stream);
}

void GetAxisScaleCurveTimes(AxisScaleCurve* self, s32* outCount, f32** outTimes)
{
    GatherAxisCurveTimes(self->axis, outCount, outTimes);
}

void EvaluateKeyedScaleCurve(KeyedScaleCurve* self, PlacedObject* owner, s32 flags, Mat3* outScale, f32 time)
{
    Vec4 scale;
    EvaluateVectorKeyCurve(self->count, self->keys, flags, outScale ? &scale : NULL, NULL, time, 1.0f);
    if (outScale) {
        FillMemory(outScale, 0, sizeof(Mat3));
        outScale->r[0].x = scale.x;
        outScale->r[1].y = scale.y;
        outScale->r[2].z = scale.z;
    }
}

void ReadKeyedScaleCurve(KeyedScaleCurve* self, BufferedStream* stream)
{
    ReadVectorKeys(&self->count, &self->keys, stream);
}

void GetKeyedScaleCurveTimes(KeyedScaleCurve* self, s32* outCount, f32** outTimes)
{
    GetVectorKeyTimes(self->count, self->keys, outCount, outTimes);
}

// How far through a blend a time is: the fraction of its length, or with a sequence of the range it is
// in, whose index goes to *rangeIndex. Every clip is played at the same phase.
static inline f32 GetBlendPhase(BlendSequence* sequence, BlendAnimation* blend, f32 time, s32* rangeIndex)
{
    if (!sequence) {
        return time / blend->length;
    }
    f32 rangeTime;
    *rangeIndex = FindCyclicRangeIndex(time, blend->length, sequence->rangeCount, sequence->ranges, &rangeTime);
    return rangeTime / sequence->ranges[*rangeIndex].length;
}

// The time an item's clip is at when the blend is at a phase, and how fast it plays against the blend.
static inline f32 GetBlendItemTime(BlendAnimation* blend, BlendSequence* sequence, BlendEntry* entry, f32 phase,
                                   s32 rangeIndex, f32& clipRate)
{
    f32 clipTime;
    if (!sequence) {
        f32 length = entry->clip->length;
        clipRate = length / blend->length;
        clipTime = phase * length;
    } else {
        BlendKeyRange* range = &((BlendKeyRange*)((u8*)entry + sequence->rangeOffset))[rangeIndex];
        clipRate = range->length;
        clipTime = range->start + phase * clipRate;
        if (entry->clip->length < clipTime) {
            clipTime -= entry->clip->length;
        }
        clipRate /= sequence->ranges[rangeIndex].length;
    }
    return clipTime;
}

// Computes the sum of the clips' positions and of their velocities by weight. The weights are used as they
// are: the owner of the blend keeps their sum 1.
void EvaluateBlendedPositionCurve(BlendedPositionCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags,
                                  Vec4* outPosition, Vec4* outVelocity)
{
    Vec4 position;
    Vec4 velocity;
    Vec4 weightVector;
    if (outPosition) {
        Vu0::Q(*outPosition) = Vu0::Zero();
    }
    if (outVelocity) {
        Vu0::Q(*outVelocity) = Vu0::Zero();
    }
    BlendSequence* sequence = self->sequence;
    BlendAnimation* blend = self->blend;
    s32 rangeIndex;
    f32 phase = GetBlendPhase(sequence, blend, time, &rangeIndex);
    for (s32 i = 0; i < blend->itemCount; i++) {
        BlendEntry* entry = (BlendEntry*)(blend->items + i * blend->itemStride);
        Vec4* positionOut = outPosition ? &position : NULL;
        f32 entryWeight = entry->weight;
        if (entryWeight == 0.0f) {
            continue;
        }
        PositionCurve* target = self->targets[i];
        if (!target) {
            if (outPosition) {
                u128 weight = Vu0::FromFloat(entryWeight);
                u128 sum = Vu0::Q(*outPosition);
                Vu0::Q(weightVector) = weight;
                Vu0::Q(*outPosition) = Vu0::MulAddX(sum, Vu0::Q(owner ? owner->initialPos : g_zeroVector), weight);
            }
        } else {
            f32 clipTime;
            f32 clipRate;
            clipTime = GetBlendItemTime(blend, sequence, entry, phase, rangeIndex, clipRate);
            target->vt->evaluate(target, owner, clipTime, clipRate * speed, flags, positionOut, outVelocity ? &velocity : NULL);
            if (outPosition) {
                u128 weight = Vu0::LoadX(entry->weight);
                Vu0::Q(weightVector) = weight;
                Vu0::Q(*outPosition) = Vu0::MulAddX(Vu0::Q(*outPosition), Vu0::Q(position), weight);
            }
            if (outVelocity) {
                u128 weight = Vu0::LoadX(entry->weight);
                Vu0::Q(weightVector) = weight;
                Vu0::Q(*outVelocity) = Vu0::MulAddX(Vu0::Q(*outVelocity), Vu0::Q(velocity), weight);
            }
        }
    }
    if (owner && owner->descriptor()->adjustPosePosition) {
        owner->descriptor()->adjustPosePosition(owner, outPosition, outVelocity);
    }
}

// Mixes the clips' rotations by weight. By default their Euler angles are summed, which is right only while
// they are close together; with composeRotations each clip's rotation in turn is turned toward the mix of
// those before it, by their share of the weight so far. The spin comes from the sum of the angles' rates, at
// the summed angles.
// Bug: with composeRotations the angles are not summed, so the spin is taken as if they were all 0.
void EvaluateBlendedRotationCurve(BlendedRotationCurve* self, PlacedObject* owner, s32 flags, Mat3* outRotation,
                                  Vec4* outSpin, f32 time, f32 speed)
{
    Vec4 angles;
    Vec4 angleSum;
    Vec4 rates;
    Vec4 rateSum;
    if (outRotation) {
        Vu0::Q(angleSum) = Vu0::Zero();
    }
    if (outSpin) {
        Vu0::Q(rateSum) = Vu0::Zero();
    }
    BlendSequence* sequence = self->sequence;
    BlendAnimation* blend = self->blend;
    s32 rangeIndex;
    f32 phase = GetBlendPhase(sequence, blend, time, &rangeIndex);
    f32 totalWeight = 0.0f;
    for (s32 i = 0; i < blend->itemCount; i++) {
        BlendEntry* entry = (BlendEntry*)(blend->items + i * blend->itemStride);
        if (entry->weight == 0.0f) {
            continue;
        }
        RotationCurve* target = self->targets[i];
        if (!target) {
            if (!outRotation) {
                continue;
            }
            Vu0::Set(angles, Vu0::Q(owner ? owner->initialAngles : g_zeroVector));
        } else {
            f32 clipTime;
            f32 clipRate;
            clipTime = GetBlendItemTime(blend, sequence, entry, phase, rangeIndex, clipRate);
            target->vt->getAngles(target, owner, flags, outRotation ? &angles : NULL, outSpin ? &rates : NULL, clipTime,
                                  clipRate * speed);
            if (outSpin) {
                Vu0::Q(rateSum) = Vu0::MulAddX(Vu0::Q(rateSum), Vu0::Q(rates), Vu0::LoadScalar(entry->weight));
            }
        }
        if (!outRotation) {
            continue;
        }
        if (self->composeRotations) {
            if (totalWeight == 0.0f) {
                BuildEulerRotationMatrix(&angles, outRotation);
            } else {
                Vec4 axis;
                Mat3 entryRotation;
                Mat3 turn;
                f32 angle;
                BuildEulerRotationMatrix(&angles, &entryRotation);
                ComputeTurnBetweenRotations(&entryRotation, outRotation, &turn);
                ConvertMatrixToAxisAngle(&turn, &angle, &axis);
                BuildAxisAngleMatrix(&axis, angle * totalWeight / (totalWeight + entry->weight), &turn);
                *outRotation = MulRotation(turn, entryRotation);
            }
            totalWeight += entry->weight;
        } else {
            Vu0::Q(angleSum) = Vu0::MulAddX(Vu0::Q(angleSum), Vu0::Q(angles), Vu0::LoadScalar(entry->weight));
        }
    }
    if (outRotation && !self->composeRotations) {
        BuildEulerRotationMatrix(&angleSum, outRotation);
    }
    if (outSpin) {
        ConvertEulerRatesToSpin((Vec3*)&angleSum, (Vec3*)&rateSum, (Vec3*)outSpin);
    }
    if (owner) {
        owner->descriptor()->applyFrameOffsetToPose(owner, outRotation, outSpin);
    }
}

// Mixes the clips' chain twists by weight. The mean is kept round the circle: each clip in turn moves it the
// short way toward its own angle, by its share of the weight so far. A clip that does not move the owner
// counts with the twist the owner has now.
void EvaluateAngleBlendCurve(AngleBlendScalarCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags,
                             f32* outAngle, f32* outRate)
{
    f32 rateSum = 0.0f;
    f32 angle = 0.0f;
    f32 clipAngle;
    f32 rate;
    f32* clipAngleOut;
    f32* rateOut;
    if (outAngle) {
        clipAngleOut = &clipAngle;
    } else {
        clipAngle = 0.0f;
        clipAngleOut = NULL;
    }
    if (outRate) {
        rateOut = &rate;
    } else {
        rate = 0.0f;
        rateOut = NULL;
    }
    BlendSequence* sequence = self->sequence;
    BlendAnimation* blend = self->blend;
    f32 totalWeight = 0.0f;
    s32 rangeIndex;
    f32 phase = GetBlendPhase(sequence, blend, time, &rangeIndex);
    for (s32 i = 0; i < blend->itemCount; i++) {
        BlendEntry* entry = (BlendEntry*)(blend->items + i * blend->itemStride);
        if (entry->weight == 0.0f) {
            continue;
        }
        ScalarCurve* target = self->targets[i];
        if (!target) {
            if (owner) {
                f32 turn = WrapAngle(owner->linkRecord->chainTwist - angle);
                angle += turn * entry->weight / (totalWeight + entry->weight);
            }
        } else {
            f32 clipTime;
            f32 clipRate;
            clipTime = GetBlendItemTime(blend, sequence, entry, phase, rangeIndex, clipRate);
            target->vt->evaluate(target, owner, clipTime, clipRate * speed, flags, clipAngleOut, rateOut);
            if (totalWeight == 0.0f) {
                angle = clipAngle;
            } else {
                f32 turn = WrapAngle(WrapAngle(clipAngle) - angle);
                angle += turn * entry->weight / (totalWeight + entry->weight);
            }
            rateSum += entry->weight * rate;
        }
        totalWeight += entry->weight;
        angle = WrapAngle(angle);
    }
    if (outAngle) {
        *outAngle = angle;
    }
    if (outRate) {
        *outRate = rateSum;
    }
}

// Computes the sum by weight of the clips' weights for a morph channel.
void EvaluateWeightBlendCurve(WeightBlendScalarCurve* self, PlacedObject* owner, f32 time, f32 speed, s32 flags,
                              f32* outValue, f32* outRate)
{
    f32 rateSum = 0.0f;
    f32 valueSum = 0.0f;
    f32 value;
    f32 rate;
    f32* valueOut;
    f32* rateOut;
    if (outValue) {
        valueOut = &value;
    } else {
        value = 0.0f;
        valueOut = NULL;
    }
    if (outRate) {
        rateOut = &rate;
    } else {
        rate = 0.0f;
        rateOut = NULL;
    }
    BlendSequence* sequence = self->sequence;
    BlendAnimation* blend = self->blend;
    s32 rangeIndex;
    f32 phase = GetBlendPhase(sequence, blend, time, &rangeIndex);
    for (s32 i = 0; i < blend->itemCount; i++) {
        BlendEntry* entry = (BlendEntry*)(blend->items + i * blend->itemStride);
        if (entry->weight == 0.0f) {
            continue;
        }
        ScalarCurve* target = self->targets[i];
        if (!target) {
            if (owner) {
                valueSum += entry->weight * owner->model.defaultMorphWeights[self->channel];
            }
        } else {
            f32 clipTime;
            f32 clipRate;
            clipTime = GetBlendItemTime(blend, sequence, entry, phase, rangeIndex, clipRate);
            target->vt->evaluate(target, owner, clipTime, clipRate * speed, flags, valueOut, rateOut);
            valueSum += entry->weight * value;
            rateSum += entry->weight * rate;
        }
    }
    if (outValue) {
        *outValue = valueSum;
    }
    if (outRate) {
        *outRate = rateSum;
    }
}

// Creates a zeroed curve of a kind (PositionCurveKind), null for an unknown one.
PositionCurve* CreatePositionCurve(s32 kind)
{
    PositionCurve* curve;
    switch (kind) {
    case POSITION_CURVE_KIND_AXIS:
        curve = (PositionCurve*)AllocateZeroedFrontMemory(sizeof(AxisPositionCurve));
        curve->vt = &g_axisPositionCurveMethods;
        break;
    case POSITION_CURVE_KIND_KEYED:
        curve = (PositionCurve*)AllocateZeroedFrontMemory(sizeof(KeyedPositionCurve));
        curve->vt = &g_keyedPositionCurveMethods;
        break;
    case POSITION_CURVE_KIND_BLEND:
        curve = (PositionCurve*)AllocateZeroedFrontMemory(sizeof(BlendedPositionCurve));
        curve->vt = &g_blendedPositionCurveMethods;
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

// The same for a RotationCurveKind.
RotationCurve* CreateRotationCurve(s32 kind)
{
    RotationCurve* curve;
    switch (kind) {
    case ROTATION_CURVE_KIND_AXIS:
        curve = (RotationCurve*)AllocateZeroedFrontMemory(sizeof(AxisRotationCurve));
        curve->vt = &g_axisRotationCurveMethods;
        break;
    case ROTATION_CURVE_KIND_KEYED:
        curve = (RotationCurve*)AllocateZeroedFrontMemory(sizeof(KeyedRotationCurve));
        curve->vt = &g_keyedRotationCurveMethods;
        break;
    case ROTATION_CURVE_KIND_BLEND:
        curve = (RotationCurve*)AllocateZeroedFrontMemory(sizeof(BlendedRotationCurve));
        curve->vt = &g_blendedRotationCurveMethods;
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

// The same for a ScaleCurveKind.
ScaleCurve* CreateScaleCurve(s32 kind)
{
    ScaleCurve* curve;
    switch (kind) {
    case SCALE_CURVE_KIND_AXIS:
        curve = (ScaleCurve*)AllocateZeroedFrontMemory(sizeof(AxisScaleCurve));
        curve->vt = &g_axisScaleCurveMethods;
        break;
    case SCALE_CURVE_KIND_KEYED:
        curve = (ScaleCurve*)AllocateZeroedFrontMemory(sizeof(KeyedScaleCurve));
        curve->vt = &g_keyedScaleCurveMethods;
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

// The same for a ScalarCurveKind.
ScalarCurve* CreateScalarCurve(u32 kind)
{
    ScalarCurve* curve;
    switch (kind) {
    case SCALAR_CURVE_KIND_HERMITE:
        curve = (ScalarCurve*)AllocateZeroedFrontMemory(sizeof(HermiteScalarCurve));
        curve->vt = &g_hermiteScalarCurveMethods;
        break;
    case SCALAR_CURVE_KIND_BEZIER:
        curve = (ScalarCurve*)AllocateZeroedFrontMemory(sizeof(BezierScalarCurve));
        curve->vt = &g_bezierScalarCurveMethods;
        break;
    case SCALAR_CURVE_KIND_ANGLE_BLEND:
        curve = (ScalarCurve*)AllocateZeroedFrontMemory(sizeof(AngleBlendScalarCurve));
        curve->vt = &g_angleBlendScalarCurveMethods;
        break;
    case SCALAR_CURVE_KIND_WEIGHT_BLEND:
        curve = (ScalarCurve*)AllocateZeroedFrontMemory(sizeof(WeightBlendScalarCurve));
        curve->vt = &g_weightBlendScalarCurveMethods;
        break;
    case SCALAR_CURVE_KIND_LINEAR:
        curve = (ScalarCurve*)AllocateZeroedFrontMemory(sizeof(LinearScalarCurve));
        curve->vt = &g_linearScalarCurveMethods;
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

// Creates a pose source of a kind for owner. InsertPoseSource then puts it in the owner's list.
PoseSource* CreatePoseSource(World* world, PlacedObject* owner, const PoseSourceMethods* methods)
{
    PoseSource* source = (PoseSource*)PopZeroedFreeSlot(&world->poseSourcePool);
    source->vt = methods;
    methods->init(source, owner);
    return source;
}

// Creates a copy of a pose source for another owner.
PoseSource* ClonePoseSource(PoseSource* self, World* world, PlacedObject* owner)
{
    PoseSource* source = CreatePoseSource(world, owner, &g_restPoseSourceMethods);
    source->vt->copy(source, self);
    return source;
}

void CopyPoseSource(PoseSource* self, PoseSource* src)
{
    PoseSourceLink savedLink = self->link;
    PlacedObject* savedOwner = self->owner;
    CopyMemory(self, src, g_currentWorld->poseSourcePool.size);
    self->link = savedLink;
    self->owner = savedOwner;
}

void InitPoseSource(PoseSource* self, PlacedObject* owner)
{
    s8 unset = POSE_SOURCE_MODE_UNSET;
    self->owner = owner;
    self->scaleMode = unset;
    self->morphMode = POSE_SOURCE_MODE_UNSET;
    self->rotationMode = unset;
    self->positionMode = unset;
}

// Removes the source and has the owner choose its sources again. If that leaves the owner without one for its
// position (or rotation) and the flags say so, a collider goes on with the velocity (or spin) it has as far as
// its anchor lets it, and any other object stops.
void ReleasePoseSource(PoseSource* self, s32 flags)
{
    PlacedObject* owner = self->owner;
    Vec4 constrained;
    RemoveFromList(&owner->poseSources, self);
    PoseSource* positionSource = owner->positionSource;
    PoseSource* rotationSource = owner->rotationSource;
    owner->descriptor()->chooseActivePoseSources(owner);
    if (self == positionSource && !owner->positionSource && (flags & RELEASE_CONSTRAIN_VELOCITY) != 0) {
        if ((owner->desc->flags & CLASS_FLAG_COLLIDER) != 0) {
            ConstrainColliderVector((Collider*)owner, &((Collider*)owner)->linearAnchor, &owner->velocity, &constrained, NULL);
            owner->descriptor()->setVelocity(owner, &constrained);
        } else {
            SetPlacedObjectVelocity(owner, &g_zeroVector);
        }
    }
    if (self == rotationSource && !owner->rotationSource && (flags & RELEASE_CONSTRAIN_SPIN) != 0) {
        if ((owner->desc->flags & CLASS_FLAG_COLLIDER) != 0) {
            ConstrainColliderVector((Collider*)owner, &((Collider*)owner)->angularAnchor, &owner->spin,
                                    &constrained, NULL);
            owner->descriptor()->setSpin(owner, &constrained);
        } else {
            SetPlacedObjectSpin(owner, &g_zeroVector);
        }
    }
    PushFreeSlot(&owner->world->poseSourcePool, self);
}

void GetRestPosition(PoseSource* self, f32 lead, Vec4* outPosition, Vec4* outVelocity)
{
    *outPosition = self->owner->initialPos;
    *outVelocity = g_zeroVector;
    if (self->owner->descriptor()->adjustPosePosition) {
        self->owner->descriptor()->adjustPosePosition(self->owner, outPosition, outVelocity);
    }
}

void GetRestRotation(PoseSource* self, f32 lead, Mat3* outRotation, Vec4* outSpin)
{
    *outRotation = self->owner->initialRot;
    *outSpin = g_zeroVector;
    self->owner->descriptor()->applyFrameOffsetToPose(self->owner, outRotation, outSpin);
}

void GetRestChainTwist(PoseSource* self, f32* outTwist, f32* outRate)
{
    LinkRecord* link = self->owner->linkRecord;
    *outTwist = link->restChainTwist;
    *outRate = 0.0f;
}

void GetIdentityScaleMatrix(PoseSource* self, Mat3* out)
{
    *out = g_identityMatrix;
}

f32 GetRestMorphWeight(PoseSource* self, s32 channel)
{
    return self->owner->model.defaultMorphWeights[channel];
}

// Sets the position and rotation modes to the owner's defaults, or for an owner that names none, to ramp for
// a collider and to snap for a locked one or an object that is not a collider.
void ChoosePoseSourceModes(PoseSource* self)
{
    PlacedObject* owner = self->owner;
    Collider* collider = (owner->desc->flags & CLASS_FLAG_COLLIDER) ? (Collider*)owner : NULL;
    s8 positionMode = owner->defaultPositionMode;
    if (positionMode != POSE_SOURCE_MODE_UNSET) {
        self->positionMode = positionMode;
    } else if (!collider || collider->linearAnchor.mode == ANCHOR_LOCKED) {
        self->positionMode = POSE_SOURCE_MODE_SNAP;
    } else {
        self->positionMode = POSE_SOURCE_MODE_RAMP;
    }
    s8 rotationMode = owner->defaultRotationMode;
    if (rotationMode != POSE_SOURCE_MODE_UNSET) {
        self->rotationMode = rotationMode;
    } else if (!collider || collider->angularAnchor.mode == ANCHOR_LOCKED) {
        self->rotationMode = POSE_SOURCE_MODE_SNAP;
    } else {
        self->rotationMode = POSE_SOURCE_MODE_RAMP;
    }
}

// Puts the owner in the source's pose now, not at its next step: the parts this source gives that are in
// snap mode, or with force all it gives.
void ApplyPoseSource(PoseSource* self, s32 force)
{
    PlacedObject* owner = self->owner;

    if (self == owner->positionSource && (force != 0 || self->positionMode == POSE_SOURCE_MODE_SNAP)) {
        Vec4 position;
        Vec4 velocity;
        self->vt->getPosition(self, 0.0f, &position, &velocity);
        owner->descriptor()->setPosition(owner, &position);
        owner->descriptor()->setVelocity(owner, &velocity);
    }
    if (self == owner->rotationSource && (force != 0 || self->rotationMode == POSE_SOURCE_MODE_SNAP)) {
        Vec4 spin;
        Mat3 rotation;
        self->vt->getRotation(self, 0.0f, &rotation, &spin);
        owner->descriptor()->setRotation(owner, &rotation);
        owner->descriptor()->setSpin(owner, &spin);
    }
}

// The acceleration of an object on a spring to a target: the pull of positionSpring toward the target's
// position, and that of velocitySpring toward its velocity, which at most reaches it within the frame.
void ComputePositionSpringAcceleration(PlacedObject* self, f32 dt, Vec4* targetPos, Vec4* targetVelocity, Vec4* out)
{
    Vec4 acceleration = g_zeroVector;
    Vec4 offset;
    f32* spring = self->positionSpring->gains;
    if (spring) {
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*targetPos), Vu0::Q(self->pos));
        f32 distance = Vu0::ToFloat(Vu0::Length(Vu0::Q(offset)));
        if (distance > POSE_EPSILON) {
            f32 strength = spring[2] * distance + spring[1] + spring[0] / distance;
            Vu0::Q(acceleration) = Vu0::MulX(Vu0::Q(offset), Vu0::Scalar(strength));
        }
    }
    f32* damping = self->velocitySpring->gains;
    if (damping) {
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*targetVelocity), Vu0::Q(self->velocity));
        f32 difference = Vu0::ToFloat(Vu0::Length(Vu0::Q(offset)));
        if (difference > POSE_EPSILON) {
            f32 strength = damping[2] * difference + damping[1] + damping[0] / difference;
            f32 limit = 1.0f / dt;
            if (limit < strength) {
                strength = limit;
            }
            Vu0::Q(acceleration) = Vu0::MulAddX(Vu0::Q(acceleration), Vu0::Q(offset), Vu0::Scalar(strength));
        }
    }
    *out = acceleration;
}

// The step of the clock the owner runs on.
static inline f32 GetOwnerClockStep(PlacedObject* owner)
{
    if (owner->frameStepClock != 0) {
        return g_gameClock.step;
    }
    return g_gameClock.dt;
}

// The time of the clock the owner runs on.
static inline f32 GetOwnerClockTime(PlacedObject* owner)
{
    if (owner->frameStepClock != 0) {
        return g_gameClock.elapsed;
    }
    return g_gameClock.time;
}

// Moves the owner toward the position the source gives, by a frame's step, as positionMode says.
void ApplyPoseSourcePosition(PoseSource* self)
{
    PlacedObject* owner = self->owner;
    Vec4 sourcePos;
    Vec4 sourceVelocity;
    f32 dt = GetOwnerClockStep(owner);
    f32 now = GetOwnerClockTime(owner);
    self->vt->getPosition(self, 0.0f, &sourcePos, &sourceVelocity);
    switch (self->positionMode) {
    case POSE_SOURCE_MODE_SNAP:
    case POSE_SOURCE_MODE_SETTLED:
        owner->pos = sourcePos;
        owner->velocity = sourceVelocity;
        break;
    case POSE_SOURCE_MODE_SPRING: {
        Vec4 acceleration;
        ComputePositionSpringAcceleration(owner, dt, &sourcePos, &sourceVelocity, &acceleration);
        Vu0::Q(acceleration) = Vu0::Add(Vu0::Q(acceleration), Vu0::Q(owner->acceleration));
        Vu0::Q(owner->pos) =
            Vu0::MulAddX2WeightFirst(Vu0::Vec::Of(owner->pos), Vu0::Vec::Scalar(dt), Vu0::Vec::Of(owner->velocity),
                                     Vu0::Vec::Scalar(dt * (dt * 0.5f)), Vu0::Vec::Of(acceleration)).q;
        Vu0::Q(owner->velocity) = Vu0::MulAddX(Vu0::Vec::Of(owner->velocity), Vu0::Vec::Of(acceleration), Vu0::Vec::Scalar(dt)).q;
        break;
    }
    case POSE_SOURCE_MODE_RAMP:
    case POSE_SOURCE_MODE_RAMP_BY_END:
    case POSE_SOURCE_MODE_RAMP_HOLD: {
        Vec4 offset;
        Vec4 dir;
        Vec4 sideVelocity;
        RampProfile profile;
        f32 speed;
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(sourcePos), Vu0::Q(owner->pos));
        dir = offset;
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
        // The owner's ramp is relative to the source, which may be moving itself.
        f32 alongSpeed = SplitVectorAlongAxis(&sourceVelocity, &dir, NULL, &sideVelocity);
        profile.ramp.maxSpeed = owner->positionRamp->ramp.maxSpeed + alongSpeed;
        profile.ramp.endSpeed = owner->positionRamp->ramp.endSpeed + alongSpeed;
        profile.ramp.rampTime = owner->positionRamp->ramp.rampTime;
        f32 reach = ApproachValueWithRamp(0.0f, dist, dt, &profile.ramp, &speed);
        if (self->positionMode == POSE_SOURCE_MODE_RAMP_BY_END) {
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
            Vu0::Q(owner->velocity) = Vu0::MulAddX(Vu0::Vec::Of(sideVelocity), Vu0::Vec::Of(dir), Vu0::Vec::LoadScalar(speed)).q;
        }
        break;
    }
    case POSE_SOURCE_MODE_TIMED_BLEND: {
        f32 end = self->endTime;
        f32 left = end - now;
        if (left < dt) {
            // Arrived: go on with the source for the rest of the frame.
            Vec4 overshoot;
            Vu0::Q(overshoot) = Vu0::FromFloat(now + dt - end);
            Vu0::Q(owner->pos) = Vu0::MulAddX(Vu0::Q(sourcePos), Vu0::Q(sourceVelocity), Vu0::Q(overshoot));
            owner->velocity = sourceVelocity;
        } else {
            Vec4 nextPos;
            Vec4 nextVelocity;
            EvaluateHermiteVectorSegment(left, dt, 1.0f, &owner->pos, &owner->velocity, &sourcePos, &sourceVelocity,
                                         &nextPos, &nextVelocity, NULL);
            owner->pos = nextPos;
            owner->velocity = nextVelocity;
        }
        break;
    }
    }
}

// The angular acceleration of an object on a spring to a target: the pull of rotationSpring toward the
// target's rotation, and that of spinSpring toward its spin, which at most reaches it within the frame.
void ComputeRotationSpringAcceleration(PlacedObject* self, f32 dt, Mat3* targetRot, Vec4* targetSpin, Vec4* out)
{
    Vec4 acceleration = g_zeroVector;
    if (self->rotationSpring) {
        Mat3 turn;
        Vec4 axis;
        f32 angle;
        ComputeTurnBetweenRotations(&self->rot, targetRot, &turn);
        ConvertMatrixToAxisAngle(&turn, &angle, &axis);
        if (angle > POSE_EPSILON) {
            f32* spring = self->rotationSpring->gains;
            f32 strength = spring[2] * angle * angle + spring[1] * angle + spring[0];
            Vu0::Q(acceleration) = Vu0::MulX(Vu0::Q(axis), Vu0::Scalar(strength));
        }
    }
    if (self->spinSpring) {
        Vec4 offset;
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*targetSpin), Vu0::Q(self->spin));
        f32 difference = Vu0::ToFloat(Vu0::Length(Vu0::Q(offset)));
        if (difference > POSE_EPSILON) {
            f32* damping = self->spinSpring->gains;
            f32 strength = damping[2] * difference + damping[1] + damping[0] / difference;
            f32 limit = 1.0f / dt;
            if (limit < strength) {
                strength = limit;
            }
            Vu0::Q(acceleration) = Vu0::MulAddX(Vu0::Q(acceleration), Vu0::Q(offset), Vu0::Scalar(strength));
        }
    }
    *out = acceleration;
}

static inline s32 IsPoseSpinNegligible(const Vec4& spin)
{
    return fabsf(Vu0::ToFpuFloat(Vu0::Q(spin))) < POSE_EPSILON
        && fabsf(Vu0::ToFloatY(Vu0::Q(spin))) < POSE_EPSILON
        && fabsf(Vu0::ToFloatZ(Vu0::Q(spin))) < POSE_EPSILON;
}

// Turns the owner toward the rotation the source gives, by a frame's step, as rotationMode says, and with it
// the twist of the owner's two-segment chain. A ramp settles once both have arrived.
void ApplyPoseSourceRotation(PoseSource* self)
{
    PlacedObject* owner = self->owner;
    Mat3 sourceRot;
    Vec4 sourceSpin;
    f32 sourceTwist;
    f32 sourceTwistRate;
    s32 hasTwist;
    f32 dt = GetOwnerClockStep(owner);
    f32 now = GetOwnerClockTime(owner);
    self->vt->getRotation(self, 0.0f, &sourceRot, &sourceSpin);
    if (owner->linkRecord && (owner->linkRecord->flags & LINK_TWO_SEGMENT_CHAIN)) {
        self->vt->getChainTwist(self, &sourceTwist, &sourceTwistRate);
        hasTwist = 1;
    } else {
        hasTwist = 0;
    }
    switch (self->rotationMode) {
    case POSE_SOURCE_MODE_SNAP:
    case POSE_SOURCE_MODE_SETTLED:
        owner->rot = sourceRot;
        owner->spin = sourceSpin;
        if (hasTwist) {
            owner->linkRecord->chainTwist = sourceTwist;
            owner->linkRecord->chainTwistRate = sourceTwistRate;
        }
        break;
    case POSE_SOURCE_MODE_SPRING: {
        Vec4 acceleration;
        Vec4 step;
        Mat3 turn;
        ComputeRotationSpringAcceleration(owner, dt, &sourceRot, &sourceSpin, &acceleration);
        Vu0::Q(acceleration) = Vu0::Add(Vu0::Q(acceleration), Vu0::Q(owner->spinAcceleration));
        Vu0::Vec dtScalar;
        dtScalar.q = Vu0::ScalarInGpr(dt);
        Vu0::Q(step) = Vu0::MulXSum(Vu0::Vec::Of(owner->spin), dtScalar, Vu0::Vec::Of(acceleration),
                                    Vu0::Vec::Scalar(dt * (dt * 0.5f))).q;
        BuildRotationFromVector(&step, &turn);
        MulRotationInto(&owner->rot, turn, owner->rot);
        OrthonormalizeMatrix(&owner->rot);
        Vu0::Q(owner->spin) = Vu0::MulAddX(Vu0::Vec::Of(owner->spin), Vu0::Vec::Of(acceleration),
                                                      Vu0::Vec::ScalarInGpr(dt)).q;
        if (hasTwist) {
            owner->linkRecord->chainTwist =
                ApproachValueWithRamp(owner->linkRecord->chainTwist, sourceTwist, dt, &owner->rotationRamp->ramp,
                                      &owner->linkRecord->chainTwistRate);
        }
        break;
    }
    case POSE_SOURCE_MODE_RAMP:
    case POSE_SOURCE_MODE_RAMP_BY_END:
    case POSE_SOURCE_MODE_RAMP_HOLD: {
        Mat3 turn;
        Vec4 axis;
        Vec4 sideSpin;
        RampProfile profile;
        f32 angle;
        f32 rate;
        s32 settled = 0;
        ComputeTurnBetweenRotations(&owner->rot, &sourceRot, &turn);
        ConvertMatrixToAxisAngle(&turn, &angle, &axis);
        // The owner's ramp is relative to the source, which may be turning itself.
        f32 alongRate = SplitVectorAlongAxis(&sourceSpin, &axis, NULL, &sideSpin);
        profile.ramp.maxSpeed = owner->rotationRamp->ramp.maxSpeed + alongRate;
        profile.ramp.endSpeed = owner->rotationRamp->ramp.endSpeed + alongRate;
        profile.ramp.rampTime = owner->rotationRamp->ramp.rampTime;
        f32 reach = ApproachValueWithRamp(0.0f, angle, dt, &profile.ramp, &rate);
        if (self->rotationMode == POSE_SOURCE_MODE_RAMP_BY_END) {
            f32 end = self->endTime;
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
            owner->spin = sourceSpin;
            settled = self->rotationMode != POSE_SOURCE_MODE_RAMP_HOLD;
        } else {
            BuildAxisAngleMatrix(&axis, reach, &turn);
            MulRotationInto(&owner->rot, turn, owner->rot);
            OrthonormalizeMatrix(&owner->rot);
            Vu0::Q(owner->spin) = Vu0::MulAddX(Vu0::Q(sideSpin), Vu0::Q(axis), Vu0::LoadScalar(rate));
        }
        if (hasTwist) {
            owner->linkRecord->chainTwist =
                ApproachValueWithRamp(owner->linkRecord->chainTwist, sourceTwist, dt, &owner->rotationRamp->ramp,
                                      &owner->linkRecord->chainTwistRate);
            if (owner->linkRecord->chainTwist != sourceTwist) {
                settled = 0;
            }
        }
        if (settled) {
            self->rotationMode = POSE_SOURCE_MODE_SETTLED;
        }
        break;
    }
    case POSE_SOURCE_MODE_TIMED_BLEND: {
        f32 left = self->endTime - now;
        if (left <= dt) {
            if (IsPoseSpinNegligible(sourceSpin)) {
                owner->rot = sourceRot;
                owner->spin = g_zeroVector;
            } else {
                // Arrived: go on with the source for the rest of the frame.
                Vec4 step;
                Mat3 turn;
                Vu0::Q(step) = Vu0::MulX(Vu0::Q(sourceSpin), Vu0::Scalar(now + dt - self->endTime));
                BuildRotationFromVector(&step, &turn);
                owner->rot = MulRotation(turn, sourceRot);
                owner->spin = sourceSpin;
            }
            if (hasTwist) {
                owner->linkRecord->chainTwist = sourceTwist;
                owner->linkRecord->chainTwistRate = 0.0f;
            }
        } else {
            Mat3 nextRot;
            Vec4 nextSpin;
            BlendRotationsWithSpin(left, dt, 1.0f, &owner->rot, &owner->spin, &sourceRot, &sourceSpin, &nextRot,
                                   &nextSpin, NULL);
            owner->rot = nextRot;
            owner->spin = nextSpin;
            if (hasTwist) {
                EvaluateHermiteSegment(left, dt, 1.0f, owner->linkRecord->chainTwist, owner->linkRecord->chainTwistRate,
                                       sourceTwist, sourceTwistRate, &owner->linkRecord->chainTwist,
                                       &owner->linkRecord->chainTwistRate, NULL);
            }
        }
        break;
    }
    }
}

// Moves the weight of a morph channel of the owner's model toward the one the source gives, by a frame's
// step.
void ApplyPoseSourceMorphWeight(PoseSource* self, s32 channel)
{
    f32 target = self->vt->getMorphWeight(self, channel);
    switch (self->morphMode) {
    case POSE_SOURCE_MODE_SNAP:
        self->owner->model.morphWeights[channel] = target;
        break;
    case POSE_SOURCE_MODE_RAMP: {
        f32 current = self->owner->model.morphWeights[channel];
        self->owner->model.morphWeights[channel] =
            ApproachValueWithRamp(current, target, GetOwnerClockStep(self->owner), &g_morphRampProfile.ramp, NULL);
        break;
    }
    }
}

// The position and velocity an object is to have lead seconds ahead: its source's, or where its velocity
// takes it.
void GetPlacedObjectPositionAhead(PlacedObject* self, f32 lead, Vec4* outPosition, Vec4* outVelocity)
{
    Vec4 leadVector;
    PoseSource* source = self->positionSource;
    if (lead == 0.0f) {
        *outPosition = self->pos;
        *outVelocity = self->velocity;
    } else if (source) {
        source->vt->getPosition(source, lead, outPosition, outVelocity);
    } else {
        u128 velocity = Vu0::Q(self->velocity);
        Vu0::Q(leadVector) = Vu0::FromFloat(lead);
        Vu0::Q(*outVelocity) = velocity;
        Vu0::Q(*outPosition) = Vu0::Add(Vu0::Q(self->pos), Vu0::MulX(velocity, Vu0::Q(leadVector)));
    }
}

// The rotation and spin an object is to have lead seconds ahead, in the same way.
void GetPlacedObjectRotationAhead(PlacedObject* self, f32 lead, Mat3* outRotation, Vec4* outSpin)
{
    Vec4 turn;
    Mat3 turnRotation;
    Vec4 leadVector;
    PoseSource* source = self->rotationSource;
    if (lead == 0.0f) {
        *outRotation = self->rot;
        *outSpin = self->spin;
    } else if (source) {
        source->vt->getRotation(source, lead, outRotation, outSpin);
    } else {
        u128 spin = Vu0::Q(self->spin);
        Vu0::Q(leadVector) = Vu0::FromFloat(lead);
        Vu0::Q(*outSpin) = spin;
        Vu0::Q(turn) = Vu0::MulX(spin, Vu0::Q(leadVector));
        BuildRotationFromVector(&turn, &turnRotation);
        MulRotationInto(outRotation, turnRotation, self->rot);
    }
}

// Has the owner ramp to the source again, after a change that may have put it off its pose.
void UnsettlePoseSource(PoseSource* self)
{
    if (self->positionMode == POSE_SOURCE_MODE_SETTLED) {
        self->positionMode = POSE_SOURCE_MODE_RAMP;
    }
    if (self->rotationMode == POSE_SOURCE_MODE_SETTLED) {
        self->rotationMode = POSE_SOURCE_MODE_RAMP;
    }
}

void InitStoredPoseSource(StoredPoseSource* self, PlacedObject* owner)
{
    InitPoseSource(self, owner);
    self->pos = owner->initialPos;
    self->rot = owner->initialRot;
    LinkRecord* link = owner->linkRecord;
    if (link && link->flags & LINK_TWO_SEGMENT_CHAIN) {
        self->chainTwist = link->restChainTwist;
    }
    self->scale = g_identityMatrix;
    self->morphWeightCount = owner->model.morphWeightCount;
    self->morphWeights = owner->model.defaultMorphWeights;
}

void GetStoredPosition(StoredPoseSource* self, f32 lead, Vec4* outPosition, Vec4* outVelocity)
{
    *outPosition = self->pos;
    *outVelocity = self->velocity;
    if (self->owner->descriptor()->adjustPosePosition) {
        self->owner->descriptor()->adjustPosePosition(self->owner, outPosition, outVelocity);
    }
}

void GetStoredRotation(StoredPoseSource* self, f32 lead, Mat3* outRotation, Vec4* outSpin)
{
    *outRotation = self->rot;
    *outSpin = self->spin;
    self->owner->descriptor()->applyFrameOffsetToPose(self->owner, outRotation, outSpin);
}

void GetStoredChainTwist(StoredPoseSource* self, f32* outTwist, f32* outRate)
{
    *outTwist = self->chainTwist;
    *outRate = self->chainTwistRate;
}

void GetStoredScaleMatrix(StoredPoseSource* self, Mat3* out)
{
    *out = self->scale;
}

f32 GetStoredMorphWeight(StoredPoseSource* self, s32 channel)
{
    return self->morphWeights[channel];
}

void InitLinkedPoseSource(LinkedPoseSource* self, PlacedObject* owner)
{
    InitPoseSource(self, owner);
    self->pos = &owner->initialPos;
    self->rot = &owner->initialRot;
    self->morphWeightCount = &owner->model.morphWeightCount;
    self->velocity = &g_zeroVector;
    self->spin = &g_zeroVector;
    self->morphWeights = owner->model.defaultMorphWeights;
    LinkRecord* link = owner->linkRecord;
    if (link && link->flags & LINK_TWO_SEGMENT_CHAIN) {
        self->chainTwistRate = &g_zeroVector.x;
        self->chainTwist = &link->restChainTwist;
    }
    self->scale = &g_identityMatrix;
}

void GetLinkedPosition(LinkedPoseSource* self, f32 lead, Vec4* outPosition, Vec4* outVelocity)
{
    *outPosition = *self->pos;
    *outVelocity = *self->velocity;
    if (self->owner->descriptor()->adjustPosePosition) {
        self->owner->descriptor()->adjustPosePosition(self->owner, outPosition, outVelocity);
    }
}

void GetLinkedRotation(LinkedPoseSource* self, f32 lead, Mat3* outRotation, Vec4* outSpin)
{
    *outRotation = *self->rot;
    *outSpin = *self->spin;
    self->owner->descriptor()->applyFrameOffsetToPose(self->owner, outRotation, outSpin);
}

void GetLinkedChainTwist(LinkedPoseSource* self, f32* outTwist, f32* outRate)
{
    *outTwist = *self->chainTwist;
    *outRate = *self->chainTwistRate;
}

void GetLinkedScaleMatrix(LinkedPoseSource* self, Mat3* out)
{
    *out = *self->scale;
}

f32 GetLinkedMorphWeight(LinkedPoseSource* self, s32 channel)
{
    return self->morphWeights[channel];
}

void InitOffsetPoseSource(StoredPoseSource* self, PlacedObject* owner)
{
    InitPoseSource(self, owner);
    Mat3* rotation = &self->rot;
    Mat3* scale = &self->scale;
    *rotation = g_identityMatrix;
    *scale = g_identityMatrix;
}

// The next source down the owner's list that gives a part of the pose, by its mode field; null when a source
// ends the chain or none does.
static inline PoseSource* FindNextGivingSource(PoseSource* self, s8 PoseSource::*mode)
{
    PoseSource* next = self;
    while ((next = next->link.next)) {
        s8 nextMode = next->*mode;
        if (nextMode == POSE_SOURCE_MODE_END_OF_CHAIN) {
            next = NULL;
            break;
        }
        if (nextMode != POSE_SOURCE_MODE_UNSET) {
            break;
        }
    }
    return next;
}

void GetOffsetPosition(StoredPoseSource* self, f32 lead, Vec4* outPosition, Vec4* outVelocity)
{
    PoseSource* next = FindNextGivingSource(self, &PoseSource::positionMode);
    if (next) {
        next->vt->getPosition(next, lead, outPosition, outVelocity);
    } else {
        GetRestPosition(self, lead, outPosition, outVelocity);
    }
    Vu0::Q(*outPosition) = Vu0::Add(Vu0::Q(*outPosition), Vu0::Q(self->pos));
    Vu0::Q(*outVelocity) = Vu0::Add(Vu0::Q(*outVelocity), Vu0::Q(self->velocity));
}

void GetOffsetRotation(StoredPoseSource* self, f32 lead, Mat3* outRotation, Vec4* outSpin)
{
    PoseSource* next = FindNextGivingSource(self, &PoseSource::rotationMode);
    if (next) {
        next->vt->getRotation(next, lead, outRotation, outSpin);
    } else {
        GetRestRotation(self, lead, outRotation, outSpin);
    }
    MulRotationInto(outRotation, self->rot, *outRotation);
    Vu0::Q(*outSpin) = Vu0::Add(Vu0::RotateVecRows(self->rot, Vu0::Q(*outSpin)), Vu0::Q(self->spin));
}

// An offset source has no twist of its own to add.
void GetOffsetChainTwist(PoseSource* self, f32* outTwist, f32* outRate)
{
    PoseSource* next = FindNextGivingSource(self, &PoseSource::rotationMode);
    if (next) {
        next->vt->getChainTwist(next, outTwist, outRate);
    } else {
        GetRestChainTwist(self, outTwist, outRate);
    }
}

void GetOffsetScaleMatrix(StoredPoseSource* self, Mat3* out)
{
    Mat3 base;
    PoseSource* next = FindNextGivingSource(self, &PoseSource::scaleMode);
    if (next) {
        next->vt->getScaleMatrix(next, &base);
    } else {
        GetIdentityScaleMatrix(NULL, &base);
    }
    *out = MulRotation(self->scale, base);
}

// An offset source does not offset morph weights: the weight is 0.
f32 GetOffsetMorphWeight(PoseSource* self, s32 channel)
{
    return 0.0f;
}

void InitVelocityAimPoseSource(VelocityAimPoseSource* self, PlacedObject* owner)
{
    InitPoseSource(self, owner);
    self->tiltScale = 1.0f;
    self->sampleTime = 0.25f;
}

// Turns the owner's x axis along its velocity and its z axis up, against gravity, and tilts it toward the
// acceleration its position source is about to give it, as a rider leans into a turn.
// Bug: only a track's position curve takes a null position; any other position source writes to address 0.
void GetVelocityAimRotation(VelocityAimPoseSource* self, f32 lead, Mat3* outRotation, Vec4* outSpin)
{
    Vec4 up;
    Vec4 aheadVelocity;
    Vec4* upOut = &up;
    PlacedObject* owner = self->owner;
    PoseSource* source = owner->positionSource;
    Vu0::Vec antiGravity;
    if ((owner->desc->flags & CLASS_FLAG_COLLIDER) != 0) {
        antiGravity = Vu0::MulX(Vu0::Vec::Of(((Collider*)owner)->gravity), Vu0::Vec::Scalar(-1.0f));
    } else {
        antiGravity = Vu0::MulX(Vu0::Vec::Of(owner->world->gravity), Vu0::Vec::Scalar(-1.0f));
    }
    Vu0::Q(*upOut) = antiGravity.q;
    if (source && self->sampleTime != 0.0f && self->tiltScale != 0.0f) {
        source->vt->getPosition(source, self->sampleTime, NULL, &aheadVelocity);
        u128 tilt = Vu0::LoadScalar(self->tiltScale);
        Vu0::Q(up) = Vu0::MulAddX(Vu0::Q(up), Vu0::DivX(Vu0::Sub(Vu0::Q(aheadVelocity), Vu0::Q(owner->velocity)),
                                                        Vu0::LoadScalar(self->sampleTime)), tilt);
    }
    BuildBasisFromXAndZHint(&owner->velocity, &up, outRotation);
    *outSpin = g_zeroVector;
}

void ReleaseTrackPoseSource(TrackPoseSource* self, s32 flags)
{
    AnimationPlayer* player = self->player;
    RemoveFromList(&player->followers, self);
    if (player->driven == self) {
        player->driven = NULL;
    }
    ReleasePoseSource(self, flags);
}

void CopyTrackPoseSource(TrackPoseSource* self, PoseSource* src)
{
    AnimationPlayer* savedPlayer = self->player;
    TrackPoseSourceLink savedLink = self->playerLink;
    CopyPoseSource(self, src);
    self->playerLink = savedLink;
    self->player = savedPlayer;
}

// The time a player will be at lead seconds ahead, with its end mode applied.
static inline void GetPlayerTimeAhead(AnimationPlayer* player, f32 lead, f32* sampleTime)
{
    f32 sampleSpeed;
    if (lead != 0.0f) {
        sampleSpeed = player->speed;
        *sampleTime = player->time + lead * sampleSpeed;
        ApplyAnimationLoopMode(player, sampleTime, &sampleSpeed);
    } else {
        *sampleTime = player->time;
    }
}

void GetTrackPosition(TrackPoseSource* self, f32 lead, Vec4* outPosition, Vec4* outVelocity)
{
    AnimationPlayer* player = self->player;
    AnimationTrack* track = &player->anim->tracks[self->trackIndex];
    if (track->pos) {
        f32 sampleTime;
        GetPlayerTimeAhead(player, lead, &sampleTime);
        // A timed blend arrives at the pose the track will have by then.
        if (self->positionMode == POSE_SOURCE_MODE_TIMED_BLEND) {
            f32 remaining = self->endTime - g_gameClock.time - player->delay;
            if (remaining > 0.0f) {
                sampleTime += remaining * player->speed;
            }
        }
        track->pos->vt->evaluate(track->pos, self->owner, sampleTime, player->speed, 0, outPosition, outVelocity);
        return;
    }
    GetRestPosition(self, lead, outPosition, outVelocity);
}

void GetTrackRotation(TrackPoseSource* self, f32 lead, Mat3* outRotation, Vec4* outSpin)
{
    PlacedObject* owner = self->owner;
    AnimationPlayer* player = self->player;
    AnimationTrack* track = &player->anim->tracks[self->trackIndex];
    if (track->rot) {
        f32 sampleTime;
        GetPlayerTimeAhead(player, lead, &sampleTime);
        if (self->rotationMode == POSE_SOURCE_MODE_TIMED_BLEND) {
            f32 remaining = self->endTime - g_gameClock.time - player->delay;
            if (remaining > 0.0f) {
                sampleTime += remaining * player->speed;
            }
        }
        track->rot->vt->evaluate(track->rot, owner, 0, outRotation, outSpin, sampleTime, player->speed);
        return;
    }
    GetRestRotation(self, lead, outRotation, outSpin);
}

void GetTrackChainTwist(TrackPoseSource* self, f32* outTwist, f32* outRate)
{
    PlacedObject* owner = self->owner;
    AnimationPlayer* player = self->player;
    AnimationTrack* track = &player->anim->tracks[self->trackIndex];
    ScalarCurve* curve = track->chainTwist;
    if (curve) {
        curve->vt->evaluate(curve, owner, player->time, player->speed, 0, outTwist, outRate);
    } else {
        GetRestChainTwist(self, outTwist, outRate);
    }
}

void GetTrackScaleMatrix(TrackPoseSource* self, Mat3* out)
{
    PlacedObject* owner = self->owner;
    AnimationPlayer* player = self->player;
    AnimationTrack* track = &player->anim->tracks[self->trackIndex];
    ScaleCurve* curve = track->scale;
    if (curve) {
        curve->vt->evaluate(curve, owner, 0, out, player->time);
    } else {
        GetIdentityScaleMatrix(self, out);
    }
}

f32 GetTrackMorphWeight(TrackPoseSource* self, s32 channel)
{
    AnimationPlayer* player = self->player;
    AnimationTrack* track = &player->anim->tracks[self->trackIndex];
    ScalarCurve* curve = track->morphs[channel];
    f32 weight;
    curve->vt->evaluate(curve, self->owner, player->time, player->speed, 0, &weight, NULL);
    return weight;
}
