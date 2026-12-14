// SPDX-License-Identifier: CC0-1.0
// Class 0x29 (descriptor g_triggerVolumeClass, 0x7A0 bytes), the trigger volume, and its child 0x2A
// (g_carmelitaPerchZoneClass, 0x7C0 bytes), the Carmelita perch zone: a volume (a sphere or a plane
// tree) that is not solid and is on while one of the objects it watches (looked up by id, or the
// active switched collider when it lists none) is inside it; like the switch (class 0x28) it then
// plays its clips and sends its walker targets. It embeds the same 0x1CC-byte zone record as class
// 0x28 (TriggerZoneRecord, include/switch.h), at +0x5C0 instead of +0x554. Written for this project
// from what the game's code does.
#ifndef TRIGGER_VOLUME_H
#define TRIGGER_VOLUME_H

#include "collider.h"
#include "switch.h"
struct BufferedStream;
struct CarmelitaAttackPattern;  // class 0x64 (carmelita_attack_pattern.h)

struct TriggerVolume : Collider {
    s32 countIds;           // 0x550: how many ids it was loaded with (the start method looks each up)
    s32 ids[8];             // 0x554
    s32 countObjs;          // 0x574: the objects the start method found
    s32 objs[8];            // 0x578: (the objects as the loop stores them)
    s32 countInside;        // 0x598: the objects inside at the last update (UpdateTriggerVolume keeps them)
    PlacedObject* inside[8]; // 0x59C: the objects found inside (UpdateTriggerVolume); ListTriggerVolumeInside hands each to a script list
    s32 testsActiveCollider; // 0x5BC: set to 1 when there are no ids
    TriggerZoneRecord zone; // 0x5C0: its helpers take the record's address (InitZoneRecord, CollectZoneChildren, StartZoneRecord, SetZoneMode)
    s32 timedModeNext;      // 0x78C: UpdateTriggerVolume's next mode when a timed mode 2 runs out (1 if set, else 0)
    s32 reportInside;       // 0x790: tested by the load method (then zone.staysActive = 1)
    u8 pad794[0x7A0 - 0x794];
};

// Class 0x2A, the Carmelita perch zone: a trigger volume that tells the current Carmelita chaser
// (class 0x47) where to stand while it is on: the perch (anchor) she leaps to, and the attack
// pattern (class 0x64) she fires with from there. Its zone turning on appends it to her list of
// zones, turning off removes it (HandleCarmelitaPerchZoneNotification); she follows the newest
// (ChooseCarmelitaChaserMode). Only the Carmelita chaser reads it.
struct CarmelitaPerchZone : TriggerVolume {
    s32 anchorId;           // 0x7A0: the id of its perch; -1 (none) at set-up
    BaseObject* anchor;     // 0x7A4: the perch: the object of anchorId, or its first child of kind 0x7E (post-load)
    s32 tuneObjectId;       // 0x7A8: the id of its attack pattern; -1 at set-up
    CarmelitaAttackPattern* tuneObject; // 0x7AC: its attack pattern (post-load), or none: a Carmelita chaser on its perch then idles without firing
    ObjectListLink followablesLink; // 0x7B0: the link in the current Carmelita chaser's list of zones that are on (CarmelitaChaser::followables)
    u8 pad7B8[0x7C0 - 0x7B8];
};

typedef char check_TriggerVolume[sizeof(TriggerVolume) == 0x7A0 ? 1 : -1];
typedef char check_CarmelitaPerchZone[sizeof(CarmelitaPerchZone) == 0x7C0 ? 1 : -1];

void InitTriggerVolume(TriggerVolume* self);                          // init
void CopyTriggerVolume(TriggerVolume* self, TriggerVolume* src);       // copy
void LoadTriggerVolume(TriggerVolume* self, BufferedStream* stream);  // load
void StartTriggerVolume(TriggerVolume* self);                         // start
void InitCarmelitaPerchZone(CarmelitaPerchZone* self);                  // init
void HandleCarmelitaPerchZoneNotification(CarmelitaPerchZone* self, s32 kind, void* arg); // notification handler
void ResolveCarmelitaPerchZoneLinks(CarmelitaPerchZone* self);          // post-load

// QueryPlaneTreePoint's answer: the leaf the point falls in, or a cut through it.
enum PlaneTreeAnswer {
    PLANE_TREE_BELOW = 0,   // the leaf an empty below side ends in
    PLANE_TREE_ABOVE = 1,   // the leaf an empty above side ends in
    PLANE_TREE_CUT = 2,     // the neighborhood reaches both: the node written last is the cut
};

#endif
