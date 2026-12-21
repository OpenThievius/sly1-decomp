// SPDX-License-Identifier: CC0-1.0
// MaskedCollider (descriptor g_maskedColliderClass, 0x6C0 bytes) and the classes under it: 0x21
// (0x22, 0x23, 0x24) and 0x25 (the contact breakable, and 0x26, the land mine, under it). A
// collision object with a queue of commands (slotCount, slots), a mask of the objects it reacts to
// (mask, with the lists it names) and a flag it sets while it is busy (busy). One struct per class,
// each derived from its parent's.
#ifndef MASKED_COLLIDER_H
#define MASKED_COLLIDER_H

#include "collider.h"
#include "ramp_profile.h"
#include "common.h"

struct StateGraph;      // state_graph.h
struct MemberObject;    // transform_object.h

struct StateWalker;     // a handle CreateStateWalker makes (state_walker.h)

struct MaskedCollider;
struct Alarm;
struct SwitchedCollider;
struct Dart;
struct Rat;  // rat.h

// MaskedQueueEntry::kind: what becomes of a child of a masked collider (AttachMaskedColliderChildren)
// and of it when the collider breaks open (HandleMaskedColliderActivation).
enum MaskedSlotKind {
    MASKED_SLOT_IGNORED = 0,                // stays where it is and is left alone
    MASKED_SLOT_FLUNG = 1,                  // stays in the world; flung out on release
    MASKED_SLOT_HIDDEN_AT_REST = 2,         // out of the world until release, then put back at rest
    MASKED_SLOT_AT_REST = 3,                // stays in the world; stopped at rest on release
    MASKED_SLOT_HIDDEN_FLUNG = 4,           // out of the world until release, then flung out (every unlisted child)
};

// An entry of the queue at slots (AddIgnoredMaskedChild and its siblings append {kind, value}; the
// callback AttachMaskedColliderChildren fills `node` with the object it found for `key`).
struct MaskedQueueEntry {
    s32 kind;               // a MaskedSlotKind
    s32 key;
    MaskedCollider* node;
};

// MaskedCollider::mask: which objects IsObjectAccepted lets set the collider off (0: any).
enum MaskedAcceptBit {
    MASKED_ACCEPT_PLAYER = 0x1,             // the active switched collider (Sly)
    MASKED_ACCEPT_LISTED = 0x2,             // an object whose id or kind is in its lists
    MASKED_ACCEPT_EXPLOSIVE = 0x4,          // any object of CLASS_FLAG_EXPLOSIVE
    MASKED_ACCEPT_NOTHING = 0x8,            // set when every other bit is cleared, so the mask is not 0
};

typedef void (*MaskedColliderFn)(MaskedCollider* self);

// MaskedCollider's descriptor: Collider's slots, then two more.
struct MaskedColliderDescriptor {
    ClassHead head;
    u32 flags;
    s32 size;
    OBJECT_DESCRIPTOR_SLOTS
    PLACED_OBJECT_DESCRIPTOR_SLOTS
    COLLIDER_DESCRIPTOR_SLOTS
    MaskedColliderFn handleActivation; // the activation slot: release the queued objects (HandleMaskedColliderActivation; BreakAlarmBox, ReleaseDartShooter)
    void* reservedSlot;             // 0 in this class and every class under it, never called through this type
};

// MaskedCollider::radiusKind: which radius the activation handler sends its receiver (the larger
// of the two).
enum MaskedRadiusKind {
    MASKED_RADIUS_INNER = 0,                // sphereRadius or extentRadius
    MASKED_RADIUS_OUTER = 1,                // outerRadius or boundRadius; the class default
};

// The most queued children, accepted object ids, accepted kinds (each) and event kinds a masked
// collider lists.
#define MASKED_SLOT_CAPACITY 16
#define MASKED_ACCEPTED_CAPACITY 4          // acceptedIds and acceptedKinds
#define MASKED_EVENT_KIND_CAPACITY 3

struct MaskedCollider : Collider {
    s32 slotCount;          // entries of slots
    MaskedQueueEntry slots[MASKED_SLOT_CAPACITY]; // AddIgnoredMaskedChild, AddFlungMaskedChild, AddHiddenAtRestMaskedChild and AddAtRestMaskedChild append
    s32 receiverKey;        // a key for FindFirstObjectById, -1 at set-up
    BaseObject* receiver;   // the object it found (the load method, FindOrBuildMemberGroup when receiverKey is -1)
    s32 radiusKind;         // a MaskedRadiusKind: which radius the activation handler sends
    f32 releaseScale;       // the scale of the kind-9 message the activation handler sends receiver with the radius (SlotMessage::scale, HandleMaskedColliderActivation)
    f32 impulseScale;       // 1.0 at set-up
    f32 scaleMin;           // 0.8 at set-up
    f32 scaleMax;           // 1.2 at set-up
    f32 spread;             // the random speed the activation handler gives each released object
    f32 spin;               // the random spin it gives them
    s32 matchKey;           // the id key the activation handler checks each with (MatchesObjectId)
    s32 mask;               // MaskedAcceptBit bits, which objects IsObjectAccepted accepts (0: any)
    s32 acceptedIdCount;
    s32 acceptedIds[MASKED_ACCEPTED_CAPACITY]; // object ids; AddAcceptedObjectId appends (sets bit 1 of mask)
    s32 acceptedKindCount;
    s32 acceptedKinds[MASKED_ACCEPTED_CAPACITY]; // the accepted object kinds (AddAcceptedKind appends)
    s32 eventKindCount;
    s32 eventKinds[MASKED_EVENT_KIND_CAPACITY]; // class ids (a script's ARG_CLASS_KIND) whose objects' events it always takes (AddMaskedColliderListEntry appends, HandleMaskedColliderEvent)
    s32 busy;               // busy; the update method clears it and calls the activation handler
    s32 keep;               // set, the activation handler leaves it in its parent's list
    s32 hold;               // SetObjectHold (an id of the table at g_flagTable is kept at flagIndex)
    s32 quiet;              // set, the activation handler only marks it done
    s32 flagIndex;          // TakeFlagTableIndex at set-up; the copy method keeps it
    s32 hitLimit;           // 1 at set-up
    s32 hitCount;           // the hits that reached the script (the apply-pending-impulse method counts it up against hitLimit)
    s32 allowsDebrisContacts; // set, the debris it held ignore every other debris piece (TestDebrisIgnoresContact)
    s32 coinDropCount;      // the coins it drops (CoinDropCount): COIN_DROP_ASSISTED in PlayerFlaggedCollider
    Vec4 scatterPoint;      // where the activation handler scatters, in its own frame
    s32 coinDropKeepsCountdowns; // set, its drop does not advance the assist controller's countdowns
    SoundRecord* soundParams; // the sound it plays when it breaks (the copy method copies it; GetMaskedColliderSoundParams makes it)
    u8 reservedTail[8];

    const MaskedColliderDescriptor* descriptor() const { return (const MaskedColliderDescriptor*)desc; }
};

typedef char check_MaskedCollider[sizeof(MaskedCollider) == 0x6C0 ? 1 : -1];
typedef char check_MaskedColliderDescriptor[sizeof(MaskedColliderDescriptor) == 0x138 ? 1 : -1];

struct PlayerFlaggedCollider : MaskedCollider {
};

typedef char check_PlayerFlaggedCollider[sizeof(PlayerFlaggedCollider) == 0x6C0 ? 1 : -1];

struct AlarmBox : PlayerFlaggedCollider {
    Alarm* alarm;             // the alarm it belongs to (SetAlarmBoxAlarm), told when the box breaks (CountBrokenAlarmBox)
    u8 reserved[12];
};

typedef char check_AlarmBox[sizeof(AlarmBox) == 0x6D0 ? 1 : -1];

#define SHOOTER_MAX_ITEMS 8             // itemIds, items and collected hold at most this many

// DartShooter: a dart shooter, placed in A Cunning Disguise (9) and A Daring Rescue (3). It fills
// the world's shared queue with copies of its template dart, aims a turning part (aimPart) at Sly
// or at a rat that scripts report in range (RecordCollectedItem), and fires darts (dart.cpp).
// Breaking it (its activation slot, as the alarm box's) lets go of the held dart.
struct DartShooter : PlayerFlaggedCollider {
    s32 templateId;         // -1 at set-up; the kind of object the start method looks up
    s32 objectCount;        // how many darts StartDartShooter makes, the template included
    BaseObject* heldObject; // the activation handler lets go of it
    Dart* reservedObject;   // the dart it holds while its state is 5 (AcquireDart)
    f32 acquireDelay;       // how long before AcquireDart runs again
    f32 throwHeight;        // the height above throwTarget (Sly) a throw aims at (ThrowHeldDart)
    f32 acquireTime;        // the clock when AcquireDart took the object
    PlacedObject* throwTarget; // Sly's rig object, what it throws at without an aimed rat (SyncDartShooterWithPlayer)
    Rat* targetObject;      // the rat it aims at (UpdateDartShooterAim)
    Vec4 savedPos;          // the template object's initial position, where AcquireDart puts an object
    Mat3 savedRot;          // and its initial rotation
    BaseObject* savedParent;
    PlacedObject* aimPart;  // linked (id 0x2B4): the part whose aim attachment aims at targetObject; put back at its initial pose in state 0x2B7 (HandleDartShooterNotification)
    PlacedObject* aimPartMount; // linked (id 0x2B5): turned back to its initial rotation with aimPart [inference: what aimPart turns on]
    StateGraph* stateGraph;
    StateWalker* walker;
    s32 itemIdCount;
    s32 itemIds[SHOOTER_MAX_ITEMS]; // object ids
    s32 itemCount;
    Rat* items[SHOOTER_MAX_ITEMS]; // the objects of itemIds that are rats (PostLoadDartShooter); RecordCollectedItem collects those it touches
    s32 collectedCount;
    Rat* collected[SHOOTER_MAX_ITEMS]; // the rats in range (RecordCollectedItem)
    s32 playerTouched;      // set when the player (kind 7) touches it (RecordCollectedItem), cleared with the collected items; while set the walker goes to 0x2B8 and aims (UpdateDartShooter)
};

typedef char check_DartShooter[sizeof(DartShooter) == 0x7C0 ? 1 : -1];

struct PathCurveObject; // path_curve_object.h
struct HermiteScalarCurve;

// RoboFalcon, a robo-falcon: the levels place the class only in A Hazardous Path, where an object
// pool of ten (object 1489 in its group) is the template the level's script sends out in waves at
// the van, and A Temporary Truce (object 1381 and a copy), the two levels whose robo-falcons
// swarm and dive-bomb and are only ever shot, from the van's turret and Carmelita's gun. It is
// an object that flies along a path curve in a set time and then strikes the player
// (UpdateRoboFalcon): the script sets the path and the time (BuildPathSpeedProfile), which
// spreads the time over the path by the speed its bends allow; at the end, or near it within
// g_roboFalconHitRange of the player, it hits him and leaves. Its hit burns in the level
// LEVEL_KEY(5, 5), A Temporary Truce, and knocks back elsewhere. Against a turret (Carmelita's gun
// in that level, the van's) it strikes the object the turret stands for. The game's fire slugs are
// not this class but cone guards (ConeGuard) with a chain-link body (switched_collider.h).
struct RoboFalcon : PlayerFlaggedCollider {
    PathCurveObject* path;  // the path object it follows (MoveRoboFalcon)
    StateGraph* stateGraph; // loaded (g_roboFalconLinks)
    StateWalker* walker;    // a handle CreateStateWalker makes for stateGraph
    RampProfile ramp;       // the speed ramp toward the path's end (BuildPathSpeedProfile); its maxAccel is also the acceleration a node's speed is limited by, sqrt(maxAccel / chord)
    f32 travelDuration;     // the seconds the run along the path takes (BuildPathSpeedProfile's duration; 10 at set-up)
    f32 timeScale;          // how fast travelTime advances with the clock (1 at set-up)
    f32 travelTime;         // the time into the run, 0 to travelDuration, raised by timeScale each second (UpdateRoboFalcon)
    HermiteScalarCurve* curveTable; // the distance along the path over travelTime, a key at each of the path's nodes (BuildPathSpeedProfile)
    MemberObject* messageTarget; // loaded (g_roboFalconLinks)
};

typedef char check_RoboFalcon[sizeof(RoboFalcon) == 0x6F0 ? 1 : -1];

// ContactBreakable (descriptor g_contactBreakableClass, 0x6D0 bytes), the contact breakable: a
// breakable that breaks open on the update after an object it accepts touches it. Its mask is 1 at
// set-up (Sly only); its contact slot (LatchContactObject) and a path follower's wheels touching it
// (world.cpp) latch the toucher, apply its anchor presets, scale its mass and mark it busy, and
// UpdateMaskedCollider then breaks it. The tally-kind path follower scores those of id 0x426 by who
// broke them (HandlePathFollowerNotification): Burning Rubber's computers, the only level that
// places an object of that id.
struct ContactBreakable : MaskedCollider {
    f32 scale;              // the factor its mass is multiplied by when touched (1.0 at set-up)
    s32 linearAnchorPreset;   // the linear anchor preset applied when touched; -1 (none) at set-up
    s32 angularAnchorPreset;   // the angular anchor preset applied when touched; -1 (none) at set-up
    Collider* cur;          // the body that touched it: the other end of the first accepted contact (LatchContactObject), or the path follower
};

typedef char check_ContactBreakable[sizeof(ContactBreakable) == 0x6D0 ? 1 : -1];

// LandMine, a land mine: all 18 of them are in A Hazardous Path, the van level with mines. It
// breaks open like the contact breakable, latches the switched collider that touched it, and on
// its next update hits that collider with hitKind if it is still the active one (UpdateLandMine).
struct LandMine : ContactBreakable {
    s32 hitKind;            // the HitKind of the hit it hands out (InitHitRequest), set by the level's script
    SwitchedCollider* latchedCollider;
    u8 reserved[8];
};

typedef char check_LandMine[sizeof(LandMine) == 0x6E0 ? 1 : -1];

#endif
