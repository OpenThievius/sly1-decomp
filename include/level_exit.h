// SPDX-License-Identifier: CC0-1.0
// A level exit (CLASS_LEVEL_EXIT): a zone that takes Sly to another level when he enters it. It shows the
// destination's name as he comes near, and plays its animations before the screen fades out.
#ifndef LEVEL_EXIT_H
#define LEVEL_EXIT_H

#include "placed_object.h"
struct Animation;
struct BufferedStream;
struct FaceTreeNode;    // collider.h
struct FaceTreePlane;   // collider.h
struct DiscFileKey;

// The room for all the arrival points, or all the exits, of a level.
#define LEVEL_PLACE_CAPACITY 64

// Where the player stands with the exit. One he arrives through must not take him back at once, so he has to
// leave it first.
enum LevelExitState {
    LEVEL_EXIT_STATE_STARTED_INSIDE = 0,  // he may be inside: wait until he is out
    LEVEL_EXIT_STATE_STEPPED_OUT = 1,     // he has been out for less than armDelay
    LEVEL_EXIT_STATE_FINISHED = 2,        // a Master Thief Sprint ended here
    LEVEL_EXIT_STATE_ARMED = 3,           // it takes him when he enters
    LEVEL_EXIT_STATE_ANNOUNCING = 4,      // the same, with the destination's name shown
    LEVEL_EXIT_STATE_LEAVING = 5          // the animations play, then the screen fades
};

// Which level's treasure key has to be found for the exit to lead to its second destination.
enum LevelExitKeySource {
    LEVEL_EXIT_KEY_NONE = -1,             // none: the exit has the one destination
    LEVEL_EXIT_KEY_OF_DESTINATION = 0,    // that of the level it leads to
    LEVEL_EXIT_KEY_OF_CURRENT_LEVEL = 1   // that of the level it is in
};

struct LevelExit : PlacedObject {
    s32 isDefaultExit;      // the one the level is left by when no exit is named (BeginLevelExit)
    s32 requiresKey;        // it is not there until the level's treasure key is found
    s32 usesDefaultExit;    // it leaves the level as the pause menu does, not to a destination of its own
    s32 announcesDestination;
    s32 finishesSprint;     // a Master Thief Sprint ends here
    s32 state;              // LevelExitState
    f32 stateStartTime;
    s32 facePlaneCount;     // the zone (ReadVolumeTree)
    FaceTreePlane* facePlanes;
    s32 faceTreeNodeCount;
    FaceTreeNode* faceTree;
    DiscFileKey* destinationKey; // the destination, and the arrival point there
    s32 arrivalPointId;
    s32 keySource;          // LevelExitKeySource
    DiscFileKey* keyFoundDestinationKey; // the destination once the treasure key is found
    s32 keyFoundArrivalPointId;
    s32 animationCount;
    Animation** animations;
    s32 exitFadeStyle;      // ScreenFadeStyle
    f32 fadeTime;           // the time the fade starts at, 0 once it has or when an animation starts it
    f32 armDelay;           // the seconds he has to be out of the zone before it takes him
    f32 fadeDelay;          // the seconds from entering to the fade, 0 for the length of the first animation
};

typedef char check_LevelExit[sizeof(LevelExit) == 0x330 ? 1 : -1];

#endif
