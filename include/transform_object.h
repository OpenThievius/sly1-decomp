// SPDX-License-Identifier: CC0-1.0
// Objects that are a place in the world and nothing more (CLASS_TRANSFORM_OBJECT), and the classes under it.
#ifndef TRANSFORM_OBJECT_H
#define TRANSFORM_OBJECT_H

#include "base_object.h"
#include "placed_object.h"
#include "shapes.h"
#include "walker_target_entry.h"
struct Animation;
struct TriggeredEffectGroup;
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

struct TriggeredEffectGroup;

// What is spawned when something happens: other objects trigger it with a spawn message (receiveMessage,
// SpawnMessageFlag). This class spawns nothing itself.
struct TriggeredEffect : TransformObject {
    TriggeredEffectGroup* group;    // the group it is in, whose frame its place is in, or null
    u8 reserved[12];
};

#define TRIGGERED_EFFECT_GROUP_CAPACITY 8

// Several triggered effects as one: a message goes to each.
struct TriggeredEffectGroup : TriggeredEffect {
    s32 count;
    TriggeredEffect* members[TRIGGERED_EFFECT_GROUP_CAPACITY];
    u8 reserved[12];
};

struct EffectSystem;    // effect_owner.h
struct ParticleSystem;  // particle_system.h
struct SpawnSettings;   // effect_spawner.h

// Spawn settings at a place in the world: where the curved particles of another spawner end
// (SpawnParticleParams::endSource), and the base of a burst.
struct EffectSource : TriggeredEffect {
    SpawnSettings* settings;
    s32 targetId;           // the object the points are placed in, -1 for the source's own parent
    s32 pathCurveId;        // a path curve object whose curve the shape takes, in its parent's frame
    u8 reserved[4];
};

// A triggered effect that spawns a burst of effects or particles and plays a sound (SpawnEffectBurst).
struct EffectBurst : EffectSource {
    SoundRecord* soundParams; // made on first use, null for no sound
    f32 countMin;           // how many are spawned, unless the message says
    f32 countMax;
    s32 shownObjectId;      // SpawnEffectParams::shownObject
    s32 hitMarkId;          // SpawnEffectParams::hitMarkObject
    s32 colliderId;         // SpawnEffectParams::collider
    f32 delay;              // from the message to the burst, in seconds
    s32 keepsSystems;       // set, its bursts share the two systems below until they end
    EffectSystem* effectSystem;
    ParticleSystem* particleSystem;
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
typedef char check_TriggeredEffect[sizeof(TriggeredEffect) == 0x90 ? 1 : -1];
typedef char check_TriggeredEffectGroup[sizeof(TriggeredEffectGroup) == 0xC0 ? 1 : -1];
typedef char check_EffectSource[sizeof(EffectSource) == 0xA0 ? 1 : -1];
typedef char check_EffectBurst[sizeof(EffectBurst) == 0xD0 ? 1 : -1];
typedef char check_AimSpot[sizeof(AimSpot) == 0xA0 ? 1 : -1];
typedef char check_HookSpot[sizeof(HookSpot) == 0xC0 ? 1 : -1];
typedef char check_AimSpotList[sizeof(AimSpotList) == 0x10 ? 1 : -1];

#endif
