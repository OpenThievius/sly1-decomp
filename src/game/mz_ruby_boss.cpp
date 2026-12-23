// SPDX-License-Identifier: CC0-1.0
// Mz. Ruby, the boss of Vicious Voodoo (MzRubyBoss, an agent), and the parts of her fight: the dodge
// collider that stands in for Sly while he answers her notes (MzRubyDodgeCollider) and the timelines
// that lay the notes out on her beat (MzRubyTimeline).
#include "common.h"
#include "sound_effect_id.h"
#include "class_id.h"
#include "agent_state.h"
#include "boss_stage.h"
#include "hit_kind.h"
#include "player_state.h"
#include "button_code.h"
#include "camera.h"
#include "world.h"
#include "controllable.h"
#include "object_link.h"
#include "game_clock.h"
#include "pad_record.h"
#include "mz_ruby_timeline.h"
#include "transform_object.h"
#include "object_pool.h"
#include "explosive.h"
#include "pose_source.h"
#include "animation.h"
#include "mul_rotation.h"
#include "ring_params.h"
#include "deferred_request.h"
#include "object_finder.h"
#include "music_param.h"
#include "object_message.h"
#include "draw_requests.h"
#include "functions/material.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/player_command_queue.h"
#include "functions/draw_requests.h"
#include "functions/heap.h"
#include "functions/memory_card.h"
#include "functions/object_pool.h"
#include "functions/pad_input.h"
#include "functions/explosive_hat.h"
#include "functions/player.h"
#include "functions/pose_source.h"
#include "functions/screen_element.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/character.h"
#include "functions/agent.h"
#include "functions/game_progress.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/controllable.h"
#include "functions/world.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/mz_ruby_boss.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/effect_spawner.h"
#include "functions/game_clock.h"
#include "functions/memory_set.h"
#include "functions/player_hurt.h"
#include "functions/screen_element_set.h"
#include "math_constants.h"
#include "libm.h"
#include "scaled_quadword.h"
#include "level_data_ids.h"
#include "game_progress.h"
#include "scalar_math.h"
#include "state_walker.h"
#include "screen_element.h"

// The entry AppendMzRubyTimelineEntry returns once a timeline is full, so that its callers have one to fill in.
MzRubyTimelineEntry g_mzRubyDroppedTimelineEntry;

// The width in beats of the window in which a press answers a note: with no assist, then with full; and
// the share of the way between them by the level's assist, a quadratic.
f32 g_mzRubyTimingWindowRange[] = { 0.5f, 0.8f };
PaddedQuadratic g_mzRubyTimingWindowCurve = { { 0.0f, 1.0f, 0.0f } };
ObjectLink g_mzRubyDodgeColliderLoadLinks[] = { { 0, MZ_RUBY_DODGE_GRAPH_ID, offsetof(MzRubyDodgeCollider, walkerGraph) } };
ObjectLink g_mzRubyDodgeColliderStartLinks[] = {
    { OBJECT_LINK_NO_START, MZ_RUBY_NOTE_TARGET_SQUARE_ID, offsetof(MzRubyDodgeCollider, noteTargets[MZ_RUBY_NOTE_SQUARE]) },
    { OBJECT_LINK_NO_START, MZ_RUBY_NOTE_TARGET_TRIANGLE_ID, offsetof(MzRubyDodgeCollider, noteTargets[MZ_RUBY_NOTE_TRIANGLE]) },
    { OBJECT_LINK_NO_START, MZ_RUBY_NOTE_TARGET_CIRCLE_ID, offsetof(MzRubyDodgeCollider, noteTargets[MZ_RUBY_NOTE_CIRCLE]) },
    { OBJECT_LINK_NO_START, MZ_RUBY_NOTE_TARGET_CROSS_ID, offsetof(MzRubyDodgeCollider, noteTargets[MZ_RUBY_NOTE_CROSS]) },
};
f32 g_mzRubyKnockbackSpeed = 700.0f;
f32 g_mzRubyKnockbackLift = 650.0f;

#define MZ_RUBY_SOUND_DODGE_RIGHT 0x23E
#define MZ_RUBY_SOUND_DODGE_LEFT 0x23F
#define MZ_RUBY_SOUND_DODGE_DUCK 0x240
#define MZ_RUBY_SOUND_DODGE_JUMP 0x241
#define MZ_RUBY_SOUND_NOTE_HIT 0x51     // a note hits Sly
#define MZ_RUBY_SOUND_PHRASE_CUE 0      // her call or Sly's answer begins

// The dodge that answers each note, by MzRubyNote, and its sound.
s32 g_mzRubyDodgeStates[MZ_RUBY_NOTE_COUNT] = {
    MZ_RUBY_DODGE_STATE_RIGHT, MZ_RUBY_DODGE_STATE_DUCK, MZ_RUBY_DODGE_STATE_LEFT, MZ_RUBY_DODGE_STATE_JUMP
};
s32 g_mzRubyDodgeSounds[MZ_RUBY_NOTE_COUNT] = {
    MZ_RUBY_SOUND_DODGE_RIGHT, MZ_RUBY_SOUND_DODGE_DUCK, MZ_RUBY_SOUND_DODGE_LEFT, MZ_RUBY_SOUND_DODGE_JUMP
};
s32 g_mzRubyBossNoteClipIds[MZ_RUBY_NOTE_COUNT] = {
    MZ_RUBY_CAST_SQUARE_CLIP, MZ_RUBY_CAST_TRIANGLE_CLIP, MZ_RUBY_CAST_CIRCLE_CLIP, MZ_RUBY_CAST_CROSS_CLIP
};
ObjectLink g_mzRubyBossStartLinks[] = {
    { OBJECT_LINK_SEARCH_WORLD, MZ_RUBY_STAGE_GRAPH_ID, offsetof(MzRubyBoss, walkerGraph) },
    { 0, MZ_RUBY_NOTE_POOL_SQUARE_ID, offsetof(MzRubyBoss, notePools[MZ_RUBY_NOTE_SQUARE]) },
    { 0, MZ_RUBY_NOTE_POOL_TRIANGLE_ID, offsetof(MzRubyBoss, notePools[MZ_RUBY_NOTE_TRIANGLE]) },
    { 0, MZ_RUBY_NOTE_POOL_CIRCLE_ID, offsetof(MzRubyBoss, notePools[MZ_RUBY_NOTE_CIRCLE]) },
    { 0, MZ_RUBY_NOTE_POOL_CROSS_ID, offsetof(MzRubyBoss, notePools[MZ_RUBY_NOTE_CROSS]) },
};
// The parts of her the burn ring goes around, each with its reach.
RingAnchor g_mzRubyBossRingAnchors[] = {
    { LEFT_HAND_ID, 50.0f, NULL },
    { RIGHT_HAND_ID, 50.0f, NULL },
    { LEFT_ANKLE_ID, 80.0f, NULL },
    { RIGHT_ANKLE_ID, 80.0f, NULL },
    { BODY_ID, 70.0f, NULL },
    { HEAD_ID, 220.0f, NULL },
    { TAIL_PART_2_ID, 80.0f, NULL },
    { TAIL_PART_3_ID, 80.0f, NULL },
    { TAIL_PART_4_ID, 80.0f, NULL },
};

#define MZ_RUBY_BEATS_PER_BAR 4
#define MZ_RUBY_DEFAULT_TEMPO 60
#define MZ_RUBY_DEFAULT_RESPONSE_DELAY_BEATS 8
#define MZ_RUBY_SYNCED_PLAYER_CAPACITY 128

void InitMzRubyDodgeCollider(MzRubyDodgeCollider* self)
{
    InitControllable(self);
    f32 blend = g_unitRange.Limit(g_mzRubyTimingWindowCurve.Eval(g_currentLevel->assistLevel));
    self->timingWindowBeats = (1.0f - blend) * g_mzRubyTimingWindowRange[0] + blend * g_mzRubyTimingWindowRange[1];
}

void LoadMzRubyDodgeCollider(MzRubyDodgeCollider* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, ARRAY_COUNT(g_mzRubyDodgeColliderLoadLinks), g_mzRubyDodgeColliderLoadLinks);
}

// Gives the dodge collider Sly's lucky charms, to show and to lose in his place. Queued by
// StartMzRubyDodgeCollider, to run once Sly is in the world.
void CopyPlayerDataToMzRubyDodgeCollider(MzRubyDodgeCollider* self)
{
    self->collector = g_player->collector;
    self->charmLossObject = g_player->charmLossObject;
}

void StartMzRubyDodgeCollider(MzRubyDodgeCollider* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_mzRubyDodgeColliderStartLinks), g_mzRubyDodgeColliderStartLinks);
    self->walker = CreateStateWalker(self->walkerGraph, self, MZ_RUBY_DODGE_STATE_IDLE, ANIMATION_PLAYER_FOLLOW_CURVES);
    AppendQueuedCall(self->world, (QueuedCallFn)CopyPlayerDataToMzRubyDodgeCollider, self, 0, 0);
}

// Begins or ends Sly's dodging of Mz. Ruby's notes.
void HandleMzRubyDodgeColliderActivation(MzRubyDodgeCollider* self, s32 active)
{
    HandleControllableActivation(self, active);
    MzRubyBoss* boss = (MzRubyBoss*)FindFirstObjectOfClass(self->world, OBJECT_SEARCH_WORLD, CLASS_MZ_RUBY_BOSS, NULL);
    if (active) {
        SetStateWalkerTarget(self->walker, MZ_RUBY_DODGE_STATE_JUDGING);
        boss->dodgeCollider = self;
        self->boss = boss;
    } else {
        SetStateWalkerTarget(self->walker, MZ_RUBY_DODGE_STATE_IDLE);
        g_player->pulseFadeDuration = 2.0f;
    }
}

// The hit callback of a missed note: throws Sly up and backward.
void KnockBackFromMissedNote(PlacedObject* dodgeCollider, Player* player)
{
    Vec4 push;
    Vu0::Q(push) = Vu0::MulXSum(Vu0::Q(dodgeCollider->worldRot.r[0]), Vu0::Scalar(-g_mzRubyKnockbackSpeed),
                                Vu0::Q(dodgeCollider->worldRot.r[2]), Vu0::LoadScalar(g_mzRubyKnockbackLift));
    player->descriptor()->setVelocity(player, &push);
    player->heading = WrapAngle(ArctangentOfRatio(push.y, push.x) + PI);
    TurnCharacterTowardHeading(player);
    SetPlayerState(player, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK);
}

// Goes on to the next expected press; past the last the list is emptied.
static inline void AdvanceMzRubyExpectedPress(MzRubyDodgeCollider* self)
{
    self->nextEntry++;
    if (self->nextEntry == self->entryCount) {
        self->nextEntry = 0;
        self->entryCount = 0;
    }
}

// Holds Sly on his mount and judges his presses. Each note has its button; pressed within half the
// timing window of the note's beat, it plays the dodge. A note not answered in time hits Sly, who
// is knocked back into the fight or loses a lucky charm.
void JudgeMzRubyDodgeInput(MzRubyDodgeCollider* self, PadRecord* pad, f32 dt)
{
    if (self->frameAnchor && g_player) {
        Vec4 pos;
        Mat3 rot;
        GetObjectWorldPosition(self->frameAnchor, &pos);
        GetObjectWorldRotation(self->frameAnchor, &rot);
        g_player->descriptor()->setPosition(g_player, &pos);
        g_player->descriptor()->setRotation(g_player, &rot);
        self->descriptor()->setPosition(self, &pos);
        self->descriptor()->setRotation(self, &rot);
    }
    if (self->judging != 0) {
        u32 pressed = pad->pressed;
        if (pressed & (PAD_BUTTON_TRIANGLE | PAD_BUTTON_CIRCLE | PAD_BUTTON_CROSS | PAD_BUTTON_SQUARE)) {
            s32 note;
            f32 beatNow;
            if (pressed & PAD_BUTTON_SQUARE) {
                note = MZ_RUBY_NOTE_SQUARE;
            } else if (pressed & PAD_BUTTON_TRIANGLE) {
                note = MZ_RUBY_NOTE_TRIANGLE;
            } else if (pressed & PAD_BUTTON_CIRCLE) {
                note = MZ_RUBY_NOTE_CIRCLE;
            } else if (pressed & PAD_BUTTON_CROSS) {
                note = MZ_RUBY_NOTE_CROSS;
            }
            s32 onTime = 0;
            if (self->nextEntry < self->entryCount) {
                MzRubyExpectedPress* expected = &self->entries[self->nextEntry];
                if (expected->note == note) {
                    MzRubyBoss* boss = self->boss;
                    beatNow = (f32)boss->bar * MZ_RUBY_BEATS_PER_BAR + boss->barPosition;
                    if (fabsf(expected->beat - beatNow) < self->timingWindowBeats * 0.5f) {
                        onTime = 1;
                    }
                }
            }
            if (onTime) {
                self->pressedNote = note;
                self->pressBeat = beatNow;
            } else {
                StartSoundEffect(SOUND_EFFECT_MENU_REFUSE, NULL, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
            }
        }
    }
    if (self->nextEntry < self->entryCount) {
        MzRubyExpectedPress* expected = &self->entries[self->nextEntry];
        MzRubyBoss* boss = self->boss;
        f32 beatNow = (f32)boss->bar * MZ_RUBY_BEATS_PER_BAR + boss->barPosition;
        f32 window = self->timingWindowBeats;
        if (self->pressedNote == expected->note && fabsf(expected->beat - self->pressBeat) < window * 0.5f) {
            SetStateWalkerTarget(self->walker, g_mzRubyDodgeStates[self->pressedNote]);
            StartSoundEffect(g_mzRubyDodgeSounds[self->pressedNote], NULL, NULL, NULL, 0.0f, 0.0f, 2.0f, 0.0f,
                             0.0f, NULL, NULL);
        } else {
            if (!(beatNow - expected->beat > window * 0.5f)) {
                return;
            }
            StartSoundEffect(MZ_RUBY_SOUND_NOTE_HIT, NULL, NULL, NULL, 30000.0f, 20000.0f, 1.5f, 0.3f, 0.0f, NULL, NULL);
            if (!HasLuckyCharm() && self->descriptor()->isImmuneToHit(self, HIT_KIND_KNOCKBACK) == 0) {
                // Sly is thrown off, and Mz. Ruby ends the song to taunt him.
                HitRequest hit;
                ActivateControllable(g_player);
                InitHitRequest(&hit, HIT_KIND_KNOCKBACK, self);
                hit.onPlayerHit = (void (*)(void*, Player*))KnockBackFromMissedNote;
                g_player->descriptor()->applyHit(g_player, &hit);
                MzRubyBoss* ruby = (MzRubyBoss*)FindFirstObjectOfClass(self->world, OBJECT_SEARCH_WORLD,
                                                                       CLASS_MZ_RUBY_BOSS, NULL);
                EndMzRubyBossTimeline(ruby);
                ruby->tauntTime = g_gameClock.time;
                SetMusicParam(MUSIC_PARAM_SONG_STOPPED, 1);
                AdvanceMzRubyExpectedPress(self);
                return;
            }
            // A charm saves him, for the rest of this answer.
            if (self->descriptor()->isImmuneToHit(self, HIT_KIND_KNOCKBACK) == 0) {
                self->descriptor()->finishHit(self);
                Player* player = g_player;
                self->charmSpent = 1;
                player->pulseActive = 1;
                player->pulseStartTime = player->pulseFadeStart = g_gameClock.time;
                MzRubyTimeline* timeline = self->boss->timeline;
                player->pulseFadeDuration = 2.0f;
                if (timeline) {
                    s32 i = timeline->nextEntry;
                    while (i < timeline->entryCount) {
                        MzRubyTimelineEntry* entry = &timeline->entries[i];
                        if (entry->kind == MZ_RUBY_TIMELINE_RESPONSE_END) {
                            break;
                        }
                        i++;
                    }
                    if (i < timeline->entryCount) {
                        MzRubyTimelineEntry* end = &timeline->entries[i];
                        MzRubyBoss* owner = self->boss;
                        g_player->pulseFadeDuration =
                            ((f32)end->bar * MZ_RUBY_BEATS_PER_BAR + end->beat
                             - ((f32)owner->bar * MZ_RUBY_BEATS_PER_BAR + owner->barPosition))
                            * owner->beatLength;
                    }
                }
            }
        }
        // A Cross note is a jump: Sly leaves his mount and follows the way laid out for him.
        if (expected->note == MZ_RUBY_NOTE_CROSS) {
            ActivateControllable(g_player);
            BindPlayerCommandQueue(self->commandQueue, g_player);
            self->commandQueue = NULL;
        }
        AdvanceMzRubyExpectedPress(self);
    }
}

s32 IsMzRubyDodgeColliderImmuneToHit(MzRubyDodgeCollider* self)
{
    if (g_buttonCodeFlags & BUTTON_CODE_FLAG_INVINCIBLE) {
        return 1;
    }
    if (!IsPadSelectFlagHeld(self->world)) {
        return self->charmSpent != 0;
    }
    return 1;
}

void AppendMzRubyExpectedPress(MzRubyDodgeCollider* self, const MzRubyExpectedPress* press)
{
    s32 index = self->entryCount;
    self->entryCount = index + 1;
    MzRubyExpectedPress* entry = &self->entries[index];
    *entry = *press;
}

// Only her notes can hit Sly here.
s32 ApplyHitToMzRubyDodgeCollider(MzRubyDodgeCollider* self, HitRequest* hit)
{
    return 0;
}

// Where the collider will be t seconds from now: on its frame anchor, carried by the anchor's parent.
void GetMzRubyDodgeColliderPositionAhead(MzRubyDodgeCollider* self, f32 t, Vec4* pos, Vec4* vel)
{
    if (!self->frameAnchor) {
        GetPlacedObjectPositionAhead(self, t, pos, vel);
        return;
    }
    Vec4 parentPos;
    Mat3 parentRot;
    Vec4 parentVel;
    Vec4 parentSpin;
    ComputeObjectFrameAhead(self->frameAnchor->parent, NULL, t, &parentPos, &parentRot, &parentVel, &parentSpin);
    Vu0::Q(*pos) = Vu0::Add(Vu0::Q(parentPos), Vu0::Rotate(parentRot, Vu0::Q(self->frameAnchor->pos)));
    // Bug: the anchor's position is left in the parent's frame, where the spin is in the world's.
    Vu0::Q(*vel) = Vu0::Add(Vu0::Q(parentVel), Vu0::Cross(Vu0::Q(parentSpin), Vu0::Q(self->frameAnchor->pos)));
}

void GetMzRubyDodgeColliderRotationAhead(MzRubyDodgeCollider* self, f32 t, Mat3* rot, Vec4* spin)
{
    if (!self->frameAnchor) {
        GetPlacedObjectRotationAhead(self, t, rot, spin);
        return;
    }
    Mat3 parentRot;
    Vec4 parentSpin;
    ComputeObjectFrameAhead(self->frameAnchor->parent, NULL, t, NULL, &parentRot, NULL, &parentSpin);
    MulRotationInto(rot, parentRot, self->frameAnchor->rot);
    *spin = parentSpin;
}

// Whether her beat clock runs with the music (g_mzRubyMusicSyncState).
enum MzRubyMusicSync {
    MZ_RUBY_MUSIC_IN_SYNC = 0,
    MZ_RUBY_MUSIC_REQUESTED = 1,    // a new section is asked for
    MZ_RUBY_MUSIC_REACHED = 2,      // and plays now: the clock starts over with it
};

// The sections of her music (MUSIC_PARAM_WANTED_SECTION), by the stages of the fight.
enum MzRubyMusicSection {
    MZ_RUBY_SECTION_INTRO = 0,
    MZ_RUBY_SECTION_CAST_1 = 1,
    MZ_RUBY_SECTION_SLAM_1 = 2,
    MZ_RUBY_SECTION_AFTER_HIT_1 = 3,
    MZ_RUBY_SECTION_CAST_2 = 4,
    MZ_RUBY_SECTION_SLAM_2 = 5,     // and after the hit
    MZ_RUBY_SECTION_CAST_3 = 6,
    MZ_RUBY_SECTION_SLAM_3 = 7,     // and after the hit
    MZ_RUBY_SECTION_CAST_4 = 8,
    MZ_RUBY_SECTION_SLAM_4 = 9,
    MZ_RUBY_SECTION_DEFEATED = 10,
};

void InitMzRubyBoss(MzRubyBoss* self)
{
    InitAgent(self);
    self->tempo = MZ_RUBY_DEFAULT_TEMPO;
    self->pendingBeatLength = 1.0f;
    self->responseDelaySeconds = MZ_RUBY_DEFAULT_RESPONSE_DELAY_BEATS;
    self->bar = 0;
    self->beatInBar = -1;
    self->beat = -1;
    self->responseDelayBeats = MZ_RUBY_DEFAULT_RESPONSE_DELAY_BEATS;
    self->syncedPlayers = (BeatSyncedPlayer*)AllocateFrontMemory(MZ_RUBY_SYNCED_PLAYER_CAPACITY * sizeof(BeatSyncedPlayer));
    self->world->beatBossLoaded = 1;
    StopLevelMusic();
    g_mzRubyMusicSyncState = MZ_RUBY_MUSIC_REACHED;
    g_mzRubyPendingMusicSection = MZ_RUBY_SECTION_INTRO;
}

void LoadMzRubyBoss(MzRubyBoss* self, BufferedStream* stream)
{
    LoadAgent(self, stream);
    for (s32 i = 0; i < MZ_RUBY_NOTE_COUNT; i++) {
        self->noteClips[i] = ResolveAgentClip(self, g_mzRubyBossNoteClipIds[i]);
    }
}

void StartMzRubyBoss(MzRubyBoss* self)
{
    StartAgent(self);
    SetWorldHudOwner(self->world, self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_mzRubyBossStartLinks), g_mzRubyBossStartLinks);
    self->walker = CreateStateWalker(self->walkerGraph, NULL, STATE_WALKER_KEY_NONE, 0);
    AddStateWalkerListener(self->walker, self);
    self->ringAnchorCount = ARRAY_COUNT(g_mzRubyBossRingAnchors);
    self->ringAnchors = (RingAnchor*)CopyToFrontMemory(sizeof(g_mzRubyBossRingAnchors), g_mzRubyBossRingAnchors);
    for (s32 i = 0; i < self->ringAnchorCount; i++) {
        RingAnchor* anchor = &self->ringAnchors[i];
        anchor->obj = (PlacedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_DESCENDANTS, anchor->objectId, self);
    }
}

void UnregisterMzRubyBoss(MzRubyBoss* self)
{
    UnregisterControllable(self);
}

void RegisterMzRubyBoss(MzRubyBoss* self)
{
    RegisterControllable(self);
}

// She attacks to cast a note that is due, and in a slam stage on the next beat.
s32 CanMzRubyBossAttackTarget(MzRubyBoss* self)
{
    s32 stage;
    GetStateWalkerCurrentKey(self->walker, &stage);
    switch (stage) {
    case MZ_RUBY_STAGE_CAST_1:
    case MZ_RUBY_STAGE_CAST_2:
    case MZ_RUBY_STAGE_CAST_3:
    case MZ_RUBY_STAGE_CAST_4:
        if (self->castClip) {
            return 1;
        }
        break;
    case MZ_RUBY_STAGE_SLAM_1:
    case MZ_RUBY_STAGE_SLAM_2:
    case MZ_RUBY_STAGE_SLAM_3:
    case MZ_RUBY_STAGE_SLAM_4:
        switch (self->slamGate) {
        case MZ_RUBY_SLAM_GATE_WAITING:
            break;
        case MZ_RUBY_SLAM_GATE_CLOSED:
            self->slamGate = MZ_RUBY_SLAM_GATE_WAITING;
            break;
        case MZ_RUBY_SLAM_GATE_OPEN:
            return 1;
        }
        break;
    }
    return 0;
}

s32 CanMzRubyBossSeeTarget(MzRubyBoss* self)
{
    return 1;
}

// Draws the ring of fire in which she vanishes after a hit, smaller as she fades out: DrawMzRubyBoss's
// deferred request.
void DrawMzRubyBossBurnRing(DeferredRequest* request)
{
    MzRubyBoss* self = request->mzRuby;
    static RingParams defaults = {
        RING_TEXTURE_FROM_TOP, 10.0f, 0.25f,
        {
            { { 0.0f, 0.0f, 0.0f }, 0.0f, 100.0f, RingColor(0x80FFFFFF) },
            { { 0.0f, 0.5f, 0.0f }, 0.0f, 50.0f, RingColor(0x80FFFFFF) },
            { { 500.0f, 1.0f, 0.0f }, 1.0f, -100.0f, RingColor(0x80FFFFFF) },
        },
    };
    if (self->objectFade) {
        RingParams params = defaults;
        params.textures[0] = NULL;
        params.textures[1] = FindMaterial(RING_TEXTURE_FIRE);
        f32 level = self->objectFade->level;
        StoreScaledQuadword(&params.rows[1].shape, level * level, &params.rows[1].shape);
        StoreScaledQuadword(&params.rows[2].shape, self->objectFade->level, &params.rows[2].shape);
        DrawRingAroundAnchors(&self->worldPos, RING_SEVEN_POINT_COUNT, g_ringSevenPoints, self->ringAnchorCount,
                              self->ringAnchors, &params, request);
    }
}

s32 g_mzRubyMusicSyncState = MZ_RUBY_MUSIC_IN_SYNC;
s32 g_mzRubyPendingMusicSection = MZ_RUBY_SECTION_INTRO;
s32 g_mzRubyMusicParams[4] = { MUSIC_PARAM_PLAYING_SECTION, MUSIC_PARAM_SONG_STOPPED }; // unused

// Burning, she stays solid inside the ring of fire.
void ApplyMzRubyBossTransform(MzRubyBoss* self, Camera* camera, FadedTransform* transform)
{
    FadedTransform own;
    FadedTransform* applied = transform;
    if (self->state == AGENT_STATE_HURT) {
        BuildPlacedObjectTransform(self, transform, &own);
        own.innerFade = 0.0f;
        applied = &own;
    }
    DrawPlacedObjectTree(self, camera, applied);
}

void DrawMzRubyBoss(MzRubyBoss* self, Camera* camera, FadedTransform* transform)
{
    DrawAgent(self, camera, transform);
    if (self->state == AGENT_STATE_HURT) {
        DeferredRequest request;
        FillMemory(&request, 0, sizeof(request));
        request.group = DRAW_GROUP_TRANSLUCENT;
        request.depth = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(camera->position)),
                                                 Vu0::Q(camera->forward)));
        request.mzRuby = self;
        request.callback = DrawMzRubyBossBurnRing;
        QueueDeferredRequest(&request);
    }
}

// Once her hit is over she moves on from the slam.
void LeaveMzRubyBossState(MzRubyBoss* self, s32 nextState)
{
    s32 stage;
    s32 nextStage;
    LeaveAgentState(self, nextState);
    switch (self->state) {
    case AGENT_STATE_HURT:
        self->slamGate = MZ_RUBY_SLAM_GATE_CLOSED;
        GetStateWalkerCurrentKey(self->walker, &stage);
        switch (stage) {
        case MZ_RUBY_STAGE_SLAM_1:
            nextStage = MZ_RUBY_STAGE_AFTER_HIT_1;
            break;
        case MZ_RUBY_STAGE_SLAM_2:
            nextStage = MZ_RUBY_STAGE_AFTER_HIT_2;
            break;
        case MZ_RUBY_STAGE_SLAM_3:
            nextStage = MZ_RUBY_STAGE_AFTER_HIT_3;
            break;
        }
        SetStateWalkerTarget(self->walker, nextStage);
        break;
    case AGENT_STATE_ATTACK:
        self->slamGate = MZ_RUBY_SLAM_GATE_CLOSED;
        break;
    }
}

// Starts the fight past its first round, as at the level's checkpoint: she has taken the first hit.
void SkipMzRubyBossFirstRound(MzRubyBoss* self)
{
    DecrementBossGauge(&g_bossGauge);
    self->hitsLeft = 2;
    g_bossGauge.fill = g_bossGauge.fillTarget;
}

// Casting, she plays the clip of the note due. Her slams and her idle clip keep to the beat.
void EnterMzRubyBossState(MzRubyBoss* self, s32 previousState, Animation* clip)
{
    s32 castStage;
    s32 slamStage;
    s32 loopStage;
    switch (self->state) {
    case AGENT_STATE_ATTACK:
        GetStateWalkerCurrentKey(self->walker, &castStage);
        switch (castStage) {
        case MZ_RUBY_STAGE_CAST_1:
        case MZ_RUBY_STAGE_CAST_2:
        case MZ_RUBY_STAGE_CAST_3:
        case MZ_RUBY_STAGE_CAST_4:
            clip = self->castClip;
            self->castClip = NULL;
            break;
        }
        break;
    case AGENT_STATE_HURT:
        DecrementBossGauge(&g_bossGauge);
        break;
    case AGENT_STATE_DEFEATED:
        DecrementBossGauge(&g_bossGauge);
        MarkBossBeaten(EPISODE_VICIOUS_VOODOO);
        StartMemoryCardSave(&g_memoryCard);
        break;
    }
    EnterAgentState(self, previousState, clip);
    switch (self->state) {
    case AGENT_STATE_ATTACK: {
        // The first round's slams last two beats, the later ones a bar.
        GetStateWalkerCurrentKey(self->walker, &slamStage);
        f32 startTime;
        switch (slamStage) {
        case MZ_RUBY_STAGE_SLAM_1:
            startTime = 1.0f / 12.0f;
            self->statePlayer->speed = self->statePlayer->anim->length / (2.0f * self->beatLength);
            break;
        case MZ_RUBY_STAGE_SLAM_2:
        case MZ_RUBY_STAGE_SLAM_3:
        case MZ_RUBY_STAGE_SLAM_4:
            startTime = 1.0f / 12.0f;
            self->statePlayer->speed = self->statePlayer->anim->length / (self->beatLength * MZ_RUBY_BEATS_PER_BAR);
            break;
        default:
            return;
        }
        self->statePlayer->time = startTime;
        break;
    }
    case AGENT_STATE_IDLE:
    case AGENT_STATE_FACE_TARGET: {
        // She sways once every two beats up to the first slam, then once a bar.
        s32 beatsPerLoop = MZ_RUBY_BEATS_PER_BAR;
        GetStateWalkerCurrentKey(self->walker, &loopStage);
        switch (loopStage) {
        case MZ_RUBY_STAGE_INTRO:
        case MZ_RUBY_STAGE_CAST_1:
        case MZ_RUBY_STAGE_SLAM_1:
            beatsPerLoop = 2;
            break;
        }
        AddMzRubyBossSyncedPlayer(self, self->statePlayer, beatsPerLoop);
        // Bug: past the bar's second beat a loop of two beats is not wrapped to its start.
        if (beatsPerLoop == 2) {
            self->statePlayer->time = self->statePlayer->anim->length * (self->barPosition / (f32)beatsPerLoop);
        } else {
            self->statePlayer->time = self->statePlayer->anim->length * (self->barPosition / (f32)beatsPerLoop);
        }
        break;
    }
    case AGENT_STATE_DEFEATED:
    case AGENT_STATE_HURT:
        self->contactsDisabled = 0;
        break;
    }
}

// Has her cast a note of the timeline, and the dodge collider expect its answer after her response
// delay.
void ScheduleMzRubyBossNote(MzRubyBoss* self, MzRubyTimelineEntry* entry)
{
    s32 note = entry->value;
    MzRubyExpectedPress expected;
    Animation* clip = note == MZ_RUBY_NOTE_TRIANGLE ? self->noteClips[MZ_RUBY_NOTE_TRIANGLE]
                                                    : self->noteClips[MZ_RUBY_NOTE_SQUARE];
    clip = self->noteClips[note];
    self->castNote = note;
    self->castClip = clip;
    self->castTime = g_gameClock.time;
    expected.note = note;
    expected.beat = (f32)entry->bar * MZ_RUBY_BEATS_PER_BAR + entry->beat + (f32)self->responseDelayBeats;
    AppendMzRubyExpectedPress(self->dodgeCollider, &expected);
}

void HandleMzRubyBossNotification(MzRubyBoss* self, s32 kind, ObjectNotice* notice)
{
    Vec4 launchPos;
    Mat3 launchRot;
    Mat3 targetRot;
    Vec4 targetPos;
    s32 stage;
    s32 section;

    switch (kind) {
    // Throws the note at the speed that brings it to Sly as his time to answer runs out.
    case OBJECT_NOTIFY_ANIMATION_MARKER:
        if (notice->player == self->statePlayer && notice->code == ANIMATION_MARKER_FIRE_PROJECTILE) {
            ObjectPool* pool = self->notePools[self->castNote];
            ChoosePoolObject(pool);
            ObjectPoolLaunch* launch = &pool->launch;
            f32 halfBeat = self->beatLength * 0.5f;
            f32 flightTime = self->responseDelaySeconds + self->castTime - g_gameClock.time
                + self->dodgeCollider->timingWindowBeats * halfBeat;
            SteeredShot* note = (SteeredShot*)pool->chosenObject;
            TransformObject* target = self->dodgeCollider->noteTargets[self->castNote];
            GetObjectPoolLaunchTransform(launch, &launchPos, &launchRot, NULL);
            ComputeObjectFrameAhead(target->parent, NULL, flightTime, &targetPos, &targetRot, NULL, NULL);
            Vu0::Q(pool->target.point) = Vu0::Add(Vu0::Q(targetPos), Vu0::Rotate(targetRot, Vu0::Q(target->pos)));
            f32 speed = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(launchPos), Vu0::Q(pool->target.point)))) / flightTime;
            note->initialSpeed = speed;
            note->glideSpeed = speed;
            launch->lifetime = flightTime * 1.25f;
            LaunchChosenPoolObject(pool, 1);
            return;
        }
        break;
    case OBJECT_NOTIFY_ANIMATION_STOPPED: {
        AnimationPlayer* stopped = (AnimationPlayer*)notice;
        s32 i;
        for (i = 0; i < self->syncedPlayerCount; i++) {
            if (self->syncedPlayers[i].player == stopped) {
                break;
            }
        }
        if (i < self->syncedPlayerCount) {
            RemoveMzRubyBossSyncedPlayer(self, stopped);
        }
        break;
    }
    // A new stage has its own section of the music.
    case OBJECT_NOTIFY_WALKER_EDGE_STARTED: {
        StateWalker* walker = (StateWalker*)notice;
        if (walker == self->walker) {
            GetStateWalkerCurrentKey(walker, &stage);
            switch (stage) {
            case MZ_RUBY_STAGE_INTRO:
                section = MZ_RUBY_SECTION_INTRO;
                break;
            case MZ_RUBY_STAGE_CAST_1:
                section = MZ_RUBY_SECTION_CAST_1;
                break;
            case MZ_RUBY_STAGE_SLAM_1:
                section = MZ_RUBY_SECTION_SLAM_1;
                break;
            case MZ_RUBY_STAGE_AFTER_HIT_1:
                section = MZ_RUBY_SECTION_AFTER_HIT_1;
                break;
            case MZ_RUBY_STAGE_CAST_2:
                section = MZ_RUBY_SECTION_CAST_2;
                break;
            case MZ_RUBY_STAGE_SLAM_2:
            case MZ_RUBY_STAGE_AFTER_HIT_2:
                section = MZ_RUBY_SECTION_SLAM_2;
                break;
            case MZ_RUBY_STAGE_CAST_3:
                section = MZ_RUBY_SECTION_CAST_3;
                break;
            case MZ_RUBY_STAGE_SLAM_3:
            case MZ_RUBY_STAGE_AFTER_HIT_3:
                section = MZ_RUBY_SECTION_SLAM_3;
                break;
            case MZ_RUBY_STAGE_CAST_4:
                section = MZ_RUBY_SECTION_CAST_4;
                break;
            case MZ_RUBY_STAGE_SLAM_4:
                section = MZ_RUBY_SECTION_SLAM_4;
                break;
            case MZ_RUBY_STAGE_DEFEATED:
                section = MZ_RUBY_SECTION_DEFEATED;
                break;
            }
            if (section != GetMusicParam(MUSIC_PARAM_WANTED_SECTION)) {
                g_mzRubyPendingMusicSection = section;
                g_mzRubyMusicSyncState = MZ_RUBY_MUSIC_REQUESTED;
                SetMusicParam(MUSIC_PARAM_WANTED_SECTION, section);
            }
        }
        break;
    }
    }
    HandleAgentNotification(self, kind, notice);
}

// Sets the speed of each clip kept on the beat so that it reaches its next beat with the clock.
void SyncMzRubyBossPlayersToBeat(MzRubyBoss* self)
{
    f32 timeToBeat = self->nextBeatTime - g_gameTime;
    for (s32 i = 0; i < self->syncedPlayerCount; i++) {
        BeatSyncedPlayer* synced = &self->syncedPlayers[i];
        AnimationPlayer* player = synced->player;
        f32 length = player->anim->length;
        f32 time = player->time;
        f32 beatTime = length / (f32)synced->beats * (f32)((self->beat + 1) % synced->beats);
        if (beatTime <= time) {
            beatTime += length;
        }
        player->speed = (beatTime - time) / timeToBeat;
    }
}

// Runs her beat clock. A new section of the music starts it over, with her next timeline; a new tempo
// waits for the end of the bar.
void UpdateMzRubyBoss(MzRubyBoss* self, f32 dt)
{
    s32 stage;

    UpdateAgent(self, dt);
    if (g_mzRubyMusicSyncState == MZ_RUBY_MUSIC_REACHED) {
        if (self->beatLength != self->pendingBeatLength) {
            self->beatLength = self->pendingBeatLength;
            self->responseDelaySeconds = self->pendingBeatLength * (f32)self->responseDelayBeats;
        }
        MzRubyTimeline* pending = self->pendingTimeline;
        self->nextBeatTime = g_gameClock.time + self->beatLength;
        self->lastBeatTime = g_gameClock.time;
        self->bar = 0;
        self->beatInBar = 0;
        self->beat = 0;
        if (pending) {
            self->pendingTimeline = NULL;
            self->timeline = pending;
            RestartMzRubyTimeline(pending);
        }
        g_mzRubyMusicSyncState = MZ_RUBY_MUSIC_IN_SYNC;
    }
    if (self->nextBeatTime <= g_gameClock.time) {
        self->lastBeatTime = self->nextBeatTime;
        self->beat++;
        self->beatInBar++;
        if (self->beatInBar >= MZ_RUBY_BEATS_PER_BAR) {
            self->beatInBar = 0;
            self->bar++;
            if (self->beatLength != self->pendingBeatLength) {
                self->beatLength = self->pendingBeatLength;
                self->responseDelaySeconds = self->pendingBeatLength * (f32)self->responseDelayBeats;
            }
        }
        if (self->slamGate == MZ_RUBY_SLAM_GATE_WAITING) {
            GetStateWalkerCurrentKey(self->walker, &stage);
            switch (stage) {
            case MZ_RUBY_STAGE_SLAM_1:
            case MZ_RUBY_STAGE_SLAM_2:
            case MZ_RUBY_STAGE_SLAM_3:
            case MZ_RUBY_STAGE_SLAM_4:
                self->slamGate = MZ_RUBY_SLAM_GATE_OPEN;
                break;
            }
        }
        self->nextBeatTime += self->beatLength;
    }
    self->barPosition = (f32)self->beatInBar + (g_gameClock.time - self->lastBeatTime) / self->beatLength;
    if (self->timeline) {
        RunDueMzRubyTimelineEntries(self->timeline);
    }
    if (g_mzRubyMusicSyncState == MZ_RUBY_MUSIC_REQUESTED) {
        ReadBackMusicParam(MUSIC_PARAM_PLAYING_SECTION, 0);
        if (GetMusicParam(MUSIC_PARAM_PLAYING_SECTION) == g_mzRubyPendingMusicSection) {
            g_mzRubyMusicSyncState = MZ_RUBY_MUSIC_REACHED;
        }
    }
    AppendQueuedCall(self->world, (QueuedCallFn)SyncMzRubyBossPlayersToBeat, self, 0, 0);
}

// Shows her gauge while she can be hit.
void ShowMzRubyBossGauge(MzRubyBoss* self)
{
    s32 stage;
    GetStateWalkerCurrentKey(self->walker, &stage);
    s32 shown = 0;
    switch (stage) {
    case MZ_RUBY_STAGE_SLAM_1:
    case MZ_RUBY_STAGE_SLAM_2:
    case MZ_RUBY_STAGE_SLAM_3:
    case MZ_RUBY_STAGE_SLAM_4:
        shown = AreMenusAndFadeClear();
        break;
    }
    if (shown) {
        g_bossGauge.vt->show(&g_bossGauge);
    } else {
        g_bossGauge.vt->hide(&g_bossGauge);
    }
}

// She goes to the place the level's script gives her.
void UpdateMzRubyBossGoal(MzRubyBoss* self, s32 onEntry)
{
    switch (self->state) {
    case AGENT_STATE_CHASE:
    case AGENT_STATE_FACE_TARGET:
        if (self->standPoint) {
            Vec4 goal;
            GetObjectWorldPosition(self->standPoint, &goal);
            SetAgentGoalPoint(self, &goal);
        } else {
            SetAgentGoalPoint(self, &self->worldPos);
        }
        break;
    default:
        UpdateAgentGoal(self, onEntry);
        break;
    }
}

// Turns her: to Sly as she casts, her back and tail to him for a slam, and otherwise the way her place
// faces.
void UpdateMzRubyBossState(MzRubyBoss* self)
{
    Vec4 toFace;
    Mat3 rotation;
    s32 stage;
    Controllable* target;
    GetStateWalkerCurrentKey(self->walker, &stage);
    switch (stage) {
    case MZ_RUBY_STAGE_CAST_1:
    case MZ_RUBY_STAGE_CAST_2:
    case MZ_RUBY_STAGE_CAST_3:
    case MZ_RUBY_STAGE_CAST_4:
        target = GetActiveControllable();
        Vu0::Q(toFace) = Vu0::Sub(Vu0::Q(target->worldPos), Vu0::Q(self->worldPos));
        SetAgentFacingAngles(self, ArctangentOfRatio(toFace.y, toFace.x), 0.0f);
        return;
    case MZ_RUBY_STAGE_INTRO:
    case MZ_RUBY_STAGE_AFTER_HIT_1:
    case MZ_RUBY_STAGE_AFTER_HIT_2:
    case MZ_RUBY_STAGE_AFTER_HIT_3:
        switch (self->state) {
        case AGENT_STATE_FACE_TARGET:
        case AGENT_STATE_ATTACK:
            if (self->standPoint) {
                GetObjectWorldRotation(self->standPoint, &rotation);
                SetAgentFacingAngles(self, ArctangentOfRatio(rotation.r[0].y, rotation.r[0].x), 0.0f);
                return;
            }
            break;
        }
        break;
    case MZ_RUBY_STAGE_SLAM_1:
    case MZ_RUBY_STAGE_SLAM_2:
    case MZ_RUBY_STAGE_SLAM_3:
    case MZ_RUBY_STAGE_SLAM_4:
        switch (self->state) {
        case AGENT_STATE_FACE_TARGET:
        case AGENT_STATE_ATTACK:
            target = GetActiveControllable();
            Vu0::Q(toFace) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(target->worldPos));
            SetAgentFacingAngles(self, ArctangentOfRatio(toFace.y, toFace.x), 0.0f);
            return;
        }
        break;
    }
    UpdateAgentState(self);
}

// The timeline starts with the next section of the music.
void SetMzRubyBossPendingTimeline(MzRubyBoss* self, MzRubyTimeline* timeline)
{
    self->pendingTimeline = timeline;
}

void EndMzRubyBossTimeline(MzRubyBoss* self)
{
    EndMzRubyTimeline(self->timeline);
    self->timeline = NULL;
}

// Sets her tempo, in beats a minute.
void SetMzRubyBossTempo(MzRubyBoss* self, s32 tempo)
{
    self->tempo = tempo;
    self->pendingBeatLength = 60.0f / (f32)tempo;
}

void SetMzRubyBossResponseDelay(MzRubyBoss* self, s32 beats)
{
    self->responseDelayBeats = beats;
    self->responseDelaySeconds = self->beatLength * (f32)beats;
}

// Keeps a clip on her beat, one loop every so many beats, until it stops.
void AddMzRubyBossSyncedPlayer(MzRubyBoss* self, AnimationPlayer* player, s32 beats)
{
    BeatSyncedPlayer* synced = &self->syncedPlayers[self->syncedPlayerCount++];
    synced->beats = beats;
    synced->player = player;
    AddAnimationPlayerListener(player, self);
}

void RemoveMzRubyBossSyncedPlayer(MzRubyBoss* self, AnimationPlayer* player)
{
    s32 i;
    for (i = 0; i < self->syncedPlayerCount; i++) {
        if (self->syncedPlayers[i].player == player) {
            break;
        }
    }
    if (i < self->syncedPlayerCount) {
        BeatSyncedPlayer* synced = &self->syncedPlayers[i];
        CopyMemory(synced, synced + 1, (self->syncedPlayerCount - i - 1) * sizeof(BeatSyncedPlayer));
        self->syncedPlayerCount--;
    }
}

#define MZ_RUBY_TIMELINE_CAPACITY 192

void InitMzRubyTimeline(MzRubyTimeline* self)
{
    InitObject(self);
    self->entries = (MzRubyTimelineEntry*)AllocateFrontMemory(MZ_RUBY_TIMELINE_CAPACITY * sizeof(MzRubyTimelineEntry));
}

void StartMzRubyTimeline(MzRubyTimeline* self)
{
    StartObject(self);
    self->boss = (MzRubyBoss*)FindFirstObjectOfClass(self->world, OBJECT_SEARCH_WORLD, CLASS_MZ_RUBY_BOSS, NULL);
}

// Starts the timeline from its first entry at her current bar.
void RestartMzRubyTimeline(MzRubyTimeline* self)
{
    self->nextEntry = 0;
    self->barOffset = self->boss->bar;
    TriggerScriptEvent(self, SCRIPT_EVENT_TIMELINE_RESTART, 0, NULL);
}

// Ends the timeline, and with it the call or the answer under way.
void EndMzRubyTimeline(MzRubyTimeline* self)
{
    MzRubyTimelineEntry entry;
    TriggerScriptEvent(self, SCRIPT_EVENT_TIMELINE_END, 0, NULL);
    entry.kind = MZ_RUBY_TIMELINE_CALL_END;
    RunMzRubyTimelineEntry(self, &entry);
    if (self->boss->dodgeCollider) {
        entry.kind = MZ_RUBY_TIMELINE_RESPONSE_END;
        RunMzRubyTimelineEntry(self, &entry);
    }
}

void RunDueMzRubyTimelineEntries(MzRubyTimeline* self)
{
    for (; self->nextEntry < self->entryCount; self->nextEntry++) {
        MzRubyTimelineEntry* entry = &self->entries[self->nextEntry];
        s32 dueBar = entry->bar + self->barOffset;
        if (self->boss->bar < dueBar) {
            break;
        }
        if (dueBar == self->boss->bar && self->boss->barPosition < entry->beat) {
            return;
        }
        RunMzRubyTimelineEntry(self, entry);
    }
}

void RunMzRubyTimelineEntry(MzRubyTimeline* self, MzRubyTimelineEntry* entry)
{
    switch (entry->kind) {
    case MZ_RUBY_TIMELINE_NOTE:
        ScheduleMzRubyBossNote(self->boss, entry);
        break;
    case MZ_RUBY_TIMELINE_SCRIPT_EVENT: {
        s32* value = &entry->value;
        TriggerScriptEvent(self, SCRIPT_EVENT_TIMELINE_ENTRY, 1, &value);
        break;
    }
    case MZ_RUBY_TIMELINE_RESPONSE_START:
        self->boss->dodgeCollider->judging = 1;
        g_mzRubyResponseGlyphElement.vt->setMode(&g_mzRubyResponseGlyphElement, SCREEN_ELEMENT_MODE_SHOWN);
        ResetPadStepRepeat(&g_padRecord);
        StartSoundEffect(MZ_RUBY_SOUND_PHRASE_CUE, NULL, NULL, NULL, 80000.0f, 70000.0f, 1.5f, 0.5f, 0.0f, NULL, NULL);
        break;
    case MZ_RUBY_TIMELINE_RESPONSE_END:
        self->boss->dodgeCollider->judging = 0;
        self->boss->dodgeCollider->charmSpent = 0;
        g_mzRubyResponseGlyphElement.vt->setMode(&g_mzRubyResponseGlyphElement, SCREEN_ELEMENT_MODE_HIDDEN);
        break;
    case MZ_RUBY_TIMELINE_CALL_START:
        self->boss->callShown = 1;
        g_mzRubyCallGlyphElement.vt->setMode(&g_mzRubyCallGlyphElement, SCREEN_ELEMENT_MODE_SHOWN);
        StartSoundEffect(MZ_RUBY_SOUND_PHRASE_CUE, NULL, NULL, NULL, 80000.0f, 70000.0f, 1.5f, -0.25f, 0.0f, NULL, NULL);
        break;
    case MZ_RUBY_TIMELINE_CALL_END:
        self->boss->callShown = 0;
        g_mzRubyCallGlyphElement.vt->setMode(&g_mzRubyCallGlyphElement, SCREEN_ELEMENT_MODE_HIDDEN);
        break;
    }
}

MzRubyTimelineEntry* AppendMzRubyTimelineEntry(MzRubyTimeline* self, s32 kind, s32 bar, f32 beat)
{
    if (self->entryCount >= MZ_RUBY_TIMELINE_CAPACITY) {
        return &g_mzRubyDroppedTimelineEntry;
    }
    MzRubyTimelineEntry* entry = &self->entries[self->entryCount++];
    FillMemory(entry, 0, sizeof(MzRubyTimelineEntry));
    entry->kind = kind;
    entry->bar = bar;
    entry->beat = beat;
    return entry;
}

void AppendMzRubyTimelineNote(MzRubyTimeline* self, s32 bar, f32 beat, s32 note)
{
    AppendMzRubyTimelineEntry(self, MZ_RUBY_TIMELINE_NOTE, bar, beat)->value = note;
}

void AppendMzRubyTimelineScriptEvent(MzRubyTimeline* self, s32 bar, f32 beat, s32 value)
{
    AppendMzRubyTimelineEntry(self, MZ_RUBY_TIMELINE_SCRIPT_EVENT, bar, beat)->value = value;
}

void AppendMzRubyTimelineResponseStart(MzRubyTimeline* self, s32 bar, f32 beat)
{
    AppendMzRubyTimelineEntry(self, MZ_RUBY_TIMELINE_RESPONSE_START, bar, beat);
}

void AppendMzRubyTimelineResponseEnd(MzRubyTimeline* self, s32 bar, f32 beat)
{
    AppendMzRubyTimelineEntry(self, MZ_RUBY_TIMELINE_RESPONSE_END, bar, beat);
}

void AppendMzRubyTimelineCallStart(MzRubyTimeline* self, s32 bar, f32 beat)
{
    AppendMzRubyTimelineEntry(self, MZ_RUBY_TIMELINE_CALL_START, bar, beat);
}

void AppendMzRubyTimelineCallEnd(MzRubyTimeline* self, s32 bar, f32 beat)
{
    AppendMzRubyTimelineEntry(self, MZ_RUBY_TIMELINE_CALL_END, bar, beat);
}
