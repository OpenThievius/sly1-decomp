// SPDX-License-Identifier: CC0-1.0
// Class 0x7D (descriptor g_objectSubGroupClass, 0x330 bytes), a placed object that holds the objects it
// creates from the level stream (LoadObjectSubGroup loads them; StartObjectSubGroup starts each one).
// Written for this project from what retail's code does (matching/config/us/classes.tsv).
//
// Its fields follow class 0x02's and end at the size its descriptor gives; the pads keep every
// field at its retail offset.
#ifndef OBJECT_SUB_GROUP_H
#define OBJECT_SUB_GROUP_H

#include "placed_object.h"
struct BufferedStream;
struct LevelInfo;
struct ObjectSubGroup;

// ObjectSubGroup::state: where the player stands with the group's zone, the exit it is
// (UpdateObjectSubGroup moves it on; the arrival puts every group not finished back to 0).
enum ObjectSubGroupState {
    OBJECT_SUB_GROUP_STATE_STARTED_INSIDE = 0,  // the player may be inside: wait until he is out
    OBJECT_SUB_GROUP_STATE_STEPPED_OUT = 1,     // just out: a while outside arms it
    OBJECT_SUB_GROUP_STATE_FINISHED = 2,        // a Master Thief Sprint ended at it
    OBJECT_SUB_GROUP_STATE_ARMED = 3,           // entering leaves; coming near in view announces
    OBJECT_SUB_GROUP_STATE_ANNOUNCING = 4,      // the destination's caption shows
    OBJECT_SUB_GROUP_STATE_LEAVING = 5          // the exit's animations play, then the fade
};
// 0x7D: its own fields are read in two places only, the child table and what LoadObjectSubGroup
// reads from the stream.
struct ObjectSubGroup : PlacedObject {
    s32 selected;           // 0x2D0: FindActiveObjectSubGroup returns the first group with it set
    void* requiresKey;      // 0x2D4: set: at start the group's whole tree is taken out of its parent
                            // while the level's key (LEVEL_FLAG_KEY) is not found, and reaching it ends
                            // a best-time run (StartObjectSubGroup, StartObjectSubGroupFinish) [inference]
    s32 exitsLevel;         // 0x2D8
    s32 nearCheck;          // 0x2DC: tested before the player counts as near (UpdateObjectSubGroup)
    s32 finishesTimedRun;   // 0x2E0
    s32 state;              // 0x2E4: ObjectSubGroupState, cleared by the load
    f32 stateStartTime;     // 0x2E8
    s32 meshPointCount;     // 0x2EC: the mesh tables ReadMeshTables reads: the points' count,
    void* meshPoints;       // 0x2F0  the points,
    s32 meshLinkCount;      // 0x2F4  and the links' count
    void* faceTree;         // 0x2F8: and the links (the face tree)
    LevelInfo* levelEntry;  // 0x2FC: the level entry it shows (GetLevelIdByKey)
    s32 defaultFadeValue;   // 0x300
    s32 flagSource;         // 0x304: which entry word holds the flag
    s32 flaggedFadeText;    // 0x308
    s32 flaggedFadeValue;   // 0x30C
    s32 count;              // 0x310: how many children
    BaseObject** items;     // 0x314: the children, each created by CreateTypedRecord
    s32 exitFadeStyle;      // 0x318: the ScreenFadeStyle of the fade out of the level
    f32 fadeTime;           // 0x31C
    f32 nearWaitTime;       // 0x320: the time the player must have been in range of f2E8 (UpdateObjectSubGroup)
    f32 fadeDelay;          // 0x324
    u8 pad328[0x330 - 0x328];
};

typedef char check_ObjectSubGroup[sizeof(ObjectSubGroup) == 0x330 ? 1 : -1];

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void LoadObjectSubGroup(ObjectSubGroup* self, BufferedStream* stream); // 0x7D slot 10
void StartObjectSubGroup(ObjectSubGroup* self);                  // 0x7D slot 16

#endif
