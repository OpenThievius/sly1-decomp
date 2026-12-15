// SPDX-License-Identifier: CC0-1.0
// The pickups: class 0x55 (descriptor g_pickupClass, 0x390 bytes), the base of everything Sly
// collects by touching it, and its subclasses: 0x56 a lucky charm, 0x57 an extra life, 0x58 a
// coin, 0x59 a treasure key, 0x5A the Master Thief Sprint's hourglass, 0x5B a nitro of the Cooper
// Van races (placed only in At the Dog Track and A Desperate Race). 0x57 and 0x58 add a lifetime
// for dropped ones (0x3A0 bytes). Written for this project from what the game's code does
// (pickup.cpp).
//
// A pickup lies at rest, falls and bounces when dropped, and is collected on touch or by a
// strike. A placed extra life sets its flag-table bit when collected (collectedFlagIndex), so a
// restart from a checkpoint snapshot taken after that starts it gone (StartPickup); the other
// kinds set no bit. Dropped coins and the lucky charm 100 coins buy come from copies
// FillPickupDropPool makes (0x23 coins, 5 charms); every pickup that goes gone with notPooled
// clear joins the same pool, the only source of dropped extra lives (GatherFreePickups,
// ScatterPickups). Each class's fields follow its parent's; the pads keep every field at its
// offset. Class 0x55 sits under 0x02 (include/placed_object.h).
#ifndef PICKUP_H
#define PICKUP_H

#include "placed_object.h"
struct BufferedStream;  // buffered_stream.h
struct PlacedObject;    // placed_object.h

struct StateGraph;      // state_graph.h
struct StateWalker;     // state_walker.h
struct Camera;
struct Pickup;

// The state walker keys SetPickupState starts for each state (idleKey replaces the rest key).
enum PickupWalkerKey {
    PICKUP_KEY_FALLING = 0x260,
    PICKUP_KEY_IDLE = 0x261,
    PICKUP_KEY_PULLED = 0x262,
    PICKUP_KEY_VANISHING = 0x263,
};

// The 0x50-byte message a pickup sends its listener's message receiver (receiveMessage: SetCoinPickupState,
// SetSprintHourglassState, SetExtraLifePickupState): the new state and the sender, or 0x81 and the whole units counted while
// pulled (UpdatePickup).
struct PickupListenerMessage {
    s32 state;              // 0x00
    Pickup* sender;         // 0x04: the pickup
    u8 pad08[0x40 - 0x08];
    s32 units;              // 0x40: the whole units counted so far (message 0x81, PICKUP_STATE_PULLED)
    u8 pad44[0x50 - 0x44];
};

// What a pickup tells when it is collected (collectListener) or counts (countListener): an object
// that takes a message in its class's message receiver (receiveMessage, word 31 of the descriptor:
// 4 * 31 = 0x7C).
struct PickupListener {
    void (**vtbl)(PickupListener* self, void* message);
};

struct Pickup;

// The states of a pickup (Pickup::state), set through its class's set-state method (SetPickupState
// and the subclasses' setters, which act on PICKUP_STATE_COLLECTED and move on).
enum PickupState {
    PICKUP_STATE_NONE = -1,         // after InitPickup
    PICKUP_STATE_IDLE = 0,          // at rest; a dropped coin or life counts its life down
    PICKUP_STATE_COLLECTED = 1,     // touched: each class gives what it gives and moves on
    PICKUP_STATE_GONE = 2,          // hidden; a dropped one goes back to the pool
    PICKUP_STATE_FALLING = 3,       // dropped: falls and bounces, collectible after a second
    PICKUP_STATE_ORBITING = 4,      // an awarded lucky charm circling Sly
    PICKUP_STATE_ARRIVING = 5,      // the charm flying into Sly; counted on arrival
    PICKUP_STATE_VANISHING = 6,     // its vanish animation (walker key PICKUP_KEY_VANISHING), still collectible
    PICKUP_STATE_PULLED = 7,        // closing in on the cane's tip, counted at countRate; no code sets it, a level script can (the state property sets through the set-state method)
};

// 0x55: the base pickup.
struct Pickup : PlacedObject {
    s32 state;              // 0x2D0: a PickupState
    f32 stateSince;         // 0x2D4: the clock when the state was set
    s32 initialState;       // 0x2D8: the state StartPickup sets
    s32 idleKey;            // 0x2DC: the walker key state 0 starts, -1 for PICKUP_KEY_IDLE; a script property
    f32 walkerTimeOffset;   // 0x2E0: how far a new walker starts in; i times g_scatterStagger for the i-th scattered (ScatterPickups); a script property
    StateGraph* stateGraph; // 0x2E4: the graph of its state walker (SetPickupState)
    StateWalker* stateWalker; // 0x2E8: its state walker (CreateStateWalker in SetPickupState), none in states without a key
    BaseObject* aimSpot;    // 0x2EC: its aim spot (class 0x75, LoadPickup enables it), in the world only at rest, while vanishing and a second into a fall, so that attacks aim at it and hit it (SetPickupState)
    Vec4 motionPos;         // 0x2F0: its position in free motion, pushed clear of what it overlaps (BouncePickupOffSurfaces); while orbiting the orbit's angle, radius and height around the charm anchor, while arriving its offset from it (SetPickupState)
    Vec4 motionVel;         // 0x300: the rate of motionPos, split along the push of a bounce (BouncePickupOffSurfaces)
    Vec4 motionAccel;       // 0x310: added to motionVel per second (MovePickup): g_pickupFallAcceleration while falling, else zero (SetPickupState)
    f32 glintChance;        // 0x320: the chance of a glint (effect 0x19) as its face turns past the camera [inference: a glint]
    PlacedObject* glintAnchorAway; // 0x324: where the glint goes when it turns away from the camera
    PlacedObject* glintAnchorToward; // 0x328: and toward it (UpdatePickup)
    s32 belowCameraPlane;   // 0x32C: which side of the camera's plane it was last frame
    f32 lastGlintTime;      // 0x330: the time of the last glint
    s32 notPooled;          // 0x334: a script property set in the level's data: when it goes gone it does not join the drop pool, and FillPickupDropPool does not copy it
    s32 pooled;             // 0x338: set (1) once it has entered PICKUP_STATE_GONE with notPooled clear, and never cleared: one of the drop pool, which GatherFreePickups reuses; a pooled coin or extra life at rest counts its lifetime down
    s32 landed;             // 0x33C: set once a falling bounce off a floor comes out slower than minBounceSpeed (BouncePickupOffSurfaces); the fall then ends at rest when it rises slower than 25 (UpdatePickup)
    s32 collectible;        // 0x340: touch and strikes collect it only when set (a script property); a nitro clears it
    f32 maxBounceSpeed;     // 0x344: 250, 300 or 500 by the pickup's kind (the subclass's Init) [inference: the counterpart of minBounceSpeed]; never read
    f32 minBounceSpeed;     // 0x348: the least speed a bounce off the floor keeps (BouncePickupOffSurfaces)
    f32 collisionRadius;    // 0x34C: the sphere it bounces with
    f32 touchRadius;        // 0x350: how close the reaching object's mesh must come to collect it (CollectPickupNearPlayer)
    f32 bounceRetention;    // 0x354: the share of the speed into a surface a bounce sends back
    f32 slideRetention;     // 0x358: the share of the speed along it a bounce keeps
    f32 spinAngle;          // 0x35C: an angle about spinAxis, eased to 0 while orbiting (MovePickup)
    Vec4 spinAxis;          // 0x360: its axis: the turn still to make toward facing the charm anchor as the orbit starts (SetPickupState)
    s32 orbitSettled;       // 0x370: set once an orbiting charm has come to rest beside Sly (MovePickup)
    union {
        u8 listLink[8];     // 0x374: the whole 8-byte list link, which CopyPickup saves and puts back unaligned
        Pickup* nextPickup; // 0x374: the link in the world's pickup list (World::pickupList)
    };
    s32 collectedFlagIndex; // 0x37C: its flag-table bit (InitPickup takes it), set when an extra life is collected
    PickupListener* collectListener; // 0x380: told when it is collected
    PickupListener* countListener; // 0x384: told the whole units countAccum counts while pulled (UpdatePickup)
    f32 countRate;          // 0x388: units counted per second while pulled, 30 at set-up; a script property
    f32 countAccum;         // 0x38C: countRate per second, added up while pulled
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

typedef char check_Pickup[sizeof(Pickup) == 0x390 ? 1 : -1];
typedef char check_LuckyCharmPickup[sizeof(LuckyCharmPickup) == 0x390 ? 1 : -1];
typedef char check_ExtraLifePickup[sizeof(ExtraLifePickup) == 0x3A0 ? 1 : -1];
typedef char check_CoinPickup[sizeof(CoinPickup) == 0x3A0 ? 1 : -1];
typedef char check_TreasureKey[sizeof(TreasureKey) == 0x390 ? 1 : -1];
typedef char check_SprintHourglass[sizeof(SprintHourglass) == 0x390 ? 1 : -1];
typedef char check_NitroPickup[sizeof(NitroPickup) == 0x390 ? 1 : -1];

// The methods; a slot's function takes its class's object.
void InitPickup(Pickup* self);                               // class 0x55's init method
void LoadPickup(Pickup* self, BufferedStream* stream);       // class 0x55's load method
void CopyPickup(Pickup* self, PlacedObject* other);          // class 0x55's copy method
void StartPickup(Pickup* self);                              // class 0x55's start method
s32 HandlePickupContact(Pickup* self, ObjectEvent* ev);      // class 0x55's event handler
void UpdatePickup(Pickup* self, f32 dt);                     // class 0x55's update method
void SetPickupState(Pickup* self, s32 state);                // class 0x55's set-state method
void InitCoinPickup(CoinPickup* self);                       // class 0x58's init method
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
