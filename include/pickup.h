// SPDX-License-Identifier: CC0-1.0
// The pickups: class 0x55 (descriptor D_0021C6C8, 0x390 bytes), the base of everything Sly
// collects by touching it, and its subclasses: 0x56 a lucky charm, 0x57 an extra life, 0x58 a
// coin, 0x59 a treasure key, 0x5A the Master Thief Sprint's hourglass, 0x5B a nitro of the Cooper
// Van races [inference]. 0x57 and 0x58 add a life for dropped ones (0x3A0 bytes). Written for this
// project from what retail's code does (config/us/classes.tsv; pickup.cpp).
//
// A pickup lies at rest, falls and bounces when dropped, is collected on touch, and is then gone
// for good when its flag-table bit is set (collectedFlagIndex). Coins and extra lives dropped by
// breakables and guards come from a pool of copies the world keeps (GatherFreePickups,
// ScatterPickups). Each class's fields follow its parent's; the pads keep every field at its
// retail offset. Class 0x55 sits under 0x02 (include/c02.h).
#ifndef PICKUP_H
#define PICKUP_H

// The pickups' class ids (IsObjectOfKind, GatherFreePickups, ScatterPickups).
enum PickupClass {
    PICKUP_CLASS_PICKUP = 0x55,         // the base class
    PICKUP_CLASS_LUCKY_CHARM = 0x56,
    PICKUP_CLASS_EXTRA_LIFE = 0x57,
    PICKUP_CLASS_COIN = 0x58,
    PICKUP_CLASS_TREASURE_KEY = 0x59,
    PICKUP_CLASS_SPRINT_HOURGLASS = 0x5A,
    PICKUP_CLASS_NITRO = 0x5B,          // [inference: the Cooper Van races' nitro]
};

#include "placed_object.h"
struct Camera;
struct ContactObject;
struct Pickup;


// What a pickup tells when it is collected (collectListener) or counts (countListener): an object
// that takes a message in its class's slot 31 (0x10 + 4 * 31 = 0x8C).
struct PickupListener {
    void (**vtbl)(PickupListener* self, void* message);
};

struct Pickup;

// An object a message names whose flags (+0xC) func_001473E0 tests; the player's modes read its
// class table, its parent and its root.
struct ContactObject {
    s32* vtbl;              // 0x00
    u8 pad4[0xC - 4];
    s32 fC;                 // 0x0C
    u8 pad10[0x18 - 0x10];
    ContactObject* parent;  // 0x18
    u8 pad1C[0x50 - 0x1C];
    s32 root;               // 0x50
};

// The states of a pickup (Pickup::state), set through its class's slot 47 (SetPickupState and the
// subclasses' setters, which act on PICKUP_STATE_COLLECTED and move on).
enum PickupState {
    PICKUP_STATE_NONE = -1,         // after InitPickup
    PICKUP_STATE_IDLE = 0,          // at rest; a dropped coin or life counts its life down
    PICKUP_STATE_COLLECTED = 1,     // touched: each class gives what it gives and moves on
    PICKUP_STATE_GONE = 2,          // hidden; a dropped one goes back to the pool
    PICKUP_STATE_FALLING = 3,       // dropped: falls and bounces, collectible after a second
    PICKUP_STATE_ORBITING = 4,      // an awarded lucky charm circling Sly
    PICKUP_STATE_ARRIVING = 5,      // the charm flying into Sly; counted on arrival
    PICKUP_STATE_VANISHING = 6,     // its vanish animation (walker key 0x263), still collectible
    PICKUP_STATE_PULLED = 7,        // pulled toward the player, counted at countRate; nothing in C sets it
};

// 0x55: the base pickup.
struct Pickup : PlacedObject {
    s32 state;              // 0x2D0: a PickupState
    f32 stateSince;         // 0x2D4: the clock when the state was set
    s32 initialState;       // 0x2D8: the state StartPickup sets
    s32 idleEvent;          // 0x2DC: the walker key state 0 starts, -1 for the default (0x261)
    f32 walkerTimeOffset;   // 0x2E0: i times D_00261B40 for the i-th scattered (ScatterPickups)
    void* stateGraph;       // 0x2E4: the graph of its state walker (SetPickupState)
    void* host;             // 0x2E8: its state walker (CreateStateWalker in SetPickupState)
    BaseObject* joinedObject; // 0x2EC: a class 0x75 object enabled only at rest and vanishing (SetPickupState)
    Vec4 motionPos;        // 0x2F0: pushed clear of what it overlaps (func_00146DB0)
    Vec4 motionVel;        // 0x300: its motion, split along the push (func_00146DB0)
    Vec4 motionAccel;      // 0x310: the push (func_001478F0 sets it, func_00146518 adds it to the motion)
    union {
        f32 glintChance;    // 0x320: the chance of a glint (effect 0x19) as its face turns past the camera [inference: a glint]
        s32 i320;
    };
    PlacedObject* glintAnchorAway; // 0x324: where the glint goes when it turns away from the camera
    PlacedObject* glintAnchorToward; // 0x328: and toward it (UpdatePickup)
    s32 belowCameraPlane;   // 0x32C: which side of the camera's plane it was last frame
    f32 lastGlintTime;      // 0x330: the time of the last glint
    s32 notPooled;          // 0x334: set for the level's own pickups, which never go back to the pool (SpawnListedObjectCopies copies only the others)
    void* pooled;           // 0x338: set (non-zero) while in the pool of dropped pickups; a dropped coin or life counts its life down only then
    s32 landed;             // 0x33C: set once it has landed on a slope (BouncePickupOffSurfaces)
    s32 collectible;        // 0x340: touch and contact collect it only when set; a nitro clears it
    f32 f344;               // 0x344
    union {
        f32 minBounceSpeed; // 0x348
        s32 i348;
    };
    f32 collisionRadius;    // 0x34C: the sphere it bounces with
    f32 touchRadius;        // 0x350: how close Sly's mesh must come to collect it
    f32 bounceRetention;    // 0x354
    f32 slideRetention;     // 0x358
    f32 spinAngle;          // 0x35C: an angle about v360, eased to 0 in state 4 (func_00146518)
    Vec4 spinAxis;         // 0x360: its axis (func_001478F0)
    s32 orbitSettled;       // 0x370: set once an orbiting charm has come to rest beside Sly (MovePickup)
    union {
        u8 tail374[8];      // 0x374: copied unaligned by CopyPickup
        Pickup* nextPickup; // 0x374: the link in the world's pickup list (list1C54)
    };
    s32 collectedFlagIndex; // 0x37C: its flag-table bit, set once collected for good
    PickupListener* collectListener; // 0x380: told when it is collected
    PickupListener* countListener; // 0x384: told the whole units f38C counts in state 7 (func_00147428)
    f32 countRate;          // 0x388
    f32 countAccum;         // 0x38C: f388 per second, added up in state 7
};

struct LuckyCharmPickup : Pickup {};
struct TreasureKey : Pickup {};
struct SprintHourglass : Pickup {};
struct NitroPickup : Pickup {};

// 0x57 and 0x58: a dropped one lasts a random time between two limits, then vanishes.
struct ExtraLifePickup : Pickup {
    f32 lifetimeMin;        // 0x390: 4 seconds
    f32 lifetimeMax;        // 0x394: 6 seconds
    f32 lifetimeLeft;       // 0x398
    u8 pad39C[0x3A0 - 0x39C];
};
struct CoinPickup : Pickup {
    f32 lifetimeMin;        // 0x390: 8 seconds
    f32 lifetimeMax;        // 0x394: 10 seconds
    f32 lifetimeLeft;       // 0x398
    u8 pad39C[0x3A0 - 0x39C];
};

typedef char check_StateNotifier[sizeof(Pickup) == 0x390 ? 1 : -1];
typedef char check_SoundNotifier[sizeof(LuckyCharmPickup) == 0x390 ? 1 : -1];
typedef char check_CountdownNotifier[sizeof(ExtraLifePickup) == 0x3A0 ? 1 : -1];
typedef char check_TimeRangeNotifier[sizeof(CoinPickup) == 0x3A0 ? 1 : -1];
typedef char check_SaveNotifier[sizeof(TreasureKey) == 0x390 ? 1 : -1];
typedef char check_DeadlineNotifier[sizeof(SprintHourglass) == 0x390 ? 1 : -1];
typedef char check_ArmedStateNotifier[sizeof(NitroPickup) == 0x390 ? 1 : -1];

// The methods (config/us/classes.tsv); a slot's function takes its class's object.
void InitPickup(Pickup* self);                       // 0x55 slot 0
void LoadPickup(Pickup* self, void* arg);         // 0x55 slot 10
void CopyPickup(Pickup* self, void* arg);          // 0x55 slot 9
void StartPickup(Pickup* self);                       // 0x55 slot 16
s32 HandlePickupContact(Pickup* self, ContactObject* b);           // 0x55 slot 45
void UpdatePickup(Pickup* self, f32 dt);                     // 0x55 slot 17 (original assembly)
void SetPickupState(Pickup* self, s32 state);              // 0x55 slot 47
void InitCoinPickup(CoinPickup* self);                       // 0x58 slot 0
void HandleCoinPickupNotification(CoinPickup* self, s32 kind, void* target);
void UpdateCoinPickup(CoinPickup* self, f32 dt);
void SetCoinPickupState(CoinPickup* self, s32 mode);
void InitLuckyCharmPickup(LuckyCharmPickup* self);
void SetLuckyCharmPickupState(LuckyCharmPickup* self, s32 mode);
void InitTreasureKey(TreasureKey* self);
void SetTreasureKeyState(TreasureKey* self, s32 mode);
void InitSprintHourglass(SprintHourglass* self);
void StartSprintHourglass(SprintHourglass* self);
void HandleSprintHourglassNotification(SprintHourglass* self, s32 kind, void* msg);
void UpdateSprintHourglass(SprintHourglass* self, f32 dt);
void SetSprintHourglassState(SprintHourglass* self, s32 mode);
void InitExtraLifePickup(ExtraLifePickup* self);
void HandleExtraLifePickupNotification(ExtraLifePickup* self, s32 kind, void* msg);
void UpdateExtraLifePickup(ExtraLifePickup* self, f32 dt);
void SetExtraLifePickupState(ExtraLifePickup* self, s32 mode);
void InitNitroPickup(NitroPickup* self);

#endif
