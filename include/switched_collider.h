// SPDX-License-Identifier: CC0-1.0
// Controllable (descriptor g_controllableClass), what the player's pad can be handed to, and the 24
// classes under it: the characters (Sly, the guards, the bosses, the minigame creatures) and the
// machines Sly works (the turret, the vault, the skiff, the vehicles, the jetpack and the others).
#ifndef SWITCHED_COLLIDER_H
#define SWITCHED_COLLIDER_H

#include "hit_request.h"
#include "collider.h"
#include "shapes.h"
#include "point2.h"
#include "trail_ring.h"
#include "value_range.h"
#include "blend_item_slot.h"
#include "ramp_profile.h"
#include "effect_spawner.h"   // EffectSpawnData
#include "level_ids.h"
#include "target_binding.h"
#include "agent_state.h"     // AGENT_STATE_COUNT
#include "player_state.h"    // PLAYER_STATE_COUNT
#include "boss_stage.h"      // MZ_RUBY_NOTE_COUNT

struct Effect;          // effect.h
struct KeyLock; // key_lock.h
struct Pickup;           // pickup.h

struct PointGraphObject;
struct BlendAnimation;
struct Controllable;
struct GuardSquad;       // guard_squad.h
struct PatrolStop; // patrol_stop.h
struct Character;
struct MemberObject;     // transform_object.h
struct PlayingSound;     // playing_sound.h
struct TransformObject;  // transform_object.h
// An object the player hit and the clock when (Player::hitStamps): a record member,
// or a member group (CLASS_GROUP_MEMBERS) of them, linked by id at load (UpdatePlayerWaterContact).
struct HitStamp {
    MemberObject* obj;
    f32 time;
};

// One place the player has stood (target_arc.cpp RecordPlayerSafePlace): the object it was bound to, how far
// along it, the time, and the position.
struct SafePlace {
    BaseObject* key;
    f32 along;
    f32 time;               // the clock when recorded; copied with the entry, never read
    Vec4 pos;
};

struct Player;
struct Attachment;      // attachment.h
struct MzRubyDodgeCollider;
struct Agent;
struct CameraZone;        // an object of CLASS_CAMERA_ZONE (camera_zone.h)
struct PathCurveObject;   // path_curve_object.h
struct AimBlendGrid;      // aim_blend_grid.h
struct PlacedObject;
struct ChainLink;        // chain_link.h
struct ExplosiveHat;     // CLASS_EXPLOSIVE_HAT (explosive.h)
struct Decoy;            // decoy.h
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
struct PlayerCommandQueue;       // entry_queue.h
struct EffectSpawner;    // effect_spawner.h
struct ChestHuntManager;   // chest_hunt_manager.h
struct MzRubyTimeline;   // mz_ruby_timeline.h
struct PadRecord;        // pad_record.h
struct AimSpot;          // transform_object.h
struct HookSpot;         // transform_object.h
struct TargetCurve;      // path_curve_object.h
struct Climbable;     // path_curve_object.h
struct Rail;             // path_curve_object.h
struct PointObject;      // point_object.h
struct TikiTorch;        // tiki_torch.h
struct TargetPoint;      // point_object.h
struct AimAttachment;    // attachment.h
struct SoundLevelEntry;  // sound_level.h
struct LeapTargetPoint; // point_object.h
struct SpirePoint; // point_object.h
struct Barrel; // barrel.h
struct Vault;            // below
struct Turret; // below

// FindNearestSpanObject's flags (collider_span.cpp).
enum NearestSpanFlag {
    NEAREST_SPAN_LEAVING = 0x1,     // a segment that starts inside a collider counts where it leaves
};

// How a controllable collects things: where pickups and clue bottles fly to, the Lucky Charms it
// wears and the treasure keys it takes. The pickups ask the active controllable's
// (GetActivePickupCollector); the vault and Mz. Ruby's dodge collider copy the player's.
#define CHARM_DISPLAY_COUNT 3           // one per charm count, 0 to 2
#define KEY_TRAIL_SOURCE_CAPACITY 4
#define KEY_EFFECT_CAPACITY 9           // the keys that can fly in one key scene
struct PickupCollector {
    s32 pickupReachActive;      // pickups and clue bottles come to it; cleared while it is hurt
    PlacedObject* charmAnchor;  // where the charms hang: an awarded one orbits it, a lost one drops from it
    PlacedObject* charmDisplays[CHARM_DISPLAY_COUNT]; // what it wears for each charm count; UpdateControllable shows one
    f32 pickupReachRadius;      // how near pickupReachObject a pickup must come to be collected
    PlacedObject* pickupReachObject; // where pickups fly to: itself, or the character a turret or a vehicle carries
    PlacedObject* trailSources[KEY_TRAIL_SOURCE_CAPACITY]; // the objects that hold the key; the key trail follows the first attached one
    Effect* effects[KEY_EFFECT_CAPACITY]; // the keys in flight, effectCount of them (cleared as each ends)
    s32 effectCount;
    Quad16 keyTrailPoint;       // the point where the key trail ended last frame; zero when a new trail starts
    Animation* keyAnimation;    // the clip of collecting a key; its ANIMATION_MARKER_KEYS_RETURN_END times the key's flight
};
typedef char check_PickupCollector[sizeof(PickupCollector) == 0x80 ? 1 : -1];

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

// A press Mz. Ruby's dodge collider expects (its list entries): the note's button and the beat
// it is due at (bar times 4 plus the beat).
struct MzRubyExpectedPress {
    s32 note;               // a MzRubyNote
    f32 beat;
};

// A 0x100-byte record Player keeps twice (footProbeA, footProbeB), one per foot: the ground probe
// MeasurePlayerFootProbe fills, and from valid on the probe of a foot's placement on the ground
// (BuildFootProbe, KeepNearestFootProbeHit, PlaceFootAtProbeHit).
struct FootProbe {
    Animation* animation;   // the clip the ground probe was measured for; MeasurePlayerFootProbe measures
                            // again only when the clip driving the player is another
    s32 hit;                // the probe's segment hit the ground (FitPlayerFootToRail does nothing without it)
    f32 radius;             // the probe's radius: the leg's two extents plus 10
    Vec4 footPoint;         // the foot's point at the marker time, lowered by the foot's lift; its x is
                            // the offset along the rail FitPlayerFootToRail reads
    Vec4 probeStart;        // where the probe starts
    Vec4 segmentStart;      // the span the segment through the foot point hit (ProbePlayerFootGround
    Vec4 segmentEnd;        // casts it again)
    s32 valid;              // set by BuildFootProbe; cleared by RecomputePlayerFrame when a foot is missing and by PlaceFootAtProbeHit; KeepNearestFootProbeHit needs it set
    Vec4 footEnd;           // the probe's end below the foot (BuildFootProbe's drop under it)
    Vec4 hipEnd;            // its other end, back along the leg toward the leg chain's anchor; KeepNearestFootProbeHit casts from it to footEnd
    f32 distance;           // the length from footEnd to hipEnd (BuildFootProbe)
    ColliderSpan span;      // the nearest ground hit found (KeepNearestFootProbeHit); time FOOT_PROBE_NO_HIT when none
};

// One of the vault's six reaction groups (VaultReaction, Vault::reactionGroups): count keys, the
// n objects they resolve to (the start method), and the one picked at random.
#define VAULT_REACTION_KEY_CAPACITY 4   // the keys of a group, and the lines they resolve to
struct VaultReactionGroup {
    s32 count;
    s32 keys[VAULT_REACTION_KEY_CAPACITY];
    s32 n;
    StepSequence* list[VAULT_REACTION_KEY_CAPACITY];
    s32 pick;
};

// A wheel of a vehicle, on a strut that lets it move between its rest position and strutTop.
struct VehicleWheel {
    PlacedObject* part;         // the wheel, steered and spinning
    PlacedObject* suspensionBone; // the bone of the body that moves with the wheel without its spin, or 0
    PointObject* strutTop;      // the highest the wheel's center can go
    s32 contactStamp;           // Vehicle::contactStamp of the frame it last touched the ground
    Vec4 placedPos;             // where the wheel is drawn, in the vehicle's frame
    Vec4 contactPoint;          // the ground contact, in the world
    Vec4 contactNormal;
    Vec4 groundVelocity;        // the ground's own velocity at contactPoint
    f32 turnRate;               // radians a second, targetSpeed over the wheel's radius
    f32 turnAngle;
    f32 spinParticlesOwed;      // particles due from the wheel spin emitter; only whole ones are emitted
    f32 skidParticlesOwed;      // the same from the skid emitter
};

// PathMarker::kind.
enum PathMarkerKind {
    PATH_MARKER_KIND_LAP = 0,       // passed in order; the first one ends a lap
    PATH_MARKER_KIND_ZONE = 1       // ground with its own grip, top speed and wheel particles
};

// A marker on a vehicle's track (Vehicle::markers). The lap markers form a ring through next,
// numbered from the first (Vehicle::firstMarker).
struct PathMarker {
    s32 kind;               // PathMarkerKind
    PlacedObject* item;     // the object whose shape the vehicle's position is tested against
    s32 inside;             // whether the vehicle was inside it last frame
    s32 index;              // one more than the marker before it in the ring
    f32 pathLength;         // a lap marker's distance along the path
    PathMarker* next;
    f32 grip;               // a zone's, in place of Vehicle::grip
    f32 maxSpeed;           // a zone's
    BaseObject* spinEmitter; // a zone's, in place of Vehicle::spinEmitter
    BaseObject* skidEmitter; // a zone's, in place of Vehicle::skidEmitter
};

// Agent::hitClips: the clip that hits of some attack kinds play as the hurt or defeat clip.
struct AgentHitClip {
    s32 attackMask;         // the AttackKind bits it answers to
    s32 id;                 // OBJECT_ID_NONE once resolved
    Animation* clip;
};

// The place of an agent of the chicken hunt in World::chickenHuntAgents.
struct ChickenHuntAgent;
struct AgentListLink {
    ChickenHuntAgent* next;
    ChickenHuntAgent* prev;
};

// The types of the methods Controllable adds.
typedef void (*ControllableFn)(Controllable* self);
typedef void (*ControllableModeFn)(Controllable* self, s32 mode);
typedef void (*ControllableActivationFn)(Controllable* self, s32 active, Controllable* other);
typedef void (*ControllableControlFn)(Controllable* self, f32 dt, PadRecord* pad);
typedef s32 (*ControllableTestFn)(Controllable* self);
typedef s32 (*ControllableHitKindFn)(Controllable* self, s32 kind);
typedef s32 (*ControllableHitFn)(Controllable* self, HitRequest* request);
typedef void (*ControllableKeySceneFn)(Controllable* self, s32 mode, PlacedObject* other);
typedef void (*ControllableSequencePermissionFn)(Controllable* self, StepSequence* sequence, s32* flags);
typedef void (*ControllableSequenceFn)(Controllable* self, StepSequence* sequence);
typedef Controllable* (*ControllableTargetFn)(Controllable* self);

// What a controllable's getHitPhase method answers.
enum HitPhase {
    HIT_PHASE_NONE = 0,     // not hit
    HIT_PHASE_HURT = 1,     // taking a hit it recovers from (the player also while his Lucky Charm's pulse lasts)
    HIT_PHASE_DOWN = 2,     // going down: the player's death knockdowns, an agent defeated
};

// What starts a key scene (the startKeyScene method).
enum KeySceneStart {
    KEY_SCENE_START_COLLECTED = 0,  // a treasure key was collected and flies in
    KEY_SCENE_START_UNUSED = 1,
};

// Controllable::keySceneMode.
enum KeySceneMode {
    KEY_SCENE_MODE_NONE = 0,
    KEY_SCENE_MODE_COLLECTING = 1,  // the key flies in, leaving a trail
    KEY_SCENE_MODE_UNUSED = 2,
    KEY_SCENE_MODE_UNLOCKING = 3,   // the player opens a lock with the key, leaving a trail
};

// The methods Controllable adds.
#define CONTROLLABLE_DESCRIPTOR_SLOTS \
    ControllableActivationFn handleActivation; /* it became (1) or stopped being (0) the active one; other is the one it takes over from or hands over to */ \
    ControllableControlFn control;      /* read the pad, each frame while it is the active one */ \
    ControllableTestFn isCameraFree;    /* whether the player may move the camera */ \
    ControllableHitKindFn isImmuneToHit; /* whether a hit of this HitKind leaves it alone */ \
    ControllableHitFn applyHit;         /* take a hit; 0 when refused */ \
    ControllableTestFn getHitPhase;     /* its HitPhase */ \
    ControllableKeySceneFn startKeyScene; /* start a key scene for a KeySceneStart */ \
    ControllableModeFn setKeySceneMode; /* enter a KeySceneMode */ \
    ControllableFn finishHit;           /* recover from a hit: a Lucky Charm is lost */ \
    ControllableSequencePermissionFn getSequencePermissions; /* what it lets a step sequence do now: flags[0], have its replay offered; flags[1], start */ \
    ControllableSequenceFn showSequence; /* show a step sequence's text */ \
    ControllableTargetFn getEnemyTarget; /* what enemies hunt while it is active: itself, or the character a turret covers */

// The descriptor of Controllable and of the controllables with no slots of their own.
struct ControllableDescriptor {
    ClassHead head;
    u32 flags;
    s32 size;
    OBJECT_DESCRIPTOR_SLOTS
    PLACED_OBJECT_DESCRIPTOR_SLOTS
    COLLIDER_DESCRIPTOR_SLOTS
    CONTROLLABLE_DESCRIPTOR_SLOTS
};

// The types of the methods Character and Agent add.
typedef void (*CharacterFn)(Character* self);
typedef s32 (*CharacterTestFn)(Character* self);
typedef s32 (*CharacterContactTestFn)(Character* self, BodyContact* contact, s32 end);
typedef s32 (*AgentTestFn)(Agent* self);
typedef void (*AgentFn)(Agent* self);
typedef void (*AgentStateFn)(Agent* self, s32 state, Animation* clip);
typedef void (*AgentGoalFn)(Agent* self, s32 onEntry);
typedef PlacedObject* (*AgentTargetFn)(Agent* self);

// The methods Character adds.
#define CHARACTER_DESCRIPTOR_SLOTS \
    CharacterFn buildHeadingMatrix; /* headingMatrix from heading */ \
    CharacterTestFn getContactAnchorMode; /* the angular anchor's mode while it responds to a contact */ \
    CharacterContactTestFn isGroundContact; /* whether it stands on the contact */ \
    AgentTestFn canSeeTarget;       /* an agent's; 0 for the others */

// The descriptor of Character, the player and the hover blaster.
struct CharacterDescriptor {
    ClassHead head;
    u32 flags;
    s32 size;
    OBJECT_DESCRIPTOR_SLOTS
    PLACED_OBJECT_DESCRIPTOR_SLOTS
    COLLIDER_DESCRIPTOR_SLOTS
    CONTROLLABLE_DESCRIPTOR_SLOTS
    CHARACTER_DESCRIPTOR_SLOTS
};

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

// A body the player's pad can be handed to. The enabled ones are listed (AddToControllableList) and
// at most one is active: it reads the pad, the camera follows it, the pickups come to it and the
// guards hunt it. Agents start disabled.
struct Controllable : Collider {
    s32 enabled;            // whether it may be made the active one (SetControllableEnabled)
    s32 holdFocus;          // the camera stays on focusPoint
    Vec4 focusPoint;        // the point the camera last looked at
    f32 splashTime;         // the clock of its last splash or dust (SpawnSurfaceContactEffects)
    PlayingSound* splashSound; // the sound of the liquid it is in
    PickupCollector collector;
    s32 keySceneMode;       // a KeySceneMode
    PlacedObject* charmLossObject; // the broken charm that drops from charmAnchor when a hit costs one
    u8 reserved2[8];

    const ControllableDescriptor* descriptor() const { return (const ControllableDescriptor*)desc; }
};

// A body on legs: Sly and every agent (and the hover blaster, which carries Sly's rig). It turns
// about the vertical toward its heading, stands on the ground on a probe vertex below its collision
// mesh, and takes that mesh's shape from another collider's, one per state (targetShape).
struct Character : Controllable {
    PlacedObject* footA;    // the left foot: footTipA, or legPartA on a rig without one
    PlacedObject* footB;    // the right foot
    PlacedObject* armPartA; // the left hand
    PlacedObject* armPartB; // the right hand, the one Sly's cane hangs from
    PlacedObject* legPartA; // the left ankle, the end of the leg's two-bone chain
    PlacedObject* legPartB; // the right ankle
    PlacedObject* footTipA; // the ball of the left foot, which carries the ankle and the toe; only Sly's rig has one
    PlacedObject* footTipB; // the same of the right foot
    f32 stickHeading;       // the heading the stick asks for
    f32 stickLevel;         // how far the stick is pushed
    f32 heading;            // the angle about z it turns toward
    f32 headingWeight;      // how much of headingVelocity its ground contact takes, 0 to 1: less the further it has to turn
    Vec4 headingVelocity;   // the walk, in the heading's frame and backward (the ground's motion under it)
    f32 cameraHeight;       // the height of the point the camera looks at (CapturePlayerPose)
    Mat3 headingMatrix;     // the rotation it turns toward

    s32 groundContact;      // it stands on the ground
    f32 groundContactTime;  // the clock when it last did
    Vec4 groundContactPoint;
    Vec4 groundContactNormal;
    Collider* groundContactPart;
    f32 stepPhase;          // the walk cycle's phase, 0 to 1 (PlayFootstepSound)
    f32 stepSoundHoldTime;  // no step sounds until g_footstepSoundMinInterval after this clock time
    f32 probeDepth;         // how far below the lowest vertex the probe vertex is put
    s32 probeIndex;         // the probe vertex's index: the mesh's last vertex
    Vec4* probeVertex;      // the probe vertex in the world (in meshCopy)
    Vec4* lowestVertex;     // the lowest of the others, in the world
    Collider* targetShape;  // the shape its mesh moves toward; without one it neither stands nor takes contacts at the probe
    RampProfileHead turnRamp;
    Vec4 headingWeightCurve; // headingWeight as a quadratic of the angle left to turn
    f32 gravityScale;       // on the world's gravity (SetCharacterGravityScale). An agent starts with 1.5 stored
                            // but not applied, so it falls as the world does unless its level sets one
    RampProfileHead sinkRamp; // how fast the ground may let the probe vertex sink to its resting depth
    RampProfileHead restRamp; // how fast the ground pushes a sunk probe vertex up again
    u8 reserved4[4];

    const CharacterDescriptor* descriptor() const { return (const CharacterDescriptor*)desc; }
};

// An entry of the player's two-entry path blend (pathBlendEntries): its weight, its animation and
// the speed it plays at (CreatePlayerClimbBlend, ControlPlayerClimbing).
struct PlayerBlendEntry {
    f32 weight;
    Animation* anim;
    u8 reserved[4];
    f32 speed;
};

struct MemberObject;

// An item of the player's six-entry blends (0x50 bytes, a 3 by 2 grid; CreateSixEntryBlend builds
// the blend from them, UpdateSixEntryBlendWeights and SetPlayerBlendWeights set their weights).
// The six-entry blend's grid: three rows of two items (FillOuterProductTable).
#define SIX_BLEND_ROWS 3
#define SIX_BLEND_COLUMNS 2
#define SIX_BLEND_ITEMS (SIX_BLEND_ROWS * SIX_BLEND_COLUMNS)
struct PlayerBlendItem {
    f32 weight;             // its weight in the blend (SetBlendItemWeights)
    Animation* anim;        // its animation (a link of g_playerCharacterLinks); none leaves the item out
    Vec4 velocity;          // the animation's motion over its length, per second (negated)
    Vec4 keyMidpoint;       // the midpoint of the two feet's positions (footA, footB) at the two keys
    f32 timeAtFirstKey;     // the time of marker 286 (FillBlendItemKeyRanges)
    f32 firstKeySpan;       // the time from it to marker 287, wrapped round the end
    f32 timeAtFirstKeyEnd;  // the time of marker 287
    f32 firstKeyReturnSpan; // the time from it round to marker 286, wrapped round the end
    f32 timeAtSecondKey;    // the time of marker 288
};

// A slot of the player's eight-entry blends (0x20 bytes; CreateEightEntryBlend builds the blend,
// UpdateEightEntryBlendWeights sets the weights from the heading velocity).
#define EIGHT_BLEND_SLOTS 8
struct BlendSlot {
    f32 weight;             // its weight in the blend
    Animation* anim;        // its animation
    Vec4 velocity;          // the animation's motion over its length, per second (negated); without a root mover, the foot's position at its start
};

// The index of each of Player::attackVolumes: the collider ApplyPlayerAttackHits reaches with.
enum AttackVolume {
    ATTACK_VOLUME_CANE = 0,            // link 0x7E: the cane attacks A and B (hold mask 2)
    ATTACK_VOLUME_JUMP_ATTACK = 1,     // link 0x7F: JUMP_ATTACK (mask 4)
    ATTACK_VOLUME_DIVE = 2,            // link 0x80: state DIVE (mask 8)
    ATTACK_VOLUME_DIVE_COLLECTION = 3, // link 0x1B9: DIVE_COLLECTION (mask 4)
    ATTACK_VOLUME_ELECTRIC_ROLL = 4,   // link 0x81: ROLL with VAULT_REWARD_ELECTRIC_ROLL (mask 8)
    ATTACK_VOLUME_COUNT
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
// (init's set, footA's) or the odd ones (footB's); chosen once from the heading velocity
// against init's (UpdateEightEntryBlendWeights) and cleared on leaving the eight-way walk and
// the sneak.
enum EightWayHalf {
    EIGHT_WAY_HALF_UNCHOSEN = -1,
    EIGHT_WAY_HALF_EVEN = 0,
    EIGHT_WAY_HALF_ODD = 1,
};

// A walk clip's footstep cues (Player::footstepCues, PlayFootstepSound): the two points of the
// clip's phase at which a step sounds, and each step's volume.
struct FootstepCues {
    f32 firstStep;
    f32 secondStep;
    f32 firstVolume;
    f32 secondVolume;
};

#define PLAYER_SUBSTATE_COUNT 59            // the sub-states, PlayerSubState (player_state.h)
#define PLAYER_LINK_BLEND_ITEM_COUNT 3      // the hook's toward, away and idle clips
#define PLAYER_WORN_HAT_COUNT 4
#define PLAYER_FOOTSTEP_CUE_COUNT 5         // the walk clips with footstep cues
#define PLAYER_FOUND_NODE_CAPACITY 32
#define PLAYER_HIT_STAMP_COUNT 8
#define PLAYER_SAFE_PLACE_CAPACITY 32

struct Player : Character {
    PlayerBlendItem sixWayItems[SIX_BLEND_ITEMS]; // the six items of state 1's blend (CreateSixEntryBlend)
    BlendAnimation* sixWayBlend; // the blend of state 1, six entries
    BlendSlot eightWaySlots[EIGHT_BLEND_SLOTS]; // the eight slots of state 5's blend, and of the invisible sneak
    BlendAnimation* eightWayBlend; // the blend of state 5, eight entries
    s32 eightWayHalf;       // EightWayHalf: which three of the blend slots take the weights (UpdateEightEntryBlendWeights)
    BlendSlot sneakSlots[EIGHT_BLEND_SLOTS]; // the eight slots of PLAYER_CONTEXT_MODE_SNEAK's blend
    BlendAnimation* sneakBlend;
    Animation* sneakIdleAnim; // link 0xA7; the animation of CONTEXT_IDLE and CONTEXT_ENTER in SNEAK (SetPlayerState)
    Animation* sneakEndLeftAnim; // link 0xA9; the animation of CONTEXT_END_LEFT in SNEAK (SetPlayerState)
    Animation* sneakEndRightAnim; // link 0xA8; that of CONTEXT_END_RIGHT in SNEAK
    BlendSlot sneakReversedSlots[EIGHT_BLEND_SLOTS]; // the eight slots of PLAYER_CONTEXT_MODE_SNEAK_REVERSED's blend
    BlendAnimation* sneakReversedBlend;
    Animation* sneakReversedIdleAnim; // link 0xB2; the same for SNEAK_REVERSED and INVISIBLE
    Animation* sneakReversedEndLeftAnim; // link 0xB4; the same two for SNEAK_REVERSED
    Animation* sneakReversedEndRightAnim; // link 0xB3
    PlayerBlendItem barrelItems[SIX_BLEND_ITEMS]; // the six items of PLAYER_CONTEXT_MODE_BARREL's blend
    BlendAnimation* barrelBlend;
    Animation* barrelIdleAnim; // link 0xBB; the animation of CONTEXT_IDLE and CONTEXT_ENTER in a barrel
    Animation* unreadBarrelAnim; // link 0xBC; nothing reads it
    Animation* barrelExitAnim; // link 0xBD; SetPlayerState plays it in PLAYER_SUBSTATE_BARREL_EXIT
    PlayerBlendItem railItems[SIX_BLEND_ITEMS]; // the six items of PLAYER_CONTEXT_MODE_RAIL's blend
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
    Animation* subStateAnims[PLAYER_SUBSTATE_COUNT]; // the animation of each sub-state (subState), by its number (SetPlayerState)
    StateGraph* stateGraph; // the state graph the player's walker runs
    s32 edgeEntered;        // set once the foot probes have sent the state walker to PLAYER_WALKER_ENTRY_EDGE; cleared on PLAYER_STATE_STAND
    FootProbe footProbeA;   // footA's probes: MeasurePlayerFootProbe's, and the placement BuildFootProbe, KeepNearestFootProbeHit and PlaceFootAtProbeHit work
    FootProbe footProbeB;   // the same for footB
    Collider* stateNodes[PLAYER_STATE_COUNT];   // the shape of each state, the player's target shape while in it (SelectPlayerStateAnimation)
    Collider* contextModeNodes[17];   // those of state 6, by contextMode
    Collider* subStateNodes[21];   // those of state 4, by sub-state
    Collider* specialNode;  // the mesh of state 6's special cases
    u8 reserved4[56];
    Collider* unreadNodes[14]; // links 0x6E to 0x75 in [0] to [7], 0x76, 0x78, 0x77, 0x79 and 0x7A in [9] to [13] ([8] none); nothing reads them
    u8 reserved5[36];
    BaseObject* hatDropMount; // link 0x50; DropPlayerExplosiveHat drops mine from its place when none of wornHats is attached, and leaves it shown [inference]
    BaseObject* wornHats[PLAYER_WORN_HAT_COUNT]; // links 0x18E..0x191; DropPlayerExplosiveHat drops mine from the place of the first attached one and takes that one out of the world (remove-from-parent) [inference: the cap Sly takes off]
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
    BlendItemSlot linkBlendItems[PLAYER_LINK_BLEND_ITEM_COUNT]; // the toward, away and idle clips (links 0x157 to 0x159) and the
                            //        weights ControlPlayerOnHook gives them (CreateThreeEntryBlend)
    BlendAnimation* linkBlend; // the blend those weights go to
    f32 linkTowardRamp;     // eased to 1 pushing toward, 0 pushing away (ControlPlayerOnHook): splits the push weight between the toward and away clips
    f32 linkMoveRamp;       // eased to 1 while pushing, 0 while swinging free: the weight of the push clips against the idle one
    BaseObject* unreadLinkObjects[3]; // links 0x5B, 0x62 and 0x63 (g_playerObjectLinks); nothing reads them
    s32 contextMode;        // its PlayerContextMode, the Circle move it is doing (player_state.h)
    TargetCurve* targetCurve; // the curve the player sneaks along (FillPlayerPushRecord); its revealsPlayer set keeps him seen by agents (IsPlayerHiddenFromAgent)
    f32 targetCurvePos;     // the player's place along targetCurve
    TargetPoint* targetPoint; // the point he sneaks round; its revealsPlayer the same (IsPlayerHiddenFromAgent)
    f32 targetPointPlace;   // the place on targetPoint (UpdatePlayerInAir)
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
    MemberObject* memberGroup; // the member object or member group (CLASS_GROUP_MEMBERS) LoadPlayer finds or builds here (FindOrBuildMemberGroup), or 0; no code reads it back
    f32 spinTargetRate;     // the angular rate the spin approaches
    f32 spinRate;           // the angular rate
    f32 spinAngle;          // the spin angle
    Collider* containingCollider; // the liquid volume the player is in (message 10 names it, 11 releases it); UpdatePlayerWaterContact tests a water one
    TextureRenderObject* textureObject;
    FootstepCues footstepCues[PLAYER_FOOTSTEP_CUE_COUNT]; // per walk clip, the two step points of its phase and their volumes (PlayFootstepSound): [0] the run and the context move, [1] the eight-way walk and the invisible sneak, [3] the sneak, [4] the reversed sneak; g_runFootstepCues, g_eightWayFootstepCues, g_unreadFootstepCues, g_sneakFootstepCues and g_reversedSneakFootstepCues at set-up (InitPlayer)
    ChainLink* tailChain;   // link 0x51; StartPlayer sets its iterations to 2, SetPlayerState its gravity (down when hurt, up in water): Sly's ringed tail, the chain links the levels hang under Sly (the developers name his tail's code as the fire slugs' and the van's raccoon tail's, the two other users of chain links)
    ChainLink* secondChain; // link 0x5A; SetPlayerState gives it the same gravity as tailChain on entering and leaving HURT
    s32 canDoubleJump;      // set by a jump, cleared by the double jump and the air moves
    f32 airEntryMark;       // set to F32_MAX on entering PLAYER_STATE_AIR (SetPlayerState); never read
    Collider* ledgeCollider; // the collider whose ledge the player holds
    Vec4 ledgeLocalPoint;   // filled by TransformPointBetweenFrames (PrunePlayerContacts)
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
    Collider* attackVolumes[ATTACK_VOLUME_COUNT]; // by AttackVolume; the collider ApplyPlayerAttackHits reaches with in each attack
    s32 foundNodeCount;     // the number of foundNodes entries (ApplyPlayerAttackHits adds up to PLAYER_FOUND_NODE_CAPACITY); cleared by the cane attacks (SetPlayerCaneMode)
    PlacedObject* foundNodes[PLAYER_FOUND_NODE_CAPACITY]; // the objects ApplyPlayerAttackHits's events reached, which DeliverObjectEvent skips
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
    HitStamp hitStamps[PLAYER_HIT_STAMP_COUNT];  // the objects UpdatePlayerWaterContact hit and when

    s32 padSelectMode;      // a PathMoveMode (SetPlayerPadSelectMode)
    MemberObject* landingListener; // link 0x185; sent an empty message when the player lands from the air on the ground or in a sneak (SetPlayerState)
    MemberObject* perchLandingListener; // link 0x186; the same for a landing on a rail or a spire
    f32 outerFadeScale;     // 1.0 at set-up (InitPlayer)
    f32 innerFadeScale;     // 1.0 at set-up
    BaseObject* invisibilityObject; // link 0x18B; added to its parent on entering PLAYER_CONTEXT_MODE_INVISIBLE, removed on leaving PLAYER_STATE_CONTEXT: the invisibility's effect, an effect spawner under Sly in every level that places him
    s32 hitCounted;         // set when a hit costs a charm or a life (ApplyHitToPlayer); RecoverPlayerFromHit takes the charm (FinishControllableHit) and clears it; ContinueAfterPlayerKnockback, landing Sly on a target, takes the charm without clearing it
    f32 buttonPressTime;    // the time Cross was last pressed in PLAYER_STATE_HURT with a Lucky Charm (ControlPlayer)
    s32 pressArmed;         // set between the hurt clip's markers 0x15E and 0x15F: a Cross press within g_hurtRecoverPressWindow then runs the hit's callback at once (ControlPlayer)
    MeshMotion* savedHook;  // the hook put aside on entering state 13, given back on leaving it (SetPlayerState)
    PlayerCommandQueue* commandQueue; // the entry queue that drives it (BindPlayerCommandQueue, UnbindPlayerCommandQueue)
    s32 slowMotionOn;       // set while the Slow power-up holds the game at g_slowTimeScale (UpdatePowerUps); without Perpetual Slow Motion cleared on landing (SetPlayerState) and on a jump in the air with Triangle up (ControlPlayer)
    f32 speedUpAmount;      // the Fast power-up's speed-up, 1 while Triangle is held, eased back to 0 (UpdatePowerUps)
    Animation* decoyAnim;   // link 0x153; SetPlayerState plays it in state DECOY; it sets the decoy out [inference: its script]
    Decoy* decoy;           // link 0x151, needed by POWER_UP_DECOY; entering state DECOY puts it under Sly, out of the world, for decoyAnim to set out [inference]; agents chase it (SetAgentDecoyTarget); the player hands it contacts (PrunePlayerContacts)
    Animation* stunAnim;    // link 0x154; SetPlayerState plays it in state STUN; in the levels a clip event of it starts the Stun's flash bang, the screen flash under Sly
    f32 stunTime;           // when the stun was last turned on or off (SetStunActive); UpdatePowerUps ends the stun 3 seconds after it
    s32 stunActive;         // set while the stun is on (SetStunActive): guards keep their state and facing
    Animation* mineDropAnim; // link 0x155; SetPlayerState plays it in MINE_DROP
    Animation* mineDetonateAnim; // link 0x156; SetPlayerState plays it in MINE_DETONATE
    s32 safePlaceCount;    // how many safePlaces entries are used (up to PLAYER_SAFE_PLACE_CAPACITY)
    SafePlace safePlaces[PLAYER_SAFE_PLACE_CAPACITY]; // the places it has stood (RecordPlayerSafePlace)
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
    StepSequence* pendingCaption; // the conversation ShowSequenceToPlayer was handed, shown once the Binocucom is up (PLAYER_SUBSTATE_BINOCUCOM_LOOK)
    s32 binocucomBlocked;   // a bool script property: the Binocucom is lowered and cannot be raised, and L1 replays only a framed caption (ControlPlayer)
    s32 probeContactsDisabled; // set, the player adds no probe contacts
    BaseObject* penalizedTarget; // the spot Sly last left for the air (a hook, climbable, target curve or point, spire or rail; SetPlayerState), cleared when he leaves the air: AddRepeatTargetPenalty adds g_repeatTargetPenalty to it
    KeyLock* keyLockActivation; // a locked key lock Sly is to try (QueuePlayerWalkerActivation), taken by RunPlayerQueuedActivations
    Pickup* firstActivation; // QueuePlayerFirstActivation
    Pickup* secondActivation; // QueuePlayerSecondActivation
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
    f32 attackAngleLimit;   // the widest bearing to a target it attacks, in radians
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
    f32 fadeDelay;          // the seconds between the end of the defeat clip and the fade-out
    PatrolStop* patrolStop; // the stop it acts at in PATROL_ACTION
    s32 attackPartCount;
    AgentAttackPart attackParts[AGENT_ATTACK_PART_CAPACITY];
    BodyContact* attackContacts; // what the attack parts touched this frame (DeliverAgentAttackHits)
    Vec4 launchVelocity;    // the velocity its hit throws the target with
    s32 ignoresAttackGrace; // its attacks land even in the first AGENT_PLAYER_ATTACK_GRACE of the player's
    s32 hitClipCount;
    AgentHitClip hitClips[AGENT_HIT_CLIP_CAPACITY];
    s32 hasMemberGroupId;   // memberGroup is the object of memberGroupId, not the member objects under the agent
    s32 memberGroupId;
    BaseObject* memberGroup; // sent the spawn message of the hit effects when it is hit
    s32 hasProjectilePoolId; // projectilePool is the object of projectilePoolId, not the first pool under the agent
    s32 projectilePoolId;
    ObjectPool* projectilePool; // the objects it throws at its target
    s32 defeatedFlagIndex;  // its bit of the flag table, set when it is defeated so that it stays gone
    s32 usesStartPhase;     // set until its first update: IDLE starts at startPhase
    f32 startPhase;         // how far through the clip IDLE starts, 0 to 1; negative for a random phase
    s32 flies;              // it pitches and moves in the air toward its goal (the ghosts)
    f32 pitchAimLift;       // how far above its target a flying agent aims
    f32 pitch;              // the pitch it turns toward
    u8 reserved3[8];
    PaddedQuadratic chaseSpeedCurve; // a flying agent's speed while chasing, of the distance to its goal
    s32 hasAssignedTarget;  // it hunts assignedTarget instead of the active controllable
    s32 repicksAssignedTarget; // it picks the nearest object of assignedTargetId every frame
    PlacedObject* assignedTarget;
    s32 assignedTargetId;   // Murray, for the guards of the levels where Sly covers him from a turret
    BaseObject* decoyTarget; // the player's decoy, its first choice of target
    BaseObject* target;     // the target it listens to (selectTarget)
    s32 coinDropCount;      // the coins it drops when defeated, a CoinDropCount
    Vec4 coinDropOffset;    // where they drop from, in its own frame
    s32 coinDropKeepsCountdowns; // its drop does not advance the assist controller's countdowns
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
    ValueRange leapFractionRange; // how much shorter or longer than leapSpan a leap may be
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
    u8 reserved7[4];

    const AgentDescriptor* descriptor() const { return (const AgentDescriptor*)desc; }
};

// A flashlight guard: it sees what the beam of its flashlight takes in, and what comes close to it.
#define FLASHLIGHT_SEE_THROUGH_CAPACITY 5
struct FlashlightGuard : Agent {
    s32 beamId;
    FlashlightBeam* beam;
    f32 reachRadius;        // outside the beam it sees a target this near, in the ground plane
    f32 reachHeight;        // and no further than this above or below
    f32 sneakMusicRadius;   // the sneaking music plays while the target is this near
    f32 sneakMusicHeight;   // and no further than this above or below
    s32 sneakMusicZoneId;   // or, with one, while the target is in this zone
    PlacedObject* sneakMusicZone;
    BaseObject* lookTarget; // what the beam points at in the current state, or 0
    AimAttachment* beamAim; // aims the beam
    IdObjectSlot stateLookTargets[AGENT_STATE_COUNT]; // the lookTarget of each state
    SoundLevelEntry* sneakSoundLevel; // the sound level of the sneaking music, held while it plays
    s32 searchLoopCount;    // how often the search clip has looped
    s32 alwaysSees;
    s32 blinded;            // it sees nothing
    s32 sightFlags;         // FlashlightSightFlag bits
    s32 seeThroughCount;
    IdObjectSlot seeThroughObjects[FLASHLIGHT_SEE_THROUGH_CAPACITY]; // the objects that do not block its sight
};

// FlashlightGuard::sightFlags.
enum FlashlightSightFlag {
    FLASHLIGHT_SIGHT_FLAG_IGNORES_HIDING = 1,   // sees the player even while he hides
    FLASHLIGHT_SIGHT_FLAG_NO_LINE_OF_SIGHT = 2, // sees through walls
};

// A guard without a flashlight (also the ghosts, the fire slugs and Sir Raleigh): it sees all around up
// close and in a narrowing cone further out, through anything in the way, but only a target on its
// leash: inside leashZone, or within leashDistance and leashHeight of where the guard started. Once it
// has seen the target it keeps seeing it until the target leaves the leash. It never searches.
struct ConeGuard : Agent {
    f32 leashDistance;
    f32 leashHeight;
    s32 leashZoneId;
    PlacedObject* leashZone; // replaces the two distances
    f32 nearRange;          // up to this distance it sees to nearAngle either side
    f32 farRange;           // up to this one the angle narrows to farAngle; it sees no further
    f32 farAngle;
    f32 nearAngle;
    s32 sightZoneId;
    PlacedObject* sightZone; // a target in it is seen whatever its distance and bearing
    union {
        struct {
            s32 engaged;    // it has seen the target
            s32 launched;   // an object pool launched it: it always sees
        };
        s64 engagedOrLaunched; // both, tested at once
    };
    s32 disabled;           // it sees nothing
    u8 reserved[12];
};

typedef char check_ConeGuard[sizeof(ConeGuard) == 0xC50 ? 1 : -1];

// 0x0B, Sir Raleigh, the boss of episode 1 (MarkBossBeaten(1)): a cone guard that bounces after Sly
// over a ring of six platforms and, once his bounces run out, gives the chase up; he takes four
// hits, each moving him to his next phase (RALEIGH_PHASE_*, level_ids.h).
#define RALEIGH_HIT_COUNT 4         // the hits of his power meter, one per phase
#define RALEIGH_PLATFORM_COUNT 6    // his ring of platforms
struct RaleighBoss : ConeGuard {
    StateGraph* stateGraph; // the graph of his phase walker
    StateWalker* stateWalker; // his phase walker
    s32 phase;              // his RALEIGH_PHASE_* key
    s32 bouncesLeft;        // 5 at each chase (8 when, outside phase 3, it starts within 300 of initialPos); at 0 he no longer sees Sly (CanRaleighBossSeeTarget) and gives the chase up [inference: deflated, open to the cane]
    BaseObject* returnObject; // link 0x2E7, found in the world: what he heads back to (AGENT_STATE_RETURN) unless disabled
    PlacedObject* platforms[RALEIGH_PLATFORM_COUNT]; // the six platforms, which the contact-ignore test never ignores (TestRaleighBossIgnoresContactExceptPlatforms)
    PlacedObject* lastPlatform; // the platform he last landed on in RALEIGH_PHASE_3
    s32 phaseFlagIndices[RALEIGH_HIT_COUNT]; // a flag table bit per phase, set by its hit
    s32 phasesLeft;         // the hits still to land; no code reads it
    u8 reserved[12];
};

// 0x0C, Muggshot, the boss of episode 2 (MarkBossBeaten(2)): fires his two guns in three fights
// (MUGGSHOT_STAGE_*, level_ids.h). A hurt never uses up a hit (EnterMuggshotBossState): the level's
// script ends each fight (AdvanceMuggshotBossPhase) and he retreats to the next [inference: when
// Sly has turned the mirrors' light on him, which burns him].
#define MUGGSHOT_PHASE_COUNT 3  // the fights before he is beaten
struct MuggshotBoss : Agent {
    s32 disabled;           // a script property, as ConeGuard::disabled: while set he does not go for Sly (CanMuggshotBossSeeTarget)
    PlayerBlendItem blendItems[SIX_BLEND_ITEMS]; // the six entries of his chase clip's blend (CreateSixEntryBlend)
    BlendAnimation* blendView;
    s32 footAInFirstRange;  // footA's blend entry was in its cycle's first range last frame (UpdateMuggshotBossState)
    s32 footBInFirstRange;  // the same for footB
    StateGraph* walkerGraph;
    StateWalker* walker;    // his stage walker (MUGGSHOT_STAGE_* keys); a script property
    BaseObject* returnObject; // a frame (TransformObject) the level's script sets: AGENT_STATE_RETURN heads for it
    ObjectPool* firstPool;  // Muggshot's first gun (link 0x440)
    ObjectPool* secondPool; // his second gun (link 0x441)
    s32 ringAnchorCount;    // the number of ringAnchors
    RingAnchor* ringAnchors; // the burn ring's anchors (a copy of g_muggshotBossRingAnchors)
    s32 phase;              // the fights ended (AdvanceMuggshotBossPhase)
    s32 burning;            // set between his clip's markers MUGGSHOT_MARKER_BURN_ON and _OFF: the burn ring is drawn
    Animation* phaseEndClips[MUGGSHOT_PHASE_COUNT]; // the clip of each fight's end state (g_muggshotBossClipIds, ResolveAgentClip)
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
    Animation* hitAnimation; // the hit animations the script gives (SetPandaKingBossHitAnimations): the default, and a cane hit's in an A swing (PLAYER_CANE_MODE_ATTACK_A, _A_STANDING) or with no player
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
#define MURRAY_OBJECT_CAPACITY 4
struct Murray : Agent {
    s32 objectCount;        // the number of objects (AddMurrayObject)
    Agent* objects[MURRAY_OBJECT_CAPACITY];      // the objects to be dealt with at stateTarget (a script built-in adds them)
    BaseObject* walkTarget; // a frame (TransformObject) RETURN heads for and IDLE faces along (script property)
    BaseObject* stateTarget; // a frame (TransformObject) CHASE heads for and FACE_TARGET faces along (script property); dropped once no object is left (HasAttachedSeekingTarget) and on entering RETURN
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
    SpawnPoint* node; // the spawn point it came out of, one of the swamp skiff's (SpawnPoint, SpawnPiranhaAtRandomNode)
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

// An entry of Mz. Ruby's table syncedPlayers (AddMzRubyBossSyncedPlayer adds one): an animation
// player and the number of beats its animation spans, whose speed SyncMzRubyBossPlayersToBeat keeps
// on her beat.
struct BeatSyncedPlayer {
    AnimationPlayer* player;
    s32 beats;
};

// 0x13, Mz. Ruby, the boss of episode 3 (MarkBossBeaten(3)): counts beats at a tempo
// (UpdateMzRubyBoss) and sends notes to arrive on them, for her dodge collider to judge Sly's
// presses against (JudgeMzRubyDodgeInput); her fight's stages are MZ_RUBY_STAGE_* (level_ids.h).
struct MzRubyBoss : Agent {
    Animation* noteClips[MZ_RUBY_NOTE_COUNT]; // the clip she casts each note with, by MzRubyNote (g_mzRubyBossNoteClipIds)
    Animation* castClip;    // the clip of the note just scheduled, played on her next attack in a cast stage
    ObjectPool* notePools[MZ_RUBY_NOTE_COUNT]; // the pools of note projectiles, by MzRubyNote (links 0x4E7 to 0x4EA)
    MzRubyTimeline* pendingTimeline; // the timeline to start when the beat clock restarts
    MzRubyTimeline* timeline; // the timeline she runs (EndMzRubyBossTimeline)
    MzRubyDodgeCollider* dodgeCollider; // the active dodge collider (HandleMzRubyDodgeColliderActivation sets it)
    s32 castNote;           // the MzRubyNote just scheduled
    f32 castTime;           // the clock when it was scheduled
    BaseObject* faceObject; // a frame (TransformObject) the level's script sets: she goes to it in states 12 and 13 and, in the intro and after a hit, faces along it
    s32 callShown;          // set while her call is shown (MZ_RUBY_TIMELINE_CALL_START to CALL_END); no reader
    StateGraph* walkerGraph; // the graph of her stage walker
    StateWalker* walker;    // her stage walker (MZ_RUBY_STAGE_*); a script property
    u8 reserved1[4];
    s32 tempo;              // the tempo in beats a minute (SetMzRubyBossTempo)
    s32 responseDelayBeats; // the beats from a note to the press that answers it (SetMzRubyBossResponseDelay)
    f32 responseDelaySeconds; // the same in seconds: the note's flight time
    s32 syncedPlayerCount;  // the number of syncedPlayers (AddMzRubyBossSyncedPlayer)
    BeatSyncedPlayer* syncedPlayers; // a table of 128 animation players kept on the beat (init)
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

// HoverBlaster (hover_blaster.cpp), the hover blaster Sly drives in A Ghastly Voyage and
// Rapid Fire Assault (the levels that hold it, besides the hubs where it is parked; Sly rides
// inside it (playerFrameObject) and steers it with both sticks, the left moving it (up to 800
// units a second, headingVelocity) and the right turning it to face the stick and, once it faces
// within 0.5 radians, sending its walker to
// HOVER_BLASTER_KEY_AIMED (whose clip fires [inference]), the job's controls; the submarine
// (0x15) and the hacking avatar (0x1D) are the game's other twin-stick vehicles). A turning
// collider whose color blends to red while it is hit: with a Lucky Charm it only flashes, without
// one Sly is thrown out of it. Cross parks it when it is parkable. Formerly named
// TintBlendCollider. state: HoverBlasterState.
struct HoverBlaster : Character {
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

// Submarine (chest_hunt.cpp), the submarine Sly drives in Treasure in the Depths, its only
// level: the left stick moves it (SUBMARINE_MOVE_STICK_THRESHOLD), the right aims (and fires
// [inference]) past SUBMARINE_AIM_STICK_THRESHOLD; it starts with its start animation and leaves
// the level with its exit animation once the hunt is done. Formerly named WalkerCollider.
#define SUBMARINE_SPAWNER_CAPACITY 3
struct Submarine : Controllable {
    s32 state;              // its SubmarineState, -1 at set-up
    s32 aimState;           // its SubmarineAimState, -1 at set-up
    f32 heading;            // the heading of the left stick
    f32 stickLength;        // how far the left stick is pushed
    f32 aimHeading;         // the heading of the second stick
    f32 aimLength;          // how far the second stick is pushed
    f32 speedScale;         // the scale of the stick length in the move offset
    Vec4 moveOffset;        // the offset ControlSubmarine computes from the heading (ComputePolarOffset)
    StateGraph* stateGraph; // the graph of the state walker
    StateWalker* stateWalker; // the walker that follows the state
    PlayingSound* stateSound; // the sound of the state
    PlacedObject* aimedPart; // link 0x291; ControlSubmarine turns it toward aimHeading
    StateGraph* aimStateGraph; // the graph of the aim state walker
    StateWalker* aimStateWalker; // the walker that follows the aim state
    PlayingSound* aimStateSound; // the sound of the aim state
    EffectSpawner* stopSpawnerA; // link 0x297; the effect spawner a message of code 0x295 turns off (with sound 0x152)
    EffectSpawner* stopSpawnerB; // link 0x298; the same for code 0x296
    BaseObject* spawnerScope; // link 0x299; the object StartSubmarine gathers the effect spawners (id 0x50) under
    s32 spawnerCount;       // how many effect spawners spawners holds
    EffectSpawner* spawners[SUBMARINE_SPAWNER_CAPACITY]; // the effect spawners gathered at start
    ChestHuntManager* controller; // the chest hunt manager watching it (ResolveChestHuntManagerLinks); without one StartSubmarine turns it off
    Animation* exitAnimation; // link 0x29B; played on entering state 3, which begins the level exit
    Animation* startAnimation; // link 0x29A; played on entering state 2, the state it starts in
    AnimationPlayer* stateAnimPlayer; // the animation player of the state
    s32 stateAnimDone;      // set when the state's animation finished
};

typedef char check_Submarine[sizeof(Submarine) == 0x690 ? 1 : -1];

// A fixed gun that Sly works through the Binocucom's turret sight to cover someone: Murray, at the
// blasting stations of Murray's Big Gamble and The King of the Hill, or himself in A Temporary Truce,
// where Carmelita shoots while an entry queue drives him. The sight's crosshair turns red on whoever
// must not be hit and yellow on a guard. Enemies hunt the one it covers, and pickups fly to him.
#define TURRET_HIGHLIGHT_CAPACITY 16
struct Turret : Controllable {
    StateGraph* stateGraph;
    StateWalker* stateWalker; // at a TURRET_KEY_*
    ObjectPool* pool;       // its shots
    BaseObject* cameraAnchor; // where the camera looks from while it is active
    Controllable* covered;  // the character it covers
    Agent* coveredAgent;    // the same, when it is an agent and not the player
    s32 pressArmed;         // set between the PRESS markers of the covered agent's clip; unused
    u8 reserved[4];
    s32 alignsCamera;       // the camera takes its rotation when it becomes active
    s32 looksAtFramedObject;  // in TARGET_CAMERA_MODE_AIM the camera looks at its kept object, not along the stick
    s32 highlightCount;
    BaseObject** highlightObjects; // objects, besides the guards, that turn the crosshair yellow
    s32* highlightIds;      // their ids
    s32 cameraMode;         // the TargetCameraMode it is worked in
    f32 baseYaw;            // its own direction, from which the camera may turn by the two ranges
    f32 basePitch;
    ValueRange pitchRange;
    ValueRange yawRange;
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
    VAULT_REACTION_COUNT
};

// One of a vault's three dials: its object, the object that shows its digit, and the walker
// whose key (0x390 + digit) is the digit it is set to.
struct VaultDial { s32 owner; BaseObject* object; StateWalker* walker; };

#define VAULT_DIAL_COUNT 3
#define VAULT_REWARD_COUNT 28   // the rows of g_vaultRewardTable (vault.cpp)

// Vault: a level's vault, a safe with a three-digit combination lock. It opens when the
// clue bottles of the level are all found and Sly dials the combination, and gives a reward
// (VaultReward): the police file in Paris, the episode's blueprints for its third vault, else
// the next Thievius Raccoonus page.
struct Vault : Controllable {
    StateGraph* stateGraph; // the graph of the walker
    StateWalker* stateWalker; // a handle (CreateStateWalker)
    BaseObject* useObject;  // the object Sly uses the vault from (link 0x37C, vault.cpp; ChooseNearbyPlayerTarget)
    VaultDial dials[VAULT_DIAL_COUNT];     // StartVaultDial sets each up
    s32 combination;        // the three-digit combination, hundreds first, the dials are compared with
    s32 extraId;            // the link id of the extra object
    StepSequence* extraObject; // the extra object's sequence, queued on every activation (HandleVaultActivation)
    s32 triggerId;          // the link id of the trigger object
    BaseObject* triggerObject; // the object that announces the player's step
    s32 seatsPlayer;        // set, the trigger object's message 12 puts Sly at the vault (PLAYER_CONTEXT_MODE_VAULT) instead of playing a reaction line (HandleVaultNotification)
    VaultReactionGroup reactionGroups[VAULT_REACTION_COUNT]; // the lines played as bottles are found (VaultReaction)
    s32 reward;             // the VaultReward bit it gives, 0 for none
    s32 rewardIndex;        // the index of reward in g_vaultRewardTable, -1 for none
    StepSequence* rewardSequences[VAULT_REWARD_COUNT]; // the sequence played for each reward of g_vaultRewardTable (links of g_vaultLinks)
    s32 queueCount;         // how many objects are queued
    StepSequence* queue[1]; // the queued objects, run one at a time
    u8 reserved[32];
};

// 0x18, the swamp skiff of Piranha Lake: driven with the stick, it fires its flamethrower (Cross
// or Square) with a shot of fuel from a caught piranha to light the tiki torches within the time
// limit.
#define SWAMP_SKIFF_GROUND_PROBE_COUNT 4
struct SwampSkiff : Controllable {
    StateGraph* carryGraph;
    StateWalker* carryWalker; // a handle (CreateStateWalker)
    f32 heading;            // the heading it is driven along
    f32 lastGroundTime;     // the clock when it last had a floor contact
    f32 push;               // the stick's push times pushStrength (ControlSwampSkiff)
    f32 pushStrength;
    f32 topSpeed;
    Vec4 groundNormal;
    PlacedObject* runOverZone; // link 0x3DD: the shape a piranha inside of, while it is attached,
                            //       is run over and gives a fuel shot (UpdatePiranha)
    LiquidVolume* liquid; // the liquid volume it floats on (Piranha Lake's water: the class's only level),
                            //       from OBJECT_NOTIFY_CONTACT_BEGAN/_ENDED; it sets the afloat speeds
    BaseObject* unreadUnattachedLink; // link 0x3DE, searched among unattached objects too (g_swampSkiffStartLinks); never read
    BaseObject* groundProbes[SWAMP_SKIFF_GROUND_PROBE_COUNT]; // the four objects whose floor UpdateSwampSkiff samples
    PlacedObject* poseObject;
    BaseObject* restTarget; // the pose source's target when nothing is carried
    AimAttachment* poseSource;
    EffectSpawner* carrier; // the flamethrower, an effect spawner [inference: its record's member
                            //       (rec->member) is pointed at the torch it aims at (ControlSwampSkiff)]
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
    ObjectList freeSpawnNodes; // the piranhas' free spawn points (SpawnPoint); linked through SpawnPoint::listNext (init); filled by the start method
    ObjectList usedSpawnNodes; // the spawn points in use; linked through SpawnPoint::listNext (init)
    StateGraph* stageGraph;
    StateWalker* stageWalker; // its stage walker (SWAMP_SKIFF_STAGE_*)
};

// How fast a rival drives over a race: a share of its top speed, as a quadratic of the race's
// progress (0 to 1), kept within a range.
struct VehiclePace {
    PaddedQuadratic curve;
    ValueRange range;
    u8 reserved[8];
};

// Vehicle::wheels.
enum VehicleWheelIndex {
    VEHICLE_WHEEL_FRONT_RIGHT = 0,
    VEHICLE_WHEEL_FRONT_LEFT = 1,
    VEHICLE_WHEEL_REAR_RIGHT = 2,
    VEHICLE_WHEEL_REAR_LEFT = 3,
    VEHICLE_WHEEL_COUNT
};

#define VEHICLE_MARKER_CAPACITY 16
#define VEHICLE_PUSHED_CAPACITY 8

// A car: the racers of At the Dog Track and A Desperate Race, and the Cooper Van. It rides on four
// sprung wheels, driven by the pad or by itself along a path, with laps, places and nitros in a race
// and a ram that knocks other bodies away.
struct Vehicle : Controllable {
    f32 frontWheelRadius;
    f32 rearWheelRadius;
    f32 maxSpeed;
    f32 sideLimit;          // the furthest it goes from the path's center line
    PaddedQuadratic assistCurve; // easyPace's weight, as a quadratic of the level's assist level
    VehiclePace hardPace;   // its pace with no assist
    VehiclePace easyPace;   // its pace with full assist
    VehiclePace racePace;   // the two blended, for this race
    PlacedObject* shadow;   // kept upright however the vehicle tilts
    f32 targetHeading;      // the heading it steers to
    f32 targetSpeed;
    f32 steerAngle;         // the front wheels'
    s32 contactStamp;       // counts frames; a wheel stamped with it touches the ground now
    VehicleWheel wheels[VEHICLE_WHEEL_COUNT];
    PathCurveObject* path;  // the center line of the track
    f32 pathLength;
    f32 pathTime;           // its place on path, as a time of the curve
    f32 pathDistance;       // the same as a length
    f32 sideOffset;         // how far it is to the left of the center line
    f32 sideTarget;         // the side offset it aims for
    PathCurveObject* racingLine; // the curve it follows when nobody is in the way
    f32 racingLineTime;     // its place on racingLine
    f32 uprightTime;        // the clock when it last stood upright
    f32 nitroTime;          // the clock when it last used a nitro
    s32 nitros;             // the nitros it holds
    f32 pace;               // the share of maxSpeed it drives at along the path
    f32 paceTarget;
    f32 paceChangeTime;     // the clock when paceTarget is chosen again
    f32 grip;
    f32 pushedTime;         // the clock when another vehicle last rammed it
    s32 markerCount;
    PathMarker markers[VEHICLE_MARKER_CAPACITY];
    PathMarker* firstMarker; // the finish line
    PathMarker* currentMarker; // the last lap marker it passed
    PathMarker* activeZone; // the zone it is in, or 0
    s32 lap;
    s32 lapCount;           // the laps of the race
    s32 place;              // its place among the vehicles, 1 for the first
    s32 placeCount;         // how many vehicles there are
    f32 placeChangeTime;    // the clock when place last changed
    EffectSpawner* nitroEffect; // fades over the boost
    BaseObject* spinEmitter; // sent the particles of the spinning wheels
    BaseObject* skidEmitter; // sent the particles of the sliding wheels
    u8 reserved6[8];
    PlacedObject* frontAxle; // drawn stretched between the front wheels
    PlacedObject* rearAxle;
    s32 kind;               // a VehicleKind
    s32 mode;               // a VehicleMode
    f32 modeTime;           // the clock when the mode was set; unused
    PointGraphObject* pathGraph; // unused
    u8 reserved7[4];
    StateGraph* walkerGraph;
    StateWalker* walker;    // the van's own animation: at rest, and the ram's attack
    Collider* bumper;       // the ram, what the vehicle touches other bodies with
    s32 pushedCount;
    Collider* pushed[VEHICLE_PUSHED_CAPACITY]; // the bodies the ram has knocked away, each once
    BodyContact* contacts;  // the ram's contacts of this frame
    Agent* partner;         // the driver, Murray: pickups fly to him, and the key scenes are his
    PlayingSound* slideSound; // the tires
    PlayingSound* engineRevSound; // louder and higher with speed
    PlayingSound* engineIdleSound; // fades with speed
    u8 reserved8[4];
    f32 slidePitchOffset;   // a slight detuning, so that no two vehicles sound alike
    f32 engineRevPitchOffset;
    f32 engineIdlePitchOffset;
    f32 unusedPitchOffset;
    f32 drive;              // how hard the ground bears the wheels, 0 in the air to 1
    f32 soundSpeed;         // the speed the engine sounds follow, eased
    u8 reserved9[12];
};
typedef char check_VehiclePace[sizeof(VehiclePace) == 0x20 ? 1 : -1];

// The Cooper Van with its roof turret, in A Hazardous Path: the van drives along its path while Sly
// aims a reticle and fires with Square. A hit with a Lucky Charm flashes it red
// (TURRET_VAN_MODE_HIT); one without throws Sly off (TURRET_VAN_MODE_THROWN).
struct TurretVan : Vehicle {
    s32 turretMode;         // a TurretVanMode
    f32 turretModeTime;     // the clock when it was set; unused
    StateGraph* stateGraph;
    StateWalker* stateWalker; // at a TURRET_VAN_KEY_*
    PlacedObject* gun;      // pointed at the reticle; Sly's hands are on it, and the camera follows it
    PlacedObject* turretMount; // turns about the vertical with the camera
    PlacedObject* playerFrameObject; // Sly's figure in the turret, whose place he takes when he is thrown off
    PlacedObject* riderBody; // the figure's body, which sways with the gun on springs
    OwnerSnapshotAttachment* riderAttachment; // what sways it
    Vec4 riderOffset;       // riderBody's position in the gun's frame at rest
    s32 pulseActive;        // the red flash; no hit lands while it lasts
    f32 pulseStartTime;     // the clock at the hit
    f32 pulseFadeStart;     // the clock when TURRET_VAN_MODE_HIT ended
    f32 buttonPressTime;    // the clock when Cross was last pressed in TURRET_VAN_MODE_HIT
    s32 pressArmed;         // Cross ends the hit now (set between the clip's PRESS markers)
    BodyContact* contactChainHead; // the contacts with parts that hurt
    PlacedObject* pathFrameObject; // carried along the path with the van, level with it
};

// 0x1B, the jetpack Sly flies in Clockwerk's fight (clockwerk_boss.cpp; the "Invert Jet Pack"
// option, GAME_OPTION_INVERT_JET_PACK, turns its stick's y round): held at an anchor point that
// the stick steers about a frame the level moves, it aims a reticle about an object of the level [inference: Clockwerk] and takes a hit
// with a Lucky Charm (JETPACK_MODE_CHARM_HIT) or drops Sly (JETPACK_MODE_FALL) without one.
struct Jetpack : Controllable {
    s32 mode;               // its JetpackMode (SetJetpackMode)
    f32 modeStartTime;      // the clock when the mode was set
    AnimationPlayer* modeAnimPlayer; // the player of the mode's clip (a speed of 0 ends a charm hit at once)
    f32 heading;            // the angle about z targetRot takes outside modes 2 to 4 (ControlJetpack); no C writes it
    Mat3 targetRot;         // the rotation the collider turns toward (TurnColliderTowardRotation in StepJetpack; ControlJetpack builds it)
    ObjectPool* shotPool;   // an object pool (ObjectPool; link 0x45D, found by id alone): StartJetpack makes aimFrame its target's frame (ObjectPoolTarget::frameObject, 0xE0) and ControlJetpack sets its target point (0xF0) to the reticle's point in that frame, as AimTurret does for the turret's pool [inference: the pool of the jetpack's shots; the class from the layout and use of that record]
    StateGraph* stateGraph; // the graph of the walker (level data)
    StateWalker* stateWalker; // the state walker Square moves between its two pairs of keys (ControlJetpack)
    BaseObject* unreadLink; // link 0x461 (g_jetpackLinks); never read
    PlacedObject* aimFrame; // the object whose frame the reticle's aim is in, and shotPool's target frame; the jetpack faces it
    PlacedObject* aimTargetObject; // the object the reticle's aim window centers on, taken into aimFrame's frame (ControlJetpack)
    PlacedObject* anchorFrame; // the object whose frame the anchor point and the lean are taken in (StepJetpack, PlaceJetpackAtAnchor, UpdateJetpack)
    BaseObject* unreadLinks[2]; // links 0x465 and 0x466 (g_jetpackLinks); never read
    PlacedObject* turnedParts[2]; // the two objects ControlJetpack turns toward the reticle's point [inference: its two rocket launchers]
    PlacedObject* thirdTurnedPart; // a third, turned toward that point in its attachment's frame unless it has an orientation attachment (ControlJetpack)
    PlacedObject* followTarget; // an object g_jetpackLinks links (ResolveObjectLinks): what follower follows (StartJetpack)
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
    Animation* unusedModeAnim; // the clip of JETPACK_MODE_UNUSED, which no C enters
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
#define MZ_RUBY_EXPECTED_PRESS_CAPACITY 8
struct MzRubyDodgeCollider : Controllable {
    StateGraph* walkerGraph;
    StateWalker* walker;
    TransformObject* noteTargets[MZ_RUBY_NOTE_COUNT]; // where each note's projectile flies to, by MzRubyNote
    PlayerCommandQueue* commandQueue; // the entry queue it binds to the player (JudgeMzRubyDodgeInput)
    s32 nextEntry;          // the index of the entry being judged
    s32 entryCount;         // the number of entries held
    MzRubyExpectedPress entries[MZ_RUBY_EXPECTED_PRESS_CAPACITY]; // the presses expected, entryCount of them, nextEntry the next (the control method, JudgeMzRubyDodgeInput)
    f32 pressBeat;          // the beat position of the press
    s32 pressedNote;        // the MzRubyNote pressed
    TransformObject* frameAnchor; // the transform the collider and Sly are held on
    s32 judging;            // set while presses are judged
    f32 timingWindowBeats;  // the width of the window around a beat, in beats (g_mzRubyTimingWindowRange)
    s32 charmSpent;         // set when a Lucky Charm took a missed note; immune until the response ends
    MzRubyBoss* boss;       // Mz. Ruby
};

// HackingAvatar (hacking_avatar.cpp), Bentley's hacking avatar in Bentley Comes Through, its only
// level (the job's rules match: 13 security codes to collect (g_hackingCodeTotal, the count
// caption's limit), five green health bars (hitsLeft starts at 5; the hits caption shows five
// pips), the twin sticks (the left drives, the right aims and fires), the green tint, and the Lucky
// Charm that saves it once its bars are gone). Each touch of a loose item (PlayerFlaggedCollider,
// [inference: a data packet's shard]) takes one of hitsLeft and plays the hit clip, which slows the
// game and swells the collider to push what touches it away; with none left a touch is a real hit:
// a Lucky Charm saves it (and refills 3), else it fails and the try-again page opens. Touching an
// object of id HACKING_CODE_ID collects it. Formerly named HitCountCollider.
#define HACKING_AVATAR_STATE_ANIM_COUNT 4
#define HACKING_AVATAR_PLACE_POINT_CAPACITY 32
#define HACKING_AVATAR_ITEM_CAPACITY 16
struct HackingAvatar : Controllable {
    s32 state;
    f32 stateTime;
    Animation* stateAnims[HACKING_AVATAR_STATE_ANIM_COUNT]; // the animation of states 0 to 3 (state 4 plays the last)
    AnimationPlayer* animPlayer; // the player of the state's animation
    CaptionSpeaker* drivenObject; // the caption speaker whose portraitPlace it drives by the stick (hacking_avatar.cpp)
    Point2 drivenBase;      // drivenObject's portraitPlace at the start, which the stick's gain scales
    s32 acceptedMark;       // set after an accepted request
    f32 acceptedTime;
    f32 markStartTime;
    f32 heading;            // the heading the stick asks for
    f32 aimHeading;         // the heading of the second stick
    Vec4 desiredVelocity;
    PlacedObject* aimObject; // an object it turns with itself (UpdateHackingAvatar sets its matrix)
    StateGraph* walkerGraph;
    StateWalker* walker;
    f32 speedLimit;         // the stick's strength, at least 0.25; bounds the acceleration
    f32 stickGain;
    BaseObject* unreadLink; // link 0x52D (g_hackingAvatarLinks); never read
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
    BaseObject* placePoints[HACKING_AVATAR_PLACE_POINT_CAPACITY]; // objects the script adds (AddHackingAvatarPlacePoint), where
                            //       PlaceHackingAvatarItem puts items back
    s32 itemCount;
    PlacedObject* items[HACKING_AVATAR_ITEM_CAPACITY];
};

typedef char check_FootProbe[sizeof(FootProbe) == 0x100 ? 1 : -1];
typedef char check_VaultReactionGroup[sizeof(VaultReactionGroup) == 0x2C ? 1 : -1];
typedef char check_PathMarker[sizeof(PathMarker) == 0x28 ? 1 : -1];
typedef char check_VehicleWheel[sizeof(VehicleWheel) == 0x60 ? 1 : -1];
typedef char check_Controllable[sizeof(Controllable) == 0x610 ? 1 : -1];
typedef char check_Character[sizeof(Character) == 0x720 ? 1 : -1];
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
typedef char check_Vehicle[sizeof(Vehicle) == 0xBB0 ? 1 : -1];
typedef char check_TurretVan[sizeof(TurretVan) == 0xC10 ? 1 : -1];
typedef char check_Jetpack[sizeof(Jetpack) == 0x710 ? 1 : -1];
typedef char check_MzRubyDodgeCollider[sizeof(MzRubyDodgeCollider) == 0x690 ? 1 : -1];
typedef char check_HackingAvatar[sizeof(HackingAvatar) == 0x760 ? 1 : -1];
typedef char check_ControllableDescriptor[sizeof(ControllableDescriptor) == 0x160 ? 1 : -1];
typedef char check_CharacterDescriptor[sizeof(CharacterDescriptor) == 0x170 ? 1 : -1];
typedef char check_AgentDescriptor[sizeof(AgentDescriptor) == 0x1A0 ? 1 : -1];

#endif
