// SPDX-License-Identifier: CC0-1.0
// The file from 0x14B6A8 to 0x14D0A8 (its .rodata from 0x249EF0, its .data from 0x261C90, its
// .bss from 0x27C00C): the rest of the chickens (class 0x11, from UpdateChickenFleeGoal), the bomb roosters
// (class 0x12) and the chicken hunt's manager (class 0x68) of Down Home Cooking. Its .rodata provably starts here: UpdateChickenFleeGoal's FLT_MAX lies on 16 at
// 0x249EF0, after 12 bytes of zeros that follow UpdateTargetCameraController's last jump table, the linker's
// padding before a new file's .rodata. Its start in the code is a choice: any function start
// from 0x14A7B8 to 0x14B6A8 links to the same bytes, and the functions between them could belong
// to camera_controller.cpp, to this file or to a third (camera_controller.cpp says why; they
// are now item_column.cpp, symmetric_solve.cpp and agent_registration.cpp, cut by role only). Classes 0x11, 0x12
// and 0x68 share it, since all three read the static g_chickenHuntManager. Its name is ours, after its
// largest family, the chicken hunt manager (class 0x68), which holds most of its code.
#include "point_graph_object.h"
#include "common.h"
#include "render_frame.h"
#include "game_clock.h"
#include "minigame_stage.h"
#include "hit_kind.h"
#include "asm_func.h"
#include "switched_collider.h"
#include "pickup.h"
#include "world.h"
#include "camera.h"
#include "game_progress.h"
#include "effect.h"
#include "screen_element.h"
#include "font.h"
#include "chicken_hunt.h"
#include "pooled_object.h"
#include "masked_collider.h"
#include "object_link.h"
#include "assist_controller.h"
#include "shapes.h"
#include "object_pool.h"
#include "hit_request.h"
#include "object_event.h"
#include "vu0.h"
#include "scope_marker.h"
#include "mul_rotation.h"
#include "pad_record.h"
#include "ramp_profile.h"
#include "object_finder.h"
#include "globals.h"
#include "functions/agent.h"
#include "functions/agent_registration.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/object_pool.h"
#include "functions/oscillator.h"
#include "functions/path_follower.h"
#include "functions/placed_object.h"
#include "functions/point_graph.h"
#include "functions/pooled_object.h"
#include "functions/screen_element.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/warp_menu.h"
#include "functions/world.h"
#include "sin_cos_pair.h"

// An agent of the world's list at +0x1CCC (linked at +0xC10), seen as its table of slots:
// slot 0x50 takes a hit request (ChooseBombRoosterState, HandleBombRoosterObjectEvent).
typedef void (*AgentMessageFn)(void* self, void* request);

struct ListedAgentView {
    AgentMessageFn* vtbl;
    u8 pad0[0xC10 - 4];
    ListedAgentView* next;
};

// The 32-byte block ChooseBombRoosterState builds its hit request in (InitHitRequest fills the
// first 16 bytes; the frame has room for 32).
struct HitRequestBuffer {
    s32 words[8];
};

// The active collider seen as its table of slots: slot 81 (UpdateChickenHuntManager, CountWhackedChicken).
typedef void (*ColliderSlotFn)(void* self);

struct ColliderSlots { ColliderSlotFn* vtbl; };

typedef s32 (*ColliderQueryFn)(void* self);

struct ColliderQuerySlots { ColliderQueryFn* vtbl; };

typedef Chicken* (*TargetOfFn)(Chicken* self);

// The coefficients of a quadratic in the count's fraction (ChickenHuntCurve::Eval).
struct Quadratic {
    f32 a;
    f32 b;
    f32 c;
};

// The helpers ComputeChickenHuntRates maps the count's fraction with: a quadratic, a clamp, a blend.
struct ChickenHuntCurve {
    static f32 Eval(Quadratic* q, f32 t) { return q->a + t * (q->b + t * q->c); }
    static f32 Limit(f32 g, f32 lo, f32 hi)
    {
        if (g < lo) return lo;
        if (hi < g) return hi;
        return g;
    }
    static f32 Lerp(f32 s, f32 a, f32 b) { return (1.0f - s) * a + s * b; }
};

// ChickenHuntManager::blend, the blend of the two parameter sets, as ComputeChickenHuntRates reads it: pairs of
// limits and the quadratics that pick between them.
struct BlendedChickenHuntParams {
    f32 agentCountFrom;
    f32 agentCountTo;
    u8 pad08[8];
    Quadratic q10;
    u8 pad1C[4];
    f32 delayMinFrom;
    f32 delayMaxFrom;
    f32 delayMinTo;
    f32 delayMaxTo;
    Quadratic q30;
    u8 pad3C[4];
    f32 triggerFraction;
    f32 waitMinFrom;
    f32 waitMaxFrom;
    f32 waitMinTo;
    f32 waitMaxTo;
    u8 pad54[0xC];
    Quadratic q60;
    u8 pad6C[4];
    f32 clipSpeedFrom;
    f32 clipSpeedTo;
    u8 pad78[8];
    Quadratic q80;
    u8 pad8C[4];
    f32 speedFrom;
    f32 speedTo;
    u8 pad98[8];
    Quadratic qA0;
};

void RemoveBombRooster(ChickenHuntManager* self, BombRooster* agent);
void RaiseAssistForChickenHuntResult(ChickenHuntManager* self);
void ReleaseBombRoosterPair(ChickenHuntManager* self);
void ReleaseChickenAtRandomSpawn(ChickenHuntManager* self);
void ComputeChickenHuntRates(ChickenHuntManager* self);
void CountWhackedChicken(ChickenHuntManager* self, Chicken* chicken);
void EndChickenHuntOnTimeout(TimerElement* timer, s32 mode);

// The file's statics (.bss from 0x27C00C).
static ChickenHuntManager* g_chickenHuntManager;  // the chicken hunt manager, set by its set-up (InitChickenHuntManager)

s32 g_chickenGoalPeriod = 4;
f32 g_chickenNearRadius = 900.0f;
f32 g_chickenFarRadius = 1200.0f;
ObjectLink g_chickenHuntManagerLinks[3] = { { 5, 0x3F8, 0x420 }, { 5, 0x3F9, 0x424 }, { 1, 0x3FA, 0x428 } };

// Chooses where an agent heads next. In states 12 and 13, every few frames (staggered by its
// number), it tries 16 directions around the circle and scores each probe point (walls, its
// target, the other agents' paths, the turn needed); the lowest score becomes the goal point. In
// state 4 it stays put; other states use the default update.
void UpdateChickenFleeGoal(Chicken* self, s32 flag)
{
    typedef Vu0::Vec Vec;
    switch (self->state) {
    // Fleeing: pick the best of 16 headings
    case 12:
    case 13:
        if (g_frameCount % g_chickenGoalPeriod == self->number % g_chickenGoalPeriod) {
            f32 step = 0.3926991f;
            f32 best = 3.40282347e+38f;
            f32 angle = self->heading;
            f32 frac;
            Vec4 bestPos;
            Vec4 probe;
            SinCosPair dir;
            for (s32 i = 0; i < 16; i++) {
                SetSinCosPair(angle, &dir);
                f32 score = 0.0f;
                Vu0::Set(probe, Vu0::MulAddX(Vec::Of(self->worldPos), Vec::Of(*(Vec4*)&dir), Vec::Scalar(3000.0f)).q);
                // Penalise a probe the path graph cuts short: the earlier the wall, the worse
                if (self->pathGraph != 0) {
                    ColliderSpan hits[8];
                    ScopeMarker scope;
                    s32 r = CollectSegmentSpansInPlaneTree((PlaneNode*)self->pathGraph->graph.faces, &self->worldPos, &probe, 8, hits);
                    switch (r) {
                    case 0:
                        frac = 1.0f;
                        break;
                    case 1:
                        if (hits[0].time[0] == 0.0f && hits[0].time[1] == 1.0f) {
                            break;
                        }
                        if (hits[0].time[0] != 0.0f) {
                            frac = hits[0].time[0];
                            break;
                        }
                    default:
                        frac = hits[0].time[1];
                        break;
                    }
                    f32 v = (0.75f - frac) * 1.3333334f;
                    f32 lo = 0.0f;
                    f32 hi = 1.0f;
                    f32 c;
                    if (v < lo) {
                        c = 0.0f;
                    } else if (hi < v) {
                        c = hi;
                    } else {
                        c = v;
                    }
                    score = score + c * 4.0f;
                }
                // Penalise running into the target's path over the next 3 seconds
                Chicken* tgt = ((TargetOfFn)((void**)self->desc)[0x198 / 4])(self);
                if (tgt != 0) {
                    Vec4 other;
                    Vec from = Vec::Of(tgt->worldPos);
                    Vec weight = Vec::Scalar(3.0f);
                    Vec vel = Vec::Of(tgt->velocity);
                    Vu0::Q(other) = Vu0::MulAddX(from, vel, weight).q;
                    Vec4 onA;
                    Vec4 onB;
                    f32 d;
                    FindClosestPointsOnSegments(&self->worldPos, &probe, &tgt->worldPos, &other, (f32*)&onA, &d, &onB);
                    f32 q = d / ((tgt->outerRadius + self->outerRadius) * 5.0f);
                    f32 hi = 1.0f;
                    if (q < 0.0f) {
                        q = 0.0f;
                    } else if (hi < q) {
                        q = hi;
                    }
                    score = score + (1.0f - q) * 3.0f;
                }
                // A smaller penalty for crossing another agent's path
                f32 next = angle + step;
                for (Chicken* o = (Chicken*)self->world->listedAgents.head; o != 0;
                     o = *(Chicken**)&o->listLink) {
                    if (o == self) {
                        continue;
                    }
                    Vec4 other;
                    Vec from = Vec::Of(o->worldPos);
                    Vec weight = Vec::Scalar(3.0f);
                    Vec vel = Vec::Of(o->velocity);
                    Vu0::Q(other) = Vu0::MulAddX(from, vel, weight).q;
                    Vec4 onA;
                    Vec4 onB;
                    f32 d;
                    FindClosestPointsOnSegments(&self->worldPos, &probe, &o->worldPos, &other, (f32*)&onA, &d, &onB);
                    f32 q = d / ((o->outerRadius + self->outerRadius) + (o->outerRadius + self->outerRadius));
                    f32 hi = 1.0f;
                    if (q < 0.0f) {
                        q = 0.0f;
                    } else if (hi < q) {
                        q = hi;
                    }
                    score = score + (1.0f - q) * 0.5f;
                }
                // And a cost for the turn away from the current heading
                f32 turn = WrapAngle(angle - self->heading) * 0.31830987f;
                score = score + (__builtin_fabsf(turn) + __builtin_fabsf(turn));
                if (score < best) {
                    best = score;
                    bestPos = probe;
                }
                angle = WrapAngle(next);
            }
            SetAgentGoalPoint(self, &bestPos);
        }
        break;
    case 4:
        if (flag != 0) {
            SetAgentGoalPoint(self, &self->worldPos);
        }
        break;
    default:
        UpdateAgentGoal(self, flag);
        break;
    }
}

// Tells whether an agent is free to take part: not while pad select is held or in states 4, 0xB
// or 0x10, and only when its target is near (within the near radius and in front of the target's
// velocity), with a hysteresis out to the far radius.
s32 CanChickenSeeTarget(Chicken* self)
{
    if (IsPadSelectFlagHeld(self->world) != 0) {
        return 0;
    }
    switch (self->state) {
    case 4:
    case 0xB:
    case 0x10:
        return 0;
    }
    PlacedObject* target = (PlacedObject*)self->desc08()->selectTarget(self);
    if (target == 0) {
        return 0;
    }
    u128 gap = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(target->worldPos));
    u128 gap2 = gap;
    f32 dist = Vu0::ToFloat(Vu0::Length(gap));
    if (self->targetNear != 0) {
        if (g_chickenFarRadius < dist) {
            self->targetNear = 0;
        }
        return self->targetNear;
    }
    if (dist < g_chickenNearRadius) {
        u128 facing = Vu0::NormalizeOr(Vu0::Q(target->velocity), Vu0::Q(g_unitXVector));
        u128 facing2 = facing;
        u128 toward = Vu0::NormalizeOr(gap2, Vu0::Q(g_unitXVector));
        if (0.3f < Vu0::ToFloat(Vu0::Dot(facing2, toward))) {
            self->targetNear = 1;
        }
    }
    return self->targetNear;
}

// Event handler of a chicken: ignored in states 0xB and 0x10; otherwise the agent's own
// handler, which then clears its targetNear flag.
s32 HandleChickenObjectEvent(Chicken* self, ObjectEvent* ev)
{
    if (self->state == 0x10) {
        return 1;
    }
    if (self->state == 0xB) {
        return 1;
    }
    if (HandleAgentObjectEvent(self, ev) == 0) {
        return 0;
    }
    self->targetNear = 0;
    return 1;
}

// State change of a chicken: state 0xB adds it to the count and frees its slot;
// state 0xC frees its slot and sets its animation speed from the manager.
void EnterChickenState(Chicken* self, s32 evt, Animation* arg)
{
    EnterAgentState(self, evt, arg);
    switch (self->state) {
    case 0xB:
        CountWhackedChicken(g_chickenHuntManager, self);
        if (((ChickenHuntSpawn*)self->slot) != 0) { ((ChickenHuntSpawn*)self->slot)->taken = 0; self->slot = 0; }
        break;
    case 0xC:
        if (((ChickenHuntSpawn*)self->slot) != 0) { ((ChickenHuntSpawn*)self->slot)->taken = 0; self->slot = 0; }
        SetAnimationPlayerSpeed(self->statePlayer, g_chickenHuntManager->chickenRunSpeed);
        break;
    }
}

// Chooses an agent's next state; when the agent is in contact with the active switched collider
// it sends it a message and goes to state 0xB, and puts every other agent of kind 0x12 that
// touches it into state 0xB too.
s32 ChooseBombRoosterState(BombRooster* self)
{
    s32 result = ChooseAgentState(self);
    if (result == 0xB) return result;
    ListedAgentView* n = (ListedAgentView*)GetActiveSwitchedCollider();
    if (n != 0 && IsContactBetweenParts(self, n) != 0) {
        HitRequestBuffer buf;
        InitHitRequest((HitRequest*)&buf, HIT_KIND_KNOCKBACK, self);
        result = 0xB;
        n->vtbl[0x50](n, &buf);
    }
    for (ListedAgentView* x = (ListedAgentView*)self->world->listedAgents.head; x != 0; x = x->next) {
        if (x != (void*)self && IsObjectOfKind((BaseObject*)x, 0x12) != 0 && IsContactBetweenParts(self, x) != 0) {
            ChangeAgentState((Agent*)x, 0xB, 0);
        }
    }
    return result;
}

// Whether the bomb rooster can be used: not while the pad select flag is held, and not in
// states 0xB or 0x10.
s32 CanBombRoosterSeeTarget(BombRooster* self)
{
    if (IsPadSelectFlagHeld(self->world) != 0) return 0;
    if (self->state == 0xB || self->state == 0x10) return 0;
    return 1;
}

// Event handler of a bomb rooster: ignored in states 0xB and 0x10; otherwise the agent's own
// handler, and when the event came from the active switched collider it sends that a hit request
// (slot 0x50).
s32 HandleBombRoosterObjectEvent(BombRooster* self, ObjectEvent* ev)
{
    if (self->state == 0x10 || self->state == 0xB) return 1;
    if (HandleAgentObjectEvent(self, ev) == 0) return 0;
    ListedAgentView* found = (ListedAgentView*)GetActiveSwitchedCollider();
    ListedAgentView* n = (ListedAgentView*)ev->source;
    if (n == found) {
        HitRequest buf;
        InitHitRequest(&buf, HIT_KIND_KNOCKBACK, self);
        n->vtbl[0x50](n, &buf);
    }
    return 1;
}

// State change of a bomb rooster: state 0xB counts one contact down on the manager and frees its
// slot; state 0xC frees its slot and sets its animation speed from its own clip speed.
void EnterBombRoosterState(BombRooster* self, s32 evt, Animation* arg)
{
    EnterAgentState(self, evt, arg);
    switch (self->state) {
    case 0xB:
        RemoveBombRooster(g_chickenHuntManager, self);
        if (((ChickenHuntSpawn*)self->slot) != 0) {
            ((ChickenHuntSpawn*)self->slot)->taken = 0;
            self->slot = 0;
        }
        break;
    case 0xC:
        if (((ChickenHuntSpawn*)self->slot) != 0) {
            ((ChickenHuntSpawn*)self->slot)->taken = 0;
            self->slot = 0;
        }
        SetAnimationPlayerSpeed(self->statePlayer, self->clipSpeed);
        break;
    }
}

extern const ChickenHuntParams g_defaultChickenHuntParams = {
    { 0x41000000, 0x40C00000, 0x00000000, 0x00000000, 0x00000000, 0x3F800000, 0x00000000, 0x00000000, 0x3E99999A, 0x3F19999A, 0x3F4CCCCD, 0x3FA66666, 0x00000000, 0x3F800000, 0x00000000, 0x00000000, 0x3E99999A },
    { 3.5f, 5.0f }, { 2.0f, 2.5f },
    { 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x3F800000, 0x00000000, 0x00000000, 0x3F59999A, 0x3F800000, 0x00000000, 0x00000000, 0x00000000, 0x3F800000, 0x00000000, 0x00000000, 0x3F4CCCCD, 0x3F800000, 0x00000000, 0x00000000, 0x00000000, 0x3F800000, 0x00000000, 0x00000000 }
};

// Sets the chicken hunt manager's defaults: a maximum amount of 50, a 90 second timer, the default
// parameter set for both sets (the second with its two wait ranges set to 12), and registers itself as the
// one chicken hunt manager.
void InitChickenHuntManager(ChickenHuntManager* self)
{
    InitPlacedObject(self);
    self->chickenGoal = 50;
    self->timeLimit = 90.0f;
    ChickenHuntParams params = g_defaultChickenHuntParams;
    self->params0 = params;
    self->params1 = params;
    self->params1.waitFrom.Set(12.0f, 12.0f);
    self->params1.waitTo.Set(12.0f, 12.0f);
    self->timer.Init();
    self->nextRoosterTime = 3.4028235e+38f;
    self->maxBombRoosters = 2;
    self->roostersStarted = 0;
    g_chickenHuntManager = self;
}

// Start of the chicken hunt manager: resolves its links, creates its state walker (at CHICKEN_HUNT_STAGE_START), finds
// the slots' objects, animations and anchors, and blends its two parameter sets (44 floats) by a
// quadratic of the current entry's value, then computes the outputs.
void StartChickenHuntManager(ChickenHuntManager* self)
{
    s32 i = 0;
    StartPlacedObject(self);
    ResolveObjectLinks(self, 3, g_chickenHuntManagerLinks);
    self->stageWalker = CreateStateWalker((StateGraph*)self->stageGraph, 0, CHICKEN_HUNT_STAGE_START, 0);
    GetStateWalkerCurrentKey((StateWalker*)self->stageWalker, &self->lastStage);
    AddStateWalkerListener((StateWalker*)self->stageWalker, (PlacedObject**)self);
    // Each spawn's object, its release animation and its anchor
    for (; i < self->spawnCount; i++) {
        ChickenHuntSpawn* s = &self->spawns[i];
        BaseObject* n = FindFirstObjectByIdMode4(self->world, s->id, self);
        s->obj = n;
        s->animation = FindFirstObjectByIdMode1(n->world, 0x3F7, n);
        s->anchor = FindFirstObjectByIdMode1(n->world, 0x3F6, n);
    }
    // Blend the two parameter sets by a curve of the assist level
    f32* p = self->poly;
    f32 g = g_currentLevel->assistLevel;
    f32 v = self->poly[0] + g * (p[1] + g * p[2]);
    f32 lo = g_unitRange.lo;
    f32 hi = g_unitRange.hi;
    f32 t;
    if (v < lo) {
        t = lo;
    } else if (hi < v) {
        t = hi;
    } else {
        t = v;
    }
    f32 u = 1.0f - t;
    f32* pa = (f32*)&self->params0;
    f32* pb = (f32*)&self->params1;
    f32* po = self->blend;
    for (u32 k = 0; k < 44; k++) {
        *po++ = u * *pa++ + t * *pb++;
    }
    self->maxChickens = (s32)self->blend[0];
    ComputeChickenHuntRates(self);
}

// Recomputes the chicken hunt's rates from its progress (chickens whacked over the goal): the
// chicken delays, the rooster waits, the clip and run speeds and the most chickens out, each a
// blend between two values by a curve of the progress; once the progress passes the trigger
// fraction the bomb roosters start coming.
void ComputeChickenHuntRates(ChickenHuntManager* o)
{
    f32 t = ChickenHuntCurve::Limit((f32)o->chickenCount / (f32)o->chickenGoal, 0.0f, 1.0f);
    BlendedChickenHuntParams* p = (BlendedChickenHuntParams*)o->blend;
    f32 s;

    s = ChickenHuntCurve::Limit(ChickenHuntCurve::Eval(&p->q30, t), g_unitRange.lo, g_unitRange.hi);
    o->chickenDelayMin = ChickenHuntCurve::Lerp(s, p->delayMinFrom, p->delayMinTo);
    o->chickenDelayMax = ChickenHuntCurve::Lerp(s, p->delayMaxFrom, p->delayMaxTo);

    s = ChickenHuntCurve::Limit(ChickenHuntCurve::Eval(&p->q60, t), g_unitRange.lo, g_unitRange.hi);
    o->roosterWaitMin = ChickenHuntCurve::Lerp(s, p->waitMinFrom, p->waitMinTo);
    o->roosterWaitMax = ChickenHuntCurve::Lerp(s, p->waitMaxFrom, p->waitMaxTo);

    o->clipSpeed = ChickenHuntCurve::Lerp(ChickenHuntCurve::Limit(ChickenHuntCurve::Eval(&p->q80, t), g_unitRange.lo, g_unitRange.hi), p->clipSpeedFrom, p->clipSpeedTo);

    o->chickenRunSpeed = ChickenHuntCurve::Lerp(ChickenHuntCurve::Limit(ChickenHuntCurve::Eval(&p->qA0, t), g_unitRange.lo, g_unitRange.hi), p->speedFrom, p->speedTo);

    o->maxChickens = (s32)ChickenHuntCurve::Lerp(ChickenHuntCurve::Limit(ChickenHuntCurve::Eval(&p->q10, t), g_unitRange.lo, g_unitRange.hi), p->agentCountFrom, p->agentCountTo);

    if (p->triggerFraction < t && o->roostersStarted == 0) {
        o->roostersStarted = 1;
        o->nextRoosterTime = g_gameClock.time;
    }
}

// When the time runs out: raises the assist level and extra-life meter as a failure scaled by how
// much was missed, 1 - 0.8 * (count / goal), the ratio clamped to 0..1.
void RaiseAssistForChickenHuntResult(ChickenHuntManager* self)
{
    f32 one = 1.0f;
    f32 ratio = (f32)self->chickenCount / (f32)self->chickenGoal;
    f32 c;
    if (ratio < 0.0f) {
        c = 0.0f;
    } else if (one < ratio) {
        c = 1.0f;
    } else {
        c = ratio;
    }
    RaiseAssistForFailure(&g_assistController, 1.0f - c * 0.8f);
}

// Timer callback: when the time runs out (mode 1) and the stage walker is not heading to or
// already in CHICKEN_HUNT_STAGE_WON, sends it to CHICKEN_HUNT_STAGE_TIMED_OUT and raises the
// assist level by how many chickens were missed.
void EndChickenHuntOnTimeout(TimerElement* timer, s32 mode)
{
    if (mode == 1) {
        s32 t[2];
        GetStateWalkerTargetKey((StateWalker*)g_chickenHuntManager->stageWalker, &t[0]);
        GetStateWalkerCurrentKey((StateWalker*)g_chickenHuntManager->stageWalker, &t[1]);
        if (t[0] != CHICKEN_HUNT_STAGE_WON && t[1] != CHICKEN_HUNT_STAGE_WON) {
            SetStateWalkerTarget((StateWalker*)g_chickenHuntManager->stageWalker, CHICKEN_HUNT_STAGE_TIMED_OUT);
            RaiseAssistForChickenHuntResult(g_chickenHuntManager);
        }
    }
}

// Per-frame update of the chicken hunt manager: while its stage walker is in
// CHICKEN_HUNT_STAGE_PLAYING, releases a pair of bomb roosters and a chicken when their times
// have come, and calls slot 81 of the active switched collider.
void UpdateChickenHuntManager(ChickenHuntManager* self, f32 dt)
{
    s32 tag;
    UpdatePlacedObject(self, dt);
    GetStateWalkerCurrentKey((StateWalker*)self->stageWalker, &tag);
    if (tag == CHICKEN_HUNT_STAGE_PLAYING) {
        if (self->nextRoosterTime < g_gameClock.time) {
            ReleaseBombRoosterPair(self);
        }
        if (self->nextChickenTime < g_gameClock.time) {
            ReleaseChickenAtRandomSpawn(self);
        }
        void* p = GetActiveSwitchedCollider();
        ColliderSlots* o = (ColliderSlots*)p;
        o->vtbl[81](p);
    }
}

// Shows the count caption and the timer while the manager is in CHICKEN_HUNT_STAGE_PLAYING and nothing
// else (menus, a fade) covers the screen; hides them otherwise.
void ShowChickenHuntDisplays(ChickenHuntManager* self)
{
    s32 tag;
    GetStateWalkerCurrentKey((StateWalker*)self->stageWalker, &tag);
    s32 p = 0;
    if (tag == CHICKEN_HUNT_STAGE_PLAYING) {
        p = AreMenusAndFadeClear();
    }
    if (p) {
        g_minigameCountCaption.vt->show(&g_minigameCountCaption);
        g_timerElement.vt->show(&g_timerElement);
    } else {
        g_minigameCountCaption.vt->hide(&g_minigameCountCaption);
        g_timerElement.vt->hide(&g_timerElement);
    }
}

// The manager's parameter block for the set in use (0xB0 bytes each from +0x480).
void* GetChickenHuntParams(ChickenHuntManager* self)
{
    return &self->params0 + self->setIndex;
}

// Adds an entry with the given id to the manager's list of slots.
void AppendChickenHuntSpawn(ChickenHuntManager* self, s32 value)
{
    s32 i = self->spawnCount;
    self->spawnCount = i + 1;
    self->spawns[i].id = value;
}

// Picks a free spawn for each of up to two agents: the farthest from the player (and, for the
// second, from the first's place) among the slots on screen, then any. The slot's size is a named
// stride (as DrawTrailRibbon's): its constant then lives across the loop without a register and is
// rematerialised before the multiply, as retail's `li v1,20` shows; the position and rotation
// pointers are set where they are used, so loop.c hoists them after the wait pointer's address.
void ReleaseBombRoosterPair(ChickenHuntManager* self)
{
    Vec4 anchor;
    Vec4 pos;
    f32 screen[2];
    Vec4 rot[3];
    Vec4* posp;
    s32 made = 0;
    Vec4* rotp;
    f32* wait = &self->roosterWaitMin;
    s32 pass;
    s32 best;
    s32 i;
    f32 bestDist;
    ChickenHuntSpawn* slot;
    void* player;
    s32 slotSize = sizeof(ChickenHuntSpawn);

    // Up to two roosters, while fewer than two are out and the pool has one free
    do {
        if (self->bombRoostersOut >= 2) {
            self->nextRoosterTime = 3.4028235e+38f;
            return;
        }
        ChooseObjectPoolItem(self->bombRoosterPool);
        if (self->bombRoosterPool->chosenObject == 0) {
            return;
        }
        player = GetActiveSwitchedCollider();
        best = -1;
        bestDist = 0.0f;
        pass = 0;
        // The free spawn farthest from the player (and from the first rooster's spawn): on
        // screen in the first pass, anywhere in the second
        do {
            for (i = 0; i < self->spawnCount; i++) {
                ChickenHuntSpawn* cand = &self->spawns[i];
                if (cand->taken != 0 || cand->key != 0) {
                    continue;
                }
                GetObjectWorldPosition((BaseObject*)cand->anchor, (Vec4*)&pos);
                if (pass == 0) {
                    ProjectPointToCamera(g_camera, &((PlacedObject*)cand->obj)->worldPos, screen);
                    if (screen[0] < -1.0f || 1.0f < screen[0] || screen[1] < -1.0f || 1.0f < screen[1]) {
                        continue;
                    }
                }
                f32 dist = Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vu0::Q(((PlacedObject*)player)->worldPos), Vu0::Q(pos))));
                if (made == 1) {
                    dist = dist + Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vu0::Q(anchor), Vu0::Q(pos))));
                }
                if (bestDist < dist) {
                    bestDist = dist;
                    best = i;
                }
            }
            if (best >= 0) {
                break;
            }
            pass++;
        } while (pass < 2);
        if (best < 0) {
            return;
        }
        // Launch the rooster at the spawn's anchor, at rest, and start the spawn's animation
        ObjectPool* h = self->bombRoosterPool;
        BombRooster* agent = (BombRooster*)h->chosenObject;
        slot = (ChickenHuntSpawn*)((u8*)self->spawns + best * slotSize);
        LaunchChosenPoolObject(h, 0);
        posp = &pos;
        rotp = &rot[0];
        GetObjectWorldPosition((BaseObject*)slot->anchor, (Vec4*)posp);
        GetObjectWorldRotation((BaseObject*)slot->anchor, (Mat3*)rotp);
        agent->desc02()->setPosition(agent, posp);
        agent->desc02()->setRotation(agent, (Mat3*)rotp);
        agent->desc02()->setVelocity(agent, (Vec4*)&g_zeroVector);
        agent->desc02()->setSpin(agent, (Vec4*)&g_zeroVector);
        if (made == 0) {
            anchor = pos;
        }
        CreateAnimationPlayerWithoutPresetTargets((Animation*)slot->animation, (BaseObject*)slot->obj, 0.0f, 1.0f, 0, (AnimationPlayer**)&slot->key);
        made++;
        AddAnimationPlayerRecordCallback((AnimationPlayer*)slot->key, (PlacedObject**)self);
        self->bombRoostersOut = self->bombRoostersOut + 1;
        self->nextRoosterTime = g_gameClock.time + RandomFloatInRange(self->roosterWaitMin, wait[1]);
        agent->slot = slot;
        slot->taken = 1;
        agent->clipSpeed = self->clipSpeed;
    } while (made < 2);
}

// Releases one pool object at a random free slot of the chicken hunt manager (when fewer than the
// maximum are out): places it at the slot's anchor with no motion, starts the slot's animation on
// it, counts it and sets the time of the next one from a random delay.
void ReleaseChickenAtRandomSpawn(ChickenHuntManager* self)
{
    ChickenHuntSpawn* list[16];
    f32 position[4];
    f32 rotation[12];
    if (self->chickensOut >= self->maxChickens) {
        self->nextChickenTime = 3.4028235e+38f;
        return;
    }
    ChooseObjectPoolItem(self->chickenPool);
    if (!self->chickenPool->chosenObject) return;
    // A random free spawn
    s32 n = 0;
    for (s32 i = 0; i < self->spawnCount; i++) {
        ChickenHuntSpawn* s = &self->spawns[i];
        if (!s->taken && !s->key) list[n++] = s;
    }
    if (n <= 0) return;
    s32 idx = RandomIntInRange(0, n - 1);
    // Launch the chicken at its anchor, at rest, and start the spawn's animation
    ObjectPool* h = self->chickenPool;
    Chicken* c = (Chicken*)h->chosenObject;
    ChickenHuntSpawn* s = list[idx];
    (void)LaunchChosenPoolObject(h, 0);
    GetObjectWorldPosition((BaseObject*)s->anchor, (Vec4*)position);
    GetObjectWorldRotation((BaseObject*)s->anchor, (Mat3*)rotation);
    c->desc02()->setPosition(c, (Vec4*)position);
    c->desc02()->setRotation(c, (Mat3*)rotation);
    c->desc02()->setVelocity(c, (Vec4*)&g_zeroVector);
    c->desc02()->setSpin(c, (Vec4*)&g_zeroVector);
    CreateAnimationPlayerWithoutPresetTargets((Animation*)s->animation, (BaseObject*)s->obj, 0.0f, 1.0f, 0, (AnimationPlayer**)&s->key);
    AddAnimationPlayerRecordCallback((AnimationPlayer*)s->key, (PlacedObject**)self);
    self->chickensOut = self->chickensOut + 1;
    f32 r = RandomFloatInRange(self->chickenDelayMin, self->chickenDelayMax);
    self->nextChickenTime = g_gameTime + r;
    c->slot = s;
    s->taken = 1;
}

// One bomb rooster less out; when the most were out, the next release waits a random time between
// the rooster waits.
void RemoveBombRooster(ChickenHuntManager* self, BombRooster* agent)
{
    if (self->bombRoostersOut == self->maxBombRoosters) {
        self->nextRoosterTime = g_gameClock.time + RandomFloatInRange(self->roosterWaitMin, self->roosterWaitMax);
    }
    self->bombRoostersOut = self->bombRoostersOut - 1;
}

// Adds a whacked chicken's value to the count (kept between 0 and the goal); at the goal it sends
// the stage walker to CHICKEN_HUNT_STAGE_WON (unless the time ran out first), puts every chicken
// (kind 0x12) into state 0xB and stops the timer. Recomputes the rates and frees one place.
void CountWhackedChicken(ChickenHuntManager* self, Chicken* chicken)
{
    s32 hi = self->chickenGoal;
    s32 v = self->chickenCount + chicken->gaugeValue;
    if (v < 0) {
        v = 0;
    } else {
        if (hi < v) {
            v = hi;
        }
    }
    self->chickenCount = v;
    if (!(v < self->chickenGoal)) {
        s32 agents[32];
        s32 currentKey;
        s32 targetKey;
        GetStateWalkerCurrentKey((StateWalker*)self->stageWalker, &currentKey);
        GetStateWalkerTargetKey((StateWalker*)self->stageWalker, &targetKey);
        void* p = GetActiveSwitchedCollider();
        ColliderQuerySlots* o = (ColliderQuerySlots*)p;
        s32 r = o->vtbl[81](p);
        if (currentKey != CHICKEN_HUNT_STAGE_TIMED_OUT && targetKey != CHICKEN_HUNT_STAGE_TIMED_OUT && r != 2) {
            SetStateWalkerTarget((StateWalker*)self->stageWalker, CHICKEN_HUNT_STAGE_WON);
            s32 n = GatherObjectsById(self->world, 5, 0x12, 0, 0x20, agents);
            if (n > 0) {
                s32 cnt = n;
                s32* q = agents;
                do {
                    ChangeAgentState((Agent*)*q, 0xB, 0);
                    q++;
                } while (--cnt != 0);
            }
        }
        StopTimer(&g_timerElement);
    }
    ComputeChickenHuntRates(self);
    // One chicken less out; when the most were out, the next release waits a random delay
    if (self->chickensOut == self->maxChickens) {
        self->nextChickenTime = g_gameClock.time + RandomFloatInRange(self->chickenDelayMin, self->chickenDelayMax);
    }
    self->chickensOut = self->chickensOut - 1;
}

// Notification handler of the chicken hunt manager: when a slot's animation ends (kind 6) it frees that
// slot; when its state walker changes (kind 0x14) it starts the timer and the amount caption on
// entering CHICKEN_HUNT_STAGE_PLAYING, and stops them when leaving it.
void HandleChickenHuntManagerNotification(ChickenHuntManager* self, s32 kind, void* key)
{
    HandlePlacedObjectNotification(self, kind, key);
    switch (kind) {
    // A spawn's animation ended: the spawn is free again
    case 6: {
        s32 i;
        for (i = 0; i < self->spawnCount; i++) {
            if (self->spawns[i].key == key) {
                break;
            }
        }
        if (i < self->spawnCount) {
            self->spawns[i].key = 0;
        }
        break;
    }
    // The stage walker moved: the timer and the count caption run while playing
    case 0x14:
        if (key == self->stageWalker) {
            s32 out;
            GetStateWalkerCurrentKey((StateWalker*)key, &out);
            if (out == CHICKEN_HUNT_STAGE_PLAYING) {
                g_minigameCountCaption.target = &self->chickenCount;
                g_minigameCountCaption.limit = &self->chickenGoal;
                SetWorldActiveFollower(self->world, self);
                StartTimer(&g_timerElement, self->timeLimit);
                SetTimerLimit(&g_timerElement, 0.0f, EndChickenHuntOnTimeout);
                StartTimerCounting(&g_timerElement);
            }
            if (self->lastStage == CHICKEN_HUNT_STAGE_PLAYING) {
                g_minigameCountCaption.vt->hide(&g_minigameCountCaption);
                g_timerElement.vt->hide(&g_timerElement);
                SetWorldActiveFollower(self->world, 0);
            }
            self->lastStage = out;
        }
        break;
    }
}
