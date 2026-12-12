// SPDX-License-Identifier: CC0-1.0
// Class 0x47 (descriptor g_targetFollowerClass, 0x5E0 bytes): a collision object that keeps a path of
// records it loads at +0x550, a list of the class 0x2A objects (include/zone_collider.h) at +0x55C, and a
// few tuning values (+0x5B0). It is a pursuer, not part of the camera: it follows the newest
// followable zone the player is in by leaping from anchor to anchor, and from an anchor launches
// its pool's items at targets of the zone's entry table and now and then opens a random stream
// voice line [inference: Carmelita in the chase jobs, who leaps between perches out of reach and
// shoots at windows and rooftops around Sly]. Written for this project from what retail's code does
// (matching/config/us/classes.tsv).
#ifndef TARGET_FOLLOWER_H
#define TARGET_FOLLOWER_H

#include "collider.h"
#include "sound_level.h"
struct BufferedStream;
struct ObjectPool;      // object_pool.h
struct StateEntry;      // state_graph.h

struct FollowableObject;
struct EntryTableObject; // class 0x64 (entry_table_object.h)

// The 0x14-byte entries of the records at +0x550 (LoadTargetFollowerRecords looks for the one whose two
// ends have the ids 0x2EF and 0x2F0 and reads a float at +0x34 of the object its first word
// points to).
struct LeadTimeRef {
    u8 pad00[0x34];
    f32 leadTime;           // 0x34
};

struct FollowerStateEdge {
    LeadTimeRef* ref;       // 0x00
    s32 a;                  // 0x04
    s32 b;                  // 0x08
    u8 pad0C[0x14 - 0x0C];
};

// The follower's view of its StateGraph (state_graph.h): edgeCount and edges at 0x3C and 0x40.
struct FollowerStateGraph {
    u8 pad0[0x38];
    StateEntry* states;     // 0x38: StateGraph::states, the state table GetStateEntryKey reads through the graph
    s32 count;              // 0x3C
    FollowerStateEdge* items; // 0x40
};

// A message (type 0x13) carries a code: 0x2FD, 0x2FE, 0x2FF and 0x300 start the player's steps.
struct FollowerNotification {
    u8 pad00[8];
    s32 code;               // 0x08
};

// The spin limits slot 28 turns the follower toward its heading with (TurnColliderTowardRotation's
// gain): the top spin, the spin it starts from and the time to reach the top one.
struct FollowerTuning {
    f32 maxSpin;            // 0x00: 25.0 at set-up
    f32 startSpin;          // 0x04: 0 at set-up
    f32 spinUpTime;         // 0x08: 0.25 at set-up
};

// TargetFollower::mode.
enum TargetFollowerMode {
    FOLLOWER_MODE_TURN = 0,    // turning to leap to a new anchor
    FOLLOWER_MODE_LEAP = 1,    // in the air toward the anchor
    FOLLOWER_MODE_ATTACK = 2,  // at an anchor with a tune to attack with
    FOLLOWER_MODE_LAUNCH = 3,  // launching a pool item at a target
    FOLLOWER_MODE_IDLE = 4     // at an anchor without a tune
};

struct TargetFollower : Collider {
    FollowerStateGraph* stateGraph; // 0x550: loaded (table g_targetFollowerLoadLinks, id 0x2EE)
    StateWalker* stateWalker; // 0x554: CreateStateWalker(stateGraph, self, -1, 1)
    FollowableObject* followedObject; // 0x558: the class 0x2A object it follows (SetFollowedObject)
    ObjectList followables; // 0x55C: the 0x2A objects, linked at their +0x7B0 (slot 0, HandleFollowableObjectNotification)
    BaseObject* heightObject; // 0x568: loaded (id 0x2F7)
    f32 heightOffset;       // 0x56C: the object's z less that of heightObject
    ObjectPool* launchPool; // 0x570: the object pool (class 0x8C) it launches from (slot 16)
    f32 nextLaunchTime;     // 0x574: a time (SetTargetFollowerMode, mode 1)
    s32 followedObjectId;   // 0x578: -1 at set-up
    // Objects found by id and started (ResolveObjectLinks stores each and starts it); nothing reads
    // them after.
    BaseObject* f57C;       // 0x57C: id 0x2F8, at load (g_targetFollowerLoadLinks)
    BaseObject* f580;       // 0x580: id 0x2F9, at load
    BaseObject* f584;       // 0x584: id 0x2FA, at start (g_targetFollowerResolveLinks)
    BaseObject* f588;       // 0x588: id 0x2FB, at load
    BaseObject* f58C;       // 0x58C: id 0x2FC, at load
    BaseObject* lookTarget; // 0x590: the object it looks at (SetTargetFollowerMode, mode 3)
    TransformObject* trailObject; // 0x594: CreateTypedRecord(0x73, ...)
    s32 mode;               // 0x598: a TargetFollowerMode; -1 at set-up
    f32 modeStartTime;      // 0x59C: the clock's time when the mode changed (SetTargetFollowerMode)
    f32 heading;            // 0x5A0: read by slot 28 (BuildAxisAngleMatrix)
    f32 leadTime;           // 0x5A4: slot 10 reads it from stateGraph's entry
    f32 phaseOneEndTime;    // 0x5A8: FLT_MAX in mode 0
    f32 arrivalTime;        // 0x5AC
    union {
        u8 tuningBytes[0x28];    // 0x5B0: handed whole to TurnColliderTowardRotation by slot 28
        struct {
            FollowerTuning tuning; // 0x5B0
            SoundLevelEntry* soundLevel; // 0x5BC
            s32 voiceEnabled; // 0x5C0
            f32 soundFarRange; // 0x5C4: 3000.0 at set-up; the far range of its pending sound (PlaceStreamVoiceAtObject, PlayingSound::farRange)
            f32 soundNearRange; // 0x5C8: 1000.0 at set-up; its near range
            s32 voicePending; // 0x5CC
            EntryTableObject* lastTune; // 0x5D0: the tune object of the last followed object (SetFollowedObject)
            s32 trailCountdown; // 0x5D4
        };
    };
    s32 stepHalted;         // 0x5D8: slot 28 does nothing more when it is set
    u8 pad5DC[0x5E0 - 0x5DC];
};

typedef char check_TargetFollower[sizeof(TargetFollower) == 0x5E0 ? 1 : -1];

void InitTargetFollower(TargetFollower* self);                          // slot 0
void LoadTargetFollowerRecords(TargetFollower* self, BufferedStream* stream); // slot 10
void HandleTargetFollowerNotification(TargetFollower* self, s32 type, FollowerNotification* packet); // slot 13
void ResolveTargetFollowerLinks(TargetFollower* self);                  // slot 16
void StepTargetFollower(TargetFollower* self, f32 t);                   // slot 28

#endif
