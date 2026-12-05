// SPDX-License-Identifier: CC0-1.0
// Class 0x01, the root of every object class (descriptor g_objectClass, 0x34 bytes), and the
// class descriptor every object points to. Written for this project from what retail's code
// does (config/us/classes.tsv, docs/DISC.md "Objects").
//
// The fields are the ones the class's own methods (src/main/base_object.cpp, pose_source.cpp) and its
// subclasses read; 0x0C, 0x10 and 0x24 stay padding until a reader names them.
#ifndef BASE_OBJECT_H
#define BASE_OBJECT_H

#include "common.h"

struct BaseObject;
struct World;     // the world, class 0x6C (include/world.h): the level every object lives in

// A list (SetListLinkOffset sets the offset, AppendToList appends, RemoveFromList removes): the
// first and the last element, and the offset inside an element of its link, the element's
// next and previous ones.
struct ObjectList {
    void* head;     // 0x00
    void* tail;     // 0x04
    s32 offset;     // 0x08
};

// An entry of an object's callback list (+0x28): slot 23 (AddObjectListener) adds one that calls
// the listener's slot 13 with the listener as context; slot 14 (SendObjectNotification) calls each.
struct ObjectCallback {
    void (*fn)(void* ctx, s32 kind, void* arg);    // 0x00
    void* ctx;                                      // 0x04
    u8 pad08[0x10 - 0x08];
    ObjectCallback* next;                               // 0x10
};

// The record at +0x30: another id the object answers to (MatchesObjectId, GetEffectiveObjectId).
struct ObjectAlias {
    u8 pad00[4];
    s32 id;         // 0x04
};

// A class descriptor (tools/classes.py): parent, id, flags, object size, then the method slots.
// Slot n is at 0x10 + 4n. Each slot is named for what its methods do (config/us/classes.tsv
// lists every class's methods, config/names/ their evidence). The types are those of class
// 0x01's own methods (and 0x02's where 0x01 has none); a slot no matched method fixes stays
// `void*`.
struct BaseObjectDescriptor {
    const void* parent;                     // 0x00: the parent class's descriptor
    s32 id;                                 // 0x04
    u32 flags;                              // 0x08: 0x100 a group of objects (class 0x53)
    s32 size;                               // 0x0C
    void (*init)(BaseObject* self);                 // 0x10: slot 0, set up a new object: runs slots 1 and 2 (InitObject; InitPlacedObject and 105 overrides)
    void (*applyClassDefaults)(BaseObject* self);   // 0x14: slot 1, apply the class's entries of g_classPropertyLists (ApplyObjectClassDefaults, no override)
    void (*addToParent)(BaseObject* self);          // 0x18: slot 2, into the parent's list, the world's at the top; runs slot 4 when attached (AddObjectToParentList)
    void (*removeFromParent)(BaseObject* self);     // 0x1C: slot 3, out of the parent's list; runs slot 5 when attached (RemoveObjectFromParentList; class 0x46: AddToWorldQueue)
    void (*attach)(BaseObject* self);               // 0x20: slot 4, entered the live tree: runs slot 6, then slot 14 with kind 1 (AttachObject, AttachPlacedObject)
    void (*detach)(BaseObject* self);               // 0x24: slot 5, left the live tree: runs slot 7, then slot 14 with kind 2 (DetachObject, DetachPlacedObject)
    void (*registerInWorld)(BaseObject* self);      // 0x28: slot 6, into the world's lists (RegisterObject is empty; RegisterPlacedObject and 20 overrides)
    void (*unregisterFromWorld)(BaseObject* self);  // 0x2C: slot 7, out of the world's lists (UnregisterObject is empty; UnregisterPlacedObject and 22 overrides)
    void (*cloneFrom)(BaseObject* self, BaseObject* src);  // 0x30: slot 8, copy src through slot 9 (CloneObject; ClonePlacedObject clones the children too); CreateObjectCopy calls it
    void (*copyFrom)(BaseObject* self, BaseObject* src);   // 0x34: slot 9, copy src's data (CopyObjectData, CopyPlacedObject and 39 overrides)
    void (*load)(BaseObject* self, void* stream);   // 0x38: slot 10, load from the level stream (LoadObjectProperties, LoadPlacedObject and 54 overrides)
    void* m0B;                              // 0x3C: slot 11, 0 in every class
    void* m0C;                              // 0x40: slot 12, 0 in every class
    void (*handleNotification)(BaseObject* self, s32 kind, void* arg);  // 0x44: slot 13, told of something (HandlePlacedObjectNotification and 35 overrides)
    void (*sendNotification)(BaseObject* self, s32 kind, void* arg);    // 0x48: slot 14, run its own slot 13, then the callbacks and listeners (SendObjectNotification, SendColliderNotification)
    void (*postLoad)(BaseObject* self);             // 0x4C: slot 15, after loading: resolve ids to objects (PostLoadPlacedObject, Resolve*Links); may be 0
    void (*start)(BaseObject* self);                // 0x50: slot 16, start: script event 0 (StartObject, StartPlacedObject and 83 overrides)
    void (*update)(BaseObject* self, f32 dt);       // 0x54: slot 17, every frame (UpdatePlacedObject and 67 overrides)
    void (*recomputeFrame)(BaseObject* self);       // 0x58: slot 18, after the position, rotation or rates change: runs slot 19 (RecomputePlacedObjectFrame)
    void (*computeWorldFrame)(BaseObject* self);    // 0x5C: slot 19, the world position and matrix from the parent's frame (ComputePlacedObjectWorldFrame)
    void (*setFrozen)(BaseObject* self, s32 on);    // 0x60: slot 20, stop or restore the velocity and spin (SetPlacedObjectFrozen)
    void (*reparent)(BaseObject* self, BaseObject* other);     // 0x64: slot 21, make other the parent: slot 3, then slot 2 (ReparentObject)
    void (*reframe)(BaseObject* self, BaseObject* other);      // 0x68: slot 22, convert the position, rotation and rates from other's frame (ReframePlacedObject)
    void (*addListener)(BaseObject* self, BaseObject* other);  // 0x6C: slot 23, call other's slot 13 on each notification (AddObjectListener)
    void (*removeListener)(BaseObject* self, BaseObject* other);  // 0x70: slot 24, let go of other (RemoveObjectListener)
    void (*addCallback)(BaseObject* self, void* fn, void* ctx);    // 0x74: slot 25 (AddObjectCallback)
    void (*removeCallback)(BaseObject* self, void* fn, void* ctx); // 0x78: slot 26 (RemoveObjectCallback)
    union {
        void (*receiveMessage)(BaseObject* self, void* message);  // 0x7C: slot 27, receive a message (classes 0x77 to 0x7A: SendRecordMemberMessage, BroadcastMessageToMembers, ...)
        void (*move)(BaseObject* self, f32 dt, s32 flag);  // 0x7C: in placed objects the slot holds the mover (MovePlacedObject and its overrides)
    };
};

// A class descriptor that is only a head (tools/classes.py's `head`): the parent's descriptor
// and the class id, no size and no methods (classes 0x92 and 0x93; the root, g_classRoot, is one
// of zeros).
struct ClassHead {
    const void* parent;                     // 0x00
    s32 id;                                 // 0x04
};

struct BaseObject {
    const BaseObjectDescriptor* desc;     // 0x00
    void* keyedList;        // 0x04: a 4-byte block NewKeyedList makes (EnsureKeyedList); copied through CopyKeyedList by slot 9
    s32 id;                 // 0x08: the object's id (MatchesObjectId)
    u32 f0C;                // 0x0C: no reader found (HasObjectEventFlags, reads ObjectEvent::eventFlags at 0x0C, not this)
    u8 pad10[0x14 - 0x10];
    World* world;             // 0x14
    BaseObject* parent;            // 0x18
    BaseObject* next;              // 0x1C: the link in the parent's list of children (PlacedObject::children)
    BaseObject* prev;              // 0x20
    BaseObject* nextById;          // 0x24: the next in its bucket of World::objectsById (GatherObjectsById walks them)
    ObjectCallback* callbacks;  // 0x28: slot 14 calls each
    void* scriptScope;      // 0x2C: looked up by TriggerScriptEvent, copied through CopyScriptScope
    ObjectAlias* alias;         // 0x30
};

typedef char check_BaseObject[sizeof(BaseObject) == 0x34 ? 1 : -1];
typedef char check_Desc01[sizeof(BaseObjectDescriptor) == 0x80 ? 1 : -1];

#endif
