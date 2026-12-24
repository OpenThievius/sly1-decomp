// SPDX-License-Identifier: CC0-1.0
// BaseObject, the root of every object class, and the class descriptor every object points to.
#ifndef BASE_OBJECT_H
#define BASE_OBJECT_H

#include "common.h"

struct ScriptBindingList; // script_value.h
struct ScriptScope;       // script_builtin.h

struct BaseObject;
struct PlacedObject;    // placed_object.h: the class with children, so every parent is one
struct World;           // world.h: the level every object lives in
struct BufferedStream;  // buffered_stream.h
struct ObjectMessage;   // object_message.h

// A list linked through its elements (object_list.cpp; list_walk.h walks one). The same functions
// serve lists of every kind of element: SetListLinkOffset gives each list the place of its link in
// an element.
struct ObjectList {
    void* head;             // the first element
    void* tail;             // the last
    s32 offset;             // the bytes from an element's start to its ListLink for this list
};

// An element's link in an ObjectList. An element whose list holds one kind may declare a link typed
// for it instead (PoseSourceLink, PointObjectLink, AgentListLink).
struct ListLink {
    void* next;
    void* prev;
};

// Told of a notification (ObjectNotification): what registered it, the kind, and what the kind
// says of its argument.
typedef void (*NotificationFn)(void* ctx, s32 kind, void* arg);

// An entry of a callback list, an object's or an effect's, animation player's or state walker's. A
// listener's entry calls its handleNotification method with the listener as context.
struct ObjectCallback {
    NotificationFn fn;
    void* ctx;
    u8 unusedArgs[8];       // where a QueuedCall, a record of the same pool, has its other arguments
    ObjectCallback* next;
};

// The object group (ObjectGroup) an object is a member of: the start of the group's own record of the
// member (ObjectGroupMember, object_group.h). The object answers to the group's id as well as its own, and
// the finders treat the group as one instance: they find its members by the group's id, and a search
// from outside does not reach into it.
struct ObjectGroupRecord {
    BaseObject* member;     // the member the record was made for; another object when this one is a copy
    s32 groupId;
};

// The head of a class descriptor, by which IsObjectOfKind and IsClassOfKind climb to the parent
// classes. The animation players and the state walkers have a descriptor of only a head.
struct ClassHead {
    const ClassHead* parent; // g_classRoot, a head of zeros, for BaseObject
    s32 id;                 // ClassId
};

// Whether a class is the class of an id or one derived from it.
inline s32 IsClassHeadOfKind(const ClassHead* head, s32 classId)
{
    for (; head; head = head->parent) {
        if (head->id == classId) {
            return 1;
        }
    }
    return 0;
}

// The types of the object slots, each taking the object as BaseObject.
typedef void (*ObjectFn)(BaseObject* self);
typedef void (*ObjectPairFn)(BaseObject* self, BaseObject* other);
typedef void (*ObjectLoadFn)(BaseObject* self, BufferedStream* stream);
typedef void (*ObjectNotificationFn)(BaseObject* self, s32 kind, void* arg);
typedef void (*ObjectUpdateFn)(BaseObject* self, f32 dt);
typedef void (*ObjectFlagFn)(BaseObject* self, s32 on);
typedef void (*ObjectCallbackFn)(BaseObject* self, NotificationFn fn, void* ctx);
typedef void (*ObjectMessageFn)(BaseObject* self, ObjectMessage* message);

// The method slots every class has, which every descriptor lists after its head, flags and size.
#define OBJECT_DESCRIPTOR_SLOTS \
    ObjectFn init;                  /* set up a new, zeroed object: the class defaults, then into the parent's list */ \
    ObjectFn applyClassDefaults;    /* apply the class's property defaults (g_propertyRegistry) */ \
    ObjectFn addToParent;           /* into the parent's list, the world's at the top; attach when the parent is attached */ \
    ObjectFn removeFromParent;      /* out of the parent's list; runs detach when attached */ \
    ObjectFn attach;                /* entered the live tree: runs registerInWorld, then notifies OBJECT_NOTIFY_ATTACHED */ \
    ObjectFn detach;                /* left the live tree: runs unregisterFromWorld, then notifies OBJECT_NOTIFY_DETACHED */ \
    ObjectFn registerInWorld;       /* into the world's lists */ \
    ObjectFn unregisterFromWorld;   /* out of the world's lists */ \
    ObjectPairFn cloneFrom;         /* copy other through copyFrom, and its children */ \
    ObjectPairFn copyFrom;          /* copy other's data */ \
    ObjectLoadFn load;              /* from the level stream */ \
    void* reserved[2];              /* unused */ \
    ObjectNotificationFn handleNotification; /* told of something (ObjectNotification); may be 0 */ \
    ObjectNotificationFn sendNotification; /* run handleNotification, then the callbacks and listeners */ \
    ObjectFn postLoad;              /* after loading: resolve ids to objects; may be 0 */ \
    ObjectFn start;                 /* the level starts, or the object enters it */ \
    ObjectUpdateFn update;          /* every frame; may be 0 */ \
    ObjectFn recomputeFrame;        /* after the position, rotation or rates change: runs computeWorldFrame */ \
    ObjectFn computeWorldFrame;     /* the world position and matrix from the parent's frame */ \
    ObjectFlagFn setFrozen;         /* stop, or go on: its group left or came back near the camera */ \
    ObjectPairFn reparent;          /* make other the parent */ \
    ObjectPairFn reframe;           /* convert the position, rotation and rates from other's frame */ \
    ObjectPairFn addListener;       /* call other's handleNotification on each notification */ \
    ObjectPairFn removeListener;    /* undo addListener */ \
    ObjectCallbackFn addCallback;   /* call a function on each notification */ \
    ObjectCallbackFn removeCallback; /* undo addCallback */

// The descriptor of BaseObject and of every class that is not placed. Placed objects
// (placed_object.h) have their move method in place of receiveMessage.
struct BaseObjectDescriptor {
    ClassHead head;
    u32 flags;                      // ClassFlag bits (class_id.h), the parent's and its own
    s32 size;                       // the size of its objects
    OBJECT_DESCRIPTOR_SLOTS
    ObjectMessageFn receiveMessage; // receive a message (object_message.h); 0 in most classes
};

struct BaseObject {
    const BaseObjectDescriptor* desc;
    ScriptBindingList* customProperties; // the properties the level gives the object beyond its class's, or 0
    s32 id;                 // given by the level data or the creator; not unique
    BaseObject* nextHashed; // the link in the list of its id's hash (World::hashLists)
    BaseObject* prevHashed;
    World* world;
    PlacedObject* parent;   // 0 at the top, in the world's list
    BaseObject* next;       // the link in the parent's list of children (PlacedObject::children)
    BaseObject* prev;
    BaseObject* nextOfClass; // the next object of its class (World::objectsByClass)
    ObjectCallback* callbacks; // told of the object's notifications
    ScriptScope* scriptScope; // the scope of the object's script, with its event handlers; or 0
    ObjectGroupRecord* groupRecord; // the object group it is a member of, or 0
};

// The index of no script entry (World::scriptEntries): CreateObject gives the object no script scope for it.
#define SCRIPT_ENTRY_NONE -1

typedef char check_BaseObject[sizeof(BaseObject) == 0x34 ? 1 : -1];
typedef char check_BaseObjectDescriptor[sizeof(BaseObjectDescriptor) == 0x80 ? 1 : -1];

// The script events an object raises (TriggerScriptEvent): the key of the handler in the object's
// script scope, called with the object and the event's arguments
// (g_propertyRegistry.eventArgKinds gives their types).
enum ScriptEvent {
    SCRIPT_EVENT_START = 0,             // the object starts (StartObject)
    SCRIPT_EVENT_UPDATE = 1,            // a frame's update, its time step the argument (dropped while eventTimer runs)
    SCRIPT_EVENT_ACTIVATED = 2,         // the class's own event: activated, grabbed, collected, switched on, hit
    SCRIPT_EVENT_DEACTIVATED = 3,       // its opposite: done, released, dropped, switched off
    SCRIPT_EVENT_REGISTERED = 4,        // the object entered the world's lists
    SCRIPT_EVENT_UNREGISTERED = 5,      // the object left them
    SCRIPT_EVENT_TOUCH_START = 6,       // a touch began, the other object the argument
    SCRIPT_EVENT_TOUCH_END = 7,         // a touch ended
    SCRIPT_EVENT_AFTER_TOUCH = 8,       // never raised
    SCRIPT_EVENT_ANIMATION_STARTED = 9, // to an animation: a player of it started (the player the argument)
    SCRIPT_EVENT_ANIMATION_SCRIPT = 0xA, // to an animation: a script event of its clip (the player and the event's value)
    SCRIPT_EVENT_ANIMATION_STOPPED = 0xB, // to an animation: a player of it stopped (the player's object)
    SCRIPT_EVENT_INSIDE_CHANGED = 0xC,  // the objects inside a reporting trigger volume changed
    SCRIPT_EVENT_LAUNCHED = 0xD,        // a pool launched or a holder threw an object (the argument)
    SCRIPT_EVENT_STATE_CHANGED = 0xE,   // to a state graph: a walker moves between two states (walker, from and to keys)
    SCRIPT_EVENT_AGENT_STATE_CHANGED = 0xF, // a guard changed state (the old and new states, as words)
    SCRIPT_EVENT_STEP = 0x10,           // a step sequence's script-event step (its first argument word, as an int)
    SCRIPT_EVENT_WALKER_CREATED = 0x11, // to a state graph: a walker was created on it
    SCRIPT_EVENT_WALKER_DESTROYED = 0x12, // to a state graph: one of its walkers went away
    SCRIPT_EVENT_HIT = 0x13,            // to a barrel: a hit landed on the player in it (the HitRequest)
    SCRIPT_EVENT_HIT_COUNT = 0x14,      // a breakable was struck (its hit count)
    SCRIPT_EVENT_SEQUENCE_ENDED = 0x15, // a step sequence stopped running
    SCRIPT_EVENT_RESTORED = 0x16,       // as ACTIVATED or done, for a state restored from the flag table
    SCRIPT_EVENT_COMMANDS_BOUND = 0x17, // to a player command queue: it starts driving the player
    SCRIPT_EVENT_COMMAND_SIGNAL = 0x18, // to a player command queue: a PLAYER_COMMAND_SCRIPT_EVENT, with its value
    SCRIPT_EVENT_COMMANDS_UNBOUND = 0x19, // to a player command queue: it lets go of the player
    SCRIPT_EVENT_TIMELINE_RESTART = 0x1A, // Mz. Ruby's timeline restarts
    SCRIPT_EVENT_TIMELINE_ENTRY = 0x1B, // a MZ_RUBY_TIMELINE_SCRIPT_EVENT entry, with its value
    SCRIPT_EVENT_TIMELINE_END = 0x1C,   // the timeline ended
    SCRIPT_EVENT_PAIR_CONTACT = 0x1D,   // a teleport volume was touched, the other object the argument
};

// The notification kinds (sendNotification, handleNotification and the callbacks): what happened to
// the object, or what it heard from an animation player, a state walker, a zone or a sound. "arg"
// is the argument that comes with it.
enum ObjectNotification {
    OBJECT_NOTIFY_ATTACHED = 1,         // attached to the world (arg: the object)
    OBJECT_NOTIFY_DETACHED = 2,         // detached, going away (arg: the object)
    OBJECT_NOTIFY_MOVED = 3,            // its position was set (a MoveNotice: the old world position and the object)
    OBJECT_NOTIFY_ROTATED = 4,          // its rotation was set (arg: the object)
    OBJECT_NOTIFY_ANIMATION_ENDED = 5,  // an animation player reached the end in hold mode (arg: the player)
    OBJECT_NOTIFY_ANIMATION_STOPPED = 6, // an animation player was stopped (StopAnimationPlayer)
    OBJECT_NOTIFY_ANIMATION_LOOPED = 7, // an animation player wrapped around in loop mode
    OBJECT_NOTIFY_SOUND_STARTED = 8,    // a clip started a looping sound on it (arg: the sound)
    OBJECT_NOTIFY_SOUND_FINISHED = 9,   // a one-off sound it played ended
    OBJECT_NOTIFY_CONTACT_BEGAN = 0xA,  // a collider got into a liquid volume (an ObjectNotice: the volume and the collider)
    OBJECT_NOTIFY_CONTACT_ENDED = 0xB,  // the collider got out of it (an ObjectNotice, as for CONTACT_BEGAN)
    OBJECT_NOTIFY_TRIGGER_ON = 0xC,     // a trigger activated (arg: the trigger)
    OBJECT_NOTIFY_TRIGGER_OFF = 0xD,    // a trigger deactivated (arg: the trigger)
    OBJECT_NOTIFY_BROKEN = 0xE,         // a breakable broke open (arg: itself)
    OBJECT_NOTIFY_RELEASED = 0xF,       // an object was released from a breakable (an ObjectNotice: the collider and the object)
    OBJECT_NOTIFY_EFFECT_ENDED = 0x10,  // an effect it listens to ended (arg: the effect)
    OBJECT_NOTIFY_ANIMATION_MESSAGE = 0x12, // a clip's ANIM_EVENT_NOTIFY_OBJECT (an ObjectNotice: the player and the value)
    OBJECT_NOTIFY_ANIMATION_MARKER = 0x13, // a clip's marker (an ObjectNotice: the player, the time and the marker's code)
    OBJECT_NOTIFY_WALKER_EDGE_STARTED = 0x14, // a state walker started an edge, or found none to start (arg: the walker)
    OBJECT_NOTIFY_ANIMATION_OBJECT = 0x15, // a clip's ANIM_EVENT_OBJECT_CALLBACK (an ObjectNotice: player, object, time)
    OBJECT_NOTIFY_STATE_CHANGED = 0x16, // a listened-to object changed state (an ObjectNotice: the stop, its old and new state)
    OBJECT_NOTIFY_HIT = 0x17,           // a hit was taken, to the listeners (a HitNotice)
};

#endif
