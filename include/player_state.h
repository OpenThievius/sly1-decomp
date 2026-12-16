// SPDX-License-Identifier: CC0-1.0
// The player's states (Player::state) and sub-states (Player::subState), which SetPlayerState
// changes (player.cpp). Written for this project from what the game's code does. Sub-state numbers
// are shared by all the states, each belonging to one (Player::subStateAnims is indexed by them);
// the ones whose role is not shown keep their numbers.
#ifndef PLAYER_STATE_H
#define PLAYER_STATE_H

enum PlayerState {
    PLAYER_STATE_NONE = -1,         // set up, before the first SetPlayerState (InitPlayer)
    PLAYER_STATE_STAND = 0,
    PLAYER_STATE_RUN = 1,
    PLAYER_STATE_AIR = 2,           // jumping, falling, the air moves and the leaps
    PLAYER_STATE_SWING = 3,         // on a hook (ControlPlayerOnHook)
    PLAYER_STATE_HURT = 4,          // hit by a guard or a hazard, tossed back to safety, or dying
    PLAYER_STATE_WALK_EIGHT_WAY = 5, // moving with an eight-way blend in place of the six-way one
    PLAYER_STATE_CONTEXT = 6,       // a Circle move on a target: sneaking, a barrel, invisibility, a rail, a spire, a vault (Player::contextMode)
    PLAYER_STATE_CLIMB = 7,         // along a path (GrabClimbable) [inference: climbing a pipe or a rope]
    PLAYER_STATE_LEDGE_HANG = 8,
    PLAYER_STATE_KEY_SCENE = 9,     // a treasure key collected, or keys unlocking a door
    PLAYER_STATE_DIVE = 10,         // the Dive power-up on the ground
    PLAYER_STATE_SCRIPTED = 11,     // held by a script (SetPlayerScripted); hits are refused
    PLAYER_STATE_BINOCUCOM = 12,    // L1 or R1, and Bentley's messages
    PLAYER_STATE_ROLL = 13,         // the Roll power-up
    PLAYER_STATE_DECOY = 14,        // the Decoy power-up
    PLAYER_STATE_STUN = 15,         // the Stun power-up
    PLAYER_STATE_MINE = 16,         // the Mine power-up
};

enum PlayerSubState {
    PLAYER_SUBSTATE_NONE = -1,
    // PLAYER_STATE_AIR
    PLAYER_SUBSTATE_JUMP = 0,               // Cross: the jump's velocity and sound
    PLAYER_SUBSTATE_JUMP_RISE = 1,          // still rising after the jump's start
    PLAYER_SUBSTATE_FALL = 2,
    PLAYER_SUBSTATE_DOUBLE_JUMP = 3,        // Cross in the air, once per jump (Player::canDoubleJump)
    PLAYER_SUBSTATE_LEAP_INTO_BARREL = 4,   // ends in PLAYER_STATE_CONTEXT with a barrel [inference: the barrel]
    PLAYER_SUBSTATE_BARREL_EXIT = 5,
    PLAYER_SUBSTATE_LAUNCHED = 6,           // thrown on a ballistic path (LaunchPlayerOnArc, RecoverPlayerFromHit)
    PLAYER_SUBSTATE_JUMP_ATTACK = 7,        // Square in the air
    PLAYER_SUBSTATE_DIVE_COLLECTION = 8,    // the Dive power-up in the air, with Dive Collection
    PLAYER_SUBSTATE_LEAP_TO_TARGET = 9,     // the leap to Player::leapTarget
    PLAYER_SUBSTATE_LEAP_TO_SPIRE = 10,     // the automatic leaps, each ending on its target
    PLAYER_SUBSTATE_LEAP_TO_RAIL = 11,
    PLAYER_SUBSTATE_LEAP_TO_CURVE = 12,
    PLAYER_SUBSTATE_LEAP_TO_POINT = 13,
    PLAYER_SUBSTATE_LEAP_TO_HOOK = 14,
    PLAYER_SUBSTATE_LEAP_TO_CLIMB = 15,
    // PLAYER_STATE_CONTEXT
    PLAYER_SUBSTATE_CONTEXT_IDLE = 16,
    PLAYER_SUBSTATE_CONTEXT_SNEAK = 17,     // moving along a curve or around a point
    PLAYER_SUBSTATE_CONTEXT_END_LEFT = 18,  // still, the stick pushing at an open end of a target curve on the player's left, or (19) on his
    PLAYER_SUBSTATE_CONTEXT_END_RIGHT = 19, // right (ControlPlayerInContext: the stick's sideways axis is heading + 90 degrees, his left as camera.h's +y, in SNEAK and heading - 90 in SNEAK_REVERSED); SetPlayerState gives each a sneak clip (Player::sneakEndLeftAnim, sneakEndRightAnim and the reversed pair)
    PLAYER_SUBSTATE_CONTEXT_MOVE = 20,      // moving in a barrel, invisible or on a rail
    PLAYER_SUBSTATE_CONTEXT_ENTER = 21,     // turning into place
    // PLAYER_STATE_CLIMB
    PLAYER_SUBSTATE_CLIMB_GRAB = 23,
    PLAYER_SUBSTATE_CLIMB_IDLE = 24,
    PLAYER_SUBSTATE_CLIMB_FORWARD = 25,
    PLAYER_SUBSTATE_CLIMB_BACKWARD = 26,
    PLAYER_SUBSTATE_CLIMB_TURN = 27,
    // PLAYER_STATE_KEY_SCENE
    PLAYER_SUBSTATE_KEY_COLLECTED = 28,
    PLAYER_SUBSTATE_KEY_EFFECT = 29,        // StartPlayerEffect's mode 1, played like KEY_COLLECTED
    PLAYER_SUBSTATE_KEY_UNLOCK = 30,
    // PLAYER_STATE_DIVE
    PLAYER_SUBSTATE_DIVE = 31,
    PLAYER_SUBSTATE_UNUSED_DIVE = 32,       // nothing sets it; its clip is Player::unusedDiveAnim [inference: unused]
    // PLAYER_STATE_BINOCUCOM
    PLAYER_SUBSTATE_BINOCUCOM_RAISE = 33,
    PLAYER_SUBSTATE_BINOCUCOM_LOOK = 34,
    PLAYER_SUBSTATE_BINOCUCOM_LOWER = 35,
    // PLAYER_STATE_HURT: the ones that end in LoseLife are the deaths
    PLAYER_SUBSTATE_HURT_RECOVER = 36,      // a Lucky Charm took the hit
    PLAYER_SUBSTATE_HURT_SHOCKED = 37,      // HIT_KIND_SHOCK; motion held, a ring of the Electric Roll's texture drawn
    PLAYER_SUBSTATE_HURT_BURNED = 38,       // HIT_KIND_BURN; motion held, a ring of the texture drawn on Muggshot's burns
    PLAYER_SUBSTATE_WATER_SURVIVE = 39,     // fell in water with Water Safety, a charm or the charm's protection pulse
    PLAYER_SUBSTATE_SINK_SURVIVE = 40,      // HIT_KIND_SINK with a charm
    PLAYER_SUBSTATE_PIT_SURVIVE = 41,       // fell into a pit with Defy Gravity, a charm or the charm's protection pulse
    PLAYER_SUBSTATE_KNOCKED_DOWN = 42,      // HIT_KIND_KNOCKDOWN on the ground after the knockback
    PLAYER_SUBSTATE_KNOCKED_BACK = 43,      // the plain hit
    PLAYER_SUBSTATE_TOSSED_TO_SAFETY = 44,  // thrown back to a safe point (TossPlayerAtTarget): out of water or a pit, or stuck in the air
    PLAYER_SUBSTATE_DEATH_KNOCKED = 45,     // a knockback, knockdown, shock or burn with no charm left, while moving backward faster than 250
    PLAYER_SUBSTATE_DEATH_COLLAPSE = 46,    // DEATH_KNOCKED asked for otherwise: he drops where he stands (SetPlayerState)
    PLAYER_SUBSTATE_DEATH_DROWN = 47,       // HIT_KIND_WATER with no page or charm to save him: the tail floats, he faces the camera
    PLAYER_SUBSTATE_DEATH_PIT = 48,         // HIT_KIND_PIT with no page or charm to save him: he faces the camera, held up but for the fall
    PLAYER_SUBSTATE_DEATH_SINK = 49,        // HIT_KIND_SINK without a charm
    // PLAYER_STATE_SWING
    PLAYER_SUBSTATE_SWING_PUSH_TOWARD = 50,
    PLAYER_SUBSTATE_SWING = 51,
    PLAYER_SUBSTATE_SWING_PUSH_AWAY = 52,
    PLAYER_SUBSTATE_SWING_HANG_STILL = 53,
    // PLAYER_STATE_ROLL
    PLAYER_SUBSTATE_ROLL_AIRBORNE = 54,
    PLAYER_SUBSTATE_ROLL = 55,
    PLAYER_SUBSTATE_ROLL_END = 56,
    // PLAYER_STATE_MINE
    PLAYER_SUBSTATE_MINE_DROP = 57,
    PLAYER_SUBSTATE_MINE_DETONATE = 58,
};

// Player::jumpKind: where the jump started, which picks its clip and air steering (SetPlayerState)
// and its upward speed (ComputePlayerJumpVelocity).
enum PlayerJumpKind {
    PLAYER_JUMP_KIND_NONE = -1,
    PLAYER_JUMP_KIND_STANDING = 0,
    PLAYER_JUMP_KIND_FROM_HOLD = 1,     // off a hook or a climbing path
    PLAYER_JUMP_KIND_RUNNING = 2,
    PLAYER_JUMP_KIND_HIGH = 3,          // nothing sets it [inference: unused]; jumps like FROM_HOLD, at the highest fixed speed
    PLAYER_JUMP_KIND_FROM_LEDGE = 4,
};

// Player::contextMode: the kind of Circle move PLAYER_STATE_CONTEXT is doing, chosen by
// ChooseNearbyPlayerTarget or by the leap that ends on its target. A target curve or point gives
// its own mode (0 or 1, from the level's data).
enum PlayerContextMode {
    PLAYER_CONTEXT_MODE_NONE = -1,
    PLAYER_CONTEXT_MODE_SNEAK = 0,          // ledge sneak along a target curve or point, back to it (heading +90 degrees)
    PLAYER_CONTEXT_MODE_SNEAK_REVERSED = 1, // the same, turned the other way (-90 degrees); a part is always taken so
    PLAYER_CONTEXT_MODE_BARREL = 2,         // inside a barrel the leap PLAYER_SUBSTATE_LEAP_INTO_BARREL reached: a hit only ends it, the dart rugs ignore it
    PLAYER_CONTEXT_MODE_INVISIBLE = 3,      // nothing near, with the Invisibility page (or Invisible Move)
    PLAYER_CONTEXT_MODE_RAIL = 4,           // on a rail, wire or vine (Player::rail; slides where the track is a rail)
    PLAYER_CONTEXT_MODE_SPIRE = 5,          // on a spire point (PLAYER_SUBSTATE_LEAP_TO_SPIRE)
    PLAYER_CONTEXT_MODE_REACH = 6,          // aiming at a grab object (class 0x76) or a climbable (class 0x70) [inference: reaching for a hook or a pipe]
    PLAYER_CONTEXT_MODE_VAULT = 7,          // at the level's vault once every clue bottle is found
};

// Entries of the player's state graph (Player::stateGraph) the code moves its walker to.
enum PlayerWalkerEntry {
    PLAYER_WALKER_ENTRY_STAND = 0x146,              // standing still; a standing attack or recoil returns here
    PLAYER_WALKER_ENTRY_EDGE = 0x148,               // standing where the foot probes find no ground [inference: teetering at an edge]
    PLAYER_WALKER_ENTRY_LAND = 0x149,               // landing from the air
    PLAYER_WALKER_ENTRY_LAND_HARD = 0x14A,          // landing after a long fall
    PLAYER_WALKER_ENTRY_SWING_HANG_STILL = 0x14B,   // PLAYER_SUBSTATE_SWING_HANG_STILL
    PLAYER_WALKER_ENTRY_SPIRE_ENTER = 0x14C,        // turning onto a spire
    PLAYER_WALKER_ENTRY_RAIL_ENTER = 0x14D,         // turning onto a rail without its lean blend
    PLAYER_WALKER_ENTRY_STANDING_ATTACK = 0x14F,    // PLAYER_CANE_MODE_ATTACK_A/B_STANDING, when the graph has it
};

// What the player's cane is doing (Player::caneMode), changed by SetPlayerCaneMode. An attack's
// side, A or B, is where the midpoint of the cane's tip and arm B is in the player's frame (y below
// 0 or not) [inference: which way the swing goes]; the moving attacks are layered over running or
// a rail, the standing ones take the whole body.
enum PlayerCaneMode {
    PLAYER_CANE_MODE_NONE = -1,
    PLAYER_CANE_MODE_REACH = 0,             // reaching for a hook or a climbable (PLAYER_CONTEXT_MODE_REACH, the leaps to them)
    PLAYER_CANE_MODE_HOOK = 1,              // hanging on a hook (PLAYER_STATE_SWING)
    PLAYER_CANE_MODE_CLIMB = 2,             // holding a climbable
    PLAYER_CANE_MODE_ATTACK = 3,            // Square: never stored, SetPlayerCaneMode resolves it to one of the four attacks
    PLAYER_CANE_MODE_ATTACK_A = 4,          // moving
    PLAYER_CANE_MODE_ATTACK_B = 5,
    PLAYER_CANE_MODE_ATTACK_A_STANDING = 6,
    PLAYER_CANE_MODE_ATTACK_B_STANDING = 7,
    PLAYER_CANE_MODE_RECOIL_A = 8,          // the cane bounced off what it hit, after side A or a jump attack
    PLAYER_CANE_MODE_RECOIL_B = 9,
    PLAYER_CANE_MODE_CLIMB_GRAB = 10,       // grabbing a climbable; CLIMB follows
    PLAYER_CANE_MODE_CLIMB_RELEASE = 11,    // letting go of a climbable into the air
};

// The deferred changes queued in Player::pendingFlags (0x2254), carried out by
// ApplyPendingPlayerStateRequest at the next step.
enum PlayerPendingFlag {
    PLAYER_PENDING_STATE = 0x1,       // pendingState and pendingSubState
    PLAYER_PENDING_CANE_MODE = 0x2,   // pendingCaneMode
    PLAYER_PENDING_JUMP_KIND = 0x8,   // pendingJumpKind
    PLAYER_PENDING_CALLBACK = 0x10,   // RunPlayerCallback
};

// The flags of AddPlayerObjectContacts: an axis held always, or only while the player is on the
// near side of it (a floor along that axis). The axes are the frame of the contact's direction.
enum PlayerContactAxes {
    PLAYER_CONTACT_HOLD_X = 0x01,
    PLAYER_CONTACT_HOLD_Y = 0x02,
    PLAYER_CONTACT_HOLD_Z = 0x04,
    PLAYER_CONTACT_HOLD_ALL = PLAYER_CONTACT_HOLD_X | PLAYER_CONTACT_HOLD_Y | PLAYER_CONTACT_HOLD_Z,
    PLAYER_CONTACT_FLOOR_X = 0x08,   // a one-sided contact once at or below the origin
    PLAYER_CONTACT_FLOOR_Y = 0x10,
    PLAYER_CONTACT_FLOOR_Z = 0x20,
    // On a spire: held in place across the ground, standing on top.
    PLAYER_CONTACT_SPIRE = PLAYER_CONTACT_HOLD_X | PLAYER_CONTACT_HOLD_Y | PLAYER_CONTACT_FLOOR_Z,
    // On a rail: held across the rail, free along it, standing on top.
    PLAYER_CONTACT_RAIL = PLAYER_CONTACT_HOLD_Y | PLAYER_CONTACT_FLOOR_Z,
    // At a rail's end: also stopped from walking off the end.
    PLAYER_CONTACT_RAIL_END = PLAYER_CONTACT_RAIL | PLAYER_CONTACT_FLOOR_X,
};

#endif
