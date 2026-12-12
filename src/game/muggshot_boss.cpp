// SPDX-License-Identifier: CC0-1.0
// Muggshot's fight: the methods of class 0x0C (0xE50 bytes, an agent): his links and clips, the
// burn ring drawn around him, the test of his line of fire, his states and the notifications his
// clips send (his shots, his burning).
#include "common.h"
#include "class_id.h"
#include "game_clock.h"
#include "boss_stage.h"
#include "object_pool.h"
#include "asm_func.h"
#include "switched_collider.h"
#include "memory_card.h"
#include "game_progress.h"
#include "screen_element.h"
#include "object_link.h"
#include "message_body.h"
#include "shapes.h"
#include "deferred_request.h"
#include "vu0.h"
#include "value_range.h"
#include "aim_blend_grid.h"
#include "camera.h"
#include "attachment.h"
#include "globals.h"
#include "ring_params.h"
#include "object_finder.h"
#include "functions/anim_record.h"
#include "functions/base_object.h"
#include "functions/blend_animation.h"
#include "functions/camera.h"
#include "functions/collider_span.h"
#include "functions/game_progress.h"
#include "functions/group_marker.h"
#include "functions/heap.h"
#include "functions/memory_card.h"
#include "functions/object_pool.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/player_request.h"
#include "functions/screen_element.h"
#include "functions/state_walker.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/world.h"
#include "functions/muggshot_boss.h"
#include "functions/agent.h"
#include "functions/sound_system.h"
#include "quadratic_curve.h"
#include "agent_state.h"
#include "math_constants.h"

// The camera as an agent's draw method reads it (include/camera.h): its position and the first row
// of its rotation, along which the depth of a deferred request is measured.
struct AgentDrawArgs {
    u8 pad00[0x40];
    Vec4 position;         // 0x40
    u8 pad50[0x80 - 0x50];
    Vec4 firstRotationRow; // 0x80
};

extern f32 g_ringSevenPoints[14];

extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);

#define MUGGSHOT_NO_WALKER_TARGET -1            // pendingWalkerTarget when no stage waits for the hurt state to end
#define MUGGSHOT_PHASES 3                       // the fights before he is beaten
#define MUGGSHOT_BURN_TEXTURE 0x15D             // the burn ring's texture, the fire texture of DrawPlayerBurnRing (FindAnimRecord)
#define MUGGSHOT_RING_REQUEST_GROUP 0xD         // the deferred request group the ring is drawn in
#define NEAREST_HIT_SKIP_TOUCHING 1             // FindNearestHitObject: skip a first hit at the segment's start
#define MUGGSHOT_BLOCKER_KINDS 5                // the classes in g_muggshotBossBlockerKinds
#define MUGGSHOT_SEE_THROUGH_ID_A 0x449         // two objects that never block his line
#define MUGGSHOT_SEE_THROUGH_ID_B 0x44A
#define MUGGSHOT_STEP_SOUND 0x1CC               // played as a foot steps (UpdateMuggshotBossState) [inference: his heavy footfall]
#define MUGGSHOT_MARKER_FIRE_FIRST 0x442        // fire from the first pool
#define MUGGSHOT_MARKER_FIRE_SECOND 0x443       // fire from the second pool
#define MUGGSHOT_MARKER_BURN_ON 0x444           // start drawing the burn ring
#define MUGGSHOT_MARKER_BURN_OFF 0x445
#define MUGGSHOT_BOSS_LEVEL 2                   // the boss MarkBossBeaten records
#define MUGGSHOT_RING_ANCHOR_COUNT 6            // the objects his burn ring passes around

ObjectLink g_muggshotBossLoadLinks[2] = { { 0, 0x82, 0xC24 }, { 0, 0x83, 0xC74 } };
ObjectLink g_muggshotBossStartLinks[3] = {
    { 1, 0x437, offsetof(MuggshotBoss, walkerGraph) },
    { 0, 0x440, offsetof(MuggshotBoss, firstPool) },
    { 0, 0x441, offsetof(MuggshotBoss, secondPool) },
};
s32 g_muggshotBossClipIds[4] = { 0x446, 0x447, 0x448, 0 };
// The objects the burn ring passes around, by id, each with its ring scale (copied into
// ringAnchors, the object found for each id filled in at start): the parts of his links 0x35 and
// 0x36 (the arms, as TurningCollider names them), 0x38 and 0x3B (the legs), 0x60 and 0x50.
RingAnchor g_muggshotBossRingAnchors[MUGGSHOT_RING_ANCHOR_COUNT] = {
    { 0x35, 50.0f, 0 }, { 0x36, 50.0f, 0 }, { 0x38, 80.0f, 0 },
    { 0x3B, 80.0f, 0 }, { 0x60, 70.0f, 0 }, { 0x50, 220.0f, 0 }
};

// Slot 0 of Muggshot (class 0x0C, an agent): no stage waiting for his hurt state to end.
void InitMuggshotBoss(MuggshotBoss* self)
{
    InitAgent(self);
    self->pendingWalkerTarget = MUGGSHOT_NO_WALKER_TARGET;
}

// Slot 10 of Muggshot: loads him as an agent and resolves his two load links.
void LoadMuggshotBoss(MuggshotBoss* self, void* reader)
{
    LoadAgent(self, reader);
    ResolveObjectLinks(self, 2, g_muggshotBossLoadLinks);
}

// Slot 16 of Muggshot: becomes the world's active follower, resolves his links, creates his
// six-entry walk blend (his chase clip) and his stage walker (at MUGGSHOT_STAGE_START), looks up
// the clip that ends each of his three fights, and copies the burn ring's anchors, finding each
// one's object by its id.
void StartMuggshotBoss(MuggshotBoss* self)
{
    s32 phase;
    s32 i;

    StartAgent(self);
    SetWorldActiveFollower(self->world, self);
    ResolveObjectLinks(self, 3, g_muggshotBossStartLinks);
    CreateSixEntryBlend(self, self->blendItems, &self->blendView);
    self->stateClips[AGENT_STATE_CHASE].obj = self->blendView;
    self->walker = CreateStateWalker(self->walkerGraph, 0, MUGGSHOT_STAGE_START, 0);
    for (phase = 0; phase < MUGGSHOT_PHASES; phase++)
        self->phaseEndClips[phase] = ResolveAgentClip(self, g_muggshotBossClipIds[phase]);
    self->ringAnchorCount = MUGGSHOT_RING_ANCHOR_COUNT;
    self->ringAnchors = (RingAnchor*)CopyToFrontMemory(sizeof(g_muggshotBossRingAnchors), g_muggshotBossRingAnchors);
    for (i = 0; i < self->ringAnchorCount; i++) {
        RingAnchor* anchor = &self->ringAnchors[i];
        anchor->obj = (PlacedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_DESCENDANTS, anchor->objectId, self);
    }
}

// The burn ring around Muggshot: DrawPlayerBurnRing's twin (player_request.cpp), the same block
// and fire texture around his own anchors, built once as a function-local static with a brace
// initializer (include/ring_params.h). DrawMuggshotBoss queues it as a deferred request's callback,
// with the agent as the request's argument.
void DrawMuggshotBossBurnRing(DeferredRequest* request)
{
    MuggshotBoss* agent = (MuggshotBoss*)request->arg;
    static RingParams params = {
        1, 5.0f, 0.5f,
        {
            { { 0.0f, 0.0f, 0.0f }, 0.0f, 100.0f, RingColor(0x80FFFFFF) },
            { { 0.0f, 0.5f, 0.0f }, 0.0f, 50.0f, RingColor(0x80FFFFFF) },
            { { 75.0f, 1.0f, 0.0f }, 1.0f, -100.0f, RingColor(0x80FFFFFF) },
        },
    };
    AnimRecord* texture = FindAnimRecord(MUGGSHOT_BURN_TEXTURE);
    params.textures[1] = texture;
    params.textures[0] = texture;
    DrawAngleSortedRing(&agent->worldPos, 7, (Point2*)g_ringSevenPoints, agent->ringAnchorCount, agent->ringAnchors, &params, request);
}

s32 g_muggshotBossBlockerKinds[5] = { CLASS_MODEL_PART_COLLIDER, CLASS_SWITCHED_COLLIDER, CLASS_CONTACT_LIST_OBJECT, CLASS_TRIGGER_VOLUME, CLASS_DECOY };
f32 g_muggshotBossLineRadius = 1.5e+02f;
f32 g_muggshotBossAimLookaheadTime = 0.25f;
f32 g_muggshotBossLeadTimeLimits[2] = { 0.0f, 0.25f };
s32 g_muggshotBossPhaseEndStates[4] = { AGENT_STATE_HURT, AGENT_STATE_HURT, AGENT_STATE_DEFEATED, 0 };
s32 g_muggshotBossRetreatStages[6] = { MUGGSHOT_STAGE_RETREAT_1, MUGGSHOT_STAGE_RETREAT_2, MUGGSHOT_STAGE_DEFEATED, 0, 0, 0 };
f32 g_muggshotBossPaceCurve[4] = { 0.0f, 0.00125f, 0.0f, 0.0f };
f32 g_muggshotBossAssistedPaceCurve[4] = { 0.0f, 0.0004f, 0.0f, 0.0f };
f32 g_muggshotBossTurnBlendCurve[5] = { 1.3f, -0.2546479f, 0.0f, 0.0f, 0.1f };
f32 g_muggshotBossShotHeight = 20.0f;
f32 g_muggshotBossShotRaise = 20.0f;

// Slot 37 of Muggshot: draws him as an agent and, while he burns, queues his burn ring as a
// deferred request sorted by his depth along the camera's view direction (its first rotation row).
void DrawMuggshotBoss(MuggshotBoss* self, AgentDrawArgs* camera, void* transform)
{
    DrawAgent(self, camera, transform);
    if (self->burning) {
        DeferredRequest request;
        FillMemory(&request, 0, sizeof(request));
        request.group = MUGGSHOT_RING_REQUEST_GROUP;
        request.depth = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(camera->position)), Vu0::Q(camera->firstRotationRow)));
        request.arg = self;
        request.callback = (void*)DrawMuggshotBossBurnRing;
        QueueDeferredRequest(&request);
    }
}

// Tests the segment start..end against each of the count colliders and gives back the one hit
// first along it (the earliest entry; 0 if none), copying that hit to hitOut if given. With
// NEAREST_HIT_SKIP_TOUCHING in flags, a first hit at the very start is passed over for the next.
Collider* FindNearestHitObject(s32 flags, Vec4* start, Vec4* end, s32 count, Collider** colliders, ColliderSpan* hitOut, f32 range)
{
    ColliderSpan hits[2];
    Collider* best = 0;
    f32 bestEntry = F32_MAX;
    s32 i;

    for (i = 0; i < count; i++) {
        Collider* collider = colliders[i];
        s32 hitCount = TestColliderSegmentHit(collider, start, end, range, 2, hits);
        s32 first = 0;
        if (hitCount > 0) {
            if (hits[0].time[0] == 0.0f && (flags & NEAREST_HIT_SKIP_TOUCHING)) {
                first = 1;
            }
        }
        if (first < hitCount) {
            ColliderSpan* hit = &hits[first];
            if (hit->time[0] < bestEntry) {
                bestEntry = hit->time[0];
                best = collider;
                if (hitOut != 0) {
                    *hitOut = *hit;
                }
            }
        }
    }
    return best;
}

// GatherCollidersInBox's filter for Muggshot's line of fire: the body a collider belongs to blocks
// it unless it is of one of the excluded classes (g_muggshotBossBlockerKinds) or class id 3, an
// IdFilterObject that does not ignore him (TestIdFilterIgnoresContact gives 0), or one of the two
// see-through objects.
s32 IsMuggshotBossBlocker(void* boss, Collider* node)
{
    s32* kind = g_muggshotBossBlockerKinds;
    u32 i;
    for (i = 0; i < MUGGSHOT_BLOCKER_KINDS; kind++, i++) {
        if (IsObjectOfKind(node->root03(), *kind) != 0) {
            break;
        }
    }
    if (i < MUGGSHOT_BLOCKER_KINDS) {
        return 0;
    }
    if (node->root03()->desc->id == CLASS_COLLIDER) {
        return 0;
    }
    if (IsObjectOfKind(node->root03(), CLASS_ID_FILTER_OBJECT) != 0) {
        if (node->root03()->desc03()->ignoresContact(node->root03(), (Collider*)boss) == 0) {
            return 0;
        }
    }
    if (MatchesObjectId(node->root03(), MUGGSHOT_SEE_THROUGH_ID_A) != 0 || MatchesObjectId(node->root03(), MUGGSHOT_SEE_THROUGH_ID_B) != 0) {
        return 0;
    }
    return 1;
}

// Whether something IsMuggshotBossBlocker accepts lies between start and end: gathers the
// colliders in their box (in back memory, freed after) and looks for a hit along the line.
s32 IsMuggshotBossLineBlocked(MuggshotBoss* self, Vec4* start, Vec4* end)
{
    ColliderSpan hit;
    s32 count;
    Collider** colliders;
    PushBackMemoryMark();
    GatherCollidersInBox(self->world, 0, start, end, IsMuggshotBossBlocker, self, &count, &colliders);
    Collider* blocker = FindNearestHitObject(0, start, end, count, colliders, &hit, g_muggshotBossLineRadius);
    PopBackMemoryMark();
    return blocker != 0;
}

// Slot 93 of Muggshot: whether he may fire at his target: not before his next attack time, nor at
// a target that is being hit. In the first two fights he needs a clear line to it, now or to where
// it will be a moment ahead; in the third he fires without one. Any other stage gives 0.
s32 CanMuggshotBossAttackTarget(MuggshotBoss* self)
{
    Vec4 aheadPos;
    s32 stage;
    SwitchedCollider* target;

    if (g_gameTime < self->nextAttackTime) {
        return 0;
    }
    target = (SwitchedCollider*)self->desc08()->selectTarget(self);
    if (target == 0) {
        return 0;
    }
    if (target->desc->flags & CLASS_FLAG_SWITCHED_COLLIDER) {
        if (target->desc05()->getHitPhase(target)) {
            return 0;
        }
    }
    // Only the first two fights check the line; the third fires without one
    GetStateWalkerCurrentKey(self->walker, &stage);
    if (stage != MUGGSHOT_STAGE_FIGHT_2) {
        if (stage < MUGGSHOT_STAGE_RETREAT_2) {
            if (stage != MUGGSHOT_STAGE_FIGHT_1) {
                return 0;
            }
        } else {
            if (stage == MUGGSHOT_STAGE_FIGHT_3) {
                goto clear;
            }
            return 0;
        }
    }
    // A clear line to the target now, or else to where it will be a moment ahead
    if (IsMuggshotBossLineBlocked(self, &self->worldPos, &target->worldPos) != 0) {
        goto ahead;
    }
clear:
    return 1;
ahead:
    ComputeObjectFrameAtTime((PlacedObject*)target, 0, g_muggshotBossAimLookaheadTime, &aheadPos, 0, 0, 0);
    if (IsMuggshotBossLineBlocked(self, &self->worldPos, &aheadPos) == 0) {
        goto clear;
    }
    return 0;
}

// Slot 87 of Muggshot: whether he goes for Sly: never while pad select is held, while disabled,
// hurt or beaten, or without a target; and only during his three fights.
s32 CanMuggshotBossSeeTarget(MuggshotBoss* self)
{
    s32 stage;
    if (IsPadSelectFlagHeld(self->world) != 0) goto no;
    if (self->disabled != 0) goto no;
    if (self->state == AGENT_STATE_HURT) goto no;
    if (self->state == AGENT_STATE_DEFEATED) goto no;
    if (self->desc08()->selectTarget(self) == 0) goto no;
    GetStateWalkerCurrentKey(self->walker, &stage);
    if (stage == MUGGSHOT_STAGE_FIGHT_2) goto yes;
    if (stage < MUGGSHOT_STAGE_RETREAT_2) {
        if (stage == MUGGSHOT_STAGE_FIGHT_1) goto yes;
        goto no;
    }
    if (stage == MUGGSHOT_STAGE_FIGHT_3) goto yes;
no:
    return 0;
yes:
    return 1;
}

// Slot 92 of Muggshot: beaten, he is recorded as beaten and the game saves. Hurt, he undoes the
// agent's hurt bookkeeping (contacts back on, the hit given back), so a hurt never uses up a hit;
// with the level's hitsLeft above 0 [inference], only AdvanceMuggshotBossPhase's last call ends in
// AGENT_STATE_DEFEATED.
void EnterMuggshotBossState(MuggshotBoss* self, s32 evt, Animation* arg)
{
    EnterAgentState(self, evt, arg);
    s32 state = self->state;
    if (state != AGENT_STATE_DEFEATED) {
        if (state == AGENT_STATE_HURT) {
            self->contactsDisabled = 0;
            self->hitsLeft++;
        }
    } else {
        MarkBossBeaten(MUGGSHOT_BOSS_LEVEL);
        StartMemoryCardSave(&g_memoryCard);
    }
}

// Slot 89 of Muggshot: before the fight (MUGGSHOT_STAGE_START), back home with his squad calm, he
// idles; otherwise the agent's choice.
s32 ChooseMuggshotBossState(MuggshotBoss* self)
{
    if (self->state == AGENT_STATE_RETURN) {
        s32 stage;
        GetStateWalkerCurrentKey(self->walker, &stage);
        if (stage == MUGGSHOT_STAGE_START) {
            if (GetGuardSquadState(self) == AGENT_SQUAD_STATE_CALM)
                return AGENT_STATE_IDLE;
        }
    }
    return ChooseAgentState(self);
}

// Ends the current fight (the script built-in AdvanceScriptMuggshotBossPhase calls it): one
// segment off the gauge, the fight's end state (hurt, or beaten after the last) with its clip, the
// retreat stage that follows kept until the hurt state ends (LeaveMuggshotBossState), and on to
// the next fight. The third call's stage (MUGGSHOT_STAGE_DEFEATED) is stored but never used: its
// end state is not a hurt. [inference: the level's script calls it once Sly has turned every
// mirror of the fight on him; the end clips burn him (MUGGSHOT_MARKER_BURN_ON).]
void AdvanceMuggshotBossPhase(MuggshotBoss* self)
{
    DecrementGaugeCount((GaugeBar*)&g_gaugeBarElement);
    s32 phase = self->phase;
    ChangeAgentState(self, g_muggshotBossPhaseEndStates[phase], self->phaseEndClips[phase]);
    self->pendingWalkerTarget = g_muggshotBossRetreatStages[self->phase];
    self->phase++;
}

// Slot 17 of Muggshot, his per-frame update: the agent's update.
void UpdateMuggshotBoss(MuggshotBoss* self, f32 dt)
{
    UpdateAgent(self, dt);
}

// Slot 46 of Muggshot: shows the shared gauge bar during his three fights while nothing else
// covers the screen; hides it otherwise.
void ShowMuggshotBossBar(MuggshotBoss* self)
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
    default:
        break;
    }
    if (visible)
        g_gaugeBarElement.vt->show(&g_gaugeBarElement);
    else
        g_gaugeBarElement.vt->hide(&g_gaugeBarElement);
}

// Slot 94 of Muggshot: sets his goal point each update. Returning, he heads for his return object
// when the level's script has set one, else stays where he is before the fight (start and waiting
// stages) and goes for Sly after. Other states use the agent's goal.
void UpdateMuggshotBossGoal(MuggshotBoss* self, s32 flag)
{
    switch (self->state) {
    case AGENT_STATE_RETURN:
        if (self->returnObject != 0) {
            Vec4 pos;
            GetObjectWorldPosition(self->returnObject, &pos);
            SetAgentGoalPoint(self, &pos);
        } else {
            s32 stage;
            GetStateWalkerCurrentKey(self->walker, &stage);
            switch (stage) {
            case MUGGSHOT_STAGE_START:
            case MUGGSHOT_STAGE_WAITING:
                SetAgentGoalPoint(self, &self->worldPos);
                break;
            default:
                SetAgentGoalPoint(self, &g_player->worldPos);
                break;
            }
        }
        break;
    default:
        UpdateAgentGoal(self, flag);
        break;
    }
}

// A footfall of Muggshot's: starts a camera shake (StartCameraShake) and plays
// MUGGSHOT_STEP_SOUND [inference: his heavy step shakes the view].
static inline void PlayMuggshotFootfall()
{
    StartCameraShake(g_camera);
    StartSoundEffect(MUGGSHOT_STEP_SOUND, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
}

// Slot 90 of Muggshot: his per-frame state update after the agent's. Chasing (his six-entry
// blend), he sets the blend's walk-to-run amount [inference, as SetPlayerBlendWeights' two clips]
// from the target's distance, mixed between the unassisted and the assisted pace curve by his
// level factor and scaled down while his heading still turns, and takes a step (a footfall) each
// time the blend entry of either foot (linkPartA, linkPartB) enters its cycle's first range.
// Attacking, he faces where the target will be a moment ahead, the lead growing with distance up to
// a limit set by his level factor.
void UpdateMuggshotBossState(MuggshotBoss* self)
{
    typedef Vu0::Vec Vec;
    UpdateAgentState(self);
    switch (self->state) {
    case AGENT_STATE_CHASE: {
        if (self->statePlayer == 0) {
            break;
        }
        if (g_player != 0 && g_player->stunActive != 0) {
            return;
        }
        // The walk-to-run amount: from the target's distance, mixed by the level factor and scaled
        // down while his heading still turns
        Agent* target = (Agent*)self->desc08()->selectTarget(self);
        f32 weight;
        if (target != 0) {
            f32 dist = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Sub(Vec::Of(self->worldPos), Vec::Of(target->worldPos)).q,
                                                        Vu0::Sub(Vec::Of(self->worldPos), Vec::Of(target->worldPos)).q)));
            f32 pace = g_unitRange.Limit(((QuadraticCurve*)g_muggshotBossPaceCurve)->Eval(dist));
            f32 assistedPace = g_unitRange.Limit(((QuadraticCurve*)g_muggshotBossAssistedPaceCurve)->Eval(dist));
            f32 level;
            GetMuggshotBossLevelFactor(self, &level);
            weight = level * assistedPace + (1.0f - level) * pace;
        } else {
            weight = 1.0f;
        }
        f32 facing = ArctangentOfRatio(self->worldRot.r[0].y, self->worldRot.r[0].x);
        f32 turn = __builtin_fabsf(WrapAngle(facing - self->heading));
        f32 turnScale = g_unitRange.Clamp(((QuadraticCurve*)g_muggshotBossTurnBlendCurve)->Eval(turn));
        SetPlayerBlendWeights(self->heading, weight * turnScale, self, self->blendItems, self->blendView);
        // A footfall each time either foot's blend entry enters its cycle's first range
        PoseSource* mover;
        CyclicRanges* ranges;
        mover = ((BlendSourceEntry*)FindEntryByObjectId(self->blendView, self->linkPartA))->mover;
        ranges = mover->ranges;
        s32 footAInRange = FindCyclicRangeIndex(self->statePlayer->time, self->blendView->length, ranges->rangeCount, ranges->ranges, 0) == 0;
        mover = ((BlendSourceEntry*)FindEntryByObjectId(self->blendView, self->linkPartB))->mover;
        ranges = mover->ranges;
        s32 footBInRange = FindCyclicRangeIndex(self->statePlayer->time, self->blendView->length, ranges->rangeCount, ranges->ranges, 0) == 0;
        if (footAInRange && self->footAInFirstRange == 0) {
            PlayMuggshotFootfall();
        }
        if (footBInRange && self->footBInFirstRange == 0) {
            PlayMuggshotFootfall();
        }
        self->footAInFirstRange = footAInRange;
        self->footBInFirstRange = footBInRange;
        break;
    }
    case AGENT_STATE_ATTACK: {
        if (IsAgentFacingBlocked(self)) {
            return;
        }
        // Aim at where the target will be: the lead grows with distance, capped by the level
        // factor
        Vec4 toAim;
        Vec4 leadCurve = { 0.0f, 0.00016666666f, 0.0f, 0.0f };
        f32 level;
        GetMuggshotBossLevelFactor(self, &level);
        f32 rest = 1.0f - level;
        f32 leadLimit = (1.0f - rest) * g_muggshotBossLeadTimeLimits[0] + rest * g_muggshotBossLeadTimeLimits[1];
        Agent* target = (Agent*)self->desc08()->selectTarget(self);
        if (target != 0) {
            f32 dist = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Sub(Vec::Of(target->worldPos), Vec::Of(self->worldPos)).q,
                                                        Vu0::Sub(Vec::Of(target->worldPos), Vec::Of(self->worldPos)).q)));
            f32 leadTime = g_unitRange.Clamp(((QuadraticCurve*)&leadCurve)->Eval(dist));
            ComputeObjectFrameAtTime(target, 0, leadTime <? leadLimit, &self->launchPoint, 0, 0, 0);
            Vu0::Q(toAim) = Vu0::Sub(Vec::Of(self->launchPoint), Vec::Of(self->worldPos)).q;
            SetAgentFacingAngles(self, ArctangentOfRatio(toAim.y, toAim.x), 0.0f);
        }
        break;
    }
    }
}

// Slot 91 of Muggshot: when his hurt state ends, the retreat stage AdvanceMuggshotBossPhase kept
// (if any) becomes the stage walker's target; the agent's leave runs first.
void LeaveMuggshotBossState(MuggshotBoss* self, s32 mode)
{
    LeaveAgentState(self, mode);
    if (self->state == AGENT_STATE_HURT) {
        s32 stage = self->pendingWalkerTarget;
        if (stage == MUGGSHOT_NO_WALKER_TARGET) return;
        SetStateWalkerTarget(self->walker, stage);
        self->pendingWalkerTarget = MUGGSHOT_NO_WALKER_TARGET;
    }
}

// Slot 13 of Muggshot: his notifications. His state player's animation markers fire his guns (the
// first or second pool's shot, aimed at the launch point: at his own height plus the shot height
// in the first two fights, raised by the shot raise in the third) and start and stop his burn
// ring. Everything else goes to the agent's handler.
void HandleMuggshotBossNotification(MuggshotBoss* self, s32 messageKind, MessageBody* message)
{
    if (messageKind == OBJECT_NOTIFY_ANIMATION_MARKER && message->sourceId == (s32)self->statePlayer) {
        switch (message->code) {
        case MUGGSHOT_MARKER_FIRE_FIRST:
        case MUGGSHOT_MARKER_FIRE_SECOND: {
            ObjectPool* pool;
            if (message->code == MUGGSHOT_MARKER_FIRE_FIRST) {
                pool = self->firstPool;
            } else {
                pool = self->secondPool;
            }
            s32 stage;
            GetStateWalkerCurrentKey(self->walker, &stage);
            switch (stage) {
            case MUGGSHOT_STAGE_FIGHT_1:
            case MUGGSHOT_STAGE_FIGHT_2:
                pool->target.point = self->launchPoint;
                pool->target.point.z = self->worldPos.z + g_muggshotBossShotHeight;
                break;
            case MUGGSHOT_STAGE_FIGHT_3:
                pool->target.point = self->launchPoint;
                pool->target.point.z = pool->target.point.z + g_muggshotBossShotRaise;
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
    HandleAgentNotification(self, messageKind, (AgentNotification*)message);
}

// Muggshot's level factor in his first two fights: the level's assist level times 1.3 less 0.3,
// clamped to 0..1.
static inline f32 EarlyFightLevelFactor()
{
    f32 factor = g_currentLevel->assistLevel * 1.3f - 0.3f;
    f32 maxFactor = 1.0f;
    if (factor < 0.0f) {
        factor = 0.0f;
    } else if (maxFactor < factor) {
        factor = maxFactor;
    }
    return factor;
}

// Muggshot's level factor, the share of his assisted settings (the assist level, which failures
// raise: 1 is the easiest): his chase pace and the cap on his aim's lead move toward their assisted
// values as it grows. The early fights' factor in the first two fights, the assist level squared
// in the third. Also a script property of the class (a getter).
void GetMuggshotBossLevelFactor(MuggshotBoss* self, f32* factorOut)
{
    s32 stage;
    GetStateWalkerCurrentKey(self->walker, &stage);
    switch (stage) {
    case MUGGSHOT_STAGE_FIGHT_1:
        *factorOut = EarlyFightLevelFactor();
        break;
    case MUGGSHOT_STAGE_FIGHT_2:
        *factorOut = EarlyFightLevelFactor();
        break;
    default:
        *factorOut = g_currentLevel->assistLevel * g_currentLevel->assistLevel;
        break;
    }
}
