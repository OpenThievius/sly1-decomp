// SPDX-License-Identifier: CC0-1.0
// What Sly is doing (struct Player): his state and sub-state (SetPlayerState), how a jump started,
// which Circle move he makes and what his cane does.
#ifndef PLAYER_STATE_H
#define PLAYER_STATE_H

#include "level_data_ids.h"

enum PlayerState {
    PLAYER_STATE_NONE = -1,     // before StartPlayer
    PLAYER_STATE_STAND = 0,
    PLAYER_STATE_RUN = 1,
    PLAYER_STATE_AIR = 2,       // jumping, falling, attacking in the air or leaping to a target
    PLAYER_STATE_SWING = 3,     // on a hook
    PLAYER_STATE_HURT = 4,      // hit, tossed back to safety or dying
    PLAYER_STATE_STRAFE = 5,    // moving by the strafe blend, where he has no run blend
    PLAYER_STATE_CONTEXT = 6,   // a Circle move (PlayerContextMode)
    PLAYER_STATE_CLIMB = 7,     // on a climbable: a pipe, a pole or a rope
    PLAYER_STATE_LEDGE_HANG = 8,
    PLAYER_STATE_KEY_SCENE = 9, // a treasure key collected, or keys opening a lock
    PLAYER_STATE_DIVE = 10,     // the Dive on the ground
    PLAYER_STATE_SCRIPTED = 11, // moved by a script (SetPlayerScripted)
    PLAYER_STATE_BINOCUCOM = 12,
    PLAYER_STATE_ROLL = 13,
    PLAYER_STATE_DECOY = 14,
    PLAYER_STATE_STUN = 15,
    PLAYER_STATE_MINE = 16,
    PLAYER_STATE_COUNT
};

// Each sub-state belongs to one state.
enum PlayerSubState {
    PLAYER_SUBSTATE_NONE = -1,
    // PLAYER_STATE_AIR
    PLAYER_SUBSTATE_JUMP = 0,
    PLAYER_SUBSTATE_JUMP_RISE = 1,          // still rising from the jump
    PLAYER_SUBSTATE_FALL = 2,
    PLAYER_SUBSTATE_DOUBLE_JUMP = 3,
    PLAYER_SUBSTATE_LEAP_INTO_BARREL = 4,
    PLAYER_SUBSTATE_BARREL_EXIT = 5,
    PLAYER_SUBSTATE_LAUNCHED = 6,           // thrown into the air (LaunchPlayerOnArc, RecoverPlayerFromHit)
    PLAYER_SUBSTATE_JUMP_ATTACK = 7,
    PLAYER_SUBSTATE_DIVE_COLLECTION = 8,    // the Dive in the air
    PLAYER_SUBSTATE_LEAP_TO_TARGET = 9,     // to Player::leapTarget
    PLAYER_SUBSTATE_LEAP_TO_SPIRE = 10,
    PLAYER_SUBSTATE_LEAP_TO_RAIL = 11,
    PLAYER_SUBSTATE_LEAP_TO_CURVE = 12,
    PLAYER_SUBSTATE_LEAP_TO_POINT = 13,
    PLAYER_SUBSTATE_LEAP_TO_HOOK = 14,
    PLAYER_SUBSTATE_LEAP_TO_CLIMB = 15,
    // PLAYER_STATE_CONTEXT
    PLAYER_SUBSTATE_CONTEXT_IDLE = 16,
    PLAYER_SUBSTATE_CONTEXT_SNEAK = 17,     // moving along a target curve or round a target point
    PLAYER_SUBSTATE_CONTEXT_END_LEFT = 18,  // held at the end of a target curve on his left
    PLAYER_SUBSTATE_CONTEXT_END_RIGHT = 19, // and on his right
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
    PLAYER_SUBSTATE_KEY_EFFECT = 29,        // KEY_SCENE_START_UNUSED's
    PLAYER_SUBSTATE_KEY_UNLOCK = 30,
    // PLAYER_STATE_DIVE
    PLAYER_SUBSTATE_DIVE = 31,
    PLAYER_SUBSTATE_UNUSED_DIVE = 32,
    // PLAYER_STATE_BINOCUCOM
    PLAYER_SUBSTATE_BINOCUCOM_RAISE = 33,
    PLAYER_SUBSTATE_BINOCUCOM_LOOK = 34,
    PLAYER_SUBSTATE_BINOCUCOM_LOWER = 35,
    // PLAYER_STATE_HURT. The SURVIVE ones take a Lucky Charm, its protection pulse or a page of the
    // Thievius Raccoonus; the DEATH ones cost a life.
    PLAYER_SUBSTATE_HURT_RECOVER = 36,      // a Lucky Charm took the hit
    PLAYER_SUBSTATE_HURT_SHOCKED = 37,
    PLAYER_SUBSTATE_HURT_BURNED = 38,
    PLAYER_SUBSTATE_WATER_SURVIVE = 39,
    PLAYER_SUBSTATE_SINK_SURVIVE = 40,
    PLAYER_SUBSTATE_PIT_SURVIVE = 41,
    PLAYER_SUBSTATE_KNOCKED_DOWN = 42,
    PLAYER_SUBSTATE_KNOCKED_BACK = 43,
    PLAYER_SUBSTATE_TOSSED_TO_SAFETY = 44,  // out of a hazard or from where he is stuck, back to a safe place
    PLAYER_SUBSTATE_DEATH_KNOCKED = 45,     // knocked off his feet by the hit
    PLAYER_SUBSTATE_DEATH_COLLAPSE = 46,    // dropping where he stands
    PLAYER_SUBSTATE_DEATH_DROWN = 47,
    PLAYER_SUBSTATE_DEATH_PIT = 48,
    PLAYER_SUBSTATE_DEATH_SINK = 49,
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
    PLAYER_SUBSTATE_COUNT
};

// Where a jump starts (Player::jumpKind), which sets its height, its steering and its animation.
enum PlayerJumpKind {
    PLAYER_JUMP_KIND_NONE = -1,
    PLAYER_JUMP_KIND_STANDING = 0,
    PLAYER_JUMP_KIND_FROM_HOLD = 1,     // off a hook or a climbable
    PLAYER_JUMP_KIND_RUNNING = 2,
    PLAYER_JUMP_KIND_HIGH = 3,          // unused
    PLAYER_JUMP_KIND_FROM_LEDGE = 4,
};

// The Circle move of PLAYER_STATE_CONTEXT (Player::contextMode). A target curve or point says which
// of the two sneaks it takes.
enum PlayerContextMode {
    PLAYER_CONTEXT_MODE_NONE = -1,
    PLAYER_CONTEXT_MODE_SNEAK = 0,          // along a wall, his back to it
    PLAYER_CONTEXT_MODE_SNEAK_REVERSED = 1, // the other way round
    PLAYER_CONTEXT_MODE_BARREL = 2,         // hidden in a barrel
    PLAYER_CONTEXT_MODE_INVISIBLE = 3,      // with nothing near and the Invisibility page
    PLAYER_CONTEXT_MODE_RAIL = 4,           // on a rail, a wire or a vine
    PLAYER_CONTEXT_MODE_SPIRE = 5,          // on the tip of a spire
    PLAYER_CONTEXT_MODE_REACH = 6,          // reaching for a hook or a climbable
    PLAYER_CONTEXT_MODE_VAULT = 7,          // cracking the level's vault
    PLAYER_CONTEXT_MODE_COUNT
};

// What Sly's cane does (Player::caneMode, SetPlayerCaneMode). His attacks swing it from right to
// left (forehand) and back (backhand); the standing ones move his whole body, the others only what
// his run leaves free.
enum PlayerCaneMode {
    PLAYER_CANE_MODE_NONE = -1,
    PLAYER_CANE_MODE_REACH = 0,             // reaching for a hook or a climbable
    PLAYER_CANE_MODE_HOOK = 1,              // hanging on a hook
    PLAYER_CANE_MODE_CLIMB = 2,             // holding a climbable
    PLAYER_CANE_MODE_ATTACK = 3,            // asks SetPlayerCaneMode for one of the four attacks
    PLAYER_CANE_MODE_FOREHAND = 4,
    PLAYER_CANE_MODE_BACKHAND = 5,
    PLAYER_CANE_MODE_FOREHAND_STANDING = 6,
    PLAYER_CANE_MODE_BACKHAND_STANDING = 7,
    PLAYER_CANE_MODE_FOREHAND_RECOIL = 8,   // bouncing off what it struck
    PLAYER_CANE_MODE_BACKHAND_RECOIL = 9,
    PLAYER_CANE_MODE_CLIMB_GRAB = 10,       // grabbing a climbable
    PLAYER_CANE_MODE_CLIMB_RELEASE = 11,    // letting go of one into the air
    PLAYER_CANE_MODE_COUNT
};

// The changes that wait for ApplyPendingPlayerStateRequest (Player::pendingFlags).
enum PlayerPendingFlag {
    PLAYER_PENDING_STATE = 0x1,         // pendingState, pendingSubState
    PLAYER_PENDING_CANE_MODE = 0x2,     // pendingCaneMode
    PLAYER_PENDING_JUMP_KIND = 0x8,     // pendingJumpKind
    PLAYER_PENDING_HURT_CALLBACK = 0x10, // RunPlayerHurtCallback
};

// How AddPlayerObjectContacts pins Sly along the axes of what he holds: both ways, or only from
// below, as a floor does.
enum PlayerContactAxes {
    PLAYER_CONTACT_HOLD_X = 0x01,
    PLAYER_CONTACT_HOLD_Y = 0x02,
    PLAYER_CONTACT_HOLD_Z = 0x04,
    PLAYER_CONTACT_HOLD_ALL = PLAYER_CONTACT_HOLD_X | PLAYER_CONTACT_HOLD_Y | PLAYER_CONTACT_HOLD_Z,
    PLAYER_CONTACT_FLOOR_X = 0x08,
    PLAYER_CONTACT_FLOOR_Y = 0x10,
    PLAYER_CONTACT_FLOOR_Z = 0x20,
    // Standing on the tip of a spire.
    PLAYER_CONTACT_SPIRE = PLAYER_CONTACT_HOLD_X | PLAYER_CONTACT_HOLD_Y | PLAYER_CONTACT_FLOOR_Z,
    // Standing on a rail, free to move along it.
    PLAYER_CONTACT_RAIL = PLAYER_CONTACT_HOLD_Y | PLAYER_CONTACT_FLOOR_Z,
    // The same at its end, which he does not walk off.
    PLAYER_CONTACT_RAIL_END = PLAYER_CONTACT_RAIL | PLAYER_CONTACT_FLOOR_X,
};

#endif
