// SPDX-License-Identifier: CC0-1.0
// Class 0x01, the root of every object class (descriptor g_objectClass, 0x34 bytes), and the
// class descriptor every object points to. Written for this project from what the game's code
// does (docs/DISC.md "Objects").
//
// The fields are the ones the class's own methods (src/game/base_object.cpp, pose_source.cpp) and its
// subclasses read; 0x0C, 0x10 and 0x24 stay padding until a reader names them.
#ifndef BASE_OBJECT_H
#define BASE_OBJECT_H

#include "common.h"
struct KeyedScriptValueList; // script_value.h
struct ScriptScope;     // script_builtin.h

struct BaseObject;
struct World;     // the world, class 0x6C (include/world.h): the level every object lives in

// A list (SetListLinkOffset sets the offset, AppendToList appends, RemoveFromList removes): the
// first and the last element, and the offset inside an element of its link, the element's
// next and previous ones. Generic by design: one set of functions (object_list.cpp, the walk
// frames of list_iter.h) serves every list through the offset it is given at run time, and the
// lists hold elements of more than thirty kinds (objects, colliders, attachments, active-set
// items, aim spots, pool records, ...), so its ends stay `void*`; each owner's comment names what
// its list holds, and a walk takes its elements as that type (NextInList<T>, list_walk.h).
struct ObjectList {
    void* head;     // the first element, of whatever kind the list holds
    void* tail;     // the last
    s32 offset;
};

// An item's link in an ObjectList (ObjectList::offset bytes into the item): the next and the
// previous item (ClearListLinks, GetListLinks), of the kind the list holds. Generic as the list
// is; an element that keeps its link across a copy declares it as a typed or word view of its own
// (AttachmentListLink, ObjectListLink, AgentListLink).
struct ListLink {
    void* next;     // the next item, of whatever kind the list holds
    void* prev;     // the previous one
};

// An entry of an object's callback list (+0x28): the add-listener method (AddObjectListener) adds
// one that calls the listener's notification handler with the listener as context; the
// send-notification method (SendObjectNotification) calls each. A function and its context, whose
// types the function chooses: the context stays `void*`.
struct ObjectCallback {
    void (*fn)(void* ctx, s32 kind, void* arg);
    void* ctx;                                     // fn's first argument, of any kind: the listener object (AddObjectListener, AddEffectListener), the trail segment, an Effect (OnTrailAnchorEnded, through AddObjectCallback and AddEffectCallback), or on an animation player's list (AddAnimationPlayerCallback, AddAnimationPlayerRecordCallback) or a state walker's StateWalker::calls (AddStateWalkerListener) a state walker or a PlacedObject** slot
    u8 unusedArgs[8];                         // the words a QueuedCall (the same pool's records) keeps its second and third arguments in; cleared by TakeCallRecord, unused here
    ObjectCallback* next;
};

// The record at +0x30, which only object groups (class 0x53) set: the GroupCell
// (include/object_group.h) of the group the object is a member of, its id the group's. The object
// answers to that id too (MatchesObjectId, GetEffectiveObjectId), CopyObjectData copies the pointer,
// and the finders treat the members of a group as one instance: GatherObjectsWithId finds a group's
// members through its own id, and its scopes do not reach into an aliased subtree from outside it.
struct ObjectAlias {
    BaseObject* member;     // the member the cell was made for (GroupCell::node): the object itself unless it is a copy, since CopyObjectData copies the pointer
    s32 id;         // the group's id
};

// The head every class descriptor begins with: the parent class's head and the class id. A
// descriptor of only a head has no size and no methods (classes 0x92 and 0x93); the root every
// chain of parents ends at, g_classRoot, is one of zeros. IsObjectOfKind and IsClassOfKind walk
// the chain.
struct ClassHead {
    const ClassHead* parent;                // the parent class's head: g_classRoot for class 0x01; 0 in the root itself and in g_emptyClass (class table entry 0x94, all zeros)
    s32 id;
};

// The types of the object slots, each taking the object as BaseObject.
typedef void (*ObjectFn)(BaseObject* self);
typedef void (*ObjectPairFn)(BaseObject* self, BaseObject* other);
typedef void (*ObjectLoadFn)(BaseObject* self, void* stream);
typedef void (*ObjectNotificationFn)(BaseObject* self, s32 kind, void* arg);
typedef void (*ObjectUpdateFn)(BaseObject* self, f32 dt);
typedef void (*ObjectFlagFn)(BaseObject* self, s32 on);
typedef void (*ObjectCallbackFn)(BaseObject* self, void* fn, void* ctx);
typedef void (*ObjectMessageFn)(BaseObject* self, void* message);

// The method slots every class has, 0 to 26 (slot n at 0x10 + 4n), each named for what its
// methods do (config/names/ gives the evidence). Every descriptor lists them after its head, flags
// and size.
#define OBJECT_DESCRIPTOR_SLOTS \
    ObjectFn init;                  /* slot 0, set up a new object: runs slots 1 and 2 (InitObject; InitPlacedObject and 105 overrides); CreateTypedRecord calls it on the zeroed record */ \
    ObjectFn applyClassDefaults;    /* slot 1, apply the class's entries of g_classPropertyLists (ApplyObjectClassDefaults, no override) */ \
    ObjectFn addToParent;           /* slot 2, into the parent's list, the world's at the top; runs slot 4 when attached (AddObjectToParentList) */ \
    ObjectFn removeFromParent;      /* slot 3, out of the parent's list; runs slot 5 when attached (RemoveObjectFromParentList; class 0x46: AddToWorldQueue, which also gives the object back to the world's free queue) */ \
    ObjectFn attach;                /* slot 4, entered the live tree: runs slot 6, then slot 14 with kind 1 (AttachObject, AttachPlacedObject) */ \
    ObjectFn detach;                /* slot 5, left the live tree: runs slot 7, then slot 14 with kind 2 (DetachObject, DetachPlacedObject) */ \
    ObjectFn registerInWorld;       /* slot 6, into the world's lists (RegisterObject is empty; RegisterPlacedObject and 20 overrides) */ \
    ObjectFn unregisterFromWorld;   /* slot 7, out of the world's lists (UnregisterObject is empty; UnregisterPlacedObject and 22 overrides) */ \
    ObjectPairFn cloneFrom;         /* slot 8, copy other through slot 9 (CloneObject; ClonePlacedObject clones the children too); CreateObjectCopy calls it */ \
    ObjectPairFn copyFrom;          /* slot 9, copy other's data (CopyObjectData, CopyPlacedObject and 39 overrides) */ \
    ObjectLoadFn load;              /* slot 10, load from the level stream (LoadObjectProperties, LoadPlacedObject and 54 overrides) */ \
    void* m0B;                      /* slot 11, 0 in all 145 classes; nothing calls it */ \
    void* m0C;                      /* slot 12, 0 in all 145 classes; nothing calls it */ \
    ObjectNotificationFn handleNotification; /* slot 13, told of something, ObjectNotification kind (HandlePlacedObjectNotification and 35 overrides; class 0x7A: ReleaseHeldObject); 0 in class 0x01 and most classes not placed */ \
    ObjectNotificationFn sendNotification; /* slot 14, run its own slot 13, then the callbacks and listeners (SendObjectNotification, SendColliderNotification) */ \
    ObjectFn postLoad;              /* slot 15, after loading: resolve ids to objects (PostLoadPlacedObject, Resolve*Links); may be 0 */ \
    ObjectFn start;                 /* slot 16, start: script event 0 (StartObject, StartPlacedObject and 83 overrides) */ \
    ObjectUpdateFn update;          /* slot 17, every frame (UpdatePlacedObject and 67 overrides) */ \
    ObjectFn recomputeFrame;        /* slot 18, after the position, rotation or rates change: runs slot 19 (RecomputePlacedObjectFrame) */ \
    ObjectFn computeWorldFrame;     /* slot 19, the world position and matrix from the parent's frame (ComputePlacedObjectWorldFrame) */ \
    ObjectFlagFn setFrozen;         /* slot 20, stop or restore the velocity and spin (SetPlacedObjectFrozen; class 0x8C: ClearObjectPoolChoiceIfFlag) */ \
    ObjectPairFn reparent;          /* slot 21, make other the parent: slot 3, then slot 2 (ReparentObject; ReparentPlacedObject keeps the world pose) */ \
    ObjectPairFn reframe;           /* slot 22, convert the position, rotation and rates from other's frame (ReframePlacedObject; TransformObjectIntoFrame and ConvertPointObjectPosition in classes 0x73 and 0x7E and theirs) */ \
    ObjectPairFn addListener;       /* slot 23, call other's slot 13 on each notification (AddObjectListener) */ \
    ObjectPairFn removeListener;    /* slot 24, let go of other (RemoveObjectListener) */ \
    ObjectCallbackFn addCallback;   /* slot 25 (AddObjectCallback) */ \
    ObjectCallbackFn removeCallback; /* slot 26 (RemoveObjectCallback) */

// The descriptor of class 0x01 and of every class that is not placed: the object slots, then the
// message receiver. Placed objects (placed_object.h) have their mover in slot 27 instead.
struct BaseObjectDescriptor {
    ClassHead head;                 // IsObjectOfKind reads the id and walks the parents
    u32 flags;                      // ClassFlag bits (class_id.h), what the class is; a class has its parent's and its own
    s32 size;                       // the size of its objects
    OBJECT_DESCRIPTOR_SLOTS
    ObjectMessageFn receiveMessage; // slot 27, receive a message (classes 0x77 to 0x7A: SendRecordMemberMessage, BroadcastMessageToMembers, ...)
};

struct BaseObject {
    const BaseObjectDescriptor* desc;
    KeyedScriptValueList* keyedList; // a 4-byte block NewKeyedList makes (EnsureKeyedList); copied through CopyKeyedList by the copy method
    s32 id;                 // the object's id (MatchesObjectId), given by the level data or the creator; not unique: the finders gather every object of an id
    BaseObject* nextHashed; // the link in its bucket of World::hashLists, GetHashedSlot(world, id): CreateTypedRecord
    BaseObject* prevHashed; // appends it there (InitWorldHashLists sets the lists' link offset 0xC), CopyObjectData moves it to its new id's, GatherObjectsWithId walks the bucket
    World* world;
    BaseObject* parent;
    BaseObject* next;       // the link in the parent's list of children (PlacedObject::children)
    BaseObject* prev;
    BaseObject* nextOfClass; // the next object of its class in World::objectsByClass (CreateTypedRecord pushes it; GatherObjectsOfClass walks them)
    ObjectCallback* callbacks; // the send-notification method calls each
    ScriptScope* scriptScope; // looked up by TriggerScriptEvent, copied through CopyScriptScope
    ObjectAlias* alias;     // the cell of the object group it is a member of, or 0
};

typedef char check_BaseObject[sizeof(BaseObject) == 0x34 ? 1 : -1];
typedef char check_Desc01[sizeof(BaseObjectDescriptor) == 0x80 ? 1 : -1];

// The script events an object raises (TriggerScriptEvent's event): the key of the handler in the object's script scope, called
// with the object, then the arguments g_classPropertyLists.scriptEventArgKinds types. 2 and 3 are a class's own "it happened" and its opposite.
enum ScriptEvent {
    SCRIPT_EVENT_START = 0,             // the object starts (StartObject)
    SCRIPT_EVENT_UPDATE = 1,            // a frame's update, its time step the argument (dropped while eventTimer runs)
    SCRIPT_EVENT_ACTIVATED = 2,         // the class's own event: activated, grabbed, collected, switched on, hit, a player on its path ...
    SCRIPT_EVENT_DEACTIVATED = 3,       // its opposite: done, released, dropped, switched off, a player off its path ...
    SCRIPT_EVENT_REGISTERED = 4,        // the object entered the world's lists
    SCRIPT_EVENT_UNREGISTERED = 5,      // the object left them
    SCRIPT_EVENT_TOUCH_START = 6,       // a touch began, the other object the argument
    SCRIPT_EVENT_TOUCH_END = 7,         // a touch ended
    SCRIPT_EVENT_AFTER_TOUCH = 8,       // no code raises it (one object argument in g_classPropertyLists.scriptEventArgKinds); SuppressScriptEvent's unreachable duplicate test starts here
    SCRIPT_EVENT_ANIMATION_STARTED = 9, // to an animation: a player of it started (the player the argument)
    SCRIPT_EVENT_ANIMATION_SCRIPT = 0xA, // to an animation: a script event of its clip (the player and the event's value)
    SCRIPT_EVENT_ANIMATION_STOPPED = 0xB, // to an animation: a player of it stopped (the player's object slot)
    SCRIPT_EVENT_INSIDE_CHANGED = 0xC,  // the objects inside a reporting trigger volume changed
    SCRIPT_EVENT_LAUNCHED = 0xD,        // a pool launched or a holder threw an object (the argument)
    SCRIPT_EVENT_STATE_CHANGED = 0xE,   // to a state graph: a walker moves between two states (walker, from and to keys)
    SCRIPT_EVENT_AGENT_STATE_CHANGED = 0xF, // a guard changed state (the old and new states, as words)
    SCRIPT_EVENT_STEP = 0x10,           // a step sequence's script-event step (its first argument word, as an int)
    SCRIPT_EVENT_WALKER_CREATED = 0x11, // to a state graph: a walker was created on it
    SCRIPT_EVENT_WALKER_DESTROYED = 0x12, // to a state graph: one of its walkers went away
    SCRIPT_EVENT_HIT = 0x13,            // a hit landed (the HitRequest), as on a barrel the player is in
    SCRIPT_EVENT_HIT_COUNT = 0x14,      // a masked collider was struck (its hit count)
    SCRIPT_EVENT_SEQUENCE_ENDED = 0x15, // a step sequence stopped running
    SCRIPT_EVENT_RESTORED = 0x16,       // as ACTIVATED or done, for a state restored from the flag table
    SCRIPT_EVENT_QUEUE_BOUND = 0x17,    // BindEntryQueueToObject
    SCRIPT_EVENT_QUEUE_SIGNAL = 0x18,   // a QUEUE_ENTRY_SCRIPT_EVENT, with its value
    SCRIPT_EVENT_QUEUE_UNBOUND = 0x19,  // UnbindEntryQueue: the queue has finished
    SCRIPT_EVENT_TIMELINE_RESTART = 0x1A, // Mz. Ruby's timeline restarts
    SCRIPT_EVENT_TIMELINE_ENTRY = 0x1B, // a MZ_RUBY_TIMELINE_SCRIPT_EVENT entry, with its value
    SCRIPT_EVENT_TIMELINE_END = 0x1C,   // the timeline ended
    SCRIPT_EVENT_PAIR_CONTACT = 0x1D,   // a teleport volume was touched (HandleTeleportVolumeContact; the other party's entry); never dropped
};

// The notification kinds (the send-notification method SendObjectNotification and the notification
// handlers, the object's callbacks): what happened to the object, or what it heard from an
// animation player, a state walker, a zone or a sound.
enum ObjectNotification {
    OBJECT_NOTIFY_ATTACHED = 1,         // attached to the world (msg: the object)
    OBJECT_NOTIFY_DETACHED = 2,         // detached, going away (msg: the object)
    OBJECT_NOTIFY_MOVED = 3,            // its position was set (a MoveNotice: the old position and the object)
    OBJECT_NOTIFY_ROTATED = 4,          // its rotation was set (msg: the object)
    OBJECT_NOTIFY_ANIMATION_ENDED = 5,  // an animation player reached the end in hold mode (msg: the player)
    OBJECT_NOTIFY_ANIMATION_STOPPED = 6, // an animation player was stopped (StopAnimationPlayer)
    OBJECT_NOTIFY_ANIMATION_LOOPED = 7, // an animation player wrapped around in loop mode
    OBJECT_NOTIFY_SOUND_STARTED = 8,    // a clip started a sound on it (msg: the sound)
    OBJECT_NOTIFY_SOUND_FINISHED = 9,   // a one-off sound it played ended
    OBJECT_NOTIFY_CONTACT_BEGAN = 0xA,  // a collider got into a liquid volume (an ObjectNotice: the volume and the collider)
    OBJECT_NOTIFY_CONTACT_ENDED = 0xB,  // the collider got out of it (an ObjectNotice, as for CONTACT_BEGAN)
    OBJECT_NOTIFY_ZONE_ACTIVATED = 0xC, // a zone record activated (msg: the record)
    OBJECT_NOTIFY_ZONE_DEACTIVATED = 0xD, // a zone record deactivated (msg: the record)
    OBJECT_NOTIFY_MASKED_BROKEN = 0xE,  // a masked collider broke open (msg: itself)
    OBJECT_NOTIFY_MASKED_RELEASED = 0xF, // an object was released from a masked collider (an ObjectNotice: the collider and the object)
    OBJECT_NOTIFY_EFFECT_ENDED = 0x10,  // an effect it listens to ended (msg: the effect)
    OBJECT_NOTIFY_ANIMATION_MESSAGE = 0x12, // a clip's ANIM_EVENT_NOTIFY_OBJECT (an ObjectNotice: the player and the value)
    OBJECT_NOTIFY_ANIMATION_MARKER = 0x13, // a clip's marker (an ObjectNotice: the player, the time and the marker's code)
    OBJECT_NOTIFY_WALKER_EDGE_STARTED = 0x14, // a state walker started an edge toward its next key (msg: the walker)
    OBJECT_NOTIFY_ANIMATION_OBJECT = 0x15, // a clip reached an object (ANIM_EVENT_OBJECT_CALLBACK; an ObjectNotice: the player, the object, the time)
    OBJECT_NOTIFY_STATE_CHANGED = 0x16, // a listened-to object changed state (an ObjectNotice: the stop, its old and new state)
    OBJECT_NOTIFY_HIT = 0x17,           // a hit was taken, to the listeners (a HitNotice)
};

#endif
