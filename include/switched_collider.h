// SPDX-License-Identifier: CC0-1.0
// Class 0x05 (descriptor g_switchedColliderClass, 0x610 bytes) and the 24 classes under it: 0x06 (0x07,
// 0x08 with 0x09..0x13, 0x14), 0x15, 0x16, 0x17, 0x18, 0x19 (0x1A), 0x1B, 0x1C, 0x1D. Written
// for this project from what the game's code does; one struct per class,
// named by class id until the naming step, each derived from its parent's with its fields at
// their offsets. Fields are named by offset where no reader shows more.
#ifndef SWITCHED_COLLIDER_H
#define SWITCHED_COLLIDER_H

#include "hit_request.h"
#include "collider.h"
#include "shapes.h"
#include "trail_ring.h"
#include "value_range.h"
#include "blend_item_slot.h"
#include "ramp_profile.h"

struct Effect;          // effect.h
struct KeyLock; // key_lock.h
struct Pickup;           // pickup.h

struct PointGraphObject;
struct BlendAnimation;
struct SwitchedCollider;
struct GuardSquad;       // guard_squad.h
struct PatrolStop; // patrol_stop.h
struct TurningCollider;
struct MemberObject;     // class 0x77 (transform_object.h)
struct PlayingSound;     // playing_sound.h
struct TransformObject;  // transform_object.h
// An object the player hit and the clock when (Player::hitStamps): a record member (class 0x79),
// or a member group (class 0x78) of them, linked by id at load (UpdatePlayerWaterContact).
struct HitStamp {
    MemberObject* obj;
    f32 time;
};

// One place the player has stood (target_arc.cpp RecordPlayerTargetMemo): the object it was bound to, how far
// along it, the time, and the position.
struct TargetMemo {
    BaseObject* key;
    f32 along;
    f32 time;               // the clock when recorded; copied with the entry, never read
    u8 reserved[4];
    Vec4 pos;
};

struct Player;
struct Attachment;      // attachment.h
struct MzRubyDodgeCollider;
struct Agent;
struct CameraZone;        // an object of class 0x63 (camera_zone.h)
struct PathCurveObject;   // path_curve_object.h
struct AimBlendGrid;      // aim_blend_grid.h
struct PlacedObject;
struct ChainLink;        // class 0x5E (chain_link.h)
struct ExplosiveHat;     // class 0x3F (explosive.h)
struct Decoy;            // class 0x4C (decoy.h)
struct OwnerSnapshotAttachment; // attachment.h
struct StateWalker;      // a handle CreateStateWalker makes (state_walker.h)
struct RingAnchor;       // a point a ring of DrawAngleSortedRing goes around (ring_params.h)
struct ObjectPool;       // object_pool.h
struct Animation;        // animation.h
struct StateGraph;       // the graph a state walker follows (state_graph.h)
struct StepSequence;     // step_sequence.h
struct FlashlightBeam;    // flashlight_beam.h
struct SpawnPoint; // spawn_point.h
struct RecordMember;     // transform_object.h
struct TextureRenderObject; // texture_render_object.h
struct CaptionSpeaker;   // caption_speaker.h
struct Rat;   // rat.h
struct LiquidVolume;      // liquid_volume.h
struct ChickenHuntSpawn; // a spawn of the chicken hunt (chicken_hunt.h)
struct AnimationPlayer;  // an animation's player (attachment.h)
struct EntryQueue;       // class 0x8F (entry_queue.h)
struct EffectSpawner;    // effect_spawner.h
struct ChestHuntManager;   // chest_hunt_manager.h
struct MzRubyTimeline;   // class 0x90 (mz_ruby_timeline.h)
struct PadRecord;        // pad_record.h
struct AimSpot;          // class 0x75 (transform_object.h)
struct HookSpot;         // class 0x76 (transform_object.h)
struct TargetCurve;      // class 0x6F (path_curve_object.h)
struct Climbable;     // class 0x70 (path_curve_object.h)
struct Rail;             // class 0x71 (path_curve_object.h)
struct PointObject;      // class 0x7E (point_object.h)
struct TikiTorch;        // class 0x48 (tiki_torch.h)
struct TargetPoint;      // class 0x7F (point_object.h)
struct AimAttachment;    // attachment.h
struct SoundLevelEntry;  // sound_level.h
struct LeapTargetPoint; // class 0x80 (point_object.h)
struct SpirePoint; // class 0x81 (point_object.h)
struct Barrel; // class 0x3A (barrel.h)
struct Vault;            // class 0x17, below
struct Turret; // below

// FindNearestSpanObject's flags (collider_span.cpp).
enum NearestSpanFlag {
    NEAREST_SPAN_LEAVING = 0x1,     // a segment that starts inside a collider counts where it leaves
};

// A 0x80-byte record that effects are spawned from (SpawnEffectsAt's block): the placement and
// motion block of a spawn record (EffectSpawnerRecord +0xA0..+0x120, effect_spawner.cpp's
// SpawnPlacement and LookSource read it there), and the type the block at 0x580 of class 0x05
// (SwitchedColliderData) is built and copied whole as: class 0x17's activation handler copies it as
// one record, and g_defaultSwitchedColliderData, the block GetActiveSwitchedColliderData gives when
// no collider is active, is built through it. The vectors at 0x00 and 0x70 are Quadratic16s
// (include/shapes.h); those at 0x20 and 0x50 are plain. SpawnSurfaceContactEffects
// (effect_spawner.cpp) fills 0x44 and 0x48 with two angles.
struct EffectSpawnData {
    Quadratic16 speed;      // x and y the range of each spawn's speed, z the flatten of its velocity's z
                            // (SpawnPlacement::speed, flatten)
    Vec4 acceleration;      // added to each spawn's velocity per second (VelocityStep)
    Vec4 dragAndSwirl;      // x the drag (the velocity's change per second as a share of it), y the
                            // swirl rate in radians a second (VelocityStep)
    Quad16 swirlAxis;       // the axis the swirl turns the velocity about, normalized into the
                            // velocity step (FillVelocityStep, VelocityStep::swirlAxis)
    s32 swirlMode;          // 1 takes the axis in the target's frame (VelocityStep::swirlMode)
    union {
        f32 ringAngleMin;   // the span of angles the rings of directions are spread over, from the spawn axis (InitSpawnRing, the record's +0xE4)
        u32 ringAngleMinBits;
    };
    f32 ringAngleMax;
    s32 ringSize;           // directions per ring; 0 puts every point in one ring (InitSpawnRing, the record's +0xEC)
    Vec4 jitterLifeAndTravel; // x the ring jitter, y each spawn's life in seconds, z and w the range of the
                            // time it is moved along its velocity before it starts (SpawnPlacement)
    Quad16 age;             // x and y the range of how long before now each spawn started (SpawnPlacement::age)
    Quadratic16 opacityCurve; // the opacity over the fraction of life (EffectSpawnerRecord::effectAlphaCurve)
};
typedef char check_EffectSpawnData[sizeof(EffectSpawnData) == 0x80 ? 1 : -1];

// The 0x80-byte block at 0x580 of class 0x05 (each field's offset in the block, then in the
// collider): what GetActiveSwitchedColliderData gives pickups and clue bottles. It is built and
// copied whole as an EffectSpawnData (spawn): the default block g_defaultSwitchedColliderData is that type's brace
// initializer (switched_collider.cpp), and class 0x17's activation handler copies the player's.
struct SwitchedColliderData {
    union {
        EffectSpawnData spawn;          // (0x580): the block as one record
        struct {
            s32 pickupReachActive; // (0x580): set while pickups and clue bottles react to it as the active collider (pickup.cpp, collectible.cpp); 1 at set-up, 0 while the player is hurt or the turret van is in modes 0, 2 and 3
            PlacedObject* charmAnchor; // (0x584): link 0x160; FinishSwitchedCollider places charmLossObject and the lost-charm effect at its frame, and an awarded charm orbits it (MovePickup, SetPickupState) [inference]
            PlacedObject* charmDisplays[3]; // (0x588): links 0x161..0x163; UpdateSwitchedCollider shows the one at the charm count (0 to 2, add-to-parent) and hides the others (remove-from-parent); an arriving charm flies along the frame of the second (MovePickup) [inference]
            f32 pickupReachRadius; // (0x594): how near pickupReachObject a pickup must come to be collected (300.0 in class 0x16, 200.0 for a path follower, 150.0 for the hover blaster)
            PlacedObject* pickupReachObject; // (0x598): the object whose position pickups are measured from: itself at set-up, the partner or agent it stands for in classes 0x16 and 0x19; an orbiting charm takes its heading (MovePickup)
            PlacedObject* trailSources[4]; // (0x59C): links 0x164..0x166 (the player), 0x167/0x168 (g_murrayStartLinks); EmitSwitchedColliderTrailPoints draws from the first attached; the key effects fly from the first [inference]
            Effect* effects[9]; // (0x5AC): effectCount of them (startEffect makes the first; the notification handler forgets one)
            s32 effectCount; // (0x5D0): how many entries effects holds
            u8 reserved1[12];
            Vec4 keyTrailPoint; // (0x5E0): where EmitSwitchedColliderTrailPoints' last segment ended (the next starts there); SetSwitchedColliderMode clears it entering mode 1 or 3
            Animation* keyAnimation; // (0x5F0): the animation of collecting a key (the player's sub-state PLAYER_SUBSTATE_KEY_COLLECTED, an agent's clip 0xEF): its marker 0x13F times the key effect startEffect makes in mode 0
            u8 reserved2[12];
        };
    };
};
typedef char check_SwitchedColliderData[sizeof(SwitchedColliderData) == 0x80 ? 1 : -1];

// Records of class 0x08: the targets at 0x758 and 0x870 (an id and the object it resolves
// to), the id groups at 0x7E8, the entries at 0xA7C.
struct IdObjectSlot {
    s32 id;
    BaseObject* obj;
};

// Agent::clipGroups: clips that blend into one another, so a change of state between two of them
// starts the new clip at the old one's phase (EnterAgentState, AddAgentClipGroup).
struct AgentClipGroup {
    s32 ids[4];
};

// Agent::attackParts: a part of the guard (a weapon or limb [inference]) whose contact hits what
// it touches: kept out of the world except while an attack clip puts it back, and taken out again
// after its first hit (AddAgentAttackPart, StartAgent, DeliverAgentAttackHits).
struct AgentAttackPart {
    s32 id;                 // the part's object id (StartAgent looks it up)
    Collider* part;
    s32 hitKind;            // the HitKind of the hit request a switched collider it touches is sent
};

// A press Mz. Ruby's dodge collider expects (its list at 0x634): the note's button and the beat
// it is due at (bar times 4 plus the beat).
struct MzRubyExpectedPress {
    s32 note;               // a MzRubyNote
    f32 beat;
};

// A 0x100-byte record class 0x07 keeps twice (0x1190, 0x1290), one per foot: the ground probe
// MeasurePlayerFootProbe fills, and from 0x50 the probe of a foot's placement on the ground
// (BuildFootProbe, KeepNearestFootProbeHit, PlaceFootAtProbeHit).
struct FootProbe {
    Animation* animation;   // the clip the ground probe was measured for; MeasurePlayerFootProbe measures
                            // again only when the clip driving the player is another
    s32 hit;                // the probe's segment hit the ground (FitPlayerFootToRail does nothing without it)
    f32 radius;             // the probe's radius: the leg's two extents plus 10
    u8 reserved1[4];
    Vec4 footPoint;         // the foot's point at the marker time, lowered by the foot's lift; its x is
                            // the offset along the rail FitPlayerFootToRail reads
    Vec4 probeStart;        // where the probe starts
    Vec4 segmentStart;      // the span the segment through the foot point hit (ProbePlayerFootGround
    Vec4 segmentEnd;        // casts it again)
    s32 valid;              // set by BuildFootProbe; cleared by RecomputePlayerFrame when a foot is missing and by PlaceFootAtProbeHit; KeepNearestFootProbeHit needs it set
    u8 reserved2[12];
    Vec4 footEnd;           // the probe's end below the foot (BuildFootProbe's drop under it)
    Vec4 hipEnd;            // its other end, back along the leg toward the leg chain's anchor; KeepNearestFootProbeHit casts from it to footEnd
    f32 distance;           // the length from footEnd to hipEnd (BuildFootProbe)
    u8 reserved3[12];
    ColliderSpan span;      // the nearest ground hit found (KeepNearestFootProbeHit); time FOOT_PROBE_NO_HIT when none
};

// One of the vault's six reaction groups (VaultReaction) at 0x658: count keys, the n objects they resolve to (the start method),
// and the one picked at random.
struct VaultReactionGroup {
    s32 count;
    s32 keys[4];
    s32 n;
    StepSequence* list[4];
    s32 pick;
};

// One of class 0x19's four slots at 0x6B0: an object and a position.
struct FollowerObjectSlot {
    PlacedObject* obj;      // linked by id (g_pathFollowerLinks); its position is copied to placedPos at start
    PlacedObject* unturnedPart; // the object a second link gives: UpdatePathFollowerAttachmentFrames places it at the wheel's position without the wheel's turn
    PointObject* startPoint; // (linked by id) the point the wheel's sweep starts from, less the wheel's radius (CollidePathFollowerWithObject)
    s32 contactStamp;       // compared with PathFollower::contactStamp (UpdatePathFollowerAttachmentFrames)
    Vec4 placedPos;         // the position the object is placed at
    Vec4 contactPoint;      // the contact point
    Vec4 contactDirection;  // the direction at the contact
    Vec4 contactVelocity;   // the motion at the contact point
    f32 turnRate;           // PathFollower::targetSpeed over frontWheelRadius (slots 0, 1) or rearWheelRadius (SteerPathFollower)
    f32 turnAngle;          // an angle turnRate advances by the clock's step (UpdatePathFollowerAttachmentFrames)
    f32 firstEmitterOwed;   // the particles owed to the first emitter, spent whole (EmitPathFollowerWheelParticles)
    f32 secondEmitterOwed;  // the same for the second
};

// PathMarker::kind: what AddPathFollowerEntry (a lap marker) and AddPathFollowerActiveEntry (a
// zone) make, and AdvancePathFollowerEntry reads.
enum PathMarkerKind {
    PATH_MARKER_KIND_LAP = 0,       // a lap marker, passed in order
    PATH_MARKER_KIND_ZONE = 1       // a zone with its own emitters (the marker is its PathEmitters)
};

// A marker on class 0x19's path (sixteen at 0x874): a lap marker (kind 0, AddPathFollowerEntry) or a
// zone (kind 1, AddPathFollowerActiveEntry), an object with the grip and top speed a follower has
// inside it and two emitters, read as PathEmitters while the follower is inside (activeZone). The
// markers form a ring through next, numbered in order from the first (0xAF4); a lap marker's place
// on the path is the arc length the path's curve gives (PathCurveVt::findNearestPoint).
struct PathMarker {
    s32 kind;               // PathMarkerKind
    PlacedObject* item;     // the object, of either kind (a script's ARG_OBJECT); AdvancePathFollowerEntry tests the follower's position against its shape
    s32 inside;             // the last result of the shape test of the follower's position (AdvancePathFollowerEntry)
    s32 index;              // one more than the marker before it in the ring
    f32 pathLength;         // the arc length of its place on the path
    PathMarker* next;
    f32 grip;               // a zone's grip (PathEmitters::grip)
    f32 maxSpeed;           // a zone's top speed (PathEmitters::maxSpeed)
    s32 firstEmitter;       // a zone's first emitter, an object (a script's ARG_OBJECT; PathEmitters::firstEmitter)
    s32 secondEmitter;      // its second emitter (PathEmitters::secondEmitter)
};

// Agent::hitClips: a clip that a hit of some attack kinds plays as the hurt or defeat clip
// (AddAgentHitClip adds one, ResolveAgentClips resolves its id into clip, HandleAgentObjectEvent
// picks the last entry whose mask meets the hit's attack mask).
struct AgentHitClip {
    s32 attackMask;         // the AttackKind bits it answers to
    s32 id;                 // -1 once resolved
    Animation* clip;        // the animation ResolveAgentClip finds for id
};

// The chicken hunt agent's (class 0x10) link in World::chickenHuntAgents at 0xC10, which its copy
// method keeps across the copy as an unaligned doubleword.
struct __attribute__((packed)) AgentListLink {
    u64 value;
};

// The types of the switched collider's slots, each taking the object as SwitchedCollider.
typedef void (*SwitchedColliderFn)(SwitchedCollider* self);
typedef void (*SwitchedColliderModeFn)(SwitchedCollider* self, s32 mode);
typedef void (*SwitchedColliderControlFn)(SwitchedCollider* self, f32 dt, PadRecord* pad);
typedef s32 (*SwitchedColliderTestFn)(SwitchedCollider* self);
typedef s32 (*SwitchedColliderHitKindFn)(SwitchedCollider* self, s32 kind);
typedef s32 (*SwitchedColliderHitFn)(SwitchedCollider* self, void* arg);
typedef void (*SwitchedColliderEffectFn)(SwitchedCollider* self, s32 mode, PlacedObject* other);
typedef void (*SwitchedColliderInteractFn)(SwitchedCollider* self, void* other, s32* flags);
typedef void (*SwitchedColliderNodeFn)(SwitchedCollider* self, void* node);
typedef SwitchedCollider* (*SwitchedColliderTargetFn)(SwitchedCollider* self);

// What a switched collider's getHitPhase method answers.
enum HitPhase {
    HIT_PHASE_NONE = 0,     // not hit
    HIT_PHASE_HURT = 1,     // taking a hit it recovers from (the player also while his Lucky Charm's pulse lasts)
    HIT_PHASE_DOWN = 2,     // going down: the player's death knockdowns, an agent defeated
};

// The mode the startEffect method starts the key scene in.
enum KeyEffectMode {
    KEY_EFFECT_MODE_COLLECTED = 0,  // a treasure key was collected (pickup.cpp): the key effect flies to the collider
    KEY_EFFECT_MODE_KEY_EFFECT = 1, // the player's PLAYER_SUBSTATE_KEY_EFFECT; no C starts it
};

// SwitchedCollider::keySceneMode, set by the setMode method (SetSwitchedColliderMode).
enum KeySceneMode {
    KEY_SCENE_MODE_NONE = 0,        // no key scene (the scene ended)
    KEY_SCENE_MODE_COLLECTING = 1,  // the key effect flies in (KEY_EFFECT_MODE_COLLECTED); the key trail is emitted
    KEY_SCENE_MODE_KEY_EFFECT = 2,  // KEY_EFFECT_MODE_KEY_EFFECT
    KEY_SCENE_MODE_UNLOCKING = 3,   // the player unlocks with the key (PLAYER_SUBSTATE_KEY_UNLOCK); the key trail is emitted
};

// The slots class 0x05 adds, 72 to 83 (slot n at 0x10 + 4n), named for what their methods do
// (config/names/).
#define SWITCHED_COLLIDER_DESCRIPTOR_SLOTS \
    SwitchedColliderModeFn handleActivation; /* slot 72, made the active one (1) or not (0) by ActivateSwitchedColliderIndex (HandleSwitchedColliderActivation, SetPlayerTracked, ...) */ \
    SwitchedColliderControlFn control; /* slot 73, read the pad each frame while it is the active one (ControlPlayer, ControlSwampSkiff, ...; 0 in 0x05) */ \
    SwitchedColliderTestFn isCameraFree; /* slot 74 (IsSwitchedColliderCameraFree, IsPlayerCameraFree) */ \
    SwitchedColliderHitKindFn isImmuneToHit; /* slot 75, whether a hit of a kind leaves it alone (IsSwitchedColliderImmuneToHit, IsAgentImmuneToHit, ...) */ \
    SwitchedColliderHitFn applyHit; /* slot 76, take a hit request (ApplyHitToSwitchedCollider, ApplyHitToAgent, ApplyHitToPlayer, ...) */ \
    SwitchedColliderTestFn getHitPhase; /* slot 77, a HitPhase (GetPlayerHurtPhase; HasSwitchedColliderAcceptedRequest returns HIT_PHASE_NONE) */ \
    SwitchedColliderEffectFn startEffect; /* slot 78 (StartSwitchedColliderEffect, StartPlayerEffect, ...) */ \
    SwitchedColliderModeFn setMode; /* slot 79, the mode at +0x600 (SetSwitchedColliderMode) */ \
    SwitchedColliderFn finishHit;   /* slot 80, recover from a hit (FinishSwitchedCollider, RecoverPlayerFromHit, FinishJetpackHit, ...) */ \
    SwitchedColliderInteractFn getInteractFlags; /* slot 81, fill two flags: what it allows the other object (GetSwitchedColliderInteractFlags, GetPlayerInteractFlags; UpdateStepSequence asks the active collider) */ \
    SwitchedColliderNodeFn receiveNode; /* slot 82, take a node (ReceivePlayerNode; 0x05's method is code shared with ShowSequenceOnBinocucomScreen) [inference]; ShowStepSequenceText hands it a step sequence's text */ \
    SwitchedColliderTargetFn getTarget; /* slot 83, the collider it stands for, or 0 (GetSwitchedColliderTarget, GetTurretTarget) */

// The descriptor of class 0x05 and of the switched colliders with no slots of their own.
struct SwitchedColliderDescriptor {
    ClassHead head;
    u32 flags;
    s32 size;
    OBJECT_DESCRIPTOR_SLOTS
    PLACED_OBJECT_DESCRIPTOR_SLOTS
    COLLIDER_DESCRIPTOR_SLOTS
    SWITCHED_COLLIDER_DESCRIPTOR_SLOTS
};

// The types of the turning collider's slots, each taking the object as TurningCollider, and of
// the agent's, as Agent.
typedef void (*TurningColliderFn)(TurningCollider* self);
typedef s32 (*TurningColliderTestFn)(TurningCollider* self);
typedef s32 (*TurningColliderContactTestFn)(TurningCollider* self, BodyContact* contact, s32 end);
typedef s32 (*AgentTestFn)(Agent* self);
typedef void (*AgentFn)(Agent* self);
typedef void (*AgentStateFn)(Agent* self, s32 state, void* context);
typedef void (*AgentGoalFn)(Agent* self, s32 on);
typedef void* (*AgentTargetFn)(Agent* self);

// The slots class 0x06 adds, 84 to 87 (classes 0x07 and 0x14 have the same).
#define TURNING_COLLIDER_DESCRIPTOR_SLOTS \
    TurningColliderFn buildHeadingMatrix; /* slot 84, the matrix from the heading (BuildTurningColliderHeadingMatrix) */ \
    TurningColliderTestFn getContactMode; /* slot 85, the turn anchor's mode (GetTurningColliderContactMode, GetPlayerContactMode) */ \
    TurningColliderContactTestFn isGroundContact; /* slot 86, whether a contact is ground it stands on (IsTurningColliderGroundContact, IsPlayerGroundContact) */ \
    AgentTestFn canSeeTarget;       /* slot 87, 0 in 0x06 (CanAgentSeeTarget and its kinds' sight tests) */

// The descriptor of class 0x06, the player's (0x07) and the hover blaster's (0x14).
struct TurningColliderDescriptor {
    ClassHead head;
    u32 flags;
    s32 size;
    OBJECT_DESCRIPTOR_SLOTS
    PLACED_OBJECT_DESCRIPTOR_SLOTS
    COLLIDER_DESCRIPTOR_SLOTS
    SWITCHED_COLLIDER_DESCRIPTOR_SLOTS
    TURNING_COLLIDER_DESCRIPTOR_SLOTS
};

// The slots class 0x08 adds, 88 to 99. Agent is a character the AI drives (see struct Agent): the
// guards, the bosses and the minigame creatures.
#define AGENT_DESCRIPTOR_SLOTS \
    AgentTestFn answerSearchPoll;   /* slot 88, whether the guard is done searching (AnswerAgentSearchPoll) */ \
    AgentTestFn chooseState;        /* slot 89, the next state (ChooseAgentState) */ \
    AgentFn updateState;            /* slot 90, run the state each frame (UpdateAgentState, UpdateRaleighBossState, ...) */ \
    AgentStateFn leaveState;        /* slot 91 (LeaveAgentState) */ \
    AgentStateFn enterState;        /* slot 92 (EnterAgentState) */ \
    AgentTestFn canAttackTarget;    /* slot 93 (CanAgentAttackTarget) */ \
    AgentGoalFn updateGoal;         /* slot 94, the goal from the target, the patrol clip or the search spot (UpdateAgentGoal) */ \
    AgentFn buildPath;              /* slot 95, the path from the position to the snapped goal (BuildAgentPath) */ \
    AgentFn landLeap;               /* slot 96, a leap has landed (LandAgentLeap, LandRaleighBossLeap) */ \
    AgentFn leapToPathPoint;        /* slot 97, launch a leap at the next path point (LeapAgentToPathPoint) */ \
    AgentTargetFn selectTarget;     /* slot 98, choose the target (SelectAgentTarget) */ \
    void* reservedSlot;             /* slot 99, 0 in all 12 classes that have it, 0x08 to 0x13 (classes.tsv), and never called */

// The descriptor of class 0x08 and its subclasses'.
struct AgentDescriptor {
    ClassHead head;
    u32 flags;
    s32 size;
    OBJECT_DESCRIPTOR_SLOTS
    PLACED_OBJECT_DESCRIPTOR_SLOTS
    COLLIDER_DESCRIPTOR_SLOTS
    SWITCHED_COLLIDER_DESCRIPTOR_SLOTS
    TURNING_COLLIDER_DESCRIPTOR_SLOTS
    AGENT_DESCRIPTOR_SLOTS
};

struct SwitchedCollider : Collider {
    s32 enabled;            // on (SetSwitchedColliderEnabled calls AddToSwitchedColliderList, off RemoveFromSwitchedColliderList); set by the init and copy methods
    s32 holdFocus;          // the pose capture keeps focusPoint while it is set
    u8 reserved1[8];
    Vec4 focusPoint;        // worldPos kept by the activation handler; the pose capture reads its z
    f32 surfaceEffectTime;  // the clock when SpawnSurfaceContactEffects last made an effect for it
    PlayingSound* playingSound; // the surface contact sound (SpawnSurfaceContactEffects starts it; ApplyColliderLiquidContact stops it); given to StopSoundRecord by the notification handler (kind 0xB)
    SwitchedColliderData data; // see SwitchedColliderData
    s32 keySceneMode;       // a KeySceneMode, set by setMode (SetSwitchedColliderMode); the update method emits the key trail while COLLECTING or UNLOCKING
    PlacedObject* charmLossObject; // link 0x18D; FinishSwitchedCollider places it at charmAnchor and plays its animation 0x18C when a charm is lost
    u8 reserved2[8];

    const SwitchedColliderDescriptor* descriptor() const { return (const SwitchedColliderDescriptor*)desc; }
};

struct TurningCollider : SwitchedCollider {
    PlacedObject* footA;    // the first foot: footTipA, or legPartA when that is not set (StartTurningCollider); the player gives it a matrix attachment (footAttachmentA) layered with PLAYER_PART_LAYER_FEET and places it on the ground (PlaceFootAtProbeHit)
    PlacedObject* footB;    // the second foot, likewise from footTipB or legPartB
    PlacedObject* armPartA; // link 0x35; a part the player gives a matrix attachment and layers with its rig (SetPlayerPartLayers flag 1) [inference: an arm]
    PlacedObject* armPartB; // link 0x36; as armPartA, and the part the player's cane hangs from: the cane's pose and the spin are taken in its frame (ComputeHookArmPose, DrawPlayer) [inference: the cane arm]
    PlacedObject* legPartA; // link 0x38; footA when footTipA is not set; its link record poses the leg's two-segment chain (BuildFootProbe); the part with the body MeasurePlayerFootProbe measures the foot from
    PlacedObject* legPartB; // link 0x3B; the same for footB
    PlacedObject* footTipA; // link 0x37; when set, footA instead of legPartA; the point MeasurePlayerFootProbe lowers to find the ground
    PlacedObject* footTipB; // link 0x3A; the same for footB and legPartB
    f32 stickHeading;       // the heading the stick asks for
    f32 stickLevel;         // the stick's push level
    f32 heading;            // the facing angle about z
    f32 headingWeight;      // how much the heading steers its contacts, 0 to 1
    Vec4 headingVelocity;   // class 0x14 sets it from g_zeroVector (SetHoverBlasterState)
    f32 cameraHeight;       // the camera's height for the player (CapturePlayerPose)
    u8 reserved1[12];
    Mat3 headingMatrix;    // the identity at set-up (the start method); buildHeadingMatrix hands it on

    s32 groundContact;      // set while a ground contact is held
    f32 groundContactTime;  // the clock when the ground contact was found
    u8 reserved2[8];
    Vec4 groundContactPoint;
    Vec4 groundContactNormal;
    Collider* groundContactPart;
    f32 stepPhase;
    f32 stepSoundHoldTime;  // PlayFootstepSound plays no step sound until g_footstepSoundMinInterval after this clock time (no writer found in the game's code)
    f32 probeDepth;         // how far below the lowest vertex the probe vertex is put
    s32 probeIndex;         // the index of the mesh's last vertex (CopyTurningColliderMeshesInFrame)
    Vec4* probeVertex;      // the probe vertex in the mesh copy
    Vec4* lowestVertex;     // the lowest vertex of the mesh copy (CopyTurningColliderMeshesInFrame); compared with BodyContact::featureEnd0 by the player (ResolvePlayerContact)
    Collider* targetShape;  // the collider whose mesh the body's collision mesh moves toward (SetTurningColliderTargetShape, TrackTargetShapeVertexVelocities); while it is 0 the probe vertex makes no contact, no contact counts as ground and the drive turns about the center
    RampProfileHead turnRamp; // the turn ramp, scaled by ScaleTurningColliderRamp (its time by 1/sqrt of the scale)
    u8 reserved3[4];
    Vec4 headingWeightCurve;
    f32 gravityScale;       // 1 at set-up; SetTurningColliderGravityScale multiplies gravity by its change (InitAgent stores 1.5 without one, so a guard keeps the world's unless its level sets a gravity scale). It also scales the rest and sink ramps. The player scales his fixed jump speeds, fall-speed cap and air steering by its square root, so it changes how fast he moves in the air, not how high he jumps, and divides his contact friction by it
    RampProfileHead sinkRamp; // the ramp the ground push is raised to toward -probeDepth (ResolveTurningColliderGroundContact)
    RampProfileHead restRamp; // the ramp the ground push eases to toward rest
    u8 reserved4[4];

    const TurningColliderDescriptor* descriptor() const { return (const TurningColliderDescriptor*)desc; }
};

// An entry of the player's two-entry path blend (+0x103C): its weight, its animation and the
// speed it plays at (CreatePlayerClimbBlend, ControlPlayerClimbing).
struct PlayerBlendEntry {
    f32 weight;
    Animation* anim;
    u8 reserved[4];
    f32 speed;
};

struct MemberObject;


// An item of the player's six-entry blends (0x50 bytes, a 3 by 2 grid; CreateSixEntryBlend builds
// the blend from them, UpdateSixEntryBlendWeights and SetPlayerBlendWeights set their weights).
struct PlayerBlendItem {
    f32 weight;             // its weight in the blend (SetBlendItemWeights)
    Animation* anim;        // its animation (a link of g_playerCharacterLinks); none leaves the item out
    u8 reserved1[8];
    Vec4 velocity;          // the animation's motion over its length, per second (negated)
    Vec4 keyMidpoint;       // the midpoint of the two feet's positions (footA, footB) at the two keys
    f32 timeAtFirstKey;     // the time of marker 286 (FillBlendItemKeyRanges)
    f32 firstKeySpan;       // the time from it to marker 287, wrapped round the end
    f32 timeAtFirstKeyEnd;  // the time of marker 287
    f32 firstKeyReturnSpan; // the time from it round to marker 286, wrapped round the end
    f32 timeAtSecondKey;    // the time of marker 288
    u8 reserved2[12];
};

// A slot of the player's eight-entry blends (0x20 bytes; CreateEightEntryBlend builds the blend,
// UpdateEightEntryBlendWeights sets the weights from the heading velocity).
struct BlendSlot {
    f32 weight;             // its weight in the blend
    Animation* anim;        // its animation
    u8 reserved[8];
    Vec4 velocity;          // the animation's motion over its length, per second (negated); without a root mover, the foot's position at its start
};

// The index of each of Player::attackVolumes: the collider ApplyPlayerAttackHits reaches with.
enum AttackVolume {
    ATTACK_VOLUME_CANE = 0,            // link 0x7E: the cane attacks A and B (hold mask 2)
    ATTACK_VOLUME_JUMP_ATTACK = 1,     // link 0x7F: JUMP_ATTACK (mask 4)
    ATTACK_VOLUME_DIVE = 2,            // link 0x80: state DIVE (mask 8)
    ATTACK_VOLUME_DIVE_COLLECTION = 3, // link 0x1B9: DIVE_COLLECTION (mask 4)
    ATTACK_VOLUME_ELECTRIC_ROLL = 4    // link 0x81: ROLL with VAULT_REWARD_ELECTRIC_ROLL (mask 8)
};

// Player::padSelectMode: -1 while the stick moves the player along the path; 0 or 1 force a way
// (and hold the pad-select flag, SetPlayerPadSelectMode).
enum PathMoveMode {
    PATH_MOVE_STICK = -1,
    PATH_MOVE_FORWARD = 0,      // along the path as it runs (backward when it is flipped)
    PATH_MOVE_BACKWARD = 1,
};

// Player::pathStickSide: the way the stick last chose along a path or a rail, or none.
enum PathStickSide {
    PATH_STICK_NONE = -1,
    PATH_STICK_FORWARD = 0,
    PATH_STICK_BACKWARD = 1,
};

// The stick on a path or a rail (ControlPlayerClimbing, ControlPlayerInContext): past ENGAGE it
// picks a way, kept until the stick falls below RELEASE or points the other way past REVERSE.
#define PATH_STICK_ENGAGE 0.35f
#define PATH_STICK_RELEASE 0.25f
#define PATH_STICK_REVERSE 0.7f

// Player::jumpStickPhase: where the jump's stick hold is (UpdatePlayerInAir).
enum JumpStickPhase {
    JUMP_STICK_WAITING = 0,     // not yet pushed full
    JUMP_STICK_HELD_FULL = 1,   // pushed full
    JUMP_STICK_RELEASED = 2,    // let go after a full push
    JUMP_STICK_NONE = 3,        // no hold tracked
};

// Player::sneakPhase while sneaking along a target curve, by how the player moves
// (SetPlayerSneakPhase); FillPlayerPushRecord turns the camera's look along the curve by it.
enum SneakPhase {
    SNEAK_PHASE_NONE = -1,      // not sneaking (SetPlayerState)
    SNEAK_PHASE_FAST = 0,       // moving faster than 45
    SNEAK_PHASE_BACKWARD = 1,   // drifting back (heading velocity y below -20) [inference]
    SNEAK_PHASE_FORWARD = 2,    // drifting ahead (heading velocity y above 20) [inference]
    SNEAK_PHASE_STILL = 3,      // not moving
};

// Player::pathLeanItems: the blend items of the lean on a path, by the side it leans to.
enum PathLeanItem {
    PATH_LEAN_RIGHT = 0,    // weighted by a positive pathLean
    PATH_LEAN_CENTER = 1,   // the weight of no lean
    PATH_LEAN_LEFT = 2,     // weighted by a negative pathLean
    PATH_LEAN_ITEM_COUNT = 3
};

// Player::eightWayHalf: which half of the eight-way blend's slots take the weights, the even ones
// (slot 0's set, footA's) or the odd ones (footB's); chosen once from the heading velocity
// against slot 0's (UpdateEightEntryBlendWeights) and cleared on leaving the eight-way walk and
// the sneak.
enum EightWayHalf {
    EIGHT_WAY_HALF_UNCHOSEN = -1,
    EIGHT_WAY_HALF_EVEN = 0,
    EIGHT_WAY_HALF_ODD = 1,
};

struct Player : TurningCollider {
    PlayerBlendItem sixWayItems[6]; // the six items of state 1's blend (CreateSixEntryBlend)
    BlendAnimation* sixWayBlend; // the blend of state 1, six entries
    u8 reserved1[12];
    BlendSlot eightWaySlots[8]; // the eight slots of state 5's blend, and of the invisible sneak
    BlendAnimation* eightWayBlend; // the blend of state 5, eight entries
    s32 eightWayHalf;       // EightWayHalf: which three of the blend slots take the weights (UpdateEightEntryBlendWeights)
    u8 reserved2[8];
    BlendSlot sneakSlots[8]; // the eight slots of PLAYER_CONTEXT_MODE_SNEAK's blend
    BlendAnimation* sneakBlend;
    Animation* sneakIdleAnim; // link 0xA7; the animation of CONTEXT_IDLE and CONTEXT_ENTER in SNEAK (SetPlayerState)
    Animation* sneakEndLeftAnim; // link 0xA9; the animation of CONTEXT_END_LEFT in SNEAK (SetPlayerState)
    Animation* sneakEndRightAnim; // link 0xA8; that of CONTEXT_END_RIGHT in SNEAK
    BlendSlot sneakReversedSlots[8]; // the eight slots of PLAYER_CONTEXT_MODE_SNEAK_REVERSED's blend
    BlendAnimation* sneakReversedBlend;
    Animation* sneakReversedIdleAnim; // link 0xB2; the same for SNEAK_REVERSED and INVISIBLE
    Animation* sneakReversedEndLeftAnim; // link 0xB4; the same two for SNEAK_REVERSED
    Animation* sneakReversedEndRightAnim; // link 0xB3
    PlayerBlendItem barrelItems[6]; // the six items of PLAYER_CONTEXT_MODE_BARREL's blend
    BlendAnimation* barrelBlend;
    Animation* barrelIdleAnim; // link 0xBB; the animation of CONTEXT_IDLE and CONTEXT_ENTER in a barrel
    Animation* unreadBarrelAnim; // link 0xBC; nothing reads it
    Animation* barrelExitAnim; // link 0xBD; SetPlayerState plays it in PLAYER_SUBSTATE_BARREL_EXIT
    PlayerBlendItem railItems[6]; // the six items of PLAYER_CONTEXT_MODE_RAIL's blend
    BlendAnimation* railBlend;
    Animation* reachIdleAnim; // link 0xC4; the animation of CONTEXT_IDLE and CONTEXT_ENTER in REACH
    Animation* climbGrabAnim; // the animation of PLAYER_CANE_MODE_CLIMB_GRAB (SetPlayerCaneMode)
    Animation* climbReleaseAnim; // that of PLAYER_CANE_MODE_CLIMB_RELEASE
    Animation* jumpAnimDefault; // the jump animation of kind 0 and the fallback
    Animation* jumpAnimRunning; // the jump animation of PLAYER_JUMP_KIND_RUNNING
    Animation* jumpAnimFromHold; // the jump animation of PLAYER_JUMP_KIND_FROM_HOLD, HIGH and FROM_LEDGE
    u8 reserved3[4];
    Animation* leapAnim;    // link 0x90; SetPlayerState plays it in the leaps to a LeapTargetPoint, a spire and a rail
    Animation* doubleJumpAnim; // link 0x91; SetPlayerState plays it in PLAYER_SUBSTATE_DOUBLE_JUMP
    Animation* ledgeGrabAnim; // link 0x8B; SetPlayerState plays it on entering PLAYER_STATE_LEDGE_HANG
    PlayerBlendEntry pathBlendEntries[2]; // the two entries of the path blend (CreatePlayerClimbBlend, ControlPlayerClimbing)
    BlendAnimation* pathBlendItem; // the blend item BuildCombinedBlendAnimation makes of pathBlendEntries
    Animation* pathGrabAnim; // link 0x9E; SetPlayerState plays it in PLAYER_SUBSTATE_CLIMB_GRAB, else pathTurnAnim from its middle at half speed
    Animation* pathIdleAnim; // link 0x9A; PLAYER_SUBSTATE_CLIMB_IDLE's; CreatePlayerClimbBlend samples the climb points from it
    Animation* pathTurnAnim; // link 0x9D; PLAYER_SUBSTATE_CLIMB_TURN's
    BlendItemSlot pathLeanItems[PATH_LEAN_ITEM_COUNT]; // by PathLeanItem: the clips (links 0x11B to 0x11D) and the weights PosePlayerTargetPart gives SetBlendItemWeights
    BlendAnimation* pathLeanBlend; // the blend those items make (InitPlayer)
    f32 pathLean;           // eased toward the side the path turns to (PosePlayerTargetPart)
    f32 pathLeanRate;       // its rate
    Animation* subStateAnims[59]; // the animation of each sub-state (+0x2228), by its number (SetPlayerState)
    StateGraph* stateGraph; // the state graph the player's walker runs
    s32 edgeEntered;        // set once the foot probes have sent the state walker to PLAYER_WALKER_ENTRY_EDGE; cleared on PLAYER_STATE_STAND
    FootProbe footProbeA;   // footA's probes: MeasurePlayerFootProbe's, and the placement BuildFootProbe, KeepNearestFootProbeHit and PlaceFootAtProbeHit work
    FootProbe footProbeB;   // the same for footB
    Collider* stateNodes[0x11]; // the shape of each state, the player's target shape while in it (SelectPlayerStateAnimation)
    Collider* contextModeNodes[0x11]; // those of state 6, by contextMode
    Collider* subStateNodes[0x15]; // those of state 4, by sub-state
    Collider* specialNode;  // the mesh of state 6's special cases
    u8 reserved4[56];
    Collider* unreadNodes[14]; // links 0x6E to 0x75 in [0] to [7], 0x76, 0x78, 0x77, 0x79 and 0x7A in [9] to [13] ([8] none); nothing reads them
    u8 reserved5[36];
    BaseObject* hatDropMount; // link 0x50; DropPlayerExplosiveHat drops mine from its place when none of wornHats is attached, and leaves it shown [inference]
    BaseObject* wornHats[4]; // links 0x18E..0x191; DropPlayerExplosiveHat drops mine from the place of the first attached one and takes that one out of the world (remove-from-parent) [inference: the cap Sly takes off]
    ExplosiveHat* mine;     // link 0x192, the Mine power-up's explosive hat: Triangle drops it (PLAYER_SUBSTATE_MINE_DROP) or, while it is out, sets it off (PLAYER_SUBSTATE_MINE_DETONATE); SelectPowerUp fades it out (power_up.cpp)
    BodyContact* contactChainHead; // the contacts with hitting parts, gathered by ExtractContactsByPartMode
    TrailRing trail;        // the cane's trail (StartPlayer sets it up; BlendPlayerPose adds its points, DrawPlayer queues its ribbon)
    s32 trailEnabled;       // set, the trail ribbon is drawn
    AimBlendGrid* aimGrid;  // the aim grid TrackAimTargetObject and TrackAimTargetPoint blend
    f32 squarePressTime;    // the clock when Square was last pressed (-1 once an attack starts)
    s32 boundsPointCount;   // how many points boundsPoints holds
    Vec4 boundsPoints[3];   // the points the player's bounds are expanded over
    AimSpot* aimTarget;     // the aim spot aimed at (a hook too)
    HookSpot* swingHook;    // the hook reached for (PLAYER_CONTEXT_MODE_REACH, PLAYER_SUBSTATE_LEAP_TO_HOOK) or swung on (PLAYER_STATE_SWING); set by ChooseNearbyPlayerTarget and ChoosePlayerTargetByCost
    Climbable* climbable;   // the climbable reached for (PLAYER_SUBSTATE_LEAP_TO_CLIMB) or climbed (PLAYER_STATE_CLIMB); set by the two target choosers and GrabClimbable
    f32 climbablePos;       // the length along climbable where the player takes hold, kept nearest the cane while reaching (TrackAimTargetPoint); pathPos starts from it
    HookSpot* releasedHook; // the hook just let go: both target choosers skip it until the cane's tip is more than 50 from it (ForgetReleasedGrabTargets); cleared by PLAYER_CANE_MODE_REACH (SetPlayerCaneMode)
    Climbable* releasedClimbable; // the climbable just let go; ForgetReleasedGrabTargets clears it (when no hook is held in releasedHook) once its point nearest the cane's tip lies more than 50 from the origin of its frame; no chooser reads it; cleared by PLAYER_CANE_MODE_REACH
    f32 releasedClimbablePos; // the place on releasedClimbable, climbablePos on leaving PLAYER_STATE_CLIMB, then kept nearest the cane tip
    s32 pathFlipped;        // set, the player climbs climbable against its direction and his frame on it is turned about (ComputeClimbFrameAt): Climbable::climbFlip, or with none set where the climbable runs steeply down (SetPlayerState); PLAYER_SUBSTATE_CLIMB_TURN toggles it
    s32 state;              // its PlayerState (player_state.h)
    f32 stateStartTime;     // the time the state was entered
    s32 subState;           // its PlayerSubState
    f32 subStateStartTime;  // the time the sub-state was entered
    AnimationPlayer* stateAnimPlayer; // the animation player of the state's clip; the notifications it
                            // sends (OBJECT_NOTIFY_ANIMATION_MARKER, _LOOPED) are told from others by it, and an object
                            // set lets go of it when it ends (HandleCollectibleNotification)
    StateWalker* stateWalker; // the player's state walker
    f32 launchCheckTime;    // the clock when IsPlayerStuckInAir last looked; it looks once a second
    s32 caneMode;           // the PlayerCaneMode
    f32 caneModeStartTime;  // the clock when caneMode was set; a guard ignores the first 0.25 s of an attack (DeliverAgentAttackHits)
    AnimationPlayer* caneAnimPlayer; // the cane mode's animation player (SetPlayerCaneMode replaces it)
    s32 nextAttackAllowed;  // set by an attack animation's marker 0x143: Square may start the next attack of the combo; cleared on a change that is not a stance switch
    s32 jumpKind;           // which jump the player makes (-1 none, 0..4)
    s32 landHard;           // 1 makes the landing from PLAYER_STATE_AIR hard, -1 (set on entering it) decides by the time in the air (SetPlayerState); an entry queue sets it
    s32 pendingFlags;       // which deferred changes ApplyPendingPlayerStateRequest carries out
    s32 pendingState;       // the state of a pending change
    s32 pendingSubState;    // the sub-state of a pending change
    s32 pendingCaneMode;    // the PlayerCaneMode of a pending change
    s32 pendingJumpKind;    // the jump kind a pending change sets
    s32 airMomentumReleased; // clear, ControlPlayerInAir holds Sly's ground speed against a stick asking for less; set (a launch, the jump attack, Dive Collection, Cross released in JUMP, a stick not pushed full in 0.07 s or let go within 0.3 s), the stick's steer is taken as is and brakes him; cleared by a jump
    f32 airSteerSpeed;      // how fast the stick pushes Sly sideways in the air (StepPlayerInAir), set when a jump or launch starts
    s32 jumpStickPhase;     // a JumpStickPhase: where the jump's stick hold is
    f32 jumpStartTime;      // the time the jump started
    f32 stickFullTime;      // the time the stick reached full during the jump
    f32 stickReleaseTime;   // the time the stick came off full during the jump (StartPlayerJump, UpdatePlayerAir); never read
    u8 reserved6[4];
    f32 jumpPressTime;      // when Cross was pressed without a jump; the press still jumps within 0.1 s
    u8 reserved7[8];
    Vec4 steerDirection;    // the steer direction ControlPlayerInAir keeps
    f32 linkPushTime;       // the time the stick last pushed toward or away from the hook (ControlPlayerOnHook)
    s32 linkReturnState;    // the push sub-state (PLAYER_SUBSTATE_SWING_PUSH_TOWARD or _AWAY) held long enough to fall back to PLAYER_SUBSTATE_SWING, not taken again until the stick is let go; -1 for none (ControlPlayerOnHook)
    s32 linkReversed;       // set when the player swings facing against the hook's x axis (HookSpot::swingFacing, SetPlayerState): the heading and the kick are turned round
    ColliderAttachment* hookAttachment; // on catching a hook, SetPlayerState's attachment to the first collider above it that a spring moves: the body the hook hangs from, which the swing pulls (SolveHookSwingImpulse, ApplySwingToHookBody); 0 for a fixed hook
    Vec4 linkAcceleration;  // the swing's acceleration on the player (SwingPlayerOnHook, through SolveHookSwingImpulse when hookAttachment is set), applied by TurnPlayerTowardHook
    u8 reserved8[16];
    Vec4 linkForce;         // the force ApplySwingToHookBody hands the body of hookAttachment (SolveHookSwingImpulse's second row, beside linkAcceleration)
    Vec4 linkTorque;        // the torque handed with it
    Vec4 linkPoseOffset;    // armPartB's offset from the link pose on entering PLAYER_STATE_SWING, eased to zero (UpdateHookArmPose)
    Mat3 linkArmRotation;   // armPartB's rotation against the link pose, eased to identity (snapshotPoseFirst)
    Mat3 linkCaneRotation;  // the cane's, the same (snapshotPoseSecond)
    BlendItemSlot linkBlendItems[3]; // the toward, away and idle clips (links 0x157 to 0x159) and the
                            //        weights ControlPlayerOnHook gives them (CreateThreeEntryBlend)
    BlendAnimation* linkBlend; // the blend those weights go to
    f32 linkTowardRamp;     // eased to 1 pushing toward, 0 pushing away (ControlPlayerOnHook): splits the push weight between the toward and away clips
    f32 linkMoveRamp;       // eased to 1 while pushing, 0 while swinging free: the weight of the push clips against the idle one
    BaseObject* unreadLinkObjects[3]; // links 0x5B, 0x62 and 0x63 (g_playerObjectLinks); nothing reads them
    s32 contextMode;        // its PlayerContextMode, the Circle move it is doing (player_state.h)
    TargetCurve* targetCurve; // the curve the player sneaks along (FillPlayerPushRecord); its revealsPlayer set keeps him seen by agents (IsPlayerHiddenFromAgent)
    f32 targetCurvePos;     // the player's place along targetCurve
    TargetPoint* targetPoint; // the point he sneaks round; its revealsPlayer the same (IsPlayerHiddenFromAgent)
    f32 targetPointPlace;   // the place on the point at 0x23A8 (UpdatePlayerInAir)
    Barrel* heldObject;     // the barrel the player is in (PrunePlayerContacts, TestBarrelIgnoresContact)
    LeapTargetPoint* leapTarget; // the leap target point the player leaps to (ControlPlayerInAir)
    SpirePoint* spire;      // the spire leapt to (PLAYER_SUBSTATE_LEAP_TO_SPIRE) or stood on (PLAYER_CONTEXT_MODE_SPIRE), set by ChoosePlayerTargetByCost
    Rail* rail;             // the rail leapt to (PLAYER_SUBSTATE_LEAP_TO_RAIL) or ridden (PLAYER_CONTEXT_MODE_RAIL), set by ChoosePlayerTargetByCost
    f32 railTime;           // the curve time of the player's place on rail, kept nearest him (findNearestNearTime in ControlPlayerInContext and PinPlayerToSpireOrRail)
    f32 railDistance;       // the same place as a length along the rail: the end ramps and the foot probes measure from it (FitPlayerFootToRail)
    s32 railReversed;       // set while the player walks the rail against its direction (the stick's way, ControlPlayerInContext): his heading and the foot probes' offsets are turned round
    Vault* vault;           // the vault Sly opens in PLAYER_CONTEXT_MODE_VAULT (ChooseNearbyPlayerTarget, HandleVaultNotification)
    PlacedObject* cane;     // the cane (link 0x16F): the trail follows it, the tip hangs from it
    PlacedObject* caneTip;  // its tip (link 0x170): what reaches a hook and picks an attack's side
    PlacedObject* climbCane; // the cane on a climbable (link 0x173), swapped in for PLAYER_CANE_MODE_CLIMB and CLIMB_RELEASE [inference]
    s32 hurtExitMark;       // set to -1 on leaving PLAYER_STATE_HURT (SetPlayerState); never read
    Vec4 climbHandPoint;    // armPartA's point in pathIdleAnim, in the player's frame, x averaged with climbFootPoint's and y zeroed (CreatePlayerClimbBlend): where the player holds the path
    Vec4 climbFootPoint;    // footB's point in the same, likewise
    Vec4 pathPoseOffset;    // the hand point's gap from the climbable on grabbing (SetPlayerState), eased to zero each frame (ControlPlayerClimbing) so that the grab closes smoothly; PinPlayerToClimbable and AddPlayerObjectContacts add it
    f32 pathPos;            // the length along climbable the player climbs at (ControlPlayerClimbing moves it, StepPlayerClimbing and PinPlayerToClimbable place him there)
    f32 pathSpeed;          // the speed along it (CapturePlayerPose scales the path's direction by it)
    f32 pathSpeedEased;     // the climb's speed eased (g_pathSpeedEaseRate), signed by the way he faces; past g_pathTurnThreshold against it he turns round (ControlPlayerClimbing)
    s32 pathStickSide;      // a PathStickSide: the way along the climbable or rail the stick holds, kept until the stick lets go or pushes hard the other way (ControlPlayerClimbing, ControlPlayerInContext)
    f32 boundsRadius;       // the radius the bounds are expanded by around each point
    f32 caneModeEndTime;    // the clock time the cane's reach or strike ends (a pulled pickup arrives by then)
    MemberObject* memberGroup; // the member object (class 0x77) or member group (class 0x78) LoadPlayer finds or builds here (FindOrBuildMemberGroup), or 0; no code reads it back
    f32 spinTargetRate;     // the angular rate the spin approaches
    f32 spinRate;           // the angular rate
    f32 spinAngle;          // the spin angle
    Collider* containingCollider; // the liquid volume the player is in (message 10 names it, 11 releases it); UpdatePlayerWaterContact tests a water one
    TextureRenderObject* textureObject;
    Vec4U footstepCues[5];  // per walk clip, the two step points of its phase and their volumes (PlayFootstepSound): [0] the run and the context move, [1] the eight-way walk and the invisible sneak, [3] the sneak, [4] the reversed sneak; g_runFootstepCues, g_eightWayFootstepCues, g_unreadFootstepCues, g_sneakFootstepCues and g_reversedSneakFootstepCues at set-up (InitPlayer)
    ChainLink* tailChain;   // link 0x51; StartPlayer sets its iterations to 2, SetPlayerState its gravity (down when hurt, up in water): Sly's ringed tail, the chain links the levels hang under Sly (the developers name his tail's code as the fire slugs' and the van's raccoon tail's, the two other users of chain links)
    ChainLink* secondChain; // link 0x5A; SetPlayerState gives it the same gravity as tailChain on entering and leaving HURT
    s32 canDoubleJump;      // set by a jump, cleared by the double jump and the air moves
    f32 airEntryMark;       // set to F32_MAX on entering PLAYER_STATE_AIR (SetPlayerState); never read
    Collider* ledgeCollider; // the collider whose ledge the player holds
    u8 reserved9[12];
    u8 ledgeLocalPoint[0x10]; // filled by TransformPointBetweenFrames (PrunePlayerContacts)
    Vec4 ledgeOffset;       // the offset ComputeLedgeOffsetForContact gives
    Vec4 ledgeSlack;        // the difference that is eased back to zero
    Vec4 ledgeHandOffset;   // the offset subtracted after rotating by the pose matrix
    s32 ledgeKind;          // handed to ComputeLedgeOffsetForContact with ledgeFeature (UpdatePlayer)
    MeshFeature ledgeFeature; // the mesh feature of the ledge contact on the ledge's side (BodyContact::featureEnd0 or featureEnd1, UpdatePlayerInAir): a vertex, an edge or a face by ledgeKind
    PlacedObject* rigObject; // the object of link id 0x60 (g_playerObjectLinks); SetPlayerPartLayers calls its chooseActiveAttachments
    Attachment* rigSumPoseSource; // a child-sum pose source on rigObject (StartPlayer); the pointer is never read
    OwnerSnapshotAttachment* rigAttachment; // the matrix attachment on rigObject (StartPlayer); SetPlayerPartLayers sets its positionMode and the arms' and feet's
    OwnerSnapshotAttachment* armAttachmentA; // the matrix attachment on armPartA (StartPlayer); its offset follows the push while no cane mode is on
    OwnerSnapshotAttachment* armAttachmentB; // the same on armPartB
    OwnerSnapshotAttachment* footAttachmentA; // footA's matrix attachment (AddMatrixAttachment kind 7), on while PLAYER_PART_LAYER_FEET is set (SetPlayerPartLayers); also given to MeasurePlayerFootProbe and ProbePlayerFootGround with footProbeA
    OwnerSnapshotAttachment* footAttachmentB; // the same for footB, with footProbeB
    OwnerSnapshotAttachment* selfPoseSource; // the player's own pose source
    OwnerSnapshotAttachment* rigPoseSource; // the pose source on rigObject
    OwnerSnapshotAttachment* snapshotPoseFirst; // a snapshot pose source on armPartB
    OwnerSnapshotAttachment* snapshotPoseSecond; // a snapshot pose source on cane
    u8 reserved10[12];
    Vec4 poseOffset;        // an offset of the pose eased to zero (CapturePlayerPose)
    BlendItemSlot attackBlendA[2]; // the blend set up for PLAYER_CANE_MODE_ATTACK_A (AimPlayerCaneAttackAhead), with its animation
    Animation* attackAnimA; // the animation of PLAYER_CANE_MODE_ATTACK_A
    BlendItemSlot attackBlendB[2]; // PLAYER_CANE_MODE_ATTACK_B's
    Animation* attackAnimB; // the animation of PLAYER_CANE_MODE_ATTACK_B
    BlendItemSlot attackBlendAStanding[2]; // PLAYER_CANE_MODE_ATTACK_A_STANDING's
    s32 attackAnimAStanding; // the animation of PLAYER_CANE_MODE_ATTACK_A_STANDING
    BlendItemSlot attackBlendBStanding[2]; // PLAYER_CANE_MODE_ATTACK_B_STANDING's
    s32 attackAnimBStanding; // the animation of PLAYER_CANE_MODE_ATTACK_B_STANDING
    Animation* recoilAnimA; // the animation of PLAYER_CANE_MODE_RECOIL_A (SetPlayerCaneMode)
    Animation* recoilAnimB; // that of PLAYER_CANE_MODE_RECOIL_B
    Animation* diveAnim;    // link 0x105; SetPlayerState plays it in PLAYER_SUBSTATE_DIVE
    Animation* unusedDiveAnim; // link 0x106; SetPlayerState plays it in PLAYER_SUBSTATE_UNUSED_DIVE, which nothing enters
    Animation* jumpAttackAnim; // link 0x107; SetPlayerState plays it in PLAYER_SUBSTATE_JUMP_ATTACK
    Animation* unreadAnim;  // link 0x108; nothing reads it
    Animation* markerAnim;  // the animation whose markers state 8 reads (StepPlayerInAir) and whose marker 0x1BB UpdatePlayerInAir reads
    Animation* binocucomRaiseAnim; // link 0x109; SetPlayerState plays it on BINOCUCOM_RAISE, and its end queues BINOCUCOM_LOOK (HandlePlayerNotification); when it is null, ControlPlayer moves on after 0.5 s
    Animation* binocucomLowerAnim; // link 0x10A; the same for BINOCUCOM_LOWER, whose end queues standing (after 0.25 s when it is null)
    Animation* rollAnim;    // link 0x11A; SetPlayerState plays it in ROLL, ROLL_AIRBORNE and ROLL_END
    Collider* attackVolumes[5]; // by AttackVolume; the collider ApplyPlayerAttackHits reaches with in each attack
    s32 foundNodeCount;     // the number of foundNodes entries (ApplyPlayerAttackHits adds up to 32); cleared by the cane attacks (SetPlayerCaneMode)
    PlacedObject* foundNodes[32]; // the objects ApplyPlayerAttackHits's events reached, which DeliverObjectEvent skips
    BodyContact* queryContacts; // contacts ApplyPlayerAttackHits reads, then gives back to the world's pool
    CameraZone* forcedCameraZone; // the camera zone the player has forced on while sneaking or collecting a key (SetPlayerState); SetPlayerSneakPhase compares it with ownCameraZone
    CameraZone* ownCameraZone; // the record ResetPlayerCameraZone fills
    CameraZone* keyCollectedCameraZone; // link 0x169; on KEY_COLLECTED SetPlayerState makes it forcedCameraZone and forces it to state 1
    f32 poseStampTime;      // the last time the pose was stamped (CapturePlayerPose)
    s32 sneakPhase;         // a SneakPhase
    f32 sneakPhaseTime;     // the time the phase was set (SetPlayerSneakPhase); never read
    s32 cameraSpringMode;   // 0, 1 or 2: the camera's spring set
    Vec4 cameraLookPoint;   // the point the follow camera looks at in spring mode 2: ahead of the player along the sneak by sneakPeakWeight (UpdatePlayerInAir sets it)
    f32 sneakPeakWeight;    // the largest weight of the sneak's first or second slot in sneak phase 1 or 2 (UpdatePlayerContextAnimation); cleared by SetPlayerSneakPhase
    SoundLevelEntry* soundLevelEntry; // the pushed sound level
    s32 ringCount;          // the number of ring anchors (ResolvePlayerRingAnchors: 7)
    RingAnchor* ringAnchors; // the parts the shock and burn rings go around (g_playerRingAnchors)
    void (*pendingCallback)(Player* self); // set by SetPlayerCallback, taken and called once by RunPlayerCallback
    HitRequest lastHit;     // the last hit taken (ApplyHitToPlayer); its callback is called once
    s32 pulseActive;        // a Lucky Charm took a counted hit (ApplyHitToPlayer): Sly is immune to every hit but water and pits (IsPlayerImmuneToHit), which then cost nothing once RecoverPlayerFromHit has cleared hitCounted, and his outline pulses red (QueuePlayerEffectRingDraw); cleared pulseFadeDuration after he leaves PLAYER_STATE_HURT (UpdatePlayer)
    f32 pulseStartTime;     // the clock at that hit, the phase of the red pulse
    f32 pulseFadeStart;     // F32_MAX while hurt, the clock when PLAYER_STATE_HURT ended: the protection and the red fade from there (SetPlayerState)
    f32 pulseFadeDuration;  // 2 s (InitPlayer): how long the protection lasts after the hurt state; Mz. Ruby's fight sets its own
    KeyLock* keyLock;       // the key lock whose key scene the player plays (state 9, RunPlayerQueuedActivations)
    HitStamp hitStamps[8];  // the objects UpdatePlayerWaterContact hit and when

    s32 padSelectMode;      // a PathMoveMode (SetPlayerPadSelectMode)
    MemberObject* landingListener; // link 0x185; sent an empty message when the player lands from the air on the ground or in a sneak (SetPlayerState)
    MemberObject* perchLandingListener; // link 0x186; the same for a landing on a rail or a spire
    f32 outerFadeScale;     // 1.0 at set-up (InitPlayer)
    f32 innerFadeScale;     // 1.0 at set-up
    BaseObject* invisibilityObject; // link 0x18B; added to its parent on entering PLAYER_CONTEXT_MODE_INVISIBLE, removed on leaving PLAYER_STATE_CONTEXT: the invisibility's effect, an effect spawner (class 0x50) under Sly in every level that places him
    s32 hitCounted;         // set when a hit costs a charm or a life (ApplyHitToPlayer); RecoverPlayerFromHit takes the charm (FinishSwitchedCollider) and clears it; ContinueAfterPlayerKnockback, landing Sly on a target, takes the charm without clearing it
    f32 buttonPressTime;    // the time Cross was last pressed in PLAYER_STATE_HURT with a Lucky Charm (ControlPlayer)
    s32 pressArmed;         // set between the hurt clip's markers 0x15E and 0x15F: a Cross press within g_hurtRecoverPressWindow then runs the hit's callback at once (ControlPlayer)
    MeshMotion* savedHook;  // the hook (+0x3C8) put aside on entering state 13, given back on leaving it (SetPlayerState)
    EntryQueue* entryQueue; // the entry queue that drives it (BindEntryQueueToObject, UnbindEntryQueue)
    s32 slowMotionOn;       // set while the Slow power-up holds the game at g_slowTimeScale (UpdatePowerUps); without Perpetual Slow Motion cleared on landing (SetPlayerState) and on a jump in the air with Triangle up (ControlPlayer)
    f32 speedUpAmount;      // the Fast power-up's speed-up, 1 while Triangle is held, eased back to 0 (UpdatePowerUps)
    Animation* decoyAnim;   // link 0x153; SetPlayerState plays it in state DECOY; it sets the decoy out [inference: its script]
    Decoy* decoy;           // link 0x151, needed by POWER_UP_DECOY; entering state DECOY puts it under Sly, out of the world, for decoyAnim to set out [inference]; agents chase it (SetAgentDecoyTarget); the player hands it contacts (PrunePlayerContacts)
    Animation* stunAnim;    // link 0x154; SetPlayerState plays it in state STUN; in the levels a clip event of it starts the Stun's flash bang, the screen flash (class 0x91) under Sly
    f32 stunTime;           // when the stun was last turned on or off (SetStunActive); UpdatePowerUps ends the stun 3 seconds after it
    s32 stunActive;         // set while the stun is on (SetStunActive): guards keep their state and facing
    Animation* mineDropAnim; // link 0x155; SetPlayerState plays it in MINE_DROP
    Animation* mineDetonateAnim; // link 0x156; SetPlayerState plays it in MINE_DETONATE
    s32 targetMemoCount;    // how many targetMemo entries are used (up to 0x20)
    u8 reserved11[4];
    TargetMemo targetMemo[32]; // the places it has stood (RecordPlayerTargetMemo)
    union {
        Vec4 contactQuads[2]; // the two quads TossPlayerAtTarget copies from what ComputeTargetArc takes
        struct {
            BaseObject* touchedObject; // the object it touches (UpdatePlayerHurt, ContinueAfterPlayerKnockback)
            u8 reserved12[28];
        };
    };
    u8 reserved13[32];
    Vec4 savedVelocity;     // the velocity put aside by a request
    Vec4 savedSpin;         // the spin put aside by a request
    StepSequence* pendingCaption; // the conversation ReceivePlayerNode was handed, shown once the Binocucom is up (PLAYER_SUBSTATE_BINOCUCOM_LOOK)
    s32 binocucomBlocked;   // a bool script property: the Binocucom is lowered and cannot be raised, and L1 replays only a framed caption (ControlPlayer)
    s32 probeContactsDisabled; // set, the player adds no probe contacts
    BaseObject* penalizedTarget; // the spot Sly last left for the air (a hook, climbable, target curve or point, spire or rail; SetPlayerState), cleared when he leaves the air: AddRepeatTargetPenalty adds g_repeatTargetPenalty to it
    KeyLock* keyLockActivation; // a locked key lock Sly is to try (QueuePlayerWalkerActivation), taken by RunPlayerQueuedActivations
    Pickup* firstActivation; // QueuePlayerFirstActivation
    Pickup* secondActivation; // QueuePlayerSecondActivation
    u8 reserved14[4];
};

// Class 0x08: a character the AI drives (state machine, path, targets, attacks). The base of the
// guards (FlashlightGuard, ConeGuard), the bosses and the minigame creatures (Piranha, Chicken,
// BombRooster); its squad, alert and search fields serve the guards.
struct Agent : TurningCollider {
    GuardSquad* squad;      // the GuardSquad it belongs to, which holds the alert shared by its guards
    s32 state;              // its AgentState
    f32 stateTime;          // the clock when the state last changed
    s32 requestBits;        // bit 0 asks to change state to requestedState, bit 1 to end the second player
    s32 requestedState;     // the state ApplyPendingAgentChanges hands to ChangeAgentState (0 from SetAgentPatrolClip)
    PlacedObject* sightOrigin; // link 0x50 (g_agentStartLinks); when set, CanFlashlightGuardSeeTarget casts its sight rays from this object's position instead of its own
    ValueRange attackRange; // the distances it attacks a target at (0 to 300 at set-up; CanAgentAttackTarget)
    f32 attackCooldownMin;  // the shortest wait after an attack before the next
    f32 attackCooldownMax;  // the longest
    f32 nextAttackTime;     // the clock before which it does not attack (set on leaving AGENT_STATE_ATTACK)
    f32 attackAngleLimit;   // the widest bearing to a target it attacks, in radians
    Animation* patrolClip;  // link 0x194 (g_agentStartLinks) or SetAgentPatrolClip; its track for the guard is the patrol route and its object-callback events the patrol stops
    AnimationPlayer* patrolPlayer; // plays patrolClip in PATROL and IDLE, and a patrol stop's animation in PATROL_ACTION (PlayAgentPatrolStopAnimation); its attachments steer the guard (mode 5)
    IdObjectSlot stateClips[17]; // ids -1 at set-up (init)
    AnimationPlayer* statePlayer; // another (SeekAnimationPlayer, SetAnimationPlayerSpeed)
    s32 clipGroupCount;
    AgentClipGroup clipGroups[8];
    Animation* lastClip;    // the clip the state player last played
    f32 lastClipPhase;      // how far through lastClip it was
    IdObjectSlot secondaryClips[17]; // ids -1 at set-up (init); each a mesh the agent's mesh follows in that state (EnterAgentState)
    Collider* defaultSecondaryClip; // the first secondary clip StartAgent finds, followed in states without one
    u8 reserved1[4];
    Vec4 searchSpot;        // where its squad sends it to search (AssignGuardSquadSearchSpots)
    f32 searchHeading;      // its heading there
    f32 patrolResumeTime;   // the patrolClip time PATROL starts patrolPlayer at (the return's goal, or where a patrol stop was reached)
    f32 patrolSavedTime;    // patrolPlayer's time when PATROL was left for anything but IDLE; SetAgentPatrolClip sets the new clip's time nearest the guard
    f32 patrolSavedSpeed;   // patrolPlayer's speed then; 1 again on entering RETURN
    s32 patrolReturnMode;   // an AgentPatrolReturnMode, how RETURN picks its point on the patrol route (script property)
    s32 pathGraphId;        // the id of the point graph its paths are found on, -1 none (script property, SetAgentPathGraphId)
    PointGraphObject* pathGraph; // the point graph of pathGraphId (FindNearestObjectById), 0 for straight paths
    s32 pathCount;          // how many pathPoints are in use (2..16)
    s32 pathIndex;          // the path point it heads for; pathCount once every point is passed
    u8 reserved2[12];
    Vec4 pathPoints[16];    // the path from where it stood to snappedGoal (FindOwnerGraphPath fills them; BuildAgentPath writes a two-point path itself)
    Vec4 goalPoint;         // the last point SetAgentGoalPoint was given
    Vec4 snappedGoal;       // goalPoint snapped onto pathGraph, the end of the path; kept while pathValid is set
    s32 pathValid;          // set by BuildAgentPath; cleared when the goal moves more than g_agentGoalReplanDistance, the path graph changes, a leap starts or lands, or the guard unregisters
    f32 pathBuiltTime;      // the clock when BuildAgentPath last built the path; a valid path is built again after g_agentPathRebuildInterval
    s32 hitsLeft;           // the damaging hits it survives: a hit with hitsLeft above 0 hurts it (AGENT_STATE_HURT uses one up), one at 0 defeats it. A property (object_host_functions.cpp, offset 2664), 0 unless the level sets it, so by default one hit defeats a guard; HandleMurrayObjectEvent and DecrementMzRubyBossGauge also write it, and Muggshot's HURT gives one back
    s32 hurtSteers;         // set, in AGENT_STATE_HURT it steers with rates eased by the hurt clip's progress instead of StepTurningCollider (StepAgent)
    f32 fadeDelay;          // the wait after the defeat clip before it fades out (EnterAgentState, when fadesOut is set)
    PatrolStop* patrolStop; // the patrol stop patrolClip reached (OBJECT_NOTIFY_ANIMATION_OBJECT), whose animation PATROL_ACTION plays
    s32 attackPartCount;    // the number of attackParts (AddAgentAttackPart)
    AgentAttackPart attackParts[4]; // the parts of it whose contact hits (each with the hit kind it sends)
    BodyContact* attackContacts; // the contacts CollideAgentWithObject gathers; DeliverAgentAttackHits handles
                            // and frees them
    Vec4 launchVelocity;    // the velocity DeliverAgentAttackHits launches an object with
                            // (LaunchObjectWithAgentVelocity hands it on)
    s32 ignoresAttackGrace; // set, its attack parts hit the player even in the first AGENT_PLAYER_ATTACK_GRACE of the player's attack on it (DeliverAgentAttackHits)
    s32 hitClipCount;       // the number of hitClips entries (AddAgentHitClip)
    AgentHitClip hitClips[4]; // the clips particular attacks play as the hurt or defeat clip (HandleAgentObjectEvent)
    s32 hasMemberGroupId;   // set by SetAgentMemberGroupId: memberGroup is looked up by memberGroupId instead of gathered
    s32 memberGroupId;
    BaseObject* memberGroup; // the object of memberGroupId, or the member objects under the agent (FindOrBuildMemberGroup, PostLoadAgent); its spawner members make the hit effects (HandleAgentObjectEvent)
    s32 hasProjectilePoolId; // a flag (1 from SetAgentProjectilePoolId, tested by StartAgent)
    s32 projectilePoolId;
    ObjectPool* projectilePool; // the pool of objects it throws at its target (marker 0x1A5)
    s32 defeatedFlagIndex;  // its bit in the flag table, set when it is defeated so that it stays gone
    s32 usesStartPhase;     // set at set-up, cleared once ResetRootRestFrames has run
    f32 startPhase;         // the fraction of the clip a state-2 clip starts at
    s32 usesPitch;          // set when it faces with a pitch as well as a yaw
    f32 pitchAimLift;       // added to the height difference to its goal when it pitches toward a target (the pursuit states, FaceAgentAlongPath) [inference: aims at the target's body, not its feet]
    f32 pitch;              // the facing pitch
    u8 reserved3[8];
    f32 chaseTurnCoefficients[3]; // a quadratic in the distance to its goal that scales its turn blend while chasing; 1, 0, 0 at set-up
    u8 reserved4[4];
    s32 hasSecondaryTarget; // set to 1 with secondaryTarget (SetAgentSecondaryTarget)
    s32 repicksSecondaryTarget;
    PlacedObject* secondaryTarget;
    s32 secondaryTargetKey; // the id of the objects PickAgentSecondaryTarget picks from
    BaseObject* decoyTarget; // the decoy it goes after while the squad is not alerted [inference: the Decoy power-up]
    BaseObject* target;
    s32 coinDropCount;      // the coins it drops when defeated (CoinDropCount), COIN_DROP_ASSISTED at set-up, 0 none
    u8 reserved5[4];
    u8 coinDropOffset[0x10]; // where they drop from, in its own frame
    s32 coinDropKeepsCountdowns; // set, its drop does not advance the assist controller's countdowns
    Agent* copySource;      // the object CopyAgent copied it from, where its clips are looked up
    s32 followsClipMotion;  // set while the clip's own motion moves it
    s32 facingLocked;
    s32 facingHeld;         // set, IsAgentFacingBlocked reports facing blocked (no writer by name)
    s32 stateLocked;
    s32 stateForced;
    s32 loopBackArmed;
    s32 leapActive;         // set between the clip's markers 0x1AC and 0x1AD
    f32 leapSpan;           // the x distance of the leap in the clip's motion
    f32 leapDuration;       // the time the leap lasts in the clip
    ValueRange leapFractionRange; // the share of the leap's own length a leap covers (1 to 2.5 at set-up)
    f32 arrivalTime;        // the clock when the leap lands (0 when none)
    u8 reserved6[8];
    Vec4 hermiteEnd;        // the end point of the leap curve
    Vec4 hermiteEndVelocity; // the end velocity of the leap curve
    f32 pushTurnFraction;   // the share of the turn toward an object event's push it makes (1 at set-up, 0 for Murray)
    s32 fadesOut;           // set when state 11 fades the object out
    u32 requestsBlocked;    // set to refuse requests and object events
    s32 turnsToPush;        // 1 at set-up
    ValueRange tauntDelayRange; // the shortest and longest wait after the player is hit before it taunts
    f32 groundFriction;     // the friction of its ground contacts (ComputeAgentContactValue), 1.25 at set-up
    s32 bindingKey;         // the id its state player's extra target binding uses (-1 none)
    s32 bindingObject;      // the object that binding gives the state player
    f32 searchEndTime;      // the clock when it stops searching after its squad has (g_guardSearchTimeRange)
    f32 alertReactTime;     // FLT_MAX at set-up: the clock when it reacts to its squad's alert; now for the guard that saw the target, later for the others (g_guardAlertReactDelayRange)
    f32 tauntTime;          // the clock when it taunts (AGENT_STATE_TAUNT)
    f32 loseTargetTime;     // the clock when it gives the chase up after the alert ends (g_guardLoseTargetDelayRange)
    s32 contactsDisabled;   // set in states 11 and 16
    s32 alignsToFloor;      // set, UpdateAgent turns it to the floor's normal
    u8 reserved7[4];

    const AgentDescriptor* descriptor() const { return (const AgentDescriptor*)desc; }
};

struct Rat;
// 0x09, the flashlight guard: it sees only what its beam (a class 0x60 volume it aims,
// AimFlashlightBeam) takes in, or what comes close to it. The Binocucom labels the levels hang on
// these guards name the four flashlight guards and no other: H.P. Squidcraft, Vinnie the Pincher,
// Mojo Dupree and General Tso.
struct FlashlightGuard : Agent {
    s32 beamId;             // the id of its beam
    FlashlightBeam* beam;    // its beam, a class 0x60 volume whose scale it sets (1.0 calm, 1.3 searching or alerted)
    f32 reachRadius;        // outside the beam, it sees a target no further than this horizontally (300 at set-up)
    f32 reachHeight;        // and no further than this above or below (300)
    f32 closeRadius;        // the distance that counts as near, which only pushes the sneak sound level (2000)
    f32 closeHeight;        // the height difference that counts as near (300)
    s32 closeZoneId;        // the id of the zone that counts as near instead
    PlacedObject* closeZone; // the object of id closeZoneId, whose shape CanFlashlightGuardSeeTarget tests
    BaseObject* lookTarget; // the object of its look entry for the current state (EnterFlashlightGuardState), which the beam aims at while the squad is calm, searching or alerted (without a squad it aims ahead)
    AimAttachment* beamAim; // the attachment that aims the beam (AimFlashlightBeam)
    IdObjectSlot lookEntries[17]; // ids -1 at set-up (InitFlashlightGuard), resolved by ResolveFlashlightGuardObjects
    SoundLevelEntry* soundLevel; // a sound level (-0x14) pushed while the target is within closeRadius
    s32 searchLoopCount;    // the state clip's loops since it entered AGENT_STATE_SEARCH (HandleFlashlightGuardNotification, AnswerFlashlightGuardSearchPoll)
    s32 alwaysSees;         // set, CanFlashlightGuardSeeTarget reports the target seen at once
    s32 blinded;            // set, CanFlashlightGuardSeeTarget reports nothing seen
    s32 sightFlags;         // FlashlightSightFlag bits
    s32 excludedCount;
    IdObjectSlot excludedObjects[5]; // excludedCount of them, resolved by the start method (StartFlashlightGuard)
};

// FlashlightGuard::sightFlags (CanFlashlightGuardSeeTarget).
enum FlashlightSightFlag {
    FLASHLIGHT_SIGHT_FLAG_IGNORES_HIDING = 1,   // sees the player even while IsPlayerHiddenFromAgent
    FLASHLIGHT_SIGHT_FLAG_NO_LINE_OF_SIGHT = 2, // sees without testing for blockers on the way to the sight points
};

// 0x0A, the cone guard: a guard that sees all around up close and in a narrowing cone further out,
// with no test for anything in the way, and only while the target is on its leash: inside its zone,
// or within leashHeight and leashDistance of where it started (CanConeGuardSeeTarget). Once it has
// seen the target it keeps seeing it until the target leaves the leash, hiding or not. It keeps the
// agent's answer to the search poll, so its squad never searches (ChooseGuardSquadState). These are
// the guards without a flashlight: the Binocucom labels the levels hang on cone guards name the
// stationary guards (Thor McCracken, Mr. Shamus, Pyro O'Connor, Lil Bowen, Cletus, Gorgeous Lou,
// Inkspot Jackson, Paulie Shackles, Clarence Dupree, Nasty Charlotte, Marcel Woodfist, Pierre
// Flamenose, Kung Pao, Andre, Won Ton, Chow Mei) and the ghost rats (Rodentia Undeadius), never
// a flashlight guard. Sir Raleigh (RaleighBoss) is one. The fire slugs are cone guards too: the
// levels place four in Burning Rubber and nine in A Temporary Truce, each with a chain-link body
// (class 0x5E, the code of Sly's tail, as the developers say of the slugs), two bones and a
// burning contact hazard.
struct ConeGuard : Agent {
    f32 leashDistance;      // the furthest the target may be from its home
    f32 leashHeight;        // the greatest height difference to a target
    s32 zoneId;             // the id of the zone the target must be in
    PlacedObject* zone;   // the object of zoneId, whose shape replaces the leash's distance tests (CanConeGuardSeeTarget)
    f32 nearRange;          // the distance inside which the full angle holds
    f32 farRange;           // the distance beyond which a target is refused
    f32 farAngle;           // the widest bearing at farRange
    f32 nearAngle;          // the widest bearing at nearRange
    s32 sightZoneId;        // the id of the zone that skips the angle test
    PlacedObject* sightZone; // the object of sightZoneId: a target inside its shape is seen whatever its distance and bearing, still subject to the leash and to hiding
    union {
        struct {
            s32 engaged;    // set when the target was found free (CanConeGuardSeeTarget)
            s32 launched;   // set when an object pool launches it (LaunchChosenPoolObject): it then always sees
        };
        s64 engagedOrLaunched; // both, tested as one doubleword
    };
    s32 disabled;           // set, it sees nothing (CanConeGuardSeeTarget; a property, object_host_functions.cpp, offset 3136)
    u8 reserved[12];
};

typedef char check_ConeGuard[sizeof(ConeGuard) == 0xC50 ? 1 : -1];

// 0x0B, Sir Raleigh, the boss of episode 1 (MarkBossBeaten(1)): a cone guard that bounces after Sly
// over a ring of six platforms and, once his bounces run out, gives the chase up; he takes four
// hits, each moving him to his next phase (RaleighPhase, boss_stage.h).
struct RaleighBoss : ConeGuard {
    StateGraph* stateGraph; // the graph of his phase walker
    StateWalker* stateWalker; // his phase walker
    s32 phase;              // his RaleighPhase
    s32 bouncesLeft;        // 5 at each chase (8 when, outside phase 3, it starts within 300 of initialPos); at 0 he no longer sees Sly (CanRaleighBossSeeTarget) and gives the chase up [inference: deflated, open to the cane]
    BaseObject* returnObject; // link 0x2E7, found in the world: what he heads back to (AGENT_STATE_RETURN) unless disabled
    PlacedObject* platforms[6]; // the six platforms, which the contact-ignore test never ignores (TestRaleighBossIgnoresContactExceptPlatforms)
    PlacedObject* lastPlatform; // the platform he last landed on in RALEIGH_PHASE_3
    s32 phaseFlagIndices[4]; // a flag table bit per phase, set by its hit
    s32 phasesLeft;         // the hits still to land; no code reads it
    u8 reserved[12];
};

// 0x0C, Muggshot, the boss of episode 2 (MarkBossBeaten(2)): fires his two guns in three fights
// (MuggshotStage, boss_stage.h). A hurt never uses up a hit (EnterMuggshotBossState): the level's
// script ends each fight (AdvanceMuggshotBossPhase) and he retreats to the next [inference: when
// Sly has turned the mirrors' light on him, which burns him].
struct MuggshotBoss : Agent {
    s32 disabled;           // a script property, as ConeGuard::disabled: while set he does not go for Sly (CanMuggshotBossSeeTarget)
    u8 reserved[12];
    PlayerBlendItem blendItems[6]; // the six entries of his chase clip's blend (CreateSixEntryBlend)
    BlendAnimation* blendView;
    s32 footAInFirstRange;  // footA's blend entry was in its cycle's first range last frame (UpdateMuggshotBossState)
    s32 footBInFirstRange;  // the same for footB
    StateGraph* walkerGraph;
    StateWalker* walker;    // his stage walker (MuggshotStage keys); a script property
    BaseObject* returnObject; // a frame (class 0x73) the level's script sets: AGENT_STATE_RETURN heads for it
    ObjectPool* firstPool;  // Muggshot's first gun (link 0x440)
    ObjectPool* secondPool; // his second gun (link 0x441)
    s32 ringAnchorCount;    // the number of ringAnchors
    RingAnchor* ringAnchors; // the burn ring's anchors (a copy of g_muggshotBossRingAnchors)
    s32 phase;              // the fights ended (AdvanceMuggshotBossPhase)
    s32 burning;            // set between his clip's markers MUGGSHOT_MARKER_BURN_ON and _OFF: the burn ring is drawn
    Animation* phaseEndClips[3]; // the clip of each fight's end state (g_muggshotBossClipIds, ResolveAgentClip)
    s32 pendingWalkerTarget; // the walker key to go to when state 16 ends
    Vec4 launchPoint;       // where his guns aim: the target a lead time ahead (UpdateMuggshotBossState)
};

// 0x0D, the Panda King, the boss of episode 4 (MarkBossBeaten(4)): each hit lowers his power meter;
// none of his attacks is in this class's code [inference: the agent's attack state with the clips
// the level gives it, and the level's script]. While the script has given him hit animations, a
// hit only counts, lowers the meter and plays one (HandlePandaKingBossObjectEvent); without them a
// hit goes the agent's way (hurt, or defeated at no hits left).
struct PandaKingBoss : Agent {
    s32 hitCount;           // one more for each hit he takes with hit animations set; no C reads it, but it is script property 0x18E (read and set), so the level script can
    Animation* hitAnimation; // the hit animations the script gives (SetPandaKingBossValues): the default, and a cane hit's in an A swing (PLAYER_CANE_MODE_ATTACK_A, _A_STANDING) or with no player
    Animation* altHitAnimation; // a cane hit's in any other cane mode (the B swings)
    Animation* thirdHitAnimation; // the jump attack's
    AnimationPlayer* hitPlayer; // the animation player of the hit it plays, stopped and cleared once its speed is 0 (UpdatePandaKingBoss)
    s32 seesTarget;         // set by the level's script (property 0x48E); his sight test (CanPandaKingBossSeeTarget) gives it
    u8 reserved[8];
};

// 0x0E, Murray, Sly's partner: the levels place him (as id 7, OBJECT_ID_PARTNER) in his four
// levels, Murray's Big Gamble, The King of the Hill, At the Dog Track and A Desperate Race. The
// friendly character a turret covers (Turret, StartTurret finds it as OBJECT_ID_PARTNER). The
// level's script gives it a frame to go to (stateTarget) and the objects to be dealt with there
// (objects); its sight test is whether any of them is left (HasAttachedSeekingTarget), so its
// squad is alerted and it heads for the frame (CHASE, FACE_TARGET) only while one is, and
// otherwise it goes back to its walk target
// (RETURN). It never attacks. A hit defeats it unless Sly wears a lucky charm and the hit was not
// the turret's own shot, and a marker of its state clip costs the player a life
// (SEEK_MARKER_LOSE_LIFE, HandleMurrayNotification).
struct Murray : Agent {
    s32 objectCount;        // the number of objects (AddMurrayObject)
    Agent* objects[4];      // the objects to be dealt with at stateTarget (a script built-in adds them)
    BaseObject* walkTarget; // a frame (class 0x73) RETURN heads for and IDLE faces along (script property)
    BaseObject* stateTarget; // a frame (class 0x73) CHASE heads for and FACE_TARGET faces along (script property); dropped once no object is left (HasAttachedSeekingTarget) and on entering RETURN
    Turret* partner;        // the turret that covers it (StartTurret); leaving HURT calls its finishHit
    s32 hitKind;            // the HitKind of the last hit it took (ApplyHitToMurray): HIT_KIND_SINK picks the alternate clips
    s32 hitByTurretShot;    // set when the last hit was a HIT_KIND_KNOCKBACK from the partner's pool
    Animation* defeatClip;  // clip 0x16C
    Animation* hurtClip;    // clip 0x16D
    Animation* defeatClipSink; // clip 0x16A, the defeat clip after a HIT_KIND_SINK
    Animation* hurtClipSink; // clip 0x16B, the hurt clip after a HIT_KIND_SINK
    u8 reserved[8];
};

// 0x0F, a piranha of Piranha Lake, the one level that holds them (twelve).
struct Piranha : Agent {
    LiquidVolume* liquid; // the liquid volume it rides (Piranha Lake's water: the class's only level), from
                            // OBJECT_NOTIFY_CONTACT_BEGAN/_ENDED; it swims only while set (StepPiranha)
    SpawnPoint* node; // the spawn point it came out of, one of the swamp skiff's (class 0x44, SpawnPiranhaAtRandomNode)
    s32 nearCollider;       // set within 1100 of the active collider on the ground, cleared past 2000 (CanPiranhaSeeTarget)
    u8 reserved[4];
};

// 0x10, the chicken hunt agent: the base of the chicken (0x11) and the bomb rooster (0x12) of Down
// Home Cooking's chicken hunt. It adds only a link into the world's list of them
// (World::chickenHuntAgents: RegisterChickenHuntAgent, UnregisterChickenHuntAgent), which the
// chickens' fleeing (UpdateChickenFleeGoal) and the roosters' chain of blasts
// (ChooseBombRoosterState) walk.
struct ChickenHuntAgent : Agent {
    AgentListLink listLink;        // its link in World::chickenHuntAgents
    u8 reserved[8];
};

// 0x11, a chicken of the chicken hunt (Down Home Cooking): flees Sly, and each one caught adds to
// the hunt's count (EnterChickenState).
struct Chicken : ChickenHuntAgent {
    s32 targetNear;         // latched when the target is near and ahead of it
    s32 gaugeValue;         // 1 at set-up
    ChickenHuntSpawn* slot; // the spawn it came out of, until it starts to run
    s32 number;             // its place in the order the agents started
};

// 0x12, a bomb rooster of the chicken hunt: released in pairs, it blows up on touching Sly or
// another rooster (ChooseBombRoosterState).
struct BombRooster : ChickenHuntAgent {
    ChickenHuntSpawn* slot; // the spawn it came out of, until it starts to run
    f32 runSpeed;           // the speed its running clip plays at, the manager's roosterRunSpeed when it was released (EnterBombRoosterState)
    u8 reserved[8];
};

// An entry of Mz. Ruby's table at 0xC6C (AddMzRubyBossSyncedPlayer adds one): an animation player
// and the number of beats its animation spans, whose speed SyncMzRubyBossPlayersToBeat keeps on
// her beat.
struct BeatSyncedPlayer {
    AnimationPlayer* player;
    s32 beats;
};

// 0x13, Mz. Ruby, the boss of episode 3 (MarkBossBeaten(3)): counts beats at a tempo
// (UpdateMzRubyBoss) and sends notes to arrive on them, for her dodge collider to judge Sly's
// presses against (JudgeMzRubyDodgeInput); her fight's stages are MzRubyStage (boss_stage.h).
struct MzRubyBoss : Agent {
    Animation* noteClips[4]; // the clip she casts each note with, by MzRubyNote (g_mzRubyBossNoteClipIds)
    Animation* castClip;    // the clip of the note just scheduled, played on her next attack in a cast stage
    ObjectPool* notePools[4]; // the pools of note projectiles, by MzRubyNote (links 0x4E7 to 0x4EA)
    MzRubyTimeline* pendingTimeline; // the timeline to start when the beat clock restarts
    MzRubyTimeline* timeline; // the timeline she runs (EndMzRubyBossTimeline)
    MzRubyDodgeCollider* dodgeCollider; // the active dodge collider (HandleMzRubyDodgeColliderActivation sets it)
    s32 castNote;           // the MzRubyNote just scheduled
    f32 castTime;           // the clock when it was scheduled
    BaseObject* faceObject; // a frame (class 0x73) the level's script sets: she goes to it in states 12 and 13 and, in the intro and after a hit, faces along it
    s32 callShown;          // set while her call is shown (MZ_RUBY_TIMELINE_CALL_START to CALL_END); no reader
    StateGraph* walkerGraph; // the graph of her stage walker
    StateWalker* walker;    // her stage walker (MzRubyStage); a script property
    u8 reserved1[4];
    s32 tempo;              // the tempo in beats a minute (SetMzRubyBossTempo)
    s32 responseDelayBeats; // the beats from a note to the press that answers it (SetMzRubyBossResponseDelay)
    f32 responseDelaySeconds; // the same in seconds: the note's flight time
    s32 syncedPlayerCount;  // the number of syncedPlayers (AddMzRubyBossSyncedPlayer)
    BeatSyncedPlayer* syncedPlayers; // a 0x400-byte table of animation players kept on the beat (init)
    s32 bar;                // the bars counted (four beats each)
    s32 beat;               // the beats counted
    s32 beatInBar;          // the beat in the bar, 0 to 3
    f32 barPosition;        // the position in the bar, in beats
    f32 lastBeatTime;       // the time of the last beat
    f32 nextBeatTime;       // the time of the next beat
    f32 beatLength;         // the beat length in use, in seconds
    f32 pendingBeatLength;  // the beat length set, 60 over the tempo (taken at the bar)
    u8 reserved2[4];
    s32 slamGate;           // its MzRubySlamGate
    s32 ringAnchorCount;    // the number of ringAnchors
    RingAnchor* ringAnchors; // the burn ring's anchors (a copy of g_mzRubyBossRingAnchors)
};

// HoverBlaster::state [inference: the names, from what each state does].
enum HoverBlasterState {
    HOVER_BLASTER_STATE_PARKED = 0,    // still and not hittable: Cross while steered (when parkable), or at start when parkable and Sly is in the level
    HOVER_BLASTER_STATE_STEERED = 1,   // Sly steers it with the sticks; the only state a hit lands in
    HOVER_BLASTER_STATE_HIT = 2,       // hit while Sly has a lucky charm: it only blends red
    HOVER_BLASTER_STATE_THROWN = 3,    // hit without a charm: Sly is put back in the world and knocked away
};

// The hover blaster's state walker keys.
enum HoverBlasterKey {
    HOVER_BLASTER_KEY_PARK = 0x351,   // HOVER_BLASTER_STATE_PARKED's target
    HOVER_BLASTER_KEY_STAND = 0x352,  // HOVER_BLASTER_STATE_STEERED's target, and where it stands while steered
    HOVER_BLASTER_KEY_AIMED = 0x353,  // steered, the right stick pushed about the way it faces [inference: its clip fires]
    HOVER_BLASTER_KEY_HIT = 0x354,    // HOVER_BLASTER_STATE_HIT's (teleported to)
    HOVER_BLASTER_KEY_THROWN = 0x355, // HOVER_BLASTER_STATE_THROWN's (teleported to)
};

// Class 0x14 (hover_blaster.cpp), the hover blaster Sly drives in A Ghastly Voyage and
// Rapid Fire Assault (the levels that hold it, besides the hubs where it is parked; Sly rides
// inside it (playerFrameObject) and steers it with both sticks, the left moving it (up to 800
// units a second, headingVelocity) and the right turning it to face the stick and, once it faces
// within 0.5 radians, sending its walker to
// HOVER_BLASTER_KEY_AIMED (whose clip fires [inference]), the job's controls; the submarine
// (0x15) and the hacking avatar (0x1D) are the game's other twin-stick vehicles). A turning
// collider whose color blends to red while it is hit: with a Lucky Charm it only flashes, without
// one Sly is thrown out of it. Cross parks it when it is parkable. Formerly named
// TintBlendCollider. state: HoverBlasterState.
struct HoverBlaster : TurningCollider {
    s32 state;              // the state SetHoverBlasterState sets (HOVER_BLASTER_STATE_*)
    f32 stateTime;          // the clock when it last changed (SetHoverBlasterState); never read
    s32 tinted;             // set while its color is blended
    f32 tintStartTime;      // the clock when it was last hit
    f32 tintFadeTime;       // the clock when the hit state ended (FLT_MAX while in it)
    u8 reserved[4];
    s32 pressArmed;         // set by message 0x15E, cleared by 0x15F
    s32 parkable;           // with Sly in the level it starts parked and Cross parks it
    BodyContact* heldContacts; // the contacts with parts of a part mode (ExtractContactsByPartMode)
    PlacedObject* playerFrameObject; // link 0x34E; the object whose frame the player takes
    PlacedObject* primaryPart; // link 0x60; the part moved by springs
    OwnerSnapshotAttachment* primaryPartAttachment; // its matrix attachment (StartHoverBlaster)
    PlacedObject* secondaryPart; // link 0x50
    OwnerSnapshotAttachment* secondaryPartAttachment;
    StateGraph* walkerGraph;
    StateWalker* walker;    // a handle (SetStateWalkerTarget, TeleportStateWalker take it)
};
typedef char check_HoverBlaster[sizeof(HoverBlaster) == 0x760 ? 1 : -1];

// Class 0x15 (chest_hunt.cpp), the submarine Sly drives in Treasure in the Depths, its only
// level: the left stick moves it (SUBMARINE_MOVE_STICK_THRESHOLD), the right aims (and fires
// [inference]) past SUBMARINE_AIM_STICK_THRESHOLD; it starts with its start animation and leaves
// the level with its exit animation once the hunt is done. Formerly named WalkerCollider.
struct Submarine : SwitchedCollider {
    s32 state;              // its SubmarineState, -1 at set-up
    s32 aimState;           // its SubmarineAimState, -1 at set-up
    f32 heading;            // the heading of the left stick
    f32 stickLength;        // how far the left stick is pushed
    f32 aimHeading;         // the heading of the second stick
    f32 aimLength;          // how far the second stick is pushed
    f32 speedScale;         // the scale of the stick length in the move offset
    u8 reserved1[4];
    Vec4 moveOffset;        // the offset ControlSubmarine computes from the heading (ComputePolarOffset)
    StateGraph* stateGraph; // the graph of the state walker
    StateWalker* stateWalker; // the walker that follows the state
    s32* stateSound;        // the sound of the state
    PlacedObject* aimedPart; // link 0x291; ControlSubmarine turns it toward aimHeading
    StateGraph* aimStateGraph; // the graph of the aim state walker
    StateWalker* aimStateWalker; // the walker that follows the aim state
    s32* aimStateSound;     // the sound of the aim state
    EffectSpawner* stopSpawnerA; // link 0x297; the effect spawner a message of code 0x295 turns off (with sound 0x152)
    EffectSpawner* stopSpawnerB; // link 0x298; the same for code 0x296
    BaseObject* spawnerScope; // link 0x299; the object StartSubmarine gathers the effect spawners (id 0x50) under
    s32 spawnerCount;       // how many effect spawners spawners holds
    EffectSpawner* spawners[3]; // the effect spawners gathered at start
    ChestHuntManager* controller; // the chest hunt manager watching it (ResolveChestHuntManagerLinks); without one StartSubmarine turns it off
    Animation* exitAnimation; // link 0x29B; played on entering state 3, which begins the level exit
    Animation* startAnimation; // link 0x29A; played on entering state 2, the state it starts in
    AnimationPlayer* stateAnimPlayer; // the animation player of the state
    s32 stateAnimDone;      // set when the state's animation finished
    u8 reserved2[4];
};

typedef char check_Submarine[sizeof(Submarine) == 0x690 ? 1 : -1];

// Class 0x16, the turret: a fixed launcher aimed through the Binocucom's turret sight (the only user
// of BINOCUCOM_STATE_TURRET_SIGHT), controlled by the player while it is the active switched
// collider. It pushes the target camera in its cameraMode (1 at set-up; in mode 2 the camera is held
// within its yaw and pitch ranges); the modes 1 and 2 it uses take their Up from the pause menu's
// "Turrets" choice (GAME_OPTION_INVERT_TURRET), which class 0x1A (TurretVan, the van's roof turret)
// also reads. Each control step it aims its pool at what the sight's ray hits (AimTurret); Cross or
// Square walks its state graph to the fire key (FireTurret), whose animation's launch marker
// launches the pool's chosen shot (HandleTurretNotification). The reticle turns red on the player
// or Murray (class 0x0E), yellow on a guard. It stands for the agent it covers (target,
// agent; OBJECT_ID_PARTNER in its nearest group level), else the player: while the object it
// stands for is hurt, up to 8 other agents not defeated taunt (UpdateTurret). A robo-falcon
// that hunts the active collider hunts the object a turret stands for instead
// (UpdateRoboFalcon). [inference: the blasting stations of Murray's Big Gamble and The King
// of the Hill, where Sly covers Murray (class 0x0E, whose route the level gives, and whom
// a stray shot hurts: the red reticle); with no agent, Carmelita's shock pistol in A Temporary
// Truce, covering Sly, whom an entry queue (a scripted sequence) drives while ControlTurret
// runs his control with an empty pad]
struct Turret : SwitchedCollider {
    StateGraph* stateGraph; // the graph of the walker
    StateWalker* stateWalker; // the walker on stateGraph (StartTurret)
    ObjectPool* pool;       // the pool it chooses from (IsTurretSightCandidate, FireTurret)
    s32 cameraAnchor;       // the object the camera's target controller is anchored on while it is switched on (HandleTurretActivation)
    SwitchedCollider* target; // the object this collider stands for
    Agent* agent;           // the agent found for it
    s32 pressArmed;         // set by message 0x15E of its agent's state player, cleared by 0x15F (HandleTurretNotification), as the other switched colliders' flag; never read
    u8 reserved[4];
    s32 useOwnRotation;     // nonzero, the camera takes its rotation when it is switched on (HandleTurretActivation)
    s32 lookFromKeptObject; // nonzero, the camera looks from the kept object (DeactivateTargetCameraController)
    s32 linkedCount;        // how many linked objects there are
    BaseObject** linkedObjects; // the objects the ids resolve to
    s32* linkedIds;         // the ids of the linked objects
    s32 cameraMode;         // the mode pushed on the camera's target controller while it is switched on (PushStackValue; UpdateTargetCameraController's switch); 1 at set-up
    f32 baseYaw;            // the angles VectorToAngles takes from the matrix at 0x110 at start; the camera's yaw and pitch are kept within the ranges below around them (UpdateTargetCameraController)
    f32 basePitch;
    f32 pitchMin;           // -0.7 at set-up; with pitchMax, a ValueRange
    f32 pitchMax;           // 0.7 at set-up
    f32 yawMin;             // -1.5 at set-up; with yawMax, a ValueRange
    f32 yawMax;             // 1.5 at set-up
};

// The vault's reaction groups (Vault::reactionGroups): the lines played as the level's clue
// bottles are found (HandleVaultNotification) [inference: Bentley's lines on the radio].
enum VaultReaction {
    VAULT_REACTION_NONE = -1,
    VAULT_REACTION_UNDER_HALF = 0,
    VAULT_REACTION_UNDER_80_PERCENT = 1,
    VAULT_REACTION_MOST = 2,
    VAULT_REACTION_ONE_LEFT = 3,
    VAULT_REACTION_ALL_FOUND = 4,
    VAULT_REACTION_LAST_VAULT_LOCKED = 5,   // every bottle found, but IsLastVaultLocked
};

// One of a vault's three dials: its object, the object that shows its digit, and the walker
// whose key (0x390 + digit) is the digit it is set to.
struct VaultDial { s32 owner; BaseObject* object; StateWalker* walker; };

// Class 0x17: a level's vault, a safe with a three-digit combination lock. It opens when the
// clue bottles of the level are all found and Sly dials the combination, and gives a reward
// (VaultReward): the police file in Paris, the episode's blueprints for its third vault, else
// the next Thievius Raccoonus page.
struct Vault : SwitchedCollider {
    s32 stateGraph;         // the graph of the walker
    StateWalker* stateWalker; // a handle (CreateStateWalker)
    BaseObject* useObject;  // the object Sly uses the vault from (link 0x37C, vault.cpp; ChooseNearbyPlayerTarget)
    VaultDial dials[3];     // StartVaultDial sets each up
    s32 combination;        // the three-digit combination, hundreds first, the dials are compared with
    s32 extraId;            // the link id of the extra object
    StepSequence* extraObject; // the extra object's sequence, queued on every activation (HandleVaultActivation)
    s32 triggerId;          // the link id of the trigger object
    BaseObject* triggerObject; // the object that announces the player's step
    s32 seatsPlayer;        // set, the trigger object's message 12 puts Sly at the vault (PLAYER_CONTEXT_MODE_VAULT) instead of playing a reaction line (HandleVaultNotification)
    VaultReactionGroup reactionGroups[6]; // the lines played as bottles are found (VaultReaction)
    s32 reward;             // the VaultReward bit it gives, 0 for none
    s32 rewardIndex;        // the index of reward in g_vaultRewardTable, -1 for none
    StepSequence* rewardSequences[28]; // the sequence played for each reward of g_vaultRewardTable (links of g_vaultLinks)
    s32 queueCount;         // how many objects are queued
    StepSequence* queue[1]; // the queued objects, run one at a time
    u8 reserved[32];
};

// 0x18, the swamp skiff of Piranha Lake: driven with the stick, it fires its flamethrower (Cross
// or Square) with a shot of fuel from a caught piranha to light the tiki torches within the time
// limit.
struct SwampSkiff : SwitchedCollider {
    StateGraph* carryGraph;
    StateWalker* carryWalker; // a handle (CreateStateWalker)
    f32 heading;            // the heading it is driven along
    f32 lastGroundTime;     // the clock when it last had a floor contact
    f32 push;               // the stick's push times pushStrength (ControlSwampSkiff)
    f32 pushStrength;
    f32 topSpeed;
    u8 reserved1[4];
    Vec4 groundNormal;
    PlacedObject* runOverZone; // link 0x3DD: the shape a piranha inside of, while it is attached,
                            //       is run over and gives a fuel shot (UpdatePiranha)
    LiquidVolume* liquid; // the liquid volume it floats on (Piranha Lake's water: the class's only level),
                            //       from OBJECT_NOTIFY_CONTACT_BEGAN/_ENDED; it sets the afloat speeds
    BaseObject* unreadUnattachedLink; // link 0x3DE, searched among unattached objects too (g_swampSkiffStartLinks); never read
    BaseObject* groundProbes[4]; // the four objects whose floor UpdateSwampSkiff samples
    PlacedObject* poseObject;
    BaseObject* restTarget; // the pose source's target when nothing is carried
    AimAttachment* poseSource;
    EffectSpawner* carrier; // the flamethrower, an effect spawner [inference: its record's member
                            //       (+0x2D0, +0x18C) is pointed at the torch it aims at (ControlSwampSkiff)]
    BaseObject* unreadLink; // link 0x3F0 (g_swampSkiffStartLinks); never read
    PointObject* carryNode; // the point FindUnlitTorchAhead measures from (its world position and pos)
    TikiTorch* targetTorch; // the unlit torch ahead it aims its flamethrower at (FindUnlitTorchAhead)
    RecordMember* freeFlameMember; // the flamethrower record's member while it fires at no torch (ControlSwampSkiff)
    s32 fuelShots;          // one per piranha caught (UpdatePiranha), at most g_swampSkiffMaxFuelShots
    s32 litTorchCount;      // the torches lit, which g_minigameCountCaption shows
    s32 torchCount;         // one per tiki torch (StartTikiTorch)
    f32 timeLimit;          // 120 seconds at setup
    f32 fireTime;           // the clock of the last shot (ControlSwampSkiff)
    s32 piranhaCount;
    Piranha** piranhas;     // piranhaCount of them
    f32 nextPiranhaSpawnTime; // when the next piranha spawns (SpawnPiranhaAtRandomNode)
    ObjectList freeSpawnNodes; // the piranhas' free spawn points (class 0x44); link offset 0x568 (init); filled by the start method
    ObjectList usedSpawnNodes; // the spawn points in use; link offset 0x568 (init)
    StateGraph* stageGraph;
    StateWalker* stageWalker; // its stage walker (SwampSkiffStage)
    u8 reserved4[4];
};

// A zone marker (PathMarker of kind 1) as a path follower inside it reads it (activeZone): the grip,
// the top speed and the two emitters it uses in place of the follower's own.
struct PathEmitters {
    u8 reserved[0x18];
    f32 grip;               // the grip a path follower using them has in place of its own grip (StepPathFollower)
    f32 maxSpeed;           // the most pace a path follower using them may have (ControlPathFollower)
    BaseObject* firstEmitter; // the object the wheels hand their particles to as a spawn message (its message receiver, EmitPathFollowerWheelParticles)
    BaseObject* secondEmitter;
};

struct PathFollower : SwitchedCollider {
    f32 frontWheelRadius;   // the radius of the front wheels
    f32 rearWheelRadius;    // the radius of the rear wheels
    f32 maxSpeed;           // the top speed
    f32 sideLimit;          // the furthest it keeps from the path's center line
    Vec4 paceBlendCurve;    // x, y, z the blend's curve over the entry's clock (ResetPathFollower)
    union {
        u8 blendEnds[0x40]; // InitPathFollower copies them from g_pathFollowerDefaultBlendEnds
        struct {
            u8 firstEnd[0x10]; // the blend's first end (ResetPathFollower)
            ValueRange firstRange; // its range
            u8 reserved1[8];
            u8 secondEnd[0x10]; // the second end
            ValueRange secondRange; // its range
            u8 reserved2[8];
        };
    };
    union {
        struct {
            f32 paceCurveA;
            f32 paceCurveB;
            f32 paceCurveC;
            u8 reserved3[4];
        };
        u8 blendedEnd[0x10]; // the blend of the two ends
    };
    ValueRange paceRange;   // the blend of the two ranges
    u8 reserved4[8];
    PlacedObject* bodyObject; // drawn with this one's scale (DrawPathFollower)
    f32 targetHeading;      // the heading it steers to
    f32 targetSpeed;        // divided by frontWheelRadius or rearWheelRadius into the wheels' turnRate (SteerPathFollower); 0 in UpdatePathFollower
    f32 steerAngle;         // eased by SteerPathFollower
    s32 contactStamp;       // the contact generation; a wheel stamped with it touched this step
    u8 reserved5[12];
    FollowerObjectSlot wheels[4]; // the four wheels
    PathCurveObject* path;  // the path it follows (SetPathFollowerPath)
    f32 pathLength;         // the path's length
    f32 pathTime;           // the time it samples the path at (RecomputeTurretVan)
    f32 pathDistance;       // the distance along the path
    f32 sideOffset;         // the signed distance from the path's center line
    f32 sideTarget;         // the side offset it aims at
    PathCurveObject* sidePath; // the curve it keeps its side offset on (AdvancePathFollowerAlongPath)
    f32 sidePathTime;       // the time on sidePath found nearest (AdvancePathFollowerAlongPath)
    f32 uprightTime;        // the clock when it last stood upright
    f32 nitroTime;          // the clock when it last used a nitro (UseNitro); its boost lasts g_nitroBoostTime
    s32 nitros;             // the nitros it holds, at most 99 (NitroPickup adds them, UseNitro spends them)
    f32 pace;               // the share of the top speed it keeps
    f32 paceTarget;
    f32 paceChangeTime;     // the clock when the pace target is chosen again
    f32 grip;
    f32 pushedTime;         // -10.0 at reset (ResetPathFollower)
    s32 markerCount;        // the number of markers in use
    PathMarker markers[16]; // markerCount of them
    PathMarker* firstMarker; // the first object marker
    PathMarker* currentMarker; // the current one
    PathEmitters* activeZone; // the emitters it uses in place of firstEmitter and secondEmitter, none for those (EmitPathFollowerWheelParticles)
    s32 lap;
    s32 lapCount;           // the number of laps
    s32 place;              // its place among the followers
    s32 placeCount;         // the number of followers when place was counted
    f32 placeChangeTime;    // -10.0 at reset (ResetPathFollower)
    EffectSpawner* nitroEffect; // linked by id (link flags 0x22); started on each nitro (UseNitro), its rate faded out over the boost and stopped at 0 (EmitPathFollowerWheelParticles) [inference: the boost's flame, an effect spawner by the 0x334 rate factor]
    BaseObject* firstEmitter; // the wheels' first emitter (EmitPathFollowerWheelParticles)
    BaseObject* secondEmitter; // the second
    u8 reserved6[8];
    PlacedObject* frontBeam; // DrawPathFollower draws a quad for each of these two
    PlacedObject* rearBeam;
    s32 kind;               // 0, 1 or 2
    s32 mode;               // 0 idle, 1 follows the path itself, 2 the player's pad
    f32 modeTime;           // the clock when the mode was set (SetPathFollowerMode); never read
    u8 reserved7[8];
    StateGraph* walkerGraph; // the graph walker is made on
    StateWalker* walker;
    Collider* contactMesh;  // the mesh object CollidePathFollowerWithObject tests the other against
    s32 pushedCount;        // the objects in pushed (ProcessPathFollowerContacts)
    Collider* pushed[8];    // the objects its contacts pushed, each once (ProcessPathFollowerContacts)
    BodyContact* contacts;  // the contacts to process, given back to the world's pool (ProcessPathFollowerContacts)
    Agent* partner;         // the class 0x104 object it hands effects to
    u8 slideSound[0x4];
    u8 engineSoundB[0x4];
    u8 engineSoundA[0x4];
    u8 spareSound[4];
    f32 slidePitchOffset;
    f32 engineBPitchOffset;
    f32 engineAPitchOffset;
    f32 spareSoundPitchOffset; // set to the three sounds' pitch offset; nothing reads it [inference: a fourth sound slot, spareSound, never started]
    f32 drive;              // the input UpdatePathFollowerSound's curves weigh (UpdatePathFollowerSound)
    f32 soundSpeed;         // the speed it ramps towards the forward speed's share (UpdatePathFollowerSound)
    u8 reserved9[12];
};

// Class 0x1A (turret_van.cpp), the Cooper Van with its roof turret in A Hazardous Path,
// its only level (it is a path follower, the class of the race vehicles (laps, nitros, places;
// 0x19), that Sly rides on a path the level gives while he aims a reticle (its Up following the
// pause menu's "Turrets" choice) and holds Square to fire; the job is the game's only one where Sly
// rides the van's turret while Murray drives a fixed route). The stick alone moves the reticle;
// the aim spot nearest it on screen sets the depth (at least 1000) at which the reticle's point is
// projected into the world, and becomes its target (SteerTurretVanReticle). A hit with a Lucky Charm only flashes it red
// (TURRET_VAN_MODE_HIT, Cross in the clip's window recovering early); without one Sly is thrown
// off backward (ThrowPlayerFromTurretVan). Formerly named TurretVan.
struct TurretVan : PathFollower {
    s32 walkerMode;         // the walker's mode
    f32 walkerModeTime;     // the clock when the mode was set; never read
    StateGraph* stateGraph; // the graph of the walker
    StateWalker* stateWalker; // a handle (CreateStateWalker)
    PlacedObject* aimPart;  // turned to point at the screen point g_spinningSpriteElement.aim (ControlTurretVan); its position is the pose's (CaptureTurretVanTarget)
    PlacedObject* sidePart; // turned to the camera's side (ControlTurretVan)
    PlacedObject* playerFrameObject; // the object whose frame the player takes
    PlacedObject* followPart; // follows a share (g_turretVanAimShare) of aimPart's turn through followAttachment, on springs scaled by the pulse (UpdateTurretVan)
    OwnerSnapshotAttachment* followAttachment; // the matrix attachment AddMatrixAttachment adds to followPart; ControlTurretVan sets its offset and turn
    u8 reserved10[12];
    Vec4 followOffset;      // followPart's position in aimPart's frame at start (StartTurretVan), turned with aimPart (ControlTurretVan)
    s32 pulseActive;        // set while the marker pulses
    f32 pulseStartTime;     // the time the pulse began
    f32 pulseFadeStart;     // the time the pulse's fade began
    f32 buttonPressTime;    // the clock when the button was pressed (ControlTurretVan)
    s32 pressArmed;         // set by message 0x15E, cleared by 0x15F
    BodyContact* contactChainHead; // the head of its contact chain
    PlacedObject* pathFrameObject; // the object RecomputeTurretVan turns to follow the path's frame
    u8 reserved11[4];
};

// 0x1B, the jetpack Sly flies in Clockwerk's fight (clockwerk_boss.cpp; the "Invert Jet Pack"
// option, GAME_OPTION_INVERT_JET_PACK, turns its stick's y round): held at an anchor point that
// the stick steers about a frame the level moves, it aims a reticle about an object of the level [inference: Clockwerk] and takes a hit
// with a Lucky Charm (JETPACK_MODE_CHARM_HIT) or drops Sly (JETPACK_MODE_FALL) without one.
struct Jetpack : SwitchedCollider {
    s32 mode;               // its JetpackMode (SetJetpackMode)
    f32 modeStartTime;      // the clock when the mode was set
    AnimationPlayer* modeAnimPlayer; // the player of the mode's clip (a speed of 0 ends a charm hit at once)
    f32 heading;            // the angle about z targetRot takes outside modes 2 to 4 (ControlJetpack); no C writes it
    Mat3 targetRot;         // the rotation the collider turns toward (TurnColliderTowardRotation in StepJetpack; ControlJetpack builds it)
    ObjectPool* shotPool;   // an object pool (class 0x8C; link 0x45D, found by id alone): StartJetpack makes aimFrame its target's frame (ObjectPoolTarget::frameObject, 0xE0) and ControlJetpack sets its target point (0xF0) to the reticle's point in that frame, as AimTurret does for the turret's pool [inference: the pool of the jetpack's shots; the class from the layout and use of that record]
    StateGraph* stateGraph; // the graph of the walker (level data)
    StateWalker* stateWalker; // the state walker Square moves between its two pairs of keys (ControlJetpack)
    u8 reserved1[4];
    PlacedObject* aimFrame; // the object whose frame the reticle's aim is in, and shotPool's target frame; the jetpack faces it
    PlacedObject* aimTargetObject; // the object the reticle's aim window centers on, taken into aimFrame's frame (ControlJetpack)
    PlacedObject* anchorFrame; // the object whose frame the anchor point and the lean are taken in (StepJetpack, PlaceJetpackAtAnchor, UpdateJetpack)
    u8 reserved2[8];
    PlacedObject* turnedParts[2]; // the two objects ControlJetpack turns toward the reticle's point [inference: its two rocket launchers]
    PlacedObject* thirdTurnedPart; // a third, turned toward that point in its attachment's frame unless it has an orientation attachment (ControlJetpack)
    BaseObject* followTarget; // an object g_jetpackLinks links (ResolveObjectLinks): what follower follows (StartJetpack)
    f32 restWeight;         // the lean blend's items (BLEND_WEIGHT_STRIDE apart, as BlendItemSlot): the rest clip's weight
    Animation* restClip;    // the rest clip (g_jetpackLinks)
    u8 reserved3[4];
    f32 negXWeight;         // the weight of the clip for a negative side lean (leanX, from the velocity along anchorFrame's y; UpdateJetpack)
    Animation* negXClip;
    u8 reserved4[4];
    f32 posXWeight;         // the weight of the clip for a positive side lean
    Animation* posXClip;
    u8 reserved5[4];
    f32 negYWeight;         // the weight of the clip for a negative vertical lean (leanY, from the velocity along anchorFrame's z)
    Animation* negYClip;
    u8 reserved6[4];
    f32 posYWeight;         // the weight of the clip for a positive vertical lean
    Animation* posYClip;
    u8 reserved7[4];
    BlendAnimation* leanBlend; // the clip of JETPACK_MODE_FLY, the blend StartJetpack builds of the five lean clips; the clips of modes 1, 3 and 4 follow (SetJetpackMode)
    Animation* unusedModeAnim; // the clip of mode 1, which no C enters
    Animation* charmHitAnim; // the clip of JETPACK_MODE_CHARM_HIT
    Animation* fallAnim;    // the clip of JETPACK_MODE_FALL
    s32 pulseActive;        // the hurt flash: set by a hit with a Lucky Charm (ApplyHitToJetpack), cleared 2 s after the hit clip ends (UpdateJetpack); immune to hits while set
    f32 pulseStartTime;     // the clock at the hit, the phase of the flash's pulse (ApplyJetpackHurtTint)
    f32 pulseFadeStart;     // the clock when the hit clip ended, from which the flash fades; FLT_MAX while it runs (SetJetpackMode)
    f32 buttonPressTime;    // the clock when Cross was last pressed in JETPACK_MODE_CHARM_HIT (ControlJetpack)
    s32 pressArmed;         // set between the mode clip's events 0x15E and 0x15F (HandleJetpackNotification): a Cross press within g_jetpackRecoverPressWindow then ends the charm hit
    PlacedObject* playerFrameObject; // the object whose frame Sly takes when the fall releases him, then taken out of the world (UpdateJetpack)
    PlacedObject* follower; // an object that follows followTarget in position and rotation, and the jetpack itself in mode 4 (SetFollowObjects in StartJetpack, SetJetpackMode)
    f32 aimX;               // the reticle's place along aimFrame's y, in the units of g_jetpackAimMapY, eased by aimRateX (ControlJetpack)
    f32 aimY;               // its place along aimFrame's z (g_jetpackAimMapZ), eased by aimRateY
    f32 aimRateX;           // the rate of aimX
    f32 aimRateY;           // the rate of aimY
    f32 steerX;             // the anchor's place on g_jetpackAnchorSideCurve, -1 to 1, eased by steerRateX from the stick's x (ControlJetpack); a script property (0x47E)
    f32 steerY;             // its place on g_jetpackAnchorVerticalCurve, from the stick's y; a script property (0x47F)
    f32 steerRateX;         // the rate of steerX
    f32 steerRateY;         // the rate of steerY
    s32 fallReleasePending; // set at the fall clip's event 0x467; UpdateJetpack then hands Sly back to the player, falling
};

// 0x1C, Mz. Ruby's dodge collider: judges Sly's presses against her notes on the beat
// (JudgeMzRubyDodgeInput) and plays the dodge of each button [inference: each button a dodge, as
// the fight plays].
struct MzRubyDodgeCollider : SwitchedCollider {
    StateGraph* walkerGraph;
    StateWalker* walker;
    TransformObject* noteTargets[4]; // where each note's projectile flies to, by MzRubyNote
    EntryQueue* entryQueue; // the entry queue it binds to the player (JudgeMzRubyDodgeInput)
    s32 nextEntry;          // the index of the entry being judged
    s32 entryCount;         // the number of entries held
    MzRubyExpectedPress entries[8]; // the presses expected, entryCount of them, nextEntry the next (the control method, JudgeMzRubyDodgeInput)
    f32 pressBeat;          // the beat position of the press
    s32 pressedNote;        // the MzRubyNote pressed
    TransformObject* frameAnchor; // the transform the collider and Sly are held on
    s32 judging;            // set while presses are judged
    f32 timingWindowBeats;  // the width of the window around a beat, in beats (g_mzRubyTimingWindowRange)
    s32 charmSpent;         // set when a Lucky Charm took a missed note; immune until the response ends
    MzRubyBoss* boss;       // Mz. Ruby
};

// Class 0x1D (hacking_avatar.cpp), Bentley's hacking avatar in Bentley Comes Through,
// its only level (the job's rules match: 13 security codes to collect (g_hackingCodeTotal, the count
// caption's limit), five green health bars (hitsLeft starts at 5; the hits caption shows five
// pips), the twin sticks (the left drives, the right aims and fires), the green tint, and the
// Lucky Charm that saves it once its bars are gone). Each touch of a loose item (class 0x21,
// [inference: a data packet's shard]) takes one of hitsLeft and plays the hit clip, which slows
// the game and swells the collider to push what touches it away; with none left a touch is a
// real hit: a Lucky Charm saves it (and refills 3), else it fails and the try-again page opens.
// Touching an object of id HACKING_CODE_ID collects it. Formerly named HitCountCollider.
struct HackingAvatar : SwitchedCollider {
    s32 state;
    f32 stateTime;
    Animation* stateAnims[4]; // the animation of states 0 to 3 (state 4 plays the last)
    AnimationPlayer* animPlayer; // the player of the state's animation
    CaptionSpeaker* drivenObject; // the caption speaker whose arcBoxU/arcBoxV it drives by the stick (hacking_avatar.cpp)
    f32 drivenBaseX;
    f32 drivenBaseY;
    s32 acceptedMark;       // set after an accepted request
    f32 acceptedTime;
    f32 markStartTime;
    f32 heading;            // the heading the stick asks for
    f32 aimHeading;         // the heading of the second stick
    u8 reserved1[4];
    Vec4 desiredVelocity;
    PlacedObject* aimObject; // an object it turns with itself (UpdateHackingAvatar sets its matrix)
    StateGraph* walkerGraph;
    StateWalker* walker;
    f32 speedLimit;         // the stick's strength, at least 0.25; bounds the acceleration
    f32 stickGain;
    u8 reserved2[4];
    Animation* hitClip;
    AnimationPlayer* hitPlayer; // the player UpdateHackingAvatar starts from hitClip and stops at speed 0
    s32 hitPending;         // set when a hit is to be played
    BaseObject* touchedObject; // an object of kind 0x21 that touched it; the update method answers it (SendHackingAvatarRequest), a knockback applied with applyHit
    BaseObject* collectedObject; // an object id 0x52F that hit it (NoteHackingAvatarContact); the update method counts it, then calls its remove-from-parent method
    f32 baseRadius;
    s32 collectedCount;     // the codes collected, out of g_hackingCodeTotal (g_hackingCodeCaption)
    s32 hitsLeft;           // the touches it takes before a real hit: 5 at start, 3 after a
                            //       Lucky Charm saved it, 0 once hit (g_hackingHitsCaption)
    s32 placePointCount;    // the objects in placePoints
    BaseObject* placePoints[32]; // objects the script adds (AddHackingAvatarPlacePoint), where
                            //       PlaceHackingAvatarItem puts items back
    s32 itemCount;
    PlacedObject* items[16];
};

typedef char check_FootProbe[sizeof(FootProbe) == 0x100 ? 1 : -1];
typedef char check_VaultReactionGroup[sizeof(VaultReactionGroup) == 0x2C ? 1 : -1];
typedef char check_PathMarker[sizeof(PathMarker) == 0x28 ? 1 : -1];
typedef char check_FollowerObjectSlot[sizeof(FollowerObjectSlot) == 0x60 ? 1 : -1];
typedef char check_SwitchedCollider[sizeof(SwitchedCollider) == 0x610 ? 1 : -1];
typedef char check_TurningCollider[sizeof(TurningCollider) == 0x720 ? 1 : -1];
typedef char check_Player[sizeof(Player) == 0x2BF0 ? 1 : -1];
typedef char check_Agent[sizeof(Agent) == 0xC10 ? 1 : -1];
typedef char check_FlashlightGuard[sizeof(FlashlightGuard) == 0xD00 ? 1 : -1];
typedef char check_ConeGuard[sizeof(ConeGuard) == 0xC50 ? 1 : -1];
typedef char check_RaleighBoss[sizeof(RaleighBoss) == 0xCA0 ? 1 : -1];
typedef char check_MuggshotBoss[sizeof(MuggshotBoss) == 0xE50 ? 1 : -1];
typedef char check_PandaKingBoss[sizeof(PandaKingBoss) == 0xC30 ? 1 : -1];
typedef char check_Murray[sizeof(Murray) == 0xC50 ? 1 : -1];
typedef char check_Piranha[sizeof(Piranha) == 0xC20 ? 1 : -1];
typedef char check_ChickenHuntAgent[sizeof(ChickenHuntAgent) == 0xC20 ? 1 : -1];
typedef char check_Chicken[sizeof(Chicken) == 0xC30 ? 1 : -1];
typedef char check_BombRooster[sizeof(BombRooster) == 0xC30 ? 1 : -1];
typedef char check_MzRubyBoss[sizeof(MzRubyBoss) == 0xCA0 ? 1 : -1];
typedef char check_HoverBlaster[sizeof(HoverBlaster) == 0x760 ? 1 : -1];
typedef char check_Submarine[sizeof(Submarine) == 0x690 ? 1 : -1];
typedef char check_Turret[sizeof(Turret) == 0x660 ? 1 : -1];
typedef char check_Vault[sizeof(Vault) == 0x800 ? 1 : -1];
typedef char check_SwampSkiff[sizeof(SwampSkiff) == 0x6C0 ? 1 : -1];
typedef char check_PathFollower[sizeof(PathFollower) == 0xBB0 ? 1 : -1];
typedef char check_TurretVan[sizeof(TurretVan) == 0xC10 ? 1 : -1];
typedef char check_Jetpack[sizeof(Jetpack) == 0x710 ? 1 : -1];
typedef char check_MzRubyDodgeCollider[sizeof(MzRubyDodgeCollider) == 0x690 ? 1 : -1];
typedef char check_HackingAvatar[sizeof(HackingAvatar) == 0x760 ? 1 : -1];
typedef char check_SwitchedColliderDescriptor[sizeof(SwitchedColliderDescriptor) == 0x160 ? 1 : -1];
typedef char check_TurningColliderDescriptor[sizeof(TurningColliderDescriptor) == 0x170 ? 1 : -1];
typedef char check_AgentDescriptor[sizeof(AgentDescriptor) == 0x1A0 ? 1 : -1];

#endif
