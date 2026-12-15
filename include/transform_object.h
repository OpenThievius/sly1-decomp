// SPDX-License-Identifier: CC0-1.0
// Class 0x73 (descriptor g_transformObjectClass, 0x80 bytes), an object with a place of its own, and the
// classes under it that form groups: 0x77 (a member, 0x90), 0x78 (a group of up to eight
// members, 0xC0), 0x79 (a member with a shared record, 0xA0) and 0x7A (0xD0). Written for this
// project from what the game's code does.
//
// Each class's fields follow its parent's and end at the size its descriptor gives; the
// pads keep every field at its offset.
#ifndef TRANSFORM_OBJECT_H
#define TRANSFORM_OBJECT_H

#include "base_object.h"
#include "placed_object.h"
#include "shapes.h"
#include "walker_target_entry.h"
struct MemberGroup;
struct FaceTreePlane;  // collider.h
struct SlotMessage;    // object_message.h

// 0x73: position and orientation; InitTransformObject sets the orientation to identity
// (g_identityMatrix), ReparentObjectKeepingTransform/TransformObjectIntoFrame move both into and out of the parent's frame.
struct TransformObject : BaseObject {
    Vec4 pos;
    Mat3 rot;
};

// 0x7B (0x90 bytes): a placed transform with a mesh of points and links read from the level
// stream (ReadObjectTransformAndTables, ReadMeshTables).
struct MeshObject : TransformObject {
    s32 pointCount;
    FaceTreePlane* points;  // the planes (ReadMeshTables), which no code reads but through the links
    s32 linkCount;
    FaceTreeNode* links;    // the face tree, read at the same offset as PlacedObject::faceTree (TestPointAgainstObjectShape)
};

// 0x7C (0xA0 bytes): a rat hole, the place a rat (class 0x41) runs to and hides inside [inference:
// a hiding place of the rats; the game names none]: its position in its parent's frame (ChooseRatHole
// reads both) and its mesh, which TestPointAgainstObjectShape tests the rat against. It registers
// itself in World::ratHoles (its register and unregister methods, RegisterRatHole).
struct RatHole : MeshObject {
    u8 reserved[0x10];
};

// 0x74 (0x100 bytes): a set of objects of its own. Loading (LoadArrivalPoint) makes each
// object from the stream and has it load itself, then reads a list of ids; copying
// (CopyArrivalPoint) copies the objects; starting (StartArrivalPoint) gives each its parent
// and starts it.
struct TransformSet : TransformObject {
    Vec4 arrivalVelocity;  // the velocity the arriving object is given
    s32 isFallback;         // nonzero: FindArrivalPoint takes it when no point has the id asked for [inference]
    s32 isMapArrival;       // nonzero: FindArrivalPoint takes it during a fade from the map [inference]
    s32 hasHeading;         // set when the arrival turns the camera
    f32 headingOffset;      // added to the arrival's heading
    s32 count;
    BaseObject** objects;
    s32 idCount;
    s32* ids;
    s32 arrivalId;          // the id FindArrivalPoint matches (a fade's arrival key)
    s32 keyedCount;         // the entries in keyed
    WalkerTargetEntry keyed[4]; // the keyed walker targets
    u8 reserved[8];
};

struct MemberGroup;

// 0x77: a member of a group (class 0x78, LoadGroupMembers and FindOrBuildMemberGroup fill it).
struct MemberObject : TransformObject {
    MemberGroup* group;
    u8 reserved[0xC];
};

// 0x78: a group of up to eight members; copying it copies them (CopyGroupMembers), messages
// go to every member (BroadcastMessageToMembers).
struct MemberGroup : MemberObject {
    s32 count;
    MemberObject* members[8];
    u8 reserved[0xC];
};

// A spawn record's particle colors as ReadSpawnRecordColors fills them (LoadEffectSpawner,
// LoadRecordMember), a view laid over the record at 0x130 (EffectSpawnerRecord's union): its three
// words are the record's colorCount, colors and pairedColors (0x17C, 0x180, 0x184), which
// ApplySpawnRecordLook reads through LookSourceTail into the particle system (EmitParticleChunk
// then picks from the system's copy).
struct SpawnRecordColors {
    u8 recordFields[0x4C];  // the spawn record's fields before its colors
    s32 colorCount;         // the stream's count of colors, at most 32 kept
    Rgba* colors;           // colorCount four-byte colors from the stream
    s32 pairedColors;       // the stream byte before the colors; set, the colors go in pairs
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
    s32 soundParams;        // the sound record, made on first use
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

// The list link at 0x80 of an aim spot (g_aimSpotList links through it), an unaligned doubleword
// that a copy keeps.
struct AimSpot;
struct __attribute__((packed)) AimSpotLink {
    AimSpot* next;
    AimSpot* prev;
};

// Class 0x75 (0xA0 bytes), an aim spot: a point with a radius that the player's attacks hit and
// aim at (FindNearestAimSpotAhead, ApplyPlayerAttackHits) and the reticles snap to, on
// g_aimSpotList. A placed object finds or makes its own, of id 0x22A (FindOrCreateAimSpot).
// Class 0x76 under it is the hook (InitHookSpot).
struct AimSpot : TransformObject {
    AimSpotLink link;
    s32 attackMask;         // the AttackKinds it answers to (all but the hook and the landing at set-up)
    f32 radius;             // 25.0 at set-up
    s32 enabled;
    u8 reserved[0xC];
};

// HookSpot::swingFacing: the way the player faces as he catches the hook (SetPlayerState).
enum SwingFacing {
    SWING_FACING_BY_STICK = 0,  // the hook's way or the opposite, whichever is nearer the stick
    SWING_FACING_FORWARD = 1,
    SWING_FACING_REVERSED = 2,
};

// Class 0x76 (0xC0 bytes), a hook: an aim spot that answers only to the cane's reach
// (ATTACK_KIND_HOOK), with the sounds of catching it and letting go and how far above the player
// it is taken as a target (InitHookSpot).
struct HookSpot : AimSpot {
    s32 swingFacing;        // a SwingFacing
    u8 swingReserved[4];
    s32 grabSound;          // 8, played as the player catches it (SetPlayerState)
    s32 releaseSound;       // 9, played as the player lets go (SetPlayerCaneMode)
    f32 linkOffset;         // how far the link's end stands off the hook: it shortens the swing's
                            // length (SwingPlayerOnHook) and moves the pose's end out along the link (ComputeHookArmPose) [inference]
    f32 maxHeightAbove;     // no limit at set-up (ChoosePlayerTargetByCost)
    s32 skipsTargetMemo;    // nonzero keeps the player's memo of places from recording it (RecordPlayerTargetMemo)
    u8 reserved[4];
};

// The list every registered aim spot is on (InitAimSpotList links it through 0x80, RegisterAimSpot
// appends, UnregisterAimSpot removes): a list head, then the rest of its 16-byte label.
struct AimSpotList {
    ObjectList list;
    u8 reserved[4];
};

// Each class ends at its descriptor's size.
typedef char check_TransformObject[sizeof(TransformObject) == 0x80 ? 1 : -1];
typedef char check_RatHole[sizeof(RatHole) == 0xA0 ? 1 : -1];
typedef char check_TransformSet[sizeof(TransformSet) == 0x100 ? 1 : -1];
typedef char check_MemberObject[sizeof(MemberObject) == 0x90 ? 1 : -1];
typedef char check_MemberGroup[sizeof(MemberGroup) == 0xC0 ? 1 : -1];
typedef char check_RecordMember[sizeof(RecordMember) == 0xA0 ? 1 : -1];
typedef char check_HoldingMember[sizeof(HoldingMember) == 0xD0 ? 1 : -1];
typedef char check_AimSpot[sizeof(AimSpot) == 0xA0 ? 1 : -1];
typedef char check_HookSpot[sizeof(HookSpot) == 0xC0 ? 1 : -1];
typedef char check_AimSpotList[sizeof(AimSpotList) == 0x10 ? 1 : -1];

#endif
