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
    MemberObject* obj;      // 0x00
    f32 time;               // 0x04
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

// A 0x80-byte record that effects are spawned from (SpawnEffectsAt's block): the placement and
// motion block of a spawn record (EffectSpawnerRecord +0xA0..+0x120, effect_spawner.cpp's
// SpawnPlacement and LookSource read it there), and the type the block at 0x580 of class 0x05
// (SwitchedColliderData) is built and copied whole as: class 0x17's activation handler copies it as
// one record, and g_defaultSwitchedColliderData, the block GetActiveSwitchedColliderData gives when
// no collider is active, is built through it. The vectors at 0x00 and 0x70 are Quadratic16s
// (include/shapes.h); those at 0x20 and 0x50 are plain. SpawnSurfaceContactEffects
// (effect_spawner.cpp) fills 0x44 and 0x48 with two angles.
struct EffectSpawnData {
    Quadratic16 speed;      // 0x00: x and y the range of each spawn's speed, z the flatten of its velocity's z
                            // (SpawnPlacement::speed, flatten)
    Vec4 acceleration;      // 0x10: added to each spawn's velocity per second (VelocityStep)
    Vec4 dragAndSwirl;      // 0x20: x the drag (the velocity's change per second as a share of it), y the
                            // swirl rate in radians a second (VelocityStep)
    Quad16 swirlAxis;       // 0x30: the axis the swirl turns the velocity about, normalized into the
                            // velocity step (FillVelocityStep, VelocityStep::swirlAxis)
    s32 swirlMode;          // 0x40: 1 takes the axis in the target's frame (VelocityStep::swirlMode)
    union {
        f32 ringAngleMin;   // 0x44: the span of angles the rings of directions are spread over, from the spawn axis (InitSpawnRing, the record's +0xE4)
        u32 ringAngleMinBits;
    };
    f32 ringAngleMax;       // 0x48
    s32 ringSize;           // 0x4C: directions per ring; 0 puts every point in one ring (InitSpawnRing, the record's +0xEC)
    Vec4 jitterLifeAndTravel; // 0x50: x the ring jitter, y each spawn's life in seconds, z and w the range of the
                            // time it is moved along its velocity before it starts (SpawnPlacement)
    Quad16 age;             // 0x60: x and y the range of how long before now each spawn started (SpawnPlacement::age)
    Quadratic16 opacityCurve; // 0x70: the opacity over the fraction of life (EffectSpawnerRecord::effectAlphaCurve)
};
typedef char check_Blk05[sizeof(EffectSpawnData) == 0x80 ? 1 : -1];

// The 0x80-byte block at 0x580 of class 0x05 (each field's offset in the block, then in the
// collider): what GetActiveSwitchedColliderData gives pickups and clue bottles. It is built and
// copied whole as an EffectSpawnData (spawn): the default block g_defaultSwitchedColliderData is that type's brace
// initializer (switched_collider.cpp), and class 0x17's activation handler copies the player's.
struct SwitchedColliderData {
    union {
        EffectSpawnData spawn;          // 0x00 (0x580): the block as one record
        struct {
            s32 pickupReachActive; // 0x00 (0x580): set while pickups and clue bottles react to it as the active collider (pickup.cpp, collectible.cpp); 1 at set-up, 0 while the player is hurt or the turret van is in modes 0, 2 and 3
            PlacedObject* charmAnchor; // 0x04 (0x584): link 0x160; FinishSwitchedCollider places charmLossObject and the lost-charm effect at its frame, and an awarded charm orbits it (MovePickup, SetPickupState) [inference]
            PlacedObject* charmDisplays[3]; // 0x08 (0x588): links 0x161..0x163; UpdateSwitchedCollider shows the one at the charm count (0 to 2, add-to-parent) and hides the others (remove-from-parent); an arriving charm flies along the frame of the second (MovePickup) [inference]
            f32 pickupReachRadius; // 0x14 (0x594): how near pickupReachObject a pickup must come to be collected (300.0 in class 0x16, 200.0 for a path follower, 150.0 for the hover blaster)
            PlacedObject* pickupReachObject; // 0x18 (0x598): the object whose position pickups are measured from: itself at set-up, the partner or agent it stands for in classes 0x16 and 0x19; an orbiting charm takes its heading (MovePickup)
            PlacedObject* trailSources[4]; // 0x1C (0x59C): links 0x164..0x166 (the player), 0x167/0x168 (g_murrayStartLinks); EmitSwitchedColliderTrailPoints draws from the first attached; the key effects fly from the first [inference]
            Effect* effects[9]; // 0x2C (0x5AC): effectCount of them (startEffect makes the first; the notification handler forgets one)
            s32 effectCount; // 0x50 (0x5D0): how many entries effects holds
            u8 reserved1[0x60 - 0x54];
            Vec4 keyTrailPoint; // 0x60 (0x5E0): where EmitSwitchedColliderTrailPoints' last segment ended (the next starts there); SetSwitchedColliderMode clears it entering mode 1 or 3
            Animation* keyAnimation; // 0x70 (0x5F0): the animation of collecting a key (the player's sub-state PLAYER_SUBSTATE_KEY_COLLECTED, an agent's clip 0xEF): its marker 0x13F times the key effect startEffect makes in mode 0
            u8 reserved2[0x80 - 0x74];
        };
    };
};
typedef char check_SwitchedColliderData[sizeof(SwitchedColliderData) == 0x80 ? 1 : -1];

// Records of class 0x08: the targets at 0x758 and 0x870 (an id and the object it resolves
// to), the id groups at 0x7E8, the entries at 0xA7C.
struct IdObjectSlot {
    s32 id;                 // 0x00
    BaseObject* obj;        // 0x04
};

// Agent::clipGroups: clips that blend into one another, so a change of state between two of them
// starts the new clip at the old one's phase (EnterAgentState, AddAgentClipGroup).
struct AgentClipGroup {
    s32 ids[4];             // 0x00
};

// Agent::attackParts: a part of the guard (a weapon or limb [inference]) whose contact hits what
// it touches: kept out of the world except while an attack clip puts it back, and taken out again
// after its first hit (AddAgentAttackPart, StartAgent, DeliverAgentAttackHits).
struct AgentAttackPart {
    s32 id;                 // 0x00: the part's object id (StartAgent looks it up)
    Collider* part;         // 0x04
    s32 hitKind;            // 0x08: the HitKind of the hit request a switched collider it touches is sent
};

// A press Mz. Ruby's dodge collider expects (its list at 0x634): the note's button and the beat
// it is due at (bar times 4 plus the beat).
struct MzRubyExpectedPress {
    s32 note;               // 0x00: a MzRubyNote
    f32 beat;               // 0x04
};

// A 0x100-byte record class 0x07 keeps twice (0x1190, 0x1290), one per foot: the ground probe
// MeasurePlayerFootProbe fills, and from 0x50 the probe of a foot's placement on the ground
// (BuildFootProbe, KeepNearestFootProbeHit, PlaceFootAtProbeHit).
struct FootProbe {
    Animation* animation;   // 0x00: the clip the ground probe was measured for; MeasurePlayerFootProbe measures
                            // again only when the clip driving the player is another
    s32 hit;                // 0x04: the probe's segment hit the ground (FitPlayerFootToRail does nothing without it)
    f32 radius;             // 0x08: the probe's radius: the leg's two extents plus 10
    u8 reserved1[0x10 - 0x0C];  // 0x0C
    Vec4 footPoint;         // 0x10: the foot's point at the marker time, lowered by the foot's lift; its x is
                            // the offset along the rail FitPlayerFootToRail reads
    Vec4 probeStart;        // 0x20: where the probe starts
    Vec4 segmentStart;      // 0x30: the span the segment through the foot point hit (ProbePlayerFootGround
    Vec4 segmentEnd;        // 0x40  casts it again)
    s32 valid;              // 0x50: set by BuildFootProbe; cleared by RecomputePlayerFrame when a foot is missing and by PlaceFootAtProbeHit; KeepNearestFootProbeHit needs it set
    u8 reserved2[0x60 - 0x54];
    Vec4 footEnd;           // 0x60: the probe's end below the foot (BuildFootProbe's drop under it)
    Vec4 hipEnd;            // 0x70: its other end, back along the leg toward the leg chain's anchor; KeepNearestFootProbeHit casts from it to footEnd
    f32 distance;           // 0x80: the length from footEnd to hipEnd (BuildFootProbe)
    u8 reserved3[0x90 - 0x84];
    ColliderSpan span;      // 0x90: the nearest ground hit found (KeepNearestFootProbeHit); time FOOT_PROBE_NO_HIT when none
};

// One of the vault's six reaction groups (VaultReaction) at 0x658: count keys, the n objects they resolve to (the start method),
// and the one picked at random.
struct VaultReactionGroup {
    s32 count;              // 0x00
    s32 keys[4];            // 0x04
    s32 n;                  // 0x14
    StepSequence* list[4];  // 0x18
    s32 pick;               // 0x28
};

// One of class 0x19's four slots at 0x6B0: an object and a position.
struct FollowerObjectSlot {
    PlacedObject* obj;      // 0x00: linked by id (g_pathFollowerLinks); its position is copied to placedPos at start
    PlacedObject* obj2;     // 0x04: the object a second link gives (UpdatePathFollowerAttachmentFrames places it with this one)
    PointObject* startPoint; // 0x08: (linked by id) the point the wheel's sweep starts from, less the wheel's radius (CollidePathFollowerWithObject)
    s32 contactStamp;       // 0x0C: compared with PathFollower::contactStamp (UpdatePathFollowerAttachmentFrames)
    Vec4 placedPos;         // 0x10: the position the object is placed at
    Vec4 contactPoint;      // 0x20: the contact point
    Vec4 contactDirection;  // 0x30: the direction at the contact
    Vec4 contactVelocity;   // 0x40: the motion at the contact point
    f32 turnRate;           // 0x50: PathFollower::targetSpeed over frontWheelRadius (slots 0, 1) or rearWheelRadius (SteerPathFollower)
    f32 turnAngle;          // 0x54: an angle turnRate advances by the clock's step (UpdatePathFollowerAttachmentFrames)
    f32 firstEmitterOwed;   // 0x58: the particles owed to the first emitter, spent whole (EmitPathFollowerWheelParticles)
    f32 secondEmitterOwed;  // 0x5C: the same for the second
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
    s32 kind;               // 0x00: PathMarkerKind
    PlacedObject* item;     // 0x04: the object, of either kind (a script's ARG_OBJECT); AdvancePathFollowerEntry tests the follower's position against its shape
    s32 inside;             // 0x08: the last result of the shape test of the follower's position (AdvancePathFollowerEntry)
    s32 index;              // 0x0C: one more than the marker before it in the ring
    f32 pathLength;         // 0x10: the arc length of its place on the path
    PathMarker* next;       // 0x14
    f32 x;                  // 0x18: a zone's grip (PathEmitters::grip)
    f32 y;                  // 0x1C: a zone's top speed (PathEmitters::maxSpeed)
    s32 b;                  // 0x20: a zone's first emitter, an object (a script's ARG_OBJECT; PathEmitters::firstEmitter)
    s32 c;                  // 0x24: its second emitter (PathEmitters::secondEmitter)
};

// Agent::hitClips: a clip that a hit of some attack kinds plays as the hurt or defeat clip
// (AddAgentHitClip adds one, ResolveAgentClips resolves its id into clip, HandleAgentObjectEvent
// picks the last entry whose mask meets the hit's attack mask).
struct AgentHitClip {
    s32 attackMask;         // 0x00: the AttackKind bits it answers to
    s32 id;                 // 0x04: -1 once resolved
    Animation* clip;        // 0x08: the animation ResolveAgentClip finds for id
};

// The chicken hunt agent's (class 0x10) link in World::chickenHuntAgents at 0xC10, which its copy
// method keeps across the copy as an unaligned doubleword.
struct __attribute__((packed)) AgentListLink {
    u64 value;              // 0x00
};

// Class 0x05's descriptor: 0x03's slots, then twelve more (slot n at 0x10 + 4n), named for what
// their methods do (config/names/).
struct SwitchedColliderDescriptor : ColliderDescriptor {
    void (*handleActivation)(SwitchedCollider* self, s32 mode);  // 0x130: slot 72, made the active one (1) or not (0) by ActivateSwitchedColliderIndex (HandleSwitchedColliderActivation, SetPlayerTracked, ...)
    void (*control)(SwitchedCollider* self, f32 dt, PadRecord* pad); // 0x134: slot 73, read the pad each frame while it is the active one (ControlPlayer, ControlSwampSkiff, ...; 0 in 0x05)
    s32 (*isCameraFree)(SwitchedCollider* self);                 // 0x138: slot 74 (IsSwitchedColliderCameraFree, IsPlayerCameraFree)
    s32 (*isImmuneToHit)(SwitchedCollider* self, s32 kind);      // 0x13C: slot 75, whether a hit of a kind leaves it alone (IsSwitchedColliderImmuneToHit, IsAgentImmuneToHit, ...)
    s32 (*applyHit)(SwitchedCollider* self, void* arg);          // 0x140: slot 76, take a hit request (ApplyHitToSwitchedCollider, ApplyHitToAgent, ApplyHitToPlayer, ...)
    s32 (*getHitPhase)(SwitchedCollider* self);                  // 0x144: slot 77, 0 not hit, 1 hit, 2 dying (GetPlayerHurtPhase; HasSwitchedColliderAcceptedRequest returns 0)
    void (*startEffect)(SwitchedCollider* self, s32 mode, PlacedObject* other); // 0x148: slot 78 (StartSwitchedColliderEffect, StartPlayerEffect, ...)
    void (*setMode)(SwitchedCollider* self, s32 state);          // 0x14C: slot 79, the mode at +0x600 (SetSwitchedColliderMode)
    void (*finishHit)(SwitchedCollider* self);                   // 0x150: slot 80, recover from a hit (FinishSwitchedCollider, RecoverPlayerFromHit, FinishJetpackHit, ...)
    void (*getInteractFlags)(SwitchedCollider* self, void* other, s32* flags); // 0x154: slot 81, fill two flags: what it allows the other object (GetSwitchedColliderInteractFlags, GetPlayerInteractFlags; UpdateStepSequence asks the active collider)
    void (*receiveNode)(SwitchedCollider* self, void* node);     // 0x158: slot 82, take a node (ReceivePlayerNode; 0x05's method is code shared with ShowSequenceOnBinocucomScreen) [inference]; ShowStepSequenceText hands it a step sequence's text
    SwitchedCollider* (*getTarget)(SwitchedCollider* self);      // 0x15C: slot 83, the collider it stands for, or 0 (GetSwitchedColliderTarget, GetTurretTarget)
};

// Class 0x06's descriptor (also 0x07's and 0x14's): four more slots.
struct TurningColliderDescriptor : SwitchedColliderDescriptor {
    void (*buildHeadingMatrix)(TurningCollider* self);  // 0x160: slot 84, the matrix from the heading (BuildTurningColliderHeadingMatrix)
    s32 (*getContactMode)(TurningCollider* self);       // 0x164: slot 85, the turn anchor's mode (GetTurningColliderContactMode, GetPlayerContactMode)
    s32 (*isGroundContact)(TurningCollider* self, BodyContact* contact, s32 end); // 0x168: slot 86, whether a contact is ground it stands on (IsTurningColliderGroundContact, IsPlayerGroundContact)
    s32 (*canSeeTarget)(Agent* self);                   // 0x16C: slot 87, 0 in 0x06 (CanAgentSeeTarget and its kinds' sight tests)
};

// Class 0x08's descriptor (and its subclasses'): twelve more slots. Agent is a character the AI
// drives (see struct Agent): the guards, the bosses and the minigame creatures.
struct AgentDescriptor : TurningColliderDescriptor {
    s32 (*answerSearchPoll)(Agent* self);   // 0x170: slot 88, whether the guard is done searching (AnswerAgentSearchPoll)
    s32 (*chooseState)(Agent* self);        // 0x174: slot 89, the next state (ChooseAgentState)
    void (*updateState)(Agent* self);       // 0x178: slot 90, run the state each frame (UpdateAgentState, UpdateRaleighBossState, ...)
    void (*leaveState)(Agent* self, s32 state, void* context); // 0x17C: slot 91 (LeaveAgentState)
    void (*enterState)(Agent* self, s32 old, void* context); // 0x180: slot 92 (EnterAgentState)
    s32 (*canAttackTarget)(Agent* self);    // 0x184: slot 93 (CanAgentAttackTarget)
    void (*updateGoal)(Agent* self, s32 on); // 0x188: slot 94, the goal from the target, the patrol clip or the search spot (UpdateAgentGoal)
    void (*buildPath)(Agent* self);         // 0x18C: slot 95, the path from the position to the snapped goal (BuildAgentPath)
    void (*landLeap)(Agent* self);          // 0x190: slot 96, a leap has landed (LandAgentLeap, LandRaleighBossLeap)
    void (*leapToPathPoint)(Agent* self);   // 0x194: slot 97, launch a leap at the next path point (LeapAgentToPathPoint)
    void* (*selectTarget)(Agent* self);     // 0x198: slot 98, choose the target (SelectAgentTarget)
    void* m63;                              // 0x19C: slot 99, 0 in all 12 classes that have it, 0x08 to 0x13 (classes.tsv), and never called
};

struct SwitchedCollider : Collider {
    s32 enabled;            // 0x550: on (SetSwitchedColliderEnabled calls AddToSwitchedColliderList, off RemoveFromSwitchedColliderList); set by the init and copy methods
    s32 holdFocus;          // 0x554: the pose capture keeps focusPoint while it is set
    u8 reserved1[0x560 - 0x558];
    Vec4 focusPoint;        // 0x560: worldPos kept by the activation handler; the pose capture reads its z
    f32 surfaceEffectTime;  // 0x570: the clock when SpawnSurfaceContactEffects last made an effect for it
    PlayingSound* playingSound; // 0x574: the surface contact sound (SpawnSurfaceContactEffects starts it; ApplyColliderLiquidContact stops it); given to StopSoundRecord by the notification handler (kind 0xB)
    SwitchedColliderData data; // 0x580: see SwitchedColliderData
    s32 keySceneMode;       // 0x600: set by setMode (SetSwitchedColliderMode): 1 when the key effect starts, 2 for startEffect's mode 1, 3 when the player unlocks with the key (PLAYER_SUBSTATE_KEY_UNLOCK), 0 when the key scene ends; the update method emits the key trail in 1 and 3
    PlacedObject* charmLossObject; // 0x604: link 0x18D; FinishSwitchedCollider places it at charmAnchor and plays its animation 0x18C when a charm is lost
    u8 reserved2[0x610 - 0x608];

    const SwitchedColliderDescriptor* desc05() const { return (const SwitchedColliderDescriptor*)desc; }
};

struct TurningCollider : SwitchedCollider {
    PlacedObject* footA;    // 0x610: the first foot: footTipA, or legPartA when that is not set (StartTurningCollider); the player gives it a matrix attachment (footAttachmentA) layered with PLAYER_PART_LAYER_FEET and places it on the ground (PlaceFootAtProbeHit)
    PlacedObject* footB;    // 0x614: the second foot, likewise from footTipB or legPartB
    PlacedObject* armPartA; // 0x618: link 0x35; a part the player gives a matrix attachment and layers with its rig (SetPlayerPartLayers flag 1) [inference: an arm]
    PlacedObject* armPartB; // 0x61C: link 0x36; as armPartA, and the part the player's cane hangs from: the cane's pose and the spin are taken in its frame (ComputeHookArmPose, DrawPlayer) [inference: the cane arm]
    PlacedObject* legPartA; // 0x620: link 0x38; footA when footTipA is not set; its link record poses the leg's two-segment chain (BuildFootProbe); the part with the body MeasurePlayerFootProbe measures the foot from
    PlacedObject* legPartB; // 0x624: link 0x3B; the same for footB
    PlacedObject* footTipA; // 0x628: link 0x37; when set, footA instead of legPartA; the point MeasurePlayerFootProbe lowers to find the ground
    PlacedObject* footTipB; // 0x62C: link 0x3A; the same for footB and legPartB
    f32 stickHeading;       // 0x630: the heading the stick asks for
    f32 stickLevel;         // 0x634: the stick's push level
    f32 heading;            // 0x638: the facing angle about z
    f32 headingWeight;      // 0x63C: how much the heading steers its contacts, 0 to 1
    Vec4 headingVelocity;   // 0x640: class 0x14 sets it from g_zeroVector (SetHoverBlasterState)
    f32 cameraHeight;       // 0x650: the camera's height for the player (CapturePlayerPose)
    u8 reserved1[0x660 - 0x654];
    Mat3 headingMatrix;    // 0x660: the identity at set-up (the start method); buildHeadingMatrix hands it on

    s32 groundContact;      // 0x690: set while a ground contact is held
    f32 groundContactTime;  // 0x694: the clock when the ground contact was found
    u8 reserved2[0x6A0 - 0x698];
    Vec4 groundContactPoint; // 0x6A0
    Vec4 groundContactNormal; // 0x6B0
    Collider* groundContactPart; // 0x6C0
    f32 stepPhase;          // 0x6C4
    f32 stepSoundHoldTime;  // 0x6C8: PlayFootstepSound plays no step sound until g_footstepSoundMinInterval after this clock time (no writer found in the game's code)
    f32 probeDepth;         // 0x6CC: how far below the lowest vertex the probe vertex is put
    s32 probeIndex;         // 0x6D0: the index of the mesh's last vertex (CopyTurningColliderMeshesInFrame)
    Vec4* probeVertex;      // 0x6D4: the probe vertex in the mesh copy
    Vec4* lowestVertex;     // 0x6D8: the lowest vertex of the mesh copy (CopyTurningColliderMeshesInFrame); compared with BodyContact::featureEnd0 by the player (ResolvePlayerContact)
    Collider* targetShape;  // 0x6DC: the collider whose mesh the body's collision mesh moves toward (SetTurningColliderTargetShape, TrackTargetShapeVertexVelocities); while it is 0 the probe vertex makes no contact, no contact counts as ground and the drive turns about the center
    f32 turnGain;           // 0x6E0: the turn ramp (a RampProfileHead): its top speed, scaled by ScaleTurningColliderRamp
    f32 turnEndSpeed;       // 0x6E4: the turn ramp's speed at the target, scaled with turnGain
    f32 turnRampTime;       // 0x6E8: the turn ramp's time, scaled by 1/sqrt of turnGain's scale
    u8 reserved3[0x6F0 - 0x6EC];
    Vec4 headingWeightCurve; // 0x6F0
    f32 gravityScale;       // 0x700: 1 at set-up; SetTurningColliderGravityScale multiplies gravity by its change (InitAgent stores 1.5 without one, so a guard keeps the world's unless its level sets a gravity scale). It also scales the rest and sink ramps. The player scales his fixed jump speeds, fall-speed cap and air steering by its square root, so it changes how fast he moves in the air, not how high he jumps, and divides his contact friction by it
    RampProfileHead sinkRamp; // 0x704: the ramp the ground push is raised to toward -probeDepth (ResolveTurningColliderGroundContact)
    RampProfileHead restRamp; // 0x710: the ramp the ground push eases to toward rest
    u8 reserved4[0x720 - 0x71C];

    const TurningColliderDescriptor* desc06() const { return (const TurningColliderDescriptor*)desc; }
};

// An entry of the player's two-entry path blend (+0x103C): its weight, its animation and the
// speed it plays at (CreatePlayerClimbBlend, ControlPlayerClimbing).
struct PlayerBlendEntry {
    f32 weight;             // 0x00
    Animation* anim;        // 0x04
    u8 reserved[4];
    f32 speed;              // 0x0C
};

struct MemberObject;


// An item of the player's six-entry blends (0x50 bytes, a 3 by 2 grid; CreateSixEntryBlend builds
// the blend from them, UpdateSixEntryBlendWeights and SetPlayerBlendWeights set their weights).
struct PlayerBlendItem {
    f32 weight;             // 0x00: its weight in the blend (SetBlendItemWeights)
    Animation* anim;        // 0x04: its animation (a link of g_playerCharacterLinks); none leaves the item out
    u8 reserved1[0x10 - 0x08];
    Vec4 velocity;          // 0x10: the animation's motion over its length, per second (negated)
    Vec4 keyMidpoint;       // 0x20: the midpoint of the two feet's positions (footA, footB) at the two keys
    f32 timeAtFirstKey;     // 0x30: the time of marker 286 (FillBlendItemKeyRanges)
    f32 firstKeySpan;       // 0x34: the time from it to marker 287, wrapped round the end
    f32 timeAtFirstKeyEnd;  // 0x38: the time of marker 287
    f32 firstKeyReturnSpan; // 0x3C: the time from it round to marker 286, wrapped round the end
    f32 timeAtSecondKey;    // 0x40: the time of marker 288
    u8 reserved2[0x50 - 0x44];
};

// A slot of the player's eight-entry blends (0x20 bytes; CreateEightEntryBlend builds the blend,
// UpdateEightEntryBlendWeights sets the weights from the heading velocity).
struct BlendSlot {
    f32 weight;             // 0x00: its weight in the blend
    Animation* anim;        // 0x04: its animation
    u8 reserved[0x10 - 0x08];
    Vec4 velocity;          // 0x10: the animation's motion over its length, per second (negated); without a root mover, the foot's position at its start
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

// Player::sneakPhase while sneaking along a target curve, by how the player moves
// (SetPlayerSneakPhase); FillPlayerPushRecord turns the camera's look along the curve by it.
enum SneakPhase {
    SNEAK_PHASE_NONE = -1,      // not sneaking (SetPlayerState)
    SNEAK_PHASE_FAST = 0,       // moving faster than 45
    SNEAK_PHASE_BACKWARD = 1,   // drifting back (heading velocity y below -20) [inference]
    SNEAK_PHASE_FORWARD = 2,    // drifting ahead (heading velocity y above 20) [inference]
    SNEAK_PHASE_STILL = 3,      // not moving
};

struct Player : TurningCollider {
    PlayerBlendItem sixWayItems[6]; // 0x720: the six items of state 1's blend (CreateSixEntryBlend)
    BlendAnimation* sixWayBlend; // 0x900: the blend of state 1, six entries
    u8 reserved1[0x910 - 0x904];
    BlendSlot eightWaySlots[8]; // 0x910: the eight slots of state 5's blend, and of the invisible sneak
    BlendAnimation* eightWayBlend; // 0xA10: the blend of state 5, eight entries
    s32 eightWayHalf;       // 0xA14: -1, 0 or 1: which three of the blend slots take the weights (UpdateEightEntryBlendWeights)
    u8 reserved2[0xA20 - 0xA18];
    BlendSlot sneakSlots[8]; // 0xA20: the eight slots of PLAYER_CONTEXT_MODE_SNEAK's blend
    BlendAnimation* sneakBlend; // 0xB20
    Animation* sneakIdleAnim; // 0xB24: link 0xA7; the animation of CONTEXT_IDLE and CONTEXT_ENTER in SNEAK (SetPlayerState)
    Animation* sneakEndLeftAnim; // 0xB28: link 0xA9; the animation of CONTEXT_END_LEFT in SNEAK (SetPlayerState)
    Animation* sneakEndRightAnim; // 0xB2C: link 0xA8; that of CONTEXT_END_RIGHT in SNEAK
    BlendSlot sneakReversedSlots[8]; // 0xB30: the eight slots of PLAYER_CONTEXT_MODE_SNEAK_REVERSED's blend
    BlendAnimation* sneakReversedBlend; // 0xC30
    Animation* sneakReversedIdleAnim; // 0xC34: link 0xB2; the same for SNEAK_REVERSED and INVISIBLE
    Animation* sneakReversedEndLeftAnim; // 0xC38: link 0xB4; the same two for SNEAK_REVERSED
    Animation* sneakReversedEndRightAnim; // 0xC3C: link 0xB3
    PlayerBlendItem barrelItems[6]; // 0xC40: the six items of PLAYER_CONTEXT_MODE_BARREL's blend
    BlendAnimation* barrelBlend; // 0xE20
    Animation* barrelIdleAnim; // 0xE24: link 0xBB; the animation of CONTEXT_IDLE and CONTEXT_ENTER in a barrel
    u8 reserved3[0xE2C - 0xE28];
    Animation* barrelExitAnim; // 0xE2C: link 0xBD; SetPlayerState plays it in PLAYER_SUBSTATE_BARREL_EXIT
    PlayerBlendItem railItems[6]; // 0xE30: the six items of PLAYER_CONTEXT_MODE_RAIL's blend
    BlendAnimation* railBlend; // 0x1010
    Animation* reachIdleAnim; // 0x1014: link 0xC4; the animation of CONTEXT_IDLE and CONTEXT_ENTER in REACH
    Animation* climbGrabAnim; // 0x1018: the animation of PLAYER_CANE_MODE_CLIMB_GRAB (SetPlayerCaneMode)
    Animation* climbReleaseAnim; // 0x101C: that of PLAYER_CANE_MODE_CLIMB_RELEASE
    Animation* jumpAnimDefault; // 0x1020: the jump animation of kind 0 and the fallback
    Animation* jumpAnimRunning; // 0x1024: the jump animation of PLAYER_JUMP_KIND_RUNNING
    Animation* jumpAnimFromHold; // 0x1028: the jump animation of PLAYER_JUMP_KIND_FROM_HOLD, HIGH and FROM_LEDGE
    u8 reserved4[0x1030 - 0x102C];
    Animation* leapAnim;    // 0x1030: link 0x90; SetPlayerState plays it in the leaps to a LeapTargetPoint, a spire and a rail
    Animation* doubleJumpAnim; // 0x1034: link 0x91; SetPlayerState plays it in PLAYER_SUBSTATE_DOUBLE_JUMP
    Animation* ledgeGrabAnim; // 0x1038: link 0x8B; SetPlayerState plays it on entering PLAYER_STATE_LEDGE_HANG
    PlayerBlendEntry pathBlendEntries[2]; // 0x103C: the two entries of the path blend (CreatePlayerClimbBlend, ControlPlayerClimbing)
    BlendAnimation* pathBlendItem; // 0x105C: the blend item BuildCombinedBlendAnimation makes of pathBlendEntries
    Animation* pathGrabAnim; // 0x1060: link 0x9E; SetPlayerState plays it in PLAYER_SUBSTATE_CLIMB_GRAB, else pathTurnAnim from its middle at half speed
    Animation* pathIdleAnim; // 0x1064: link 0x9A; PLAYER_SUBSTATE_CLIMB_IDLE's; CreatePlayerClimbBlend samples the climb points from it
    Animation* pathTurnAnim; // 0x1068: link 0x9D; PLAYER_SUBSTATE_CLIMB_TURN's
    f32 pathLeanRight;      // 0x106C: the three weights PosePlayerTargetPart gives SetBlendItemWeights, 0xC apart
    u8 reserved5[0x1078 - 0x1070];
    f32 pathLeanCenter;     // 0x1078: the weight of no lean
    u8 reserved6[0x1084 - 0x107C];
    f32 pathLeanLeft;       // 0x1084: the weight of the negative lean
    u8 reserved7[0x1090 - 0x1088];
    BlendAnimation* pathLeanBlend; // 0x1090: the blend those weights go to
    f32 pathLean;           // 0x1094: eased toward the side the path turns to (PosePlayerTargetPart)
    f32 pathLeanRate;       // 0x1098: its rate
    Animation* subStateAnims[59]; // 0x109C: the animation of each sub-state (+0x2228), by its number (SetPlayerState)
    StateGraph* stateGraph; // 0x1188: the state graph the player's walker runs
    s32 edgeEntered;        // 0x118C: set once the foot probes have sent the state walker to PLAYER_WALKER_ENTRY_EDGE; cleared on PLAYER_STATE_STAND
    FootProbe footProbeA;   // 0x1190: footA's probes: MeasurePlayerFootProbe's, and the placement BuildFootProbe, KeepNearestFootProbeHit and PlaceFootAtProbeHit work
    FootProbe footProbeB;   // 0x1290: the same for footB
    Collider* stateNodes[0x11]; // 0x1390: the shape of each state, the player's target shape while in it (SelectPlayerStateAnimation)
    Collider* contextModeNodes[0x11]; // 0x13D4: those of state 6, by contextMode
    Collider* subStateNodes[0x15]; // 0x1418: those of state 4, by sub-state
    Collider* specialNode;  // 0x146C: the mesh of state 6's special cases
    u8 reserved8[0x1504 - 0x1470];
    BaseObject* hatDropMount; // 0x1504: link 0x50; DropPlayerExplosiveHat drops mine from its place when none of wornHats is attached, and leaves it shown [inference]
    BaseObject* wornHats[4]; // 0x1508: links 0x18E..0x191; DropPlayerExplosiveHat drops mine from the place of the first attached one and takes that one out of the world (remove-from-parent) [inference: the cap Sly takes off]
    ExplosiveHat* mine;     // 0x1518: link 0x192, the Mine power-up's explosive hat: Triangle drops it (PLAYER_SUBSTATE_MINE_DROP) or, while it is out, sets it off (PLAYER_SUBSTATE_MINE_DETONATE); SelectPowerUp fades it out (power_up.cpp)
    BodyContact* contactChainHead; // 0x151C: the contacts with hitting parts, gathered by ExtractContactsByPartMode
    TrailRing trail;        // 0x1520: the cane's trail (StartPlayer sets it up; BlendPlayerPose adds its points, DrawPlayer queues its ribbon)
    s32 trailEnabled;       // 0x21C0: set, the trail ribbon is drawn
    AimBlendGrid* aimGrid;  // 0x21C4: the aim grid TrackAimTargetObject and TrackAimTargetPoint blend
    f32 squarePressTime;    // 0x21C8: the clock when Square was last pressed (-1 once an attack starts)
    s32 boundsPointCount;   // 0x21CC: how many points boundsPoints holds
    Vec4 boundsPoints[3];   // 0x21D0: the points the player's bounds are expanded over
    AimSpot* aimTarget;     // 0x2200: the aim spot aimed at (a hook too)
    HookSpot* swingHook;    // 0x2204: the hook reached for (PLAYER_CONTEXT_MODE_REACH, PLAYER_SUBSTATE_LEAP_TO_HOOK) or swung on (PLAYER_STATE_SWING); set by ChooseNearbyPlayerTarget and ChoosePlayerTargetByCost
    Climbable* climbable;   // 0x2208: the climbable reached for (PLAYER_SUBSTATE_LEAP_TO_CLIMB) or climbed (PLAYER_STATE_CLIMB); set by the two target choosers and GrabClimbable
    f32 climbablePos;       // 0x220C: the length along climbable where the player takes hold, kept nearest the cane while reaching (TrackAimTargetPoint); pathPos starts from it
    HookSpot* releasedHook; // 0x2210: the hook just let go: both target choosers skip it until the cane's tip is more than 50 from it (ForgetReleasedGrabTargets); cleared by PLAYER_CANE_MODE_REACH (SetPlayerCaneMode)
    Climbable* releasedClimbable; // 0x2214: the climbable just let go; ForgetReleasedGrabTargets clears it (when no hook is held in releasedHook) once its point nearest the cane's tip lies more than 50 from the origin of its frame; no chooser reads it; cleared by PLAYER_CANE_MODE_REACH
    f32 releasedClimbablePos; // 0x2218: the place on releasedClimbable, climbablePos on leaving PLAYER_STATE_CLIMB, then kept nearest the cane tip
    s32 pathFlipped;        // 0x221C: set, the player climbs climbable against its direction and his frame on it is turned about (ComputeClimbFrameAt): Climbable::climbFlip, or with none set where the climbable runs steeply down (SetPlayerState); PLAYER_SUBSTATE_CLIMB_TURN toggles it
    s32 state;              // 0x2220: its PlayerState (player_state.h)
    f32 stateStartTime;     // 0x2224: the time the state was entered
    s32 subState;           // 0x2228: its PlayerSubState
    f32 subStateStartTime;  // 0x222C: the time the sub-state was entered
    AnimationPlayer* stateAnimPlayer; // 0x2230: the animation player of the state's clip; the notifications it
                            // sends (OBJECT_NOTIFY_ANIMATION_MARKER, _LOOPED) are told from others by it, and an object
                            // set lets go of it when it ends (HandleCollectibleNotification)
    StateWalker* stateWalker; // 0x2234: the player's state walker
    f32 launchCheckTime;    // 0x2238: the clock when IsPlayerStuckInAir last looked; it looks once a second
    s32 caneMode;           // 0x223C: the PlayerCaneMode
    f32 caneModeStartTime;  // 0x2240: the clock when caneMode was set; a guard ignores the first 0.25 s of an attack (DeliverAgentAttackHits)
    AnimationPlayer* caneAnimPlayer; // 0x2244: the cane mode's animation player (SetPlayerCaneMode replaces it)
    s32 nextAttackAllowed;  // 0x2248: set by an attack animation's marker 0x143: Square may start the next attack of the combo; cleared on a change that is not a stance switch
    s32 jumpKind;           // 0x224C: which jump the player makes (-1 none, 0..4)
    s32 landHard;           // 0x2250: 1 makes the landing from PLAYER_STATE_AIR hard, -1 (set on entering it) decides by the time in the air (SetPlayerState); an entry queue sets it
    s32 pendingFlags;       // 0x2254: which deferred changes ApplyPendingPlayerStateRequest carries out
    s32 pendingState;       // 0x2258: the state of a pending change
    s32 pendingSubState;    // 0x225C: the sub-state of a pending change
    s32 pendingCaneMode;    // 0x2260: the PlayerCaneMode of a pending change
    s32 pendingJumpKind;    // 0x2264: the jump kind a pending change sets
    s32 airMomentumReleased; // 0x2268: clear, ControlPlayerInAir holds Sly's ground speed against a stick asking for less; set (a launch, the jump attack, Dive Collection, Cross released in JUMP, a stick not pushed full in 0.07 s or let go within 0.3 s), the stick's steer is taken as is and brakes him; cleared by a jump
    f32 airSteerSpeed;      // 0x226C: how fast the stick pushes Sly sideways in the air (StepPlayerInAir), set when a jump or launch starts
    s32 jumpStickPhase;     // 0x2270: where the jump's stick hold is: 0 waiting, 1 held full, 2 released, 3 none
    f32 jumpStartTime;      // 0x2274: the time the jump started
    f32 stickFullTime;      // 0x2278: the time the stick reached full during the jump
    f32 stickReleaseTime;   // 0x227C: the time the stick came off full during the jump (StartPlayerJump, UpdatePlayerAir); never read
    u8 reserved9[0x2284 - 0x2280];
    f32 jumpPressTime;      // 0x2284: when Cross was pressed without a jump; the press still jumps within 0.1 s
    u8 reserved10[0x2290 - 0x2288];
    Vec4 steerDirection;    // 0x2290: the steer direction ControlPlayerInAir keeps
    f32 linkPushTime;       // 0x22A0: the time the stick last pushed toward or away from the hook (ControlPlayerOnHook)
    s32 linkReturnState;    // 0x22A4: the push sub-state (PLAYER_SUBSTATE_SWING_PUSH_TOWARD or _AWAY) held long enough to fall back to PLAYER_SUBSTATE_SWING, not taken again until the stick is let go; -1 for none (ControlPlayerOnHook)
    s32 linkReversed;       // 0x22A8: set when the player swings facing against the hook's x axis (HookSpot::swingFacing, SetPlayerState): the heading and the kick are turned round
    ColliderAttachment* hookAttachment; // 0x22AC: on catching a hook, SetPlayerState's attachment to the first collider above it that a spring moves: the body the hook hangs from, which the swing pulls (SolveHookSwingImpulse, ApplySwingToHookBody); 0 for a fixed hook
    Vec4 linkAcceleration;  // 0x22B0: the swing's acceleration on the player (SwingPlayerOnHook, through SolveHookSwingImpulse when hookAttachment is set), applied by TurnPlayerTowardHook
    u8 reserved11[0x22D0 - 0x22C0];
    Vec4 linkForce;         // 0x22D0: the force ApplySwingToHookBody hands the body of hookAttachment (SolveHookSwingImpulse's second row, beside linkAcceleration)
    Vec4 linkTorque;        // 0x22E0: the torque handed with it
    Vec4 linkPoseOffset;    // 0x22F0: armPartB's offset from the link pose on entering PLAYER_STATE_SWING, eased to zero (UpdateHookArmPose)
    Mat3 linkArmRotation;   // 0x2300: armPartB's rotation against the link pose, eased to identity (snapshotPoseFirst)
    Mat3 linkCaneRotation;  // 0x2330: the cane's, the same (snapshotPoseSecond)
    BlendItemSlot linkBlendItems[3]; // 0x2360: the toward, away and idle clips (links 0x157 to 0x159) and the
                            //        weights ControlPlayerOnHook gives them (CreateThreeEntryBlend)
    BlendAnimation* linkBlend; // 0x2384: the blend those weights go to
    f32 linkTowardRamp;     // 0x2388: eased to 1 pushing toward, 0 pushing away (ControlPlayerOnHook): splits the push weight between the toward and away clips
    f32 linkMoveRamp;       // 0x238C: eased to 1 while pushing, 0 while swinging free: the weight of the push clips against the idle one
    u8 reserved12[0x239C - 0x2390];
    s32 contextMode;        // 0x239C: its PlayerContextMode, the Circle move it is doing (player_state.h)
    TargetCurve* targetCurve; // 0x23A0: the curve the player sneaks along (FillPlayerPushRecord); its revealsPlayer set keeps him seen by agents (IsPlayerHiddenFromAgent)
    f32 targetCurvePos;     // 0x23A4: the player's place along targetCurve
    TargetPoint* targetPoint; // 0x23A8: the point he sneaks round; its revealsPlayer the same (IsPlayerHiddenFromAgent)
    f32 targetPointPlace;   // 0x23AC: the place on the point at 0x23A8 (UpdatePlayerInAir)
    Barrel* heldObject;     // 0x23B0: the barrel the player is in (PrunePlayerContacts, TestBarrelIgnoresContact)
    LeapTargetPoint* leapTarget; // 0x23B4: the leap target point the player leaps to (ControlPlayerInAir)
    SpirePoint* spire;      // 0x23B8: the spire leapt to (PLAYER_SUBSTATE_LEAP_TO_SPIRE) or stood on (PLAYER_CONTEXT_MODE_SPIRE), set by ChoosePlayerTargetByCost
    Rail* rail;             // 0x23BC: the rail leapt to (PLAYER_SUBSTATE_LEAP_TO_RAIL) or ridden (PLAYER_CONTEXT_MODE_RAIL), set by ChoosePlayerTargetByCost
    f32 railTime;           // 0x23C0: the curve time of the player's place on rail, kept nearest him (findNearestNearTime in ControlPlayerInContext and PinPlayerToSpireOrRail)
    f32 railDistance;       // 0x23C4: the same place as a length along the rail: the end ramps and the foot probes measure from it (FitPlayerFootToRail)
    s32 railReversed;       // 0x23C8: set while the player walks the rail against its direction (the stick's way, ControlPlayerInContext): his heading and the foot probes' offsets are turned round
    Vault* vault;           // 0x23CC: the vault Sly opens in PLAYER_CONTEXT_MODE_VAULT (ChooseNearbyPlayerTarget, HandleVaultNotification)
    PlacedObject* cane;     // 0x23D0: the cane (link 0x16F): the trail follows it, the tip hangs from it
    PlacedObject* caneTip;  // 0x23D4: its tip (link 0x170): what reaches a hook and picks an attack's side
    PlacedObject* climbCane; // 0x23D8: the cane on a climbable (link 0x173), swapped in for PLAYER_CANE_MODE_CLIMB and CLIMB_RELEASE [inference]
    s32 hurtExitMark;       // 0x23DC: set to -1 on leaving PLAYER_STATE_HURT (SetPlayerState); never read
    Vec4 climbHandPoint;    // 0x23E0: armPartA's point in pathIdleAnim, in the player's frame, x averaged with climbFootPoint's and y zeroed (CreatePlayerClimbBlend): where the player holds the path
    Vec4 climbFootPoint;    // 0x23F0: footB's point in the same, likewise
    Vec4 pathPoseOffset;    // 0x2400: the hand point's gap from the climbable on grabbing (SetPlayerState), eased to zero each frame (ControlPlayerClimbing) so that the grab closes smoothly; PinPlayerToClimbable and AddPlayerObjectContacts add it
    f32 pathPos;            // 0x2410: the length along climbable the player climbs at (ControlPlayerClimbing moves it, StepPlayerClimbing and PinPlayerToClimbable place him there)
    f32 pathSpeed;          // 0x2414: the speed along it (CapturePlayerPose scales the path's direction by it)
    f32 pathSpeedEased;     // 0x2418: the climb's speed eased (g_pathSpeedEaseRate), signed by the way he faces; past g_pathTurnThreshold against it he turns round (ControlPlayerClimbing)
    s32 pathStickSide;      // 0x241C: a PathStickSide: the way along the climbable or rail the stick holds, kept until the stick lets go or pushes hard the other way (ControlPlayerClimbing, ControlPlayerInContext)
    f32 boundsRadius;       // 0x2420: the radius the bounds are expanded by around each point
    f32 caneModeEndTime;    // 0x2424: the clock time the cane's reach or strike ends (a pulled pickup arrives by then)
    MemberObject* memberGroup; // 0x2428: the member object (class 0x77) or member group (class 0x78) LoadPlayer finds or builds here (FindOrBuildMemberGroup), or 0; no code reads it back
    f32 spinTargetRate;     // 0x242C: the angular rate the spin approaches
    f32 spinRate;           // 0x2430: the angular rate
    f32 spinAngle;          // 0x2434: the spin angle
    Collider* containingCollider; // 0x2438: the liquid volume the player is in (message 10 names it, 11 releases it); UpdatePlayerWaterContact tests a water one
    TextureRenderObject* textureObject; // 0x243C
    Vec4U footstepCues[5];  // 0x2440: per walk clip, the two step points of its phase and their volumes (PlayFootstepSound): [0] the run and the context move, [1] the eight-way walk and the invisible sneak, [3] the sneak, [4] the reversed sneak; g_footstepCueDefaults0 to 4 at set-up (InitPlayer)
    ChainLink* tailChain;   // 0x2490: link 0x51; StartPlayer sets its iterations to 2, SetPlayerState its gravity (down when hurt, up in water): Sly's ringed tail, the chain links the levels hang under Sly (the developers name his tail's code as the fire slugs' and the van's raccoon tail's, the two other users of chain links)
    ChainLink* secondChain; // 0x2494: link 0x5A; SetPlayerState gives it the same gravity as tailChain on entering and leaving HURT
    s32 canDoubleJump;      // 0x2498: set by a jump, cleared by the double jump and the air moves
    f32 airEntryMark;       // 0x249C: set to F32_MAX on entering PLAYER_STATE_AIR (SetPlayerState); never read
    Collider* ledgeCollider; // 0x24A0: the collider whose ledge the player holds
    u8 reserved13[0x24B0 - 0x24A4];
    u8 ledgeLocalPoint[0x10]; // 0x24B0: filled by TransformPointBetweenFrames (PrunePlayerContacts)
    Vec4 ledgeOffset;       // 0x24C0: the offset ComputeLedgeOffsetForContact gives
    Vec4 ledgeSlack;        // 0x24D0: the difference that is eased back to zero
    Vec4 ledgeHandOffset;   // 0x24E0: the offset subtracted after rotating by the pose matrix
    s32 ledgeKind;          // 0x24F0: handed to ComputeLedgeOffsetForContact with ledgeFeature (UpdatePlayer)
    MeshFeature ledgeFeature; // 0x24F4: the mesh feature of the ledge contact on the ledge's side (BodyContact::featureEnd0 or featureEnd1, UpdatePlayerInAir): a vertex, an edge or a face by ledgeKind
    PlacedObject* rigObject; // 0x24F8: the object of link id 0x60 (g_playerObjectLinks); SetPlayerPartLayers calls its chooseActiveAttachments
    Attachment* rigSumPoseSource; // 0x24FC: a child-sum pose source on rigObject (StartPlayer); the pointer is never read
    OwnerSnapshotAttachment* rigAttachment; // 0x2500: the matrix attachment on rigObject (StartPlayer); SetPlayerPartLayers sets its positionMode and the arms' and feet's
    OwnerSnapshotAttachment* armAttachmentA; // 0x2504: the matrix attachment on armPartA (StartPlayer); its offset follows the push while no cane mode is on
    OwnerSnapshotAttachment* armAttachmentB; // 0x2508: the same on armPartB
    OwnerSnapshotAttachment* footAttachmentA; // 0x250C: footA's matrix attachment (AddMatrixAttachment kind 7), on while PLAYER_PART_LAYER_FEET is set (SetPlayerPartLayers); also given to MeasurePlayerFootProbe and ProbePlayerFootGround with footProbeA
    OwnerSnapshotAttachment* footAttachmentB; // 0x2510: the same for footB, with footProbeB
    OwnerSnapshotAttachment* selfPoseSource; // 0x2514: the player's own pose source
    OwnerSnapshotAttachment* rigPoseSource; // 0x2518: the pose source on rigObject
    OwnerSnapshotAttachment* snapshotPoseFirst; // 0x251C: a snapshot pose source on armPartB
    OwnerSnapshotAttachment* snapshotPoseSecond; // 0x2520: a snapshot pose source on cane
    u8 reserved14[0x2530 - 0x2524];
    Vec4 poseOffset;        // 0x2530: an offset of the pose eased to zero (CapturePlayerPose)
    BlendItemSlot attackBlendA[2]; // 0x2540: the blend set up for PLAYER_CANE_MODE_ATTACK_A (AimPlayerCaneAttackAhead), with its animation
    Animation* attackAnimA; // 0x2558: the animation of PLAYER_CANE_MODE_ATTACK_A
    BlendItemSlot attackBlendB[2]; // 0x255C: PLAYER_CANE_MODE_ATTACK_B's
    Animation* attackAnimB; // 0x2574: the animation of PLAYER_CANE_MODE_ATTACK_B
    BlendItemSlot attackBlendAStanding[2]; // 0x2578: PLAYER_CANE_MODE_ATTACK_A_STANDING's
    s32 attackAnimAStanding; // 0x2590: the animation of PLAYER_CANE_MODE_ATTACK_A_STANDING
    BlendItemSlot attackBlendBStanding[2]; // 0x2594: PLAYER_CANE_MODE_ATTACK_B_STANDING's
    s32 attackAnimBStanding; // 0x25AC: the animation of PLAYER_CANE_MODE_ATTACK_B_STANDING
    Animation* recoilAnimA; // 0x25B0: the animation of PLAYER_CANE_MODE_RECOIL_A (SetPlayerCaneMode)
    Animation* recoilAnimB; // 0x25B4: that of PLAYER_CANE_MODE_RECOIL_B
    Animation* diveAnim;    // 0x25B8: link 0x105; SetPlayerState plays it in PLAYER_SUBSTATE_DIVE
    Animation* diveAnim32;  // 0x25BC: link 0x106; SetPlayerState plays it in PLAYER_SUBSTATE_DIVE_32, which nothing enters
    Animation* jumpAttackAnim; // 0x25C0: link 0x107; SetPlayerState plays it in PLAYER_SUBSTATE_JUMP_ATTACK
    u8 reserved15[0x25C8 - 0x25C4];
    Animation* markerAnim;  // 0x25C8: the animation whose markers state 8 reads (StepPlayerInAir) and whose marker 0x1BB UpdatePlayerInAir reads
    Animation* binocucomRaiseAnim; // 0x25CC: link 0x109; SetPlayerState plays it on BINOCUCOM_RAISE, and its end queues BINOCUCOM_LOOK (HandlePlayerNotification); when it is null, ControlPlayer moves on after 0.5 s
    Animation* binocucomLowerAnim; // 0x25D0: link 0x10A; the same for BINOCUCOM_LOWER, whose end queues standing (after 0.25 s when it is null)
    Animation* rollAnim;    // 0x25D4: link 0x11A; SetPlayerState plays it in ROLL, ROLL_AIRBORNE and ROLL_END
    Collider* attackVolumes[5]; // 0x25D8: by AttackVolume; the collider ApplyPlayerAttackHits reaches with in each attack
    s32 foundNodeCount;     // 0x25EC: the number of foundNodes entries (ApplyPlayerAttackHits adds up to 32); cleared by the cane attacks (SetPlayerCaneMode)
    PlacedObject* foundNodes[32]; // 0x25F0: the objects ApplyPlayerAttackHits's events reached, which DeliverObjectEvent skips
    BodyContact* queryContacts; // 0x2670: contacts ApplyPlayerAttackHits reads, then gives back to the world's pool
    CameraZone* forcedCameraZone; // 0x2674: the camera zone the player has forced on while sneaking or collecting a key (SetPlayerState); SetPlayerSneakPhase compares it with ownCameraZone
    CameraZone* ownCameraZone; // 0x2678: the record ResetPlayerCameraZone fills
    CameraZone* keyCollectedCameraZone; // 0x267C: link 0x169; on KEY_COLLECTED SetPlayerState makes it forcedCameraZone and forces it to state 1
    f32 poseStampTime;      // 0x2680: the last time the pose was stamped (CapturePlayerPose)
    s32 sneakPhase;         // 0x2684: a SneakPhase
    f32 sneakPhaseTime;     // 0x2688: the time the phase was set (SetPlayerSneakPhase); never read
    s32 cameraSpringMode;   // 0x268C: 0, 1 or 2: the camera's spring set
    Vec4 cameraLookPoint;   // 0x2690: the point the follow camera looks at in spring mode 2: ahead of the player along the sneak by sneakPeakWeight (UpdatePlayerInAir sets it)
    f32 sneakPeakWeight;    // 0x26A0: the largest weight of the sneak's first or second slot in sneak phase 1 or 2 (UpdatePlayerContextAnimation); cleared by SetPlayerSneakPhase
    SoundLevelEntry* soundLevelEntry; // 0x26A4: the pushed sound level
    s32 ringCount;          // 0x26A8: the number of ring anchors (ResolvePlayerRingAnchors: 7)
    RingAnchor* ringAnchors; // 0x26AC: the parts the shock and burn rings go around (g_playerRingAnchors)
    void (*pendingCallback)(Player* self); // 0x26B0: set by SetPlayerCallback, taken and called once by RunPlayerCallback
    HitRequest lastHit;     // 0x26B4: the last hit taken (ApplyHitToPlayer); its callback is called once
    s32 pulseActive;        // 0x26C4: a Lucky Charm took a counted hit (ApplyHitToPlayer): Sly is immune to every hit but water and pits (IsPlayerImmuneToHit), which then cost nothing once RecoverPlayerFromHit has cleared hitCounted, and his outline pulses red (QueuePlayerEffectRingDraw); cleared pulseFadeDuration after he leaves PLAYER_STATE_HURT (UpdatePlayer)
    f32 pulseStartTime;     // 0x26C8: the clock at that hit, the phase of the red pulse
    f32 pulseFadeStart;     // 0x26CC: F32_MAX while hurt, the clock when PLAYER_STATE_HURT ended: the protection and the red fade from there (SetPlayerState)
    f32 pulseFadeDuration;  // 0x26D0: 2 s (InitPlayer): how long the protection lasts after the hurt state; Mz. Ruby's fight sets its own
    KeyLock* keyLock;       // 0x26D4: the key lock whose key scene the player plays (state 9, RunPlayerQueuedActivations)
    HitStamp hitStamps[8];  // 0x26D8: the objects UpdatePlayerWaterContact hit and when

    s32 padSelectMode;      // 0x2718: a PathMoveMode (SetPlayerPadSelectMode)
    MemberObject* landingListener; // 0x271C: link 0x185; sent an empty message when the player lands from the air on the ground or in a sneak (SetPlayerState)
    MemberObject* perchLandingListener; // 0x2720: link 0x186; the same for a landing on a rail or a spire
    f32 outerFadeScale;     // 0x2724: 1.0 at set-up (InitPlayer)
    f32 innerFadeScale;     // 0x2728: 1.0 at set-up
    BaseObject* invisibilityObject; // 0x272C: link 0x18B; added to its parent on entering PLAYER_CONTEXT_MODE_INVISIBLE, removed on leaving PLAYER_STATE_CONTEXT: the invisibility's effect, an effect spawner (class 0x50) under Sly in every level that places him
    s32 hitCounted;         // 0x2730: set when a hit costs a charm or a life (ApplyHitToPlayer); RecoverPlayerFromHit takes the charm (FinishSwitchedCollider) and clears it; ContinueAfterPlayerKnockback, landing Sly on a target, takes the charm without clearing it
    f32 buttonPressTime;    // 0x2734: the time Cross was last pressed in PLAYER_STATE_HURT with a Lucky Charm (ControlPlayer)
    s32 pressArmed;         // 0x2738: set between the hurt clip's markers 0x15E and 0x15F: a Cross press within g_hurtRecoverPressWindow then runs the hit's callback at once (ControlPlayer)
    MeshMotion* savedHook;  // 0x273C: the hook (+0x3C8) put aside on entering state 13, given back on leaving it (SetPlayerState)
    EntryQueue* entryQueue; // 0x2740: the entry queue that drives it (BindEntryQueueToObject, UnbindEntryQueue)
    s32 slowMotionOn;       // 0x2744: set while the Slow power-up holds the game at g_slowTimeScale (UpdatePowerUps); without Perpetual Slow Motion cleared on landing (SetPlayerState) and on a jump in the air with Triangle up (ControlPlayer)
    f32 speedUpAmount;      // 0x2748: the Fast power-up's speed-up, 1 while Triangle is held, eased back to 0 (UpdatePowerUps)
    Animation* decoyAnim;   // 0x274C: link 0x153; SetPlayerState plays it in state DECOY; it sets the decoy out [inference: its script]
    Decoy* decoy;           // 0x2750: link 0x151, needed by POWER_UP_DECOY; entering state DECOY puts it under Sly, out of the world, for decoyAnim to set out [inference]; agents chase it (SetAgentDecoyTarget); the player hands it contacts (PrunePlayerContacts)
    Animation* stunAnim;    // 0x2754: link 0x154; SetPlayerState plays it in state STUN; in the levels a clip event of it starts the Stun's flash bang, the screen flash (class 0x91) under Sly
    f32 stunTime;           // 0x2758: when the stun was last turned on or off (SetStunActive); UpdatePowerUps ends the stun 3 seconds after it
    s32 stunActive;         // 0x275C: set while the stun is on (SetStunActive): guards keep their state and facing
    Animation* mineDropAnim; // 0x2760: link 0x155; SetPlayerState plays it in MINE_DROP
    Animation* mineDetonateAnim; // 0x2764: link 0x156; SetPlayerState plays it in MINE_DETONATE
    s32 targetMemoCount;    // 0x2768: how many targetMemo entries are used (up to 0x20)
    u8 reserved16[0x2770 - 0x276C];
    TargetMemo targetMemo[32]; // 0x2770: the places it has stood (RecordPlayerTargetMemo)
    union {
        Vec4 contactQuads[2]; // 0x2B70: the two quads TossPlayerAtTarget copies from what ComputeTargetArc takes
        struct {
            BaseObject* touchedObject; // 0x2B70: the object it touches (UpdatePlayerHurt, ContinueAfterPlayerKnockback)
            u8 reserved17[0x2B90 - 0x2B74];
        };
    };
    u8 reserved18[0x2BB0 - 0x2B90];
    Vec4 savedVelocity;     // 0x2BB0: the velocity put aside by a request
    Vec4 savedSpin;         // 0x2BC0: the spin put aside by a request
    StepSequence* pendingCaption; // 0x2BD0: the conversation ReceivePlayerNode was handed, shown once the Binocucom is up (PLAYER_SUBSTATE_BINOCUCOM_LOOK)
    s32 binocucomBlocked;   // 0x2BD4: a bool script property: the Binocucom is lowered and cannot be raised, and L1 replays only a framed caption (ControlPlayer)
    s32 probeContactsDisabled; // 0x2BD8: set, the player adds no probe contacts
    BaseObject* penalizedTarget; // 0x2BDC: the spot Sly last left for the air (a hook, climbable, target curve or point, spire or rail; SetPlayerState), cleared when he leaves the air: AddRepeatTargetPenalty adds g_repeatTargetPenalty to it
    KeyLock* keyLockActivation; // 0x2BE0: a locked key lock Sly is to try (QueuePlayerWalkerActivation), taken by RunPlayerQueuedActivations
    Pickup* firstActivation; // 0x2BE4: QueuePlayerFirstActivation
    Pickup* secondActivation; // 0x2BE8: QueuePlayerSecondActivation
    u8 reserved19[0x2BF0 - 0x2BEC];
};

// Class 0x08: a character the AI drives (state machine, path, targets, attacks). The base of the
// guards (FlashlightGuard, ConeGuard), the bosses and the minigame creatures (Piranha, Chicken,
// BombRooster); its squad, alert and search fields serve the guards.
struct Agent : TurningCollider {
    GuardSquad* squad;      // 0x720: the GuardSquad it belongs to, which holds the alert shared by its guards
    s32 state;              // 0x724: its AgentState
    f32 stateTime;          // 0x728: the clock when the state last changed
    s32 requestBits;        // 0x72C: bit 0 asks to change state to requestedState, bit 1 to end the second player
    s32 requestedState;     // 0x730: the state ApplyPendingAgentChanges hands to ChangeAgentState (0 from SetAgentPatrolClip)
    PlacedObject* sightOrigin; // 0x734: link 0x50 (g_agentStartLinks); when set, CanFlashlightGuardSeeTarget casts its sight rays from this object's position instead of its own
    ValueRange attackRange; // 0x738: the distances it attacks a target at (0 to 300 at set-up; CanAgentAttackTarget)
    f32 attackCooldownMin;  // 0x740: the shortest wait after an attack before the next
    f32 attackCooldownMax;  // 0x744: the longest
    f32 nextAttackTime;     // 0x748: the clock before which it does not attack (set on leaving AGENT_STATE_ATTACK)
    f32 attackAngleLimit;   // 0x74C: the widest bearing to a target it attacks, in radians
    Animation* patrolClip;  // 0x750: link 0x194 (g_agentStartLinks) or SetAgentPatrolClip; its track for the guard is the patrol route and its object-callback events the patrol stops
    AnimationPlayer* patrolPlayer; // 0x754: plays patrolClip in PATROL and IDLE, and a patrol stop's animation in PATROL_ACTION (PlayAgentPatrolStopAnimation); its attachments steer the guard (mode 5)
    IdObjectSlot stateClips[17]; // 0x758: ids -1 at set-up (init)
    AnimationPlayer* statePlayer; // 0x7E0: another (SeekAnimationPlayer, SetAnimationPlayerSpeed)
    s32 clipGroupCount;     // 0x7E4
    AgentClipGroup clipGroups[8]; // 0x7E8
    Animation* lastClip;    // 0x868: the clip the state player last played
    f32 lastClipPhase;      // 0x86C: how far through lastClip it was
    IdObjectSlot secondaryClips[17]; // 0x870: ids -1 at set-up (init); each a mesh the agent's mesh follows in that state (EnterAgentState)
    Collider* defaultSecondaryClip; // 0x8F8: the first secondary clip StartAgent finds, followed in states without one
    u8 reserved1[0x900 - 0x8FC];
    Vec4 searchSpot;        // 0x900: where its squad sends it to search (AssignGuardSquadSearchSpots)
    f32 searchHeading;      // 0x910: its heading there
    f32 patrolResumeTime;   // 0x914: the patrolClip time PATROL starts patrolPlayer at (the return's goal, or where a patrol stop was reached)
    f32 patrolSavedTime;    // 0x918: patrolPlayer's time when PATROL was left for anything but IDLE; SetAgentPatrolClip sets the new clip's time nearest the guard
    f32 patrolSavedSpeed;   // 0x91C: patrolPlayer's speed then; 1 again on entering RETURN
    s32 patrolReturnMode;   // 0x920: an AgentPatrolReturnMode, how RETURN picks its point on the patrol route (script property)
    s32 pathGraphId;        // 0x924: the id of the point graph its paths are found on, -1 none (script property, SetAgentPathGraphId)
    PointGraphObject* pathGraph; // 0x928: the point graph of pathGraphId (FindNearestObjectById), 0 for straight paths
    s32 pathCount;          // 0x92C: how many pathPoints are in use (2..16)
    s32 pathIndex;          // 0x930: the path point it heads for; pathCount once every point is passed
    u8 reserved2[0x940 - 0x934];
    Vec4 pathPoints[16];    // 0x940: the path from where it stood to snappedGoal (FindOwnerGraphPath fills them; BuildAgentPath writes a two-point path itself)
    Vec4 goalPoint;         // 0xA40: the last point SetAgentGoalPoint was given
    Vec4 snappedGoal;       // 0xA50: goalPoint snapped onto pathGraph, the end of the path; kept while pathValid is set
    s32 pathValid;          // 0xA60: set by BuildAgentPath; cleared when the goal moves more than g_agentGoalReplanDistance, the path graph changes, a leap starts or lands, or the guard unregisters
    f32 pathBuiltTime;      // 0xA64: the clock when BuildAgentPath last built the path; a valid path is built again after g_agentPathRebuildInterval
    s32 hitsLeft;           // 0xA68: the damaging hits it survives: a hit with hitsLeft above 0 hurts it (AGENT_STATE_HURT uses one up), one at 0 defeats it. A property (object_host_functions.cpp, offset 2664), 0 unless the level sets it, so by default one hit defeats a guard; HandleMurrayObjectEvent and DecrementMzRubyBossGauge also write it, and Muggshot's HURT gives one back
    s32 hurtSteers;         // 0xA6C: set, in AGENT_STATE_HURT it steers with rates eased by the hurt clip's progress instead of StepTurningCollider (StepAgent)
    f32 fadeDelay;          // 0xA70: the wait after the defeat clip before it fades out (EnterAgentState, when fadesOut is set)
    PatrolStop* patrolStop; // 0xA74: the patrol stop patrolClip reached (OBJECT_NOTIFY_ANIMATION_OBJECT), whose animation PATROL_ACTION plays
    s32 attackPartCount;    // 0xA78: the number of attackParts (AddAgentAttackPart)
    AgentAttackPart attackParts[4]; // 0xA7C: the parts of it whose contact hits (each with the hit kind it sends)
    BodyContact* attackContacts; // 0xAAC: the contacts CollideAgentWithObject gathers; DeliverAgentAttackHits handles
                            // and frees them
    Vec4 launchVelocity;    // 0xAB0: the velocity DeliverAgentAttackHits launches an object with
                            // (LaunchObjectWithAgentVelocity hands it on)
    s32 ignoresAttackGrace; // 0xAC0: set, its attack parts hit the player even in the first AGENT_PLAYER_ATTACK_GRACE of the player's attack on it (DeliverAgentAttackHits)
    s32 hitClipCount;       // 0xAC4: the number of hitClips entries (AddAgentHitClip)
    AgentHitClip hitClips[4]; // 0xAC8: the clips particular attacks play as the hurt or defeat clip (HandleAgentObjectEvent)
    s32 hasMemberGroupId;   // 0xAF8: set by SetAgentMemberGroupId: memberGroup is looked up by memberGroupId instead of gathered
    s32 memberGroupId;      // 0xAFC
    BaseObject* memberGroup; // 0xB00: the object of memberGroupId, or the member objects under the agent (FindOrBuildMemberGroup, PostLoadAgent); its spawner members make the hit effects (HandleAgentObjectEvent)
    s32 hasProjectilePoolId; // 0xB04: a flag (1 from SetAgentProjectilePoolId, tested by StartAgent)
    s32 projectilePoolId;   // 0xB08
    ObjectPool* projectilePool; // 0xB0C: the pool of objects it throws at its target (marker 0x1A5)
    s32 defeatedFlagIndex;  // 0xB10: its bit in the flag table, set when it is defeated so that it stays gone
    s32 usesStartPhase;     // 0xB14: set at set-up, cleared once ResetRootRestFrames has run
    f32 startPhase;         // 0xB18: the fraction of the clip a state-2 clip starts at
    s32 usesPitch;          // 0xB1C: set when it faces with a pitch as well as a yaw
    f32 pitchAimLift;       // 0xB20: added to the height difference to its goal when it pitches toward a target (the pursuit states, FaceAgentAlongPath) [inference: aims at the target's body, not its feet]
    f32 pitch;              // 0xB24: the facing pitch
    u8 reserved3[0xB30 - 0xB28];
    f32 chaseTurnCoefficients[3]; // 0xB30: a quadratic in the distance to its goal that scales its turn blend while chasing; 1, 0, 0 at set-up
    u8 reserved4[0xB40 - 0xB3C];
    s32 hasSecondaryTarget; // 0xB40: set to 1 with secondaryTarget (SetAgentSecondaryTarget)
    s32 repicksSecondaryTarget; // 0xB44
    PlacedObject* secondaryTarget; // 0xB48
    s32 secondaryTargetKey; // 0xB4C: the id of the objects PickAgentSecondaryTarget picks from
    BaseObject* decoyTarget; // 0xB50: the decoy it goes after while the squad is not alerted [inference: the Decoy power-up]
    BaseObject* target;     // 0xB54
    s32 coinDropCount;      // 0xB58: the coins it drops when defeated (CoinDropCount), COIN_DROP_ASSISTED at set-up, 0 none
    u8 reserved5[0xB60 - 0xB5C];
    u8 coinDropOffset[0x10]; // 0xB60: where they drop from, in its own frame
    s32 coinDropKeepsCountdowns; // 0xB70: set, its drop does not advance the assist controller's countdowns
    Agent* copySource;      // 0xB74: the object CopyAgent copied it from, where its clips are looked up
    s32 followsClipMotion;  // 0xB78: set while the clip's own motion moves it
    s32 facingLocked;       // 0xB7C
    s32 facingHeld;         // 0xB80: set, IsAgentFacingBlocked reports facing blocked (no writer by name)
    s32 stateLocked;        // 0xB84
    s32 stateForced;        // 0xB88
    s32 loopBackArmed;      // 0xB8C
    s32 leapActive;         // 0xB90: set between the clip's markers 0x1AC and 0x1AD
    f32 leapSpan;           // 0xB94: the x distance of the leap in the clip's motion
    f32 leapDuration;       // 0xB98: the time the leap lasts in the clip
    ValueRange leapFractionRange; // 0xB9C: the share of the leap's own length a leap covers (1 to 2.5 at set-up)
    f32 arrivalTime;        // 0xBA4: the clock when the leap lands (0 when none)
    u8 reserved6[0xBB0 - 0xBA8];
    Vec4 hermiteEnd;        // 0xBB0: the end point of the leap curve
    Vec4 hermiteEndVelocity; // 0xBC0: the end velocity of the leap curve
    f32 pushTurnFraction;   // 0xBD0: the share of the turn toward an object event's push it makes (1 at set-up, 0 for Murray)
    s32 fadesOut;           // 0xBD4: set when state 11 fades the object out
    u32 requestsBlocked;    // 0xBD8: set to refuse requests and object events
    s32 turnsToPush;        // 0xBDC: 1 at set-up
    ValueRange tauntDelayRange; // 0xBE0: the shortest and longest wait after the player is hit before it taunts
    f32 groundFriction;     // 0xBE8: the friction of its ground contacts (ComputeAgentContactValue), 1.25 at set-up
    s32 bindingKey;         // 0xBEC: the id its state player's extra target binding uses (-1 none)
    s32 bindingObject;      // 0xBF0: the object that binding gives the state player
    f32 searchEndTime;      // 0xBF4: the clock when it stops searching after its squad has (g_guardSearchTimeRange)
    f32 alertReactTime;     // 0xBF8: FLT_MAX at set-up: the clock when it reacts to its squad's alert; now for the guard that saw the target, later for the others (g_guardAlertReactDelayRange)
    f32 tauntTime;          // 0xBFC: the clock when it taunts (AGENT_STATE_TAUNT)
    f32 loseTargetTime;     // 0xC00: the clock when it gives the chase up after the alert ends (g_guardLoseTargetDelayRange)
    s32 contactsDisabled;   // 0xC04: set in states 11 and 16
    s32 alignsToFloor;      // 0xC08: set, UpdateAgent turns it to the floor's normal
    u8 reserved7[0xC10 - 0xC0C];

    const AgentDescriptor* desc08() const { return (const AgentDescriptor*)desc; }
};

struct Rat;
// 0x09, the flashlight guard: it sees only what its beam (a class 0x60 volume it aims,
// AimFlashlightBeam) takes in, or what comes close to it. The Binocucom labels the levels hang on
// these guards name the four flashlight guards and no other: H.P. Squidcraft, Vinnie the Pincher,
// Mojo Dupree and General Tso.
struct FlashlightGuard : Agent {
    s32 beamId;             // 0xC10: the id of its beam
    FlashlightBeam* beam;    // 0xC14: its beam, a class 0x60 volume whose scale it sets (1.0 calm, 1.3 searching or alerted)
    f32 reachRadius;        // 0xC18: outside the beam, it sees a target no further than this horizontally (300 at set-up)
    f32 reachHeight;        // 0xC1C: and no further than this above or below (300)
    f32 closeRadius;        // 0xC20: the distance that counts as near, which only pushes the sneak sound level (2000)
    f32 closeHeight;        // 0xC24: the height difference that counts as near (300)
    s32 closeZoneId;        // 0xC28: the id of the zone that counts as near instead
    PlacedObject* closeZone; // 0xC2C: the object of id closeZoneId, whose shape CanFlashlightGuardSeeTarget tests
    BaseObject* lookTarget; // 0xC30: the object of its look entry for the current state (EnterFlashlightGuardState), which the beam aims at while the squad is calm, searching or alerted (without a squad it aims ahead)
    AimAttachment* beamAim; // 0xC34: the attachment that aims the beam (AimFlashlightBeam)
    IdObjectSlot lookEntries[17]; // 0xC38: ids -1 at set-up (InitFlashlightGuard), resolved by ResolveFlashlightGuardObjects
    SoundLevelEntry* soundLevel; // 0xCC0: a sound level (-0x14) pushed while the target is within closeRadius
    s32 searchLoopCount;    // 0xCC4: the state clip's loops since it entered AGENT_STATE_SEARCH (HandleFlashlightGuardNotification, AnswerFlashlightGuardSearchPoll)
    s32 alwaysSees;         // 0xCC8: set, CanFlashlightGuardSeeTarget reports the target seen at once
    s32 blinded;            // 0xCCC: set, CanFlashlightGuardSeeTarget reports nothing seen
    s32 sightFlags;         // 0xCD0: FlashlightSightFlag bits
    s32 excludedCount;      // 0xCD4
    IdObjectSlot excludedObjects[5]; // 0xCD8: excludedCount of them, resolved by the start method (StartFlashlightGuard)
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
    f32 leashDistance;      // 0xC10: the furthest the target may be from its home
    f32 leashHeight;        // 0xC14: the greatest height difference to a target
    s32 zoneId;             // 0xC18: the id of the zone the target must be in
    PlacedObject* zone;   // 0xC1C: the object of zoneId, whose shape replaces the leash's distance tests (CanConeGuardSeeTarget)
    f32 nearRange;          // 0xC20: the distance inside which the full angle holds
    f32 farRange;           // 0xC24: the distance beyond which a target is refused
    f32 farAngle;           // 0xC28: the widest bearing at farRange
    f32 nearAngle;          // 0xC2C: the widest bearing at nearRange
    s32 sightZoneId;        // 0xC30: the id of the zone that skips the angle test
    PlacedObject* sightZone; // 0xC34: the object of sightZoneId: a target inside its shape is seen whatever its distance and bearing, still subject to the leash and to hiding
    union {
        struct {
            s32 engaged;    // 0xC38: set when the target was found free (CanConeGuardSeeTarget)
            s32 launched;   // 0xC3C: set when an object pool launches it (LaunchChosenPoolObject): it then always sees
        };
        s64 engagedOrLaunched; // 0xC38: both, tested as one doubleword
    };
    s32 disabled;           // 0xC40: set, it sees nothing (CanConeGuardSeeTarget; a property, object_host_functions.cpp, offset 3136)
    u8 reserved[0xC50 - 0xC44];
};

typedef char check_ConeGuard[sizeof(ConeGuard) == 0xC50 ? 1 : -1];

// 0x0B, Sir Raleigh, the boss of episode 1 (MarkBossBeaten(1)): a cone guard that bounces after Sly
// over a ring of six platforms and, once his bounces run out, gives the chase up; he takes four
// hits, each moving him to his next phase (RaleighPhase, boss_stage.h).
struct RaleighBoss : ConeGuard {
    StateGraph* stateGraph; // 0xC50: the graph of his phase walker
    StateWalker* stateWalker; // 0xC54: his phase walker
    s32 phase;              // 0xC58: his RaleighPhase
    s32 bouncesLeft;        // 0xC5C: 5 at each chase (8 when, outside phase 3, it starts within 300 of initialPos); at 0 he no longer sees Sly (CanRaleighBossSeeTarget) and gives the chase up [inference: deflated, open to the cane]
    BaseObject* returnObject; // 0xC60: link 0x2E7, found in the world: what he heads back to (AGENT_STATE_RETURN) unless disabled
    PlacedObject* platforms[6]; // 0xC64: the six platforms, which the contact-ignore test never ignores (TestRaleighBossIgnoresContactExceptPlatforms)
    PlacedObject* lastPlatform; // 0xC7C: the platform he last landed on in RALEIGH_PHASE_3
    s32 phaseFlagIndices[4]; // 0xC80: a flag table bit per phase, set by its hit
    s32 phasesLeft;         // 0xC90: the hits still to land; no code reads it
    u8 reserved[0xCA0 - 0xC94];
};

// 0x0C, Muggshot, the boss of episode 2 (MarkBossBeaten(2)): fires his two guns in three fights
// (MuggshotStage, boss_stage.h). A hurt never uses up a hit (EnterMuggshotBossState): the level's
// script ends each fight (AdvanceMuggshotBossPhase) and he retreats to the next [inference: when
// Sly has turned the mirrors' light on him, which burns him].
struct MuggshotBoss : Agent {
    s32 disabled;           // 0xC10: a script property, as ConeGuard::disabled: while set he does not go for Sly (CanMuggshotBossSeeTarget)
    u8 reserved[0xC20 - 0xC14];
    PlayerBlendItem blendItems[6]; // 0xC20: the six entries of his chase clip's blend (CreateSixEntryBlend)
    BlendAnimation* blendView; // 0xE00
    s32 footAInFirstRange;  // 0xE04: footA's blend entry was in its cycle's first range last frame (UpdateMuggshotBossState)
    s32 footBInFirstRange;  // 0xE08: the same for footB
    StateGraph* walkerGraph; // 0xE0C
    StateWalker* walker;    // 0xE10: his stage walker (MuggshotStage keys); a script property
    BaseObject* returnObject; // 0xE14: a frame (class 0x73) the level's script sets: AGENT_STATE_RETURN heads for it
    ObjectPool* firstPool;  // 0xE18: Muggshot's first gun (link 0x440)
    ObjectPool* secondPool; // 0xE1C: his second gun (link 0x441)
    s32 ringAnchorCount;    // 0xE20: the number of ringAnchors
    RingAnchor* ringAnchors; // 0xE24: the burn ring's anchors (a copy of g_muggshotBossRingAnchors)
    s32 phase;              // 0xE28: the fights ended (AdvanceMuggshotBossPhase)
    s32 burning;            // 0xE2C: set between his clip's markers MUGGSHOT_MARKER_BURN_ON and _OFF: the burn ring is drawn
    Animation* phaseEndClips[3]; // 0xE30: the clip of each fight's end state (g_muggshotBossClipIds, ResolveAgentClip)
    s32 pendingWalkerTarget; // 0xE3C: the walker key to go to when state 16 ends
    Vec4 launchPoint;       // 0xE40: where his guns aim: the target a lead time ahead (UpdateMuggshotBossState)
};

// 0x0D, the Panda King, the boss of episode 4 (MarkBossBeaten(4)): each hit lowers his power meter;
// none of his attacks is in this class's code [inference: the agent's attack state with the clips
// the level gives it, and the level's script]. While the script has given him hit animations, a
// hit only counts, lowers the meter and plays one (HandlePandaKingBossObjectEvent); without them a
// hit goes the agent's way (hurt, or defeated at no hits left).
struct PandaKingBoss : Agent {
    s32 hitCount;           // 0xC10: one more for each hit he takes with hit animations set; no C reads it, but it is script property 0x18E (read and set), so the level script can
    Animation* hitAnimation; // 0xC14: the hit animations the script gives (SetPandaKingBossValues): the default, and a cane hit's in an A swing (PLAYER_CANE_MODE_ATTACK_A, _A_STANDING) or with no player
    Animation* altHitAnimation; // 0xC18: a cane hit's in any other cane mode (the B swings)
    Animation* thirdHitAnimation; // 0xC1C: the jump attack's
    AnimationPlayer* hitPlayer; // 0xC20: the animation player of the hit it plays, stopped and cleared once its speed is 0 (UpdatePandaKingBoss)
    s32 seesTarget;         // 0xC24: set by the level's script (property 0x48E); his sight test (CanPandaKingBossSeeTarget) gives it
    u8 reserved[0xC30 - 0xC28];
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
    s32 objectCount;        // 0xC10: the number of objects (AddMurrayObject)
    Agent* objects[4];      // 0xC14: the objects to be dealt with at stateTarget (a script built-in adds them)
    BaseObject* walkTarget; // 0xC24: a frame (class 0x73) RETURN heads for and IDLE faces along (script property)
    BaseObject* stateTarget; // 0xC28: a frame (class 0x73) CHASE heads for and FACE_TARGET faces along (script property); dropped once no object is left (HasAttachedSeekingTarget) and on entering RETURN
    Turret* partner;        // 0xC2C: the turret that covers it (StartTurret); leaving HURT calls its finishHit
    s32 hitKind;            // 0xC30: the HitKind of the last hit it took (ApplyHitToMurray): HIT_KIND_SINK picks the alternate clips
    s32 hitByTurretShot;    // 0xC34: set when the last hit was a HIT_KIND_KNOCKBACK from the partner's pool
    Animation* defeatClip;  // 0xC38: clip 0x16C
    Animation* hurtClip;    // 0xC3C: clip 0x16D
    Animation* defeatClipSink; // 0xC40: clip 0x16A, the defeat clip after a HIT_KIND_SINK
    Animation* hurtClipSink; // 0xC44: clip 0x16B, the hurt clip after a HIT_KIND_SINK
    u8 reserved[0xC50 - 0xC48];
};

// 0x0F, a piranha of Piranha Lake, the one level that holds them (twelve).
struct Piranha : Agent {
    LiquidVolume* liquid; // 0xC10: the liquid volume it rides (Piranha Lake's water: the class's only level), from
                            // OBJECT_NOTIFY_CONTACT_BEGAN/_ENDED; it swims only while set (StepPiranha)
    SpawnPoint* node; // 0xC14: the spawn point it came out of, one of the swamp skiff's (class 0x44, SpawnPiranhaAtRandomNode)
    s32 nearCollider;       // 0xC18: set within 1100 of the active collider on the ground, cleared past 2000 (CanPiranhaSeeTarget)
    u8 reserved[0xC20 - 0xC1C];
};

// 0x10, the chicken hunt agent: the base of the chicken (0x11) and the bomb rooster (0x12) of Down
// Home Cooking's chicken hunt. It adds only a link into the world's list of them
// (World::chickenHuntAgents: RegisterChickenHuntAgent, UnregisterChickenHuntAgent), which the
// chickens' fleeing (UpdateChickenFleeGoal) and the roosters' chain of blasts
// (ChooseBombRoosterState) walk.
struct ChickenHuntAgent : Agent {
    AgentListLink listLink;        // 0xC10: its link in World::chickenHuntAgents
    u8 reserved[0xC20 - 0xC18];
};

// 0x11, a chicken of the chicken hunt (Down Home Cooking): flees Sly, and each one caught adds to
// the hunt's count (EnterChickenState).
struct Chicken : ChickenHuntAgent {
    s32 targetNear;         // 0xC20: latched when the target is near and ahead of it
    s32 gaugeValue;         // 0xC24: 1 at set-up
    ChickenHuntSpawn* slot; // 0xC28: the spawn it came out of, until it starts to run
    s32 number;             // 0xC2C: its place in the order the agents started
};

// 0x12, a bomb rooster of the chicken hunt: released in pairs, it blows up on touching Sly or
// another rooster (ChooseBombRoosterState).
struct BombRooster : ChickenHuntAgent {
    ChickenHuntSpawn* slot; // 0xC20: the spawn it came out of, until it starts to run
    f32 runSpeed;           // 0xC24: the speed its running clip plays at, the manager's roosterRunSpeed when it was released (EnterBombRoosterState)
    u8 reserved[0xC30 - 0xC28];
};

// An entry of Mz. Ruby's table at 0xC6C (AddMzRubyBossSyncedPlayer adds one): an animation player
// and the number of beats its animation spans, whose speed SyncMzRubyBossPlayersToBeat keeps on
// her beat.
struct BeatSyncedPlayer {
    AnimationPlayer* player; // 0x00
    s32 beats;              // 0x04
};

// 0x13, Mz. Ruby, the boss of episode 3 (MarkBossBeaten(3)): counts beats at a tempo
// (UpdateMzRubyBoss) and sends notes to arrive on them, for her dodge collider to judge Sly's
// presses against (JudgeMzRubyDodgeInput); her fight's stages are MzRubyStage (boss_stage.h).
struct MzRubyBoss : Agent {
    Animation* noteClips[4]; // 0xC10: the clip she casts each note with, by MzRubyNote (g_mzRubyBossNoteClipIds)
    Animation* castClip;    // 0xC20: the clip of the note just scheduled, played on her next attack in a cast stage
    ObjectPool* notePools[4]; // 0xC24: the pools of note projectiles, by MzRubyNote (links 0x4E7 to 0x4EA)
    MzRubyTimeline* pendingTimeline; // 0xC34: the timeline to start when the beat clock restarts
    MzRubyTimeline* timeline; // 0xC38: the timeline she runs (EndMzRubyBossTimeline)
    MzRubyDodgeCollider* dodgeCollider; // 0xC3C: the active dodge collider (HandleMzRubyDodgeColliderActivation sets it)
    s32 castNote;           // 0xC40: the MzRubyNote just scheduled
    f32 castTime;           // 0xC44: the clock when it was scheduled
    BaseObject* faceObject; // 0xC48: a frame (class 0x73) the level's script sets: she goes to it in states 12 and 13 and, in the intro and after a hit, faces along it
    s32 callShown;          // 0xC4C: set while her call is shown (MZ_RUBY_TIMELINE_CALL_START to CALL_END); no reader
    StateGraph* walkerGraph; // 0xC50: the graph of her stage walker
    StateWalker* walker;    // 0xC54: her stage walker (MzRubyStage); a script property
    u8 reserved1[0xC5C - 0xC58];
    s32 tempo;              // 0xC5C: the tempo in beats a minute (SetMzRubyBossTempo)
    s32 responseDelayBeats; // 0xC60: the beats from a note to the press that answers it (SetMzRubyBossResponseDelay)
    f32 responseDelaySeconds; // 0xC64: the same in seconds: the note's flight time
    s32 syncedPlayerCount;  // 0xC68: the number of syncedPlayers (AddMzRubyBossSyncedPlayer)
    BeatSyncedPlayer* syncedPlayers; // 0xC6C: a 0x400-byte table of animation players kept on the beat (init)
    s32 bar;                // 0xC70: the bars counted (four beats each)
    s32 beat;               // 0xC74: the beats counted
    s32 beatInBar;          // 0xC78: the beat in the bar, 0 to 3
    f32 barPosition;        // 0xC7C: the position in the bar, in beats
    f32 lastBeatTime;       // 0xC80: the time of the last beat
    f32 nextBeatTime;       // 0xC84: the time of the next beat
    f32 beatLength;         // 0xC88: the beat length in use, in seconds
    f32 pendingBeatLength;  // 0xC8C: the beat length set, 60 over the tempo (taken at the bar)
    u8 reserved2[0xC94 - 0xC90];
    s32 slamGate;           // 0xC94: its MzRubySlamGate
    s32 ringAnchorCount;    // 0xC98: the number of ringAnchors
    RingAnchor* ringAnchors; // 0xC9C: the burn ring's anchors (a copy of g_mzRubyBossRingAnchors)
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
    s32 state;              // 0x720: the state SetHoverBlasterState sets (HOVER_BLASTER_STATE_*)
    f32 stateTime;          // 0x724: the clock when it last changed (SetHoverBlasterState); never read
    s32 tinted;             // 0x728: set while its color is blended
    f32 tintStartTime;      // 0x72C: the clock when it was last hit
    f32 tintFadeTime;       // 0x730: the clock when the hit state ended (FLT_MAX while in it)
    u8 reserved[0x738 - 0x734];
    s32 pressArmed;         // 0x738: set by message 0x15E, cleared by 0x15F
    s32 parkable;           // 0x73C: with Sly in the level it starts parked and Cross parks it
    BodyContact* heldContacts; // 0x740: the contacts with parts of a part mode (ExtractContactsByPartMode)
    PlacedObject* playerFrameObject; // 0x744: link 0x34E; the object whose frame the player takes
    PlacedObject* primaryPart; // 0x748: link 0x60; the part moved by springs
    OwnerSnapshotAttachment* primaryPartAttachment; // 0x74C: its matrix attachment (StartHoverBlaster)
    PlacedObject* secondaryPart; // 0x750: link 0x50
    OwnerSnapshotAttachment* secondaryPartAttachment; // 0x754
    StateGraph* walkerGraph; // 0x758
    StateWalker* walker;    // 0x75C: a handle (SetStateWalkerTarget, TeleportStateWalker take it)
};
typedef char check_HoverBlaster[sizeof(HoverBlaster) == 0x760 ? 1 : -1];

// Class 0x15 (chest_hunt.cpp), the submarine Sly drives in Treasure in the Depths, its only
// level: the left stick moves it (SUBMARINE_MOVE_STICK_THRESHOLD), the right aims (and fires
// [inference]) past SUBMARINE_AIM_STICK_THRESHOLD; it starts with its start animation and leaves
// the level with its exit animation once the hunt is done. Formerly named WalkerCollider.
struct Submarine : SwitchedCollider {
    s32 state;              // 0x610: its SubmarineState, -1 at set-up
    s32 aimState;           // 0x614: its SubmarineAimState, -1 at set-up
    f32 heading;            // 0x618: the heading of the left stick
    f32 stickLength;        // 0x61C: how far the left stick is pushed
    f32 aimHeading;         // 0x620: the heading of the second stick
    f32 aimLength;          // 0x624: how far the second stick is pushed
    f32 speedScale;         // 0x628: the scale of the stick length in the move offset
    u8 reserved1[0x630 - 0x62C];
    Vec4 moveOffset;        // 0x630: the offset ControlSubmarine computes from the heading (ComputePolarOffset)
    StateGraph* stateGraph; // 0x640: the graph of the state walker
    StateWalker* stateWalker; // 0x644: the walker that follows the state
    s32* stateSound;        // 0x648: the sound of the state
    PlacedObject* aimedPart; // 0x64C: link 0x291; ControlSubmarine turns it toward aimHeading
    StateGraph* aimStateGraph; // 0x650: the graph of the aim state walker
    StateWalker* aimStateWalker; // 0x654: the walker that follows the aim state
    s32* aimStateSound;     // 0x658: the sound of the aim state
    EffectSpawner* stopSpawnerA; // 0x65C: link 0x297; the effect spawner a message of code 0x295 turns off (with sound 0x152)
    EffectSpawner* stopSpawnerB; // 0x660: link 0x298; the same for code 0x296
    BaseObject* spawnerScope; // 0x664: link 0x299; the object StartSubmarine gathers the effect spawners (id 0x50) under
    s32 spawnerCount;       // 0x668: how many effect spawners spawners holds
    EffectSpawner* spawners[3]; // 0x66C: the effect spawners gathered at start
    ChestHuntManager* controller; // 0x678: the chest hunt manager watching it (ResolveChestHuntManagerLinks); without one StartSubmarine turns it off
    Animation* exitAnimation; // 0x67C: link 0x29B; played on entering state 3, which begins the level exit
    Animation* startAnimation; // 0x680: link 0x29A; played on entering state 2, the state it starts in
    AnimationPlayer* stateAnimPlayer; // 0x684: the animation player of the state
    s32 stateAnimDone;      // 0x688: set when the state's animation finished
    u8 reserved2[0x690 - 0x68C];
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
    StateGraph* stateGraph; // 0x610: the graph of the walker
    StateWalker* stateWalker; // 0x614: the walker on stateGraph (StartTurret)
    ObjectPool* pool;       // 0x618: the pool it chooses from (IsTurretSightCandidate, FireTurret)
    s32 cameraAnchor;       // 0x61C: the object the camera's target controller is anchored on while it is switched on (HandleTurretActivation)
    SwitchedCollider* target; // 0x620: the object this collider stands for
    Agent* agent;           // 0x624: the agent found for it
    s32 pressArmed;         // 0x628: set by message 0x15E of its agent's state player, cleared by 0x15F (HandleTurretNotification), as the other switched colliders' flag; never read
    u8 reserved[0x630 - 0x62C];
    s32 useOwnRotation;     // 0x630: nonzero, the camera takes its rotation when it is switched on (HandleTurretActivation)
    s32 lookFromKeptObject; // 0x634: nonzero, the camera looks from the kept object (DeactivateTargetCameraController)
    s32 linkedCount;        // 0x638: how many linked objects there are
    BaseObject** linkedObjects; // 0x63C: the objects the ids resolve to
    s32* linkedIds;         // 0x640: the ids of the linked objects
    s32 cameraMode;         // 0x644: the mode pushed on the camera's target controller while it is switched on (PushStackValue; UpdateTargetCameraController's switch); 1 at set-up
    f32 baseYaw;            // 0x648: the angles VectorToAngles takes from the matrix at 0x110 at start; the camera's yaw and pitch are kept within the ranges below around them (UpdateTargetCameraController)
    f32 basePitch;          // 0x64C
    f32 pitchMin;           // 0x650: -0.7 at set-up; with pitchMax, a ValueRange
    f32 pitchMax;           // 0x654: 0.7 at set-up
    f32 yawMin;             // 0x658: -1.5 at set-up; with yawMax, a ValueRange
    f32 yawMax;             // 0x65C: 1.5 at set-up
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
    s32 stateGraph;         // 0x610: the graph of the walker
    StateWalker* stateWalker; // 0x614: a handle (CreateStateWalker)
    BaseObject* useObject;  // 0x618: the object Sly uses the vault from (link 0x37C, vault.cpp; ChooseNearbyPlayerTarget)
    VaultDial dials[3];     // 0x61C: StartVaultDial sets each up
    s32 combination;        // 0x640: the three-digit combination, hundreds first, the dials are compared with
    s32 extraId;            // 0x644: the link id of the extra object
    StepSequence* extraObject; // 0x648: the extra object's sequence, queued on every activation (HandleVaultActivation)
    s32 triggerId;          // 0x64C: the link id of the trigger object
    BaseObject* triggerObject; // 0x650: the object that announces the player's step
    s32 seatsPlayer;        // 0x654: set, the trigger object's message 12 puts Sly at the vault (PLAYER_CONTEXT_MODE_VAULT) instead of playing a reaction line (HandleVaultNotification)
    VaultReactionGroup reactionGroups[6]; // 0x658: the lines played as bottles are found (VaultReaction)
    s32 reward;             // 0x760: the VaultReward bit it gives, 0 for none
    s32 rewardIndex;        // 0x764: the index of reward in g_vaultRewardTable, -1 for none
    StepSequence* rewardSequences[28]; // 0x768: the sequence played for each reward of g_vaultRewardTable (links of g_vaultLinks)
    s32 queueCount;         // 0x7D8: how many objects are queued
    StepSequence* queue[1]; // 0x7DC: the queued objects, run one at a time
    u8 reserved[0x800 - 0x7E0];
};

// 0x18, the swamp skiff of Piranha Lake: driven with the stick, it fires its flamethrower (Cross
// or Square) with a shot of fuel from a caught piranha to light the tiki torches within the time
// limit.
struct SwampSkiff : SwitchedCollider {
    StateGraph* carryGraph; // 0x610
    StateWalker* carryWalker; // 0x614: a handle (CreateStateWalker)
    f32 heading;            // 0x618: the heading it is driven along
    f32 lastGroundTime;     // 0x61C: the clock when it last had a floor contact
    f32 push;               // 0x620: the stick's push times pushStrength (ControlSwampSkiff)
    f32 pushStrength;       // 0x624
    f32 topSpeed;           // 0x628
    u8 reserved1[0x630 - 0x62C];
    Vec4 groundNormal;      // 0x630
    PlacedObject* runOverZone; // 0x640: link 0x3DD: the shape a piranha inside of, while it is attached,
                            //       is run over and gives a fuel shot (UpdatePiranha)
    LiquidVolume* liquid; // 0x644: the liquid volume it floats on (Piranha Lake's water: the class's only level),
                            //       from OBJECT_NOTIFY_CONTACT_BEGAN/_ENDED; it sets the afloat speeds
    u8 reserved2[0x64C - 0x648];
    BaseObject* groundProbes[4]; // 0x64C: the four objects whose floor UpdateSwampSkiff samples
    PlacedObject* poseObject; // 0x65C
    BaseObject* restTarget; // 0x660: the pose source's target when nothing is carried
    AimAttachment* poseSource; // 0x664
    EffectSpawner* carrier; // 0x668: the flamethrower, an effect spawner [inference: its record's member
                            //       (+0x2D0, +0x18C) is pointed at the torch it aims at (ControlSwampSkiff)]
    u8 reserved3[0x670 - 0x66C];
    PointObject* carryNode; // 0x670: the point FindUnlitTorchAhead measures from (its world position and pos)
    TikiTorch* targetTorch; // 0x674: the unlit torch ahead it aims its flamethrower at (FindUnlitTorchAhead)
    RecordMember* freeFlameMember; // 0x678: the flamethrower record's member while it fires at no torch (ControlSwampSkiff)
    s32 fuelShots;          // 0x67C: one per piranha caught (UpdatePiranha), at most g_swampSkiffMaxFuelShots
    s32 litTorchCount;      // 0x680: the torches lit, which g_minigameCountCaption shows
    s32 torchCount;         // 0x684: one per tiki torch (StartTikiTorch)
    f32 timeLimit;          // 0x688: 120 seconds at setup
    f32 fireTime;           // 0x68C: the clock of the last shot (ControlSwampSkiff)
    s32 piranhaCount;       // 0x690
    Piranha** piranhas;     // 0x694: piranhaCount of them
    f32 nextPiranhaSpawnTime; // 0x698: when the next piranha spawns (SpawnPiranhaAtRandomNode)
    ObjectList freeSpawnNodes; // 0x69C: the piranhas' free spawn points (class 0x44); link offset 0x568 (init); filled by the start method
    ObjectList usedSpawnNodes; // 0x6A8: the spawn points in use; link offset 0x568 (init)
    StateGraph* stageGraph; // 0x6B4
    StateWalker* stageWalker; // 0x6B8: its stage walker (SwampSkiffStage)
    u8 reserved4[0x6C0 - 0x6BC];
};

// A zone marker (PathMarker of kind 1) as a path follower inside it reads it (activeZone): the grip,
// the top speed and the two emitters it uses in place of the follower's own.
struct PathEmitters {
    u8 reserved[0x18];
    f32 grip;               // 0x18: the grip a path follower using them has in place of its own grip (StepPathFollower)
    f32 maxSpeed;           // 0x1C: the most pace a path follower using them may have (ControlPathFollower)
    BaseObject* firstEmitter; // 0x20: the object the wheels hand their particles to as a spawn message (its message receiver, EmitPathFollowerWheelParticles)
    BaseObject* secondEmitter; // 0x24
};

struct PathFollower : SwitchedCollider {
    f32 frontWheelRadius;   // 0x610: the radius of the front wheels
    f32 rearWheelRadius;    // 0x614: the radius of the rear wheels
    f32 maxSpeed;           // 0x618: the top speed
    f32 sideLimit;          // 0x61C: the furthest it keeps from the path's center line
    Vec4 paceBlendCurve;    // 0x620: x, y, z the blend's curve over the entry's clock (ResetPathFollower)
    union {
        u8 blendEnds[0x40]; // 0x630: InitPathFollower copies them from g_pathFollowerDefaultBlendEnds
        struct {
            u8 firstEnd[0x10]; // 0x630: the blend's first end (ResetPathFollower)
            ValueRange firstRange; // 0x640: its range
            u8 reserved1[0x650 - 0x648];
            u8 secondEnd[0x10]; // 0x650: the second end
            ValueRange secondRange; // 0x660: its range
            u8 reserved2[0x670 - 0x668];
        };
    };
    union {
        struct {
            f32 paceCurveA; // 0x670
            f32 paceCurveB; // 0x674
            f32 paceCurveC; // 0x678
            u8 reserved3[0x680 - 0x67C];
        };
        u8 blendedEnd[0x10]; // 0x670: the blend of the two ends
    };
    ValueRange paceRange;   // 0x680: the blend of the two ranges
    u8 reserved4[0x690 - 0x688];
    PlacedObject* bodyObject; // 0x690: drawn with this one's scale (DrawPathFollower)
    f32 targetHeading;      // 0x694: the heading it steers to
    f32 targetSpeed;        // 0x698: divided by frontWheelRadius or rearWheelRadius into the wheels' turnRate (SteerPathFollower); 0 in UpdatePathFollower
    f32 steerAngle;         // 0x69C: eased by SteerPathFollower
    s32 contactStamp;       // 0x6A0: the contact generation; a wheel stamped with it touched this step
    u8 reserved5[0x6B0 - 0x6A4];
    FollowerObjectSlot wheels[4]; // 0x6B0: the four wheels
    PathCurveObject* path;  // 0x830: the path it follows (SetPathFollowerPath)
    f32 pathLength;         // 0x834: the path's length
    f32 pathTime;           // 0x838: the time it samples the path at (RecomputeTurretVan)
    f32 pathDistance;       // 0x83C: the distance along the path
    f32 sideOffset;         // 0x840: the signed distance from the path's center line
    f32 sideTarget;         // 0x844: the side offset it aims at
    PathCurveObject* sidePath; // 0x848: the curve it keeps its side offset on (AdvancePathFollowerAlongPath)
    f32 sidePathTime;       // 0x84C: the time on sidePath found nearest (AdvancePathFollowerAlongPath)
    f32 uprightTime;        // 0x850: the clock when it last stood upright
    f32 nitroTime;          // 0x854: the clock when it last used a nitro (UseNitro); its boost lasts g_nitroBoostTime
    s32 nitros;             // 0x858: the nitros it holds, at most 99 (NitroPickup adds them, UseNitro spends them)
    f32 pace;               // 0x85C: the share of the top speed it keeps
    f32 paceTarget;         // 0x860
    f32 paceChangeTime;     // 0x864: the clock when the pace target is chosen again
    f32 grip;               // 0x868
    f32 pushedTime;         // 0x86C: -10.0 at reset (ResetPathFollower)
    s32 markerCount;        // 0x870: the number of markers in use
    PathMarker markers[16]; // 0x874: markerCount of them
    PathMarker* firstMarker; // 0xAF4: the first object marker
    PathMarker* currentMarker; // 0xAF8: the current one
    PathEmitters* activeZone; // 0xAFC: the emitters it uses in place of firstEmitter and secondEmitter, none for those (EmitPathFollowerWheelParticles)
    s32 lap;                // 0xB00
    s32 lapCount;           // 0xB04: the number of laps
    s32 place;              // 0xB08: its place among the followers
    s32 placeCount;         // 0xB0C: the number of followers when place was counted
    f32 placeChangeTime;    // 0xB10: -10.0 at reset (ResetPathFollower)
    EffectSpawner* nitroEffect; // 0xB14: linked by id (link flags 0x22); started on each nitro (UseNitro), its rate faded out over the boost and stopped at 0 (EmitPathFollowerWheelParticles) [inference: the boost's flame, an effect spawner by the 0x334 rate factor]
    BaseObject* firstEmitter; // 0xB18: the wheels' first emitter (EmitPathFollowerWheelParticles)
    BaseObject* secondEmitter; // 0xB1C: the second
    u8 reserved6[0xB28 - 0xB20];
    PlacedObject* frontBeam; // 0xB28: DrawPathFollower draws a quad for each of these two
    PlacedObject* rearBeam; // 0xB2C
    s32 kind;               // 0xB30: 0, 1 or 2
    s32 mode;               // 0xB34: 0 idle, 1 follows the path itself, 2 the player's pad
    f32 modeTime;           // 0xB38: the clock when the mode was set (SetPathFollowerMode); never read
    u8 reserved7[0xB44 - 0xB3C];
    StateGraph* walkerGraph; // 0xB44: the graph walker is made on
    StateWalker* walker;    // 0xB48
    Collider* contactMesh;  // 0xB4C: the mesh object CollidePathFollowerWithObject tests the other against
    s32 pushedCount;        // 0xB50: the objects in pushed (ProcessPathFollowerContacts)
    Collider* pushed[8];    // 0xB54: the objects its contacts pushed, each once (ProcessPathFollowerContacts)
    BodyContact* contacts;  // 0xB74: the contacts to process, given back to the world's pool (ProcessPathFollowerContacts)
    Agent* partner;         // 0xB78: the class 0x104 object it hands effects to
    u8 slideSound[0x4];     // 0xB7C
    u8 engineSoundB[0x4];   // 0xB80
    u8 engineSoundA[0x4];   // 0xB84
    u8 spareSound[0xB8C - 0xB88];
    f32 slidePitchOffset;   // 0xB8C
    f32 engineBPitchOffset; // 0xB90
    f32 engineAPitchOffset; // 0xB94
    f32 spareSoundPitchOffset; // 0xB98: set to the three sounds' pitch offset; nothing reads it [inference: a fourth sound slot, spareSound, never started]
    f32 drive;              // 0xB9C: the input UpdatePathFollowerSound's curves weigh (UpdatePathFollowerSound)
    f32 soundSpeed;         // 0xBA0: the speed it ramps towards the forward speed's share (UpdatePathFollowerSound)
    u8 reserved9[0xBB0 - 0xBA4];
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
    s32 walkerMode;         // 0xBB0: the walker's mode
    f32 walkerModeTime;     // 0xBB4: the clock when the mode was set; never read
    StateGraph* stateGraph; // 0xBB8: the graph of the walker
    StateWalker* stateWalker; // 0xBBC: a handle (CreateStateWalker)
    PlacedObject* aimPart;  // 0xBC0: turned to point at the screen point g_spinningSpriteElement.aim (ControlTurretVan); its position is the pose's (CaptureTurretVanTarget)
    PlacedObject* sidePart; // 0xBC4: turned to the camera's side (ControlTurretVan)
    PlacedObject* playerFrameObject; // 0xBC8: the object whose frame the player takes
    PlacedObject* followPart; // 0xBCC: follows a share (g_turretVanAimShare) of aimPart's turn through followAttachment, on springs scaled by the pulse (UpdateTurretVan)
    OwnerSnapshotAttachment* followAttachment; // 0xBD0: the matrix attachment AddMatrixAttachment adds to followPart; ControlTurretVan sets its offset and turn
    u8 reserved10[0xBE0 - 0xBD4];
    Vec4 followOffset;      // 0xBE0: followPart's position in aimPart's frame at start (StartTurretVan), turned with aimPart (ControlTurretVan)
    s32 pulseActive;        // 0xBF0: set while the marker pulses
    f32 pulseStartTime;     // 0xBF4: the time the pulse began
    f32 pulseFadeStart;     // 0xBF8: the time the pulse's fade began
    f32 buttonPressTime;    // 0xBFC: the clock when the button was pressed (ControlTurretVan)
    s32 pressArmed;         // 0xC00: set by message 0x15E, cleared by 0x15F
    BodyContact* contactChainHead; // 0xC04: the head of its contact chain
    PlacedObject* pathFrameObject; // 0xC08: the object RecomputeTurretVan turns to follow the path's frame
    u8 reserved11[0xC10 - 0xC0C];
};

// 0x1B, the jetpack Sly flies in Clockwerk's fight (clockwerk_boss.cpp; the "Invert Jet Pack"
// option, GAME_OPTION_INVERT_JET_PACK, turns its stick's y round): held at an anchor point that
// the stick steers about a frame the level moves, it aims a reticle about an object of the level [inference: Clockwerk] and takes a hit
// with a Lucky Charm (JETPACK_MODE_CHARM_HIT) or drops Sly (JETPACK_MODE_FALL) without one.
struct Jetpack : SwitchedCollider {
    s32 mode;               // 0x610: its JetpackMode (SetJetpackMode)
    f32 modeStartTime;      // 0x614: the clock when the mode was set
    AnimationPlayer* modeAnimPlayer; // 0x618: the player of the mode's clip (a speed of 0 ends a charm hit at once)
    f32 heading;            // 0x61C: the angle about z targetRot takes outside modes 2 to 4 (ControlJetpack); no C writes it
    Mat3 targetRot;         // 0x620: the rotation the collider turns toward (TurnColliderTowardRotation in StepJetpack; ControlJetpack builds it)
    ObjectPool* shotPool;   // 0x650: an object pool (class 0x8C; link 0x45D, found by id alone): StartJetpack makes aimFrame its target's frame (ObjectPoolTarget::frameObject, 0xE0) and ControlJetpack sets its target point (0xF0) to the reticle's point in that frame, as AimTurret does for the turret's pool [inference: the pool of the jetpack's shots; the class from the layout and use of that record]
    StateGraph* stateGraph; // 0x654: the graph of the walker (level data)
    StateWalker* stateWalker; // 0x658: the state walker Square moves between its two pairs of keys (ControlJetpack)
    u8 reserved1[0x660 - 0x65C];
    PlacedObject* aimFrame; // 0x660: the object whose frame the reticle's aim is in, and shotPool's target frame; the jetpack faces it
    PlacedObject* aimTargetObject; // 0x664: the object the reticle's aim window centers on, taken into aimFrame's frame (ControlJetpack)
    PlacedObject* anchorFrame; // 0x668: the object whose frame the anchor point and the lean are taken in (StepJetpack, PlaceJetpackAtAnchor, UpdateJetpack)
    u8 reserved2[0x674 - 0x66C];
    PlacedObject* turnedParts[2]; // 0x674: the two objects ControlJetpack turns toward the reticle's point [inference: its two rocket launchers]
    PlacedObject* thirdTurnedPart; // 0x67C: a third, turned toward that point in its attachment's frame unless it has an orientation attachment (ControlJetpack)
    BaseObject* followTarget; // 0x680: an object g_jetpackLinks links (ResolveObjectLinks): what follower follows (StartJetpack)
    f32 restWeight;         // 0x684: the lean blend's items (BLEND_WEIGHT_STRIDE apart, as BlendItemSlot): the rest clip's weight
    Animation* restClip;    // 0x688: the rest clip (g_jetpackLinks)
    u8 reserved3[0x690 - 0x68C];
    f32 negXWeight;         // 0x690: the weight of the clip for a negative side lean (leanX, from the velocity along anchorFrame's y; UpdateJetpack)
    Animation* negXClip;    // 0x694
    u8 reserved4[0x69C - 0x698];
    f32 posXWeight;         // 0x69C: the weight of the clip for a positive side lean
    Animation* posXClip;    // 0x6A0
    u8 reserved5[0x6A8 - 0x6A4];
    f32 negYWeight;         // 0x6A8: the weight of the clip for a negative vertical lean (leanY, from the velocity along anchorFrame's z)
    Animation* negYClip;    // 0x6AC
    u8 reserved6[0x6B4 - 0x6B0];
    f32 posYWeight;         // 0x6B4: the weight of the clip for a positive vertical lean
    Animation* posYClip;    // 0x6B8
    u8 reserved7[0x6C0 - 0x6BC];
    BlendAnimation* leanBlend; // 0x6C0: the clip of JETPACK_MODE_FLY, the blend StartJetpack builds of the five lean clips; the clips of modes 1, 3 and 4 follow (SetJetpackMode)
    Animation* mode1Anim;   // 0x6C4: the clip of mode 1, which no C enters
    Animation* charmHitAnim; // 0x6C8: the clip of JETPACK_MODE_CHARM_HIT
    Animation* fallAnim;    // 0x6CC: the clip of JETPACK_MODE_FALL
    s32 pulseActive;        // 0x6D0: the hurt flash: set by a hit with a Lucky Charm (ApplyHitToJetpack), cleared 2 s after the hit clip ends (UpdateJetpack); immune to hits while set
    f32 pulseStartTime;     // 0x6D4: the clock at the hit, the phase of the flash's pulse (ApplyJetpackHurtTint)
    f32 pulseFadeStart;     // 0x6D8: the clock when the hit clip ended, from which the flash fades; FLT_MAX while it runs (SetJetpackMode)
    f32 buttonPressTime;    // 0x6DC: the clock when Cross was last pressed in JETPACK_MODE_CHARM_HIT (ControlJetpack)
    s32 pressArmed;         // 0x6E0: set between the mode clip's events 0x15E and 0x15F (HandleJetpackNotification): a Cross press within g_jetpackRecoverPressWindow then ends the charm hit
    PlacedObject* playerFrameObject; // 0x6E4: the object whose frame Sly takes when the fall releases him, then taken out of the world (UpdateJetpack)
    PlacedObject* follower; // 0x6E8: an object that follows followTarget in position and rotation, and the jetpack itself in mode 4 (SetFollowObjects in StartJetpack, SetJetpackMode)
    f32 aimX;               // 0x6EC: the reticle's place along aimFrame's y, in the units of g_jetpackAimMapY, eased by aimRateX (ControlJetpack)
    f32 aimY;               // 0x6F0: its place along aimFrame's z (g_jetpackAimMapZ), eased by aimRateY
    f32 aimRateX;           // 0x6F4: the rate of aimX
    f32 aimRateY;           // 0x6F8: the rate of aimY
    f32 steerX;             // 0x6FC: the anchor's place on g_jetpackAnchorSideCurve, -1 to 1, eased by steerRateX from the stick's x (ControlJetpack); a script property (0x47E)
    f32 steerY;             // 0x700: its place on g_jetpackAnchorVerticalCurve, from the stick's y; a script property (0x47F)
    f32 steerRateX;         // 0x704: the rate of steerX
    f32 steerRateY;         // 0x708: the rate of steerY
    s32 fallReleasePending; // 0x70C: set at the fall clip's event 0x467; UpdateJetpack then hands Sly back to the player, falling
};

// 0x1C, Mz. Ruby's dodge collider: judges Sly's presses against her notes on the beat
// (JudgeMzRubyDodgeInput) and plays the dodge of each button [inference: each button a dodge, as
// the fight plays].
struct MzRubyDodgeCollider : SwitchedCollider {
    StateGraph* walkerGraph; // 0x610
    StateWalker* walker;    // 0x614
    TransformObject* noteTargets[4]; // 0x618: where each note's projectile flies to, by MzRubyNote
    EntryQueue* entryQueue; // 0x628: the entry queue it binds to the player (JudgeMzRubyDodgeInput)
    s32 nextEntry;          // 0x62C: the index of the entry being judged
    s32 entryCount;         // 0x630: the number of entries held
    MzRubyExpectedPress entries[8]; // 0x634: the presses expected, entryCount of them, nextEntry the next (the control method, JudgeMzRubyDodgeInput)
    f32 pressBeat;          // 0x674: the beat position of the press
    s32 pressedNote;        // 0x678: the MzRubyNote pressed
    TransformObject* frameAnchor; // 0x67C: the transform the collider and Sly are held on
    s32 judging;            // 0x680: set while presses are judged
    f32 timingWindowBeats;  // 0x684: the width of the window around a beat, in beats (g_mzRubyTimingWindowRange)
    s32 charmSpent;         // 0x688: set when a Lucky Charm took a missed note; immune until the response ends
    MzRubyBoss* boss;       // 0x68C: Mz. Ruby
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
    s32 state;              // 0x610
    f32 stateTime;          // 0x614
    Animation* stateAnims[4]; // 0x618: the animation of states 0 to 3 (state 4 plays the last)
    AnimationPlayer* animPlayer; // 0x628: the player of the state's animation
    CaptionSpeaker* drivenObject; // 0x62C: the caption speaker whose arcBoxU/arcBoxV it drives by the stick (hacking_avatar.cpp)
    f32 drivenBaseX;        // 0x630
    f32 drivenBaseY;        // 0x634
    s32 acceptedMark;       // 0x638: set after an accepted request
    f32 acceptedTime;       // 0x63C
    f32 markStartTime;      // 0x640
    f32 heading;            // 0x644: the heading the stick asks for
    f32 aimHeading;         // 0x648: the heading of the second stick
    u8 reserved1[0x650 - 0x64C];
    Vec4 desiredVelocity;   // 0x650
    PlacedObject* aimObject; // 0x660: an object it turns with itself (UpdateHackingAvatar sets its matrix)
    StateGraph* walkerGraph; // 0x664
    StateWalker* walker;    // 0x668
    f32 speedLimit;         // 0x66C: the stick's strength, at least 0.25; bounds the acceleration
    f32 stickGain;          // 0x670
    u8 reserved2[0x678 - 0x674];
    Animation* hitClip;     // 0x678
    AnimationPlayer* hitPlayer; // 0x67C: the player UpdateHackingAvatar starts from hitClip and stops at speed 0
    s32 hitPending;         // 0x680: set when a hit is to be played
    BaseObject* touchedObject; // 0x684: an object of kind 0x21 that touched it; the update method answers it (SendHackingAvatarRequest), a knockback applied with applyHit
    BaseObject* collectedObject; // 0x688: an object id 0x52F that hit it (NoteHackingAvatarContact); the update method counts it, then calls its remove-from-parent method
    f32 baseRadius;         // 0x68C
    s32 collectedCount;     // 0x690: the codes collected, out of g_hackingCodeTotal (g_hackingCodeCaption)
    s32 hitsLeft;           // 0x694: the touches it takes before a real hit: 5 at start, 3 after a
                            //       Lucky Charm saved it, 0 once hit (g_hackingHitsCaption)
    s32 placePointCount;    // 0x698: the objects in placePoints
    BaseObject* placePoints[32]; // 0x69C: objects the script adds (AddHackingAvatarPlacePoint), where
                            //       PlaceHackingAvatarItem puts items back
    s32 itemCount;          // 0x71C
    PlacedObject* items[16]; // 0x720
};

typedef char check_Part07[sizeof(FootProbe) == 0x100 ? 1 : -1];
typedef char check_Ent17[sizeof(VaultReactionGroup) == 0x2C ? 1 : -1];
typedef char check_PathMarker[sizeof(PathMarker) == 0x28 ? 1 : -1];
typedef char check_Slot19[sizeof(FollowerObjectSlot) == 0x60 ? 1 : -1];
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
typedef char check_Desc05[sizeof(SwitchedColliderDescriptor) == 0x160 ? 1 : -1];
typedef char check_Desc06[sizeof(TurningColliderDescriptor) == 0x170 ? 1 : -1];
typedef char check_Desc08[sizeof(AgentDescriptor) == 0x1A0 ? 1 : -1];

#endif
