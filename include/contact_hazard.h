// SPDX-License-Identifier: CC0-1.0
// ContactHazard (descriptor g_contactHazardClass, 0x860 bytes), the contact hazard: a part that
// knocks Sly back when he touches it and then puts him back at the best of its return points
// (HazardReturnPoints, rec), and that catches the rats (Rat) touching it. HazardZone
// (g_hazardZoneClass, the same size) under it is the hazard zone, which hits Sly whenever he
// overlaps it, the bottomless pit among them.
//
// Their fields follow Collider's and end at the size the descriptor gives.
#ifndef CONTACT_HAZARD_H
#define CONTACT_HAZARD_H

#include "collider.h"
struct HitRequest;
struct ScaledTransform;
struct Camera;
struct HazardZone;
struct Rat;             // rat.h

struct ContactHazard;

// The most ids and return points a hazard's record holds (HazardReturnPoints::keys, nodes).
#define HAZARD_RETURN_POINT_CAPACITY 32

// The places a hazard puts the player back at after its hit, a contact hazard's rec and a liquid
// volume's trackedNodes. InitTrackedNodes sets it up,
// FillTrackedNodes fills nodes from the owner's point and path-curve children and from the
// objects keys name, AddTrackedKey adds an id, AddTrackedNode adds an object of the classes the
// player can be put back at (points, path curves, hooks, climbables, rails, spire points) and
// RemoveTrackedNode removes one. The hit's callback, ReturnPlayerToTrackedNode, picks the best of
// nodes.
struct HazardReturnPoints {
    ContactHazard* owner;  // the object it is in
    u32 hitKind;            // the kind of hit it deals (HitKind: knockback at set-up, a pit or
                            // water in some owners): the player's immunity test, InitHitRequest
    f32 unusedProperty;     // 150.0 at set-up; a level and script property no code reads
    s32 dropsPlayer;        // a bool property (levels, scripts): nonzero, the hit's callback
                            // (ReturnPlayerToTrackedNode) sets the player down at the chosen node and he
                            // falls; zero, it tosses him there
    s32 count;              // the ids in keys
    s32 keys[HAZARD_RETURN_POINT_CAPACITY]; // ids of objects to put the player back at (AddTrackedKey)
    u32 found;              // the objects in nodes
    BaseObject* nodes[HAZARD_RETURN_POINT_CAPACITY]; // the return points
    u8 reserved[8];         // no reader
};

// A rat the contact hazard touches this frame, with the contact's point and normal
// (CollectTouchingObjects).
struct HeldContact {
    Rat* obj;                    // the rat
    Vec4 point;
    Vec4 normal;
};

// The most rats a contact hazard holds (ContactHazard::slots).
#define HAZARD_CONTACT_CAPACITY 10

// 0x36: InitContactHazard makes it a hitting part (partMode = 1, which makes UpdatePlayer deal a
// knockback hit on contact; flag bits 36 to 39 = 2) and sets up the record; the hit it prepares
// (PrepareContactHazardHit) is the record's. Its update method (CollectTouchingObjects) holds up to
// ten rats that touch it in `slots` and sends each an object event, which catches it.
struct ContactHazard : Collider {
    HazardReturnPoints rec; // where the player is put back at after its hit
    HeldContact slots[HAZARD_CONTACT_CAPACITY]; // the rats touching it this frame
    s32 count;              // the rats in slots
};

// 0x37, the hazard zone: the same layout; it also sets bit 43 of the flags and puts linearAnchor
// and angularAnchor in mode 3. Its update method (UpdateHazardZone) hits the active player with
// rec.hitKind whenever he overlaps it; with HIT_KIND_PIT only once he is falling or at rest wholly
// inside it.
struct HazardZone : ContactHazard {
};

typedef char check_Rec36[sizeof(HazardReturnPoints) == 0x120 ? 1 : -1];
typedef char check_ContactHazard[sizeof(ContactHazard) == 0x860 ? 1 : -1];
typedef char check_HazardZone[sizeof(HazardZone) == 0x860 ? 1 : -1];

#endif
