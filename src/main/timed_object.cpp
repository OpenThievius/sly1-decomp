// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "game_clock.h"
#include "hit_kind.h"
#include "object_event.h"
#include "player_state.h"
#include "game_progress.h"
#include "asm_func.h"
#include "list_walk.h"
#include "scaled_transform.h"
#include "functions/anim_record.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/path_follower.h"
#include "functions/player.h"
#include "functions/pooled_object.h"
#include "functions/sound_system.h"
#include "functions/switched_collider.h"
#include "functions/timed_object.h"
#include "functions/world.h"
#include "functions/collider_span.h"
#include "functions/warp_menu.h"
#include "functions/effect_spawner.h"
#include "functions/placed_object.h"
#include "list_iter.h"
#include "timed_object.h"
#include "switched_collider.h"
#include "world.h"
#include "globals.h"
#include "object_link.h"
#include "state_trigger.h"
#include "hit_request.h"
#include "vu0.h"
#include "path_curve.h"

// The record at PlacedObject::aimAttachment of these objects (an AimAttachment): its near key is
// cleared at start and set to 4 or 0 as the sequence enters state 0 or 2.
struct TimedAimRecord {
    u8 pad0[0x44];
    s32 nearKey;            // 0x44: AimAttachment::nearKey
};

// The curve object at 0x34 of a path curve object.
struct GroupCurveObject {
    u8 pad00[0x34];
    PathCurve* curve;       // 0x34
};

struct DrawPoints {
    u8 pad0[0xC];
    s32 count;
    u8 pad10[0x18 - 0x10];
    Vec4* points;
};

struct SequencedTransform {
    Quad16 rows[4];
    f32 outerFade;
    f32 innerFade;
    u8 pad48[8];
};

ObjectLink g_timedGroupLinks[2] = { { 2, 0x28A, 0xAE4 }, { 2, 0x28B, 0xAE8 } };

s32 g_groupStaggerDirty = 0;

ObjectLink g_sequencedObjectLinks[2] = {
    { 2, 0x28C, 0x5D0 },
    { 2, 0x28D, 0x5D4 },
};

// Initialiser of the timed object: a collider that does not repeat, with no state yet (-1).
void InitTimedObject(TimedObject* self)
{
    InitCollider(self);
    self->repeating = 0;
    self->state = -1;
}

// Sets the state trigger the timed object resets when its state moves from 1 to 2.
void SetTimedObjectTarget(TimedObject* self, void* value)
{
    self->trigger = (StateTrigger*)value;
}

// Sets a timed object's state and time; moving from 1 to 2 first resets the trigger (which may
// keep the state at 1) and sends the object script event 2.
void EnterTimedObjectState(TimedObject* self, s32 state)
{
    if (self->state == state) return;
    if (self->state == 1 && state == 2) {
        if (self->trigger != 0) {
            SetStateTriggerStateFromMessage(self->trigger, 0);
            if (self->state != 1) state = self->state;
        }
        TriggerScriptEvent(self, 2, 0, 0);
    }
    self->state = state;
    self->stateStartTime = g_gameClock.time;
}

// Whether a timed object takes value: always when it accepts everything, otherwise when value is
// not excluded and matches one of the accepted ids or accepted classes.
s32 IsObjectInAcceptLists(TimedObject* self, void* value)
{
    if (self->acceptsAll != 0) {
        return 1;
    }
    if (IsObjectExcluded(self, value) != 0) {
        return 0;
    }
    for (s32 i = 0; i < self->acceptedObjectIds.count; i++) {
        if (MatchesObjectId((BaseObject*)value, self->acceptedObjectIds.items[i]) != 0) {
            return 1;
        }
    }
    for (s32 i = 0; i < self->acceptedClassIds.count; i++) {
        if (IsObjectOfKind((BaseObject*)value, self->acceptedClassIds.items[i]) != 0) {
            return 1;
        }
    }
    return 0;
}

// Whether key matches one of the timed object's excluded ids or excluded classes.
s32 IsObjectExcluded(TimedObject* self, void* key)
{
    for (s32 i = 0; i < self->excludedObjectIds.count; i++) {
        if (MatchesObjectId((BaseObject*)key, self->excludedObjectIds.items[i]) != 0) {
            return 1;
        }
    }
    for (s32 i = 0; i < self->excludedClassIds.count; i++) {
        if (IsObjectOfKind((BaseObject*)key, self->excludedClassIds.items[i]) != 0) {
            return 1;
        }
    }
    return 0;
}

// Whether object is the only thing the timed object accepts: exactly one accepted id, no accepted
// classes, no accept-all, and object matches it.
s32 IsSoleAcceptedObject(TimedObject* self, void* object)
{
    if (object == 0) return 0;
    if (self->acceptsAll == 0 && self->acceptedObjectIds.count == 1 && self->acceptedClassIds.count == 0 && MatchesObjectId((BaseObject*)object, self->acceptedObjectIds.items[0]) != 0) return 1;
    return 0;
}

// Takes the object's track player node (if it has one), holding its speed and zeroing the
// node's; UpdateTimedObject gives the value back.
void StopTrackPlayer(TimedObject* self)
{
    TrackPlayer* node = (TrackPlayer*)FindTrackPlayer(self);

    if (node != 0) {
        self->heldValue = node->speed.f;
        node->speed.w = 0;
        self->heldTrack = node;
    }
}

// Per-frame update of a timed object: the collider's, and once the player leaves state 4 it gives
// back the track value it was holding.
void UpdateTimedObject(TimedObject* self, f32 dt)
{
    UpdateCollider(self, dt);
    TrackPlayer* sink = self->heldTrack;
    if (sink != 0) {
        Player* g = g_player;
        if (g != 0) {
            if (g->state != 4) {
                sink->speed.f = self->heldValue;
                self->heldTrack = 0;
                *(s32*)&self->heldValue = 0;
            }
        }
    }
}

// Adds an id to the list of four accepted object ids (ignored when full).
void AddTimedObjectAcceptedObjectId(TimedObject* self, s32 value)
{
    u32 n = self->acceptedObjectIds.count;
    if (n < 4) {
        self->acceptedObjectIds.items[n] = value;
        self->acceptedObjectIds.count = n + 1;
    }
}

// Adds an id to the list of four excluded object ids (ignored when full).
void AddTimedObjectExcludedObjectId(TimedObject* self, s32 item)
{
    s32 n = self->excludedObjectIds.count;
    if ((u32)n < 4) {
        self->excludedObjectIds.items[n] = item;
        self->excludedObjectIds.count = n + 1;
    }
}

// Adds a class to the list of four accepted classes (ignored when full).
void AddTimedObjectAcceptedClassId(TimedObject* self, s32 item)
{
    s32 n = self->acceptedClassIds.count;
    if ((u32)n < 4) {
        self->acceptedClassIds.items[n] = item;
        self->acceptedClassIds.count = n + 1;
    }
}

// Adds a class to the list of four excluded classes (ignored when full).
void AddTimedObjectExcludedClassId(TimedObject* self, u32 value)
{
    u32 n = self->excludedClassIds.count;
    if (n < 4) {
        self->excludedClassIds.items[n] = value;
        self->excludedClassIds.count = n + 1;
    }
}

// Initialiser of the timed group: the timed object's, at fade 1.
void InitTimedGroup(TimedGroup* self)
{
    InitTimedObject(self);
    self->fade = 1.0f;
}

// Loads a timed group's collider from the stream and resolves its two links.
void LoadTimedGroup(TimedGroup* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, 2, g_timedGroupLinks);
}

// A walk of a list that RemoveFromList keeps valid: the frame is pushed on g_activeListFrames
// (list_iter.h) and each step reads the next item through the link.
template <class T> struct NextInList {
    static T* Of(ListFrame* it)
    {
        T* obj = *(T**)it->link;
        it->link = (u8*)obj + it->offset;
        return obj;
    }
};

// Collects the path curves and the 0x50 objects among the group's children, and widens the
// reach (f2A8) of the group and of its parents to cover them.
void PostLoadTimedGroup(TimedGroup* self)
{
    ListFrame frame;
    Vec4 point;
    PostLoadPlacedObject(self);
    // Each path curve child (kind 0x6E) is a group's beam path; each effect spawner (kind 0x50)
    // an entry of the first group, kept running
    BeginListWalk::Of(&frame, &self->children);
    BaseObject* node;
    while ((node = NextInList<BaseObject>::Of(&frame)) != 0) {
        if (IsObjectOfKind(node, 0x6E) != 0) {
            if ((u32)self->groupCount < 16) {
                PathCurve* curve = ((GroupCurveObject*)node)->curve;
                if (curve->kind == 0) {
                    s32 n = self->groupCount;
                    self->groupCount = n + 1;
                    // a field access here changes retail's code: groups[n] is addressed from self with the index scaled
                    TimedGroupChild* g = (TimedGroupChild*)((u8*)self + n * 0x50 + 0x5E0);
                    g->child = node;
                    g->riseScale = curve->lengths[curve->count - 1];
                    s32* widest = &self->widestCurveCount;
                    s32 w = *widest;
                    if (!(curve->count < w)) {
                        w = curve->count;
                    }
                    *widest = w;
                    for (s32 i = 0; i < curve->count; i++) {
                        TransformPointBetweenFrames(self, 0, (Vec4*)((u8*)curve->points + i * 16), &point);
                        f32 d = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(point))));
                        if (self->boundRadius < d) {
                            self->boundRadius = d;
                        }
                    }
                }
            }
        } else if (IsObjectOfKind(node, 0x50) != 0) {
            if ((u32)self->groups[0].count < 4) {
                TimedGroupEntry* e = &self->groups[0].items[self->groups[0].count++];
                e->obj = node;
                e->value = node->id == 0x289;
                SetEffectSpawnerActiveForever((EffectSpawner*)node);
            }
        }
    }
    // The wider reach changes the visibility mask, here and up through the parents
    if ((self->flags & 0x3000000) != 0x2000000) {
        QueryValueListMask((ValueListObject*)self->world->valueListObject, self->boundRadius, (u128*)&self->worldPos, &self->visibilityMask);
    }
    PlacedObject* o = self;
    if (o->parent != 0) {
        do {
            f32 reach = Vu0::ToFloat(Vu0::Length(Vu0::Q(o->pos))) + o->boundRadius;
            PlacedObject* up = (PlacedObject*)o->parent;
            if (reach <= up->boundRadius) {
                break;
            }
            up->boundRadius = reach;
            if ((up->flags & 0x3000000) != 0x2000000) {
                QueryValueListMask((ValueListObject*)up->world->valueListObject, reach, (u128*)&up->worldPos, &up->visibilityMask);
            }
            o = (PlacedObject*)o->parent;
        } while (o->parent != 0);
    }
    g_activeListFrames = frame.prev;
}

// Starts the object, then for each child group calls its method 3 and, for every group but the
// first, makes copies of the first group's entries (objects created from them, with their values)
// for it. Finally records whether the player is the only accepted object and sets the initial
// state.
void CloneTimedGroupEntries(TimedGroup* self)
{
    TimedGroupChild* src = &self->groups[0];
    StartPlacedObject(self);
    for (s32 i = 0; i < self->groupCount; i++) {
        TimedGroupChild* g = &self->groups[i];
        BaseObject* c = g->child;
        c->desc->removeFromParent(c);
        if (i != 0) {
            {
                s32 j;
                for (j = 0; j < src->count; j++) {
                    TimedGroupEntry* s = src->items + j;
                    TimedGroupEntry* d = g->items + j;
                    BaseObject* o = (BaseObject*)CreateObjectCopy(s->obj, self->world, self);
                    d->obj = o;
                    if (o->desc->postLoad != 0) {
                        o->desc->postLoad(o);
                    }
                    o = d->obj;
                    o->desc->start(o);
                    d->value = s->value;
                }
            }
            g->count = src->count;
        }
    }
    self->playerAccepted = IsSoleAcceptedObject(self, (void*)g_player);
    self->desc30()->enterState(self, self->initialState);
}

// Spreads the next-step times of the world's timed groups (those not in state 8) evenly over one
// 1/30 s step, so they do not all update in the same frame; clears the dirty flag.
void StaggerGroupOffsets()
{
    ListFrame frame;
    s32 count = 0;
    TimedGroup* n = (TimedGroup*)g_currentWorld->timedGroups.head;
    while (n != 0) {
        s32 t = count + 1;
        count = (n->state != 8) ? t : count;
        n = n->listNext;
    }
    if (count != 0) {
        s32 idx = 0;
        n = (TimedGroup*)g_currentWorld->timedGroups.head;
        while (n != 0) {
            if (n->state != 8) {
                n->nextStepTime = g_gameClock.time + (0.03333333507180214f / (f32)count) * (f32)idx;
                idx++;
            }
            n = n->listNext;
        }
    }
    g_groupStaggerDirty = 0;
}

// Per-frame update of the timed group: moves its fade toward 0..1 by fadeRate, refreshes the
// staggered offsets when dirty, and advances the state by the durations (0 to 1 after
// beginDuration, 4 to 5, 3 to 8 or back to 4 depending on repeating, 7 to 8 after
// repeatEndDuration), letting method 0x48 change it, then passes the result to method 0x4D.
void UpdateTimedGroup(TimedGroup* self, f32 amount)
{
    s32 cmd;
    f32 v;
    f32 hi;
    f32 lo;

    UpdateTimedObject(self, amount);
    v = self->fade + amount * self->fadeRate;
    hi = 1.0f;
    lo = 0.0f;
    if (v < lo)
        v = lo;
    else if (hi < v)
        v = hi;
    self->fade = v;
    if (g_groupStaggerDirty)
        StaggerGroupOffsets();
    cmd = self->state;
    switch (cmd) {
    case 0:
        if (self->beginDuration < g_gameClock.time - self->stateStartTime)
            cmd = 1;
        if (self->desc30()->chooseNextState)
            self->desc30()->chooseNextState(self, &cmd);
        break;
    case 2:
        cmd = 3;
        if (self->desc30()->chooseNextState)
            self->desc30()->chooseNextState(self, &cmd);
        break;
    case 3:
        if (self->endDuration < g_gameClock.time - self->stateStartTime) {
            if (self->repeating == 0) {
                cmd = 8;
                break;
            }
            if (self->repeating != 1)
                break;
            cmd = 4;
            if (self->desc30()->chooseNextState)
                self->desc30()->chooseNextState(self, &cmd);
            break;
        }
        if (self->desc30()->chooseNextState)
            self->desc30()->chooseNextState(self, &cmd);
        break;
    case 4:
        if (self->beginDuration < g_gameClock.time - self->stateStartTime)
            cmd = 5;
        if (self->desc30()->chooseNextState)
            self->desc30()->chooseNextState(self, &cmd);
        break;
    case 1:
    case 5:
    case 6:
        if (self->desc30()->chooseNextState)
            self->desc30()->chooseNextState(self, &cmd);
        break;
    case 7:
        if (self->repeatEndDuration < g_gameClock.time - self->stateStartTime)
            cmd = 8;
        else if (self->desc30()->chooseNextState)
            self->desc30()->chooseNextState(self, &cmd);
        break;
    case 8:
        break;
    }
    self->desc30()->enterState(self, cmd);
}

// Freezes or unfreezes a timed group's collider and keeps it on the world's list of staggered
// groups (off the list while frozen); the stagger is recomputed next time.
void SetStaggeredColliderFrozen(TimedGroup* self, s32 frozen)
{
    SetColliderFrozen(self, frozen);
    if (frozen != 0) {
        if (self->inList != 0) {
            RemoveFromList(&self->world->timedGroups, self);
            self->inList = 0;
        }
    } else {
        AppendToList(&self->world->timedGroups, self);
        self->inList = 1;
    }
    g_groupStaggerDirty = 1;
}

// Draws the group's collider and, in states 0 to 7, for each child group a chain of beam segments
// through its points (in this object's frame), cut off at the length ComputeTimedGroupRamp gives;
// records the drawn length in fallScale for the states that use it. The beam object comes from one
// of two fields by state, or the world's default.
void DrawTimedGroup(TimedGroup* self, void* camera, void* transform)
{
    DrawCollider(self, camera, transform);
    s32 st = self->state;
    if (st == 8 || st < 0) return;
    // The beam object of the first states (0 to 3) or the second (4 to 7)
    PlacedObject* beamObject;
    if (st < 4) {
        beamObject = self->firstBeamObject;
    } else if (st < 8) {
        beamObject = self->secondBeamObject;
    } else {
        return;
    }
    if (beamObject == 0) {
        beamObject = (PlacedObject*)self->world->keyedObjects[11];
        if (beamObject == 0) return;
    }
    // Each group's beam: its path in the world, cut at its hit point, drawn segment by segment
    // up to the ramp's length
    s32 i = 0;
    PushBackMemoryMark();
    Vec4* buf = (Vec4*)AllocateBackMemory(self->widestCurveCount << 4);
    while (i < self->groupCount) {
        TimedGroupChild* group = &self->groups[i];
        f32 acc = 0.0f;
        DrawPoints* src = (DrawPoints*)((GroupCurveObject*)group->child)->curve;
        s32 n = src->count;
        f32 total = ComputeTimedGroupRamp(self, group);
        if (group->fC != 0) {
            s32 lim = group->hitSegment + 2;
            if (lim < n) n = lim;
        }
        s32 next = i + 1;
        s32 k;
        for (k = 0; k < n; k++) {
            TransformPointBetweenFrames(self, 0, &src->points[k], &buf[k]);
        }
        if (group->fC != 0) {
            buf[group->hitSegment + 1] = group->hitPoint;
        }
        for (k = 0; k < n - 1; k++) {
            u128 d = Vu0::Sub(Vu0::Q(buf[k]), Vu0::Q(buf[k + 1]));
            f32 len = Vu0::ToFloat(Vu0::Sqrt(Vu0::Dot(d, d)));
            f32 rest = total - acc;
            if (rest < len) {
                f32 t = rest / len;
                u128 ws = Vu0::Scalar(1.0f - t);
                u128 p0 = Vu0::Q(buf[k]);
                u128 wt = Vu0::Scalar(t);
                u128 p1 = Vu0::Q(buf[k + 1]);
                Vu0::Q(buf[k + 1]) = Vu0::MulXSum(p0, ws, p1, wt);
            }
            DrawBeamBetweenPoints(beamObject, (PlacedObject*)camera, &buf[k], &buf[k + 1], 1.0f, transform != 0 ? ((ScaledTransform*)transform)->outerFade : 1.0f);
            acc += len;
            if (total < acc) break;
        }
        switch (self->state) {
        case 0:
        case 1:
        case 2:
        case 4:
        case 5:
        case 6:
            group->fallScale = acc;
            break;
        }
        i = next;
    }
    PopBackMemoryMark();
}

// Whether a collider may be taken by a timed group: not one with bit 43 set, the group's own
// root or an excluded object, and not the player while it is in state 6 and target mode 3 with
// certain save world bits set (0x12000); the last test is the collider's own flag being clear.
s32 IsTimedGroupCandidate(TimedObject* self, Collider* collider)
{
    u64 m = 0x8000;
    m <<= 28;
    if ((collider->colliderFlags & m) != 0 || collider->root == self->root || IsObjectExcluded(self, collider) != 0) {
        return 0;
    }
    if ((void*)collider == (void*)g_player && ((Player*)collider)->state == PLAYER_STATE_CONTEXT && ((Player*)collider)->contextMode == PLAYER_CONTEXT_MODE_INVISIBLE) {
        if ((GetUsableVaultRewards() & (VAULT_REWARD_INVISIBILITY | VAULT_REWARD_INVISIBLE_MOVE)) != 0) {
            return 0;
        }
    }
    s64 t = (s64)collider->flagsHi;
    return ((s32)t ^ 1) & 1;
}

// Slot 72 of class 0x31: walks each group's points (its child's curve, in the world) in pieces,
// looks for the nearest object across each piece that is in view (the player first when the
// group follows it, else those near the piece's middle), and when one is reached within the
// group's ramp, keeps where and tells it, or the player, of the new state; the group's spawners
// are then moved to the place or let run.
void ChooseTimedGroupState(TimedGroup* self, s32* state)
{
    ColliderSpan span;
    Vec4 p0;
    Vec4 p1;
    Vec4 mid;
    if (g_gameClock.time < self->nextStepTime) {
        return;
    }
    // Once per 1/30 s step, staggered across the groups
    s32 i = 0;
    self->nextStepTime = g_gameClock.time + 0.033333335f;
    PushBackMemoryMark();
    Vec4* pts = (Vec4*)AllocateBackMemory(self->widestCurveCount << 4);
    while (i < self->groupCount) {
        TimedGroupChild* g = &self->groups[i];
        f32 acc = 0.0f;
        s32 k;
        s32 next = i + 1;
        s32 active = 0;
        f32 total = ComputeTimedGroupRamp(self, g);
        DrawPoints* src = (DrawPoints*)((GroupCurveObject*)g->child)->curve;
        s32 n = src->count;
        g->hit = 0;
        // The group's path in the world, walked piece by piece up to the ramp's length
        for (k = 0; k < n; k++) {
            TransformPointBetweenFrames(self, 0, &src->points[k], &pts[k]);
        }
        for (k = 0; k < n - 1; k++) {
            s32 look = 1;
            Collider* hit = 0;
            Vu0::Q(p0) = Vu0::Q(pts[k]);
            Vu0::Q(p1) = Vu0::Q(pts[k + 1]);
            Vu0::Q(mid) = Vu0::MulXSum(Vu0::Q(p0), Vu0::Scalar(0.5f), Vu0::Q(p1), Vu0::Scalar(0.5f));
            f32 len = Vu0::Distance(p0, p1);
            f32 radius = len * 0.5f;
            // A piece in view tests the player alone when the group senses him (invisible Sly
            // with the vault reward slips through); otherwise every candidate around the piece
            if (self->playerAccepted != 0) {
                Camera* cam = g_camera;
                u128 ones = Vu0::Ones();
                u128 v = Vu0::Sub(Vu0::Q(mid), Vu0::Q(cam->position));
                u32 signs = Vu0::PlaneSigns(Vu0::Q(cam->planes[0]), Vu0::Q(cam->planes[1]), Vu0::Q(cam->planes[2]), v, ones, Vu0::Scalar(radius)) ^ 0xF0;
                look = signs == 0;
                if (look && g_player != 0 && self->sensesPlayer == 1) {
                    if (g_player->state != PLAYER_STATE_CONTEXT || g_player->contextMode != PLAYER_CONTEXT_MODE_INVISIBLE || (GetUsableVaultRewards() & (VAULT_REWARD_INVISIBILITY | VAULT_REWARD_INVISIBLE_MOVE)) == 0) {
                        hit = (Collider*)FindNearestSpanObject(0, &p0, &p1, 1, (Collider**)&g_player, &span);
                        look = 0;
                    }
                }
            }
            if (look) {
                s32 count;
                Collider** list;
                PushBackMemoryMark();
                GatherCollidersInSphere(self->world, 0, radius, &mid, (s32 (*)(void*, Collider*))IsTimedGroupCandidate, self, &count, &list);
                hit = (Collider*)FindNearestSpanObject(0, &p0, &p1, count, list, &span);
                PopBackMemoryMark();
            }
            // A hit within the ramp cuts the beam there; an accepted object trips the group (1 to
            // 2, 5 to 6), and in state 6 the beam burns the player
            if (hit != 0) {
                s32 near = acc + Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Vec::Of(p0), Vu0::Vec::Of(span.q[0])))) < total;
                if (near) {
                    Vu0::Q(g->hitPoint) = Vu0::Q(span.q[0]);
                    g->hitSegment = k;
                    g->hit = hit;
                    if (*state < 8) {
                        active = *state >= 4;
                    }
                    if (IsObjectInAcceptLists(self, hit) != 0) {
                        switch (*state) {
                        case 1:
                            *state = 2;
                            break;
                        case 5:
                            *state = 6;
                        case 4:
                        case 6:
                        case 7:
                            if (*state == 6 && hit == (Collider*)g_player) {
                                HitRequest buf;
                                InitHitRequest(&buf, HIT_KIND_BURN, self);
                                if (g_player->desc06()->applyHit(g_player, &buf) != 0) {
                                    StopTrackPlayer(self);
                                }
                            }
                            break;
                        }
                        self->desc30()->enterState(self, *state);
                    }
                    break;
                }
            }
            acc += len;
            if (total < acc) {
                break;
            }
        }
        // The group's spawners sit at the cut while an active beam is cut (by an object with
        // flag bit 56, or for entries of value 0); otherwise they run free
        for (s32 j = 0; j < g->count; j++) {
            TimedGroupEntry* e = &g->items[j];
            Collider* h;
            u64 m = 0x8000;
            m <<= 41;
            if (active && (h = g->hit) != 0 && ((h->colliderFlags & m) != 0 || e->value == 0)) {
                Quad16* rec = (Quad16*)GetOwnSpawnRecord((EffectSpawner*)e->obj, 1);
                rec[6] = span.q[2];
                TransformPointBetweenFrames(0, self, (Vec4*)&span.q[0], &p0);
                ((void (*)(BaseObject*, Vec4*))((void**)e->obj->desc)[33])(e->obj, &p0);
                SetEffectSpawnerInactive((EffectSpawner*)e->obj);
            } else {
                SetEffectSpawnerActiveForever((EffectSpawner*)e->obj);
            }
        }
        i = next;
    }
    PopBackMemoryMark();
}

// Sets whether the group repeats and enters state 5 (repeating) or 1.
void SetTimedGroupMode(TimedGroup* self, s32 flag)
{
    s32 m = 5;
    self->repeating = flag;
    if (!flag) {
        m = 1;
    }
    self->desc30()->enterState(self, m);
}

// Asks a timed group to end: state 3 (7 when it repeats) unless it is in state 8.
void RequestTimedGroupEnd(TimedGroup* self)
{
    if (self->state == 8) {
        return;
    }
    s32 m = 7;
    if (!self->repeating) {
        m = 3;
    }
    self->desc30()->enterState(self, m);
}

// Marks a timed group as repeating and sends it to state 3 if it is still in a state below 3.
void FinishTimedGroup(TimedGroup* self)
{
    if (self->state < 3) {
        if (self->state >= 0) {
            self->desc30()->enterState(self, 3);
        }
    }
    self->repeating = 1;
}

// Enters a new state of the group (nothing if unchanged): starting from -1 or 8 it plays the
// group's sound 0x1A, states 3 and 7 set each child's effect spawners active for ever, and state 8
// fades the sound out over the end duration (in ms), calls method 3 and marks the stagger dirty.
void EnterTimedGroupState(TimedGroup* self, s32 s)
{
    s32 st = self->state;
    if (st == s) return;
    if (st == -1 || st == 8) {
        f32 z = 0.0f;
        f32 a = 1000.0f, c = 100.0f, d = 0.4f;
        StartSoundEffect(0x1A, (PlayingSound**)&self->sound, self, 0, a, c, d, z, z, 0, 0);
    }
    switch (s) {
    case 3:
    case 7:
        for (s32 i = 0; i < self->groupCount; i++) {
            TimedGroupChild* e = &self->groups[i];
            for (s32 j = 0; j < e->count; j++) SetEffectSpawnerActiveForever((EffectSpawner*)e->items[j].obj);
        }
        break;
    case 8: {
        f32 v;
        if (self->repeating == 0) v = self->endDuration; else v = self->repeatEndDuration;
        StopSoundRecord((PlayingSound*)self->sound, (s32)v * 1000);
        self->desc->removeFromParent(self);
        g_groupStaggerDirty = 1;
        break;
    }
    default:
        break;
    }
    EnterTimedObjectState(self, s);
}

// Gives the length that the group's chain of beams should have for a child: the child's riseScale
// (or fallScale in the ending states 3 and 7) times a fraction by state: rising with time over
// beginDuration in states 0 and 4, the group's fade in 1, 2, 5 and 6, falling over the end duration
// in 3 and 7, and 0 in 8.
f32 ComputeTimedGroupRamp(TimedGroup* self, TimedGroupChild* child)
{
    f32 scale = child->riseScale;
    f32 fraction;
    f32 m;
    f32 t;
    switch (self->state) {
    case 0:
    case 4: {
        f32 t0 = self->beginDuration;
        if (t0 == 0.0f) {
            fraction = self->fade;
        } else {
            f32 q = (g_gameClock.time - self->stateStartTime) / t0;
            m = self->fade;
            if (q < 0.0f)
                fraction = 0.0f;
            else if (m < q)
                fraction = m;
            else
                fraction = q;
        }
        break;
    }
    case 1:
    case 2:
    case 5:
    case 6:
        fraction = self->fade;
        break;
    case 3:
    case 7:
        t = self->repeating == 0 ? self->endDuration : self->repeatEndDuration;
        if (t == 0.0f) {
            fraction = 0.0f;
        } else {
            f32 m = self->fade;
            fraction = 1.0f - (g_gameClock.time - self->stateStartTime) / t;
            if (fraction < 0.0f)
                fraction = 0.0f;
            else if (m < fraction)
                fraction = m;
        }
        scale = child->fallScale;
        break;
    case 8:
        fraction = 0.0f;
        break;
    }
    return scale * fraction;
}

// Sets the fade rate so that the group fades out in x seconds.
void SetTimedGroupFadeOutTime(TimedGroup* self, f32 x)
{
    self->fadeRate = -1.0f / x;
}

// Sets the fade rate so that the group fades in in x seconds.
void SetTimedGroupFadeInTime(TimedGroup* self, f32 x) { self->fadeRate = 1.0f / x; }

// Initialiser of the sequenced object: the timed object's, with its second state unset (-1).
void InitSequencedObject(SequencedObject* self)
{
    InitTimedObject(self);
    self->substate = -1;
}

// Start of a sequenced object: resolves its links, defaults its phase object to itself and its
// beam object to the world's, sets bit 43 and collider anchors and enters its initial state.
void SetupSequencedObject(SequencedObject* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, 2, g_sequencedObjectLinks);
    if (self->phaseObject == 0) {
        self->phaseObject = self;
    }
    if (self->beamObject == 0) {
        self->beamObject = (PlacedObject*)self->world->keyedObjects[11];
    }
    if (self->aimAttachment != 0) {
        ((TimedAimRecord*)self->aimAttachment)->nearKey = 0;
    }
    u64 m = 0x8000;
    m <<= 28;
    self->colliderFlags |= m;
    SetColliderAnchors(self, 3, 0, 3, 0);
    self->desc30()->enterState(self, self->initialState);
}

// Per-frame state update: advances the state by the durations (0 to 1 after beginDuration, 3 and 7
// to 8 after endDuration, 4 to 5, 2 to 3), lets method 0x48 change it in 1 and 5, restarts from 0
// or 4 in 8 once the trigger is not held, and in 6 steps its substates (wait for the player, 1,
// then 2, then state 5). The result goes to method 0x4D.
void UpdateSequencedObject(SequencedObject* self, f32 dt)
{
    s32 st;
    s32 substate;
    UpdateTimedObject(self, dt);
    st = self->state;
    switch (self->state) {
    case 0:
        if (self->beginDuration < g_gameClock.time - self->stateStartTime) st = 1;
        break;
    case 2:
        st = 3;
        break;
    case 3:
        if (self->endDuration < g_gameClock.time - self->stateStartTime) st = 8;
        break;
    case 4:
        if (self->beginDuration < g_gameClock.time - self->stateStartTime) st = 5;
        break;
    case 1:
    case 5:
        if (self->desc30()->chooseNextState) {
            self->desc30()->chooseNextState(self, &st);
        }
        goto tail;
    case 6:
        substate = self->substate;
        switch (substate) {
        // Shrinking; then the burn hits the player (straight to 2 when he is immune)
        case 0:
            if (g_player && g_player->desc06()->isImmuneToHit(g_player, HIT_KIND_BURN)) {
                substate = 2;
            } else if (self->substate0Duration < g_gameClock.time - self->substateStartTime) {
                if (g_player) {
                    u8 buf[16];
                    InitHitRequest((HitRequest*)buf, HIT_KIND_BURN, self);
                    if (g_player->desc06()->applyHit(g_player, buf)) {
                        substate = 1;
                        StopTrackPlayer(self);
                    }
                } else {
                    substate = 1;
                }
            }
            break;
        // The beam reaches the player
        case 1:
            if (self->substate1Duration < g_gameClock.time - self->substateStartTime) substate = 2;
            break;
        // Growing back, then state 5
        case 2:
            if (self->substate2Duration < g_gameClock.time - self->substateStartTime) {
                substate = -1;
                st = 5;
            }
            break;
        }
        EnterSequencedSubstate(self, substate);
        goto tail;
    case 7:
        if (self->endDuration < g_gameClock.time - self->stateStartTime) st = 8;
        break;
    case 8:
        if (self->triggerHeld == 0) {
            switch (self->repeating) {
            case 0: st = 0; break;
            case 1: st = 4; break;
            }
        }
        goto tail;
    }
tail:
    self->desc30()->enterState(self, st);
}

// Clamps v to lo..hi.
static inline f32 ClampRange(f32 v, f32 lo, f32 hi)
{
    if (v < lo) {
        return lo;
    }
    if (hi < v) {
        return hi;
    }
    return v;
}

// Draws the sequenced object unless in state 8: the object's draw with a scale by state: growing 0
// to 1 over beginDuration in 0 and 4, shrinking over endDuration in 3 and 7, 1 in 1, 2 and 5, and
// in 6 by its substate (ramp down to 0.1, a beam to the player, growth back to 1). States 0 to 3
// draw the object, 4 to 7 its phase object.
void DrawSequencedObject(SequencedObject* self, void* camera, Quad16* transform)
{
    Vec4 scale;
    SequencedTransform drawTransform;
    Collider* tgt;
    if (self->state != 8) {
        BuildPlacedObjectTransform(self, transform, (ScaledTransform*)&drawTransform);
        switch (self->state) {
        case 0:
        case 4: {
            f32 t;
            if (self->beginDuration == 0.0f) {
                t = 1.0f;
            } else {
                t = (g_gameClock.time - self->stateStartTime) / self->beginDuration;
                t = ClampRange(t, 0.0f, 1.0f);
            }
            Vu0::Q(scale) = Vu0::Splat(t);
            scale.x = 1.0f;
            break;
        }
        case 3:
        case 7: {
            f32 t;
            if (self->endDuration == 0.0f) {
                t = 0.0f;
            } else {
                t = 1.0f - (g_gameClock.time - self->stateStartTime) / self->endDuration;
                t = ClampRange(t, 0.0f, 1.0f);
            }
            Vu0::Q(scale) = Vu0::Splat(t);
            scale.x = 1.0f;
            break;
        }
        case 1:
        case 2:
        case 5:
            Vu0::Q(scale) = Vu0::Splat(1.0f);
            break;
        case 6: {
            f32 r;
            scale.x = 1.0f;
            switch (self->substate) {
            case 0:
                if (self->substate0Duration == 0.0f) {
                    r = 0.1f;
                } else {
                    r = 1.0f - (g_gameClock.time - self->substateStartTime) / self->substate0Duration;
                    if (r < 0.1f) {
                        r = 0.1f;
                        scale.z = scale.y = r;
                        break;
                    }
                    r = ClampRange(r, 0.1f, 1.0f);
                }
                scale.z = scale.y = r;
                break;
            case 1:
                if (g_player != 0 && self->beamObject != 0) {
                    f32 w;
                    if (self->substate1Duration == 0.0f) {
                        w = 1.0f;
                    } else {
                        w = ClampRange((g_gameClock.time - self->substateStartTime) / self->substate1Duration, 0.0f, 1.0f);
                    }
                    Vec4 blend;
                    Vu0::Q(blend) = Vu0::MulXSum(Vu0::Q(self->worldPos), Vu0::Scalar(1.0f - w), Vu0::Q(((Collider*)g_player)->worldPos), Vu0::Scalar(w));
                    DrawBeamBetweenPoints(self->beamObject, (PlacedObject*)camera, &blend, &(g_player)->worldPos, 10.0f, drawTransform.outerFade);
                }
                r = 0.1f;
                scale.z = scale.y = r;
                break;
            case 2:
                if (self->substate2Duration == 0.0f) {
                    r = 1.0f;
                } else {
                    r = (g_gameClock.time - self->substateStartTime) / self->substate2Duration;
                    r = ClampRange(r, 0.1f, 1.0f);
                }
                scale.z = scale.y = r;
                break;
            }
            break;
        }
        }
        if (self->state >= 0) {
            if (self->state < 4) {
                tgt = self;
            } else if (self->state < 8) {
                tgt = self->phaseObject;
            }
        }
        BuildScaledTransformMatrix((f32*)&self->worldPos, (f32 (*)[4])&self->worldRot, (f32*)&scale, (f32 (*)[4])&drawTransform);
        tgt->desc02()->queueModelParts(tgt, camera, &drawTransform);
    }
}

// A sequenced object may contact anything.
s32 TestSequencedObjectMayContact() { return 1; }

// Whether a collider may be taken by a sequenced object: not one with bit 43 set, the active
// switched collider, the object's own root or an excluded object (and its own flag clear).
s32 IsSequencedObjectCandidate(TimedObject* self, Collider* other)
{
    if ((other->colliderFlags & (1UL << 43)) != 0 || (void*)other->root == GetActiveSwitchedCollider() || other->root == self->root || IsObjectExcluded(self, other) != 0) {
        return 0;
    }
    s64 t = (s64)other->flagsHi;
    return ((s32)t ^ 1) & 1;
}

// Slot 72 of class 0x32: picks the state from the player's place (inside the object or not, and
// which way it faces by the mode), writing 2 or 6 into state when nothing stands between.
void ChooseSequencedObjectState(TimedObject* self, s32* state)
{
    Vec4 delta;
    Collider** list;
    s32 count;
    // Only a player the burn can hurt, standing inside the object
    if (g_player == 0) {
        return;
    }
    if (((s32 (*)(Player*, s32))((void**)g_player->desc)[79])(g_player, HIT_KIND_BURN) != 0) {
        return;
    }
    Player* pl = g_player;
    if (IsPointInsideCollider(self, &pl->worldPos) == 0) {
        return;
    }
    // Invisible Sly is never seen, a sneaking one only from the side his sneak faces, and one in
    // the barrel only while it moves
    if (pl == g_player && pl->state == 6) {
        Vu0::Q(delta) = Vu0::Sub(Vu0::Q(pl->worldPos), Vu0::Q(self->worldPos));
        delta.z = 0.0f;
        Vu0::Q(delta) = Vu0::NormalizeOr(Vu0::Q(delta), Vu0::Q(g_unitXVector));
        switch (g_player->contextMode) {
        case PLAYER_CONTEXT_MODE_INVISIBLE:
            return;
        case PLAYER_CONTEXT_MODE_SNEAK:
            if (0.0f < Vu0::ToFloat(Vu0::Dot(Vu0::Q(delta), Vu0::Q(g_player->worldRot.r[0])))) {
                return;
            }
            break;
        case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
            if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(delta), Vu0::Q(g_player->worldRot.r[0]))) < 0.0f) {
                return;
            }
            break;
        case PLAYER_CONTEXT_MODE_BARREL:
            if (g_player->subState == PLAYER_SUBSTATE_CONTEXT_IDLE) {
                return;
            }
            break;
        }
    }
    // Fire when nothing stands between the object and the player
    PushBackMemoryMark();
    Vec4* at = &pl->worldPos;
    GatherCollidersInBox(self->world, 0, at, &self->root->worldPos, (s32 (*)(void*, Collider*))IsSequencedObjectCandidate, self, &count, &list);
    if (FindNearestSpanObject(1, &self->worldPos, at, count, list, 0) == 0) {
        *state = self->repeating == 0 ? 2 : 6;
    }
    PopBackMemoryMark();
}

// Sets whether the object repeats and enters state 5 (repeating) or 1.
void SetSequencedObjectMode(SequencedObject* self, s32 value)
{
    s32 m = 5;
    self->repeating = value;
    if (!value) {
        m = 1;
    }
    self->desc30()->enterState(self, m);
}

// Asks a sequenced object to end: goes to state 3 (or 7 when it repeats) unless it is in state 8,
// and remembers a trigger that fired less than 0.2 s ago as held.
void RequestSequencedObjectEnd(SequencedObject* self)
{
    if (self->state != 8) {
        self->desc30()->enterState(self, self->repeating == 0 ? 3 : 7);
    }
    StateTrigger* r = self->trigger;
    if (r != 0) {
        if (r->state == 1) {
            if (__builtin_fabsf(g_gameClock.time - r->stateTime) < 0.2f) {
                self->triggerHeld = r->state;
            }
        }
    }
}

// Marks a sequenced object as repeating and sends it to state 3, unless it is in state 8.
void FinishSequencedObject(SequencedObject* self)
{
    if (self->repeating == 0) {
        self->repeating = 1;
        if (self->state != 8) {
            self->desc30()->enterState(self, 3);
        }
    }
}

// State change of a sequenced object: leaving state 6 ends its substate, leaving 8 drops the held
// trigger, entering 6 starts substate 0; then the common EnterTimedObjectState.
void EnterSequencedObjectState(SequencedObject* self, s32 s)
{
    if (self->state != s) {
        switch (self->state) {
        case -1: case 0: case 1: case 2: case 3: case 4: case 5: case 7:
            break;
        case 6:
            EnterSequencedSubstate(self, -1);
            break;
        case 8:
            self->triggerHeld = 0;
            break;
        }
        switch (s) {
        case 6:
            EnterSequencedSubstate(self, 0);
            break;
        case 0: case 1: case 2: case 3: case 4: case 5: case 7: case 8:
            break;
        }
        EnterTimedObjectState(self, s);
    }
}

// Switches the sequenced object's substate (state 6's parts: 0 waiting, 1 the beam, 2 the end):
// leaving 1 stops its sound; entering 0 or 2 sets the aim attachment's mode to 4 or 0, entering 1
// starts sound 0x1B; records the time.
void EnterSequencedSubstate(SequencedObject* self, s32 substate)
{
    if (self->substate == substate) return;
    switch (self->substate) {
    case -1:
        break;
    case 0:
        break;
    case 1:
        StopSoundRecord((PlayingSound*)self->sound, 0);
        break;
    case 2:
        break;
    }
    switch (substate) {
    case -1:
        break;
    case 0:
        if (self->aimAttachment != 0) {
            ((TimedAimRecord*)self->aimAttachment)->nearKey = 4;
        }
        break;
    case 1:
        StartSoundEffect(0x1B, (PlayingSound**)&self->sound, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        break;
    case 2:
        if (self->aimAttachment != 0) {
            ((TimedAimRecord*)self->aimAttachment)->nearKey = 0;
        }
        break;
    }
    self->substate = substate;
    self->substateStartTime = g_gameClock.time;
}

// Initialiser of the blink object: the timed object's, with its animation ranges and frame
// unset (-1).
void InitBlinkObject(BlinkObject* self)
{
    InitTimedObject(self);
    self->animB.first = -1;
    self->animB.last = -1;
    self->animC.first = -1;
    self->animC.last = -1;
    self->animA.first = -1;
    self->animA.last = -1;
    self->blinkFrame = -1;
}

// Start of a blink object: finds its blink element (the first of kind 1 with f14 set) and enters
// its initial state.
void SetupBlinkObject(BlinkObject* self)
{
    StartPlacedObject(self);
    for (s32 i = 0; i < self->elemCount; i++) {
        PlacedObjectElement* it = self->elems[i];
        if (it->kind == 1 && it->f14 != 0) {
            self->blinkElem = it;
            break;
        }
    }
    self->desc30()->enterState(self, self->initialState);
}

// Per-frame state update of the blink object: moves between begin, active, blink (3 and 7) and end
// states by their durations (active turns to blink after blinkDuration if not negative), lets
// method 0x48 change the state, restarts after restartDelay when the trigger is not held, passes
// the state to method 0x4D and sets the frame.
void UpdateBlinkObject(BlinkObject* self, f32 dt)
{
    s32 state;

    UpdateTimedObject(self, dt);
    state = self->state;
    switch (state) {
    case 0:
        if (self->beginDuration < g_gameClock.time - self->stateStartTime) {
            state = 1;
        }
        break;
    case 1:
        if (0.0f <= self->blinkDuration) {
            if (self->blinkDuration < g_gameClock.time - self->stateStartTime) {
                state = 3;
                break;
            }
        }
        if (self->desc30()->chooseNextState != 0) {
            self->desc30()->chooseNextState(self, &state);
        }
        break;
    case 3:
        if (self->endDuration < g_gameClock.time - self->stateStartTime) {
            state = 8;
        }
        break;
    case 4:
        if (self->beginDuration < g_gameClock.time - self->stateStartTime) {
            state = 5;
        }
        break;
    case 5:
        if (0.0f <= self->blinkDuration) {
            if (self->blinkDuration < g_gameClock.time - self->stateStartTime) {
                state = 7;
                break;
            }
        }
        if (self->desc30()->chooseNextState != 0) {
            self->desc30()->chooseNextState(self, &state);
        }
        break;
    case 7:
        if (self->endDuration < g_gameClock.time - self->stateStartTime) {
            state = 8;
        }
        break;
    case 8:
        if (self->triggerHeld == 0) {
            if (self->restartDelay < g_gameClock.time - self->stateStartTime) {
                switch (self->repeating) {
                case 0:
                    state = 0;
                    break;
                case 1:
                    state = 4;
                    break;
                }
            }
        }
        break;
    }
    self->desc30()->enterState(self, state);
    SetBlinkObjectFrame(self);
}

// The event a blinking object sends an object other than the player that touched it: itself as
// source, the toucher as target at its position, and the unit z as velocity. The pointer is
// `const` so that the frame address goes straight into FillMemory's argument register
// (docs/toolchain/gcse.md, "A clear and a send of one event record").
inline void InitTouchEvent(ObjectEvent* const ev, BlinkObject* blinker, Collider* toucher, const Vec4* velocity)
{
    FillMemory(ev, 0, 0x40);
    ev->target = toucher;
    ev->source = blinker;
    ev->pos = toucher->worldPos;
    ev->velocity = *velocity;
}

// Looks through the owner's contacts for those whose part is this object and whose other body is
// accepted by its accept lists; unless it is resuming, sets the new state to 2 (or 6 when
// repeating) and, for those states, notifies the player (and stops the track player when it
// accepts) or sends another object an event (DeliverObjectEvent).
void ChooseBlinkObjectState(BlinkObject* self, s32* out)
{
    HitRequest buf;
    ObjectEvent req;
    Collider* owner = (Collider*)self->root;
    s32 lastSide = 1;       // a contact has two ends: end[lastSide - x] is the other one
    ContactRow03* l = owner->contacts->head;
    if (l != 0) {
        do {
            BodyContact* n = l->head;
            if (n != 0) {
                do {
                    s32 x = owner != n->end[0].body;
                    ContactEnd03* b = &n->end[lastSide - x];
                    ContactEnd03* a = &n->end[x];
                    Collider* o = b->body;
                    if (a->part == self && IsObjectInAcceptLists(self, o) != 0) {
                        if (self->resuming == 0) {
                            *out = self->repeating == 0 ? 2 : 6;
                        }
                        if ((u32)(*out - 5) < 2) {
                            if (o == g_player) {
                                InitHitRequest(&buf, HIT_KIND_SHOCK, self);
                                if (g_player->desc05()->applyHit(g_player, &buf) != 0) {
                                    StopTrackPlayer(self);
                                }
                            } else {
                                InitTouchEvent(&req, self, o, &g_unitZVector);
                                DeliverObjectEvent(&req, 0, 0);
                            }
                        }
                    }
                    n = n->next;
                } while (n != 0);
            }
            l = l->next;
        } while (l != 0);
    }
}

// Sets whether the object repeats and enters state 5 (repeating) or 1.
void SetBlinkObjectMode(BlinkObject* self, s32 mode)
{
    self->repeating = mode;
    self->desc30()->enterState(self, mode == 0 ? 1 : 5);
}

// Same as RequestSequencedObjectEnd, for a blink object.
void RequestBlinkObjectEnd(BlinkObject* self)
{
    if (self->state != 8) {
        self->desc30()->enterState(self, self->repeating == 0 ? 3 : 7);
    }
    StateTrigger* r = self->trigger;
    if (r != 0) {
        if (r->state == 1) {
            if (__builtin_fabsf(g_gameClock.time - r->stateTime) < 0.2f) {
                self->triggerHeld = r->state;
            }
        }
    }
}

// Marks a blink object as repeating; with a negative blink duration it also leaves state 1 for 3
// or state 5 for 7.
void FinishBlinkObject(BlinkObject* self)
{
    self->repeating = 1;
    if (self->blinkDuration < 0.0f) {
        self->resuming = 0;
        switch (self->state) {
        case 1:
            self->desc30()->enterState(self, 3);
            break;
        case 5:
            self->desc30()->enterState(self, 7);
            break;
        }
    }
}

// Enters a new state of the blink object (nothing if unchanged): leaving 1 or 5 it stops the sound
// and saves the start time, leaving 8 clears the trigger; entering 1 or 5 starts its sound (15 or
// 27), and 2 or 6 mark it as resuming, in which case the state becomes 1 or 5 with the saved start
// time.
void EnterBlinkObjectState(BlinkObject* self, s32 n)
{
    if (self->state == n) return;
    switch (self->state) {
    case 1:
    case 5:
        StopSoundRecord((PlayingSound*)self->sound, 0);
        self->savedStartTime = self->stateStartTime;
        break;
    case 8:
        self->triggerHeld = 0;
        self->resuming = 0;
        break;
    }
    switch (n) {
    case 1:
        StartSoundEffect(15, (PlayingSound**)&self->sound, self, 0, 2000.0f, 500.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        break;
    case 2:
    case 6:
        self->resuming = 1;
        break;
    case 3:
    case 4:
    case 7:
        break;
    case 5:
        StartSoundEffect(27, (PlayingSound**)&self->sound, self, 0, 2000.0f, 500.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        break;
    }
    EnterTimedObjectState(self, n);
    if (self->resuming != 0 && (n == 2 || n == 6)) {
        self->state = (n == 2) ? 1 : 5;
        self->stateStartTime = self->savedStartTime;
    }
}

// Chooses the frame of the blink object's element from its state: one of the three animation ranges
// (A for states 0, 4 and 8, B for 1, C for 5), looping or ping-ponging over its duration; in states
// 3 and 7 it blinks, alternating at blinkRate per second between the range and the fixed
// blinkFrame.
void SetBlinkObjectFrame(BlinkObject* self)
{
    s32 first, last, mode, frame;
    f32 duration, start;

    switch (self->state) {
    case 0:
    case 4:
    case 8:
        first = self->animA.first;
        last = self->animA.last;
        duration = self->animA.duration;
        mode = self->animA.mode;
        start = self->stateStartTime;
        break;
    case 1:
        first = self->animB.first;
        last = self->animB.last;
        duration = self->animB.duration;
        mode = self->animB.mode;
        start = self->stateStartTime;
        break;
    case 3:
        frame = (s32)((g_gameClock.time - self->stateStartTime) / (1.0f / self->blinkRate)) % 2;
        if (frame != 0) {
            first = self->animB.first;
            last = self->animB.last;
            duration = self->animB.duration;
            mode = self->animB.mode;
            start = self->savedStartTime;
        } else {
            first = self->blinkFrame;
            last = first;
        }
        break;
    case 7:
        frame = (s32)((g_gameClock.time - self->stateStartTime) / (1.0f / self->blinkRate)) % 2;
        if (frame != 0) {
            first = self->animC.first;
            last = self->animC.last;
            duration = self->animC.duration;
            mode = self->animC.mode;
            start = self->savedStartTime;
        } else {
            first = self->blinkFrame;
            last = first;
        }
        break;
    case 5:
        first = self->animC.first;
        last = self->animC.last;
        duration = self->animC.duration;
        mode = self->animC.mode;
        start = self->stateStartTime;
        break;
    }

    // Step through the range over its duration: looping (mode 0) or back and forth (mode 1)
    s32 count = last - first + 1;
    if (count == 1 || duration <= 0.0f) {
        frame = first;
    } else {
        switch (mode) {
        case 0:
            frame = (s32)((g_gameClock.time - start) / (duration / (f32)count)) % count;
            break;
        case 1: {
            s32 period = count * 2 - 2;
            frame = (s32)((g_gameClock.time - start) / (duration / (f32)period)) % period;
            if (frame >= count)
                frame -= (frame - count + 1) * 2;
            break;
        }
        }
        frame += first;
    }
    // the cursor at 0x10 of the element overlaps PlacedObjectElement::f14 (no field of PlacedObjectElement covers it)
    SetCursorFrame((AnimCursor*)((u8*)self->blinkElem + 0x10), frame);
}
