// SPDX-License-Identifier: CC0-1.0
// Class 0x47 (descriptor g_carmelitaClass, 0x5E0 bytes): Carmelita. The levels place one in every
// level she appears in: Paris, Two to Tango, Duel by the Dragon, A Daring Rescue, A Temporary Truce
// and A Strange Reunion. It keeps a path of records it loads at +0x550, a list of the Carmelita
// perch zones (class 0x2A, include/trigger_volume.h) that are on at +0x55C, and its tuning (+0x5B0).
// Only the one a script makes current runs (g_currentCarmelita): it follows the newest perch
// zone Sly is in by leaping from perch to perch out of his reach, faces him, fires its pool's
// explosive shots at him and at the target points of the zone's attack pattern (class 0x64,
// include/carmelita_attack_pattern.h), with that pattern's firing settings, holds fire while he
// is hurt, and now and then opens one of seven random stream voice lines. That is Carmelita
// in Two to Tango and Duel by the Dragon, who leaps between perches, shoots at Sly and at the
// platforms around him, and has seven chase barks. Written for this project from what the game's
// code does.
#ifndef CARMELITA_H
#define CARMELITA_H

#include "collider.h"
#include "sound_level.h"
struct BufferedStream;
struct ObjectPool;      // object_pool.h
struct ObjectNotice;    // object_message.h
struct StateGraph;      // state_graph.h

struct CarmelitaPerchZone;
struct CarmelitaAttackPattern; // class 0x64 (carmelita_attack_pattern.h)

// The spin limits the step method turns the follower toward its heading with
// (TurnColliderTowardRotation's gain): the top spin, the spin it starts from and the time to reach
// the top one.
struct ChaserTuning {
    f32 maxSpin;            // 25.0 at set-up
    f32 startSpin;          // 0 at set-up
    f32 spinUpTime;         // 0.25 at set-up
};

// Carmelita::mode.
enum CarmelitaMode {
    FOLLOWER_MODE_TURN = 0,    // turning to leap to a new anchor
    FOLLOWER_MODE_LEAP = 1,    // in the air toward the anchor
    FOLLOWER_MODE_ATTACK = 2,  // on a perch whose zone has an attack pattern
    FOLLOWER_MODE_LAUNCH = 3,  // launching a pool item at a target
    FOLLOWER_MODE_IDLE = 4     // on a perch, not firing: its zone has no attack pattern, or Sly is hurt
};

struct Carmelita : Collider {
    StateGraph* stateGraph; // loaded (table g_carmelitaLoadLinks, id 0x2EE)
    StateWalker* stateWalker; // CreateStateWalker(stateGraph, self, -1, 1)
    CarmelitaPerchZone* followedObject; // the perch zone (class 0x2A) it follows (SetFollowedObject)
    ObjectList followables; // the perch zones that are on, linked at their +0x7B0 (init, HandleCarmelitaPerchZoneNotification)
    BaseObject* heightObject; // loaded (id 0x2F7)
    f32 heightOffset;       // the object's z less that of heightObject
    ObjectPool* launchPool; // the object pool (class 0x8C) it launches from (the start method)
    f32 nextLaunchTime;     // a time (SetCarmelitaMode, FOLLOWER_MODE_LEAP)
    s32 followedObjectId;   // -1 at set-up
    // Objects found by id (ResolveObjectLinks), each started and taken out of the tree
    // (StartAndDetachObject), so never drawn, updated or collided with; nothing in US or PAL reads
    // these fields after. All six levels that place her (Paris, Two to Tango, Duel by the Dragon, A
    // Daring Rescue, A Temporary Truce, A Strange Reunion) hold the same five under her, on US and
    // PAL; no script names their ids and no property holds them, so the game never shows them.
    BaseObject* topProp;            // id 0x2F8, at load (g_carmelitaLoadLinks): a small prop of three one-part pieces, two of them animated, placed above heightObject
    BaseObject* lowerModel;         // id 0x2F9, at load: one larger model, placed just below heightObject
    BaseObject* handPoint;          // id 0x2FA, at start (g_carmelitaResolveLinks): a point on the hand bone that also holds the point launchPool fires from; out of the tree it stays where the hand was at start
    BaseObject* shortPropAnimation; // id 0x2FB, at load: a 24-frame animation of 0x2F8 and its two animated pieces, ending with an event that stops it
    BaseObject* longPropAnimation;  // id 0x2FC, at load: a 60-frame animation of the same pieces
    BaseObject* lookTarget; // the object it looks at (SetCarmelitaMode, FOLLOWER_MODE_LAUNCH)
    TransformObject* trailObject; // CreateTypedRecord(0x73, ...)
    s32 mode;               // a CarmelitaMode; -1 at set-up
    f32 modeStartTime;      // the clock's time when the mode changed (SetCarmelitaMode); never read
    f32 heading;            // read by the step method (BuildAxisAngleMatrix)
    f32 leadTime;           // the load method takes the length of the turn-to-leap edge's animation
    f32 phaseOneEndTime;    // FLT_MAX in FOLLOWER_MODE_TURN
    f32 arrivalTime;
    union {
        u8 tuningBytes[0x28];    // handed whole to TurnColliderTowardRotation by the step method
        struct {
            ChaserTuning tuning;
            SoundLevelEntry* soundLevel;
            s32 voiceEnabled;
            f32 soundFarRange; // 3000.0 at set-up; the far range of its pending sound (PlaceStreamVoiceAtObject, PlayingSound::farRange)
            f32 soundNearRange; // 1000.0 at set-up; its near range
            s32 voicePending;
            CarmelitaAttackPattern* lastTune; // the attack pattern of the last followed zone (SetFollowedObject)
            s32 trailCountdown;
        };
    };
    s32 stepHalted;         // the step method does nothing more when it is set
    u8 reserved[4];
};

typedef char check_Carmelita[sizeof(Carmelita) == 0x5E0 ? 1 : -1];

#endif
