// SPDX-License-Identifier: CC0-1.0
// Class 0x73 (descriptor g_transformObjectClass, 0x80 bytes), an object with a place of its own, and the
// classes under it that form groups: 0x77 (a member, 0x90), 0x78 (a group of up to eight
// members, 0xC0), 0x79 (a member with a shared record, 0xA0) and 0x7A (0xD0). Written for this
// project from what the game's code does.
//
// Each class's fields follow its parent's and end at the size its descriptor gives; the
// pads keep every field at its offset. Fields are named for what the code does with
// them; step 6 of the roadmap may rename them.
#ifndef TRANSFORM_OBJECT_H
#define TRANSFORM_OBJECT_H

#include "base_object.h"
#include "placed_object.h"
#include "path_curve.h"
#include "shapes.h"
#include "walker_target_entry.h"
struct MemberGroup;
struct FaceTreePlane;  // collider.h
struct SlotMessage;    // object_message.h

// 0x73: position and orientation; InitTransformObject sets the orientation to identity
// (g_identityMatrix), ReparentObjectKeepingTransform/TransformObjectIntoFrame move both into and out of the parent's frame.
struct TransformObject : BaseObject {
    u8 pad34[0x40 - 0x34];
    Vec4 pos;               // 0x40
    Mat3 rot;               // 0x50
};

// 0x7B (0x90 bytes): a placed transform with a mesh of points and links read from the level
// stream (ReadObjectTransformAndTables, ReadMeshTables).
struct MeshObject : TransformObject {
    s32 pointCount;         // 0x80
    FaceTreePlane* points;  // 0x84: the planes (ReadMeshTables), which no code reads but through the links
    s32 linkCount;          // 0x88
    FaceTreeNode* links;    // 0x8C: the face tree, read at the same offset as PlacedObject::faceTree (TestPointAgainstObjectShape)
};

// 0x7C (0xA0 bytes): a rat hole, the place a rat (class 0x41) runs to and hides inside [inference:
// a hiding place of the rats; the game names none]: its position in its parent's frame (ChooseRatHole
// reads both) and its mesh, which TestPointAgainstObjectShape tests the rat against. It registers
// itself in World::ratHoles (its register and unregister methods, RegisterRatHole).
struct RatHole : MeshObject {
    u8 pad90[0xA0 - 0x90];
};

// 0x74 (0x100 bytes): a set of objects of its own. Loading (LoadArrivalPoint) makes each
// object from the stream and has it load itself, then reads a list of ids; copying
// (CopyArrivalPoint) copies the objects; starting (StartArrivalPoint) gives each its parent
// and starts it.
struct TransformSet : TransformObject {
    Vec4 arrivalVelocity;  // 0x80: the velocity the arriving object is given
    s32 isFallback;         // 0x90: nonzero: FindArrivalPoint takes it when no point has the id asked for [inference]
    s32 isMapArrival;       // 0x94: nonzero: FindArrivalPoint takes it during a fade from the map [inference]
    s32 hasHeading;         // 0x98: set when the arrival turns the camera
    f32 headingOffset;      // 0x9C: added to the arrival's heading
    s32 count;              // 0xA0
    BaseObject** objects;   // 0xA4
    s32 idCount;            // 0xA8
    s32* ids;               // 0xAC
    s32 arrivalId;          // 0xB0: the id FindArrivalPoint matches (a fade's arrival key)
    s32 keyedCount;         // 0xB4: the entries in keyed
    WalkerTargetEntry keyed[4]; // 0xB8: the keyed walker targets
    u8 padF8[0x100 - 0xF8];
};

struct MemberGroup;

// 0x77: a member of a group (class 0x78, LoadGroupMembers and FindOrBuildMemberGroup fill it).
struct MemberObject : TransformObject {
    MemberGroup* group;             // 0x80
    u8 pad84[0x90 - 0x84];
};

// 0x78: a group of up to eight members; copying it copies them (CopyGroupMembers), messages
// go to every member (BroadcastMessageToMembers).
struct MemberGroup : MemberObject {
    s32 count;              // 0x90
    MemberObject* members[8]; // 0x94
    u8 padB4[0xC0 - 0xB4];
};

// A spawn record's particle colors as ReadSpawnRecordColors fills them (LoadEffectSpawner,
// LoadRecordMember), a view laid over the record at 0x130 (EffectSpawnerRecord's union): its three
// words are the record's colorCount, colors and pairedColors (0x17C, 0x180, 0x184), which
// ApplySpawnRecordLook reads through LookSourceTail into the particle system (EmitParticleChunk
// then picks from the system's copy).
struct SpawnRecordColors {
    u8 pad0[0x4C];
    s32 colorCount;         // 0x4C: the stream's count of colors, at most 32 kept
    U32P* colors;           // 0x50: colorCount four-byte colors from the stream
    s32 pairedColors;       // 0x54: the stream byte before the colors; set, the colors go in pairs
};

struct EffectSpawnerRecord;   // effect_spawner.h

// 0x79: a member with a shared spawn record and two object ids (-1 for none).
struct RecordMember : MemberObject {
    EffectSpawnerRecord* rec;   // 0x90: shared with its copies (CopyRecordMember counts them; GetOwnedSpawnRecord makes it its own before a change)
    s32 targetId;               // 0x94
    s32 memberTargetId;         // 0x98
    u8 pad9C[0xA0 - 0x9C];
};

// 0x7A: three more ids, a delay for messages, and two objects it holds.
struct HoldingMember : RecordMember {
    s32 soundParams;        // 0xA0: the sound record, made on first use
    f32 countMin;           // 0xA4: the range the particle count of a spawn message is drawn from
    f32 countMax;           // 0xA8
    s32 firstFoundId;       // 0xAC: -1 at set-up; the post-load method puts the object of this id in its spawn record's found[0]
    s32 secondFoundId;      // 0xB0: the same for found[1]
    s32 thirdFoundId;       // 0xB4: the same for found[2], when that object is a collider
    f32 delay;              // 0xB8
    s32 chained;            // 0xBC: set, a spawn message chains the two objects it holds to the effects
    BaseObject* effectOwner; // 0xC0
    BaseObject* particleOwner; // 0xC4
    u8 padC8[0xD0 - 0xC8];
};

// The list link at 0x80 of an aim spot (g_aimSpotList links through it), an unaligned doubleword
// that a copy keeps.
struct __attribute__((packed)) AimSpotLink {
    s64 v;
};

// Class 0x75 (0xA0 bytes), an aim spot: a point with a radius that the player's attacks hit and
// aim at (FindNearestAimSpotAhead, ApplyPlayerAttackHits) and the reticles snap to, on
// g_aimSpotList. A placed object finds or makes its own, of id 0x22A (FindOrCreateAimSpot).
// Class 0x76 under it is the hook (InitHookSpot).
struct AimSpot : TransformObject {
    AimSpotLink link;       // 0x80
    s32 attackMask;         // 0x88: the AttackKinds it answers to (all but the hook and the landing at set-up)
    f32 radius;             // 0x8C: 25.0 at set-up
    s32 enabled;            // 0x90
    u8 pad94[0xA0 - 0x94];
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
    s32 swingFacing;        // 0xA0: a SwingFacing
    u8 padA4[0xA8 - 0xA4];
    s32 grabSound;          // 0xA8: 8, played as the player catches it (SetPlayerState)
    s32 releaseSound;       // 0xAC: 9, played as the player lets go (SetPlayerCaneMode)
    f32 linkOffset;         // 0xB0: how far the link's end stands off the hook: it shortens the swing's
                            // length (SwingPlayerOnHook) and moves the pose's end out along the link (ComputeHookArmPose) [inference]
    f32 maxHeightAbove;     // 0xB4: no limit at set-up (ChoosePlayerTargetByCost)
    s32 skipsTargetMemo;    // 0xB8: nonzero keeps the player's memo of places from recording it (RecordPlayerTargetMemo)
    u8 padBC[0xC0 - 0xBC];
};

// The list every registered aim spot is on (InitAimSpotList links it through 0x80, RegisterAimSpot
// appends, UnregisterAimSpot removes): a list head, then the rest of its 16-byte label.
struct AimSpotList {
    ObjectList list;        // 0x00
    u8 pad0C[0x10 - 0x0C];
};

extern AimSpotList g_aimSpotList;      // aim_spot.cpp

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

// The methods; a slot's function takes its class's object.
void InitTransformObject(TransformObject* self);                       // 0x73's init
void ReadTransformObject(TransformObject* self, void* stream);         // 0x73's load
void ReparentObjectKeepingTransform(TransformObject* self, BaseObject* other); // 0x73's reparent
void TransformObjectIntoFrame(TransformObject* self, BaseObject* other); // 0x73's reframe
void StartMemberObject(MemberObject* self);                            // 0x77's start
void SendMemberObjectMessage();                                        // 0x77's message receiver (empty)
void CopyGroupMembers(MemberGroup* self, MemberGroup* src);            // 0x78's copy
void LoadGroupMembers(MemberGroup* self, void* src);                   // 0x78's load
void ResolveGroupMembers(MemberGroup* self);                           // 0x78's post-load
void BroadcastMessageToMembers(MemberGroup* self, void* message);      // 0x78's message receiver
void InitRecordMember(RecordMember* self);                             // 0x79's init
void CopyRecordMember(RecordMember* self, RecordMember* src);          // 0x79's copy
void LoadRecordMember(RecordMember* self, void* stream);               // 0x79's load
void ResolveRecordMemberTargets(RecordMember* self);                   // 0x79's post-load
void SendRecordMemberMessage(void);                                    // 0x79's message receiver (empty)
void InitHoldingMember(HoldingMember* self);                           // 0x7A's init
void ReleaseHeldObject(HoldingMember* self, s32 kind, BaseObject* other); // 0x7A's notification handler
void ResolveHoldingMemberTargets(HoldingMember* self);                 // 0x7A's post-load
void SendMessageAfterDelay(HoldingMember* self, SlotMessage* message); // 0x7A's message receiver
EffectSpawnerRecord* GetOwnedSpawnRecord(RecordMember* self, s32 own); // the record, made the object's own first

#endif
