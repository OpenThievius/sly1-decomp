// SPDX-License-Identifier: CC0-1.0
// The source file from 0x1E88D0 to 0x1F2758, built whole (config/us/files.tsv): it starts where
// arc_element.cpp's _GLOBAL_$I$ ends and ends with its own (ConstructWarpTextStyleGlobalsAtStartup, in retail's constructor
// list g_constructorList). Its .rodata runs 0x24E600-0x24E840 and its .data 0x275B60-0x276680, which ends
// with a build stamp no code reads; the C library's state record after it is
// src/lib/library_state.c's (that file says why). Its name is ours, after its largest family, the
// warp page and menu, whose text styles its static initialiser builds. That is about a fifth of
// its code: it also holds Sir Raleigh, the element stack, the world's update, the math
// helpers, Mz. Ruby with her beat presses and timelines, the VIF writer, the attached set
// and the screen fade.
#include "common.h"
#include "flag_table.h"
#include "assist_controller.h"
#include "agent_state.h"
#include "boss_stage.h"
#include "hit_kind.h"
#include "player_state.h"
#include "button_code.h"
#include "pause_menu_page.h"
#include "asm_functions.h"
#include "scaled_transform.h"
#include "switched_collider.h"
#include "list_iter.h"
#include "fpu.h"
#include "world.h"
#include "warp_page.h"
#include "screen_element.h"
#include "globals.h"
#include "shapes.h"
#include "object_link.h"
#include "hit_request.h"
#include "game_clock.h"
#include "pad_record.h"
#include "memory_card.h"
#include "mz_ruby_timeline.h"
#include "value_list_object.h"
#include "state_reset_object.h"
#include "attached_set.h"
#include "packet_writer.h"
#include "sound_level.h"
#include "screen_fade.h"
#include "transform_object.h"
#include "oscillator.h"
#include "object_pool.h"
#include "camera.h"
#include "game_progress.h"
#include "guard_squad.h"
#include "attachment.h"
#include "animation.h"
#include "ramp_profile.h"
#include "mul_rotation.h"
#include "vu0.h"
#include "ring_params.h"
#include "deferred_request.h"
#include "asm_func.h"
#include "vu0.h"
#include "object_finder.h"
#include "layout_builder.h"
#include "font_frame.h"
#include "plane_node.h"
#include "functions/anim_record.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/colored_triangle_set.h"
#include "functions/cone_guard.h"
#include "functions/disc_access.h"
#include "functions/display.h"
#include "functions/effect_spawner.h"
#include "functions/entry_queue.h"
#include "functions/flagged_object.h"
#include "functions/game_clock.h"
#include "functions/group_marker.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/memory_card.h"
#include "functions/object_pool.h"
#include "functions/on_off_object.h"
#include "functions/pad_input.h"
#include "functions/pair_controller.h"
#include "functions/path_follower.h"
#include "functions/player.h"
#include "functions/pose_source.h"
#include "functions/screen_element.h"
#include "functions/script_machine.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/turning_collider.h"
#include "functions/world_contacts.h"
#include "functions/zone_collider.h"
#include "functions/agent.h"
#include "functions/font.h"
#include "functions/pooled_object.h"
#include "functions/buffered_stream.h"
#include "functions/game_progress.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/random.h"
#include "functions/switched_collider.h"
#include "functions/world.h"
#include "functions/warp_menu.h"
#include "double_bits.h"
#include "gs_registers.h"

// An object Mz. Ruby finds by id at its start (StartMzRubyBoss copies g_mzRubyBossObjectRefs to
// 0xC9C and fills each obj), and the scale of the ring drawn around it (a RingAnchor of
// DrawAngleSortedRing).
struct TempoObjectRef { s32 id; f32 ringScale; BaseObject* obj; };

// What ComputeSinCos writes for ComputePolarOffset.
struct SinCos { f32 sine; f32 cosine; };

// The message (kind 11) HandleAttachedSetNotification sends the object it detaches.
struct DetachMsg { AttachedSet* self; Collider* obj; };

// The message (kind 0x16) SetStateAndNotify sends with a state change: the old and new states.
struct StateChangeMsg {
    void* self;
    s32 old;
    s32 cur;
};

// A FadeRequest moved as a 16-byte unaligned block and its last word.
struct FadeRequestBlock {
    QuadP pair;
    s32 mid;
};

// The sounds MoveWarpCursor plays: the cursor moved, or it could not.
enum WarpCursorSound { WARP_SOUND_MOVE = 0x79, WARP_SOUND_REFUSE = 0x7B };

// A point of the fan DrawColoredCircle draws: its colour and, at 0x10, its position.
struct FanPoint { s32 k; s32 pad[3]; f32 x; f32 y; };

// The type HandleAttachedSetNotification calls an attached object's contact slot as.
typedef void (*AttachNotifyFn)(void* self, void* arg);

// Other files' data.
extern FlagTable g_flagTable;   // flagged_object.cpp defines it as two byte arrays: retail's two labels
extern s32 g_displayMode;
extern s32 D_002701B8;
extern u32* g_memoryChecksumCursor;
extern s32 g_memoryChecksumRemaining;
extern u32 g_memoryChecksumValue;
extern u8 g_memoryChecksumEnd[];
extern u32 g_crc32Table[];
extern s32 g_worldLoadRequest;
extern void* g_stateResetGroupMethods[6];
extern ColoredTriangleSet* g_coloredTriangleSet;
extern u8 g_packetWriterVtable[];
extern u8 g_mzRubySpareTimelineEntry[];
extern s32 g_previousEpisodeIndex;
extern f32 g_ringSevenPoints[14];

// The float constants of the angle and boss code.
#define PI 3.1415927f
#define TWO_PI 6.2831855f
#define FLOAT_MAX 3.4028235e+38f

// The background memory checksum (StepMemoryChecksum): each pass starts one word past 0x100000,
// where the executable is loaded, and takes this many words a frame.
#define MEMORY_CHECKSUM_START ((u32*)0x100004)
#define MEMORY_CHECKSUM_WORDS_PER_FRAME 32

// This file's data its C does not define (INCLUDE_DATA).
extern s32 g_mzRubyPendingMusicSection;
extern f32 g_warpLabelFontScale[];  // three floats; the first sizes the warp map's level labels

// The data from g_mzRubyMusicSyncState on is defined after DrawMzRubyBossHurtRing, whose static's
// guard (D_00275DB4) retail's .data has before it: the compiler writes a guard out with its
// function. Declared here for the functions above that.
extern s32 g_mzRubyMusicSyncState;

extern "C" f32 FloatRemainder(f32 x, f32 y);
extern "C" f32 Logarithm(f32 x);
extern "C" double AddDoubles(double a, double b);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
extern "C" f32 Arccosine(f32 x);
extern "C" f32 Sine(f32 x);
extern "C" f32 Cosine(f32 x);
extern "C" f32 Tangent(f32 x);
PlacedObject* FindNearestRaleighPlatform(void* a, void* b);
void SetPauseMenuLayerPage(PauseMenu* self, s32 idx, s32 value);
void UpdateColliderBounds(Collider* self);

struct Crc32 {
    static u32 Step(u32 h, u8 b) { return g_crc32Table[(h ^ b) & 0xFF] ^ (h >> 8); }
};

// An object of the world's lists at 0x78, 0x1B70 and 0x1C30 as UpdateWorldStepLists walks them: the
// slot at 0x7C of the first list's objects is called with the frame time.
struct ListedObject;
struct ListedObjectVt {
    u8 pad0[0x7C];
    void (*update)(ListedObject*, s32, f32);
};
struct ListedObject { ListedObjectVt* vtbl; };

struct BeginNodeWalk {
    static void Of(ListFrame* it, ObjectList* list)
    {
        it->list = list;
        it->link = (u8*)list;
        it->offset = list->offset;
        ListFrame* prev = g_activeListFrames;
        g_activeListFrames = it;
        it->prev = prev;
    }
};

struct NextNode {
    static ListedObject* Of(ListFrame* it)
    {
        ListedObject* obj = *(ListedObject**)it->link;
        it->link = (u8*)obj + it->offset;
        return obj;
    }
};

struct EndNodeWalk {
    static void Of(ListFrame* it) { g_activeListFrames = it->prev; }
};

struct BeginByteWalk {
    static void Of(ListFrame* it, ObjectList* list)
    {
        it->list = list;
        it->link = (u8*)list;
        it->offset = list->offset;
        it->prev = g_activeListFrames;
        g_activeListFrames = it;
    }
};

struct NextByte {
    static u8* Of(ListFrame* it)
    {
        u8* obj = *(u8**)it->link;
        it->link = obj + it->offset;
        return obj;
    }
};

struct EndByteWalk {
    static void Of(ListFrame* it)
    {
        g_activeListFrames = it->prev;
    }
};

struct NextActor {
    static UpdatedObject* Of(ListFrame* it)
    {
        UpdatedObject* obj = *(UpdatedObject**)it->link;
        it->link = (u8*)obj + it->offset;
        return obj;
    }
};

struct BeginActorWalk {
    static void Of(ListFrame* it, UpdatedObjectList* list)
    {
        it->list = list;
        it->link = (u8*)list;
        it->offset = list->offset;
        it->prev = g_activeListFrames;
        g_activeListFrames = it;
    }
};

// The ListFrame of StartAttachedSet's walk of its children, opened and closed by its lifetime.
struct ChildWalkFrame {
    s32* a; s32* b; s32 c; ChildWalkFrame* prev;
    ChildWalkFrame(s32* p) : a(p), b(p), c(p[2]), prev((ChildWalkFrame*)g_activeListFrames) {}
    ~ChildWalkFrame() { g_activeListFrames = (ListFrame*)prev; }
};

// An array-move helper: its parameter copies give retail its (i * 4 + self) base shared by both pointers.
// Moves n bytes of the item list down over a removed item.
struct MoveItemsDown {
    static void Of(StateResetObject** dst, StateResetObject** src, s32 n)
    {
        MoveMemory(dst, src, n);
    }
};

struct SameAsFixedKey {
    static s32 Of(IdentityKey* t)
    {
        IdentityKey* p;
        p = &g_loadedLevelKey;
        if (t == p) {
            return 1;
        }
        if (p == 0) {
            return 0;
        }
        return ((p->signedWords[2] ^ p->signedWords[6]) ^ (t->signedWords[2] ^ t->signedWords[6])) == 0;
    }
};

struct SameKeys {
    static s32 Of(IdentityKey* t, IdentityKey* o)
    {
        if (t == o) {
            return 1;
        }
        if (o == 0) {
            return 0;
        }
        return ((o->signedWords[2] ^ o->signedWords[6]) ^ (t->signedWords[2] ^ t->signedWords[6])) == 0;
    }
};

struct NextPageNode {
    static BaseObject* Of(ListFrame* it)
    {
        BaseObject* obj = *(BaseObject**)it->link;
        it->link = (u8*)obj + it->offset;
        return obj;
    }
};

struct BeginPageWalk {
    static void Of(ListFrame* it, ObjectList* list)
    {
        it->list = list;
        it->link = (u8*)list;
        it->offset = list->offset;
        it->prev = g_activeListFrames;
        g_activeListFrames = it;
    }
};

ObjectLink g_raleighBossLinks[8] = {
    { 3, 0x2D5, 0xC50 }, { 3, 0x2E7, 0xC60 }, { 7, 0x2E1, 0xC64 }, { 7, 0x2E2, 0xC68 },
    { 7, 0x2E3, 0xC6C }, { 7, 0x2E4, 0xC70 }, { 7, 0x2E5, 0xC74 }, { 7, 0x2E6, 0xC78 }
};
// The whole element stack (0x34 bytes, to D_00275BF4): its first word is padding, the rest are the
// state, the elements, their count and the resume state that the readers name by field.
ElementStack g_elementStack = {0};
// Unread and unexplained: a zero word and the table {3, 10, 6, 63, 3, 11, 5, 31} follow it up to
// g_worldValueFallRamp, which nothing reads; their bytes come from the disassembly.
INCLUDE_DATA(D_00275BF4);
f32 g_worldValueFallRamp[4] = { 2.0f, 0.0f, 0.1f, 0.0f };
f32 g_worldValueRiseRamp[3] = { 1.0f, 0.0f, 0.1f };
s32 g_memoryChecksumFailed = 0;
// size: GetAimYawCurve/GetAimPitchCurve copy it as a 16-byte vector
Quad16 g_zeroQuad = {0};
f32 g_unitXQuad[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
ValueRange g_unitRange = { 0.0f, 1.0f };
ValueRange D_00275C68 = { -1.0f, 1.0f };
f32 g_mzRubyTimingWindowRange[4] = { 0.5f, 0.8f, 0.0f, 0.0f };
f32 g_mzRubyTimingWindowCurve[4] = { 0.0f, 1.0f, 0.0f, 0.0f };
ObjectLink g_mzRubyDodgeColliderLoadLinks[1] = { { 0, 0x4C9, 0x610 } };
ObjectLink g_mzRubyDodgeColliderStartLinks[4] = {
    { 4, 0x4D0, 0x618 }, { 4, 0x4D1, 0x61C }, { 4, 0x4D2, 0x620 }, { 4, 0x4D3, 0x624 }
};
f32 g_beatPressRequestSideSpeed = 700.0f;
f32 g_beatPressRequestUpSpeed = 650.0f;
s32 g_mzRubyDodgeStates[4] = { 1228, 1230, 1229, 1231 };
s32 g_mzRubyDodgeSounds[4] = { 574, 576, 575, 577 };
s32 g_mzRubyBossNoteClipIds[4] = { 1247, 1248, 1249, 1250 };
ObjectLink g_mzRubyBossStartLinks[5] = {
    { 1, 0x4EB, 0xC50 }, { 0, 0x4E7, 0xC24 }, { 0, 0x4E8, 0xC28 }, { 0, 0x4E9, 0xC2C },
    { 0, 0x4EA, 0xC30 }
};
TempoObjectRef g_mzRubyBossObjectRefs[9] = {
    { 0x35, 50.0f, 0 }, { 0x36, 50.0f, 0 }, { 0x38, 80.0f, 0 }, { 0x3B, 80.0f, 0 },
    { 0x60, 70.0f, 0 }, { 0x50, 220.0f, 0 }, { 0x52, 80.0f, 0 }, { 0x53, 80.0f, 0 },
    { 0x54, 80.0f, 0 }
};

// Sir Raleigh's counts: the hits of his power meter, his ring of platforms and the bounces of each
// chase (more when it starts within RALEIGH_HOME_RADIUS of his dais).
enum {
    RALEIGH_HIT_COUNT = 4,
    RALEIGH_PLATFORM_COUNT = 6,
    RALEIGH_BOUNCES = 5,
    RALEIGH_BOUNCES_FROM_HOME = 8,
};
#define RALEIGH_HOME_RADIUS 300.0f

// Slot 0 of Sir Raleigh: a cone guard that sees all around (a full turn as the near angle) as far
// as the arena reaches, starting in RALEIGH_PHASE_1.
void InitRaleighBoss(RaleighBoss* self)
{
    InitConeGuard(self);
    self->phase = RALEIGH_PHASE_1;
    self->leashHeight = 30000.0f;
    self->leashDistance = 30000000.0f;
    self->nearRange = 3000000.0f;
    self->farRange = 3000000.0f;
    self->farAngle = 0;
    self->nearAngle = TWO_PI;
}

// The file's first read-only data, for FindNearestRaleighPlatform.
extern const f32 D_0024E600[4] = {3.40282347e+38f, 0.0f, 0.0f, 0.0f};

// Slot 16 of Sir Raleigh: resolves his links, makes himself the world's active follower, creates
// his phase walker, sets four phases left (the four hits of his power meter) with a flag table
// index each, and starts the cone guard.
void StartRaleighBoss(RaleighBoss* self)
{
    ResolveObjectLinks(self, sizeof(g_raleighBossLinks) / sizeof(g_raleighBossLinks[0]), g_raleighBossLinks);
    SetWorldActiveFollower(self->world, self);
    if (self->stateGraph != 0) {
        self->stateWalker = CreateStateWalker((StateGraph*)self->stateGraph, 0, RALEIGH_PHASE_INTRO, 0);
    }
    self->phasesLeft = RALEIGH_HIT_COUNT;
    for (u32 i = 0; i < RALEIGH_HIT_COUNT; i++) {
        self->phaseFlagIndices[i] = TakeFlagTableIndex(&g_flagTable);
    }
    StartConeGuard(self);
}

ASM_FUNC(func_001E89F0);

// Sir Raleigh enters a state. Patrolling (each new chase from his dais) sends his walker to his
// phase, raises or sinks the six platforms by the phase (in phases 2 and 4 all but the one nearest
// Sly sink) and sets his bounces (8 when he starts at home, else 5). A hit moves to the next phase,
// sets its flag bit and lowers his power meter; defeat raises every platform, empties the meter,
// marks the boss beaten and saves. A taunt or an attack ends the bounces.
void EnterRaleighBossState(RaleighBoss* self, s32 evt, Animation* clipOverride)
{
    PlacedObject* spared;
    s32 hit;

    switch (self->state) {
    case AGENT_STATE_PATROL:
        if (self->stateWalker != 0) {
            SetStateWalkerTarget((StateWalker*)self->stateWalker, self->phase);
            // Raise or sink the six platforms for the phase; where they sink, the one nearest
            // Sly stays up.
            PlacedObject* target = (PlacedObject*)self->desc08()->selectTarget(self);
            if (target != 0) {
                spared = FindNearestRaleighPlatform(self, (u8*)&target->worldPos);
            } else {
                spared = 0;
            }
            for (u32 i = 0; i < RALEIGH_PLATFORM_COUNT; i++) {
                PlacedObject* platform = self->platforms[i];
                s32 platformState;
                switch (self->phase) {
                case RALEIGH_PHASE_INTRO:
                case RALEIGH_PHASE_1:
                case RALEIGH_PHASE_3:
                    platformState = RALEIGH_PLATFORM_RAISED;
                    break;
                case RALEIGH_PHASE_2:
                case RALEIGH_PHASE_4:
                case RALEIGH_PHASE_AFTER_LAST_HIT:
                case RALEIGH_PHASE_DEFEATED:
                    platformState = RALEIGH_PLATFORM_SUNK;
                    if (platform == spared) {
                        platformState = RALEIGH_PLATFORM_RAISED;
                    }
                    break;
                }
                void* walker = FindObjectHandle(platform, -1);
                if (walker != 0) {
                    SetStateWalkerTarget((StateWalker*)walker, platformState);
                }
            }
        }
        // Bounces before he gives up the chase: more when he starts near his dais.
        if (self->phase != RALEIGH_PHASE_3) {
            u128 fromHome = Vu0::Sub(Vu0::Q(self->pos), Vu0::Q(self->initialPos));
            if (Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(fromHome, fromHome))) < RALEIGH_HOME_RADIUS) {
                self->bouncesLeft = RALEIGH_BOUNCES_FROM_HOME;
            } else {
                self->bouncesLeft = RALEIGH_BOUNCES;
            }
        } else {
            self->bouncesLeft = RALEIGH_BOUNCES;
        }
        self->lastPlatform = 0;
        break;
    case AGENT_STATE_HURT:
        // Advance the phase; the first time each hit lands, the assist level drops a step.
        switch (self->phase) {
        case RALEIGH_PHASE_1:
            self->phase = RALEIGH_PHASE_2;
            hit = 0;
            break;
        case RALEIGH_PHASE_2:
            self->phase = RALEIGH_PHASE_3;
            hit = 1;
            break;
        case RALEIGH_PHASE_3:
            self->phase = RALEIGH_PHASE_4;
            hit = 2;
            break;
        case RALEIGH_PHASE_4:
            self->phase = RALEIGH_PHASE_AFTER_LAST_HIT;
            hit = 3;
            break;
        }
        if (TestFlagTableBit(&g_flagTable, self->phaseFlagIndices[hit]) == 0) {
            LowerAssistForProgress(&g_assistController, 0);
        }
        SetFlagTableBit(&g_flagTable, self->phaseFlagIndices[hit]);
        self->phasesLeft = RALEIGH_HIT_COUNT - 1 - hit;
        DecrementGaugeCount(&g_gaugeBarElement);
        break;
    case AGENT_STATE_DEFEATED:
        // Every platform rises, the meter empties and the beaten boss is saved.
        if (self->stateWalker != 0) {
            SetStateWalkerTarget((StateWalker*)self->stateWalker, RALEIGH_PHASE_DEFEATED);
        }
        for (u32 i = 0; i < RALEIGH_PLATFORM_COUNT; i++) {
            void* walker = FindObjectHandle(self->platforms[i], -1);
            if (walker != 0) {
                SetStateWalkerTarget((StateWalker*)walker, RALEIGH_PLATFORM_RAISED);
            }
        }
        self->phasesLeft = 0;
        DecrementGaugeCount(&g_gaugeBarElement);
        MarkBossBeaten(1);
        StartMemoryCardSave(&g_memoryCard);
        break;
    case AGENT_STATE_TAUNT:
    case AGENT_STATE_ATTACK:
        self->bouncesLeft = 0;
        break;
    }
    EnterAgentState(self, evt, clipOverride);
}

// Slot 89 of Sir Raleigh: with no bounces left he does not taunt; a taunt lasts while its clip plays
// and then gives the chase up, any other state is chosen by ChooseAgentState.
s32 ChooseRaleighBossState(RaleighBoss* self)
{
    s32 state;
    if (self->bouncesLeft <= 0) {
        self->tauntTime = FLOAT_MAX;
    }
    state = self->state;
    if (state == AGENT_STATE_TAUNT) {
        state = (self->statePlayer == 0) ? AGENT_STATE_LOSE_TARGET : AGENT_STATE_TAUNT;
    } else {
        state = ChooseAgentState(self);
    }
    return state;
}

// Slot 0x16C of Sir Raleigh: he sees Sly while he has bounces left, unless disabled.
s32 CanRaleighBossSeeTarget(RaleighBoss* self)
{
    if (self->disabled != 0) return 0;
    return self->bouncesLeft != 0;
}

// Slot 93 of Sir Raleigh: he attacks (his tongue spin) only in RALEIGH_PHASE_4, once he has bounced
// and while bounces are left.
s32 CanRaleighBossAttackTarget(RaleighBoss* self)
{
    if (self->phase != RALEIGH_PHASE_4) return 0;
    {
        // Not before his first bounce of the chase, nor once they have run out.
        s32 bounces = self->bouncesLeft;
        if (bounces == RALEIGH_BOUNCES || bounces == 0) return 0;
        return 1;
    }
}

// Slot 97 of Sir Raleigh: outside RALEIGH_PHASE_3 each step along his path is a bounce (not below
// 0); then he steers as every guard does.
void SteerRaleighBossAlongPath(RaleighBoss* self)
{
    if (self->phase != RALEIGH_PHASE_3) {
        s32 bounces = self->bouncesLeft - 1;
        if (bounces <= 0) bounces = 0;
        self->bouncesLeft = bounces;
    }
    SteerAgentAlongPath(self);
}

// Slot 96 of Sir Raleigh: in RALEIGH_PHASE_3, chasing and landed, a landing on a new platform is a
// bounce and starts that platform sinking; then the clip restarts.
void RestartRaleighBossClip(RaleighBoss* self)
{
    if (self->phase == RALEIGH_PHASE_3 && self->state == AGENT_STATE_CHASE && FindColliderFloorContact(self, 0, 0) != 0) {
        PlacedObject* platform = FindNearestRaleighPlatform(self, (u8*)&self->worldPos);
        if (platform != self->lastPlatform) {
            s32 bounces = self->bouncesLeft - 1;
            if (bounces <= 0) bounces = 0;
            self->bouncesLeft = bounces;
            if (bounces > 0) {
                void* walker = FindObjectHandle(platform, -1);
                if (walker != 0) SetStateWalkerTarget((StateWalker*)walker, RALEIGH_PLATFORM_SINKING);
                self->lastPlatform = platform;
            }
        }
    }
    RestartAgentClip(self);
}

// Slot 94 of Sir Raleigh: returning, he heads home when disabled or else to his goal object; giving
// the chase up, he heads to his target; otherwise the agent's usual goal.
void UpdateRaleighBossGoal(RaleighBoss* self, s32 flag)
{
    Vec4U goal;
    switch (self->state) {
    case AGENT_STATE_RETURN:
        if (self->disabled != 0) {
            SetAgentGoalPoint(self, &self->initialPos);
        } else {
            GetObjectWorldPosition((BaseObject*)self->goalObject, (Vec4*)&goal);
            SetAgentGoalPoint(self, (Vec4*)&goal);
        }
        break;
    case AGENT_STATE_LOSE_TARGET: {
        PlacedObject* target = (PlacedObject*)self->desc08()->selectTarget(self);
        if (target != 0) SetAgentGoalPoint(self, &target->worldPos);
        break;
    }
    default:
        UpdateAgentGoal(self, flag);
        break;
    }
}

// Slot 90 of Sir Raleigh: giving the chase up, he turns toward his goal point; otherwise the agent's
// usual state update.
void UpdateRaleighBossState(RaleighBoss* self)
{
    if (self->state == AGENT_STATE_LOSE_TARGET) {
        FaceAgentTowardGoalPoint(self);
    } else {
        UpdateAgentState(self);
    }
}

// Sir Raleigh's power meter: the gauge bar shows while nothing covers the game, else it hides.
void ShowRaleighBossBar(void)
{
    if (AreMenusAndFadeClear()) {
        g_gaugeBarElement.vt->show(&g_gaugeBarElement);
    } else {
        g_gaugeBarElement.vt->hide(&g_gaugeBarElement);
    }
}

// Slot 60 of Sir Raleigh: 0 when the probe belongs to one of his six platforms, else the
// agent's usual contact test.
s32 TestRaleighBossMayContactExceptPlatforms(RaleighBoss* self, Collider* probe)
{
    PlacedObject* probeRoot = probe->root;
    for (u32 i = 0; i < RALEIGH_PLATFORM_COUNT; i++) {
        if (probeRoot == self->platforms[i]) return 0;
    }
    return TestAgentMayContact(self, probe);
}

// Initialises the global element stack that the pause and map screens push to and pop from.
void InitGlobalElementStack(void)
{
    InitElementStack(&g_elementStack);
}

// Clears the saved and pending states, enters play and leaves the stack holding only its empty
// base slot.
void InitElementStack(ElementStack* self)
{
    self->resumeState = ELEMENT_STACK_NO_RESUME;
    self->state = -1;
    SetElementStackState(self, ELEMENT_STACK_PLAY);
    self->items[0] = 0;
    self->count = 1;
}

// Enters play, which resumes the saved state when there is one.
void ResumeElementStackState(void* self)
{
    SetElementStackState((ElementStack*)self, ELEMENT_STACK_PLAY);
}

// Once a frame, from the main loop: the element stack reads the pad (the real one when routing bit
// 4 lets the menus have it) and reacts by its state, then hands the pad to the top element. On the
// title screen Start resumes the newest save (or starts a new game) and Select opens the options;
// in play Start (or a pulled-out pad) pauses and Select opens the map. The pause eases the game
// clock down and back up; a paused state with nothing left on the stack resumes play.
void UpdateElementStack(ElementStack* self)
{
    f32 sinceStateSet = g_gameClock.elapsed - self->stateTime;
    s32 nextState = self->state;
    PadRecord* pad;
    s32 resumeWhenEmpty;
    if (g_padRouting & 4) {
        pad = &g_padRecord;
    } else {
        pad = &g_blankPadRecord;
    }
    resumeWhenEmpty = 0;
    if (g_padSelectFlags & 0x80) {
        if (0.1f < g_gameClock.time) {
            ClearPadSelectFlags(0x80);
        }
    }
    switch (self->state) {
    // Once the memory card dialogue comes up, the active object sub-group finishes.
    case ELEMENT_STACK_MEMORY_CARD: {
        s32 cardDialogShown = 0;
        if (D_002701B8 == 0) {
            s32 cardDisplay = g_memoryCard.displayMode;
            if (cardDisplay == 2 || (cardDisplay == 1 && g_memoryCard.state == 5)) {
                cardDialogShown = 1;
            }
        }
        if (cardDialogShown) {
            StartObjectSubGroupFinish((ObjectSubGroup*)FindActiveObjectSubGroup());
        }
        break;
    }
    // The title screen: Start resumes the newest save (or a new game), Select opens the options.
    case ELEMENT_STACK_TITLE: {
        u32 pressed = pad->flags;
        if (pressed & PAD_BUTTON_START) {
            s32 newestSlots;
            ClearPadPressedBits(pad, PAD_BUTTON_START);
            newestSlots = g_memoryCard.newestSlotBits;
            g_memoryCard.saveSlotBits = newestSlots;
            if (newestSlots) {
                ApplyMemoryCardImage(&g_memoryCard);
            } else {
                ResetGameProgress(g_saveData);
            }
            ResumeAtSavedLevel();
            nextState = self->state;
        } else if (pressed & PAD_BUTTON_SELECT) {
            ClearPadPressedBits(pad, PAD_BUTTON_SELECT);
            SetPauseMenuLayerPage(&g_pauseMenuElement, 0, PAUSE_MENU_PAGE_OPTIONS);
            nextState = self->state;
        }
        break;
    }
    // Play: Start (or a pad pulled out for 5 seconds of game time) pauses, Select opens the map
    // once there is one.
    case ELEMENT_STACK_PLAY: {
        if (g_padSelectFlags & 2) break;
        if (g_screenFade.mode) break;
        {
            u32 pressed = pad->flags;
            if ((pressed & PAD_BUTTON_START) || (pad->connectionMode == 1 && 5.0f <= g_gameClock.time)) {
                SetPauseMenuLayerPage(&g_pauseMenuElement, 0, PAUSE_MENU_PAGE_PAUSED);
                nextState = self->state;
                ClearPadPressedBits(pad, PAD_BUTTON_START);
            } else if ((pressed = pad->flags) & PAD_BUTTON_SELECT) {
                WarpPageList* map = &g_mapScreenList;
                WarpPage* page = map->current;
                if (page == 0) break;
                if (page->mode) break;
                PushStackElement(self, map);
                nextState = self->state;
                ClearPadPressedBits(pad, PAD_BUTTON_SELECT);
            }
        }
        break;
    }
    // The game slows to a stop over 0.2 seconds, then stays paused.
    case ELEMENT_STACK_PAUSING:
        if (sinceStateSet <= 0.2f) {
            ApplyStackTimeScale(self, (0.2f - sinceStateSet) * 5.0f);
        } else {
            nextState = ELEMENT_STACK_PAUSED;
        }
        break;
    // The game speeds back up over 0.5 seconds after the pause menu closes.
    case ELEMENT_STACK_UNPAUSING:
        if (sinceStateSet <= 0.5f) {
            ApplyStackTimeScale(self, sinceStateSet + sinceStateSet);
        } else {
            nextState = ELEMENT_STACK_PLAY;
        }
        break;
    // Play resumes once every element is off the stack.
    case ELEMENT_STACK_SELECTION:
    case ELEMENT_STACK_PAUSED:
    case ELEMENT_STACK_WARP_MENU:
        resumeWhenEmpty = 1;
        break;
    case ELEMENT_STACK_SCREEN_FADE:
    default:
        break;
    }
    SetElementStackState(self, nextState);
    {
        ScreenElement* top = self->items[self->count - 1];
        if (top) {
            if (top->vt->handlePad) {
                top->vt->handlePad(top, pad);
            }
        } else if (resumeWhenEmpty) {
            SetElementStackState(self, ELEMENT_STACK_PLAY);
        }
    }
    StepDiscSectorCheck();
    UpdateScreenElements();
}

// Pushes a screen element onto the element stack: the stream voice pauses when the first element
// goes on above the base slot, the old top hears it is no longer on top and the new one that it is,
// then the new one runs its pushed slot.
void PushStackElement(ElementStack* self, ScreenElement* element)
{
    if (IsStreamVoiceLocked() && self->count == 1) {
        PauseStreamVoice();
    }
    if (self->count >= 2) {
        ScreenElement* oldTop = self->items[self->count - 1];
        if (oldTop->vt->setTopOfStack) {
            oldTop->vt->setTopOfStack(oldTop, 0);
        }
    }
    if (element->vt->setTopOfStack) {
        element->vt->setTopOfStack(element, 1);
    }
    s32 index = self->count;
    self->items[index] = element;
    self->count = index + 1;
    if (element->vt->pushed) {
        element->vt->pushed(element);
    }
}

// Pops the top screen element off the stack: it hears it is no longer on top and runs its popped
// slot, the element below hears it is on top again, and the stream voice resumes once only the base
// slot is left.
void PopStackElement(ElementStack* self)
{
    ScreenElement* popped = self->items[--self->count];
    if (popped->vt->setTopOfStack) popped->vt->setTopOfStack(popped, 0);
    if (popped->vt->popped) popped->vt->popped(popped);
    if (self->count >= 2) {
        ScreenElement* newTop = self->items[self->count - 1];
        if (newTop->vt->setTopOfStack) newTop->vt->setTopOfStack(newTop, 1);
    }
    if (IsStreamVoiceLocked()) {
        if (self->count == 1) ResumeStreamVoice();
    }
}

// Draws the screen elements; the main loop calls it once a frame after the world draw.
void DrawAllScreenElements(ElementStack* stack)
{
    DrawScreenElements();
}

// Lets each shown screen element queue its draw (slot 10); the main loop calls it before the world
// is drawn.
void QueueScreenElementDraws(ElementStack* stack)
{
    QueueEachScreenElementDraw();
}

// Pops every element above the base slot, forgets the resume state, puts the pad's pattern player
// in its state 3 and resets the screen elements.
void ResetElementStack(ElementStack* self)
{
    while (self->count >= 2) {
        PopStackElement(self);
    }
    // Written through a local so that the 1 is loaded before the stores, as retail's order has it.
    s32 one = 1;
    self->resumeState = ELEMENT_STACK_NO_RESUME;
    PadRecord* pad = &g_padRecord;
    self->count = one;
    self->items[0] = 0;
    SetPadPatternState((PadPatternPlayer*)pad->patternPlayer, 3);
    ResetScreenElements();
}

// Switches the stack's state (play stands for the resume state when one is set). Leaving the title
// screen hides its title and prompt and gives the pad select flag back. Entering a state sets the
// game clock's scale (stopped while paused or in the warp menu, else normal) and does the state's
// set-up: the memory card display and a clear fade, the title screen's title, prompt and select
// flag, a fresh sound level for play, the counter captions hidden for a level fade.
void SetElementStackState(ElementStack* self, s32 state)
{
    if (state == ELEMENT_STACK_PLAY) {
        s32 resume = self->resumeState;
        if (resume != ELEMENT_STACK_NO_RESUME) state = resume;
    }
    if (self->state != state) {
        if (self->state != ELEMENT_STACK_MEMORY_CARD) {
            if (self->state == ELEMENT_STACK_TITLE) {
                g_titleElement.vt->hide(&g_titleElement);
                g_promptElement.vt->hide(&g_promptElement);
                ReleasePadSelectFlag(g_currentWorld);
            }
        }
        self->state = state;
        self->stateTime = g_gameClock.elapsed;
        switch (state) {
        case ELEMENT_STACK_MEMORY_CARD:
            if (g_memoryCard.displayMode == 0) SetMemoryCardDisplayMode(&g_memoryCard, 1);
            SetScreenFadeMode(&g_screenFade, SCREEN_FADE_MODE_IDLE);
            ApplyStackTimeScale(self, 1.0f);
            break;
        case ELEMENT_STACK_TITLE:
            ApplyStackTimeScale(self, 1.0f);
            g_titleElement.vt->show(&g_titleElement);
            g_promptElement.vt->show(&g_promptElement);
            AcquirePadSelectFlag(g_currentWorld);
            InitPadPatternSetting();
            break;
        case ELEMENT_STACK_SELECTION:
            ApplyStackTimeScale(self, 1.0f);
            break;
        case ELEMENT_STACK_PLAY:
            ApplyStackTimeScale(self, 1.0f);
            g_previousSoundLevel = -100;    // none
            break;
        case ELEMENT_STACK_PAUSED:
        case ELEMENT_STACK_WARP_MENU:
            ApplyStackTimeScale(self, 0.0f);
            break;
        case ELEMENT_STACK_SCREEN_FADE:
            g_livesCaption.vt->hide(&g_livesCaption);
            g_clueBottleCaption.vt->hide(&g_clueBottleCaption);
            g_keyCountCaption.vt->hide(&g_keyCountCaption);
            g_coinCountCaption.vt->hide(&g_coinCountCaption);
            break;
        }
    }
}

// Scales the game clock and, while game time runs, the volume of channel 4's two factors with it,
// but only down to 60% (the volume is the scale lifted 0.6 of the way to 1), so that sound dims as
// the game slows to a pause.
void ApplyStackTimeScale(ElementStack* self, f32 scale)
{
    if (0.0f < g_gameClock.time) {
        float volume = (1.0f - scale) * 0.6f + scale;
        SetVolumeChannelFactor(4, 1, volume);
        SetVolumeChannelFactor(4, 0, volume);
    }
    SetGameClockScale(scale);
}

// True when nothing is covering the game: no screen fade, no pad-select hold, no pause menu page,
// the map list closed and idle, and g_displayMode (the arc element's mode, 4 its full-screen one)
// not 1, 2 or 4.
s32 AreMenusAndFadeClear(void)
{
    if (g_screenFade.mode != SCREEN_FADE_MODE_IDLE || IsPadSelectFlagHeld(g_currentWorld) != 0
        || (g_pauseMenuElement.open != 0 && g_pauseMenuElement.page != 0)
        || g_mapScreenList.open != 0 || g_mapScreenList.mode != 0
        || g_displayMode == 2 || g_displayMode == 1 || g_displayMode == 4) {
        return 0;
    }
    return 1;
}

// True when no screen fade is on and neither the pause menu nor the map list is open or in a mode.
s32 AreMenusClosed(void)
{
    if (g_screenFade.mode != SCREEN_FADE_MODE_IDLE || g_pauseMenuElement.open != 0 || g_pauseMenuElement.mode != 0
        || g_mapScreenList.open != 0 || g_mapScreenList.mode != 0) {
        return 0;
    }
    return 1;
}

// True when the arc may be drawn: no screen fade, the pause menu and map list closed and idle, and
// g_displayMode neither 1 nor 4.
s32 IsArcDrawAllowed(void)
{
    if (g_screenFade.mode != SCREEN_FADE_MODE_IDLE || g_pauseMenuElement.open != 0 || g_pauseMenuElement.mode != 0
        || g_mapScreenList.open != 0 || g_mapScreenList.mode != 0
        || g_displayMode == 4 || g_displayMode == 1) {
        return 0;
    }
    return 1;
}

// The same test as AreMenusClosed, a separate copy used beside the arc functions.
s32 AreArcMenusClosed(void)
{
    if (g_screenFade.mode != SCREEN_FADE_MODE_IDLE || g_pauseMenuElement.open != 0 || g_pauseMenuElement.mode != 0
        || g_mapScreenList.open != 0 || g_mapScreenList.mode != 0) {
        return 0;
    }
    return 1;
}

// Once a frame (from UpdateWorldDeltaLists): a little more of a background CRC-32 check of the
// game's code in main memory. Each pass starts at MEMORY_CHECKSUM_START (unless an earlier pass has
// failed) and covers g_memoryChecksumEnd bytes, MEMORY_CHECKSUM_WORDS_PER_FRAME words a frame; a
// pass that ends with a non-zero CRC marks the check failed [inference: the image carries the
// value that brings an untouched CRC to 0].
void StepMemoryChecksum(void)
{
    if (g_memoryChecksumFailed == 0) {
        if (g_memoryChecksumRemaining == 0) {
            g_memoryChecksumCursor = MEMORY_CHECKSUM_START;
            g_memoryChecksumRemaining = (s32)g_memoryChecksumEnd;   // a linker symbol whose address is the byte count
            g_memoryChecksumValue = 0xFFFFFFFF;
        }
    }
    if (g_memoryChecksumRemaining == 0) {
        return;
    }
    u32* cursor = g_memoryChecksumCursor;
    s32 bytesLeft = g_memoryChecksumRemaining;
    u32 crc = g_memoryChecksumValue;
    // Fold this frame's words into the running CRC, low byte first.
    for (s32 i = 0; i < MEMORY_CHECKSUM_WORDS_PER_FRAME && bytesLeft > 0; i++) {
        u32 word = *cursor;
        bytesLeft -= 4;
        cursor++;
        crc = Crc32::Step(crc, word);
        crc = Crc32::Step(crc, word >> 8);
        crc = Crc32::Step(crc, word >> 16);
        crc = Crc32::Step(crc, word >> 24);
    }
    g_memoryChecksumCursor = cursor;
    g_memoryChecksumValue = crc;
    g_memoryChecksumRemaining = bytesLeft;
    if (bytesLeft == 0 && crc != 0) {
        g_memoryChecksumFailed = 1;
    }
}

// The world update's frame-time half (UpdateWorld, when the frame has time): the memory checksum
// step, the controlled object's control slot (with the real pad when routing bit 2 gives it the
// pad), the world's object lists, then the object trees, animation players and level ramps that
// run on frame time, then the delayed messages, the sound emitters and the queued calls.
void UpdateWorldDeltaLists(World* self, f32 dt)
{
    StepMemoryChecksum();
    SwitchedCollider* controlled = (SwitchedCollider*)GetActiveSwitchedCollider();
    if (controlled != 0) {
        const SwitchedColliderDescriptor* desc = controlled->desc05();
        if (desc->control != 0) {
            PadRecord* pad;
            if (g_padRouting & 2)
                pad = &g_padRecord;
            else
                pad = &g_blankPadRecord;
            desc->control(controlled, dt, pad);
        }
    }
    UpdateWorldObjectLists(self);
    {
        ListFrame walk;
        BeginByteWalk::Of(&walk, (ObjectList*)&self->pendingStarts);
        for (u8* tree = NextByte::Of(&walk); tree != 0; tree = NextByte::Of(&walk)) {
            UpdateObjectTree(tree, dt);
        }
        EndByteWalk::Of(&walk);
    }
    {
        ListFrame walk;
        BeginByteWalk::Of(&walk, &self->animationPlayers);
        for (u8* player = NextByte::Of(&walk); player != 0; player = NextByte::Of(&walk)) {
            UpdateAnimationPlayer((AnimationPlayer*)player, dt);
        }
        EndByteWalk::Of(&walk);
    }
    {
        ListFrame walk;
        BeginByteWalk::Of(&walk, &self->worldClockNodes);
        for (u8* node = NextByte::Of(&walk); node != 0; node = NextByte::Of(&walk)) {
            StepObjectLevelRamp((WorldObjectNode*)node, dt);
        }
        EndByteWalk::Of(&walk);
    }
    DispatchDelayedMessages(self);
    UpdateSoundEmitters();
    RunQueuedCalls(self);
}

// Once a frame, after UpdateWorldDeltaLists: every part of every updated object saves its position
// as its previous one (descriptor slot 17), except a part whose swept contact hit last frame
// (collider flag bit 53, set by the contact sweep), which keeps the position it was swept from;
// the bit is cleared either way.
void UpdateUnflaggedParts(World* self)
{
    ListFrame unused;   // never opened, but retail's frame has room for it
    Collider* object = (Collider*)self->updatedObjects.head;
    if (object != 0) {
        do {
            Collider* part = (Collider*)object->parts.head;
            if (part != 0) {
                do {
                    u64 sweptHit = (u64)1 << 53;
                    if ((part->colliderFlags & sweptHit) == 0) {
                        ((ColliderDescriptor*)part->desc)->savePreviousPosition(part);
                    }
                    part->colliderFlags &= ~sweptHit;
                    part = (Collider*)part->partLink.next;
                } while (part != 0);
            }
            object = (Collider*)object->updatedLink.next;
        } while (object != 0);
    }
}

// The world update's step-clock half (UpdateWorld, first; nothing when the step is 0): the object
// trees, animation players and level ramps that run on the step clock, then each stepped root
// object's update slot, then the queued calls.
void UpdateWorldStepLists(World* self, f32 dt)
{
    if (dt == 0.0f) return;
    ListFrame walk;
    BeginNodeWalk::Of(&walk, &self->steppedRootObjects);
    for (ListedObject* obj = NextNode::Of(&walk); obj; obj = NextNode::Of(&walk)) UpdateObjectTree(obj, dt);
    EndNodeWalk::Of(&walk);
    BeginNodeWalk::Of(&walk, &self->listedAnimationPlayers);
    for (ListedObject* obj = NextNode::Of(&walk); obj; obj = NextNode::Of(&walk)) UpdateAnimationPlayer((AnimationPlayer*)obj, dt);
    EndNodeWalk::Of(&walk);
    BeginNodeWalk::Of(&walk, &self->stepClockNodes);
    for (ListedObject* obj = NextNode::Of(&walk); obj; obj = NextNode::Of(&walk)) StepObjectLevelRamp((WorldObjectNode*)obj, dt);
    EndNodeWalk::Of(&walk);
    BeginNodeWalk::Of(&walk, &self->steppedRootObjects);
    for (ListedObject* obj = NextNode::Of(&walk); obj; obj = NextNode::Of(&walk)) obj->vtbl->update(obj, 0, dt);
    EndNodeWalk::Of(&walk);
    RunQueuedCalls(self);
}

// Once a frame (UpdateWorld, on the step clock): eases the world's value toward its target, with
// the falling ramp profile on the way down and the rising one on the way up.
void StepWorldValueTowardTarget(World* self, f32 dt)
{
    World* world = self;
    f32 value = world->value;
    f32 target = world->valueTarget;
    if (target < value) {
        world->value = ApproachValueWithRamp(value, target, dt, (RampProfile*)g_worldValueFallRamp, 0);
    } else if (value < target) {
        world->value = ApproachValueWithRamp(value, target, dt, (RampProfile*)g_worldValueRiseRamp, 0);
    }
}

// Once a frame, from the main loop: the world's update. The step-clock lists run first; then, when
// the frame has time, the frame-time lists, the parts' previous positions, the first contact pass
// and collider groups, each object's update and the second contact pass, the at-rest count of the
// pending object trees, each object's post-update, the delayed script calls, queued calls and
// animators. Every frame, paused or not, the active follower hears of it, the ended animation
// players are released, the camera updates and the world's value eases toward its target.
void UpdateWorld(World* self, f32 dt)
{
    ListFrame walk;
    GameClock* clock = &g_gameClock;
    UpdateWorldStepLists(self, clock->step);
    if (clock->dt != 0.0f) {
        UpdateWorldDeltaLists(self, clock->dt);
        UpdateUnflaggedParts(self);
        UpdateWorldContacts(self, 0);
        ProcessColliderGroups(self, 1, clock->dt);
        // Each object's update, then the contacts it causes.
        BeginActorWalk::Of(&walk, &self->updatedObjects);
        for (UpdatedObject* obj; (obj = NextActor::Of(&walk)) != 0;) {
            if (obj->vtable->update != 0) {
                obj->vtable->update(obj, clock->dt);
            }
        }
        g_activeListFrames = walk.prev;
        UpdateWorldContacts(self, 1);
        ProcessColliderGroups(self, 6, g_gameClock.dt);
        // Count up to two frames that each pending object tree spends at rest; motion resets it.
        BeginActorWalk::Of(&walk, &self->pendingStarts);
        for (UpdatedObject* obj; (obj = NextActor::Of(&walk)) != 0;) {
            if (obj->tries < 2) {
                if (IsObjectTreeAtRest(obj) != 0) {
                    obj->tries++;
                } else {
                    ClearRootTries((PlacedObject*)obj);
                }
            }
        }
        g_activeListFrames = walk.prev;
        // Each object's post-update, and its touching parts when it tracks them (top flag bit).
        BeginActorWalk::Of(&walk, &self->updatedObjects);
        for (UpdatedObject* obj; (obj = NextActor::Of(&walk)) != 0;) {
            obj->vtable->post(obj);
            if (obj->flags & 0x8000000000000000ULL) {
                UpdateTouchingParts((Collider*)obj);
            }
        }
        g_activeListFrames = walk.prev;
        RunDueDelayedScriptCalls(self, g_gameClock.dt);
        RunQueuedCalls(self);
        StepAnimators(g_gameClock.dt);
    }
    NotifyWorldActiveFollower(self);
    // Release the animation players that ended this frame.
    BeginActorWalk::Of(&walk, &self->endedAnimationPlayers);
    for (UpdatedObject* obj; (obj = NextActor::Of(&walk)) != 0;) {
        ReleaseWorldListEntry(obj);
    }
    g_activeListFrames = walk.prev;
    UpdateCamera(g_camera, 1, g_gameClock.dt);
    StepWorldValueTowardTarget(self, g_gameClock.step);
}

// Brings an angle into -pi..pi (unchanged when already inside).
f32 WrapAngle(f32 angle)
{
    f32 wrapped = angle;
    if (angle < -PI || angle > PI) {
        wrapped = WrapModulo(angle + PI, TWO_PI) - PI;
    }
    return wrapped;
}

// Limits value to -limit..limit.
f32 ClampToMagnitude(f32 value, f32 limit)
{
    f32 clamped = value;
    if (limit < clamped) {
        clamped = limit;
    } else {
        limit = -limit;
        if (clamped < limit) {
            clamped = limit;
        }
    }
    return clamped;
}

// Moves a value toward a target for dt seconds under a ramp profile: it runs at maxSpeed, and over
// the last rampTime seconds before the target its speed falls linearly to endSpeed. Gives the new
// value, and the velocity it ends with in outVelocity if given.
//
// With s the time still to go inside the ramp, the speed is endSpeed + (maxSpeed - endSpeed) s /
// rampTime and the distance still to go endSpeed s + (maxSpeed - endSpeed) s^2 / (2 rampTime); the
// ramp itself is (endSpeed + maxSpeed) rampTime / 2 long.
f32 ApproachValueWithRamp(f32 value, f32 target, f32 dt, RampProfile* ramp, f32* outVelocity)
{
    f32 roots[4];
    s32 below = 0;
    f32 distance = value - target;
    f32 timeLeft = dt;
    f32 rampDistance;
    f32 velocity;       // toward the target, so negative
    f32 remaining;
    f32 timeToGo;
    if (distance < 0.0f) {
        below = 1;
        distance = -distance;
    }
    // Beyond the ramp: cruise at maxSpeed, stopping short if the time runs out first.
    rampDistance = (ramp->endSpeed + ramp->maxSpeed) * ramp->rampTime * 0.5f;
    if (rampDistance <= distance) {
        f32 cruiseTime = (distance - rampDistance) / ramp->maxSpeed;
        if (timeLeft <= cruiseTime) {
            remaining = distance - ramp->maxSpeed * timeLeft;
            velocity = -ramp->maxSpeed;
            goto done;
        }
        timeLeft = timeLeft - cruiseTime;
        distance = rampDistance;
    }
    // Inside the ramp: solve for the time to go from here, step dt along it, and read the
    // distance and speed left at that point (none, at endSpeed, once it arrives).
    SolveQuadratic((ramp->maxSpeed - ramp->endSpeed) / (ramp->rampTime + ramp->rampTime), ramp->endSpeed, -distance, roots);
    timeToGo = roots[0] - timeLeft;
    if (0.0f < timeToGo) {
        remaining = (ramp->maxSpeed - ramp->endSpeed) * timeToGo * timeToGo / (ramp->rampTime + ramp->rampTime) + ramp->endSpeed * timeToGo;
        velocity = -(ramp->endSpeed + (ramp->maxSpeed - ramp->endSpeed) * timeToGo / ramp->rampTime);
    } else {
        velocity = -ramp->endSpeed;
        remaining = 0.0f;
    }
done:
    // Back to the value's side of the target.
    if (below) {
        remaining = target - remaining;
        if (outVelocity) {
            *outVelocity = -velocity;
        }
    } else {
        remaining = remaining + target;
        if (outVelocity) {
            *outVelocity = velocity;
        }
    }
    return remaining;
}

// The same as ApproachValueWithRamp but with the rate of change of the velocity also limited by the
// profile's maxAccel (when positive): if the new velocity would differ from the old velocity by
// more than maxAccel times dt, it is clamped and the value is moved with the constant acceleration
// instead. The new velocity goes to outVelocity if given.
f32 ApproachValueClampingVelocity(f32 value, f32 velocity, f32 target, f32 dt, void* profile, f32* outVelocity)
{
    RampProfile* ramp = (RampProfile*)profile;
    f32 newVelocity;
    f32 result = ApproachValueWithRamp(value, target, dt, ramp, &newVelocity);
    f32 maxAccel = ramp->maxAccel;
    if (0.0f < maxAccel) {
        f32 highest = velocity + maxAccel * dt;
        f32 lowest = velocity - maxAccel * dt;
        // value + v dt +- a dt^2 / 2
        if (highest < newVelocity) {
            newVelocity = highest;
            result = value + velocity * dt + (maxAccel * (dt * 0.5f)) * dt;
        } else if (newVelocity < lowest) {
            newVelocity = lowest;
            result = value + velocity * dt - (maxAccel * (dt * 0.5f)) * dt;
        }
    }
    if (outVelocity != 0) *outVelocity = newVelocity;
    return result;
}

LINKER_REMNANT(func_001EA720);

// ApproachValueWithRamp for an angle: steps along the wrapped difference to the target and wraps
// the result to -pi..pi.
f32 ApproachAngleWithRamp(f32 angle, f32 target, f32 dt, void* profile, f32* outVelocity)
{
    f32 offset = WrapAngle(target - angle);
    f32 step = ApproachValueWithRamp(0.0f, offset, dt, (RampProfile*)profile, outVelocity);
    return WrapAngle(angle + step);
}

// ApproachValueClampingVelocity for an angle: the step is taken along the wrapped difference to the
// target and the result is wrapped to -pi..pi.
f32 ApproachAngleClampingVelocity(f32 angle, f32 velocity, f32 target, f32 dt, void* self, f32* out)
{
    f32 offset = WrapAngle(target - angle);
    f32 step = ApproachValueClampingVelocity(0.0f, velocity, offset, dt, self, out);
    return WrapAngle(angle + step);
}

// from moved towards to by the ramp's step over the distance between them (limit the ramp's
// third value), the velocity stored to vel when it is given; to itself, and a zero velocity,
// when the two are nearer than 1e-4. The vectors are Vu0::Vec values: each inline call copies
// the difference into a pseudo of its own, so retail's difference lives in the frame across the
// call and its copy in vf3 is caller-saved, and the limit comes before the ramp in the prototype
// as the other callers have it: retail moves it to $f14 first.
u128 ApproachPointWithRamp(u128 from, u128 to, f32 limit, RampProfile* ramp, Vec4* vel)
{
    f32 step;
    Vu0::Vec fromVec;
    Vu0::Vec toVec;
    fromVec.q = from;
    toVec.q = to;
    Vu0::Vec delta;
    delta = Vu0::Sub(toVec, fromVec);
    f32 len = Vu0::ToFloat(Vu0::Length(delta));
    if (0.0001f < len) {
        f32 travel = ApproachValueWithRamp(0.0f, len, limit, ramp, &step);
        if (vel != 0) {
            *(Vu0::Vec*)vel = Vu0::MulX(delta, Vu0::Vec::Scalar(step / len));
        }
        return Vu0::MulAddX(fromVec, delta, Vu0::Vec::Scalar(travel / len)).q;
    }
    if (vel != 0) {
        *vel = g_zeroVector;
    }
    return to;
}

// Turns the rotation from toward to under a ramp profile for limit seconds: the remaining rotation
// is taken as an axis and angle, ApproachValueWithRamp gives how far it turns this step, and the
// new rotation (or the target itself when it arrives) goes to outRot and the angular velocity along
// the axis to outSpin; either may be null.
// The floats stand among the other parameters where retail's callers evaluate them: the EE passes
// them in their own registers, so only a caller's code shows their place.
void ApproachRotationWithRamp(Mat3* from, Mat3* to, RampProfile* ramp, f32 limit, Mat3* outRot, Vec4* outSpin)
{
    Mat3 relative;
    Mat3 built;
    Vec4 axis;
    f32 angle;
    f32 step;
    // The rotation still to make, as an axis and an angle about it.
    MultiplyMatrices3x3(from, to, &relative);
    MatrixToAxisAngle(&relative, &angle, (Vec4*)&axis);
    f32 remaining = angle;
    f32 travel = ApproachValueWithRamp(0.0f, remaining, limit, ramp, &step);
    if (outRot != 0) {
        if (travel == angle) {
            *outRot = *to;
        } else {
            BuildAxisAngleMatrix(&axis, travel, &built);
            MulRotationRowsX(outRot, built, *from);
        }
    }
    if (outSpin != 0) {
        Vu0::Q(*outSpin) = Vu0::MulX(Vu0::Q(axis), Vu0::ScalarAt(step));
    }
}

// A random integer from lo to hi inclusive (lo when they are equal).
s32 RandomIntInRange(s32 lo, s32 hi)
{
    if (lo == hi) {
        return lo;
    }
    s32 value = (s32)(u32)NextRandom();
    s32 span = hi - lo + 1;
    value = value % 0x95675; // retail reduces modulo 612981 first
    value = value % span;
    return lo + value;
}

// NextRandom's 31-bit value scaled to 0..1 (1 / 2^31).
#define RANDOM_TO_UNIT 4.656613e-10f

// A random float between lo and hi (lo when they are equal).
f32 RandomFloatInRange(f32 lo, f32 hi)
{
    f32 value;
    if (lo != hi) {
        s32 bits = NextRandom();
        value = lo + (hi - lo) * (f32)bits * RANDOM_TO_UNIT;
    } else {
        value = lo;
    }
    return value;
}

// A random number with a normal distribution around mean with the given deviation (the polar method
// of Box and Muller: a random point in the unit circle turned into a Gaussian), clamped to mean
// plus or minus limit when limit is not 0.
f32 RandomGaussian(f32 mean, f32 deviation, f32 limit)
{
    f32 x;
    f32 y;
    f32 radiusSquared;
    // A random point strictly inside the unit circle (not its centre).
    do {
        x = RandomFloatInRange(-1.0f, 1.0f);
        y = RandomFloatInRange(-1.0f, 1.0f);
        radiusSquared = x * x + y * y;
    } while (radiusSquared > 1.0f || radiusSquared == 0.0f);
    f32 value = mean + deviation * y * Fpu::Sqrt(Logarithm(radiusSquared) * -2.0f / radiusSquared);
    if (limit != 0.0f) {
        f32 lo = mean - limit;
        f32 hi = mean + limit;
        if (value < lo) {
            value = lo;
        } else if (hi < value) {
            value = hi;
        }
    }
    return value;
}

// True when |a - b| is below tolerance relative to the larger of 1 and |a|.
s32 AreFloatsNearlyEqual(f32 a, f32 b, f32 tolerance)
{
    f32 scale = 1.0f;
    scale = scale >? __builtin_fabsf(a);
    return __builtin_fabsf(a - b) / scale < tolerance;
}

// Real roots of a x^2 + b x + c written to roots; returns 0 for a negative discriminant, 1 when it
// is nearly zero (< 0.0001) and 2 otherwise.
s32 SolveQuadratic(f32 a, f32 b, f32 c, f32* roots)
{
    f32 discriminant = b * b - a * (4.0f * c);
    if (discriminant < 0.0f) {
        return 0;
    }
    // roots = -b/2a +- sqrt(discriminant)/2a; the variable is reused for the second term, as
    // retail keeps it in one register.
    a = a + a;
    discriminant = Fpu::Sqrt(discriminant) / a;
    b = b / a;
    if (__builtin_fabsf(discriminant) < 0.0001f) {
        roots[0] = -b;
        return 1;
    }
    roots[0] = -b + discriminant;
    roots[1] = -b - discriminant;
    return 2;
}

// Rewrites quadratic coefficients (x, y, z) for the parameter change t -> scale t + shift, giving
// the coefficients of the same curve in the new parameter.
void RemapQuadraticParameter(Vec3* in, f32 scale, f32 shift, Vec3* out)
{
    out->z = in->z * scale * scale;
    out->y = (in->z + in->z) * scale * shift + in->y * scale;
    out->x = (in->z * shift * shift + in->y * shift) + in->x;
}

#define HALF_PI 1.5707964f
#define INV_PI 0.31830987f // 1 / pi

// Computes sine and cosine of an angle in radians: the angle is reduced to a half turn around zero
// (flipping its sign for odd half turns), the sine comes from a degree-9 polynomial and the cosine
// from the square root of 1 - sine squared, with the sign of the half turn.
// The floats stand among the other parameters where retail's callers evaluate them: the EE passes
// them in their own registers, so only a caller's code shows their place.
void ComputeSinCos(f32 angle, f32* sinOut, f32* cosOut)
{
    // Whole half turns from -pi/2: the angle moved into -pi/2..pi/2.
    f32 halfTurns = (angle + HALF_PI) * INV_PI;
    s32 halfTurn = (s32)halfTurns;
    if (halfTurns < 0.0f) {
        halfTurn--;
    }
    angle -= (f32)halfTurn * PI;
    if (halfTurn & 1) {
        angle = -angle;
    }
    // sin(x) = x - x^3/6 + x^5/120 - x^7/5040 + x^9/362880, with fitted coefficients.
    f32 angleSquared = angle * angle;
    f32 sine = angle;
    angle *= angleSquared;
    sine += angle * -0.166666567f;
    angle *= angleSquared;
    sine += angle * 0.00833302550f;
    angle *= angleSquared;
    sine += angle * -0.000198074136f;
    angle *= angleSquared;
    sine += angle * 2.60188699e-06f;
    f32 cosine = Fpu::Sqrt(1.0f - sine * sine);
    if (halfTurn & 1) {
        *cosOut = -cosine;
    } else {
        *cosOut = cosine;
    }
    *sinOut = sine;
}

// The double version of TruncateFloat: rounds toward zero by clearing the fraction bits, adding 1.0
// when they were all ones.
double TruncateDouble(double x)
{
    DoubleBits bits;
    bits.d = x;
    s32 exponent = ((u16)(bits.u >> 52) & 0x7FF) - 0x3FF;
    if (exponent < 0) {
        return 0.0;
    }
    if (exponent < 52) {
        // Bits of the 52-bit fraction below the binary point.
        u64 fraction = ((u64)1 << (52 - exponent)) - 1;
        u64 mantissa = bits.u & ((u64)-1 >> 12);
        if ((mantissa & fraction) == fraction) {
            bits.u = (bits.u & ((u64)0xFFF0 << 48)) | (mantissa & ~fraction & ((u64)-1 >> 12));
            x = bits.d;
            x = AddDoubles(x, 1.0);
        } else {
            bits.u = (bits.u & ((u64)0xFFF0 << 48)) | (mantissa & ~fraction & ((u64)-1 >> 12));
            x = bits.d;
        }
    }
    return x;
}

// Rounds a float toward zero by clearing the fraction bits below the binary point (0 for |x| < 1);
// when the discarded bits were all ones it adds 1.0 to the result, as the original's runtime did.
f32 TruncateFloat(f32 x)
{
    f32 buf[2];
    u64* bitsPtr = (u64*)buf;
    buf[0] = x;
    u64 bits = *bitsPtr;
    u32 biasedExponent = (u32)((s64)(bits << 9) >> 32) & 0xFF;
    s32 exponent = (s32)biasedExponent - 0x7F;
    if (exponent < 0)
        return 0.0f;
    if (exponent < 23) {
        // Bits of the 23-bit fraction below the binary point.
        s32 mask = (s32)(((u64)1 << (23 - exponent)) - 1);
        s32 fraction = *(s32*)buf & 0x7FFFFF;
        if ((fraction & mask) == mask) {
            { u64 kept = (u64)(s64)(fraction & ~mask); *bitsPtr = (bits & (s32)0xFF800000) | kept; }
            buf[0] = buf[0] + 1.0f;
        } else {
            { u64 kept = (u64)(s64)(fraction & ~mask); *bitsPtr = (bits & (s32)0xFF800000) | kept; }
        }
    }
    return buf[0];
}

// x modulo y with the result always in 0..y (a negative remainder gets y added).
f32 WrapModulo(f32 x, f32 y)
{
    f32 remainder = FloatRemainder(x, y);
    if (remainder < 0.0f) {
        remainder += y;
    }
    return remainder;
}

// Fits c0 + c1 t + c2 t^2 through value0 at t = 0, value1 at t = 1 and valueAt at t = at and stores
// the three coefficients.
void FitQuadraticCurve(f32* coeffs, f32 value0, f32 value1, f32 at, f32 valueAt)
{
    f32 riseAt = valueAt - value0;
    f32 riseAtOne = value1 - value0;
    coeffs[0] = value0;
    f32 curvature = riseAt / at - riseAtOne;
    curvature = curvature / (at - 1.0f);
    coeffs[2] = curvature;
    coeffs[1] = riseAtOne - curvature;
}

// True when x is strictly between the range's lo and hi.
s32 IsInsideRange(ValueRange* span, f32 x)
{
    s32 inside = 0;
    if (span->lo < x) {
        if (x < span->hi) {
            inside = 1;
        }
    }
    return inside;
}

// True when x lies inside any of the count ranges in spans.
s32 IsInsideAnyRange(s32 count, ValueRange* spans, f32 x)
{
    for (s32 i = 0; i < count; i++) {
        if (IsInsideRange(&spans[i], x)) {
            return 1;
        }
    }
    return 0;
}

// x limited to the range's lo..hi.
f32 ClampToRange(ValueRange* span, f32 x)
{
    if (x < span->lo) {
        return span->lo;
    }
    if (span->hi < x) {
        return span->hi;
    }
    return x;
}

// qsort-style comparison of the floats two pointers refer to: 1, -1 or 0.
s32 CompareFloats(f32* a, f32* b)
{
    f32 left = *a;
    f32 right = *b;
    if (right < left) return 1;
    if (left < right) return -1;
    return 0;
}

// Does nothing; its one caller passes it the address of a 16-byte local of its frame.
void IgnoreStackLocal(Vec4* local)
{
}

// A sample FindLocalMinimum keeps: an argument and the function's value there.
struct MinimumSample {
    f32 x;
    f32 y;
};

typedef f32 (*MinimumFn)(void* ctx, f32 x);

// Finds a local minimum of fn(ctx, x) near x (outputs the position and the value in outX and outY):
// it brackets a minimum between lo and hi starting with step by shifting five samples toward the
// lower side, then narrows the bracket by ten bisection steps.
void FindLocalMinimum(MinimumFn fn, void* ctx, f32 x, f32 step, f32 lo, f32 hi, f32* outX, f32* outY)
{
    // The bracket's low end, the midpoint below the middle, the middle, the midpoint above it
    // and the high end.
    MinimumSample samples[5];
    x = x < lo ? lo : (hi < x ? hi : x);
    samples[0].x = lo >? x - step;
    samples[0].y = fn(ctx, samples[0].x);
    samples[2].x = x;
    samples[2].y = fn(ctx, samples[2].x);
    samples[4].x = hi <? x + step;
    samples[4].y = fn(ctx, samples[4].x);
    for (;;) {
        if (samples[0].y < samples[2].y) {
            samples[4] = samples[2];
            samples[2] = samples[0];
            samples[0].x = lo >? samples[2].x + samples[2].x - samples[4].x;
            samples[0].y = fn(ctx, samples[0].x);
        } else if (samples[4].y < samples[2].y) {
            samples[0] = samples[2];
            samples[2] = samples[4];
            samples[4].x = hi <? samples[2].x + samples[2].x - samples[0].x;
            samples[4].y = fn(ctx, samples[4].x);
        } else {
            break;
        }
    }
    for (s32 i = 9; i >= 0; i--) {
        samples[1].x = (samples[0].x + samples[2].x) * 0.5f;
        samples[1].y = fn(ctx, samples[1].x);
        samples[3].x = (samples[2].x + samples[4].x) * 0.5f;
        samples[3].y = fn(ctx, samples[3].x);
        if (samples[1].y < samples[2].y) {
            if (samples[1].y < samples[3].y) {
                samples[4] = samples[2];
                samples[2] = samples[1];
            } else {
                samples[0] = samples[2];
                samples[2] = samples[3];
            }
        } else if (samples[2].y <= samples[3].y) {
            samples[0] = samples[1];
            samples[4] = samples[3];
        } else {
            samples[0] = samples[2];
            samples[2] = samples[3];
        }
    }
    if (outX != 0) {
        *outX = samples[2].x;
    }
    if (outY != 0) {
        *outY = samples[2].y;
    }
}

LINKER_REMNANT(func_001EB458);

// The object id Mz. Ruby is found by (FindFirstObjectByIdGathered over the whole world).
#define MZ_RUBY_CLASS_ID 0x13
#define FIND_ANYWHERE 5 // FindFirstObjectByIdGathered's mode 5: every object of the id

// The dodge collider's walker keys [inference: idle, and judging Sly's answers].
enum MzRubyDodgeState {
    MZ_RUBY_DODGE_STATE_IDLE = 0x4CA,
    MZ_RUBY_DODGE_STATE_JUDGING = 0x4CB,
};

// The sound a note that hits Sly plays.
#define MZ_RUBY_SOUND_NOTE_HIT 0x51

// Mz. Ruby's music runs in bars of four beats.
#define MZ_RUBY_BEATS_PER_BAR 4.0f

// Start-up of the dodge collider: runs InitSwitchedCollider, then sets its timing window by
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

// Slot 10 of the dodge collider: loads the collider and resolves its link.
void LoadMzRubyDodgeCollider(MzRubyDodgeCollider* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, 1, g_mzRubyDodgeColliderLoadLinks);
}

// Copies the player's 0x580 block and its charm-loss object into the dodge collider.
void CopyPlayerAttachBlock(MzRubyDodgeCollider* self)
{
    self->data = g_player->data;
    self->charmLossObject = g_player->charmLossObject;
}

// Slot 16 of the dodge collider: starts the placed object, resolves its links, creates its
// state walker at MZ_RUBY_DODGE_STATE_IDLE and queues CopyPlayerAttachBlock for itself.
void StartMzRubyDodgeCollider(MzRubyDodgeCollider* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, 4, g_mzRubyDodgeColliderStartLinks);
    self->walker = CreateStateWalker((StateGraph*)self->walkerGraph, self, MZ_RUBY_DODGE_STATE_IDLE, 1);
    AppendQueuedCall(self->world, (void*)CopyPlayerAttachBlock, self, 0, 0);
}

// Slot 72 of the dodge collider: on activation starts judging and links it with the level's
// Mz. Ruby; on deactivation goes back to idle and sets the player's pulse fade duration to 2.0.
void HandleMzRubyDodgeColliderActivation(MzRubyDodgeCollider* self, void* active)
{
    HandleSwitchedColliderActivation(self, active);
    MzRubyBoss* boss = (MzRubyBoss*)FindFirstObjectByIdGathered(self->world, FIND_ANYWHERE, MZ_RUBY_CLASS_ID, 0);
    if (active != 0) {
        SetStateWalkerTarget((StateWalker*)self->walker, MZ_RUBY_DODGE_STATE_JUDGING);
        boss->dodgeCollider = self;
        self->boss = boss;
    } else {
        SetStateWalkerTarget((StateWalker*)self->walker, MZ_RUBY_DODGE_STATE_IDLE);
        g_player->pulseFadeDuration = 2.0f;
    }
}

// Callback of the dodge collider's knockback (a missed note): pushes the player back and to the
// side, turns them to face the collider (the heading of the push plus pi) and knocks them back.
void ContinueMzRubyDodgeColliderRequest(PlacedObject* from, Player* self)
{
    Vec4 dir;
    Vu0::Q(dir) = Vu0::MulXSum(Vu0::Q(from->worldRot.r[0]), Vu0::Scalar(-g_beatPressRequestSideSpeed), Vu0::Q(from->worldRot.r[2]), Vu0::ScalarAt(g_beatPressRequestUpSpeed));
    self->desc02()->setVelocity(self, &dir);
    self->heading = WrapAngle(ArctangentOfRatio(dir.y, dir.x) + PI);
    TurnColliderTowardHeading(self);
    SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK);
}

// Judges Sly's answers to Mz. Ruby's notes each frame. While judging, a press of Square, Triangle,
// Circle or Cross (MzRubyNote) is a dodge when the next expected press has that note and its beat
// is within half the timing window of her bar position (4 beats a bar), else sound 0x7B plays.
// Also places player and collider at the frame anchor and handles missed entries.
void JudgeMzRubyDodgeInput(MzRubyDodgeCollider* self, PadRecord* in, f32 dt)
{
    // Hold Sly and the collider on the anchor's frame.
    if (self->frameAnchor != 0 && g_player != 0) {
        Vec4U pos;
        Mat3U mat;
        GetObjectWorldPosition((BaseObject*)self->frameAnchor, (Vec4*)&pos);
        GetObjectWorldRotation((BaseObject*)self->frameAnchor, (Mat3*)&mat);
        g_player->desc02()->setPosition(g_player, (Vec4*)&pos);
        g_player->desc02()->setRotation(g_player, (Mat3*)&mat);
        self->desc02()->setPosition(self, (Vec4*)&pos);
        self->desc02()->setRotation(self, (Mat3*)&mat);
    }
    // A face button pressed now: keep it when it is the next note and lands within the window.
    if (self->judging != 0) {
        u32 pressed = in->flags;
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
                    MzRubyBoss* boss = ((MzRubyBoss*)self->boss);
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
                StartSoundEffect(WARP_SOUND_REFUSE, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            }
        }
    }
    // The next expected note: a kept press plays its dodge; once its window has passed without
    // one, the note hits Sly.
    if (self->nextEntry < self->entryCount) {
        MzRubyExpectedPress* expected = &self->entries[self->nextEntry];
        MzRubyBoss* boss = ((MzRubyBoss*)self->boss);
        f32 beatNow = (f32)boss->bar * MZ_RUBY_BEATS_PER_BAR + boss->barPosition;
        f32 window = self->timingWindowBeats;
        if (self->pressedNote == expected->note && __builtin_fabsf(expected->beat - self->pressBeat) < window * 0.5f) {
            SetStateWalkerTarget((StateWalker*)self->walker, g_mzRubyDodgeStates[self->pressedNote]);
            StartSoundEffect(g_mzRubyDodgeSounds[self->pressedNote], 0, 0, 0, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f, 0, 0);
        } else {
            if (!(beatNow - expected->beat > window * 0.5f)) {
                return;
            }
            StartSoundEffect(MZ_RUBY_SOUND_NOTE_HIT, 0, 0, 0, 30000.0f, 20000.0f, 1.5f, 0.3f, 0.0f, 0, 0);
            // No charm: Sly is knocked back, Mz. Ruby stops the song and taunts.
            if (HasLuckyCharm() == 0 && self->desc05()->isImmuneToHit(self, HIT_KIND_KNOCKBACK) == 0) {
                HitRequest hit;
                MzRubyBoss* ruby;
                ActivateSwitchedCollider(g_player);
                InitHitRequest(&hit, HIT_KIND_KNOCKBACK, self);
                hit.callback = (void (*)(void))ContinueMzRubyDodgeColliderRequest;
                g_player->desc05()->applyHit(g_player, &hit);
                ruby = (MzRubyBoss*)FindFirstObjectByIdGathered(self->world, FIND_ANYWHERE, MZ_RUBY_CLASS_ID, 0);
                EndMzRubyBossTimeline(ruby);
                ruby->tauntTime = g_gameClock.time;
                SetCachedVoiceParam(2, 1);
                goto advance; // the entry is spent without the Cross hand-back below
            }
            // A charm takes the hit: Sly pulses until the end of the current response.
            if (self->desc05()->isImmuneToHit(self, HIT_KIND_KNOCKBACK) == 0) {
                MzRubyTimeline* timeline;
                self->desc05()->finishHit(self);
                Player* player = g_player;
                self->charmSpent = 1;
                player->pulseActive = 1;
                f32 now = g_gameClock.time;
                player->pulseFadeStart = now;
                player->pulseStartTime = now;
                timeline = ((MzRubyBoss*)self->boss)->timeline;
                player->pulseFadeDuration = 2.0f;
                if (timeline != 0) {
                    s32 j = timeline->nextEntry;
                    while (j < timeline->entryCount) {
                        TimelineEntry* entry = &((TimelineEntry*)timeline->entries)[j];
                        if (entry->kind == MZ_RUBY_TIMELINE_RESPONSE_END) break;
                        j++;
                    }
                    if (j < timeline->entryCount) {
                        TimelineEntry* end = &((TimelineEntry*)timeline->entries)[j];
                        MzRubyBoss* owner = ((MzRubyBoss*)self->boss);
                        g_player->pulseFadeDuration = ((f32)end->bar * MZ_RUBY_BEATS_PER_BAR + end->beat - ((f32)owner->bar * MZ_RUBY_BEATS_PER_BAR + owner->barPosition)) * owner->beatLength;
                    }
                }
            }
        }
        // After a Cross note Sly is the active collider again and takes the queued entries.
        if (expected->note == MZ_RUBY_NOTE_CROSS) {
            ActivateSwitchedCollider(g_player);
            BindEntryQueueToObject(self->entryQueue, g_player);
            self->entryQueue = 0;
        }
    advance:
        self->nextEntry++;
        if (self->nextEntry == self->entryCount) {
            self->nextEntry = 0;
            self->entryCount = 0;
        }
    }
}

// Slot 75 of the dodge collider: a request is blocked while BUTTON_CODE_FLAG_BLOCK_REQUESTS or the
// pad-select hold is set, or after its run has ended.
s32 IsMzRubyDodgeColliderImmuneToHit(MzRubyDodgeCollider* self)
{
    if (g_buttonCodeFlags & BUTTON_CODE_FLAG_BLOCK_REQUESTS) return 1;
    if (IsPadSelectFlagHeld(self->world) == 0) return self->charmSpent != 0;
    return 1;
}

// Appends an eight-byte (time, direction) entry to the collider's list of beats that
// JudgeMzRubyDodgeInput works through.
void AppendMzRubyExpectedPress(MzRubyDodgeCollider* list, const U64P* src)
{
    s32 index = list->entryCount;
    list->entryCount = index + 1;
    U64P* dst = (U64P*)&list->entries[index];
    *dst = *src;
}

// Slot 0x140 of the dodge collider: takes no request (returns 0).
s32 ApplyHitToMzRubyDodgeCollider(void)
{
    return 0;
}

// GetMzRubyDodgeColliderPositionAt and GetMzRubyDodgeColliderRotationAt read their frameAnchor
// as a transform object: its parent placed at a time, its pos in the parent's frame and the
// rotation (rot) that turns the parent's.

// Position and velocity of the collider at time t: the plain placed-object answer, or, when it is
// anchored to a point on another object, that point's position and velocity in the other object's
// frame at t.
void GetMzRubyDodgeColliderPositionAt(MzRubyDodgeCollider* self, f32 t, Vec4* pos, Vec4* vel)
{
    if (self->frameAnchor == 0) {
        GetPlacedObjectPositionAt(self, t, pos, vel);
        return;
    }
    Vec4 parentPos;
    Mat3 parentRot;
    Vec4 parentVel;
    Vec4 parentSpin;
    ComputeObjectFrameAtTime((PlacedObject*)(((TransformObject*)self->frameAnchor)->parent), 0, t, &parentPos, &parentRot, &parentVel, &parentSpin);
    // The anchor point carried by the parent: rotated offset, and the spin's velocity at it.
    Vu0::Q(*pos) = Vu0::Add(Vu0::Q(parentPos), Vu0::Rotate(parentRot, Vu0::Q(((TransformObject*)self->frameAnchor)->pos)));
    Vu0::Q(*vel) = Vu0::Add(Vu0::Q(parentVel), Vu0::Cross(Vu0::Q(parentSpin), Vu0::Q(((TransformObject*)self->frameAnchor)->pos)));
}

// Gives the press collider's rotation and spin at t seconds from now: those of a placed object when
// it has no frame anchor, otherwise the anchor object's frame at that time composed with the
// anchor's own rotation, and the object's spin.
void GetMzRubyDodgeColliderRotationAt(MzRubyDodgeCollider* self, f32 t, Mat3* rot, Vec4* spin)
{
    if (self->frameAnchor == 0) {
        GetPlacedObjectRotationAt(self, t, rot, spin);
        return;
    }
    Mat3 parentRot;
    Vec4 parentSpin;
    ComputeObjectFrameAtTime((PlacedObject*)(((TransformObject*)self->frameAnchor)->parent), 0, t, 0, &parentRot, 0, &parentSpin);
    TransformObject* anchor = (TransformObject*)self->frameAnchor;
    MulRotationRowsIndexed(rot, parentRot, anchor->rot);
    *spin = parentSpin;
}

// g_mzRubyMusicSyncState: Mz. Ruby's beat clock waiting for the music to reach a section.
enum MzRubyMusicSync {
    MZ_RUBY_MUSIC_IN_SYNC = 0,
    MZ_RUBY_MUSIC_REQUESTED = 1, // a section asked for (g_mzRubyPendingMusicSection)
    MZ_RUBY_MUSIC_REACHED = 2,   // the music is there: restart the clock and the pending timeline
};

// Slot 0 of Mz. Ruby: runs InitAgent, starts at 60 beats a minute with 8 beats per span,
// allocates the 0x400-byte tempo entry array and stops the staged bank voice.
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
    StopStagedBankVoice();
    g_mzRubyMusicSyncState = MZ_RUBY_MUSIC_REACHED; // start the clock on the first update
    g_mzRubyPendingMusicSection = 0;
}

// Slot 10 of Mz. Ruby: loads the agent, then resolves its four clips from the table of clip
// ids.
void LoadMzRubyBoss(MzRubyBoss* self, void* reader)
{
    LoadAgent(self, reader);
    for (s32 i = 0; i < 4; i++) {
        self->noteClips[i] = (Animation*)ResolveAgentClip(self, g_mzRubyBossNoteClipIds[i]);
    }
}

// Starts Mz. Ruby: she becomes the world's active follower, resolves its links,
// creates its state walker (with itself as listener) and copies the table of nine keyed object
// references, finding each object by its id in the world.
void StartMzRubyBoss(MzRubyBoss* self)
{
    StartAgent(self);
    SetWorldActiveFollower(self->world, self);
    ResolveObjectLinks(self, 5, g_mzRubyBossStartLinks);
    void* walker = CreateStateWalker((StateGraph*)self->walkerGraph, 0, -1, 0);
    self->walker = walker;
    AddStateWalkerListener((StateWalker*)walker, (PlacedObject**)self);
    self->keyedCount = 9;
    self->keyedObjects = CopyToFrontMemory(0x6C, g_mzRubyBossObjectRefs);
    s32 i = 0;
    if (self->keyedCount > 0) {
        s32 offset = 0;
        do {
            // A byte offset rather than an index: retail steps a pointer by 12.
            TempoObjectRef* ref = (TempoObjectRef*)((u8*)self->keyedObjects + offset);
            ref->obj = FindFirstObjectById(self->world, 1, ref->id, self);
            i++;
            offset += sizeof(TempoObjectRef);
        } while (i < self->keyedCount);
    }
}

// Slot 7 of Mz. Ruby: leaves the world's switched colliders.
void UnregisterMzRubyBoss(MzRubyBoss* self)
{
    UnregisterSwitchedCollider(self);
}

// Slot 6 of Mz. Ruby: joins the world's switched colliders.
void RegisterMzRubyBoss(MzRubyBoss* self)
{
    RegisterSwitchedCollider(self);
}

// Slot 93 of Mz. Ruby: whether she may attack now, by her stage. Casting, she attacks once a note's
// clip is pending; in a slam stage only on a beat: a closed gate is armed (MZ_RUBY_SLAM_GATE_WAITING,
// opened by UpdateMzRubyBoss on the next beat) and an open one lets her attack.
// The gotos share retail's return blocks: the structured forms tried move its jump table's targets.
s32 CanMzRubyBossAttackTarget(MzRubyBoss* self)
{
    s32 stage[4];
    GetStateWalkerCurrentKey((StateWalker*)self->walker, stage);
    switch (stage[0]) {
    case MZ_RUBY_STAGE_CAST_1:
    case MZ_RUBY_STAGE_CAST_2:
    case MZ_RUBY_STAGE_CAST_3:
    case MZ_RUBY_STAGE_CAST_4:
        if (self->castClip == 0) goto refuse;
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

// Slot 0x16C of Mz. Ruby: always 1.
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

// Mz. Ruby's ring: the block's defaults are built once, as a function-local static with
// a brace initialiser (include/ring_params.h), and copied for each draw, where rows 1 and 2 are
// scaled by the agent's level. DrawMzRubyBoss queues it as a deferred request's callback, the
// agent the request's argument.
void DrawMzRubyBossHurtRing(DeferredRequest* request)
{
    MzRubyBoss* agent = (MzRubyBoss*)request->arg;
    static RingParams defaults = {
        1, 10.0f, 0.25f,
        {
            { { 0.0f, 0.0f, 0.0f }, 0.0f, 100.0f, RingColor(0x80FFFFFF) },
            { { 0.0f, 0.5f, 0.0f }, 0.0f, 50.0f, RingColor(0x80FFFFFF) },
            { { 500.0f, 1.0f, 0.0f }, 1.0f, -100.0f, RingColor(0x80FFFFFF) },
        },
    };
    if (agent->rampNode != 0) {
        RingParams params = defaults;
        params.textures[0] = 0;
        params.textures[1] = FindAnimRecord(0x15D);
        f32 level = agent->rampNode->level;
        StoreScaledQuadword(&params.rows[1].shape, level * level, &params.rows[1].shape);
        StoreScaledQuadword(&params.rows[2].shape, agent->rampNode->level, &params.rows[2].shape);
        DrawAngleSortedRing((Vec4*)&agent->worldPos, 7, (Point2*)g_ringSevenPoints, agent->keyedCount, (RingAnchor*)agent->keyedObjects, &params, request);
    }
}

// The file's data from here on follows the static's guard (D_00275DB4) in retail's .data.
// size: s32 state compared/assigned in 001EC000
s32 g_mzRubyMusicSyncState = 0;
INCLUDE_DATA(D_00275DBC);
s32 g_unpackBytesPerElement[16] = { 4, 2, 1, -1, 8, 4, 2, -1, 12, 6, 3, -1, 16, 8, 4, 2 };
s32 g_stateResetObjectLinks[92] = { 2, 0x2EB, 0x2DC };
// word read whole / address only, 4 bytes to next label
ScreenFade g_screenFade = { 0 };
f32 g_scaleTargetSmall = 0.5f;
// Globals defined from C.
s32 g_warpSlotKindMasks[6] = { 0, 2, 4, 4, 4, 0 };
ObjectLink g_warpPageLinks[52] = {
    { 0x2, 0x1CB, 0x2E4 },
    { 0x2, 0x1CC, 0x2E8 },
    { 0x2, 0x1CD, 0x2F8 },
    { 0x2, 0x1CE, 0x32C },
    { 0x2, 0x1CF, 0x360 },
    { 0x2, 0x1D0, 0x394 },
    { 0x2, 0x1D1, 0x3C8 },
    { 0x2, 0x1D2, 0x3FC },
    { 0x2, 0x1D3, 0x430 },
    { 0x2, 0x1D4, 0x464 },
    { 0x2, 0x1D5, 0x498 },
    { 0x2, 0x1D6, 0x500 },
    { 0x2, 0x1E2, 0x304 },
    { 0x2, 0x1E3, 0x338 },
    { 0x2, 0x1E4, 0x36C },
    { 0x2, 0x1E5, 0x3A0 },
    { 0x2, 0x1E6, 0x3D4 },
    { 0x2, 0x1E7, 0x408 },
    { 0x2, 0x1E8, 0x43C },
    { 0x2, 0x1E9, 0x470 },
    { 0x2, 0x1EA, 0x4A4 },
    { 0x2, 0x1EC, 0x50C },
    { 0x2, 0x1EB, 0x4D8 },
    { 0x2, 0x1D7, 0x2FC },
    { 0x2, 0x1D8, 0x330 },
    { 0x2, 0x1D9, 0x364 },
    { 0x2, 0x1DA, 0x398 },
    { 0x2, 0x1DB, 0x3CC },
    { 0x2, 0x1DC, 0x400 },
    { 0x2, 0x1DD, 0x434 },
    { 0x2, 0x1DE, 0x468 },
    { 0x2, 0x1DF, 0x49C },
    { 0x2, 0x1E1, 0x504 },
    { 0x2, 0x1E0, 0x4D0 },
    { 0x2, 0x1F8, 0x310 },
    { 0x2, 0x1F9, 0x378 },
    { 0x2, 0x1FA, 0x3AC },
    { 0x2, 0x1FB, 0x3E0 },
    { 0x2, 0x1FC, 0x414 },
    { 0x2, 0x1FD, 0x448 },
    { 0x2, 0x1FE, 0x47C },
    { 0x2, 0x1FF, 0x4B0 },
    { 0x2, 0x1ED, 0x30C },
    { 0x2, 0x1EE, 0x340 },
    { 0x2, 0x1EF, 0x374 },
    { 0x2, 0x1F0, 0x3A8 },
    { 0x2, 0x1F1, 0x3DC },
    { 0x2, 0x1F2, 0x410 },
    { 0x2, 0x1F3, 0x444 },
    { 0x2, 0x1F4, 0x478 },
    { 0x2, 0x1F5, 0x4AC },
    { 0x2, 0x1F7, 0x514 },
};
s32 g_pendingWarpEntry = -1;
f32 g_warpPointRamp[4] = { 600.0f, 0.0f, 0.25f, 0.0f };
f32 g_warpDimRamp[4] = { 2.0f, 0.0f, 0.100000001f, 0.0f };
f32 g_warpLevelRampKind2[4] = { 2.0f, 0.0f, 0.100000001f, 0.0f };
f32 g_warpLevelRamp[4] = { 1.0f, 0.0f, 0.200000003f, 0.0f };
s32 g_warpCursorTable1[11][4] = {
    { 1, 10, 10, 5 },
    { 2, 0, 3, 5 },
    { -1, 1, 3, 5 },
    { 2, 10, -1, 1 },
    { 8, -1, 5, 7 },
    { 2, 0, 1, 4 },
    { -1, 7, 7, 8 },
    { 6, 8, 4, 6 },
    { 6, -1, 7, -1 },
    { -1, -1, -1, -1 },
    { 0, -1, -1, 0 }
};
s32 g_warpCursorTable2[11][4] = {
    { 4, 10, 4, 10 },
    { 8, 0, 4, 3 },
    { 5, 3, 1, -1 },
    { 2, 10, 1, -1 },
    { 7, 0, -1, 1 },
    { 8, 2, 8, -1 },
    { 8, 7, -1, 8 },
    { 6, 4, -1, 1 },
    { -1, 1, 6, 5 },
    { -1, -1, -1, -1 },
    { 3, -1, 0, -1 }
};
s32 g_warpCursorTable3[11][4] = {
    { 1, 10, 10, 1 },
    { 3, 0, 7, 2 },
    { 4, 0, 1, -1 },
    { 8, 1, 1, 4 },
    { 3, 2, 1, 2 },
    { 6, 10, -1, 8 },
    { -1, 5, -1, 8 },
    { -1, 0, 8, 1 },
    { -1, 7, 5, 7 },
    { -1, -1, -1, -1 },
    { 5, -1, -1, 0 }
};
s32 g_warpCursorTable4[11][4] = {
    { 1, 10, 10, 2 },
    { 7, 0, 4, 2 },
    { 5, 0, 1, 5 },
    { 8, 4, -1, 4 },
    { 3, 10, 3, 1 },
    { 6, 2, 1, -1 },
    { -1, 5, 7, -1 },
    { 8, 1, 8, 6 },
    { -1, 4, 3, 1 },
    { -1, -1, -1, -1 },
    { 4, -1, -1, 0 }
};
s32 g_warpCursorTable5[11][4] = {
    { 2, 10, 2, 4 },
    { -1, -1, -1, -1 },
    { 3, 0, -1, 3 },
    { 8, 0, 2, 4 },
    { 5, 0, 3, 5 },
    { 6, 4, 4, -1 },
    { 8, 5, 8, -1 },
    { -1, -1, -1, -1 },
    { -1, 3, -1, 6 },
    { -1, -1, -1, -1 },
    { 0, -1, -1, 0 }
};
s32 (*g_warpCursorTables[6])[4] = { 0, (s32(*)[4])g_warpCursorTable1, (s32(*)[4])g_warpCursorTable2, (s32(*)[4])g_warpCursorTable3, (s32(*)[4])g_warpCursorTable4, (s32(*)[4])g_warpCursorTable5 };
#ifndef VERSION_EU
// PAL has no style here (its InitWarpMenu draws without one): its static initialiser only
// sets g_warpInnerCircleScale.
BuiltFrameStyle g_warpTextStyle(FRAME_LINE_DOUBLE, 2, 1, 0.3f);
#endif
INCLUDE_DATA(D_0027663C);
#ifdef VERSION_EU
// PAL's own addresses for these two, which the tools do not pair with US's (VERSION_NAME).
f32 D_eu_0027FDAC = 24.0f;
f32 D_eu_0027FDB0 = D_eu_0027FDAC * 0.75f;
#else
f32 g_warpCircleScale = 24.0f;
f32 g_warpInnerCircleScale = g_warpCircleScale * 0.75f;
#endif
s32 g_pendingWarpEntryAtEnd = 0;
char D_00276658[8] = "jojo";
char D_00276660[16] = "08/24/02 22:06";
char D_00276670[12] = "0824.2206";

// Slot 0xA0 of Mz. Ruby: while hurt she builds her own placed-object transform with its inner fade
// cleared and applies that, otherwise it applies the one given.
void ApplyMzRubyBossTransform(MzRubyBoss* self, void* cam, void* xf)
{
    ScaledTransform own;
    void* applied = xf;
    if (self->state == AGENT_STATE_HURT) {
        BuildPlacedObjectTransform(self, (Quad16*)xf, &own);
        *(s32*)&own.innerFade = 0;
        applied = &own;
    }
    ApplyPlacedObjectTransform(self, (Camera*)cam, (ScaledTransform*)applied);
}

// Slot 37 of Mz. Ruby: draws the agent, and while hurt also queues a deferred request (group
// 0xD, sorted by its distance along the camera's view) that draws the boss's ring.
void DrawMzRubyBoss(MzRubyBoss* self, Camera* cam, void* matrix)
{
    DrawAgent(self, cam, matrix);
    if (self->state == AGENT_STATE_HURT) {
        DeferredRequest request;
        FillMemory(&request, 0, sizeof(request));
        f32 depth = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(cam->position)), Vu0::Q(cam->rotation)));
        request.group = 0xD;
        request.depth = depth;
        request.arg = self;
        request.callback = (void*)DrawMzRubyBossHurtRing;
        QueueDeferredRequest(&request);
    }
}

// Slot 91 of Mz. Ruby: runs LeaveAgentState; leaving an attack or a hit closes the slam gate, and
// a hit in a slam stage moves her on to the stage after it (MZ_RUBY_STAGE_AFTER_HIT_1 to 3).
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
        GetStateWalkerCurrentKey((StateWalker*)(self->walker), &stage);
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
        SetStateWalkerTarget((StateWalker*)(self->walker), nextStage);
    } else {
        self->slamGate = MZ_RUBY_SLAM_GATE_CLOSED;
    }
}

// Called by a script built-in: lowers the gauge bar's count, sets the boss's hits left to 2 and
// snaps the bar's fill to its target.
void DecrementMzRubyBossGauge(MzRubyBoss* self)
{
    GaugeBar* gauge = &g_gaugeBarElement;
    DecrementGaugeCount((GaugeBar*)&g_gaugeBarElement);
    self->hitsLeft = 2;
    gauge->fill = gauge->fillTarget;
}

// Mz. Ruby enters a state: an attack in a cast stage plays the pending note's clip; a hit or her
// defeat lowers her power meter (defeat also marks the boss beaten and saves); then the base agent
// state is entered and, for an attack, idling or facing, the state player's start time and speed
// follow her beat clock by stage.
void EnterMzRubyBossState(MzRubyBoss* self, s32 evt, Animation* clip)
{
    s32 stage[3];
    switch (self->state) {
    case AGENT_STATE_ATTACK:
        GetStateWalkerCurrentKey((StateWalker*)self->walker, &stage[0]);
        switch (stage[0]) {
        case MZ_RUBY_STAGE_CAST_1:
        case MZ_RUBY_STAGE_CAST_2:
        case MZ_RUBY_STAGE_CAST_3:
        case MZ_RUBY_STAGE_CAST_4:
            clip = self->castClip;
            self->castClip = 0;
            break;
        }
        break;
    case AGENT_STATE_HURT:
        DecrementGaugeCount(&g_gaugeBarElement);
        break;
    case AGENT_STATE_DEFEATED:
        DecrementGaugeCount(&g_gaugeBarElement);
        MarkBossBeaten(3); // the third boss
        StartMemoryCardSave(&g_memoryCard);
        break;
    }
    EnterAgentState(self, evt, clip);
    switch (self->state) {
    case AGENT_STATE_ATTACK: {
        // A slam's clip spans the slam's beats: two in the first round, a bar in the others.
        GetStateWalkerCurrentKey((StateWalker*)self->walker, &stage[1]);
        f32 startTime;
        switch (stage[1]) {
        case MZ_RUBY_STAGE_SLAM_1:
            startTime = 0.083333336f; // 1/12 s
            ((AnimationPlayer*)self->statePlayer)->speed = ((AnimationPlayer*)self->statePlayer)->anim->length / (self->beatLength + self->beatLength);
            break;
        case MZ_RUBY_STAGE_SLAM_2:
        case MZ_RUBY_STAGE_SLAM_3:
        case MZ_RUBY_STAGE_SLAM_4:
            startTime = 0.083333336f;
            ((AnimationPlayer*)self->statePlayer)->speed = ((AnimationPlayer*)self->statePlayer)->anim->length / (self->beatLength * MZ_RUBY_BEATS_PER_BAR);
            break;
        default:
            return;
        }
        ((AnimationPlayer*)self->statePlayer)->time = startTime;
        break;
    }
    case AGENT_STATE_IDLE:
    case AGENT_STATE_FACE_TARGET: {
        // The idle clip loops once a bar, every two beats in the intro and the cast stages, and
        // starts at her place in the bar.
        s32 beatsPerLoop = 4;
        GetStateWalkerCurrentKey((StateWalker*)self->walker, &stage[2]);
        if (stage[2] < MZ_RUBY_STAGE_AFTER_HIT_1) {
            if (stage[2] >= MZ_RUBY_STAGE_INTRO) beatsPerLoop = 2;
        }
        AddMzRubyBossSyncedPlayer(self, ((AnimationPlayer*)self->statePlayer), beatsPerLoop);
        // Both arms compile identically: jump2 cross-jumps them after reload, deletes the branch
        // and leaves its compare constant, the dead "li v0,2" retail has after the call.
        if (beatsPerLoop == 2) ((AnimationPlayer*)self->statePlayer)->time = ((AnimationPlayer*)self->statePlayer)->anim->length * (self->barPosition / (f32)beatsPerLoop);
        else ((AnimationPlayer*)self->statePlayer)->time = ((AnimationPlayer*)self->statePlayer)->anim->length * (self->barPosition / (f32)beatsPerLoop);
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
// The dead "li v0,1" is the compare constant of the if/else below. Both arms set clip, which the
// next statement sets again (the same choice, by index): flow deletes the two loads as dead,
// but the branch keeps its two empty arms through reload and sched2, and jump2, which deletes
// it, leaves the constant (docs/toolchain/alias-classes.md, "A merged arm keeps its place").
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
    AppendMzRubyExpectedPress(self->dodgeCollider, (const U64P*)&expected);
}

// The notification kinds HandleMzRubyBossNotification answers [inference: from their senders].
enum MzRubyNotification {
    MZ_RUBY_NOTIFY_PLAYER_ENDED = 6,     // an animation player finished
    MZ_RUBY_NOTIFY_CLIP_EVENT = 0x13,    // an event of a playing clip
    MZ_RUBY_NOTIFY_STAGE_CHANGED = 0x14, // a state walker moved to a new key
};
#define MZ_RUBY_THROW_EVENT 0x1A5 // the event of her cast clip where the note leaves her

// Handles Mz. Ruby's notifications: her cast clip's throw event launches the note from its pool
// toward the dodge collider's target for it, with a speed that arrives on Sly's beat; an ended
// player is dropped from her beat-synced list; a stage change picks the music's section (0 to 10)
// for the cached voice parameter. Then the agent's own handling runs.
void HandleMzRubyBossNotification(MzRubyBoss* self, s32 kind, AgentNotification* rec)
{
    Vec4 launchPos;
    Mat3 launchRot;
    Mat3 targetRot;
    Vec4 targetPos;
    s32 key;
    s32 voice;

    switch (kind) {
    // Her cast reaches the throw: launch the note so that it reaches its target on Sly's beat.
    case MZ_RUBY_NOTIFY_CLIP_EVENT:
        if (rec->source == self->statePlayer && rec->code == MZ_RUBY_THROW_EVENT) {
            ObjectPool* pool = self->notePools[self->castNote];
            ChooseObjectPoolItem(pool);
            ObjectPoolLaunch* launch = &pool->launch;
            // Seconds to the middle of the answer's timing window.
            f32 halfBeat = self->beatLength * 0.5f;
            f32 flightTime = self->responseDelaySeconds + self->castTime - g_gameClock.time + ((MzRubyDodgeCollider*)self->dodgeCollider)->timingWindowBeats * halfBeat;
            u8* note = (u8*)pool->chosenObject;
            TransformObject* target = (TransformObject*)((MzRubyDodgeCollider*)self->dodgeCollider)->noteTargets[self->castNote];
            GetObjectPoolLaunchTransform(launch, &launchPos, launchRot.r, 0);
            // Where the target will be when the note arrives.
            ComputeObjectFrameAtTime((PlacedObject*)target->parent, 0, flightTime, &targetPos, &targetRot, 0, 0);
            Vu0::Q(pool->target.point) = Vu0::Add(Vu0::Q(targetPos), Vu0::Rotate(targetRot, Vu0::Q(target->pos)));
            f32 speed = Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vu0::Q(launchPos), Vu0::Q(pool->target.point)))) / flightTime;
            // the object's class is not known
            *(f32*)(note + 0x690) = speed;
            *(f32*)(note + 0x6F0) = speed;
            launch->lifetime = flightTime * 1.25f;
            LaunchChosenPoolObject(pool, 1);
            return;
        }
        break;
    // A beat-synced animation player ended: drop it from the list.
    case MZ_RUBY_NOTIFY_PLAYER_ENDED: {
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
    case MZ_RUBY_NOTIFY_STAGE_CHANGED:
        if ((void*)rec == self->walker) {
            GetStateWalkerCurrentKey((StateWalker*)rec, &key);
            switch (key) {
            case MZ_RUBY_STAGE_INTRO: voice = 0; break;
            case MZ_RUBY_STAGE_CAST_1: voice = 1; break;
            case MZ_RUBY_STAGE_SLAM_1: voice = 2; break;
            case MZ_RUBY_STAGE_AFTER_HIT_1: voice = 3; break;
            case MZ_RUBY_STAGE_CAST_2: voice = 4; break;
            case MZ_RUBY_STAGE_SLAM_2:
            case MZ_RUBY_STAGE_AFTER_HIT_2: voice = 5; break;
            case MZ_RUBY_STAGE_CAST_3: voice = 6; break;
            case MZ_RUBY_STAGE_SLAM_3:
            case MZ_RUBY_STAGE_AFTER_HIT_3: voice = 7; break;
            case MZ_RUBY_STAGE_CAST_4: voice = 8; break;
            case MZ_RUBY_STAGE_SLAM_4: voice = 9; break;
            case MZ_RUBY_STAGE_DEFEATED: voice = 10; break;
            }
            if (voice != GetCachedVoiceParam(0)) {
                g_mzRubyPendingMusicSection = voice;
                g_mzRubyMusicSyncState = MZ_RUBY_MUSIC_REQUESTED;
                SetCachedVoiceParam(0, voice);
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

// Per-frame tempo of Mz. Ruby after the agent update: keeps the beat clock (beats, bars of four,
// new beat length at the bar end), restarts it with the pending timeline once the music reaches
// the section asked for, runs the timeline's due entries and queues SyncMzRubyBossPlayersToBeat.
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
        if (pending != 0) {
            self->pendingTimeline = 0;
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
            GetStateWalkerCurrentKey((StateWalker*)self->walker, &stage);
            // In a slam stage (written out: an inline helper changes the code).
            if (stage == MZ_RUBY_STAGE_SLAM_2 || (stage < MZ_RUBY_STAGE_AFTER_HIT_2 ? stage == MZ_RUBY_STAGE_SLAM_1 : (stage == MZ_RUBY_STAGE_SLAM_3 || stage == MZ_RUBY_STAGE_SLAM_4))) self->slamGate = MZ_RUBY_SLAM_GATE_OPEN;
        }
        self->nextBeatTime = self->nextBeatTime + self->beatLength;
    }
    self->barPosition = (f32)self->beatInBar + (g_gameClock.time - self->lastBeatTime) / self->beatLength;
    if (self->timeline != 0) RunDueMzRubyTimelineEntries(self->timeline);
    // Wait for the music to report the section asked for before restarting the clock.
    if (g_mzRubyMusicSyncState == MZ_RUBY_MUSIC_REQUESTED) {
        RefreshCachedVoiceParam(1, 0);
        if (GetCachedVoiceParam(1) == g_mzRubyPendingMusicSection) g_mzRubyMusicSyncState = MZ_RUBY_MUSIC_REACHED;
    }
    AppendQueuedCall(self->world, (void*)(void (*)(MzRubyBoss*))SyncMzRubyBossPlayersToBeat, self, 0, 0);
}

// Shows her power meter while she is in a slam stage (MZ_RUBY_STAGE_SLAM_1 to 4) and the menus and
// fade are clear, else hides it.
void ShowMzRubyBossGauge(MzRubyBoss* self)
{
    s32 stage;
    GetStateWalkerCurrentKey((StateWalker*)self->walker, &stage);
    s32 shown = 0;
    // In a slam stage (written out: an inline helper changes the code).
    if (stage == MZ_RUBY_STAGE_SLAM_2 || (stage < MZ_RUBY_STAGE_AFTER_HIT_2 ? stage == MZ_RUBY_STAGE_SLAM_1 : (stage == MZ_RUBY_STAGE_SLAM_3 || stage == MZ_RUBY_STAGE_SLAM_4))) {
        shown = AreMenusAndFadeClear();
    }
    if (shown) g_gaugeBarElement.vt->show(&g_gaugeBarElement);
    else g_gaugeBarElement.vt->hide(&g_gaugeBarElement);
}

// Slot 94 of Mz. Ruby: chasing or facing Sly she heads for her face object (or stays where she
// is without one); otherwise the agent's usual goal.
void UpdateMzRubyBossGoal(MzRubyBoss* self, s32 flag)
{
    s32 goal[4];
    s32 state = self->state;
    switch (state) {
    case AGENT_STATE_CHASE:
    case AGENT_STATE_FACE_TARGET: {
        void* faceObject = self->faceObject;
        if (faceObject != 0) {
            GetObjectWorldPosition((BaseObject*)faceObject, (Vec4*)goal);
            SetAgentGoalPoint(self, (Vec4*)goal);
        } else {
            SetAgentGoalPoint(self, &self->worldPos);
        }
        return;
    }
    }
    UpdateAgentGoal(self, flag);
}

// Per-frame facing of Mz. Ruby by her stage: in a cast stage she faces the active collider; in the
// intro and after a hit (facing or attacking) the way her face object points; in a slam stage
// (facing or attacking) away from the collider.
// Otherwise it runs the generic agent state update.
void UpdateMzRubyBossState(MzRubyBoss* self)
{
    Vec4 diff;
    Mat3U rotation;
    s32 stage;
    SwitchedCollider* collider;
    f32 dirY;
    f32 dirX;
    GetStateWalkerCurrentKey((StateWalker*)self->walker, &stage);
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
                if (self->faceObject != 0) {
                    GetObjectWorldRotation((BaseObject*)self->faceObject, (Mat3*)&rotation);
                    dirY = rotation.m[0][1];
                    dirX = rotation.m[0][0];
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
    // One shared fallback after the facing call: retail's block order (a return per case, or a
    // flag, places it differently).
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
    self->timeline = 0;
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
// player's record callback; slot 92 and a script built-in call it.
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

// Script events the timeline raises on itself, and the modes of the call and response glyphs.
enum
{
    MZ_RUBY_TIMELINE_EVENT_RESTART = 0x1A,
    MZ_RUBY_TIMELINE_EVENT_ENTRY = 0x1B, // a MZ_RUBY_TIMELINE_SCRIPT_EVENT entry, with its value
    MZ_RUBY_TIMELINE_EVENT_END = 0x1C,
};
enum
{
    MZ_RUBY_GLYPH_HIDDEN = 0,
    MZ_RUBY_GLYPH_SHOWN = 2,
};
#define MZ_RUBY_TIMELINE_CAPACITY 0xC0 // entries

// Slot 4 of the timeline: base init, then allocates room for its 0xC0 entries.
void InitMzRubyTimeline(MzRubyTimeline* self)
{
    InitObject(self);
    self->entries = AllocateFrontMemory(MZ_RUBY_TIMELINE_CAPACITY * sizeof(TimelineEntry));
}

// Slot 20 of the timeline: starts the object and finds Mz. Ruby (class 0x13) in the level.
void StartMzRubyTimeline(MzRubyTimeline* self)
{
    StartObject(self);
    self->boss = FindFirstObjectByIdGathered(self->world, 5, MZ_RUBY_CLASS_ID, 0);
}

// Rewinds the timeline: the first entry next, her current bar as the bar offset, and raises script
// event 0x1A.
void RestartMzRubyTimeline(MzRubyTimeline* self)
{
    self->nextEntry = 0;
    self->barOffset = ((MzRubyBoss*)self->boss)->bar;
    TriggerScriptEvent(self, MZ_RUBY_TIMELINE_EVENT_RESTART, 0, 0);
}

// Ends the timeline: raises script event 0x1C, ends the call and, when a dodge collider is linked,
// the response.
void EndMzRubyTimeline(MzRubyTimeline* self)
{
    s32 kind; // a stand-in entry: only its kind is read
    TriggerScriptEvent(self, MZ_RUBY_TIMELINE_EVENT_END, 0, 0);
    kind = MZ_RUBY_TIMELINE_CALL_END;
    RunMzRubyTimelineEntry(self, (TimelineEntry*)&kind);
    if (((MzRubyBoss*)self->boss)->dodgeCollider) {
        kind = MZ_RUBY_TIMELINE_RESPONSE_END;
        RunMzRubyTimelineEntry(self, (TimelineEntry*)&kind);
    }
}

// Runs every timeline entry that is due, in order: one is due once Mz. Ruby's bar (and, on the
// same bar, her position within it) has reached the entry's bar plus the offset.
void RunDueMzRubyTimelineEntries(MzRubyTimeline* self)
{
    TimelineEntry* entry;
    s32 dueBar;
    while (self->nextEntry < self->entryCount && (entry = self->Cur(), dueBar = entry->bar + self->barOffset, !(((MzRubyBoss*)self->boss)->bar < dueBar))) {
        // On the entry's own bar, wait for its beat.
        if (dueBar == ((MzRubyBoss*)self->boss)->bar && ((MzRubyBoss*)self->boss)->barPosition < entry->beat) return;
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
        ScheduleMzRubyBossNote((MzRubyBoss*)self->boss, entry);
        break;
    case MZ_RUBY_TIMELINE_SCRIPT_EVENT: {
        s32* value = &entry->value;
        TriggerScriptEvent(self, MZ_RUBY_TIMELINE_EVENT_ENTRY, 1, &value);
        break;
    }
    case MZ_RUBY_TIMELINE_RESPONSE_START:
        ((MzRubyBoss*)self->boss)->dodgeCollider->judging = 1;
        g_mzRubyResponseGlyphElement.vt->setMode(&g_mzRubyResponseGlyphElement, MZ_RUBY_GLYPH_SHOWN);
        ResetPadStepRepeat(&g_padRecord);
        StartSoundEffect(0, 0, 0, 0, 80000.0f, 70000.0f, 1.5f, 0.5f, 0.0f, 0, 0);
        break;
    case MZ_RUBY_TIMELINE_RESPONSE_END:
        ((MzRubyBoss*)self->boss)->dodgeCollider->judging = 0;
        ((MzRubyBoss*)self->boss)->dodgeCollider->charmSpent = 0;
        g_mzRubyResponseGlyphElement.vt->setMode(&g_mzRubyResponseGlyphElement, MZ_RUBY_GLYPH_HIDDEN);
        break;
    case MZ_RUBY_TIMELINE_CALL_START:
        ((MzRubyBoss*)self->boss)->callShown = 1;
        g_mzRubyCallGlyphElement.vt->setMode(&g_mzRubyCallGlyphElement, MZ_RUBY_GLYPH_SHOWN);
        StartSoundEffect(0, 0, 0, 0, 80000.0f, 70000.0f, 1.5f, -0.25f, 0.0f, 0, 0);
        break;
    case MZ_RUBY_TIMELINE_CALL_END:
        ((MzRubyBoss*)self->boss)->callShown = 0;
        g_mzRubyCallGlyphElement.vt->setMode(&g_mzRubyCallGlyphElement, MZ_RUBY_GLYPH_HIDDEN);
        break;
    }
}

// Adds a 16-byte entry (kind, bar, beat) to the timeline and returns it; at the limit of 0xC0
// entries it returns a dummy entry.
TimelineEntry* AppendMzRubyTimelineEntry(MzRubyTimeline* self, s32 kind, s32 bar, f32 beat)
{
    if (self->entryCount >= MZ_RUBY_TIMELINE_CAPACITY) return (TimelineEntry*)g_mzRubySpareTimelineEntry;
    // address arithmetic over a variable index
    TimelineEntry* entry = (TimelineEntry*)((u8*)self->entries + self->entryCount * sizeof(TimelineEntry));
    self->entryCount = self->entryCount + 1;
    (void)FillMemory(entry, 0, sizeof(TimelineEntry));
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

LINKER_REMNANT(func_001ED638);

// Writes the vector (cos angle * scale, sin angle * scale, z).
void ComputePolarOffset(Vec3* out, f32 angle, f32 scale, f32 z)
{
    SinCos p;
    ComputeSinCos(angle, &p.sine, &p.cosine);
    out->x = p.cosine * scale;
    out->y = p.sine * scale;
    out->z = z;
}

// Writes the vector of length scale for a heading (first) and an elevation (second) angle.
void ComputeDirectionFromAngles(Vec3* out, f32 heading, f32 elevation, f32 scale)
{
    struct { SinCos heading; SinCos elevation; } turns; // one block, as retail's frame has it
    ComputeSinCos(heading, &turns.heading.sine, &turns.heading.cosine);
    ComputeSinCos(elevation, &turns.elevation.sine, &turns.elevation.cosine);
    out->x = turns.elevation.cosine * turns.heading.cosine * scale;
    out->y = turns.elevation.cosine * turns.heading.sine * scale;
    out->z = turns.elevation.sine * scale;
}

ASM_FUNC(func_001ED738);

ASM_FUNC(func_001ED780);

// Writes a unit vector perpendicular to v: crosses v with a copy whose two smaller-magnitude
// components are swapped (one negated), then normalises the result.
void ComputeUnitPerpendicular(Vec4* v, Vec4* out)
{
    Vec4 w;
    f32 x = v->x;
    f32 y = v->y;
    f32 ax = __builtin_fabsf(x);
    f32 z = v->z;
    f32 ay = __builtin_fabsf(y);
    f32 az = __builtin_fabsf(z);
    // Pair v with a vector made from its two smaller components, so the cross product is never
    // near zero.
    if (ax <= ay) {
        if (ax <= az) {
            w.y = z;
            w.x = 0.0f;
            w.z = -y;
        } else {
            w.x = y;
            w.z = 0.0f;
            w.y = -x;
        }
    } else if (ay <= az) {
        w.x = z;
        w.y = 0.0f;
        w.z = -x;
    } else {
        w.x = y;
        w.z = 0.0f;
        w.y = -x;
    }
    u128 c = Vu0::Cross(Vu0::Q(*v), Vu0::Q(w));
    Vu0::Q(*out) = Vu0::DivX(c, Vu0::Length(c));
}

LINKER_REMNANT(func_001ED900);

// Gives the angle between a and b in radians (0 and the x axis in axis if either is almost zero),
// and the unit axis of the turn from a to b in axis (a perpendicular if they are parallel); axis
// may be null.
f32 ComputeAngleBetweenVectors(Vec4* a, Vec4* b, Vec4* axis)
{
    u128 va = Vu0::Length(Vu0::Q(*a));
    u128 vb = Vu0::Length(Vu0::Q(*b));
    f32 la = Vu0::ToFloatMoved(va);
    f32 lb = Vu0::ToFloat(vb);
    if (la < 0.0001f || lb < 0.0001f) {
        *axis = g_unitXVector;
        return 0.0f;
    }
    if (axis != 0) {
        u128 c = Vu0::Cross(Vu0::Q(*a), Vu0::Q(*b));
        Vu0::Q(*axis) = c;
        f32 len = Vu0::ToFloat(Vu0::Length(c));
        if (1e-8f < len) {
            Vu0::Q(*axis) = Vu0::MulX(c, Vu0::Scalar(1.0f / len));
        } else {
            ComputeUnitPerpendicular(a, axis);
        }
    }
    return Arccosine(Vu0::ToFloat(Vu0::Dot(Vu0::Q(*a), Vu0::Q(*b))) / (la * lb));
}

// Finds the closest approach of the two lines a to b and c to d: writes to out2 the parameters of
// the closest point on each line (both 0 where they are almost parallel), to dist the signed
// distance between the lines along their common normal, and to normal that unit normal (the z axis
// if it has no length), oriented to point from the first line toward the second.
void FindSegmentClosestParams(Vec4* a, Vec4* b, Vec4* c, Vec4* d, f32* out2, f32* dist, Vec4* normal)
{
    u128 v = Vu0::Sub(Vu0::Q(*b), Vu0::Q(*a));
    u128 w = Vu0::Sub(Vu0::Q(*d), Vu0::Q(*c));
    u128 u = Vu0::Sub(Vu0::Q(*c), Vu0::Q(*a));
    Vu0::Vec n;
    n.q = Vu0::Cross(v, w);
    f32 len2 = Vu0::ToFloat(Vu0::Dot(n.q, n.q));
    // Parallel lines: no single closest pair; measure along the offset between them instead.
    if (len2 < 0.0001f) {
        f32 z = 0.0f;
        out2[1] = z;
        out2[0] = z;
        n.q = u;
    } else {
        // Otherwise solve for both parameters and turn the normal toward the second line.
        u128 c1 = Vu0::Cross(u, w);
        u128 c2 = Vu0::Cross(u, v);
        f32 d1 = Vu0::ToFloatMoved(Vu0::Dot(c1, n.q));
        f32 d2 = Vu0::ToFloatMoved(Vu0::Dot(c2, n.q));
        out2[0] = d1 / len2;
        out2[1] = d2 / len2;
        if (Vu0::ToFloat(Vu0::Dot(u, n.q)) < 0.0f) {
            n.q = Vu0::MulX(n.q, Vu0::Scalar(-1.0f));
        }
    }
    n = Vu0::NormalizeOr(n, Vu0::Vec::Of(g_unitZVector));
    Vu0::StoreX(*dist, Vu0::Dot(n.q, u));
    Vu0::Q(*normal) = n.q;
}

// v clamped to [0, 1].
static inline f32 ClampUnit(f32 v)
{
    f32 c;
    f32 lo = 0.0f;
    f32 hi = 1.0f;
    if (v < lo) {
        c = lo;
    } else if (hi < v) {
        c = hi;
    } else {
        c = v;
    }
    return c;
}

// The closest points of the segments p0-p1 and q0-q1, their fractions clamped to the segments:
// the direction from the first to the second into dir (the x axis when they meet) and the
// distance into dist.
void FindClosestPointsOnSegments(const Vec4* p0, const Vec4* p1, const Vec4* q0, const Vec4* q1, f32* st, f32* dist, Vec4* dir)
{
    FindSegmentClosestParams((Vec4*)p0, (Vec4*)p1, (Vec4*)q0, (Vec4*)q1, st, dist, dir);
    st[0] = ClampUnit(st[0]);
    st[1] = ClampUnit(st[1]);
    Vu0::Vec w0 = Vu0::Vec::Scalar(st[0] - 1.0f);
    Vu0::Vec pointP0 = Vu0::Vec::Of(*p0);
    Vu0::Vec w1 = Vu0::Vec::Scalar(-st[0]);
    Vu0::Vec pointP1 = Vu0::Vec::Of(*p1);
    Vu0::Vec w2 = Vu0::Vec::Scalar(1.0f - st[1]);
    Vu0::Vec pointQ0 = Vu0::Vec::Of(*q0);
    Vu0::Vec w3 = Vu0::Vec::Scalar(st[1]);
    Vu0::Vec pointQ1 = Vu0::Vec::Of(*q1);
    u128 d = Vu0::MulXSum4(pointP0, w0, pointP1, w1, pointQ0, w2, pointQ1, w3).q;
    Vu0::Q(*dir) = d;
    const Vec4* fallback = &g_unitXVector;
    u128 len = Vu0::Length(d);
    if (Vu0::ToFloatMoved(len) < 0.0001f) {
        *dir = *fallback;
    } else {
        Vu0::Q(*dir) = Vu0::DivX(d, len);
    }
    Vu0::StoreX(*dist, Vu0::ToBits(len));
}

// The angle of a vector in the xy plane and its elevation, both wrapped, written to heading and elevation (each
// only when not null).
void GetVectorAngles(Vec3* v, f32* heading, f32* elevation)
{
    if (heading)
        *heading = WrapAngle(ArctangentOfRatio(v->y, v->x));
    if (elevation) {
        f32 r = Fpu::Sqrt(v->x * v->x + v->y * v->y);
        *elevation = WrapAngle(ArctangentOfRatio(v->z, r));
    }
}

// Rotates vector b by the angles in angles->y (about the y axis) and angles->z (about the z axis)
// and writes the result to out [inference: an approximation that leaves b->z unscaled].
void RotateVectorByTwoAngles(Vec3* angles, Vec3* b, Vec3* out)
{
    struct { SinCos aboutY; SinCos aboutZ; } turns; // one block, as retail's frame has it
    ComputeSinCos(angles->y, &turns.aboutY.sine, &turns.aboutY.cosine);
    ComputeSinCos(angles->z, &turns.aboutZ.sine, &turns.aboutZ.cosine);
    out->x = turns.aboutY.cosine * turns.aboutZ.cosine * b->x - turns.aboutZ.sine * b->y;
    out->y = turns.aboutY.cosine * turns.aboutZ.sine * b->x + turns.aboutZ.cosine * b->y;
    out->z = -turns.aboutY.sine * b->x + b->z;
}

// The launch velocity from from to to under the gravity at 0x358 of rec (the world's when null),
// its angle above the straight line by angle's sine of the way to vertical. The speed's product
// is a variable of its own: retail moves the square root into q's register before it.
// The floats stand among the other parameters where retail's callers evaluate them: the EE passes
// them in their own registers, so only a caller's code shows their place.
s32 ComputeBallisticLaunchVelocity(f32 angle, Vec4* from, Vec4* to, Vec4* out, u8* rec)
{
    Vec4 d;
    f32 h;
    f32 steepness = Sine(angle);
    u8* gravity;
    if (rec != 0) {
        gravity = (u8*)&((Collider*)rec)->gravity;
    } else {
        gravity = (u8*)&g_currentWorld->gravity;
    }
    // Aim above the straight line to the target (never below level) by the given share of the way
    // to vertical, then find the speed at which gravity brings that arc down on the target.
    Vu0::Q(d) = Vu0::Sub(Vu0::Q(*to), Vu0::Q(*from));
    h = d.z;
    d.z = 0.0f;
    f32 dist = Vu0::ToFloat(Vu0::Length(Vu0::Q(d)));
    f32 a = ArctangentOfRatio(h, dist);
    if (a < 0.0f) {
        a = 0.0f;
    }
    f32 theta = a + (1.5707964f - a) * steepness;
    f32 e = h - dist * Tangent(theta);
    f32 q = ((Vec4*)gravity)->z / (e + e);
    if (q <= 0.0f) {
        return 0;
    }
    q = Fpu::Sqrt(q);
    f32 v = dist * q;
    q = v / Cosine(theta);
    *out = d;
    out->z = dist * Tangent(theta);
    Vu0::Q(*out) = Vu0::MulX(Vu0::DivX(Vu0::Q(*out), Vu0::Length(Vu0::Q(*out))), Vu0::Scalar(q));
    return 1;
}

// The launch velocity that throws an object from `from` to `to` at the given speed under the
// gravity of rec (the world's when null), into out: straight at the target when there is almost
// no gravity; else 0 when the speed cannot reach it.
s32 ComputeLaunchVelocityToPoint(f32 speed, Vec4* from, Vec4* to, Vec4* out, u8* rec)
{
    Vec4 d;
    u8* gravity;
    if (rec != 0) {
        gravity = (u8*)&((Collider*)rec)->gravity;
    } else {
        gravity = (u8*)&g_currentWorld->gravity;
    }
    f32 grav = ((Vec4*)gravity)->z;
    Vu0::Q(d) = Vu0::Sub(Vu0::Q(*to), Vu0::Q(*from));
    if (__builtin_fabsf(grav) < 1.0f) {
        u128 k = Vu0::Scalar(speed);
        u128 n = Vu0::NormalizeOr(Vu0::Q(d), Vu0::Q(g_zeroVector));
        Vu0::Q(*out) = Vu0::MulX(n, k);
        return 1;
    }
    // Solve for the squared flight time at this speed; the shorter flight (flatter arc) wins.
    f32 zero = 0.0f;
    f32 h = d.z;
    f32 speedSq = speed * speed;
    d.z = zero;
    f32 up = h >? zero;
    f32 gu = grav * up;
    u128 lv = Vu0::Length(Vu0::Q(d));
    f32 up2 = up * up;
    f32 half = grav * 0.25f;
    f32 dist = Vu0::ToFloatMoved(lv);
    f32 b = gu + speedSq;
    f32 dd = dist * dist;
    {
        Vec4 flat;
        Vu0::Q(flat) = Vu0::Q(d);
        Vu0::Q(d) = Vu0::DivX(Vu0::Q(flat), lv);
    }
    f32 c = grav * half;
    f32 disc = (-b) * (-b) - c * ((dd + up2) * 4.0f);
    if (disc < zero) {
        return 0;
    }
    disc = Fpu::Sqrt(disc);
    f32 den = c + c;
    f32 n2 = b + disc;
    f32 n1 = b - disc;
    f32 firstRoot = n1 / den;
    f32 secondRoot = n2 / den;
    f32 t;
    if (zero < firstRoot) {
        t = firstRoot;
    } else {
        if (!(zero < secondRoot)) {
            return 0;
        }
        t = secondRoot;
    }
    t = Fpu::Sqrt(t);
    // The horizontal speed covers the distance in that time; the vertical one makes up the rise
    // against gravity.
    Vu0::Q(d) = Vu0::MulX(Vu0::Q(d), Vu0::Scalar(dist / t));
    f32 z = (up - grav * (t * 0.5f) * t) / t;
    out->x = d.x;
    out->y = d.y;
    out->z = z;
    return 1;
}

// Forwards to ComputeBallisticLaunchVelocity.
// The floats stand among the other parameters where retail's callers evaluate them: the EE passes
// them in their own registers, so only a caller's code shows their place.
void ForwardBallisticLaunchVelocity(f32 angle, Vec4* from, Vec4* to, Vec4* out, u8* rec)
{
    ComputeBallisticLaunchVelocity(angle, from, to, out, rec);
}

// Writes v to out, scaled down to length max when it is longer.
void ClampVectorLength(Vec4* v, Vec4* out, f32 max)
{
    u128 q = Vu0::Q(*v);
    f32 len = Vu0::ToFloat(Vu0::Length(q));
    if (max < len) {
        Vec4 s;
        Vu0::Q(s) = Vu0::FromFloat(max / len);
        Vu0::Q(*out) = Vu0::MulX(q, Vu0::Q(s));
    } else if (v != out) {
        Vu0::Q(*out) = q;
    }
}

// Sets up a packet writer: base init, closing pad on, its vtable installed and the open tag and
// register count cleared.
PacketWriter* InitPacketWriter(PacketWriter* self)
{
    (void)InitPacketBuffer(self);
    self->padsOnClose = 1;
    self->vt = (const PacketWriterVt*)g_packetWriterVtable;
    self->openTag = 0;
    self->registerCount = 0;
    return self;
}

LINKER_REMNANT(func_001EE360);

// Zero-fills words from the packet cursor until it sits at word target (0 to 3) of a quadword.
void PadPacketToQuadSlot(PacketWriter* s, s32 target)
{
    u32 raw = s->curU;
    s32 idx = (s32)((raw & 0xC) >> 2);
    u32* p = (u32*)raw;
    if (idx == target) goto done;
    do {
        *p = 0;
        idx = (idx + 1) % 4;
        p++;
    } while (idx != target);
done:
    s->cur = (u8*)p;
}

// VIF codes (bits 24-31 of a VIF code word; the low bits are the code's immediate value).
enum
{
    VIF_CODE_STCYCL = 0x01000000,
    VIF_CODE_OFFSET = 0x02000000,
    VIF_CODE_BASE = 0x03000000,
    VIF_CODE_FLUSHE = 0x10000000,
    VIF_CODE_FLUSH = 0x11000000,
    VIF_CODE_FLUSHA = 0x13000000,
    VIF_CODE_MSCAL = 0x14000000,
    VIF_CODE_MSCALF = 0x15000000,
    VIF_CODE_STMASK = 0x20000000,
    VIF_CODE_STROW = 0x30000000,
    VIF_CODE_DIRECT = 0x50000000,
    VIF_CODE_UNPACK = 0x60000000,
};
#define VIF_UNPACK_INTERRUPT 0x10000000u // the unpack's interrupt bit, set while the writer's tag is open

// Claims the next 32-bit word at the writer's cursor and returns it for the caller to fill.
static inline u32* TakePacketWord(PacketWriter* writer)
{
    u32* slot = (u32*)writer->cur;
    writer->cur = (u8*)(slot + 1);
    return slot;
}

// Appends the VIF BASE and OFFSET codes with the given double-buffer base and offset.
void WriteVifBaseOffset(PacketWriter* writer, u32 base, u32 offset)
{
    *TakePacketWord(writer) = base | VIF_CODE_BASE;
    *TakePacketWord(writer) = offset | VIF_CODE_OFFSET;
}

// Appends a VIF MSCAL code starting the microprogram at its byte address in VU micro memory
// (stored in units of 8 bytes).
void WriteVifMscal(PacketWriter* writer, void* program)
{
    *TakePacketWord(writer) = (u32)(((s32)program / 8) | VIF_CODE_MSCAL);
}

// Appends a VIF MSCALF code, as WriteVifMscal.
void WriteVifMscalf(PacketWriter* writer, void* program)
{
    *TakePacketWord(writer) = (u32)(((s32)program / 8) | VIF_CODE_MSCALF);
}

// Appends a VIF FLUSH code.
void WriteVifFlush(PacketWriter* writer)
{
    *TakePacketWord(writer) = VIF_CODE_FLUSH;
}

// Appends a VIF FLUSHA code.
void WriteVifFlushA(PacketWriter* writer)
{
    *TakePacketWord(writer) = VIF_CODE_FLUSHA;
}

// Appends a VIF FLUSHE code.
void WriteVifFlushE(PacketWriter* writer)
{
    *TakePacketWord(writer) = VIF_CODE_FLUSHE;
}

// Appends a VIF STCYCL code with write cycle length writeLength and cycle length cycleLength.
void WriteVifStcycl(PacketWriter* writer, u32 cycleLength, u32 writeLength)
{
    *TakePacketWord(writer) = writeLength | (cycleLength << 8) | VIF_CODE_STCYCL;
}

// Appends a VIF STROW code with the four words of row, the row register.
void WriteVifStrow(PacketWriter* writer, u32* row)
{
    *TakePacketWord(writer) = VIF_CODE_STROW;
    *TakePacketWord(writer) = row[0];
    *TakePacketWord(writer) = row[1];
    *TakePacketWord(writer) = row[2];
    *TakePacketWord(writer) = row[3];
}

// Appends a VIF STMASK code with the mask when it is nonzero, and remembers the mask in the
// writer.
void WriteVifStmask(PacketWriter* self, s32 value)
{
    if (value != 0) {
        *TakePacketWord(self) = VIF_CODE_STMASK;
        *TakePacketWord(self) = (u32)value;
    }
    self->mask = value;
}

// Appends a VIF UNPACK word for a format, a count and an address (the interrupt bit when the writer's
// tag is open) and returns the data size in bytes (per-format size times count).
s32 WriteVifUnpackHeader(PacketWriter* self, s32 format, s32 count, s32 address)
{
    u32 lo = ((u32)count << 16) | VIF_CODE_UNPACK | 0xC000u; // 0xC000: unsigned, address relative to the double buffer
    u32 head = ((u32)format << 24) | lo;
    u32* code = (u32*)self->cur;
    self->cur = (u8*)(code + 1);
    u32 word = head | (u32)address;
    *code = word;
    if (self->openTag != 0) {
        *code = word | VIF_UNPACK_INTERRUPT;
    }
    return g_unpackBytesPerElement[format] * count;
}

// Writes a VIF unpack header and reserves its data in the packet; gives back the start of the data
// and its size (both 0 for an empty unpack).
void ReserveVifUnpack(PacketWriter* s, s32 format, s32 size, s32 address, s32* outSize, u8** outCursor)
{
    if (size == 0) {
        if (outCursor) *outCursor = 0;
        if (outSize) *outSize = 0;
    } else {
        size = WriteVifUnpackHeader(s, format, size, address);
        if (outCursor) *outCursor = s->cur;
        s->cur += ((size + 3) / 4) * 4;
        if (outSize) *outSize = size;
    }
}

// Reserves a VIF unpack in the packet writer and copies size bytes of words from src into it, the
// leftover words (count mod 4) first and then four at a time.
void CopyWordsToWriter(PacketWriter* s, s32 format, s32 size, u32* src, s32 address)
{
    s32 outSize;
    u8* outCursor;
    s32 n;
    s32 rem;
    s32 full;
    s32 i;
    u32* dst;

    ReserveVifUnpack(s, format, size, address, &outSize, &outCursor);
    dst = (u32*)outCursor;
    n = (outSize + 3) >> 2;
    rem = n & 3;
    full = n - rem;
    // The odd words first, so the rest goes four at a time.
    if (rem != 0) {
        i = rem;
        do {
            *dst++ = *src++;
        } while (--i != 0);
    }
    i = 0;
    if (full > 0) {
        do {
            u32 w0 = src[0];
            u32 w1 = src[1];
            u32 w2 = src[2];
            u32 w3 = src[3];
            i += 4;
            dst[0] = w0;
            dst[1] = w1;
            dst[2] = w2;
            dst[3] = w3;
            src += 4;
            dst += 4;
        } while (i < full);
    }
}

// Writes a VIF unpack header for count items, pads to quad slot 3, adds the data as a DMA reference tag
// of its length in quadwords and optionally returns the offset of the header; nothing is written
// for a count of zero.
void WriteVifUnpack(PacketWriter* self, s32 format, s32 count, void* data, s32 address, s32* out)
{
    if (count != 0) {
        PadPacketToQuadSlot(self, 3);
        s32 bytes = WriteVifUnpackHeader(self, format, count, address);
        // Round the size up to whole quadwords (written as retail's signed division by 16).
        s32 roundedUp = bytes + 0xF;
        s32 roundedUpNegative = bytes + 0x1E;
        s32 quadwordBytes = (roundedUp >= 0) ? roundedUp : roundedUpNegative;
        // as a word (a physical address among them), so this call views it with a pointer.
        AddDmaRefTag(self, quadwordBytes >> 4, data);
        if (out != 0) {
            *out = (s32)self->openHeader - 0xC;
        }
    }
}

// Writes a VIF DIRECT code for count quadwords, with the interrupt bit when interrupt is set, and
// copies the quadwords from data behind it.
void WriteVifDirect(PacketWriter* self, s32 count, void* data, s32 interrupt)
{
    PadPacketToQuadSlot(self, 3);
    u32* code = (u32*)self->cur;
    u32 word = (u32)interrupt << 31;
    self->cur = (u8*)(code + 1);
    word = word | VIF_CODE_DIRECT;
    *code = (u32)count | word;
    AppendPacketQuadwords(self, count, data);
}

// As WriteVifDirect, but the data is not copied: a DMA reference tag to it is added to the packet.
void WriteVifDirectRef(PacketWriter* self, s32 count, void* data, s32 interrupt)
{
    PadPacketToQuadSlot(self, 3);
    u32* code = (u32*)self->cur;
    u32 word = (u32)interrupt << 31;
    self->cur = (u8*)(code + 1);
    word = word | VIF_CODE_DIRECT;
    *code = (u32)count | word;
    AddDmaRefTag(self, count, data);
}

// Appends a DIRECT packet holding everything the second writer has written so far (its span in
// quadwords).
void WriteVifDirectFromWriter(PacketWriter* self, PacketWriter* source)
{
    u32 span = source->curU - (u32)source->begin;
    WriteVifDirect(self, span >> 4, (void*)source->begin, 0);
}

// Slot 4 of the value-list object: base init and registers itself as the world's value list.
void InitValueListObject(ValueListObject* self)
{
    InitObject(self);
    self->world->valueListObject = self;
}

// Slot 10 of the value-list object: reads the tree of nodes, a 16-bit count and that many 32-bit
// values, then the property records.
void LoadValueList(ValueListObject* self, void* src)
{
    s32 i;
    s32 n;

    ReadLinkedItemArray((BufferedStream*)src, &self->itemCount, (LinkedItem**)&self->items);
    n = ReadBufferedU16((BufferedStream*)src);
    self->valueCount = n;
    self->values = (s32*)AllocateFrontMemory(n * sizeof(s32));
    for (i = 0; i < self->valueCount; i++) {
        self->values[i] = ReadBufferedU32((BufferedStream*)src);
    }
    ReadPropertyRecords(self, src);
}

// Turns a leaf mask into the full mask: ANDs the table value of every set bit together and ORs the
// result with the mask (0 for an empty mask).
s32 ExpandMaskThroughTable(ValueListObject* self, s32 bits)
{
    s32 acc;
    bits &= 0x7FFFFFFF;
    if (bits == 0) return 0;
    acc = -1;
    for (s32 i = 0; i < self->valueCount; i++) {
        if ((bits >> i) & 1) acc &= self->values[i];
    }
    return acc | bits;
}

// One plane of the value tree (QueryValueTreeMask): a child is a node's address, or a leaf mask
// with bit 31 set.

// The mask of the leaves within radius of point under node: the walk follows the near side,
// descends into the far side too where the sphere straddles the plane, and ORs each leaf's mask
// (ExpandMaskThroughTable) into *out.
void QueryValueTreeMask(ValueListObject* self, sptr node, u128 point, f32 radius, s32* out)
{
    // A leaf: its mask is the answer.
    if (node < 0) {
        *out = ExpandMaskThroughTable(self, node);
    } else {
        // Follow the side of each plane the sphere is on; where it straddles a plane, the far
        // side's leaves are taken too, down to the near side's leaf.
        f32 near = -radius;
        sptr next;
        do {
            PlaneNode* n = (PlaneNode*)node;
            f32 d = Vu0::ToFloat(Vu0::Dot(Vu0::Q(point), Vu0::Q(n->normal))) - n->offset;
            if (d < near) {
                next = n->below;
            } else if (radius < d) {
                next = n->above;
            } else {
                next = n->above;
                if ((u32)next & 0x80000000) {
                    *out |= ExpandMaskThroughTable(self, next);
                } else {
                    QueryValueTreeMask(self, next, point, radius, out);
                }
                next = n->below;
            }
            node = next;
        } while (!((u32)next & 0x80000000));
        *out |= ExpandMaskThroughTable(self, next);
    }
}

// Looks up the mask for a point and radius in the world's value tree into *out; 0x0FFFFFFF when
// there is no list or tree.
void QueryValueListMask(ValueListObject* self, f32 radius, u128* vec, s32* out)
{
    if (self != 0 && self->items != 0) {
        u128 q = *vec;
        *out = 0;
        QueryValueTreeMask(self, (sptr)self->items, q, radius, out);
    } else {
        *out = 0x0FFFFFFF;
    }
}

ASM_FUNC(func_001EEBB0);

// Slot 0 of the attached set: runs InitCollider, sets a flag bit, unit drag and push factors and
// anchors 3, 0, 3, 0, and sets up the tracked nodes.
void InitAttachedSet(AttachedSet* self)
{
    u64 bits;
    s32 one;

    InitCollider(self);
    bits = self->colliderFlags;
    one = 0x8000;
    bits |= (u64)one << 28;
    self->colliderFlags = bits;
    self->splashSoundEnabled = 1;
    self->splashBurstEnabled = 1;
    self->dragFactor = 1.0f;
    self->pushFactor = 1.0f;
    SetColliderAnchors(self, 3, 0, 3, 0);
    InitTrackedNodes(&self->trackedNodes, (ContactTracker*)self);
    self->trackedNodes.hitKind = HIT_KIND_WATER;
}

// Slot 16 of the attached set: starts the placed object, fills the tracked nodes, allocates the
// 0x80-byte item block of its group and calls slot 50 when +0x278 is set.
void StartAttachedSet(AttachedSet* self)
{
    ChildWalkFrame fr((s32*)&self->children);
    g_activeListFrames = (ListFrame*)&fr;
    StartPlacedObject(self);
    FillTrackedNodes(&self->trackedNodes);
    self->group.items = (void**)AllocateFrontMemory(0x80);
    if (self->oscillatorPart != 0) {
        self->desc03()->updateBounds(self);
    }
}

// Gives the position (outA) and velocity (outB) that a point in (given in world space) of the
// attached set has, by taking it into the set's frame and moving it with the set's state up the
// frames to the ancestor (and, if the set has an oscillator, adding the oscillator's displacement
// at the point).
void GetAttachedSetPointMotion(AttachedSet* self, void* in, Quad16* outA, Quad16* outB)
{
    Vec4 a;
    Quad16 b;
    Quad16 c;
    Vec4 d;
    TransformDirectionBetweenFrames(0, self, (Vec4*)in, &a);
    b = *(Quad16*)&self->baseVelocity;
    a.z = 0.0f;
    c = *(Quad16*)&g_zeroVector;
    TransformStateToAncestorFrame(self, 0, &a, 0, (Vec4*)&b, (Vec4*)&c);
    if (self->oscillatorPart != 0) {
        ComputeOscillatorDisplacement(self->oscillatorPart->owner, 50.0f, (Vec4*)in, 0, 0, 0, &d);
        Vu0::Q(*(Vec4*)&b) = Vu0::Add(Vu0::Q(*(Vec4*)&b), Vu0::Q(d));
    }
    if (outA != 0) {
        *outA = b;
    }
    if (outB != 0) {
        *outB = c;
    }
}

// Marker bits in Collider::colliderFlags while an attached set updates its riders: bit 59 for
// riding before this frame, bit 60 for riding after it.
#define RIDING_BEFORE (1ULL << 59)
#define RIDING_AFTER (1ULL << 60)
// Colliders that never ride a set: both anchor modes 3 (bit 54) or effect owners (bit 42).
#define RIDING_SKIP_ANCHORED (1ULL << 54)
#define RIDING_SKIP_EFFECT_OWNER (1ULL << 42)
// Notifications a collider gets when it starts or stops riding an attached set (with a DetachMsg).
enum
{
    NOTIFY_GOT_ON_SET = 10,
    NOTIFY_GOT_OFF_SET = 11,
};

// After the attach records of an owner have been rebuilt, compares each one's two marker bits in
// its target's flags (59 for the old records, 60 for the new) to remove or add the attachment on
// the target, drops the records without bit 60 from the list (freeing them in a chain) and clears
// both bits.
void ReconcileColliderAttachments(void* owner, ColliderAttachment** head)
{
    ColliderAttachment** link = head;
    ColliderAttachment* node = *head;
    ColliderAttachment* removed = 0;
    // Each step reads node->target afresh in a variable of its own; one shared variable allocates
    // registers differently from retail.
    while (node != 0) {
        Collider* rider = node->target;
        ColliderAttachment* next = node->nextOwn;
        // Riding changed this frame: attach or detach.
        if (((rider->colliderFlags >> 59) & 1) != ((rider->colliderFlags >> 60) & 1)) {
            if (rider->colliderFlags & RIDING_BEFORE) {
                RemoveColliderAttachment(rider, node);
            } else {
                AddColliderAttachment(rider, node);
            }
        }
        // Keep the records of riders; chain the rest for release.
        Collider* kept = node->target;
        if (kept->colliderFlags & RIDING_AFTER) {
            link = &node->nextOwn;
        } else {
            *link = next;
            node->nextOwn = removed;
            removed = node;
        }
        // Clear both marks for the next frame.
        Collider* marked = node->target;
        marked->colliderFlags = marked->colliderFlags & ~RIDING_AFTER;
        marked->colliderFlags = marked->colliderFlags & ~RIDING_BEFORE;
        node = next;
    }
    ReleaseAttachRecords((World*)owner, removed);
}

// Per-frame update of an attached set (a collider others ride on): after the base update it clears
// the old attach records and takes a new one for each collider in contact with its root that pushes
// and sinks into it (MeasureAttachedSetContactDepth not 0). When the set tells landings and the
// collider fell faster than 100, it checks by a segment test where it landed and notifies it.
void UpdateAttachedSet(AttachedSet* self, f32 dt)
{
    s32 changed = 0;
    UpdateCollider(self, dt);
    if (self->tree.nodes == 0) {
        return;
    }
    World* world = self->world;
    ColliderAttachment* link;
    Collider* c;
    // Mark the colliders riding now (bit 59), then mark those riding after this frame (bit 60):
    // every pushing collider in contact that sinks into the set; newcomers get a record.
    for (link = self->links; link != 0; link = link->nextOwn) {
        link->target->colliderFlags |= RIDING_BEFORE;
    }
    for (ContactRow* r = ((Collider*)self->root)->contacts->head; r != 0; r = r->next) {
        c = r->other;
        if (c->pushFactor < 0.0001f) {
            continue;
        }
        // Skip colliders with both anchor modes 3 (bit 54, set by UpdateAnchorModeFlags)
        // and effect owners (bit 42, COLLIDER_EFFECTS_PASS in effect.cpp) [inference].
        if (c->colliderFlags & (RIDING_SKIP_ANCHORED | RIDING_SKIP_EFFECT_OWNER)) {
            continue;
        }
        if (MeasureAttachedSetContactDepth(self, (TurningCollider*)c, 0, 0) == 0.0f) {
            continue;
        }
        c->colliderFlags |= RIDING_AFTER;
        if (self->oscillatorPart != 0) {
            ClearRootTries((PlacedObject*)(c));
        }
        if (c->colliderFlags & RIDING_BEFORE) {
            continue;
        }
        link = TakeAttachRecord(world);
        link->owner = self;
        link->target = c;
        link->nextOwn = self->links;
        self->links = link;
        if (self->tellsLanding == 0) {
            continue;
        }
        if (!(c->velocity.z < -100.0f)) {
            continue;
        }
        // A newcomer that fell fast: find where it lands on the set, play a splash sound and send
        // a point event sized by its speed and width.
        Vec4 from;
        Vec4 to;
        ColliderSpan spans[16];
        Vec4 off;
        if (self->oscillatorPart != 0) {
            Vec4 d;
            ComputeOscillatorDisplacement(self->oscillatorPart->owner, 50.0f, &c->worldPos, 0, &d, 0, 0);
            Vu0::Q(off) = Vu0::Sub(Vu0::Vec::Of(d), Vu0::Vec::Of(c->worldPos)).q;
        } else {
            off = g_zeroVector;
        }
        Vu0::Q(from) = Vu0::Sub(Vu0::Vec::Of(c->previousPos), Vu0::Vec::Of(off)).q;
        Vu0::Q(to) = Vu0::Sub(Vu0::Vec::Of(c->worldPos), Vu0::Vec::Of(off)).q;
        f32 h;
        if (c == g_player) {
            h = -75.0f;
        } else {
            h = c->boundsMin.z - c->worldPos.z;
        }
        from.z = from.z + h;
        to.z = to.z + h;
        if (CollectTreeNodeSpans(self->tree.nodes, &from, &to, 0, 0x10, spans) <= 0) {
            continue;
        }
        if (spans[0].entryFace == 0) {
            continue;
        }
        f32 speed = c->velocity.z;
        f32 six = 6.0f;
        f32 strength = (-speed <? six) * 0.16666667f;
        f32 size = ((c->boundsMax.x - c->boundsMin.x) + (c->boundsMax.y - c->boundsMin.y)) * 0.5f;
        if (speed < 0.0f) {
            StartSoundEffect(0x22, 0, c, 0, 10.0f, 1.0f, strength, 0.0f, 0.0f, 0, 0);
            Vu0::Q(spans[0].q[0]) = Vu0::Add(Vu0::Vec::Of(spans[0].q[0]), Vu0::Vec::Of(off)).q;
            BroadcastPointEvent(&spans[0], self, size * strength);
        }
    }
    // Tell each collider whose riding changed that it got on (10) or off (11).
    for (link = self->links; link != 0; link = link->nextOwn) {
        c = link->target;
        u64 f = c->colliderFlags;
        if (((f >> 59) & 1) != ((f >> 60) & 1)) {
            c->onSet = (f >> 60) & 1;
            DetachMsg m;
            m.self = self;
            m.obj = c;
            c->desc->sendNotification(c, (c->colliderFlags & RIDING_BEFORE) ? NOTIFY_GOT_OFF_SET : NOTIFY_GOT_ON_SET, &m);
            changed = 1;
        }
    }
    ReconcileColliderAttachments(world, &self->links);
    if (changed) {
        RebuildAttachedSet(self);
    }
}

// Slot 0xDC of the attached set: passes the step on to its link's target (that object's slot 46,
// with this set).
void ForwardAttachedSetLinkStep(AttachedSet* self, ColliderAttachment* link)
{
    Collider* target = link->target;
    ((AttachNotifyFn)target->desc03()->applyAttachedSetContact)(target, self);
}

// Handles the destruction message (kind 2) of an attached set: when it is the set itself, it
// detaches all its attached colliders and frees the records; when it is a collider it was carrying,
// that attach record is removed and the collider is told (message 11). Rebuilds the set afterwards
// if anything changed.
void HandleAttachedSetNotification(AttachedSet* self, s32 kind, void* msg)
{
    s32 flag = 0;
    if (kind == 2) {
        // The set itself is destroyed: let every rider go.
        if (msg == (void*)self) {
            ColliderAttachment* n = self->links;
            if (n != 0) {
                do {
                    RemoveColliderAttachment(n->target, n);
                    n = n->nextOwn;
                } while (n != 0);
            }
            flag = 1;
            ReleaseAttachRecords(self->world, self->links);
            self->links = 0;
        } else {
            // A rider is destroyed: unlink its record and tell it it got off.
            ColliderAttachment** link = &self->links;
            ColliderAttachment* n = *link;
            if (n != 0) {
                if (n->target == (Collider*)msg) {
                    *link = n->nextOwn;
                } else {
                    for (;;) {
                        link = &(*link)->nextOwn;
                        n = *link;
                        if (n == 0) {
                            break;
                        }
                        if (n->target == (Collider*)msg) {
                            *link = n->nextOwn;
                            break;
                        }
                    }
                }
            }
            DetachMsg m;
            m.self = self;
            m.obj = n->target;
            if (n != 0) {
                n->nextOwn = 0;
                flag = 1;
                RemoveColliderAttachment(n->target, n);
                ReleaseAttachRecords(self->world, n);
            }
            m.obj->desc->sendNotification(m.obj, NOTIFY_GOT_OFF_SET, &m);
        }
    }
    if (flag != 0) {
        RebuildAttachedSet(self);
    }
    HandlePlacedObjectNotification(self, kind, msg);
}

// On the root of an attached set, rebuilds the registered group of the object plus the target of
// each attached link and registers it with the world.
void RebuildAttachedSet(AttachedSet* self)
{
    if (self->root == self) {
        AttachedGroup* s = &self->group;
        UnregisterObjectGroup(self->world, (FoundList*)s);
        s->items[0] = self;
        s->count = 1;
        ColliderAttachment* node = self->links;
        if (node) {
            do {
                s->items[s->count++] = node->target;
                node = node->nextOwn;
            } while (node);
        }
        RegisterObjectGroup(self->world, (FoundList*)s);
    }
}

// Measures how far collider o sinks into the set: a segment from below the collider (the player's
// feet 75 below, else its lower bound) to its upper bound is tested against the set's tree
// (displaced by its oscillator). Gives the first span's length as a fraction of the segment (0 for
// none); nOut gets its normal, hitOut the surface normal or the z axis.
f32 MeasureAttachedSetContactDepth(AttachedSet* self, TurningCollider* o, Vec4* nOut, Vec4* hitOut)
{
    Vec4 from;
    Vec4 to;
    ColliderSpan spans[16];
    // The segment, moved back by the oscillator's displacement at the collider.
    if (self->oscillatorPart != 0) {
        ComputeOscillatorDisplacement(self->oscillatorPart->owner, 50.0f, &o->worldPos, 0, &from, 0, 0);
        Vu0::Q(from) = Vu0::Q(to) = Vu0::MulXSum(Vu0::Q(o->worldPos), Vu0::Scalar(2.0f), Vu0::Q(from), Vu0::Scalar(-1.0f));
    } else {
        from = to = o->worldPos;
    }
    if (o == g_player) {
        from.z = from.z + -75.0f;
        if (o->groundContact != 0) {
            from.z = o->groundContactPoint.z >? from.z;
        }
    } else {
        from.z = from.z + (((Collider*)o)->boundsMin.z - o->worldPos.z);
    }
    to.z = to.z + (((Collider*)o)->boundsMax.z - o->worldPos.z);
    s32 n = CollectTreeNodeSpans(self->tree.nodes, &from, &to, 0, 0x10, spans);
    if (n == 0) {
        if (hitOut != 0) {
            *hitOut = g_unitZVector;
        }
        return 0.0f;
    }
    if (nOut != 0) {
        *nOut = *(Vec4*)&spans[0].q[1];
    }
    if (hitOut != 0) {
        if (spans[0].exitFace != 0) {
            *hitOut = *(Vec4*)spans[0].exitFace;
        } else {
            *hitOut = g_unitZVector;
        }
    }
    return spans[0].time[1] - spans[0].time[0];
}

// Grows the box and both radii by the oscillator's largest swing.
void UpdateAttachedSetBounds(AttachedSet* self)
{
    UpdateColliderBounds(self);
    OscPart* r = self->oscillatorPart;
    if (r != 0 && r->owner != 0) {
        Vec4 d;
        ComputeOscillatorMaxDisplacement(r->owner, &d);
        u128 v = Vu0::Q(d);
        f32 len = Vu0::ToFloatMoved(Vu0::SelfLength(v));
        u128 lo = Vu0::Q(self->boundsMin);
        u128 hi = Vu0::Q(self->boundsMax);
        Vu0::Q(self->boundsMax) = Vu0::Add(hi, v);
        Vu0::Q(self->boundsMin) = Vu0::Sub(lo, v);
        self->outerRadius += len;
        self->boundsRadius += len;
    }
}

// Slot 71 of the attached set (a water body): its hit is its tracked nodes' (PrepareTrackedNodeHit),
// which return the player to one of them; returns 1.
s32 PrepareAttachedSetHit(AttachedSet* self, void* source, HitRequest* offer)
{
    PrepareTrackedNodeHit(&self->trackedNodes, source, offer);
    return 1;
}

// The set's tracked nodes, a property target of the script.
void* GetAttachedSetTrackedNodes(AttachedSet* self)
{
    return &self->trackedNodes;
}

// Empties the set's tracked nodes (a script built-in).
void ClearAttachedSetTrackedNodes(AttachedSet* o)
{
    o->trackedNodes.found = 0;
}

// Slot 0 of the state-reset object: base init and both its ids set to -1.
void InitStateResetObject(StateResetObject* self)
{
    InitPlacedObject(self);
    self->state = -1;
    self->groupId = -1;
}

// Slot 16 of the state-reset object: starts the placed object, resolves its link, sets state 0 and
// takes itself out of its parent's list.
void StartStateResetObject(StateResetObject* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, 1, (ObjectLink*)g_stateResetObjectLinks);
    SetStateAndNotify(self, 0);
    self->desc->removeFromParent(self);
}

// Adds or updates a keyed entry in the object's table of 4 (a script built-in calls it).
s32 AddStateResetEntry(StateResetObject* self, s32 isOn, s32 id, s32 key, s32 state)
{
    return UpsertKeyedEntry((ZoneTargetEntry*)self->targets, 4, &self->targetCount, isOn, id, key, state);
}

// Update slot of the state-reset object: does nothing.
void UpdateStateResetObject(StateResetObject* self, f32 dt) {}

// The states of a state-reset object (StateResetObject::state; -1 before it starts).
enum StateResetState {
    STATE_RESET_OFF = 0,    // waiting; its walker targets are off
    STATE_RESET_READY = 1,  // ready to fire with the rest of its group [inference]
    STATE_RESET_ON = 2,     // fired: its walker targets are on until it times out
};

// The notifications the state-reset objects send and handle.
enum StateResetNotification {
    STATE_RESET_NOTIFY_RESET = 5,             // msg->id names the object to reset (its id2DC)
    STATE_RESET_NOTIFY_STATE_CHANGED = 0x16,  // msg is a StateChangeMsg
};

// Sets the state of a state-reset object when it changes: entering or leaving ON turns its walker
// targets on or off, and the change is stamped with the game time and sent to the object as a
// STATE_CHANGED notification with the old and new state.
void SetStateAndNotify(StateResetObject* self, s32 state)
{
    if (self->state != state) {
        if (state != STATE_RESET_OFF) {
            if (state == STATE_RESET_ON)
                SetGatheredWalkerTargets(g_currentWorld, self->targetCount, (ZoneTargetEntry*)self->targets, self, 1);
        } else {
            if (self->state == STATE_RESET_ON)
                SetGatheredWalkerTargets(g_currentWorld, self->targetCount, (ZoneTargetEntry*)self->targets, self, 0);
        }
        StateChangeMsg change;
        change.old = self->state;
        change.self = self;
        change.cur = state;
        self->state = state;
        self->stateTime = g_gameClock.time;
        self->desc->sendNotification(self, STATE_RESET_NOTIFY_STATE_CHANGED, &change);
    }
}

// Slot 13 of the state-reset object: base handling, then a RESET notification naming its id
// switches it OFF.
void HandleStateResetNotification(StateResetObject* self, s32 kind, StateResetMsg* msg)
{
    HandlePlacedObjectNotification(self, kind, msg);
    if (kind == STATE_RESET_NOTIFY_RESET) {
        if (msg->id == self->id2DC) {
            SetStateAndNotify(self, STATE_RESET_OFF);
        }
    }
}

// Allocates a zeroed state-reset group and installs its method table.
void* CreateStateResetGroup(void)
{
    StateResetGroup* group = (StateResetGroup*)AllocateZeroedFrontMemory(sizeof(StateResetGroup));
    group->vtbl = g_stateResetGroupMethods;
    return group;
}

// Appends an object to the group's list while it holds fewer than its 8.
void AppendToSmallList(StateResetGroup* self, StateResetObject* value)
{
    u32 count = self->count;
    if (count < 8) {
        self->items[count] = value;
        self->count = count + 1;
    }
}

// Removes value from the list by moving the following items down one place and lowering the count;
// does nothing when it is not in the list.
void RemoveFromSmallList(StateResetGroup* self, StateResetObject* value)
{
    s32 i;
    for (i = 0; i < self->count; i++) {
        if (self->items[i] == value) break;
    }
    if (i < self->count) {
        MoveItemsDown::Of(&self->items[i], &self->items[i + 1], (self->count - i) * sizeof(StateResetObject*) - sizeof(StateResetObject*));
        self->count--;
    }
}

// Queued by ScheduleItemTimeouts. When the group's keeper has selected the group's id and every
// item is READY, every item goes ON and the selection is cleared; otherwise each ON item with no
// hold (id2DC 0) that has been on longer than its duration goes back OFF.
void UpdateItemTimeouts(StateResetGroup* group)
{
    group->scheduled = 0;
    if (group->owner != 0 && group->owner->selectedId != -1 && group->items[0]->groupId == group->owner->selectedId) {
        s32 i;
        for (i = 0; i < group->count; i++) {
            if (group->items[i]->state != STATE_RESET_READY) break;
        }
        if (i >= group->count) {
            for (i = 0; i < group->count; i++) {
                SetStateAndNotify(group->items[i], STATE_RESET_ON);
            }
            group->owner->selectedId = -1;
        }
        return;
    }
    for (s32 i = 0; i < group->count; i++) {
        StateResetObject* item = group->items[i];
        if (item->state != STATE_RESET_ON) continue;
        if (item->id2DC != 0) continue;
        f32 timeOn = g_gameClock.time - item->stateTime;
        if (item->stateDuration < timeOn) {
            SetStateAndNotify(item, STATE_RESET_OFF);
        }
    }
}

// Once per group, queues UpdateItemTimeouts on the current world.
void ScheduleItemTimeouts(StateResetGroup* self)
{
    if (self->scheduled == 0) {
        self->scheduled = 1;
        AppendQueuedCall(g_currentWorld, (void*)UpdateItemTimeouts, self, -1, 0);
    }
}

LINKER_REMNANT(func_001EFCE0);

// Puts the fade's mode to RESET and back to IDLE so that it switches off.
void ResetScreenFade(ScreenFade* fade)
{
    fade->mode = SCREEN_FADE_MODE_RESET;
    SetScreenFadeMode(fade, SCREEN_FADE_MODE_IDLE);
}

// Per-frame update of the screen fade by its mode: IDLE checks for a skip, FADING_OUT raises the
// opacity (0.5 s, or 1.5 s for the slow style) and lowers the music (volume channel 6) unless the
// same level is reloaded, then goes to LOADING, which waits for the world load and goes to
// FADING_IN, which lowers the opacity (0.25 s, or 1 s for the slow style) and ends at IDLE. The
// map style leaves the timing to the warp page (HandleWarpPageNotification); the cut style ends
// its fade in with another, quick one.
void UpdateScreenFade(ScreenFade* self, PadRecord* pad)
{
    s32 mode = self->mode;
    f32 elapsed = g_gameClock.elapsed - self->modeStartTime;
    f32 duration;
    f32 progress;
    switch (mode) {
    case SCREEN_FADE_MODE_IDLE:
        if (StartFadeSkip(self, pad, SCREEN_FADE_MODE_FADING_OUT) != 0) return;
        break;
    case SCREEN_FADE_MODE_FADING_OUT:
        if (self->style != SCREEN_FADE_STYLE_MAP) {
            duration = 0.5f;
            if (self->style == mode) duration = 1.5f;   // mode is FADING_OUT, the value of SCREEN_FADE_STYLE_SLOW: retail compares with the register
            // The music fades with the picture unless the same level is reloaded.
            if (duration < elapsed) {
                mode = SCREEN_FADE_MODE_LOADING;
                SetVolumeChannel6Factors((self->active.flags & WORLD_LOAD_FLAG_SAME_LEVEL) == 0, 0.0f);
            } else {
                progress = elapsed / duration;
                f32 hi = 1.0f;
                f32 lo = 0.0f;
                if (progress < lo) progress = lo;
                else if (hi < progress) progress = hi;
                self->opacity = progress;
                SetVolumeChannel6Factors((self->active.flags & WORLD_LOAD_FLAG_SAME_LEVEL) == 0, 1.0f - progress);
            }
        }
        break;
    case SCREEN_FADE_MODE_FADING_IN: {
        s32 style = self->style;
        if (style != SCREEN_FADE_STYLE_MAP) {
            duration = 0.25f;
            if (style == SCREEN_FADE_STYLE_SLOW) duration = 1.0f;
            if (duration < elapsed) {
                if (style == mode) {   // SCREEN_FADE_STYLE_CUT, the value of mode (FADING_IN): another, quick fade in
                    self->style = SCREEN_FADE_STYLE_QUICK;
                    self->modeStartTime = g_gameClock.elapsed;
                    self->opacity = 1.0f;
                } else {
                    mode = SCREEN_FADE_MODE_IDLE;
                }
            } else {
                self->opacity = 1.0f - elapsed / duration;
            }
        }
        break;
    }
    case SCREEN_FADE_MODE_LOADING:
        // Wait while no request is left to hand over and the world load is still pending.
        if (!(self->active.kind == FADE_REQUEST_KIND_NONE && g_worldLoadRequest != 0)) {
            mode = SCREEN_FADE_MODE_FADING_IN;
        }
        break;
    }
    SetScreenFadeMode(self, mode);
}

// Draws the screen fade when one is active: the quick style is a black full-screen sprite with
// alpha opacity * 255, the slow style draws the coloured triangle set at that opacity (or the
// sprite when there is none); the map and cut styles draw nothing.
void DrawScreenFade(ScreenFade* self)
{
    if (g_currentWorld != 0 && g_screenFade.mode != SCREEN_FADE_MODE_IDLE) {
        // Only the quick and slow styles draw; the slow one uses the triangle set when there is one.
        // (Written with a jump into the sprite step: the if/else and switch forms reorder retail's
        // style tests.)
        s32 style = self->style;
        if (style != SCREEN_FADE_STYLE_SLOW) {
            if (style < SCREEN_FADE_STYLE_MAP) {
                if (style == SCREEN_FADE_STYLE_QUICK) goto drawSprite;
            }
            return;
        }
        if (g_coloredTriangleSet != 0) {
            DrawColoredTriangles(g_coloredTriangleSet, self->opacity);
            return;
        }
    drawSprite:
        // A black sprite over the whole screen.
        f32 alpha = self->opacity * 255.0f;
        WriteColoredSpritePacket(0, 0, 0, (s32)alpha, 0.0f, 0.0f, 640.0f, 492.80002f, &g_gsPacketWriter);
    }
}

// Starts a screen fade to the request (a level to load) in a style, only if no fade is running:
// pops an active step sequence element unless it is in its state 2, flags whether the request
// reloads the level just played, and begins FADING_OUT when a world exists, or LOADING straight
// away.
void StartScreenFade(ScreenFade* self, FadeRequest* request, s32 style)
{
    s32 mode;

    if (self->mode == SCREEN_FADE_MODE_IDLE) {
        if (g_activeStepSequence != 0) {
            if (g_activeStepSequence->mode != 2) {
                PopActiveSequenceElement(g_currentWorld);
            }
        }
        if (request->key == 0 || SameAsFixedKey::Of(request->key)) {
            request->flags |= WORLD_LOAD_FLAG_SAME_LEVEL;
        } else {
            request->flags &= ~WORLD_LOAD_FLAG_SAME_LEVEL;
        }
        self->active = *request;
        self->style = style;
        mode = SCREEN_FADE_MODE_LOADING;
        if (g_currentWorld != 0) {
            mode = SCREEN_FADE_MODE_FADING_OUT;
        }
        SetScreenFadeMode(self, mode);
    }
}

// Stores a fade request and its style as the screen fade's skip request (the request is copied as
// its first 16 bytes and its flags word).
void SetFadeSkipRequest(ScreenFade* dst, FadeRequestBlock* src, s32 style)
{
    s32 flags = src->mid;
    u64 firstHalf = src->pair.lo;
    u64 secondHalf = src->pair.hi;
    ((QuadP*)&dst->skipRequest)->lo = firstHalf;
    ((QuadP*)&dst->skipRequest)->hi = secondHalf;
    dst->skipStyle = style;
    dst->skipRequest.flags = flags;
}

// While the player has no control (the pad select flag is held) and a skip request is stored,
// Start copies it into the active one (flagging whether it reloads the level just played),
// switches the fade to the mode and gives 1; otherwise gives 0.
s32 StartFadeSkip(ScreenFade* self, PadRecord* pad, s32 mode)
{
    if (IsPadSelectFlagHeld(g_currentWorld) != 0 && self->skipRequest.kind != FADE_REQUEST_KIND_NONE && (pad->flags & PAD_BUTTON_START) != 0) {
        ClearPadPressedBits(pad, PAD_BUTTON_START);
        *(FadeRequestBlock*)&self->active = *(FadeRequestBlock*)&self->skipRequest;
        self->style = self->skipStyle;
        FadeRequest* request = &self->active;
        IdentityKey* levelKey = request->key;
        if (levelKey == 0 || SameKeys::Of(levelKey, &g_loadedLevelKey)) {
            request->flags |= WORLD_LOAD_FLAG_SAME_LEVEL;
        } else {
            request->flags &= ~WORLD_LOAD_FLAG_SAME_LEVEL;
        }
        SetScreenFadeMode(self, mode);
        return 1;
    }
    return 0;
}

LINKER_REMNANT(func_001F0218);

// Switches the screen fade to a mode (nothing if unchanged): leaving LOADING closes the warp page,
// IDLE clears the opacity, FADING_OUT sets up the fade out (for the map style the warp cursor of
// the destination entry; the cut style goes straight to LOADING), LOADING queues the request's
// world load (and sets the opacity to 1), FADING_IN starts fading back in (for the map style the
// map page opens, the cut style fades in from black).
void SetScreenFadeMode(ScreenFade* self, s32 mode)
{
    if (self->mode == mode) return;
    if (self->mode == SCREEN_FADE_MODE_LOADING) {
        if (g_currentWarpPage != 0) {
            SetWarpPageMode(g_currentWarpPage, WARP_PAGE_CLOSED);
        }
    }
    switch (mode) {
    case SCREEN_FADE_MODE_IDLE:
        self->opacityWord = 0;
        break;

    // LOADING: hand the fade's request to the world loader; the screen stays black.
    case SCREEN_FADE_MODE_LOADING:
    loading:
        if (self->active.kind != FADE_REQUEST_KIND_NONE) {
            FadeRequest* request = &self->active;
            QueueWorldLoad((WorldLoadRequest*)&g_worldLoadRequest, (WorldKeyBlock*)request->key, request->arrivalKeyA, request->arrivalKeyB, request->flags);
        }
        self->active.kind = FADE_REQUEST_KIND_NONE;
        self->opacity = 1.0f;
        self->skipRequest.kind = FADE_REQUEST_KIND_NONE;
        break;

    // FADING_OUT: the map style first puts the warp cursor on the destination; without a page or
    // a known level it falls back to the quick style. The cut style skips to LOADING.
    case SCREEN_FADE_MODE_FADING_OUT:
        switch (self->style) {
        case SCREEN_FADE_STYLE_MAP: {
            s32 levelId = GetLevelIdByKey((LevelInfo*)self->active.key);
            s32 episode = levelId >> 8;
            s32 level = levelId & 0xFF;
            if (g_currentWarpPage != 0 && levelId != -1) {
                s32 cursor = WARP_ENTRY_HIDEOUT;
                if (episode != 0) cursor = level;
                SetWarpCursor(g_currentWarpPage, cursor, WARP_OPEN_FROM_FADE);
                ShowCountedScreenElement(g_currentWorld);
            } else {
                self->style = SCREEN_FADE_STYLE_QUICK;
            }
            break;
        }
        case SCREEN_FADE_STYLE_CUT:
            mode = SCREEN_FADE_MODE_LOADING;
            goto loading;
        }
        SetElementStackState(&g_elementStack, 8);
        break;

    // FADING_IN: the map style reopens the map page (the previous episode's when the stack's
    // resume state equals the style), or turns into the cut style without one; the cut style
    // fades up from black.
    case SCREEN_FADE_MODE_FADING_IN:
        switch (self->style) {
        case SCREEN_FADE_STYLE_MAP:
            if (self->style == g_elementStack.resumeState) {
                s32 episodeIndex = g_previousEpisodeIndex;
                if (episodeIndex != -1) {
                    g_mapScreenList.current = g_mapScreenList.nodes[episodeIndex];
                }
            }
            if (g_mapScreenList.current != 0) {
                g_mapScreenList.current->openKind = WARP_OPEN_FROM_FADE;
                SetWarpPageMode(g_mapScreenList.current, WARP_PAGE_CLOSING);
            } else {
                self->style = SCREEN_FADE_STYLE_CUT;
            }
            break;
        case SCREEN_FADE_STYLE_CUT:
            FadeScreenToBlack(0.25f);
            self->style = SCREEN_FADE_STYLE_QUICK;
            break;
        }
        break;
    }
    self->mode = mode;
    self->modeStartTime = g_gameClock.elapsed;
}

// Starts the screen fade, in a style, to load a level and arrive at an arrival point.
// Retail leaves the request's arrivalKeyB (the second arrival key QueueWorldLoad passes on) unset: it is
// whatever the stack held, and StartScreenFade keeps it. Harmless while the first key is -1
// (FindArrivalPoint then ignores the second); nothing may rely on its value.
void StartLevelFade(IdentityKey* levelKey, s32 arrivalKey, s32 style)
{
    FadeRequest request;
    request.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
    request.key = levelKey;
    request.arrivalKeyA = arrivalKey;
    request.flags = 0;
    StartScreenFade(&g_screenFade, &request, style);
}

// The warp entry the player is at: the saved level's entry, or the hideout's when the element
// stack's resume state is 2; the page compares its cursor with it before confirming.
s32 GetCurrentWarpEntry(void)
{
    if (g_elementStack.resumeState != 2) {
        return g_saveData->levelIndex;
    }
    return WARP_ENTRY_HIDEOUT;
}

// True when warp entry `entry` is available on this page: a level entry when the save marks the
// level of the page's episode (slot) as open (its flag bit 0), the boss entry once the hub is open
// and an episode flag of the slot's mask (g_warpSlotKindMasks) is set, the hideout always. Slot 5
// has no entries 1 and 7. The episode and level looked at go to outEpisode and outLevel when given
// (unset for the boss entry).
s32 IsWarpEntryAvailable(WarpPage* self, s32 entry, s32* outEpisode, s32* outLevel)
{
    s32 available = 0;
    s32 episode;
    s32 level;
    if (entry == WARP_ENTRY_HIDEOUT) {
        episode = 0;
        level = 4;   // the hideout's level in episode 0
        available = 1;
    } else {
        s32 slot = self->slot;
        s32 allowed = 1;
        if (slot == 5 && (entry == 1 || entry == 7)) {
            allowed = 0;
        }
        if (entry == WARP_ENTRY_BOSS) {
            if (allowed != 0) {
                if (g_saveData->episodes[slot].levels[WARP_ENTRY_HUB].flags & 1) {
                    s32 episodeFlags = g_saveData->episodes[slot].flags;
                    available = (episodeFlags & g_warpSlotKindMasks[slot]) != 0;
                }
            }
        } else {
            s32 isLevel = entry < WARP_ENTRY_LEVEL_COUNT;
            level = -1;
            if (isLevel) {
                level = entry;
            }
            episode = slot;
            available = 0;
            if (allowed != 0) {
                available = g_saveData->episodes[episode].levels[level].flags & 1;
            }
        }
    }
    if (outEpisode != 0) {
        *outEpisode = episode;
    }
    if (outLevel != 0) {
        *outLevel = level;
    }
    return available;
}

// True when the cursor may stop on the entry: never the boss entry; an entry that is available, or
// one whose group is open: the hub opens the first levels, the boss entry the later ones (the
// split depends on the slot).
s32 IsWarpEntryReachable(void* self, s32 entry)
{
    WarpPage* page = (WarpPage*)self;
    s32 reachable;
    if (entry == WARP_ENTRY_BOSS) {
        return 0;
    }
    reachable = IsWarpEntryAvailable(page, entry, 0, 0);
    if (reachable == 0) {
        switch (page->slot) {
        case 1:
            if (entry >= 2) {
                if (entry < 6) {
                    reachable = IsWarpEntryAvailable(page, WARP_ENTRY_HUB, 0, 0);
                } else if (entry < 8) {
                    reachable = IsWarpEntryAvailable(page, WARP_ENTRY_BOSS, 0, 0);
                }
            }
            break;
        case 2:
        case 3:
        case 4:
            if (entry >= 2) {
                if (entry < 5) {
                    reachable = IsWarpEntryAvailable(page, WARP_ENTRY_HUB, 0, 0);
                } else if (entry < 8) {
                    reachable = IsWarpEntryAvailable(page, WARP_ENTRY_BOSS, 0, 0);
                }
            }
            break;
        }
    }
    return reachable;
}

// Slot 16 of the warp page: starts the placed object, sets its flag bits 40-41 to 1, becomes the
// map screen list's current page when an episode is under way, and takes its slot from its id
// (0x1C7 to 1, 0x1C8 to 2, 0x1C9 to 3, 0x1C6 to 4, 0x1CA to 5, else the current episode),
// registering itself there.
void StartWarpPage(WarpPage* self)
{
    StartPlacedObject(self);
    self->flags = (self->flags & ~(3UL << 40)) | (1UL << 40);
    if (g_saveData->episodeIndex) {
        u8* list = (u8*)&g_mapScreenList;
        ((PtrP*)&((WarpPageList*)list)->current)->v = self;
    }
    switch (self->id) {
    case 0x1C7: self->slot = 1; break;
    case 0x1C8: self->slot = 2; break;
    case 0x1C9: self->slot = 3; break;
    case 0x1C6: self->slot = 4; break;
    case 0x1CA: self->slot = 5; break;
    default: self->slot = g_saveData->episodeIndex; break;
    }
    g_mapScreenList.nodes[self->slot] = self;
}

// Slot 15 of the warp page, after loading: resolves its links, starts its child objects, gives each
// entry a random phase (0 to 2 pi) and speed (0.5 to 0.7) for its idle spin, clears its dim values,
// and selects no entry.
void PostLoadWarpPage(WarpPage* self)
{
    ListFrame walk;
    BaseObject* child;
    WarpEntry* entry;
    s32 i;

    PostLoadPlacedObject(self);
    ResolveObjectLinks(self, 0x34, g_warpPageLinks);
    BeginPageWalk::Of(&walk, &self->children);
    while ((child = NextPageNode::Of(&walk)) != 0) {
        ResolveAndStartObject(child);
    }
    entry = self->entries;
    for (i = 0; i < WARP_ENTRY_COUNT; i++) {
        f32 zero = 0.0f;
        entry->dimTarget = zero;
        entry->dim = zero;
        entry->phase = RandomFloatInRange(zero, 6.2831855f);   // 2 pi
        entry->speed = RandomFloatInRange(0.5f, 0.7f);
        entry++;
    }
    self->selected = -1;
    g_activeListFrames = walk.prev;
}

// Shows the caption of the entry (its level's name; episode 0's level 4 for the hideout, none for
// the boss entry) and makes it the selected entry.
void SelectWarpPageEntry(WarpPage* self, s32 entry)
{
    if (entry == WARP_ENTRY_HIDEOUT) {
        SetElementTextFromEntry(&g_copiedTextCaption, 0, 4);
    } else {
        CopiedTextCaption* caption = &g_copiedTextCaption;
        s32 isLevel = entry < WARP_ENTRY_LEVEL_COUNT;
        s32 level = isLevel ? entry : -1;
        SetElementTextFromEntry(caption, self->slot, level);
    }
    SetWarpPageSelectedEntry(self, entry);
}

// Stores the warp entry and its at-end flag that the warp page's confirm step reads and clears; the
// first argument is unused.
void SetPendingWarpEntry(s32 unused, s32 entry, s32 atEnd)
{
    g_pendingWarpEntry = entry;
    g_pendingWarpEntryAtEnd = atEnd;
}

// When the page closes (SetWarpPageMode) and a warp entry is pending: shows the letterbox and the
// current level's title caption, plays the entry's animation on the page (from its start or its
// end), wakes the objects its close animation starts, and clears the pending entry.
void AnnouncePendingWarpEntry(WarpPage* self)
{
    if (g_pendingWarpEntry == -1) return;
    // The letterbox (shorter in the hideout, level 4 of episode 0) and the level's title caption.
    SetScreenElementHoldTime(&g_letterboxElement, ((g_saveData->episodeIndex << 8) | g_saveData->levelIndex) == 4 ? 0.5f : 2.0f);
    g_letterboxElement.vt->setMode(&g_letterboxElement, 2);
    CopiedTextCaption* caption = &g_copiedTextCaption;
    caption->pending = 0;
    caption->vt->setMode(caption, 0);
    SetElementTextFromEntry(caption, g_saveData->episodeIndex, g_saveData->levelIndex);
    caption->announce = 1;
    SetScreenElementHoldTime(caption, 0.0f);
    caption->vt->setMode(caption, 2);
    // Play the entry's animation, forward or back from its end, and wake what its close starts.
    Animation* animation = self->entries[g_pendingWarpEntry].animation;
    if (animation != 0) {
        f32 startTime = 0.0f;
        if (g_pendingWarpEntryAtEnd == 0) startTime = animation->length;
        ReplaceAnimationPlayer(animation, self, 0, (AnimationPlayer**)&self->entryPlayer, startTime, 0.0f);
    }
    if (self->closeAnimation != 0) {
        for (s32 i = 0; i < self->closeAnimation->startCount; i++) {
            AnimEvent* event = &self->closeAnimation->startList[i];
            if (event->kind == 10) {
                BaseObject* object = FindFirstObjectById(self->world, 0x104, event->firstArg.i, self);
                if (object != 0) object->desc->addToParent(object);
            }
        }
    }
    g_pendingWarpEntry = -1;
}

// Update slot of the warp page, every frame: by mode, CLOSED stops the page's animations and takes
// it out of the world once both are gone, BROWSING moves the highlight to the cursor's entry and
// eases the marker point towards it, WARPING plays the chosen entry's animation (backwards to
// leave the hub's entry); then every entry's dim, spin and mark levels ease towards their targets.
void UpdateWarpPage(WarpPage* self, f32 dt)
{
    UpdatePlacedObject(self, dt);
    switch (self->mode) {
    case WARP_PAGE_CLOSED:
        if (self->closePlayer != 0) {
            StopAnimationPlayer(self->closePlayer);
            self->closePlayer = 0;
        }
        if (self->entryPlayer != 0) {
            StopAnimationPlayer((AnimationPlayer*)self->entryPlayer);
            self->entryPlayer = 0;
        }
        if (self->closePlayer == 0 && self->entryPlayer == 0) {
            self->desc->removeFromParent(self);
        }
        break;
    case WARP_PAGE_BROWSING:
        if (self->lastCursor != self->cursor) {
            SelectWarpPageEntry(self, self->cursor);
            if (IsWarpEntryAvailable(self, self->lastCursor, 0, 0) != 0) {
                self->entries[self->lastCursor].cursorLevel = 0.0f;
            }
            if (IsWarpEntryAvailable(self, self->cursor, 0, 0) != 0) {
                self->entries[self->cursor].cursorLevel = 1.0f;
            }
            self->entries[WARP_ENTRY_BOSS].cursorLevel = self->entries[WARP_ENTRY_HUB].cursorLevel;
            self->lastCursor = self->cursor;
        }
        *(u128*)&self->smoothPoint = ApproachPointWithRamp(*(u128*)&self->smoothPoint, *(u128*)&self->targetPoint, g_gameClock.step,
                                                     (RampProfile*)g_warpPointRamp, 0);
        break;
    case WARP_PAGE_WARPING:
        if (self->lastCursor != self->cursor) {
            if (self->warpChosen == 0) {
                SelectWarpPageEntry(self, self->cursor);
                SetScreenElementHoldTime(&g_copiedTextCaption, 0.0f);
                g_copiedTextCaption.vt->show(&g_copiedTextCaption);
            }
            // Read as a 64-bit value: GCSE then does not take this read for the later
            // `target = self->cursor`, which retail loads again (docs/TOOLCHAIN.md, "GCSE").
            s64 cursor = self->cursor;
            s32 back = 0;
            if (cursor != WARP_ENTRY_HUB || self->warpChosen != 0) {
                back = 1;
            }
            s32 target;
            if (back != 0) {
                target = self->cursor;
            } else {
                target = GetCurrentWarpEntry();
            }
            Animation* animation = self->entries[target].animation;
            if (g_elementStack.resumeState != 2) {
                self->entries[GetCurrentWarpEntry()].cursorLevel = 0.0f;
                self->entries[self->cursor].cursorLevel = 1.0f;
                self->entries[self->cursor].availableLevel = 1.0f;
                self->entries[WARP_ENTRY_BOSS].cursorLevel = self->entries[WARP_ENTRY_HUB].cursorLevel;
            }
            if (animation != 0) {
                f32 start = 0.0f;
                if (back != 0) {
                    start = animation->length;
                }
                f32 rate = 1.0f;
                if (back != 0) {
                    rate = -1.0f;
                }
                ReplaceAnimationPlayer(animation, self, 1, (AnimationPlayer**)&self->entryPlayer, start, rate);
                SetPendingWarpEntry((s32)self, target, back);
            }
            self->warpChosen = 0;
            self->lastCursor = self->cursor;
        }
        break;
    }
    if (self->mode != WARP_PAGE_CLOSED) {
        for (s32 i = 0; i < WARP_ENTRY_COUNT; i++) {
            WarpEntry* entry = &self->entries[i];
            entry->dim = ApproachValueWithRamp(entry->dim, entry->dimTarget, g_gameClock.step, (RampProfile*)g_warpDimRamp, 0);
            entry->phase = WrapAngle(entry->phase + entry->speed * g_gameClock.step);
            PlacedObject* availableMark = (PlacedObject*)entry->availableObject;
            PlacedObject* cursorMark = (PlacedObject*)entry->cursorObject;
            if (availableMark != 0) {
                availableMark->rampNode->level = ApproachValueWithRamp(availableMark->rampNode->level, entry->availableLevel, dt,
                                                       (RampProfile*)(self->openKind == WARP_OPEN_FROM_MENU ? g_warpLevelRampKind2 : g_warpLevelRamp), 0);
            }
            if (cursorMark != 0) {
                cursorMark->rampNode->level = ApproachValueWithRamp(cursorMark->rampNode->level, entry->cursorLevel, dt,
                                                       (RampProfile*)(self->openKind == WARP_OPEN_FROM_MENU ? g_warpLevelRampKind2 : g_warpLevelRamp), 0);
            }
        }
    }
}

// Slot 0xA0 of the warp page: builds the page's transform with the camera zoom forced to 1.0 so the
// page ignores the zoom, applies it, then restores the camera's zoom and zoom goal.
void ApplyWarpPageTransform(WarpPage* obj, u8* cam, void* xf)
{
    // a stack buffer used as two record types
    u8 transform[0x50];
    Camera* camera = g_camera;
    f32 savedZoom = camera->zoom;
    f32 savedZoomGoal = camera->zoomGoal;
    SnapCameraZoom(camera, 1.0f);
    BuildPlacedObjectTransform(obj, (Quad16*)xf, (ScaledTransform*)transform);
    BuildMatrixFromRotationAndTranslation((const Vec4*)((Camera*)cam)->position, (const Mat3*)&((Camera*)cam)->rotationMatrix, (Mat4A*)transform);
    ApplyPlacedObjectTransform(obj, (Camera*)cam, (ScaledTransform*)transform);
    SnapCameraZoom(g_camera, savedZoom);
    g_camera->zoomGoal = savedZoomGoal;
}

// Slot 13 of the warp page: base handling, then when an animation finishes (notification 5, msg
// the player) the page moves on by mode: OPENING enters the mode it was opened for, WARPING lets
// the screen fade start the load, and CLOSING, when the close player is the one that finished,
// ends a fade that is fading in and closes the page.
void HandleWarpPageNotification(WarpPage* self, s32 kind, void* msg)
{
    HandlePlacedObjectNotification(self, kind, msg);
    if (kind != 5) return;
    switch (self->mode) {
    case WARP_PAGE_OPENING:
        SetWarpPageMode(self, self->openKind);
        return;
    case WARP_PAGE_WARPING:
        SetScreenFadeMode(&g_screenFade, SCREEN_FADE_MODE_LOADING);
        return;
    case WARP_PAGE_CLOSING: {
        if ((AnimationPlayer*)msg != self->closePlayer) return;
        ScreenFade* fade = &g_screenFade;
        if (fade->mode == SCREEN_FADE_MODE_FADING_IN) {
            SetScreenFadeMode(fade, SCREEN_FADE_MODE_IDLE);
        }
        SetWarpPageMode(self, WARP_PAGE_CLOSED);
        return;
    }
    }
}

// Switches the warp page's mode (nothing if unchanged). Leaving OPENING or CLOSING stops its sound,
// leaving BROWSING hides the caption and undims the entries, leaving CLOSED puts the page in the
// world and sets each entry's available and cursor marks at once. Then it sets up the new mode;
// OPENING and CLOSING play the page's open or close animation and fall back to CLOSED without one.
void SetWarpPageMode(WarpPage* self, u32 next)
{
    s32 i;
    Animation* pageAnimation;
    s32 current = self->mode;
    if (current == (s32)next) {
        return;
    }
    // Leaving the old mode.
    switch (current) {
    case WARP_PAGE_OPENING:
    case WARP_PAGE_CLOSING:
        StopSoundRecord((PlayingSound*)self->sound, 0);
        break;
    case WARP_PAGE_BROWSING:
        if (self->warpChosen == 0) {
            g_copiedTextCaption.vt->hide(&g_copiedTextCaption);
        }
        for (s32 n = 0; n < WARP_ENTRY_COUNT; n++) {
            self->entries[n].dimTarget = 0;
        }
        break;
    // Leaving CLOSED: show the page and set each entry's lit and cursor marks at once.
    case WARP_PAGE_CLOSED: {
        f32 one = 1.0f;
        self->desc->addToParent(self);
        for (s32 n = 0; n < WARP_ENTRY_COUNT; n++) {
            WarpEntry* entry = &self->entries[n];
            if (IsWarpEntryAvailable(self, n, (s32*)0, (s32*)0)) {
                entry->availableLevel = one;
                s32 cursorEntry;
                if (self->openKind == WARP_OPEN_FROM_FADE) {
                    cursorEntry = GetCurrentWarpEntry();
                } else {
                    cursorEntry = self->cursor;
                }
                if (n == cursorEntry) {
                    entry->cursorLevel = one;
                } else {
                    entry->cursorLevel = 0;
                }
            } else {
                entry->cursorLevel = 0;
                entry->availableLevel = 0;
            }
        }
        self->entries[WARP_ENTRY_BOSS].cursorLevel = self->entries[WARP_ENTRY_HUB].cursorLevel;
        for (s32 n = 0; n < WARP_ENTRY_COUNT; n++) {
            WarpEntry* entry = &self->entries[n];
            PlacedObject* availableMark = (PlacedObject*)entry->availableObject;
            PlacedObject* cursorMark = (PlacedObject*)entry->cursorObject;
            if (availableMark) {
                availableMark->desc->addToParent(availableMark);
                EnsureObjectWorldNode(availableMark);
                availableMark->rampNode->rate = 0;
                availableMark->rampNode->level = entry->availableLevel;
            }
            if (cursorMark) {
                cursorMark->desc->addToParent(cursorMark);
                EnsureObjectWorldNode(cursorMark);
                cursorMark->rampNode->rate = 0;
                cursorMark->rampNode->level = entry->cursorLevel;
            }
        }
        break;
    }
    }
    // Entering the new mode.
    switch (next) {
    // OPENING: for a fade's warp, play the arrival entry's animation; from the menu, light the
    // reachable entries, show the cursor's caption and play the open sound; then the page's open
    // animation.
    case WARP_PAGE_OPENING: {
        if (self->openKind == WARP_OPEN_FROM_FADE) {
            s32 awayFromHub = self->cursor != WARP_ENTRY_HUB;
            Animation* animation;
            s32 entryOffset;
            if (awayFromHub) {
                entryOffset = self->cursor * sizeof(WarpEntry);
            } else {
                entryOffset = GetCurrentWarpEntry() * sizeof(WarpEntry);
            }
            // self->entries[...].animation, written as address arithmetic over the byte offset:
            // retail computes it so
            animation = *(Animation**)((u8*)self + entryOffset + 0x2F8);
            if (animation) {
                f32 startTime = 0;
                if (awayFromHub) {
                    startTime = animation->length;
                }
                ReplaceAnimationPlayer(animation, self, 0, (AnimationPlayer**)&self->entryPlayer, startTime, 0.0f);
            }
        } else {
            Animation* animation = self->entries[WARP_ENTRY_HUB].animation;
            if (animation) {
                ReplaceAnimationPlayer(animation, self, 0, (AnimationPlayer**)&self->entryPlayer, 0.0f, 0.0f);
            }
            f32 zero = 0.0f;
            SetWarpPageSelectedEntry(self, self->cursor);
            self->smoothPoint = self->targetPoint;
            SelectWarpPageEntry(self, self->cursor);
            SetScreenElementHoldTime(&g_copiedTextCaption, zero);
            g_copiedTextCaption.vt->show(&g_copiedTextCaption);
            StartSoundEffect(0x8A, (PlayingSound**)&self->sound, 0, 0, 3000.0f, 300.0f, 1.0f, zero, zero, 0, 0);
            // Entries 0 and 2 to 7 get the bright rings.
            for (i = 0; i < WARP_ENTRY_COUNT; i++) {
                WarpEntry* entry = &self->entries[i];
                s32 reachable = IsWarpEntryReachable(self, i);
                entry->reachable = reachable;
                s32 bright = 0;
                if (reachable != 0 && ((u32)(i - 2) < 6 || i == 0)) {
                    bright = 1;
                }
                entry->brightColors = bright;
                entry->dim = entry->dimTarget = 0.0f;
            }
        }
        self->lastCursor = self->cursor;
        pageAnimation = self->openAnimation;
        if (pageAnimation != 0) {
            goto playPageAnimation;
        }
        goto closeInstead;
    }
    // CLOSING: hide the caption (with the close sound when leaving by the menu), announce the
    // level reached and play the close animation.
    case WARP_PAGE_CLOSING: {
        if (self->warpChosen == 0) {
            g_copiedTextCaption.vt->hide(&g_copiedTextCaption);
            if (self->openKind == WARP_OPEN_FROM_MENU) {
                StartSoundEffect(0x8B, (PlayingSound**)&self->sound, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            }
        }
        AnnouncePendingWarpEntry(self);
        pageAnimation = self->closeAnimation;
        if (pageAnimation == 0) {
            goto closeInstead;
        }
    playPageAnimation:
        ReplaceAnimationPlayer(pageAnimation, self, 0, &self->closePlayer, 0.0f, 1.0f);
        self->mode = next;
        goto stampTime;
    }
    // BROWSING: dim every entry but the selected one.
    case WARP_PAGE_BROWSING:
        for (s32 n = 0; n < WARP_ENTRY_COUNT; n++) {
            if (n != self->selected) {
                self->entries[n].dimTarget = 1.0f;
            }
        }
        self->mode = next;
        goto stampTime;
    case WARP_PAGE_WARPING:
        self->lastCursor = -1;
        break;
    // CLOSED: take the entries' marks off the page.
    case WARP_PAGE_CLOSED:
        for (i = 0; i < WARP_ENTRY_COUNT; i++) {
            PlacedObject* availableMark = (PlacedObject*)self->entries[i].availableObject;
            PlacedObject* cursorMark = (PlacedObject*)self->entries[i].cursorObject;
            if (availableMark) {
                if (availableMark->rampNode) {
                    RemoveObjectNodeFromWorld(availableMark->rampNode);
                }
                availableMark->desc->removeFromParent(availableMark);
            }
            if (cursorMark) {
                if (cursorMark->rampNode) {
                    RemoveObjectNodeFromWorld(cursorMark->rampNode);
                }
                cursorMark->desc->removeFromParent(cursorMark);
            }
        }
        break;
    default:
        break;
    }
    // (The jumps keep retail's block order; break-based forms let GCC thread the CLOSED fallback
    // into the switch.)
setMode:
    self->mode = next;
stampTime:
    self->modeTime = g_gameClock.elapsed;
    return;
closeInstead:
    next = WARP_PAGE_CLOSED;
    goto setMode;
}

// Moves the warp page's cursor: while CLOSED or CLOSING it stores the cursor and the open kind and
// opens the page; while BROWSING it stores the cursor and starts WARPING when a fade opened it.
void SetWarpCursor(WarpPage* self, s32 cursor, s32 openKind)
{
    switch (self->mode) {
    case WARP_PAGE_CLOSED:
    case WARP_PAGE_CLOSING:
        self->cursor = cursor;
        self->openKind = openKind;
        SetWarpPageMode(self, WARP_PAGE_OPENING);
        return;
    case WARP_PAGE_BROWSING:
        self->cursor = cursor;
        if (openKind == WARP_OPEN_FROM_FADE) {
            SetWarpPageMode(self, WARP_PAGE_WARPING);
        }
        return;
    }
}

// Starts closing the warp page when it is OPENING or BROWSING (SetWarpMenuOpen, on leaving the
// map without a warp).
void BeginWarpPageClose(WarpPage* self)
{
    s32 mode = self->mode;
    if (mode < WARP_PAGE_WARPING) {
        if (mode > WARP_PAGE_CLOSED) {
            SetWarpPageMode(self, WARP_PAGE_CLOSING);
        }
    }
}

// The directions of a warp cursor table's columns (g_warpCursorTables): each row is an entry, each
// column the entry the cursor moves to that way (-1 for none).
enum WarpCursorDirection { WARP_CURSOR_UP = 0, WARP_CURSOR_DOWN = 1, WARP_CURSOR_LEFT = 2, WARP_CURSOR_RIGHT = 3 };

// Moves the warp page's cursor one way (a WarpCursorDirection) through the slot's cursor table to
// the next reachable entry, skipping the unreachable ones, and plays the move sound; the refuse
// sound if there is none or the slot has no table.
void MoveWarpCursor(WarpPage* self, s32 direction)
{
    s32 (*table)[4] = g_warpCursorTables[self->slot];
    if (table == 0) {
        StartSoundEffect(WARP_SOUND_REFUSE, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        return;
    }
    s32 next = table[self->cursor][direction];
    while (next != -1 && self->entries[next].reachable == 0) {
        next = table[next][direction];
    }
    if (next != -1 && self->entries[next].reachable != 0) {
        SetWarpCursor(self, next, WARP_OPEN_FROM_MENU);
        StartSoundEffect(WARP_SOUND_MOVE, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    } else {
        StartSoundEffect(WARP_SOUND_REFUSE, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    }
}

// Gives in out the screen position (in 640x492.8 pixel units) of one of an entry's two anchor
// objects (the second when useSecond is set): its point is taken into the page's frame, then the
// camera's, and projected; the screen centre if the entry has no such object.
void ProjectWarpEntryToScreen(WarpPage* self, s32 entry, s32 useSecond, f32* out)
{
    Vec4 point;
    BaseObject* anchor;
    if (useSecond != 0) {
        anchor = (BaseObject*)self->entries[entry].secondAnchor;
    } else {
        anchor = (BaseObject*)self->entries[entry].firstAnchor;
    }
    if (anchor != 0) {
        TransformPointBetweenFrames((PlacedObject*)anchor->parent, self, (Vec4*)&((TransformObject*)anchor)->pos, &point);
        Camera* camera = g_camera;
        Vu0::Q(point) = Vu0::Rotate(camera->rotation, Vu0::Q(point));
        Vu0::Q(point) = Vu0::Add(Vu0::Q(camera->position), Vu0::Q(point));
        ProjectPointToCamera(camera, &point, out);
        // From -1..1 (y up) to pixels (y down).
        out[0] = out[0] * 320.0f + 320.0f;
        out[1] = out[1] * -246.40001f + 246.40001f;
    } else {
        out[0] = 320.0f;
        out[1] = 246.40001f;
    }
}

// Makes the entry the selected one: the marker's target point becomes the entry's first anchor
// in the page's frame (or the origin), the entry is undimmed and the previous selection dimmed.
void SetWarpPageSelectedEntry(WarpPage* self, s32 entry)
{
    // Written over byte offsets: a field access here changes retail's code. 0x534 is selected,
    // 0x2F8 + 0x34 * n + 0x14 entries[n].firstAnchor, + 0x28 entries[n].dimTarget, 0x550
    // targetPoint.
    u8* base = (u8*)self;
    if (*(s32*)(base + 0x534) == entry) {
        return;
    }
    BaseObject* anchor = *(BaseObject**)(base + entry * 0x34 + 0x30C);
    if (anchor != 0) {
        TransformPointBetweenFrames((PlacedObject*)anchor->parent, self, (Vec4*)&((TransformObject*)anchor)->pos, (Vec4*)((base + 0x550)));
    } else {
        *(Quad16*)(base + 0x550) = *(Quad16*)&g_zeroVector;
    }
    u8* dimTargets = base + 0x320;
    u8* dimTarget = dimTargets + entry * 0x34;
    *(s32*)dimTarget = 0;
    s32 previous = *(s32*)(base + 0x534);
    if (previous != -1) {
        *(f32*)(dimTargets + previous * 0x34) = 1.0f;
    }
    *(s32*)(base + 0x534) = entry;
}

extern const char g_warpMenuHint[40] = "&2T&. : Back\n&2(&. : Move\n&2X&. : Warp";
// Slot 1 of the map screen list (g_mapScreenList): the hint text ("Back / Move / Warp") in the
// warp text style, shown for good at 0.6 scale, with no map page yet.
void InitWarpMenu(WarpPageList* self)
{
    SetupScreenElementText(self);
    if (IsFontLoaded(2) != 0) {
        self->frame = &g_warpTextStyle;
        self->frame->font = GetFontById(2);
    }
    SetScreenElementHoldTime(self, 0.0f);
    SetScreenElementScale(self, 0.6f);
    self->color = 0xDF7F7F7F;
    self->vt->setText(self, g_warpMenuHint);
    self->current = 0;
    FillMemory(self->nodes, 0, sizeof(self->nodes));
}

// The buttons that leave the map.
#define WARP_MENU_BACK_BUTTONS (PAD_BUTTON_TRIANGLE | PAD_BUTTON_SELECT | PAD_BUTTON_START)

// Slot 4 (handlePad): the map's input while it is open on a page: Triangle, Select or Start (or a
// pulled-out pad) closes it, the d-pad moves the cursor between entries, Cross warps to the entry
// under it (or closes when it is the level the player is in); the hint shrinks over an entry not
// yet open.
void HandleWarpMenuInput(WarpPageList* self, PadRecord* pad)
{
    s32 place[2];   // the cursor entry's episode and level
    s32 available;
    s32 stepX;
    s32 stepY;

    if (self->current == 0) return;
    if (self->current->mode != WARP_PAGE_BROWSING) return;
    if (self->current->warpChosen != 0) return;
    if ((pad->flags & WARP_MENU_BACK_BUTTONS) != 0 || pad->connectionMode == 1) {
        PopStackElement(&g_elementStack);
        ClearPadPressedBits(&g_padRecord, WARP_MENU_BACK_BUTTONS);
        return;
    }
    if (self->mode != self->current->mode) return;

    available = IsWarpEntryAvailable(self->current, self->current->cursor, &place[0], &place[1]);
    stepX = GetPadHorizontalStep(pad);
    stepY = GetPadVerticalStep(pad);
    pad->nextStepTimeX = g_gameClock.elapsed + pad->stepDelayX;
    pad->nextStepTimeY = g_gameClock.elapsed + pad->stepDelayY;

    if (stepY < 0) {
        MoveWarpCursor(self->current, WARP_CURSOR_UP);
    } else if (stepY > 0) {
        MoveWarpCursor(self->current, WARP_CURSOR_DOWN);
    } else if (stepX < 0) {
        MoveWarpCursor(self->current, WARP_CURSOR_LEFT);
    } else if (stepX > 0) {
        MoveWarpCursor(self->current, WARP_CURSOR_RIGHT);
    } else if ((pad->flags & PAD_BUTTON_CROSS) != 0) {
        ClearPadPressedBits(&g_padRecord, PAD_BUTTON_CROSS);
        if (self->current->cursor != GetCurrentWarpEntry()) {
            if (available != 0) {
                IdentityKey* levelKey = (IdentityKey*)LookupLevelInfo((place[0] << 8) | place[1]);
                self->current->warpChosen = 1;
                PopStackElement(&g_elementStack);
                StartLevelFade(levelKey, -1, SCREEN_FADE_STYLE_MAP);
            } else {
                StartSoundEffect(WARP_SOUND_REFUSE, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            }
        } else {
            PopStackElement(&g_elementStack);
        }
    }

    if (available != 0) {
        self->scaleTarget = 1.0f;
    } else {
        self->scaleTarget = g_scaleTargetSmall;
    }
    self->scale = ApproachValueWithRamp(self->scale, self->scaleTarget, g_gameClock.step, (RampProfile*)g_warpLevelRampKind2, 0);
}

// Slot 3 (setTopOfStack): opening hides the other elements, puts the cursor on the player's level
// (the hub's entry, or 0 when it is closed, from the hideout) and stops the game (element stack
// state 7); closing, unless a warp was chosen, plays the page's close and resumes play (state 3).
// The staged voice of level 0x308 (episode 3, level 8) pauses meanwhile.
void SetWarpMenuOpen(WarpPageList* self, s32 open)
{
    if ((open != 0) != (self->open == 0)) return;
    if (open != 0) {
        HideScreenElements();
        s32 entry = GetCurrentWarpEntry();
        if (entry == WARP_ENTRY_HIDEOUT) {
            entry = (IsWarpEntryAvailable(self->current, WARP_ENTRY_HUB, 0, 0) != 0);
        }
        SetWarpCursor(self->current, entry, WARP_OPEN_FROM_MENU);
        self->scaleTarget = 1.0f;
        self->scale = 1.0f;
        Animation* animation = self->current->openAnimation;
        if (animation != 0) {
            SetScreenElementSlideInTime(self, animation->length);
        }
        GameProgress* progress = g_saveData;
        if (((progress->episodeIndex << 8) | progress->levelIndex) == 0x308) {
            PauseStagedBankVoice();
        }
        self->vt->show(self);
        SetPadSelectFlags(1);
        ResetPadStepRepeat(&g_padRecord);
        SetElementStackState(&g_elementStack, 7);
    } else {
        self->vt->hide(self);
        if (self->current->warpChosen == 0) {
            BeginWarpPageClose(self->current);
            Animation* animation = self->current->closeAnimation;
            if (animation != 0) {
                SetScreenElementSlideOutTime(self, animation->length);
            }
            ClearPadSelectFlags(1);
            SetElementStackState(&g_elementStack, 3);
            GameProgress* progress = g_saveData;
            if (((progress->episodeIndex << 8) | progress->levelIndex) == 0x308) {
                ResumeStagedBankVoice();
            }
        }
    }
    self->open = open;
}

// Draws a filled circle as a triangle fan of n segments from angle on: c1 at the centre, c2 on the
// rim (flags 2: every other rim point transparent; flags 1 picks the other blend setting).
void DrawColoredCircle(f32 cx, f32 cy, f32 radius, f32 angle, s32 n, s32* c1, s32* c2, s32 flags)
{
    FanPoint rim;   // the rim point, and the transparent black of the alternate rim points
    s32 i;
    f32 step = 6.2831855f / (f32)n;   // 2 pi / n
    // The alpha test never passes but still writes the frame (no depth); the depth test always
    // passes; normal or additive blend.
    BeginGifTag(&g_gsPacketWriter, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&g_gsPacketWriter, GS_TEST_1, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS));
    AddGifRegisterWrite(&g_gsPacketWriter, GS_ALPHA_1, (flags & 1) ? GS_ALPHA(GS_BLEND_SOURCE, GS_BLEND_ZERO, GS_BLEND_SOURCE, GS_BLEND_DEST) : GS_ALPHA_NORMAL);
    // The fan: the centre, then n + 1 rim points (the last closes it). Screen pixels go to GS
    // coordinates (x + 2048 - 320, y / 2.2 + 2048 - 112, in 1/16 pixel).
    BeginGifTag(&g_gsPacketWriter, GS_PRIM_TRIANGLE_FAN | GS_PRIM_GOURAUD | GS_PRIM_BLEND, 2, GIF_REGS2(GIF_REG_RGBAQ, GIF_REG_XYZF2));
    AddGifRgbaEntry(&g_gsPacketWriter, *c1);
    AddGifXyzfEntry(&g_gsPacketWriter, (u32)(s32)((cx + 1728.0f) * 16.0f),
                  (u32)(s32)((cy * 0.454545468f + 1936.0f) * 16.0f), 0, 0);
    rim.k = 0;
    for (i = 0; i < n + 1; i++) {
        ComputeSinCos(WrapAngle(angle), &rim.x, &rim.y);
        rim.x = rim.x * radius + cx;
        rim.y = rim.y * radius + cy;
        if ((i & 1) && (flags & 2)) {
            AddGifRgbaEntry(&g_gsPacketWriter, rim.k);
        } else {
            AddGifRgbaEntry(&g_gsPacketWriter, *c2);
        }
        angle += step;
        AddGifXyzfEntry(&g_gsPacketWriter, (u32)(s32)((rim.x + 1728.0f) * 16.0f),
                      (u32)(s32)((rim.y * 0.454545468f + 1936.0f) * 16.0f), 0, 0);
    }
}

// A colour of the warp map, one byte per channel, passed to DrawColoredCircle.
struct WarpColor {
    u8 r, g, b, a;
    WarpColor() {}
    void SetAlpha(s32 a_) { a = a_; }
    WarpColor(u8 r_, u8 g_, u8 b_, u8 a_)
    {
        r = r_;
        g = g_;
        b = b_;
        a = a_;
    }
};

// Slot 9 (draw): the map's cursor ring and its marker on the selected entry, then two counter-
// spinning rings on each reachable entry (bright on entries 0 and 2 to 7, grey on the rest) and,
// on levels whose flag 2 is set, a glyph of font 3: "k" once the save's flag 2 is set, else "l"
// (the level's key [inference]).
void DrawWarpMenu(WarpPageList* self)
{
    if (self->current == 0) {
        return;
    }
    f32 one = 1.0f;
    // Draw with the camera zoom at 1, as the page itself is (ApplyWarpPageTransform).
    Camera* camera = g_camera;
    f32 savedZoom = camera->zoom;
    f32 savedZoomGoal = camera->zoomGoal;
    SnapCameraZoom(camera, one);
    // The marker: a dark spinning shadow ring under the pulsing triangle set, at the smoothed point.
    if (g_coloredTriangleSet != 0) {
        Vec4 v;
        f32 out[2];
        WarpColor inner;
        WarpColor outer;
        f32 fade = self->blend * self->blend;
        Vu0::Q(v) = Vu0::Q(self->current->smoothPoint);
        Camera* view = g_camera;
        Vu0::Q(v) = Vu0::Rotate(view->rotation, Vu0::Q(v));
        Vu0::Q(v) = Vu0::Add(Vu0::Q(view->position), Vu0::Q(v));
        ProjectPointToCamera(view, &v, out);
        out[0] = out[0] * 320.0f + 320.0f;
        out[1] = out[1] * -246.40001f + 246.40001f;
        inner.r = 0;
        inner.g = 0;
        inner.b = 0;
        inner.a = (u8)(s32)(fade * 145.0f);
        outer.r = 0;
        outer.g = 0;
        outer.b = 0;
        outer.a = 0;
        DrawColoredCircle(out[0], out[1], 40.0f, WrapAngle(g_gameClock.elapsed), 12, (s32*)&inner, (s32*)&outer, 2);
        f32 pulse = Sine(g_gameClock.elapsed * 10.0f);
        DrawTriangleGroups(g_coloredTriangleSet, out[0], out[1], pulse * 0.2f + one, fade);
    }
    // Each reachable entry: two counter-spinning rings and, on a level with flag 2, its glyph.
    for (s32 i = 0; i < WARP_ENTRY_COUNT; i++) {
        WarpEntry* entry = &self->current->entries[i];
        if (entry->reachable == 0) {
            continue;
        }
        WarpColor c0, c1, c2;
        if (entry->brightColors != 0) {
            c0 = WarpColor(0x9F, 0xFF, 0xE8, 0x4B);
            c1 = WarpColor(0x5C, 0xFF, 0xB6, 0);
            c2 = WarpColor(0x19, 0xFF, 0x64, 0);
        } else {
            c0 = WarpColor(0xE8, 0xE8, 0xE8, 0x4B);
            c1 = WarpColor(0xB6, 0xB6, 0xB6, 0);
            c2 = WarpColor(0x4B, 0x4B, 0x4B, 0);
        }
        f32 pos[2];
        ProjectWarpEntryToScreen(self->current, i, 0, pos);
        f32 size = entry->dim * self->blend;
        // A shown level with flag 2 whose save lacks flag 2 pulses.
        if (AreFloatsNearlyEqual(size, 1.0f, 0.0001f) && i < WARP_ENTRY_LEVEL_COUNT) {
            s32 slot = self->current->slot;
            if ((GetLevelFlags((slot << 8) | i) & 2)
                && !(g_saveData->episodes[slot].levels[i].flags & 2)) {
                size = Sine(g_gameClock.elapsed * 20.0f) * 0.2f + 0.8f;
            }
        }
        WarpColor a = c0;
        WarpColor b = c1;
        DrawColoredCircle(pos[0], pos[1], size * g_warpCircleScale, entry->phase, 14, (s32*)&a, (s32*)&b, 3);
        b = c0;
        a = c1;
        DrawColoredCircle(pos[0], pos[1], size * g_warpInnerCircleScale, -entry->phase, 10, (s32*)&b, (s32*)&a, 3);
        if (i < WARP_ENTRY_LEVEL_COUNT) {
            s32 slot = self->current->slot;
            if (GetLevelFlags((slot << 8) | i) & 2) {
                f32 scale = entry->dim;
                s32 flags = g_saveData->episodes[slot].levels[i].flags;
                Font* font = GetFontById(3);
                f32 fontScale = g_warpLabelFontScale[0] * scale;
                PushFontScale(font, fontScale, fontScale);
                LayoutBuilder layout;
                f32 x = pos[0];
                f32 y = pos[1];
                b = *(WarpColor*)&self->rgba;
                b.SetAlpha(0xFF);
                s32 held = *(s32*)&b;
                layout.Pos(x, y);
                layout.Size(0.0f, 0.0f);
                S32P colorWord;
                colorWord.v = held;
                layout.Color(&colorWord.v);
                layout.SetHorizontalAlign(TEXT_ALIGN_CENTER);
                layout.SetVerticalAlign(TEXT_ALIGN_CENTER);
                DrawFontString(font, (flags & 2) ? "k" : "l", &layout, 0, &g_gsPacketWriter);
                PopFontScale(font);
            }
        }
    }
    SnapCameraZoom(g_camera, savedZoom);
    g_camera->zoomGoal = savedZoomGoal;
}

// The style above (g_warpTextStyle) and g_warpInnerCircleScale are built by the static initialiser GCC writes
// here (ConstructWarpTextStyleGlobals), and its _GLOBAL_$I$ (ConstructWarpTextStyleGlobalsAtStartup) follows the 12 bytes the linker left
// of a function this file wrote out after it (tools/compile.py moves the block there).
LINKER_REMNANT_AFTER_INIT(func_001F2728);
