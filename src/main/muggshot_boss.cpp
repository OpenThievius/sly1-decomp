// SPDX-License-Identifier: CC0-1.0
// The methods of class 0x0C (0xE50 bytes, an agent): its links and clips, the search for the
// object it acts on, its states and the notifications it answers.
#include "common.h"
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
#include "functions/warp_menu.h"
#include "functions/world.h"
#include "functions/muggshot_boss.h"
#include "functions/agent.h"
#include "functions/sound_system.h"
#include "quadratic_curve.h"
#include "agent_state.h"

// The camera as an agent's draw method reads it (include/camera.h): its position and the first row
// of its rotation, along which the depth of a deferred request is measured.
struct AgentDrawArgs {
    u8 pad00[0x40];
    Vec4 position;         // 0x40
    u8 pad50[0x80 - 0x50];
    Vec4 firstRotationRow; // 0x80
};

// A 0x70-byte hit TestColliderSegmentHit gives (collider_contact.cpp's MeshHit): its score at 0x40.
struct __attribute__((aligned(16))) HitCandidate { u8 pad0[0x40]; f32 score; u8 pad1[0x70 - 0x44]; };

// What GatherCollidersInBox hands its filter (IsMuggshotBossBlocker): the object hit at 0x50.
struct BlockerQuery { u8 pad[0x50]; Collider* sub; };

// HasMuggshotBossClearLine's locals: where the target will be and the walker's current key.
struct LineCheckFrame {
    u8 aheadPos[0x10];
    s32 stage;
};

extern f32 g_ringSevenPoints[14];

extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);

#define MUGGSHOT_NO_WALKER_TARGET -1            // pendingWalkerTarget when no stage waits for the hurt state to end
#define MUGGSHOT_PHASES 3                       // the fights before he is beaten
#define MUGGSHOT_RING_TEXTURE 0x15D             // the marker ring's texture (FindAnimRecord)
#define MUGGSHOT_RING_REQUEST_GROUP 0xD         // the deferred request group the ring is drawn in
#define NEAREST_HIT_SKIP_TOUCHING 1             // FindNearestHitObject: skip a first hit at the segment's start
#define MUGGSHOT_BLOCKER_KINDS 5                // the classes in g_muggshotBossBlockerKinds
#define CLASS_ID_SKIPPED_BLOCKER 3              // a class id that never blocks his line
#define CLASS_ID_FILTER_OBJECT 0x34             // IdFilterObject: blocks only when its filter lets him in
#define MUGGSHOT_SEE_THROUGH_ID_A 0x449         // two objects that never block his line
#define MUGGSHOT_SEE_THROUGH_ID_B 0x44A
#define TARGET_DESC_FLAG_HAS_HIT_PHASE 8        // the target's class has a hit phase to ask
#define MUGGSHOT_SHOT_SOUND 0x1CC               // [inference: a shot of his gun]
#define NOTIFY_ANIM_MARKER 0x13                 // an animation marker; the message's code says which
#define MUGGSHOT_MARKER_FIRE_FIRST 0x442        // fire from the first pool
#define MUGGSHOT_MARKER_FIRE_SECOND 0x443       // fire from the second pool
#define MUGGSHOT_MARKER_RING_ON 0x444
#define MUGGSHOT_MARKER_RING_OFF 0x445
#define MUGGSHOT_BOSS_LEVEL 2                   // the boss MarkBossBeaten records

ObjectLink g_muggshotBossLoadLinks[2] = { { 0, 0x82, 0xC24 }, { 0, 0x83, 0xC74 } };
ObjectLink g_muggshotBossStartLinks[3] = { { 1, 0x437, 0xE0C }, { 0, 0x440, 0xE18 }, { 0, 0x441, 0xE1C } };
s32 g_muggshotBossClipIds[4] = { 0x446, 0x447, 0x448, 0 };
// The objects the marker ring passes around, by id, each with its ring scale (copied into
// keyedObjects, the object found for each id filled in at start).
RingAnchor g_muggshotBossRingAnchors[6] = {
    { 0x35, 50.0f, 0 }, { 0x36, 50.0f, 0 }, { 0x38, 80.0f, 0 },
    { 0x3B, 80.0f, 0 }, { 0x60, 70.0f, 0 }, { 0x50, 220.0f, 0 }
};

// Set-up of Muggshot (class 0x0C, an agent): no stage waiting for his hurt state to end.
void InitMuggshotBoss(MuggshotBoss* self)
{
    InitAgent(self);
    self->pendingWalkerTarget = MUGGSHOT_NO_WALKER_TARGET;
}

// Loads Muggshot as an agent and resolves his two load links.
void LoadMuggshotBoss(MuggshotBoss* self, void* reader)
{
    LoadAgent(self, reader);
    ResolveObjectLinks(self, 2, g_muggshotBossLoadLinks);
}

// Start of Muggshot: becomes the world's active follower, resolves his links, creates his
// six-entry aim blend (his chase clip) and his stage walker (at MUGGSHOT_STAGE_START), looks up
// the clip that ends each of his three fights, and copies the marker ring's anchors, finding
// each one's object by its id.
void StartMuggshotBoss(MuggshotBoss* self)
{
    s32 phase;
    s32 i;

    StartAgent(self);
    SetWorldActiveFollower(self->world, self);
    ResolveObjectLinks(self, 3, g_muggshotBossStartLinks);
    CreateSixEntryBlend(self, self->blendItems, &self->blendView);
    self->stateClips[AGENT_STATE_CHASE].obj = (void*)self->blendView;
    self->walker = CreateStateWalker((StateGraph*)self->walkerGraph, 0, MUGGSHOT_STAGE_START, 0);
    for (phase = 0; phase < MUGGSHOT_PHASES; phase++)
        self->phaseClips[phase] = ResolveAgentClip(self, g_muggshotBossClipIds[phase]);
    self->keyedCount = 6;
    self->keyedObjects = (RingAnchor*)CopyToFrontMemory(sizeof(g_muggshotBossRingAnchors), g_muggshotBossRingAnchors);
    for (i = 0; i < self->keyedCount; i++) {
        RingAnchor* anchor = ((RingAnchor*)self->keyedObjects) + i;
        anchor->obj = (PlacedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_GROUP, anchor->f0, self);
    }
}

// DrawPlayerBurnRing's counterpart (player_request.cpp): the same block, built once as a
// function-local static with a brace initialiser (include/ring_params.h). DrawMuggshotBoss queues
// it as a deferred request's callback, with the agent as the request's argument.
void DrawMuggshotBossMarkerRing(DeferredRequest* request)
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
    AnimRecord* texture = FindAnimRecord(MUGGSHOT_RING_TEXTURE);
    params.textures[1] = texture;
    params.textures[0] = texture;
    DrawAngleSortedRing(&agent->worldPos, 7, (Point2*)g_ringSevenPoints, agent->keyedCount, (RingAnchor*)agent->keyedObjects, &params, request);
}

// The static's guard (D_002649A8) is written out with the function above, so the data below
// follows it.
s32 g_muggshotBossBlockerKinds[5] = { 4, 5, 60, 41, 76 };
f32 g_bossNearestHitRange = 1.5e+02f;
f32 g_muggshotBossAimLookaheadTime = 0.25f;
f32 g_muggshotBossLeadTimeLimits[2] = { 0.0f, 0.25f };
s32 g_muggshotBossPhaseEndStates[4] = { AGENT_STATE_HURT, AGENT_STATE_HURT, AGENT_STATE_DEFEATED, 0 };
s32 g_muggshotBossRetreatStages[6] = { MUGGSHOT_STAGE_RETREAT_1, MUGGSHOT_STAGE_RETREAT_2, MUGGSHOT_STAGE_DEFEATED, 0, 0, 0 };
f32 g_bossNearCurve[4] = { 0.0f, 0.00125f, 0.0f, 0.0f };
f32 g_bossFarCurve[4] = { 0.0f, 0.0004f, 0.0f, 0.0f };
f32 g_muggshotBossTurnBlendCurve[5] = { 1.3f, -0.2546479f, 0.0f, 0.0f, 0.1f };
f32 g_muggshotBossShotHeight = 20.0f;
f32 g_muggshotBossShotRaise = 20.0f;

// Draws Muggshot as an agent and, while his marker ring shows, queues it as a deferred request
// sorted by his depth along the camera's view direction (its first rotation row).
void DrawMuggshotBoss(MuggshotBoss* self, AgentDrawArgs* camera, void* transform)
{
    DrawAgent(self, camera, transform);
    if (self->drawsRing) {
        DeferredRequest request;
        FillMemory(&request, 0, sizeof(request));
        request.group = MUGGSHOT_RING_REQUEST_GROUP;
        request.depth = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(camera->position)), Vu0::Q(camera->firstRotationRow)));
        request.arg = self;
        request.callback = (void*)DrawMuggshotBossMarkerRing;
        QueueDeferredRequest(&request);
    }
}

// Tests the segment start..end against each of the count colliders and gives back the one hit
// first along it (the lowest score; 0 if none), copying that hit to hitOut if given. With
// NEAREST_HIT_SKIP_TOUCHING in flags, a first hit at the very start is passed over for the next.
s32 FindNearestHitObject(s32 flags, void* start, void* end, s32 count, s32* colliders, void* hitOut, f32 range)
{
    HitCandidate hits[2];
    s32* table = colliders;
    s32 best = 0;
    f32 bestScore = 3.4028234663852886e+38f;
    s32 i;

    for (i = 0; i < count; i++) {
        s32 collider = table[i];
        s32 hitCount = TestColliderSegmentHit((Collider*)collider, start, end, range, 2, (ColliderSpan*)hits);
        s32 first = 0;
        if (hitCount > 0) {
            if (hits[0].score == 0.0f && (flags & NEAREST_HIT_SKIP_TOUCHING)) {
                first = 1;
            }
        }
        if (first < hitCount) {
            HitCandidate* hit = &hits[first];
            if (hit->score < bestScore) {
                bestScore = hit->score;
                best = collider;
                if (hitOut != 0) {
                    *(HitCandidate*)hitOut = *hit;
                }
            }
        }
    }
    return best;
}

// GatherCollidersInBox's filter for Muggshot's line of fire: an object blocks it unless it is of
// one of the excluded classes (g_muggshotBossBlockerKinds) or class id 3, an IdFilterObject whose
// filter (TestIdFilterMatch) keeps him out, or one of the two see-through objects.
s32 IsMuggshotBossBlocker(void* self, BlockerQuery* rec)
{
    s32* kind = g_muggshotBossBlockerKinds;
    u32 i;
    for (i = 0; i < MUGGSHOT_BLOCKER_KINDS; kind++, i++) {
        if (IsObjectOfKind(rec->sub, *kind) != 0) {
            break;
        }
    }
    if (i < MUGGSHOT_BLOCKER_KINDS) {
        return 0;
    }
    if (rec->sub->desc->id == CLASS_ID_SKIPPED_BLOCKER) {
        return 0;
    }
    if (IsObjectOfKind(rec->sub, CLASS_ID_FILTER_OBJECT) != 0) {
        if (rec->sub->desc03()->testMayContact(rec->sub, (Collider*)self) == 0) {
            return 0;
        }
    }
    if (MatchesObjectId(rec->sub, MUGGSHOT_SEE_THROUGH_ID_A) != 0 || MatchesObjectId(rec->sub, MUGGSHOT_SEE_THROUGH_ID_B) != 0) {
        return 0;
    }
    return 1;
}

// Whether something IsMuggshotBossBlocker accepts lies between start and end: gathers the
// colliders in their box (in back memory, freed after) and looks for a hit along the line.
s32 IsMuggshotBossLineBlocked(MuggshotBoss* self, void* start, void* end)
{
    u8 hit[0x70];
    s32 count;
    s32* colliders;
    PushBackMemoryMark();
    GatherCollidersInBox(self->world, 0, (Vec4*)start, (Vec4*)end, (s32 (*)(void*, Collider*))IsMuggshotBossBlocker, self, &count, (Collider***)&colliders);
    s32 blocker = FindNearestHitObject(0, start, end, count, colliders, hit, g_bossNearestHitRange);
    PopBackMemoryMark();
    return blocker != 0;
}

// Whether Muggshot may fire at his target: not before his next attack time, nor at a target that
// is being hit. In the first two fights he needs a clear line to it, now or to where it will be a
// moment ahead; in the third he fires without one. Any other stage gives 0. The shared exits
// stay gotos: early returns, a switch over the fights or one condition each give other code.
s32 HasMuggshotBossClearLine(MuggshotBoss* self)
{
    LineCheckFrame loc;
    SwitchedCollider* target;
    s32 stage;

    if (g_gameTime < self->nextAttackTime) {
        return 0;
    }
    target = (SwitchedCollider*)self->desc08()->selectTarget(self);
    if (target == 0) {
        return 0;
    }
    if (target->desc->flags & TARGET_DESC_FLAG_HAS_HIT_PHASE) {
        if (target->desc05()->getHitPhase(target)) {
            return 0;
        }
    }
    // Only the first two fights check the line; the third fires without one
    GetStateWalkerCurrentKey((StateWalker*)self->walker, &loc.stage);
    stage = loc.stage;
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
    ComputeObjectFrameAtTime((PlacedObject*)target, 0, g_muggshotBossAimLookaheadTime, (Vec4*)loc.aheadPos, 0, 0, 0);
    if (IsMuggshotBossLineBlocked(self, &self->worldPos, loc.aheadPos) == 0) {
        goto clear;
    }
    return 0;
}

// Whether Muggshot goes for Sly: never while pad select is held, while busy, hurt or beaten, or
// without a target; and only during his three fights. Kept with shared exits: early returns,
// a switch over the fights, one condition or a result variable each give longer code.
s32 CanMuggshotBossSeeTarget(MuggshotBoss* self)
{
    s32 stage;
    if (IsPadSelectFlagHeld(self->world) != 0) goto no;
    if (self->busy != 0) goto no;
    if (self->state == AGENT_STATE_HURT) goto no;
    if (self->state == AGENT_STATE_DEFEATED) goto no;
    if (self->desc08()->selectTarget(self) == 0) goto no;
    GetStateWalkerCurrentKey((StateWalker*)self->walker, &stage);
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

// State change of Muggshot: beaten, he is recorded as beaten and the game saves; hurt, he takes
// contacts again and counts one more hit left.
void EnterMuggshotBossState(MuggshotBoss* self, s32 evt, Animation* arg)
{
    EnterAgentState(self, evt, arg);
    s32 state = self->state;
    if (state != AGENT_STATE_DEFEATED) {
        if (state == AGENT_STATE_HURT) {
            s32 hits = self->hitsLeft;
            self->contactsDisabled = 0;
            self->hitsLeft = hits + 1;
        }
    } else {
        MarkBossBeaten(MUGGSHOT_BOSS_LEVEL);
        StartMemoryCardSave(&g_memoryCard);
    }
}

// Chooses Muggshot's next state: before the fight (MUGGSHOT_STAGE_START), back home with his
// squad calm, he idles; otherwise the agent's choice.
s32 ChooseMuggshotBossState(MuggshotBoss* self)
{
    if (self->state == AGENT_STATE_RETURN) {
        s32 stage;
        GetStateWalkerCurrentKey((StateWalker*)self->walker, &stage);
        if (stage == MUGGSHOT_STAGE_START) {
            if (GetGuardSquadState(self) == AGENT_SQUAD_STATE_CALM)
                return AGENT_STATE_IDLE;
        }
    }
    return ChooseAgentState(self);
}

// Ends the current fight: one segment off the gauge, the fight's end state (hurt, or beaten after
// the last) with its clip, the retreat stage that follows kept until the hurt state ends
// (LeaveMuggshotBossState), and on to the next fight.
void AdvanceMuggshotBossPhase(MuggshotBoss* self)
{
    DecrementGaugeCount((GaugeBar*)&g_gaugeBarElement);
    s32 phase = self->phase;
    ChangeAgentState(self, g_muggshotBossPhaseEndStates[phase], self->phaseClips[phase]);
    s32 next = self->phase;
    self->pendingWalkerTarget = g_muggshotBossRetreatStages[next];
    self->phase = next + 1;
}

// Per-frame update of Muggshot (his class's update slot): the agent's update.
void UpdateMuggshotBoss(MuggshotBoss* self, f32 dt)
{
    UpdateAgent(self, dt);
}

// Shows the shared gauge bar during his three fights while nothing else covers the screen;
// hides it otherwise.
void ShowMuggshotBossBar(MuggshotBoss* self)
{
    s32 stage;
    GetStateWalkerCurrentKey((StateWalker*)self->walker, &stage);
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

// Sets Muggshot's goal point each update. Returning, he heads for the object he holds when he
// has one, else stays home before the fight (start and waiting stages) and goes for Sly after.
// Other states use the agent's goal.
void UpdateMuggshotBossGoal(MuggshotBoss* self, s32 flag)
{
    switch (self->state) {
    case AGENT_STATE_RETURN:
        if (self->heldObject != 0) {
            Vec4 pos;
            GetObjectWorldPosition((BaseObject*)self->heldObject, &pos);
            SetAgentGoalPoint(self, &pos);
        } else {
            s32 stage;
            GetStateWalkerCurrentKey((StateWalker*)self->walker, &stage);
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
// Plays his gun's shot sound, stamping the camera's time first [inference: a shot].
static inline void PlayMuggshotShotSound()
{
    RecordCameraTimestamp(g_camera);
    StartSoundEffect(MUGGSHOT_SHOT_SOUND, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
}

// Per-frame state update of Muggshot after the agent's. Chasing (his six-entry aim blend), he
// weights his aim blend by the target's distance and his turn still to make, and plays a shot
// each time one of his two guns' clips leaves its cyclic range. Attacking, he faces where the
// target will be a moment ahead, the lead growing with distance up to a limit set by his level factor.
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
        // Blend toward the target: a weight from its distance, mixed by the level factor and
        // scaled down while his heading still turns
        Agent* target = (Agent*)self->desc08()->selectTarget(self);
        f32 weight;
        if (target != 0) {
            f32 dist = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Sub(Vec::Of(self->worldPos), Vec::Of(target->worldPos)).q,
                                                        Vu0::Sub(Vec::Of(self->worldPos), Vec::Of(target->worldPos)).q)));
            f32 near = g_unitRange.Limit(((QuadraticCurve*)g_bossNearCurve)->Eval(dist));
            f32 far = g_unitRange.Limit(((QuadraticCurve*)g_bossFarCurve)->Eval(dist));
            f32 level;
            GetMuggshotBossLevelFactor(self, &level);
            weight = level * far + (1.0f - level) * near;
        } else {
            weight = 1.0f;
        }
        f32 facing = ArctangentOfRatio(self->worldRot.r[0].y, self->worldRot.r[0].x);
        f32 turn = __builtin_fabsf(WrapAngle(facing - self->heading));
        f32 turnScale = g_unitRange.Clamp(((QuadraticCurve*)g_muggshotBossTurnBlendCurve)->Eval(turn));
        SetPlayerBlendWeights(self->heading, weight * turnScale, self, self->blendItems, self->blendView);
        // A shot each time either gun's clip leaves its cycle.
        // One mover and one ranges variable for both objects: set twice, they are left to
        // global-alloc, which gives retail's v0 and a0 (docs/TOOLCHAIN.md, local-alloc).
        PoseSource* mover;
        CyclicRanges* ranges;
        mover = ((BlendSourceEntry*)FindEntryByObjectId(self->blendView, (BaseObject*)self->linkPartA))->mover;
        ranges = mover->ranges;
        s32 offFirst = FindCyclicRangeIndex(self->statePlayer->time, self->blendView->length, ranges->count, (BlendTimeScale*)ranges->pairs, 0) == 0;
        mover = ((BlendSourceEntry*)FindEntryByObjectId(self->blendView, (BaseObject*)self->linkPartB))->mover;
        ranges = mover->ranges;
        s32 offSecond = FindCyclicRangeIndex(self->statePlayer->time, self->blendView->length, ranges->count, (BlendTimeScale*)ranges->pairs, 0) == 0;
        if (offFirst && self->firstInRange == 0) {
            PlayMuggshotShotSound();
        }
        if (offSecond && self->secondInRange == 0) {
            PlayMuggshotShotSound();
        }
        self->firstInRange = offFirst;
        self->secondInRange = offSecond;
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
            // `<?` is GCC's minimum operator; the ternary form gives longer code
            ComputeObjectFrameAtTime(target, 0, leadTime <? leadLimit, &self->launchPoint, 0, 0, 0);
            Vu0::Q(toAim) = Vu0::Sub(Vec::Of(self->launchPoint), Vec::Of(self->worldPos)).q;
            SetAgentFacingAngles(self, ArctangentOfRatio(toAim.y, toAim.x), 0.0f);
        }
        break;
    }
    }
}

// When his hurt state ends, the retreat stage AdvanceMuggshotBossPhase kept (if any) becomes the
// stage walker's target; the agent's leave runs first.
void LeaveMuggshotBossState(MuggshotBoss* self, s32 mode)
{
    LeaveAgentState(self, mode);
    if (self->state == AGENT_STATE_HURT) {
        s32 stage = self->pendingWalkerTarget;
        if (stage == MUGGSHOT_NO_WALKER_TARGET) return;
        SetStateWalkerTarget((StateWalker*)self->walker, stage);
        self->pendingWalkerTarget = MUGGSHOT_NO_WALKER_TARGET;
    }
}

// Muggshot's notifications. His state player's animation markers fire his guns (the first or
// second pool's shot, aimed at the launch point: at his own height plus the shot height in the
// first two fights, raised by the shot raise in the third) and turn his marker ring on and off.
// Everything else goes to the agent's handler.
void HandleMuggshotBossNotification(MuggshotBoss* self, s32 messageKind, MessageBody* message)
{
    if (messageKind == NOTIFY_ANIM_MARKER && message->sourceId == (s32)self->statePlayer) {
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
            GetStateWalkerCurrentKey((StateWalker*)self->walker, &stage);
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
        case MUGGSHOT_MARKER_RING_ON:
            self->drawsRing = 1;
            break;
        case MUGGSHOT_MARKER_RING_OFF:
            self->drawsRing = 0;
            break;
        }
    }
    HandleAgentNotification(self, messageKind, (AgentNotification*)message);
}

// Muggshot's level factor in his first two fights: the level's assist level times 1.3 less 0.3,
// clamped to 0..1. The 1.0f bound is a local (`one`), which gives retail's scheduling of the constant.
static inline f32 EarlyFightLevelFactor()
{
    f32 factor = g_currentLevel->assistLevel * 1.3f - 0.3f;
    f32 one = 1.0f;
    if (factor < 0.0f) {
        factor = 0.0f;
    } else if (one < factor) {
        factor = one;
    }
    return factor;
}

// Muggshot's level factor, which shifts his aim and lead between their two settings: the early
// fights' factor in the first two fights, the assist level squared in the third. The two fights
// keep a case each: one case for both gives other code.
void GetMuggshotBossLevelFactor(MuggshotBoss* self, f32* factorOut)
{
    s32 stage;
    GetStateWalkerCurrentKey((StateWalker*)self->walker, &stage);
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
