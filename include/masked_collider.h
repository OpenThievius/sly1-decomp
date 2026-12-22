// SPDX-License-Identifier: CC0-1.0
// The breakables: colliders that hold other objects (debris, coins, clue bottles, keys) and let them
// go when they break open (BreakOpen).
// - Breakable (0x6C0 bytes), the base of the family; no level places one.
// - StrikeBreakable, broken by Sly's attacks and by explosions: crates, furniture, statues, and
//   under it the alarm box, the dart shooter and the robo-falcon.
// - ContactBreakable, which also breaks when it is touched, and under it the land mine.
#ifndef MASKED_COLLIDER_H
#define MASKED_COLLIDER_H

#include "collider.h"
#include "ramp_profile.h"
#include "common.h"

struct StateGraph;      // state_graph.h
struct TriggeredEffect;    // transform_object.h
struct StateWalker;     // state_walker.h
struct Breakable;
struct Alarm;
struct Controllable;
struct Dart;
struct Rat;             // rat.h

// BreakableContent::kind: what becomes of an object a breakable holds, before it breaks
// (TakeBreakableContents) and when it does (BreakOpen).
enum BreakableContentKind {
    BREAKABLE_CONTENT_IGNORED = 0,          // left alone
    BREAKABLE_CONTENT_FLUNG = 1,            // shown before, flung out
    BREAKABLE_CONTENT_HIDDEN_AT_REST = 2,   // out of the world before, put back at rest
    BREAKABLE_CONTENT_AT_REST = 3,          // shown before, stopped at rest
    BREAKABLE_CONTENT_HIDDEN_FLUNG = 4,     // out of the world before, flung out: every child no entry names
};

// One object a breakable holds.
struct BreakableContent {
    s32 kind;               // a BreakableContentKind
    s32 id;                 // the id the child must have
    Breakable* object;      // the child, of any class
};

// Breakable::breakers: what can break it (CanObjectBreak); 0, anything can.
enum BreakerFlag {
    BREAKER_PLAYER = 0x1,           // Sly
    BREAKER_LISTED = 0x2,           // an object listed by id or by class
    BREAKER_EXPLOSIVE = 0x4,        // any object of CLASS_FLAG_EXPLOSIVE
    BREAKER_NOTHING = 0x8,          // set when every other flag is cleared, so that the mask is not 0
};

typedef void (*BreakableFn)(Breakable* self);

struct BreakableDescriptor {
    ClassHead head;
    u32 flags;
    s32 size;
    OBJECT_DESCRIPTOR_SLOTS
    PLACED_OBJECT_DESCRIPTOR_SLOTS
    COLLIDER_DESCRIPTOR_SLOTS
    BreakableFn breakOpen;  // BreakOpen, BreakAlarmBox or ReleaseDartShooter
    void* reservedSlot;     // unused
};

// Breakable::breakRadiusKind: the size its break effect is given.
enum BreakRadiusKind {
    BREAK_RADIUS_INNER = 0,         // the larger of sphereRadius and extentRadius
    BREAK_RADIUS_OUTER = 1,         // the larger of outerRadius and boundRadius; the class default
};

#define BREAKABLE_CONTENT_CAPACITY 16
#define BREAKABLE_BREAKER_CAPACITY 4        // breakerIds and breakerKinds, each
#define BREAKABLE_ATTACKER_KIND_CAPACITY 3

struct Breakable : Collider {
    s32 contentCount;
    BreakableContent contents[BREAKABLE_CONTENT_CAPACITY]; // the entries the level gives, then a new one for each other child
    s32 breakEffectId;      // the id of its break effect; OBJECT_ID_NONE: the effect spawners among its children
    BaseObject* breakEffect; // plays when it breaks
    s32 breakRadiusKind;    // a BreakRadiusKind
    f32 breakEffectScale;
    f32 knockScale;         // the share of an attack's velocity a knock pushes it with; 1 at set-up
    f32 outwardScaleMin;    // a flung object's velocity away from the center is its offset times a
    f32 outwardScaleMax;    // random factor in this range (0.8 to 1.2 at set-up) ...
    f32 flingSpeed;         // ... plus a random part up to this along each axis
    f32 flingSpin;          // the most random spin about each axis
    s32 alwaysReleasedId;   // the content of this id is let go even when the world is full of bodies
    s32 breakers;           // BreakerFlag bits
    s32 breakerIdCount;
    s32 breakerIds[BREAKABLE_BREAKER_CAPACITY]; // ids of the objects that can break it
    s32 breakerKindCount;
    s32 breakerKinds[BREAKABLE_BREAKER_CAPACITY]; // classes of the objects that can break it
    s32 attackerKindCount;
    s32 attackerKinds[BREAKABLE_ATTACKER_KIND_CAPACITY]; // classes whose attacks count whatever breakers says
    s32 breakPending;       // set, the next update breaks it open
    s32 staysWhenBroken;    // set, it stays in the world once broken
    s32 broken;             // takes attacks without effect
    s32 staysIntact;        // set, breaking only marks it broken: nothing is let go, played or taken away
    s32 flagIndex;          // its flag-table bit: broken
    s32 hitsToBreak;        // 1 at set-up
    s32 hitCount;
    s32 debrisIgnoresDebris; // set, the debris it held passes through other debris (TestDebrisIgnoresContact)
    s32 coinDropCount;      // the coins it drops, or COIN_DROP_ASSISTED
    Vec4 coinDropPoint;     // where they come from, in its own frame
    s32 coinDropSkipsAssist; // set, its drop does not advance the assist controller's countdowns
    SoundRecord* breakSound; // null: DEFAULT_BREAK_SOUND
    u8 reservedTail[8];

    const BreakableDescriptor* descriptor() const { return (const BreakableDescriptor*)desc; }
};

typedef char check_Breakable[sizeof(Breakable) == 0x6C0 ? 1 : -1];
typedef char check_BreakableDescriptor[sizeof(BreakableDescriptor) == 0x138 ? 1 : -1];

struct StrikeBreakable : Breakable {
};

typedef char check_StrikeBreakable[sizeof(StrikeBreakable) == 0x6C0 ? 1 : -1];

struct AlarmBox : StrikeBreakable {
    Alarm* alarm;             // the alarm it belongs to (SetAlarmBoxAlarm), told when the box breaks (CountBrokenAlarmBox)
    u8 reserved[12];
};

typedef char check_AlarmBox[sizeof(AlarmBox) == 0x6D0 ? 1 : -1];

#define SHOOTER_MAX_ITEMS 8             // itemIds, items and collected hold at most this many

// DartShooter: a dart shooter, placed in A Cunning Disguise (9) and A Daring Rescue (3). It fills
// the world's shared queue with copies of its template dart, aims a turning part (aimPart) at Sly
// or at a rat that scripts report in range (RecordCollectedItem), and fires darts (dart.cpp).
// Breaking it (its activation slot, as the alarm box's) lets go of the held dart.
struct DartShooter : StrikeBreakable {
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
// LEVEL_ID(5, 5), A Temporary Truce, and knocks back elsewhere. Against a turret (Carmelita's gun
// in that level, the van's) it strikes the object the turret stands for. The game's fire slugs are
// not this class but cone guards (ConeGuard) with a chain-link body (switched_collider.h).
struct RoboFalcon : StrikeBreakable {
    PathCurveObject* path;  // the path object it follows (MoveRoboFalcon)
    StateGraph* stateGraph; // loaded (g_roboFalconLinks)
    StateWalker* walker;    // a handle CreateStateWalker makes for stateGraph
    RampProfile ramp;       // the speed ramp toward the path's end (BuildPathSpeedProfile); its maxAccel is also the acceleration a node's speed is limited by, sqrt(maxAccel / chord)
    f32 travelDuration;     // the seconds the run along the path takes (BuildPathSpeedProfile's duration; 10 at set-up)
    f32 timeScale;          // how fast travelTime advances with the clock (1 at set-up)
    f32 travelTime;         // the time into the run, 0 to travelDuration, raised by timeScale each second (UpdateRoboFalcon)
    HermiteScalarCurve* curveTable; // the distance along the path over travelTime, a key at each of the path's nodes (BuildPathSpeedProfile)
    TriggeredEffect* messageTarget; // loaded (g_roboFalconLinks)
};

typedef char check_RoboFalcon[sizeof(RoboFalcon) == 0x6F0 ? 1 : -1];

// A breakable that breaks open on the update after an object that can break it touches it: Sly alone
// at set-up. A vehicle's wheels break it too (world.cpp); the tally kind of vehicle scores the
// ones of VEHICLE_TALLY_COLLIDER_ID by who broke them (Burning Rubber's computers).
struct ContactBreakable : Breakable {
    f32 touchedMassScale;   // its mass is multiplied by this when it is touched; 1 at set-up
    s32 linearAnchorPreset; // the anchor presets applied when it is touched; -1 for none
    s32 angularAnchorPreset;
    Collider* toucher;      // the body that touched it
};

typedef char check_ContactBreakable[sizeof(ContactBreakable) == 0x6D0 ? 1 : -1];

// The land mines of A Hazardous Path, which hit the controllable (the van) that sets them off.
struct LandMine : ContactBreakable {
    s32 hitKind;            // the HitKind of the hit
    Controllable* victim; // what touched it, hit on the next update
    u8 reserved[8];
};

typedef char check_LandMine[sizeof(LandMine) == 0x6E0 ? 1 : -1];

#endif
