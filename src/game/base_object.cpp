// SPDX-License-Identifier: CC0-1.0
// The methods of BaseObject, the root of every object class (include/base_object.h), with its
// callbacks, properties and script events, then the light and its fitting helpers.
#include "common.h"
#include "property_descriptor.h"
#include "class_id.h"
#include "light.h"
#include "world.h"
#include "queued_call.h"
#include "debug_assert.h"
#include "shapes.h"
#include "game_progress.h"
#include "script_value.h"
#include "fpu.h"
#include "placed_object.h"
#include "vu0.h"
#include "packet_writer.h"
#include "scalar_math.h"
#include "mark_stacks.h"
#include "functions/anim_record.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/effect_spawner.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/placed_object.h"
#include "functions/object_list.h"
#include "functions/packet_writer.h"
#include "functions/pose_source.h"
#include "functions/object_properties.h"
#include "functions/script_machine.h"
#include "functions/value_pools.h"
#include "functions/world.h"
#include "functions/math_helpers.h"
#include "functions/vif_writer.h"
#include "functions/visibility_area_tree.h"
#include "functions/cosine.h"
#include "functions/game_progress.h"
#include "functions/global_tables.h"
#include "functions/main_loop.h"
#include "functions/property_registry.h"
#include "functions/render_frame.h"
#include "functions/tangent.h"
#include "functions/value.h"
#include "math_constants.h"
#include "vu_programs.h"
#include "libm.h"
#include "object_finder.h"

// The light's constants (RefreshLightShape; its kinds and shapes: light.h).
#define LIGHT_EPSILON 0.0001f           // below this an angle, level or length counts as zero
#define LIGHT_SPOT_NEAR_DISTANCE 50.0f  // a spot light's near plane
#define LIGHT_ALL_AREAS_MASK 0x0FFFFFFF // every visibility area (a directional light reaches all)
#define LEVEL_255_TO_UNIT 0.003921569f  // 1 / 255

// Where a light's packet (RefreshLightShape) puts its parameters in a batch's pass area (quadword
// addresses relative to TOP): its color, the two quadwords of its falloff lines, then its mode's
// data (a directional light's direction, a point light's reciprocal falloff and its position, a
// spot light's two ramp quadwords, its direction and its view matrix).
#define LIGHT_VU_COLOR VERTEX_PACKET_PASS_ADDR
#define LIGHT_VU_FALLOFF_LINES (VERTEX_PACKET_PASS_ADDR + 1)
#define LIGHT_VU_MODE_DATA (VERTEX_PACKET_PASS_ADDR + 3)
#define LIGHT_VU_POINT_POSITION (LIGHT_VU_MODE_DATA + 1)
#define LIGHT_VU_SPOT_DIRECTION (LIGHT_VU_MODE_DATA + 2)
#define LIGHT_VU_SPOT_VIEW (LIGHT_VU_MODE_DATA + 3)

// BaseObject's init method (set-up): applies the class's property defaults (applyClassDefaults),
// then puts the object in its parent's list (addToParent), which attaches it when the parent is in
// the live tree.
void InitObject(BaseObject* self)
{
    self->desc->applyClassDefaults(self);
    self->desc->addToParent(self);
}

// Runs script event 0 (the start event) on the object.
void StartObject(BaseObject* self)
{
    TriggerScriptEvent(self, SCRIPT_EVENT_START, 0, NULL);
}

// Appends the object to its parent's child list (the world's list when it has no parent) unless
// it is already there, and calls the class's method 4 on it when it is attached.
void AddObjectToParentList(BaseObject* self)
{
    ObjectList* list;
    if (!self->parent) {
        list = &self->world->rootObjects;
    } else {
        list = &self->parent->children;
    }
    if (IsInList(list, self)) {
        return;
    }
    AppendToList(list, self);
    if (IsObjectAttached(self)) {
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
}

// Takes the object out of its parent's child list (the world's list when it has no parent); when
// it is attached it also calls the class's method 5 on it.
void RemoveObjectFromParentList(BaseObject* self)
{
    ObjectList* list;
    if (!self->parent) {
        list = &self->world->rootObjects;
    } else {
        list = &self->parent->children;
    }
    if (IsInList(list, self)) {
        if (IsObjectAttached(self)) {
            RemoveFromList(list, self);
            self->desc->detach(self);
            return;
        }
        RemoveFromList(list, self);
    }
}

// Has the object removed when its owner starts: puts its id on the start list of its owner, the
// object itself when its class is a placed one (CLASS_FLAG_PLACED_OBJECT), else its parent; nothing
// if there is none. StartPlacedObject finds each id of the list, starts that object (when it is
// attached and not the owner) and takes it out of its parent's list, so the object is loaded and
// started but begins out of the live tree, for a script or its owner to add later.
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

// The same, only when the level's assist level (LevelRecord::assistLevel, 0 to 1) lies in the
// range: an object the level has only at some assist levels.
void QueueObjectRemovalIfAssistInRange(BaseObject* self, ValueRange* levelRange)
{
    if (IsInsideRange(levelRange, g_currentLevel->assistLevel)) {
        QueueObjectRemovalAtStart(self);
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
}

// Takes an object into its caller's keeping: when it is attached, runs its postLoad (if any) and
// start now, since the world's passes over the live tree will no longer reach it, then takes it out
// of its parent's list (removeFromParent, which detaches it). The objects a keeper holds are taken
// so, among them CLASS_EXPLOSIVE's debris, the bee's, rat's and signal repeater's objects, an
// collectible's, a masked collider's, an agent's clips, the world's keyed slots (ReadSlotObjects)
// and the objects ResolveObjectLinks finds; a keeper puts one back into the tree (addToParent, or
// reparent for a new parent) when it uses it.
void StartAndDetachObject(BaseObject* self)
{
    if (IsObjectAttached(self)) {
        void (*postLoad)(BaseObject*) = self->desc->postLoad;
        if (postLoad) {
            postLoad(self);
        }
        self->desc->start(self);
        self->desc->removeFromParent(self);
    }
}

// Whether node is target or has it among its parents; a null node never is, and a null target is
// true for any non-null node.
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

// Moves the object under parent: calls method 3 before and method 2 after the change.
void ReparentObject(BaseObject* self, BaseObject* parent)
{
    self->desc->removeFromParent(self);
    self->parent = (PlacedObject*)parent;
    self->desc->addToParent(self);
}

// Whether the object and every parent above it is in its parent's list (the world's list at the
// top), i.e. it is part of the live tree.
s32 IsObjectAttached(BaseObject* self)
{
    BaseObject* node = self;
    while (node) {
        PlacedObject* next = node->parent;
        void* list;
        if (next) {
            list = &next->children;
        } else {
            // The world's root list (World::rootObjects).
            list = node->world;
            list = &((World*)list)->rootObjects;
        }
        if (!IsInList((ObjectList*)list, node)) {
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

// Creates a new object of the same class and id under parent in world and has it copy this one's
// data (method 8).
BaseObject* CreateObjectCopy(BaseObject* self, World* world, PlacedObject* parent)
{
    BaseObject* copy = CreateTypedRecord(self->desc->head.id, world, parent, self->id, -1);
    copy->desc->cloneFrom(copy, self);
    return copy;
}

// Has the object copy the data of src through its class's method 9.
void CloneObject(BaseObject* self, BaseObject* src)
{
    self->desc->copyFrom(self, src);
}

// Copies another object's data into this one: its custom properties and script scope are duplicated (and
// registered with the mark stacks), the bytes after the base object header are copied, the id is
// taken over (moving the object to the id's hash slot) and so is the alias.
void CopyObjectData(BaseObject* self, BaseObject* src)
{
    if (src->customProperties) {
        ScriptBindingList* keyedCopy = NewScriptBindingList();
        CopyScriptBindingList(src->customProperties, keyedCopy);
        self->customProperties = keyedCopy;
        AddScriptRootList(&g_scriptCollector, keyedCopy);
    }
    const BaseObjectDescriptor* desc = src->desc;
    World* world = self->world;
    CopyMemory((u8*)self + sizeof(BaseObject), (u8*)src + sizeof(BaseObject), desc->size - sizeof(BaseObject));
    ObjectList* slot = GetHashedSlot(world, self->id);
    RemoveFromList(slot, self);
    slot = GetHashedSlot(world, src->id);
    AppendToList(slot, self);
    self->id = src->id;
    if (src->scriptScope) {
        ScriptCollector* stacks = &g_scriptCollector;
        SetScriptSweepStart(stacks);
        ScriptScope* scopeCopy = NewScriptScope();
        CopyScriptScope(src->scriptScope, scopeCopy);
        self->scriptScope = scopeCopy;
        AddScriptRootScope(stacks, (MarkEntry*)scopeCopy);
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
    ObjectCallback* node;
    while ((node = *link)) {
        if ((void*)node->fn == fn && node->ctx == ctx) {
            *link = node->next;
            node->next = NULL;
            ReleaseCallRecords(world, (QueuedCall*)node);
            break;
        }
        link = &(*link)->next;
    }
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
    if (self->desc->handleNotification) {
        self->desc->handleNotification(self, kind, payload);
    }
    // Read the next link before the call: a callback may remove itself.
    ObjectCallback* node = self->callbacks;
    while (node) {
        void* ctx = node->ctx;
        void (*fn)(void*, s32, void*) = node->fn;
        node = node->next;
        fn(ctx, kind, payload);
    }
}

// Reads the object's property records from the stream.
void LoadObjectProperties(BaseObject* self, BufferedStream* stream)
{
    ReadPropertyRecords(self, stream);
}

// Whether id is the object's id or its alias id; -1 never matches.
s32 MatchesObjectId(BaseObject* self, s32 id)
{
    if (id == OBJECT_ID_NONE) {
        return 0;
    }
    if (self->id == id || (self->alias && self->alias->id == id)) {
        return 1;
    }
    return 0;
}

// The id of the object's alias, or -1 if it has none.
s32 GetAliasId(BaseObject* self)
{
    ObjectAlias* link = self->alias;
    if (link) {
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
// queued calls (all but this one) pass plain integers.
void RunScriptEventHandler(BaseObject* self, s32 key, ScriptCell* list)
{
    ScriptValue handler;
    ScriptValue selfValue;
    ScriptValue result;
    SetScriptSweepStart(&g_scriptCollector);
    if (LookupScriptVariable(self->scriptScope, key, 1, &handler) == 0) {
        return;
    }
    // A fresh scope under the one the handler was made in, with the handler's self name bound to
    // this object and each parameter to the next value of the list.
    ScriptClosure* method = handler.rec;
    ScriptScope* scope = NewScriptScope();
    SetScriptScopeParent(scope, method->scope);
    SetScriptValueObject(&selfValue, self);
    result = DefineScriptVariable(scope, method->params->value.i, &selfValue);
    if (list) {
        ScriptCell* arg = list;
        ScriptCell* param = method->params->next;
        do {
            result = DefineScriptVariable(scope, param->value.i, &arg->value);
            arg = arg->next;
            param = param->next;
        } while (arg);
    }
    result = EvalScriptBody(method->body, scope);
}

// Whether TriggerScriptEvent should drop an event. Only 1 and 4 to 7 can be dropped: the update
// while eventTimer still runs; 4 to 7 when the object already has a handler of the same event
// queued (for 6 and 7 the first such handler decides: dropped only when its other object is the
// same); and 4 and 5 also when the opposite event is queued, which is then taken out of the
// world's list and released with the new one. Every other event (0, 2, 3, 8 and up) is never
// dropped. args points to the event's argument values (one pointer per argument).
s32 SuppressScriptEvent(BaseObject* self, s32 key, s32 argCount, void* args)
{
    s32** argList = (s32**)args;
    s32 oppositeEvent = -1;
    switch (key) {
    // The update runs only once eventTimer has counted down past the update's time step.
    case SCRIPT_EVENT_UPDATE: {
        f32 timer = ((PlacedObject*)self)->eventTimer;
        if (timer <= 0.0f) return 0;
        f32 remaining = timer - *(f32*)argList[0];
        ((PlacedObject*)self)->eventTimer = remaining;
        return remaining > 0.0f;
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
    // Look through the world's queued calls for this object's handlers.
    QueuedCall* prev = NULL;
    for (QueuedCall* call = self->world->queuedCallHead; call; call = call->next) {
        if ((void*)call->fn == (void*)RunScriptEventHandler && (BaseObject*)call->arg == self) {
            if (call->secondArg == key) {
                // Only 4 to 7 get here, so the first test never holds
                if (key >= SCRIPT_EVENT_AFTER_TOUCH) return 1;
                else if (key >= SCRIPT_EVENT_TOUCH_START) { s32* value = argList[0]; return call->eventArg->value.i == *value; }
                else return 1;
                // Not reached.
                ASSERT(0);
            }
            // The opposite event is still queued: the two cancel, so unlink it and release it.
            if (call->secondArg == oppositeEvent) {
                if (prev) {
                    prev->next = call->next;
                    if (!call->next) self->world->queuedCallTail = prev;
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

// Sends a script event to the object: when its scope has a handler under event (and
// SuppressScriptEvent allows), converts the argCount values args points to (one pointer per value)
// into a script list by the event's kinds (g_propertyRegistry.eventArgKinds, past the object itself) and queues RunScriptEventHandler
// on the world, which runs it at its next RunQueuedCalls. Does nothing when there is no handler.
void TriggerScriptEvent(BaseObject* self, s32 event, s32 argCount, void* args)
{
    ScriptValue handler;
    s32 list;

    if (!self->scriptScope || LookupScriptVariable(self->scriptScope, event, 1, &handler) == 0) {
        return;
    }
    SetScriptSweepStart(&g_scriptCollector);
    if (SuppressScriptEvent(self, event, argCount, args) == 0) {
        if (argCount != 0) {
            handler = BuildScriptListFromValues(
                argCount, &g_propertyRegistry.eventArgKinds[g_scriptEventArgKindOffsets[event] + 1], (void**)args);
            list = (s32)handler.p;
        } else {
            list = 0;
        }
        AppendQueuedCall(self->world, (void*)RunScriptEventHandler, self, event, list);
    }
}

// Sets the object's custom property key to a bool value.
void SetCustomObjectPropertyBool(BaseObject* self, s32 key, s32 flag)
{
    ScriptValue value;
    SetScriptValueBool(&value, flag);
    SetCustomObjectProperty(self, key, &value);
}

// Sets the object's custom property key to an int value.
void SetCustomObjectPropertyInt(BaseObject* self, s32 key, s32 n)
{
    ScriptValue value;
    SetScriptValueInt(&value, n);
    SetCustomObjectProperty(self, key, &value);
}

// Sets the object's custom property key to a float value.
void SetCustomObjectPropertyFloat(BaseObject* self, s32 key, f32 number)
{
    ScriptValue value;
    SetScriptValueFloat(&value, number);
    SetCustomObjectProperty(self, key, &value);
}

// Sets the object's custom property key to a quadratic value (tag 0x18) (a pooled copy of the 16 bytes at src).
void SetCustomObjectPropertyQuadratic(BaseObject* self, s32 key, const PaddedQuadratic* src)
{
    ScriptValue value;
    PaddedQuadratic* payload = (PaddedQuadratic*)AcquireQuadraticPayload();
    *payload = *src;
    SetScriptValueQuadratic(&value, (f32*)payload);
    SetCustomObjectProperty(self, key, &value);
}

// Sets the object's custom property key to a pair value (a pooled copy of the 8 bytes at src),
// dropping the old value.
void SetCustomObjectPropertyPair(BaseObject* self, s32 key, void* src)
{
    ScriptValue value;
    ScriptFloatPair* payload = (ScriptFloatPair*)AcquirePairPayload();
    *payload = *(ScriptFloatPair*)src;
    SetScriptValuePair(&value, (f32*)payload);
    SetCustomObjectProperty(self, key, &value);
}

// Sets the object's custom property key to a word, stored as an int value.
void SetCustomObjectPropertyId(BaseObject* self, s32 key, s32 n)
{
    ScriptValue value;
    SetScriptValueInt(&value, n);
    SetCustomObjectProperty(self, key, &value);
}

// Sets the object's custom property key to a vector value (tag 0x16) (a pooled copy of the 16 bytes at src).
void SetCustomObjectPropertyVector(BaseObject* self, s32 key, const Vec4* src)
{
    ScriptValue value;
    Vec4* payload = (Vec4*)AcquireVectorPayload();
    *payload = *src;
    SetScriptValueVector(&value, (f32*)payload);
    SetCustomObjectProperty(self, key, &value);
}

// Sets the light's defaults (mode 0, axis and side vectors, range 200 to 2000, angles 180,
// 240, 180 and outer 60) and works out its tangents, then initializes the placed object.
void InitLight(Light* self)
{
    self->flags = (self->flags & ~PLACED_FLAG_GROUP_MODE_MASK) | PLACED_FLAG_GROUP_FORCE_ON;
    self->mode = LIGHT_KIND_DIRECTIONAL;
    self->direction = g_unitZVector;
    self->upVector = g_unitYVector;
    self->range.fullAt = 200.0f;
    self->range.zeroAt = 2000.0f;
    self->secondAngle = 240.0f;
    self->firstAngle = 180.0f;
    self->thirdAngle = 180.0f;
    self->outerAngle = 60.0f;
    UpdateLightTangents(self);
    InitPlacedObject(self);
}

// Recomputes the world frame, then the shape and bounds.
void RefreshLight(Light* self)
{
    ComputePlacedObjectWorldFrame(self);
    RefreshLightShape(self);
    UpdateLightBounds(self);
}

// Takes the light off the world's list and notes the lighting change.
void RemoveLightFromWorldList(Light* self)
{
    RemoveFromList(&self->world->lights, self);
    NoteLightLightingChange(self);
}

// Appends the light to the world's list and recomputes its frame (recomputeFrame).
void AddLightToWorldList(Light* self)
{
    AppendToList(&self->world->lights, self);
    void (*recomputeFrame)(BaseObject*) = self->desc->recomputeFrame;
    if (recomputeFrame) recomputeFrame(self);
}

// Registers the placed object and adds the light to the world's list.
void RegisterLight(Light* self)
{
    RegisterPlacedObject(self);
    AddLightToWorldList(self);
}

// Unregisters the placed object and takes the light off the world's list.
void UnregisterLight(Light* self)
{
    UnregisterPlacedObject(self);
    RemoveLightFromWorldList(self);
}

// Copies the placed object from other but keeps its own saved block (its link in the world's
// list); when the light is attached and other differs in being dynamic, the light is taken off
// the world's list around the copy (noting the lighting change while static) and put back.
void CopyLight(Light* self, Light* other)
{
    s32 changed = 0;
    if (IsObjectAttached(self)) {
        changed = self->value != other->value;
    }
    if (changed) {
        RemoveLightFromWorldList(self);
    }
    LightListLink keep = self->saved;
    CopyPlacedObject(self, other);
    self->saved = keep;
    if (changed) {
        AddLightToWorldList(self);
    }
}

// Fits y = intercept + slope * x through the points (x0, y0) and (x1, y1); when x0 and x1 are nearly equal it
// gives a constant (slope = 0, intercept = y0).
void FitLineThroughPoints(f32 x0, f32 y0, f32 x1, f32 y1, f32* intercept, f32* slope)
{
    if (AreFloatsNearlyEqual(x0, x1, LIGHT_EPSILON)) {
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
    if (AreFloatsNearlyEqual(x0, x1, LIGHT_EPSILON) || fabsf(x0) < LIGHT_EPSILON || fabsf(x1) < LIGHT_EPSILON) {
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
void FitUnitRampBetweenPair(LightFalloff* self, f32* intercept, f32* slope)
{
    FitLineThroughPoints(self->fullAt, 1.0f, self->zeroAt, 0.0f, intercept, slope);
}

// Fits a light's falloff line by angle through two samples: each angle (in degrees) is halved,
// turned into radians and then into cos + cos^3, each level is scaled from 0..255 to 0..1, and the
// two points go to FitLineThroughPoints.
void FitLineThroughAngleSamples(f32 angle0, f32 level0, f32 angle1, f32 level1, f32* intercept, f32* slope)
{
    f32 sample0 = Cosine(angle0 * HALF_RADIANS_PER_DEGREE);
    sample0 += sample0 * sample0 * sample0;
    f32 sample1 = Cosine(angle1 * HALF_RADIANS_PER_DEGREE);
    sample1 += sample1 * sample1 * sample1;
    FitLineThroughPoints(sample0, level0 * LEVEL_255_TO_UNIT, sample1, level1 * LEVEL_255_TO_UNIT, intercept, slope);
}

// Records the current frame as the last lighting change when the light is static.
void NoteLightLightingChange(Light* self)
{
    if (self->value == 0) {
        g_lightingChangeFrame = g_frameCount;
    }
}

// Rebuilds the light's vertex-unit packet after a change: picks its shape (0, 1 or 2 by
// which angles and levels are non-zero), writes its color, the lines fitted through its angle
// and level samples, the mode's direction or range data and starts the mode's VU program.
void RefreshLightShape(Light* self)
{
    VifWriter writer;
    NoteLightLightingChange(self);
    if (self->firstAngle > LIGHT_EPSILON && self->hsv.z > LIGHT_EPSILON) {
        self->shape = LIGHT_SHAPE_FIRST;
    } else if (self->secondAngle > LIGHT_EPSILON && self->secondLevel > LIGHT_EPSILON) {
        self->shape = LIGHT_SHAPE_SECOND;
    } else {
        self->shape = LIGHT_SHAPE_THIRD_ONLY;
    }
    // The color at full value, and the three falloff lines through the angle and level samples.
    UsePacketBufferMemory(&writer, LIGHT_PACKET_CAPACITY, self->packet);
    Vec4 color;
    if (self->hsv.z > LIGHT_EPSILON) {
        ConvertHsv255ToRgb255((ColorQuad*)&self->hsv, (f32*)&color);
        Vu0::Q(color) = Vu0::MulX(Vu0::Q(color), Vu0::Scalar(1.0f / self->hsv.z));
    } else {
        Vu0::Q(color) = Vu0::Zero();
    }
    CopyWordsToWriter(&writer, VIF_UNPACK_V4_32, 1, (u32*)&color, LIGHT_VU_COLOR);
    f32 fit[2][4];
    FitLineThroughAngleSamples(self->firstAngle, 0.0f, 0.0f, self->hsv.z, &fit[1][2], &fit[0][2]);
    FitLineThroughAngleSamples(self->secondAngle, 0.0f, 0.0f, self->secondLevel, &fit[1][1], &fit[0][1]);
    FitLineThroughAngleSamples(360.0f - self->thirdAngle, 0.0f, 360.0f, self->thirdLevel, &fit[1][0], &fit[0][0]);
    CopyWordsToWriter(&writer, VIF_UNPACK_V4_32, 2, (u32*)fit, LIGHT_VU_FALLOFF_LINES);
    switch (self->mode) {
    // Mode 0 [inference: a directional light]: its direction.
    case LIGHT_KIND_DIRECTIONAL: {
        Vec4 dir;
        TransformDirectionBetweenFrames(self, NULL, &self->direction, &dir);
        CopyWordsToWriter(&writer, VIF_UNPACK_V3_32, 1, (u32*)&dir, LIGHT_VU_MODE_DATA);
        WriteVifMscal(&writer, g_directionalLightProgram);
        break;
    }
    // Mode 1 [inference: a point light]: falloff over its range, and its position.
    case LIGHT_KIND_POINT: {
        f32 reciprocal[4];
        FitReciprocalThroughPoints(&reciprocal[0], &reciprocal[1], self->range.fullAt, 1.0f, self->range.zeroAt, 0.0f);
        CopyWordsToWriter(&writer, VIF_UNPACK_V2_32, 1, (u32*)reciprocal, LIGHT_VU_MODE_DATA);
        CopyWordsToWriter(&writer, VIF_UNPACK_V3_32, 1, (u32*)&self->worldPos, LIGHT_VU_POINT_POSITION);
        WriteVifMscal(&writer, g_pointLightProgram);
        break;
    }
    // Modes 2 and 3 [inference: spot lights]: the cone's frame, side, near and far planes, its
    // projection, and the falloff ramps across the cone (square in 2, round in 3) and along it.
    case LIGHT_KIND_SPOT_SQUARE:
    case LIGHT_KIND_SPOT_ROUND: {
        Vec4 dir;
        Vec4 up;
        TransformDirectionBetweenFrames(self, NULL, &self->direction, &dir);
        Vu0::Q(dir) = Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(-1.0f));
        TransformDirectionBetweenFrames(self, NULL, &self->upVector, &up);
        BuildBasisFromXAndZHint(&dir, &up, &self->basis);
        BuildFrustumSideNormals(&self->basis, self->planes, self->tangentX, self->tangentY);
        Vec4& far = self->planes[4];
        Vec4& near = self->planes[5];
        for (s32 i = 0; i < 4; i++) {
            self->planes[i].w = -Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(self->worldPos), Vu0::Vec::Of(self->planes[i])));
        }
        self->planes[4] = self->basis.r[0];
        far.w = -self->range.zeroAt - Vu0::ToFloatFromGpr(Vu0::Dot(Vu0::Vec::Of(self->worldPos), Vu0::Vec::Of(self->planes[4])));
        Mat4A proj;
        Mat4A view;
        f32 ramp[2][4];
        Vu0::Q(self->planes[5]) = Vu0::MulX(Vu0::Q(self->basis.r[0]), Vu0::ScalarInGpr(-1.0f));
        near.w = LIGHT_SPOT_NEAR_DISTANCE - Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(self->worldPos), Vu0::Vec::Of(self->planes[5])));
        BuildProjectionMatrix(&proj, 1.0f / self->tangentX, 1.0f / self->tangentY, 0.0f, 0.0f, LIGHT_SPOT_NEAR_DISTANCE, self->range.zeroAt);
        BuildViewProjectionMatrix(&self->worldPos, &self->basis, &proj, &view);
        Vu0::Q(dir) = Vu0::MulX(Vu0::Q(dir), Vu0::ScalarInGpr(-1.0f));
        if (self->mode == LIGHT_KIND_SPOT_SQUARE) {
            FitUnitRampBetweenPair(&self->innerRatioX, &ramp[0][0], &ramp[1][0]);
            FitUnitRampBetweenPair(&self->innerRatioY, &ramp[0][1], &ramp[1][1]);
            ramp[0][2] = 1.0f;
            ramp[1][2] = 0.0f;
        } else {
            ramp[0][0] = 1.0f;
            ramp[1][0] = 0.0f;
            ramp[0][1] = 1.0f;
            ramp[1][1] = 0.0f;
            FitUnitRampBetweenPair(&self->innerRatioRoot, &ramp[0][2], &ramp[1][2]);
        }
        FitUnitRampBetweenPair(&self->range, &ramp[0][3], &ramp[1][3]);
        CopyWordsToWriter(&writer, VIF_UNPACK_V4_32, 2, (u32*)ramp, LIGHT_VU_MODE_DATA);
        CopyWordsToWriter(&writer, VIF_UNPACK_V3_32, 1, (u32*)&dir, LIGHT_VU_SPOT_DIRECTION);
        CopyWordsToWriter(&writer, VIF_UNPACK_V4_32, 4, (u32*)&view, LIGHT_VU_SPOT_VIEW);
        WriteVifMscal(&writer, g_spotLightProgram);
        break;
    }
    }
    WriteVifFlushE(&writer);
    DetachPacketBuffer(&writer, &self->packetSize, NULL);
}

// Sets the light's mode; the directional mode (0) forces its group on, the others clear the
// group mode; then rebuilds the shape and bounds.
void SetLightKind(Light* self, s32 mode)
{
    self->mode = mode;
    if (mode == LIGHT_KIND_DIRECTIONAL) {
        self->flags = (self->flags & ~PLACED_FLAG_GROUP_MODE_MASK) | PLACED_FLAG_GROUP_FORCE_ON;
    } else {
        self->flags &= ~PLACED_FLAG_GROUP_MODE_MASK;
    }
    RefreshLightShape(self);
    UpdateLightBounds(self);
}

// Stores the color (in HSV) and rebuilds the shape.
void SetLightColor(Light* self, Vec4* src)
{
    self->hsv = *src;
    RefreshLightShape(self);
}

// Sets the second level and rebuilds the shape.
void SetLightSecondLevel(Light* self, f32 level)
{
    self->secondLevel = level;
    RefreshLightShape(self);
}

// Sets the third level and rebuilds the shape.
void SetLightThirdLevel(Light* self, f32 level)
{
    self->thirdLevel = level;
    RefreshLightShape(self);
}

// Sets the first angle and rebuilds the shape.
void SetLightFirstAngle(Light* self, f32 angle)
{
    self->firstAngle = angle;
    RefreshLightShape(self);
}

// Sets the second angle and rebuilds the shape.
void SetLightSecondAngle(Light* self, f32 angle)
{
    self->secondAngle = angle;
    RefreshLightShape(self);
}

// Sets the third angle and rebuilds the shape.
void SetLightThirdAngle(Light* self, f32 angle)
{
    self->thirdAngle = angle;
    RefreshLightShape(self);
}

// Stores the direction as given and its negated unit vector (the Z axis when it is too short),
// then rebuilds the shape and bounds.
void SetLightDirection(Light* self, Vec4* dir)
{
    self->givenDirection = *dir;
    u128 dirQ = Vu0::Q(*dir);
    f32 len = Vu0::ToFloat(Vu0::Length(dirQ));
    if (len > LIGHT_EPSILON) {
        Vec4 invNegLen;
        Vu0::Q(invNegLen) = Vu0::FromFloat(-1.0f / len);
        Vu0::Q(self->direction) = Vu0::MulX(dirQ, Vu0::Q(invNegLen));
    } else {
        self->direction = g_unitZVector;
    }
    RefreshLightShape(self);
    UpdateLightBounds(self);
}

// Sets whether the light is dynamic and rebuilds the shape when that changed.
void SetLightValue(Light* self, s32 value)
{
    if (value != self->value) {
        self->value = value;
        RefreshLightShape(self);
    }
}

// Copies the falloff range in and rebuilds the shape and bounds.
void SetLightRange(Light* self, LightFalloff* src)
{
    self->range = *src;
    RefreshLightShape(self);
    UpdateLightBounds(self);
}

// Sets the outer angle and recomputes the tangents, shape and bounds.
void SetLightOuterAngle(Light* self, f32 angle)
{
    self->outerAngle = angle;
    UpdateLightTangents(self);
    RefreshLightShape(self);
    UpdateLightBounds(self);
}

// Sets the inner angle and recomputes the tangents and shape.
void SetLightInnerAngle(Light* self, f32 angle)
{
    self->innerAngle = angle;
    UpdateLightTangents(self);
    RefreshLightShape(self);
}

// Stores the up vector (the spot's roll) and rebuilds the shape and bounds.
void SetLightUpVector(Light* self, Vec4* src)
{
    self->upVector = *src;
    RefreshLightShape(self);
    UpdateLightBounds(self);
}

// Recomputes the light's constants from its outer and inner angles (limited to 175 and to
// the outer; the half-angle tangents, the inner-to-outer ratio and its square root).
void UpdateLightTangents(Light* self)
{
    f32 outer = ClampBetween(self->outerAngle, 0.0f, 175.0f);
    f32 inner = ClampBetween(self->innerAngle, 0.0f, outer);
    f32 outerTangent = Tangent(outer * HALF_RADIANS_PER_DEGREE);
    self->tangentY = outerTangent;
    self->tangentX = outerTangent;
    f32 innerTangent = Tangent(inner * HALF_RADIANS_PER_DEGREE);
    self->innerRatioX.fullAt = innerTangent / self->tangentX;
    self->innerRatioY.fullAt = innerTangent / self->tangentY;
    self->innerRatioY.zeroAt = self->innerRatioX.zeroAt = 1.0f;
    self->innerRatioRoot.fullAt = Fpu::Sqrt(self->innerRatioX.fullAt);
    self->innerRatioRoot.zeroAt = 1.0f;
}

// Updates the mask of the visibility areas a dynamic light reaches: all of them for a
// directional light (kind 0), those within range.zeroAt of a point light (kind 1), and for a spot
// light (kinds 2 and 3) those within the sphere that encloses its cone (center half way along
// the axis).
void UpdateLightBounds(Light* self)
{
    if (self->value == 0) {
        return;
    }
    switch (self->mode) {
    case LIGHT_KIND_DIRECTIONAL:
        self->mask = LIGHT_ALL_AREAS_MASK;
        break;
    case LIGHT_KIND_POINT:
        QueryVisibilityAreaMask(self->world->visibilityAreaTree, self->range.zeroAt, &self->worldPos, &self->mask);
        break;
    case LIGHT_KIND_SPOT_SQUARE:
    case LIGHT_KIND_SPOT_ROUND: {
        Vec4 apex;
        Vec4 rim;
        Vec4 offset;
        Vec4 center;
        Vu0::Q(apex) = Vu0::FromFloats(0.0f, 0.0f, self->range.zeroAt * 0.5f);
        f32 tangent = Tangent(self->outerAngle * HALF_RADIANS_PER_DEGREE);
        Vu0::Q(rim) = Vu0::FromFloats(tangent * self->range.zeroAt, 0.0f, self->range.zeroAt);
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(rim), Vu0::Q(apex));
        f32 radius = Vu0::ToFloatFromGpr(Vu0::Length(Vu0::Q(offset)));
        Vu0::Q(offset) = Vu0::MulX(Vu0::Q(self->axis), Vu0::Scalar(self->range.zeroAt * 0.5f));
        Vu0::Q(center) = Vu0::Add(Vu0::Q(self->worldPos), Vu0::Q(offset));
        QueryVisibilityAreaMask(self->world->visibilityAreaTree, radius, &center, &self->mask);
        break;
    }
    }
}

// Sets both the second and the third level to level.
void SetLightOuterLevels(Light* self, f32 level)
{
    SetLightSecondLevel(self, level);
    SetLightThirdLevel(self, level);
}

// Writes the second level into *level.
void GetLightSecondLevel(Light* self, f32* level)
{
    *level = self->secondLevel;
}

// Takes a color as RGB (0..255), converts it to HSV and sets it as the light's color.
void SetLightColorRgb(Light* self, ColorQuad* rgb)
{
    Vec4 hsv;
    ConvertRgb255ToHsv255(rgb, &hsv.x);
    SetLightColor(self, &hsv);
}

// Writes the light's color, stored as HSV, into out as RGB (0..255).
void GetLightColorRgb(Light* self, f32* rgb)
{
    ConvertHsv255ToRgb255((ColorQuad*)&self->hsv, rgb);
}
