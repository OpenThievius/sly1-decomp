// SPDX-License-Identifier: CC0-1.0
// Class 0x20 (descriptor g_maskedColliderClass, 0x6C0 bytes) and the classes under it: 0x21 (0x22, 0x23,
// 0x24) and 0x25 (0x26). A collision object with a queue of commands (+0x550), a mask of the
// objects it reacts to (+0x63C, with the lists it names) and a flag it sets while it is busy
// (+0x678). Written for this project from what retail's code does (config/us/classes.tsv); one
// struct per class, named by class id until the naming step, each derived from its parent's.
#ifndef MASKED_COLLIDER_H
#define MASKED_COLLIDER_H

#include "collider.h"

struct StateWalker;     // a handle CreateStateWalker makes (state_walker.h)

// The aim attachment (AimAttachment, attachment.h) of the part PooledHolder keeps at 0x734, as the
// holder reads it: its target flag at 0x1C and its hold flag at 0x4C.
struct HeldAimAttachment {
    void** vtbl;            // 0x00
    u8 pad04[0x1C - 4];
    s32 aimAtTarget;        // 0x1C
    u8 pad20[0x4C - 0x20];
    s32 hold;               // 0x4C: AimAttachment::hold: set while the holder is idle (state 0x2B7), cleared when it leaves it (SetPooledHolderWalkerState)
};

struct MaskedCollider;
struct StateTrigger;
struct SwitchedCollider;
struct PooledObject;

// An entry of the queue at 0x554 (AddMaskedColliderKeyKind0 and its siblings append {kind, value}; the
// callback AttachMaskedColliderChildren fills `node` with the object it found for `key`).
struct MaskedQueueEntry {
    s32 kind;               // 0x00: 0 to 4
    s32 key;                // 0x04
    s32 node;               // 0x08
};

// Class 0x20's descriptor: 0x03's slots, then two more (slot n at 0x10 + 4n).
struct MaskedColliderDescriptor : ColliderDescriptor {
    void (*handleActivation)(MaskedCollider* self);  // 0x130: slot 72, the activation slot: release the queued objects (HandleMaskedColliderActivation; ReleaseCountedObject, ReleasePooledHolder)
    void* m49;                                       // 0x134: slot 73, 0 in this class and every class under it
};

struct MaskedCollider : Collider {
    s32 slotCount;          // 0x550: entries of slots
    MaskedQueueEntry slots[16]; // 0x554: AddMaskedColliderKeyKind0, 0013D8B0, 0013D900, 0013D950 append (kind 0, 1, 2, 3)
    s32 receiverKey;        // 0x614: a key for FindFirstObjectById, -1 at set-up
    BaseObject* receiver;   // 0x618: the object it found (slot 10, FindOrBuildMemberGroup when f614 is -1)
    s32 radiusKind;         // 0x61C: which radius slot 72 sends (0 sphereRadius or f2A4, 1 outerRadius or boundRadius)
    f32 releaseScale;       // 0x620: the scale of the kind-9 message slot 72 sends receiver with the radius (ObjectMessage::scale, HandleMaskedColliderActivation)
    f32 impulseScale;       // 0x624: 1.0 at set-up
    f32 scaleMin;           // 0x628: 0.8 at set-up
    f32 scaleMax;           // 0x62C: 1.2 at set-up
    f32 spread;             // 0x630: the random speed slot 72 gives each released object
    f32 spin;               // 0x634: the random spin it gives them
    s32 matchKey;           // 0x638: the id key slot 72 checks each with (MatchesObjectId)
    s32 mask;               // 0x63C: which objects IsObjectAccepted accepts: 0 any, bit 0 the player, bit 1 those in the lists, bit 2 those flagged 0x20
    s32 acceptedIdCount;    // 0x640
    s32 acceptedIds[4];     // 0x644: object ids; AddAcceptedObjectId appends (sets bit 1 of mask)
    s32 acceptedKindCount;  // 0x654
    s32 acceptedKinds[4];   // 0x658: the accepted object kinds (AddAcceptedKind appends)
    s32 eventKindCount;     // 0x668
    void* eventKinds[3];    // 0x66C: AddMaskedColliderListEntry appends
    s32 busy;               // 0x678: busy; slot 17 clears it and calls slot 72
    s32 keep;               // 0x67C: set, slot 72 leaves it in its parent's list
    s32 hold;               // 0x680: SetObjectHold (an id of the table at g_flagTable is kept at 0x688)
    s32 quiet;              // 0x684: set, slot 72 only marks it done
    s32 flagIndex;          // 0x688: TakeFlagTableIndex at set-up; slot 9 keeps it
    s32 hitLimit;           // 0x68C: 1 at set-up
    s32 hitCount;           // 0x690: the hits that reached the script (slot 48 counts it up against f68C)
    u8 pad694[0x698 - 0x694];
    s32 coinDropCount;      // 0x698: the coins it drops (CoinDropCount): COIN_DROP_ASSISTED in class 0x21
    u8 pad69C[0x6A0 - 0x69C];
    Vec4 scatterPoint;      // 0x6A0: where slot 72 scatters, in its own frame
    s32 coinDropKeepsCountdowns; // 0x6B0: set, its drop does not advance the assist controller's countdowns
    void* soundParams;      // 0x6B4: a block of 0x24 bytes (slot 9 copies it; GetMaskedColliderSoundParams makes it)
    u8 pad6B8[0x6C0 - 0x6B8];

    const MaskedColliderDescriptor* desc20() const { return (const MaskedColliderDescriptor*)desc; }
};

typedef char check_MaskedCollider[sizeof(MaskedCollider) == 0x6C0 ? 1 : -1];
typedef char check_Desc20[sizeof(MaskedColliderDescriptor) == 0x138 ? 1 : -1];

struct PlayerFlaggedCollider : MaskedCollider {
};

typedef char check_PlayerFlaggedCollider[sizeof(PlayerFlaggedCollider) == 0x6C0 ? 1 : -1];

struct CountedObject : PlayerFlaggedCollider {
    StateTrigger* counter;           // 0x6C0: told when the object is done (CountStateTriggerDone)
    u8 pad6C4[0x6D0 - 0x6C4];
};

typedef char check_CountedObject[sizeof(CountedObject) == 0x6D0 ? 1 : -1];

struct PooledHolder : PlayerFlaggedCollider {
    s32 templateId;         // 0x6C0: -1 at set-up; the kind of object slot 16 looks up
    s32 cnt;                // 0x6C4
    BaseObject* heldObject; // 0x6C8: slot 72 lets go of it
    PooledObject* reservedObject; // 0x6CC: the object of class 0x46 it holds while its state is 5 (AcquirePooledObject)
    f32 acquireDelay;       // 0x6D0: how long before AcquirePooledObject is tried again
    f32 throwHeight;        // 0x6D4: the height above throwTarget (Sly) a throw aims at (ThrowHeldPooledObject)
    f32 acquireTime;        // 0x6D8: the clock when AcquirePooledObject took the object
    s32 throwTarget;        // 0x6DC: Sly's rig object, what it throws at without an aimed item (SyncPooledHolderWithPlayer)
    PooledObject* targetObject; // 0x6E0: the collected item it aims at (UpdatePooledHolderAim)
    u8 pad6E4[0x6F0 - 0x6E4];
    Vec4 savedPos;          // 0x6F0: the template object's initial position, where AcquirePooledObject puts an object
    Mat3 savedRot;          // 0x700: and its initial rotation
    BaseObject* savedParent; // 0x730
    PlacedObject* aimPart;  // 0x734: linked (id 0x2B4): the part whose aim attachment aims at targetObject; put back at its initial pose in state 0x2B7 (HandlePooledHolderNotification)
    PlacedObject* aimPartMount; // 0x738: linked (id 0x2B5): turned back to its initial rotation with aimPart [inference: what aimPart turns on]
    void* stateGraph;       // 0x73C
    void* walker;           // 0x740
    s32 itemIdCount;        // 0x744
    s32 itemIds[8];         // 0x748: object ids
    s32 itemCount;          // 0x768
    void* items[8];         // 0x76C
    s32 collectedCount;     // 0x78C
    void* collected[8];     // 0x790
    s32 playerTouched;      // 0x7B0: set when the player (kind 7) touches it (RecordCollectedItem), cleared with the collected items; while set the walker goes to 0x2B8 and aims (UpdatePooledHolder)
    u8 pad7B4[0x7C0 - 0x7B4];
};

typedef char check_PooledHolder[sizeof(PooledHolder) == 0x7C0 ? 1 : -1];

struct TangentWeightCurve;

struct PathSpeedCollider : PlayerFlaggedCollider {
    void* path;             // 0x6C0: the path object it follows (MovePathSpeedCollider)
    void* stateGraph;       // 0x6C4: loaded (g_pathSpeedColliderLinks)
    StateWalker* walker;    // 0x6C8: a handle CreateStateWalker makes for x6C4
    f32 rampMaxSpeed;       // 0x6CC: with the next three, the RampProfile toward the path's end (BuildPathSpeedProfile): 1000 at set-up
    s32 rampEndSpeed;       // 0x6D0: 0 at set-up
    f32 rampTime;           // 0x6D4: 0.5 at set-up
    f32 rampMaxAccel;       // 0x6D8: 3000 at set-up; also the acceleration a node's speed is limited by, sqrt(rampMaxAccel / chord) (BuildPathSpeedProfile)
    f32 levelLimit;         // 0x6DC
    f32 levelRate;          // 0x6E0
    f32 level;              // 0x6E4: the level between 0 and f6DC, raised by f6E0 each second (UpdatePathSpeedCollider)
    TangentWeightCurve* curveTable; // 0x6E8: the path distance over the level, keys at the path's nodes (BuildPathSpeedProfile)
    void* messageTarget;    // 0x6EC: loaded (g_pathSpeedColliderLinks)
};

typedef char check_PathSpeedCollider[sizeof(PathSpeedCollider) == 0x6F0 ? 1 : -1];

struct MassScalingCollider : MaskedCollider {
    f32 scale;              // 0x6C0
    s32 linearAnchorPreset;   // 0x6C4: -1 at set-up
    s32 angularAnchorPreset;   // 0x6C8: -1 at set-up
    BaseObject* cur;        // 0x6CC
};

typedef char check_MassScalingCollider[sizeof(MassScalingCollider) == 0x6D0 ? 1 : -1];

struct LatchedSwitchCollider : MassScalingCollider {
    s32 hitKind;            // 0x6D0: the HitKind of the hit it hands out (InitHitRequest), set by the level's script
    SwitchedCollider* latchedCollider; // 0x6D4
    u8 pad6D8[0x6E0 - 0x6D8];
};

typedef char check_LatchedSwitchCollider[sizeof(LatchedSwitchCollider) == 0x6E0 ? 1 : -1];

#endif
