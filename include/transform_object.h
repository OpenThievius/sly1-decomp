// SPDX-License-Identifier: CC0-1.0
// Objects that are a place in the world and nothing more (CLASS_TRANSFORM_OBJECT), and the classes under it.
#ifndef TRANSFORM_OBJECT_H
#define TRANSFORM_OBJECT_H

#include "base_object.h"
#include "placed_object.h"
#include "shapes.h"
#include "walker_target.h"
#include "functions/placed_object.h"

struct Animation;
struct FaceTreeNode;    // collider.h
struct FaceTreePlane;   // collider.h
struct ObjectMessage;     // object_message.h

// A position and a rotation, in the parent's frame.
struct TransformObject : BaseObject {
    Vec4 pos;
    Mat3 rot;
};

// Stores the position of an object in another's frame. ConvertPositionToWorld stores the one in the world.
static inline void GetPositionInFrame(const TransformObject* object, PlacedObject* frame, Vec4* pos)
{
    TransformPointBetweenFrames(object->parent, frame, &object->pos, pos);
}

// A zone (CLASS_ZONE_SHAPE): a volume whose face tree tells what is inside it (IsPointInsideZoneShape).
struct ZoneShape : TransformObject {
    s32 facePlaneCount;
    FaceTreePlane* facePlanes;
    s32 faceTreeNodeCount;
    FaceTreeNode* faceTree;
};

// A place the rats run to and hide in (ChooseRatHole).
struct RatHole : ZoneShape {
    ListLink holeLink;      // in World::ratHoles
    u8 reserved[8];
};

#define ARRIVAL_POINT_WALKER_TARGET_CAPACITY 4

// A place the player arrives at, in a level that has been loaded or by a script (FindArrivalPoint,
// PlacePlayerAtArrivalPoint), and what happens then.
struct ArrivalPoint : TransformObject {
    Vec4 arrivalVelocity;
    s32 isFallback;         // taken when the point asked for is not found
    s32 isMapArrival;       // taken instead when the player comes by the map
    s32 hasHeading;         // the camera is put behind it, turned by headingOffset; without, behind the player
    f32 headingOffset;
    s32 animationCount;     // the animations it plays
    Animation** animations;
    s32 removedObjectCount; // the objects it takes out of the level
    s32* removedObjectIds;
    s32 arrivalId;          // the id an exit names it by, besides its own
    s32 walkerTargetCount;
    WalkerTarget walkerTargets[ARRIVAL_POINT_WALKER_TARGET_CAPACITY]; // the states it sends state walkers to
};

typedef char check_TransformObject[sizeof(TransformObject) == 0x80 ? 1 : -1];
typedef char check_RatHole[sizeof(RatHole) == 0xA0 ? 1 : -1];
typedef char check_ArrivalPoint[sizeof(ArrivalPoint) == 0x100 ? 1 : -1];

#endif
