// SPDX-License-Identifier: CC0-1.0
// Class 0x7D (descriptor g_levelExitClass, 0x330 bytes), a level exit: a placed zone that, once the
// player enters it, shows its destination, plays its animations and fades out of the level
// (LevelExitState, UpdateLevelExit, StartLevelExitFinish, BeginLevelExit). It holds the objects it
// creates from the level stream (LoadLevelExit loads them; StartLevelExit starts each one).
// Written for this project from what the game's code does.
//
// Its fields follow class 0x02's and end at the size its descriptor gives; the pads keep every
// field at its offset.
#ifndef LEVEL_EXIT_H
#define LEVEL_EXIT_H

#include "placed_object.h"
struct BufferedStream;
struct FaceTreePlane;  // collider.h
struct IdentityKey;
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

// LevelExit::flagSource: whose treasure key decides between the exit's two destinations
// (StartLevelExitFade).
enum LevelExitKeySource {
    LEVEL_EXIT_KEY_OF_DESTINATION = 0,    // the key of the level it leads to
    LEVEL_EXIT_KEY_OF_CURRENT_LEVEL = 1,  // the key of the level being left
};

// 0x7D: its own fields are read in two places only, the child table and what LoadLevelExit
// reads from the stream.
struct LevelExit : PlacedObject {
    s32 selected;           // FindActiveLevelExit returns the first exit with it set
    s32 requiresKey;        // a bool property (class default 0, LoadLevelExit's property records); set: at start the exit's whole tree is taken out of its parent
                            // while the level's key (LEVEL_FLAG_KEY) is not found, and reaching it ends
                            // a best-time run (StartLevelExit, StartLevelExitFinish) [inference]
    s32 exitsLevel;
    s32 nearCheck;          // tested before the player counts as near (UpdateLevelExit)
    s32 finishesTimedRun;
    s32 state;              // LevelExitState, cleared by the load
    f32 stateStartTime;
    s32 meshPointCount;     // the mesh tables ReadMeshTables reads: the points' count,
    FaceTreePlane* meshPoints; // the planes (ReadMeshTables), which no code reads but through the links,
    s32 meshLinkCount;      // and the links' count
    FaceTreeNode* faceTree; // and the links (the face tree UpdateLevelExit tests the player against)
    IdentityKey* levelEntry; // the key of the level it leads to (GetLevelIdByKey; read by ReadOptionalKeyRecord)
    s32 defaultFadeValue;
    s32 flagSource;         // LevelExitKeySource: whose key picks the flagged entry
    IdentityKey* flaggedLevelEntry; // the level it leads to once the level's treasure key is found (ReadOptionalKeyRecord)
    s32 flaggedFadeValue;
    s32 count;              // how many children
    BaseObject** items;     // the children, each created by CreateTypedRecord
    s32 exitFadeStyle;      // the ScreenFadeStyle of the fade out of the level
    f32 fadeTime;
    f32 nearWaitTime;       // the time the player must have been in range of f2E8 (UpdateLevelExit)
    f32 fadeDelay;
};

typedef char check_LevelExit[sizeof(LevelExit) == 0x330 ? 1 : -1];

#endif
