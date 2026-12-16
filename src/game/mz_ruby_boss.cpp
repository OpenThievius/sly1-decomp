// SPDX-License-Identifier: CC0-1.0
// Mz. Ruby's fight: the dodge collider that judges Sly's beat presses (class 0x1C), the boss
// (class 0x13) and her timelines (class 0x90). Its name is ours, after Mz. Ruby.
#include "common.h"
#include "sound_effect_id.h"
#include "animation_marker.h"
#include "class_id.h"
#include "agent_state.h"
#include "boss_stage.h"
#include "hit_kind.h"
#include "player_state.h"
#include "button_code.h"
#include "globals.h"
#include "camera.h"
#include "world.h"
#include "switched_collider.h"
#include "shapes.h"
#include "object_link.h"
#include "game_clock.h"
#include "pad_record.h"
#include "memory_card.h"
#include "mz_ruby_timeline.h"
#include "transform_object.h"
#include "object_pool.h"
#include "explosive.h"
#include "attachment.h"
#include "animation.h"
#include "mul_rotation.h"
#include "ring_params.h"
#include "deferred_request.h"
#include "object_finder.h"
#include "font_frame.h"
#include "music_param.h"
#include "object_message.h"
#include "group_marker.h"
#include "functions/anim_record.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/entry_queue.h"
#include "functions/group_marker.h"
#include "functions/heap.h"
#include "functions/memory_card.h"
#include "functions/object_pool.h"
#include "functions/pad_input.h"
#include "functions/explosive_hat.h"
#include "functions/player.h"
#include "functions/pose_source.h"
#include "functions/screen_element.h"
#include "functions/script_builtins.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/turning_collider.h"
#include "functions/agent.h"
#include "functions/game_progress.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/switched_collider.h"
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

// What AppendMzRubyTimelineEntry returns once the timeline is full: its callers fill it in, and
// nothing reads it.
TimelineEntry g_mzRubySpareTimelineEntry;

// The dodge collider's walker keys [inference: idle, judging Sly's answers, and the dodge of each
// button: Square dodges right, Circle left, Triangle ducks and Cross jumps].
enum MzRubyDodgeState {
    MZ_RUBY_DODGE_STATE_IDLE = 0x4CA,
    MZ_RUBY_DODGE_STATE_JUDGING = 0x4CB,
    MZ_RUBY_DODGE_STATE_RIGHT = 0x4CC,
    MZ_RUBY_DODGE_STATE_LEFT = 0x4CD,
    MZ_RUBY_DODGE_STATE_DUCK = 0x4CE,
    MZ_RUBY_DODGE_STATE_JUMP = 0x4CF,
};

f32 g_mzRubyTimingWindowRange[4] = { 0.5f, 0.8f, 0.0f, 0.0f };
f32 g_mzRubyTimingWindowCurve[4] = { 0.0f, 1.0f, 0.0f, 0.0f };
ObjectLink g_mzRubyDodgeColliderLoadLinks[1] = { { 0, 0x4C9, offsetof(MzRubyDodgeCollider, walkerGraph) } };
ObjectLink g_mzRubyDodgeColliderStartLinks[4] = {
    { OBJECT_LINK_NO_START, 0x4D0, offsetof(MzRubyDodgeCollider, noteTargets[0]) },
    { OBJECT_LINK_NO_START, 0x4D1, offsetof(MzRubyDodgeCollider, noteTargets[1]) },
    { OBJECT_LINK_NO_START, 0x4D2, offsetof(MzRubyDodgeCollider, noteTargets[2]) },
    { OBJECT_LINK_NO_START, 0x4D3, offsetof(MzRubyDodgeCollider, noteTargets[3]) }
};
f32 g_mzRubyKnockbackSpeed = 700.0f;
f32 g_mzRubyKnockbackLift = 650.0f;
// The sound of each dodge (g_mzRubyDodgeSounds).
#define MZ_RUBY_SOUND_DODGE_RIGHT 574
#define MZ_RUBY_SOUND_DODGE_LEFT 575
#define MZ_RUBY_SOUND_DODGE_DUCK 576
#define MZ_RUBY_SOUND_DODGE_JUMP 577

// By MzRubyNote: the dodge collider's walker key for the dodge of each note's button, and the
// sound it plays [inference: each with Sly's sung reply].
s32 g_mzRubyDodgeStates[4] = {
    MZ_RUBY_DODGE_STATE_RIGHT, MZ_RUBY_DODGE_STATE_DUCK, MZ_RUBY_DODGE_STATE_LEFT, MZ_RUBY_DODGE_STATE_JUMP
};
s32 g_mzRubyDodgeSounds[4] = {
    MZ_RUBY_SOUND_DODGE_RIGHT, MZ_RUBY_SOUND_DODGE_DUCK, MZ_RUBY_SOUND_DODGE_LEFT, MZ_RUBY_SOUND_DODGE_JUMP
};
s32 g_mzRubyBossNoteClipIds[4] = { 1247, 1248, 1249, 1250 };
ObjectLink g_mzRubyBossStartLinks[5] = {
    { OBJECT_LINK_SEARCH_WORLD, 0x4EB, offsetof(MzRubyBoss, walkerGraph) },
    { 0, 0x4E7, offsetof(MzRubyBoss, notePools[0]) },
    { 0, 0x4E8, offsetof(MzRubyBoss, notePools[1]) },
    { 0, 0x4E9, offsetof(MzRubyBoss, notePools[2]) },
    { 0, 0x4EA, offsetof(MzRubyBoss, notePools[3]) }
};
// The objects her burn ring passes around, by id, each with its ring scale (StartMzRubyBoss copies
// them into ringAnchors and fills each obj): Muggshot's six (the parts of links 0x35 and 0x36, the
// arms as TurningCollider names them, 0x38 and 0x3B, the legs, 0x60 and 0x50) and 0x52 to 0x54.
RingAnchor g_mzRubyBossRingAnchors[9] = {
    { 0x35, 50.0f, NULL }, { 0x36, 50.0f, NULL }, { 0x38, 80.0f, NULL }, { 0x3B, 80.0f, NULL },
    { 0x60, 70.0f, NULL }, { 0x50, 220.0f, NULL }, { 0x52, 80.0f, NULL }, { 0x53, 80.0f, NULL },
    { 0x54, 80.0f, NULL }
};

// The sound a note that hits Sly plays, and the cue played as her call and Sly's response start.
#define MZ_RUBY_SOUND_NOTE_HIT 0x51
#define MZ_RUBY_SOUND_PHRASE_CUE 0

// The music's parameter set to 1 as she stops the song on a note that hits Sly.
#define MZ_RUBY_MUSIC_PARAM_SONG_STOPPED 2

// The episode whose boss she is (MarkBossBeaten).
#define MZ_RUBY_EPISODE 3

// Mz. Ruby's music runs in bars of four beats.
#define MZ_RUBY_BEATS_PER_BAR 4.0f

// The dodge collider's init method: runs InitSwitchedCollider, then sets its timing window by
// blending between the two widths of g_mzRubyTimingWindowRange with a quadratic of the level's
// assist level (g_mzRubyTimingWindowCurve), clamped to the unit range.
void InitMzRubyDodgeCollider(MzRubyDodgeCollider* self)
{
    InitSwitchedCollider(self);
    f32 assist = g_currentLevel->assistLevel;
    f32 curve = g_mzRubyTimingWindowCurve[0] + assist * (g_mzRubyTimingWindowCurve[1] + assist * g_mzRubyTimingWindowCurve[2]);
    f32 lo = g_unitRange.lo;
    f32 hi = g_unitRange.hi;
    f32 blend;
    if (curve < lo) {
        blend = lo;
    } else if (hi < curve) {
        blend = hi;
    } else {
        blend = curve;
    }
    self->timingWindowBeats = (1.0f - blend) * g_mzRubyTimingWindowRange[0] + blend * g_mzRubyTimingWindowRange[1];
}

// The dodge collider's load method: loads the collider and resolves its link.
void LoadMzRubyDodgeCollider(MzRubyDodgeCollider* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, 1, g_mzRubyDodgeColliderLoadLinks);
}

// Queued by StartMzRubyDodgeCollider: copies the player's collider data (SwitchedColliderData: the
// charm anchor and displays, the pickup reach, the trail sources) and its charm-loss object into
// the dodge collider, so that while it is the active collider Sly's charms show and are lost as
// on Sly.
void CopyPlayerDataToMzRubyDodgeCollider(MzRubyDodgeCollider* self)
{
    self->data = g_player->data;
    self->charmLossObject = g_player->charmLossObject;
}

// The dodge collider's start method: starts the placed object, resolves its links, creates its
// state walker at MZ_RUBY_DODGE_STATE_IDLE and queues CopyPlayerDataToMzRubyDodgeCollider for itself.
void StartMzRubyDodgeCollider(MzRubyDodgeCollider* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, 4, g_mzRubyDodgeColliderStartLinks);
    self->walker = CreateStateWalker(self->walkerGraph, self, MZ_RUBY_DODGE_STATE_IDLE, 1);
    AppendQueuedCall(self->world, (void*)CopyPlayerDataToMzRubyDodgeCollider, self, 0, 0);
}

// The dodge collider's activation handler: on activation starts judging and links it with the
// level's Mz. Ruby; on deactivation goes back to idle
// and sets the player's pulse fade duration to 2.0.
void HandleMzRubyDodgeColliderActivation(MzRubyDodgeCollider* self, void* active)
{
    HandleSwitchedColliderActivation(self, active);
    MzRubyBoss* boss = (MzRubyBoss*)FindFirstObjectOfClass(self->world, OBJECT_SEARCH_WORLD, CLASS_MZ_RUBY_BOSS, NULL);
    if (active != NULL) {
        SetStateWalkerTarget(self->walker, MZ_RUBY_DODGE_STATE_JUDGING);
        boss->dodgeCollider = self;
        self->boss = boss;
    } else {
        SetStateWalkerTarget(self->walker, MZ_RUBY_DODGE_STATE_IDLE);
        g_player->pulseFadeDuration = 2.0f;
    }
}

// Callback of the dodge collider's knockback (a missed note): pushes the player back along the
// collider's x axis and up along its z axis, turns them to face the collider (the heading of the
// push plus pi) and knocks them back.
void ContinueMzRubyDodgeColliderRequest(PlacedObject* from, Player* self)
{
    Vec4 dir;
    Vu0::Q(dir) = Vu0::MulXSum(Vu0::Q(from->worldRot.r[0]), Vu0::Scalar(-g_mzRubyKnockbackSpeed), Vu0::Q(from->worldRot.r[2]), Vu0::ScalarAt(g_mzRubyKnockbackLift));
    self->descriptor()->setVelocity(self, &dir);
    self->heading = WrapAngle(ArctangentOfRatio(dir.y, dir.x) + PI);
    TurnColliderTowardHeading(self);
    SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK);
}

// The dodge collider's control method: judges Sly's answers to Mz. Ruby's notes each frame. While
// judging, a press of Square, Triangle, Circle or Cross (MzRubyNote) is a dodge when the next
// expected press has that note and its beat is within half the timing window of her bar position
// (4 beats a bar), else sound 0x7B plays. Once the window has passed without one the note hits:
// Sly is knocked back and the song ends, or a Lucky Charm takes it. Also holds player and collider
// at the frame anchor.
void JudgeMzRubyDodgeInput(MzRubyDodgeCollider* self, PadRecord* in, f32 dt)
{
    // Hold Sly and the collider on the anchor's frame.
    if (self->frameAnchor != NULL && g_player != NULL) {
        Vec4 pos;
        Mat3 mat;
        GetObjectWorldPosition(self->frameAnchor, &pos);
        GetObjectWorldRotation(self->frameAnchor, &mat);
        g_player->descriptor()->setPosition(g_player, &pos);
        g_player->descriptor()->setRotation(g_player, &mat);
        self->descriptor()->setPosition(self, &pos);
        self->descriptor()->setRotation(self, &mat);
    }
    // A face button pressed now: keep it when it is the next note and lands within the window.
    if (self->judging != 0) {
        u32 pressed = in->pressed;
        if (pressed & (PAD_BUTTON_TRIANGLE | PAD_BUTTON_CIRCLE | PAD_BUTTON_CROSS | PAD_BUTTON_SQUARE)) {
            s32 note;
            s32 onTime;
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
            onTime = 0;
            if (self->nextEntry < self->entryCount) {
                MzRubyExpectedPress* expected = &self->entries[self->nextEntry];
                if (expected->note == note) {
                    MzRubyBoss* boss = self->boss;
                    beatNow = (f32)boss->bar * MZ_RUBY_BEATS_PER_BAR + boss->barPosition;
                    if (__builtin_fabsf(expected->beat - beatNow) < self->timingWindowBeats * 0.5f) {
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
    // The next expected note: a kept press plays its dodge; once its window has passed without
    // one, the note hits Sly.
    if (self->nextEntry < self->entryCount) {
        MzRubyExpectedPress* expected = &self->entries[self->nextEntry];
        MzRubyBoss* boss = self->boss;
        f32 beatNow = (f32)boss->bar * MZ_RUBY_BEATS_PER_BAR + boss->barPosition;
        f32 window = self->timingWindowBeats;
        if (self->pressedNote == expected->note && __builtin_fabsf(expected->beat - self->pressBeat) < window * 0.5f) {
            SetStateWalkerTarget(self->walker, g_mzRubyDodgeStates[self->pressedNote]);
            StartSoundEffect(g_mzRubyDodgeSounds[self->pressedNote], NULL, NULL, NULL, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f, NULL, NULL);
        } else {
            if (!(beatNow - expected->beat > window * 0.5f)) {
                return;
            }
            StartSoundEffect(MZ_RUBY_SOUND_NOTE_HIT, NULL, NULL, NULL, 30000.0f, 20000.0f, 1.5f, 0.3f, 0.0f, NULL, NULL);
            // No charm: Sly is knocked back, Mz. Ruby stops the song and taunts.
            if (HasLuckyCharm() == 0 && self->descriptor()->isImmuneToHit(self, HIT_KIND_KNOCKBACK) == 0) {
                HitRequest hit;
                MzRubyBoss* ruby;
                ActivateSwitchedCollider(g_player);
                InitHitRequest(&hit, HIT_KIND_KNOCKBACK, self);
                hit.callback = (void (*)(void))ContinueMzRubyDodgeColliderRequest;
                g_player->descriptor()->applyHit(g_player, &hit);
                ruby = (MzRubyBoss*)FindFirstObjectOfClass(self->world, OBJECT_SEARCH_WORLD, CLASS_MZ_RUBY_BOSS, NULL);
                EndMzRubyBossTimeline(ruby);
                ruby->tauntTime = g_gameClock.time;
                SetMusicParam(MZ_RUBY_MUSIC_PARAM_SONG_STOPPED, 1);
                goto advance; // the entry is spent without the Cross hand-back below
            }
            // A charm takes the hit: Sly pulses until the end of the current response.
            if (self->descriptor()->isImmuneToHit(self, HIT_KIND_KNOCKBACK) == 0) {
                MzRubyTimeline* timeline;
                self->descriptor()->finishHit(self);
                Player* player = g_player;
                self->charmSpent = 1;
                player->pulseActive = 1;
                f32 now = g_gameClock.time;
                player->pulseFadeStart = now;
                player->pulseStartTime = now;
                timeline = self->boss->timeline;
                player->pulseFadeDuration = 2.0f;
                if (timeline != NULL) {
                    s32 j = timeline->nextEntry;
                    while (j < timeline->entryCount) {
                        TimelineEntry* entry = &timeline->entries[j];
                        if (entry->kind == MZ_RUBY_TIMELINE_RESPONSE_END) break;
                        j++;
                    }
                    if (j < timeline->entryCount) {
                        TimelineEntry* end = &timeline->entries[j];
                        MzRubyBoss* owner = self->boss;
                        g_player->pulseFadeDuration = ((f32)end->bar * MZ_RUBY_BEATS_PER_BAR + end->beat - ((f32)owner->bar * MZ_RUBY_BEATS_PER_BAR + owner->barPosition)) * owner->beatLength;
                    }
                }
            }
        }
        // After a Cross note Sly is the active collider again and takes the queued entries.
        if (expected->note == MZ_RUBY_NOTE_CROSS) {
            ActivateSwitchedCollider(g_player);
            BindEntryQueueToObject(self->entryQueue, g_player);
            self->entryQueue = NULL;
        }
    advance:
        self->nextEntry++;
        if (self->nextEntry == self->entryCount) {
            self->nextEntry = 0;
            self->entryCount = 0;
        }
    }
}

// The dodge collider's hit-immunity test: a request is blocked while
// BUTTON_CODE_FLAG_BLOCK_REQUESTS or the pad-select hold is set, or while a Lucky Charm's save
// lasts (charmSpent, cleared when the response ends).
s32 IsMzRubyDodgeColliderImmuneToHit(MzRubyDodgeCollider* self)
{
    if (g_buttonCodeFlags & BUTTON_CODE_FLAG_BLOCK_REQUESTS) return 1;
    if (IsPadSelectFlagHeld(self->world) == 0) return self->charmSpent != 0;
    return 1;
}

// Appends an eight-byte (time, direction) entry to the collider's list of beats that
// JudgeMzRubyDodgeInput works through.
void AppendMzRubyExpectedPress(MzRubyDodgeCollider* list, const MzRubyExpectedPress* src)
{
    s32 index = list->entryCount;
    list->entryCount = index + 1;
    MzRubyExpectedPress* dst = &list->entries[index];
    *dst = *src;
}

// The dodge collider's hit handler (where agents have
// ApplyHitToAgent): takes no request (returns 0).
s32 ApplyHitToMzRubyDodgeCollider(void)
{
    return 0;
}

// GetMzRubyDodgeColliderPositionAt and GetMzRubyDodgeColliderRotationAt read their frameAnchor
// as a transform object: its parent placed at a time, its pos in the parent's frame and the
// rotation (rot) that turns the parent's.

// The dodge collider's position at a time: its position and velocity at time t: the plain
// placed-object answer, or, when it is anchored to a point on another object, that point's position
// and velocity in the other object's frame at t.
void GetMzRubyDodgeColliderPositionAt(MzRubyDodgeCollider* self, f32 t, Vec4* pos, Vec4* vel)
{
    if (self->frameAnchor == NULL) {
        GetPlacedObjectPositionAt(self, t, pos, vel);
        return;
    }
    Vec4 parentPos;
    Mat3 parentRot;
    Vec4 parentVel;
    Vec4 parentSpin;
    ComputeObjectFrameAtTime((PlacedObject*)self->frameAnchor->parent, NULL, t, &parentPos, &parentRot, &parentVel, &parentSpin);
    // The anchor point carried by the parent: rotated offset, and the spin's velocity at it.
    Vu0::Q(*pos) = Vu0::Add(Vu0::Q(parentPos), Vu0::Rotate(parentRot, Vu0::Q(self->frameAnchor->pos)));
    Vu0::Q(*vel) = Vu0::Add(Vu0::Q(parentVel), Vu0::Cross(Vu0::Q(parentSpin), Vu0::Q(self->frameAnchor->pos)));
}

// The dodge collider's rotation at a time: its rotation and spin at t seconds from now: those of a
// placed object when it has no frame anchor, otherwise the anchor object's frame at that time
// composed with the anchor's own rotation, and the object's spin.
void GetMzRubyDodgeColliderRotationAt(MzRubyDodgeCollider* self, f32 t, Mat3* rot, Vec4* spin)
{
    if (self->frameAnchor == NULL) {
        GetPlacedObjectRotationAt(self, t, rot, spin);
        return;
    }
    Mat3 parentRot;
    Vec4 parentSpin;
    ComputeObjectFrameAtTime((PlacedObject*)self->frameAnchor->parent, NULL, t, NULL, &parentRot, NULL, &parentSpin);
    MulRotationRowsIndexed(rot, parentRot, self->frameAnchor->rot);
    *spin = parentSpin;
}

// g_mzRubyMusicSyncState: Mz. Ruby's beat clock waiting for the music to reach a section.
enum MzRubyMusicSync {
    MZ_RUBY_MUSIC_IN_SYNC = 0,
    MZ_RUBY_MUSIC_REQUESTED = 1, // a section asked for (g_mzRubyPendingMusicSection)
    MZ_RUBY_MUSIC_REACHED = 2,   // the music is there: restart the clock and the pending timeline
};

// Mz. Ruby's init method: runs InitAgent, starts at 60 beats a minute with a response delay of 8
// beats, allocates the 0x400-byte table of beat-synced players, marks the world as holding a beat
// boss (beatBossLoaded) and stops the level music.
void InitMzRubyBoss(MzRubyBoss* self)
{
    InitAgent(self);
    self->tempo = 60;
    self->pendingBeatLength = 1.0f;
    self->responseDelaySeconds = 8.0f;
    self->bar = 0;
    self->beatInBar = -1;
    self->beat = -1;
    self->responseDelayBeats = 8;
    self->syncedPlayers = (BeatSyncedPlayer*)AllocateFrontMemory(0x400);
    self->world->beatBossLoaded = 1;
    StopLevelMusic();
    g_mzRubyMusicSyncState = MZ_RUBY_MUSIC_REACHED; // start the clock on the first update
    g_mzRubyPendingMusicSection = 0;
}

// Mz. Ruby's load method: loads the agent, then resolves her four note clips from
// g_mzRubyBossNoteClipIds.
void LoadMzRubyBoss(MzRubyBoss* self, void* reader)
{
    LoadAgent(self, reader);
    for (s32 i = 0; i < 4; i++) {
        self->noteClips[i] = (Animation*)ResolveAgentClip(self, g_mzRubyBossNoteClipIds[i]);
    }
}

// Mz. Ruby's start method: she becomes the world's active follower, resolves her links, creates her
// stage walker (with herself as listener) and copies the burn ring's nine anchors, finding each
// one's object by its id.
void StartMzRubyBoss(MzRubyBoss* self)
{
    StartAgent(self);
    SetWorldActiveFollower(self->world, self);
    ResolveObjectLinks(self, sizeof(g_mzRubyBossStartLinks) / sizeof(g_mzRubyBossStartLinks[0]), g_mzRubyBossStartLinks);
    StateWalker* walker = CreateStateWalker(self->walkerGraph, NULL, -1, 0);
    self->walker = walker;
    AddStateWalkerListener(walker, (PlacedObject**)self);
    self->ringAnchorCount = sizeof(g_mzRubyBossRingAnchors) / sizeof(g_mzRubyBossRingAnchors[0]);
    self->ringAnchors = (RingAnchor*)CopyToFrontMemory(sizeof(g_mzRubyBossRingAnchors), g_mzRubyBossRingAnchors);
    for (s32 i = 0; i < self->ringAnchorCount; i++) {
        RingAnchor* anchor = self->ringAnchors + i;
        anchor->obj = (PlacedObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_DESCENDANTS, anchor->objectId, self);
    }
}

// Mz. Ruby's unregister method: leaves the world's switched colliders.
void UnregisterMzRubyBoss(MzRubyBoss* self)
{
    UnregisterSwitchedCollider(self);
}

// Mz. Ruby's register method: joins the world's switched colliders.
void RegisterMzRubyBoss(MzRubyBoss* self)
{
    RegisterSwitchedCollider(self);
}

// Mz. Ruby's attack test: whether she may attack now, by her stage. Casting, she attacks once a
// note's clip is pending; in a slam stage only on a beat: a closed gate is armed
// (MZ_RUBY_SLAM_GATE_WAITING, opened by UpdateMzRubyBoss on the next beat) and an open one lets her
// attack. A note's clip pending or an open gate allows the attack; anything else refuses it.
s32 CanMzRubyBossAttackTarget(MzRubyBoss* self)
{
    s32 stage[4];
    GetStateWalkerCurrentKey(self->walker, stage);
    switch (stage[0]) {
    case MZ_RUBY_STAGE_CAST_1:
    case MZ_RUBY_STAGE_CAST_2:
    case MZ_RUBY_STAGE_CAST_3:
    case MZ_RUBY_STAGE_CAST_4:
        if (self->castClip == NULL) goto refuse;
    allow:
        return 1;
    case MZ_RUBY_STAGE_SLAM_1:
    case MZ_RUBY_STAGE_SLAM_2:
    case MZ_RUBY_STAGE_SLAM_3:
    case MZ_RUBY_STAGE_SLAM_4:
        if (self->slamGate == MZ_RUBY_SLAM_GATE_WAITING) goto refuse;
        if (self->slamGate < MZ_RUBY_SLAM_GATE_OPEN) {
            if (self->slamGate == MZ_RUBY_SLAM_GATE_CLOSED) goto arm;
            return 0;
        }
        if (self->slamGate == MZ_RUBY_SLAM_GATE_OPEN) goto allow;
        return 0;
    arm:
        self->slamGate = MZ_RUBY_SLAM_GATE_WAITING;
    }
refuse:
    return 0;
}

// Mz. Ruby's sight test: she always sees Sly.
s32 CanMzRubyBossSeeTarget(void)
{
    return 1;
}

// scale times the quadword at src, into dst (the quadword helpers' product).
static inline void StoreScaledQuadword(void* dst, f32 scale, void* src)
{
    s128 scaleBits;
    StoreFloatAsQuadword((u128*)&scaleBits, scale);
    s128 scaleQuad = scaleBits;
    s128 value;
    CopyQuadword((u128*)&value, src);
    StoreQuadword((u128*)dst, ScaleQuadword(scaleQuad, value));
}

// Mz. Ruby's burn ring: the fire texture of DrawPlayerBurnRing (0x15D) in the second strip, around
// her anchors, drawn only while she has a fade ramp (rampNode, made by a fade in or out): rows 1
// and 2 are scaled by its level (squared, then plain), so the flames shrink as she fades
// [inference: she vanishes in fire after a hit, to reappear at her next place]. The block's
// defaults are built once, as a function-local static with a brace initializer
// (include/ring_params.h), and copied for each draw. DrawMzRubyBoss queues it as a deferred
// request's callback while she is hurt, the agent the request's argument.
void DrawMzRubyBossBurnRing(DeferredRequest* request)
{
    MzRubyBoss* agent = request->mzRuby;
    static RingParams defaults = {
        1, 10.0f, 0.25f,
        {
            { { 0.0f, 0.0f, 0.0f }, 0.0f, 100.0f, RingColor(0x80FFFFFF) },
            { { 0.0f, 0.5f, 0.0f }, 0.0f, 50.0f, RingColor(0x80FFFFFF) },
            { { 500.0f, 1.0f, 0.0f }, 1.0f, -100.0f, RingColor(0x80FFFFFF) },
        },
    };
    if (agent->rampNode != NULL) {
        RingParams params = defaults;
        params.textures[0] = NULL;
        params.textures[1] = FindAnimRecord(0x15D);
        f32 level = agent->rampNode->level;
        StoreScaledQuadword(&params.rows[1].shape, level * level, &params.rows[1].shape);
        StoreScaledQuadword(&params.rows[2].shape, agent->rampNode->level, &params.rows[2].shape);
        DrawAngleSortedRing(&agent->worldPos, 7, (Point2*)g_ringSevenPoints, agent->ringAnchorCount, agent->ringAnchors, &params, request);
    }
}

// The data after the guard of DrawMzRubyBossBurnRing's static.
// Mz. Ruby's beat clock's wait for the music (MzRubyMusicSync).
s32 g_mzRubyMusicSyncState = 0;
s32 g_mzRubyPendingMusicSection = 0;
s32 g_mzRubyUnusedWords[4] = { 1, 2, 0, 0 };   // unread
// Mz. Ruby's transform method: while hurt she builds her own placed-object transform with its inner
// fade cleared and applies that, otherwise it applies the one given.
void ApplyMzRubyBossTransform(MzRubyBoss* self, Camera* cam, ScaledTransform* xf)
{
    ScaledTransform own;
    ScaledTransform* applied = xf;
    if (self->state == AGENT_STATE_HURT) {
        BuildPlacedObjectTransform(self, xf, &own);
        own.innerFade = 0.0f;
        applied = &own;
    }
    ApplyPlacedObjectTransform(self, cam, applied);
}

// Mz. Ruby's draw method: draws the agent, and while hurt also queues a deferred request (the
// translucent group, sorted by its distance along the camera's view) that draws her burn ring.
void DrawMzRubyBoss(MzRubyBoss* self, Camera* cam, ScaledTransform* matrix)
{
    DrawAgent(self, cam, matrix);
    if (self->state == AGENT_STATE_HURT) {
        DeferredRequest request;
        FillMemory(&request, 0, sizeof(request));
        f32 depth = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(cam->position)), Vu0::Q(cam->rotation)));
        request.group = DRAW_GROUP_TRANSLUCENT;
        request.depth = depth;
        request.mzRuby = self;
        request.callback = DrawMzRubyBossBurnRing;
        QueueDeferredRequest(&request);
    }
}

// Mz. Ruby's leave-state method: runs LeaveAgentState; leaving an attack or a hit closes the slam
// gate, and a hit in a slam stage moves her on to the
// stage after it (MZ_RUBY_STAGE_AFTER_HIT_1 to 3).
void LeaveMzRubyBossState(MzRubyBoss* self, s32 mode)
{
    s32 stage;
    s32 nextStage;
    LeaveAgentState(self, mode);
    s32 state = self->state;
    if (state != AGENT_STATE_ATTACK) {
        if (state != AGENT_STATE_HURT) {
            return;
        }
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
    } else {
        self->slamGate = MZ_RUBY_SLAM_GATE_CLOSED;
    }
}

// The script built-in DecrementScriptMzRubyBossGauge calls it: lowers the gauge bar's count, sets
// the boss's hits left to 2 and snaps the bar's fill to its target. [inference: a restart after
// the first round (the fight's checkpoint) starts her one hit down, with the meter shown so at
// once: two hurt states (HandleAgentObjectEvent counts hitsLeft down) and then her defeat.]
void DecrementMzRubyBossGauge(MzRubyBoss* self)
{
    DecrementGaugeCount(&g_gaugeBarElement);
    self->hitsLeft = 2;
    g_gaugeBarElement.fill = g_gaugeBarElement.fillTarget;
}

// Mz. Ruby's enter-state method: she enters a state: an attack in a cast stage plays the pending
// note's clip; a hit or her defeat lowers her power meter (defeat also marks the boss beaten and
// saves); then the base agent state is entered and, for an attack, idling or facing, the state
// player's start time and speed follow her beat clock by stage.
void EnterMzRubyBossState(MzRubyBoss* self, s32 evt, Animation* clip)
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
        DecrementGaugeCount(&g_gaugeBarElement);
        break;
    case AGENT_STATE_DEFEATED:
        DecrementGaugeCount(&g_gaugeBarElement);
        MarkBossBeaten(MZ_RUBY_EPISODE);
        StartMemoryCardSave(&g_memoryCard);
        break;
    }
    EnterAgentState(self, evt, clip);
    switch (self->state) {
    case AGENT_STATE_ATTACK: {
        // A slam's clip spans the slam's beats: two in the first round, a bar in the others.
        GetStateWalkerCurrentKey(self->walker, &slamStage);
        f32 startTime;
        switch (slamStage) {
        case MZ_RUBY_STAGE_SLAM_1:
            startTime = 0.083333336f; // 1/12 s
            self->statePlayer->speed = self->statePlayer->anim->length / (self->beatLength + self->beatLength);
            break;
        case MZ_RUBY_STAGE_SLAM_2:
        case MZ_RUBY_STAGE_SLAM_3:
        case MZ_RUBY_STAGE_SLAM_4:
            startTime = 0.083333336f;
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
        // The idle clip loops once a bar, every two beats in the intro and the first round
        // (INTRO, CAST_1, SLAM_1), and starts at her place in the bar.
        s32 beatsPerLoop = 4;
        GetStateWalkerCurrentKey(self->walker, &loopStage);
        if (loopStage < MZ_RUBY_STAGE_AFTER_HIT_1) {
            if (loopStage >= MZ_RUBY_STAGE_INTRO) beatsPerLoop = 2;
        }
        AddMzRubyBossSyncedPlayer(self, self->statePlayer, beatsPerLoop);
        if (beatsPerLoop == 2) self->statePlayer->time = self->statePlayer->anim->length * (self->barPosition / (f32)beatsPerLoop);
        else self->statePlayer->time = self->statePlayer->anim->length * (self->barPosition / (f32)beatsPerLoop);
        break;
    }
    case AGENT_STATE_DEFEATED:
    case AGENT_STATE_HURT:
        self->contactsDisabled = 0;
        break;
    }
}

// A note of the timeline (MZ_RUBY_TIMELINE_NOTE): the note and its clip become Mz. Ruby's cast,
// the time is noted, and the beat it must be answered on (four per bar, after her response delay)
// is queued with the note on the dodge collider.
void ScheduleMzRubyBossNote(MzRubyBoss* self, TimelineEntry* e)
{
    s32 note = e->value;
    MzRubyExpectedPress expected;
    Animation* clip;
    if (note == 1) {
        clip = self->noteClips[1];
    } else {
        clip = self->noteClips[0];
    }
    clip = self->noteClips[note];
    self->castNote = note;
    self->castClip = clip;
    self->castTime = g_gameClock.time;
    expected.note = note;
    expected.beat = (f32)e->bar * MZ_RUBY_BEATS_PER_BAR + e->beat + (f32)self->responseDelayBeats;
    AppendMzRubyExpectedPress(self->dodgeCollider, &expected);
}

// Mz. Ruby's notification handler: her notifications. Her cast clip's throw event launches the note
// from its pool toward the dodge collider's target for it, with a speed that arrives as Sly's
// answer is judged; an ended player is dropped from her beat-synced list; a stage change picks the
// music's section (0 to 10) for the level music's parameter 0. Then the agent's own handling runs.
void HandleMzRubyBossNotification(MzRubyBoss* self, s32 kind, ObjectNotice* rec)
{
    Vec4 launchPos;
    Mat3 launchRot;
    Mat3 targetRot;
    Vec4 targetPos;
    s32 key;
    s32 section;

    switch (kind) {
    // Her cast reaches the throw: launch the note so that it reaches its target on Sly's beat.
    case OBJECT_NOTIFY_ANIMATION_MARKER:
        if (rec->player == self->statePlayer && rec->code == ANIMATION_MARKER_FIRE_PROJECTILE) {
            ObjectPool* pool = self->notePools[self->castNote];
            ChooseObjectPoolItem(pool);
            ObjectPoolLaunch* launch = &pool->launch;
            // Seconds until the end of the answer's timing window (its beat plus half the window),
            // when JudgeMzRubyDodgeInput counts a miss.
            f32 halfBeat = self->beatLength * 0.5f;
            f32 flightTime = self->responseDelaySeconds + self->castTime - g_gameClock.time + self->dodgeCollider->timingWindowBeats * halfBeat;
            // A straight shot (class 0x3D) [inference: the same two speeds Carmelita gives one it launches
            // straight at a point over a flight time (class 0x3D)].
            SteeredShot* note = (SteeredShot*)pool->chosenObject;
            TransformObject* target = self->dodgeCollider->noteTargets[self->castNote];
            GetObjectPoolLaunchTransform(launch, &launchPos, &launchRot, NULL);
            // Where the target will be when the note arrives.
            ComputeObjectFrameAtTime((PlacedObject*)target->parent, NULL, flightTime, &targetPos, &targetRot, NULL, NULL);
            Vu0::Q(pool->target.point) = Vu0::Add(Vu0::Q(targetPos), Vu0::Rotate(targetRot, Vu0::Q(target->pos)));
            f32 speed = Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vu0::Q(launchPos), Vu0::Q(pool->target.point)))) / flightTime;
            note->initialSpeed = speed;
            note->glideSpeed = speed;
            launch->lifetime = flightTime * 1.25f;
            LaunchChosenPoolObject(pool, 1);
            return;
        }
        break;
    // A beat-synced animation player ended: drop it from the list.
    case OBJECT_NOTIFY_ANIMATION_STOPPED: {
        s32 i;
        for (i = 0; i < self->syncedPlayerCount; i++) {
            if ((void*)self->syncedPlayers[i].player == (void*)rec) {
                break;
            }
        }
        if (i < self->syncedPlayerCount) {
            RemoveMzRubyBossSyncedPlayer(self, (AnimationPlayer*)rec);
        }
        break;
    }
    // Her stage changed: switch the music to that stage's section.
    case OBJECT_NOTIFY_WALKER_EDGE_STARTED:
        if ((void*)rec == self->walker) {
            GetStateWalkerCurrentKey((StateWalker*)rec, &key);
            switch (key) {
            case MZ_RUBY_STAGE_INTRO: section = 0; break;
            case MZ_RUBY_STAGE_CAST_1: section = 1; break;
            case MZ_RUBY_STAGE_SLAM_1: section = 2; break;
            case MZ_RUBY_STAGE_AFTER_HIT_1: section = 3; break;
            case MZ_RUBY_STAGE_CAST_2: section = 4; break;
            case MZ_RUBY_STAGE_SLAM_2:
            case MZ_RUBY_STAGE_AFTER_HIT_2: section = 5; break;
            case MZ_RUBY_STAGE_CAST_3: section = 6; break;
            case MZ_RUBY_STAGE_SLAM_3:
            case MZ_RUBY_STAGE_AFTER_HIT_3: section = 7; break;
            case MZ_RUBY_STAGE_CAST_4: section = 8; break;
            case MZ_RUBY_STAGE_SLAM_4: section = 9; break;
            case MZ_RUBY_STAGE_DEFEATED: section = 10; break;
            }
            if (section != GetMusicParam(MUSIC_PARAM_WANTED_SECTION)) {
                g_mzRubyPendingMusicSection = section;
                g_mzRubyMusicSyncState = MZ_RUBY_MUSIC_REQUESTED;
                SetMusicParam(MUSIC_PARAM_WANTED_SECTION, section);
            }
        }
        break;
    }
    HandleAgentNotification(self, kind, rec);
}

// Sets each beat-synced player's speed so its animation reaches its next beat division exactly at
// the next beat time (one more full length when that point has already passed).
void SyncMzRubyBossPlayersToBeat(MzRubyBoss* self)
{
    f32 timeToBeat = self->nextBeatTime - g_gameTime;
    for (s32 i = 0; i < self->syncedPlayerCount; i++) {
        BeatSyncedPlayer* synced = &self->syncedPlayers[i];
        AnimationPlayer* player = synced->player;
        f32 len = player->anim->length;
        f32 start = player->time;
        f32 target = len / (f32)synced->beats * (f32)((self->beat + 1) % synced->beats);
        if (target <= start)
            target += len;
        player->speed = (target - start) / timeToBeat;
    }
}

// Mz. Ruby's update method: her per-frame tempo after the agent update: keeps the beat clock
// (beats, bars of four, new beat length at the bar end), restarts it with the pending timeline once
// the music reaches the section asked for, runs the timeline's due entries and queues
// SyncMzRubyBossPlayersToBeat.
void UpdateMzRubyBoss(MzRubyBoss* self, f32 dt)
{
    MzRubyTimeline* pending;
    s32 stage;

    UpdateAgent(self, dt);
    // The music has reached the section: restart the beat clock and the pending timeline with it.
    if (g_mzRubyMusicSyncState == MZ_RUBY_MUSIC_REACHED) {
        if (self->beatLength != self->pendingBeatLength) {
            self->beatLength = self->pendingBeatLength;
            self->responseDelaySeconds = self->pendingBeatLength * (f32)self->responseDelayBeats;
        }
        pending = self->pendingTimeline;
        self->nextBeatTime = g_gameClock.time + self->beatLength;
        self->lastBeatTime = g_gameClock.time;
        self->bar = 0;
        self->beatInBar = 0;
        self->beat = 0;
        if (pending != NULL) {
            self->pendingTimeline = NULL;
            self->timeline = pending;
            RestartMzRubyTimeline(pending);
        }
        g_mzRubyMusicSyncState = MZ_RUBY_MUSIC_IN_SYNC;
    }
    // A beat passed: count it (bars of four, taking a new tempo at the bar's end) and open the
    // slam gate on the beat after it was armed.
    if (self->nextBeatTime <= g_gameClock.time) {
        s32 beat = self->beat + 1;
        s32 beatInBar = self->beatInBar + 1;
        self->lastBeatTime = self->nextBeatTime;
        self->beat = beat;
        self->beatInBar = beatInBar;
        if (beatInBar >= 4) {
            self->beatInBar = 0;
            self->bar = self->bar + 1;
            if (self->beatLength != self->pendingBeatLength) {
                self->beatLength = self->pendingBeatLength;
                self->responseDelaySeconds = self->pendingBeatLength * (f32)self->responseDelayBeats;
            }
        }
        if (self->slamGate == MZ_RUBY_SLAM_GATE_WAITING) {
            GetStateWalkerCurrentKey(self->walker, &stage);
            // In a slam stage.
            if (stage == MZ_RUBY_STAGE_SLAM_2 || (stage < MZ_RUBY_STAGE_AFTER_HIT_2 ? stage == MZ_RUBY_STAGE_SLAM_1 : (stage == MZ_RUBY_STAGE_SLAM_3 || stage == MZ_RUBY_STAGE_SLAM_4))) self->slamGate = MZ_RUBY_SLAM_GATE_OPEN;
        }
        self->nextBeatTime = self->nextBeatTime + self->beatLength;
    }
    self->barPosition = (f32)self->beatInBar + (g_gameClock.time - self->lastBeatTime) / self->beatLength;
    if (self->timeline != NULL) RunDueMzRubyTimelineEntries(self->timeline);
    // Wait for the music to report the section asked for before restarting the clock.
    if (g_mzRubyMusicSyncState == MZ_RUBY_MUSIC_REQUESTED) {
        ReadBackMusicParam(MUSIC_PARAM_PLAYING_SECTION, 0);
        if (GetMusicParam(MUSIC_PARAM_PLAYING_SECTION) == g_mzRubyPendingMusicSection) g_mzRubyMusicSyncState = MZ_RUBY_MUSIC_REACHED;
    }
    AppendQueuedCall(self->world, (void*)SyncMzRubyBossPlayersToBeat, self, 0, 0);
}

// Mz. Ruby's screen-element method: shows her power meter while she is in a slam stage
// (MZ_RUBY_STAGE_SLAM_1 to 4) and the menus and fade are clear, else hides it.
void ShowMzRubyBossGauge(MzRubyBoss* self)
{
    s32 stage;
    GetStateWalkerCurrentKey(self->walker, &stage);
    s32 shown = 0;
    // In a slam stage.
    if (stage == MZ_RUBY_STAGE_SLAM_2 || (stage < MZ_RUBY_STAGE_AFTER_HIT_2 ? stage == MZ_RUBY_STAGE_SLAM_1 : (stage == MZ_RUBY_STAGE_SLAM_3 || stage == MZ_RUBY_STAGE_SLAM_4))) {
        shown = AreMenusAndFadeClear();
    }
    if (shown) g_gaugeBarElement.vt->show(&g_gaugeBarElement);
    else g_gaugeBarElement.vt->hide(&g_gaugeBarElement);
}

// Mz. Ruby's goal update: chasing or facing Sly she heads for her face object (or stays where she
// is without one); otherwise the agent's usual goal.
void UpdateMzRubyBossGoal(MzRubyBoss* self, s32 flag)
{
    Vec4 goal;
    switch (self->state) {
    case AGENT_STATE_CHASE:
    case AGENT_STATE_FACE_TARGET: {
        BaseObject* faceObject = self->faceObject;
        if (faceObject != NULL) {
            GetObjectWorldPosition(faceObject, &goal);
            SetAgentGoalPoint(self, &goal);
        } else {
            SetAgentGoalPoint(self, &self->worldPos);
        }
        return;
    }
    }
    UpdateAgentGoal(self, flag);
}

// Mz. Ruby's state update: her per-frame facing by her stage: in a cast stage she faces the active
// collider; in the intro and after a hit (facing or attacking) the way her face object points; in
// a slam stage (facing or attacking) away from the collider [inference: her tail toward Sly for the
// slam]. Otherwise it runs the generic agent state update.
void UpdateMzRubyBossState(MzRubyBoss* self)
{
    Vec4 diff;
    Mat3 rotation;
    s32 stage;
    SwitchedCollider* collider;
    f32 dirY;
    f32 dirX;
    GetStateWalkerCurrentKey(self->walker, &stage);
    switch (stage) {
    case MZ_RUBY_STAGE_CAST_1:
    case MZ_RUBY_STAGE_CAST_2:
    case MZ_RUBY_STAGE_CAST_3:
    case MZ_RUBY_STAGE_CAST_4:
        // Face the active collider.
        collider = (SwitchedCollider*)GetActiveSwitchedCollider();
        Vu0::Q(diff) = Vu0::Sub(Vu0::Q(collider->worldPos), Vu0::Q(self->worldPos));
        dirY = diff.y;
        dirX = diff.x;
        break;
    case MZ_RUBY_STAGE_INTRO:
    case MZ_RUBY_STAGE_AFTER_HIT_1:
    case MZ_RUBY_STAGE_AFTER_HIT_2:
    case MZ_RUBY_STAGE_AFTER_HIT_3:
        // Face the way the face object points.
        if (self->state <= AGENT_STATE_ATTACK) {
            if (self->state >= AGENT_STATE_FACE_TARGET) {
                if (self->faceObject != NULL) {
                    GetObjectWorldRotation(self->faceObject, &rotation);
                    dirY = rotation.r[0].y;
                    dirX = rotation.r[0].x;
                    break;
                }
            }
        }
        goto noFacingRule;
    case MZ_RUBY_STAGE_SLAM_1:
    case MZ_RUBY_STAGE_SLAM_2:
    case MZ_RUBY_STAGE_SLAM_3:
    case MZ_RUBY_STAGE_SLAM_4:
        // Face away from the active collider.
        if (self->state <= AGENT_STATE_ATTACK) {
            if (self->state >= AGENT_STATE_FACE_TARGET) {
                collider = (SwitchedCollider*)GetActiveSwitchedCollider();
                Vu0::Q(diff) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(collider->worldPos));
                dirY = diff.y;
                dirX = diff.x;
                break;
            }
        }
        goto noFacingRule;
    default:
        goto noFacingRule;
    }
    SetAgentFacingAngles(self, ArctangentOfRatio(dirY, dirX), 0.0f);
    return;
noFacingRule:
    UpdateAgentState(self);
}

// Sets the timeline the boss starts on the next restart of its beat clock (a script built-in).
void SetMzRubyBossPendingTimeline(MzRubyBoss* self, MzRubyTimeline* value)
{
    self->pendingTimeline = value;
}

// Ends the timeline the boss holds and forgets it (a script built-in calls it).
void EndMzRubyBossTimeline(MzRubyBoss* self)
{
    EndMzRubyTimeline(self->timeline);
    self->timeline = NULL;
}

// Sets the tempo in beats a minute and the beat length in seconds (60 / tempo); a script built-in
// calls it.
void SetMzRubyBossTempo(MzRubyBoss* self, s32 v)
{
    self->tempo = v;
    self->pendingBeatLength = 60.0f / (f32)v;
}

// Sets the span in beats and, from the beat length, in seconds (a script built-in calls it).
void SetMzRubyBossResponseDelay(MzRubyBoss* self, s32 v)
{
    self->responseDelayBeats = v;
    self->responseDelaySeconds = self->beatLength * (f32)v;
}

// Appends a tempo entry (animation player, beats per cycle) to the boss's array and registers the
// player's record callback; her enter-state method and a script built-in call it.
void AddMzRubyBossSyncedPlayer(MzRubyBoss* self, AnimationPlayer* player, s32 beats)
{
    BeatSyncedPlayer* entry = &self->syncedPlayers[self->syncedPlayerCount++];
    entry->beats = beats;
    entry->player = player;
    AddAnimationPlayerRecordCallback(player, (PlacedObject**)self);
}

// Removes the tempo entry whose animation player is key from the boss's array, shifting the rest
// down.
void RemoveMzRubyBossSyncedPlayer(MzRubyBoss* self, AnimationPlayer* key)
{
    s32 index = 0;
    if (self->syncedPlayerCount > 0) {
        // Find the entry; give up when the player is not in the array.
        BeatSyncedPlayer* cursor = self->syncedPlayers;
        while (cursor->player != key) {
            index++;
            if (index >= self->syncedPlayerCount)
                return;
            cursor++;
        }
        // Close the gap with the entries after it.
        if (index < self->syncedPlayerCount) {
            BeatSyncedPlayer* entry = self->syncedPlayers + index;
            CopyMemory(entry, entry + 1, (self->syncedPlayerCount - index - 1) * sizeof(BeatSyncedPlayer));
            self->syncedPlayerCount = self->syncedPlayerCount - 1;
        }
    }
}

// The modes the timeline sets on the call and response glyphs (setMode).
enum
{
    MZ_RUBY_GLYPH_HIDDEN = 0,
    MZ_RUBY_GLYPH_SHOWN = 2,
};
#define MZ_RUBY_TIMELINE_CAPACITY 0xC0 // entries

// The timeline's init method: base init, then allocates room for its 0xC0 entries.
void InitMzRubyTimeline(MzRubyTimeline* self)
{
    InitObject(self);
    self->entries = (TimelineEntry*)AllocateFrontMemory(MZ_RUBY_TIMELINE_CAPACITY * sizeof(TimelineEntry));
}

// The timeline's start method: starts the object and finds Mz. Ruby (class 0x13) in the level.
void StartMzRubyTimeline(MzRubyTimeline* self)
{
    StartObject(self);
    self->boss = (MzRubyBoss*)FindFirstObjectOfClass(self->world, OBJECT_SEARCH_WORLD, CLASS_MZ_RUBY_BOSS, NULL);
}

// Rewinds the timeline: the first entry next, her current bar as the bar offset, and raises script
// event 0x1A.
void RestartMzRubyTimeline(MzRubyTimeline* self)
{
    self->nextEntry = 0;
    self->barOffset = self->boss->bar;
    TriggerScriptEvent(self, SCRIPT_EVENT_TIMELINE_RESTART, 0, NULL);
}

// Ends the timeline: raises script event 0x1C, ends the call and, when a dodge collider is linked,
// the response.
void EndMzRubyTimeline(MzRubyTimeline* self)
{
    TimelineEntry entry;
    TriggerScriptEvent(self, SCRIPT_EVENT_TIMELINE_END, 0, NULL);
    entry.kind = MZ_RUBY_TIMELINE_CALL_END;
    RunMzRubyTimelineEntry(self, &entry);
    if (self->boss->dodgeCollider) {
        entry.kind = MZ_RUBY_TIMELINE_RESPONSE_END;
        RunMzRubyTimelineEntry(self, &entry);
    }
}

// Runs every timeline entry that is due, in order: one is due once Mz. Ruby's bar (and, on the
// same bar, her position within it) has reached the entry's bar plus the offset.
void RunDueMzRubyTimelineEntries(MzRubyTimeline* self)
{
    TimelineEntry* entry;
    s32 dueBar;
    while (self->nextEntry < self->entryCount && (entry = self->Cur(), dueBar = entry->bar + self->barOffset, !(self->boss->bar < dueBar))) {
        // On the entry's own bar, wait for its beat.
        if (dueBar == self->boss->bar && self->boss->barPosition < entry->beat) return;
        RunMzRubyTimelineEntry(self, entry);
        self->nextEntry++;
    }
}

// Runs one entry of Mz. Ruby's timeline by its kind (MzRubyTimelineEntryKind): a note is scheduled,
// a script event 0x1B raised with the entry's value, the response window opened or closed on the
// dodge collider (with its glyph and a sound when it opens), or the call shown or hidden (with its
// glyph and a lower-pitched sound).
void RunMzRubyTimelineEntry(MzRubyTimeline* self, TimelineEntry* entry)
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
        g_mzRubyResponseGlyphElement.vt->setMode(&g_mzRubyResponseGlyphElement, MZ_RUBY_GLYPH_SHOWN);
        ResetPadStepRepeat(&g_padRecord);
        StartSoundEffect(MZ_RUBY_SOUND_PHRASE_CUE, NULL, NULL, NULL, 80000.0f, 70000.0f, 1.5f, 0.5f, 0.0f, NULL, NULL);
        break;
    case MZ_RUBY_TIMELINE_RESPONSE_END:
        self->boss->dodgeCollider->judging = 0;
        self->boss->dodgeCollider->charmSpent = 0;
        g_mzRubyResponseGlyphElement.vt->setMode(&g_mzRubyResponseGlyphElement, MZ_RUBY_GLYPH_HIDDEN);
        break;
    case MZ_RUBY_TIMELINE_CALL_START:
        self->boss->callShown = 1;
        g_mzRubyCallGlyphElement.vt->setMode(&g_mzRubyCallGlyphElement, MZ_RUBY_GLYPH_SHOWN);
        StartSoundEffect(MZ_RUBY_SOUND_PHRASE_CUE, NULL, NULL, NULL, 80000.0f, 70000.0f, 1.5f, -0.25f, 0.0f, NULL, NULL);
        break;
    case MZ_RUBY_TIMELINE_CALL_END:
        self->boss->callShown = 0;
        g_mzRubyCallGlyphElement.vt->setMode(&g_mzRubyCallGlyphElement, MZ_RUBY_GLYPH_HIDDEN);
        break;
    }
}

// Adds a 16-byte entry (kind, bar, beat) to the timeline and returns it; at the limit of 0xC0
// entries it returns a dummy entry.
TimelineEntry* AppendMzRubyTimelineEntry(MzRubyTimeline* self, s32 kind, s32 bar, f32 beat)
{
    if (self->entryCount >= MZ_RUBY_TIMELINE_CAPACITY) return &g_mzRubySpareTimelineEntry;
    TimelineEntry* entry = &self->entries[self->entryCount];
    self->entryCount = self->entryCount + 1;
    FillMemory(entry, 0, sizeof(TimelineEntry));
    entry->kind = kind;
    entry->bar = bar;
    entry->beat = beat;
    return entry;
}

// Adds a timeline entry of kind 0 at the given bar and beat with a value (a script built-in calls
// it).
void AppendMzRubyTimelineNote(MzRubyTimeline* self, s32 bar, f32 beat, s32 value)
{
    AppendMzRubyTimelineEntry(self, MZ_RUBY_TIMELINE_NOTE, bar, beat)->value = value;
}

// Adds a timeline entry of kind 1 at the given bar and beat with a value.
void AppendMzRubyTimelineScriptEvent(MzRubyTimeline* self, s32 bar, f32 beat, s32 value)
{
    AppendMzRubyTimelineEntry(self, MZ_RUBY_TIMELINE_SCRIPT_EVENT, bar, beat)->value = value;
}

// Adds a timeline entry of kind 2 at the given bar and beat.
void AppendMzRubyTimelineResponseStart(MzRubyTimeline* self, s32 bar, f32 beat)
{
    AppendMzRubyTimelineEntry(self, MZ_RUBY_TIMELINE_RESPONSE_START, bar, beat);
}

// Adds a timeline entry of kind 3 at the given bar and beat.
void AppendMzRubyTimelineResponseEnd(MzRubyTimeline* self, s32 bar, f32 beat)
{
    AppendMzRubyTimelineEntry(self, MZ_RUBY_TIMELINE_RESPONSE_END, bar, beat);
}

// Adds a timeline entry of kind 4 at the given bar and beat.
void AppendMzRubyTimelineCallStart(MzRubyTimeline* self, s32 bar, f32 beat)
{
    AppendMzRubyTimelineEntry(self, MZ_RUBY_TIMELINE_CALL_START, bar, beat);
}

// Adds a timeline entry of kind 5 at the given bar and beat.
void AppendMzRubyTimelineCallEnd(MzRubyTimeline* self, s32 bar, f32 beat)
{
    AppendMzRubyTimelineEntry(self, MZ_RUBY_TIMELINE_CALL_END, bar, beat);
}
