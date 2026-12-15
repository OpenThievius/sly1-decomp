// SPDX-License-Identifier: CC0-1.0
// Class 0x36 (descriptor g_contactHazardClass, 0x860 bytes), the contact hazard: a part that knocks
// Sly back when he touches it and then puts him back at the best of its return points
// (HazardReturnPoints, +0x550), and that catches the rats (class 0x41) touching it. Class 0x37
// (g_hazardZoneClass, the same size) under it is the hazard zone, which hits Sly whenever he
// overlaps it, the bottomless pit among them. Written for this project from what the game's code
// does (src/game/oscillator.cpp).
//
// Their fields follow class 0x03's and end at the size the descriptor gives; the pads keep every
// field at its offset.
#ifndef CONTACT_HAZARD_H
#define CONTACT_HAZARD_H

#include "collider.h"
struct HitRequest;
struct ScaledTransform;
struct Camera;
struct HazardZone;

struct ContactHazard;

// The places a hazard puts the player back at after its hit, at +0x550 of a contact hazard and at
// +0x590 of a liquid volume (LiquidVolume::trackedNodes). InitTrackedNodes sets it up,
// FillTrackedNodes fills nodes from the owner's point and path-curve children and from the
// objects keys name, AddTrackedKey adds an id, AddTrackedNode adds an object of the classes the
// player can be put back at (points, path curves, hooks, climbables, rails, spire points) and
// RemoveTrackedNode removes one. The hit's callback, ReturnPlayerToTrackedNode, picks the best of
// nodes.
struct HazardReturnPoints {
    ContactHazard* owner;  // 0x00: the object it is in
    u32 hitKind;            // 0x04: the kind of hit it deals (HitKind: knockback at set-up, a pit or
                            // water in some owners): the player's immunity test, InitHitRequest
    f32 unusedProperty;     // 0x08: 150.0 at set-up; a level and script property no code reads
    s32 dropsPlayer;        // 0x0C: a bool property (levels, scripts): nonzero, the hit's callback
                            // (ReturnPlayerToTrackedNode) sets the player down at the chosen node and he
                            // falls; zero, it tosses him there
    s32 count;              // 0x10: the ids in keys
    s32 keys[32];           // 0x14: ids of objects to put the player back at (AddTrackedKey)
    u32 found;              // 0x94: the objects in nodes
    BaseObject* nodes[32];  // 0x98: the return points
    u8 pad118[0x120 - 0x118];
};

// A rat the contact hazard touches this frame, with the contact's point and normal
// (CollectTouchingObjects).
struct HeldContact {
    Collider* obj;               // 0x00: the rat
    u8 pad04[0x10 - 0x04];
    Vec4 point;            // 0x10
    Vec4 normal;           // 0x20
};

// 0x36: InitContactHazard makes it a hitting part (partMode = 1, which makes UpdatePlayer deal a
// knockback hit on contact; flag bits 36 to 39 = 2) and sets up the record; the hit it prepares
// (PrepareContactHazardHit) is the record's. Its update method (CollectTouchingObjects) holds up to
// ten rats that touch it in `slots` and sends each an object event, which catches it.
struct ContactHazard : Collider {
    HazardReturnPoints rec; // 0x550: where the player is put back at after its hit
    HeldContact slots[10];  // 0x670: the rats touching it this frame
    s32 count;              // 0x850: the rats in slots
    u8 pad854[0x860 - 0x854];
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

// The methods; a slot's function takes its class's object.
void InitContactHazard(ContactHazard* self);                       // class 0x36's init method
void CopyContactHazard(ContactHazard* self, ContactHazard* src);  // class 0x36's copy method
void StartContactHazard(ContactHazard* self);                      // class 0x36's start method
void CollectTouchingObjects(ContactHazard* self, f32 dt);           // class 0x36's update method
void ApplyContactHazardTransform(ContactHazard* self, Camera* cam, ScaledTransform* xf); // class 0x36's transform method (the common slot)
int PrepareContactHazardHit(ContactHazard* self, void* source, HitRequest* offer); // class 0x36's prepare-hit method
void InitHazardZone(HazardZone* o);                          // class 0x37's init method

#endif
