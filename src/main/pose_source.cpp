// SPDX-License-Identifier: CC0-1.0
// 0x11E560 to 0x1233C0: the stream reader ApplyPropertyRecord (its three jump tables open the file's
// .rodata at 0x249870), the keyed curves (method tables g_weightCurveKind0Methods to g_scaleCurveKind1Methods) and the
// attachments that give a placed object its position and orientation (method tables g_ownerPoseSourceMethods
// to g_aimPoseSourceBases and g_trackPoseSourceMethods), with the object methods GetPlacedObjectPositionAt and GetPlacedObjectRotationAt that
// read them. The state trigger code at 0x1233C0 starts the next file.
#include "common.h"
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
#include "functions/pooled_object.h"
#include "functions/pose_source.h"
#include "functions/state_walker.h"
#include "functions/value_pools.h"
#include "functions/warp_menu.h"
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

// The owner's slot 40 (PlacedObjectDescriptor::adjustAttachedPosition) is told what was asked.
typedef void (*VectorCurveToldFn)(PlacedObject* self, f32* values, f32* slopes);

// What FindCurveSegment gives back: the segment's length and the time into it,
// and the segment's first key.
struct CurveSegment { f32 diff; f32 delta; u8* ptr; };

// The owner's slot 41 (PlacedObjectDescriptor::applyFrameOffsetToPose) is told what was asked.
typedef void (*AxisRotationToldFn)(PlacedObject* self, void* rotation, void* rate);

// The angles and their rates EvaluateAxisCurves gives an axis rotation curve (EvaluateAxisRotationCurve).
struct AngleSample { s32 values[4]; s32 rates[4]; };

struct AxisCurveClosure {
    u8 firstRotation[0x30];
    u8 lastRotation[0x30];
    u8 turn[0x30];
    u8 axis[0x10];
    s32 count;
    f32* values;
    f32 angle;
};

// A class's property list (g_classPropertyLists) seen from its first descriptor pointer: the
// descriptor, then the word before the next one.
struct PropertyListSlot { void* node; s32 pad; };

typedef void (*PropertyMethodFn)(void);

union PropertyValues { ScriptValue buf[32]; f32 floats[8]; s32 words[2]; };

// The angles and their rates EvaluateVectorKeyCurve gives a keyed rotation curve (EvaluateKeyedRotationCurve).
struct KeyedAngleSample { u8 bytes[0x20]; };
typedef void (*KeyedRotationToldFn)(PlacedObject* self, void* rotation, void* rate);

// Gives the owner the position and the orientation this attachment gives (slots 29, 30, 32, 33).
struct PoseLocals {
    Vec4 pos;
    Vec4 vec;
    Mat3 rot;
};

// The owner's slot 40 (PlacedObjectDescriptor::adjustAttachedPosition) and 41 (applyFrameOffsetToPose) are told what was asked.
typedef void (*PositionToldFn)(PlacedObject* self, Vec4* position, Vec4* velocity);

typedef void (*OrientationToldFn)(PlacedObject* self, Mat3* rotation, Vec4* spin);

typedef void (*OwnerToldFn)(PlacedObject* self);

struct KeyedCurveClosure {
    u8 firstRotation[0x30];
    u8 lastRotation[0x30];
    u8 turn[0x30];
    u8 axis[0x10];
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

// The dispatch tables CreateWeightCurve gives each kind of curve: three functions, or one and a
// shared one, each table followed by a zero word.
extern const WeightCurveVt g_weightCurveKind0Methods;
extern const WeightCurveVt g_weightCurveKind1Methods;
extern const WeightCurveVt g_weightCurveKind2Methods;
extern const WeightCurveVt g_weightCurveKind3Methods;
extern const WeightCurveVt g_weightCurveKind4Methods;

extern "C" void* FillMemory(void* p, s32 value, s32 size);
void SortElements(void* base, u32 n, u32 size, s32 (*compare)(const void* x, const void* y));
void OrthonormalizeMatrix(Mat3* m);

f32 g_valueRampProfile[4] = { 3.0f, 1.0f, 0.1f, 0.0f };

// Fills the object property table with the built-in entries.
void InitObjectBuiltinTable(void)
{
    FillObjectPropertyTable();
}

// Creates an object of the class with this index in the class table: a zeroed record of the class's
// size, with its descriptor, id, parent, world and script scope set; it is added to the world's
// hash list by id and to the list of its class, and the class's method 0 runs. For class 0x6C the
// object is its own world.
BaseObject* CreateTypedRecord(s32 index, void* world, BaseObject* parent, s32 id, s32 scriptId)
{
    s32 off = index << 2;
    // address arithmetic over a variable index
    BaseObjectDescriptor* owner = *(BaseObjectDescriptor**)((u8*)g_classDescriptorTable + off);
    BaseObject* object = (BaseObject*)AllocateZeroedFrontMemory(owner->size);
    object->desc = owner;
    object->id = id;
    if (index == 0x6C) {
        world = object;
        InitWorldHashLists((u8*)object);
    }
    object->parent = parent;
    object->world = (World*)world;
    object->scriptScope = GetScriptEntryScope(scriptId, (World*)world);
    AppendToList((ObjectList*)(GetHashedSlot((u8*)object->world, object->id)), object);
    // address arithmetic over a variable index
    u8* base = (u8*)object->world->objectsById;
    void** slot = (void**)(base + off);
    object->nextById = (BaseObject*)*slot;
    *slot = object;
    object->desc->init(object);
    return object;
}

// Reads one property value from the stream by the descriptor and applies it to obj: with flag 0x400
// as a script call (arguments read into script values and passed to the setter), with 0x80 by
// storing it at the descriptor's offset, otherwise through a setter method. The types are byte,
// int, float, vectors of two to four floats, a rotation given as three floats and a 16-bit id.
// The call's result is destroyed before cur takes it, then the arguments from the last one down
// (while (args.buf != cur)), as retail's code has it.
void ApplyPropertyRecord(void* obj, PropertyDescriptor* desc, BufferedStream* stream)
{
    PropertyValues args;
    ScriptValue ret;
    u32 flags = desc->flags;
    if (flags & 0x400) {
        ScriptValue* init = args.buf;
        ScriptValue* result;
        s32 i;
        s32 argCount;
        s32 index;
        ScriptValue* cur;
        i = 31;
        result = &ret;
        for (; i != -1; i--) {
            InitScriptValue(init);
            init++;
        }
        argCount = desc->argCount;
        for (index = 0; index < argCount; index++) {
            u32 type = ReadBufferedS16(stream);
            switch (type) {
            case 0:
                { s32 value = ReadBufferedU8(stream); SetScriptValueBool(&args.buf[index], value); }
                break;
            case 5:
                { s32 value = ReadBufferedS32(stream); SetScriptValueInt(&args.buf[index], value); }
                break;
            case 1:
                { f32 value = ReadBufferedFloat(stream); SetScriptValueFloat(&args.buf[index], value); }
                break;
            case 6:
            case 7:
            case 14:
            case 15:
            case 16:
            case 17:
            case 20:
            {
                s32 value = ReadBufferedS16(stream);
                SetScriptValueInt(&args.buf[index], value);
                break;
            }
            case 9: {
                f32* value = (f32*)AcquireVectorBPayload();
                value[0] = ReadBufferedFloat(stream);
                value[1] = ReadBufferedFloat(stream);
                value[2] = ReadBufferedFloat(stream);
                SetScriptValueVectorB(&args.buf[index], value);
                break;
            }
            case 10: {
                f32* value = (f32*)AcquirePairPayload();
                value[0] = ReadBufferedFloat(stream);
                value[1] = ReadBufferedFloat(stream);
                SetScriptValuePair(&args.buf[index], value);
                break;
            }
            case 2: {
                f32* value = (f32*)AcquireVectorAPayload();
                value[0] = ReadBufferedFloat(stream);
                value[1] = ReadBufferedFloat(stream);
                value[2] = ReadBufferedFloat(stream);
                SetScriptValueVectorA(&args.buf[index], value);
                break;
            }
            default:
                if (((type & 0x7FFFFFFF) >> 12) == 1) {
                    s32 value = ReadBufferedS16(stream);
                    SetScriptValueInt(&args.buf[index], value);
                }
                break;
            }
        }
        desc->setter(result, obj, argCount, args.buf);
        DestroyScriptValue(result, 2);
        cur = result;
        while (args.buf != cur) {
            cur--;
            DestroyScriptValue(cur, 0);
        }
    } else if (flags & 0x80) {
        u8* dst;
        if (flags & 0x1000) {
            // address arithmetic over a variable index
            dst = (u8*)desc->target(obj, 1) + desc->offset;
        } else {
            // address arithmetic over a variable index
            dst = (u8*)obj + desc->offset;
        }
        switch (desc->type) {
        case 0:
            *dst = ReadBufferedU8(stream);
            break;
        case 5:
            *(s32*)dst = ReadBufferedS32(stream);
            break;
        case 1:
            *(f32*)dst = ReadBufferedFloat(stream);
            break;
        case 10:
            ((f32*)dst)[0] = ReadBufferedFloat(stream);
            ((f32*)dst)[1] = ReadBufferedFloat(stream);
            break;
        case 2:
        case 9:
        case 11:
            ((f32*)dst)[0] = ReadBufferedFloat(stream);
            ((f32*)dst)[1] = ReadBufferedFloat(stream);
            ((f32*)dst)[2] = ReadBufferedFloat(stream);
            break;
        case 3:
        case 12:
            ((f32*)dst)[0] = ReadBufferedFloat(stream);
            ((f32*)dst)[1] = ReadBufferedFloat(stream);
            ((f32*)dst)[2] = ReadBufferedFloat(stream);
            ((f32*)dst)[3] = ReadBufferedFloat(stream);
            break;
        case 13:
            *(s32*)dst = ReadBufferedU32(stream);
            break;
        case 4: {
            f32* angles = args.floats;
            angles[0] = ReadBufferedFloat(stream);
            angles[1] = ReadBufferedFloat(stream);
            angles[2] = ReadBufferedFloat(stream);
            BuildRotationFromVector((Vec4*)angles, (Mat3*)dst);
            break;
        }
        case 6:
        case 7:
        case 8:
        case 14:
        case 15:
        case 16:
        case 17:
        case 18:
        case 19:
        default:
            *(s32*)dst = ReadBufferedS16(stream);
            break;
        }
    } else {
        void* target;
        PropertyMethodFn fn;
        if (flags & 0x100) {
            fn = (PropertyMethodFn)(desc->offset);
            if (flags & 0x1000) {
                target = desc->target(obj, 1);
            } else {
                target = obj;
            }
        } else {
            fn = *(PropertyMethodFn*)(*(s32*)obj + desc->offset);
            target = obj;
        }
        switch (desc->type) {
        case 0:
            ((void (*)(void*, s32))fn)(target, ReadBufferedU8(stream));
            break;
        case 5:
            ((void (*)(void*, s32))fn)(target, ReadBufferedS32(stream));
            break;
        case 1:
            ((void (*)(void*, f32))fn)(target, ReadBufferedFloat(stream));
            break;
        case 10: {
            f32* vec = args.floats;
            vec[0] = ReadBufferedFloat(stream);
            vec[1] = ReadBufferedFloat(stream);
            ((void (*)(void*, f32*))fn)(target, vec);
            break;
        }
        case 2:
        case 9:
        case 11: {
            f32* vec = args.floats;
            vec[0] = ReadBufferedFloat(stream);
            vec[1] = ReadBufferedFloat(stream);
            vec[2] = ReadBufferedFloat(stream);
            ((void (*)(void*, f32*))fn)(target, vec);
            break;
        }
        case 3:
        case 12: {
            f32* vec = args.floats;
            vec[0] = ReadBufferedFloat(stream);
            vec[1] = ReadBufferedFloat(stream);
            vec[2] = ReadBufferedFloat(stream);
            vec[3] = ReadBufferedFloat(stream);
            ((void (*)(void*, f32*))fn)(target, vec);
            break;
        }
        case 13: {
            s32* word = args.words;
            word[0] = ReadBufferedU32(stream);
            ((void (*)(void*, s32*))fn)(target, word);
            break;
        }
        case 4: {
            f32* angles = args.floats;
            f32* rotation;
            angles[0] = ReadBufferedFloat(stream);
            angles[1] = ReadBufferedFloat(stream);
            angles[2] = ReadBufferedFloat(stream);
            rotation = args.floats + 4;
            BuildRotationFromVector((Vec4*)angles, (Mat3*)rotation);
            ((void (*)(void*, f32*))fn)(target, rotation);
            break;
        }
        case 6:
        case 7:
        case 14:
        case 15:
        case 16:
        case 17:
            ((void (*)(void*, s32))fn)(target, ReadBufferedS16(stream));
            break;
        default:
            ((void (*)(void*, s32))fn)(target, ReadBufferedS16(stream));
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

// Maps a key code 12 to 42 onto the slot 0 to 30, and anything else to -1.
s32 MapKeyToSlotIndex(s32 value)
{
    s32 slot = value - 12;
    return ((u32)30 < (u32)slot) ? -1 : slot;
}

// Reads a count and then, for each, a class index, an id and a script id from the stream, creates
// the object with CreateTypedRecord, lets it read its own data, and, when the id maps to one of the
// world's slots, stores it there and starts it.
void ReadSlotObjects(World* self, void* parent, void* stream)
{
    s32 count = ReadBufferedS16((BufferedStream*)stream);
    if (count > 0) {
        s32 i = count;
        do {
            s32 classIndex = ReadBufferedS16((BufferedStream*)stream);
            s32 key = ReadBufferedS16((BufferedStream*)stream);
            s32 scriptId = ReadBufferedS16((BufferedStream*)stream);
            BaseObject* obj = CreateTypedRecord(classIndex, self, (BaseObject*)parent, key, scriptId);
            obj->desc->load(obj, stream);
            s32 slot = MapKeyToSlotIndex(key);
            if (slot >= 0) {
                self->keyedObjects[slot] = (BaseObject*)obj;

                ResolveAndStartObject(obj);
            }
        } while (--i != 0);
    }
}

// Applies the default value of each property of the object's class that is flagged 0x800, by
// parsing the property's stored value as a buffered memory stream.
void ApplyObjectClassDefaults(BaseObject* self)
{
    BufferedStream stream;
    s32 id = self->desc->id;
    s32 count = g_classPropertyLists.lists[id].count;
    u8* list = (u8*)g_classPropertyLists.lists[id].entries;
    if (count > 0) {
        PropertyListSlot* entry = (PropertyListSlot*)(list + 4);
        s32 i = count;
        do {
            PropertyDescriptor* node = (PropertyDescriptor*)entry->node;
            if (node->flags & 0x800) {
                InitBufferedStream(&stream, 0, 0, 0);
                OpenBufferedMemoryStream(&stream, 4, node->value);
                ApplyPropertyRecord(self, node, &stream);
                DestroyBufferedStream(&stream, 2);
            }
            entry++;
        } while (--i != 0);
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

    if (outDiff != 0)
    {
        *outDiff = key - *(f32*)segment;
    }
    if (outDelta != 0)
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
    if (outTimes != 0) {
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
    if (outTimes != 0) {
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
    if (outTimes != 0) {
        *outTimes = 0;
    }
}

// Does nothing: the empty weight curve's evaluation.
void EvaluateNoWeightCurve()
{
}

// The empty weight curve has no keys: stores 0 as the count.
void GetNoWeightCurveTimes(WeightCurve* self, s32* outCount, s32* outTimes)
{
    *outCount = 0;
    if (outTimes != 0)
        *outTimes = 0;
}

// Reads the keys of a Hermite weight curve from the stream: count, then per key the time (in 1/60
// s, stored in seconds), the value, two bytes and two slope values.
void ReadTangentWeightCurve(TangentWeightCurve* self, Stream83* src)
{
    self->count = ReadBufferedU16((BufferedStream*)src);
    self->keys = (TangentWeightKey*)AllocateFrontMemory(0x18 * self->count);
    for (s32 i = 0; i < self->count; i++) {
        TangentWeightKey* entry = self->keys + i;
        entry->time = (f32)ReadBufferedS16((BufferedStream*)src) * 0.016666668f;
        entry->value = ReadBufferedFloat((BufferedStream*)src);
        entry->c = ReadBufferedS8((BufferedStream*)src);
        entry->kind = ReadBufferedS8((BufferedStream*)src);
        entry->d = ReadBufferedFloat((BufferedStream*)src);
        entry->f = ReadBufferedFloat((BufferedStream*)src);
    }
}

// Evaluates a weight curve of Hermite keys at key: a segment whose first key has kind 5 holds its
// value, any other is a Hermite segment between the two keys. Value to *outValue, slope to *outSlope.
void EvaluateTangentWeightCurve(TangentWeightCurve* self, s32 owner, s32 flags, f32* outValue, f32* outSlope, f32 key, f32 scale)
{
    f32 diff;
    f32 delta;
    u8* segment;
    FindCurveSegment(key, flags, 0x18, self->count, (u8*)self->keys, &diff, &delta, &segment);
    if (((TangentWeightKey*)segment)->kind == 5) {
        if (outValue != 0) {
            *outValue = ((TangentWeightKey*)segment)->value;
        }
        if (outSlope != 0) {
            *outSlope = 0.0f;
        }
        return;
    }
    EvaluateHermiteSegment(delta, diff, scale, ((TangentWeightKey*)segment)->value, ((TangentWeightKey*)segment)->f, ((TangentWeightKey*)segment + 1)->value, ((TangentWeightKey*)segment + 1)->d, outValue, outSlope, 0);
}

// Gives the key count, and with outTimes non-null a back-memory array of the keys' times.
void GetTangentWeightCurveTimes(TangentWeightCurve* self, s32* outCount, f32** outTimes)
{
    *outCount = self->count;
    if (outTimes != 0)
    {
        *outTimes = (f32*)AllocateBackMemory(*outCount << 2);
        for (s32 i = 0; i < *outCount; i++)
        {
            (*outTimes)[i] = self->keys[i].time;
        }
    }
}

// Reads the keys of a Bezier weight curve from the stream: count, then per key the time (stored in
// 1/60 s, converted to seconds), the value, two bytes, a slope and the two control points as
// offsets from the value (before and after).
void ReadControlPointWeightCurve(ControlPointWeightCurve* self, Stream83* src)
{
    self->count = ReadBufferedU16((BufferedStream*)src);
    self->keys = (ControlPointWeightKey*)AllocateFrontMemory(0x20 * self->count);
    for (s32 i = 0; i < self->count; i++) {
        ControlPointWeightKey* entry = self->keys + i;
        entry->time = (f32)ReadBufferedS16((BufferedStream*)src) * 0.016666668f;
        entry->value = ReadBufferedFloat((BufferedStream*)src);
        entry->c = ReadBufferedS8((BufferedStream*)src);
        entry->kind = ReadBufferedS8((BufferedStream*)src);
        entry->inHandleTime = ReadBufferedFloat((BufferedStream*)src);
        f32 inOffset = ReadBufferedFloat((BufferedStream*)src);
        entry->inHandleValue = entry->value - inOffset;
        entry->outHandleTime = ReadBufferedFloat((BufferedStream*)src);
        f32 outOffset = ReadBufferedFloat((BufferedStream*)src);
        entry->outHandleValue = entry->value + outOffset;
    }
}

// Evaluates a weight curve of Bezier keys at key: a segment whose first key has kind 5 holds its
// value, any other is solved as a Bezier segment between the two keys. Value to *outValue, slope to
// *outSlope.
void EvaluateControlPointWeightCurve(ControlPointWeightCurve* self, s32 owner, s32 flags, f32* outValue, f32* outSlope, f32 key, f32 scale)
{
    f32 diff;
    f32 delta;
    u8* segment;
    FindCurveSegment(key, flags, 0x20, self->count, (u8*)self->keys, &diff, &delta, &segment);
    if (((ControlPointWeightKey*)segment)->kind == 5) {
        if (outValue != 0) {
            *outValue = ((ControlPointWeightKey*)segment)->value;
        }
        if (outSlope != 0) {
            *outSlope = 0.0f;
        }
        return;
    }
    SolveBezierSegment(delta, diff, scale, ((ControlPointWeightKey*)segment)->value, ((ControlPointWeightKey*)segment)->outHandleTime, ((ControlPointWeightKey*)segment)->outHandleValue, ((ControlPointWeightKey*)segment + 1)->value, ((ControlPointWeightKey*)segment + 1)->inHandleTime, ((ControlPointWeightKey*)segment + 1)->inHandleValue, outValue, outSlope, 0);
}

// Gives the key count, and with outTimes non-null a back-memory array of the keys' times.
void GetControlPointWeightCurveTimes(ControlPointWeightCurve* self, s32* outCount, f32** outTimes)
{
    s32 count = self->count;
    *outCount = count;
    if (outTimes) {
        s32 i;
        *outTimes = (f32*)AllocateBackMemory(count * 4);
        i = 0;
        if (*outCount > 0) {
            do {
                (*outTimes)[i] = self->keys[i].time;
                i++;
            } while (i < *outCount);
        }
    }
}

// Evaluates a piecewise linear weight curve at key: the value to outValue and the slope (the difference
// to the next key's value times scale over the segment's length) to outSlope; either may be null. A
// segment of almost no length gives its first key's value and slope 0.
void EvaluateLinearWeightCurve(LinearWeightCurve* self, s32 owner, s32 flags, f32* outValue, f32* outSlope, f32 key, f32 scale)
{
    f32 diff;
    f32 delta;
    u8* segment;
    FindCurveSegment(key, flags, 8, self->count, (u8*)self->keys, &diff, &delta, &segment);
    if (delta < 0.0001f) {
        if (outValue != 0) {
            *outValue = ((LinearWeightKey*)segment)->value;
        }
        if (outSlope != 0) {
            *outSlope = 0.0f;
        }
        return;
    }
    if (outValue != 0) {
        f32 fraction = diff / delta;
        *outValue = (1.0f - fraction) * ((LinearWeightKey*)segment)->value + fraction * ((LinearWeightKey*)segment + 1)->value;
    }
    if (outSlope != 0) {
        *outSlope = scale * (((LinearWeightKey*)segment + 1)->value - ((LinearWeightKey*)segment)->value) / delta;
    }
}

// Reads a count and that many (time, value) keys from the stream; times are stored in 1/60 s ticks
// and converted to seconds.
void ReadLinearWeightCurve(LinearWeightCurve* self, Stream83* src)
{
    self->count = ReadBufferedU16((BufferedStream*)src);
    self->keys = (LinearWeightKey*)AllocateFrontMemory(self->count << 3);
    for (s32 i = 0; i < self->count; i++) {
        LinearWeightKey* entry = self->keys + i;
        entry->time = (f32)ReadBufferedS16((BufferedStream*)src) * 0.016666668f;
        entry->value = ReadBufferedFloat((BufferedStream*)src);
    }
}

// Gives the key count, and with outTimes non-null a back-memory array of the keys' times.
void GetLinearWeightCurveTimes(LinearWeightCurve* self, s32* outCount, f32** outTimes)
{
    s32 count = self->count;
    *outCount = count;
    if (outTimes != 0) {
        *outTimes = (f32*)AllocateBackMemory(count * 4);
        for (s32 i = 0; i < *outCount; i++) {
            (*outTimes)[i] = self->keys[i].time;
        }
    }
}

// Evaluates the three axis curves at key: the values start from base (and the slopes from 0), and
// each axis that has a curve overwrites its own component; outputs may be null.
void EvaluateAxisCurves(WeightCurve** axis, PlacedObject* owner, s32 flags, Vec4* base, f32* outValues, f32* outSlopes, f32 key, f32 scale)
{
    if (outValues)
        *(Vec4*)outValues = *base;
    if (outSlopes)
        Vu0::Q(*(Vec4*)outSlopes) = Vu0::Zero();
    for (s32 i = 0; i < 3; i++) {
        WeightCurve* curve = axis[i];
        if (curve)
            curve->vt->eval(curve, owner, key, scale, flags, outValues ? outValues + i : 0, outSlopes ? outSlopes + i : 0);
    }
}

// Reads a vector and a 3-bit mask, then for each set bit one weight curve (kind byte, then the
// curve's own read) into curves[0..2], one per axis.
void ReadAxisCurves(WeightCurve** curves, Vec4* base, Stream83* src)
{
    s32 mask = ReadBufferedU8((BufferedStream*)src);
    WeightCurve** slot = curves;
    ReadBufferedVector3((BufferedStream*)src, base);
    s32 i = 2;
    do {
        s32 bit = mask & 1;
        mask >>= 1;
        if (bit) {
            WeightCurve* curve = CreateWeightCurve(ReadBufferedU8((BufferedStream*)src));
            void (*fn)(WeightCurve*, Stream83*) = curve->vt->read;
            if (fn)
                fn(curve, src);
            *slot = curve;
        }
        slot++;
        i--;
    } while (i >= 0);
}

// Collects the key times of up to three curves (one per axis) into one sorted array without
// duplicates, allocated from back memory, and gives its length in outCount (0 and a null array if
// there are none).
void GatherAxisCurveTimes(WeightCurve** curves, s32* outCount, f32** outTimes)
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
            times[i] = 0;
        }
    }
    s32 total = counts[0] + counts[1] + counts[2];
    if (total == 0) {
        *outCount = 0;
        if (outTimes) *outTimes = 0;
        return;
    }
    s32 last = total - 1;
    f32* merged = (f32*)AllocateBackMemory(total * 4);
    f32* write = merged;
    for (i = 0; i < 3; i++) {
        CopyMemory(write, times[i], counts[i] * 4);
        write += counts[i];
    }
    write = merged + 1;
    SortElements(merged, total, 4, (s32 (*)(const void*, const void*))CompareFloats);
    f32* read = write;
    for (total = last - 1; total >= 0; total--) {
        if (*read != write[-1]) { *write = *read; write++; }
        read++;
    }
    *outCount = write - merged;
    if (outTimes) *outTimes = merged;
}

// Evaluates a curve of 0x40-byte vector keys at key: finds the segment and runs the Hermite vector
// evaluation between its two keys, giving values and slopes.
void EvaluateVectorKeyCurve(s32 count, VectorKey* keys, s32 flags, f32* values, f32* slopes, f32 key, f32 scale)
{
    CurveSegment segment;
    FindCurveSegment(key, flags, 0x40, count, (u8*)keys, &segment.diff, &segment.delta, &segment.ptr);
    u8* segmentKey = segment.ptr;
    EvaluateHermiteVectorSegment(segment.delta, segment.diff, scale, (const Vec4*)(segmentKey + 0x10), (const Vec4*)(segmentKey + 0x30), (const Vec4*)(segmentKey + 0x50), (const Vec4*)(segmentKey + 0x60), (Vec4*)values, (Vec4*)slopes, 0);
}

// Reads a list of vector keys from the stream: a count, then per key the time (in 1/60 s, stored in
// seconds) and three vectors. Gives the count and the allocated array.
void ReadVectorKeys(s32* outCount, VectorKey** outItems, Stream83* src)
{
    s32 count = ReadBufferedU16((BufferedStream*)src);
    VectorKey* items = (VectorKey*)AllocateFrontMemory(count << 6);
    if (count > 0) {
        u8* outTangentSlot = (u8*)&items->v2;
        u8* inTangentSlot = (u8*)&items->v1;
        u8* valueSlot = (u8*)&items->v0;
        VectorKey* key = items;
        s32 left = count;
        do {
            left--;
            key->time = (f32)ReadBufferedS16((BufferedStream*)src) * 0.016666668f;
            ReadBufferedVector3((BufferedStream*)src, valueSlot);
            valueSlot += 0x40;
            ReadBufferedVector3((BufferedStream*)src, inTangentSlot);
            inTangentSlot += 0x40;
            ReadBufferedVector3((BufferedStream*)src, outTangentSlot);
            outTangentSlot += 0x40;
            key++;
        } while (left != 0);
    }
    *outCount = count;
    *outItems = items;
}

// Gives the key count, and with outTimes non-null a back-memory array of the keys' times.
void GetVectorKeyTimes(s32 count, VectorKey* keys, s32* outCount, f32** outTimes)
{
    *outCount = count;
    if (outTimes) {
        *outTimes = (f32*)AllocateBackMemory(count * 4);
        s32 i = 0;
        if (*outCount > 0) {
            VectorKey* key = keys;
            do {
                (*outTimes)[i] = key->time;
                key++;
                i++;
            } while (i < *outCount);
        }
    }
}

// Evaluates the three per-axis curves, then tells the owner through its slot 40 (adjustAttachedPosition) if it has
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
void ReadAxisPositionCurve(AxisPositionCurve* self, Stream83* stream)
{
    Vec4 ends[2];
    s32 count;
    f32* values;
    s32 result;

    ReadAxisCurves(self->axis, &self->base, stream);
    PushBackMemoryMark();
    self->vt->times(self, &count, &values);
    if (count != 0) {
        self->vt->eval(self, 0, values[0], 1.0f, 0, &ends[0], 0);
        self->vt->eval(self, 0, values[count - 1], 1.0f, 0, &ends[1], 0);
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

// Evaluates the key curve, then tells the owner through its slot 40 (adjustAttachedPosition) if it has one.
void EvaluateVectorKeyPositionCurve(VectorKeyPositionCurve* self, PlacedObject* owner, s32 flags, f32* outValues, f32* outSlopes, f32 key, f32 scale)
{
    EvaluateVectorKeyCurve(self->count, self->keys, flags, outValues, outSlopes, key, scale);
    if (owner && owner->desc02()->adjustAttachedPosition)
        ((VectorCurveToldFn)owner->desc02()->adjustAttachedPosition)(owner, outValues, outSlopes);
}

// Reads the position keys from the stream and sets closed when the last key is within 1 unit of the
// first (a single key counts as closed).
void ReadVectorKeyPositionCurve(VectorKeyPositionCurve* self, Stream83* stream)
{
    ReadVectorKeys(&self->count, &self->keys, stream);
    if (self->count < 2) {
        self->closed = 1;
    } else {
        u128 gap = Vu0::Sub(Vu0::Q(self->keys->v0), Vu0::Q(self->keys[self->count - 1].v0));
        self->closed = (Vu0::ToFloat(Vu0::Dot(gap, gap)) < 1.0f) ? 1 : 0;
    }
}

// Gives the position curve's key count and times.
void GetVectorKeyPositionCurveTimes(VectorKeyPositionCurve* self, s32* outCount, f32** outTimes)
{
    GetVectorKeyTimes(self->count, self->keys, outCount, outTimes);
}

// Evaluates the three per-axis curves into Euler angles, builds the rotation matrix (and the
// rotation's derivative) from them, then tells the owner through its slot 41 (applyFrameOffsetToPose).
void EvaluateAxisRotationCurve(AxisRotationCurve* self, PlacedObject* owner, s32 flags, void* outRotation, void* outRate, f32 key, f32 scale)
{
    AngleSample angles;
    EvaluateAxisCurves(self->axis, owner, flags, &self->base, outRotation ? (f32*)&angles : 0, outRate ? (f32*)angles.rates : 0, key, scale);
    if (outRotation)
        BuildEulerRotationMatrix((f32*)&angles, (f32*)outRotation);
    if (outRate)
        RotateVectorByTwoAngles((Vec3*)&angles, (Vec3*)angles.rates, (Vec3*)outRate);
    if (owner)
        ((AxisRotationToldFn)owner->desc02()->applyFrameOffsetToPose)(owner, outRotation, outRate);
}

// Evaluates the three per-axis curves at key (the method shares its body with the axis position
// evaluation, without the angles and notification).
void GetAxisRotationCurve(AxisRotationCurve* self, PlacedObject* owner, s32 flags, f32* values, f32* slopes, f32 key, f32 scale)
{
    EvaluateAxisCurves(self->axis, owner, flags, &self->base, values, slopes, key, scale);
}

// Reads the three axis curves of a rotation curve from the stream and works out whether it is
// closed: the rotations at its first and last key are compared and the curve is marked closed when
// they differ by less than 0.01 in angle (or it has no keys).
void ReadAxisRotationCurve(AxisRotationCurve* self, Stream83* stream)
{
    AxisCurveClosure ends;
    s32 result;

    ReadAxisCurves(self->axis, &self->base, stream);
    PushBackMemoryMark();
    self->vt->times(self, &ends.count, &ends.values);
    if (ends.count > 0) {
        self->vt->eval(self, 0, 0, ends.firstRotation, 0, ends.values[0], 1.0f);
        self->vt->eval(self, 0, 0, ends.lastRotation, 0, ends.values[ends.count - 1], 1.0f);
        MultiplyMatrices3x3((Mat3*)ends.firstRotation, (Mat3*)ends.lastRotation, (Mat3*)ends.turn);
        MatrixToAxisAngle((Mat3*)ends.turn, &ends.angle, (Vec4*)ends.axis);
        result = (ends.angle < 0.01f) ? 1 : 0;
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

// Evaluates the keyed curve into Euler angles, builds the rotation matrix (and the derivative) from
// them, then tells the owner through its slot 41 (applyFrameOffsetToPose).
void EvaluateKeyedRotationCurve(KeyedRotationCurve* self, PlacedObject* owner, s32 mode,
                   void* outRotation, void* outRate, f32 key, f32 scale)
{
    KeyedAngleSample angles;
    EvaluateVectorKeyCurve(self->count, self->keys, mode,
                  outRotation ? (f32*)&angles.bytes[0] : 0,
                  outRate ? (f32*)&angles.bytes[0x10] : 0, key, scale);
    if (outRotation) {
        BuildEulerRotationMatrix((f32*)&angles.bytes[0], (f32*)outRotation);
    }
    if (outRate) {
        RotateVectorByTwoAngles((Vec3*)&angles.bytes[0], (Vec3*)&angles.bytes[0x10], (Vec3*)outRate);
    }
    if (owner) {
        ((KeyedRotationToldFn)owner->desc02()->applyFrameOffsetToPose)(owner, outRotation, outRate);
    }
}

// Evaluates the keyed rotation curve's raw vector keys at key, giving values and slopes.
void GetKeyedRotationCurve(KeyedRotationCurve* self, PlacedObject* owner, s32 flags, f32* values, f32* slopes, f32 key, f32 scale)
{
    EvaluateVectorKeyCurve(self->count, self->keys, flags, values, slopes, key, scale);
}

// Reads the rotation keys from the stream and sets closed when the curve loops: the rotation from
// the first key to the last is under 0.01 in angle (a single key counts as closed).
void ReadKeyedRotationCurve(KeyedRotationCurve* self, Stream83* stream)
{
    KeyedCurveClosure ends;
    s32 result;

    ReadVectorKeys(&self->count, &self->keys, stream);
    if (self->count < 2) {
        result = 1;
    } else {
        BuildEulerRotationMatrix((f32*)&self->keys[0].v0, (f32*)ends.firstRotation);
        BuildEulerRotationMatrix((f32*)&self->keys[self->count - 1].v0, (f32*)ends.lastRotation);
        MultiplyMatrices3x3((Mat3*)ends.firstRotation, (Mat3*)ends.lastRotation, (Mat3*)ends.turn);
        MatrixToAxisAngle((Mat3*)ends.turn, &ends.angle, (Vec4*)ends.axis);
        result = (ends.angle < 0.01f) ? 1 : 0;
    }
    self->closed = result;
}

// Gives the key count and times of the keyed rotation curve.
void GetKeyedRotationCurveKeyTimes(KeyedRotationCurve* self, s32* outCount, f32** outTimes)
{
    GetVectorKeyTimes(self->count, self->keys, outCount, outTimes);
}

// Evaluates the three per-axis curves into a diagonal scale matrix (the rest zeroed).
void EvaluateAxisScaleCurve(AxisScaleCurve* self, PlacedObject* owner, s32 flags,
                   Mat3U* outScale, f32 key)
{
    Vec3 result;
    EvaluateAxisCurves(self->axis, owner, flags, &self->base,
                  outScale ? (f32*)&result : 0, 0, key, 1.0f);
    if (outScale) {
        FillMemory(outScale, 0, 0x30);
        outScale->m[0][0] = result.x;
        outScale->m[1][1] = result.y;
        outScale->m[2][2] = result.z;
    }
}

// Reads the three per-axis scale curves from the stream.
void ReadAxisScaleCurve(AxisScaleCurve* self, Stream83* stream)
{
    ReadAxisCurves(self->axis, &self->base, stream);
}

// Gives the key times of the three per-axis scale curves.
void GetAxisScaleCurveKeyTimes(AxisScaleCurve* self, s32* outCount, f32** outTimes)
{
    GatherAxisCurveTimes(self->axis, outCount, outTimes);
}

// Evaluates the keyed curve into a diagonal scale matrix (the rest zeroed).
void EvaluateKeyedScaleCurve(KeyedScaleCurve* self, PlacedObject* owner, s32 flags,
                   Mat3U* outScale, f32 key)
{
    Vec3 result;
    EvaluateVectorKeyCurve(self->count, self->keys, flags,
                  outScale ? &result.x : 0, 0, key, 1.0f);
    if (outScale) {
        FillMemory(outScale, 0, 0x30);
        outScale->m[0][0] = result.x;
        outScale->m[1][1] = result.y;
        outScale->m[2][2] = result.z;
    }
}

// Reads the scale keys from the stream.
void ReadKeyedScaleCurve(KeyedScaleCurve* self, Stream83* stream)
{
    ReadVectorKeys(&self->count, &self->keys, stream);
}

// Gives the key count and times of the keyed scale curve.
void GetKeyedScaleCurveKeyTimes(KeyedScaleCurve* self, s32* outCount, f32** outTimes)
{
    GetVectorKeyTimes(self->count, self->keys, outCount, outTimes);
}

// Evaluates a weighted blend of position curves at time dt (through the cyclic ranges of its
// sequence if it has one): outPosition gets the weighted sum of the positions and outVelocity of the velocities
// (a missing target counts as the object's own value), either may be null; then the owner's method
// 0x28 sees them.
void EvaluateBlendedPositionCurve(PositionCurveKind2* self, PlacedObject* owner, s32 flags, Vec4* outPosition, Vec4* outVelocity, f32 dt, f32 scale)
{
    Vec4 position;
    Vec4 velocity;
    Vec4 weightVector;
    f32 rangeTime;
    if (outPosition)
        Vu0::Q(*outPosition) = Vu0::Zero();
    if (outVelocity)
        Vu0::Q(*outVelocity) = Vu0::Zero();
    BlendSequence* seq = self->seq;
    BlendConfig* cfg = self->cfg;
    f32 phase;
    s32 idx;
    // How far through the blend: its whole length, or the current range of its cycle.
    if (!seq) {
        phase = dt / cfg->length;
    } else {
        idx = FindCyclicRangeIndex(dt, cfg->length, seq->count, seq->pairs, &rangeTime);
        phase = rangeTime / seq->pairs[idx].b;
    }
    // Add each weighted curve at its own time, scaled to its own length (or range).
    for (s32 i = 0; i < cfg->count; i++) {
        BlendEntry* entry = (BlendEntry*)(cfg->base + i * cfg->stride);
        Vec4* positionOut = outPosition ? &position : 0;
        f32 wt = entry->weight;
        if (wt == 0.0f)
            continue;
        PositionCurve* target = self->targets[i];
        if (!target) {
            if (outPosition) {
                u128 weight = Vu0::FromFloat(wt);
                u128 acc = Vu0::Q(*outPosition);
                Vu0::Q(weightVector) = weight;
                Vu0::Q(*outPosition) = Vu0::MulAddX(acc, Vu0::Q(owner ? owner->initialPos : g_zeroVector), weight);
            }
        } else {
            f32 targetTime, targetSpeed;
            if (!seq) {
                f32 length = entry->sub->length;
                targetSpeed = length / cfg->length;
                targetTime = phase * length;
            } else {
                // address arithmetic over a variable index
                BlendTimeScale* range = (BlendTimeScale*)((u8*)entry + seq->stride + idx * 8);
                targetSpeed = range->b;
                targetTime = range->a + phase * targetSpeed;
                if (entry->sub->length < targetTime)
                    targetTime -= entry->sub->length;
                targetSpeed = targetSpeed / seq->pairs[idx].b;
            }
            target->vt->eval(target, owner, targetTime, targetSpeed * scale, flags, positionOut, outVelocity ? &velocity : 0);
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

// The product a b of two rotations into out: b's rows each rotated by a, the rows of both read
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

// Evaluates a weighted blend of rotation curves at time dt (through its sequence's cyclic ranges if
// any): a rotation matrix to outRotation and an angular velocity to outSpin (either may be null). Targets of
// weight 0 are skipped, a missing target uses the object's own value; rotations are averaged as
// angles or, with multiplyRotations, composed by weighted axis-angle.
void EvaluateBlendedRotationCurve(RotationCurveKind2* self, PlacedObject* owner, s32 flags, Mat3* outRotation, Vec4* outSpin, f32 dt, f32 scale)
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
    BlendSequence* seq = self->seq;
    BlendConfig* cfg = self->cfg;
    f32 phase;
    s32 idx;
    // How far through the blend: its whole length, or the current range of its cycle.
    if (!seq) {
        phase = dt / cfg->length;
    } else {
        idx = FindCyclicRangeIndex(dt, cfg->length, seq->count, seq->pairs, &rangeTime);
        phase = rangeTime / seq->pairs[idx].b;
    }
    f32 totalWeight = 0.0f;
    // Add each weighted curve at its own time: Euler angles summed, or rotations composed with
    // each new one's share of the weight so far.
    for (s32 i = 0; i < cfg->count; i++) {
        BlendEntry* entry = (BlendEntry*)(cfg->base + i * cfg->stride);
        if (entry->weight == 0.0f)
            continue;
        RotationCurve* target = self->targets[i];
        if (!target) {
            if (!outRotation)
                continue;
            Vu0::Set(angles, Vu0::Q(owner ? owner->initialAngles : g_zeroVector));
        } else {
            f32 targetTime, targetSpeed;
            if (!seq) {
                f32 length = entry->sub->length;
                targetSpeed = length / cfg->length;
                targetTime = phase * length;
            } else {
                // address arithmetic over a variable index
                BlendTimeScale* range = (BlendTimeScale*)((u8*)entry + seq->stride + idx * 8);
                targetSpeed = range->b;
                targetTime = range->a + phase * targetSpeed;
                if (entry->sub->length < targetTime)
                    targetTime -= entry->sub->length;
                targetSpeed = targetSpeed / seq->pairs[idx].b;
            }
            target->vt->get(target, owner, flags, outRotation ? &angles : 0, outSpin ? &rate : 0, targetTime, targetSpeed * scale);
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
                Mat3 rotA;
                Mat3 prod;
                f32 angle;
                BuildEulerRotationMatrix((f32*)&angles, (f32*)&rotA);
                MultiplyMatrices3x3(&rotA, outRotation, &prod);
                MatrixToAxisAngle(&prod, &angle, &axis);
                BuildAxisAngleMatrix(&axis, angle * totalWeight / (totalWeight + entry->weight), &prod);
                MulRotationRowsOnce(outRotation, prod, rotA);
            }
            totalWeight += entry->weight;
        } else {
            Vu0::Q(angleSum) = Vu0::MulAddX(Vu0::Q(angleSum), Vu0::Q(angles), Vu0::ScalarAt(entry->weight));
        }
    }
    if (outRotation && !self->multiplyRotations)
        BuildEulerRotationMatrix((f32*)&angleSum, (f32*)outRotation);
    if (outSpin)
        RotateVectorByTwoAngles((Vec3*)&angleSum, (Vec3*)&rateSum, (Vec3*)outSpin);
    if (owner)
        ((KeyedRotationToldFn)owner->desc02()->applyFrameOffsetToPose)(owner, outRotation, outSpin);
}

// Evaluates a weighted blend of angle curves at time dt: outAngle gets the blended angle (each term
// added along the shortest way round, using the object's own link angle for a missing target) and
// outSlope the weighted sum of the slopes; either may be null.
void EvaluateAngleBlendCurve(AngleBlendWeightCurve* self, PlacedObject* owner, s32 flags, f32* outAngle, f32* outSlope, f32 dt, f32 scale)
{
    f32 slopeSum = 0.0f;
    f32 angle = slopeSum;
    f32 value;
    f32 slope;
    f32 rangeTime;
    f32* valueOut;
    f32* slopeOut;
    if (outAngle) {
        valueOut = &value;
    } else {
        value = slopeSum;
        valueOut = 0;
    }
    if (outSlope) {
        slopeOut = &slope;
    } else {
        slope = 0.0f;
        slopeOut = 0;
    }
    BlendSequence* seq = self->seq;
    BlendConfig* cfg = self->cfg;
    f32 totalWeight = 0.0f;
    f32 phase;
    s32 idx;
    // How far through the blend: its whole length, or the current range of its cycle.
    if (!seq) {
        phase = dt / cfg->length;
    } else {
        idx = FindCyclicRangeIndex(dt, cfg->length, seq->count, seq->pairs, &rangeTime);
        phase = rangeTime / seq->pairs[idx].b;
    }
    // Blend each weighted curve's angle into the running mean by its share of the weight.
    for (s32 i = 0; i < cfg->count; i++) {
        BlendEntry* entry = (BlendEntry*)(cfg->base + i * cfg->stride);
        if (entry->weight == 0.0f)
            continue;
        WeightCurve* target = self->targets[i];
        if (!target) {
            if (owner) {
                f32 turn = WrapAngle(((LinkRecord*)owner->linkRecord)->angle - angle);
                angle += turn * entry->weight / (totalWeight + entry->weight);
            }
        } else {
            f32 targetTime, targetSpeed;
            if (!seq) {
                f32 length = entry->sub->length;
                targetSpeed = length / cfg->length;
                targetTime = phase * length;
            } else {
                // address arithmetic over a variable index
                BlendTimeScale* range = (BlendTimeScale*)((u8*)entry + seq->stride + idx * 8);
                targetSpeed = range->b;
                targetTime = range->a + phase * targetSpeed;
                if (entry->sub->length < targetTime)
                    targetTime -= entry->sub->length;
                targetSpeed = targetSpeed / seq->pairs[idx].b;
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

// Evaluates a weighted blend of scalar curves at time dt: outValue gets the weighted sum of the values
// (a missing target uses the object's own value at the curve's index) and outSlope the weighted sum of
// the slopes; either may be null.
void EvaluateValueBlendCurve(ValueBlendWeightCurve* self, PlacedObject* owner, s32 flags, f32* outValue, f32* outSlope, f32 dt, f32 scale)
{
    f32 slopeSum = 0.0f;
    f32 valueSum = slopeSum;
    f32 value;
    f32 slope;
    f32 rangeTime;
    f32* valueOut;
    f32* slopeOut;
    if (outValue) {
        valueOut = &value;
    } else {
        value = slopeSum;
        valueOut = 0;
    }
    if (outSlope) {
        slopeOut = &slope;
    } else {
        slope = 0.0f;
        slopeOut = 0;
    }
    BlendSequence* seq = self->seq;
    BlendConfig* cfg = self->cfg;
    f32 phase;
    s32 idx;
    // How far through the blend: its whole length, or the current range of its cycle.
    if (!seq) {
        phase = dt / cfg->length;
    } else {
        idx = FindCyclicRangeIndex(dt, cfg->length, seq->count, seq->pairs, &rangeTime);
        phase = rangeTime / seq->pairs[idx].b;
    }
    // Add each weighted curve at its own time, scaled to its own length (or range).
    for (s32 i = 0; i < cfg->count; i++) {
        BlendEntry* entry = (BlendEntry*)(cfg->base + i * cfg->stride);
        f32 zero = 0.0f;
        if (entry->weight == zero)
            continue;
        WeightCurve* target = self->targets[i];
        if (!target) {
            if (owner)
                valueSum += entry->weight * owner->defaultValues[self->index];
        } else {
            f32 targetTime, targetSpeed;
            if (!seq) {
                f32 length = entry->sub->length;
                targetSpeed = length / cfg->length;
                targetTime = phase * length;
            } else {
                // address arithmetic over a variable index
                BlendTimeScale* range = (BlendTimeScale*)((u8*)entry + seq->stride + idx * 8);
                targetSpeed = range->b;
                targetTime = range->a + phase * targetSpeed;
                if (entry->sub->length < targetTime)
                    targetTime -= entry->sub->length;
                targetSpeed = targetSpeed / seq->pairs[idx].b;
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

// Allocates a position curve of the given kind (0 to 2) and sets its method table; null otherwise.
PositionCurve* CreatePositionCurve(s32 kind)
{
    PositionCurve* curve;
    switch (kind) {
    case 0:
        curve = (PositionCurve*)AllocateZeroedFrontMemory(0x30);
        curve->vt = &g_positionCurveKind0Methods;
        break;
    case 1:
        curve = (PositionCurve*)AllocateZeroedFrontMemory(0x14);
        curve->vt = &g_positionCurveKind1Methods;
        break;
    case 2:
        curve = (PositionCurve*)AllocateZeroedFrontMemory(0x18);
        curve->vt = &g_positionCurveKind2Methods;
        break;
    default:
        curve = 0;
        break;
    }
    if (curve != 0) {
        curve->kind = kind;
    }
    return curve;
}

// Allocates a rotation curve of the given kind (0 to 2) and sets its method table; null otherwise.
RotationCurve* CreateRotationCurve(s32 kind)
{
    RotationCurve* curve;
    switch (kind) {
    case 0:
        curve = (RotationCurve*)AllocateZeroedFrontMemory(0x30);
        curve->vt = &g_rotationCurveKind0Methods;
        break;
    case 1:
        curve = (RotationCurve*)AllocateZeroedFrontMemory(0x14);
        curve->vt = &g_rotationCurveKind1Methods;
        break;
    case 2:
        curve = (RotationCurve*)AllocateZeroedFrontMemory(0x1C);
        curve->vt = &g_rotationCurveKind2Methods;
        break;
    default:
        curve = 0;
        break;
    }
    if (curve) {
        curve->kind = kind;
    }
    return curve;
}

// Allocates a scale curve of the given kind (0 or 1) and sets its method table; null otherwise.
ScaleCurve* CreateScaleCurve(s32 kind)
{
    ScaleCurve* curve;
    switch (kind) {
    case 0:
        curve = (ScaleCurve*)AllocateZeroedFrontMemory(0x30);
        curve->vt = &g_scaleCurveKind0Methods;
        break;
    case 1:
        curve = (ScaleCurve*)AllocateZeroedFrontMemory(0x10);
        curve->vt = &g_scaleCurveKind1Methods;
        break;
    default:
        curve = 0;
        break;
    }
    if (curve != 0) {
        curve->kind = kind;
    }
    return curve;
}

// Allocates a weight curve of the given kind (0 to 4) and sets its method table; null for any other
// kind. The kinds differ in size, so each has its own key layout.
WeightCurve* CreateWeightCurve(u32 kind)
{
    WeightCurve* curve;
    switch (kind) {
    case 0:
        curve = (WeightCurve*)AllocateZeroedFrontMemory(0x10);
        curve->vt = &g_weightCurveKind0Methods;
        break;
    case 1:
        curve = (WeightCurve*)AllocateZeroedFrontMemory(0x10);
        curve->vt = &g_weightCurveKind1Methods;
        break;
    case 3:
        curve = (WeightCurve*)AllocateZeroedFrontMemory(0x14);
        curve->vt = &g_weightCurveKind3Methods;
        break;
    case 4:
        curve = (WeightCurve*)AllocateZeroedFrontMemory(0x18);
        curve->vt = &g_weightCurveKind4Methods;
        break;
    case 2:
        curve = (WeightCurve*)AllocateZeroedFrontMemory(0x10);
        curve->vt = &g_weightCurveKind2Methods;
        break;
    default:
        curve = 0;
    }
    if (curve)
        curve->kind = kind;
    return curve;
}

// Takes a zeroed slot from the world's pose source pool, sets its method table and initialises it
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

// Sets the owner and puts all four mode bytes at -1 (unset).
void InitPoseSource(Attachment* self, PlacedObject* owner)
{
    s8 unset = -1;
    self->owner = owner;
    self->matrixMode = unset;
    self->valueMode = -1;
    self->rotationMode = unset;
    self->positionMode = unset;
}

// Removes the pose source from its owner's list and lets the owner's method 0x2B update; if it was
// the position (or orientation) attachment and the flags say so (1 and 2), the owner's velocity (or
// spin) is set to the constrained current one for a collider, or to zero for another object. The
// slot goes back to the world's pool.
void ReleasePoseSource(Attachment* self, s32 flags)
{
    PlacedObject* owner = self->owner;
    s32 constrained[4];
    RemoveFromList(&owner->attachments, self);
    Attachment* positionSource = owner->positionAttachment;
    Attachment* orientationSource = owner->orientationAttachment;
    owner->desc02()->chooseActiveAttachments(owner);
    if (self == positionSource && owner->positionAttachment == 0 && (flags & 1) != 0) {
        if ((owner->desc->flags & 2) != 0) {
            ConstrainColliderVector(owner, (u8*)&((Collider*)owner)->linearAnchor, (u8*)&owner->velocity, constrained, 0);
            owner->desc02()->setVelocity(owner, (Vec4*)constrained);
        } else {
            SetPlacedObjectVelocity(owner, (Vec4*)&g_zeroVector);
        }
    }
    if (self == orientationSource && owner->orientationAttachment == 0 && (flags & 2) != 0) {
        if ((owner->desc->flags & 2) != 0) {
            ConstrainColliderVector(owner, (u8*)&((Collider*)owner)->angularAnchor, (u8*)&owner->angularVelocity, constrained, 0);
            owner->desc02()->setSpin(owner, (Vec4*)constrained);
        } else {
            SetPlacedObjectSpin(owner, (Vec4*)&g_zeroVector);
        }
    }
    PushFreeSlot(&owner->world->attachmentPool, self);
}

// Gives the owner's position and a zero vector, then tells the owner through its slot 40 (adjustAttachedPosition) if
// it has one.
void GetOwnerPosition(Attachment* self, Vec4* outPosition, Vec4* outVelocity)
{
    *outPosition = self->owner->initialPos;
    *outVelocity = g_zeroVector;
    if (self->owner->desc02()->adjustAttachedPosition != 0) {
        ((PositionOutToldFn)self->owner->desc02()->adjustAttachedPosition)(self->owner, outPosition);
    }
}

// Gives the owner's orientation and a zero vector, then tells the owner through its slot 41 (applyFrameOffsetToPose).
void GetOwnerRotation(Attachment* self, Mat3* outRotation, Vec4* outSpin)
{
    *outRotation = self->owner->initialRot;
    *outSpin = g_zeroVector;
    ((FrameOutToldFn)self->owner->desc02()->applyFrameOffsetToPose)(self->owner, outRotation, outSpin);
}

// Gives the owner's link record value and a slope of 0.
void GetOwnerValue(Attachment* self, f32* value, f32* slope)
{
    LinkRecord* rec = (LinkRecord*)self->owner->linkRecord;
    *value = rec->initialAngle;
    *slope = 0.0f;
}

// Copies the 3-row identity matrix into out.
void GetIdentityMatrix(Attachment* self, Mat3* out)
{
    Mat3* src = (Mat3*)&g_identityMatrix;
    out->r[0] = src->r[0];
    out->r[1] = src->r[1];
    out->r[2] = src->r[2];
}

// Gives entry index of the owner's animation value array.
f32 GetOwnerIndexedValue(Attachment* self, s32 index)
{
    return self->owner->defaultValues[index];
}

// Picks the source's two modes from the owner: its own defaultPositionMode and defaultOrientationMode unless they are -1,
// else 2 for a non-collider (or collider mode 3) and 3 otherwise.
void ChoosePoseSourceModes(Attachment* self)
{
    PlacedObject* owner = self->owner;
    Collider* collider = (owner->desc->flags & 2) ? (Collider*)owner : 0;
    s8 posMode = owner->defaultPositionMode;
    if (posMode != -1) {
        self->positionMode = posMode;
    } else {
        if (collider == 0 || collider->linearAnchorMode == 3) {
            self->positionMode = 2;
        } else {
            self->positionMode = 3;
        }
    }
    s8 rotMode = owner->defaultOrientationMode;
    if (rotMode != -1) {
        self->rotationMode = rotMode;
        return;
    }
    if (collider == 0 || collider->angularAnchorMode == 3) {
        self->rotationMode = 2;
    } else {
        self->rotationMode = 3;
    }
}

// Sets the owner's position and velocity (when this is its position attachment) and its rotation
// and spin (when it is its orientation attachment) from the pose source at once, if flag is set or
// the mode is 2.
void ApplyPoseSource(Attachment* self, s32 flag)
{
    PoseLocals pose;
    PlacedObject* owner = self->owner;

    if (self == owner->positionAttachment) {
        if (flag != 0 || self->positionMode == 2) {
            self->vt->getPos(self, 0.0f, &pose.pos, &pose.vec);
            owner->desc02()->setPosition(owner, &pose.pos);
            owner->desc02()->setVelocity(owner, &pose.vec);
        }
    }
    if (self == owner->orientationAttachment) {
        if (flag != 0 || self->rotationMode == 2) {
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
    f32* spring = (f32*)self->positionSpring;
    f32* damping;
    if (spring != 0) {
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*targetPos), Vu0::Q(self->pos));
        f32 len = Vu0::ToFloat(Vu0::Length(Vu0::Q(offset)));
        if (1e-4f < len) {
            f32 strength = spring[2] * len + spring[1] + spring[0] / len;
            Vu0::Q(force) = Vu0::MulX(Vu0::Q(offset), Vu0::Scalar(strength));
        }
    }
    damping = (f32*)self->velocitySpring;
    if (damping != 0) {
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*targetVelocity), Vu0::Q(self->velocity));
        f32 len = Vu0::ToFloat(Vu0::Length(Vu0::Q(offset)));
        if (1e-4f < len) {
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

// Moves the owner's position toward what the pose source gives (position A and velocity B), once
// per frame, by mode: 2 and 7 copy it; 1 integrates a spring acceleration; 3, 6 and 9 move toward
// it with a speed limited by a ramp (6 must also arrive by an end time) and drop to mode 7 once
// there; 4 follows a Hermite segment that ends exactly at the end time.
void ApplyPoseSourcePosition(TrackFollowAttachment* self)
{
    PlacedObject* owner = self->owner;
    f32 dt;
    f32 now;
    Vec4 A;
    Vec4 B;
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
    self->vt->getPos(self, 0.0f, &A, &B);
    switch (self->positionMode) {
    // Snap to the source.
    case 2:
    case 7:
        owner->pos = A;
        owner->velocity = B;
        break;
    // Spring toward the source.
    case 1: {
        Vec4 accel;
        ComputePositionSpringAcceleration(owner, dt, &A, &B, &accel);
        Vu0::Q(accel) = Vu0::Add(Vu0::Q(accel), Vu0::Q(owner->acceleration));
        Vu0::Q(owner->pos) = Vu0::MulAddX2WeightFirst(Vu0::Vec::Of(owner->pos), Vu0::Vec::Scalar(dt), Vu0::Vec::Of(owner->velocity), Vu0::Vec::Scalar(dt * (dt * 0.5f)), Vu0::Vec::Of(accel)).q;
        Vu0::Q(owner->velocity) = Vu0::MulAddX(Vu0::Vec::Of(owner->velocity), Vu0::Vec::Of(accel), Vu0::Vec::Scalar(dt)).q;
        break;
    }
    // Close the distance at a ramped speed (on top of the source's own speed along it); mode 6
    // also keeps pace to arrive by the end time.
    case 3:
    case 6:
    case 9: {
        Vec4 offset;
        Vec4 dir;
        Vec4 rest;
        RampProfile prof;
        f32 speed;
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(A), Vu0::Q(owner->pos));
        Vu0::Q(dir) = Vu0::Q(offset);
        Vu0::Vec fallback = Vu0::Vec::Of(g_unitXVector);
        Vu0::Vec len = Vu0::Length(Vu0::Vec::Of(offset));
        f32 dist = Vu0::ToFloat(len.q);
        Vu0::Vec direction;
        if (dist < 0.0001f) {
            direction = fallback;
        } else {
            direction = Vu0::DivX(Vu0::Vec::Of(offset), len);
        }
        Vu0::Q(dir) = direction.q;
        f32 alongSpeed = SplitVectorAlongAxis(&B, &dir, 0, &rest);
        prof.maxSpeed = ((RampProfile*)owner->positionRamp)->maxSpeed + alongSpeed;
        prof.endSpeed = ((RampProfile*)owner->positionRamp)->endSpeed + alongSpeed;
        prof.rampTime = ((RampProfile*)owner->positionRamp)->rampTime;
        f32 reach = ApproachValueWithRamp(0.0f, dist, dt, &prof, &speed);
        if (self->positionMode == 6) {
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
            owner->pos = A;
            owner->velocity = B;
            if (self->positionMode != 9) {
                self->positionMode = 7;
            }
        } else {
            Vu0::Q(owner->pos) = Vu0::MulAddX(Vu0::Vec::Of(owner->pos), Vu0::Vec::Of(dir), Vu0::Vec::Scalar(reach)).q;
            Vu0::Q(owner->velocity) = Vu0::MulAddX(Vu0::Vec::Of(rest), Vu0::Vec::Of(dir), Vu0::Vec::ScalarAt(speed)).q;
        }
        break;
    }
    // Hermite blend arriving exactly at the end time; past it, run on at the source's velocity.
    case 4: {
        f32 end = self->endTime;
        f32 left = end - now;
        if (left < dt) {
            Vec4 overshoot;
            Vu0::Q(overshoot) = Vu0::FromFloat(now + dt - end);
            Vu0::Q(owner->pos) = Vu0::MulAddX(Vu0::Q(A), Vu0::Q(B), Vu0::Q(overshoot));
            owner->velocity = B;
        } else {
            Vec4 endPos;
            Vec4 endVelocity;
            EvaluateHermiteVectorSegment(left, dt, 1.0f, &owner->pos, &owner->velocity, &A, &B, &endPos, &endVelocity, 0);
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
void ComputeRotationSpringAcceleration(PlacedObject* self, f32 dt, Mat3* rot, Vec4* spin, Vec4* out)
{
    Vec4 force = g_zeroVector;
    if (self->rotationSpring != 0) {
        Mat3 turn;
        Vec4 axis;
        f32 angle;
        MultiplyMatrices3x3(&self->rot, rot, &turn);
        MatrixToAxisAngle(&turn, &angle, &axis);
        if (1e-4f < angle) {
            f32* spring = (f32*)self->rotationSpring;
            f32 strength = spring[2] * angle * angle + spring[1] * angle + spring[0];
            Vu0::Q(force) = Vu0::MulX(Vu0::Q(axis), Vu0::Scalar(strength));
        }
    }
    if (self->spinSpring != 0) {
        Vec4 offset;
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*spin), Vu0::Q(self->angularVelocity));
        f32 len = Vu0::ToFloat(Vu0::Length(Vu0::Q(offset)));
        if (1e-4f < len) {
            f32* spring = (f32*)self->spinSpring;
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

// Moves the owner's rotation toward the pose source's orientation A and spin B (and a link angle
// value) once per frame, by mode: 2 and 7 copy; 1 integrates a spring acceleration; 3, 6 and 9 turn
// at a speed limited by a ramp (6 must arrive by an end time) and drop to 7 when there; 4 is a
// timed blend ending exactly at the end time.
void ApplyPoseSourceRotation(Attachment* self)
{
    PlacedObject* owner = self->owner;
    f32 dt;
    f32 now;
    Mat3 A;
    Vec4 B;
    f32 value;
    f32 slope;
    s32 hasValue;
    // The owner's clock, the source's rotation and spin, and the link angle when the owner's
    // link record follows one.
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
    self->vt->getRot(self, 0.0f, &A, &B);
    if (owner->linkRecord != 0 && (owner->linkRecord->flags & 0x20)) {
        self->vt->getValue(self, &value, &slope);
        hasValue = 1;
    } else {
        hasValue = 0;
    }
    switch (self->rotationMode) {
    // Snap to the source.
    case 2:
    case 7:
        owner->rot = A;
        owner->angularVelocity = B;
        if (hasValue) {
            owner->linkRecord->angle = value;
            owner->linkRecord->angleSlope = slope;
        }
        break;
    // Spring toward the source.
    case 1: {
        Vec4 accel;
        Vec4 step;
        Mat3 turn;
        ComputeRotationSpringAcceleration(owner, dt, &A, &B, &accel);
        Vu0::Q(accel) = Vu0::Add(Vu0::Q(accel), Vu0::Q(owner->angularAcceleration));
        Vu0::Vec dtScalar;
        dtScalar.q = Vu0::ScalarInGpr(dt);
        Vu0::Q(step) = Vu0::MulXSum(Vu0::Vec::Of(owner->angularVelocity), dtScalar, Vu0::Vec::Of(accel), Vu0::Vec::Scalar(dt * (dt * 0.5f))).q;
        BuildRotationFromVector((Vec4*)&step, (Mat3*)&turn);
        MulRotationIntoRotX(owner, turn, owner->rot);
        OrthonormalizeMatrix(&owner->rot);
        Vu0::Q(owner->angularVelocity) = Vu0::MulAddX(Vu0::Vec::Of(owner->angularVelocity), Vu0::Vec::Of(accel), Vu0::Vec::ScalarInGpr(dt)).q;
        if (hasValue) {
            owner->linkRecord->angle = ApproachValueWithRamp(owner->linkRecord->angle, value, dt, (RampProfile*)owner->rotationRamp, &owner->linkRecord->angleSlope);
        }
        break;
    }
    // Turn at a ramped rate (mode 6 keeps pace to arrive by the end time); settle in mode 7
    // once both the rotation and the link angle arrive.
    case 3:
    case 6:
    case 9: {
        Mat3 turn;
        Vec4 axis;
        Vec4 rest;
        Vec4 prof;
        f32 angle;
        f32 rate;
        s32 settle = 0;
        MultiplyMatrices3x3(&owner->rot, &A, &turn);
        MatrixToAxisAngle(&turn, &angle, &axis);
        f32 alongRate = SplitVectorAlongAxis(&B, &axis, 0, &rest);
        prof.x = ((f32*)owner->rotationRamp)[0] + alongRate;
        prof.y = ((f32*)owner->rotationRamp)[1] + alongRate;
        prof.z = ((f32*)owner->rotationRamp)[2];
        f32 reach = ApproachValueWithRamp(0.0f, angle, dt, (RampProfile*)&prof, &rate);
        if (self->rotationMode == 6) {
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
            owner->rot = A;
            owner->angularVelocity = B;
            settle = self->rotationMode != 9;
        } else {
            BuildAxisAngleMatrix(&axis, reach, &turn);
            MulRotationIntoRotX(owner, turn, owner->rot);
            OrthonormalizeMatrix(&owner->rot);
            Vu0::Q(owner->angularVelocity) = Vu0::MulAddX(Vu0::Q(rest), Vu0::Q(axis), Vu0::ScalarAt(rate));
        }
        if (hasValue) {
            owner->linkRecord->angle = ApproachValueWithRamp(owner->linkRecord->angle, value, dt, (RampProfile*)owner->rotationRamp, &owner->linkRecord->angleSlope);
            if (owner->linkRecord->angle != value) {
                settle = 0;
            }
        }
        if (settle) {
            self->rotationMode = 7;
        }
        break;
    }
    // Blend arriving exactly at the end time; past it, run on at the source's spin.
    case 4: {
        f32 left = ((TrackFollowAttachment*)self)->endTime - now;
        if (left <= dt) {
            s32 still = 0;
            if (__builtin_fabsf(Vu0::ToFloatMoved(Vu0::Q(B))) < 0.0001f
                && __builtin_fabsf(Vu0::ToFloatY(Vu0::Q(B))) < 0.0001f
                && __builtin_fabsf(Vu0::ToFloatZ(Vu0::Q(B))) < 0.0001f) {
                still = 1;
            }
            if (still) {
                owner->rot = A;
                owner->angularVelocity = g_zeroVector;
            } else {
                Vec4 step;
                Mat3 turn;
                Vu0::Q(step) = Vu0::MulX(Vu0::Q(B), Vu0::Scalar(now + dt - ((TrackFollowAttachment*)self)->endTime));
                BuildRotationFromVector((Vec4*)&step, (Mat3*)&turn);
                MulRotationIntoRotMatFirst(owner, turn, A);
                owner->angularVelocity = B;
            }
            if (hasValue) {
                owner->linkRecord->angle = value;
                owner->linkRecord->angleSlope = 0.0f;
            }
        } else {
            Mat3 turn;
            Vec4 spin;
            BlendRotationsWithSpin(left, dt, 1.0f, &owner->rot, &owner->angularVelocity, &A, &B, &turn, &spin, 0);
            owner->rot = turn;
            owner->angularVelocity = spin;
            if (hasValue) {
                EvaluateHermiteSegment(left, dt, 1.0f, owner->linkRecord->angle, owner->linkRecord->angleSlope, value, slope, &owner->linkRecord->angle, &owner->linkRecord->angleSlope, 0);
            }
        }
        break;
    }
    }
}

// Reads the value at index from the pose source and writes it into the owner's value array: mode
// 2 stores it directly, mode 3 eases the stored value toward it with the value ramp profile.
void ApplyPoseSourceIndexedValue(Attachment* self, s32 index)
{
    f32 target = self->vt->getIndexed(self, index);
    switch (self->valueMode) {
    case 2:
        self->owner->currentValues[index] = target;
        break;
    case 3: {
        f32 cur = self->owner->currentValues[index];
        f32 step = self->owner->frameStepClock ? g_frameStep : g_frameDt;
        self->owner->currentValues[index] = ApproachValueWithRamp(cur, target, step, (RampProfile*)g_valueRampProfile, 0);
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

// Turns a positionMode or rotationMode of 7 into 3.
void SettlePoseSourceModes(Attachment* self)
{
    if (self->positionMode == 7) {
        self->positionMode = 3;
    }
    if (self->rotationMode == 7) {
        self->rotationMode = 3;
    }
}

// Sets the pose source up as a copy of the owner's current position, orientation and animation
// values, with an identity matrix beside it.
void InitSnapshotPoseSource(OwnerSnapshotAttachment* self, PlacedObject* owner)
{
    InitPoseSource(self, owner);
    self->pos = owner->initialPos;
    self->rot.r[0] = owner->initialRot.r[0];
    self->rot.r[1] = owner->initialRot.r[1];
    self->rot.r[2] = owner->initialRot.r[2];
    LinkRecord* link = (LinkRecord*)owner->linkRecord;
    if (link != 0) {
        if (link->flags & 0x20) {
            self->value = link->initialAngle;
        }
    }
    Vec4* table = (Vec4*)g_identityMatrix.r;
    self->matrix.r[0] = table[0];
    self->matrix.r[1] = table[1];
    self->matrix.r[2] = table[2];
    self->valueCount = owner->valueCount;
    self->values = owner->defaultValues;
}

// Gives the snapshot position and vector, then tells the owner through its slot 40 (adjustAttachedPosition) if set.
void GetSnapshotPosition(OwnerSnapshotAttachment* self, Vec4* outPosition, Vec4* outVelocity)
{
    *outPosition = self->pos;
    *outVelocity = self->vec;
    PlacedObject* owner = self->owner;
    PositionToldFn fn = owner->desc02()->adjustAttachedPosition;
    if (fn != 0) {
        fn(owner, outPosition, outVelocity);
    }
}

// Gives the snapshot orientation and vector, then tells the owner through its slot 41 (applyFrameOffsetToPose).
void GetSnapshotRotation(OwnerSnapshotAttachment* self, Mat3* outRotation, Vec4* outSpin)
{
    outRotation->r[0] = self->rot.r[0];
    outRotation->r[1] = self->rot.r[1];
    outRotation->r[2] = self->rot.r[2];
    *outSpin = self->rotVec;
    PlacedObject* owner = self->owner;
    OrientationToldFn fn = (OrientationToldFn)owner->desc02()->applyFrameOffsetToPose;
    fn(owner, outRotation, outSpin);
}

// Gives the two values saved in the snapshot.
void GetSnapshotValue(OwnerSnapshotAttachment* self, f32* outValue, f32* outSlope)
{
    *outValue = self->value;
    *outSlope = self->slope;
}

// Copies the snapshot's second matrix (the identity set at init) into output.
void GetSnapshotMatrix(OwnerSnapshotAttachment* self, Mat3* output)
{
    output->r[0] = self->matrix.r[0];
    output->r[1] = self->matrix.r[1];
    output->r[2] = self->matrix.r[2];
}

// Gives entry index of the snapshot's value array.
f32 GetSnapshotIndexedValue(OwnerSnapshotAttachment* self, s32 index)
{
    return self->values[index];
}

// Sets the pose source up to point at the owner's own position, orientation and animation values
// (and its link record's value when flagged 0x20) instead of copying them.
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
    if (link != 0) {
        if (link->flags & 0x20) {
            self->slope = (f32*)&g_zeroVector;
            self->value = &link->initialAngle;
        }
    }
    self->ident = (Mat3*)&g_identityMatrix;
}

// Gives the linked position and vector, then calls the owner's slot 40 (adjustAttachedPosition) if it has one.
void GetLinkedPosition(OwnerPointerAttachment* self, Vec4* outPosition, Vec4* outVelocity)
{
    *outPosition = *self->pos;
    *outVelocity = *self->vec;
    OwnerToldFn callback = (OwnerToldFn)self->owner->desc02()->adjustAttachedPosition;
    if (callback)
        callback(self->owner);
}

// Gives the linked orientation and vector, then tells the owner through its slot 41 (applyFrameOffsetToPose).
void GetLinkedRotation(OwnerPointerAttachment* self, Mat3* outRotation, Vec4* outSpin)
{
    Mat3* rotation = self->rot;
    outRotation->r[0] = rotation->r[0];
    outRotation->r[1] = rotation->r[1];
    outRotation->r[2] = rotation->r[2];
    *outSpin = *self->rotVec;
    self->owner->desc02()->applyFrameOffsetToPose(self->owner, outRotation, outSpin);
}

// Gives the two linked values, read through its value and slope pointers.
void GetLinkedValue(OwnerPointerAttachment* self, f32* outValue, f32* outSlope)
{
    *outValue = *self->value;
    *outSlope = *self->slope;
}

// Copies the linked identity matrix into dst.
void GetLinkedMatrix(OwnerPointerAttachment* self, Mat3* dst)
{
    Mat3* matrix = self->ident;
    dst->r[0] = matrix->r[0];
    dst->r[1] = matrix->r[1];
    dst->r[2] = matrix->r[2];
}

// Gives entry index of the linked value array.
f32 GetLinkedIndexedValue(OwnerPointerAttachment* self, s32 index)
{
    return self->values[index];
}

// Sets the pose source up with two identity matrices.
void InitIdentityPoseSource(IdentityMatrixAttachment* self, PlacedObject* owner)
{
    InitPoseSource(self, owner);
    Vec4* src = (Vec4*)g_identityMatrix.r;
    Vec4* rotRows = self->rot.r;
    Vec4* matrixRows = self->matrix.r;
    self->rot.r[0] = src[0];
    rotRows[1] = src[1];
    rotRows[2] = src[2];
    self->matrix.r[0] = src[0];
    matrixRows[1] = src[1];
    matrixRows[2] = src[2];
}

// Gives the position at time t from the next pose source in the chain whose positionMode is not 0 or -1
// (the owner's position if there is none), then adds this source's own offset vectors.
void GetIdentityPosePosition(OwnerSnapshotAttachment* self, f32 t, Vec4* pos, Vec4* velocity)
{
    Attachment* next = self;
    while ((next = next->link.next) != 0) {
        s8 mode = next->positionMode;
        if (mode == 0) { next = 0; break; }
        if (mode != -1) break;
    }
    if (next != 0) {
        next->vt->getPos(next, t, pos, velocity);
    } else {
        GetOwnerPosition(self, pos, velocity);
    }
    Vu0::Q(*pos) = Vu0::Add(Vu0::Q(*pos), Vu0::Q(self->pos));
    Vu0::Q(*velocity) = Vu0::Add(Vu0::Q(*velocity), Vu0::Q(self->vec));
}

// Gives the rotation and spin of a pose source that stands on another one: the next attachment of
// the chain with a defined orientation (or the owner's own) is asked, the rotation is composed with
// this source's rotation, and the spin is rotated by it and offset by v70.
void GetIdentityPoseRotation(OwnerSnapshotAttachment* self, f32 t, Mat3* rot, Vec4* spin)
{
    Attachment* next = self;
    while ((next = next->link.next) != 0) {
        s8 mode = next->rotationMode;
        if (mode == 0) { next = 0; break; }
        if (mode != -1) break;
    }
    if (next != 0) {
        next->vt->getRot(next, t, rot, spin);
    } else {
        GetOwnerRotation(self, rot, spin);
    }
    MulRotationSetRows(rot, self->rot, *rot);
    Vu0::Q(*spin) = Vu0::Add(Vu0::RotateMembers(self->rot, Vu0::Q(*spin)), Vu0::Q(self->rotVec));
}

// Gives the value from the next pose source in the chain whose rotationMode is not 0 or -1 (the owner's
// own value if there is none).
void GetNextPoseSourceValue(Attachment* self, f32* outValue, f32* outSlope)
{
    Attachment* next = self;
    while ((next = next->link.next) != 0) {
        s8 mode = next->rotationMode;
        if (mode == 0) { next = 0; break; }
        if (mode != -1) break;
    }
    if (next != 0) {
        next->vt->getValue(next, outValue, outSlope);
    } else {
        GetOwnerValue(self, outValue, outSlope);
    }
}

// Gives the matrix of a pose source that stands on another one: the next attachment of the chain
// with a defined matrix (or the identity) is asked and the result is composed with this source's
// own matrix.
void GetIdentityPoseMatrix(OwnerSnapshotAttachment* self, Mat3* out)
{
    Mat3 base;
    Attachment* next = self;
    while ((next = next->link.next) != 0) {
        s8 mode = next->matrixMode;
        if (mode == 0) { next = 0; break; }
        if (mode != -1) break;
    }
    if (next != 0) {
        next->vt->getMatrix(next, &base);
    } else {
        GetIdentityMatrix(0, &base);
    }
    MulRotationRowsOnce(out, self->matrix, base);
}

// The identity pose has no values: always 0.
f32 GetIdentityPoseIndexedValue(void)
{
    return 0.0f;
}

// Initialises the pose source with two constants, 1.0 and 0.25, in its aim fields.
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
    Vec4 dir;
    Vec4 vel;
    Vec4* dirSlot = &dir;
    PlacedObject* owner = self->owner;
    Attachment* source = owner->positionAttachment;
    Vu0::Vec up;
    if ((owner->desc->flags & 2) != 0) {
        up = Vu0::MulX(Vu0::Vec::Of(((Collider*)owner)->gravity), Vu0::Vec::Scalar(-1.0f));
    } else {
        up = Vu0::MulX(Vu0::Vec::Of(owner->world->gravity), Vu0::Vec::Scalar(-1.0f));
    }
    Vu0::Q(*dirSlot) = up.q;
    if (source != 0 && self->sampleTime != 0.0f && self->tiltScale != 0.0f) {
        source->vt->getPos(source, self->sampleTime, 0, &vel);
        u128 tilt = Vu0::ScalarAt(self->tiltScale);
        Vu0::Q(dir) = Vu0::MulAddX(Vu0::Q(dir), Vu0::DivX(Vu0::Sub(Vu0::Q(vel), Vu0::Q(owner->velocity)), Vu0::ScalarAt(self->sampleTime)), tilt);
    }
    BuildBasisFromXAndZHint(&owner->velocity, &dir, out);
    *spin = g_zeroVector;
}

// Removes the track's pose source from its player's list, clears the player's driven pointer if it
// was this one, and releases it.
void ReleaseTrackPoseSource(TrackFollowAttachment* self, s32 flags)
{
    AnimationPlayer* player = self->player;
    RemoveFromList(&player->followers, self);
    if (player->driven == self) {
        player->driven = 0;
    }
    ReleasePoseSource(self, flags);
}

// Copies a pose source over this track source, keeping its player and its pair at 0x20.
void CopyTrackPoseSource(TrackFollowAttachment* self, Attachment* src)
{
    AnimationPlayer* saved = self->player;
    S32PairP savedLink = self->playerLink;
    CopyPoseSource(self, src);
    self->playerLink = savedLink;
    self->player = saved;
}

// Gives the position and velocity of the pose source's animation track at the player's time (moved
// ahead by lead seconds, with the loop mode applied, and further ahead while in mode 4 until its end
// time); if the track has no position curve it gives the owner's own.
void GetTrackPosition(TrackFollowAttachment* self, Vec4* outPosition, Vec4* outVelocity, f32 lead)
{
    AnimationPlayer* track = self->player;
    AnimationTrack* entry = &track->anim->tracks[self->index];
    if (entry->pos != 0) {
        f32 times[2];
        if (lead != 0.0f) {
            f32 time = track->time;
            f32 speed = track->speed;
            times[1] = speed;
            times[0] = time + lead * speed;
            ApplyAnimationLoopMode(track, &times[0], &times[1]);
        } else {
            times[0] = track->time;
        }
        if (self->positionMode == 4) {
            f32 remaining = self->endTime - g_gameClock.time - track->delay;
            if (0.0f < remaining) {
                times[0] = times[0] + remaining * track->speed;
            }
        }
        entry->pos->vt->eval(entry->pos, self->owner, times[0], track->speed, 0, outPosition, outVelocity);
        return;
    }
    GetOwnerPosition(self, outPosition, outVelocity);
}

// Gives the rotation and angular velocity of the pose source's animation track at the player's time
// (moved ahead by lead seconds, with the loop mode applied, and further ahead while in mode 4 until
// its end time); if the track has no rotation curve it gives the owner's own.
void GetTrackRotation(TrackFollowAttachment* self, Mat3* outRotation, Vec4* outSpin, f32 lead)
{
    PlacedObject* owner = self->owner;
    AnimationPlayer* track = self->player;
    AnimationTrack* entry = &track->anim->tracks[self->index];
    if (entry->rot != 0) {
        f32 times[2];
        if (lead != 0.0f) {
            f32 time = track->time;
            f32 speed = track->speed;
            times[1] = speed;
            times[0] = time + lead * speed;
            ApplyAnimationLoopMode(track, &times[0], &times[1]);
        } else {
            times[0] = track->time;
        }
        if (self->rotationMode == 4) {
            f32 remaining = self->endTime - g_gameClock.time - track->delay;
            if (0.0f < remaining) {
                times[0] = times[0] + remaining * track->speed;
            }
        }
        entry->rot->vt->eval(entry->rot, owner, 0, outRotation, outSpin, times[0], track->speed);
        return;
    }
    GetOwnerRotation(self, outRotation, outSpin);
}

// Gives the value of the animation track's weight curve at the player's time, or the owner's own
// value when the track has no weight curve.
void GetTrackValue(TrackFollowAttachment* self, f32* outValue, f32* outSlope)
{
    f32* valueOut = outValue;
    PlacedObject* owner = self->owner;
    AnimationPlayer* player = self->player;
    AnimationTrack* entry = &player->anim->tracks[self->index];
    WeightCurve* target = entry->weight;
    if (target) {
        target->vt->eval(target, owner, player->time, player->speed, 0, valueOut, outSlope);
    } else {
        GetOwnerValue(self, valueOut, outSlope);
    }
}

// Gives the scale matrix of the animation track's scale curve at the player's time, or the identity
// when the track has none.
void GetTrackScaleMatrix(TrackFollowAttachment* self, Mat3* out)
{
    Mat3* matrix = out;
    PlacedObject* owner = self->owner;
    AnimationPlayer* player = self->player;
    AnimationTrack* entry = &player->anim->tracks[self->index];
    ScaleCurve* target = entry->scale;
    if (target) {
        target->vt->eval(target, owner, 0, matrix, player->time);
    } else {
        GetIdentityMatrix(self, matrix);
    }
}

// Gives the track's indexed curve at index, evaluated at the player's time.
f32 GetTrackIndexedValue(TrackFollowAttachment* self, s32 index)
{
    AnimationPlayer* track = self->player;
    AnimationTrack* row = &track->anim->tracks[self->index];
    WeightCurve** values = row->morph;
    WeightCurve* object = values[index];
    f32 result;
    object->vt->eval(object, self->owner, track->time, track->speed, 0, &result, 0);
    return result;
}
