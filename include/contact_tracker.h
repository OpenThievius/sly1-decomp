// SPDX-License-Identifier: CC0-1.0
// Class 0x36 (descriptor g_contactTrackerClass, 0x860 bytes), a part with collision that keeps a list of
// the objects it touches in a record of its own (+0x550), and class 0x37 (g_overlapTrackerClass, the same
// size) under it. Written for this project from what retail's code does
// (matching/config/us/classes.tsv; src/game/oscillator.cpp).
//
// Their fields follow class 0x03's and end at the size the descriptor gives; the pads keep every
// field at its retail offset.
#ifndef CONTACT_TRACKER_H
#define CONTACT_TRACKER_H

#include "collider.h"
struct HitRequest;
struct ScaledTransform;
struct Camera;
struct OverlapTracker;

struct ContactTracker;

// The record at +0x550 (InitTrackedNodes sets it up, FillTrackedNodes fills its two lists from the
// owner's children and from the ids it keeps, AddTrackedKey adds an id, AddTrackedNode adds an
// object, RemoveTrackedNode removes one).
struct ContactTrackerRecord {
    ContactTracker* owner;  // 0x00: the object it is in
    u32 hitKind;            // 0x04: the kind of hit it deals (HitKind: knockback at set-up, a pit or
                            // water in some owners): the player's immunity test, InitHitRequest
    f32 f08;                // 0x08: 150.0 at set-up; a level and script property no code reads
    s32 dropsPlayer;        // 0x0C: a bool property (levels, scripts): nonzero, the hit's callback
                            // (ReturnPlayerToTrackedNode) sets the player down at the chosen node and he
                            // falls; zero, it tosses him there
    s32 count;              // 0x10: the ids in keys
    s32 keys[32];           // 0x14: object ids (AddTrackedKey)
    u32 found;              // 0x94: the objects in nodes
    BaseObject* nodes[32];  // 0x98
    u8 pad118[0x120 - 0x118];
};

// A held contact: the object it touches and two vectors of the contact (CollectTouchingObjects).
struct HeldContact {
    Collider* obj;               // 0x00
    u8 pad04[0x10 - 0x04];
    Vec4 point;            // 0x10
    Vec4 normal;           // 0x20
};

// 0x36: set up by InitContactTracker, which marks the part (partMode = 1, flag bits 36 to 39 = 2) and
// sets up the record; its update method (CollectTouchingObjects) collects up to ten of the other
// bodies' objects it touches in `slots`.
struct ContactTracker : Collider {
    ContactTrackerRecord rec; // 0x550
    HeldContact slots[10];  // 0x670
    s32 count;              // 0x850
    u8 pad854[0x860 - 0x854];
};

// 0x37: the same layout; it also sets bit 43 of the flags and puts linearAnchor and angularAnchor in mode 3.
struct OverlapTracker : ContactTracker {
};

typedef char check_Rec36[sizeof(ContactTrackerRecord) == 0x120 ? 1 : -1];
typedef char check_ContactTracker[sizeof(ContactTracker) == 0x860 ? 1 : -1];
typedef char check_OverlapTracker[sizeof(OverlapTracker) == 0x860 ? 1 : -1];

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void InitContactTracker(ContactTracker* self);                       // class 0x36's init method
void CopyContactTracker(ContactTracker* self, ContactTracker* src);  // class 0x36's copy method
void StartContactTracker(ContactTracker* self);                      // class 0x36's start method
void CollectTouchingObjects(ContactTracker* self, f32 dt);           // class 0x36's update method
void ApplyContactTrackerTransform(ContactTracker* self, Camera* cam, ScaledTransform* xf); // class 0x36's transform method (the common slot)
int PrepareContactTrackerHit(ContactTracker* self, void* source, HitRequest* offer); // class 0x36's prepare-hit method
void InitOverlapTracker(OverlapTracker* o);                          // class 0x37's init method

#endif
