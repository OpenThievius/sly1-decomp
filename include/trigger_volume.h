// SPDX-License-Identifier: CC0-1.0
// TriggerVolume (descriptor g_triggerVolumeClass, 0x7A0 bytes), the trigger volume, and its child
// 0x2A (g_carmelitaPerchZoneClass, 0x7C0 bytes), the Carmelita perch zone: a volume (a sphere or a
// plane tree) that is not solid and is on while one of the objects it watches (looked up by id, or
// the active switched collider when it lists none) is inside it; like the switch it then plays its
// clips and sends its walker targets. It embeds the same 0x1CC-byte zone record as Switch
// (TriggerZoneRecord, include/switch.h), as its zone.
#ifndef TRIGGER_VOLUME_H
#define TRIGGER_VOLUME_H

#include "collider.h"
#include "switch.h"
struct BufferedStream;
struct CarmelitaAttackPattern;  // carmelita_attack_pattern.h

// The objects a trigger volume watches: its ids, the objects found for them and those inside.
#define TRIGGER_VOLUME_OBJECT_CAPACITY 8

struct TriggerVolume : Collider {
    s32 countIds;           // how many ids it was loaded with (the start method looks each up)
    s32 ids[TRIGGER_VOLUME_OBJECT_CAPACITY];
    s32 countObjs;          // the objects the start method found
    s32 objs[TRIGGER_VOLUME_OBJECT_CAPACITY]; // (the objects as the loop stores them)
    s32 countInside;        // the objects inside at the last update (UpdateTriggerVolume keeps them)
    PlacedObject* inside[TRIGGER_VOLUME_OBJECT_CAPACITY]; // the objects found inside (UpdateTriggerVolume); ListTriggerVolumeInside hands each to a script list
    s32 testsActiveCollider; // set to 1 when there are no ids
    TriggerZoneRecord zone; // its helpers take the record's address (InitZoneRecord, CollectZoneChildren, StartZoneRecord, SetZoneMode)
    s32 timedModeNext;      // UpdateTriggerVolume's next mode when a timed mode 2 runs out (1 if set, else 0)
    s32 reportInside;       // tested by the load method (then zone.staysActive = 1)
    u8 reserved[12];
};

// the Carmelita perch zone: a trigger volume that tells the current Carmelita where to
// stand while it is on: the perch (anchor) she leaps to, and the attack pattern
// (CarmelitaAttackPattern) she fires with from there. Its zone turning on appends it to her list of
// zones, turning off removes it (HandleCarmelitaPerchZoneNotification); she follows the newest
// (ChooseCarmelitaMode). Only Carmelita reads it.
struct CarmelitaPerchZone : TriggerVolume {
    s32 anchorId;           // the id of its perch; -1 (none) at set-up
    BaseObject* anchor;     // the perch: the object of anchorId, or its first child of kind 0x7E (post-load)
    s32 tuneObjectId;       // the id of its attack pattern; -1 at set-up
    CarmelitaAttackPattern* tuneObject; // its attack pattern (post-load), or none: Carmelita on its perch then idles without firing
    ObjectListLink followablesLink; // the link in the current Carmelita's list of zones that are on (Carmelita::followables)
    u8 reserved[8];
};

typedef char check_TriggerVolume[sizeof(TriggerVolume) == 0x7A0 ? 1 : -1];
typedef char check_CarmelitaPerchZone[sizeof(CarmelitaPerchZone) == 0x7C0 ? 1 : -1];

// QueryPlaneTreePoint's answer: the leaf the point falls in, or a cut through it.
enum PlaneTreeAnswer {
    PLANE_TREE_BELOW = 0,   // the leaf an empty below side ends in
    PLANE_TREE_ABOVE = 1,   // the leaf an empty above side ends in
    PLANE_TREE_CUT = 2,     // the neighborhood reaches both: the node written last is the cut
};

#endif
