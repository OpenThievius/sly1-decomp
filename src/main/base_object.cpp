// SPDX-License-Identifier: CC0-1.0
// The file from 0x182C18 to 0x184D78: the methods of class 0x01, the root of every object class
// (include/base_object.h), with its callbacks, properties and script events, then the cone
// volume and its fitting helpers. Its name is ours, after the class.
#include "common.h"
#include "render_frame.h"
#include "screen_element.h"
#include "switched_collider.h"
#include "path_curve_object.h"
#include "cone_volume.h"
#include "world.h"
#include "queued_call.h"
#include "debug_assert.h"
#include "masked_collider.h"
#include "object_link.h"
#include "message_body.h"
#include "shapes.h"
#include "script_builtin.h"
#include "game_progress.h"
#include "globals.h"
#include "script_value.h"
#include "fpu.h"
#include "collider.h"
#include "vu0.h"
#include "packet_writer.h"
#include "asm_func.h"
#include "clamp_helper.h"
#include "functions/anim_record.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/effect_spawner.h"
#include "functions/matrix.h"
#include "functions/placed_object.h"
#include "functions/pooled_object.h"
#include "functions/value_pools.h"
struct Mat3;


// Declared void on purpose, although the definition (object_properties.cpp) returns self. The
// original returned a ScriptValue by value: retail's callers here construct the argument
// (func_0011B008), pass a temporary as the hidden first argument and destroy both after the call
// (func_0011B060 with in-charge 2), as GCC 2.95 does for a class returned in memory. GCC calls
// such a function with no value register, a `call` insn, and the callee hands the address back
// in v0. Declared ScriptValue* here, the call becomes a `call_value` setting v0, whose dependences
// change the second scheduling pass's order: func_00183A90 and func_00183C38 then swap
// `move a1,v0` and `move a0,sp` before func_0011B7D0 (cc1plus -dS -dR dumps, 2026-11-21). The
// callers in script_machine.cpp compile the same either way. The project calls the value's class
// through free functions (include/script_value.h), so the no-value call is spelled void.
void SetExtraObjectProperty(ScriptValue* self, BaseObject* p, s32 key, ScriptValue* value);

ScriptValue* BuildScriptListFromPairs(ScriptValue* self, s32 n, s32* keys, sptr* vals);

int AreFloatsNearlyEqual(f32 a, f32 b, f32 eps);



void* TakeCallRecord(World* self);



s32 AreFloatsNearlyEqual(f32 a, f32 b, f32 c);

void* AllocateFrontMemory(s32 size);



void* CreateTypedRecord(s32 index, void* a1, BaseObject* a2, s32 a3, s32 a4);





struct ValueRange;
s32 IsInsideRange(ValueRange* span, f32 x);



struct __attribute__((packed)) PairValuePayload { u64 v; };






extern u8 g_markStacks[];

struct MarkStacks;
void AddMarkRootList(MarkStacks* self, KeyedScriptValueList* list);

void CopyMemory(void* dst, void* src, u32 size);




ScriptScope* NewScriptScope(void);

void MarkPoolLiveEnds(MarkStacks* stacks);

void CopyScriptScope(ScriptScope* src, ScriptScope* dst);

struct MarkEntry;
void AddUniqueMarkRoot(MarkStacks* self, MarkEntry* value);












struct EffectEndHook;
struct World;
void ReleaseCallRecords(World* self, EffectEndHook* node);







void ReadPropertyRecords(void* a, void* b);

// The script function func_001834A0 calls (the value of a script variable): the scope it was
// made in, its parameters, its body.
struct ScriptParam { s32 a; s32 name; ScriptParam* next; };

struct ScriptParams { s32 pad0; s32 selfName; ScriptParam* head; };

struct ScriptMethod { ScriptScope* scope; ScriptParams* params; s32 pad8; s32 padC; void* body; };

void MarkPoolLiveEnds(MarkStacks* stacks);

s32 LookupScriptVariable(ScriptScope* scope, s32 key, s32 flag, ScriptValue* out);

void SetScriptScopeParent(ScriptScope* scope, ScriptScope* parent);

void* DefineScriptVariable(ScriptValue* ret, ScriptScope* scope, s32 key, ScriptValue* value);

void* EvalScriptBody(ScriptValue* ret, ScriptValueNode* list, ScriptScope* scope);

extern const s32 g_scriptEventOffsets[];
extern s32 g_scriptEventPairs[];


void AppendQueuedCall(World* self, void* code, void* arg, s32 c, s32 d);







extern "C" f32 Cosine(f32 x);

struct LinePoints { f32 x; f32 y; };



struct ColorQuad;



extern "C" f32 Tangent(f32 x);


extern "C" f32 Cosine(f32 x);


// Runs the class's methods 1 and 2 in turn.
void InitObject(BaseObject* self)
{
    self->desc->m01(self);
    self->desc->m02(self);
}

// Runs script event 0 (the start event) on the object.
void StartObject(BaseObject* self)
{
    TriggerScriptEvent(self, 0, 0, 0);
}

// Appends the object to its parent's child list (the world's list when it has no parent) unless
// it is already there, and calls the class's method 4 on it when it is attached.
void AddObjectToParentList(BaseObject* self)
{
    ObjectList* sub;
    if (self->parent == 0) {
        sub = &self->world->rootObjects;
    } else {
        sub = &((PlacedObject*)self->parent)->children;
    }
    if (IsInList(sub, self) != 0) {
        return;
    }
    AppendToList(sub, self);
    if (IsObjectAttached(self) != 0) {
        self->desc->m04(self);
    }
}

// Calls the class's method 6 and then sends notification 1.
void AttachObject(BaseObject* self)
{
    self->desc->m06(self);
    self->desc->m0E(self, 1, self);
}

// Does nothing: the base class has nothing to register.
void RegisterObject(BaseObject* self)
{
    (void)self;
}

// Takes the object out of its parent's child list (the world's list when it has no parent); when
// it is attached it also calls the class's method 5 on it.
void RemoveObjectFromParentList(BaseObject* self)
{
    ObjectList* sub;
    if (self->parent == 0) {
        sub = &self->world->rootObjects;
    } else {
        sub = &((PlacedObject*)self->parent)->children;
    }
    if (IsInList(sub, self) != 0) {
        if (IsObjectAttached(self) != 0) {
            RemoveFromList(sub, self);
            self->desc->m05(self);
            return;
        }
        RemoveFromList(sub, self);
    }
}

// Puts the object's id on the key list of its owner: the object itself when its class has flag 1,
// else its parent; nothing if there is none.
void AddObjectKeyToOwner(BaseObject* self)
{
    PlacedObject* target;
    if (self->desc->flags & 1) {
        target = (PlacedObject*)self;
    } else {
        target = (PlacedObject*)self->parent;
    }
    if (target != 0) {
        StartKeyNode* n = (StartKeyNode*)AllocateFrontMemory(8);
        n->key = self->id;
        n->next = target->keys;
        target->keys = n;
    }
}

// Adds the object's key to its owner only when the current entry's level value lies in the range.
void AddObjectKeyIfLevelInRange(BaseObject* self, void* target)
{
    if (IsInsideRange((ValueRange*)target, g_currentLevel->assistLevel)) {
        AddObjectKeyToOwner(self);
    }
}

// Calls the class's method 7 and then sends notification 2.
void DetachObject(BaseObject* self)
{
    self->desc->m07(self);
    self->desc->m0E(self, 2, self);
}

// Does nothing: the base class has nothing to unregister.
void UnregisterObject(BaseObject* self)
{
    (void)self;
}

// When the object is attached, calls the class's resolve methods (0xF if any, then 0x10) and then
// method 3 (start).
void ResolveAndStartObject(BaseObject* self)
{
    if (IsObjectAttached(self)) {
        void (*f)(BaseObject*) = self->desc->m0F;
        if (f) {
            f(self);
        }
        self->desc->m10(self);
        self->desc->m03(self);
    }
}

// Whether node is target or has it among its parents; a null node never is, and a null target is
// true for any non-null node.
s32 IsObjectDescendantOf(BaseObject* node, BaseObject* target)
{
    if (node == 0) {
        return 0;
    }
    while (node != 0) {
        if (node == target) {
            return 1;
        }
        node = node->parent;
    }
    return target == 0;
}

// Moves the object under parent: calls method 3 before and method 2 after the change.
void ReparentObject(BaseObject* self, BaseObject* parent)
{
    self->desc->m03(self);
    self->parent = parent;
    self->desc->m02(self);
}

// Whether the object and every parent above it is in its parent's list (the world's list at the
// top), i.e. it is part of the live tree.
s32 IsObjectAttached(BaseObject* self)
{
    BaseObject* node = self;
    while (node != 0) {
        BaseObject* next = node->parent;
        void* sub;
        if (next != 0) {
            sub = &((PlacedObject*)next)->children;
        } else {
            // a field access here changes retail's code (the list at World::rootObjects)
            sub = node->world;
            sub = (u8*)sub + 0x48;
        }
        if (IsInList((ObjectList*)sub, node) == 0) {
            return 0;
        }
        node = next;
    }
    return 1;
}

// Writes IsObjectAttached into *out (the script-facing form).
void GetObjectAttached(BaseObject* a0, s32* out)
{
    *out = IsObjectAttached(a0);
}

LINKER_REMNANT(func_00183050);

// Creates a new object of the same class and id under parent in world and has it copy this one's
// data (method 8).
void* CreateObjectCopy(BaseObject* self, World* world, BaseObject* parent)
{
    BaseObject* r = (BaseObject*)CreateTypedRecord(self->desc->id, world, parent, self->id, -1);
    r->desc->m08(r, self);
    return r;
}

// Has the object copy the data of src through its class's method 9.
void CloneObject(BaseObject* self, BaseObject* src)
{
    self->desc->m09(self, src);
}

// Copies another object's data into this one: its keyed list and script scope are duplicated (and
// registered with the mark stacks), the bytes after the base object header are copied, the id is
// taken over (moving the object to the id's hash slot) and so is the alias.
void CopyObjectData(BaseObject* self, BaseObject* src)
{
    if (src->keyedList != 0) {
        KeyedScriptValueList* p = NewKeyedList();
        CopyKeyedList((KeyedScriptValueList*)src->keyedList, p);
        self->keyedList = p;
        AddMarkRootList((MarkStacks*)g_markStacks, p);
    }
    const BaseObjectDescriptor* d = src->desc;
    World* s0 = self->world;
    CopyMemory((u8*)self + sizeof(BaseObject), (u8*)src + sizeof(BaseObject), d->size - sizeof(BaseObject));
    u8* t = GetHashedSlot((u8*)s0, self->id);
    RemoveFromList((ObjectList*)t, self);
    t = GetHashedSlot((u8*)s0, src->id);
    AppendToList((ObjectList*)t, self);
    self->id = src->id;
    if (src->scriptScope != 0) {
        u8* s1 = g_markStacks;
        MarkPoolLiveEnds((MarkStacks*)s1);
        ScriptScope* p = NewScriptScope();
        CopyScriptScope((ScriptScope*)src->scriptScope, p);
        self->scriptScope = p;
        AddUniqueMarkRoot((MarkStacks*)s1, (MarkEntry*)p);
    }
    self->alias = src->alias;
}

// Adds a callback (function and context) at the head of the list, taking its node from the world.
void AddCallbackNode(World* world, ObjectCallback** head, void* fn, void* ctx)
{
    ObjectCallback* n = (ObjectCallback*)TakeCallRecord(world);
    n->fn = (void (*)(void*, s32, void*))fn;
    n->ctx = ctx;
    n->next = *head;
    *head = n;
}

// Removes the first callback of the list with this function and context, if any.
void RemoveCallbackNode(World* mgr, ObjectCallback** link, void* fn, void* ctx)
{
    ObjectCallback* node;
    goto test;
advance:
    link = &(*link)->next;
test:
    node = *link;
    if (node == 0) {
        return;
    }
    if ((void*)node->fn != fn || node->ctx != ctx) {
        goto advance;
    }
    *link = node->next;
    node->next = 0;
    ReleaseCallRecords(mgr, (EffectEndHook*)node);
}

// Registers a callback (function and context) on the object.
void AddObjectCallback(BaseObject* self, void* fn, void* ctx)
{
    AddCallbackNode(self->world, &self->callbacks, fn, ctx);
}

// Removes a callback that AddObjectCallback registered.
void RemoveObjectCallback(BaseObject* self, void* fn, void* ctx)
{
    RemoveCallbackNode(self->world, &self->callbacks, fn, ctx);
}

// Registers the object src as a listener: its notification method (0xD) is called with src as
// context.
void AddObjectListener(BaseObject* self, BaseObject* src)
{
    AddCallbackNode(self->world, &self->callbacks, (void*)src->desc->m0D, src);
}

// Removes the listener AddObjectListener registered for src.
void RemoveObjectListener(BaseObject* self, BaseObject* src)
{
    RemoveCallbackNode(self->world, &self->callbacks, (void*)src->desc->m0D, src);
}

// Sends a notification kind to the object: first its own handler (method 0xD), then every
// callback registered on it with the kind and argument.
void SendObjectNotification(BaseObject* self, s32 kind, void* arg)
{
    if (self->desc->m0D != 0) {
        self->desc->m0D(self, kind, arg);
    }
    ObjectCallback* n = self->callbacks;
    while (n) { void* c = n->ctx; void (*f)(void*, s32, void*) = n->fn; n = n->next; f(c, kind, arg); }
}

// Reads the object's property records from the stream.
void LoadObjectProperties(BaseObject* self, void* stream)
{
    ReadPropertyRecords(self, stream);
}

// Whether id is the object's id or its alias id; -1 never matches.
s32 MatchesObjectId(BaseObject* self, s32 id)
{
    ObjectAlias* link;

    if (id == -1) {
        return 0;
    }
    if (self->id == id) {
        goto found;
    }
    link = self->alias;
    if (link == 0) {
        goto missing;
    }
    if (link->id != id) {
        goto missing;
    }
found:
    return 1;
missing:
    return 0;
}

// The id of the object's alias, or -1 if it has none.
s32 GetAliasId(BaseObject* self)
{
    ObjectAlias* link = self->alias;
    if (link != 0) {
        return link->id;
    }
    return -1;
}

// The alias id when the object has an alias, else its own id.
s32 GetEffectiveObjectId(BaseObject* a)
{
    if (a->alias) return a->alias->id;
    return a->id;
}

// Writes the object's alias id (or -1) into *out.
void GetObjectAliasId(BaseObject* self, s32* out)
{
    *out = GetAliasId(self);
}

// Runs the script handler stored under key in the object's script scope (nothing if there is
// none): makes a new scope under the handler's own, defines the handler's self name as this
// object and its parameters from list, and evaluates its body. Queued by TriggerScriptEvent.
// The list arrives as QueuedCall's third word (k3, a 32-bit word on the PS2, where RunQueuedCalls
// passes it on unchanged): TriggerScriptEvent queues the call with the list's address in that word
// (or 0), so the word is a pointer here. AppendQueuedCall takes its words as s32 because the other
// queued calls (all but this one) pass plain integers; on a 64-bit build the word is a hazard.
void RunScriptEventHandler(BaseObject* self, s32 key, ScriptValueNode* list)
{
    ScriptValue q0;
    ScriptValue q1;
    ScriptValue q2;
    ScriptValue q3;
    InitScriptValue(&q0);
    InitScriptValue(&q1);
    InitScriptValue(&q2);
    MarkPoolLiveEnds((MarkStacks*)g_markStacks);
    if (LookupScriptVariable((ScriptScope*)self->scriptScope, key, 1, &q0) == 0) {
        DestroyScriptValue(&q2, 2);
        DestroyScriptValue(&q1, 2);
        DestroyScriptValue(&q0, 2);
        return;
    }
    ScriptMethod* rec = (ScriptMethod*)q0.p;
    ScriptScope* slot = NewScriptScope();
    SetScriptScopeParent(slot, rec->scope);
    SetScriptValuePointerB(&q1, self);
    DefineScriptVariable(&q3, slot, rec->params->selfName, &q1);
    AssignScriptValue(&q2, &q3);
    DestroyScriptValue(&q3, 2);
    if (list != 0) {
        ScriptValueNode* it = list;
        ScriptParam* l = rec->params->head;
        do {
            DefineScriptVariable(&q3, slot, l->name, it);
            AssignScriptValue(&q2, &q3);
            DestroyScriptValue(&q3, 2);
            it = it->next;
            l = l->next;
        } while (it != 0);
    }
    EvalScriptBody(&q3, (ScriptValueNode*)rec->body, slot);
    AssignScriptValue(&q2, &q3);
    DestroyScriptValue(&q3, 2);
    DestroyScriptValue(&q2, 2);
    DestroyScriptValue(&q1, 2);
    DestroyScriptValue(&q0, 2);
}

// The record a queued script handler carries at +0x0C: the value its event was raised with.
struct ScriptEventArg { s32 pad0; s32 value; };

// Whether TriggerScriptEvent should drop an event: a timer still running (1), a handler for the
// same event already queued (6 and 7 only with the same value), or, for 4 and 5, the opposite
// event's queued handler, which is taken out of the world's list and released.
s32 SuppressScriptEvent(BaseObject* self, s32 key, s32 flag, void* out)
{
    s32** p = (s32**)out;
    s32 tag = -1;
    switch (key) {
    case 1: {
        f32 f = ((PlacedObject*)self)->eventTimer;
        if (f <= 0.0f) return 0;
        f32 g = f - *(f32*)p[0];
        s32 r = 1;
        ((PlacedObject*)self)->eventTimer = g;
        if (!(0.0f < g)) r = 0;
        return r;
    }
    case 4:
        tag = 5;
        break;
    case 5:
        tag = 4;
        break;
    case 6:
    case 7:
        break;
    case 0:
    case 29:
    default:
        return 0;
    }
    QueuedCall* prev = 0;
    for (QueuedCall* n = self->world->queuedCallHead; n != 0; n = n->next) {
        if ((void*)n->fn == (void*)RunScriptEventHandler && (BaseObject*)n->arg == self) {
            if (n->k2 == key) {
                if (key >= 8) return 1;
                else if (key >= 6) { s32* q = p[0]; return ((ScriptEventArg*)n->p0C)->value == *q; }
                else return 1;
                // Not reached. Retail's code keeps the loop notes of the compiled-out macro
                // (docs/toolchain/cse.md, "A reload after an if whose body returns").
                ASSERT(0);
            }
            if (n->k2 == tag) {
                if (prev != 0) {
                    prev->next = n->next;
                    if (n->next == 0) self->world->queuedCallTail = prev;
                } else if (n->next != 0) {
                    self->world->queuedCallHead = n->next;
                } else {
                    World* c = self->world;
                    c->queuedCallTail = 0;
                    c->queuedCallHead = 0;
                }
                n->next = 0;
                ReleaseCallRecords(self->world, (EffectEndHook*)n);
                return 1;
            }
        }
        prev = n;
    }
    return 0;
}

// Sends a script event to the object: when its scope has a handler under idx (and
// SuppressScriptEvent allows), packs the flag arguments from out into a script list and queues
// RunScriptEventHandler on the world to run it later. Does nothing when there is no handler.
void TriggerScriptEvent(BaseObject* self, s32 idx, s32 flag, void* out)
{
    ScriptValue r;
    ScriptValue tmp;
    s32 a4;

    InitScriptValue(&r);
    if (self->scriptScope == 0 || LookupScriptVariable((ScriptScope*)self->scriptScope, idx, 1, &r) == 0) {
        DestroyScriptValue(&r, 2);
        goto done;
    }
    MarkPoolLiveEnds((MarkStacks*)g_markStacks);
    if (SuppressScriptEvent(self, idx, flag, out) == 0) {
        if (flag != 0) {
            BuildScriptListFromPairs(&tmp, flag, (s32*)g_scriptEventPairs + g_scriptEventOffsets[idx], (sptr*)out);
            AssignScriptValue(&r, &tmp);
            DestroyScriptValue(&tmp, 2);
            a4 = (s32)r.p;
        } else {
            a4 = 0;
        }
        AppendQueuedCall(self->world, (void*)(void (*)(void*, s32, void*))RunScriptEventHandler, self, idx, a4);
    }
    DestroyScriptValue(&r, 2);
done:
    ;
}

// Sets the object's extra property a1 to a bool value.
void SetExtraObjectPropertyBool(BaseObject* a0, s32 a1, s32 a2)
{
    ScriptValue a;
    ScriptValue b;
    InitScriptValue(&a);
    SetScriptValueBool(&a, a2);
    SetExtraObjectProperty(&b, a0, a1, &a);
    DestroyScriptValue(&b, 2);
    DestroyScriptValue(&a, 2);
}

// Sets the object's extra property a1 to an int value.
void SetExtraObjectPropertyInt(BaseObject* a0, s32 a1, s32 n)
{
    ScriptValue a;
    ScriptValue b;
    InitScriptValue(&a);
    SetScriptValueInt(&a, n);
    SetExtraObjectProperty(&b, a0, a1, &a);
    DestroyScriptValue(&b, 2);
    DestroyScriptValue(&a, 2);
}

// Sets the object's extra property a1 to a float value.
void SetExtraObjectPropertyFloat(BaseObject* a0, s32 a1, f32 x)
{
    ScriptValue a;
    ScriptValue b;
    InitScriptValue(&a);
    SetScriptValueFloat(&a, x);
    SetExtraObjectProperty(&b, a0, a1, &a);
    DestroyScriptValue(&b, 2);
    DestroyScriptValue(&a, 2);
}

// Sets the object's extra property a1 to a vector B value (a pooled copy of the 16 bytes at a2).
void SetExtraObjectPropertyVectorB(BaseObject* a0, s32 a1, void* a2)
{
    ScriptValue a;
    ScriptValue b;
    InitScriptValue(&a);
    f32* p = (f32*)AcquireVectorBPayload();
    *(Quad16*)p = *(Quad16*)a2;
    SetScriptValueVectorB(&a, p);
    SetExtraObjectProperty(&b, a0, a1, &a);
    DestroyScriptValue(&b, 2);
    DestroyScriptValue(&a, 2);
}

// Sets the object's extra property a1 to a pair value (a pooled copy of the 8 bytes at a2),
// dropping the old value.
void SetExtraObjectPropertyPair(BaseObject* a0, s32 a1, void* a2)
{
    ScriptValue a;
    ScriptValue b;
    void* p;
    InitScriptValue(&a);
    p = AcquirePairPayload();
    *(PairValuePayload*)p = *(PairValuePayload*)a2;
    SetScriptValuePair(&a, (f32*)p);
    SetExtraObjectProperty(&b, a0, a1, &a);
    DestroyScriptValue(&b, 2);
    DestroyScriptValue(&a, 2);
}

// Sets the object's extra property a1 to a word, stored as an int value.
void SetExtraObjectPropertyWord(BaseObject* a0, s32 a1, s32 n)
{
    ScriptValue a;
    ScriptValue b;
    InitScriptValue(&a);
    SetScriptValueInt(&a, n);
    SetExtraObjectProperty(&b, a0, a1, &a);
    DestroyScriptValue(&b, 2);
    DestroyScriptValue(&a, 2);
}

// Sets the object's extra property a1 to a vector A value (a pooled copy of the 16 bytes at a2).
void SetExtraObjectPropertyVectorA(BaseObject* a0, s32 a1, void* a2)
{
    ScriptValue a;
    ScriptValue b;
    f32* p;
    InitScriptValue(&a);
    p = (f32*)AcquireVectorAPayload();
    *(Quad16*)p = *(Quad16*)a2;
    SetScriptValueVectorA(&a, p);
    SetExtraObjectProperty(&b, a0, a1, &a);
    DestroyScriptValue(&b, 2);
    DestroyScriptValue(&a, 2);
}

// Sets the cone volume's defaults (mode 0, axis and side vectors, range 200 to 2000, angles 180,
// 240, 180 and outer 60) and works out its tangents, then initialises the placed object.
void InitConeVolume(ConeVolume* self)
{
    self->flags = (self->flags & ~(0x3ULL << 40)) | ((u64)0x8000 << 25);
    self->mode = 0;
    self->q320 = *(const Quad16*)&g_unitZVector;
    self->q340 = *(const Quad16*)&g_unitYVector;
    self->rangeMin = 200.0f;
    self->rangeMax = 2000.0f;
    self->secondAngle = 240.0f;
    self->firstAngle = 180.0f;
    self->thirdAngle = 180.0f;
    self->outerAngle = 60.0f;
    UpdateConeVolumeTangents(self);
    InitPlacedObject(self);
}

// Recomputes the world frame, then the shape and bounds.
void RefreshConeVolume(ConeVolume* self)
{
    ComputePlacedObjectWorldFrame(self);
    RefreshConeVolumeShape(self);
    UpdateConeVolumeBounds(self);
}

// Takes the cone volume off the world's list at 0x1BE8 and notes the lighting change.
void RemoveConeVolumeFromWorldList(ConeVolume* self)
{
    RemoveFromList(&self->world->coneVolumes, self);
    NoteConeVolumeLightingChange(self);
}

// Appends the cone volume to the world's list at 0x1BE8 and calls the class's method 0x12.
void AddConeVolumeToWorldList(ConeVolume* self)
{
    void (*fn)(BaseObject*);

    AppendToList(&self->world->coneVolumes, self);
    fn = self->desc->m12;
    if (fn != 0) fn(self);
}

// Registers the placed object and adds the volume to the world's list.
void RegisterConeVolume(ConeVolume* self)
{
    RegisterPlacedObject(self);
    AddConeVolumeToWorldList(self);
}

// Unregisters the placed object and takes the volume off the world's list.
void UnregisterConeVolume(ConeVolume* self)
{
    UnregisterPlacedObject(self);
    RemoveConeVolumeFromWorldList(self);
}

// Copies the placed object from other but keeps its own saved block; when the volume is attached
// and its value changes it is taken off the world list and put back so the lists agree.
void CopyConeVolume(ConeVolume* self, ConeVolume* other)
{
    s32 changed = 0;
    if (IsObjectAttached(self)) {
        changed = self->value != other->value;
    }
    if (changed) {
        RemoveConeVolumeFromWorldList(self);
    }
    ConeVolumeSaved keep = self->saved;
    CopyPlacedObject(self, other);
    self->saved = keep;
    if (changed) {
        AddConeVolumeToWorldList(self);
    }
}

// Fits y = out0 + out1 * x through the points (a, b) and (c, d); when a and c are nearly equal it
// gives a constant (out1 = 0, out0 = b).
void FitLineThroughPoints(f32 a, f32 b, f32 c, f32 d, f32* out0, f32* out1)
{
    if (AreFloatsNearlyEqual(a, c, 1e-4f)) {
        *(s32*)out1 = 0;
        *out0 = b;
    } else {
        f32 t = (d - b) / (c - a);
        *out1 = t;
        *out0 = b - t * a;
    }
}

// Fits y = *out + *scale / x through the two points (x, y) and (z, w); when the points coincide
// or an x is nearly 0 it gives a constant (scale 0, out = y).
void FitReciprocalThroughPoints(f32* out, f32* scale, f32 x, f32 y, f32 z, f32 w)
{
    const f32 eps = 0.0001f;
    if (AreFloatsNearlyEqual(x, z, eps) || __builtin_fabsf(x) < eps || __builtin_fabsf(z) < eps) {
        *scale = 0.0f;
        *out = y;
        return;
    }
    f32 t = (x * z) * (w - y) / (x - z);
    *scale = t;
    *out = y - t / x;
}

// Fits the line through (x, 1) and (y, 0): a ramp that is 1 at the first point and 0 at the
// second.
void FitUnitRampBetweenPair(LinePoints* self, f32* out0, f32* out1)
{
    FitLineThroughPoints(self->x, 1.0f, self->y, 0.0f, out0, out1);
}

// Fits the line used for a cone's falloff through two samples: each angle (in degrees) is halved,
// turned into radians and then into cos + cos^3, each level is scaled from 0..255 to 0..1, and the
// two points go to FitLineThroughPoints.
void FitLineThroughAngleSamples(f32 a, f32 b, f32 c, f32 d, f32* out0, f32* out1)
{
    f32 x = Cosine(a * 0.0087266471f);
    x = x + x * x * x;
    f32 y = Cosine(c * 0.0087266471f);
    y = y + y * y * y;
    FitLineThroughPoints(x, b * 0.003921569f, y, d * 0.003921569f, out0, out1);
}

// Records the current frame as the last lighting change when the volume's value is 0.
void NoteConeVolumeLightingChange(ConeVolume* self)
{
    if (self->value == 0) {
        g_lightingChangeFrame = g_frameCount;
    }
}

void *InitPacketWriter(PacketWriter* p);
void CopyWordsToWriter(PacketWriter* s, s32 a1, s32 size, u32* src, s32 a4);
void WriteVifMscal(PacketWriter* s, void* program);
void WriteVifFlushE(PacketWriter* p);
extern u8 g_coneProgramMode0[];
extern u8 g_coneProgramMode1[];
extern u8 g_coneProgramMode23[];

// Rebuilds the cone volume's vertex-unit packet after a change: picks its shape (0, 1 or 2 by
// which angles and levels are non-zero), writes its colour, the lines fitted through its angle
// and level samples, the mode's direction or range data and starts the mode's VU program.
void RefreshConeVolumeShape(ConeVolume* self)
{
    PacketWriter w;
    InitPacketWriter(&w);
    NoteConeVolumeLightingChange(self);
    if (0.0001f < self->firstAngle && 0.0001f < self->hsv.z) {
        self->shape = 2;
    } else if (0.0001f < self->secondAngle && 0.0001f < self->secondLevel) {
        self->shape = 1;
    } else {
        self->shape = 0;
    }
    UsePacketBufferMemory(&w, 0x20, self->packet);
    Vec4 c;
    if (0.0001f < self->hsv.z) {
        ConvertHsv255ToRgb255((ColorQuad*)&self->hsv, (f32*)&c);
        Vu0::Q(c) = Vu0::MulX(Vu0::Q(c), Vu0::Scalar(1.0f / self->hsv.z));
    } else {
        Vu0::Q(c) = Vu0::Zero();
    }
    CopyWordsToWriter(&w, 0xC, 1, (u32*)&c, 0x16);
    f32 fit[2][4];
    FitLineThroughAngleSamples(self->firstAngle, 0.0f, 0.0f, self->hsv.z, &fit[1][2], &fit[0][2]);
    FitLineThroughAngleSamples(self->secondAngle, 0.0f, 0.0f, self->secondLevel, &fit[1][1], &fit[0][1]);
    FitLineThroughAngleSamples(360.0f - self->thirdAngle, 0.0f, 360.0f, self->thirdLevel, &fit[1][0], &fit[0][0]);
    CopyWordsToWriter(&w, 0xC, 2, (u32*)fit, 0x17);
    switch (self->mode) {
    case 0: {
        Vec4 d;
        TransformDirectionBetweenFrames(self, 0, (Vec4*)&self->q320, &d);
        CopyWordsToWriter(&w, 8, 1, (u32*)&d, 0x19);
        WriteVifMscal(&w, g_coneProgramMode0);
        break;
    }
    case 1: {
        f32 r[4];
        FitReciprocalThroughPoints(&r[0], &r[1], self->rangeMin, 1.0f, self->rangeMax, 0.0f);
        CopyWordsToWriter(&w, 4, 1, (u32*)r, 0x19);
        CopyWordsToWriter(&w, 8, 1, (u32*)&self->v140, 0x1A);
        WriteVifMscal(&w, g_coneProgramMode1);
        break;
    }
    case 2:
    case 3: {
        Vec4 d;
        Vec4 up;
        TransformDirectionBetweenFrames(self, 0, (Vec4*)&self->q320, &d);
        Vu0::Q(d) = Vu0::MulX(Vu0::Q(d), Vu0::Scalar(-1.0f));
        TransformDirectionBetweenFrames(self, 0, (Vec4*)&self->q340, &up);
        BuildBasisFromXAndZHint(&d, &up, &self->basis);
        BuildFrustumSideNormals(&self->basis, self->planes, self->tangentX, self->tangentY);
        Vec4& far = self->planes[4];
        Vec4& near = self->planes[5];
        for (s32 i = 0; i < 4; i++) {
            self->planes[i].w = -Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(self->v140), Vu0::Vec::Of(self->planes[i])));
        }
        Vu0::Q(self->planes[4]) = Vu0::Q(self->basis.r[0]);
        far.w = -self->rangeMax - Vu0::ToFloatMoved(Vu0::Dot(Vu0::Vec::Of(self->v140), Vu0::Vec::Of(self->planes[4])));
        f32 proj[4][4];
        f32 view[4][4];
        f32 ramp[2][4];
        f32 one = 1.0f;
        f32 zero = 0.0f;
        u128 neg = Vu0::ScalarInGpr(-1.0f);
        Vu0::Q(self->planes[5]) = Vu0::MulX(Vu0::Q(self->basis.r[0]), neg);
        near.w = 50.0f - Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(self->v140), Vu0::Vec::Of(self->planes[5])));
        BuildProjectionMatrix((Mat4*)proj, one / self->tangentX, one / self->tangentY, zero, zero, 50.0f, self->rangeMax);
        BuildViewProjectionMatrix((f32*)&self->v140, (f32*)&self->basis, proj, (Quad16*)view);
        Vu0::Q(d) = Vu0::MulX(Vu0::Q(d), Vu0::ScalarInGpr(-1.0f));
        if (self->mode == 2) {
            FitUnitRampBetweenPair((LinePoints*)&self->innerRatioX, &ramp[0][0], &ramp[1][0]);
            FitUnitRampBetweenPair((LinePoints*)&self->innerRatioY, &ramp[0][1], &ramp[1][1]);
            ramp[0][2] = one;
            ramp[1][2] = zero;
        } else {
            ramp[0][0] = one;
            ramp[1][0] = zero;
            ramp[0][1] = one;
            ramp[1][1] = zero;
            FitUnitRampBetweenPair((LinePoints*)&self->innerRatioRoot, &ramp[0][2], &ramp[1][2]);
        }
        FitUnitRampBetweenPair((LinePoints*)&self->rangeMin, &ramp[0][3], &ramp[1][3]);
        CopyWordsToWriter(&w, 0xC, 2, (u32*)ramp, 0x19);
        CopyWordsToWriter(&w, 8, 1, (u32*)&d, 0x1B);
        CopyWordsToWriter(&w, 0xC, 4, (u32*)view, 0x1C);
        WriteVifMscal(&w, g_coneProgramMode23);
        break;
    }
    }
    WriteVifFlushE(&w);
    DetachPacketBuffer(&w, &self->packetSize, 0);
}

// Sets the cone volume's mode; mode 0 sets flag 0x8000<<25 and clears the two bits at 40, other
// modes only clear them; then rebuilds the shape and bounds.
void SetConeVolumeMode(ConeVolume* self, s32 flag)
{
    self->mode = flag;
    if (flag == 0) {
        self->flags = (self->flags & ~(u64)0x30000000000) | ((u64)0x8000 << 25);
    } else {
        self->flags = self->flags & ~(u64)0x30000000000;
    }
    RefreshConeVolumeShape(self);
    UpdateConeVolumeBounds(self);
}

// Stores the colour (a Quad16 in HSV) and rebuilds the shape.
void SetConeVolumeColor(ConeVolume* self, Quad16* src)
{
    *(Quad16*)self->color = *src;
    RefreshConeVolumeShape(self);
}

// Sets the second level and rebuilds the shape.
void SetConeVolumeSecondLevel(ConeVolume* self, f32 v)
{
    self->secondLevel = v;
    RefreshConeVolumeShape(self);
}

// Sets the third level and rebuilds the shape.
void SetConeVolumeThirdLevel(ConeVolume* self, f32 v)
{
    self->thirdLevel = v;
    RefreshConeVolumeShape(self);
}

// Sets the first angle and rebuilds the shape.
void SetConeVolumeFirstAngle(ConeVolume* self, f32 v)
{
    self->firstAngle = v;
    RefreshConeVolumeShape(self);
}

// Sets the second angle and rebuilds the shape.
void SetConeVolumeSecondAngle(ConeVolume* self, f32 v)
{
    self->secondAngle = v;
    RefreshConeVolumeShape(self);
}

// Sets the third angle and rebuilds the shape.
void SetConeVolumeThirdAngle(ConeVolume* self, f32 v)
{
    self->thirdAngle = v;
    RefreshConeVolumeShape(self);
}

// Stores the direction (q310) and the unit vector against it (q320, the up vector when it is too
// short), then rebuilds the shape and bounds.
void SetConeVolumeDirection(ConeVolume* self, Quad16* dir)
{
    self->q310 = *dir;
    u128 v = Vu0::Q(*dir);
    f32 len = Vu0::ToFloat(Vu0::Length(v));
    if (0.0001f < len) {
        Vec4 k;
        Vu0::Q(k) = Vu0::FromFloat(-1.0f / len);
        Vu0::Q(self->q320) = Vu0::MulX(v, Vu0::Q(k));
    } else {
        self->q320 = *(const Quad16*)&g_unitZVector;
    }
    RefreshConeVolumeShape(self);
    UpdateConeVolumeBounds(self);
}

// Sets the volume's value and rebuilds the shape when it changed.
void SetConeVolumeValue(ConeVolume* self, s32 v)
{
    if (v != self->value) {
        self->value = v;
        RefreshConeVolumeShape(self);
    }
}

// Copies the 8-byte range (minimum and maximum) in and rebuilds the shape and bounds.
void SetConeVolumeRange(ConeVolume* self, U64P* src)
{
    *(U64P*)&self->rangeMin = *src;
    RefreshConeVolumeShape(self);
    UpdateConeVolumeBounds(self);
}

// Sets the outer angle and recomputes the tangents, shape and bounds.
void SetConeVolumeOuterAngle(ConeVolume* self, f32 v)
{
    self->outerAngle = v;
    UpdateConeVolumeTangents(self);
    RefreshConeVolumeShape(self);
    UpdateConeVolumeBounds(self);
}

// Sets the inner angle and recomputes the tangents and shape.
void SetConeVolumeInnerAngle(ConeVolume* self, f32 v)
{
    self->innerAngle = v;
    UpdateConeVolumeTangents(self);
    RefreshConeVolumeShape(self);
}

void SetConeVolumeVector340(ConeVolume* self, Quad16* src)

{
    self->q340 = *src;
    RefreshConeVolumeShape(self);
    UpdateConeVolumeBounds(self);
}

// Recomputes the cone volume's constants from its outer and inner angles (limited to 175 and to
// the outer; the half-angle tangents, the inner-to-outer ratio and its square root).
void UpdateConeVolumeTangents(ConeVolume* self)
{
    f32 a = ClampHelper::Of(self->outerAngle, 0.0f, 175.0f);
    f32 b = ClampHelper::Of(self->innerAngle, 0.0f, a);
    f32 r = Tangent(a * 0.00872664712f);
    self->tangentY = r;
    self->tangentX = r;
    f32 q = Tangent(b * 0.00872664712f);
    self->innerRatioX = q / self->tangentX;
    self->innerRatioY = q / self->tangentY;
    self->innerRatioYEnd = self->innerRatioXEnd = 1.0f;
    self->innerRatioRoot = Fpu::Sqrt(self->innerRatioX);
    self->innerRatioRootEnd = 1.0f;
}

struct ValueListObject;
void QueryValueListMask(ValueListObject* self, f32 radius, u128* vec, s32* out);

// Updates the mask of which value leaves the cone volume touches: all of them in mode 0, those
// within rangeMax of the volume in mode 1, and in modes 2 and 3 those within the sphere that
// encloses the cone (centre half way along the axis).
void UpdateConeVolumeBounds(ConeVolume* self)
{
    if (self->value == 0) {
        return;
    }
    switch (self->mode) {
    case 0:
        self->mask = 0x0FFFFFFF;
        break;
    case 1:
        QueryValueListMask((ValueListObject*)self->world->valueListObject, self->rangeMax, (u128*)&self->v140, &self->mask);
        break;
    case 2:
    case 3: {
        Vec4 apex;
        Vec4 rim;
        Vec4 v;
        Vec4 center;
        Vu0::Q(apex) = Vu0::FromFloats(0.0f, 0.0f, self->rangeMax * 0.5f);
        f32 t = Tangent(self->outerAngle * 0.00872664712f);
        Vu0::Q(rim) = Vu0::FromFloats(t * self->rangeMax, 0.0f, self->rangeMax);
        Vu0::Q(v) = Vu0::Sub(Vu0::Q(rim), Vu0::Q(apex));
        f32 r = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(v)));
        Vu0::Q(v) = Vu0::MulX(Vu0::Q(self->axis), Vu0::Scalar(self->rangeMax * 0.5f));
        Vu0::Q(center) = Vu0::Add(Vu0::Q(self->v140), Vu0::Q(v));
        QueryValueListMask((ValueListObject*)self->world->valueListObject, r, (u128*)&center, &self->mask);
        break;
    }
    }
}

// Sets both the second and the third level to v.
void SetConeVolumeOuterLevels(ConeVolume* self, f32 v)
{
    SetConeVolumeSecondLevel(self, v);
    SetConeVolumeThirdLevel(self, v);
}

// Writes the second level into *out.
void GetConeVolumeSecondLevel(ConeVolume* self, f32* out)
{
    *out = self->secondLevel;
}

// Takes a colour as RGB (0..255), converts it to HSV and sets it as the cone volume's colour.
void SetConeVolumeColorRgb(ConeVolume* self, void* a1)
{
    Quad16 q;
    ConvertRgb255ToHsv255((ColorQuad*)a1, (f32*)&q);
    SetConeVolumeColor(self, &q);
}

// Writes the cone volume's colour, stored as HSV, into out as RGB (0..255).
void GetConeVolumeColorRgb(u8* self, f32* out)
{
    ConvertHsv255ToRgb255((ColorQuad*)&((ConeVolume*)self)->hsv, out);
}
