// SPDX-License-Identifier: CC0-1.0
// The methods of BaseObject, the root of every object class, with its callbacks, properties and script
// events.
#include "common.h"
#include "property_descriptor.h"
#include "class_id.h"
#include "world.h"
#include "queued_call.h"
#include "debug_assert.h"
#include "shapes.h"
#include "game_progress.h"
#include "script_value.h"
#include "placed_object.h"
#include "script_collector.h"
#include "functions/base_object.h"
#include "functions/object_finder.h"
#include "functions/heap.h"
#include "functions/object_list.h"
#include "functions/object_loading.h"
#include "functions/object_properties.h"
#include "functions/script_machine.h"
#include "functions/script_memory.h"
#include "functions/world.h"
#include "functions/math_helpers.h"
#include "functions/game_progress.h"
#include "functions/property_registry.h"
#include "functions/script_value.h"
#include "object_finder.h"

// Sets the object up: its class's property defaults, and its place in its parent's list.
void InitObject(BaseObject* self)
{
    self->desc->applyClassDefaults(self);
    self->desc->addToParent(self);
}

// Tells the object's script that it starts.
void StartObject(BaseObject* self)
{
    TriggerScriptEvent(self, SCRIPT_EVENT_START, 0, NULL);
}

// The list an object is in: its parent's children, or the world's root objects when it has no parent.
static inline ObjectList* GetParentList(BaseObject* object)
{
    return object->parent ? &object->parent->children : &object->world->rootObjects;
}

// Puts the object into its parent's list, or the world's when it has no parent; it attaches there when
// the parent is attached.
void AddObjectToParentList(BaseObject* self)
{
    ObjectList* list = GetParentList(self);
    if (IsInList(list, self)) {
        return;
    }
    AppendToList(list, self);
    if (IsObjectAttached(self)) {
        self->desc->attach(self);
    }
}

// The object entered the live tree.
void AttachObject(BaseObject* self)
{
    self->desc->registerInWorld(self);
    self->desc->sendNotification(self, OBJECT_NOTIFY_ATTACHED, self);
}

// A plain object is in none of the world's lists.
void RegisterObject(BaseObject* self)
{
}

// Takes the object out of its parent's list, or the world's; it detaches when it was attached.
void RemoveObjectFromParentList(BaseObject* self)
{
    ObjectList* list = GetParentList(self);
    if (IsInList(list, self)) {
        if (IsObjectAttached(self)) {
            RemoveFromList(list, self);
            self->desc->detach(self);
        } else {
            RemoveFromList(list, self);
        }
    }
}

// Has the object start and leave its parent's list when its owner starts (StartPlacedObject), so that a
// script or its owner can put it back later. The owner is the object itself when it is a placed one,
// else its parent.
void QueueObjectRemovalAtStart(BaseObject* self)
{
    PlacedObject* owner;
    if (self->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
        owner = (PlacedObject*)self;
    } else {
        owner = self->parent;
    }
    if (owner) {
        StartRemovalNode* node = (StartRemovalNode*)AllocateFrontMemory(sizeof(StartRemovalNode));
        node->id = self->id;
        node->next = owner->removedAtStart;
        owner->removedAtStart = node;
    }
}

// The same when the level's assist level is in the range: an object only some assist levels have.
void QueueObjectRemovalIfAssistInRange(BaseObject* self, ValueRange* levelRange)
{
    if (IsInsideRange(levelRange, g_currentLevel->assistLevel)) {
        QueueObjectRemovalAtStart(self);
    }
}

// The object left the live tree.
void DetachObject(BaseObject* self)
{
    self->desc->unregisterFromWorld(self);
    self->desc->sendNotification(self, OBJECT_NOTIFY_DETACHED, self);
}

// A plain object is in none of the world's lists.
void UnregisterObject(BaseObject* self)
{
}

// Takes an object into its caller's keeping, out of its parent's list. It runs the object's postLoad and
// start first, which the world would otherwise no longer do.
void StartAndDetachObject(BaseObject* self)
{
    if (IsObjectAttached(self)) {
        ObjectFn postLoad = self->desc->postLoad;
        if (postLoad) {
            postLoad(self);
        }
        self->desc->start(self);
        self->desc->removeFromParent(self);
    }
}

// Whether node is target or below it. With no target every object is.
s32 IsObjectDescendantOf(BaseObject* node, BaseObject* target)
{
    if (!node) {
        return 0;
    }
    while (node) {
        if (node == target) {
            return 1;
        }
        node = node->parent;
    }
    return target == NULL;
}

// Moves the object to another parent.
void ReparentObject(BaseObject* self, BaseObject* parent)
{
    self->desc->removeFromParent(self);
    self->parent = (PlacedObject*)parent;
    self->desc->addToParent(self);
}

// Whether the object is in the live tree: it and each parent above it are in their parent's list.
s32 IsObjectAttached(BaseObject* self)
{
    BaseObject* node = self;
    while (node) {
        PlacedObject* parent = node->parent;
        if (parent) {
            if (!IsInList(&parent->children, node)) {
                return 0;
            }
        } else if (!IsInList(&node->world->rootObjects, node)) {
            return 0;
        }
        node = parent;
    }
    return 1;
}

// The object's attached property.
void GetObjectAttached(BaseObject* self, s32* attached)
{
    *attached = IsObjectAttached(self);
}

// Creates a copy of the object, with the same id, under a parent.
BaseObject* CreateObjectCopy(BaseObject* self, World* world, PlacedObject* parent)
{
    BaseObject* copy = CreateObject(self->desc->head.id, world, parent, self->id, SCRIPT_ENTRY_NONE);
    copy->desc->cloneFrom(copy, self);
    return copy;
}

// A plain object has no children to copy.
void CloneObject(BaseObject* self, BaseObject* src)
{
    self->desc->copyFrom(self, src);
}

// Makes the object a copy of another: its custom properties, script scope, own fields, id and group.
void CopyObjectData(BaseObject* self, BaseObject* src)
{
    if (src->customProperties) {
        ScriptBindingList* properties = NewScriptBindingList();
        CopyScriptBindingList(src->customProperties, properties);
        self->customProperties = properties;
        AddScriptRootBindingList(&g_scriptCollector, properties);
    }
    const BaseObjectDescriptor* desc = src->desc;
    World* world = self->world;
    CopyMemory((u8*)self + sizeof(BaseObject), (u8*)src + sizeof(BaseObject), desc->size - sizeof(BaseObject));
    RemoveFromList(GetObjectHashList(world, self->id), self);
    AppendToList(GetObjectHashList(world, src->id), self);
    self->id = src->id;
    if (src->scriptScope) {
        SetScriptSweepStart(&g_scriptCollector);
        ScriptScope* scopeCopy = NewScriptScope();
        CopyScriptScope(src->scriptScope, scopeCopy);
        self->scriptScope = scopeCopy;
        AddScriptRootScope(&g_scriptCollector, scopeCopy);
    }
    self->groupRecord = src->groupRecord;
}

// Adds a callback to a list, the first to be called.
void AddCallbackNode(World* world, ObjectCallback** head, NotificationFn fn, void* ctx)
{
    ObjectCallback* node = (ObjectCallback*)TakeCallRecord(world);
    node->fn = fn;
    node->ctx = ctx;
    node->next = *head;
    *head = node;
}

// Takes a callback out of a list.
void RemoveCallbackNode(World* world, ObjectCallback** link, NotificationFn fn, void* ctx)
{
    ObjectCallback* node;
    while ((node = *link)) {
        if (node->fn == fn && node->ctx == ctx) {
            *link = node->next;
            node->next = NULL;
            ReleaseCallRecords(world, (QueuedCall*)node);
            break;
        }
        link = &(*link)->next;
    }
}

// Has a function called with the object's notifications.
void AddObjectCallback(BaseObject* self, NotificationFn fn, void* ctx)
{
    AddCallbackNode(self->world, &self->callbacks, fn, ctx);
}

// Undoes AddObjectCallback.
void RemoveObjectCallback(BaseObject* self, NotificationFn fn, void* ctx)
{
    RemoveCallbackNode(self->world, &self->callbacks, fn, ctx);
}

// Has another object told of this one's notifications.
void AddObjectListener(BaseObject* self, BaseObject* listener)
{
    AddCallbackNode(self->world, &self->callbacks, (NotificationFn)listener->desc->handleNotification, listener);
}

// Undoes AddObjectListener.
void RemoveObjectListener(BaseObject* self, BaseObject* listener)
{
    RemoveCallbackNode(self->world, &self->callbacks, (NotificationFn)listener->desc->handleNotification, listener);
}

// Tells the object something happened to it (ObjectNotification), then its callbacks and listeners.
void SendObjectNotification(BaseObject* self, s32 kind, void* arg)
{
    if (self->desc->handleNotification) {
        self->desc->handleNotification(self, kind, arg);
    }
    // A callback may remove itself.
    ObjectCallback* node = self->callbacks;
    while (node) {
        void* ctx = node->ctx;
        NotificationFn fn = node->fn;
        node = node->next;
        fn(ctx, kind, arg);
    }
}

// Loads the properties the level gives the object.
void LoadObjectProperties(BaseObject* self, BufferedStream* stream)
{
    ReadPropertyRecords(self, stream);
}

// Whether the object answers to an id: its own, or its group's.
s32 MatchesObjectId(BaseObject* self, s32 id)
{
    if (id == OBJECT_ID_NONE) {
        return 0;
    }
    if (self->id == id || (self->groupRecord && self->groupRecord->groupId == id)) {
        return 1;
    }
    return 0;
}

// The id of the object's group, or OBJECT_ID_NONE.
s32 GetGroupIdOrNone(BaseObject* self)
{
    ObjectGroupRecord* record = self->groupRecord;
    if (record) {
        return record->groupId;
    }
    return OBJECT_ID_NONE;
}

// The id others find the object by: its group's, or else its own.
s32 GetEffectiveObjectId(BaseObject* self)
{
    if (self->groupRecord) {
        return self->groupRecord->groupId;
    }
    return self->id;
}

// The object's group property.
void GetObjectGroupId(BaseObject* self, s32* out)
{
    *out = GetGroupIdOrNone(self);
}

// Runs the object's script handler of an event, in a new scope under the one the handler was made in, with
// the object and the event's arguments as its parameters. TriggerScriptEvent queues it.
void RunScriptEventHandler(BaseObject* self, s32 event, ScriptCell* args)
{
    ScriptValue handlerValue;
    ScriptValue selfValue;
    ScriptValue result;
    SetScriptSweepStart(&g_scriptCollector);
    if (LookupScriptVariable(self->scriptScope, event, 1, &handlerValue) == 0) {
        return;
    }
    ScriptClosure* handler = handlerValue.closure;
    ScriptScope* scope = NewScriptScope();
    SetScriptScopeParent(scope, handler->scope);
    SetScriptValueObject(&selfValue, self);
    result = DefineScriptVariable(scope, handler->params->value.i, &selfValue);
    if (args) {
        ScriptCell* param = handler->params->next;
        for (ScriptCell* arg = args; arg; arg = arg->next) {
            result = DefineScriptVariable(scope, param->value.i, &arg->value);
            param = param->next;
        }
    }
    result = EvalScriptBody(handler->body, scope);
}

// Whether to drop an event. An update is dropped while the object's timer between updates runs; entering or
// leaving the world's lists, and the start or end of a touch, when the same is already queued; and
// entering cancels a queued leaving, or the other way around.
// Bug: a touch is compared with the first one queued only, so a repeat behind another object's touch is kept.
s32 SuppressScriptEvent(BaseObject* self, s32 event, s32 argCount, void* args)
{
    void** argList = (void**)args;
    s32 oppositeEvent = -1;
    switch (event) {
    case SCRIPT_EVENT_UPDATE: {
        PlacedObject* object = (PlacedObject*)self;
        if (object->eventTimer <= 0.0f) {
            return 0;
        }
        object->eventTimer -= *(f32*)argList[0];
        return object->eventTimer > 0.0f;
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
    case SCRIPT_EVENT_PAIR_CONTACT:
    default:
        return 0;
    }

    QueuedCall* prev = NULL;
    for (QueuedCall* call = self->world->queuedCallHead; call; call = call->next) {
        if (call->fn == (QueuedCallFn)RunScriptEventHandler && call->arg == self) {
            if (call->secondArg == event) {
                if (event >= SCRIPT_EVENT_AFTER_TOUCH) {
                    return 1;
                } else if (event >= SCRIPT_EVENT_TOUCH_START) {
                    // Only the same touch counts.
                    s32* other = (s32*)argList[0];
                    return call->eventArgs->value.i == *other;
                } else {
                    return 1;
                }
                ASSERT(0);
            }
            if (call->secondArg == oppositeEvent) {
                if (prev) {
                    prev->next = call->next;
                    if (!call->next) {
                        self->world->queuedCallTail = prev;
                    }
                } else if (call->next) {
                    self->world->queuedCallHead = call->next;
                } else {
                    World* world = self->world;
                    world->queuedCallTail = NULL;
                    world->queuedCallHead = NULL;
                }
                call->next = NULL;
                ReleaseCallRecords(self->world, call);
                return 1;
            }
        }
        prev = call;
    }
    return 0;
}

// Raises an event for the object's script: when it has a handler, queues it with the event's arguments, one
// pointer for each.
void TriggerScriptEvent(BaseObject* self, s32 event, s32 argCount, void* args)
{
    ScriptValue handler;
    ScriptCell* argList;
    if (!self->scriptScope || LookupScriptVariable(self->scriptScope, event, 1, &handler) == 0) {
        return;
    }
    SetScriptSweepStart(&g_scriptCollector);
    if (SuppressScriptEvent(self, event, argCount, args) == 0) {
        if (argCount != 0) {
            handler = BuildScriptListFromValues(
                argCount, &g_propertyRegistry.eventArgKinds[g_scriptEventArgKindOffsets[event] + 1], (void**)args);
            argList = handler.list;
        } else {
            argList = NULL;
        }
        AppendQueuedCall(self->world, (QueuedCallFn)RunScriptEventHandler, self, event, (s32)argList);
    }
}

// Sets one of the object's custom properties to a boolean.
void SetCustomObjectPropertyBool(BaseObject* self, s32 key, s32 flag)
{
    ScriptValue value;
    SetScriptValueBool(&value, flag);
    SetCustomObjectProperty(self, key, &value);
}

// Sets one of the object's custom properties to an integer.
void SetCustomObjectPropertyInt(BaseObject* self, s32 key, s32 n)
{
    ScriptValue value;
    SetScriptValueInt(&value, n);
    SetCustomObjectProperty(self, key, &value);
}

// Sets one of the object's custom properties to a number.
void SetCustomObjectPropertyFloat(BaseObject* self, s32 key, f32 number)
{
    ScriptValue value;
    SetScriptValueFloat(&value, number);
    SetCustomObjectProperty(self, key, &value);
}

// Sets one of the object's custom properties to a quadratic curve.
void SetCustomObjectPropertyQuadratic(BaseObject* self, s32 key, const PaddedQuadratic* src)
{
    ScriptValue value;
    PaddedQuadratic* payload = AcquireQuadraticPayload();
    *payload = *src;
    SetScriptValueQuadratic(&value, payload);
    SetCustomObjectProperty(self, key, &value);
}

// Sets one of the object's custom properties to a pair of numbers.
void SetCustomObjectPropertyPair(BaseObject* self, s32 key, const ScriptFloatPair* src)
{
    ScriptValue value;
    ScriptFloatPair* payload = AcquirePairPayload();
    *payload = *src;
    SetScriptValuePair(&value, payload);
    SetCustomObjectProperty(self, key, &value);
}

// Sets one of the object's custom properties to an id, kept as an integer.
void SetCustomObjectPropertyId(BaseObject* self, s32 key, s32 n)
{
    ScriptValue value;
    SetScriptValueInt(&value, n);
    SetCustomObjectProperty(self, key, &value);
}

// Sets one of the object's custom properties to a vector.
void SetCustomObjectPropertyVector(BaseObject* self, s32 key, const Vec4* src)
{
    ScriptValue value;
    Vec4* payload = AcquireVectorPayload();
    *payload = *src;
    SetScriptValueVector(&value, payload);
    SetCustomObjectProperty(self, key, &value);
}
