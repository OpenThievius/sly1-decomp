// SPDX-License-Identifier: CC0-1.0
// Down Home Cooking's chicken hunt: the chickens (Chicken), the bomb roosters (BombRooster) and the
// manager that lets them out and counts the whacked ones (ChickenHuntManager).
#include "point_graph_object.h"
#include "common.h"
#include "scalar_math.h"
#include "class_id.h"
#include "game_clock.h"
#include "hit_kind.h"
#include "controllable.h"
#include "world.h"
#include "game_progress.h"
#include "screen_element.h"
#include "chicken_hunt.h"
#include "object_link.h"
#include "object_pool.h"
#include "hit_request.h"
#include "object_event.h"
#include "list_walk.h"
#include "vu0.h"
#include "scope_marker.h"
#include "object_finder.h"
#include "functions/agent.h"
#include "functions/chicken_hunt_agent.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/object_pool.h"
#include "functions/oscillator.h"
#include "functions/explosive_hat.h"
#include "functions/placed_object.h"
#include "functions/point_graph.h"
#include "functions/assist_controller.h"
#include "functions/screen_element.h"
#include "functions/state_walker.h"
#include "functions/controllable.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/world.h"
#include "functions/chicken_hunt.h"
#include "functions/effect_spawner.h"
#include "functions/game_clock.h"
#include "functions/game_progress.h"
#include "functions/global_tables.h"
#include "functions/render_frame.h"
#include "functions/screen_element_set.h"
#include "heading_direction.h"
#include "agent_state.h"
#include "math_constants.h"
#include "libm.h"
#include "level_data_ids.h"

#define CHICKEN_FLEE_HEADINGS 16                // the headings a fleeing chicken tries
#define CHICKEN_FLEE_HEADING_STEP (TWO_PI / CHICKEN_FLEE_HEADINGS)
#define CHICKEN_FLEE_PROBE_DISTANCE 3000.0f     // how far ahead it looks along each
#define CHICKEN_FLEE_LOOKAHEAD 3.0f             // how many seconds of the others' motion it keeps clear of
#define CHICKEN_SEE_FACING_COS 0.3f             // the cosine within which Sly must be heading toward it
#define CHICKEN_HUNT_TUNING_FLOAT_COUNT 44      // the floats of a ChickenHuntTuning
#define CHICKEN_HUNT_MAX_BOMB_ROOSTERS 2        // roosters out at once
#define CHICKEN_HUNT_GATHER_MAX 32              // the most bomb roosters the end of the hunt blows up

static ChickenHuntManager* g_chickenHuntManager;    // the level's

s32 g_chickenGoalPeriod = 4;        // the frames between two choices of a fleeing chicken's way
f32 g_chickenNearRadius = 900.0f;
f32 g_chickenFarRadius = 1200.0f;
ObjectLink g_chickenHuntManagerLinks[] = {
    { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_NO_START, BOMB_ROOSTER_POOL_ID, offsetof(ChickenHuntManager, bombRoosterPool) },
    { OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_NO_START, CHICKEN_POOL_ID, offsetof(ChickenHuntManager, chickenPool) },
    { OBJECT_LINK_SEARCH_WORLD, CHICKEN_HUNT_STAGE_GRAPH_ID, offsetof(ChickenHuntManager, stageGraph) },
};

// Returns how near a chicken that runs to probe comes to the path of another over the next seconds.
static inline f32 MeasureChickenPathGap(Chicken* self, Vec4* probe, Chicken* other)
{
    typedef Vu0::Vec Vec;
    Vec4 pathEnd;
    Vec from = Vec::Of(other->worldPos);
    Vec seconds = Vec::Scalar(CHICKEN_FLEE_LOOKAHEAD);
    Vec velocity = Vec::Of(other->velocity);
    Vu0::Q(pathEnd) = Vu0::MulAddX(from, velocity, seconds).q;
    f32 closestParams[2];
    Vec4 direction;
    f32 gap;
    FindClosestPointsOnSegments(&self->worldPos, probe, &other->worldPos, &pathEnd, closestParams, &gap, &direction);
    return gap;
}

// Picks where a chicken flees to. Every few frames, the chickens taking turns, it tries headings all
// around it. A wall close ahead, Sly's path over the next seconds, the path of another chicken or
// rooster and the turn itself all cost; it takes the cheapest.
void UpdateChickenFleeGoal(Chicken* self, s32 pick)
{
    typedef Vu0::Vec Vec;
    switch (self->state) {
    case AGENT_STATE_CHASE:
    case AGENT_STATE_FACE_TARGET:
        if (g_frameCount % g_chickenGoalPeriod == self->number % g_chickenGoalPeriod) {
            f32 step = CHICKEN_FLEE_HEADING_STEP;
            f32 bestScore = F32_MAX;
            f32 angle = self->heading;
            f32 clearFraction;
            Vec4 bestProbe;
            Vec4 probe;
            HeadingDirection dir;
            for (s32 i = 0; i < CHICKEN_FLEE_HEADINGS; i++) {
                SetHeadingDirection(angle, &dir);
                f32 score = 0.0f;
                Vu0::Set(probe, Vu0::MulAddX(Vec::Of(self->worldPos), Vec::Of(dir), Vec::Scalar(CHICKEN_FLEE_PROBE_DISTANCE)).q);
                // A wall in the first three quarters of the way costs up to 4, the closer the more.
                if (self->pathGraph) {
                    ColliderSpan spans[8];
                    ScopeMarker scope;
                    s32 spanCount = CollectSegmentSpansInPlaneTree(self->pathGraph->graph.planes, &self->worldPos,
                                                                   &probe, ARRAY_COUNT(spans), spans);
                    // How far the way is clear: to where the first span starts, or ends when the
                    // chicken stands in it.
                    // Bug: a span that covers the whole way leaves clearFraction as the last heading set it.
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
                        // fall through
                    default:
                        clearFraction = spans[0].time[1];
                        break;
                    }
                    score += ClampBetween((0.75f - clearFraction) * (1.0f / 0.75f), 0.0f, 1.0f) * 4.0f;
                }
                Chicken* target = (Chicken*)self->descriptor()->selectTarget(self);
                if (target) {
                    f32 gapFraction =
                        MeasureChickenPathGap(self, &probe, target) / ((target->outerRadius + self->outerRadius) * 5.0f);
                    score += (1.0f - ClampBetween(gapFraction, 0.0f, 1.0f)) * 3.0f;
                }
                f32 nextAngle = angle + step;
                for (Chicken* other = (Chicken*)self->world->chickenHuntAgents.head; other;
                     other = (Chicken*)other->listLink.next) {
                    if (other == self) {
                        continue;
                    }
                    f32 gapFraction =
                        MeasureChickenPathGap(self, &probe, other) / (2.0f * (other->outerRadius + self->outerRadius));
                    score += (1.0f - ClampBetween(gapFraction, 0.0f, 1.0f)) * 0.5f;
                }
                f32 halfTurns = WrapAngle(angle - self->heading) * INV_PI;
                score += 2.0f * fabsf(halfTurns);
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
        if (pick != 0) {
            SetAgentGoalPoint(self, &self->worldPos);
        }
        break;
    default:
        UpdateAgentGoal(self, pick);
        break;
    }
}

// A chicken notices Sly when he heads toward it from nearby, and forgets him only once he is farther
// away.
s32 CanChickenSeeTarget(Chicken* self)
{
    if (IsPadSelectFlagHeld(self->world)) {
        return 0;
    }
    switch (self->state) {
    case AGENT_STATE_RETURN:
    case AGENT_STATE_DEFEATED:
    case AGENT_STATE_HURT:
        return 0;
    }
    PlacedObject* target = self->descriptor()->selectTarget(self);
    if (!target) {
        return 0;
    }
    u128 offset = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(target->worldPos));
    u128 toChicken = offset;
    f32 distance = Vu0::ToFloat(Vu0::Length(offset));
    if (self->targetNear != 0) {
        if (g_chickenFarRadius < distance) {
            self->targetNear = 0;
        }
        return self->targetNear;
    }
    if (distance < g_chickenNearRadius) {
        Vu0::Vec heading = Vu0::NormalizeOr(Vu0::Vec::Of(target->velocity), Vu0::Vec::Of(g_unitXVector));
        u128 toward = Vu0::NormalizeOr(toChicken, Vu0::Q(g_unitXVector));
        if (Vu0::ToFloat(Vu0::Dot(heading.q, toward)) > CHICKEN_SEE_FACING_COS) {
            self->targetNear = 1;
        }
    }
    return self->targetNear;
}

s32 HandleChickenObjectEvent(Chicken* self, ObjectEvent* event)
{
    if (self->state == AGENT_STATE_HURT) {
        return 1;
    }
    if (self->state == AGENT_STATE_DEFEATED) {
        return 1;
    }
    if (HandleAgentObjectEvent(self, event) == 0) {
        return 0;
    }
    self->targetNear = 0;
    return 1;
}

// Frees the spawn a chicken or a bomb rooster came out of.
template <class SpawnedAgent>
static inline void FreeAgentSpawn(SpawnedAgent* agent)
{
    if (agent->spawn != NULL) {
        agent->spawn->taken = 0;
        agent->spawn = NULL;
    }
}

void EnterChickenState(Chicken* self, s32 oldState, Animation* clip)
{
    EnterAgentState(self, oldState, clip);
    switch (self->state) {
    case AGENT_STATE_DEFEATED:
        CountWhackedChicken(g_chickenHuntManager, self);
        FreeAgentSpawn(self);
        break;
    case AGENT_STATE_CHASE:
        FreeAgentSpawn(self);
        SetAnimationPlayerSpeed(self->statePlayer, g_chickenHuntManager->chickenClipSpeed);
        break;
    }
}

// A bomb rooster that touches Sly knocks him back and blows up, and with it every other rooster it
// touches.
s32 ChooseBombRoosterState(BombRooster* self)
{
    s32 next = ChooseAgentState(self);
    if (next == AGENT_STATE_DEFEATED) {
        return next;
    }
    Controllable* player = GetActiveControllable();
    if (player && AreCollidersTouching(self, player)) {
        HitRequest hit;
        ListFrame frame;
        InitHitRequest(&hit, HIT_KIND_KNOCKBACK, self);
        next = AGENT_STATE_DEFEATED;
        player->descriptor()->applyHit(player, &hit);
    }
    for (ChickenHuntAgent* other = (ChickenHuntAgent*)self->world->chickenHuntAgents.head; other;
         other = (ChickenHuntAgent*)other->listLink.next) {
        if (other != self && IsObjectOfKind(other, CLASS_BOMB_ROOSTER_AGENT) && AreCollidersTouching(self, other)) {
            ChangeAgentState(other, AGENT_STATE_DEFEATED, NULL);
        }
    }
    return next;
}

// A bomb rooster always goes for Sly.
s32 CanBombRoosterSeeTarget(BombRooster* self)
{
    if (IsPadSelectFlagHeld(self->world)) {
        return 0;
    }
    if (self->state == AGENT_STATE_DEFEATED || self->state == AGENT_STATE_HURT) {
        return 0;
    }
    return 1;
}

// A bomb rooster that Sly hits blows up in his face and knocks him back.
s32 HandleBombRoosterObjectEvent(BombRooster* self, ObjectEvent* event)
{
    if (self->state == AGENT_STATE_HURT || self->state == AGENT_STATE_DEFEATED) {
        return 1;
    }
    if (HandleAgentObjectEvent(self, event) == 0) {
        return 0;
    }
    Controllable* player = GetActiveControllable();
    Controllable* source = (Controllable*)event->source;
    if (source == player) {
        HitRequest hit;
        InitHitRequest(&hit, HIT_KIND_KNOCKBACK, self);
        source->descriptor()->applyHit(source, &hit);
    }
    return 1;
}

void EnterBombRoosterState(BombRooster* self, s32 oldState, Animation* clip)
{
    EnterAgentState(self, oldState, clip);
    switch (self->state) {
    case AGENT_STATE_DEFEATED:
        RemoveBombRooster(g_chickenHuntManager, self);
        FreeAgentSpawn(self);
        break;
    case AGENT_STATE_CHASE:
        FreeAgentSpawn(self);
        SetAnimationPlayerSpeed(self->statePlayer, self->runSpeed);
        break;
    }
}

extern const ChickenHuntTuning g_defaultChickenHuntTuning = {
    { 8.0f, 6.0f, { { 0.0f, 1.0f, 0.0f } } },
    { { 0.3f, 0.6f }, { 0.8f, 1.3f }, { { 0.0f, 1.0f, 0.0f } } },
    0.3f,
    { 3.5f, 5.0f },
    { 2.0f, 2.5f },
    { { 0.0f, 1.0f, 0.0f } },
    { 0.85f, 1.0f, { { 0.0f, 1.0f, 0.0f } } },
    { 0.8f, 1.0f, { { 0.0f, 1.0f, 0.0f } } },
};

void InitChickenHuntManager(ChickenHuntManager* self)
{
    InitPlacedObject(self);
    self->chickenGoal = 50;
    self->timeLimit = 90.0f;
    ChickenHuntTuning tuning = g_defaultChickenHuntTuning;
    self->tunings[0] = tuning;
    self->tunings[1] = tuning;
    self->tunings[1].roosterDelayFrom.Set(12.0f, 12.0f);
    self->tunings[1].roosterDelayTo.Set(12.0f, 12.0f);
    self->assistCurve.Set(0.0f, 1.0f, 0.0f);
    self->nextRoosterTime = TIME_NEVER;
    self->maxBombRoosters = CHICKEN_HUNT_MAX_BOMB_ROOSTERS;
    self->roostersStarted = 0;
    g_chickenHuntManager = self;
}

// Finds what the hunt is played with and blends its tuning for the level's assist level.
void StartChickenHuntManager(ChickenHuntManager* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_chickenHuntManagerLinks), g_chickenHuntManagerLinks);
    self->stageWalker = CreateStateWalker(self->stageGraph, NULL, CHICKEN_HUNT_STAGE_START, 0);
    GetStateWalkerCurrentKey(self->stageWalker, &self->lastStage);
    AddStateWalkerListener(self->stageWalker, self);
    for (s32 i = 0; i < self->spawnCount; i++) {
        ChickenHuntSpawn* spawn = &self->spawns[i];
        BaseObject* object = FindNearestObjectById(self->world, spawn->id, self);
        spawn->object = object;
        spawn->animation = (Animation*)FindDescendantById(object->world, CHICKEN_SPAWN_ANIMATION_ID, object);
        spawn->exitPoint = FindDescendantById(object->world, CHICKEN_SPAWN_EXIT_POINT_ID, object);
    }
    f32 assistWeight = g_unitRange.Limit(self->assistCurve.Eval(g_currentLevel->assistLevel));
    f32 baseWeight = 1.0f - assistWeight;
    f32* base = (f32*)&self->tunings[0];
    f32* assisted = (f32*)&self->tunings[1];
    f32* blended = (f32*)&self->tuning;
    for (u32 i = 0; i < CHICKEN_HUNT_TUNING_FLOAT_COUNT; i++) {
        *blended++ = baseWeight * *base++ + assistWeight * *assisted++;
    }
    self->maxChickens = (s32)self->tuning.maxChickens.from;
    ComputeChickenHuntRates(self);
}

// Sets the hunt's rates by its progress. Once that passes roosterTrigger the first roosters come at once.
void ComputeChickenHuntRates(ChickenHuntManager* self)
{
    f32 progress = ClampBetween((f32)self->chickensWhacked / (f32)self->chickenGoal, 0.0f, 1.0f);
    ChickenHuntTuning* tuning = &self->tuning;

    f32 weight = ClampBetween(tuning->chickenDelay.curve.Eval(progress), g_unitRange.lo, g_unitRange.hi);
    self->chickenDelay.lo = Lerp(weight, tuning->chickenDelay.from.lo, tuning->chickenDelay.to.lo);
    self->chickenDelay.hi = Lerp(weight, tuning->chickenDelay.from.hi, tuning->chickenDelay.to.hi);

    weight = ClampBetween(tuning->roosterDelayCurve.Eval(progress), g_unitRange.lo, g_unitRange.hi);
    self->roosterDelay.lo = Lerp(weight, tuning->roosterDelayFrom.lo, tuning->roosterDelayTo.lo);
    self->roosterDelay.hi = Lerp(weight, tuning->roosterDelayFrom.hi, tuning->roosterDelayTo.hi);

    self->roosterClipSpeed = Lerp(ClampBetween(tuning->roosterSpeed.curve.Eval(progress), g_unitRange.lo, g_unitRange.hi),
                                 tuning->roosterSpeed.from, tuning->roosterSpeed.to);
    self->chickenClipSpeed = Lerp(ClampBetween(tuning->chickenSpeed.curve.Eval(progress), g_unitRange.lo, g_unitRange.hi),
                                 tuning->chickenSpeed.from, tuning->chickenSpeed.to);
    self->maxChickens = (s32)Lerp(ClampBetween(tuning->maxChickens.curve.Eval(progress), g_unitRange.lo, g_unitRange.hi),
                                  tuning->maxChickens.from, tuning->maxChickens.to);

    if (tuning->roosterTrigger < progress && self->roostersStarted == 0) {
        self->roostersStarted = 1;
        self->nextRoosterTime = g_gameClock.time;
    }
}

// Raises the assist level when the time runs out, by more the more chickens were left.
void RaiseAssistForChickenHuntFailure(ChickenHuntManager* self)
{
    f32 whackedShare = ClampBetween((f32)self->chickensWhacked / (f32)self->chickenGoal, 0.0f, 1.0f);
    RaiseAssistForFailure(&g_assistController, 1.0f - whackedShare * 0.8f);
}

// The hunt's timer ran out: the hunt is lost, unless the last chicken was just whacked.
void EndChickenHuntOnTimeout(TimerElement* timer, s32 event)
{
    if (event == TIMER_EVENT_EXPIRED) {
        s32 targetKey;
        s32 currentKey;
        GetStateWalkerTargetKey(g_chickenHuntManager->stageWalker, &targetKey);
        GetStateWalkerCurrentKey(g_chickenHuntManager->stageWalker, &currentKey);
        if (targetKey != CHICKEN_HUNT_STAGE_WON && currentKey != CHICKEN_HUNT_STAGE_WON) {
            SetStateWalkerTarget(g_chickenHuntManager->stageWalker, CHICKEN_HUNT_STAGE_TIMED_OUT);
            RaiseAssistForChickenHuntFailure(g_chickenHuntManager);
        }
    }
}

void UpdateChickenHuntManager(ChickenHuntManager* self, f32 dt)
{
    s32 stage;
    UpdatePlacedObject(self, dt);
    GetStateWalkerCurrentKey(self->stageWalker, &stage);
    if (stage == CHICKEN_HUNT_STAGE_PLAYING) {
        if (self->nextRoosterTime < g_gameClock.time) {
            ReleaseBombRoosterPair(self);
        }
        if (self->nextChickenTime < g_gameClock.time) {
            ReleaseChickenAtRandomSpawn(self);
        }
        Controllable* player = GetActiveControllable();
        player->descriptor()->getHitPhase(player);
    }
}

// Shows the count of chickens and the timer while playing, unless a menu or a fade covers the
// screen.
void ShowChickenHuntDisplays(ChickenHuntManager* self)
{
    s32 stage;
    GetStateWalkerCurrentKey(self->stageWalker, &stage);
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

// Returns the tuning that the level's tuning properties set.
void* GetChickenHuntTuning(ChickenHuntManager* self)
{
    return &self->tunings[self->editedTuning];
}

void AddChickenHuntSpawn(ChickenHuntManager* self, s32 id)
{
    s32 index = self->spawnCount;
    self->spawnCount = index + 1;
    self->spawns[index].id = id;
}

// Releases up to two bomb roosters, each from the free spawn farthest from Sly, and the second also
// far from the first. A spawn on screen comes before any other.
void ReleaseBombRoosterPair(ChickenHuntManager* self)
{
    Vec4 firstSpawnPos;
    Vec4 pos;
    Vec4 screen;
    Mat3 rot;
    s32 released = 0;
    s32 spawnSize = sizeof(ChickenHuntSpawn);

    do {
        if (self->bombRoostersOut >= CHICKEN_HUNT_MAX_BOMB_ROOSTERS) {
            self->nextRoosterTime = TIME_NEVER;
            return;
        }
        ChoosePoolObject(self->bombRoosterPool);
        if (!self->bombRoosterPool->chosenObject) {
            return;
        }
        PlacedObject* player = GetActiveControllable();
        s32 best = -1;
        f32 bestDistance = 0.0f;
        // On screen first, then anywhere.
        for (s32 pass = 0; pass < 2; pass++) {
            for (s32 i = 0; i < self->spawnCount; i++) {
                ChickenHuntSpawn* candidate = &self->spawns[i];
                if (candidate->taken != 0 || candidate->animationPlayer) {
                    continue;
                }
                GetObjectWorldPosition(candidate->exitPoint, &pos);
                if (pass == 0) {
                    ProjectPointToCamera(g_camera, &((PlacedObject*)candidate->object)->worldPos, &screen);
                    if (screen.x < -1.0f || screen.x > 1.0f || screen.y < -1.0f || screen.y > 1.0f) {
                        continue;
                    }
                }
                f32 distance = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(player->worldPos), Vu0::Q(pos))));
                if (released == 1) {
                    distance += Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(firstSpawnPos), Vu0::Q(pos))));
                }
                if (bestDistance < distance) {
                    bestDistance = distance;
                    best = i;
                }
            }
            if (best >= 0) {
                break;
            }
        }
        if (best < 0) {
            return;
        }
        BombRooster* rooster = (BombRooster*)self->bombRoosterPool->chosenObject;
        ChickenHuntSpawn* spawn = (ChickenHuntSpawn*)((u8*)self->spawns + best * spawnSize);
        LaunchChosenPoolObject(self->bombRoosterPool, 0);
        GetObjectWorldPosition(spawn->exitPoint, &pos);
        GetObjectWorldRotation(spawn->exitPoint, &rot);
        rooster->descriptor()->setPosition(rooster, &pos);
        rooster->descriptor()->setRotation(rooster, &rot);
        rooster->descriptor()->setVelocity(rooster, &g_zeroVector);
        rooster->descriptor()->setSpin(rooster, &g_zeroVector);
        if (released == 0) {
            firstSpawnPos = pos;
        }
        CreateAnimationPlayerForObject(spawn->animation, spawn->object, 0.0f, 1.0f, 0, &spawn->animationPlayer);
        released++;
        AddAnimationPlayerListener(spawn->animationPlayer, self);
        self->bombRoostersOut++;
        self->nextRoosterTime = g_gameClock.time + self->roosterDelay.Random();
        rooster->spawn = spawn;
        spawn->taken = 1;
        rooster->runSpeed = self->roosterClipSpeed;
    } while (released < CHICKEN_HUNT_MAX_BOMB_ROOSTERS);
}

// Lets a chicken out of a random free spawn and schedules the next one; with the most out, none is
// scheduled until one is whacked.
void ReleaseChickenAtRandomSpawn(ChickenHuntManager* self)
{
    ChickenHuntSpawn* freeSpawns[CHICKEN_HUNT_SPAWN_CAPACITY];
    Vec4 position;
    Mat3 rotation;
    if (self->chickensOut >= self->maxChickens) {
        self->nextChickenTime = TIME_NEVER;
        return;
    }
    ChoosePoolObject(self->chickenPool);
    if (!self->chickenPool->chosenObject) {
        return;
    }
    s32 freeCount = 0;
    for (s32 i = 0; i < self->spawnCount; i++) {
        ChickenHuntSpawn* candidate = &self->spawns[i];
        if (!candidate->taken && !candidate->animationPlayer) {
            freeSpawns[freeCount++] = candidate;
        }
    }
    if (freeCount <= 0) {
        return;
    }
    s32 pick = RandomIntInRange(0, freeCount - 1);
    Chicken* chicken = (Chicken*)self->chickenPool->chosenObject;
    ChickenHuntSpawn* spawn = freeSpawns[pick];
    LaunchChosenPoolObject(self->chickenPool, 0);
    GetObjectWorldPosition(spawn->exitPoint, &position);
    GetObjectWorldRotation(spawn->exitPoint, &rotation);
    chicken->descriptor()->setPosition(chicken, &position);
    chicken->descriptor()->setRotation(chicken, &rotation);
    chicken->descriptor()->setVelocity(chicken, &g_zeroVector);
    chicken->descriptor()->setSpin(chicken, &g_zeroVector);
    CreateAnimationPlayerForObject(spawn->animation, spawn->object, 0.0f, 1.0f, 0, &spawn->animationPlayer);
    AddAnimationPlayerListener(spawn->animationPlayer, self);
    self->chickensOut++;
    self->nextChickenTime = g_gameTime + self->chickenDelay.Random();
    chicken->spawn = spawn;
    spawn->taken = 1;
}

// Counts out a bomb rooster that blew up. None is scheduled while the most are out, so the next pair is
// scheduled now if they were.
void RemoveBombRooster(ChickenHuntManager* self, BombRooster* rooster)
{
    if (self->bombRoostersOut == self->maxBombRoosters) {
        self->nextRoosterTime = g_gameClock.time + self->roosterDelay.Random();
    }
    self->bombRoostersOut--;
}

// Counts a whacked chicken. At the goal the timer stops, and the hunt is won unless the time ran
// out first or Sly is going down; the bomb roosters still out then blow up.
void CountWhackedChicken(ChickenHuntManager* self, Chicken* chicken)
{
    s32 goal = self->chickenGoal;
    s32 count = self->chickensWhacked + chicken->countValue;
    if (count < 0) {
        count = 0;
    } else if (goal < count) {
        count = goal;
    }
    self->chickensWhacked = count;
    if (self->chickensWhacked >= self->chickenGoal) {
        BombRooster* roosters[CHICKEN_HUNT_GATHER_MAX];
        s32 currentKey;
        s32 targetKey;
        GetStateWalkerCurrentKey(self->stageWalker, &currentKey);
        GetStateWalkerTargetKey(self->stageWalker, &targetKey);
        Controllable* player = GetActiveControllable();
        s32 hitPhase = player->descriptor()->getHitPhase(player);
        if (currentKey != CHICKEN_HUNT_STAGE_TIMED_OUT && targetKey != CHICKEN_HUNT_STAGE_TIMED_OUT
            && hitPhase != HIT_PHASE_DOWN) {
            SetStateWalkerTarget(self->stageWalker, CHICKEN_HUNT_STAGE_WON);
            s32 roosterCount = GatherObjectsOfClass(self->world, OBJECT_SEARCH_WORLD, CLASS_BOMB_ROOSTER_AGENT, NULL,
                                                    ARRAY_COUNT(roosters), roosters);
            for (s32 i = 0; i < roosterCount; i++) {
                ChangeAgentState(roosters[i], AGENT_STATE_DEFEATED, NULL);
            }
        }
        StopTimer(&g_timerElement);
    }
    ComputeChickenHuntRates(self);
    // None is scheduled while the most are out, so the next one is scheduled now if they were.
    if (self->chickensOut == self->maxChickens) {
        self->nextChickenTime = g_gameClock.time + self->chickenDelay.Random();
    }
    self->chickensOut--;
}

void HandleChickenHuntManagerNotification(ChickenHuntManager* self, s32 kind, void* arg)
{
    HandlePlacedObjectNotification(self, kind, arg);
    switch (kind) {
    case OBJECT_NOTIFY_ANIMATION_STOPPED: {
        s32 i;
        for (i = 0; i < self->spawnCount; i++) {
            if (self->spawns[i].animationPlayer == arg) {
                break;
            }
        }
        if (i < self->spawnCount) {
            self->spawns[i].animationPlayer = NULL;
        }
        break;
    }
    case OBJECT_NOTIFY_WALKER_EDGE_STARTED:
        if (arg == self->stageWalker) {
            s32 stage;
            GetStateWalkerCurrentKey(self->stageWalker, &stage);
            if (stage == CHICKEN_HUNT_STAGE_PLAYING) {
                g_minigameCountCaption.target = &self->chickensWhacked;
                g_minigameCountCaption.limit = &self->chickenGoal;
                SetWorldHudOwner(self->world, self);
                ShowTimer(&g_timerElement, self->timeLimit);
                SetTimerLimit(&g_timerElement, 0.0f, EndChickenHuntOnTimeout);
                StartTimerCounting(&g_timerElement);
            }
            if (self->lastStage == CHICKEN_HUNT_STAGE_PLAYING) {
                g_minigameCountCaption.vt->hide(&g_minigameCountCaption);
                g_timerElement.vt->hide(&g_timerElement);
                SetWorldHudOwner(self->world, NULL);
            }
            self->lastStage = stage;
        }
        break;
    }
}
