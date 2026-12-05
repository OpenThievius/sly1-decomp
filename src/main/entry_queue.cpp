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

// The entry queue (class 0x8F): its set-up, the functions that start, advance, bind and fill it,
// and the script commands that add entries. Its .rodata (0x24B000-0x24B054) is the jump tables
// of StartNextQueueEntry and CheckQueueEntryDone; its .data (0x263E34-0x263E48) the five floats its VU0
// functions read; its .bss the spare entry g_queueOverflowEntry.
f32 D_00263E34 = -200.0f;
f32 g_queueGoalReachDistance = 25.0f;
f32 g_queuePathReachTolerance = 15.0f;
f32 g_entrySubState2Delay = 0.200000003f;
f32 g_entrySubState3Delay = 0.5f;

// Initialises the object, allocates the entry buffer (0xA00 bytes, 0x80 entries) and sets flag68.
void InitEntryQueue(EntryQueue* self)
{
    InitObject(self);
    self->buffer = AllocateFrontMemory(0xA00);
    self->flag68 = 1;
}

// Gives the world position and heading of a node object of a queue entry: for kinds 0x7E, 0x73,
// 0x6E (a point on a path curve nearest the player) and 2 from the object, otherwise (or with no
// object) the player's own position 75 units down and its heading. Either output may be 0.
void GetNodeAnchorAndHeading(EntryQueue* self, BaseObject* node, Vec4* out, f32* heading)
{
    Vec4 v;
    Vec4 a;
    Vec4 b;
    Vec4 c;
    Player* player = (Player*)self->player;
    f32 angle;

    if (node == 0)
    {
        goto tail;
    }
    // A marker (0x7E): its world position, the player's heading.
    if (IsObjectOfKind(node, 0x7E))
    {
        ConvertPositionToWorld(node, &v);
        angle = player->heading;
    }
    // A frame object (0x73): its position and the heading of its x axis.
    else if (IsObjectOfKind(node, 0x73))
    {
        GetObjectWorldPosition(node, &v);
        GetObjectWorldRotation(node, (Mat3*)&a);
        angle = ArctangentOfRatio(a.y, a.x);
    }
    // A path curve (0x6E): the point nearest the player and the heading along the curve there.
    else if (IsObjectOfKind(node, 0x6E))
    {
        TransformPointBetweenFrames(0, (PlacedObject*)node->parent, &player->pos, &a);
        {
            PathCurve* curve = ((PathCurveObject*)node)->curve;
            void (*fn)(PathCurve*, Vec4*, VectorConstraint*, Vec4*, Vec4*, f32*, f32*) = curve->vt->findNearestPoint;
            if (fn)
            {
                fn(curve, &a, 0, &a, &b, 0, 0);
            }
        }
        TransformPointBetweenFrames((PlacedObject*)node->parent, 0, &a, &v);
        TransformDirectionBetweenFrames((PlacedObject*)node->parent, 0, &b, &c);
        angle = ArctangentOfRatio(c.y, c.x);
    }
    // A placed object: its position and the heading of its world x axis.
    else if (IsObjectOfKind(node, 2))
    {
        v = ((PlacedObject*)node)->worldPos;
        angle = ArctangentOfRatio(((f32*)node)[0x114 / 4], ((f32*)node)[0x110 / 4]);
    }
    else
    {
    tail:
        v = player->pos;
        v.z -= 75.0f;
        angle = player->heading;
    }
    if (out)
    {
        *out = v;
    }
    if (heading)
    {
        *heading = angle;
    }
}

// Ends any current aim at a node (the player keeps the aim's offset from his position as the
// pose offset, eased to zero) and, when target is given, makes the player hold his focus on the
// node's anchor, 125 units above it.
void SetEntryQueueTargetNode(EntryQueue* self, BaseObject* target)
{
    Player* p = (Player*)self->player;
    if (self->aimTarget != 0) {
        Vu0::Q(p->poseOffset) = Vu0::Sub(Vu0::Q(p->focusPoint), Vu0::Q(p->pos));
        p->holdFocus = 0;
        p->poseOffset.z = 0.0f;
        self->aimTarget = 0;
    }
    if (target != 0) {
        p->holdFocus = 1;
        GetNodeAnchorAndHeading(self, target, &p->focusPoint, 0);
        p->focusPoint.z += 125.0f;
        p->poseOffset = g_zeroVector;
        self->aimTarget = target;
    }
}

// Releases the on/off object the queue was forcing (back to no forced state, restarting it if the
// queue had set it up) and, if next is given, takes it over, forced to state 1 with the player as
// its switched collider.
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
        s32 isNull = IsObjectAttached(next) == 0;
        self->startedForced = isNull;
        if (isNull != 0) {
            next->desc->addToParent(next);
        }
        next->switchedCollider = self->player;
        SetOnOffObjectForcedState(next, 1);
    }
}

// Moves an entry queue (a scripted sequence that drives the player) to its next entry and starts
// it by kind: 0 remembers the object, 1 puts the player at an arrival point or node, 4 waits, 5
// starts a jump, 6 and 7 walk toward a node or along a path curve. Most set pendingEntry for
// DrivePlayerFromEntryQueue and CheckQueueEntryDone to carry on.
void StartNextQueueEntry(EntryQueue* self)
{
    // The next entry, and the object it names (looked up from the last one remembered).
    s32 n = self->entryIndex + 1;
    self->entryIndex = n;
    if (n >= self->entryCount) {
        return;
    }
    QueueEntry* e = &((QueueEntry*)self->buffer)[n];
    Player* p = (Player*)self->player;
    BaseObject* obj = (BaseObject*)FindFirstObjectById(self->world, 0x104, e->id, self->lastFoundObject);
    switch (e->kind) {
    // Remember the object for the entries that follow.
    case 0:
        self->lastFoundObject = obj;
        break;
    // Put the player at an arrival point, or standing (falling) at the node facing its heading.
    case 1: {
        Vec4 pos;
        Mat3 rot;
        f32 heading;
        if (obj != 0 && IsObjectOfKind(obj, 0x74)) {
            PlaceAtArrivalPoint((TransformSet*)obj);
            goto done;
        }
        GetNodeAnchorAndHeading(self, obj, &pos, &heading);
        p->groundContactPoint = pos;
        pos.z += 75.0f;
        p->focusPoint = pos;
        p->desc02()->setPosition(p, &pos);
        p->heading = heading;
        BuildAxisAngleMatrix(&g_unitZVector, heading, &rot);
        p->desc02()->setRotation(p, &rot);
        p->desc02()->setVelocity(p, (Vec4*)&g_zeroVector);
        p->desc02()->setSpin(p, (Vec4*)&g_zeroVector);
        SetPlayerState(p, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
        p->groundContact = 0;
        self->pendingEntry = 0;
        break;
    }
    // Walk to the node; a node of a kind the player attaches to is taken at once
    // (ChooseNearbyPlayerTarget).
    case 6: {
        self->pendingEntry = e;
        if (obj == 0) {
            break;
        }
        if (IsObjectOfKind(obj, 0x7F) || IsObjectOfKind(obj, 0x6F) || IsObjectOfKind(obj, 0x3A)
            || IsObjectOfKind(obj, 0x70) || IsObjectOfKind(obj, 0x76)) {
            s32 t = ChooseNearbyPlayerTarget(p, obj, &p->contextMode);
            if (t != -1) {
                SetPlayerState(p, PLAYER_STATE_CONTEXT, t);
            }
        }
        if (p->state == PLAYER_STATE_CONTEXT && p->contextMode == PLAYER_CONTEXT_MODE_RAIL) {
            Vec4 pos;
            GetNodeAnchorAndHeading(self, obj, &pos, 0);
            TransformPointBetweenFrames(0, (PlacedObject*)p->targetTrack->parent, &pos, &pos);
            PathCurve* d = p->targetTrack->curve;
            if (d->vt->findNearestPoint == 0) {
                break;
            }
            d->vt->findNearestPoint(d, &pos, 0, 0, 0, &self->targetTrackPos, 0);
        }
        goto done;
    }
    // Move along the player's aim curve to the point nearest the node.
    case 7: {
        Vec4 pos;
        self->pendingEntry = e;
        GetNodeAnchorAndHeading(self, obj, &pos, 0);
        TransformPointBetweenFrames(0, (PlacedObject*)p->aimCurve->parent, &pos, &pos);
        PathCurve* d = p->aimCurve->curve;
        if (d->vt->findNearestPoint == 0) {
            break;
        }
        d->vt->findNearestPoint(d, &pos, 0, 0, 0, 0, &self->targetPathPos);
        goto done;
    }
    // Wait (the time is checked in CheckQueueEntryDone).
    case 4:
        if (obj != 0) {
            self->pendingEntry = e;
            break;
        }
        goto done;
    // Jump to the node: from the current velocity (0), a fresh jump (1) or a double jump (2), aimed
    // so as to land on the node where it will be.
    case 5: {
        Vec4 start;
        Vec4 vel;
        Vec4 goal;
        Vec4 drift;
        f32 rise;
        self->pendingEntry = e;
        s32 sub = e->value != 0 ? 0 : 2;
        if (obj == 0) {
            SetPlayerState(p, PLAYER_STATE_AIR, sub);
            goto done;
        }
        start = p->pos;
        rise = 0.0f;
        p->jumpKind = 0;
        switch (p->state) {
        case 1:
            p->jumpKind = 2;
            break;
        case 3:
        case 7:
            p->jumpKind = 1;
            break;
        case 8:
            p->jumpKind = 4;
            break;
        }
        switch (e->value) {
        case 0:
            vel = p->velocity;
            break;
        case 1:
            ComputePlayerJumpVelocity(p, &vel);
            break;
        case 2: {
            ComputePlayerJumpVelocity(p, &vel);
            rise = -vel.z / p->gravity.z;
            Vu0::Q(goal) = Vu0::MulAddX(Vu0::Q(vel), Vu0::Q(p->gravity), Vu0::Scalar(rise));
            u128 h = Vu0::Scalar(rise * 0.5f);
            Vu0::Q(start) = Vu0::MulAddX2(Vu0::Q(start), Vu0::Q(vel), h, Vu0::Q(goal), h);
            drift = p->velocity;
            p->velocity = goal;
            ComputeUpwardBoostVelocityUnitSlope(p, &vel);
            p->velocity = drift;
            break;
        }
        default:
            break;
        }
        GetNodeAnchorAndHeading(self, obj, &goal, 0);
        ComputeObjectMotionInFrame((PlacedObject*)obj->parent, 0, &goal, &drift, 0, 0, 0);
        Vu0::Q(goal) = Vu0::MulAddX(Vu0::Vec::Of(goal), Vu0::Vec::Of(drift), Vu0::Vec::Scalar(rise)).q;
        if (IsObjectOfKind(obj, 0x76)) {
            goal.z += D_00263E34;
        }
        f32 left;
        if (SolveArrivalTimeAtHeight(p, &start, &vel, &goal, &drift, &left)) {
            SetPlayerState(p, PLAYER_STATE_AIR, sub);
            Vu0::Q(goal) = Vu0::MulAddX(Vu0::Q(goal), Vu0::Q(drift), Vu0::Scalar(left));
            Vec4 v;
            Vu0::Set(v, Vu0::DivX(Vu0::Sub(Vu0::Q(goal), Vu0::Q(p->pos)), Vu0::Scalar(left + rise)));
            v.z = p->velocity.z;
            p->desc02()->setVelocity(p, &v);
            Vec4 d;
            Vu0::Q(d) = Vu0::Sub(Vu0::Q(goal), Vu0::Q(p->pos));
            f32 h = ArctangentOfRatio(d.y, d.x);
            p->heading = h;
            p->stickHeading = h;
        }
        p->landHard = e->landHard;
        break;
    }
    // Play an animation, waited for unless the entry runs on.
    case 9: {
        void* player;
        if (obj == 0 || !IsObjectOfKind(obj, 0x83)) {
            break;
        }
        CreateAnimationPlayerWithoutPresetTargets((Animation*)obj, 0, 0.0f, 1.0f, 0, (AnimationPlayer**)&player);
        if (e->state != 0) {
            goto done;
        }
        self->animationPlayer = player;
        break;
    }
    // Make the player look at the node.
    case 10:
        SetEntryQueueTargetNode(self, obj);
        goto done;
    // A move: cane attack (2), jump attack (4) or dive (8).
    case 8:
        switch (e->value) {
        case 2:
            SetPlayerCaneMode(p, PLAYER_CANE_MODE_ATTACK);
            goto done;
        case 4:
            SetPlayerState(p, PLAYER_STATE_AIR, PLAYER_SUBSTATE_JUMP_ATTACK);
            goto done;
        case 8:
            SetPlayerState(p, PLAYER_STATE_DIVE, PLAYER_SUBSTATE_DIVE);
            goto done;
        }
        goto done;
    // Script event 0x18 with the entry's value.
    case 2: {
        s32* eventArg = &e->value;
        TriggerScriptEvent(self, 0x18, 1, &eventArg);
        goto done;
    }
    // Take over an on/off object.
    case 3:
        if (obj != 0 && !IsObjectOfKind(obj, 0x63)) {
            obj = 0;
        }
        ReplaceQueueOnOffObject(self, (OnOffObject*)obj);
        goto done;
    // Set the game clock's speed.
    case 11:
        SetGameClockScale(e->valueF);
        break;
    }
done:
    self->entryStartTime = g_gameTime;
}

// Tells whether the running entry has finished: kind 4 when its time has passed, 5 when the
// player left state 2, 6 when the player is near the node, 7 when its path position is near the
// target, 8 by the player's aim mode or state, 9 when the entry's animation has ended, 12 when
// the jump sub state ended. Other kinds are done at once.
s32 CheckQueueEntryDone(EntryQueue* self, QueueEntry* e)
{
    s32 done;
    Player* pl = (Player*)self->player;
    void* obj = FindFirstObjectById(pl->world, 0x104, e->id, self->lastFoundObject);
    switch (e->kind) {
    default:
        done = 1;
        break;
    // Waiting: the entry's time has passed.
    case 4:
        done = e->valueF < g_gameTime - self->entryStartTime;
        break;
    // Jumping: the player has left the air.
    case 5:
        done = pl->state != 2;
        break;
    // Walking: the player is within reach of the node.
    case 6: {
        if (obj == 0) {
            done = 1;
            break;
        }
        Vec4 pos;
        GetNodeAnchorAndHeading(self, (BaseObject*)obj, &pos, 0);
        Vu0::Vec gap = Vu0::Sub(Vu0::Vec::Of(pl->worldPos), Vu0::Vec::Of(pos));
        done = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(gap, gap))) < g_queueGoalReachDistance;
        break;
    }
    // Along the aim curve: the target position is reached.
    case 7:
        done = __builtin_fabsf(pl->pathPos - self->targetPathPos) < g_queuePathReachTolerance;
        break;
    // An animation: it has stopped.
    case 9: {
        void* p = self->animationPlayer;
        done = p == 0 || ((f32*)p)[6] == 0.0f;
        if (done && p != 0) {
            StopAnimationPlayer((AnimationPlayer*)p);
            self->animationPlayer = 0;
        }
        break;
    }
    case 8:
        switch (e->value) {
        case 2:
            done = pl->caneMode == PLAYER_CANE_MODE_NONE;
            break;
        case 4:
            done = pl->state != 2;
            break;
        case 8:
            done = pl->state != 10;
            break;
        default:
            done = 1;
            break;
        }
        break;
    // Done once air sub states 12 and 13 end; a context mode below the barrel is left for standing.
    case 12:
        if (pl->state == 2 && (u32)(pl->subState - 12) < 2) {
            done = 0;
        } else if (pl->state == PLAYER_STATE_CONTEXT && (u32)pl->contextMode < PLAYER_CONTEXT_MODE_BARREL) {
            SetPlayerState(pl, PLAYER_STATE_STAND, PLAYER_SUBSTATE_NONE);
            done = 1;
        } else {
            done = 1;
        }
        break;
    }
    return done;
}

// Moves the queue on: starts the first entry when none has started, then keeps starting the next
// entry while the current one is done, and drops the pending entry once it is done.
void AdvanceEntryQueue(EntryQueue* self)
{
    if (self->entryIndex < 0 && self->entryCount > 0)
        StartNextQueueEntry(self);
    while (self->entryIndex < self->entryCount) {
        QueueEntry* entry = &((QueueEntry*)self->buffer)[self->entryIndex];
        if (entry->state == 0 && !CheckQueueEntryDone(self, entry))
            break;
        StartNextQueueEntry(self);
    }
    if (self->pendingEntry && CheckQueueEntryDone(self, (QueueEntry*)self->pendingEntry))
        self->pendingEntry = 0;
}

// Per-frame, fakes the pad input the player reads while an entry runs: sets the stick heading
// toward the node (or along the path curve in the direction of the target position) and its level
// from the entry's value, presses the button bit 0x20 where the state asks for it, and for kind 5
// triggers a target jump once the player has been in its sub state long enough.
void DrivePlayerFromEntryQueue(EntryQueue* self, PadRecord* pad)
{
    Vec4 a;
    Vec4 b;
    Vec4 c;
    Vec4 d;
    Vec4 dir;
    f32 heading;
    QueueEntry* e = (QueueEntry*)self->pendingEntry;
    Player* p = (Player*)self->player;
    // No entry running: no stick, but keep pressing 0x20 in state 6.
    if (e == 0) {
        p->stickLevel = 0.0f;
        if (p->state == 6) {
            pad->buttons |= 0x20;
        }
        return;
    }
    {
        BaseObject* o = (BaseObject*)FindFirstObjectById(p->world, 0x104, e->id, self->lastFoundObject);
        switch (e->kind) {
        // Waiting: face the node, stand still.
        case 4:
            if (o != 0) {
                GetNodeAnchorAndHeading(self, o, 0, &heading);
                p->stickHeading = p->heading = heading;
            }
            p->stickLevel = 0.0f;
            if (p->state == 6) {
                pad->buttons |= 0x20;
            }
            return;
        // Jumping: once in the air long enough, aim at the node's target; a double jump when asked.
        case 5:
            if (p->state == 2 && o != 0) {
                if ((p->subState == 2 && g_entrySubState2Delay < g_gameTime - p->subStateStartTime) || (p->subState == 3 && g_entrySubState3Delay < g_gameTime - p->subStateStartTime)) {
                    if (IsObjectOfKind(o, 0x81) || IsObjectOfKind(o, 0x71) || IsObjectOfKind(o, 0x6F) || IsObjectOfKind(o, 0x7F) || IsObjectOfKind(o, 0x70) || IsObjectOfKind(o, 0x76)) {
                        SetPlayerState(p, 2, ChoosePlayerTargetByCost(p, o));
                    }
                }
            }
            if (e->value == 2 && p->subState == 2 && p->canDoubleJump != 0) {
                SetPlayerState(p, PLAYER_STATE_AIR, PLAYER_SUBSTATE_DOUBLE_JUMP);
            }
            p->stickLevel = 0.0f;
            return;
        // Walking: on a rail, push along it toward the target position (the shorter way round on
        // a closed one); otherwise straight at the node.
        case 6:
            if (o != 0) {
                if (p->state == PLAYER_STATE_CONTEXT && p->contextMode == PLAYER_CONTEXT_MODE_RAIL) {
                    Rail* r = p->targetTrack;
                    PathCurve* s = r->curve;
                    BaseObject* frame = r->parent;
                    if (s->vt->sampleAtTime != 0) {
                        s->vt->sampleAtTime(s, p->trackPos, &a, &b);
                    }
                    TransformPointBetweenFrames((PlacedObject*)frame, 0, &a, &c);
                    TransformDirectionBetweenFrames((PlacedObject*)frame, 0, &b, &d);
                    d.z = 0.0f;
                    Vu0::Set(d, Vu0::NormalizeOr(Vu0::Q(d), Vu0::Q(g_unitXVector)));
                    s32 flip = 0;
                    p->stickHeading = ArctangentOfRatio(d.y, d.x);
                    s = p->targetTrack->curve;
                    if (s->wrap != 0) {
                        f32 fwd;
                        f32 back;
                        if (self->targetTrackPos < p->trackPos) {
                            fwd = p->trackPos - self->targetTrackPos;
                            back = s->vt->endTime(s) + self->targetTrackPos - p->trackPos;
                        } else {
                            back = self->targetTrackPos - p->trackPos;
                            fwd = s->vt->endTime(s) + p->trackPos - self->targetTrackPos;
                        }
                        if (fwd < back) {
                            flip = 1;
                        }
                    } else if (self->targetTrackPos < p->trackPos) {
                        flip = 1;
                    }
                    if (flip) {
                        p->stickHeading = WrapAngle(p->stickHeading + 3.14159274f);
                    }
                } else {
                    GetNodeAnchorAndHeading(self, o, &a, 0);
                    Vu0::Q(b) = Vu0::Sub(Vu0::Q(a), Vu0::Q(p->worldPos));
                    p->stickHeading = ArctangentOfRatio(b.y, b.x);
                }
            }
            p->stickLevel = __builtin_fabsf(e->valueF);
            if (p->state == PLAYER_STATE_CONTEXT && p->contextMode < PLAYER_CONTEXT_MODE_BARREL && p->contextMode >= PLAYER_CONTEXT_MODE_SNEAK) {
                pad->buttons |= 0x20;
            }
            return;
        // Along the aim curve: the curve's direction on screen, toward the target position.
        case 7: {
            PathCurve* s = p->aimCurve->curve;
            if (s->vt->sampleAtLength != 0) {
                s->vt->sampleAtLength(s, p->pathPos + g_pathProbeDistance, &a, 0);
                s = p->aimCurve->curve;
                if (s->vt->sampleAtLength != 0) {
                    s->vt->sampleAtLength(s, p->pathPos - g_pathProbeDistance, &b, 0);
                }
            }
            TransformPointBetweenFrames((PlacedObject*)p->aimCurve->parent, 0, &a, &a);
            TransformPointBetweenFrames((PlacedObject*)p->aimCurve->parent, 0, &b, &b);
            ProjectPointToCamera(g_camera, &a, (f32*)&c);
            ProjectPointToCamera(g_camera, &b, (f32*)&d);
            Vu0::Q(dir) = Vu0::Sub(Vu0::Q(c), Vu0::Q(d));
            dir.z = 0.0f;
            Vu0::Set(dir, Vu0::NormalizeOr(Vu0::Q(dir), Vu0::Q(g_unitYVector)));
            s32 flip = 0;
            p->stickHeading = ArctangentOfRatio(dir.y, dir.x);
            pad->stickX = dir.x;
            pad->stickY = dir.y;
            s = p->aimCurve->curve;
            if (s->wrap != 0) {
                f32 fwd;
                f32 back;
                if (self->targetPathPos < p->pathPos) {
                    fwd = p->pathPos - self->targetPathPos;
                    back = s->vt->endLength(s) + self->targetPathPos - p->pathPos;
                } else {
                    back = self->targetPathPos - p->pathPos;
                    fwd = s->vt->endLength(s) + p->pathPos - self->targetPathPos;
                }
                if (fwd < back) {
                    flip = 1;
                }
            } else if (self->targetPathPos < p->pathPos) {
                flip = 1;
            }
            if (flip) {
                p->stickHeading = WrapAngle(p->stickHeading + 3.14159274f);
                pad->stickX = -pad->stickX;
                pad->stickY = -pad->stickY;
            }
            p->stickLevel = 1.0f;
            return;
        }
        }
    }
}

// Advances the queue and tells whether there are entries and not all have finished.
s32 IsEntryQueueRunning(EntryQueue* self)
{
    AdvanceEntryQueue(self);
    if (self->entryCount > 0) {
        return self->entryIndex < self->entryCount;
    }
    return 0;
}

// Unbinds the queue if it is bound, empties it and sets the index to 0.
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

// Connects the queue to the player: restarts it from the first entry, sends script event 0x17
// and, if flag68 is set, takes a pad select flag.
void BindEntryQueueToObject(EntryQueue* self, Player* player)
{
    player->entryQueue = self;
    self->player = player;
    self->entryIndex = -1;
    TriggerScriptEvent(self, 0x17, 0, 0);
    if (self->flag68 != 0) {
        SetPadSelectFlags(4);
        AcquirePadSelectFlag(self->world);
    }
}

// Detaches the queue from its player: releases the forced on/off object and the aim node, stops
// the animation player, restores the clock scale to 1, marks the queue as finished (script event
// 25) and releases the pad select flags if it took them.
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
        TriggerScriptEvent(self, 25, 0, 0);
        if (self->flag68 != 0) {
            ClearPadSelectFlags(4);
            ReleasePadSelectFlag(self->world);
        }
    }
}

// The entry AddQueueEntry hands out once the queue's 0x80 entries are used (0x14 bytes).
static u8 g_queueOverflowEntry[0x14];

// Adds an entry (0x14 bytes, cleared, with the kind, the object id and noWait) at the end of the queue's
// buffer and gives it back; once the 0x80 entries are used it hands out a spare entry instead.
void* AddQueueEntry(EntryQueue* pool, s32 kind, s32 id, s32 noWait)
{
    if (pool->entryCount >= 0x80) {
        return g_queueOverflowEntry;
    }
    s32 n = pool->entryCount;
    u8* e = (u8*)pool->buffer + n * 0x14;
    pool->entryCount = n + 1;
    FillMemory(e, 0, 0x14);
    s32* f = (s32*)e;
    f[0] = kind;
    f[1] = id;
    f[2] = noWait;
    return e;
}

// Adds a kind 0 entry, which remembers the object with the id; gives the entry back.
void* AddQueueEntryKind0(void* self, s32 id)
{
    return AddQueueEntry((EntryQueue*)self, 0, id, 1);
}

// Adds a kind 1 entry, which puts the player at the arrival point or node with the id; gives the entry
// back.
void* AddQueueEntryKind1(void* self, s32 id)
{
    return AddQueueEntry((EntryQueue*)self, 1, id, 1);
}

// Adds a kind 10 entry, which aims the player at the node with the id; gives the entry back.
void* AddQueueEntryKind10(void* self, s32 id)
{
    return AddQueueEntry((EntryQueue*)self, 10, id, 1);
}

// Adds a kind 2 entry, which sends script event 0x18 with the given value when it starts.
void AddQueueEntryKind2(void* self, s32 value)
{
    QueueEntry* o = (QueueEntry*)AddQueueEntry((EntryQueue*)self, 2, -1, 1);
    o->value = value;
}

// Adds a kind 3 entry, which forces the on/off object given on or off; gives the entry back.
void* AddQueueEntryKind3(void* self, s32 id)
{
    return AddQueueEntry((EntryQueue*)self, 3, id, 1);
}

// Adds a kind 4 entry, a wait whose time is the given float.
void AddQueueEntryKind4(void* self, s32 id, f32 time)
{
    QueueEntry* o = (QueueEntry*)AddQueueEntry((EntryQueue*)self, 4, id, 0);
    o->valueF = time;
}

// Adds a kind 9 entry, which plays the animation of the given object; gives the entry back.
void* AddQueueEntryKind9(EntryQueue* self, s32 id, s32 noWait)
{
    return AddQueueEntry(self, 9, id, noWait);
}

// Adds a kind 5 entry (a jump): how its velocity is taken (0 the player's, 1 a jump's, 2 a boosted
// jump's) and the player's landHard. With noWait set the queue does not wait for an entry to end
// (AdvanceEntryQueue).
void AddQueueEntryKind5(EntryQueue* self, s32 id, s32 velocityMode, s32 landHard, s32 noWait)
{
    QueueEntry* o = (QueueEntry*)AddQueueEntry(self, 5, id, noWait);
    o->value = velocityMode;
    o->landHard = landHard;
}

// Adds a kind 6 entry (walk toward a node) with a float value.
void AddQueueEntryKind6(EntryQueue* self, s32 id, s32 noWait, f32 value)
{
    QueueEntry* o = (QueueEntry*)AddQueueEntry(self, 6, id, noWait);
    o->valueF = value;
}

// Adds a kind 7 entry (walk along a path curve) with a float value.
void AddQueueEntryKind7(EntryQueue* self, s32 id, s32 noWait, f32 value)
{
    QueueEntry* o = (QueueEntry*)AddQueueEntry(self, 7, id, noWait);
    o->valueF = value;
}

// Adds a kind 8 entry, an action on the player chosen by action (2 aim mode 3, 4 state 2/7, 8
// state 0xA/0x1F).
void AddQueueEntryKind8(void* self, s32 id, s32 action, s32 noWait)
{
    QueueEntry* o = (QueueEntry*)AddQueueEntry((EntryQueue*)self, 8, id, noWait);
    o->value = action;
}

// Adds a kind 11 entry, which sets the game clock scale to the given float.
void AddQueueEntryKind11(void* self, f32 value)
{
    QueueEntry* o = (QueueEntry*)AddQueueEntry((EntryQueue*)self, 11, -1, 1);
    o->valueF = value;
}

// Adds a kind 12 entry, which waits for the player's jump sub state to end; gives the entry back
// as a number.
s32 AddQueueEntryKind12(void* self)
{
    return (s32)AddQueueEntry((EntryQueue*)self, 0xC, -1, 0);
}
