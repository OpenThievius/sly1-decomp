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
#include "agent_state.h"

// The 32-byte block ChooseBombRoosterState builds its hit request in (InitHitRequest fills the
// first 16 bytes; the frame has room for 32: a plain HitRequest gives a smaller frame).
struct HitRequestBuffer {
    s32 words[8];
};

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

#define CHICKEN_CLASS_BOMB_ROOSTER 0x12         // the bomb roosters' class (BombRooster)
#define CHICKEN_HUNT_NEVER 3.4028235e+38f       // FLT_MAX: no release scheduled
#define CHICKEN_FLEE_HEADINGS 16                // the headings a fleeing chicken tries
#define CHICKEN_FLEE_HEADING_STEP 0.3926991f    // 2 pi / 16
#define CHICKEN_FLEE_PROBE_DISTANCE 3000.0f     // how far ahead each heading is probed
#define CHICKEN_FLEE_LOOKAHEAD 3.0f             // seconds of another agent's motion its path covers
#define CHICKEN_SEE_FACING_COS 0.3f             // the cosine within which the target must be heading toward it
#define CHICKEN_SPAWN_ANCHOR_ID 0x3F6           // a spawn's child the chicken is placed at
#define CHICKEN_SPAWN_ANIMATION_ID 0x3F7        // a spawn's child animation played as one comes out
#define CHICKEN_HUNT_PARAM_FLOATS 44            // the floats of one ChickenHuntParams
#define CHICKEN_HUNT_MAX_BOMB_ROOSTERS 2        // roosters out at once (and released together)
#define CHICKEN_HUNT_GATHER_MAX 0x20            // the bomb roosters CountWhackedChicken blows up at most
#define COLLIDER_HIT_PHASE_DOWN 2               // getHitPhase's answer while the player goes down
#define TIMER_END_EXPIRED 1                     // the onEnd mode of a timer that ran out
#define NOTIFY_PLAYER_ENDED 6                   // an animation player finished
#define NOTIFY_WALKER_ARRIVED 0x14              // a state walker reached its key

// The file's statics (.bss from 0x27C00C).
static ChickenHuntManager* g_chickenHuntManager;  // the chicken hunt manager, set by its set-up (InitChickenHuntManager)

s32 g_chickenGoalPeriod = 4;
f32 g_chickenNearRadius = 900.0f;
f32 g_chickenFarRadius = 1200.0f;
ObjectLink g_chickenHuntManagerLinks[3] = { { 5, 0x3F8, 0x420 }, { 5, 0x3F9, 0x424 }, { 1, 0x3FA, 0x428 } };

// Goal update of a chicken (class 0x11), each frame. While it runs from Sly (chase and face
// states), every few frames (staggered by its number so the flock spreads the work) it tries 16
// headings around the circle and scores a probe point far along each: a wall close ahead, Sly's
// path over the next seconds, another agent's path and the turn needed all cost; the cheapest
// probe becomes its goal. Returning, it stays where it is; other states use the agent's goal.
void UpdateChickenFleeGoal(Chicken* self, s32 flag)
{
    typedef Vu0::Vec Vec;
    switch (self->state) {
    // Fleeing: pick the best of 16 headings
    case AGENT_STATE_CHASE:
    case AGENT_STATE_FACE_TARGET:
        if (g_frameCount % g_chickenGoalPeriod == self->number % g_chickenGoalPeriod) {
            f32 step = CHICKEN_FLEE_HEADING_STEP;
            f32 bestScore = 3.40282347e+38f;
            f32 angle = self->heading;
            f32 clearFraction;
            Vec4 bestProbe;
            Vec4 probe;
            SinCosPair dir;
            for (s32 i = 0; i < CHICKEN_FLEE_HEADINGS; i++) {
                SetSinCosPair(angle, &dir);
                f32 score = 0.0f;
                Vu0::Set(probe, Vu0::MulAddX(Vec::Of(self->worldPos), Vec::Of(*(Vec4*)&dir), Vec::Scalar(CHICKEN_FLEE_PROBE_DISTANCE)).q);
                // A wall within the first three quarters of the probe costs up to 4, the closer the more
                if (self->pathGraph != 0) {
                    ColliderSpan spans[8];
                    ScopeMarker scope;
                    s32 spanCount = CollectSegmentSpansInPlaneTree((PlaneNode*)self->pathGraph->graph.faces, &self->worldPos, &probe, 8, spans);
                    // How far the probe runs clear: all of it with no span; one span covering it
                    // all leaves the fraction as it was; else where the first span starts (or
                    // ends, when it starts at the chicken)
                    switch (spanCount) {
                    case 0:
                        clearFraction = 1.0f;
                        break;
                    case 1:
                        if (spans[0].time[0] == 0.0f && spans[0].time[1] == 1.0f) {
                            break;
                        }
                        if (spans[0].time[0] != 0.0f) {
                            clearFraction = spans[0].time[0];
                            break;
                        }
                    default:
                        clearFraction = spans[0].time[1];
                        break;
                    }
                    f32 closeness = (0.75f - clearFraction) * 1.3333334f;
                    f32 lo = 0.0f;
                    f32 hi = 1.0f;
                    f32 wallCost;
                    if (closeness < lo) {
                        wallCost = 0.0f;
                    } else if (hi < closeness) {
                        wallCost = hi;
                    } else {
                        wallCost = closeness;
                    }
                    score = score + wallCost * 4.0f;
                }
                // Crossing the target's path over the next 3 seconds costs up to 3
                Chicken* target = (Chicken*)self->desc08()->selectTarget(self);
                if (target != 0) {
                    Vec4 pathEnd;
                    Vec from = Vec::Of(target->worldPos);
                    Vec seconds = Vec::Scalar(CHICKEN_FLEE_LOOKAHEAD);
                    Vec vel = Vec::Of(target->velocity);
                    Vu0::Q(pathEnd) = Vu0::MulAddX(from, vel, seconds).q;
                    Vec4 onProbe;
                    Vec4 onPath;
                    f32 gap;
                    FindClosestPointsOnSegments(&self->worldPos, &probe, &target->worldPos, &pathEnd, (f32*)&onProbe, &gap, &onPath);
                    f32 gapFraction = gap / ((target->outerRadius + self->outerRadius) * 5.0f);
                    f32 hi = 1.0f;
                    if (gapFraction < 0.0f) {
                        gapFraction = 0.0f;
                    } else if (hi < gapFraction) {
                        gapFraction = hi;
                    }
                    score = score + (1.0f - gapFraction) * 3.0f;
                }
                // Crossing another agent's path costs up to a half each
                f32 nextAngle = angle + step;
                for (Chicken* other = (Chicken*)self->world->listedAgents.head; other != 0;
                     other = *(Chicken**)&other->listLink) {
                    if (other == self) {
                        continue;
                    }
                    Vec4 pathEnd;
                    Vec from = Vec::Of(other->worldPos);
                    Vec seconds = Vec::Scalar(CHICKEN_FLEE_LOOKAHEAD);
                    Vec vel = Vec::Of(other->velocity);
                    Vu0::Q(pathEnd) = Vu0::MulAddX(from, vel, seconds).q;
                    Vec4 onProbe;
                    Vec4 onPath;
                    f32 gap;
                    FindClosestPointsOnSegments(&self->worldPos, &probe, &other->worldPos, &pathEnd, (f32*)&onProbe, &gap, &onPath);
                    f32 gapFraction = gap / ((other->outerRadius + self->outerRadius) + (other->outerRadius + self->outerRadius));
                    f32 hi = 1.0f;
                    if (gapFraction < 0.0f) {
                        gapFraction = 0.0f;
                    } else if (hi < gapFraction) {
                        gapFraction = hi;
                    }
                    score = score + (1.0f - gapFraction) * 0.5f;
                }
                // The turn from the current heading costs up to 2 (at a half turn)
                f32 turnHalves = WrapAngle(angle - self->heading) * 0.31830987f;
                score = score + (__builtin_fabsf(turnHalves) + __builtin_fabsf(turnHalves));
                if (score < bestScore) {
                    bestScore = score;
                    bestProbe = probe;
                }
                angle = WrapAngle(nextAngle);
            }
            SetAgentGoalPoint(self, &bestProbe);
        }
        break;
    case AGENT_STATE_RETURN:
        if (flag != 0) {
            SetAgentGoalPoint(self, &self->worldPos);
        }
        break;
    default:
        UpdateAgentGoal(self, flag);
        break;
    }
}

// Whether a chicken notices Sly (its target): never while pad select is held, while it returns,
// once whacked or while hurt. It starts noticing him within the near radius when he heads toward
// it, and stops only once he is past the far radius (a hysteresis kept in targetNear).
s32 CanChickenSeeTarget(Chicken* self)
{
    if (IsPadSelectFlagHeld(self->world) != 0) {
        return 0;
    }
    switch (self->state) {
    case AGENT_STATE_RETURN:
    case AGENT_STATE_DEFEATED:
    case AGENT_STATE_HURT:
        return 0;
    }
    PlacedObject* target = (PlacedObject*)self->desc08()->selectTarget(self);
    if (target == 0) {
        return 0;
    }
    u128 toChicken = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(target->worldPos));
    u128 toChickenCopy = toChicken;
    f32 dist = Vu0::ToFloat(Vu0::Length(toChicken));
    if (self->targetNear != 0) {
        if (g_chickenFarRadius < dist) {
            self->targetNear = 0;
        }
        return self->targetNear;
    }
    // Near enough: noticed when his motion points toward the chicken
    if (dist < g_chickenNearRadius) {
        u128 heading = Vu0::NormalizeOr(Vu0::Q(target->velocity), Vu0::Q(g_unitXVector));
        u128 headingCopy = heading;
        u128 toward = Vu0::NormalizeOr(toChickenCopy, Vu0::Q(g_unitXVector));
        if (CHICKEN_SEE_FACING_COS < Vu0::ToFloat(Vu0::Dot(headingCopy, toward))) {
            self->targetNear = 1;
        }
    }
    return self->targetNear;
}

// Event handler of a chicken: ignored once whacked or while hurt; otherwise the agent's own
// handler, after which it forgets having noticed Sly.
s32 HandleChickenObjectEvent(Chicken* self, ObjectEvent* ev)
{
    if (self->state == AGENT_STATE_HURT) {
        return 1;
    }
    if (self->state == AGENT_STATE_DEFEATED) {
        return 1;
    }
    if (HandleAgentObjectEvent(self, ev) == 0) {
        return 0;
    }
    self->targetNear = 0;
    return 1;
}

// Frees the spawn a chicken or bomb rooster came out of, if it still holds one.
template <class SpawnedAgent>
static inline void FreeAgentSpawn(SpawnedAgent* agent)
{
    if (((ChickenHuntSpawn*)agent->slot) != 0) {
        ((ChickenHuntSpawn*)agent->slot)->taken = 0;
        agent->slot = 0;
    }
}

// State change of a chicken: whacked, it adds to the count and frees its spawn; starting to
// run, it frees its spawn and runs at the manager's current run speed.
void EnterChickenState(Chicken* self, s32 evt, Animation* arg)
{
    EnterAgentState(self, evt, arg);
    switch (self->state) {
    case AGENT_STATE_DEFEATED:
        CountWhackedChicken(g_chickenHuntManager, self);
        FreeAgentSpawn(self);
        break;
    case AGENT_STATE_CHASE:
        FreeAgentSpawn(self);
        SetAnimationPlayerSpeed(self->statePlayer, g_chickenHuntManager->chickenRunSpeed);
        break;
    }
}

// Chooses a bomb rooster's next state: touching Sly (the active switched collider) it knocks him
// back and blows up (defeated), and every other bomb rooster touching it blows up with it.
s32 ChooseBombRoosterState(BombRooster* self)
{
    s32 next = ChooseAgentState(self);
    if (next == AGENT_STATE_DEFEATED) return next;
    SwitchedCollider* player = (SwitchedCollider*)GetActiveSwitchedCollider();
    if (player != 0 && IsContactBetweenParts(self, player) != 0) {
        HitRequestBuffer hit;
        InitHitRequest((HitRequest*)&hit, HIT_KIND_KNOCKBACK, self);
        next = AGENT_STATE_DEFEATED;
        player->desc05()->applyHit(player, &hit);
    }
    // The chain reaction through the roosters it touches
    for (WorldListedAgent* other = (WorldListedAgent*)self->world->listedAgents.head; other != 0;
         other = *(WorldListedAgent**)&other->listLink) {
        if (other != (void*)self && IsObjectOfKind((BaseObject*)other, CHICKEN_CLASS_BOMB_ROOSTER) != 0 && IsContactBetweenParts(self, other) != 0) {
            ChangeAgentState((Agent*)other, AGENT_STATE_DEFEATED, 0);
        }
    }
    return next;
}

// Whether a bomb rooster goes for Sly: always, except while pad select is held, once it blew up
// or while hurt.
s32 CanBombRoosterSeeTarget(BombRooster* self)
{
    if (IsPadSelectFlagHeld(self->world) != 0) return 0;
    if (self->state == AGENT_STATE_DEFEATED || self->state == AGENT_STATE_HURT) return 0;
    return 1;
}

// Event handler of a bomb rooster: ignored once it blew up or while hurt; otherwise the agent's
// own handler, and an event from Sly (the active switched collider) knocks him back.
s32 HandleBombRoosterObjectEvent(BombRooster* self, ObjectEvent* ev)
{
    if (self->state == AGENT_STATE_HURT || self->state == AGENT_STATE_DEFEATED) return 1;
    if (HandleAgentObjectEvent(self, ev) == 0) return 0;
    SwitchedCollider* player = (SwitchedCollider*)GetActiveSwitchedCollider();
    SwitchedCollider* source = (SwitchedCollider*)ev->source;
    if (source == player) {
        HitRequest hit;
        InitHitRequest(&hit, HIT_KIND_KNOCKBACK, self);
        source->desc05()->applyHit(source, &hit);
    }
    return 1;
}

// State change of a bomb rooster: blown up, it leaves the manager's count of roosters out and
// frees its spawn; starting to run, it frees its spawn and runs at the speed it was released with.
void EnterBombRoosterState(BombRooster* self, s32 evt, Animation* arg)
{
    EnterAgentState(self, evt, arg);
    switch (self->state) {
    case AGENT_STATE_DEFEATED:
        RemoveBombRooster(g_chickenHuntManager, self);
        FreeAgentSpawn(self);
        break;
    case AGENT_STATE_CHASE:
        FreeAgentSpawn(self);
        SetAnimationPlayerSpeed(self->statePlayer, self->clipSpeed);
        break;
    }
}

extern const ChickenHuntParams g_defaultChickenHuntParams = {
    { 0x41000000, 0x40C00000, 0x00000000, 0x00000000, 0x00000000, 0x3F800000, 0x00000000, 0x00000000, 0x3E99999A, 0x3F19999A, 0x3F4CCCCD, 0x3FA66666, 0x00000000, 0x3F800000, 0x00000000, 0x00000000, 0x3E99999A },
    { 3.5f, 5.0f }, { 2.0f, 2.5f },
    { 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x3F800000, 0x00000000, 0x00000000, 0x3F59999A, 0x3F800000, 0x00000000, 0x00000000, 0x00000000, 0x3F800000, 0x00000000, 0x00000000, 0x3F4CCCCD, 0x3F800000, 0x00000000, 0x00000000, 0x00000000, 0x3F800000, 0x00000000, 0x00000000 }
};

// Set-up of the chicken hunt manager (class 0x68): a goal of 50 chickens in 90 seconds, the
// default parameters in both sets (the second, most help, set's rooster waits lengthened to 12
// seconds), no rooster scheduled, at most two out; and it becomes the one manager chickens report to.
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
    self->nextRoosterTime = CHICKEN_HUNT_NEVER;
    self->maxBombRoosters = CHICKEN_HUNT_MAX_BOMB_ROOSTERS;
    self->roostersStarted = 0;
    g_chickenHuntManager = self;
}

// Start of the chicken hunt manager: resolves its links, creates its stage walker (at
// CHICKEN_HUNT_STAGE_START) and listens to it, finds each spawn's object, animation and anchor,
// and blends its two parameter sets by a quadratic of the level's assist level (the more help,
// the nearer the second set), then computes the rates for a count of nothing.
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
        ChickenHuntSpawn* spawn = &self->spawns[i];
        BaseObject* spawnObject = FindFirstObjectByIdMode4(self->world, spawn->id, self);
        spawn->obj = spawnObject;
        spawn->animation = FindFirstObjectByIdMode1(spawnObject->world, CHICKEN_SPAWN_ANIMATION_ID, spawnObject);
        spawn->anchor = FindFirstObjectByIdMode1(spawnObject->world, CHICKEN_SPAWN_ANCHOR_ID, spawnObject);
    }
    // Blend the two parameter sets by a curve of the assist level
    f32* curve = self->poly;
    f32 assist = g_currentLevel->assistLevel;
    f32 curveValue = self->poly[0] + assist * (curve[1] + assist * curve[2]);
    f32 lo = g_unitRange.lo;
    f32 hi = g_unitRange.hi;
    f32 secondWeight;
    if (curveValue < lo) {
        secondWeight = lo;
    } else if (hi < curveValue) {
        secondWeight = hi;
    } else {
        secondWeight = curveValue;
    }
    f32 firstWeight = 1.0f - secondWeight;
    f32* first = (f32*)&self->params0;
    f32* second = (f32*)&self->params1;
    f32* blended = self->blend;
    for (u32 k = 0; k < CHICKEN_HUNT_PARAM_FLOATS; k++) {
        *blended++ = firstWeight * *first++ + secondWeight * *second++;
    }
    self->maxChickens = (s32)self->blend[0];
    ComputeChickenHuntRates(self);
}

// Recomputes the chicken hunt's rates from its progress (chickens whacked over the goal): the
// chicken delays, the rooster waits, the clip and run speeds and the most chickens out, each a
// blend between two values by a curve of the progress; once the progress passes the trigger
// fraction the bomb roosters start coming.
void ComputeChickenHuntRates(ChickenHuntManager* self)
{
    f32 progress = ChickenHuntCurve::Limit((f32)self->chickenCount / (f32)self->chickenGoal, 0.0f, 1.0f);
    BlendedChickenHuntParams* params = (BlendedChickenHuntParams*)self->blend;
    f32 weight;

    weight = ChickenHuntCurve::Limit(ChickenHuntCurve::Eval(&params->q30, progress), g_unitRange.lo, g_unitRange.hi);
    self->chickenDelayMin = ChickenHuntCurve::Lerp(weight, params->delayMinFrom, params->delayMinTo);
    self->chickenDelayMax = ChickenHuntCurve::Lerp(weight, params->delayMaxFrom, params->delayMaxTo);

    weight = ChickenHuntCurve::Limit(ChickenHuntCurve::Eval(&params->q60, progress), g_unitRange.lo, g_unitRange.hi);
    self->roosterWaitMin = ChickenHuntCurve::Lerp(weight, params->waitMinFrom, params->waitMinTo);
    self->roosterWaitMax = ChickenHuntCurve::Lerp(weight, params->waitMaxFrom, params->waitMaxTo);

    self->clipSpeed = ChickenHuntCurve::Lerp(ChickenHuntCurve::Limit(ChickenHuntCurve::Eval(&params->q80, progress), g_unitRange.lo, g_unitRange.hi), params->clipSpeedFrom, params->clipSpeedTo);

    self->chickenRunSpeed = ChickenHuntCurve::Lerp(ChickenHuntCurve::Limit(ChickenHuntCurve::Eval(&params->qA0, progress), g_unitRange.lo, g_unitRange.hi), params->speedFrom, params->speedTo);

    self->maxChickens = (s32)ChickenHuntCurve::Lerp(ChickenHuntCurve::Limit(ChickenHuntCurve::Eval(&params->q10, progress), g_unitRange.lo, g_unitRange.hi), params->agentCountFrom, params->agentCountTo);

    // Past the trigger fraction, the first roosters come at once
    if (params->triggerFraction < progress && self->roostersStarted == 0) {
        self->roostersStarted = 1;
        self->nextRoosterTime = g_gameClock.time;
    }
}

// When the time runs out: raises the assist level and extra-life meter as a failure scaled by how
// much was missed, 1 - 0.8 * (count / goal), the ratio clamped to 0..1.
void RaiseAssistForChickenHuntResult(ChickenHuntManager* self)
{
    f32 one = 1.0f;
    f32 ratio = (f32)self->chickenCount / (f32)self->chickenGoal;
    f32 done;
    if (ratio < 0.0f) {
        done = 0.0f;
    } else if (one < ratio) {
        done = 1.0f;
    } else {
        done = ratio;
    }
    RaiseAssistForFailure(&g_assistController, 1.0f - done * 0.8f);
}

// The timer's end callback: when the time runs out and the stage walker is neither heading to
// nor already in CHICKEN_HUNT_STAGE_WON, the hunt is lost (CHICKEN_HUNT_STAGE_TIMED_OUT) and the
// assist level rises by how many chickens were missed.
void EndChickenHuntOnTimeout(TimerElement* timer, s32 mode)
{
    if (mode == TIMER_END_EXPIRED) {
        s32 targetKey;
        s32 currentKey;
        GetStateWalkerTargetKey((StateWalker*)g_chickenHuntManager->stageWalker, &targetKey);
        GetStateWalkerCurrentKey((StateWalker*)g_chickenHuntManager->stageWalker, &currentKey);
        if (targetKey != CHICKEN_HUNT_STAGE_WON && currentKey != CHICKEN_HUNT_STAGE_WON) {
            SetStateWalkerTarget((StateWalker*)g_chickenHuntManager->stageWalker, CHICKEN_HUNT_STAGE_TIMED_OUT);
            RaiseAssistForChickenHuntResult(g_chickenHuntManager);
        }
    }
}

// Per-frame update of the chicken hunt manager: while the hunt is on
// (CHICKEN_HUNT_STAGE_PLAYING), releases a pair of bomb roosters and a chicken when their times
// have come, and asks Sly (the active switched collider) for his hit phase, the answer unused.
void UpdateChickenHuntManager(ChickenHuntManager* self, f32 dt)
{
    s32 stage;
    UpdatePlacedObject(self, dt);
    GetStateWalkerCurrentKey((StateWalker*)self->stageWalker, &stage);
    if (stage == CHICKEN_HUNT_STAGE_PLAYING) {
        if (self->nextRoosterTime < g_gameClock.time) {
            ReleaseBombRoosterPair(self);
        }
        if (self->nextChickenTime < g_gameClock.time) {
            ReleaseChickenAtRandomSpawn(self);
        }
        SwitchedCollider* player = (SwitchedCollider*)GetActiveSwitchedCollider();
        player->desc05()->getHitPhase(player);
    }
}

// Shows the count caption and the timer while the hunt is on (CHICKEN_HUNT_STAGE_PLAYING) and
// nothing else (menus, a fade) covers the screen; hides them otherwise.
void ShowChickenHuntDisplays(ChickenHuntManager* self)
{
    s32 stage;
    GetStateWalkerCurrentKey((StateWalker*)self->stageWalker, &stage);
    s32 visible = 0;
    if (stage == CHICKEN_HUNT_STAGE_PLAYING) {
        visible = AreMenusAndFadeClear();
    }
    if (visible) {
        g_minigameCountCaption.vt->show(&g_minigameCountCaption);
        g_timerElement.vt->show(&g_timerElement);
    } else {
        g_minigameCountCaption.vt->hide(&g_minigameCountCaption);
        g_timerElement.vt->hide(&g_timerElement);
    }
}

// The manager's parameter set in use (setIndex 0 or 1).
void* GetChickenHuntParams(ChickenHuntManager* self)
{
    return &self->params0 + self->setIndex;
}

// Adds a spawn, the object with the given id, to the manager's list.
void AppendChickenHuntSpawn(ChickenHuntManager* self, s32 id)
{
    s32 i = self->spawnCount;
    self->spawnCount = i + 1;
    self->spawns[i].id = id;
}

// Releases up to two bomb roosters, each at the free spawn farthest from Sly (for the second, the
// distance to the first's spawn added), among the spawns on screen first, then any. The spawn's
// size is a named stride (as DrawTrailRibbon's): its constant then lives across the loop without a
// register and is rematerialised before the multiply, as retail's `li v1,20` shows; the position
// and rotation pointers are set where they are used, so loop.c hoists them after the wait
// pointer's address (waitRange[1] is roosterWaitMax; naming the field drops that address).
void ReleaseBombRoosterPair(ChickenHuntManager* self)
{
    Vec4 firstSpawnPos;
    Vec4 pos;
    f32 screen[2];
    Vec4 rot[3];
    Vec4* posp;
    s32 released = 0;
    Vec4* rotp;
    f32* waitRange = &self->roosterWaitMin;
    s32 pass;
    s32 best;
    s32 i;
    f32 bestDist;
    ChickenHuntSpawn* spawn;
    void* player;
    s32 spawnSize = sizeof(ChickenHuntSpawn);

    // Up to two roosters, while fewer than two are out and the pool has one free
    do {
        if (self->bombRoostersOut >= CHICKEN_HUNT_MAX_BOMB_ROOSTERS) {
            self->nextRoosterTime = CHICKEN_HUNT_NEVER;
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
        // The free spawn farthest from Sly (and from the first rooster's spawn): on screen in
        // the first pass, anywhere in the second
        do {
            for (i = 0; i < self->spawnCount; i++) {
                ChickenHuntSpawn* candidate = &self->spawns[i];
                if (candidate->taken != 0 || candidate->key != 0) {
                    continue;
                }
                GetObjectWorldPosition((BaseObject*)candidate->anchor, (Vec4*)&pos);
                if (pass == 0) {
                    ProjectPointToCamera(g_camera, &((PlacedObject*)candidate->obj)->worldPos, screen);
                    if (screen[0] < -1.0f || 1.0f < screen[0] || screen[1] < -1.0f || 1.0f < screen[1]) {
                        continue;
                    }
                }
                f32 dist = Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vu0::Q(((PlacedObject*)player)->worldPos), Vu0::Q(pos))));
                if (released == 1) {
                    dist = dist + Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vu0::Q(firstSpawnPos), Vu0::Q(pos))));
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
        ObjectPool* pool = self->bombRoosterPool;
        BombRooster* rooster = (BombRooster*)pool->chosenObject;
        spawn = (ChickenHuntSpawn*)((u8*)self->spawns + best * spawnSize);
        LaunchChosenPoolObject(pool, 0);
        posp = &pos;
        rotp = &rot[0];
        GetObjectWorldPosition((BaseObject*)spawn->anchor, (Vec4*)posp);
        GetObjectWorldRotation((BaseObject*)spawn->anchor, (Mat3*)rotp);
        rooster->desc02()->setPosition(rooster, posp);
        rooster->desc02()->setRotation(rooster, (Mat3*)rotp);
        rooster->desc02()->setVelocity(rooster, (Vec4*)&g_zeroVector);
        rooster->desc02()->setSpin(rooster, (Vec4*)&g_zeroVector);
        if (released == 0) {
            firstSpawnPos = pos;
        }
        CreateAnimationPlayerWithoutPresetTargets((Animation*)spawn->animation, (BaseObject*)spawn->obj, 0.0f, 1.0f, 0, (AnimationPlayer**)&spawn->key);
        released++;
        AddAnimationPlayerRecordCallback((AnimationPlayer*)spawn->key, (PlacedObject**)self);
        self->bombRoostersOut = self->bombRoostersOut + 1;
        self->nextRoosterTime = g_gameClock.time + RandomFloatInRange(self->roosterWaitMin, waitRange[1]);
        rooster->slot = spawn;
        spawn->taken = 1;
        rooster->clipSpeed = self->clipSpeed;
    } while (released < CHICKEN_HUNT_MAX_BOMB_ROOSTERS);
}

// Releases a chicken at a random free spawn (unless the most are out already: then none is
// scheduled until one is whacked): places it at the spawn's anchor at rest, starts the spawn's
// animation, counts it out and schedules the next one after a random delay.
void ReleaseChickenAtRandomSpawn(ChickenHuntManager* self)
{
    ChickenHuntSpawn* freeSpawns[16];
    f32 position[4];
    f32 rotation[12];
    if (self->chickensOut >= self->maxChickens) {
        self->nextChickenTime = CHICKEN_HUNT_NEVER;
        return;
    }
    ChooseObjectPoolItem(self->chickenPool);
    if (!self->chickenPool->chosenObject) return;
    // A random free spawn
    s32 freeCount = 0;
    for (s32 i = 0; i < self->spawnCount; i++) {
        ChickenHuntSpawn* spawn = &self->spawns[i];
        if (!spawn->taken && !spawn->key) freeSpawns[freeCount++] = spawn;
    }
    if (freeCount <= 0) return;
    s32 pick = RandomIntInRange(0, freeCount - 1);
    // Launch the chicken at its anchor, at rest, and start the spawn's animation
    ObjectPool* pool = self->chickenPool;
    Chicken* chicken = (Chicken*)pool->chosenObject;
    ChickenHuntSpawn* spawn = freeSpawns[pick];
    LaunchChosenPoolObject(pool, 0);
    GetObjectWorldPosition((BaseObject*)spawn->anchor, (Vec4*)position);
    GetObjectWorldRotation((BaseObject*)spawn->anchor, (Mat3*)rotation);
    chicken->desc02()->setPosition(chicken, (Vec4*)position);
    chicken->desc02()->setRotation(chicken, (Mat3*)rotation);
    chicken->desc02()->setVelocity(chicken, (Vec4*)&g_zeroVector);
    chicken->desc02()->setSpin(chicken, (Vec4*)&g_zeroVector);
    CreateAnimationPlayerWithoutPresetTargets((Animation*)spawn->animation, (BaseObject*)spawn->obj, 0.0f, 1.0f, 0, (AnimationPlayer**)&spawn->key);
    AddAnimationPlayerRecordCallback((AnimationPlayer*)spawn->key, (PlacedObject**)self);
    self->chickensOut = self->chickensOut + 1;
    f32 delay = RandomFloatInRange(self->chickenDelayMin, self->chickenDelayMax);
    self->nextChickenTime = g_gameTime + delay;
    chicken->slot = spawn;
    spawn->taken = 1;
}

// One bomb rooster less out; when the most were out (and none was scheduled), the next pair comes
// after a random rooster wait.
void RemoveBombRooster(ChickenHuntManager* self, BombRooster* rooster)
{
    if (self->bombRoostersOut == self->maxBombRoosters) {
        self->nextRoosterTime = g_gameClock.time + RandomFloatInRange(self->roosterWaitMin, self->roosterWaitMax);
    }
    self->bombRoostersOut = self->bombRoostersOut - 1;
}

// Adds a whacked chicken's value to the count (kept between 0 and the goal). At the goal the
// hunt is won (CHICKEN_HUNT_STAGE_WON) unless the time ran out first or Sly is going down, and
// every bomb rooster still out blows up; the timer stops either way. Then the rates follow the
// new count and the chicken leaves the count of those out.
void CountWhackedChicken(ChickenHuntManager* self, Chicken* chicken)
{
    s32 goal = self->chickenGoal;
    s32 count = self->chickenCount + chicken->gaugeValue;
    if (count < 0) {
        count = 0;
    } else {
        if (goal < count) {
            count = goal;
        }
    }
    self->chickenCount = count;
    if (!(count < self->chickenGoal)) {
        s32 roosters[CHICKEN_HUNT_GATHER_MAX];
        s32 currentKey;
        s32 targetKey;
        GetStateWalkerCurrentKey((StateWalker*)self->stageWalker, &currentKey);
        GetStateWalkerTargetKey((StateWalker*)self->stageWalker, &targetKey);
        SwitchedCollider* player = (SwitchedCollider*)GetActiveSwitchedCollider();
        s32 hitPhase = player->desc05()->getHitPhase(player);
        if (currentKey != CHICKEN_HUNT_STAGE_TIMED_OUT && targetKey != CHICKEN_HUNT_STAGE_TIMED_OUT && hitPhase != COLLIDER_HIT_PHASE_DOWN) {
            SetStateWalkerTarget((StateWalker*)self->stageWalker, CHICKEN_HUNT_STAGE_WON);
            s32 roosterCount = GatherObjectsById(self->world, OBJECT_SEARCH_WORLD, CHICKEN_CLASS_BOMB_ROOSTER, 0, CHICKEN_HUNT_GATHER_MAX, roosters);
            for (s32 i = 0; i < roosterCount; i++) {
                ChangeAgentState((Agent*)roosters[i], AGENT_STATE_DEFEATED, 0);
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

// Notification handler of the chicken hunt manager: when a spawn's animation ends it frees that
// spawn; when its stage walker arrives it starts the timer and the count caption on entering
// CHICKEN_HUNT_STAGE_PLAYING, and stops them when leaving it.
void HandleChickenHuntManagerNotification(ChickenHuntManager* self, s32 kind, void* key)
{
    HandlePlacedObjectNotification(self, kind, key);
    switch (kind) {
    // A spawn's animation ended: the spawn is free again
    case NOTIFY_PLAYER_ENDED: {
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
    case NOTIFY_WALKER_ARRIVED:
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
