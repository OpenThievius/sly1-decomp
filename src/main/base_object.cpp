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
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/placed_object.h"
#include "functions/pooled_object.h"
#include "functions/pose_source.h"
#include "functions/script_machine.h"
#include "functions/value_pools.h"
#include "functions/world.h"
#include "functions/warp_menu.h"
#include "color_quad.h"

struct __attribute__((packed)) PairValuePayload { u64 bits; };

// The script function RunScriptEventHandler calls (the value of a script variable): the scope it was
// made in, its parameters, its body.
struct ScriptParam { s32 unused00; s32 name; ScriptParam* next; };

struct ScriptParams { s32 pad0; s32 selfName; ScriptParam* head; };

struct ScriptMethod { ScriptScope* scope; ScriptParams* params; s32 pad8; s32 padC; void* body; };

struct LinePoints { f32 fullAt; f32 zeroAt; };

extern u8 g_markStacks[];
extern const s32 g_scriptEventOffsets[];
extern s32 g_scriptEventPairs[];
extern u8 g_coneProgramMode0[];
extern u8 g_coneProgramMode1[];
extern u8 g_coneProgramMode23[];

// The script events this file raises or filters (the index of a handler in an object's scope).
#define SCRIPT_EVENT_START 0            // the object starts (StartObject)
#define SCRIPT_EVENT_UPDATE 1           // a frame's update, its time step the argument (dropped while eventTimer runs)
#define SCRIPT_EVENT_REGISTERED 4       // the object entered the world's lists
#define SCRIPT_EVENT_UNREGISTERED 5     // the object left them
#define SCRIPT_EVENT_TOUCH_START 6      // a touch began, the other object the argument
#define SCRIPT_EVENT_TOUCH_END 7        // a touch ended
#define SCRIPT_EVENT_FIRST_PLAIN 8      // from here on, a queued handler of the same event drops a new one
#define SCRIPT_EVENT_29 29              // never dropped

// The notifications SendObjectNotification passes on when an object enters or leaves the live tree.
#define OBJECT_NOTIFY_ATTACHED 1
#define OBJECT_NOTIFY_DETACHED 2

// A class descriptor's flag: the class is a placed object (class 0x02 and below), which keeps the
// start keys of its own and its children.
#define OBJECT_CLASS_FLAG_PLACED 0x1

// Two bits of the placed object's flags word that a cone volume's mode sets (meaning unknown).
#define OBJECT_BITS_40_41_MASK ((u64)3 << 40)
#define OBJECT_BITS_40_41_ONE ((u64)0x8000 << 25)   // 1 << 40, spelled as retail builds it

// The cone volume's shapes and modes (RefreshConeVolumeShape).
#define CONE_SHAPE_THIRD_ONLY 0         // only the third falloff line has a level
#define CONE_SHAPE_SECOND 1             // the second angle and level are non-zero
#define CONE_SHAPE_FIRST 2              // the first angle and level (the colour's value) are non-zero
#define CONE_MODE_DIRECTIONAL 0         // [inference] a directional light
#define CONE_MODE_POINT 1               // [inference] a point light
#define CONE_MODE_SPOT_SQUARE 2         // [inference] a spot light, square falloff across it
#define CONE_MODE_SPOT_ROUND 3          // [inference] a spot light, round falloff across it
#define CONE_EPSILON 0.0001f            // below this an angle, level or length counts as zero
#define CONE_NEAR_DISTANCE 50.0f        // the spot cone's near plane
#define CONE_ALL_LEAVES_MASK 0x0FFFFFFF // every value leaf (mode 0 reaches all of them)
#define HALF_DEGREES_TO_RADIANS 0.0087266471f   // pi / 360: halves an angle in degrees and turns it into radians
#define LEVEL_255_TO_UNIT 0.003921569f  // 1 / 255

// Declared void on purpose, although the definition (object_properties.cpp) returns self. The
// original returned a ScriptValue by value: retail's callers here construct the argument
// (InitScriptValue), pass a temporary as the hidden first argument and destroy both after the call
// (DestroyScriptValue with in-charge 2), as GCC 2.95 does for a class returned in memory. GCC calls
// such a function with no value register, a `call` insn, and the callee hands the address back
// in v0. Declared ScriptValue* here, the call becomes a `call_value` setting v0, whose dependences
// change the second scheduling pass's order: SetExtraObjectPropertyVectorB and SetExtraObjectPropertyVectorA then swap
// `move a1,v0` and `move a0,sp` before SetScriptValueVectorB (cc1plus -dS -dR dumps, 2026-11-21). The
// callers in script_machine.cpp compile the same either way. The project calls the value's class
// through free functions (include/script_value.h), so the no-value call is spelled void.
void SetExtraObjectProperty(ScriptValue* self, BaseObject* p, s32 key, ScriptValue* value);
ScriptValue* BuildScriptListFromPairs(ScriptValue* self, s32 n, s32* keys, sptr* vals);
extern "C" f32 Cosine(f32 x);
extern "C" f32 Tangent(f32 x);

// Runs the class's methods 1 and 2 in turn.
void InitObject(BaseObject* self)
{
    self->desc->applyClassDefaults(self);
    self->desc->addToParent(self);
}

// Runs script event 0 (the start event) on the object.
void StartObject(BaseObject* self)
{
    TriggerScriptEvent(self, SCRIPT_EVENT_START, 0, 0);
}

// Appends the object to its parent's child list (the world's list when it has no parent) unless
// it is already there, and calls the class's method 4 on it when it is attached.
void AddObjectToParentList(BaseObject* self)
{
    ObjectList* list;
    if (self->parent == 0) {
        list = &self->world->rootObjects;
    } else {
        list = &((PlacedObject*)self->parent)->children;
    }
    if (IsInList(list, self) != 0) {
        return;
    }
    AppendToList(list, self);
    if (IsObjectAttached(self) != 0) {
        self->desc->attach(self);
    }
}

// Calls the class's method 6 and then sends notification 1.
void AttachObject(BaseObject* self)
{
    self->desc->registerInWorld(self);
    self->desc->sendNotification(self, OBJECT_NOTIFY_ATTACHED, self);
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
    ObjectList* list;
    if (self->parent == 0) {
        list = &self->world->rootObjects;
    } else {
        list = &((PlacedObject*)self->parent)->children;
    }
    if (IsInList(list, self) != 0) {
        if (IsObjectAttached(self) != 0) {
            RemoveFromList(list, self);
            self->desc->detach(self);
            return;
        }
        RemoveFromList(list, self);
    }
}

// Puts the object's id on the key list of its owner: the object itself when its class has flag 1,
// else its parent; nothing if there is none.
void AddObjectKeyToOwner(BaseObject* self)
{
    PlacedObject* target;
    if (self->desc->flags & OBJECT_CLASS_FLAG_PLACED) {
        target = (PlacedObject*)self;
    } else {
        target = (PlacedObject*)self->parent;
    }
    if (target != 0) {
        StartKeyNode* keyNode = (StartKeyNode*)AllocateFrontMemory(sizeof(StartKeyNode));
        keyNode->key = self->id;
        keyNode->next = target->keys;
        target->keys = keyNode;
    }
}

// Adds the object's key to its owner only when the current entry's level value lies in the range.
void AddObjectKeyIfLevelInRange(BaseObject* self, void* levelRange)
{
    if (IsInsideRange((ValueRange*)levelRange, g_currentLevel->assistLevel)) {
        AddObjectKeyToOwner(self);
    }
}

// Calls the class's method 7 and then sends notification 2.
void DetachObject(BaseObject* self)
{
    self->desc->unregisterFromWorld(self);
    self->desc->sendNotification(self, OBJECT_NOTIFY_DETACHED, self);
}

// Does nothing: the base class has nothing to unregister.
void UnregisterObject(BaseObject* self)
{
    (void)self;
}

// When the object is attached, calls the class's postLoad (slot 15, if any) and start (slot 16),
// then removeFromParent (slot 3).
void ResolveAndStartObject(BaseObject* self)
{
    if (IsObjectAttached(self)) {
        void (*f)(BaseObject*) = self->desc->postLoad;
        if (f) {
            f(self);
        }
        self->desc->start(self);
        self->desc->removeFromParent(self);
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
    self->desc->removeFromParent(self);
    self->parent = parent;
    self->desc->addToParent(self);
}

// Whether the object and every parent above it is in its parent's list (the world's list at the
// top), i.e. it is part of the live tree.
s32 IsObjectAttached(BaseObject* self)
{
    BaseObject* node = self;
    while (node != 0) {
        BaseObject* next = node->parent;
        void* list;
        if (next != 0) {
            list = &((PlacedObject*)next)->children;
        } else {
            // The world's root list (World::rootObjects, 0x48), reached through the same local
            // the world pointer was loaded into: &node->world->rootObjects (as is, through a
            // World* local, or with the branches swapped) loads the world into another register.
            list = node->world;
            list = (u8*)list + 0x48;
        }
        if (IsInList((ObjectList*)list, node) == 0) {
            return 0;
        }
        node = next;
    }
    return 1;
}

// Writes IsObjectAttached into *out (the script-facing form).
void GetObjectAttached(BaseObject* self, s32* attached)
{
    *attached = IsObjectAttached(self);
}

LINKER_REMNANT(func_00183050);

// Creates a new object of the same class and id under parent in world and has it copy this one's
// data (method 8).
BaseObject* CreateObjectCopy(BaseObject* self, World* world, BaseObject* parent)
{
    BaseObject* copy = (BaseObject*)CreateTypedRecord(self->desc->id, world, parent, self->id, -1);
    copy->desc->cloneFrom(copy, self);
    return copy;
}

// Has the object copy the data of src through its class's method 9.
void CloneObject(BaseObject* self, BaseObject* src)
{
    self->desc->copyFrom(self, src);
}

// Copies another object's data into this one: its keyed list and script scope are duplicated (and
// registered with the mark stacks), the bytes after the base object header are copied, the id is
// taken over (moving the object to the id's hash slot) and so is the alias.
void CopyObjectData(BaseObject* self, BaseObject* src)
{
    if (src->keyedList != 0) {
        KeyedScriptValueList* keyedCopy = NewKeyedList();
        CopyKeyedList((KeyedScriptValueList*)src->keyedList, keyedCopy);
        self->keyedList = keyedCopy;
        AddMarkRootList((MarkStacks*)g_markStacks, keyedCopy);
    }
    const BaseObjectDescriptor* desc = src->desc;
    World* world = self->world;
    CopyMemory((u8*)self + sizeof(BaseObject), (u8*)src + sizeof(BaseObject), desc->size - sizeof(BaseObject));
    u8* slot = GetHashedSlot((u8*)world, self->id);
    RemoveFromList((ObjectList*)slot, self);
    slot = GetHashedSlot((u8*)world, src->id);
    AppendToList((ObjectList*)slot, self);
    self->id = src->id;
    if (src->scriptScope != 0) {
        u8* stacks = g_markStacks;
        MarkPoolLiveEnds((MarkStacks*)stacks);
        ScriptScope* scopeCopy = NewScriptScope();
        CopyScriptScope((ScriptScope*)src->scriptScope, scopeCopy);
        self->scriptScope = scopeCopy;
        AddUniqueMarkRoot((MarkStacks*)stacks, (MarkEntry*)scopeCopy);
    }
    self->alias = src->alias;
}

// Adds a callback (function and context) at the head of the list, taking its node from the world.
void AddCallbackNode(World* world, ObjectCallback** head, void* fn, void* ctx)
{
    ObjectCallback* node = (ObjectCallback*)TakeCallRecord(world);
    node->fn = (void (*)(void*, s32, void*))fn;
    node->ctx = ctx;
    node->next = *head;
    *head = node;
}

// Removes the first callback of the list with this function and context, if any.
void RemoveCallbackNode(World* world, ObjectCallback** link, void* fn, void* ctx)
{
    // Walk the links until one points at a matching node, then unlink and release that node.
    // The loop is spelled with gotos: retail's code enters at the test and reloads *link to
    // advance; while, for(;;)-with-break and for(;;)-with-continue forms each copy the exit test
    // ahead of the loop (88 bytes retail, 96 to 104 ours).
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
    ReleaseCallRecords(world, (EffectEndHook*)node);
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
    AddCallbackNode(self->world, &self->callbacks, (void*)src->desc->handleNotification, src);
}

// Removes the listener AddObjectListener registered for src.
void RemoveObjectListener(BaseObject* self, BaseObject* src)
{
    RemoveCallbackNode(self->world, &self->callbacks, (void*)src->desc->handleNotification, src);
}

// Sends a notification kind to the object: first its own handler (method 0xD), then every
// callback registered on it with the kind and argument.
void SendObjectNotification(BaseObject* self, s32 kind, void* payload)
{
    if (self->desc->handleNotification != 0) {
        self->desc->handleNotification(self, kind, payload);
    }
    // Read the next link before the call: a callback may remove itself.
    ObjectCallback* node = self->callbacks;
    while (node != 0) {
        void* ctx = node->ctx;
        void (*fn)(void*, s32, void*) = node->fn;
        node = node->next;
        fn(ctx, kind, payload);
    }
}

// Reads the object's property records from the stream.
void LoadObjectProperties(BaseObject* self, void* stream)
{
    ReadPropertyRecords(self, stream);
}

// Whether id is the object's id or its alias id; -1 never matches.
s32 MatchesObjectId(BaseObject* self, s32 id)
{
    if (id == -1) {
        return 0;
    }
    if (self->id == id || (self->alias != 0 && self->alias->id == id)) {
        return 1;
    }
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
s32 GetEffectiveObjectId(BaseObject* self)
{
    if (self->alias) return self->alias->id;
    return self->id;
}

// Writes the object's alias id (or -1) into *out.
void GetObjectAliasId(BaseObject* self, s32* aliasId)
{
    *aliasId = GetAliasId(self);
}

// Runs the script handler stored under key in the object's script scope (nothing if there is
// none): makes a new scope under the handler's own, defines the handler's self name as this
// object and its parameters from list, and evaluates its body. Queued by TriggerScriptEvent.
// The list arrives as QueuedCall's third word (thirdArg, a 32-bit word on the PS2, where RunQueuedCalls
// passes it on unchanged): TriggerScriptEvent queues the call with the list's address in that word
// (or 0), so the word is a pointer here. AppendQueuedCall takes its words as s32 because the other
// queued calls (all but this one) pass plain integers; on a 64-bit build the word is a hazard.
void RunScriptEventHandler(BaseObject* self, s32 key, ScriptValueNode* list)
{
    ScriptValue handler;
    ScriptValue selfValue;
    ScriptValue result;
    ScriptValue scratch;
    InitScriptValue(&handler);
    InitScriptValue(&selfValue);
    InitScriptValue(&result);
    MarkPoolLiveEnds((MarkStacks*)g_markStacks);
    if (LookupScriptVariable((ScriptScope*)self->scriptScope, key, 1, &handler) == 0) {
        DestroyScriptValue(&result, 2);
        DestroyScriptValue(&selfValue, 2);
        DestroyScriptValue(&handler, 2);
        return;
    }
    // A fresh scope under the one the handler was made in, with the handler's self name bound to
    // this object and each parameter to the next value of the list.
    ScriptMethod* method = (ScriptMethod*)handler.p;
    ScriptScope* scope = NewScriptScope();
    SetScriptScopeParent(scope, method->scope);
    SetScriptValuePointerB(&selfValue, self);
    DefineScriptVariable(&scratch, scope, method->params->selfName, &selfValue);
    AssignScriptValue(&result, &scratch);
    DestroyScriptValue(&scratch, 2);
    if (list != 0) {
        ScriptValueNode* arg = list;
        ScriptParam* param = method->params->head;
        do {
            DefineScriptVariable(&scratch, scope, param->name, arg);
            AssignScriptValue(&result, &scratch);
            DestroyScriptValue(&scratch, 2);
            arg = arg->next;
            param = param->next;
        } while (arg != 0);
    }
    EvalScriptBody(&scratch, (ScriptValueNode*)method->body, scope);
    AssignScriptValue(&result, &scratch);
    DestroyScriptValue(&scratch, 2);
    DestroyScriptValue(&result, 2);
    DestroyScriptValue(&selfValue, 2);
    DestroyScriptValue(&handler, 2);
}

// The record a queued script handler carries at +0x0C: the value its event was raised with.
struct ScriptEventArg { s32 pad0; s32 value; };

// Whether TriggerScriptEvent should drop an event: a timer still running (1), a handler for the
// same event already queued (6 and 7 only with the same value), or, for 4 and 5, the opposite
// event's queued handler, which is taken out of the world's list and released.
s32 SuppressScriptEvent(BaseObject* self, s32 key, s32 flag, void* args)
{
    s32** argList = (s32**)args;
    s32 oppositeEvent = -1;
    switch (key) {
    // The update runs only once eventTimer has counted down past the update's time step.
    case SCRIPT_EVENT_UPDATE: {
        f32 timer = ((PlacedObject*)self)->eventTimer;
        if (timer <= 0.0f) return 0;
        f32 remaining = timer - *(f32*)argList[0];
        s32 running = 1;
        ((PlacedObject*)self)->eventTimer = remaining;
        if (!(0.0f < remaining)) running = 0;
        return running;
    }
    case SCRIPT_EVENT_REGISTERED:
        oppositeEvent = SCRIPT_EVENT_UNREGISTERED;
        break;
    case SCRIPT_EVENT_UNREGISTERED:
        oppositeEvent = SCRIPT_EVENT_REGISTERED;
        break;
    case SCRIPT_EVENT_TOUCH_START:
    case SCRIPT_EVENT_TOUCH_END:
        break;
    case SCRIPT_EVENT_START:
    case SCRIPT_EVENT_29:
    default:
        return 0;
    }
    // Look through the world's queued calls for this object's handlers.
    QueuedCall* prev = 0;
    for (QueuedCall* call = self->world->queuedCallHead; call != 0; call = call->next) {
        if ((void*)call->fn == (void*)RunScriptEventHandler && (BaseObject*)call->arg == self) {
            if (call->secondArg == key) {
                if (key >= SCRIPT_EVENT_FIRST_PLAIN) return 1;
                else if (key >= SCRIPT_EVENT_TOUCH_START) { s32* value = argList[0]; return ((ScriptEventArg*)call->eventArg)->value == *value; }
                else return 1;
                // Not reached. Retail's code keeps the loop notes of the compiled-out macro
                // (docs/toolchain/cse.md, "A reload after an if whose body returns").
                ASSERT(0);
            }
            // The opposite event is still queued: the two cancel, so unlink it and release it.
            if (call->secondArg == oppositeEvent) {
                if (prev != 0) {
                    prev->next = call->next;
                    if (call->next == 0) self->world->queuedCallTail = prev;
                } else if (call->next != 0) {
                    self->world->queuedCallHead = call->next;
                } else {
                    World* world = self->world;
                    world->queuedCallTail = 0;
                    world->queuedCallHead = 0;
                }
                call->next = 0;
                ReleaseCallRecords(self->world, (EffectEndHook*)call);
                return 1;
            }
        }
        prev = call;
    }
    return 0;
}

// Sends a script event to the object: when its scope has a handler under event (and
// SuppressScriptEvent allows), packs the flag arguments from args into a script list and queues
// RunScriptEventHandler on the world to run it later. Does nothing when there is no handler.
void TriggerScriptEvent(BaseObject* self, s32 event, s32 flag, void* args)
{
    ScriptValue handler;
    ScriptValue list;
    s32 listWord;

    InitScriptValue(&handler);
    if (self->scriptScope == 0 || LookupScriptVariable((ScriptScope*)self->scriptScope, event, 1, &handler) == 0) {
        DestroyScriptValue(&handler, 2);
        return;
    }
    MarkPoolLiveEnds((MarkStacks*)g_markStacks);
    if (SuppressScriptEvent(self, event, flag, args) == 0) {
        if (flag != 0) {
            BuildScriptListFromPairs(&list, flag, (s32*)g_scriptEventPairs + g_scriptEventOffsets[event], (sptr*)args);
            AssignScriptValue(&handler, &list);
            DestroyScriptValue(&list, 2);
            listWord = (s32)handler.p;
        } else {
            listWord = 0;
        }
        AppendQueuedCall(self->world, (void*)(void (*)(void*, s32, void*))RunScriptEventHandler, self, event, listWord);
    }
    DestroyScriptValue(&handler, 2);
}

// Sets the object's extra property key to a bool value.
void SetExtraObjectPropertyBool(BaseObject* self, s32 key, s32 flag)
{
    ScriptValue value;
    ScriptValue result;
    InitScriptValue(&value);
    SetScriptValueBool(&value, flag);
    SetExtraObjectProperty(&result, self, key, &value);
    DestroyScriptValue(&result, 2);
    DestroyScriptValue(&value, 2);
}

// Sets the object's extra property key to an int value.
void SetExtraObjectPropertyInt(BaseObject* self, s32 key, s32 n)
{
    ScriptValue value;
    ScriptValue result;
    InitScriptValue(&value);
    SetScriptValueInt(&value, n);
    SetExtraObjectProperty(&result, self, key, &value);
    DestroyScriptValue(&result, 2);
    DestroyScriptValue(&value, 2);
}

// Sets the object's extra property key to a float value.
void SetExtraObjectPropertyFloat(BaseObject* self, s32 key, f32 number)
{
    ScriptValue value;
    ScriptValue result;
    InitScriptValue(&value);
    SetScriptValueFloat(&value, number);
    SetExtraObjectProperty(&result, self, key, &value);
    DestroyScriptValue(&result, 2);
    DestroyScriptValue(&value, 2);
}

// Sets the object's extra property key to a vector B value (a pooled copy of the 16 bytes at src).
void SetExtraObjectPropertyVectorB(BaseObject* self, s32 key, void* src)
{
    ScriptValue value;
    ScriptValue result;
    InitScriptValue(&value);
    f32* payload = (f32*)AcquireVectorBPayload();
    *(Quad16*)payload = *(Quad16*)src;
    SetScriptValueVectorB(&value, payload);
    SetExtraObjectProperty(&result, self, key, &value);
    DestroyScriptValue(&result, 2);
    DestroyScriptValue(&value, 2);
}

// Sets the object's extra property key to a pair value (a pooled copy of the 8 bytes at src),
// dropping the old value.
void SetExtraObjectPropertyPair(BaseObject* self, s32 key, void* src)
{
    ScriptValue value;
    ScriptValue result;
    void* payload;
    InitScriptValue(&value);
    payload = AcquirePairPayload();
    *(PairValuePayload*)payload = *(PairValuePayload*)src;
    SetScriptValuePair(&value, (f32*)payload);
    SetExtraObjectProperty(&result, self, key, &value);
    DestroyScriptValue(&result, 2);
    DestroyScriptValue(&value, 2);
}

// Sets the object's extra property key to a word, stored as an int value.
void SetExtraObjectPropertyWord(BaseObject* self, s32 key, s32 n)
{
    ScriptValue value;
    ScriptValue result;
    InitScriptValue(&value);
    SetScriptValueInt(&value, n);
    SetExtraObjectProperty(&result, self, key, &value);
    DestroyScriptValue(&result, 2);
    DestroyScriptValue(&value, 2);
}

// Sets the object's extra property key to a vector A value (a pooled copy of the 16 bytes at src).
void SetExtraObjectPropertyVectorA(BaseObject* self, s32 key, void* src)
{
    ScriptValue value;
    ScriptValue result;
    f32* payload;
    InitScriptValue(&value);
    payload = (f32*)AcquireVectorAPayload();
    *(Quad16*)payload = *(Quad16*)src;
    SetScriptValueVectorA(&value, payload);
    SetExtraObjectProperty(&result, self, key, &value);
    DestroyScriptValue(&result, 2);
    DestroyScriptValue(&value, 2);
}

// Sets the cone volume's defaults (mode 0, axis and side vectors, range 200 to 2000, angles 180,
// 240, 180 and outer 60) and works out its tangents, then initialises the placed object.
void InitConeVolume(ConeVolume* self)
{
    self->flags = (self->flags & ~OBJECT_BITS_40_41_MASK) | OBJECT_BITS_40_41_ONE;
    self->mode = 0;
    self->direction = *(const Quad16*)&g_unitZVector;
    self->upVector = *(const Quad16*)&g_unitYVector;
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
    fn = self->desc->recomputeFrame;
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

// Fits y = intercept + slope * x through the points (x0, y0) and (x1, y1); when x0 and x1 are nearly equal it
// gives a constant (slope = 0, intercept = y0).
void FitLineThroughPoints(f32 x0, f32 y0, f32 x1, f32 y1, f32* intercept, f32* slope)
{
    if (AreFloatsNearlyEqual(x0, x1, CONE_EPSILON)) {
        *slope = 0.0f;
        *intercept = y0;
    } else {
        f32 fitSlope = (y1 - y0) / (x1 - x0);
        *slope = fitSlope;
        *intercept = y0 - fitSlope * x0;
    }
}

// Fits y = *offset + *scale / x through the two points (x0, y0) and (x1, y1); when the points
// coincide or an x is nearly 0 it gives a constant (scale 0, offset = y0).
void FitReciprocalThroughPoints(f32* offset, f32* scale, f32 x0, f32 y0, f32 x1, f32 y1)
{
    const f32 eps = CONE_EPSILON;
    if (AreFloatsNearlyEqual(x0, x1, eps) || __builtin_fabsf(x0) < eps || __builtin_fabsf(x1) < eps) {
        *scale = 0.0f;
        *offset = y0;
        return;
    }
    f32 fitScale = (x0 * x1) * (y1 - y0) / (x0 - x1);
    *scale = fitScale;
    *offset = y0 - fitScale / x0;
}

// Fits the line through (fullAt, 1) and (zeroAt, 0): a ramp that is 1 at the first point and 0 at the
// second.
void FitUnitRampBetweenPair(LinePoints* self, f32* intercept, f32* slope)
{
    FitLineThroughPoints(self->fullAt, 1.0f, self->zeroAt, 0.0f, intercept, slope);
}

// Fits the line used for a cone's falloff through two samples: each angle (in degrees) is halved,
// turned into radians and then into cos + cos^3, each level is scaled from 0..255 to 0..1, and the
// two points go to FitLineThroughPoints.
void FitLineThroughAngleSamples(f32 angle0, f32 level0, f32 angle1, f32 level1, f32* intercept, f32* slope)
{
    f32 sample0 = Cosine(angle0 * HALF_DEGREES_TO_RADIANS);
    sample0 = sample0 + sample0 * sample0 * sample0;
    f32 sample1 = Cosine(angle1 * HALF_DEGREES_TO_RADIANS);
    sample1 = sample1 + sample1 * sample1 * sample1;
    FitLineThroughPoints(sample0, level0 * LEVEL_255_TO_UNIT, sample1, level1 * LEVEL_255_TO_UNIT, intercept, slope);
}

// Records the current frame as the last lighting change when the volume's value is 0.
void NoteConeVolumeLightingChange(ConeVolume* self)
{
    if (self->value == 0) {
        g_lightingChangeFrame = g_frameCount;
    }
}

// Rebuilds the cone volume's vertex-unit packet after a change: picks its shape (0, 1 or 2 by
// which angles and levels are non-zero), writes its colour, the lines fitted through its angle
// and level samples, the mode's direction or range data and starts the mode's VU program.
void RefreshConeVolumeShape(ConeVolume* self)
{
    PacketWriter writer;
    InitPacketWriter(&writer);
    NoteConeVolumeLightingChange(self);
    if (CONE_EPSILON < self->firstAngle && CONE_EPSILON < self->hsv.z) {
        self->shape = CONE_SHAPE_FIRST;
    } else if (CONE_EPSILON < self->secondAngle && CONE_EPSILON < self->secondLevel) {
        self->shape = CONE_SHAPE_SECOND;
    } else {
        self->shape = CONE_SHAPE_THIRD_ONLY;
    }
    // The colour at full value, and the three falloff lines through the angle and level samples.
    UsePacketBufferMemory(&writer, 0x20, self->packet);
    Vec4 color;
    if (CONE_EPSILON < self->hsv.z) {
        ConvertHsv255ToRgb255((ColorQuad*)&self->hsv, (f32*)&color);
        Vu0::Q(color) = Vu0::MulX(Vu0::Q(color), Vu0::Scalar(1.0f / self->hsv.z));
    } else {
        Vu0::Q(color) = Vu0::Zero();
    }
    CopyWordsToWriter(&writer, 0xC, 1, (u32*)&color, 0x16);
    f32 fit[2][4];
    FitLineThroughAngleSamples(self->firstAngle, 0.0f, 0.0f, self->hsv.z, &fit[1][2], &fit[0][2]);
    FitLineThroughAngleSamples(self->secondAngle, 0.0f, 0.0f, self->secondLevel, &fit[1][1], &fit[0][1]);
    FitLineThroughAngleSamples(360.0f - self->thirdAngle, 0.0f, 360.0f, self->thirdLevel, &fit[1][0], &fit[0][0]);
    CopyWordsToWriter(&writer, 0xC, 2, (u32*)fit, 0x17);
    switch (self->mode) {
    // Mode 0 [inference: a directional light]: its direction.
    case CONE_MODE_DIRECTIONAL: {
        Vec4 dir;
        TransformDirectionBetweenFrames(self, 0, (Vec4*)&self->direction, &dir);
        CopyWordsToWriter(&writer, 8, 1, (u32*)&dir, 0x19);
        WriteVifMscal(&writer, g_coneProgramMode0);
        break;
    }
    // Mode 1 [inference: a point light]: falloff over its range, and its position.
    case CONE_MODE_POINT: {
        f32 reciprocal[4];
        FitReciprocalThroughPoints(&reciprocal[0], &reciprocal[1], self->rangeMin, 1.0f, self->rangeMax, 0.0f);
        CopyWordsToWriter(&writer, 4, 1, (u32*)reciprocal, 0x19);
        CopyWordsToWriter(&writer, 8, 1, (u32*)&self->worldPos, 0x1A);
        WriteVifMscal(&writer, g_coneProgramMode1);
        break;
    }
    // Modes 2 and 3 [inference: spot lights]: the cone's frame, side, near and far planes, its
    // projection, and the falloff ramps across the cone (square in 2, round in 3) and along it.
    case CONE_MODE_SPOT_SQUARE:
    case CONE_MODE_SPOT_ROUND: {
        Vec4 dir;
        Vec4 up;
        TransformDirectionBetweenFrames(self, 0, (Vec4*)&self->direction, &dir);
        Vu0::Q(dir) = Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(-1.0f));
        TransformDirectionBetweenFrames(self, 0, (Vec4*)&self->upVector, &up);
        BuildBasisFromXAndZHint(&dir, &up, &self->basis);
        BuildFrustumSideNormals(&self->basis, self->planes, self->tangentX, self->tangentY);
        Vec4& far = self->planes[4];
        Vec4& near = self->planes[5];
        for (s32 i = 0; i < 4; i++) {
            self->planes[i].w = -Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(self->worldPos), Vu0::Vec::Of(self->planes[i])));
        }
        Vu0::Q(self->planes[4]) = Vu0::Q(self->basis.r[0]);
        far.w = -self->rangeMax - Vu0::ToFloatMoved(Vu0::Dot(Vu0::Vec::Of(self->worldPos), Vu0::Vec::Of(self->planes[4])));
        f32 proj[4][4];
        f32 view[4][4];
        f32 ramp[2][4];
        f32 one = 1.0f;
        f32 zero = 0.0f;
        u128 neg = Vu0::ScalarInGpr(-1.0f);
        Vu0::Q(self->planes[5]) = Vu0::MulX(Vu0::Q(self->basis.r[0]), neg);
        near.w = CONE_NEAR_DISTANCE - Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(self->worldPos), Vu0::Vec::Of(self->planes[5])));
        BuildProjectionMatrix((Mat4*)proj, one / self->tangentX, one / self->tangentY, zero, zero, CONE_NEAR_DISTANCE, self->rangeMax);
        BuildViewProjectionMatrix((f32*)&self->worldPos, (f32*)&self->basis, proj, (Quad16*)view);
        Vu0::Q(dir) = Vu0::MulX(Vu0::Q(dir), Vu0::ScalarInGpr(-1.0f));
        if (self->mode == CONE_MODE_SPOT_SQUARE) {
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
        CopyWordsToWriter(&writer, 0xC, 2, (u32*)ramp, 0x19);
        CopyWordsToWriter(&writer, 8, 1, (u32*)&dir, 0x1B);
        CopyWordsToWriter(&writer, 0xC, 4, (u32*)view, 0x1C);
        WriteVifMscal(&writer, g_coneProgramMode23);
        break;
    }
    }
    WriteVifFlushE(&writer);
    DetachPacketBuffer(&writer, &self->packetSize, 0);
}

// Sets the cone volume's mode; mode 0 sets flag 0x8000<<25 and clears the two bits at 40, other
// modes only clear them; then rebuilds the shape and bounds.
void SetConeVolumeMode(ConeVolume* self, s32 flag)
{
    self->mode = flag;
    if (flag == 0) {
        self->flags = (self->flags & ~OBJECT_BITS_40_41_MASK) | OBJECT_BITS_40_41_ONE;
    } else {
        self->flags = self->flags & ~OBJECT_BITS_40_41_MASK;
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
void SetConeVolumeSecondLevel(ConeVolume* self, f32 level)
{
    self->secondLevel = level;
    RefreshConeVolumeShape(self);
}

// Sets the third level and rebuilds the shape.
void SetConeVolumeThirdLevel(ConeVolume* self, f32 level)
{
    self->thirdLevel = level;
    RefreshConeVolumeShape(self);
}

// Sets the first angle and rebuilds the shape.
void SetConeVolumeFirstAngle(ConeVolume* self, f32 angle)
{
    self->firstAngle = angle;
    RefreshConeVolumeShape(self);
}

// Sets the second angle and rebuilds the shape.
void SetConeVolumeSecondAngle(ConeVolume* self, f32 angle)
{
    self->secondAngle = angle;
    RefreshConeVolumeShape(self);
}

// Sets the third angle and rebuilds the shape.
void SetConeVolumeThirdAngle(ConeVolume* self, f32 angle)
{
    self->thirdAngle = angle;
    RefreshConeVolumeShape(self);
}

// Stores the direction (q310) and the unit vector against it (q320, the up vector when it is too
// short), then rebuilds the shape and bounds.
void SetConeVolumeDirection(ConeVolume* self, Quad16* dir)
{
    self->givenDirection = *dir;
    u128 dirQ = Vu0::Q(*dir);
    f32 len = Vu0::ToFloat(Vu0::Length(dirQ));
    if (CONE_EPSILON < len) {
        Vec4 invNegLen;
        Vu0::Q(invNegLen) = Vu0::FromFloat(-1.0f / len);
        Vu0::Q(self->direction) = Vu0::MulX(dirQ, Vu0::Q(invNegLen));
    } else {
        self->direction = *(const Quad16*)&g_unitZVector;
    }
    RefreshConeVolumeShape(self);
    UpdateConeVolumeBounds(self);
}

// Sets the volume's value and rebuilds the shape when it changed.
void SetConeVolumeValue(ConeVolume* self, s32 value)
{
    if (value != self->value) {
        self->value = value;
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
void SetConeVolumeOuterAngle(ConeVolume* self, f32 angle)
{
    self->outerAngle = angle;
    UpdateConeVolumeTangents(self);
    RefreshConeVolumeShape(self);
    UpdateConeVolumeBounds(self);
}

// Sets the inner angle and recomputes the tangents and shape.
void SetConeVolumeInnerAngle(ConeVolume* self, f32 angle)
{
    self->innerAngle = angle;
    UpdateConeVolumeTangents(self);
    RefreshConeVolumeShape(self);
}

// Stores the up vector (the spot's roll) and rebuilds the shape and bounds.
void SetConeVolumeVector340(ConeVolume* self, Quad16* src)

{
    self->upVector = *src;
    RefreshConeVolumeShape(self);
    UpdateConeVolumeBounds(self);
}

// Recomputes the cone volume's constants from its outer and inner angles (limited to 175 and to
// the outer; the half-angle tangents, the inner-to-outer ratio and its square root).
void UpdateConeVolumeTangents(ConeVolume* self)
{
    f32 outer = ClampHelper::Of(self->outerAngle, 0.0f, 175.0f);
    f32 inner = ClampHelper::Of(self->innerAngle, 0.0f, outer);
    f32 outerTangent = Tangent(outer * HALF_DEGREES_TO_RADIANS);
    self->tangentY = outerTangent;
    self->tangentX = outerTangent;
    f32 innerTangent = Tangent(inner * HALF_DEGREES_TO_RADIANS);
    self->innerRatioX = innerTangent / self->tangentX;
    self->innerRatioY = innerTangent / self->tangentY;
    self->innerRatioYEnd = self->innerRatioXEnd = 1.0f;
    self->innerRatioRoot = Fpu::Sqrt(self->innerRatioX);
    self->innerRatioRootEnd = 1.0f;
}

// Updates the mask of which value leaves the cone volume touches: all of them in mode 0, those
// within rangeMax of the volume in mode 1, and in modes 2 and 3 those within the sphere that
// encloses the cone (centre half way along the axis).
void UpdateConeVolumeBounds(ConeVolume* self)
{
    if (self->value == 0) {
        return;
    }
    switch (self->mode) {
    case CONE_MODE_DIRECTIONAL:
        self->mask = CONE_ALL_LEAVES_MASK;
        break;
    case CONE_MODE_POINT:
        QueryValueListMask((ValueListObject*)self->world->valueListObject, self->rangeMax, (u128*)&self->worldPos, &self->mask);
        break;
    case CONE_MODE_SPOT_SQUARE:
    case CONE_MODE_SPOT_ROUND: {
        Vec4 apex;
        Vec4 rim;
        Vec4 offset;
        Vec4 center;
        Vu0::Q(apex) = Vu0::FromFloats(0.0f, 0.0f, self->rangeMax * 0.5f);
        f32 tangent = Tangent(self->outerAngle * HALF_DEGREES_TO_RADIANS);
        Vu0::Q(rim) = Vu0::FromFloats(tangent * self->rangeMax, 0.0f, self->rangeMax);
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(rim), Vu0::Q(apex));
        f32 radius = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(offset)));
        Vu0::Q(offset) = Vu0::MulX(Vu0::Q(self->axis), Vu0::Scalar(self->rangeMax * 0.5f));
        Vu0::Q(center) = Vu0::Add(Vu0::Q(self->worldPos), Vu0::Q(offset));
        QueryValueListMask((ValueListObject*)self->world->valueListObject, radius, (u128*)&center, &self->mask);
        break;
    }
    }
}

// Sets both the second and the third level to level.
void SetConeVolumeOuterLevels(ConeVolume* self, f32 level)
{
    SetConeVolumeSecondLevel(self, level);
    SetConeVolumeThirdLevel(self, level);
}

// Writes the second level into *out.
void GetConeVolumeSecondLevel(ConeVolume* self, f32* level)
{
    *level = self->secondLevel;
}

// Takes a colour as RGB (0..255), converts it to HSV and sets it as the cone volume's colour.
void SetConeVolumeColorRgb(ConeVolume* self, void* rgb)
{
    Quad16 hsv;
    ConvertRgb255ToHsv255((ColorQuad*)rgb, (f32*)&hsv);
    SetConeVolumeColor(self, &hsv);
}

// Writes the cone volume's colour, stored as HSV, into out as RGB (0..255).
void GetConeVolumeColorRgb(u8* self, f32* rgb)
{
    ConvertHsv255ToRgb255((ColorQuad*)&((ConeVolume*)self)->hsv, rgb);
}
