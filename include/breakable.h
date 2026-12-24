// SPDX-License-Identifier: CC0-1.0
// The breakables: colliders that hold other objects (debris, coins, clue bottles, keys) and let them
// go when they break open (BreakOpen).
// - Breakable, the base of the family; no level places one.
// - StrikeBreakable, broken by Sly's attacks and by explosions: crates, furniture, statues, and
//   under it the alarm box, the dart shooter and the robo-falcon.
// - ContactBreakable, which also breaks when it is touched, and under it the land mine.
#ifndef BREAKABLE_H
#define BREAKABLE_H

#include "collider.h"
#include "ramp_profile.h"
#include "value_range.h"
#include "common.h"
#include "functions/collider.h"

struct StateGraph;      // state_graph.h
struct TriggeredEffect; // triggered_effect.h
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
    PlacedObject* object;   // the child itself
};

// Breakable::breakers: what can break it (CanObjectBreak); 0, anything can.
enum BreakerFlag {
    BREAKER_PLAYER = 0x1,           // what the player controls: Sly, or a vehicle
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
    BreakableFn breakOpen;  // BreakOpen, BreakAlarmBox or BreakDartShooter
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
    s32 breakEffectId;      // the id of its break effect; OBJECT_ID_NONE: the triggered effects among its children
    TriggeredEffect* breakEffect; // plays when it breaks
    s32 breakRadiusKind;    // a BreakRadiusKind
    f32 breakEffectScale;   // scales its break effect; 0 leaves the size to the radius breakRadiusKind picks, in percent
    f32 knockScale;         // the share of an attack's velocity a knock pushes it with; 1 at set-up
    ValueRange outwardScale; // a flung object's velocity away from the center is its offset times a
                            // random factor in this range (0.8 to 1.2 at set-up) ...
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
    s32 broken;             // set once it has broken; attacks then have no effect
    s32 staysIntact;        // set, breaking only marks it broken: nothing is let go, played or taken away
    s32 flagIndex;          // its flag-table bit: broken
    s32 hitsToBreak;        // 1 at set-up
    s32 hitCount;
    s32 debrisIgnoresDebris; // set, the debris it held passes through other debris (TestDebrisIgnoresContact)
    s32 coinDropCount;      // the coins it drops, or COIN_DROP_ASSISTED
    Vec4 coinDropPoint;     // where they come from, in its own frame
    s32 coinDropSkipsAssist; // set, its drop does not advance the assist controller's countdowns
    SoundParams* breakSound; // null: SOUND_EFFECT_BREAK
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

// How many rats a dart shooter can watch.
#define DART_SHOOTER_RAT_CAPACITY 8

// A dart shooter: a hatch with a turning launcher that fires darts (dart.h) at Sly, or else at a rat,
// when the level's script reports them in range. It keeps the world's queue of darts filled with
// copies of its own. Once broken it fires no more.
struct DartShooter : StrikeBreakable {
    s32 templateDartId;     // the dart in its group that it copies
    s32 dartCount;          // how many darts it brings to the world's queue
    Dart* heldDart;         // the dart loaded
    Dart* fadingDart;       // a stuck dart fading out to be loaded next
    f32 fireDelay;          // the time between darts
    f32 fireHeight;         // how far above Sly's root it aims
    f32 lastAcquireTime;    // when it last loaded a dart
    PlacedObject* playerRig; // Sly's rig object, its target
    Rat* targetRat;         // the rat it aims at
    Vec4 heldPos;           // where in heldParent a dart is loaded
    Mat3 heldRot;
    BaseObject* heldParent;
    PlacedObject* launcher; // the part that aims
    PlacedObject* launcherMount; // what the launcher sits on
    StateGraph* stateGraph;
    StateWalker* walker;    // opens, aims and fires it (DART_SHOOTER_KEY_*)
    s32 ratIdCount;
    s32 ratIds[DART_SHOOTER_RAT_CAPACITY]; // the rats it watches
    s32 ratCount;
    Rat* rats[DART_SHOOTER_RAT_CAPACITY]; // those the level has
    s32 ratsInRangeCount;
    Rat* ratsInRange[DART_SHOOTER_RAT_CAPACITY];
    s32 playerInRange;
};

typedef char check_DartShooter[sizeof(DartShooter) == 0x7C0 ? 1 : -1];

struct PathCurveObject; // path_curve_object.h
struct HermiteScalarCurve;

// A robo-falcon, one of those that swarm the van in A Hazardous Path and Sly in A Temporary Truce. The
// level's script sends it along a path in a set time, near the end of which it dives at Sly and hits him,
// unless he has shot it down.
struct RoboFalcon : StrikeBreakable {
    PathCurveObject* path;
    StateGraph* stateGraph;
    StateWalker* walker;    // its flight, then its dive (ROBO_FALCON_KEY_*)
    RampProfile ramp;       // how it slows toward the path's end; maxAccel is how sharply it can turn
    f32 travelDuration;     // how long the run takes
    f32 timeScale;          // how fast its time goes
    f32 travelTime;         // the time into the run
    HermiteScalarCurve* distanceCurve; // the distance along the path by travelTime
    TriggeredEffect* impactEffect; // set off as it hits
};

typedef char check_RoboFalcon[sizeof(RoboFalcon) == 0x6F0 ? 1 : -1];

// A contact breakable's anchor preset that leaves the anchor as it is.
#define ANCHOR_PRESET_NONE -1

// A breakable that breaks open on the update after an object that can break it touches it: only what the
// player controls at set-up. A vehicle's wheels break it too (vehicle_update.cpp); the tally kind of vehicle scores the
// ones of VEHICLE_TALLY_COLLIDER_ID by who broke them (Burning Rubber's computers).
struct ContactBreakable : Breakable {
    f32 touchedMassScale;   // its mass is multiplied by this when it is touched; 1 at set-up
    s32 linearAnchorPreset; // the anchor presets applied when it is touched, or ANCHOR_PRESET_NONE
    s32 angularAnchorPreset;
    Collider* toucher;      // the body that touched it
};

typedef char check_ContactBreakable[sizeof(ContactBreakable) == 0x6D0 ? 1 : -1];

// Has a contact breakable that is touched change its anchors and mass, and break on its next update.
inline void TouchContactBreakable(ContactBreakable* self, Collider* toucher)
{
    if (self->linearAnchorPreset != ANCHOR_PRESET_NONE) {
        SetColliderLinearAnchorPreset(self, self->linearAnchorPreset);
    }
    if (self->angularAnchorPreset != ANCHOR_PRESET_NONE) {
        SetColliderAngularAnchorPreset(self, self->angularAnchorPreset);
    }
    self->breakPending = 1;
    self->toucher = toucher;
    self->mass *= self->touchedMassScale;
}

// The land mines of A Hazardous Path, which hit the controllable (the van) that sets them off.
struct LandMine : ContactBreakable {
    s32 hitKind;            // the HitKind of the hit
    Controllable* victim; // what touched it, hit on the next update
    u8 reserved[8];
};

typedef char check_LandMine[sizeof(LandMine) == 0x6E0 ? 1 : -1];

#endif
