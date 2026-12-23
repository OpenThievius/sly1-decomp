// SPDX-License-Identifier: CC0-1.0
// Muggshot, the boss of Sunset Snake Eyes (MuggshotBoss, an agent). He fights Sly in three places in
// turn, chasing him and firing his two guns. Sly beats him by turning mirrors until they burn him,
// which the level's script counts.
#include "common.h"
#include "class_id.h"
#include "game_clock.h"
#include "object_pool.h"
#include "controllable.h"
#include "game_progress.h"
#include "screen_element.h"
#include "object_link.h"
#include "object_message.h"
#include "shapes.h"
#include "deferred_request.h"
#include "vu0.h"
#include "value_range.h"
#include "aim_blend_grid.h"
#include "camera.h"
#include "pose_source.h"
#include "ring_params.h"
#include "object_finder.h"
#include "functions/material.h"
#include "functions/base_object.h"
#include "functions/blend_animation.h"
#include "functions/camera.h"
#include "functions/collider_span.h"
#include "functions/game_progress.h"
#include "functions/draw_requests.h"
#include "functions/heap.h"
#include "functions/memory_card.h"
#include "functions/object_pool.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/player_blend.h"
#include "functions/screen_element.h"
#include "functions/state_walker.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/world.h"
#include "functions/muggshot_boss.h"
#include "functions/agent.h"
#include "functions/sound_system.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/effect_spawner.h"
#include "functions/memory_set.h"
#include "functions/player.h"
#include "functions/player_hurt.h"
#include "functions/screen_element_set.h"
#include "quadratic_curve.h"
#include "scalar_math.h"
#include "agent_state.h"
#include "math_constants.h"
#include "libm.h"
#include "level_data_ids.h"
#include "state_walker.h"
#include "sound_effect.h"
#include "sound_effect_id.h"

ObjectLink g_muggshotBossLoadLinks[] = {
    { 0, RUN_LEVEL_SLOW_CLIP, offsetof(MuggshotBoss, gaitClips[GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_SLOW)].anim) },
    { 0, RUN_LEVEL_FAST_CLIP, offsetof(MuggshotBoss, gaitClips[GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_FAST)].anim) },
};
ObjectLink g_muggshotBossStartLinks[] = {
    { OBJECT_LINK_SEARCH_WORLD, MUGGSHOT_STAGE_GRAPH_ID, offsetof(MuggshotBoss, walkerGraph) },
    { 0, MUGGSHOT_LEFT_GUN_POOL_ID, offsetof(MuggshotBoss, leftGunPool) },
    { 0, MUGGSHOT_RIGHT_GUN_POOL_ID, offsetof(MuggshotBoss, rightGunPool) },
};
s32 g_muggshotBossPhaseEndClipIds[] = { MUGGSHOT_FIGHT_1_END_CLIP, MUGGSHOT_FIGHT_2_END_CLIP, MUGGSHOT_FIGHT_3_END_CLIP };
// The parts of him the burn ring goes around, each with its reach.
RingAnchor g_muggshotBossRingAnchors[] = {
    { LEFT_HAND_ID, 50.0f, NULL },
    { RIGHT_HAND_ID, 50.0f, NULL },
    { LEFT_ANKLE_ID, 80.0f, NULL },
    { RIGHT_ANKLE_ID, 80.0f, NULL },
    { BODY_ID, 70.0f, NULL },
    { HEAD_ID, 220.0f, NULL },
};

void InitMuggshotBoss(MuggshotBoss* self)
{
    InitAgent(self);
    self->pendingStage = STATE_WALKER_KEY_NONE;
}

void LoadMuggshotBoss(MuggshotBoss* self, BufferedStream* stream)
{
    LoadAgent(self, stream);
    ResolveObjectLinks(self, ARRAY_COUNT(g_muggshotBossLoadLinks), g_muggshotBossLoadLinks);
}

void StartMuggshotBoss(MuggshotBoss* self)
{
    StartAgent(self);
    SetWorldHudOwner(self->world, self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_muggshotBossStartLinks), g_muggshotBossStartLinks);
    CreateGaitBlend(self, self->gaitClips, &self->gaitBlend);
    self->stateClips[AGENT_STATE_CHASE].obj = self->gaitBlend;
    self->walker = CreateStateWalker(self->walkerGraph, NULL, MUGGSHOT_STAGE_START, 0);
    for (s32 phase = 0; phase < MUGGSHOT_PHASE_COUNT; phase++) {
        self->phaseEndClips[phase] = ResolveAgentClip(self, g_muggshotBossPhaseEndClipIds[phase]);
    }
    self->ringAnchorCount = ARRAY_COUNT(g_muggshotBossRingAnchors);
    self->ringAnchors = (RingAnchor*)CopyToFrontMemory(sizeof(g_muggshotBossRingAnchors), g_muggshotBossRingAnchors);
    for (s32 i = 0; i < self->ringAnchorCount; i++) {
        RingAnchor* anchor = &self->ringAnchors[i];
        anchor->obj = (PlacedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_DESCENDANTS, anchor->objectId, self);
    }
}

// Draws the ring of fire around Muggshot as his own mirrors burn him: DrawMuggshotBoss's deferred
// request.
void DrawMuggshotBossBurnRing(DeferredRequest* request)
{
    MuggshotBoss* self = request->muggshot;
    static RingParams params = {
        RING_TEXTURE_FROM_TOP, 5.0f, 0.5f,
        {
            { { 0.0f, 0.0f, 0.0f }, 0.0f, 100.0f, RingColor(0x80FFFFFF) },
            { { 0.0f, 0.5f, 0.0f }, 0.0f, 50.0f, RingColor(0x80FFFFFF) },
            { { 75.0f, 1.0f, 0.0f }, 1.0f, -100.0f, RingColor(0x80FFFFFF) },
        },
    };
    Material* texture = FindMaterial(RING_TEXTURE_FIRE);
    params.textures[1] = texture;
    params.textures[0] = texture;
    DrawRingAroundAnchors(&self->worldPos, RING_SEVEN_POINT_COUNT, g_ringSevenPoints, self->ringAnchorCount,
                          self->ringAnchors, &params, request);
}

// The classes that never block his line of fire.
s32 g_muggshotBossSeeThroughClasses[] = { CLASS_MODEL_PART_COLLIDER, CLASS_CONTROLLABLE, CLASS_EXPLOSIVE_SHOT,
                                          CLASS_TRIGGER_VOLUME, CLASS_DECOY };
f32 g_muggshotBossLineRadius = 150.0f;
f32 g_muggshotBossAimLookaheadTime = 0.25f;
// How far ahead in time he leads his target at most: with full assist, then with none.
f32 g_muggshotBossLeadTimeLimits[] = { 0.0f, 0.25f };
s32 g_muggshotBossPhaseEndStates[] = { AGENT_STATE_HURT, AGENT_STATE_HURT, AGENT_STATE_DEFEATED };
s32 g_muggshotBossRetreatStages[] = { MUGGSHOT_STAGE_RETREAT_1, MUGGSHOT_STAGE_RETREAT_2, MUGGSHOT_STAGE_DEFEATED };
// The share of his run in his chase by the distance to his target: with no assist, then with full.
PaddedQuadratic g_muggshotBossPaceCurve = { { 0.0f, 0.00125f, 0.0f } };
PaddedQuadratic g_muggshotBossAssistedPaceCurve = { { 0.0f, 0.0004f, 0.0f } };
// That share's scale by how far he still has to turn.
PaddedQuadratic g_muggshotBossTurnBlendCurve = { { 1.3f, -0.2546479f, 0.0f } };
f32 g_muggshotBossUnusedTime = 0.1f;    // unused
f32 g_muggshotBossShotHeight = 20.0f;
f32 g_muggshotBossShotRaise = 20.0f;

void DrawMuggshotBoss(MuggshotBoss* self, Camera* camera, FadedTransform* transform)
{
    DrawAgent(self, camera, transform);
    if (self->burning) {
        DeferredRequest request;
        FillMemory(&request, 0, sizeof(request));
        request.group = DRAW_GROUP_TRANSLUCENT;
        request.depth = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(camera->position)),
                                                 Vu0::Q(camera->forward)));
        request.muggshot = self;
        request.callback = DrawMuggshotBossBurnRing;
        QueueDeferredRequest(&request);
    }
}

// Returns which of the listed colliders the segment from start to end, widened by radius, meets first, with that
// hit in *hitOut (optional), or null when it meets none. With NEAREST_SPAN_LEAVING, a collider the segment
// starts inside of counts only where the segment enters it again.
Collider* FindFirstColliderOnSweptSegment(s32 flags, Vec4* start, Vec4* end, s32 count, Collider** colliders,
                                          ColliderSpan* hitOut, f32 radius)
{
    ColliderSpan hits[2];
    Collider* best = NULL;
    f32 bestEntry = F32_MAX;

    for (s32 i = 0; i < count; i++) {
        Collider* collider = colliders[i];
        s32 hitCount = CollectSweptColliderSpans(collider, start, end, radius, 2, hits);
        s32 first = 0;
        if (hitCount > 0 && hits[0].time[0] == 0.0f && (flags & NEAREST_SPAN_LEAVING)) {
            first = 1;
        }
        if (first < hitCount) {
            ColliderSpan* hit = &hits[first];
            if (hit->time[0] < bestEntry) {
                bestEntry = hit->time[0];
                best = collider;
                if (hitOut) {
                    *hitOut = *hit;
                }
            }
        }
    }
    return best;
}

// Whether a collider blocks Muggshot's line of fire.
s32 IsMuggshotBossBlocker(void* boss, Collider* collider)
{
    u32 i;
    for (i = 0; i < ARRAY_COUNT(g_muggshotBossSeeThroughClasses); i++) {
        if (IsObjectOfKind(collider->body(), g_muggshotBossSeeThroughClasses[i])) {
            break;
        }
    }
    if (i < ARRAY_COUNT(g_muggshotBossSeeThroughClasses)) {
        return 0;
    }
    if (collider->body()->desc->head.id == CLASS_COLLIDER) {
        return 0;
    }
    if (IsObjectOfKind(collider->body(), CLASS_TELEPORT_VOLUME)) {
        if (collider->body()->descriptor()->ignoresContact(collider->body(), (Collider*)boss) == 0) {
            return 0;
        }
    }
    if (MatchesObjectId(collider->body(), MUGGSHOT_SEE_THROUGH_ID_A) != 0
        || MatchesObjectId(collider->body(), MUGGSHOT_SEE_THROUGH_ID_B) != 0) {
        return 0;
    }
    return 1;
}

s32 IsMuggshotBossLineBlocked(MuggshotBoss* self, Vec4* start, Vec4* end)
{
    ColliderSpan hit;
    s32 count;
    Collider** colliders;
    PushBackMemoryMark();
    GatherCollidersInBox(self->world, NULL, start, end, IsMuggshotBossBlocker, self, &count, &colliders);
    Collider* blocker = FindFirstColliderOnSweptSegment(0, start, end, count, colliders, &hit, g_muggshotBossLineRadius);
    PopBackMemoryMark();
    return blocker != NULL;
}

// Whether he may fire. In his first two fights he needs a clear line to Sly, or to where Sly will be
// in a moment; in the third he fires regardless.
s32 CanMuggshotBossAttackTarget(MuggshotBoss* self)
{
    Vec4 aheadPos;
    s32 stage;

    if (g_gameTime < self->nextAttackTime) {
        return 0;
    }
    Controllable* target = (Controllable*)self->descriptor()->selectTarget(self);
    if (!target) {
        return 0;
    }
    if (target->desc->flags & CLASS_FLAG_CONTROLLABLE && target->descriptor()->getHitPhase(target)) {
        return 0;
    }
    GetStateWalkerCurrentKey(self->walker, &stage);
    switch (stage) {
    case MUGGSHOT_STAGE_FIGHT_1:
    case MUGGSHOT_STAGE_FIGHT_2:
        if (!IsMuggshotBossLineBlocked(self, &self->worldPos, &target->worldPos)) {
            return 1;
        }
        ComputeObjectFrameAhead(target, NULL, g_muggshotBossAimLookaheadTime, &aheadPos, NULL, NULL, NULL);
        if (!IsMuggshotBossLineBlocked(self, &self->worldPos, &aheadPos)) {
            return 1;
        }
        break;
    case MUGGSHOT_STAGE_FIGHT_3:
        return 1;
    }
    return 0;
}

// Whether he goes for Sly: only during his fights, and not while hurt.
s32 CanMuggshotBossSeeTarget(MuggshotBoss* self)
{
    s32 stage;
    if (IsPadSelectFlagHeld(self->world) || self->disabled != 0 || self->state == AGENT_STATE_HURT
        || self->state == AGENT_STATE_DEFEATED || !self->descriptor()->selectTarget(self)) {
        return 0;
    }
    GetStateWalkerCurrentKey(self->walker, &stage);
    switch (stage) {
    default:
        return 0;
    case MUGGSHOT_STAGE_FIGHT_1:
    case MUGGSHOT_STAGE_FIGHT_2:
    case MUGGSHOT_STAGE_FIGHT_3:
        return 1;
    }
}

// Being hurt costs him no hit, as his fights end by the script's count of mirrors. Once he is beaten the
// episode's boss is marked beaten and the game is saved.
void EnterMuggshotBossState(MuggshotBoss* self, s32 previousState, Animation* clip)
{
    EnterAgentState(self, previousState, clip);
    switch (self->state) {
    case AGENT_STATE_HURT:
        self->contactsDisabled = 0;
        self->hitsLeft++;
        break;
    case AGENT_STATE_DEFEATED:
        MarkBossBeaten(EPISODE_SUNSET_SNAKE_EYES);
        StartMemoryCardSave(&g_memoryCard);
        break;
    }
}

// Before the fights he idles at home rather than give chase.
s32 ChooseMuggshotBossState(MuggshotBoss* self)
{
    if (self->state == AGENT_STATE_RETURN) {
        s32 stage;
        GetStateWalkerCurrentKey(self->walker, &stage);
        if (stage == MUGGSHOT_STAGE_START && GetAgentSquadState(self) == GUARD_SQUAD_STATE_CALM) {
            return AGENT_STATE_IDLE;
        }
    }
    return ChooseAgentState(self);
}

// Ends a fight, which the level's script does once Sly has turned enough mirrors on him: he burns,
// loses a segment of his gauge and retreats, or is beaten after the last.
void AdvanceMuggshotBossPhase(MuggshotBoss* self)
{
    DecrementBossGauge(&g_bossGauge);
    s32 phase = self->phase;
    ChangeAgentState(self, g_muggshotBossPhaseEndStates[phase], self->phaseEndClips[phase]);
    self->pendingStage = g_muggshotBossRetreatStages[self->phase];
    self->phase++;
}

void UpdateMuggshotBoss(MuggshotBoss* self, f32 dt)
{
    UpdateAgent(self, dt);
}

// Shows the gauge of the fights he has left during each of them.
void ShowMuggshotBossGauge(MuggshotBoss* self)
{
    s32 stage;
    GetStateWalkerCurrentKey(self->walker, &stage);
    s32 visible = 0;
    switch (stage) {
    case MUGGSHOT_STAGE_FIGHT_1:
    case MUGGSHOT_STAGE_FIGHT_2:
    case MUGGSHOT_STAGE_FIGHT_3:
        visible = AreMenusAndFadeClear();
        break;
    }
    if (visible) {
        g_bossGauge.vt->show(&g_bossGauge);
    } else {
        g_bossGauge.vt->hide(&g_bossGauge);
    }
}

// Retreating, he heads for the place the script has set; with none he stays put before the fights and
// comes for Sly after.
void UpdateMuggshotBossGoal(MuggshotBoss* self, s32 onEntry)
{
    switch (self->state) {
    case AGENT_STATE_RETURN:
        if (self->returnObject) {
            Vec4 pos;
            GetObjectWorldPosition(self->returnObject, &pos);
            SetAgentGoalPoint(self, &pos);
        } else {
            s32 stage;
            GetStateWalkerCurrentKey(self->walker, &stage);
            switch (stage) {
            case MUGGSHOT_STAGE_START:
            case MUGGSHOT_STAGE_INTRO:
                SetAgentGoalPoint(self, &self->worldPos);
                break;
            default:
                SetAgentGoalPoint(self, &g_player->worldPos);
                break;
            }
        }
        break;
    default:
        UpdateAgentGoal(self, onEntry);
        break;
    }
}

// His step shakes the ground.
static inline void PlayMuggshotFootfall()
{
    StartCameraShake(g_camera);
    StartSoundEffect(SOUND_EFFECT_MUGGSHOT_FOOTFALL, NULL, NULL, NULL, SOUND_DEFAULT_FAR_RANGE, SOUND_DEFAULT_NEAR_RANGE,
                     1.0f, 0.0f, 0.0f, NULL, NULL);
}

// The distance between two points along the ground, their heights aside.
static inline f32 HorizontalDistance(Vec4& a, Vec4& b)
{
    typedef Vu0::Vec Vec;
    return Vu0::ToFpuFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Sub(Vec::Of(a), Vec::Of(b)).q, Vu0::Sub(Vec::Of(a), Vec::Of(b)).q)));
}

// Chasing, blends his walk into his run by Sly's distance and shakes the ground at each step.
// Attacking, turns him to where Sly will be when his shot gets there.
void UpdateMuggshotBossState(MuggshotBoss* self)
{
    typedef Vu0::Vec Vec;
    UpdateAgentState(self);
    switch (self->state) {
    case AGENT_STATE_CHASE: {
        if (!self->statePlayer) {
            break;
        }
        if (g_player && g_player->stunActive != 0) {
            return;
        }
        PlacedObject* target = self->descriptor()->selectTarget(self);
        f32 pace;
        if (target) {
            f32 dist = HorizontalDistance(self->worldPos, target->worldPos);
            f32 fullPace = g_unitRange.Limit(g_muggshotBossPaceCurve.Eval(dist));
            f32 assistedPace = g_unitRange.Limit(g_muggshotBossAssistedPaceCurve.Eval(dist));
            f32 assist;
            GetMuggshotBossAssistFactor(self, &assist);
            pace = assist * assistedPace + (1.0f - assist) * fullPace;
        } else {
            pace = 1.0f;
        }
        f32 facing = ArctangentOfRatio(self->worldRot.r[0].y, self->worldRot.r[0].x);
        f32 turn = fabsf(WrapAngle(facing - self->heading));
        f32 turnScale = g_unitRange.Clamp(g_muggshotBossTurnBlendCurve.Eval(turn));
        SetGaitBlendFromStick(self->heading, pace * turnScale, self, self->gaitClips, self->gaitBlend);
        // A foot is down in its curve's first key range.
        PositionCurve* curve = FindAnimationTrackForObject(self->gaitBlend, self->leftFoot)->pos;
        BlendSequence* ranges = ((BlendedPositionCurve*)curve)->sequence;
        s32 leftFootDown = FindCyclicRangeIndex(self->statePlayer->time, self->gaitBlend->length,
                                                ranges->rangeCount, ranges->ranges, NULL) == 0;
        curve = FindAnimationTrackForObject(self->gaitBlend, self->rightFoot)->pos;
        ranges = ((BlendedPositionCurve*)curve)->sequence;
        s32 rightFootDown = FindCyclicRangeIndex(self->statePlayer->time, self->gaitBlend->length,
                                                 ranges->rangeCount, ranges->ranges, NULL) == 0;
        if (leftFootDown && self->leftFootDown == 0) {
            PlayMuggshotFootfall();
        }
        if (rightFootDown && self->rightFootDown == 0) {
            PlayMuggshotFootfall();
        }
        self->leftFootDown = leftFootDown;
        self->rightFootDown = rightFootDown;
        break;
    }
    case AGENT_STATE_ATTACK: {
        if (IsAgentFacingBlocked(self)) {
            return;
        }
        Vec4 toAim;
        PaddedQuadratic leadCurve = { { 0.0f, 1.0f / 6000.0f, 0.0f } }; // a shot's flight time
        f32 assist;
        GetMuggshotBossAssistFactor(self, &assist);
        f32 rest = 1.0f - assist;
        f32 leadLimit = (1.0f - rest) * g_muggshotBossLeadTimeLimits[0] + rest * g_muggshotBossLeadTimeLimits[1];
        PlacedObject* target = self->descriptor()->selectTarget(self);
        if (target) {
            f32 leadTime = g_unitRange.Clamp(leadCurve.Eval(HorizontalDistance(target->worldPos, self->worldPos)));
            ComputeObjectFrameAhead(target, NULL, MinF(leadTime, leadLimit), &self->aimPoint, NULL, NULL, NULL);
            Vu0::Q(toAim) = Vu0::Sub(Vec::Of(self->aimPoint), Vec::Of(self->worldPos)).q;
            SetAgentFacingAngles(self, ArctangentOfRatio(toAim.y, toAim.x), 0.0f);
        }
        break;
    }
    }
}

// Done burning at a fight's end, he moves on to the stage kept for him.
void LeaveMuggshotBossState(MuggshotBoss* self, s32 nextState)
{
    LeaveAgentState(self, nextState);
    if (self->state == AGENT_STATE_HURT) {
        if (self->pendingStage != STATE_WALKER_KEY_NONE) {
            SetStateWalkerTarget(self->walker, self->pendingStage);
            self->pendingStage = STATE_WALKER_KEY_NONE;
        }
    }
}

// His clips' markers fire his guns and start and stop his burning.
void HandleMuggshotBossNotification(MuggshotBoss* self, s32 kind, ObjectNotice* notice)
{
    if (kind == OBJECT_NOTIFY_ANIMATION_MARKER && notice->player == self->statePlayer) {
        switch (notice->code) {
        case MUGGSHOT_MARKER_FIRE_LEFT:
        case MUGGSHOT_MARKER_FIRE_RIGHT: {
            ObjectPool* pool = notice->code == MUGGSHOT_MARKER_FIRE_LEFT ? self->leftGunPool : self->rightGunPool;
            s32 stage;
            GetStateWalkerCurrentKey(self->walker, &stage);
            switch (stage) {
            // On his own floor he fires level.
            case MUGGSHOT_STAGE_FIGHT_1:
            case MUGGSHOT_STAGE_FIGHT_2:
                pool->target.point = self->aimPoint;
                pool->target.point.z = self->worldPos.z + g_muggshotBossShotHeight;
                break;
            case MUGGSHOT_STAGE_FIGHT_3:
                pool->target.point = self->aimPoint;
                pool->target.point.z += g_muggshotBossShotRaise;
                break;
            }
            LaunchChosenPoolObject(pool, 1);
            return;
        }
        case MUGGSHOT_MARKER_BURN_ON:
            self->burning = 1;
            break;
        case MUGGSHOT_MARKER_BURN_OFF:
            self->burning = 0;
            break;
        }
    }
    HandleAgentNotification(self, kind, notice);
}

// The assist factor of his first two fights: 0 until the level's assist level is about a quarter.
static inline f32 EarlyFightAssistFactor()
{
    return ClampBetween(g_currentLevel->assistLevel * 1.3f - 0.3f, 0.0f, 1.0f);
}

// How much the game eases his fight, from 0 to 1, by the times Sly has failed the level: he then
// chases more slowly, leads his shots less and waits longer between them.
void GetMuggshotBossAssistFactor(MuggshotBoss* self, f32* factorOut)
{
    s32 stage;
    GetStateWalkerCurrentKey(self->walker, &stage);
    switch (stage) {
    case MUGGSHOT_STAGE_FIGHT_1:
        *factorOut = EarlyFightAssistFactor();
        break;
    case MUGGSHOT_STAGE_FIGHT_2:
        *factorOut = EarlyFightAssistFactor();
        break;
    default:
        *factorOut = g_currentLevel->assistLevel * g_currentLevel->assistLevel;
        break;
    }
}
