// SPDX-License-Identifier: CC0-1.0
// Objects that are a place in the world and nothing more (CLASS_TRANSFORM_OBJECT), and the classes under it.
#ifndef TRANSFORM_OBJECT_H
#define TRANSFORM_OBJECT_H

#include "base_object.h"
#include "placed_object.h"
#include "shapes.h"
#include "walker_target_entry.h"
struct Animation;
struct MemberGroup;
struct FaceTreePlane;  // collider.h
struct SlotMessage;    // object_message.h

// A position and a rotation, in the parent's frame.
struct TransformObject : BaseObject {
    Vec4 pos;
    Mat3 rot;
};

// A volume: what is inside it is told by its face tree (TestPointAgainstObjectShape).
struct MeshObject : TransformObject {
    s32 facePlaneCount;
    FaceTreePlane* facePlanes;
    s32 faceTreeNodeCount;
    FaceTreeNode* faceTree;
};

// A place the rats run to and hide in (ChooseRatHole).
struct RatHole : MeshObject {
    ListLink holeLink;      // in World::ratHoles
    u8 reserved[8];
};

#define ARRIVAL_POINT_WALKER_TARGET_CAPACITY 4

// A place the player arrives at, in a level that has been loaded or by a script (FindArrivalPoint,
// PlaceAtArrivalPoint), and what happens then.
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
    WalkerTargetEntry walkerTargets[ARRIVAL_POINT_WALKER_TARGET_CAPACITY]; // the states it sends state walkers to
};

struct MemberGroup;

// 0x77: a member of a group (CLASS_GROUP_MEMBERS, LoadGroupMembers and FindOrBuildMemberGroup fill
// it).
struct MemberObject : TransformObject {
    MemberGroup* group;
    u8 reserved[12];
};

// The most members a member group holds (MemberGroup::members).
#define MEMBER_GROUP_CAPACITY 8

// 0x78: a group of up to eight members; copying it copies them (CopyGroupMembers), messages
// go to every member (BroadcastMessageToMembers).
struct MemberGroup : MemberObject {
    s32 count;
    MemberObject* members[MEMBER_GROUP_CAPACITY];
    u8 reserved[12];
};

struct EffectSpawnerRecord;   // effect_spawner.h

// 0x79: a member with a shared spawn record and two object ids (-1 for none).
struct RecordMember : MemberObject {
    EffectSpawnerRecord* rec;   // shared with its copies (CopyRecordMember counts them; GetOwnedSpawnRecord makes it its own before a change)
    s32 targetId;
    s32 memberTargetId;
    u8 reserved[4];
};

// 0x7A: three more ids, a delay for messages, and two objects it holds.
struct HoldingMember : RecordMember {
    SoundRecord* soundParams; // the sound record, made on first use
    f32 countMin;           // the range the particle count of a spawn message is drawn from
    f32 countMax;
    s32 firstFoundId;       // -1 at set-up; the post-load method puts the object of this id in its spawn record's found[0]
    s32 secondFoundId;      // the same for found[1]
    s32 thirdFoundId;       // the same for found[2], when that object is a collider
    f32 delay;
    s32 chained;            // set, a spawn message chains the two objects it holds to the effects
    BaseObject* effectOwner;
    BaseObject* particleOwner;
    u8 reserved[8];
};

struct AimSpot;
struct AimSpotLink {
    AimSpot* next;
    AimSpot* prev;
};

// A place that Sly's attacks hit and his aim snaps to (FindNearestAimSpotAhead, ApplyPlayerAttackHits), on its own
// or made for a placed object (FindOrCreateAimSpot).
struct AimSpot : TransformObject {
    AimSpotLink link;       // in g_aimSpotList; a copy keeps its own
    s32 attackMask;         // the AttackKinds it answers to
    f32 radius;
    s32 enabled;
    u8 reserved[12];
};

// The way Sly faces when he catches a hook.
enum SwingFacing {
    SWING_FACING_BY_STICK = 0,  // the hook's way or the opposite, whichever is nearer the stick
    SWING_FACING_FORWARD = 1,
    SWING_FACING_REVERSED = 2,
};

// A hook Sly can swing from by his cane.
struct HookSpot : AimSpot {
    s32 swingFacing;        // SwingFacing
    f32 unusedProperty;     // a level and script property no code reads
    s32 grabSound;
    s32 releaseSound;
    f32 linkOffset;         // how far from the hook the cane holds on, which shortens the swing by as much
    f32 maxHeightAbove;     // how far above him it can be for him to reach it
    s32 isUnsafePlace;      // never one of the player's safe places (RecordPlayerSafePlace)
    u8 reserved[4];
};

// The aim spots in the level (g_aimSpotList).
struct AimSpotList {
    ObjectList list;
    u8 reserved[4];
};

typedef char check_TransformObject[sizeof(TransformObject) == 0x80 ? 1 : -1];
typedef char check_RatHole[sizeof(RatHole) == 0xA0 ? 1 : -1];
typedef char check_ArrivalPoint[sizeof(ArrivalPoint) == 0x100 ? 1 : -1];
typedef char check_MemberObject[sizeof(MemberObject) == 0x90 ? 1 : -1];
typedef char check_MemberGroup[sizeof(MemberGroup) == 0xC0 ? 1 : -1];
typedef char check_RecordMember[sizeof(RecordMember) == 0xA0 ? 1 : -1];
typedef char check_HoldingMember[sizeof(HoldingMember) == 0xD0 ? 1 : -1];
typedef char check_AimSpot[sizeof(AimSpot) == 0xA0 ? 1 : -1];
typedef char check_HookSpot[sizeof(HookSpot) == 0xC0 ? 1 : -1];
typedef char check_AimSpotList[sizeof(AimSpotList) == 0x10 ? 1 : -1];

#endif
