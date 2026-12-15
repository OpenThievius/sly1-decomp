// SPDX-License-Identifier: CC0-1.0
// Class 0x20 (descriptor g_maskedColliderClass, 0x6C0 bytes) and the classes under it: 0x21 (0x22, 0x23,
// 0x24) and 0x25 (the contact breakable, and 0x26, the land mine, under it). A collision object with a queue of
// commands (+0x550), a mask of the objects it reacts to (+0x63C, with the lists it names) and a flag
// it sets while it is busy (+0x678). Written for this project from what the game's code does; one
// struct per class, named by class id until the naming step, each derived from its parent's.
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

// An entry of the queue at 0x554 (AddMaskedColliderKeyKind0 and its siblings append {kind, value}; the
// callback AttachMaskedColliderChildren fills `node` with the object it found for `key`).
struct MaskedQueueEntry {
    s32 kind;               // 0x00: a MaskedSlotKind
    s32 key;                // 0x04
    s32 node;               // 0x08
};

// MaskedCollider::mask: which objects IsObjectAccepted lets set the collider off (0: any).
enum MaskedAcceptBit {
    MASKED_ACCEPT_PLAYER = 0x1,             // the active switched collider (Sly)
    MASKED_ACCEPT_LISTED = 0x2,             // an object whose id or kind is in its lists
    MASKED_ACCEPT_EXPLOSIVE = 0x4,          // any object of CLASS_FLAG_EXPLOSIVE
    MASKED_ACCEPT_NOTHING = 0x8,            // set when every other bit is cleared, so the mask is not 0
};

// Class 0x20's descriptor: 0x03's slots, then two more (slot n at 0x10 + 4n).
struct MaskedColliderDescriptor : ColliderDescriptor {
    void (*handleActivation)(MaskedCollider* self);  // 0x130: slot 72, the activation slot: release the queued objects (HandleMaskedColliderActivation; BreakAlarmBox, ReleaseDartShooter)
    void* m49;                                       // 0x134: slot 73, 0 in this class and every class under it, never called through this type
};

struct MaskedCollider : Collider {
    s32 slotCount;          // 0x550: entries of slots
    MaskedQueueEntry slots[16]; // 0x554: AddMaskedColliderKeyKind0 to AddMaskedColliderKeyKind3 append (kind 0, 1, 2, 3)
    s32 receiverKey;        // 0x614: a key for FindFirstObjectById, -1 at set-up
    BaseObject* receiver;   // 0x618: the object it found (the load method, FindOrBuildMemberGroup when receiverKey is -1)
    s32 radiusKind;         // 0x61C: which radius the activation handler sends (0 sphereRadius or extentRadius, 1 outerRadius or boundRadius)
    f32 releaseScale;       // 0x620: the scale of the kind-9 message the activation handler sends receiver with the radius (SlotMessage::scale, HandleMaskedColliderActivation)
    f32 impulseScale;       // 0x624: 1.0 at set-up
    f32 scaleMin;           // 0x628: 0.8 at set-up
    f32 scaleMax;           // 0x62C: 1.2 at set-up
    f32 spread;             // 0x630: the random speed the activation handler gives each released object
    f32 spin;               // 0x634: the random spin it gives them
    s32 matchKey;           // 0x638: the id key the activation handler checks each with (MatchesObjectId)
    s32 mask;               // 0x63C: MaskedAcceptBit bits, which objects IsObjectAccepted accepts (0: any)
    s32 acceptedIdCount;    // 0x640
    s32 acceptedIds[4];     // 0x644: object ids; AddAcceptedObjectId appends (sets bit 1 of mask)
    s32 acceptedKindCount;  // 0x654
    s32 acceptedKinds[4];   // 0x658: the accepted object kinds (AddAcceptedKind appends)
    s32 eventKindCount;     // 0x668
    s32 eventKinds[3];      // 0x66C: class ids (a script's ARG_CLASS_KIND) whose objects' events it always takes (AddMaskedColliderListEntry appends, HandleMaskedColliderEvent)
    s32 busy;               // 0x678: busy; the update method clears it and calls the activation handler
    s32 keep;               // 0x67C: set, the activation handler leaves it in its parent's list
    s32 hold;               // 0x680: SetObjectHold (an id of the table at g_flagTable is kept at 0x688)
    s32 quiet;              // 0x684: set, the activation handler only marks it done
    s32 flagIndex;          // 0x688: TakeFlagTableIndex at set-up; the copy method keeps it
    s32 hitLimit;           // 0x68C: 1 at set-up
    s32 hitCount;           // 0x690: the hits that reached the script (the apply-pending-impulse method counts it up against hitLimit)
    s32 allowsDebrisContacts; // 0x694: set, the debris it held ignore every other debris piece (TestDebrisIgnoresContact)
    s32 coinDropCount;      // 0x698: the coins it drops (CoinDropCount): COIN_DROP_ASSISTED in class 0x21
    u8 pad69C[0x6A0 - 0x69C];
    Vec4 scatterPoint;      // 0x6A0: where the activation handler scatters, in its own frame
    s32 coinDropKeepsCountdowns; // 0x6B0: set, its drop does not advance the assist controller's countdowns
    SoundRecord* soundParams; // 0x6B4: the sound it plays when it breaks (the copy method copies it; GetMaskedColliderSoundParams makes it)
    u8 pad6B8[0x6C0 - 0x6B8];

    const MaskedColliderDescriptor* desc20() const { return (const MaskedColliderDescriptor*)desc; }
};

typedef char check_MaskedCollider[sizeof(MaskedCollider) == 0x6C0 ? 1 : -1];
typedef char check_Desc20[sizeof(MaskedColliderDescriptor) == 0x138 ? 1 : -1];

struct PlayerFlaggedCollider : MaskedCollider {
};

typedef char check_PlayerFlaggedCollider[sizeof(PlayerFlaggedCollider) == 0x6C0 ? 1 : -1];

struct AlarmBox : PlayerFlaggedCollider {
    Alarm* alarm;             // 0x6C0: the alarm it belongs to (SetAlarmBoxAlarm), told when the box breaks (CountBrokenAlarmBox)
    u8 pad6C4[0x6D0 - 0x6C4];
};

typedef char check_AlarmBox[sizeof(AlarmBox) == 0x6D0 ? 1 : -1];

// Class 0x23: a dart shooter, placed in A Cunning Disguise (9) and A Daring Rescue (3). It fills the world's shared queue with
// copies of its template dart (class 0x46), aims a turning part (aimPart) at Sly or at a rat that
// scripts report in range (RecordCollectedItem), and fires darts (dart.cpp). Breaking it
// (its activation slot, as the alarm box's) lets go of the held dart.
struct DartShooter : PlayerFlaggedCollider {
    s32 templateId;         // 0x6C0: -1 at set-up; the kind of object the start method looks up
    s32 objectCount;        // 0x6C4: how many darts StartDartShooter makes, the template included
    BaseObject* heldObject; // 0x6C8: the activation handler lets go of it
    Dart* reservedObject;   // 0x6CC: the dart it holds while its state is 5 (AcquireDart)
    f32 acquireDelay;       // 0x6D0: how long before AcquireDart runs again
    f32 throwHeight;        // 0x6D4: the height above throwTarget (Sly) a throw aims at (ThrowHeldDart)
    f32 acquireTime;        // 0x6D8: the clock when AcquireDart took the object
    PlacedObject* throwTarget; // 0x6DC: Sly's rig object, what it throws at without an aimed rat (SyncDartShooterWithPlayer)
    Rat* targetObject;      // 0x6E0: the rat it aims at (UpdateDartShooterAim)
    u8 pad6E4[0x6F0 - 0x6E4];
    Vec4 savedPos;          // 0x6F0: the template object's initial position, where AcquireDart puts an object
    Mat3 savedRot;          // 0x700: and its initial rotation
    BaseObject* savedParent; // 0x730
    PlacedObject* aimPart;  // 0x734: linked (id 0x2B4): the part whose aim attachment aims at targetObject; put back at its initial pose in state 0x2B7 (HandleDartShooterNotification)
    PlacedObject* aimPartMount; // 0x738: linked (id 0x2B5): turned back to its initial rotation with aimPart [inference: what aimPart turns on]
    StateGraph* stateGraph; // 0x73C
    StateWalker* walker;    // 0x740
    s32 itemIdCount;        // 0x744
    s32 itemIds[8];         // 0x748: object ids
    s32 itemCount;          // 0x768
    Rat* items[8];          // 0x76C: the objects of itemIds that are rats (PostLoadDartShooter); RecordCollectedItem collects those it touches
    s32 collectedCount;     // 0x78C
    Rat* collected[8];      // 0x790: the rats in range (RecordCollectedItem)
    s32 playerTouched;      // 0x7B0: set when the player (kind 7) touches it (RecordCollectedItem), cleared with the collected items; while set the walker goes to 0x2B8 and aims (UpdateDartShooter)
    u8 pad7B4[0x7C0 - 0x7B4];
};

typedef char check_DartShooter[sizeof(DartShooter) == 0x7C0 ? 1 : -1];

struct PathCurveObject; // path_curve_object.h
struct HermiteScalarCurve;

// Class 0x24, a robo-falcon: the levels place the class only in A Hazardous Path, where an object
// pool of ten (object 1489 in its group) is the template the level's script sends out in waves at
// the van, and A Temporary Truce (object 1381 and a copy), the two levels whose robo-falcons
// swarm and dive-bomb and are only ever shot, from the van's turret and Carmelita's gun. It is
// an object that flies along a path curve in a set time and then strikes the player
// (UpdateRoboFalcon): the script sets the path and the time (BuildPathSpeedProfile), which
// spreads the time over the path by the speed its bends allow; at the end, or near it within
// g_roboFalconHitRange of the player, it hits him and leaves. Its hit burns in the level
// LEVEL_KEY(5, 5), A Temporary Truce, and knocks back elsewhere. Against a turret (Carmelita's gun
// in that level, the van's) it strikes the object the turret stands for. The game's fire slugs are
// not this class but cone guards (class 0x0A) with a chain-link body (switched_collider.h).
struct RoboFalcon : PlayerFlaggedCollider {
    PathCurveObject* path;  // 0x6C0: the path object it follows (MoveRoboFalcon)
    StateGraph* stateGraph; // 0x6C4: loaded (g_roboFalconLinks)
    StateWalker* walker;    // 0x6C8: a handle CreateStateWalker makes for stateGraph
    RampProfile ramp;       // 0x6CC: the speed ramp toward the path's end (BuildPathSpeedProfile); its maxAccel is also the acceleration a node's speed is limited by, sqrt(maxAccel / chord)
    f32 travelDuration;     // 0x6DC: the seconds the run along the path takes (BuildPathSpeedProfile's duration; 10 at set-up)
    f32 timeScale;          // 0x6E0: how fast travelTime advances with the clock (1 at set-up)
    f32 travelTime;         // 0x6E4: the time into the run, 0 to travelDuration, raised by timeScale each second (UpdateRoboFalcon)
    HermiteScalarCurve* curveTable; // 0x6E8: the distance along the path over travelTime, a key at each of the path's nodes (BuildPathSpeedProfile)
    MemberObject* messageTarget; // 0x6EC: loaded (g_roboFalconLinks)
};

typedef char check_RoboFalcon[sizeof(RoboFalcon) == 0x6F0 ? 1 : -1];

// Class 0x25 (descriptor g_contactBreakableClass, 0x6D0 bytes), the contact breakable: a breakable
// that breaks open on the update after an object it accepts touches it. Its mask is 1 at set-up (Sly
// only); its contact slot (LatchContactObject) and a path follower's wheels touching it
// (world.cpp) latch the toucher, apply its anchor presets, scale its mass and mark it busy, and
// UpdateMaskedCollider then breaks it. The tally-kind path follower scores those of id 0x426 by who
// broke them (HandlePathFollowerNotification): Burning Rubber's computers, the only level that
// places an object of that id.
struct ContactBreakable : MaskedCollider {
    f32 scale;              // 0x6C0: the factor its mass is multiplied by when touched (1.0 at set-up)
    s32 linearAnchorPreset;   // 0x6C4: the linear anchor preset applied when touched; -1 (none) at set-up
    s32 angularAnchorPreset;   // 0x6C8: the angular anchor preset applied when touched; -1 (none) at set-up
    BaseObject* cur;        // 0x6CC: the body that touched it: the other end of the first accepted contact (LatchContactObject), or the path follower
};

typedef char check_ContactBreakable[sizeof(ContactBreakable) == 0x6D0 ? 1 : -1];

// Class 0x26, a land mine: all 18 of them are in A Hazardous Path, the van level with mines. It
// breaks open like the contact breakable, latches the switched collider that touched it, and on
// its next update hits that collider with hitKind if it is still the active one (UpdateLandMine).
struct LandMine : ContactBreakable {
    s32 hitKind;            // 0x6D0: the HitKind of the hit it hands out (InitHitRequest), set by the level's script
    SwitchedCollider* latchedCollider; // 0x6D4
    u8 pad6D8[0x6E0 - 0x6D8];
};

typedef char check_LandMine[sizeof(LandMine) == 0x6E0 ? 1 : -1];

#endif
