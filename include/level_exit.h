// SPDX-License-Identifier: CC0-1.0
// Class 0x7D (descriptor g_levelExitClass, 0x330 bytes), a level exit: a placed zone that, once the
// player enters it, shows its destination, plays its animations and fades out of the level
// (LevelExitState, UpdateLevelExit, StartLevelExitFinish, BeginLevelExit). It holds the objects it
// creates from the level stream (LoadLevelExit loads them; StartLevelExit starts each one).
// Written for this project from what retail's code does (matching/config/us/classes.tsv).
//
// Its fields follow class 0x02's and end at the size its descriptor gives; the pads keep every
// field at its retail offset.
#ifndef LEVEL_EXIT_H
#define LEVEL_EXIT_H

#include "placed_object.h"
struct BufferedStream;
struct FaceTreePlane;  // collider.h
struct LevelInfo;
struct LevelExit;

// LevelExit::state: where the player stands with the exit's zone
// (UpdateLevelExit moves it on; the arrival puts every exit not finished back to 0).
enum LevelExitState {
    LEVEL_EXIT_STATE_STARTED_INSIDE = 0,  // the player may be inside: wait until he is out
    LEVEL_EXIT_STATE_STEPPED_OUT = 1,     // just out: a while outside arms it
    LEVEL_EXIT_STATE_FINISHED = 2,        // a Master Thief Sprint ended at it
    LEVEL_EXIT_STATE_ARMED = 3,           // entering leaves; coming near in view announces
    LEVEL_EXIT_STATE_ANNOUNCING = 4,      // the destination's caption shows
    LEVEL_EXIT_STATE_LEAVING = 5          // the exit's animations play, then the fade
};
// 0x7D: its own fields are read in two places only, the child table and what LoadLevelExit
// reads from the stream.
struct LevelExit : PlacedObject {
    s32 selected;           // 0x2D0: FindActiveLevelExit returns the first exit with it set
    s32 requiresKey;        // 0x2D4: a bool property (class default 0, LoadLevelExit's property records); set: at start the exit's whole tree is taken out of its parent
                            // while the level's key (LEVEL_FLAG_KEY) is not found, and reaching it ends
                            // a best-time run (StartLevelExit, StartLevelExitFinish) [inference]
    s32 exitsLevel;         // 0x2D8
    s32 nearCheck;          // 0x2DC: tested before the player counts as near (UpdateLevelExit)
    s32 finishesTimedRun;   // 0x2E0
    s32 state;              // 0x2E4: LevelExitState, cleared by the load
    f32 stateStartTime;     // 0x2E8
    s32 meshPointCount;     // 0x2EC: the mesh tables ReadMeshTables reads: the points' count,
    FaceTreePlane* meshPoints; // 0x2F0  the planes (ReadMeshTables), which no code reads but through the links,
    s32 meshLinkCount;      // 0x2F4  and the links' count
    FaceTreeNode* faceTree; // 0x2F8: and the links (the face tree UpdateLevelExit tests the player against)
    LevelInfo* levelEntry;  // 0x2FC: the level entry it shows (GetLevelIdByKey)
    s32 defaultFadeValue;   // 0x300
    s32 flagSource;         // 0x304: which entry word holds the flag
    s32 flaggedFadeText;    // 0x308
    s32 flaggedFadeValue;   // 0x30C
    s32 count;              // 0x310: how many children
    BaseObject** items;     // 0x314: the children, each created by CreateTypedRecord
    s32 exitFadeStyle;      // 0x318: the ScreenFadeStyle of the fade out of the level
    f32 fadeTime;           // 0x31C
    f32 nearWaitTime;       // 0x320: the time the player must have been in range of f2E8 (UpdateLevelExit)
    f32 fadeDelay;          // 0x324
    u8 pad328[0x330 - 0x328];
};

typedef char check_LevelExit[sizeof(LevelExit) == 0x330 ? 1 : -1];

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void LoadLevelExit(LevelExit* self, BufferedStream* stream); // class 0x7D's load method
void StartLevelExit(LevelExit* self);                  // class 0x7D's start method

#endif
