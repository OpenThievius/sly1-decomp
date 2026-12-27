// SPDX-License-Identifier: CC0-1.0
// PlayerCommandQueue: a list of commands a level's script gives Sly (walk to a node, jump, wait,
// play an animation ...), carried out one after another in place of the pad: the entrances into a
// level and the staged moments inside one. A script, an animation event or a Cross note of Mz. Ruby's fight
// binds the queue to the player; it lets go of him after its last command.
#ifndef PLAYER_COMMAND_QUEUE_H
#define PLAYER_COMMAND_QUEUE_H

#include "base_object.h"

struct CameraZone;      // camera_zone.h
struct Player;
struct AnimationPlayer;

// What a command does (StartNextPlayerCommand starts it, IsPlayerCommandDone tells when it ends).
// Its node is the object its id names.
enum PlayerCommandKind {
    PLAYER_COMMAND_FIND_OBJECT = 0,         // remember the object: the next ids are looked up near it
    PLAYER_COMMAND_PLACE = 1,               // put the player at the node, an arrival point or any other
    PLAYER_COMMAND_SCRIPT_EVENT = 2,        // send SCRIPT_EVENT_COMMAND_SIGNAL with the value
    PLAYER_COMMAND_FORCE_CAMERA_ZONE = 3,   // force the camera zone on
    PLAYER_COMMAND_WAIT = 4,                // wait valueF seconds, facing the way the node does
    PLAYER_COMMAND_JUMP = 5,                // jump onto the node (value: CommandJumpKind)
    PLAYER_COMMAND_WALK_TO_NODE = 6,        // walk to the node at stick level valueF, along a rail when on one
    PLAYER_COMMAND_FOLLOW_CLIMB_CURVE = 7,  // climb along the player's climbable to the point nearest the node
    PLAYER_COMMAND_MOVE = 8,                // make a move (value: CommandMove)
    PLAYER_COMMAND_PLAY_ANIMATION = 9,      // play the animation
    PLAYER_COMMAND_LOOK_AT_NODE = 10,       // hold the camera's look on the node, or let go of it when there is none
    PLAYER_COMMAND_CLOCK_SCALE = 11,        // set the game clock's speed to valueF
    PLAYER_COMMAND_WAIT_LEAP_END = 12,      // wait for the player's leap to a curve or a point to end
};

// The jump of a PLAYER_COMMAND_JUMP.
enum CommandJumpKind {
    COMMAND_JUMP_FALL = 0,      // no jump: fall, carried to the node; nothing when it cannot be reached
    COMMAND_JUMP_SINGLE = 1,
    COMMAND_JUMP_DOUBLE = 2,    // a double jump at the top of the first
};

// The move of a PLAYER_COMMAND_MOVE.
enum CommandMove {
    COMMAND_MOVE_CANE_ATTACK = 2,
    COMMAND_MOVE_JUMP_ATTACK = 4,
    COMMAND_MOVE_DIVE = 8,
};

#define PLAYER_COMMAND_QUEUE_CAPACITY 128

struct PlayerCommand {
    s32 kind;               // PlayerCommandKind
    s32 id;                 // the object the command acts on, -1 for none
    s32 noWait;             // start the next command without waiting for this one to end
    union {
        s32 value;          // by kind: the event's value, a CommandJumpKind or a CommandMove
        f32 valueF;         // by kind: seconds, a stick level or a clock scale
    };
    s32 landHard;           // PLAYER_COMMAND_JUMP: whether he lands hard (Player::landHard)
};

typedef char check_PlayerCommand[sizeof(PlayerCommand) == 0x14 ? 1 : -1];

struct PlayerCommandQueue : BaseObject {
    s32 commandCount;
    PlayerCommand* commands;        // PLAYER_COMMAND_QUEUE_CAPACITY of them
    Player* player;                 // the player it is bound to, or null
    s32 commandIndex;               // the current command; -1 before the first
    f32 commandStartTime;           // g_gameClock.time when it started
    PlayerCommand* pendingCommand;  // the command that drives the player until it is done
    BaseObject* lastFoundObject;    // where ids are looked up from (PLAYER_COMMAND_FIND_OBJECT)
    AnimationPlayer* animationPlayer; // plays the animation the queue waits for
    BaseObject* lookTarget;         // the node the camera is held on (SetCommandQueueLookTarget)
    CameraZone* forcedCameraZone;   // the camera zone it forces on (SetCommandQueueCameraZone)
    s32 attachedCameraZone;         // the queue put that zone into the tree and takes it out again
    f32 railGoalTime;               // PLAYER_COMMAND_WALK_TO_NODE: the place on the rail nearest the node
    f32 climbGoalLength;            // PLAYER_COMMAND_FOLLOW_CLIMB_CURVE: the curve length nearest the node (Player::climbPos)
    s32 takesPad;                   // while bound it takes the pad from the player and the camera; set at init
};

typedef char check_PlayerCommandQueue[sizeof(PlayerCommandQueue) == 0x6C ? 1 : -1];

#endif
