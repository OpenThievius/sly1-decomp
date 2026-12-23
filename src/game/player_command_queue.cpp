// SPDX-License-Identifier: CC0-1.0
// The player's command queue (player_command_queue.h): starts each command, drives the player while it runs
// and tells when it is done, and the functions scripts add the commands with.
#include "common.h"
#include "object_motion.h"
#include "game_clock.h"
#include "player_state.h"
#include "player.h"
#include "player_command_queue.h"
#include "collider.h"
#include "placed_object.h"
#include "path_curve_object.h"
#include "camera_zone.h"
#include "vu0.h"
#include "pad_record.h"
#include "object_finder.h"
#include "class_id.h"
#include "pose_source.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/player_command_queue.h"
#include "functions/game_clock.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/camera_zone.h"
#include "functions/transform_object.h"
#include "functions/arrival_point.h"
#include "functions/pad_input.h"
#include "functions/placed_object.h"
#include "functions/animation.h"
#include "functions/object_class.h"
#include "functions/player.h"
#include "functions/player_aim.h"
#include "functions/player_air.h"
#include "functions/player_target.h"
#include "functions/point_object.h"
#include "functions/math_helpers.h"
#include "functions/world_builtins.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/object_finder.h"
#include "functions/global_tables.h"
#include "functions/memory_set.h"
#include "functions/player_climb.h"
#include "math_constants.h"
#include "libm.h"

#define NODE_LOOK_HEIGHT 125.0f         // the camera looks at this height above a node's anchor

f32 g_commandHookGoalDrop = -200.0f;            // a jump to a hook aims this far from its anchor, to be caught with the cane
f32 g_commandGoalReachDistance = 25.0f;         // how near the node a walk ends
f32 g_commandCurveReachTolerance = 15.0f;       // how near the goal a climb along a curve ends
f32 g_commandFallLeapDelay = 0.2f;              // seconds into a fall before the leap to the node
f32 g_commandDoubleJumpLeapDelay = 0.5f;        // and into a double jump

void InitPlayerCommandQueue(PlayerCommandQueue* self)
{
    InitObject(self);
    self->commands = (PlayerCommand*)AllocateFrontMemory(PLAYER_COMMAND_QUEUE_CAPACITY * sizeof(PlayerCommand));
    self->takesPad = 1;
}

// Finds the world position and heading a command's node stands for; without a node, those of the
// player's feet. Either output may be null.
void GetNodeAnchorAndHeading(PlayerCommandQueue* self, BaseObject* node, Vec4* outAnchor, f32* outHeading)
{
    Player* player = self->player;
    Vec4 anchor;
    f32 heading;

    // A point: its world position, the player's heading.
    if (node && IsObjectOfKind(node, CLASS_POINT_OBJECT)) {
        ConvertPositionToWorld(node, &anchor);
        heading = player->heading;
    }
    // A frame: its position and the heading of its x axis.
    else if (node && IsObjectOfKind(node, CLASS_TRANSFORM_OBJECT)) {
        Mat3 rotation;
        GetObjectWorldPosition(node, &anchor);
        GetObjectWorldRotation(node, &rotation);
        heading = ArctangentOfRatio(rotation.r[0].y, rotation.r[0].x);
    }
    // A path curve: the point nearest the player and the heading along the curve there.
    else if (node && IsObjectOfKind(node, CLASS_PATH_CURVE_OBJECT)) {
        Vec4 local;
        Vec4 tangent;
        Vec4 worldTangent;
        TransformPointBetweenFrames(NULL, node->parent, &player->pos, &local);
        PathCurve* curve = ((PathCurveObject*)node)->curve;
        if (curve->vt->findNearestPoint) {
            curve->vt->findNearestPoint(curve, &local, NULL, &local, &tangent, NULL, NULL);
        }
        TransformPointBetweenFrames(node->parent, NULL, &local, &anchor);
        TransformDirectionBetweenFrames(node->parent, NULL, &tangent, &worldTangent);
        heading = ArctangentOfRatio(worldTangent.y, worldTangent.x);
    }
    // A placed object: its position and the heading of its world x axis.
    else if (node && IsObjectOfKind(node, CLASS_PLACED_OBJECT)) {
        PlacedObject* placed = (PlacedObject*)node;
        anchor = placed->worldPos;
        heading = ArctangentOfRatio(placed->worldRot.r[0].y, placed->worldRot.r[0].x);
    } else {
        anchor = player->pos;
        anchor.z -= PLAYER_FOOT_DEPTH;
        heading = player->heading;
    }
    if (outAnchor) {
        *outAnchor = anchor;
    }
    if (outHeading) {
        *outHeading = heading;
    }
}

// Holds the camera's look on a node, or lets it go back to the player when target is null: it then eases
// back from where it was (poseOffset).
void SetCommandQueueLookTarget(PlayerCommandQueue* self, BaseObject* target)
{
    Player* player = self->player;
    if (self->lookTarget) {
        Vu0::Q(player->poseOffset) = Vu0::Sub(Vu0::Q(player->focusPoint), Vu0::Q(player->pos));
        player->holdFocus = 0;
        player->poseOffset.z = 0.0f;
        self->lookTarget = NULL;
    }
    if (target) {
        player->holdFocus = 1;
        GetNodeAnchorAndHeading(self, target, &player->focusPoint, NULL);
        player->focusPoint.z += NODE_LOOK_HEIGHT;
        player->poseOffset = g_zeroVector;
        self->lookTarget = target;
    }
}

// Releases the camera zone the queue was forcing on and, if next is given, forces that one on with
// the player as its subject, putting it into the tree when it is out of it.
void SetCommandQueueCameraZone(PlayerCommandQueue* self, CameraZone* next)
{
    if (self->forcedCameraZone) {
        SetCameraZoneForcedState(self->forcedCameraZone, CAMERA_ZONE_NOT_FORCED);
        self->forcedCameraZone->watchedControllable = NULL;
        if (self->attachedCameraZone) {
            self->forcedCameraZone->desc->removeFromParent(self->forcedCameraZone);
        }
        self->forcedCameraZone = NULL;
    }
    if (next) {
        self->forcedCameraZone = next;
        self->attachedCameraZone = !IsObjectAttached(next);
        if (self->attachedCameraZone) {
            next->desc->addToParent(next);
        }
        next->watchedControllable = self->player;
        SetCameraZoneForcedState(next, CAMERA_ZONE_STATE_ON);
    }
}

// Moves the queue on to its next command and starts it. A walk, a climb, a jump, or a wait at a node becomes
// the pending command, which DrivePlayerFromCommandQueue carries out.
void StartNextPlayerCommand(PlayerCommandQueue* self)
{
    if (++self->commandIndex >= self->commandCount) {
        return;
    }
    PlayerCommand* command = &self->commands[self->commandIndex];
    Player* player = self->player;
    BaseObject* node = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                           command->id, self->lastFoundObject);
    switch (command->kind) {
    case PLAYER_COMMAND_FIND_OBJECT:
        self->lastFoundObject = node;
        break;
    // Put the player at an arrival point, or falling at the node facing its heading.
    case PLAYER_COMMAND_PLACE: {
        Vec4 pos;
        Mat3 rot;
        f32 heading;
        if (node && IsObjectOfKind(node, CLASS_ARRIVAL_POINT)) {
            PlacePlayerAtArrivalPoint((ArrivalPoint*)node);
            break;
        }
        GetNodeAnchorAndHeading(self, node, &pos, &heading);
        player->groundContactPoint = pos;
        pos.z += PLAYER_FOOT_DEPTH;
        player->focusPoint = pos;
        player->descriptor()->setPosition(player, &pos);
        player->heading = heading;
        BuildAxisAngleMatrix(&g_unitZVector, heading, &rot);
        player->descriptor()->setRotation(player, &rot);
        StopObject(player);
        SetPlayerState(player, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
        player->groundContact = 0;
        self->pendingCommand = NULL;
        break;
    }
    // Walk to the node; one the player takes with Circle (a sneak point or curve, a barrel, a
    // climbable or a hook) is taken at once (ChooseNearbyPlayerTarget), and on a rail the place
    // on it nearest the node becomes the target.
    case PLAYER_COMMAND_WALK_TO_NODE: {
        self->pendingCommand = command;
        if (!node) {
            break;
        }
        if (IsObjectOfKind(node, CLASS_SNEAK_POINT) || IsObjectOfKind(node, CLASS_SNEAK_CURVE)
            || IsObjectOfKind(node, CLASS_BARREL) || IsObjectOfKind(node, CLASS_CLIMBABLE)
            || IsObjectOfKind(node, CLASS_HOOK_SPOT)) {
            s32 subState = ChooseNearbyPlayerTarget(player, node, &player->contextMode);
            if (subState != PLAYER_SUBSTATE_NONE) {
                SetPlayerState(player, PLAYER_STATE_CONTEXT, subState);
            }
        }
        if (player->state == PLAYER_STATE_CONTEXT && player->contextMode == PLAYER_CONTEXT_MODE_RAIL) {
            Vec4 pos;
            GetNodeAnchorAndHeading(self, node, &pos, NULL);
            TransformPointBetweenFrames(NULL, player->rail->parent, &pos, &pos);
            PathCurve* rail = player->rail->curve;
            if (rail->vt->findNearestPoint) {
                rail->vt->findNearestPoint(rail, &pos, NULL, NULL, NULL, &self->railGoalTime, NULL);
            }
        }
        break;
    }
    // Climb along the player's climbable to the point nearest the node.
    case PLAYER_COMMAND_FOLLOW_CLIMB_CURVE: {
        Vec4 pos;
        self->pendingCommand = command;
        GetNodeAnchorAndHeading(self, node, &pos, NULL);
        TransformPointBetweenFrames(NULL, player->climbable->parent, &pos, &pos);
        PathCurve* curve = player->climbable->curve;
        if (curve->vt->findNearestPoint) {
            curve->vt->findNearestPoint(curve, &pos, NULL, NULL, NULL, NULL, &self->climbGoalLength);
        }
        break;
    }
    // Wait, facing the way the node does.
    case PLAYER_COMMAND_WAIT:
        if (node) {
            self->pendingCommand = command;
        }
        break;
    // Jump to the node, aimed so as to land on it where it will be by then.
    case PLAYER_COMMAND_JUMP: {
        Vec4 start;
        Vec4 vel;
        self->pendingCommand = command;
        s32 airSubState = command->value != COMMAND_JUMP_FALL ? PLAYER_SUBSTATE_JUMP : PLAYER_SUBSTATE_FALL;
        if (!node) {
            SetPlayerState(player, PLAYER_STATE_AIR, airSubState);
            break;
        }
        start = player->pos;
        f32 rise = 0.0f;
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
        switch (command->value) {
        case COMMAND_JUMP_FALL:
            vel = player->velocity;
            break;
        case COMMAND_JUMP_SINGLE:
            ComputePlayerJumpVelocity(player, &vel);
            break;
        // A double jump: the first jump rises for `rise` seconds to its top, where the boost
        // starts from the place and velocity it reaches.
        case COMMAND_JUMP_DOUBLE: {
            ComputePlayerJumpVelocity(player, &vel);
            rise = -vel.z / player->gravity.z;
            Vec4 topVel;
            Vec4 savedVel;
            Vu0::Q(topVel) = Vu0::MulAddX(Vu0::Q(vel), Vu0::Q(player->gravity), Vu0::Scalar(rise));
            u128 halfRise = Vu0::Scalar(rise * 0.5f);
            Vu0::Q(start) = Vu0::MulAddX2(Vu0::Q(start), Vu0::Q(vel), halfRise, Vu0::Q(topVel), halfRise);
            savedVel = player->velocity;
            player->velocity = topVel;
            ComputeDoubleJumpVelocity(player, &vel);
            player->velocity = savedVel;
            break;
        }
        }
        // The node's anchor once the rise is over, carried by its frame's motion; a hook is
        // aimed below its anchor, to be caught with the cane.
        Vec4 goal;
        Vec4 drift;
        GetNodeAnchorAndHeading(self, node, &goal, NULL);
        ComputeObjectMotionInFrame(node->parent, NULL, &goal, &drift, NULL, NULL, NULL);
        Vu0::V(goal) = Vu0::MulAddX(Vu0::Vec::Of(goal), Vu0::Vec::Of(drift), Vu0::Vec::Scalar(rise));
        if (IsObjectOfKind(node, CLASS_HOOK_SPOT)) {
            goal.z += g_commandHookGoalDrop;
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
            player->descriptor()->setVelocity(player, &aimVel);
            Vec4 toGoal;
            Vu0::Q(toGoal) = Vu0::Sub(Vu0::Q(goal), Vu0::Q(player->pos));
            player->stickHeading = player->heading = ArctangentOfRatio(toGoal.y, toGoal.x);
        }
        player->landHard = command->landHard;
        break;
    }
    // Play the node, an animation, and wait for it unless the command says not to.
    case PLAYER_COMMAND_PLAY_ANIMATION: {
        if (node && IsObjectOfKind(node, CLASS_ANIMATION)) {
            AnimationPlayer* animationPlayer;
            CreateAnimationPlayerForObject((Animation*)node, NULL, 0.0f, 1.0f, 0, &animationPlayer);
            if (command->noWait == 0) {
                self->animationPlayer = animationPlayer;
            }
        }
        break;
    }
    case PLAYER_COMMAND_LOOK_AT_NODE:
        SetCommandQueueLookTarget(self, node);
        break;
    case PLAYER_COMMAND_MOVE:
        switch (command->value) {
        case COMMAND_MOVE_CANE_ATTACK:
            SetPlayerCaneMode(player, PLAYER_CANE_MODE_ATTACK);
            break;
        case COMMAND_MOVE_JUMP_ATTACK:
            SetPlayerState(player, PLAYER_STATE_AIR, PLAYER_SUBSTATE_JUMP_ATTACK);
            break;
        case COMMAND_MOVE_DIVE:
            SetPlayerState(player, PLAYER_STATE_DIVE, PLAYER_SUBSTATE_DIVE);
            break;
        }
        break;
    case PLAYER_COMMAND_SCRIPT_EVENT: {
        s32* eventArg = &command->value;
        TriggerScriptEvent(self, SCRIPT_EVENT_COMMAND_SIGNAL, 1, &eventArg);
        break;
    }
    // Take over the node if it is a camera zone (else release the one held).
    case PLAYER_COMMAND_FORCE_CAMERA_ZONE:
        if (node && !IsObjectOfKind(node, CLASS_CAMERA_ZONE)) {
            node = NULL;
        }
        SetCommandQueueCameraZone(self, (CameraZone*)node);
        break;
    case PLAYER_COMMAND_CLOCK_SCALE:
        SetGameClockScale(command->valueF);
        break;
    }
    self->commandStartTime = g_gameClock.time;
}

// Whether a command that has started is done; the kinds that take no time are done at once.
s32 IsPlayerCommandDone(PlayerCommandQueue* self, PlayerCommand* command)
{
    s32 done;
    Player* player = self->player;
    BaseObject* node = FindFirstObjectById(player->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                           command->id, self->lastFoundObject);
    switch (command->kind) {
    default:
        done = 1;
        break;
    // Waiting: the command's time has passed.
    case PLAYER_COMMAND_WAIT:
        done = command->valueF < g_gameClock.time - self->commandStartTime;
        break;
    // Jumping: the player has left the air.
    case PLAYER_COMMAND_JUMP:
        done = player->state != PLAYER_STATE_AIR;
        break;
    // Walking: the player is within reach of the node, measured flat.
    case PLAYER_COMMAND_WALK_TO_NODE: {
        if (!node) {
            done = 1;
            break;
        }
        Vec4 pos;
        GetNodeAnchorAndHeading(self, node, &pos, NULL);
        done = Vu0::DistanceXY(player->worldPos, pos) < g_commandGoalReachDistance;
        break;
    }
    // Along the climb curve: the player is near the goal.
    case PLAYER_COMMAND_FOLLOW_CLIMB_CURVE:
        done = fabsf(player->climbPos - self->climbGoalLength) < g_commandCurveReachTolerance;
        break;
    // An animation: it has stopped (and is let go).
    case PLAYER_COMMAND_PLAY_ANIMATION: {
        AnimationPlayer* animationPlayer = self->animationPlayer;
        done = !animationPlayer || animationPlayer->speed == 0.0f;
        if (done && animationPlayer) {
            StopAnimationPlayer(animationPlayer);
            self->animationPlayer = NULL;
        }
        break;
    }
    // A move: the cane is back, or the player has left the air or the dive.
    case PLAYER_COMMAND_MOVE:
        switch (command->value) {
        case COMMAND_MOVE_CANE_ATTACK:
            done = player->caneMode == PLAYER_CANE_MODE_NONE;
            break;
        case COMMAND_MOVE_JUMP_ATTACK:
            done = player->state != PLAYER_STATE_AIR;
            break;
        case COMMAND_MOVE_DIVE:
            done = player->state != PLAYER_STATE_DIVE;
            break;
        default:
            done = 1;
            break;
        }
        break;
    // Done once a leap to a curve or a point ends; the sneak it led to is left for standing.
    case PLAYER_COMMAND_WAIT_LEAP_END:
        if (player->state == PLAYER_STATE_AIR
            && (player->subState == PLAYER_SUBSTATE_LEAP_TO_CURVE || player->subState == PLAYER_SUBSTATE_LEAP_TO_POINT)) {
            done = 0;
        } else if (player->state == PLAYER_STATE_CONTEXT
            && (player->contextMode == PLAYER_CONTEXT_MODE_SNEAK || player->contextMode == PLAYER_CONTEXT_MODE_SNEAK_REVERSED)) {
            SetPlayerState(player, PLAYER_STATE_STAND, PLAYER_SUBSTATE_NONE);
            done = 1;
        } else {
            done = 1;
        }
        break;
    }
    return done;
}

// Moves the queue on: starts the first command when none has started, then the next one while the
// current one is done or is not waited for, and drops the pending command once it is done.
void AdvancePlayerCommandQueue(PlayerCommandQueue* self)
{
    if (self->commandIndex < 0 && self->commandCount > 0) {
        StartNextPlayerCommand(self);
    }
    while (self->commandIndex < self->commandCount) {
        PlayerCommand* command = &self->commands[self->commandIndex];
        if (!command->noWait && !IsPlayerCommandDone(self, command)) {
            break;
        }
        StartNextPlayerCommand(self);
    }
    if (self->pendingCommand && IsPlayerCommandDone(self, self->pendingCommand)) {
        self->pendingCommand = NULL;
    }
}

// Each frame while the player is bound to the queue and not hurt, fakes the pad input that carries out the
// pending command: the stick toward the node (or along a rail or a climb curve toward the goal),
// Circle held while he is in a context move (on a walk, only in a sneak), and for a jump the leap to the
// node once he has been in the air long enough.
void DrivePlayerFromCommandQueue(PlayerCommandQueue* self, PadRecord* pad)
{
    PlayerCommand* command = self->pendingCommand;
    Player* player = self->player;
    // Nothing pending: no stick, but keep holding Circle in a context move.
    if (!command) {
        player->stickLevel = 0.0f;
        if (player->state == PLAYER_STATE_CONTEXT) {
            pad->buttons |= PAD_BUTTON_CIRCLE;
        }
        return;
    }
    BaseObject* node = FindFirstObjectById(player->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                           command->id, self->lastFoundObject);
    switch (command->kind) {
    // Waiting: face the way the node does, stand still.
    case PLAYER_COMMAND_WAIT:
        if (node) {
            f32 heading;
            GetNodeAnchorAndHeading(self, node, NULL, &heading);
            player->stickHeading = player->heading = heading;
        }
        player->stickLevel = 0.0f;
        if (player->state == PLAYER_STATE_CONTEXT) {
            pad->buttons |= PAD_BUTTON_CIRCLE;
        }
        return;
    // Jumping: once falling or double jumping long enough, leap to a node the player can
    // take; the double jump at the top when asked.
    case PLAYER_COMMAND_JUMP:
        if (player->state == PLAYER_STATE_AIR && node
            && ((player->subState == PLAYER_SUBSTATE_FALL
                 && g_commandFallLeapDelay < g_gameClock.time - player->subStateStartTime)
                || (player->subState == PLAYER_SUBSTATE_DOUBLE_JUMP
                    && g_commandDoubleJumpLeapDelay < g_gameClock.time - player->subStateStartTime))
            && (IsObjectOfKind(node, CLASS_SPIRE_POINT) || IsObjectOfKind(node, CLASS_RAIL)
                || IsObjectOfKind(node, CLASS_SNEAK_CURVE) || IsObjectOfKind(node, CLASS_SNEAK_POINT)
                || IsObjectOfKind(node, CLASS_CLIMBABLE) || IsObjectOfKind(node, CLASS_HOOK_SPOT))) {
            SetPlayerState(player, PLAYER_STATE_AIR, ChoosePlayerLeapTarget(player, node));
        }
        if (command->value == COMMAND_JUMP_DOUBLE && player->subState == PLAYER_SUBSTATE_FALL
            && player->canDoubleJump != 0) {
            SetPlayerState(player, PLAYER_STATE_AIR, PLAYER_SUBSTATE_DOUBLE_JUMP);
        }
        player->stickLevel = 0.0f;
        return;
    // Walking: on a rail, push along it toward the goal (the shorter way round on a closed one);
    // otherwise straight at the node. A sneak holds Circle.
    case PLAYER_COMMAND_WALK_TO_NODE:
        if (node) {
            if (player->state == PLAYER_STATE_CONTEXT && player->contextMode == PLAYER_CONTEXT_MODE_RAIL) {
                Rail* rail = player->rail;
                PathCurve* curve = rail->curve;
                PlacedObject* frame = rail->parent;
                Vec4 pos;
                Vec4 dir;
                Vec4 worldPos;
                Vec4 worldDir;
                if (curve->vt->sampleAtTime) {
                    curve->vt->sampleAtTime(curve, player->railTime, &pos, &dir);
                }
                TransformPointBetweenFrames(frame, NULL, &pos, &worldPos);
                TransformDirectionBetweenFrames(frame, NULL, &dir, &worldDir);
                worldDir.z = 0.0f;
                Vu0::Set(worldDir, Vu0::NormalizeOr(Vu0::Q(worldDir), Vu0::Q(g_unitXVector)));
                player->stickHeading = ArctangentOfRatio(worldDir.y, worldDir.x);
                // Turn back when the goal is behind (on a closed rail, when the way back is shorter).
                s32 turnBack = 0;
                curve = player->rail->curve;
                if (curve->wrap != 0) {
                    f32 backward;
                    f32 forward;
                    if (self->railGoalTime < player->railTime) {
                        backward = player->railTime - self->railGoalTime;
                        forward = curve->vt->endTime(curve) + self->railGoalTime - player->railTime;
                    } else {
                        forward = self->railGoalTime - player->railTime;
                        backward = curve->vt->endTime(curve) + player->railTime - self->railGoalTime;
                    }
                    if (backward < forward) {
                        turnBack = 1;
                    }
                } else if (self->railGoalTime < player->railTime) {
                    turnBack = 1;
                }
                if (turnBack) {
                    player->stickHeading = WrapAngle(player->stickHeading + PI);
                }
            } else {
                Vec4 pos;
                Vec4 toNode;
                GetNodeAnchorAndHeading(self, node, &pos, NULL);
                Vu0::Q(toNode) = Vu0::Sub(Vu0::Q(pos), Vu0::Q(player->worldPos));
                player->stickHeading = ArctangentOfRatio(toNode.y, toNode.x);
            }
        }
        player->stickLevel = fabsf(command->valueF);
        if (player->state == PLAYER_STATE_CONTEXT && player->contextMode < PLAYER_CONTEXT_MODE_BARREL
            && player->contextMode >= PLAYER_CONTEXT_MODE_SNEAK) {
            pad->buttons |= PAD_BUTTON_CIRCLE;
        }
        return;
    // Along a climb curve: the stick points the way the curve runs on screen, from a point behind
    // the player to one ahead, or the other way when the goal is behind.
    case PLAYER_COMMAND_FOLLOW_CLIMB_CURVE: {
        Vec4 ahead;
        Vec4 behind;
        Vec4 aheadOnScreen;
        Vec4 behindOnScreen;
        Vec4 screenDir;
        PathCurve* curve = player->climbable->curve;
        if (curve->vt->sampleAtLength) {
            curve->vt->sampleAtLength(curve, player->climbPos + g_climbProbeDistance, &ahead, NULL);
            curve = player->climbable->curve;
            if (curve->vt->sampleAtLength) {
                curve->vt->sampleAtLength(curve, player->climbPos - g_climbProbeDistance, &behind, NULL);
            }
        }
        TransformPointBetweenFrames(player->climbable->parent, NULL, &ahead, &ahead);
        TransformPointBetweenFrames(player->climbable->parent, NULL, &behind, &behind);
        ProjectPointToCamera(g_camera, &ahead, &aheadOnScreen);
        ProjectPointToCamera(g_camera, &behind, &behindOnScreen);
        Vu0::Q(screenDir) = Vu0::Sub(Vu0::Q(aheadOnScreen), Vu0::Q(behindOnScreen));
        screenDir.z = 0.0f;
        Vu0::Set(screenDir, Vu0::NormalizeOr(Vu0::Q(screenDir), Vu0::Q(g_unitYVector)));
        player->stickHeading = ArctangentOfRatio(screenDir.y, screenDir.x);
        pad->stickX = screenDir.x;
        pad->stickY = screenDir.y;
        s32 turnBack = 0;
        curve = player->climbable->curve;
        if (curve->wrap != 0) {
            f32 backward;
            f32 forward;
            if (self->climbGoalLength < player->climbPos) {
                backward = player->climbPos - self->climbGoalLength;
                forward = curve->vt->endLength(curve) + self->climbGoalLength - player->climbPos;
            } else {
                forward = self->climbGoalLength - player->climbPos;
                backward = curve->vt->endLength(curve) + player->climbPos - self->climbGoalLength;
            }
            if (backward < forward) {
                turnBack = 1;
            }
        } else if (self->climbGoalLength < player->climbPos) {
            turnBack = 1;
        }
        if (turnBack) {
            player->stickHeading = WrapAngle(player->stickHeading + PI);
            pad->stickX = -pad->stickX;
            pad->stickY = -pad->stickY;
        }
        player->stickLevel = 1.0f;
        return;
    }
    }
}

// Advances the queue. Returns whether it has commands left.
s32 IsPlayerCommandQueueRunning(PlayerCommandQueue* self)
{
    AdvancePlayerCommandQueue(self);
    return self->commandCount > 0 && self->commandIndex < self->commandCount;
}

// Unbinds the queue if it is bound, and empties it.
void ResetPlayerCommandQueue(PlayerCommandQueue* self)
{
    if (self->player) {
        UnbindPlayerCommandQueue(self);
    }
    self->commandIndex = 0;
    self->commandCount = 0;
}

// Has the queue drive the player, from its first command on.
void BindPlayerCommandQueue(PlayerCommandQueue* self, Player* player)
{
    player->commandQueue = self;
    self->player = player;
    self->commandIndex = -1;
    TriggerScriptEvent(self, SCRIPT_EVENT_COMMANDS_BOUND, 0, NULL);
    if (self->takesPad != 0) {
        SetPadSelectFlags(PAD_SELECT_PLAYER_COMMANDS);
        AcquirePadSelectFlag(self->world);
    }
}

// Lets go of the player and undoes what the commands left in force: the forced camera zone, the look
// target, the animation and the clock's speed.
void UnbindPlayerCommandQueue(PlayerCommandQueue* self)
{
    if (!self->player) {
        return;
    }
    SetCommandQueueCameraZone(self, NULL);
    SetCommandQueueLookTarget(self, NULL);
    if (self->animationPlayer) {
        StopAnimationPlayer(self->animationPlayer);
        self->animationPlayer = NULL;
    }
    SetGameClockScale(1.0f);
    self->commandIndex = self->commandCount;
    self->lastFoundObject = NULL;
    self->pendingCommand = NULL;
    self->player->commandQueue = NULL;
    self->player = NULL;
    TriggerScriptEvent(self, SCRIPT_EVENT_COMMANDS_UNBOUND, 0, NULL);
    if (self->takesPad != 0) {
        ClearPadSelectFlags(PAD_SELECT_PLAYER_COMMANDS);
        ReleasePadSelectFlag(self->world);
    }
}

// The command AddPlayerCommand returns once the queue is full, so that the caller has one to fill in.
static PlayerCommand g_overflowCommand;

// Adds a command at the end of the queue and returns it for its values to be filled in. Once the queue is
// full, the command returned is not in it.
PlayerCommand* AddPlayerCommand(PlayerCommandQueue* queue, s32 kind, s32 id, s32 noWait)
{
    if (queue->commandCount >= PLAYER_COMMAND_QUEUE_CAPACITY) {
        return &g_overflowCommand;
    }
    PlayerCommand* command = &queue->commands[queue->commandCount++];
    FillMemory(command, 0, sizeof(PlayerCommand));
    command->kind = kind;
    command->id = id;
    command->noWait = noWait;
    return command;
}

// The functions scripts add commands with, one for each PlayerCommandKind.

// Remembers the object with the id: the next commands' ids are looked up near it.
PlayerCommand* AddFindObjectCommand(PlayerCommandQueue* self, s32 id)
{
    return AddPlayerCommand(self, PLAYER_COMMAND_FIND_OBJECT, id, 1);
}

// Puts the player at the arrival point or node with the id.
PlayerCommand* AddPlaceCommand(PlayerCommandQueue* self, s32 id)
{
    return AddPlayerCommand(self, PLAYER_COMMAND_PLACE, id, 1);
}

// Holds the camera's look on the node with the id.
PlayerCommand* AddLookAtNodeCommand(PlayerCommandQueue* self, s32 id)
{
    return AddPlayerCommand(self, PLAYER_COMMAND_LOOK_AT_NODE, id, 1);
}

// Sends SCRIPT_EVENT_COMMAND_SIGNAL with the value.
void AddScriptEventCommand(PlayerCommandQueue* self, s32 value)
{
    PlayerCommand* command = AddPlayerCommand(self, PLAYER_COMMAND_SCRIPT_EVENT, OBJECT_ID_NONE, 1);
    command->value = value;
}

// Forces the camera zone with the id on.
PlayerCommand* AddForceCameraZoneCommand(PlayerCommandQueue* self, s32 id)
{
    return AddPlayerCommand(self, PLAYER_COMMAND_FORCE_CAMERA_ZONE, id, 1);
}

// Waits the given time, facing the way the node with the id does.
void AddWaitCommand(PlayerCommandQueue* self, s32 id, f32 seconds)
{
    PlayerCommand* command = AddPlayerCommand(self, PLAYER_COMMAND_WAIT, id, 0);
    command->valueF = seconds;
}

// Plays the animation with the id.
PlayerCommand* AddPlayAnimationCommand(PlayerCommandQueue* self, s32 id, s32 noWait)
{
    return AddPlayerCommand(self, PLAYER_COMMAND_PLAY_ANIMATION, id, noWait);
}

// Jumps onto the node with the id (jump: CommandJumpKind).
void AddJumpCommand(PlayerCommandQueue* self, s32 id, s32 jump, s32 landHard, s32 noWait)
{
    PlayerCommand* command = AddPlayerCommand(self, PLAYER_COMMAND_JUMP, id, noWait);
    command->value = jump;
    command->landHard = landHard;
}

// Walks to the node with the id at the given stick level.
void AddWalkToNodeCommand(PlayerCommandQueue* self, s32 id, s32 noWait, f32 stickLevel)
{
    PlayerCommand* command = AddPlayerCommand(self, PLAYER_COMMAND_WALK_TO_NODE, id, noWait);
    command->valueF = stickLevel;
}

// Climbs along the player's climbable toward the node with the id. The stick level is unused: he
// climbs at full stick.
void AddFollowClimbCurveCommand(PlayerCommandQueue* self, s32 id, s32 noWait, f32 stickLevel)
{
    PlayerCommand* command = AddPlayerCommand(self, PLAYER_COMMAND_FOLLOW_CLIMB_CURVE, id, noWait);
    command->valueF = stickLevel;
}

// Makes a move (CommandMove).
void AddMoveCommand(PlayerCommandQueue* self, s32 id, s32 move, s32 noWait)
{
    PlayerCommand* command = AddPlayerCommand(self, PLAYER_COMMAND_MOVE, id, noWait);
    command->value = move;
}

// Sets the game clock's speed.
void AddClockScaleCommand(PlayerCommandQueue* self, f32 scale)
{
    PlayerCommand* command = AddPlayerCommand(self, PLAYER_COMMAND_CLOCK_SCALE, OBJECT_ID_NONE, 1);
    command->valueF = scale;
}

// Waits for the player's leap to a curve or a point to end.
PlayerCommand* AddWaitLeapEndCommand(PlayerCommandQueue* self)
{
    return AddPlayerCommand(self, PLAYER_COMMAND_WAIT_LEAP_END, OBJECT_ID_NONE, 0);
}
