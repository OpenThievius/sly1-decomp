// SPDX-License-Identifier: CC0-1.0
// Player: Sly, with the clips, blends and records of his moves. His states are in player_state.h.
#ifndef PLAYER_H
#define PLAYER_H

#include "character.h"
#include "blend_item_slot.h"
#include "hit_request.h"
#include "player_state.h"
#include "target_hit.h"
#include "trail_ring.h"

struct AimBlendGrid;       // aim_blend_grid.h
struct AimSpot;            // aim_spot.h
struct Animation;          // animation.h
struct Barrel;             // barrel.h
struct BlendAnimation;     // animation.h
struct CameraZone;         // camera_zone.h
struct ChainLink;          // chain_link.h
struct Climbable;          // path_curve_object.h
struct Decoy;              // decoy.h
struct ExplosiveHat;       // explosive.h
struct HookSpot;           // aim_spot.h
struct KeyLock;            // key_lock.h
struct LeapTargetPoint;    // point_object.h
struct LiquidVolume;       // liquid_volume.h
struct Pickup;             // pickup.h
struct PlayerCommandQueue; // player_command_queue.h
struct Rail;               // path_curve_object.h
struct RingAnchor;         // ring_params.h
struct ShadowCaster;       // shadow_caster.h
struct SneakCurve;         // path_curve_object.h
struct SneakPoint;         // point_object.h
struct SoundLevelEntry;    // sound_level.h
struct SpirePoint;         // point_object.h
struct StateGraph;         // state_graph.h
struct StateWalker;        // state_walker.h
struct StepSequence;       // step_sequence.h
struct TriggeredEffect;    // triggered_effect.h
struct Vault;              // vault.h

// One of the water splash emitters on Sly's body (Player::splashEmitters): a triggered effect, or a
// group of them (CLASS_TRIGGERED_EFFECT_GROUP), and when it last splashed (UpdatePlayerWaterContact).
struct SplashEmitter {
    TriggeredEffect* emitter;
    f32 time;
};

// One place the player has stood (RecordPlayerSafePlace). It begins as a TargetHit does, so that he can be
// tossed back to it (ChooseBestTargetCandidate).
struct SafePlace {
    BaseObject* obj;        // what he swung on, climbed, slid or balanced on or sneaked along; none on the ground
    f32 curveDistance;      // how far along its curve, or round a sneak point
    f32 time;               // the clock when he stood there; unused
    Vec4 point;             // the place on the ground
};

// One clip of the climbing blend (CreatePlayerClimbBlend).
struct ClimbClip {
    f32 weight;
    Animation* anim;
    u8 reserved[4];
    f32 speed;              // the right foot's upward speed as the clip starts: the climb is as fast the other way
};

// One clip of a strafe blend (CreateStrafeBlend): the strafing walk and the two wall sneaks. Each
// direction has a clip for either side he strafes to (STRAFE_CLIP).
enum StrafeDirection { STRAFE_SIDEWAYS, STRAFE_AHEAD, STRAFE_BACK, STRAFE_STILL, STRAFE_DIRECTION_COUNT };
enum StrafeSide {
    STRAFE_SIDE_NONE = -1,      // not chosen yet (Player::strafeSide)
    STRAFE_SIDE_RIGHT = 0,      // the left foot is down first
    STRAFE_SIDE_LEFT = 1,       // the right foot is
    STRAFE_SIDE_COUNT
};
#define STRAFE_CLIP_COUNT (STRAFE_DIRECTION_COUNT * STRAFE_SIDE_COUNT)
#define STRAFE_CLIP(direction, side) ((direction) * STRAFE_SIDE_COUNT + (side)) // a clip's place

struct StrafeClip {
    f32 weight;             // its weight in the blend
    Animation* anim;
    Vec4 velocity;          // the ground's motion under him, as GaitClip's; in a clip that does not move
                            //  him, the planted foot's
};

// The two clips of each cane swing (Player::forehandClips ...), mixed by the height of the target
// (AimPlayerCaneAttackAhead).
enum CaneSwingClip { CANE_SWING_LOW, CANE_SWING_HIGH, CANE_SWING_CLIP_COUNT };

// Player::attackVolumes: the collider each attack reaches with (ApplyPlayerAttackHits).
enum AttackVolume {
    ATTACK_VOLUME_CANE = 0,
    ATTACK_VOLUME_JUMP_ATTACK = 1,
    ATTACK_VOLUME_DIVE = 2,
    ATTACK_VOLUME_DIVE_COLLECTION = 3,
    ATTACK_VOLUME_ELECTRIC_ROLL = 4,
    ATTACK_VOLUME_COUNT
};

// What moves Sly along a climbable or a rail (Player::climbDrive): the stick, or a script that
// has him go one way.
enum ClimbDrive {
    CLIMB_DRIVE_STICK = -1,
    CLIMB_DRIVE_FORWARD = 0,        // a script, the way the curve runs
    CLIMB_DRIVE_BACKWARD = 1,       // a script, the other way
};

// Player::swingClips.
enum SwingClip {
    SWING_CLIP_TOWARD = 0,
    SWING_CLIP_AWAY = 1,
    SWING_CLIP_IDLE = 2,
    PLAYER_SWING_CLIP_COUNT
};

// The way along a climbable or a rail that the stick holds (Player::pathStickSide).
enum PathStickSide {
    PATH_STICK_NONE = -1,
    PATH_STICK_FORWARD = 0,
    PATH_STICK_BACKWARD = 1,
};

// Past ENGAGE the stick picks a way, and keeps it until it falls below RELEASE or points the other way past
// REVERSE.
#define PATH_STICK_ENGAGE 0.35f
#define PATH_STICK_RELEASE 0.25f
#define PATH_STICK_REVERSE 0.7f

// How the stick has been held since the jump (Player::jumpStickPhase, UpdatePlayerInAir).
enum JumpStickPhase {
    JUMP_STICK_WAITING = 0,     // not yet pushed full
    JUMP_STICK_HELD_FULL = 1,   // pushed full
    JUMP_STICK_RELEASED = 2,    // let go after a full push
    JUMP_STICK_NONE = 3,        // a ledge jump with the stick at rest: the first push takes over
};

// Player::sneakPhase: how Sly moves in PLAYER_CONTEXT_MODE_SNEAK (SetPlayerSneakPhase), by which the
// camera looks along the wall (FillPlayerSneakPose).
enum SneakPhase {
    SNEAK_PHASE_NONE = -1,      // not sneaking
    SNEAK_PHASE_CLOSING_IN = 0, // still moving onto the wall
    SNEAK_PHASE_LEFT = 1,       // sidling to his left
    SNEAK_PHASE_RIGHT = 2,      // to his right
    SNEAK_PHASE_STILL = 3,
};

// The clips of a slide along a rail, by the way the rail turns as he slides (Player::railLeanClips).
enum RailLeanClip {
    RAIL_LEAN_TURN_LEFT = 0,
    RAIL_LEAN_CENTER = 1,
    RAIL_LEAN_TURN_RIGHT = 2,
    RAIL_LEAN_CLIP_COUNT = 3
};

// When a walk clip's two footsteps sound, as fractions of the clip, and how loud (PlayFootstepSound).
struct FootstepCues {
    f32 firstStep;
    f32 secondStep;
    f32 firstVolume;
    f32 secondVolume;
};

// Player::hatParts: Sly's cap on his head, burned, in his left hand and in the air; his clips show
// one at a time.
enum PlayerHat { PLAYER_HAT_WORN, PLAYER_HAT_BURNED, PLAYER_HAT_HELD, PLAYER_HAT_TOSSED, PLAYER_HAT_COUNT };

// Player::footstepCues.
enum FootstepGait {
    FOOTSTEP_GAIT_RUN = 0,      // running, and moving in a barrel, on a rail or invisible
    FOOTSTEP_GAIT_STRAFE = 1,   // strafing
    FOOTSTEP_GAIT_CLIMB = 2,    // unused: the climbing clips play their own sounds
    FOOTSTEP_GAIT_SNEAK = 3,
    FOOTSTEP_GAIT_SNEAK_REVERSED = 4,
    FOOTSTEP_GAIT_COUNT
};

#define PLAYER_CLIMB_CLIP_COUNT 2           // climbing slowly and fast
#define PLAYER_ATTACKED_OBJECT_CAPACITY 32
#define PLAYER_SPLASH_EMITTER_COUNT 8
#define PLAYER_SAFE_PLACE_CAPACITY 32

// How far below Sly's position his feet are.
#define PLAYER_FOOT_DEPTH 75.0f

struct Player : Character {
    GaitClip runClips[GAIT_CLIP_COUNT]; // the tiptoe walk and the run
    BlendAnimation* runBlend;
    StrafeClip strafeClips[STRAFE_CLIP_COUNT]; // PLAYER_STATE_STRAFE's
    BlendAnimation* strafeBlend;
    s32 strafeSide;         // the StrafeSide whose clips take the weights (UpdateStrafeBlendWeights)
    StrafeClip sneakClips[STRAFE_CLIP_COUNT]; // PLAYER_CONTEXT_MODE_SNEAK's
    BlendAnimation* sneakBlend;
    Animation* sneakIdleAnim; // standing or turning into place
    Animation* sneakEndLeftAnim; // at an open end of the wall on his left, the stick pushing on
    Animation* sneakEndRightAnim; // the same on his right
    StrafeClip sneakReversedClips[STRAFE_CLIP_COUNT]; // PLAYER_CONTEXT_MODE_SNEAK_REVERSED's
    BlendAnimation* sneakReversedBlend;
    Animation* sneakReversedIdleAnim; // also standing invisible
    Animation* sneakReversedEndLeftAnim;
    Animation* sneakReversedEndRightAnim;
    GaitClip barrelClips[GAIT_CLIP_COUNT]; // PLAYER_CONTEXT_MODE_BARREL's
    BlendAnimation* barrelBlend;
    Animation* barrelIdleAnim;
    Animation* barrelEnterAnim; // unused: the leap into a barrel plays a jump clip
    Animation* barrelExitAnim;
    GaitClip railClips[GAIT_CLIP_COUNT]; // PLAYER_CONTEXT_MODE_RAIL's
    BlendAnimation* railBlend;
    Animation* reachIdleAnim; // PLAYER_CONTEXT_MODE_REACH's
    Animation* caneClimbGrabAnim; // PLAYER_CANE_MODE_CLIMB_GRAB's
    Animation* caneClimbReleaseAnim; // PLAYER_CANE_MODE_CLIMB_RELEASE's
    Animation* jumpAnimDefault; // a standing jump, and the fallback for the others
    Animation* jumpAnimRunning;
    Animation* jumpAnimFromHold; // off a hook, a climbable or a ledge
    u8 reserved1[4];
    Animation* leapAnim;    // the leaps to a leap target point, a spire and a rail
    Animation* doubleJumpAnim;
    Animation* ledgeGrabAnim;
    ClimbClip climbClips[PLAYER_CLIMB_CLIP_COUNT];
    BlendAnimation* climbBlend;
    Animation* climbGrabAnim; // without one he grabs with half of climbTurnAnim
    Animation* climbIdleAnim; // where he holds on and stands in it says where a climbable meets him
    Animation* climbTurnAnim;
    BlendItemSlot railLeanClips[RAIL_LEAN_CLIP_COUNT]; // by RailLeanClip: his slide along a rail
    BlendAnimation* railLeanBlend;
    f32 railLean;           // how hard the rail turns him, eased: from 1 to the left to -1 to the right
    f32 railLeanRate;
    Animation* subStateAnims[PLAYER_SUBSTATE_COUNT]; // by PlayerSubState: the hurt states' and the key scene's
                            //  clips
    StateGraph* stateGraph; // standing still and what goes with it (PLAYER_KEY_STAND ...)
    s32 edgeEntered;        // he already teeters at an edge; cleared on PLAYER_STATE_STAND
    FootProbe leftFootProbe;
    FootProbe rightFootProbe;
    // The collision shapes his body's mesh moves toward (SelectPlayerStateShape).
    Collider* stateShapes[PLAYER_STATE_COUNT];           // by PlayerState
    Collider* contextModeShapes[PLAYER_CONTEXT_MODE_COUNT]; // by PlayerContextMode
    u8 reservedShapes[36];
    Collider* subStateShapes[PLAYER_SUBSTATE_COUNT];     // by PlayerSubState: the hurt states', and that of taking his
                            //  place at a sneak target or the vault
    BaseObject* headBone;   // the mine is dropped from here when he wears no hat
    BaseObject* hatParts[PLAYER_HAT_COUNT]; // by PlayerHat
    ExplosiveHat* mine;     // the Mine power-up's explosive hat
    BodyContact* hittingPartContacts; // this frame's contacts with hitting parts (ExtractContactsByPartMode)
    TrailRing trail;        // the cane's swoosh
    s32 trailEnabled;       // the swoosh is drawn
    AimBlendGrid* aimGrid;  // the aim grid PoseAimGridAtSpot and PoseAimGridAtClimbable blend
    f32 squarePressTime;    // when Square was last pressed; -1 once an attack starts
    s32 caneReachPointCount; // 0 while the cane does not reach out
    Vec4 caneReachPoints[3]; // his own position, and his cane's tip before and after the move, which his bounds take in
                            //  (MovePlayer)
    AimSpot* aimTarget;     // the aim spot aimed at (a hook too)
    HookSpot* swingHook;    // the hook he reaches for or swings on
    Climbable* climbable;   // the climbable he reaches for or climbs
    f32 climbGrabPos;       // how far along it he is to take hold
    HookSpot* releasedHook; // the hook he last let go, no target again until his cane is clear of it
                            //  (ForgetReleasedGrabTargets)
    Climbable* releasedClimbable; // the same for a climbable, though nothing stops him from taking it again
    f32 releasedClimbablePos; // the point of it nearest his cane
    s32 climbReversed;      // he faces against its direction
    s32 state;              // a PlayerState
    f32 stateStartTime;
    s32 subState;           // a PlayerSubState
    f32 subStateStartTime;
    AnimationPlayer* stateAnimPlayer; // plays the state's clip
    StateWalker* stateWalker; // walks stateGraph instead, in the states that use it
    f32 stuckCheckTime;     // the clock when IsPlayerStuckInAir last looked; it looks once a second
    s32 caneMode;           // a PlayerCaneMode
    f32 caneModeStartTime;  // guards ignore the first 0.25 s of an attack (DeliverAgentAttackHits)
    AnimationPlayer* caneAnimPlayer; // plays the cane mode's clip
    s32 nextAttackAllowed;  // set by ANIMATION_MARKER_NEXT_ATTACK: Square may start the combo's next attack
    s32 jumpKind;           // a PlayerJumpKind
    s32 landHard;           // 1 makes the landing hard, 0 soft, -1 decides by the time in the air; a command
                            //  queue sets it
    s32 pendingFlags;       // PlayerPendingFlag bits: the changes below that wait for the next frame
    s32 pendingState;
    s32 pendingSubState;
    s32 pendingCaneMode;
    s32 pendingJumpKind;
    s32 airMomentumReleased; // the stick alone steers him in the air; until then he keeps the speed he
                            //  jumped with
    f32 airSteerSpeed;      // how fast the stick can move him in the air
    s32 jumpStickPhase;     // a JumpStickPhase
    f32 jumpStartTime;
    f32 stickFullTime;      // when the stick was first pushed full in the jump
    f32 stickReleaseTime;   // when it was let go; unused
    u8 reserved2[4];
    f32 jumpPressTime;      // when Cross was pressed without a jump; the press still jumps within 0.1 s
    Vec4 airSteerVelocity;  // the velocity along the ground he steers for in the air
    f32 swingPushTime;      // when the stick last pushed his swing
    s32 swingSpentPush;     // the push he has held too long to go on with, until the stick is let go or pushes the other
                            //  way; -1 for none
    s32 swingReversed;      // he faces against the hook's direction
    ColliderAttachment* hookAttachment; // ties him to what the hook hangs from, when springs hold that and his
                            //  weight pulls on it
    ImpulseRow swingResponses[2]; // the pull of the hook on him, and his on what it hangs from
    Vec4 swingArmOffset;    // how far his hand was from the hook as he caught it, eased to zero
    Mat3 swingArmRotation;  // the same for the hand's rotation
    Mat3 swingCaneRotation; // and for the cane's
    BlendItemSlot swingClips[PLAYER_SWING_CLIP_COUNT]; // by SwingClip
    BlendAnimation* swingBlend;
    f32 swingTowardWeight;  // how far he pushes toward rather than away, 0 to 1
    f32 swingPushWeight;    // how far he pushes at all, 0 to 1
    BaseObject* bodyMeshes[3]; // his body, one that no level has, and his burned body, which the burn's clip
                            //  shows in its place
    s32 contextMode;        // a PlayerContextMode
    SneakCurve* sneakCurve; // what he sneaks along: a curve,
    f32 sneakCurvePos;      // how far along it he is
    SneakPoint* sneakPoint; // or round a point
    f32 sneakPointPlace;    // where on it
    Barrel* barrel;         // the barrel he hides in
    LeapTargetPoint* leapTarget; // the target of PLAYER_SUBSTATE_LEAP_TO_TARGET
    SpirePoint* spire;      // the spire he leaps to or stands on
    Rail* rail;             // the rail he leaps to or stands on
    f32 railTime;           // where on it, as the curve's time
    f32 railDistance;       // and as a length
    s32 railReversed;       // he faces against its direction
    Vault* vault;           // the vault he cracks
    PlacedObject* cane;     // in his right hand
    PlacedObject* caneTip;  // what reaches a hook and picks an attack's side
    PlacedObject* climbCane; // the cane upright on his back while he climbs
    s32 hurtExitMark;       // unused, set to -1 on leaving PLAYER_STATE_HURT
    Vec4 climbHandPoint;    // where his hands hold a climbable, in his frame
    Vec4 climbFootPoint;    // and his feet
    Vec4 climbPoseOffset;   // how far he was from the climbable as he grabbed it, eased to zero
    f32 climbPos;           // how far along the climbable he is
    f32 climbSpeed;         // how fast he climbs along it
    f32 climbSpeedEased;    // eased, as a share of the fast clip's: he turns round once it is far enough against the way
                            //  he faces
    s32 pathStickSide;      // a PathStickSide
    f32 caneReachRadius;    // how far from the lines through caneReachPoints the cane catches things
    f32 caneModeEndTime;    // when the cane's reach or strike ends (a pulled pickup arrives by then)
    TriggeredEffect* unusedEffect; // the triggered effects under him (FindOrGroupTriggeredEffects); unused
    f32 spinTargetRate;     // the cane's spin, in radians a second: the rate asked for, 0 to stop
    f32 spinRate;           // the rate now
    f32 spinAngle;
    LiquidVolume* liquidVolume; // the liquid volume he is in, or none
    ShadowCaster* shadowCaster; // renders him to a texture with his projector
    FootstepCues footstepCues[FOOTSTEP_GAIT_COUNT]; // by FootstepGait
    ChainLink* tailChain;   // his ringed tail
    ChainLink* maskTailChain; // the loose end of his mask
    s32 canDoubleJump;      // set by a jump, cleared by the double jump and the air moves
    f32 airEntryMark;       // unused, set to F32_MAX on entering PLAYER_STATE_AIR
    Collider* ledgeCollider; // the collider whose ledge he holds
    Vec4 ledgeLocalPoint;   // the point he holds, in its frame
    Vec4 ledgeFacing;       // the way the ledge faces: a horizontal unit vector out to him (ComputeLedgeFacing)
    Vec4 ledgeSlack;        // his distance from the hang point on grabbing, eased to zero
    Vec4 ledgeHandOffset;   // from him to his hands as he hangs
    s32 ledgeKind;          // the BodyContact kind of the ledge contact, which says what ledgeFeature holds
    MeshFeature ledgeFeature; // the ledge's vertex, edge or face
    PlacedObject* bodyRoot; // the bone above his spine, hips and tail
    PoseSource* bodySumPoseSource; // sums bodyPoseSource and its clip's pose, which bodyOffset then moves
    StoredPoseSource* bodyOffset; // sways bodyRoot with what he rides (PosePlayerBody)
    StoredPoseSource* leftHandOffset; // the hands sway too while the cane is at rest
    StoredPoseSource* rightHandOffset;
    StoredPoseSource* leftFootOffset; // sets the foot on the ground under it (ProbePlayerFootGround)
    StoredPoseSource* rightFootOffset;
    StoredPoseSource* landingPoseSource; // carries him through a leap to its target
    StoredPoseSource* bodyPoseSource; // bodyRoot's pose for a cane attack on a rail
    StoredPoseSource* hookHandPose; // holds his right hand on the hook
    StoredPoseSource* hookCanePose; // holds the cane on the hook
    Vec4 poseOffset;        // from where the camera's focus belongs to where it was, after a clip that held it and as a climb
                            //  begins or ends; eased to zero
    BlendItemSlot forehandClips[CANE_SWING_CLIP_COUNT];
    BlendAnimation* forehandBlend;
    BlendItemSlot backhandClips[CANE_SWING_CLIP_COUNT];
    BlendAnimation* backhandBlend;
    BlendItemSlot standingForehandClips[CANE_SWING_CLIP_COUNT];
    BlendAnimation* standingForehandBlend;
    BlendItemSlot standingBackhandClips[CANE_SWING_CLIP_COUNT];
    BlendAnimation* standingBackhandBlend;
    Animation* forehandRecoilAnim;
    Animation* backhandRecoilAnim;
    Animation* diveAnim;
    Animation* unusedDiveAnim; // PLAYER_SUBSTATE_UNUSED_DIVE's
    Animation* jumpAttackAnim;
    Animation* unusedAttackAnim; // unused
    Animation* diveCollectionAnim; // its markers time the air move (DIVE_MARKER_REST, DIVE_MARKER_LIFT)
    Animation* binocucomRaiseAnim; // without one the raise takes 0.5 s
    Animation* binocucomLowerAnim; // without one the lowering takes 0.25 s
    Animation* rollAnim;
    Collider* attackVolumes[ATTACK_VOLUME_COUNT]; // by AttackVolume: what each attack reaches
    s32 attackedObjectCount;
    PlacedObject* attackedObjects[PLAYER_ATTACKED_OBJECT_CAPACITY]; // what this attack has already hit, not hit
                            //  again
    BodyContact* attackVolumeContacts; // this frame's contacts of the attack volume (ApplyPlayerAttackHits)
    CameraZone* forcedCameraZone; // the zone he forces on while sneaking or collecting a key
    CameraZone* ownCameraZone; // one of his own, for a sneak whose target names no zone (ResetPlayerCameraZone)
    CameraZone* keyCollectedCameraZone; // the zone of the key scene
    f32 lastBusyTime;       // the last time he was not standing idle (CapturePlayerPose)
    s32 sneakPhase;         // a SneakPhase
    f32 sneakPhaseTime;     // unused, when the phase was set
    s32 cameraSpringMode;   // a CameraSpringMode
    Vec4 cameraLookPoint;   // what the camera looks at in CAMERA_SPRING_LOOK_POINT (FillPlayerSneakPose)
    f32 sneakPeakWeight;    // the most that sneakClips' clip of this SneakPhase's side has weighed in it
    SoundLevelEntry* soundLevelEntry; // the lowered sound level of a sneak, a barrel, the vault or invisibility
    s32 ringAnchorCount;
    RingAnchor* ringAnchors; // the parts the shock and burn rings go around (ResolvePlayerRingAnchors)
    void (*hurtCallback)(Player* self); // what follows the hurt sub-state, called once (RunPlayerHurtCallback)
    HitRequest lastHit;     // the last hit taken; its callback is called once
    s32 pulseActive;        // a Lucky Charm took a hit: he is immune to all but water and pits, which cost
                            //  nothing, and his outline pulses red
    f32 pulseStartTime;     // when it took the hit
    f32 pulseFadeStart;     // when PLAYER_STATE_HURT ended, TIME_NEVER until then
    f32 pulseFadeDuration;  // how long the protection lasts after that; Mz. Ruby's fight sets its own
    KeyLock* keyLock;       // the lock of the key scene being played
    SplashEmitter splashEmitters[PLAYER_SPLASH_EMITTER_COUNT];

    s32 climbDrive;         // a ClimbDrive (SetPlayerClimbDrive)
    TriggeredEffect* landingEffect; // the dust of a landing on the ground
    TriggeredEffect* perchLandingEffect; // of a landing on a rail or a spire
    f32 outerFadeScale;     // the scales of his two fades, under 1 while invisible (DrawPlayerTree)
    f32 innerFadeScale;
    BaseObject* invisibilityObject; // the effect of the Invisibility move, in the world while it
                            //  lasts
    s32 hitCounted;         // the hit costs a charm or a life
    f32 recoverPressTime;   // when Cross was last pressed while hurt with a Lucky Charm (ControlPlayer)
    s32 pressArmed;         // the hurt clip is where such a press ends it early (ANIMATION_MARKER_PRESS_ARM)
    MeshMotion* savedMeshMotion; // the collider's mesh motion, put aside while he rolls
    PlayerCommandQueue* commandQueue; // drives him in place of the pad, when set
    s32 slowMotionOn;       // the Slow power-up holds the game at g_slowTimeScale
    f32 speedUpAmount;      // the Fast power-up's speed-up: 1 while Triangle is held, eased back to 0
    Animation* decoyAnim;   // its events set the decoy out
    Decoy* decoy;           // the Decoy power-up's cutout
    Animation* stunAnim;    // its events start the Stun's screen flash
    f32 stunTime;           // when the stun was last turned on or off (SetStunActive)
    s32 stunActive;         // guards keep their state and facing
    Animation* mineDropAnim;
    Animation* mineDetonateAnim;
    s32 safePlaceCount;
    SafePlace safePlaces[PLAYER_SAFE_PLACE_CAPACITY]; // the places he has stood (RecordPlayerSafePlace)
    TargetHit tossTarget;   // where he is tossed to in PLAYER_SUBSTATE_TOSSED_TO_SAFETY (TossPlayerAtTarget)
    u8 reserved3[32];
    Vec4 savedVelocity;     // his motion before a shock or a burn held him still
    Vec4 savedSpin;
    StepSequence* pendingConversation; // to show once the Binocucom is up
    s32 binocucomBlocked;   // a script property: the Binocucom cannot be raised; L1 replays only a framed
                            //  caption
    s32 probeContactsDisabled; // a script property: he makes no probe contacts
    BaseObject* penalizedTarget; // what he last left for the air, a poorer target until he lands
                            //  (BiasLeapTargetCost)
    // What he is to do once he stands on the ground with the controls (RunPlayerPendingInteractions).
    KeyLock* pendingKeyLock; // a lock to try
    Pickup* pendingTreasureKey; // a treasure key to collect
    Pickup* pendingPickup;  // another pickup to collect
};

typedef char check_Player[sizeof(Player) == 0x2BF0 ? 1 : -1];

#endif
