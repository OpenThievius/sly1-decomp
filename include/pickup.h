// SPDX-License-Identifier: CC0-1.0
// The pickups: Pickup (0x390 bytes), the base of what Sly collects by touching or striking it, and
// its subclasses: the coin and the extra life (0x3A0 bytes, with a lifetime for dropped ones), the
// lucky charm, the treasure key, the Master Thief Sprint's hourglass and the nitro of the Cooper Van
// races.
//
// A pickup lies at rest, falls and bounces when dropped, and can be thrown out of a pool: every one
// that goes gone joins the world's drop pool, unless it is notPooled, and guards and breakables drop
// coins and lives from it (ScatterPickups). A placed extra life stays collected in the flag table, so
// that a restart from a checkpoint does not bring it back.
#ifndef PICKUP_H
#define PICKUP_H

#include "placed_object.h"
#include "level_data_ids.h"
#include "value_range.h"

struct StateGraph;      // state_graph.h
struct StateWalker;     // state_walker.h
struct Pickup;

// The message a pickup sends its listeners (receiveMessage), as large as a SlotMessage: the
// PickupState it enters, or PICKUP_MESSAGE_COUNTED with the units counted while it is pulled.
#define PICKUP_MESSAGE_COUNTED 0x81
struct PickupListenerMessage {
    s32 state;
    Pickup* sender;
    u8 reserved[56];
    s32 units;
    u8 reservedEnd[12];
};

// The states of a pickup (Pickup::state), set through its class's setState method.
enum PickupState {
    PICKUP_STATE_NONE = -1,         // before the first
    PICKUP_STATE_IDLE = 0,          // at rest; a dropped coin or life counts its lifetime down
    PICKUP_STATE_COLLECTED = 1,     // gives what its class gives and moves on to another state
    PICKUP_STATE_GONE = 2,          // out of the world, in the drop pool unless it is notPooled
    PICKUP_STATE_FALLING = 3,       // dropped: falls and bounces, collectible after a second
    PICKUP_STATE_ORBITING = 4,      // an awarded lucky charm circling Sly
    PICKUP_STATE_ARRIVING = 5,      // the charm flying into Sly
    PICKUP_STATE_VANISHING = 6,     // its vanish animation, still collectible
    PICKUP_STATE_PULLED = 7,        // closing in on the tip of the cane; only a script sets it
};

typedef void (*PickupStateFn)(Pickup* self, s32 state);

struct PickupDescriptor {
    ClassHead head;
    u32 flags;
    s32 size;
    OBJECT_DESCRIPTOR_SLOTS
    PLACED_OBJECT_DESCRIPTOR_SLOTS
    PickupStateFn setState;
};

// A pickup's link in the world's list of pickups.
struct PickupLink {
    Pickup* next;
    Pickup* prev;
};

struct Pickup : PlacedObject {
    s32 state;              // a PickupState
    f32 stateSince;         // the clock when the state was set
    s32 initialState;
    s32 idleKey;            // the walker key it rests with; -1 for PICKUP_KEY_IDLE
    f32 walkerTimeOffset;   // how far into its first animation a new walker starts
    StateGraph* stateGraph;
    StateWalker* stateWalker; // none in the states without a walker key
    BaseObject* aimSpot;    // makes attacks aim at it; in the world only while it can be struck
    // Its free motion: position, velocity and acceleration in the world. While it orbits, the
    // position is an angle, a radius and a height around the charm anchor, while it arrives an offset
    // from it.
    Vec4 motionPos;
    Vec4 motionVel;
    Vec4 motionAccel;
    f32 glintChance;        // the chance of a glint each time its face turns past the camera
    PlacedObject* glintAnchorAway; // where the glint sits when its face points along the view
    PlacedObject* glintAnchorToward; // and when it points at the camera
    s32 glintSide;          // the side of the view its face pointed to last frame
    f32 lastGlintTime;
    s32 notPooled;          // set, it never joins the drop pool
    s32 pooled;             // set once it has joined the pool
    s32 landed;             // a bounce off a floor was too weak: it comes to rest as soon as it stops rising
    s32 collectible;        // Sly can collect it by touch and by strikes; clear for a nitro
    f32 maxBounceSpeed;     // unused
    f32 minBounceSpeed;     // the least speed a bounce off a floor keeps
    f32 collisionRadius;    // of the sphere it bounces with
    f32 touchRadius;        // how close the mesh of the reach object must come to collect it
    f32 bounceRetention;    // the share of the speed into a surface a bounce sends back
    f32 slideRetention;     // the share of the speed along it a bounce keeps
    f32 spinAngle;          // the turn about spinAxis an orbiting charm still has to make to face the anchor
    Vec4 spinAxis;
    s32 orbitSettled;       // an orbiting charm has come to rest beside Sly
    PickupLink link;        // World::pickups
    s32 collectedFlagIndex; // the flag-table bit an extra life sets when it is collected
    BaseObject* collectListener; // told when it is collected
    BaseObject* countListener; // told the units counted while it is pulled
    f32 countRate;          // units a second; 30 at set-up
    f32 countAccum;         // the part of a unit not told yet

    const PickupDescriptor* descriptor() const { return (const PickupDescriptor*)desc; }
};

struct LuckyCharmPickup : Pickup {};
struct TreasureKey : Pickup {};
struct SprintHourglass : Pickup {};
struct NitroPickup : Pickup {};

struct ExtraLifePickup : Pickup {
    ValueRange lifetime;    // how long a dropped one lies at rest before it vanishes; 4 to 6 seconds
    f32 lifetimeLeft;
};

struct CoinPickup : Pickup {
    ValueRange lifetime;    // the same; 8 to 10 seconds
    f32 lifetimeLeft;
};

typedef char check_Pickup[sizeof(Pickup) == 0x390 ? 1 : -1];
typedef char check_PickupDescriptor[sizeof(PickupDescriptor) == 0xD0 ? 1 : -1];
typedef char check_LuckyCharmPickup[sizeof(LuckyCharmPickup) == 0x390 ? 1 : -1];
typedef char check_ExtraLifePickup[sizeof(ExtraLifePickup) == 0x3A0 ? 1 : -1];
typedef char check_CoinPickup[sizeof(CoinPickup) == 0x3A0 ? 1 : -1];
typedef char check_TreasureKey[sizeof(TreasureKey) == 0x390 ? 1 : -1];
typedef char check_SprintHourglass[sizeof(SprintHourglass) == 0x390 ? 1 : -1];
typedef char check_NitroPickup[sizeof(NitroPickup) == 0x390 ? 1 : -1];

#endif
