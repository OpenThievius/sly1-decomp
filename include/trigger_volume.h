// SPDX-License-Identifier: CC0-1.0
// TriggerVolume (0x7A0 bytes): a volume (a sphere or a plane tree) that is not solid and is on while
// one of the objects it watches is inside it. Like a switch it drives other objects through its
// trigger (switch.h). CarmelitaPerchZone (0x7C0 bytes) derives from it.
#ifndef TRIGGER_VOLUME_H
#define TRIGGER_VOLUME_H

#include "collider.h"
#include "switch.h"
struct BufferedStream;
struct CarmelitaAttackPattern;  // carmelita_attack_pattern.h

// Each of a trigger volume's lists: the ids it watches, their objects, and those inside.
#define TRIGGER_VOLUME_OBJECT_CAPACITY 8

struct TriggerVolume : Collider {
    s32 watchedIdCount;     // 0: it watches Sly (watchesPlayer)
    s32 watchedIds[TRIGGER_VOLUME_OBJECT_CAPACITY];
    s32 watchedObjectCount;
    PlacedObject* watchedObjects[TRIGGER_VOLUME_OBJECT_CAPACITY];
    s32 insideCount;        // the watched objects inside at the last update, when it reports them
    PlacedObject* inside[TRIGGER_VOLUME_OBJECT_CAPACITY];
    s32 watchesPlayer;      // set, it watches the active controllable: whatever the player controls
    Trigger trigger;
    s32 turnsOnAgain;       // set, it is on again once it is no longer done, else off
    s32 reportsInside;      // set, it keeps track of every watched object inside and raises
                            // SCRIPT_EVENT_INSIDE_CHANGED when they change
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
    ListLink followablesLink; // the link in the current Carmelita's list of zones that are on (Carmelita::followables)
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
