// SPDX-License-Identifier: CC0-1.0
// The file from 0x17B998 to 0x17D248: the entry queue, class 0x8F (include/entry_queue.h), and
// the adders of each kind of entry. Its name is ours, after the class.
#include "common.h"
#include "game_clock.h"
#include "player_state.h"
#include "switched_collider.h"
#include "clockwerk_boss.h"
#include "clockwerk_head.h"
#include "entry_queue.h"
#include "globals.h"
#include "object_link.h"
#include "message_body.h"
#include "object_event.h"
#include "shapes.h"
#include "screen_element.h"
#include "point_object.h"
#include "collider.h"
#include "placed_object.h"
#include "path_curve_object.h"
#include "on_off_object.h"
#include "asm_func.h"
#include "vu0.h"
#include "pad_record.h"
#include "camera.h"
#include "object_finder.h"
#include "class_id.h"
#include "attachment.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/entry_queue.h"
#include "functions/game_clock.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/on_off_object.h"
#include "functions/oscillator.h"
#include "functions/pad_input.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/player_aim.h"
#include "functions/player_state2.h"
#include "functions/player_target.h"
#include "functions/point_graph.h"
#include "functions/warp_menu.h"
#include "functions/world.h"

extern f32 g_pathProbeDistance;

extern "C" f32 ArctangentOfRatio(f32 y, f32 x);

// Where a queue looks up an entry's object: the group level nearest the queue, attached or not.
#define QUEUE_OBJECT_SEARCH (OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST)

// The script events the queue sends.
enum EntryQueueEvent {
    ENTRY_QUEUE_EVENT_BOUND = 0x17,     // BindEntryQueueToObject
    ENTRY_QUEUE_EVENT_SIGNAL = 0x18,    // a QUEUE_ENTRY_SCRIPT_EVENT, with its value
    ENTRY_QUEUE_EVENT_UNBOUND = 0x19,   // UnbindEntryQueue: the queue has finished
};

#define PAD_SELECT_ENTRY_QUEUE 4        // the pad select bit a bound queue holds (SetPadSelectFlags)
#define QUEUE_PLAYER_ANCHOR_DROP 75.0f  // a player's anchor is this far below his position (his feet [inference])
#define QUEUE_FOCUS_HEIGHT 125.0f       // the player looks at this height above a node's anchor
#define PI_F 3.14159274f

// The entry queue (class 0x8F): its set-up, the functions that start, advance, bind and fill it,
// and the script commands that add entries. Its .rodata (0x24B000-0x24B054) is the jump tables
// of StartNextQueueEntry and CheckQueueEntryDone; its .data (0x263E34-0x263E48) the five floats its VU0
// functions read; its .bss the spare entry g_queueOverflowEntry.
f32 g_queueHookGoalDrop = -200.0f;
f32 g_queueGoalReachDistance = 25.0f;
f32 g_queuePathReachTolerance = 15.0f;
f32 g_queueFallLeapDelay = 0.200000003f;
f32 g_queueDoubleJumpLeapDelay = 0.5f;

// Slot 0: initialises the object, allocates the entry buffer (0xA00 bytes, ENTRY_QUEUE_CAPACITY
// entries) and has the queue take the pad select flags while bound.
void InitEntryQueue(EntryQueue* self)
{
    InitObject(self);
    self->buffer = AllocateFrontMemory(ENTRY_QUEUE_CAPACITY * sizeof(QueueEntry));
    self->takesPadSelect = 1;
}

// Gives the world position and heading a queue entry's node stands for: a point object's position,
// a frame's position and the heading of its x axis, the point of a path curve nearest the player
// and the curve's heading there, or a placed object's position and the heading of its x axis;
// otherwise (or with no node) the player's own anchor and heading. Either output may be 0.
void GetNodeAnchorAndHeading(EntryQueue* self, BaseObject* node, Vec4* outAnchor, f32* outHeading)
{
    Vec4 anchor;
    Vec4 local;
    Vec4 tangent;
    Vec4 worldTangent;
    Player* player = (Player*)self->player;
    f32 heading;

    // A point: its world position, the player's heading.
    if (node != 0 && IsObjectOfKind(node, CLASS_POINT_OBJECT))
    {
        ConvertPositionToWorld(node, &anchor);
        heading = player->heading;
    }
    // A frame: its position and the heading of its x axis.
    else if (node != 0 && IsObjectOfKind(node, CLASS_TRANSFORM_OBJECT))
    {
        GetObjectWorldPosition(node, &anchor);
        GetObjectWorldRotation(node, (Mat3*)&local);
        heading = ArctangentOfRatio(local.y, local.x);
    }
    // A path curve: the point nearest the player and the heading along the curve there.
    else if (node != 0 && IsObjectOfKind(node, CLASS_PATH_CURVE_OBJECT))
    {
        TransformPointBetweenFrames(0, (PlacedObject*)node->parent, &player->pos, &local);
        {
            PathCurve* curve = ((PathCurveObject*)node)->curve;
            void (*findNearestPoint)(PathCurve*, Vec4*, VectorConstraint*, Vec4*, Vec4*, f32*, f32*) = curve->vt->findNearestPoint;
            if (findNearestPoint)
            {
                findNearestPoint(curve, &local, 0, &local, &tangent, 0, 0);
            }
        }
        TransformPointBetweenFrames((PlacedObject*)node->parent, 0, &local, &anchor);
        TransformDirectionBetweenFrames((PlacedObject*)node->parent, 0, &tangent, &worldTangent);
        heading = ArctangentOfRatio(worldTangent.y, worldTangent.x);
    }
    // A placed object: its position and the heading of its world x axis.
    else if (node != 0 && IsObjectOfKind(node, CLASS_PLACED_OBJECT))
    {
        anchor = ((PlacedObject*)node)->worldPos;
        heading = ArctangentOfRatio(((PlacedObject*)node)->worldRot.r[0].y, ((PlacedObject*)node)->worldRot.r[0].x);
    }
    else
    {
        anchor = player->pos;
        anchor.z -= QUEUE_PLAYER_ANCHOR_DROP;
        heading = player->heading;
    }
    if (outAnchor)
    {
        *outAnchor = anchor;
    }
    if (outHeading)
    {
        *outHeading = heading;
    }
}

// Ends any current aim at a node (the player keeps the aim's offset from his position as the
// pose offset, eased to zero) and, when target is given, makes the player hold his focus on the
// node's anchor, QUEUE_FOCUS_HEIGHT above it.
void SetEntryQueueTargetNode(EntryQueue* self, BaseObject* target)
{
    Player* player = (Player*)self->player;
    if (self->aimTarget != 0) {
        Vu0::Q(player->poseOffset) = Vu0::Sub(Vu0::Q(player->focusPoint), Vu0::Q(player->pos));
        player->holdFocus = 0;
        player->poseOffset.z = 0.0f;
        self->aimTarget = 0;
    }
    if (target != 0) {
        player->holdFocus = 1;
        GetNodeAnchorAndHeading(self, target, &player->focusPoint, 0);
        player->focusPoint.z += QUEUE_FOCUS_HEIGHT;
        player->poseOffset = g_zeroVector;
        self->aimTarget = target;
    }
}

// Releases the on/off object the queue was forcing (back to no forced state, taking it out of its
// parent's list again if the queue had put it there) and, if next is given, takes it over, forced
// on with the player as its switched collider.
void ReplaceQueueOnOffObject(EntryQueue* self, OnOffObject* next)
{
    if (self->forcedOnOffObject != 0) {
        SetOnOffObjectForcedState(self->forcedOnOffObject, -1);
        self->forcedOnOffObject->switchedCollider = 0;
        if (self->startedForced != 0) {
            self->forcedOnOffObject->desc->removeFromParent(self->forcedOnOffObject);
        }
        self->forcedOnOffObject = 0;
    }
    if (next != 0) {
        self->forcedOnOffObject = next;
        s32 wasDetached = IsObjectAttached(next) == 0;
        self->startedForced = wasDetached;
        if (wasDetached != 0) {
            next->desc->addToParent(next);
        }
        next->switchedCollider = self->player;
        SetOnOffObjectForcedState(next, 1);
    }
}

// Moves an entry queue (a scripted sequence that drives the player) to its next entry and starts
// it by kind (QueueEntryKind). The entries that take time set pendingEntry for
// DrivePlayerFromEntryQueue and CheckQueueEntryDone to carry on.
void StartNextQueueEntry(EntryQueue* self)
{
    // The next entry, and the object it names (looked up from the last one remembered).
    s32 index = self->entryIndex + 1;
    self->entryIndex = index;
    if (index >= self->entryCount) {
        return;
    }
    QueueEntry* entry = &((QueueEntry*)self->buffer)[index];
    Player* player = (Player*)self->player;
    BaseObject* node = (BaseObject*)FindFirstObjectById(self->world, QUEUE_OBJECT_SEARCH, entry->id, self->lastFoundObject);
    switch (entry->kind) {
    case QUEUE_ENTRY_FIND_OBJECT:
        self->lastFoundObject = node;
        break;
    // Put the player at an arrival point, or falling at the node facing its heading.
    case QUEUE_ENTRY_PLACE_PLAYER: {
        Vec4 pos;
        Mat3 rot;
        f32 heading;
        if (node != 0 && IsObjectOfKind(node, CLASS_ARRIVAL_POINT)) {
            PlaceAtArrivalPoint((TransformSet*)node);
            break;
        }
        GetNodeAnchorAndHeading(self, node, &pos, &heading);
        player->groundContactPoint = pos;
        pos.z += QUEUE_PLAYER_ANCHOR_DROP;
        player->focusPoint = pos;
        player->desc02()->setPosition(player, &pos);
        player->heading = heading;
        BuildAxisAngleMatrix(&g_unitZVector, heading, &rot);
        player->desc02()->setRotation(player, &rot);
        player->desc02()->setVelocity(player, (Vec4*)&g_zeroVector);
        player->desc02()->setSpin(player, (Vec4*)&g_zeroVector);
        SetPlayerState(player, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
        player->groundContact = 0;
        self->pendingEntry = 0;
        break;
    }
    // Walk to the node; a node the player takes with Circle (a target point or curve, a
    // collision part, a climbable or a hook) is taken at once (ChooseNearbyPlayerTarget), and on
    // a rail the place on it nearest the node becomes the target.
    case QUEUE_ENTRY_WALK_TO_NODE: {
        self->pendingEntry = entry;
        if (node == 0) {
            break;
        }
        if (IsObjectOfKind(node, CLASS_TARGET_POINT) || IsObjectOfKind(node, CLASS_TARGET_CURVE)
            || IsObjectOfKind(node, CLASS_LISTED_COLLISION_PART) || IsObjectOfKind(node, CLASS_TARGET_VECTOR)
            || IsObjectOfKind(node, CLASS_HOOK)) {
            s32 subState = ChooseNearbyPlayerTarget(player, node, &player->contextMode);
            if (subState != -1) {
                SetPlayerState(player, PLAYER_STATE_CONTEXT, subState);
            }
        }
        if (player->state == PLAYER_STATE_CONTEXT && player->contextMode == PLAYER_CONTEXT_MODE_RAIL) {
            Vec4 pos;
            GetNodeAnchorAndHeading(self, node, &pos, 0);
            TransformPointBetweenFrames(0, (PlacedObject*)player->targetTrack->parent, &pos, &pos);
            PathCurve* rail = player->targetTrack->curve;
            if (rail->vt->findNearestPoint != 0) {
                rail->vt->findNearestPoint(rail, &pos, 0, 0, 0, &self->targetTrackPos, 0);
            }
        }
        break;
    }
    // Move along the player's aim curve to the point nearest the node.
    case QUEUE_ENTRY_FOLLOW_AIM_CURVE: {
        Vec4 pos;
        self->pendingEntry = entry;
        GetNodeAnchorAndHeading(self, node, &pos, 0);
        TransformPointBetweenFrames(0, (PlacedObject*)player->aimCurve->parent, &pos, &pos);
        PathCurve* curve = player->aimCurve->curve;
        if (curve->vt->findNearestPoint != 0) {
            curve->vt->findNearestPoint(curve, &pos, 0, 0, 0, 0, &self->targetPathPos);
        }
        break;
    }
    // Wait (the time is checked in CheckQueueEntryDone; the player faces the node).
    case QUEUE_ENTRY_WAIT:
        if (node != 0) {
            self->pendingEntry = entry;
        }
        break;
    // Jump to the node with the entry's velocity (QueueJumpVelocity), aimed so as to land on
    // the node where it will be.
    case QUEUE_ENTRY_JUMP: {
        Vec4 start;
        Vec4 vel;
        Vec4 goal;
        Vec4 drift;
        f32 rise;
        self->pendingEntry = entry;
        s32 airSubState = entry->value != QUEUE_JUMP_KEEP_VELOCITY ? PLAYER_SUBSTATE_JUMP : PLAYER_SUBSTATE_FALL;
        if (node == 0) {
            SetPlayerState(player, PLAYER_STATE_AIR, airSubState);
            break;
        }
        start = player->pos;
        rise = 0.0f;
        // The jump the player makes from where he is.
        player->jumpKind = PLAYER_JUMP_KIND_STANDING;
        switch (player->state) {
        case PLAYER_STATE_RUN:
            player->jumpKind = PLAYER_JUMP_KIND_RUNNING;
            break;
        case PLAYER_STATE_SWING:
        case PLAYER_STATE_CLIMB:
            player->jumpKind = PLAYER_JUMP_KIND_FROM_HOLD;
            break;
        case PLAYER_STATE_LEDGE_HANG:
            player->jumpKind = PLAYER_JUMP_KIND_FROM_LEDGE;
            break;
        }
        switch (entry->value) {
        case QUEUE_JUMP_KEEP_VELOCITY:
            vel = player->velocity;
            break;
        case QUEUE_JUMP_FRESH:
            ComputePlayerJumpVelocity(player, &vel);
            break;
        // A double jump: the first jump rises for `rise` seconds to its top, where the boost
        // starts from the place and velocity it reaches.
        case QUEUE_JUMP_DOUBLE: {
            ComputePlayerJumpVelocity(player, &vel);
            rise = -vel.z / player->gravity.z;
            Vu0::Q(goal) = Vu0::MulAddX(Vu0::Q(vel), Vu0::Q(player->gravity), Vu0::Scalar(rise));
            u128 halfRise = Vu0::Scalar(rise * 0.5f);
            Vu0::Q(start) = Vu0::MulAddX2(Vu0::Q(start), Vu0::Q(vel), halfRise, Vu0::Q(goal), halfRise);
            drift = player->velocity;
            player->velocity = goal;
            ComputeUpwardBoostVelocityUnitSlope(player, &vel);
            player->velocity = drift;
            break;
        }
        default:
            break;
        }
        // The node's anchor once the rise is over, carried by its frame's motion; a hook is
        // aimed below its anchor, to be caught with the cane.
        GetNodeAnchorAndHeading(self, node, &goal, 0);
        ComputeObjectMotionInFrame((PlacedObject*)node->parent, 0, &goal, &drift, 0, 0, 0);
        Vu0::Q(goal) = Vu0::MulAddX(Vu0::Vec::Of(goal), Vu0::Vec::Of(drift), Vu0::Vec::Scalar(rise)).q;
        if (IsObjectOfKind(node, CLASS_HOOK)) {
            goal.z += g_queueHookGoalDrop;
        }
        // When the jump can reach the goal's height, the horizontal velocity that gets there in
        // time, and the heading toward it.
        f32 fallTime;
        if (SolveArrivalTimeAtHeight(player, &start, &vel, &goal, &drift, &fallTime)) {
            SetPlayerState(player, PLAYER_STATE_AIR, airSubState);
            Vu0::Q(goal) = Vu0::MulAddX(Vu0::Q(goal), Vu0::Q(drift), Vu0::Scalar(fallTime));
            Vec4 aimVel;
            Vu0::Set(aimVel, Vu0::DivX(Vu0::Sub(Vu0::Q(goal), Vu0::Q(player->pos)), Vu0::Scalar(fallTime + rise)));
            aimVel.z = player->velocity.z;
            player->desc02()->setVelocity(player, &aimVel);
            Vec4 toGoal;
            Vu0::Q(toGoal) = Vu0::Sub(Vu0::Q(goal), Vu0::Q(player->pos));
            f32 heading = ArctangentOfRatio(toGoal.y, toGoal.x);
            player->heading = heading;
            player->stickHeading = heading;
        }
        player->landHard = entry->landHard;
        break;
    }
    // Play the node's animation, waited for unless the entry runs on.
    case QUEUE_ENTRY_PLAY_ANIMATION: {
        void* animationPlayer;
        if (node == 0 || !IsObjectOfKind(node, CLASS_ANIMATION)) {
            break;
        }
        CreateAnimationPlayerWithoutPresetTargets((Animation*)node, 0, 0.0f, 1.0f, 0, (AnimationPlayer**)&animationPlayer);
        if (entry->noWait == 0) {
            self->animationPlayer = animationPlayer;
        }
        break;
    }
    case QUEUE_ENTRY_LOOK_AT_NODE:
        SetEntryQueueTargetNode(self, node);
        break;
    case QUEUE_ENTRY_MOVE:
        switch (entry->value) {
        case QUEUE_MOVE_CANE_ATTACK:
            SetPlayerCaneMode(player, PLAYER_CANE_MODE_ATTACK);
            break;
        case QUEUE_MOVE_JUMP_ATTACK:
            SetPlayerState(player, PLAYER_STATE_AIR, PLAYER_SUBSTATE_JUMP_ATTACK);
            break;
        case QUEUE_MOVE_DIVE:
            SetPlayerState(player, PLAYER_STATE_DIVE, PLAYER_SUBSTATE_DIVE);
            break;
        }
        break;
    case QUEUE_ENTRY_SCRIPT_EVENT: {
        s32* eventArg = &entry->value;
        TriggerScriptEvent(self, ENTRY_QUEUE_EVENT_SIGNAL, 1, &eventArg);
        break;
    }
    // Take over the node if it is an on/off object (else release the one held).
    case QUEUE_ENTRY_FORCE_ON_OFF:
        if (node != 0 && !IsObjectOfKind(node, CLASS_ON_OFF_OBJECT)) {
            node = 0;
        }
        ReplaceQueueOnOffObject(self, (OnOffObject*)node);
        break;
    case QUEUE_ENTRY_CLOCK_SCALE:
        SetGameClockScale(entry->valueF);
        break;
    }
    self->entryStartTime = g_gameTime;
}

// Tells whether a running entry has finished (other kinds are done at once).
s32 CheckQueueEntryDone(EntryQueue* self, QueueEntry* entry)
{
    s32 done;
    Player* player = (Player*)self->player;
    void* node = FindFirstObjectById(player->world, QUEUE_OBJECT_SEARCH, entry->id, self->lastFoundObject);
    switch (entry->kind) {
    default:
        done = 1;
        break;
    // Waiting: the entry's time has passed.
    case QUEUE_ENTRY_WAIT:
        done = entry->valueF < g_gameTime - self->entryStartTime;
        break;
    // Jumping: the player has left the air.
    case QUEUE_ENTRY_JUMP:
        done = player->state != PLAYER_STATE_AIR;
        break;
    // Walking: the player is within reach of the node, measured flat.
    case QUEUE_ENTRY_WALK_TO_NODE: {
        if (node == 0) {
            done = 1;
            break;
        }
        Vec4 pos;
        GetNodeAnchorAndHeading(self, (BaseObject*)node, &pos, 0);
        Vu0::Vec gap = Vu0::Sub(Vu0::Vec::Of(player->worldPos), Vu0::Vec::Of(pos));
        done = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(gap, gap))) < g_queueGoalReachDistance;
        break;
    }
    // Along the aim curve: the target position is reached.
    case QUEUE_ENTRY_FOLLOW_AIM_CURVE:
        done = __builtin_fabsf(player->pathPos - self->targetPathPos) < g_queuePathReachTolerance;
        break;
    // An animation: it has stopped (and is let go).
    case QUEUE_ENTRY_PLAY_ANIMATION: {
        AnimationPlayer* animationPlayer = (AnimationPlayer*)self->animationPlayer;
        done = animationPlayer == 0 || animationPlayer->speed == 0.0f;
        if (done && animationPlayer != 0) {
            StopAnimationPlayer(animationPlayer);
            self->animationPlayer = 0;
        }
        break;
    }
    // A move: the cane is back, or the player has left the air or the dive.
    case QUEUE_ENTRY_MOVE:
        switch (entry->value) {
        case QUEUE_MOVE_CANE_ATTACK:
            done = player->caneMode == PLAYER_CANE_MODE_NONE;
            break;
        case QUEUE_MOVE_JUMP_ATTACK:
            done = player->state != PLAYER_STATE_AIR;
            break;
        case QUEUE_MOVE_DIVE:
            done = player->state != PLAYER_STATE_DIVE;
            break;
        default:
            done = 1;
            break;
        }
        break;
    // Done once a leap to a curve or a point ends; a ledge sneak it led to is left for standing.
    case QUEUE_ENTRY_WAIT_LEAP_END:
        if (player->state == PLAYER_STATE_AIR
            && (u32)(player->subState - PLAYER_SUBSTATE_LEAP_TO_CURVE) < 2) {
            done = 0;
        } else if (player->state == PLAYER_STATE_CONTEXT && (u32)player->contextMode < PLAYER_CONTEXT_MODE_BARREL) {
            SetPlayerState(player, PLAYER_STATE_STAND, PLAYER_SUBSTATE_NONE);
            done = 1;
        } else {
            done = 1;
        }
        break;
    }
    return done;
}

// Moves the queue on: starts the first entry when none has started, then keeps starting the next
// entry while the current one runs on or is done, and drops the pending entry once it is done.
void AdvanceEntryQueue(EntryQueue* self)
{
    if (self->entryIndex < 0 && self->entryCount > 0)
        StartNextQueueEntry(self);
    while (self->entryIndex < self->entryCount) {
        QueueEntry* entry = &((QueueEntry*)self->buffer)[self->entryIndex];
        if (entry->noWait == 0 && !CheckQueueEntryDone(self, entry))
            break;
        StartNextQueueEntry(self);
    }
    if (self->pendingEntry && CheckQueueEntryDone(self, (QueueEntry*)self->pendingEntry))
        self->pendingEntry = 0;
}

// Per frame, while the player is bound to the queue, fakes the pad input he reads for the pending
// entry: the stick heading toward the node (or along a rail or the aim curve toward the target
// place) and its level, Circle held while he is in a context move, and for a jump the leap to the
// node once he has been in the air long enough.
void DrivePlayerFromEntryQueue(EntryQueue* self, PadRecord* pad)
{
    Vec4 pos;
    Vec4 dir;
    Vec4 worldPos;
    Vec4 worldDir;
    Vec4 screenDir;
    f32 heading;
    QueueEntry* entry = (QueueEntry*)self->pendingEntry;
    Player* player = (Player*)self->player;
    // No entry running: no stick, but keep holding Circle in a context move.
    if (entry == 0) {
        player->stickLevel = 0.0f;
        if (player->state == PLAYER_STATE_CONTEXT) {
            pad->buttons |= PAD_BUTTON_CIRCLE;
        }
        return;
    }
    {
        BaseObject* node = (BaseObject*)FindFirstObjectById(player->world, QUEUE_OBJECT_SEARCH, entry->id, self->lastFoundObject);
        switch (entry->kind) {
        // Waiting: face the node, stand still.
        case QUEUE_ENTRY_WAIT:
            if (node != 0) {
                GetNodeAnchorAndHeading(self, node, 0, &heading);
                player->stickHeading = player->heading = heading;
            }
            player->stickLevel = 0.0f;
            if (player->state == PLAYER_STATE_CONTEXT) {
                pad->buttons |= PAD_BUTTON_CIRCLE;
            }
            return;
        // Jumping: once falling or double jumping long enough, leap to a node the player can
        // take; the double jump at the top when asked.
        case QUEUE_ENTRY_JUMP:
            if (player->state == PLAYER_STATE_AIR && node != 0) {
                if ((player->subState == PLAYER_SUBSTATE_FALL && g_queueFallLeapDelay < g_gameTime - player->subStateStartTime)
                    || (player->subState == PLAYER_SUBSTATE_DOUBLE_JUMP && g_queueDoubleJumpLeapDelay < g_gameTime - player->subStateStartTime)) {
                    if (IsObjectOfKind(node, CLASS_LISTED_POINT_OBJECT) || IsObjectOfKind(node, CLASS_RAIL)
                        || IsObjectOfKind(node, CLASS_TARGET_CURVE) || IsObjectOfKind(node, CLASS_TARGET_POINT)
                        || IsObjectOfKind(node, CLASS_TARGET_VECTOR) || IsObjectOfKind(node, CLASS_HOOK)) {
                        SetPlayerState(player, PLAYER_STATE_AIR, ChoosePlayerTargetByCost(player, node));
                    }
                }
            }
            if (entry->value == QUEUE_JUMP_DOUBLE && player->subState == PLAYER_SUBSTATE_FALL && player->canDoubleJump != 0) {
                SetPlayerState(player, PLAYER_STATE_AIR, PLAYER_SUBSTATE_DOUBLE_JUMP);
            }
            player->stickLevel = 0.0f;
            return;
        // Walking: on a rail, push along it toward the target place (the shorter way round on a
        // closed one); otherwise straight at the node. A ledge sneak holds Circle.
        case QUEUE_ENTRY_WALK_TO_NODE:
            if (node != 0) {
                if (player->state == PLAYER_STATE_CONTEXT && player->contextMode == PLAYER_CONTEXT_MODE_RAIL) {
                    Rail* rail = player->targetTrack;
                    PathCurve* curve = rail->curve;
                    BaseObject* frame = rail->parent;
                    if (curve->vt->sampleAtTime != 0) {
                        curve->vt->sampleAtTime(curve, player->trackPos, &pos, &dir);
                    }
                    TransformPointBetweenFrames((PlacedObject*)frame, 0, &pos, &worldPos);
                    TransformDirectionBetweenFrames((PlacedObject*)frame, 0, &dir, &worldDir);
                    worldDir.z = 0.0f;
                    Vu0::Set(worldDir, Vu0::NormalizeOr(Vu0::Q(worldDir), Vu0::Q(g_unitXVector)));
                    player->stickHeading = ArctangentOfRatio(worldDir.y, worldDir.x);
                    // Turn back when the target place is behind (on a closed rail, when the way
                    // back is shorter). Written out here and below: an inline helper for the test
                    // (with a flag, or returning the comparisons) takes other registers.
                    s32 turnBack = 0;
                    curve = player->targetTrack->curve;
                    if (curve->wrap != 0) {
                        f32 backward;
                        f32 forward;
                        if (self->targetTrackPos < player->trackPos) {
                            backward = player->trackPos - self->targetTrackPos;
                            forward = curve->vt->endTime(curve) + self->targetTrackPos - player->trackPos;
                        } else {
                            forward = self->targetTrackPos - player->trackPos;
                            backward = curve->vt->endTime(curve) + player->trackPos - self->targetTrackPos;
                        }
                        if (backward < forward) {
                            turnBack = 1;
                        }
                    } else if (self->targetTrackPos < player->trackPos) {
                        turnBack = 1;
                    }
                    if (turnBack) {
                        player->stickHeading = WrapAngle(player->stickHeading + PI_F);
                    }
                } else {
                    GetNodeAnchorAndHeading(self, node, &pos, 0);
                    Vu0::Q(dir) = Vu0::Sub(Vu0::Q(pos), Vu0::Q(player->worldPos));
                    player->stickHeading = ArctangentOfRatio(dir.y, dir.x);
                }
            }
            player->stickLevel = __builtin_fabsf(entry->valueF);
            if (player->state == PLAYER_STATE_CONTEXT && player->contextMode < PLAYER_CONTEXT_MODE_BARREL && player->contextMode >= PLAYER_CONTEXT_MODE_SNEAK) {
                pad->buttons |= PAD_BUTTON_CIRCLE;
            }
            return;
        // Along the aim curve: the stick points the way the curve runs on screen, from a point
        // behind the player to one ahead, or back the other way when the target place is behind.
        case QUEUE_ENTRY_FOLLOW_AIM_CURVE: {
            PathCurve* curve = player->aimCurve->curve;
            if (curve->vt->sampleAtLength != 0) {
                curve->vt->sampleAtLength(curve, player->pathPos + g_pathProbeDistance, &pos, 0);
                curve = player->aimCurve->curve;
                if (curve->vt->sampleAtLength != 0) {
                    curve->vt->sampleAtLength(curve, player->pathPos - g_pathProbeDistance, &dir, 0);
                }
            }
            TransformPointBetweenFrames((PlacedObject*)player->aimCurve->parent, 0, &pos, &pos);
            TransformPointBetweenFrames((PlacedObject*)player->aimCurve->parent, 0, &dir, &dir);
            ProjectPointToCamera(g_camera, &pos, (f32*)&worldPos);
            ProjectPointToCamera(g_camera, &dir, (f32*)&worldDir);
            Vu0::Q(screenDir) = Vu0::Sub(Vu0::Q(worldPos), Vu0::Q(worldDir));
            screenDir.z = 0.0f;
            Vu0::Set(screenDir, Vu0::NormalizeOr(Vu0::Q(screenDir), Vu0::Q(g_unitYVector)));
            player->stickHeading = ArctangentOfRatio(screenDir.y, screenDir.x);
            pad->stickX = screenDir.x;
            pad->stickY = screenDir.y;
            s32 turnBack = 0;
            curve = player->aimCurve->curve;
            if (curve->wrap != 0) {
                f32 backward;
                f32 forward;
                if (self->targetPathPos < player->pathPos) {
                    backward = player->pathPos - self->targetPathPos;
                    forward = curve->vt->endLength(curve) + self->targetPathPos - player->pathPos;
                } else {
                    forward = self->targetPathPos - player->pathPos;
                    backward = curve->vt->endLength(curve) + player->pathPos - self->targetPathPos;
                }
                if (backward < forward) {
                    turnBack = 1;
                }
            } else if (self->targetPathPos < player->pathPos) {
                turnBack = 1;
            }
            if (turnBack) {
                player->stickHeading = WrapAngle(player->stickHeading + PI_F);
                pad->stickX = -pad->stickX;
                pad->stickY = -pad->stickY;
            }
            player->stickLevel = 1.0f;
            return;
        }
        }
    }
}

// Advances the queue and tells whether it has entries and has not run through them all.
s32 IsEntryQueueRunning(EntryQueue* self)
{
    AdvanceEntryQueue(self);
    if (self->entryCount > 0) {
        return self->entryIndex < self->entryCount;
    }
    return 0;
}

// Unbinds the queue if it is bound and empties it.
void ResetEntryQueue(EntryQueue* self)
{
    if (self->player != 0) {
        UnbindEntryQueue(self);
        self->entryCount = 0;
    } else {
        self->entryCount = 0;
    }
    self->entryIndex = 0;
}

// Binds the queue to the player it will drive: restarts it before its first entry, sends
// ENTRY_QUEUE_EVENT_BOUND and, when the queue takes them, holds the pad select flags.
void BindEntryQueueToObject(EntryQueue* self, Player* player)
{
    player->entryQueue = self;
    self->player = player;
    self->entryIndex = -1;
    TriggerScriptEvent(self, ENTRY_QUEUE_EVENT_BOUND, 0, 0);
    if (self->takesPadSelect != 0) {
        SetPadSelectFlags(PAD_SELECT_ENTRY_QUEUE);
        AcquirePadSelectFlag(self->world);
    }
}

// Lets go of the player: releases the forced on/off object and the look target, stops the
// animation player, puts the clock back to normal speed, marks every entry as run, sends
// ENTRY_QUEUE_EVENT_UNBOUND and releases the pad select flags if it held them.
void UnbindEntryQueue(EntryQueue* self)
{
    if (self->player != 0) {
        ReplaceQueueOnOffObject(self, 0);
        SetEntryQueueTargetNode(self, 0);
        if (self->animationPlayer != 0) {
            StopAnimationPlayer((AnimationPlayer*)self->animationPlayer);
            self->animationPlayer = 0;
        }
        SetGameClockScale(1.0f);
        self->entryIndex = self->entryCount;
        self->lastFoundObject = 0;
        self->pendingEntry = 0;
        ((Player*)self->player)->entryQueue = 0;
        self->player = 0;
        TriggerScriptEvent(self, ENTRY_QUEUE_EVENT_UNBOUND, 0, 0);
        if (self->takesPadSelect != 0) {
            ClearPadSelectFlags(PAD_SELECT_ENTRY_QUEUE);
            ReleasePadSelectFlag(self->world);
        }
    }
}

// The entry AddQueueEntry hands out once the queue is full, so the adders can fill it in.
static QueueEntry g_queueOverflowEntry;

// Adds a cleared entry with its kind, object id and noWait at the end of the queue and gives it
// back; once the queue is full it hands out the spare entry instead.
void* AddQueueEntry(EntryQueue* queue, s32 kind, s32 id, s32 noWait)
{
    if (queue->entryCount >= ENTRY_QUEUE_CAPACITY) {
        return &g_queueOverflowEntry;
    }
    s32 index = queue->entryCount;
    QueueEntry* entry = &((QueueEntry*)queue->buffer)[index];
    queue->entryCount = index + 1;
    FillMemory(entry, 0, sizeof(QueueEntry));
    entry->kind = kind;
    entry->id = id;
    entry->noWait = noWait;
    return entry;
}

// The script commands that add entries (the adders); those that give the entry back let the
// script fill in its values.

// Adds a QUEUE_ENTRY_FIND_OBJECT entry for the object with the id.
void* AddQueueEntryKind0(void* self, s32 id)
{
    return AddQueueEntry((EntryQueue*)self, QUEUE_ENTRY_FIND_OBJECT, id, 1);
}

// Adds a QUEUE_ENTRY_PLACE_PLAYER entry: the player is put at the arrival point or node with the id.
void* AddQueueEntryKind1(void* self, s32 id)
{
    return AddQueueEntry((EntryQueue*)self, QUEUE_ENTRY_PLACE_PLAYER, id, 1);
}

// Adds a QUEUE_ENTRY_LOOK_AT_NODE entry: the player looks at the node with the id.
void* AddQueueEntryKind10(void* self, s32 id)
{
    return AddQueueEntry((EntryQueue*)self, QUEUE_ENTRY_LOOK_AT_NODE, id, 1);
}

// Adds a QUEUE_ENTRY_SCRIPT_EVENT entry, which sends ENTRY_QUEUE_EVENT_SIGNAL with the value.
void AddQueueEntryKind2(void* self, s32 value)
{
    QueueEntry* entry = (QueueEntry*)AddQueueEntry((EntryQueue*)self, QUEUE_ENTRY_SCRIPT_EVENT, -1, 1);
    entry->value = value;
}

// Adds a QUEUE_ENTRY_FORCE_ON_OFF entry: the on/off object with the id is forced on.
void* AddQueueEntryKind3(void* self, s32 id)
{
    return AddQueueEntry((EntryQueue*)self, QUEUE_ENTRY_FORCE_ON_OFF, id, 1);
}

// Adds a QUEUE_ENTRY_WAIT entry of the given seconds, facing the node with the id.
void AddQueueEntryKind4(void* self, s32 id, f32 time)
{
    QueueEntry* entry = (QueueEntry*)AddQueueEntry((EntryQueue*)self, QUEUE_ENTRY_WAIT, id, 0);
    entry->valueF = time;
}

// Adds a QUEUE_ENTRY_PLAY_ANIMATION entry for the animation with the id.
void* AddQueueEntryKind9(EntryQueue* self, s32 id, s32 noWait)
{
    return AddQueueEntry(self, QUEUE_ENTRY_PLAY_ANIMATION, id, noWait);
}

// Adds a QUEUE_ENTRY_JUMP entry onto the node with the id: how its velocity is taken
// (QueueJumpVelocity) and the player's landHard.
void AddQueueEntryKind5(EntryQueue* self, s32 id, s32 velocityMode, s32 landHard, s32 noWait)
{
    QueueEntry* entry = (QueueEntry*)AddQueueEntry(self, QUEUE_ENTRY_JUMP, id, noWait);
    entry->value = velocityMode;
    entry->landHard = landHard;
}

// Adds a QUEUE_ENTRY_WALK_TO_NODE entry toward the node with the id, at the stick level given.
void AddQueueEntryKind6(EntryQueue* self, s32 id, s32 noWait, f32 stickLevel)
{
    QueueEntry* entry = (QueueEntry*)AddQueueEntry(self, QUEUE_ENTRY_WALK_TO_NODE, id, noWait);
    entry->valueF = stickLevel;
}

// Adds a QUEUE_ENTRY_FOLLOW_AIM_CURVE entry toward the node with the id (the value is not read).
void AddQueueEntryKind7(EntryQueue* self, s32 id, s32 noWait, f32 value)
{
    QueueEntry* entry = (QueueEntry*)AddQueueEntry(self, QUEUE_ENTRY_FOLLOW_AIM_CURVE, id, noWait);
    entry->valueF = value;
}

// Adds a QUEUE_ENTRY_MOVE entry making the move given (QueueMove).
void AddQueueEntryKind8(void* self, s32 id, s32 move, s32 noWait)
{
    QueueEntry* entry = (QueueEntry*)AddQueueEntry((EntryQueue*)self, QUEUE_ENTRY_MOVE, id, noWait);
    entry->value = move;
}

// Adds a QUEUE_ENTRY_CLOCK_SCALE entry, setting the game clock's speed to the given scale.
void AddQueueEntryKind11(void* self, f32 scale)
{
    QueueEntry* entry = (QueueEntry*)AddQueueEntry((EntryQueue*)self, QUEUE_ENTRY_CLOCK_SCALE, -1, 1);
    entry->valueF = scale;
}

// Adds a QUEUE_ENTRY_WAIT_LEAP_END entry; gives the entry back as a number.
s32 AddQueueEntryKind12(void* self)
{
    return (s32)AddQueueEntry((EntryQueue*)self, QUEUE_ENTRY_WAIT_LEAP_END, -1, 0);
}
