// SPDX-License-Identifier: CC0-1.0
// Class 0x8F (descriptor g_entryQueueClass, 0x6C bytes), a direct child of 0x01. Written for this
// project from what retail's code does (matching/config/us/classes.tsv). Fields follow the parent's
// 0x34 bytes; pads keep each at its retail offset.
#ifndef ENTRY_QUEUE_H
#define ENTRY_QUEUE_H

#include "base_object.h"

struct CameraZone;     // class 0x63 (on_off_object.h)
struct Player;
struct AnimationPlayer;

// What a queue entry does (StartNextQueueEntry starts it, CheckQueueEntryDone tells when it ends).
enum QueueEntryKind {
    QUEUE_ENTRY_FIND_OBJECT = 0,        // remember the object, where the next entries look from
    QUEUE_ENTRY_PLACE_PLAYER = 1,       // put the player at an arrival point or a node
    QUEUE_ENTRY_SCRIPT_EVENT = 2,       // send SCRIPT_EVENT_QUEUE_SIGNAL with the value
    QUEUE_ENTRY_FORCE_CAMERA_ZONE = 3,  // take over a camera zone
    QUEUE_ENTRY_WAIT = 4,               // wait valueF seconds, facing the node
    QUEUE_ENTRY_JUMP = 5,               // jump onto the node (value: QueueJumpVelocity)
    QUEUE_ENTRY_WALK_TO_NODE = 6,       // walk to the node at stick level valueF (along a rail on one)
    QUEUE_ENTRY_FOLLOW_AIM_CURVE = 7,   // move along the player's aim curve to the point nearest the node
    QUEUE_ENTRY_MOVE = 8,               // a move (value: QueueMove)
    QUEUE_ENTRY_PLAY_ANIMATION = 9,     // play the node's animation
    QUEUE_ENTRY_LOOK_AT_NODE = 10,      // make the player look at the node
    QUEUE_ENTRY_CLOCK_SCALE = 11,       // set the game clock's speed to valueF
    QUEUE_ENTRY_WAIT_LEAP_END = 12,     // wait for the player's leap to a curve or point to end
};

// How a QUEUE_ENTRY_JUMP takes its starting velocity.
enum QueueJumpVelocity {
    QUEUE_JUMP_KEEP_VELOCITY = 0,       // the player's own, from a fall
    QUEUE_JUMP_FRESH = 1,               // a jump's
    QUEUE_JUMP_DOUBLE = 2,              // a jump's, then a double jump at its top
};

// The move of a QUEUE_ENTRY_MOVE.
enum QueueMove {
    QUEUE_MOVE_CANE_ATTACK = 2,
    QUEUE_MOVE_JUMP_ATTACK = 4,
    QUEUE_MOVE_DIVE = 8,
};

#define ENTRY_QUEUE_CAPACITY 0x80       // the entries the 0xA00-byte buffer holds

// A 0x14-byte entry of the queue's buffer (0x80 of them, AddQueueEntry): its kind, an id, whether
// the queue runs on without waiting for it (AdvanceEntryQueue) and one or two values.
struct QueueEntry {
    s32 kind;               // 0x00: QueueEntryKind (the adders, AddQueueFindObjectEntry .. AddQueueWaitLeapEndEntry)
    s32 id;                 // 0x04: the object (node) the entry acts on, -1 for none
    s32 noWait;             // 0x08: the queue starts the next entry without waiting for this one
    union {
        s32 value;          // 0x0C: SCRIPT_EVENT's value, JUMP's QueueJumpVelocity, MOVE's QueueMove
        f32 valueF;         // 0x0C: WAIT's seconds, WALK_TO_NODE's stick level, CLOCK_SCALE's scale
    };
    s32 landHard;            // 0x10: QUEUE_ENTRY_JUMP: copied to Player::landHard
};

typedef char check_QueueEntry[sizeof(QueueEntry) == 0x14 ? 1 : -1];

// 0x8F: a scripted sequence of entries that drives the player (the scripted entrances into a
// level, ControlPlayer). InitEntryQueue (the init method) allocates the entry buffer.
struct EntryQueue : BaseObject {
    s32 entryCount;         // 0x34: the entries in the queue's buffer
    QueueEntry* buffer;     // 0x38: the ENTRY_QUEUE_CAPACITY entries
    Player* player;         // 0x3C: the player it drives (BindEntryQueueToObject binds it)
    s32 entryIndex;         // 0x40: the index of the entry being run
    f32 entryStartTime;     // 0x44: g_gameTime when the current entry started (QUEUE_ENTRY_WAIT counts from it)
    QueueEntry* pendingEntry; // 0x48: a queued entry (AdvanceEntryQueue hands it to CheckQueueEntryDone)
    BaseObject* lastFoundObject; // 0x4C: the object the last entry found, where the next looks from
    AnimationPlayer* animationPlayer; // 0x50: the animation player a queue entry started
    BaseObject* aimTarget;  // 0x54: the object SetEntryQueueTargetNode aims the player at
    CameraZone* forcedCameraZone; // 0x58: the camera zone it forces on (ReplaceQueueCameraZone)
    s32 startedForced;      // 0x5C: forcedCameraZone was not attached, so the queue put it in its parent's list
    f32 targetTrackPos;     // 0x60: QUEUE_ENTRY_WALK_TO_NODE: the place on the rail nearest the node
    f32 targetPathPos;      // 0x64: QUEUE_ENTRY_FOLLOW_AIM_CURVE: the aim curve length nearest the node (Player::pathPos)
    s32 takesPadSelect;     // 0x68: set at init: a bound queue holds pad select bit 4 and the world's pad select flag
};

typedef char check_EntryQueue[sizeof(EntryQueue) == 0x6C ? 1 : -1];

void InitEntryQueue(EntryQueue* self);   // init method

#endif
