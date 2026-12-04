// SPDX-License-Identifier: CC0-1.0
// The file from 0x17B998 to 0x17D248: the entry queue, class 0x8F (include/entry_queue.h), and
// the adders of each kind of entry. Its name is ours, after the class.
#include "common.h"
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
struct BaseObject;

struct BaseObject;

struct TransformSet;

struct BaseObject;
struct TransformSet;


// The entry queue (class 0x8F): its set-up, the functions that start, advance, bind and fill it,
// and the script commands that add entries. Its .rodata (0x24B000-0x24B054) is the jump tables
// of func_0017BCD0 and func_0017C428; its .data (0x263E34-0x263E48) the five floats its VU0
// functions read; its .bss the spare entry D_002BE478.

f32 D_00263E34 = -200.0f;
f32 g_queueGoalReachDistance = 25.0f;
f32 g_queuePathReachTolerance = 15.0f;
f32 g_entrySubState2Delay = 0.200000003f;
f32 g_entrySubState3Delay = 0.5f;

void* AllocateFrontMemory(int size);

// Initialises the object, allocates the entry buffer (0xA00 bytes, 0x80 entries) and sets flag68.
void InitEntryQueue(EntryQueue* self)
{
    InitObject(self);
    self->buffer = AllocateFrontMemory(0xA00);
    self->flag68 = 1;
}

extern "C" f32 ArctangentOfRatio(f32 y, f32 x);

// Gives the world position and heading of a node object of a queue entry: for kinds 0x7E, 0x73,
// 0x6E (a point on a path curve nearest the player) and 2 from the object, otherwise (or with no
// object) the player's own position 75 units down and its heading. Either output may be 0.
void GetNodeAnchorAndHeading(EntryQueue* self, BaseObject* n, Vec4* out, f32* outf)
{
    Vec4 v;
    Vec4 a;
    Vec4 b;
    Vec4 c;
    Player* s1 = (Player*)self->player;
    f32 r;

    if (n == 0)
    {
        goto tail;
    }
    if (IsObjectOfKind(n, 0x7E))
    {
        ConvertPositionToWorld(n, &v);
        r = s1->heading;
    }
    else if (IsObjectOfKind(n, 0x73))
    {
        GetObjectWorldPosition(n, &v);
        GetObjectWorldRotation(n, (Mat3*)&a);
        r = ArctangentOfRatio(a.y, a.x);
    }
    else if (IsObjectOfKind(n, 0x6E))
    {
        TransformPointBetweenFrames(0, (PlacedObject*)n->parent, &s1->pos, &a);
        {
            PathCurve* curve = ((PathCurveObject*)n)->curve;
            void (*fn)(void*, Vec4*, s32, Vec4*, Vec4*, s32, s32) =
                (void (*)(void*, Vec4*, s32, Vec4*, Vec4*, s32, s32))curve->vt->m10;
            if (fn)
            {
                fn(curve, &a, 0, &a, &b, 0, 0);
            }
        }
        TransformPointBetweenFrames((PlacedObject*)n->parent, 0, &a, &v);
        TransformDirectionBetweenFrames((PlacedObject*)n->parent, 0, &b, &c);
        r = ArctangentOfRatio(c.y, c.x);
    }
    else if (IsObjectOfKind(n, 2))
    {
        v = ((PlacedObject*)n)->v140;
        r = ArctangentOfRatio(((f32*)n)[0x114 / 4], ((f32*)n)[0x110 / 4]);
    }
    else
    {
    tail:
        v = s1->pos;
        v.z -= 75.0f;
        r = s1->heading;
    }
    if (out)
    {
        *out = v;
    }
    if (outf)
    {
        *outf = r;
    }
}

// The part of the player func_0017BB78 aims: a position, a time, the aim and the mark it leaves.
struct Aim_0017BB78 {
    u8 pad0[0x100];
    Vec4 pos;              // 0x100
    u8 pad110[0x554 - 0x110];
    s32 targeting;          // 0x554
    u8 pad558[0x560 - 0x558];
    Vec4 aim;              // 0x560
    u8 pad570[0x2530 - 0x570];
    Vec4 mark;             // 0x2530
};

// Ends any current aim at a node (the player keeps its heading as the mark) and, when target is
// given, aims the player at the node's anchor, 125 units above it.
void SetEntryQueueTargetNode(EntryQueue* self, BaseObject* target)
{
    Aim_0017BB78* p = (Aim_0017BB78*)self->player;
    if (self->aimTarget != 0) {
        Vu0::Q(p->mark) = Vu0::Sub(Vu0::Q(p->aim), Vu0::Q(p->pos));
        p->targeting = 0;
        p->mark.z = 0.0f;
        self->aimTarget = 0;
    }
    if (target != 0) {
        p->targeting = 1;
        GetNodeAnchorAndHeading(self, target, &p->aim, 0);
        p->aim.z += 125.0f;
        p->mark = g_zeroVector;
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
            self->forcedOnOffObject->desc->m03(self->forcedOnOffObject);
        }
        self->forcedOnOffObject = 0;
    }
    if (next != 0) {
        self->forcedOnOffObject = next;
        s32 isNull = IsObjectAttached(next) == 0;
        self->startedForced = isNull;
        if (isNull != 0) {
            next->desc->m02(next);
        }
        next->switchedCollider = self->player;
        SetOnOffObjectForcedState(next, 1);
    }
}

// The holder a player keeps at f23BC and f2208 for a kind 6 or 7 entry: the frame its point is
// put in, and an object whose slot 10 takes the point.
struct QueueTargetDriver;
struct QueueTargetDriverVt {
    u8 pad00[0x28];
    void (*m0A)(QueueTargetDriver* self, Vec4* p, s32 a, s32 b, s32 c, void* d, void* e);    // 0x28
};
struct QueueTargetDriver {
    const QueueTargetDriverVt* vt;
};
struct QueueTargetHolder {
    u8 pad00[0x18];
    void* frame;            // 0x18
    u8 pad1C[0x34 - 0x1C];
    QueueTargetDriver* driver;  // 0x34
};

struct PlayerTargetState;
extern f32 g_gameTime;

// Moves an entry queue (a scripted sequence that drives the player) to its next entry and starts
// it by kind: 0 remembers the object, 1 puts the player at an arrival point or node, 4 waits, 5
// starts a jump, 6 and 7 walk toward a node or along a path curve. Most set pendingEntry for
// DrivePlayerFromEntryQueue and CheckQueueEntryDone to carry on.
void StartNextQueueEntry(EntryQueue* self)
{
    s32 n = self->entryIndex + 1;
    self->entryIndex = n;
    if (n >= self->entryCount) {
        return;
    }
    QueueEntry* e = &((QueueEntry*)self->buffer)[n];
    Player* p = (Player*)self->player;
    BaseObject* obj = (BaseObject*)FindFirstObjectById(self->world, 0x104, e->id, self->lastFoundObject);
    switch (e->kind) {
    case 0:
        self->lastFoundObject = obj;
        break;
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
        p->desc02()->m1D(p, &pos);
        p->heading = heading;
        BuildAxisAngleMatrix(&g_unitZVector, heading, &rot);
        p->desc02()->m1E(p, &rot);
        p->desc02()->m20(p, (Vec4*)&g_zeroVector);
        p->desc02()->m21(p, (Vec4*)&g_zeroVector);
        SetPlayerState(p, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
        p->groundContact = 0;
        self->pendingEntry = 0;
        break;
    }
    case 6: {
        self->pendingEntry = e;
        if (obj == 0) {
            break;
        }
        if (IsObjectOfKind(obj, 0x7F) || IsObjectOfKind(obj, 0x6F) || IsObjectOfKind(obj, 0x3A)
            || IsObjectOfKind(obj, 0x70) || IsObjectOfKind(obj, 0x76)) {
            s32 t = ChooseNearbyPlayerTarget((PlayerTargetState*)p, obj, &p->contextMode);
            if (t != -1) {
                SetPlayerState(p, PLAYER_STATE_CONTEXT, t);
            }
        }
        if (p->state == PLAYER_STATE_CONTEXT && p->contextMode == PLAYER_CONTEXT_MODE_RAIL) {
            Vec4 pos;
            GetNodeAnchorAndHeading(self, obj, &pos, 0);
            TransformPointBetweenFrames(0, (PlacedObject*)(((QueueTargetHolder*)p->targetTrack)->frame), &pos, &pos);
            QueueTargetDriver* d = ((QueueTargetHolder*)p->targetTrack)->driver;
            if (d->vt->m0A == 0) {
                break;
            }
            d->vt->m0A(d, &pos, 0, 0, 0, &self->targetTrackPos, 0);
        }
        goto done;
    }
    case 7: {
        Vec4 pos;
        self->pendingEntry = e;
        GetNodeAnchorAndHeading(self, obj, &pos, 0);
        TransformPointBetweenFrames(0, (PlacedObject*)(((QueueTargetHolder*)p->aimCurve)->frame), &pos, &pos);
        QueueTargetDriver* d = ((QueueTargetHolder*)p->aimCurve)->driver;
        if (d->vt->m0A == 0) {
            break;
        }
        d->vt->m0A(d, &pos, 0, 0, 0, 0, &self->targetPathPos);
        goto done;
    }
    case 4:
        if (obj != 0) {
            self->pendingEntry = e;
            break;
        }
        goto done;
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
            vel = p->v150;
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
            drift = p->v150;
            p->v150 = goal;
            ComputeUpwardBoostVelocityUnitSlope(p, &vel);
            p->v150 = drift;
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
            v.z = p->v150.z;
            p->desc02()->m20(p, &v);
            Vec4 d;
            Vu0::Q(d) = Vu0::Sub(Vu0::Q(goal), Vu0::Q(p->pos));
            f32 h = ArctangentOfRatio(d.y, d.x);
            p->heading = h;
            p->stickHeading = h;
        }
        p->f2250 = e->value10;
        break;
    }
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
    case 10:
        SetEntryQueueTargetNode(self, obj);
        goto done;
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
    case 2: {
        s32* arg = &e->value;
        TriggerScriptEvent(self, 0x18, 1, &arg);
        goto done;
    }
    case 3:
        if (obj != 0 && !IsObjectOfKind(obj, 0x63)) {
            obj = 0;
        }
        ReplaceQueueOnOffObject(self, (OnOffObject*)obj);
        goto done;
    case 11:
        SetGameClockScale(e->valueF);
        break;
    }
done:
    self->entryStartTime = g_gameTime;
}

extern f32 g_gameTime;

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
    case 4:
        done = e->valueF < g_gameTime - self->entryStartTime;
        break;
    case 5:
        done = pl->state != 2;
        break;
    case 6: {
        if (obj == 0) {
            done = 1;
            break;
        }
        Vec4 pos;
        GetNodeAnchorAndHeading(self, (BaseObject*)obj, &pos, 0);
        Vu0::Vec gap = Vu0::Sub(Vu0::Vec::Of(pl->v140), Vu0::Vec::Of(pos));
        done = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(gap, gap))) < g_queueGoalReachDistance;
        break;
    }
    case 7:
        done = __builtin_fabsf(pl->pathPos - self->targetPathPos) < g_queuePathReachTolerance;
        break;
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

struct TargetCand;
struct Chooser;
extern f32 g_gameTime;
extern f32 g_pathProbeDistance;

struct EntryTrackShape;
struct EntryTrackShapeClass {
    void* m0;
    void (*m1)(EntryTrackShape* self, f32 t, Vec4* pos, Vec4* dir);   // 0x04
    void (*m2)(EntryTrackShape* self, f32 t, Vec4* pos, s32 a);        // 0x08
    u8 pad0C[0x1C - 0x0C];
    f32 (*m7)(EntryTrackShape* self);                                   // 0x1C: the length
    f32 (*m8)(EntryTrackShape* self);                                   // 0x20: the length
};
struct EntryTrackShape { EntryTrackShapeClass* desc; u8 pad04[4]; s32 looped; };
struct EntryTrackOwner { u8 pad00[0x18]; void* frame; u8 pad1C[0x34 - 0x1C]; EntryTrackShape* shape; };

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
        case 5:
            if (p->state == 2 && o != 0) {
                if ((p->subState == 2 && g_entrySubState2Delay < g_gameTime - p->subStateStartTime) || (p->subState == 3 && g_entrySubState3Delay < g_gameTime - p->subStateStartTime)) {
                    if (IsObjectOfKind(o, 0x81) || IsObjectOfKind(o, 0x71) || IsObjectOfKind(o, 0x6F) || IsObjectOfKind(o, 0x7F) || IsObjectOfKind(o, 0x70) || IsObjectOfKind(o, 0x76)) {
                        SetPlayerState(p, 2, ChoosePlayerTargetByCost((Chooser*)p, (TargetCand*)o));
                    }
                }
            }
            if (e->value == 2 && p->subState == 2 && p->canDoubleJump != 0) {
                SetPlayerState(p, PLAYER_STATE_AIR, PLAYER_SUBSTATE_DOUBLE_JUMP);
            }
            p->stickLevel = 0.0f;
            return;
        case 6:
            if (o != 0) {
                if (p->state == PLAYER_STATE_CONTEXT && p->contextMode == PLAYER_CONTEXT_MODE_RAIL) {
                    EntryTrackOwner* r = (EntryTrackOwner*)p->targetTrack;
                    EntryTrackShape* s = r->shape;
                    void* frame = r->frame;
                    if (s->desc->m1 != 0) {
                        s->desc->m1(s, p->trackPos, &a, &b);
                    }
                    TransformPointBetweenFrames((PlacedObject*)frame, 0, &a, &c);
                    TransformDirectionBetweenFrames((PlacedObject*)frame, 0, &b, &d);
                    d.z = 0.0f;
                    Vu0::Set(d, Vu0::NormalizeOr(Vu0::Q(d), Vu0::Q(g_unitXVector)));
                    s32 flip = 0;
                    p->stickHeading = ArctangentOfRatio(d.y, d.x);
                    s = ((EntryTrackOwner*)p->targetTrack)->shape;
                    if (s->looped != 0) {
                        f32 fwd;
                        f32 back;
                        if (self->targetTrackPos < p->trackPos) {
                            fwd = p->trackPos - self->targetTrackPos;
                            back = s->desc->m7(s) + self->targetTrackPos - p->trackPos;
                        } else {
                            back = self->targetTrackPos - p->trackPos;
                            fwd = s->desc->m7(s) + p->trackPos - self->targetTrackPos;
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
                    Vu0::Q(b) = Vu0::Sub(Vu0::Q(a), Vu0::Q(p->v140));
                    p->stickHeading = ArctangentOfRatio(b.y, b.x);
                }
            }
            p->stickLevel = __builtin_fabsf(e->valueF);
            if (p->state == PLAYER_STATE_CONTEXT && p->contextMode < PLAYER_CONTEXT_MODE_BARREL && p->contextMode >= PLAYER_CONTEXT_MODE_SNEAK) {
                pad->buttons |= 0x20;
            }
            return;
        case 7: {
            EntryTrackShape* s = ((EntryTrackOwner*)p->aimCurve)->shape;
            if (s->desc->m2 != 0) {
                s->desc->m2(s, p->pathPos + g_pathProbeDistance, &a, 0);
                s = ((EntryTrackOwner*)p->aimCurve)->shape;
                if (s->desc->m2 != 0) {
                    s->desc->m2(s, p->pathPos - g_pathProbeDistance, &b, 0);
                }
            }
            TransformPointBetweenFrames((PlacedObject*)(((EntryTrackOwner*)p->aimCurve)->frame), 0, &a, &a);
            TransformPointBetweenFrames((PlacedObject*)(((EntryTrackOwner*)p->aimCurve)->frame), 0, &b, &b);
            ProjectPointToCamera(g_camera, &a, (f32*)&c);
            ProjectPointToCamera(g_camera, &b, (f32*)&d);
            Vu0::Q(dir) = Vu0::Sub(Vu0::Q(c), Vu0::Q(d));
            dir.z = 0.0f;
            Vu0::Set(dir, Vu0::NormalizeOr(Vu0::Q(dir), Vu0::Q(g_unitYVector)));
            s32 flip = 0;
            p->stickHeading = ArctangentOfRatio(dir.y, dir.x);
            pad->stickX = dir.x;
            pad->stickY = dir.y;
            s = ((EntryTrackOwner*)p->aimCurve)->shape;
            if (s->looped != 0) {
                f32 fwd;
                f32 back;
                if (self->targetPathPos < p->pathPos) {
                    fwd = p->pathPos - self->targetPathPos;
                    back = s->desc->m8(s) + self->targetPathPos - p->pathPos;
                } else {
                    back = self->targetPathPos - p->pathPos;
                    fwd = s->desc->m8(s) + p->pathPos - self->targetPathPos;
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
extern "C" void* FillMemory(void* p, s32 value, s32 size);

// Adds an entry (0x14 bytes, cleared, with the three fields given) at the end of the queue's
// buffer and gives it back; once the 0x80 entries are used it hands out a spare entry instead.
void* AddQueueEntry(EntryQueue* pool, s32 a, s32 b, s32 c)
{
    if (pool->entryCount >= 0x80) {
        return g_queueOverflowEntry;
    }
    s32 n = pool->entryCount;
    u8* e = (u8*)pool->buffer + n * 0x14;
    pool->entryCount = n + 1;
    FillMemory(e, 0, 0x14);
    s32* f = (s32*)e;
    f[0] = a;
    f[1] = b;
    f[2] = c;
    return e;
}

// Adds a kind 0 entry, which remembers the object b; gives the entry back.
void* AddQueueEntryKind0(void* self, s32 b)
{
    return AddQueueEntry((EntryQueue*)self, 0, b, 1);
}

// Adds a kind 1 entry, which puts the player at the arrival point or node b; gives the entry
// back.
void* AddQueueEntryKind1(void* self, s32 b)
{
    return AddQueueEntry((EntryQueue*)self, 1, b, 1);
}

// Adds a kind 10 entry, which aims the player at the node b; gives the entry back.
void* AddQueueEntryKind10(void* self, s32 b)
{
    return AddQueueEntry((EntryQueue*)self, 10, b, 1);
}


// Adds a kind 2 entry, which sends script event 0x18 with the given value when it starts.
void AddQueueEntryKind2(void* self, s32 value)
{
    QueueEntry* o = (QueueEntry*)AddQueueEntry((EntryQueue*)self, 2, -1, 1);
    o->value = value;
}

// Adds a kind 3 entry, which forces the on/off object given on or off; gives the entry back.
void* AddQueueEntryKind3(void* self, s32 value)
{
    return AddQueueEntry((EntryQueue*)self, 3, value, 1);
}

// Adds a kind 4 entry, a wait whose time is the given float.
void AddQueueEntryKind4(void* self, s32 a, f32 value)
{
    QueueEntry* o = (QueueEntry*)AddQueueEntry((EntryQueue*)self, 4, a, 0);
    o->valueF = value;
}

// Adds a kind 9 entry, which plays the animation of the given object; gives the entry back.
void* AddQueueEntryKind9(EntryQueue* self, s32 value, s32 c)
{
    return AddQueueEntry(self, 9, value, c);
}

// Adds a kind 5 entry (a jump) with the two values c and d.
void AddQueueEntryKind5(EntryQueue* self, s32 b, s32 c, s32 d, s32 e)
{
    QueueEntry* o = (QueueEntry*)AddQueueEntry(self, 5, b, e);
    o->value = c;
    o->value10 = d;
}

// Adds a kind 6 entry (walk toward a node) with a float value.
void AddQueueEntryKind6(EntryQueue* self, s32 a, s32 b, f32 value)
{
    QueueEntry* o = (QueueEntry*)AddQueueEntry(self, 6, a, b);
    o->valueF = value;
}

// Adds a kind 7 entry (walk along a path curve) with a float value.
void AddQueueEntryKind7(EntryQueue* self, s32 b, s32 c, f32 value)
{
    QueueEntry* o = (QueueEntry*)AddQueueEntry(self, 7, b, c);
    o->valueF = value;
}

// Adds a kind 8 entry, an action on the player chosen by value c (2 aim mode 3, 4 state 2/7, 8
// state 0xA/0x1F).
void AddQueueEntryKind8(void* self, s32 b, s32 c, s32 d)
{
    QueueEntry* o = (QueueEntry*)AddQueueEntry((EntryQueue*)self, 8, b, d);
    o->value = c;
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
