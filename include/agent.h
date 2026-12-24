// SPDX-License-Identifier: CC0-1.0
// Agent: a character the AI drives, the base of the guards (flashlight_guard.h, cone_guard.h), the bosses,
// Murray (murray.h) and the creatures of the minigames. The states are in agent_state.h, the squad in guard_squad.h.
#ifndef AGENT_H
#define AGENT_H

#include "character.h"
#include "agent_state.h"
#include "shapes.h"
#include "target_binding.h"
#include "value_range.h"

struct Agent;
struct Animation;        // animation.h
struct GuardSquad;       // guard_squad.h
struct ObjectPool;       // object_pool.h
struct PatrolStop;       // patrol_stop.h
struct PointGraphObject; // point_graph_object.h
struct TriggeredEffect;  // triggered_effect.h

// An id and the object it resolves to.
struct IdObjectSlot {
    s32 id;
    BaseObject* obj;
};

// Clips made to be played in turn (Agent::clipGroups): one starts as far through as the last was left.
#define AGENT_CLIP_GROUP_ID_COUNT 4
struct AgentClipGroup {
    s32 ids[AGENT_CLIP_GROUP_ID_COUNT];
};

// Agent::attackParts: a weapon or limb of the guard that hits what it touches. It is out of the
// world except while an attack clip puts it back, and is taken out again after its first hit.
struct AgentAttackPart {
    s32 id;                 // the part's object id (StartAgent looks it up)
    Collider* part;
    s32 hitKind;            // the HitKind a controllable it touches is sent
};

// Agent::hitClips: the clip that hits of some attack kinds play as the hurt or defeat clip.
struct AgentHitClip {
    s32 attackMask;         // the AttackKind bits it answers to
    s32 id;                 // OBJECT_ID_NONE once resolved
    Animation* clip;
};

// The types of the methods Agent adds.
typedef void (*AgentFn)(Agent* self);
typedef void (*AgentStateFn)(Agent* self, s32 state, Animation* clip);
typedef void (*AgentGoalFn)(Agent* self, s32 onEntry);
typedef PlacedObject* (*AgentTargetFn)(Agent* self);

// The methods Agent adds.
#define AGENT_DESCRIPTOR_SLOTS \
    AgentTestFn answerSearchPoll;   /* an AgentSearchAnswer to its squad: is it done searching? */ \
    AgentTestFn chooseState;        /* the state it should be in now */ \
    AgentFn updateState;            /* the state's work, each frame */ \
    AgentStateFn leaveState;        /* told the state it goes to */ \
    AgentStateFn enterState;        /* told the state it comes from */ \
    AgentTestFn canAttackTarget; \
    AgentGoalFn updateGoal;         /* set the point it heads for, each frame (0) and on entering a state (1) */ \
    AgentFn buildPath;              /* plan the path to its goal */ \
    AgentFn landLeap;               /* a leap has landed */ \
    AgentFn leapToPathPoint;        /* leap at the next path point */ \
    AgentTargetFn selectTarget;     /* choose and return its target */ \
    void* reservedSlot;             /* unused */

// The descriptor of Agent and its subclasses'.
struct AgentDescriptor {
    ClassHead head;
    u32 flags;
    s32 size;
    OBJECT_DESCRIPTOR_SLOTS
    PLACED_OBJECT_DESCRIPTOR_SLOTS
    COLLIDER_DESCRIPTOR_SLOTS
    CONTROLLABLE_DESCRIPTOR_SLOTS
    CHARACTER_DESCRIPTOR_SLOTS
    AGENT_DESCRIPTOR_SLOTS
};

// A character the AI drives: a state machine (AgentState) with a clip per state, a path to its goal,
// a target and attacks. The base of the guards, the bosses and the minigame creatures; the squad,
// alert and search fields serve the guards.
#define AGENT_CLIP_GROUP_CAPACITY 8
#define AGENT_PATH_POINT_CAPACITY 16
#define AGENT_ATTACK_PART_CAPACITY 4
#define AGENT_HIT_CLIP_CAPACITY 4
struct Agent : Character {
    GuardSquad* squad;      // the guards it shares an alert with
    s32 state;              // its AgentState
    f32 stateTime;          // the clock when the state last changed
    s32 requestBits;        // AgentRequestBit bits, acted on at the next update (ApplyPendingAgentChanges)
    s32 requestedState;     // the state AGENT_REQUEST_CHANGE_STATE asks for
    PlacedObject* sightOrigin; // where a flashlight guard's sight lines start (its head), its own position without one
    ValueRange attackRange; // the distances it attacks a target at
    ValueRange attackCooldownRange; // the wait after an attack before the next, in seconds
    f32 nextAttackTime;     // the clock when that wait ends
    f32 attackAngleLimit;   // the widest bearing to a target it attacks, in radians; wider up close (CanAgentAttackTarget)
    Animation* patrolClip;  // moves a point along the patrol route; its object events are the patrol stops
    AnimationPlayer* patrolPlayer; // plays patrolClip, or a patrol stop's animation; the guard walks after it
    IdObjectSlot stateClips[AGENT_STATE_COUNT]; // the clip of each state (Animation)
    AnimationPlayer* statePlayer; // plays the state's clip; 0 once it has ended
    s32 clipGroupCount;
    AgentClipGroup clipGroups[AGENT_CLIP_GROUP_CAPACITY];
    Animation* lastClip;    // the clip statePlayer last played
    f32 lastClipPhase;      // how far through it was, 0 to 1
    IdObjectSlot stateShapes[AGENT_STATE_COUNT]; // the collider whose shape its mesh takes in each state
    Collider* defaultShape; // the shape of the states without one, the first in stateShapes
    Vec4 searchSpot;        // where its squad sends it to search
    f32 searchHeading;      // its heading there
    f32 patrolResumeTime;   // the time in patrolClip where PATROL picks it up
    f32 patrolSavedTime;    // the time in patrolClip where the patrol was left
    f32 patrolSavedSpeed;   // patrolPlayer's speed then
    s32 patrolReturnMode;   // an AgentPatrolReturnMode
    s32 pathGraphId;        // the point graph its paths follow, OBJECT_ID_NONE for straight paths
    PointGraphObject* pathGraph;
    s32 pathCount;          // the points in pathPoints
    s32 pathIndex;          // the path point it heads for; pathCount once every point is passed
    Vec4 pathPoints[AGENT_PATH_POINT_CAPACITY];
    Vec4 goalPoint;         // where it wants to be
    Vec4 snappedGoal;       // goalPoint moved onto pathGraph when the path was planned: the path's end
    s32 pathValid;          // cleared to have the path planned again
    f32 pathBuiltTime;      // the clock when it was last planned
    s32 hitsLeft;           // the hits it survives: each one hurts it, and the next defeats it
    s32 hurtSteers;         // while hurt it turns back toward its heading as the clip plays on (the fire slugs)
    f32 fadeDelay;          // how long after the defeat clip's end its fade-out, which starts with the clip, is over
    PatrolStop* patrolStop; // the stop it acts at in PATROL_ACTION
    s32 attackPartCount;
    AgentAttackPart attackParts[AGENT_ATTACK_PART_CAPACITY];
    BodyContact* attackContacts; // what the attack parts touched this frame (DeliverAgentAttackHits)
    Vec4 launchVelocity;    // the velocity its hit throws the target with
    s32 ignoresAttackGrace; // its attacks land even in the first AGENT_PLAYER_ATTACK_GRACE of the player's
    s32 hitClipCount;
    AgentHitClip hitClips[AGENT_HIT_CLIP_CAPACITY];
    s32 hasHitEffectId;     // hitEffect is the object of hitEffectId, not the triggered effects under the agent
    s32 hitEffectId;
    TriggeredEffect* hitEffect; // goes off when it is hit
    s32 hasProjectilePoolId; // projectilePool is the object of projectilePoolId, not the first pool under
                            //  the agent
    s32 projectilePoolId;
    ObjectPool* projectilePool; // the objects it throws at its target
    s32 defeatedFlagIndex;  // its bit of the flag table, set when it is defeated so that it stays gone
    s32 usesStartPhase;     // set until its first update: IDLE starts at startPhase
    f32 startPhase;         // how far through the clip IDLE starts, 0 to 1; negative for a random phase
    s32 flies;              // it pitches and moves in the air toward its goal (the ghosts)
    f32 pitchAimLift;       // how far above its target a flying agent aims
    f32 pitch;              // the pitch it turns toward
    u8 reserved1[8];
    PaddedQuadratic chaseSpeedCurve; // the share of its speed a flying agent chases at, by the distance to its goal
    s32 hasAssignedTarget;  // it hunts assignedTarget instead of the active controllable
    s32 repicksAssignedTarget; // it picks the nearest object of assignedTargetId every frame
    PlacedObject* assignedTarget;
    s32 assignedTargetId;   // for the guards of the levels with a turret: Murray, or Sly rather than the turret he mans
    PlacedObject* decoyTarget; // the player's decoy, its first choice of target
    PlacedObject* target;   // the target it listens to (selectTarget)
    s32 coinDropCount;      // the coins it drops when defeated, a CoinDropCount
    Vec4 coinDropOffset;    // where they drop from, in its own frame
    s32 coinDropSkipsAssist; // its drop does not advance the assist controller's countdowns
    Agent* copySource;      // the agent it was copied from, under which its clips are found
    s32 followsClipMotion;  // the state clip's root motion moves it exactly
    s32 facingLocked;       // set between the state clip's FACING_LOCK markers
    s32 facingHeld;         // the same, held by the level's script
    s32 stateLocked;        // set between the state clip's STATE_LOCK markers
    s32 stateForced;        // the level's script holds its state (ForceAgentState)
    s32 loopsUntilLanding;  // the leap's clip loops in the air until the agent lands
    s32 leapActive;         // set between the state clip's LEAP_BEGIN and LEAP_END markers
    f32 leapSpan;           // the length of the clip's own leap; negative for a leap backward
    f32 leapDuration;       // the seconds that leap lasts
    ValueRange leapFractionRange; // the least and the most of leapDuration a leap takes, however near or far it goes
    f32 leapLandTime;       // the clock when the leap lands
    Vec4 leapEndPoint;
    Vec4 leapEndVelocity;
    f32 hitTurnFraction;    // how much of the way it turns to face a hit
    s32 fadesOut;           // it fades out once defeated
    u32 immuneToHits;
    s32 facesHits;          // it turns to face where a hit came from
    ValueRange tauntDelayRange; // the wait before it taunts after its side hits the target: the nearest guard first
    f32 groundFriction;     // the friction of its contact with the ground
    TargetBinding clipBinding; // an object the state clips move besides the agent: a flashlight guard's beam
    f32 searchEndTime;      // the clock when it gives the search up, after its squad has
    f32 alertReactTime;     // the clock when it reacts to its squad's alert: at once if it saw the target
    f32 tauntTime;          // the clock when it taunts
    f32 loseTargetTime;     // the clock when it gives the chase up, after the alert ends
    s32 contactsDisabled;   // hurt or defeated: no probe contacts and no attacks
    s32 alignsToFloor;      // it tilts with the floor (the fire slugs)
    u8 reserved2[4];

    const AgentDescriptor* descriptor() const { return (const AgentDescriptor*)desc; }
};

typedef char check_Agent[sizeof(Agent) == 0xC10 ? 1 : -1];
typedef char check_AgentDescriptor[sizeof(AgentDescriptor) == 0x1A0 ? 1 : -1];

#endif
