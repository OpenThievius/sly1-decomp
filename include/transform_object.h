// SPDX-License-Identifier: CC0-1.0
// Class 0x73 (descriptor D_002178C0, 0x80 bytes), an object with a place of its own, and the
// classes under it that form groups: 0x77 (a member, 0x90), 0x78 (a group of up to eight
// members, 0xC0), 0x79 (a member with a shared record, 0xA0) and 0x7A (0xD0). Written for this
// project from what retail's code does (config/us/classes.tsv).
//
// Each class's fields follow its parent's and end at the size its descriptor gives; the
// pads keep every field at its retail offset. Fields are named for what the code does with
// them; step 6 of the roadmap may rename them.
#ifndef TRANSFORM_OBJECT_H
#define TRANSFORM_OBJECT_H

#include "base_object.h"
#include "placed_object.h"
#include "path_curve.h"
#include "shapes.h"
struct MemberGroup;


// 0x73: position and orientation; func_001F39F8 sets the orientation to identity
// (D_002483D0), func_001F3A90/func_001F3AF0 move both into and out of the parent's frame.
struct TransformObject : BaseObject {
    u8 pad34[0x40 - 0x34];
    Vec4 pos;               // 0x40
    Mat3 rot;               // 0x50
};

// 0x7B (0x90 bytes): a placed transform with a mesh of points and links read from the level
// stream (func_00141108, ReadMeshTables).
struct MeshObject : TransformObject {
    s32 pointCount;         // 0x80
    void* points;           // 0x84
    s32 linkCount;          // 0x88
    void* links;            // 0x8C
};

// 0x74 (0x100 bytes): a set of objects of its own. Loading (slot 10, func_001F3D80) makes each
// object from the stream and has it load itself, then reads a list of ids; copying (slot 9,
// func_001F3EE0) copies the objects; starting (slot 16, func_001F3F80) gives each its parent
// and starts it.
struct TransformSet : TransformObject {
    Vec4 arrivalVelocity;  // 0x80: the velocity the arriving object is given
    u8 pad90[0x98 - 0x90];
    s32 hasHeading;         // 0x98: set when the arrival turns the camera
    f32 headingOffset;      // 0x9C: added to the arrival's heading
    s32 count;              // 0xA0
    BaseObject** objects;   // 0xA4
    s32 idCount;            // 0xA8
    s32* ids;               // 0xAC
    u8 padB0[0xB4 - 0xB0];
    s32 keyedCount;         // 0xB4: the entries in keyed
    u8 keyed[0x100 - 0xB8]; // 0xB8: four keyed entries (ZoneTargetEntry)
};

struct MemberGroup;

// 0x77: a member of a group (class 0x78, func_001587C8 and func_00159478 fill it).
struct MemberObject : TransformObject {
    MemberGroup* group;             // 0x80
    u8 pad84[0x90 - 0x84];
};

// 0x78: a group of up to eight members; copying it copies them (func_00158980), messages
// go to every member (func_00158A80).
struct MemberGroup : MemberObject {
    s32 count;              // 0x90
    MemberObject* members[8];        // 0x94
    u8 padB4[0xC0 - 0xB4];
};

// The list of ids a spawn record holds at 0x130, read from the stream with a capacity (func_00154EE0).
struct CappedWordList {
    u8 pad0[0x4C];
    s32 cap;  // 0x4C
    U32P* items;  // 0x50
    s32 source;  // 0x54
};

// The 0x200-byte record a 0x79 shares with its copies (func_00158C28 counts them;
// func_00158DD8 makes the object's own before a change).
struct TransformRecord {
    s32 uses;               // 0x00
    u8 pad04[0x10 - 0x04];
    s32 kind;               // 0x10: 3, 4 seen
    u8 pad14[0x20 - 0x14];
    union {
        PathCurve* curve20;     // 0x20: the key-frame curve found by index (func_00158B30)
        s32 value20;        // 0x20: a value taken from another object (func_00158C60)
    };
    u8 pad24[0x7C - 0x24];
    void* target;           // 0x7C
    u8 pad80[0x120 - 0x80];
    void* link120;          // 0x120
    u8 pad124[0x130 - 0x124];
    union {
        struct {
            u8 pad130[0x188 - 0x130];
            s32 link188;            // 0x188
        };
        CappedWordList words130;    // 0x130
    };
    u8 pad18C[0x1D8 - 0x18C];
    void* found[3];         // 0x1D8: objects named by a 0x7A's ids
    u8 pad1E4[0x200 - 0x1E4];
};

// 0x79: a member with a shared record and two object ids (-1 for none).
struct RecordMember : MemberObject {
    TransformRecord* rec;             // 0x90
    s32 id94;               // 0x94
    s32 id98;               // 0x98
    u8 pad9C[0xA0 - 0x9C];
};

// 0x7A: three more ids, a delay for messages, and two objects it holds.
struct HoldingMember : RecordMember {
    s32 soundParams;        // 0xA0: the sound record, made on first use
    f32 countMin;           // 0xA4: the range the particle count of a spawn message is drawn from
    f32 countMax;           // 0xA8
    s32 idAC;               // 0xAC
    s32 idB0;               // 0xB0
    s32 idB4;               // 0xB4
    f32 delay;              // 0xB8
    s32 chained;            // 0xBC: set, a spawn message chains the two objects it holds to the effects
    BaseObject* heldC0;            // 0xC0
    BaseObject* heldC4;            // 0xC4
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

// Class 0x76 (0xC0 bytes), a hook: an aim spot that answers only to the cane's reach
// (ATTACK_KIND_HOOK), with the sounds of catching it and letting go and how far above the player
// it is taken as a target (InitHookSpot).
struct HookSpot : AimSpot {
    s32 swingFacing;        // 0xA0: the way the player faces as he catches it: 0 chosen by the stick, 1 forward, 2 reversed (SetPlayerState)
    u8 padA4[0xA8 - 0xA4];
    s32 grabSound;          // 0xA8: 8, played as the player catches it (SetPlayerState)
    s32 releaseSound;       // 0xAC: 9, played as the player lets go (SetPlayerCaneMode)
    f32 linkOffset;         // 0xB0: how far the link's end stands off the hook: it shortens the swing's
                            // length (PlacePlayerOnLinkedObject) and moves the pose's end out along the link (ComputePlayerLinkPose) [inference]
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

extern AimSpotList g_aimSpotList;      // class75_list.cpp

// Each class ends at its descriptor's size.
typedef char check_TransformObject[sizeof(TransformObject) == 0x80 ? 1 : -1];
typedef char check_TransformSet[sizeof(TransformSet) == 0x100 ? 1 : -1];
typedef char check_MemberObject[sizeof(MemberObject) == 0x90 ? 1 : -1];
typedef char check_MemberGroup[sizeof(MemberGroup) == 0xC0 ? 1 : -1];
typedef char check_RecordMember[sizeof(RecordMember) == 0xA0 ? 1 : -1];
typedef char check_HoldingMember[sizeof(HoldingMember) == 0xD0 ? 1 : -1];
typedef char check_AimSpot[sizeof(AimSpot) == 0xA0 ? 1 : -1];
typedef char check_HookSpot[sizeof(HookSpot) == 0xC0 ? 1 : -1];
typedef char check_AimSpotList[sizeof(AimSpotList) == 0x10 ? 1 : -1];
typedef char check_Rec79[sizeof(TransformRecord) == 0x200 ? 1 : -1];

// The methods (config/us/classes.tsv); a slot's function takes its class's object.
void InitTransformObject(TransformObject* self);                       // 0x73 slot 0
void ReadTransformObject(TransformObject* self, void* stream);         // 0x73 slot 10
void ReparentObjectKeepingTransform(TransformObject* self, BaseObject* other);          // 0x73 slot 21
void TransformObjectIntoFrame(TransformObject* self, BaseObject* other);          // 0x73 slot 22
void StartMemberObject(MemberObject* self);                       // 0x77 slot 16
void SendMemberObjectMessage();                                // 0x77 slot 27 (empty)
void CopyGroupMembers(MemberGroup* self, MemberGroup* src);                       // 0x78 slot 9
void LoadGroupMembers(MemberGroup* self, void* src);         // 0x78 slot 10
void ResolveGroupMembers(MemberGroup* self);                       // 0x78 slot 15
void BroadcastMessageToMembers(MemberGroup* self, void* message);        // 0x78 slot 27
void InitRecordMember(RecordMember* self);                       // 0x79 slot 0
void CopyRecordMember(RecordMember* self, RecordMember* src);                       // 0x79 slot 9
void LoadRecordMember(RecordMember* self, void* stream);         // 0x79 slot 10
void ResolveRecordMemberTargets(RecordMember* self);                       // 0x79 slot 15
void SendRecordMemberMessage(void);                            // 0x79 slot 27 (empty)
void InitHoldingMember(HoldingMember* self);                       // 0x7A slot 0
void ReleaseHeldObject(HoldingMember* self, s32 kind, BaseObject* other); // 0x7A slot 13
void ResolveHoldingMemberTargets(HoldingMember* self);                       // 0x7A slot 15
void SendMessageAfterDelay(HoldingMember* self, void* message);        // 0x7A slot 27
TransformRecord* GetOwnedSpawnRecord(RecordMember* self, s32 own);            // the record, made the object's own first

#endif
