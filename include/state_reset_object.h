// SPDX-License-Identifier: CC0-1.0
// Role: an object with a three-state value (0, 1, 2) that returns to 0 on a message for its id or when state 2 times out (UpdateItemTimeouts), and keeps its keyed entries while in state 2.
// Class 0x62 (descriptor g_stateResetObjectClass, 0x330 bytes), a placed object that watches for one object
// id. Written for this project from what retail's code does (matching/config/us/classes.tsv).
//
// Its fields follow class 0x02's and end at the size its descriptor gives; the pads keep every
// field at its retail offset.
#ifndef STATE_RESET_OBJECT_H
#define STATE_RESET_OBJECT_H

#include "placed_object.h"
struct StateResetGroup; // state_reset_object.h

// 0x62: InitStateResetObject sets state and groupId to -1 (none); HandleStateResetNotification resets the
// object when a player of its animation reaches its end.
struct StateResetObject : PlacedObject {
    s32 state;              // 0x2D0: -1 for none
    f32 stateTime;          // 0x2D4: the game time its state last changed
    f32 stateDuration;      // 0x2D8: how long state 2 lasts (UpdateItemTimeouts)
    Animation* animation;   // 0x2DC: the object with id 0x2EB, found at start (g_stateResetObjectLinks);
                            // an agent plays it (CreateAgentAnimationPlayer); an ON item with one does not
                            // time out (UpdateItemTimeouts)
    s32 groupId;            // 0x2E0: -1 for none
    s32 targetCount;        // 0x2E4
    u8 targets[1];          // 0x2E8: the table of up to four keyed walker targets
    u8 pad2E9[0x328 - 0x2E9];
    StateResetGroup* group; // 0x328: the record of the ones sharing groupId (GroupAnimationEventObjects), whose timeouts an agent schedules
    u8 pad32C[0x330 - 0x32C];
};

typedef char check_StateResetObject[sizeof(StateResetObject) == 0x330 ? 1 : -1];

struct GuardSquad;          // include/guard_squad.h

// The 48-byte record of the class 0x62 objects that share an id (StateResetObject::group): CreateStateResetGroup
// makes it, AppendToSmallList and RemoveFromSmallList keep its objects, ScheduleItemTimeouts
// queues UpdateItemTimeouts on it.
struct StateResetGroup {
    void* vtbl;             // 0x00: g_stateResetGroupMethods
    s32 count;              // 0x04
    StateResetObject* items[8]; // 0x08
    s32 scheduled;          // 0x28: UpdateItemTimeouts is queued
    GuardSquad* owner;      // 0x2C: the keeper that made it (GroupAnimationEventObjects)
};

typedef char check_StateResetGroup[sizeof(StateResetGroup) == 0x30 ? 1 : -1];

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void InitStateResetObject(StateResetObject* self);                       // 0x62 slot 0
void HandleStateResetNotification(StateResetObject* self, s32 kind, BaseObject* msg); // 0x62 slot 13
void StartStateResetObject(StateResetObject* self);                      // 0x62 slot 16
void UpdateStateResetObject(void);                                       // 0x62 slot 17 (empty)

#endif
