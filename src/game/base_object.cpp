// SPDX-License-Identifier: CC0-1.0
// The methods of BaseObject, the root of every object class, with its callbacks, properties and script
// events; then the lights.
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

#define LIGHT_EPSILON 0.0001f           // below this an angle, a level or a length counts as zero
#define LIGHT_SPOT_NEAR_DISTANCE 50.0f  // a spot light's near plane
#define LIGHT_SPOT_MAX_ANGLE 175.0f
#define LIGHT_ALL_AREAS_MASK 0x0FFFFFFF // every visibility area
#define LEVEL_255_TO_UNIT 0.003921569f  // 1 / 255

// Where a light's packet puts what its microprogram needs, in the vertex packet's area for the pass:
// the color, the two quadwords of the tones' lines, then what its kind needs.
#define LIGHT_VU_COLOR VERTEX_PACKET_PASS_ADDR
#define LIGHT_VU_FALLOFF_LINES (VERTEX_PACKET_PASS_ADDR + 1)
#define LIGHT_VU_MODE_DATA (VERTEX_PACKET_PASS_ADDR + 3)
#define LIGHT_VU_POINT_POSITION (LIGHT_VU_MODE_DATA + 1)
#define LIGHT_VU_SPOT_DIRECTION (LIGHT_VU_MODE_DATA + 2)
#define LIGHT_VU_SPOT_VIEW (LIGHT_VU_MODE_DATA + 3)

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

// Puts the object into its parent's list, or the world's when it has no parent; it attaches there when
// the parent is attached.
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
        void (*postLoad)(BaseObject*) = self->desc->postLoad;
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
        PlacedObject* next = node->parent;
        void* list;
        if (next) {
            list = &next->children;
        } else {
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

// The object's attached property.
void GetObjectAttached(BaseObject* self, s32* attached)
{
    *attached = IsObjectAttached(self);
}

// Creates a copy of the object, with the same id, under a parent.
BaseObject* CreateObjectCopy(BaseObject* self, World* world, PlacedObject* parent)
{
    BaseObject* copy = CreateTypedRecord(self->desc->head.id, world, parent, self->id, -1);
    copy->desc->cloneFrom(copy, self);
    return copy;
}

// A plain object has no children to copy.
void CloneObject(BaseObject* self, BaseObject* src)
{
    self->desc->copyFrom(self, src);
}

// Makes the object a copy of another: its custom properties, script scope, own fields, id and alias.
void CopyObjectData(BaseObject* self, BaseObject* src)
{
    if (src->customProperties) {
        ScriptBindingList* properties = NewScriptBindingList();
        CopyScriptBindingList(src->customProperties, properties);
        self->customProperties = properties;
        AddScriptRootList(&g_scriptCollector, properties);
    }
    const BaseObjectDescriptor* desc = src->desc;
    World* world = self->world;
    CopyMemory((u8*)self + sizeof(BaseObject), (u8*)src + sizeof(BaseObject), desc->size - sizeof(BaseObject));
    ObjectList* hashList = GetHashedSlot(world, self->id);
    RemoveFromList(hashList, self);
    hashList = GetHashedSlot(world, src->id);
    AppendToList(hashList, self);
    self->id = src->id;
    if (src->scriptScope) {
        ScriptCollector* collector = &g_scriptCollector;
        SetScriptSweepStart(collector);
        ScriptScope* scopeCopy = NewScriptScope();
        CopyScriptScope(src->scriptScope, scopeCopy);
        self->scriptScope = scopeCopy;
        AddScriptRootScope(collector, scopeCopy);
    }
    self->alias = src->alias;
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
void SendObjectNotification(BaseObject* self, s32 kind, void* payload)
{
    if (self->desc->handleNotification) {
        self->desc->handleNotification(self, kind, payload);
    }
    // A callback may remove itself.
    ObjectCallback* node = self->callbacks;
    while (node) {
        void* ctx = node->ctx;
        NotificationFn fn = node->fn;
        node = node->next;
        fn(ctx, kind, payload);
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
    if (self->id == id || (self->alias && self->alias->id == id)) {
        return 1;
    }
    return 0;
}

// The id of the object's group, or OBJECT_ID_NONE.
s32 GetAliasId(BaseObject* self)
{
    ObjectAlias* alias = self->alias;
    if (alias) {
        return alias->id;
    }
    return OBJECT_ID_NONE;
}

// The id others find the object by: its group's, or else its own.
s32 GetEffectiveObjectId(BaseObject* self)
{
    if (self->alias) {
        return self->alias->id;
    }
    return self->id;
}

// The object's group property.
void GetObjectAliasId(BaseObject* self, s32* aliasId)
{
    *aliasId = GetAliasId(self);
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
        ScriptCell* arg = args;
        ScriptCell* param = handler->params->next;
        do {
            result = DefineScriptVariable(scope, param->value.i, &arg->value);
            arg = arg->next;
            param = param->next;
        } while (arg);
    }
    result = EvalScriptBody(handler->body, scope);
}

// Whether to drop an event. An update is dropped while the object's timer between updates runs; entering or
// leaving the world's lists, and the start or end of a touch, when the same is already queued; and
// entering cancels a queued leaving, or the other way around.
s32 SuppressScriptEvent(BaseObject* self, s32 event, s32 argCount, void* args)
{
    s32** argList = (s32**)args;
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
        if (call->code == (void*)RunScriptEventHandler && call->arg == self) {
            if (call->secondArg == event) {
                if (event >= SCRIPT_EVENT_AFTER_TOUCH) {
                    return 1;
                } else if (event >= SCRIPT_EVENT_TOUCH_START) {
                    // Only the same touch counts.
                    s32* other = argList[0];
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
    s32 argList;
    if (!self->scriptScope || LookupScriptVariable(self->scriptScope, event, 1, &handler) == 0) {
        return;
    }
    SetScriptSweepStart(&g_scriptCollector);
    if (SuppressScriptEvent(self, event, argCount, args) == 0) {
        if (argCount != 0) {
            handler = BuildScriptListFromValues(
                argCount, &g_propertyRegistry.eventArgKinds[g_scriptEventArgKindOffsets[event] + 1], (void**)args);
            argList = (s32)handler.p;
        } else {
            argList = 0;
        }
        AppendQueuedCall(self->world, (void*)RunScriptEventHandler, self, event, argList);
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
void SetCustomObjectPropertyPair(BaseObject* self, s32 key, void* src)
{
    ScriptValue value;
    ScriptFloatPair* payload = AcquirePairPayload();
    *payload = *(ScriptFloatPair*)src;
    SetScriptValuePair(&value, payload);
    SetCustomObjectProperty(self, key, &value);
}

// Sets one of the object's custom properties to an integer, whatever the word stands for.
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

// Sets up a light: directional, 200 to 2000 far, 60 degrees wide.
void InitLight(Light* self)
{
    self->flags = (self->flags & ~PLACED_FLAG_GROUP_MODE_MASK) | PLACED_FLAG_GROUP_FORCE_ON;
    self->kind = LIGHT_KIND_DIRECTIONAL;
    self->direction = g_unitZVector;
    self->upVector = g_unitYVector;
    self->range.fullAt = 200.0f;
    self->range.zeroAt = 2000.0f;
    self->midAngle = 240.0f;
    self->brightAngle = 180.0f;
    self->darkAngle = 180.0f;
    self->outerAngle = 60.0f;
    UpdateLightConeTangents(self);
    InitPlacedObject(self);
}

// A light's packet and the areas it reaches follow its world frame.
void ComputeLightWorldFrame(Light* self)
{
    ComputePlacedObjectWorldFrame(self);
    RebuildLightPacket(self);
    UpdateLightBounds(self);
}

// Takes the light off the world's list.
void RemoveLightFromWorldList(Light* self)
{
    RemoveFromList(&self->world->lights, self);
    NoteStaticLightChange(self);
}

// Puts the light on the world's list.
void AddLightToWorldList(Light* self)
{
    AppendToList(&self->world->lights, self);
    void (*recomputeFrame)(BaseObject*) = self->desc->recomputeFrame;
    if (recomputeFrame) {
        recomputeFrame(self);
    }
}

// The light entered the live tree.
void RegisterLight(Light* self)
{
    RegisterPlacedObject(self);
    AddLightToWorldList(self);
}

// The light left the live tree.
void UnregisterLight(Light* self)
{
    UnregisterPlacedObject(self);
    RemoveLightFromWorldList(self);
}

// Makes the light a copy of another. It keeps its own place in the world's list, and leaves the list for the
// copy when it turns static or dynamic, so that what it lit is lit again.
void CopyLight(Light* self, Light* other)
{
    s32 changed = IsObjectAttached(self) && self->dynamic != other->dynamic;
    if (changed) {
        RemoveLightFromWorldList(self);
    }
    LightListLink keep = self->listLink;
    CopyPlacedObject(self, other);
    self->listLink = keep;
    if (changed) {
        AddLightToWorldList(self);
    }
}

// The line y = intercept + slope * x through two points; level at y0 when the x's are the same.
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

// The curve y = offset + scale / x through two points; level at y0 when there is none.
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

// The line of a falloff: 1 at fullAt, 0 at zeroAt.
void FitUnitRampBetweenPair(LightFalloff* self, f32* intercept, f32* slope)
{
    FitLineThroughPoints(self->fullAt, 1.0f, self->zeroAt, 0.0f, intercept, slope);
}

// The line of a tone between two angles in degrees, each with its level from 0 to 255: over cos + cos^3 of
// half the angle, which the lighting microprograms compute.
void FitLineThroughAngleSamples(f32 angle0, f32 level0, f32 angle1, f32 level1, f32* intercept, f32* slope)
{
    f32 sample0 = Cosine(angle0 * HALF_RADIANS_PER_DEGREE);
    sample0 += sample0 * sample0 * sample0;
    f32 sample1 = Cosine(angle1 * HALF_RADIANS_PER_DEGREE);
    sample1 += sample1 * sample1 * sample1;
    FitLineThroughPoints(sample0, level0 * LEVEL_255_TO_UNIT, sample1, level1 * LEVEL_255_TO_UNIT, intercept, slope);
}

// Has what a static light reaches collect its lights again.
void NoteStaticLightChange(Light* self)
{
    if (self->dynamic == 0) {
        g_lightingChangeFrame = g_frameCount;
    }
}

// Rebuilds the packet that lights a batch, and the spot's volume, after any change.
void RebuildLightPacket(Light* self)
{
    VifWriter writer;
    NoteStaticLightChange(self);
    if (self->brightAngle > LIGHT_EPSILON && self->hsv.z > LIGHT_EPSILON) {
        self->brightestTone = LIGHT_TONE_BRIGHT;
    } else if (self->midAngle > LIGHT_EPSILON && self->midLevel > LIGHT_EPSILON) {
        self->brightestTone = LIGHT_TONE_MID;
    } else {
        self->brightestTone = LIGHT_TONE_DARK;
    }

    // The color at full strength; the bright tone's level carries its value.
    UsePacketBufferMemory(&writer, LIGHT_PACKET_CAPACITY, self->packet);
    Vec4 color;
    if (self->hsv.z > LIGHT_EPSILON) {
        ConvertHsv255ToRgb255((ColorQuad*)&self->hsv, (f32*)&color);
        Vu0::Q(color) = Vu0::MulX(Vu0::Q(color), Vu0::Scalar(1.0f / self->hsv.z));
    } else {
        Vu0::Q(color) = Vu0::Zero();
    }
    CopyWordsToWriter(&writer, VIF_UNPACK_V4_32, 1, (u32*)&color, LIGHT_VU_COLOR);

    // The tones' lines, dark, middle and bright: the slopes, then the intercepts.
    f32 fit[2][4];
    FitLineThroughAngleSamples(self->brightAngle, 0.0f, 0.0f, self->hsv.z, &fit[1][2], &fit[0][2]);
    FitLineThroughAngleSamples(self->midAngle, 0.0f, 0.0f, self->midLevel, &fit[1][1], &fit[0][1]);
    FitLineThroughAngleSamples(360.0f - self->darkAngle, 0.0f, 360.0f, self->darkLevel, &fit[1][0], &fit[0][0]);
    CopyWordsToWriter(&writer, VIF_UNPACK_V4_32, 2, (u32*)fit, LIGHT_VU_FALLOFF_LINES);

    switch (self->kind) {
    case LIGHT_KIND_DIRECTIONAL: {
        Vec4 dir;
        TransformDirectionBetweenFrames(self, NULL, &self->direction, &dir);
        CopyWordsToWriter(&writer, VIF_UNPACK_V3_32, 1, (u32*)&dir, LIGHT_VU_MODE_DATA);
        WriteVifMscal(&writer, g_directionalLightProgram);
        break;
    }
    case LIGHT_KIND_POINT: {
        f32 reciprocal[4];
        FitReciprocalThroughPoints(&reciprocal[0], &reciprocal[1], self->range.fullAt, 1.0f, self->range.zeroAt, 0.0f);
        CopyWordsToWriter(&writer, VIF_UNPACK_V2_32, 1, (u32*)reciprocal, LIGHT_VU_MODE_DATA);
        CopyWordsToWriter(&writer, VIF_UNPACK_V3_32, 1, (u32*)&self->worldPos, LIGHT_VU_POINT_POSITION);
        WriteVifMscal(&writer, g_pointLightProgram);
        break;
    }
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
        far.w = -self->range.zeroAt - Vu0::ToFloatFromGpr(Vu0::Dot(Vu0::Vec::Of(self->worldPos),
                                                                   Vu0::Vec::Of(self->planes[4])));
        Mat4A proj;
        Mat4A view;
        f32 ramp[2][4];
        Vu0::Q(self->planes[5]) = Vu0::MulX(Vu0::Q(self->basis.r[0]), Vu0::ScalarInGpr(-1.0f));
        near.w = LIGHT_SPOT_NEAR_DISTANCE - Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(self->worldPos),
                                                                  Vu0::Vec::Of(self->planes[5])));
        BuildProjectionMatrix(&proj, 1.0f / self->tangentX, 1.0f / self->tangentY, 0.0f, 0.0f,
                              LIGHT_SPOT_NEAR_DISTANCE, self->range.zeroAt);
        BuildViewProjectionMatrix(&self->worldPos, &self->basis, &proj, &view);
        Vu0::Q(dir) = Vu0::MulX(Vu0::Q(dir), Vu0::ScalarInGpr(-1.0f));
        if (self->kind == LIGHT_KIND_SPOT_SQUARE) {
            FitUnitRampBetweenPair(&self->squareFalloffX, &ramp[0][0], &ramp[1][0]);
            FitUnitRampBetweenPair(&self->squareFalloffY, &ramp[0][1], &ramp[1][1]);
            ramp[0][2] = 1.0f;
            ramp[1][2] = 0.0f;
        } else {
            ramp[0][0] = 1.0f;
            ramp[1][0] = 0.0f;
            ramp[0][1] = 1.0f;
            ramp[1][1] = 0.0f;
            FitUnitRampBetweenPair(&self->roundFalloff, &ramp[0][2], &ramp[1][2]);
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

// Sets the light's kind. A directional light lights everything, so it never sleeps with its group.
void SetLightKind(Light* self, s32 kind)
{
    self->kind = kind;
    if (kind == LIGHT_KIND_DIRECTIONAL) {
        self->flags = (self->flags & ~PLACED_FLAG_GROUP_MODE_MASK) | PLACED_FLAG_GROUP_FORCE_ON;
    } else {
        self->flags &= ~PLACED_FLAG_GROUP_MODE_MASK;
    }
    RebuildLightPacket(self);
    UpdateLightBounds(self);
}

// Sets the light's color, given in HSV.
void SetLightColor(Light* self, Vec4* hsv)
{
    self->hsv = *hsv;
    RebuildLightPacket(self);
}

// Sets the middle tone's level.
void SetLightMidLevel(Light* self, f32 level)
{
    self->midLevel = level;
    RebuildLightPacket(self);
}

// Sets the dark tone's level.
void SetLightDarkLevel(Light* self, f32 level)
{
    self->darkLevel = level;
    RebuildLightPacket(self);
}

// Sets the bright tone's width.
void SetLightBrightAngle(Light* self, f32 angle)
{
    self->brightAngle = angle;
    RebuildLightPacket(self);
}

// Sets the middle tone's width.
void SetLightMidAngle(Light* self, f32 angle)
{
    self->midAngle = angle;
    RebuildLightPacket(self);
}

// Sets the dark tone's width.
void SetLightDarkAngle(Light* self, f32 angle)
{
    self->darkAngle = angle;
    RebuildLightPacket(self);
}

// Sets the direction the light shines in; it keeps the opposite, toward the light.
void SetLightDirection(Light* self, Vec4* dir)
{
    self->propertyDirection = *dir;
    u128 dirQ = Vu0::Q(*dir);
    f32 len = Vu0::ToFloat(Vu0::Length(dirQ));
    if (len > LIGHT_EPSILON) {
        Vu0::Q(self->direction) = Vu0::MulX(dirQ, Vu0::Scalar(-1.0f / len));
    } else {
        self->direction = g_unitZVector;
    }
    RebuildLightPacket(self);
    UpdateLightBounds(self);
}

// Sets whether the light moves or changes.
void SetLightDynamic(Light* self, s32 dynamic)
{
    if (dynamic != self->dynamic) {
        self->dynamic = dynamic;
        RebuildLightPacket(self);
    }
}

// Sets the distances the light is full to and reaches zero at.
void SetLightRange(Light* self, LightFalloff* range)
{
    self->range = *range;
    RebuildLightPacket(self);
    UpdateLightBounds(self);
}

// Sets the spot's angle.
void SetLightOuterAngle(Light* self, f32 angle)
{
    self->outerAngle = angle;
    UpdateLightConeTangents(self);
    RebuildLightPacket(self);
    UpdateLightBounds(self);
}

// Sets the angle the spot is at full strength within.
void SetLightInnerAngle(Light* self, f32 angle)
{
    self->innerAngle = angle;
    UpdateLightConeTangents(self);
    RebuildLightPacket(self);
}

// Sets the vector that turns the square spot about its axis.
void SetLightUpVector(Light* self, Vec4* up)
{
    self->upVector = *up;
    RebuildLightPacket(self);
    UpdateLightBounds(self);
}

// Works the spot's tangents and falloffs out from its two angles.
void UpdateLightConeTangents(Light* self)
{
    f32 outer = ClampBetween(self->outerAngle, 0.0f, LIGHT_SPOT_MAX_ANGLE);
    f32 inner = ClampBetween(self->innerAngle, 0.0f, outer);
    f32 outerTangent = Tangent(outer * HALF_RADIANS_PER_DEGREE);
    self->tangentY = outerTangent;
    self->tangentX = outerTangent;
    f32 innerTangent = Tangent(inner * HALF_RADIANS_PER_DEGREE);
    self->squareFalloffX.fullAt = innerTangent / self->tangentX;
    self->squareFalloffY.fullAt = innerTangent / self->tangentY;
    self->squareFalloffY.zeroAt = self->squareFalloffX.zeroAt = 1.0f;
    self->roundFalloff.fullAt = Fpu::Sqrt(self->squareFalloffX.fullAt);
    self->roundFalloff.zeroAt = 1.0f;
}

// Finds the visibility areas a dynamic light reaches: every one when directional, else those its range or a
// sphere around the spot's cone reaches into.
void UpdateLightBounds(Light* self)
{
    if (self->dynamic == 0) {
        return;
    }
    switch (self->kind) {
    case LIGHT_KIND_DIRECTIONAL:
        self->areaMask = LIGHT_ALL_AREAS_MASK;
        break;
    case LIGHT_KIND_POINT:
        QueryVisibilityAreaMask(self->world->visibilityAreaTree, self->range.zeroAt, &self->worldPos, &self->areaMask);
        break;
    case LIGHT_KIND_SPOT_SQUARE:
    case LIGHT_KIND_SPOT_ROUND: {
        Vec4 middle;       // the sphere's center and the cone's rim, in the spot's frame
        Vec4 rim;
        Vec4 offset;
        Vec4 center;
        Vu0::Q(middle) = Vu0::FromFloats(0.0f, 0.0f, self->range.zeroAt * 0.5f);
        f32 tangent = Tangent(self->outerAngle * HALF_RADIANS_PER_DEGREE);
        Vu0::Q(rim) = Vu0::FromFloats(tangent * self->range.zeroAt, 0.0f, self->range.zeroAt);
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(rim), Vu0::Q(middle));
        f32 radius = Vu0::ToFloatFromGpr(Vu0::Length(Vu0::Q(offset)));
        Vu0::Q(offset) = Vu0::MulX(Vu0::Q(self->axis), Vu0::Scalar(self->range.zeroAt * 0.5f));
        Vu0::Q(center) = Vu0::Add(Vu0::Q(self->worldPos), Vu0::Q(offset));
        QueryVisibilityAreaMask(self->world->visibilityAreaTree, radius, &center, &self->areaMask);
        break;
    }
    }
}

// Sets the levels of the middle and the dark tone together.
void SetLightMidAndDarkLevels(Light* self, f32 level)
{
    SetLightMidLevel(self, level);
    SetLightDarkLevel(self, level);
}

// The light's middle level property.
void GetLightMidLevel(Light* self, f32* level)
{
    *level = self->midLevel;
}

// Sets the light's color, given in RGB from 0 to 255.
void SetLightColorRgb(Light* self, ColorQuad* rgb)
{
    Vec4 hsv;
    ConvertRgb255ToHsv255(rgb, &hsv.x);
    SetLightColor(self, &hsv);
}

// The light's color in RGB, from 0 to 255.
void GetLightColorRgb(Light* self, f32* rgb)
{
    ConvertHsv255ToRgb255((ColorQuad*)&self->hsv, rgb);
}
