// SPDX-License-Identifier: CC0-1.0
// The file from 0x16F608 to 0x1793C0: the player, class 0x07 (struct Player in
// include/switched_collider.h), its methods, its state changes and its target choice. Its name
// is ours, after the class.
#include "common.h"
#include "game_clock.h"
#include "screen_fade.h"
#include "hit_kind.h"
#include "power_up.h"
#include "asm_functions.h"
#include "globals.h"
#include "switched_collider.h"
#include "clockwerk_boss.h"
#include "clockwerk_head.h"
#include "entry_queue.h"
#include "object_link.h"
#include "message_body.h"
#include "object_event.h"
#include "shapes.h"
#include "screen_element.h"
#include "base_object.h"
#include "placed_object.h"
#include "world.h"
#include "font.h"
#include "level_entry.h"
#include "threshold_range.h"
#include "assist_controller.h"
#include "render_frame.h"
#include "background_job.h"
#include "vu0.h"
#include "group_marker.h"
#include "game_progress.h"
#include "bump_allocator.h"
#include "camera.h"
#include "path_curve_object.h"
#include "asm_func.h"
#include "hit_request.h"
#include "transform_object.h"
#include "list_iter.h"
#include "vu0.h"
#include "ramp_profile.h"
#include "animation.h"
#include "effect.h"
#include "anim_curve.h"
#include "fpu.h"
#include "attachment.h"
#include "object_message.h"
#include "scaled_transform.h"
#include "pickup.h"
#include "transform_object.h"
#include "state_walker.h"
#include "aim_blend_grid.h"
#include "on_off_object.h"
#include "mul_rotation.h"
#include "value_range.h"
#include "counted_collider.h"
#include "chain_link.h"
#include "state_walker_group.h"
#include "warp_page.h"
#include "pooled_object.h"
#include "object_pool.h"
#include "sound_level.h"
#include "state_graph.h"
#include "target_binding.h"
#include "point_object.h"
#include "listed_collision_part.h"
#include "texture_render_object.h"
#include "object_finder.h"
#include "collider_pose.h"
#include "mesh_hit_sample.h"
#include "functions/base_object.h"
#include "functions/blend_animation.h"
#include "functions/camera.h"
#include "functions/camera_controller.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/curve_segment.h"
#include "functions/effect_spawner.h"
#include "functions/entry_queue.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/on_off_object.h"
#include "functions/oscillator.h"
#include "functions/pad_input.h"
#include "functions/path_follower.h"
#include "functions/player_aim.h"
#include "functions/player_link.h"
#include "functions/player_mode.h"
#include "functions/player_path.h"
#include "functions/player_request.h"
#include "functions/player_state2.h"
#include "functions/player_target.h"
#include "functions/point_graph.h"
#include "functions/pooled_object.h"
#include "functions/pose_source.h"
#include "functions/screen_element.h"
#include "functions/script_machine.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/target_lists.h"
#include "functions/trail_ribbon.h"
#include "functions/turning_collider.h"
#include "functions/warp_menu.h"
#include "functions/clockwerk_boss.h"
#include "functions/world_contacts.h"
#include "functions/anim_record.h"
#include "functions/collider_span.h"
#include "functions/effect.h"
#include "functions/placed_object.h"
#include "functions/world.h"
#include "value_range.h"
#include "pad_record.h"
#include "step_sequence.h"
#include "identity_key.h"

// The collider flag that marks a collider as an attack volume (StartPlayer sets it on the
// player's five; other files test it as 0x8000 << 28).
#define COLLIDER_FLAG_ATTACK_VOLUME ((u64)0x8000 << 28)

// The deferred changes queued in Player::pendingFlags (0x2254), carried out by
// ApplyPendingPlayerStateRequest at the next step.
enum PlayerPendingFlag {
    PLAYER_PENDING_STATE = 0x1,       // pendingState and pendingSubState
    PLAYER_PENDING_CANE_MODE = 0x2,   // pendingCaneMode
    PLAYER_PENDING_JUMP_KIND = 0x8,   // pendingJumpKind
    PLAYER_PENDING_CALLBACK = 0x10,   // RunPlayerCallback
};

// The kinds of notification HandlePlayerNotification handles.
enum PlayerNotificationKind {
    PLAYER_NOTIFY_OBJECT_GONE = 0x2,       // msg is the object going away [inference: removed from the world]
    PLAYER_NOTIFY_ANIM_ENDED = 0x5,        // msg is the animation player whose clip ended
    PLAYER_NOTIFY_ANIM_LOOPED = 0x7,       // msg is the animation player [inference: its clip looped]
    PLAYER_NOTIFY_ENTERED_COLLIDER = 0xA,  // source entered by obj
    PLAYER_NOTIFY_LEFT_COLLIDER = 0xB,     // source left by obj
    PLAYER_NOTIFY_ANIM_MARKER = 0x13,      // source is the animation player, code the marker
};

// The animation markers of Sly's clips the player acts on (PLAYER_NOTIFY_ANIM_MARKER's code).
enum PlayerAnimMarker {
    PLAYER_MARKER_ROOT_MOTION = 0x138,     // take the velocity from the clip's moved track
    PLAYER_MARKER_HOLD_FOCUS = 0x13A,
    PLAYER_MARKER_RELEASE_FOCUS = 0x13B,
    PLAYER_MARKER_SPIN_START = 0x13C,
    PLAYER_MARKER_SPIN_STOP = 0x13D,
    PLAYER_MARKER_KEYS_FLY_OUT = 0x13E,    // key scene: effects fly from Sly to the keys
    PLAYER_MARKER_KEYS_RETURN_END = 0x13F, // key scene: the time the returning effects arrive
    PLAYER_MARKER_KEYS_OPEN = 0x140,       // key scene: the keys open their locks
    PLAYER_MARKER_NEXT_ATTACK = 0x143,     // the next attack may start
    PLAYER_MARKER_CALLBACK = 0x144,        // run the player's callback
    PLAYER_MARKER_PRESS_ARM = 0x15E,
    PLAYER_MARKER_PRESS_DISARM = 0x15F,
};

// The targets the key walkers are set to (SetStateWalkerTarget).
enum KeyWalkerTarget {
    KEY_WALKER_LOCKED = 0x22E,     // the lock waits for Sly (the start key when the episode's flag is not set)
    KEY_WALKER_OPEN_ALL = 0x22F,   // every key found: the lock opens
    KEY_WALKER_OPEN_SOME = 0x230,  // found, but keys are still missing
    KEY_WALKER_MISSING = 0x231,    // not found yet
};

#define KEY_EFFECT_KIND 0x1A           // the effect that flies between Sly and a key
#define KEY_EFFECT_MIN_DISTANCE 300.0f // the shortest distance a key effect's flight time is based on
#define KEY_EFFECT_OUT_SPEED 1800.0f   // units a second, flying out (life = distance / speed)
#define KEY_EFFECT_BACK_SPEED 600.0f   // units a second, flying back

// The pose source of the child-sum kind (g_childSumPoseSourceMethods): the attachment base and a
// word of its own at 0x1C.
struct ChildSumPoseSource : Attachment {
    u8 pad18[0x1C - 0x18];
    s32 f1C;                // 0x1C: 2 at set-up
};

// The ramp ApproachValueWithRamp turns the player's spin angle (0x2434) back to zero with
// (UpdatePlayerSpin); the two ids are those of the spin's links (0x16F, 0x170).
struct SpinRampParams { f32 maxSpeed; f32 endSpeed; f32 rampTime; f32 maxAccel; s32 f10; s32 f14; };

// An object the player was queued to (+0x2BE0, +0x26D4), a StateWalkerGroup (state_walker_group.h):
// its flag mask, its graph at +0x2D4, its walker at +0x2D8, and the list of the objects at +0x304
// (count at +0x300), each a StateWalkerObject whose own walker is at +0x2D4 and whose object linked
// by id 0x22D (g_stateWalkerObjectStartLinks) is at +0x2D8: the place the key effects fly to or from.
struct WalkerHost { u8 pad00[0x140]; Vec4 worldPos; u8 pad150[0x2D0 - 0x150]; s32 levelFlag; void* walker; union { void* groupWalker; void* keyTarget; }; u8 pad2DC[0x300 - 0x2DC]; s32 count; WalkerHost* list[1]; };

// What HandlePlayerNotification is handed: the sender first; then an object or a time; then an
// event code.
struct PlayerNotification {
    void* source;           // 0x00
    union {
        void* obj;          // 0x04
        f32 time;           // 0x04
    };
    s32 code;               // 0x08
};

// The animation player the notifications of kind 0x13 come from.
struct PlayerNoticePlayer {
    u8 pad00[0x08];
    Animation* anim;        // 0x08
    u8 pad0C[0x14 - 0x0C];
    f32 time;               // 0x14
    f32 speed;              // 0x18
};

// The pose (ColliderPose) as FillPlayerPushRecord fills it: the heading, and the weight (0x34)
// cleared as an integer.
struct PushRecord { u8 pad00[0x30]; f32 heading; s32 weight; };

// The objects the player is told about (GetPlayerInteractFlags, ReceivePlayerNode and the two
// activation queues): each reads only the word at 0x2D0, a mode (1 and 2 are captions).
struct InteractTarget {
    u8 pad0[0x2D0];
    s32 mode;               // 0x2D0
};

struct TargetArcSource {
    BaseObject* target;
    f32 curveDistance;      // 0x04: the distance along the target's curve (TargetCandidate's)
    u8 pad08[8];
    Vec4 point;             // 0x10: the point the arc goes to when there is no target
};

// A target the player may aim at: two quads (ScoreTargetCandidate's hit, ChooseBestTargetCandidate's
// result, the pair the player keeps at 0x2B70).
struct TargetHit {
    union {
        Vec4 objectQuad;    // 0x00
        void* obj;          // 0x00: the object aimed at, none for a point on the ground (ScoreTargetCandidate)
    };
    Vec4 point;             // 0x10
};

struct TargetCandidate;

typedef s32 (*SortCompareFn)(void* a, void* b);

extern u8 g_childSumPoseSourceMethods[];
extern u8 g_snapshotPoseSourceMethods[];
extern f32 g_contactSideSigns[];
extern s32 g_selectedPowerUp;
extern s32 g_controlBlockingElementCount;
extern s32 g_screenFadeMode;
extern f32 g_phaseTimeOffset;
extern s32 D_00270454;
extern f32 g_pathFinishMargin;
extern f32 g_pathStartMargin;
extern f32 g_steepSlopeThreshold;
extern f32 g_pathProbeDistance;
extern const f32 D_0024AFA0;

// Other files' functions.
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
extern "C" f32 FloatRemainder(f32 x, f32 y);
extern "C" void* FillMemory(void* p, s32 value, s32 size);
void UpdateColliderBounds(Collider* self);
void ExpandColliderBoundsBySphere(void* self, void* center, f32 radius);
void HeapSortRecords(void* records, s32 n, s32 size, SortCompareFn cmp);
void SortElements(void* base, u32 n, u32 size, s32 (*compare)(const void* x, const void* y));
s32 CompareDistanceFromPlayer(TargetCandidate* a, TargetCandidate* b);

// This file's functions, called before their definitions.
void DropPlayerFromHold(Player* self);
void FillPlayerPushRecord(Player* self, PushRecord* out);
void UpdatePlayerWhileAnimationDriven(Player* self);
void SetPlayerState(Player* self, s32 state, s32 sub);
void ApplyPlayerAttackHits(Player* self);
void RunPlayerQueuedActivations(Player* self);
void ChooseBestTargetCandidate(Player* self, s32 itemCount, BaseObject** items, TargetHit* out, f32* outTime);
void RecordPlayerTargetMemo(Player* self);

// size: pointer, word accesses only
Player* g_player = 0;
f32 g_jumpSpeedBase = 455.0f;
f32 g_jumpKind3SpeedScale = 0.699999988f;
f32 g_jumpKind4SpeedScale = 0.600000024f;
f32 g_soundEffect94Volume = 0.699999988f;
f32 g_soundEffect7EVolume = 0.600000024f;
f32 g_rollSpeed = 1000.0f;
f32 g_rollMinStartSpeed = 850.0f;
f32 g_rollRadius = 50.0f;

f32 g_slideRateFirst = 0.8f;
f32 g_slideRateSecond = 0.5f;
f32 g_rollMinDuration = 0.25f;

ObjectLink g_playerCharacterLinks[151] = {
    {0x0, 0x145, 0x1188},
    {0x0, 0x82, 0x724},
    {0x0, 0x83, 0x774},
    {0x2, 0x84, 0x7C4},
    {0x2, 0x85, 0x814},
    {0x2, 0x86, 0x864},
    {0x2, 0x87, 0x8B4},
    {0x0, 0x92, 0x914},
    {0x0, 0x93, 0x934},
    {0x0, 0x94, 0x954},
    {0x0, 0x95, 0x974},
    {0x0, 0x96, 0x994},
    {0x0, 0x97, 0x9B4},
    {0x0, 0x98, 0x9D4},
    {0x0, 0x99, 0x9F4},
    {0x0, 0x9F, 0xA24},
    {0x0, 0xA0, 0xA44},
    {0x0, 0xA1, 0xA64},
    {0x0, 0xA2, 0xA84},
    {0x0, 0xA3, 0xAA4},
    {0x0, 0xA4, 0xAC4},
    {0x0, 0xA5, 0xAE4},
    {0x0, 0xA6, 0xB04},
    {0x0, 0xA7, 0xB24},
    {0x0, 0xA9, 0xB28},
    {0x0, 0xA8, 0xB2C},
    {0x0, 0xAA, 0xB34},
    {0x0, 0xAB, 0xB54},
    {0x0, 0xAC, 0xB74},
    {0x0, 0xAD, 0xB94},
    {0x0, 0xAE, 0xBB4},
    {0x0, 0xAF, 0xBD4},
    {0x0, 0xB0, 0xBF4},
    {0x0, 0xB1, 0xC14},
    {0x0, 0xB2, 0xC34},
    {0x0, 0xB4, 0xC38},
    {0x0, 0xB3, 0xC3C},
    {0x0, 0xB5, 0xC44},
    {0x0, 0xB6, 0xC94},
    {0x2, 0xB7, 0xCE4},
    {0x2, 0xB8, 0xD34},
    {0x2, 0xB9, 0xD84},
    {0x2, 0xBA, 0xDD4},
    {0x0, 0xBB, 0xE24},
    {0x0, 0xBC, 0xE28},
    {0x0, 0xBD, 0xE2C},
    {0x2, 0xBE, 0xE34},
    {0x2, 0xBF, 0xE84},
    {0x2, 0xC0, 0xED4},
    {0x2, 0xC1, 0xF24},
    {0x2, 0xC2, 0xF74},
    {0x2, 0xC3, 0xFC4},
    {0x2, 0xC4, 0x1014},
    {0x2, 0xDD, 0x1018},
    {0x2, 0xDE, 0x101C},
    {0x0, 0x8C, 0x1020},
    {0x0, 0x8D, 0x1024},
    {0x0, 0x8E, 0x1028},
    {0x0, 0x90, 0x1030},
    {0x0, 0x91, 0x1034},
    {0x0, 0x157, 0x2364},
    {0x0, 0x158, 0x2370},
    {0x0, 0x159, 0x237C},
    {0x0, 0x8B, 0x1038},
    {0x2, 0x9E, 0x1060},
    {0x0, 0x9A, 0x1064},
    {0x0, 0x9D, 0x1068},
    {0x0, 0x9B, 0x1040},
    {0x0, 0x9C, 0x1050},
    {0x0, 0x7D, 0x21C4},
    {0x0, 0xF3, 0x2544},
    {0x0, 0xF7, 0x2550},
    {0x0, 0xF5, 0x2560},
    {0x0, 0xF9, 0x256C},
    {0x2, 0xFB, 0x257C},
    {0x2, 0xFF, 0x2588},
    {0x2, 0xFD, 0x2598},
    {0x2, 0x101, 0x25A4},
    {0x2, 0x103, 0x25B0},
    {0x2, 0x104, 0x25B4},
    {0x0, 0x105, 0x25B8},
    {0x0, 0x107, 0x25C0},
    {0x0, 0x1B8, 0x25C8},
    {0x2, 0x106, 0x25BC},
    {0x2, 0x108, 0x25C4},
    {0x2, 0x11A, 0x25D4},
    {0x0, 0x64, 0x1390},
    {0x2, 0x65, 0x1394},
    {0x2, 0x66, 0x1398},
    {0x2, 0x67, 0x13AC},
    {0x2, 0x68, 0x13B0},
    {0x2, 0x69, 0x13D4},
    {0x2, 0x6A, 0x13D8},
    {0x2, 0x6B, 0x13DC},
    {0x2, 0x6C, 0x13E0},
    {0x2, 0x6D, 0x13EC},
    {0x2, 0x6E, 0x14A8},
    {0x2, 0x6F, 0x14AC},
    {0x2, 0x70, 0x14B0},
    {0x2, 0x71, 0x14B4},
    {0x2, 0x72, 0x14B8},
    {0x2, 0x73, 0x14BC},
    {0x2, 0x74, 0x14C0},
    {0x2, 0x75, 0x14C4},
    {0x2, 0x76, 0x14CC},
    {0x2, 0x78, 0x14D0},
    {0x2, 0x77, 0x14D4},
    {0x2, 0x79, 0x14D8},
    {0x2, 0x7A, 0x14DC},
    {0x2, 0x7B, 0x146C},
    {0x2, 0x7C, 0x13C4},
    {0x0, 0xE2, 0x112C},
    {0x0, 0xE3, 0x1130},
    {0x0, 0xE4, 0x1134},
    {0x0, 0xE5, 0x1138},
    {0x0, 0xE6, 0x113C},
    {0x0, 0xE7, 0x1140},
    {0x0, 0xE8, 0x1144},
    {0x0, 0xE9, 0x1148},
    {0x0, 0xEA, 0x1150},
    {0x0, 0xEC, 0x1154},
    {0x0, 0xEB, 0x1158},
    {0x0, 0xED, 0x115C},
    {0x0, 0xEE, 0x1160},
    {0x2, 0xEF, 0x110C},
    {0x2, 0xF1, 0x1110},
    {0x2, 0xF2, 0x1114},
    {0x2, 0x109, 0x25CC},
    {0x2, 0x10A, 0x25D0},
    {0x2, 0x172, 0x243C},
    {0x6, 0x51, 0x2490},
    {0x6, 0x5A, 0x2494},
    {0x2, 0x17D, 0x26D8},
    {0x2, 0x17E, 0x26E0},
    {0x2, 0x17F, 0x26E8},
    {0x2, 0x180, 0x26F0},
    {0x2, 0x181, 0x26F8},
    {0x2, 0x182, 0x2700},
    {0x2, 0x183, 0x2708},
    {0x2, 0x184, 0x2710},
    {0x2, 0x185, 0x271C},
    {0x2, 0x186, 0x2720},
    {0x2, 0x18B, 0x272C},
    {0x20, 0x18D, 0x604},
    {0x2, 0x11B, 0x1070},
    {0x2, 0x11C, 0x107C},
    {0x2, 0x11D, 0x1088},
    {0x2, 0x153, 0x274C},
    {0x2, 0x154, 0x2754},
    {0x2, 0x155, 0x2760},
    {0x2, 0x156, 0x2764}
};
ObjectLink g_playerObjectLinks[27] = {
    { 0x4, 0x60, 0x24F8 },
    { 0x2, 0x161, 0x588 },
    { 0x2, 0x162, 0x58C },
    { 0x2, 0x163, 0x590 },
    { 0x4, 0x5B, 0x2390 },
    { 0x2, 0x62, 0x2394 },
    { 0x2, 0x63, 0x2398 },
    { 0x4, 0x16F, 0x23D0 },
    { 0x4, 0x170, 0x23D4 },
    { 0x2, 0x173, 0x23D8 },
    { 0x4, 0x160, 0x584 },
    { 0x20, 0x164, 0x59C },
    { 0x20, 0x165, 0x5A0 },
    { 0x20, 0x166, 0x5A4 },
    { 0x22, 0x169, 0x267C },
    { 0x22, 0x7E, 0x25D8 },
    { 0x2, 0x7F, 0x25DC },
    { 0x2, 0x80, 0x25E0 },
    { 0x2, 0x1B9, 0x25E4 },
    { 0x22, 0x81, 0x25E8 },
    { 0x6, 0x50, 0x1504 },
    { 0x26, 0x18E, 0x1508 },
    { 0x26, 0x18F, 0x150C },
    { 0x26, 0x190, 0x1510 },
    { 0x26, 0x191, 0x1514 },
    { 0x22, 0x192, 0x1518 },
    { 0x26, 0x151, 0x2750 }
};
f32 g_phaseSoundInitial0[4] = { 0.0f, 0.5f, 0.5f, 0.5f };
f32 g_phaseSoundInitial1[4] = { 0.0f, 0.25f, 0.449999988f, 0.449999988f };
f32 g_phaseSoundInitial2[4] = { 0.0f, 0.25f, 0.449999988f, 0.449999988f };
f32 g_phaseSoundInitial3[4] = { 0.0f, 0.5f, 0.5f, 0.5f };
f32 g_phaseSoundInitial4[4] = { 0.0f, 0.5f, 0.5f, 0.5f };
f32 g_ledgeHandOffsetInitial[4] = { 37.0f, 0.0f, 25.0f, 0.0f };
f32 g_playerGravityScale = 1.29999995f;
f32 g_playerMass = 238689.0f;
f32 D_00263708 = 0.0f;
f32 D_0026370C = 0.0f;
f32 g_caneTrailSpeedAlphaCurve[4] = { -1.5f, 0.00100000005f, 0.0f, 0.0f };
f32 g_caneTrailAgeAlphaCurve[4] = { 1.0f, -4.0f, 0.0f, 0.0f };
RampProfile g_playerTiltRampProfile = { 10.0f, 0.0f, 0.5f, 50.0f };
RampProfile g_steeringRampProfileSlow = { 40.0f, 0.0f, 0.25f, 200.0f };
RampProfile g_steeringRampProfileFast = { 15.0f, 0.0f, 0.25f, 100.0f };
f32 g_steeringBlendBySpeedCurve[4] = { -0.200000003f, 0.00200000009f, 0.0f, 0.0f };
f32 g_steeringBlendByLeanCurve[4] = { 0.200000003f, 0.0f, 0.800000012f, 0.0f };
f32 g_turnTowardRotationRates[4] = { 40.0f, 0.0f, 0.100000001f, 0.0f };
f32 g_rollSpinGain[4] = { 0.0f, 2.5f, 0.0f, 0.0f };
f32 g_keySceneStopGain[4] = { 0.0f, 5.0f, 0.0f, 0.0f };
f32 g_hurtContactFriction = 1.0f;
f32 g_hurtContactBounce = 0.3f;
f32 g_standContactFriction = 1.5f;

f32 g_hurtContactLimitRate = 2.0f;

f32 g_hurtContactLimitScale[3] = { 0.1f, 2.0f, 0.0f };
f32 g_keyEffectScale = 0.875999987f;
s32 g_spinTargetRateDefault = 50;
s32 g_spinTargetRateSubState8 = 100;
f32 g_motionLookaheadTime = 0.100000001f;
f32 g_followPullRange = 1000.0f;
f32 g_followPullOffset = 20.0f;
f32 g_followPullDrop = -7.5f;
f32 g_followPullArmScale[2] = { 0.5f, 0.0f };
f32 g_followPullCurve[4] = { 0.0f, 2.0f, -1.0f, 0.0f };
f32 g_railWalkAttackRigOffset[4] = { -20.0f, 5.0f, -25.0f, 0.0f };
f32 g_railWalkAttackRigAngles[4] = { 0.0f, -0.600000024f, 0.5f, 0.0f };
f32 g_railSlideAttackRigOffset[4] = { -20.0f, 5.0f, -25.0f, 0.0f };
f32 g_railSlideAttackRigAngles[4] = { 0.0f, -0.600000024f, 0.5f, 0.0f };
f32 g_railWalkAttackRigPivot[4] = { 0.0f, 0.0f, -100.0f, 0.0f };
f32 g_railWalkAttackTiltScale = -0.5f;
f32 g_railWalkFootSpan = 100.0f;
f32 g_hookTurnRamp[6] = { 4.0f, 0.0f, 0.5f, 10.0f, 0.0f, 0.0f };
f32 g_followPullFootCurve[4] = { 0.0f, 0.5f, 0.0f, 0.0f };
f32 g_footProbeTopOffset = 50.0f;
f32 g_footProbeBottomOffset = -50.0f;
f32 g_scaleApproachRamp[3] = { 5.0f, 0.0f, 0.100000001f };
f32 g_invisibleOuterFadeScale = 0.349999994f;
f32 g_invisibleInnerFadeScale = 0.0f;
SpinRampParams g_spinRampParams = { 50.0f, 0.0f, 0.25f, 0.0f, 0x16F, 0x170 };
f32 g_cameraPoseMaxOffset = 75.0f;
f32 g_cameraPoseMinOffset = -325.0f;
f32 g_cameraHeightMaxOffset = -50.0f;
f32 g_cameraHeightMinOffset = -350.0f;
f32 g_cameraHeightStartOffset[2] = { -300.0f, 0.0f };
f32 g_standPoseWeightCurve[4] = { 1.5f, -0.5f, 0.0f, 0.0f };
f32 g_pivotApproachRamp[4] = { 1500.0f, 0.0f, 0.5f, 0.0f };
f32 g_heightApproachRamp[4] = { 4000.0f, 0.0f, 4.0f, 0.0f };
f32 g_forceApproachRamp[4] = { 600.0f, 300.0f, 0.100000001f, 50.0f };
f32 g_playerCallbackWindow[2] = { 0.150000006f, 0.25f };
f32 g_positionApproachRamp[3] = { 1000.0f, 0.0f, 0.25f };
f32 g_uprightThreshold = 0.899999976f;
f32 g_rollEndSpinThreshold[2] = { 8.0f, 0.0f };

s32 g_stateFallbackChain[16] = { -1, 36, 36, 36, -1, 36, 36, 36, 36, -1, 45, 45, 41, 40, 0, 0 };
f32 g_hurtChainGravity[4] = { 0.0f, 0.0f, -750.0f, 0.0f };
f32 g_waterChainGravity[4] = { 0.0f, 0.0f, 500.0f, 0.0f };
f32 g_railReverseFacingDot = -0.200000003f;
f32 g_soundEffect50Volume = 1.0f;
f32 g_soundEffect50Pitch = 0.5f;
f32 g_jumpAttackStrikeDuration = 0.25f;
f32 g_knockedTurnCurve[4] = { -1.0f, 0.00400000019f, 0.0f, 0.0f };
f32 g_rollHeadingStartSpeed[2] = { 150.0f, -0.75f };
// read as a scalar (SetPlayerState), so a word, and the word after it
s32 g_freezeShockedAnimation = 0;
s32 D_002639BC = 0;
f32 g_targetArcEndOffset[4] = { 0.0f, 0.0f, 75.0f, 0.0f };
f32 g_hookArcEndOffset[4] = { 0.0f, 0.0f, -225.0f, 0.0f };
f32 g_targetVectorArcBackOffset[2] = { -75.0f, 0.0f };
f32 g_targetArcDurations[10] = { 0.699999988f, 0.800000012f, 0.899999976f, 1.0f, 1.20000005f, 1.39999998f, 1.60000002f, 1.79999995f, 2.0f, 0.0f };
f32 g_hitRingOffsets[32] = { 40.0f, 0.0f, 0.0f, 0.0f, 28.2999992f, 28.2999992f, 0.0f, 0.0f, 0.0f, 40.0f, 0.0f, 0.0f, -28.2999992f, 28.2999992f, 0.0f, 0.0f, -40.0f, 0.0f, 0.0f, 0.0f, -28.2999992f, -28.2999992f, 0.0f, 0.0f, 0.0f, -40.0f, 0.0f, 0.0f, 28.2999992f, -28.2999992f, 0.0f, 0.0f };
f32 g_searchBoxMargin[4] = { 200.0f, 200.0f, 200.0f, 0.0f };
f32 g_landingCrowdCostCurve[4] = { 400.0f, -1.0f, 0.0f, 0.0f };
f32 g_landingCrowdCostRange[4] = { 0.0f, 1000.0f, 0.0f, 0.0f };

// The player's init method (class 0x07), run when the object is created, after the turning
// collider's set-up: no state, cane mode, sub-state or jump kind yet (-1), the five phase-sound
// tables copied in, the bounds radius (15), the gravity (0, 0, -1750), the ledge hand offset, the
// trail on, both fade scales at 1 and the stun never set.
void InitPlayer(Player* self)
{
    InitTurningCollider(self);
    self->state = -1;
    self->caneMode = PLAYER_CANE_MODE_NONE;
    self->subState = PLAYER_SUBSTATE_NONE;
    self->jumpKind = -1;
    self->phaseSoundStates[0] = *(Vec4U*)g_phaseSoundInitial0;
    self->phaseSoundStates[1] = *(Vec4U*)g_phaseSoundInitial1;
    self->phaseSoundStates[2] = *(Vec4U*)g_phaseSoundInitial2;
    self->phaseSoundStates[3] = *(Vec4U*)g_phaseSoundInitial3;
    self->phaseSoundStates[4] = *(Vec4U*)g_phaseSoundInitial4;
    self->boundsRadius = 15.0f;
    Vu0::Q(self->gravity) = Vu0::FromFloats(0.0f, 0.0f, -1750.0f);
    self->flags = (self->flags & ~(3ULL << 40)) | (1ULL << 40);
    self->ledgeHandOffset = *(Vec4*)g_ledgeHandOffsetInitial;
    self->trailEnabled = 1;
    self->padSelectMode = -1;
    self->innerFadeScale = 1.0f;
    self->outerFadeScale = 1.0f;
    self->stunTime = -3.4028235e+38f; // -FLT_MAX: long before any clock time
    self->pulseFadeDuration = 2.0f;
}

// The player's load method (class 0x07), run as the level file is read: the collider's load,
// then the links to Sly's animations and parts resolved, his member group built, no press of
// Cross or Square yet (-1), and this object made the current player (g_player).
void LoadPlayer(Player* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, sizeof(g_playerCharacterLinks) / sizeof(g_playerCharacterLinks[0]), g_playerCharacterLinks);
    FindOrBuildMemberGroup((void**)self->pad2428, self);
    self->jumpPressTime = -1.0f;
    self->squarePressTime = -1.0f;
    g_player = self;
}

// Marks a collider, if there is one, as an attack volume.
static inline void MarkAttackVolume(Collider* volume)
{
    if (volume != 0) {
        volume->colliderFlags |= COLLIDER_FLAG_ATTACK_VOLUME;
    }
}

// The player's start method (class 0x07), run once every object of the level is loaded: builds
// the animation blends (six-, eight- and three-entry), the pose sources and matrix attachments on
// its rig object and parts, the cane trail and the attack blends, the on/off record and the table
// objects, then enters the standing state, sets the camera height (75 below the position), the
// gravity scale and mass, and marks its five attack volumes.
void StartPlayer(Player* self)
{
    StartTurningCollider(self);
    ResolveObjectLinks(self, sizeof(g_playerObjectLinks) / sizeof(g_playerObjectLinks[0]), g_playerObjectLinks);
    // The locomotion blends: run, sneak, barrel, link and rail.
    CreateSixEntryBlend(self, self->sixWayItems, &self->sixWayBlend);
    CreatePlayerTwoEntryBlend(self);
    CreateEightEntryBlend(self, self->sneakSlots, &self->sneakBlend);
    CreateEightEntryBlend(self, self->sneakReversedSlots, &self->sneakReversedBlend);
    CreateSixEntryBlend(self, self->barrelItems, &self->barrelBlend);
    CreateThreeEntryBlend(self, (ThreeBlendRecord*)&self->linkTowardWeight, &self->linkBlend);
    CreateSixEntryBlend(self, self->railItems, &self->railBlend);
    self->data.pickupReachObject = self;
    self->data.keyAnimation = self->subStateAnims[28];
    // Pose sources and matrix attachments on the rig, arms and feet.
    ChildSumPoseSource* sumSource = (ChildSumPoseSource*)CreatePoseSource(self->world, self->rigObject, (const AttachmentMethods*)g_childSumPoseSourceMethods);
    sumSource->positionMode = 9;
    sumSource->rotationMode = 9;
    sumSource->key = 3;
    sumSource->f1C = 2;
    InsertAttachment(self->rigObject, sumSource);
    self->rigSumPoseSource = sumSource;
    AddMatrixAttachment(self->rigObject, 5, (Attachment**)&self->rigAttachment);
    AddMatrixAttachment((PlacedObject*)self->armPartA, 5, (Attachment**)&self->armAttachmentA);
    AddMatrixAttachment((PlacedObject*)self->armPartB, 5, (Attachment**)&self->armAttachmentB);
    AddMatrixAttachment((PlacedObject*)self->linkPartA, 7, (Attachment**)&self->footPartA);
    AddMatrixAttachment((PlacedObject*)self->linkPartB, 7, (Attachment**)&self->footPartB);
    self->rigPoseSource = CreatePoseSource(self->world, self->rigObject, (const AttachmentMethods*)g_snapshotPoseSourceMethods);
    ((OwnerSnapshotAttachment*)self->rigPoseSource)->key = 1;
    InsertAttachment(self->rigObject, (Attachment*)self->rigPoseSource);
    // The cane's swoosh trail, its edge pushed out past the tip by the bounds radius.
    self->trail.target = self->cane;
    self->trail.batchMode = FindAnimRecord(0x15A);
    self->trail.edgeAlphaScale = 0.5f;
    self->trail.speedAlphaCurve = *(Vec4*)g_caneTrailSpeedAlphaCurve;
    self->trail.ageAlphaCurve = *(Vec4*)g_caneTrailAgeAlphaCurve;
    self->trail.edgeCount = 2;
    TransformPointBetweenFrames(0, (PlacedObject*)self->cane, &((PlacedObject*)self->caneTip)->worldPos, &self->trail.edgeOffsets[0]);
    f32 len = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->trail.edgeOffsets[0])));
    Vu0::Q(self->trail.edgeOffsets[0]) = Vu0::MulX(Vu0::Q(self->trail.edgeOffsets[0]), Vu0::Scalar((len + self->boundsRadius) / len));
    BuildCombinedBlendAnimation(self, 12, 2, self->attackBlendA, 0, 0, 0, (RuntimeAnimation**)&self->attackAnimA);
    BuildCombinedBlendAnimation(self, 12, 2, self->attackBlendB, 0, 0, 0, (RuntimeAnimation**)&self->attackAnimB);
    BuildCombinedBlendAnimation(self, 12, 2, self->attackBlendAStanding, 0, 0, 0, (RuntimeAnimation**)&self->attackAnimAStanding);
    BuildCombinedBlendAnimation(self, 12, 2, self->attackBlendBStanding, 0, 0, 0, (RuntimeAnimation**)&self->attackAnimBStanding);
    BaseObject* texture = (BaseObject*)self->textureObject;
    if (texture != 0) {
        texture->desc->addToParent(texture);
        BuildTexturePackets((TextureRenderObject*)(self->textureObject), self->rangeRecord);
    }
    // The on/off record, the table objects, and the first state.
    self->ownOnOffObject = (OnOffObject*)CreateTypedRecord(0x63, self->world, 0, 0x316, -1);
    ResetPlayerOnOffObject(self);
    CreateEightEntryBlend(self, self->eightWaySlots, &self->eightWayBlend);
    ResolvePlayerTableObjects(self);
    self->desc03()->copyMeshesInFrame(self, self->stateNodes[PLAYER_STATE_STAND], 1);
    SetPlayerState(self, PLAYER_STATE_STAND, PLAYER_SUBSTATE_NONE);
    self->cameraHeight = self->worldPos.z - 75.0f;
    SetTurningColliderGravityScale(self, g_playerGravityScale);
    SetColliderMass(self, g_playerMass);
    // Mark the attack volumes (cane, dive, jump attack, dive collection, electric roll); the
    // electric roll's also gets a link record, flagged 8 and following nothing.
    MarkAttackVolume(self->attackVolumes[ATTACK_VOLUME_CANE]);
    MarkAttackVolume(self->attackVolumes[ATTACK_VOLUME_DIVE]);
    MarkAttackVolume(self->attackVolumes[ATTACK_VOLUME_JUMP_ATTACK]);
    MarkAttackVolume(self->attackVolumes[ATTACK_VOLUME_DIVE_COLLECTION]);
    Collider* volume = self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL];
    if (volume != 0) {
        volume->colliderFlags |= COLLIDER_FLAG_ATTACK_VOLUME;
        if (self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL]->linkRecord == 0) {
            self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL]->linkRecord = (LinkRecord*)AllocateZeroedFrontMemory(sizeof(LinkRecord));
        }
        self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL]->linkRecord->flags |= 8;
        self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL]->linkRecord->followed = 0;
    }
    // No ledge-hang animation node of its own: hang with the air state's.
    if (self->stateNodes[PLAYER_STATE_LEDGE_HANG] == 0) {
        self->stateNodes[PLAYER_STATE_LEDGE_HANG] = self->stateNodes[PLAYER_STATE_AIR];
    }
    // Snapshot pose sources on Sly, his arm and the cane; the path-lean blend; the tail chain.
    self->selfPoseSource = CreatePoseSource(self->world, self, (const AttachmentMethods*)g_snapshotPoseSourceMethods);
    InsertAttachment(self, (Attachment*)self->selfPoseSource);
    self->snapshotPoseFirst = (Attachment*)CreatePoseSource(self->world, (PlacedObject*)self->armPartB, (const AttachmentMethods*)g_snapshotPoseSourceMethods);
    self->snapshotPoseFirst->key = 5;
    InsertAttachment((PlacedObject*)self->armPartB, self->snapshotPoseFirst);
    self->snapshotPoseSecond = (Attachment*)CreatePoseSource(self->world, (PlacedObject*)(self->cane), (const AttachmentMethods*)g_snapshotPoseSourceMethods);
    self->snapshotPoseSecond->key = 5;
    InsertAttachment((PlacedObject*)(self->cane), self->snapshotPoseSecond);
    self->flags &= ~(u64)0x0C000000;
    self->flags &= ~(u64)0x30000000;
    BuildCombinedBlendAnimation(self, 12, 3, (u8*)&self->pathLeanRight, 0, 0, 0, (RuntimeAnimation**)&self->pathLeanBlend);
    self->pathLeanCentre = 1.0f;
    if (self->pathLeanBlend != 0) {
        SetBlendItemWeights((RuntimeAnimation*)(self->pathLeanBlend), 12, 3, (u8*)&self->pathLeanRight);
    }
    ChainLink* tail = self->tailChain;
    if (tail != 0) {
        tail->iterations = 2;
    }
}

// x + t (y + t z) of a curve's three coefficients.
static inline f32 EvalCurve3(const f32* coeffs, f32 t) { return coeffs[0] + t * (coeffs[1] + t * coeffs[2]); }

// a blended toward b by t.
static inline f32 BlendRamp(f32 t, f32 a, f32 b)
{
    return (1.0f - t) * a + t * b;
}

// m turned so that its z axis lies along to: the angle between them, the axis in axis, the
// turn about it in turn, and m's rows each rotated by the turn into out (the rows kept in
// vector locals and a matrix local, MulRotationRowsIndexed's form with each row stored by
// Vu0::Set). m's rows are read through one pointer to them, a variable of the inline set
// before the first call: an inline's own pointer variable has no pointer flag, so its rows 1
// and 2 have no alias base and wait for the stores of the row before, as retail's do; a pointer
// of the caller, or the address of m written at each read, is flagged (or folds into the
// object's offset) and its loads move to the top (docs/TOOLCHAIN.md, "A rotation product's
// rows read after the stores"). Q's reference return would leave an address pseudo for each
// row local that GCSE reuses for a later local at the same frame offset (a saved register).
static inline f32 TiltRotation(Mat3* out, Mat3* turn, const Mat3& m, const Vec4& to, Vec4* axis)
{
    const u128* mRows = (const u128*)&m;
    f32 angle = ComputeAngleBetweenVectors((Vec4*)((const Vec4*)&mRows[2]), (Vec4*)&to, axis);
    BuildAxisAngleMatrix((const Vec4*)axis, angle, (Mat3*)turn);
    const u128* turnRows = (const u128*)turn;
    u128 a0 = turnRows[0];
    u128 a1 = turnRows[1];
    u128 a2 = turnRows[2];
    Vec4 row0;
    Vec4 row1;
    Vec4 row2;
    Mat3 rotated;
    Vu0::Set(row0, Vu0::RotateRows(a0, a1, a2, mRows[0]));
    rotated.r[0] = row0;
    Vu0::Set(row1, Vu0::RotateRows(a0, a1, a2, mRows[1]));
    rotated.r[1] = row1;
    u128 lastRow = Vu0::RotateRows(a0, a1, a2, mRows[2]);
    Vu0::Set(rotated.r[2], lastRow);
    Vu0::Set(row2, lastRow);
    *out = rotated;
    return angle;
}

// Keeps Sly upright and turned to his heading, each physics step of most states (StepPlayer):
// the steering ramp (blended by ground speed and scaled by stick lean when running, the slow
// ramp otherwise), the tilt off the heading matrix's up axis and the heading about it, the two
// speeds ApproachValueClampingVelocity gives for them, the torque that reaches them in one step,
// and the forces that keep the pivot still under the spin. The two speeds are scalars whose
// addresses are passed, so they live in the frame's last slots (put there after every local); an
// array of two would be a local below the product's locals.
void ApplyPlayerDefaultSteering(Player* self)
{
    Vec4 tiltAxis;
    Vec4 headingAxis;
    Vec4 along;
    Vec4 rest;
    Vec4 spin;
    Vec4 torque;
    Mat3 turn;
    Mat3 rot;
    RampProfile ramp;
    f32 tiltSpeed;
    f32 headingSpeed;

    // Running: blend the slow and fast steering ramps by ground speed, scaled by stick lean.
    if (self->state == PLAYER_STATE_RUN) {
        f32 groundSpeed = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(self->velocity), Vu0::Q(self->velocity))));
        f32 blend = g_unitRange.Limit(EvalCurve3(g_steeringBlendBySpeedCurve, groundSpeed));
        ramp.maxSpeed = BlendRamp(blend, g_steeringRampProfileSlow.maxSpeed, g_steeringRampProfileFast.maxSpeed);
        ramp.endSpeed = BlendRamp(blend, g_steeringRampProfileSlow.endSpeed, g_steeringRampProfileFast.endSpeed);
        ramp.rampTime = BlendRamp(blend, g_steeringRampProfileSlow.rampTime, g_steeringRampProfileFast.rampTime);
        ramp.maxAccel = BlendRamp(blend, g_steeringRampProfileSlow.maxAccel, g_steeringRampProfileFast.maxAccel);
        f32 lean = self->stickLevel;
        blend = g_unitRange.Limit(EvalCurve3(g_steeringBlendByLeanCurve, lean));
        ramp.maxSpeed *= blend;
        ramp.endSpeed *= blend;
    } else {
        ramp = g_steeringRampProfileSlow;
    }
    // Angles to the goal: the tilt off upright and the heading about the goal's up axis.
    Mat3* goal = &self->headingMatrix;
    f32 tilt = TiltRotation(&rot, &turn, self->rot, goal->r[2], &tiltAxis);
    f32 heading = ComputeAngleBetweenVectors(&rot.r[0], &goal->r[0], &headingAxis);
    u128 up = Vu0::Q(goal->r[2]);
    if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(headingAxis), up)) < 0.0f) {
        heading = -heading;
    }
    Vu0::Q(headingAxis) = up;
    // The spin that reaches both in a step, applied as a torque.
    f32 tiltRate = SplitVectorAlongAxis(&self->angularVelocity, &tiltAxis, &along, &rest);
    f32 headingRate = Vu0::ToFloat(Vu0::Dot(Vu0::Q(rest), Vu0::Q(headingAxis)));
    ApproachValueClampingVelocity(0.0f, tiltRate, tilt, g_gameClock.dt, &g_playerTiltRampProfile, &tiltSpeed);
    ApproachValueClampingVelocity(0.0f, headingRate, heading, g_gameClock.dt, &ramp, &headingSpeed);
    f32 dt = g_gameClock.dt;
    Vu0::Q(spin) = Vu0::MulXSum(Vu0::Q(tiltAxis), Vu0::ScalarAt(tiltSpeed), Vu0::Q(headingAxis), Vu0::ScalarAt(headingSpeed));
    Vu0::Q(torque) = Vu0::MulXSum(Vu0::Q(spin), Vu0::Scalar(1.0f / dt), Vu0::Q(self->angularVelocity), Vu0::Scalar(-1.0f / dt));
    AddColliderTorque(self, &torque);
    // Keep the pivot (the ground contact, or the probe vertex) still under the spin.
    {
        Vec4* pivot;
        if (self->groundContact != 0) {
            pivot = &self->groundContactPoint;
        } else {
            pivot = (Vec4*)self->probeVertex;
        }
        Vec4 arm;
        Vec4 force;
        Vec4 armVelocity;
        Vu0::Q(arm) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(*pivot));
        Vu0::Q(force) = Vu0::Cross(Vu0::Q(self->angularAcceleration), Vu0::Q(arm));
        AddColliderForce(self, &force);
        Vu0::Q(armVelocity) = Vu0::Cross(Vu0::Q(self->angularVelocity), Vu0::Q(arm));
        Vu0::Q(force) = Vu0::Cross(Vu0::Q(self->angularVelocity), Vu0::Q(armVelocity));
        AddColliderForce(self, &force);
    }
}

// Stores value as the direction at dir and steers the player toward the offset along it. Both
// addresses are the inline's parameters, so each call forms its frame address again where
// retail does (addiu in each call's delay slot); written at the call sites, CSE keeps the one
// address in a saved register (docs/TOOLCHAIN.md, "A frame address passed by an inline call
// is not GCSE's").
static inline void SteerAlongDirection(Player* self, Vec4* aim, Vec4* dir, s128 value, f32 limit)
{
    StoreQuadword((u128*)dir, value);
    SteerColliderTowardRotation(self, 0, 0, aim, (f32*)dir, limit);
}

// The player's step method (class 0x07), each physics step: steps the collider, then steers by
// state: in the air, on a hook, on a path, hurt and on a target each have their own step; a
// roll turns or spins by its sub-state; the key scene floats Sly in place after its first quarter
// second; a script steers him itself; every other state keeps him upright and on his heading
// (ApplyPlayerDefaultSteering).
void StepPlayer(Player* self, f32 dt)
{
    Mat3 frame;
    s128 level;
    s128 levelWord;
    s128 gain;
    StepCollider(self, dt);
    switch (self->state) {
    case PLAYER_STATE_AIR:
        StepPlayerInAir(self);
        break;
    case PLAYER_STATE_SWING:
        TurnPlayerTowardLinkedObject(self);
        break;
    case PLAYER_STATE_CLIMB:
        StepPlayerOnPath(self);
        break;
    case PLAYER_STATE_HURT:
        StepPlayerHurt(self);
        break;
    case PLAYER_STATE_CONTEXT:
        StepPlayerAlongTarget(self);
        break;
    case PLAYER_STATE_ROLL:
        switch (self->subState) {
        case PLAYER_SUBSTATE_ROLL_END:
            // Ending a roll: turn back upright to the heading.
            BuildAxisAngleMatrix((const Vec4*)&g_unitZVector, self->heading, (Mat3*)&frame);
            TurnColliderTowardRotation(self, g_gameClock.dt, &frame, g_turnTowardRotationRates);
            break;
        case PLAYER_SUBSTATE_ROLL_AIRBORNE:
        case PLAYER_SUBSTATE_ROLL: {
            // Rolling: spin about the axis across the heading (a quarter turn from it) at the
            // rate that rolls the ball at the speed the stick asks for.
            ComputePolarOffset((Vec3*)&frame.r[0], self->heading + 1.5707964f, self->stickLevel * g_rollSpeed / self->sphereRadius, 0.0f);
            u8* gainTable = (u8*)g_rollSpinGain;
            StoreFloatAsQuadword((u128*)&levelWord, self->stickLevel);
            level = levelWord;
            CopyQuadword((u128*)&gain, gainTable);
            s128 scaledGain = ScaleQuadword(level, gain);
            SteerAlongDirection(self, &frame.r[0], &frame.r[1], scaledGain, dt);
            break;
        }
        }
        break;
    case PLAYER_STATE_KEY_SCENE:
        // After a quarter second, float in place against gravity facing the heading.
        if (g_gameClock.time - self->stateStartTime > 0.25f) {
            Vu0::Q(frame.r[1]) = Vu0::FromFloat(-1.0f);
            Vu0::Q(frame.r[0]) = Vu0::MulX(Vu0::Q(self->gravity), Vu0::Q(frame.r[1]));
            AddColliderForce(self, &frame.r[0]);
            SteerColliderTowardPosition(self, 0, 0, (Vec4*)&g_zeroVector, g_keySceneStopGain, dt);
            TurnColliderTowardRotation(self, g_gameClock.dt, &self->headingMatrix, &self->turnGain);
        } else {
            ApplyPlayerDefaultSteering(self);
        }
        break;
    default:
        ApplyPlayerDefaultSteering(self);
        break;
    case PLAYER_STATE_SCRIPTED:
        break;
    }
}

// The player's contact-rates method (class 0x07): the friction and bounce of a contact by state:
// a roll slides with its own rates, a path none; a contact Sly can stand on (virtual method 90)
// has the standing friction and no bounce, except on a rail that slides; hurt, he has the hurt
// friction, with a bounce unless sinking. The friction is divided by the gravity scale at the end.
// Written with gotos: retail shares one block that zeroes both rates and one tail that stores the
// two rates of a roll or a hurt toss; structured branches give each case its own copy.
void ComputePlayerSlideRates(Player* self, BodyContact* out, s32 end)
{
    f32 friction;
    f32 bounce;
    if (self->state == PLAYER_STATE_ROLL) {
        friction = g_slideRateFirst;
        bounce = g_slideRateSecond;
    } else if (self->state == PLAYER_STATE_CLIMB) {
        goto zero_both;
    } else if (((s32 (*)(Player*, BodyContact*, s32))self->desc06()->isGroundContact)(self, out, end) != 0) {
        // On ground, but a sliding rail keeps no friction.
        if (self->state == PLAYER_STATE_CONTEXT && self->contextMode == PLAYER_CONTEXT_MODE_RAIL && self->targetTrack->slides != 0) {
            goto zero_both;
        }
        friction = g_standContactFriction;
        out->bounce = 0.0f;
        out->friction = friction;
        goto divide;
    } else {
        if (self->state != PLAYER_STATE_HURT) {
            goto zero_both;
        }
        s32 subState = self->subState;
        if (subState == PLAYER_SUBSTATE_SINK_SURVIVE || subState == PLAYER_SUBSTATE_DEATH_SINK) {
            friction = g_hurtContactFriction;
            out->bounce = 0.0f;
            out->friction = friction;
            goto divide;
        }
        friction = g_hurtContactFriction;
        bounce = g_hurtContactBounce;
    }
    out->friction = friction;
    out->bounce = bounce;
    goto divide;
zero_both:
    out->friction = 0.0f;
    out->bounce = 0.0f;
divide:
    out->friction = out->friction / self->gravityScale;
}

// The player's contact-limit method (class 0x07). Hurt, with flag 0x10, the limit drops to at
// most a share of Sly's weight (mass times gravity): per step's time with flag 1, a fixed share
// without; in every other state the collider's clamp applies.
void ClampPlayerContactLimit(Player* self, s32 flags, ContactLimit* out)
{
    if (self->state == PLAYER_STATE_HURT) {
        if (flags & 0x10) {
            f32 limit;
            if (flags & 1) {
                limit = -self->mass * self->gravity.z * g_gameClock.dt * g_hurtContactLimitRate;
            } else {
                limit = -self->mass * self->gravity.z * g_hurtContactLimitScale[0];
            }
            if (limit < out->limit) {
                out->limit = limit;
            }
        }
    } else {
        ClampColliderContactLimit(self, flags, out);
    }
}

// Carries out the changes queued for the player since the last step (pendingFlags), in order:
// the jump kind, the state and sub-state, the cane mode, then the callback.
void ApplyPendingPlayerStateRequest(Player* self)
{
    s32 flags = self->pendingFlags;
    if (flags == 0) {
        return;
    }
    if (flags & PLAYER_PENDING_JUMP_KIND) {
        self->pendingFlags = flags & ~PLAYER_PENDING_JUMP_KIND;
        self->jumpKind = self->pendingJumpKind;
    }
    if (self->pendingFlags & PLAYER_PENDING_STATE) {
        SetPlayerState(self, self->pendingState, self->pendingSubState);
    }
    if (self->pendingFlags & PLAYER_PENDING_CANE_MODE) {
        SetPlayerCaneMode(self, self->pendingCaneMode);
    }
    if (self->pendingFlags & PLAYER_PENDING_CALLBACK) {
        RunPlayerCallback(self);
    }
}

// The player's contact-release method (class 0x07), each step before contacts are found again:
// frees the chain of pooled contacts, then pins Sly back to what holds him: the path when
// climbing, the target in a context move, and, hanging from a ledge, a contact with the ledge at
// the hang point (the ledge point plus the slack, less the hand offset turned to face the ledge).
void ReleasePlayerContacts(Player* self)
{
    FreePooledContactChain((World*)self->world, self->extraContacts);
    self->extraContacts = 0;
    switch (self->state) {
    case PLAYER_STATE_CLIMB:
        PinPlayerToPath(self);
        break;
    case PLAYER_STATE_CONTEXT:
        PinPlayerToTarget(self);
        break;
    case PLAYER_STATE_LEDGE_HANG: {
        Vec4 pos;
        Mat3 frame;
        Vec4 minusOne;
        TransformPointBetweenFrames((PlacedObject*)self->ledgeCollider, 0, (Vec4*)self->ledgeLocalPoint, &pos);
        Vu0::Q(minusOne) = Vu0::FromFloat(-1.0f);
        Vu0::Q(frame.r[0]) = Vu0::MulX(Vu0::Q(self->ledgeOffset), Vu0::Q(minusOne));
        Vu0::Q(pos) = Vu0::Add(Vu0::Q(pos), Vu0::Q(self->ledgeSlack));
        BuildPerpendicularPair(&frame.r[0], &frame.r[1], &g_unitZVector, &g_unitZVector);
        Vu0::Q(pos) = Vu0::Sub(Vu0::Q(pos), Vu0::Rotate(frame, Vu0::Q(self->ledgeHandOffset)));
        AddPlayerObjectContacts(self, 7, (BaseObject*)self->ledgeCollider, &pos, 0, &self->worldPos);
        break;
    }
    }
}

// The player's ground-contact test (class 0x07, virtual method 90). Rolling, a contact is ground
// when its normal, signed by the side (g_contactSideSigns), points up at least 0.7 and its kind is
// 4 to 6 on side 0; in every other state the turning collider's test decides.
s32 IsPlayerGroundContact(Player* self, BodyContact* contact, s32 side)
{
    if (self->state != PLAYER_STATE_ROLL) {
        return IsTurningColliderGroundContact(self, contact, side);
    }
    f32 sideSign = g_contactSideSigns[side];
    if (contact->normal.z * sideSign < 0.7f) {
        return 0;
    }
    s32 kind = contact->kind;
    if (kind < 7) {
        if (kind >= 4) {
            return side == 0;
        }
    }
    return 0;
}

// The player's contact resolution for one end of a contact (class 0x07). Hurt, the contact of
// the lowest vertex (kind 1, side 0) gains the part of the heading velocity along the surface.
// In every other state but the roll, a ground contact goes through the turning collider's
// resolution, and a contact on Sly himself loses the velocity of his spin at the point.
void ResolvePlayerContact(Player* self, BodyContact* contact, s32 side)
{
    ContactEnd* end = &contact->end[side];
    if (self->state == PLAYER_STATE_HURT) {
        if (contact->kind == 1 && side == 0 && (Vec4*)contact->featureEnd0 == self->lowestVertex) {
            Vec4 tangential;
            u128 heading = Vu0::Rotate(self->headingMatrix, Vu0::Q(self->headingVelocity));
            Vu0::Q(tangential) = Vu0::Sub(heading, Vu0::MulX(Vu0::Q(contact->normal), Vu0::Dot(heading, Vu0::Q(contact->normal))));
            Vu0::Q(contact->end[0].velocity) = Vu0::Add(Vu0::Q(contact->end[0].velocity), Vu0::Q(tangential));
        }
    } else if (self->state != PLAYER_STATE_ROLL) {
        if (((s32 (*)(Player*, BodyContact*, s32))self->desc06()->isGroundContact)(self, contact, side)) {
            ResolveTurningColliderGroundContact(self, contact, side);
        } else if (end->part == (Collider*)self) {
            Vu0::Q(end->velocity) = Vu0::Sub(Vu0::Q(end->velocity), Vu0::Cross(Vu0::Q(self->angularVelocity), Vu0::Sub(Vu0::Q(end->point), Vu0::Q(self->worldPos))));
        }
    }
}

// The smaller of two counts.
static inline s32 MinOfCounts(s32 a, s32 b)
{
    return a < b ? a : b;
}

// The player's notification handler (class 0x07), after the switched collider's: a finished
// clip queues the state or cane mode that follows it, a looped one resets the eight-way blend's
// half, a clip's markers set the spin rate, the focus hold, root motion, the key scene's effects
// and flags, entering or leaving a collider sets or clears the containing collider, and the
// object Sly holds going away drops him.
void HandlePlayerNotification(Player* self, s32 kind, PlayerNotification* msg)
{
    HandleSwitchedColliderNotification(self, kind, msg);
    switch (kind) {
    // An animation player ended: queue the state that follows the finished clip.
    case PLAYER_NOTIFY_ANIM_ENDED:
        if ((void*)msg == self->caneAnimPlayer) {
            self->pendingFlags |= PLAYER_PENDING_CANE_MODE;
            if (self->caneMode == PLAYER_CANE_MODE_CLIMB_GRAB) {
                self->pendingCaneMode = PLAYER_CANE_MODE_CLIMB;
            } else {
                self->pendingCaneMode = PLAYER_CANE_MODE_NONE;
            }
        } else if ((void*)msg == self->stateAnimPlayer) {
            switch (self->state) {
            case PLAYER_STATE_CLIMB:
                if (self->subState == PLAYER_SUBSTATE_CLIMB_TURN || self->subState == PLAYER_SUBSTATE_CLIMB_GRAB) {
                    self->pendingState = PLAYER_STATE_CLIMB;
                    self->pendingSubState = PLAYER_SUBSTATE_CLIMB_IDLE;
                    self->pendingFlags |= PLAYER_PENDING_STATE;
                }
                break;
            case PLAYER_STATE_AIR:
                if (self->subState != PLAYER_SUBSTATE_JUMP_ATTACK) {
                    if (self->subState != PLAYER_SUBSTATE_DIVE_COLLECTION) {
                        break;
                    }
                }
                self->pendingState = PLAYER_STATE_AIR;
                self->pendingSubState = PLAYER_SUBSTATE_FALL;
                self->pendingFlags |= PLAYER_PENDING_STATE;
                break;
            case PLAYER_STATE_BINOCUCOM:
                if (self->subState == PLAYER_SUBSTATE_BINOCUCOM_RAISE) {
                    self->pendingState = PLAYER_STATE_BINOCUCOM;
                    self->pendingSubState = PLAYER_SUBSTATE_BINOCUCOM_LOOK;
                    self->pendingFlags |= PLAYER_PENDING_STATE;
                    break;
                }
                if (self->subState != PLAYER_SUBSTATE_BINOCUCOM_LOWER) {
                    break;
                }
            case PLAYER_STATE_KEY_SCENE:
            case PLAYER_STATE_DIVE:
            case PLAYER_STATE_DECOY:
            case PLAYER_STATE_STUN:
            case PLAYER_STATE_MINE:
                self->pendingSubState = PLAYER_SUBSTATE_NONE;
                self->pendingState = PLAYER_STATE_STAND;
                self->pendingFlags |= PLAYER_PENDING_STATE;
                break;
            case PLAYER_STATE_HURT:
                self->pendingFlags |= PLAYER_PENDING_CALLBACK;
                break;
            }
        }
        break;
    // Kind 7 from the state clip [inference: it looped]: the eight-way blend picks its half again.
    case PLAYER_NOTIFY_ANIM_LOOPED:
        if ((void*)msg == self->stateAnimPlayer) {
            switch (self->state) {
            case PLAYER_STATE_WALK_EIGHT_WAY:
            case PLAYER_STATE_CONTEXT:
                self->eightWayHalf = -1;
                break;
            }
        }
        break;
    // An animation marker of one of Sly's clips.
    case PLAYER_NOTIFY_ANIM_MARKER: {
        PlayerNoticePlayer* animPlayer = (PlayerNoticePlayer*)msg->source;
        if (animPlayer != (void*)self->stateAnimPlayer && animPlayer != (void*)self->caneAnimPlayer) {
            void* walker = self->stateWalker;
            if (walker == 0 || animPlayer != (void*)((StateWalker*)walker)->player) {
                break;
            }
        }
        switch (msg->code) {
        // Root motion: set the velocity from the clip's moved track.
        case PLAYER_MARKER_ROOT_MOTION: {
            Vec4 velocity;
            AnimationTrack* track = animPlayer->anim->movedTrack;
            if (track == 0) {
                break;
            }
            PositionCurve* curve = track->pos;
            curve->vt->eval(curve, self, animPlayer->time, animPlayer->speed, 0, 0, &velocity);
            Vu0::Q(velocity) = Vu0::Rotate(self->headingMatrix, Vu0::Q(velocity));
            self->desc02()->setVelocity(self, &velocity);
            if (animPlayer == (void*)self->stateAnimPlayer) {
                Vec4 negOneVec;
                u128 negOne = Vu0::FromFloat(-1.0f);
                Vu0::Q(self->headingVelocity) = Vu0::MulX(Vu0::Q(velocity), negOne);
                Vu0::Q(negOneVec) = negOne;
            }
            break;
        }
        case PLAYER_MARKER_SPIN_START:
            if (self->subState == PLAYER_SUBSTATE_DIVE_COLLECTION) {
                self->spinTargetRate = (f32)g_spinTargetRateSubState8;
            } else {
                self->spinTargetRate = (f32)g_spinTargetRateDefault;
            }
            break;
        case PLAYER_MARKER_SPIN_STOP:
            self->spinTargetRate = 0;
            break;
        case PLAYER_MARKER_HOLD_FOCUS:
            self->holdFocus = 1;
            break;
        case PLAYER_MARKER_RELEASE_FOCUS:
            Vu0::Q(self->poseOffset) = Vu0::Sub(Vu0::Q(self->focusPoint), Vu0::Q(self->pos));
            self->holdFocus = 0;
            self->poseOffset.z = 0.0f;
            break;
        // Key scene: send an effect (0x1A) from Sly to each key collected so far.
        case PLAYER_MARKER_KEYS_FLY_OUT: {
            f32 timeLeft = GetAnimationMarkerTime(((PlayerNoticePlayer*)self->stateAnimPlayer)->anim, PLAYER_MARKER_KEYS_OPEN) - msg->time;
            self->data.effectCount = 0;
            s32 most = g_currentEpisode->keysFound;
            s32 count = ((WalkerHost*)self->walkerHost)->count;
            s32 keyCount = MinOfCounts(count, most);
            for (s32 i = 0; i < keyCount; i++) {
                WalkerHost* host = ((WalkerHost*)self->walkerHost)->list[i];
                Effect* keyEffect = CreateEffect(KEY_EFFECT_KIND, 0);
                self->data.effects[self->data.effectCount++] = keyEffect;
                if (keyEffect != 0) {
                    f32 nearest = KEY_EFFECT_MIN_DISTANCE;
                    keyEffect->vt->init(keyEffect, (u8*)&self->data.trailSources[0]->worldPos, g_keyEffectScale, 0);
                    AddEffectListener(keyEffect, self);
                    PlacedObject* key = (PlacedObject*)host->keyTarget;
                    f32 distance = Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vu0::Q(key->worldPos), Vu0::Q(self->data.trailSources[0]->worldPos))));
                    keyEffect->object = key;
                    distance = nearest >? distance;
                    keyEffect->life = timeLeft <? (distance * (1.0f / KEY_EFFECT_OUT_SPEED));
                    keyEffect->acceleration = g_currentWorld->gravity;
                    keyEffect->source = self->data.trailSources[0];
                }
            }
            break;
        }
        // Key scene: the keys open their locks (all found, or not yet), and effects fly back.
        case PLAYER_MARKER_KEYS_OPEN: {
            s32 i;
            for (i = 0; i < ((WalkerHost*)self->walkerHost)->count; i++) {
                WalkerHost* host = ((WalkerHost*)self->walkerHost)->list[i];
                s32 most = g_currentEpisode->keysFound;
                if (i < most) {
                    if (!(most < ((WalkerHost*)self->walkerHost)->count)) {
                        SetStateWalkerTarget((StateWalker*)host->walker, KEY_WALKER_OPEN_ALL);
                    } else {
                        SetStateWalkerTarget((StateWalker*)host->walker, KEY_WALKER_OPEN_SOME);
                    }
                } else {
                    SetStateWalkerTarget((StateWalker*)host->walker, KEY_WALKER_MISSING);
                }
            }
            if (!(g_currentEpisode->keysFound < ((WalkerHost*)self->walkerHost)->count)) {
                SetStateWalkerTarget((StateWalker*)(((WalkerHost*)self->walkerHost)->groupWalker), KEY_WALKER_OPEN_ALL);
                g_currentEpisode->flags |= ((WalkerHost*)self->walkerHost)->levelFlag;
            } else {
                SetStateWalkerTarget((StateWalker*)(((WalkerHost*)self->walkerHost)->groupWalker), KEY_WALKER_OPEN_SOME);
            }
            f32* marker = (f32*)FindAnimationMarkerEvent(((PlayerNoticePlayer*)self->stateAnimPlayer)->anim, PLAYER_MARKER_KEYS_RETURN_END);
            if (marker == 0) {
                break;
            }
            f32 timeLeft = marker[0] - ((PlayerNoticePlayer*)self->stateAnimPlayer)->time;
            self->data.effectCount = 0;
            s32 most = g_currentEpisode->keysFound;
            s32 count = ((WalkerHost*)self->walkerHost)->count;
            s32 keyCount = MinOfCounts(count, most);
            for (i = 0; i < keyCount; i++) {
                WalkerHost* host = ((WalkerHost*)self->walkerHost)->list[i];
                Effect* keyEffect = CreateEffect(KEY_EFFECT_KIND, 0);
                self->data.effects[self->data.effectCount++] = keyEffect;
                if (keyEffect != 0) {
                    f32 nearest = KEY_EFFECT_MIN_DISTANCE;
                    keyEffect->vt->init(keyEffect, (u8*)&((PlacedObject*)host->keyTarget)->worldPos, 1.0f / g_keyEffectScale, 0);
                    AddEffectListener(keyEffect, self);
                    f32 distance = Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vu0::Q(((PlacedObject*)host->keyTarget)->worldPos), Vu0::Q(self->data.trailSources[0]->worldPos))));
                    keyEffect->object = self->data.trailSources[0];
                    distance = nearest >? distance;
                    f32 life = timeLeft <? (distance * (1.0f / KEY_EFFECT_BACK_SPEED));
                    keyEffect->life = life;
                    keyEffect->acceleration = g_currentWorld->gravity;
                    keyEffect->source = host->keyTarget;
                    keyEffect->start = g_gameClock.time + (timeLeft - life);
                }
            }
            break;
        }
        case PLAYER_MARKER_PRESS_ARM:
            self->pressArmed = 1;
            break;
        case PLAYER_MARKER_PRESS_DISARM:
            self->pressArmed = 0;
            break;
        case PLAYER_MARKER_CALLBACK:
            self->pendingFlags |= PLAYER_PENDING_CALLBACK;
            break;
        case PLAYER_MARKER_NEXT_ATTACK:
            self->nextAttackAllowed = 1;
            break;
        }
        break;
    }
    // Entered or timeLeft a containing collider.
    case PLAYER_NOTIFY_ENTERED_COLLIDER:
        if (msg->obj == self) {
            self->containingCollider = (Collider*)msg->source;
            for (u32 slot = 0; slot < 8; slot++) {
                self->hitStamps[slot].time = 0;
            }
        }
        break;
    case PLAYER_NOTIFY_LEFT_COLLIDER:
        if (msg->obj == self && msg->source == self->containingCollider) {
            self->containingCollider = 0;
        }
        break;
    // The object Sly holds (hook, path, spire or rail) goes away: drop him.
    case PLAYER_NOTIFY_OBJECT_GONE: {
        void* held;
        // Written with gotos: retail tests the rail's track in a block of its own after the shared
        // test of the others; returns or a structured switch reorder the blocks.
        switch (self->state) {
        case PLAYER_STATE_SWING:
            held = self->boundObject;
            goto drop_if_held;
        case PLAYER_STATE_CLIMB:
            held = self->aimCurve;
            goto drop_if_held;
        case PLAYER_STATE_CONTEXT:
            if (self->contextMode == PLAYER_CONTEXT_MODE_RAIL) {
                goto drop_if_on_track;
            }
            if (self->contextMode != PLAYER_CONTEXT_MODE_SPIRE) {
                break;
            }
            held = self->targetNode;
        drop_if_held:
            if (held == (void*)msg) {
                DropPlayerFromHold(self);
            }
            break;
        drop_if_on_track:
            if (self->targetTrack == (void*)msg) {
                DropPlayerFromHold(self);
            }
            break;
        }
        break;
    }
    }
}

// Turns the player's heading toward the aim target (an object) or, failing that, the point on the
// aim curve, using the direction from the player in the x/y plane. Gives 0 when it has neither.
s32 AimPlayerAtTarget(Player* self)
{
    Vec4 pos;
    Vec4 delta;
    Vec4 curveDelta;
    f32 y;
    f32 x;
    if (self->aimTarget != 0) {
        GetObjectWorldPosition(self->aimTarget, &pos);
        Vu0::Q(delta) = Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->worldPos));
        y = delta.y;
        x = delta.x;
    } else if (self->aimCurve != 0) {
        PathCurve* curve = self->aimCurve->curve;
        if (curve->vt->sampleAtLength != 0) {
            curve->vt->sampleAtLength(curve, self->aimCurvePos, &pos, 0);
        }
        TransformPointBetweenFrames((PlacedObject*)self->aimCurve->parent, 0, &pos, &delta);
        Vu0::Q(curveDelta) = Vu0::Sub(Vu0::Q(delta), Vu0::Q(self->worldPos));
        y = curveDelta.y;
        x = curveDelta.x;
    } else {
        return 0;
    }
    self->heading = ArctangentOfRatio(y, x);
    return 1;
}

// A part of the player's model as PosePlayerTargetPart poses it: its state (0x10) and the state asked
// for (0x11), its offset and its rotation (BuildEulerRotationMatrix).
struct PosedPart { u8 pad00[0x10]; s8 state; s8 next; u8 pad12[0x20 - 0x12]; Vec4 offset; u8 pad30[0x40 - 0x30]; Mat3 rotation; };

// The smaller of two floats (min.s; through an inline function the result takes b's register).
static inline f32 MinF(f32 a, f32 b) { return a <? b; }

// value held within lo and hi.
static inline f32 ClampBetween(f32 value, f32 lo, f32 hi)
{
    if (value < lo) {
        return lo;
    }
    if (hi < value) {
        return hi;
    }
    return value;
}

// The direction of a path curve at t (its slot 2, when it has one) turned from the curve's frame
// into the world. The address of the result is the inline's argument, formed at each call.
static inline void SampleCurveDirection(PathCurve* curve, PlacedObject* frame, f32 t, Vec4* dir)
{
    if (curve->vt->sampleAtLength != 0)
        ((void (*)(PathCurve*, f32, s32, Vec4*))curve->vt->sampleAtLength)(curve, t, 0, dir);
    TransformDirectionBetweenFrames(frame, 0, dir, dir);
}

// Poses Sly's rig parts each frame (after the state update). Swinging the cane while idle on a
// rail, the rig gets one of two fixed poses. Then the motion of what Sly stands on or rides (the
// ground contact, a spire point, a rail) is turned through a pull curve into an offset of the
// hips (rigAttachment) and the two arms; sliding on a rail, the lean into the curve and its three
// blend weights are eased too.
void PosePlayerTargetPart(Player* self)
{
    // Cane attack while idle on a rail: hold the rig in the slide or the walk attack pose, the
    // walk pose tilted by the height difference of the feet.
    s32 mode;
    if (self->state == PLAYER_STATE_CONTEXT && self->contextMode == PLAYER_CONTEXT_MODE_RAIL && self->subState == PLAYER_SUBSTATE_CONTEXT_IDLE && (u32)(self->caneMode - PLAYER_CANE_MODE_ATTACK_A) < 2) {
        void* angles;
        mode = 2;
        if (self->targetTrack->slides != 0) {
            Vu0::Q(((PosedPart*)self->rigPoseSource)->offset) = Vu0::Q(*(Vec4*)g_railSlideAttackRigOffset);
            angles = g_railSlideAttackRigAngles;
        } else {
            Vec4 footDelta;
            Mat3 tilt;
            Vu0::Q(footDelta) = Vu0::Sub(Vu0::Q(((PosedPart*)self->footPartA)->offset), Vu0::Q(((PosedPart*)self->footPartB)->offset));
            f32 angle = g_railWalkAttackTiltScale * ArctangentOfRatio(footDelta.z, g_railWalkFootSpan);
            BuildAxisAngleMatrix((const Vec4*)&g_unitYVector, angle, (Mat3*)&tilt);
            Vu0::Q(((PosedPart*)self->rigPoseSource)->offset) = Vu0::Add(Vu0::Q(*(Vec4*)g_railWalkAttackRigPivot), Vu0::Rotate(tilt, Vu0::Sub(Vu0::Q(*(Vec4*)g_railWalkAttackRigOffset), Vu0::Q(*(Vec4*)g_railWalkAttackRigPivot))));
            angles = g_railWalkAttackRigAngles;
        }
        BuildEulerRotationMatrix((f32*)angles, (f32*)(&((PosedPart*)self->rigPoseSource)->rotation));
    } else {
        mode = -1;
    }
    PosedPart* part = (PosedPart*)self->rigPoseSource;
    if (part->state != mode) {
        part->next = mode;
        s32 nextState = ((PosedPart*)self->rigPoseSource)->next;
        part->state = nextState;
        ((const PlacedObjectDescriptor*)self->rigObject->desc)->chooseActiveAttachments(self->rigObject);
    }
    Vec4 turnDelta;
    Vec4 pos;
    Vec4 vel;
    Vec4 along;
    Vec4 side;
    Vec4 work;
    Vec4 push;
    // Find what Sly stands on or rides, and the point he touches it at.
    Vu0::Q(turnDelta) = Vu0::Q(g_zeroVector);
    PlacedObject* frame = 0;
    Vec4* contactPoint = 0;
    PosedPart* lead = (PosedPart*)self->rigAttachment;
    if (lead == 0 || lead->state == -1)
        return;
    switch (self->state) {
    case PLAYER_STATE_STAND:
        if (self->groundContact != 0) {
            frame = (PlacedObject*)self->groundContactPart;
            contactPoint = &self->groundContactPoint;
        }
        break;
    case PLAYER_STATE_CONTEXT:
        if (self->subState == PLAYER_SUBSTATE_CONTEXT_IDLE) {
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_SPIRE: {
                ListedPointObject* target = self->targetNode;
                frame = (PlacedObject*)target->parent;
                ConvertPositionToWorld(target, &pos);
                contactPoint = &pos;
                break;
            }
            case PLAYER_CONTEXT_MODE_RAIL: {
                Rail* target = self->targetTrack;
                PathCurve* curve = target->curve;
                frame = (PlacedObject*)target->parent;
                if (curve->vt->sampleAtTime != 0)
                    ((void (*)(PathCurve*, f32, Vec4*, Vec4*))curve->vt->sampleAtTime)(curve, self->trackPos, &pos, &vel);
                TransformPointBetweenFrames(frame, 0, &pos, &pos);
                contactPoint = &pos;
                // Sliding on a rail: the change of velocity between now and a point ahead on
                // the rail, which also leans Sly into the curve.
                if (self->targetTrack->slides != 0) {
                    Vu0::Q(vel) = Vu0::DivX(Vu0::Q(vel), Vu0::Length(Vu0::Q(vel)));
                    f32 speed = Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->velocity), Vu0::Q(vel)));
                    Vu0::Q(work) = Vu0::FromFloat(speed);
                    Vu0::Q(along) = Vu0::MulX(Vu0::Q(vel), Vu0::Q(work));
                    f32 ahead = self->trackDistance + speed * g_motionLookaheadTime;
                    f32 len = curve->vt->endLength(curve);
                    if (curve->wrap != 0) {
                        ahead = WrapModulo(ahead, len);
                    } else {
                        ahead = ClampBetween(ahead, *curve->lengths, len);
                    }
                    SampleCurveDirection(curve, frame, ahead, &vel);
                    *(u128*)&work = Vu0::FromFloat(speed);
                    Vu0::Q(side) = Vu0::MulX(Vu0::DivX(Vu0::Q(vel), Vu0::Length(Vu0::Q(vel))), *(const u128*)&work);
                    Vu0::Q(turnDelta) = Vu0::Sub(Vu0::Q(side), Vu0::Q(along));
                    if (self->pathLeanBlend != 0) {
                        u128 normal = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(vel));
                        Vu0::Q(work) = Vu0::DivX(normal, Vu0::Length(normal));
                        f32 turn = ClampBetween(SplitVectorAlongAxis(&turnDelta, &work, 0, &turnDelta) / g_followPullRange, -1.0f, 1.0f);
                        if (self->trackReversed != 0)
                            turn = -turn;
                        f32 lean = ApproachValueClampingVelocity(self->pathLean, self->pathLeanRate, turn * (2.0f - __builtin_fabsf(turn)), g_gameClock.dt, g_hookTurnRamp, &self->pathLeanRate);
                        self->pathLean = lean;
                        f32 right = lean >? 0.0f;
                        f32 left = -lean >? 0.0f;
                        self->pathLeanRight = right;
                        self->pathLeanLeft = left;
                        self->pathLeanCentre = 1.0f - right - left;
                        SetBlendItemWeights((RuntimeAnimation*)self->pathLeanBlend, 0xC, 3, &self->pathLeanRight);
                    }
                    goto motion;
                }
                break;
            }
            }
        }
        break;
    }
    if (frame == 0)
        return;
motion:
    // The acceleration of that point (plus the rail's turn) gives a pull on the hips, sideways
    // and down, limited by the feet's heights; the arms follow unless the cane is in use.
    ComputeObjectMotionInFrame(frame, 0, contactPoint, &vel, 0, 0, 0);
    TransformPointBetweenFrames(0, (PlacedObject*)frame, contactPoint, &along);
    Vu0::Q(side) = Vu0::Zero();
    TransformPointAtTime(frame, 0, g_motionLookaheadTime, &along, 0, &side, 0);
    Vu0::Q(work) = Vu0::DivX(Vu0::Sub(Vu0::Add(Vu0::Q(turnDelta), Vu0::Q(side)), Vu0::Q(vel)), Vu0::ScalarAt(g_motionLookaheadTime));
    f32 dist = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(work), Vu0::Q(work))));
    if (0.0001f < dist) {
        f32 pull = EvalCurve3(g_followPullCurve, MinF(1.0f, dist / g_followPullRange));
        f32 lo = g_unitRange.lo;
        f32 hi = g_unitRange.hi;
        if (pull < lo)
            pull = lo;
        else if (hi < pull)
            pull = hi;
        Vu0::Q(work) = Vu0::RotateTransposed(self->headingMatrix, Vu0::Q(work));
        Vu0::Q(push) = Vu0::FromFloats(work.x * g_followPullOffset * pull / dist, work.y * g_followPullOffset * pull / dist, g_followPullDrop * pull);
    } else {
        Vu0::Q(push) = Vu0::Q(g_zeroVector);
    }
    Vu0::Q(((PosedPart*)self->rigAttachment)->offset) = Vu0::Q(push);
    f32 footLimitA = EvalCurve3(g_followPullFootCurve, ((PosedPart*)self->footPartA)->offset.z);
    f32 footLimitB = EvalCurve3(g_followPullFootCurve, ((PosedPart*)self->footPartB)->offset.z);
    f32 height;
    if (push.z < footLimitA)
        height = footLimitB <? push.z;
    else
        height = footLimitB <? footLimitA;
    ((PosedPart*)self->rigAttachment)->offset.z = height;
    if (self->caneMode == PLAYER_CANE_MODE_NONE) {
        u128 armPush = Vu0::MulX(Vu0::Q(push), Vu0::ScalarAt(g_followPullArmScale[0]));
        Vu0::Q(((PosedPart*)self->armAttachmentA)->offset) = armPush;
        Vu0::Q(((PosedPart*)self->armAttachmentB)->offset) = armPush;
    } else {
        ((PosedPart*)self->armAttachmentB)->offset = ((PosedPart*)self->armAttachmentA)->offset = g_zeroVector;
    }
}

// The record of a probe the player keeps for each of its two parts (+0x1190, +0x1290):
// MeasurePlayerFootProbe fills it (the animation it was measured for, whether the segment hit, the probe
// radius, the part's position, the probe's start and the segment's ends) and ProbePlayerFootGround reads
// it back for the block of the part.
struct ProbeRecord { Animation* animation; s32 hit; f32 radius; u8 pad0C[4]; Vec4 footPoint; Vec4 probeStart; Vec4 segmentStart; Vec4 segmentEnd; };
// The node the player's state selects, the holder of the part's body and the body's two extents.
struct ProbeNode { u8 pad00[8]; Animation* animation; };
struct ProbeNodeBase { u8 pad00[0x100]; Vec4 extent; };
struct ProbeBody { u8 pad00[0x60]; Vec4 partOffset; Vec4 extent; void* probeOrigin; ProbeNodeBase* extentSource; };
struct ProbeHolder { u8 pad00[0x224]; ProbeBody* body; };

// The clip marker event whose time is the pose a foot probe is measured at [inference: the foot
// planted]; time 0 when the clip has none.
#define FOOT_PROBE_MARKER_EVENT 0x142

// Measures a foot probe for a part, only when the state's animation has changed since the record
// was filled: samples the animation (at its FOOT_PROBE_MARKER_EVENT time) for the foot, the part
// and the body, then stores in the record the probe's start, the segment's ends, the radius (the
// body's two extents plus 10) and the first collider span hit by the segment. UpdatePlayerStanding
// calls it for each foot.
void MeasurePlayerFootProbe(void* self, void* footTip, void* legPart, void* part, f32 footLift, void* record)
{
    Player* player = (Player*)self;
    ProbeHolder* leg = (ProbeHolder*)legPart;
    ProbeRecord* rec = (ProbeRecord*)record;
    ProbeNode* node;
    // The clip that drives Sly now: the state walker's, or the cane's during a standing attack.
    if (player->state == PLAYER_STATE_STAND) {
        if (player->caneMode < PLAYER_CANE_MODE_CLIMB_GRAB) {
            if (player->caneMode < PLAYER_CANE_MODE_ATTACK_A_STANDING) {
                node = (ProbeNode*)((StateWalker*)player->stateWalker)->player;
            } else {
                node = (ProbeNode*)player->caneAnimPlayer;
            }
        } else {
            node = (ProbeNode*)((StateWalker*)player->stateWalker)->player;
        }
    } else if (player->stateWalker != 0) {
        node = (ProbeNode*)((StateWalker*)player->stateWalker)->player;
    } else {
        node = (ProbeNode*)player->stateAnimPlayer;
    }
    if (node->animation == rec->animation) {
        return;
    }
    rec->animation = node->animation;
    f32 markerTime = 0.0f;
    f32* found = (f32*)FindAnimationMarkerEvent(node->animation, FOOT_PROBE_MARKER_EVENT);
    if (found != 0) {
        markerTime = *found;
    }
    f32 sampleScale = 0.0f;
    Vec4 footPoint;
    Vec4 probeOrigin;
    Vec4 partPoint;
    Mat3 partRotation;
    Vec4 segmentTop;
    Vec4 segmentBottom;
    ColliderSpan span;
    // Sample the foot, the probe origin and the leg at the marker time, then cast a vertical
    // segment through the foot point against the world.
    SampleAnimationFrameChain((Animation*)node->animation, markerTime, sampleScale, (PlacedObject*)footTip, (PlacedObject*)player, 1, &footPoint, 0, 0, 0);
    ProbeBody* legBody = leg->body;
    footPoint.z = footPoint.z - footLift;
    SampleAnimationFrameChain((Animation*)node->animation, markerTime, sampleScale, (PlacedObject*)legBody->probeOrigin, (PlacedObject*)player, 1, &probeOrigin, 0, 0, 0);
    SampleAnimationFrameChain((Animation*)node->animation, markerTime, sampleScale, (PlacedObject*)leg, (PlacedObject*)player, 1, &partPoint, &partRotation, 0, 0);
    *(Vu0::Vec*)&partPoint = Vu0::Add(Vu0::Vec::Of(partPoint), Vu0::Rotate(partRotation, Vu0::Vec::Of(leg->body->partOffset)));
    *(Vu0::Vec*)&rec->probeStart = Vu0::Add(Vu0::Vec::Of(probeOrigin), Vu0::Sub(Vu0::Vec::Of(footPoint), Vu0::Vec::Of(partPoint)));
    ProbeBody* body = leg->body;
    rec->radius = Vu0::ToFloatMoved(Vu0::Length(Vu0::Vec::Of(body->extentSource->extent))) + Vu0::ToFloatMoved(Vu0::Length(Vu0::Vec::Of(body->extent))) + 10.0f;
    Vu0::Vec up = Vu0::Vec::Of(g_unitZVector);
    *(Vu0::Vec*)&segmentTop = Vu0::MulAddX(Vu0::Vec::Of(footPoint), up, Vu0::Vec::ScalarAtValue(g_footProbeTopOffset));
    *(Vu0::Vec*)&segmentBottom = Vu0::MulAddX(Vu0::Vec::Of(footPoint), up, Vu0::Vec::ScalarAtValue(g_footProbeBottomOffset));
    rec->hit = 0 < CollectBoundsSpans(&rec->probeStart, &segmentTop, &segmentBottom, rec->radius, 1, &span);
    rec->footPoint = footPoint;
    rec->segmentStart = *(Vec4*)&span.q[0];
    rec->segmentEnd = *(Vec4*)&span.q[1];
}

// The part's record ProbePlayerFootGround writes: the offset from the ground hit to the foot point.
struct ProbeResult { u8 pad00[0x20]; Vec4 groundOffset; };

// Checks one foot's ground with the probe MeasurePlayerFootProbe stored: casts the stored segment
// against the colliders in its box, and on a hit writes the offset from the hit to the probe's
// start into the part's record. Gives 0 only when nothing is hit while the player is on the ground
// and the segment's far end is below -85; every other case gives 1.
s32 ProbePlayerFootGround(Player* self, void* record, void* part)
{
    ProbeRecord* probe = (ProbeRecord*)record;
    ProbeResult* result = (ProbeResult*)part;
    if (probe->hit == 0) {
        return 1;
    }
    PushBackMemoryMark();
    ColliderSpan span;
    Vec4 from;
    Vec4 to;
    Vec4 hitPoint;
    s32 count;
    Collider** list;
    TransformPointBetweenFrames(self, 0, &probe->segmentStart, &from);
    TransformPointBetweenFrames(self, 0, &probe->segmentEnd, &to);
    GatherCollidersInBox(self->world, (Collider*)self->root, &from, &to, 0, 0, &count, &list);
    Collider* found = FindNearestSpanObject(0, &from, &to, count, list, &span);
    PopBackMemoryMark();
    if (found != 0) {
        Vu0::Q(span.q[0]) = Vu0::Sub(Vu0::Q(span.q[0]), Vu0::Q(g_unitZVector));
        TransformPointBetweenFrames(0, (PlacedObject*)self, (Vec4*)&span, &hitPoint);
        Vu0::Q(result->groundOffset) = Vu0::Sub(Vu0::Q(hitPoint), Vu0::Q(probe->footPoint));
        return 1;
    }
    result->groundOffset = g_zeroVector;
    // On the ground with the probe reaching far below the foot: no ground under it.
    if (self->groundContact != 0 && probe->segmentEnd.z < -85.0f) {
        return 0;
    }
    return 1;
}

// The per-frame update of PLAYER_STATE_STAND: turns the heading toward the aim target or, standing
// on a moving object, with its spin (limited to 10 radians a second), then measures and tests both
// foot probes. The first time one finds no ground, it moves the state walker to
// PLAYER_WALKER_ENTRY_EDGE and latches that with edgeEntered.
void UpdatePlayerStanding(Player* self)
{
    Vec3 spin;
    if (AimPlayerAtTarget(self) == 0) {
        if (self->groundContact != 0) {
            ComputeObjectMotionInFrame((PlacedObject*)self->groundContactPart, 0, &self->groundContactPoint, 0, (Vec4*)&spin, 0, 0);
            spin.z = ClampToMagnitude(spin.z, 10.0f);
            self->heading = self->heading + spin.z * g_gameClock.dt;
        }
    }
    if (self->footPartA == 0) {
        return;
    }
    // Both feet probe for ground 5 units below their posed height.
    void* probeA = &self->footProbeA;
    f32 footLift = 5.0f;
    MeasurePlayerFootProbe(self, self->footTipA, self->legPartA, self->footPartA, footLift, probeA);
    void* probeB = &self->footProbeB;
    MeasurePlayerFootProbe(self, self->footTipB, self->legPartB, self->footPartB, footLift, probeB);
    if (ProbePlayerFootGround(self, probeA, self->footPartA) != 0 && ProbePlayerFootGround(self, probeB, self->footPartB) != 0) {
        return;
    }
    // A foot over nothing: teeter at the edge, once.
    if (self->edgeEntered == 0 && self->stateGraph != 0) {
        if (FindStateEntryIndex((StateGraph*)self->stateGraph, PLAYER_WALKER_ENTRY_EDGE) >= 0) {
            TeleportStateWalker((StateWalker*)self->stateWalker, PLAYER_WALKER_ENTRY_EDGE);
        }
        self->edgeEntered = 1;
    }
}

// Launches Sly along a ballistic arc to target (from 75 units below his position, at the given
// angle); unless he is hurt, he goes into the air (PLAYER_SUBSTATE_LAUNCHED) with his jump speed
// scaled, losing the double jump when scale is 0.
void PlacePlayerOnGround(Player* self, void* target, f32 angle, f32 scale)
{
    Vec4 start = self->worldPos;
    start.z = start.z - 75.0f;
    Vec4 launch;
    ComputeBallisticLaunchVelocity(angle, &start, (Vec4*)target, &launch, (u8*)self);
    self->desc02()->setVelocity(self, &launch);
    if (self->state != PLAYER_STATE_HURT) {
        SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_LAUNCHED);
        self->jumpSpeed = self->jumpSpeed * scale;
        if (scale == 0.0f) {
            self->canDoubleJump = 0;
        }
    }
}

// Lets go of a hold: from a hook or a climb (falling with jump kind 1), or from a rail or a spire,
// Sly drops into the air (PLAYER_SUBSTATE_FALL). Other states keep him where he is.
void DropPlayerFromHold(Player* self)
{
    switch (self->state) {
    case PLAYER_STATE_SWING:
    case PLAYER_STATE_CLIMB:
        self->jumpKind = 1;
        SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
        break;
    case PLAYER_STATE_CONTEXT:
        switch (self->contextMode) {
        case PLAYER_CONTEXT_MODE_RAIL:
        case PLAYER_CONTEXT_MODE_SPIRE:
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
            break;
        }
        break;
    }
}

// Builds the rotation of the spinning cane's part (armPartB) at a fraction t of the frame back in
// time: Sly's rotation turned by the spin angle minus the rate times the frame time times t (about
// the z axis during a Dive Collection, the x axis otherwise), then the part's own rotation.
void OrientPlayerSpinPart(Player* self, Mat3* out, f32 t)
{
    Vec4 axis;
    Mat3 spinTurn;
    if (self->subState == PLAYER_SUBSTATE_DIVE_COLLECTION) {
        axis = g_unitZVector;
    } else {
        axis = g_unitXVector;
    }
    BuildAxisAngleMatrix((const Vec4*)&axis, self->spinAngle - g_gameClock.dt * self->spinRate * t, (Mat3*)&spinTurn);
    Mat3 via;
    Mat3 turned;
    MulRotationThenCopy(&turned, self->rot, spinTurn);
    MulRotationCopiedVia(out, via, turned, ((PlacedObject*)self->armPartB)->rot);
}

// PlacedObject::flags bit 32: the object is not drawn with its parent [inference]; the spinning cane
// sets it so that DrawPlayer draws it alone, as four blurred copies.
#define PLACED_FLAG_NOT_DRAWN (1ULL << 32)

// Sly's draw-time pose: eases the two fade scales (outerFadeScale, innerFadeScale) toward 1, or
// toward the see-through values while invisible and unseen, and fades the transform while either
// is under 1. It then sets the bounds radius to 500, adds a cane trail point (from the spinning
// cane) and, except while looking through the Binocucom or in the warp menu's modes 2 and 3,
// applies the transform to the object.
void BlendPlayerPose(Player* self, void* camera, void* transform)
{
    ScaledTransform out;
    Vec4 pos;
    Mat3 turned;
    Mat3 spinRotation;
    if (self->flags & PLACED_FLAG_NOT_DRAWN) {
        return;
    }
    // Invisibility with no squad alerted fades Sly toward the see-through scales; otherwise
    // both fades return to 1.
    f32 target;
    if (self->state == PLAYER_STATE_CONTEXT && self->contextMode == PLAYER_CONTEXT_MODE_INVISIBLE && HasNoAlertedGuardSquad(self) != 0) {
        f32 since = g_gameClock.time - self->stateStartTime;
        f32 blend;
        if (0.5f <= since) {
            blend = 1.0f;
        } else {
            blend = g_gameClock.dt / (0.5f - since);
        }
        f32 outer = self->outerFadeScale;
        target = g_invisibleInnerFadeScale;
        self->outerFadeScale = blend * g_invisibleOuterFadeScale + (1.0f - blend) * outer;
    } else {
        f32 one = 1.0f;
        self->outerFadeScale = ApproachValueWithRamp(self->outerFadeScale, one, g_gameClock.dt, (RampProfile*)g_scaleApproachRamp, 0);
        target = one;
    }
    f32 inner = ApproachValueWithRamp(self->innerFadeScale, target, g_gameClock.dt, (RampProfile*)g_scaleApproachRamp, 0);
    self->innerFadeScale = inner;
    if (self->outerFadeScale < 1.0f || inner < 1.0f) {
        BuildPlacedObjectTransform(self, (Quad16*)transform, &out);
        transform = &out;
        out.innerFade = self->innerFadeScale;
        out.outerFade = out.outerFade * self->outerFadeScale;
    }
    // The cane's swoosh trail: a point from the spinning cane, or a break in the trail.
    self->boundRadius = 500.0f;
    if (self->spinAngle != 0.0f || self->spinRate != 0.0f) {
        OrientPlayerSpinPart(self, &spinRotation, 0.0f);
        PlacedObject* cane = (PlacedObject*)self->cane;
        Mat3* caneRotation = &cane->rot;
        u128 row0 = Vu0::Q(spinRotation.r[0]);
        u128 row1 = Vu0::Q(spinRotation.r[1]);
        u128 row2 = Vu0::Q(spinRotation.r[2]);
        Vu0::Q(pos) = Vu0::RotateRows(row0, row1, row2, Vu0::Q(cane->pos));
        Vu0::Q(pos) = Vu0::Add(Vu0::Q(((Collider*)self->armPartB)->worldPos), Vu0::Q(pos));
        MulRotationCopied(&turned, spinRotation, *caneRotation);
        AddTrailPoint(&self->trail, &pos, &turned, 0, self->spinRate, g_gameClock.dt);
        ((Collider*)self->armPartB)->flags |= PLACED_FLAG_NOT_DRAWN;
    } else {
        s32 breakTrail;
        switch (self->state) {
        case PLAYER_STATE_SWING:
        case PLAYER_STATE_HURT:
        case PLAYER_STATE_CLIMB:
            breakTrail = 1;
            break;
        default:
            breakTrail = 0;
            break;
        }
        AddTrailPoint(&self->trail, 0, 0, breakTrail, 0.0f, g_gameClock.dt);
    }
    if (self->state == PLAYER_STATE_BINOCUCOM && self->subState == PLAYER_SUBSTATE_BINOCUCOM_LOOK) {
        return;
    }
    if (g_currentWarpPage != 0 && (u32)(g_currentWarpPage->mode - 2) < 2) {
        return;
    }
    ApplyPlacedObjectTransform(self, (Camera*)camera, (ScaledTransform*)transform);
    ((Collider*)self->armPartB)->flags &= ~PLACED_FLAG_NOT_DRAWN;
}

// Recomputes the collider frame, then the two foot probes toward the linked parts (linkPartA and
// linkPartB), or marks both invalid when a link is missing or Sly is at the vault.
void RecomputePlayerFrame(Player* self)
{
    RecomputeTurningColliderFrame(self);
    if (!(self->state == PLAYER_STATE_CONTEXT && self->contextMode == PLAYER_CONTEXT_MODE_VAULT)) {
        void* linkA = self->linkPartA;
        if (linkA != 0 && self->linkPartB != 0) {
            f32 radius = 6.0f;
            BuildPartProbeTowardLink(self, (PlacedObject*)linkA, linkA, (PlacedObject*)self->legPartA, radius, &self->footProbeA);
            BuildPartProbeTowardLink(self, (PlacedObject*)self->linkPartB, self->linkPartB, (PlacedObject*)self->legPartB, radius, &self->footProbeB);
            return;
        }
    }
    self->footProbeA.valid = 0;
    self->footProbeB.valid = 0;
}

// Draws Sly: places the two linked parts at their probe spans (not at the vault), and while the
// cane spins draws it four times at quarter steps back through the frame, each a quarter as
// opaque (a motion blur). Then, on a hook, updates the link pose; draws the turning collider,
// queues the cane trail ribbon if it is enabled and queues the effect ring.
void DrawPlayer(Player* self, void* camera, void* transform)
{
    f32 spinRotation[12];   // a Mat3
    f32 matrix[20];         // a ScaledTransform: its matrix, then the fade at [16]
    s32 i;

    if (!(self->state == PLAYER_STATE_CONTEXT && self->contextMode == PLAYER_CONTEXT_MODE_VAULT))
    {
        PlacePartAtProbeSpan(self, (PlacedObject*)self->linkPartA, (PlacedObject*)self->linkPartA, &self->footProbeA);
        PlacePartAtProbeSpan(self, (PlacedObject*)self->linkPartB, (PlacedObject*)self->linkPartB, &self->footProbeB);
    }
    if (self->spinAngle != 0.0f || self->spinRate != 0.0f)
    {
        ((PlacedObject*)self->armPartB)->flags &= ~PLACED_FLAG_NOT_DRAWN;
        BuildPlacedObjectTransform(self, (Quad16*)transform, (ScaledTransform*)matrix);
        matrix[16] *= 0.25f; // each copy a quarter as opaque
        for (i = 0; i < 4; i++)
        {
            OrientPlayerSpinPart(self, (Mat3*)spinRotation, (f32)i * 0.25f);
            BuildMatrixFromRotationAndTranslation((const Vec4*)&((PlacedObject*)self->armPartB)->worldPos, (const Mat3*)spinRotation, (Mat4A*)matrix);
            ((PlacedObject*)self->armPartB)->desc02()->applyTransform((PlacedObject*)self->armPartB, camera, matrix);
        }
        ((PlacedObject*)self->armPartB)->flags |= PLACED_FLAG_NOT_DRAWN;
    }
    if (self->state == PLAYER_STATE_SWING)
    {
        UpdatePlayerLinkPose(self);
    }
    DrawTurningCollider(self, camera, transform);
    if (self->trailEnabled)
    {
        QueueTrailRibbonDraw(&self->trail, (u8*)camera);
    }
    QueuePlayerEffectRingDraw(self, (RingSource*)camera, transform);
}

#define TWO_PI_F 6.2831855f

// Advances the cane's spin angle (radians): at the target rate while one is set, wrapped at 2 pi;
// with no target it ramps the angle on to a full turn (spinRate follows the ramp) and zeroes it
// on arrival.
void UpdatePlayerSpin(Player* self)
{
    // Not spinning and at rest: nothing to do (tested apart: retail checks this case first).
    if (self->spinTargetRate == 0.0f) {
        if (self->spinAngle == 0.0f) {
            return;
        }
    }
    if (self->spinTargetRate != 0.0f) {
        self->spinRate = self->spinTargetRate;
        self->spinAngle = FloatRemainder(self->spinAngle + self->spinTargetRate * g_gameClock.dt, TWO_PI_F);
    } else {
        if (self->spinAngle == 0.0f) {
            return;
        }
        f32 angle = ApproachValueWithRamp(self->spinAngle, TWO_PI_F, g_gameClock.dt, (RampProfile*)&g_spinRampParams, &self->spinRate);
        self->spinAngle = angle;
        if (angle == TWO_PI_F) {
            self->spinAngle = 0.0f;
        }
    }
}

// The contacts PinPlayerToPath makes to hold Sly on his path.
#define CONTACT_KIND_PATH_PIN 0xB

// Filters Sly's contact list after collision: contacts with the held object go back to the pool
// unless the other side is a pooled object, and contacts with the decoy that isGroundContact accepts
// move onto the decoy's chain. Hanging from a ledge, it also makes the ledge point the ground
// contact and drops the contacts with the ledge's root, except the path pins.
void PrunePlayerContacts(Player* self)
{
    ContactRow* row;
    BodyContact** slot;
    BodyContact* contact;
    BodyContact* head = 0;
    // Drop the contacts with what Sly holds, and hand those standing on the decoy to it.
    ExtractContactsByPartMode(self, (BodyContact**)self->contactChainHead);
    row = self->contacts->head;
    if (row) {
        do {
            slot = &row->head;
            contact = row->head;
            if (contact) {
                do {
                    s32 side = (contact->end[0].body != self);
                    if (contact->end[side].part == self->heldObject) {
                        void* other = contact->end[1 - side].body;
                        if (other == 0 || IsObjectOfKind((BaseObject*)other, CLASS_POOLED_OBJECT) == 0) {
                            *slot = contact->next;
                            contact->next = head;
                            head = contact;
                        } else {
                            slot = &contact->next;
                        }
                    // slot 90 takes the contact's end: retail has side in $a2 for it
                    } else if ((void*)contact->end[1 - side].body == self->decoy && ((s32 (*)(Player*, BodyContact*, s32))self->desc06()->isGroundContact)(self, contact, side)) {
                        *slot = contact->next;
                        contact->next = self->decoy->contacts;
                        self->decoy->contacts = contact;
                    } else {
                        slot = &contact->next;
                    }
                    contact = *slot;
                } while (contact);
            }
            *row->link = row->head;
            row = row->next;
        } while (row);
    }
    CollectTurningColliderContacts(self);
    // Hanging from a ledge: the ledge is the ground; drop the other contacts with its root.
    if (self->state == PLAYER_STATE_LEDGE_HANG) {
        self->groundContact = 1;
        self->groundContactTime = g_gameClock.time;
        TransformPointBetweenFrames((PlacedObject*)self->ledgeCollider, 0, (Vec4*)self->ledgeLocalPoint, &self->groundContactPoint);
        self->groundContactNormal = g_unitZVector;
        self->groundContactPart = self->ledgeCollider;
        row = self->contacts->head;
        if (row) {
            do {
                slot = &row->head;
                contact = row->head;
                if (contact) {
                    do {
                        s32 side = (self != contact->end[0].body);
                        if (contact->kind == CONTACT_KIND_PATH_PIN) {
                            slot = &contact->next;
                        } else {
                            if ((void*)contact->end[1 - side].body == ((PlacedObject*)self->ledgeCollider)->root) {
                                *slot = contact->next;
                                contact->next = head;
                                head = contact;
                            } else {
                                slot = &contact->next;
                            }
                        }
                        contact = *slot;
                    } while (contact);
                }
                *row->link = row->head;
                row = row->next;
            } while (row);
        }
    }
    FreePooledContactChain((World*)self->world, head);
}

// Saves the collider's previous position and clears the bound point count.
void SavePlayerPreviousPosition(Player* self)
{
    SaveColliderPreviousPosition(self);
    self->boundsPointCount = 0;
}

// Moves the collider for the frame and, while the cane reaches out, keeps the cane tip before
// the move, the player's position and the tip after it as extra bound points.
void SetPlayerBoundsPoints(Player* self)
{
    self->boundsPoints[1] = ((PlacedObject*)self->caneTip)->worldPos;
    self->boundsPointCount = 0;
    MoveCollider(self, g_gameClock.dt, 0);
    if (self->caneMode == PLAYER_CANE_MODE_REACH) {
        self->boundsPoints[0] = self->worldPos;
        self->boundsPoints[2] = ((PlacedObject*)self->caneTip)->worldPos;
        self->boundsPointCount = 3;
        self->desc03()->updateBounds(self);
    } else {
        self->boundsPointCount = 0;
    }
}

// Updates the collider's bounds, then grows them by a sphere around each of the player's extra
// bound points.
void UpdatePlayerBounds(Player* self)
{
    s32 i = 0;
    UpdateColliderBounds(self);
    if (self->boundsPointCount > 0) {
        Vec4* point = self->boundsPoints;
        do {
            ExpandColliderBoundsBySphere(self, point, self->boundsRadius);
            i++;
            point++;
        } while (i < self->boundsPointCount);
    }
}

// Looks through the five attack volumes in the order cane, dive, jump attack, dive collection,
// electric roll and gives back the first that is attached, with *outGroup set to the AttackEventSlot
// a hit by it counts as (a Dive Collection as a jump attack, an electric roll as a dive); null
// when none is.
// Written out per volume: a loop over a slot table adds a .rodata table, and an inline
// IsVolumeAttached helper materialises the test (264 bytes, retail 244).
Collider* FindFirstAttachedAttackVolume(Player* self, s32* outGroup)
{
    Collider* volume = self->attackVolumes[ATTACK_VOLUME_CANE];
    if (volume != 0 && IsObjectAttached(volume) != 0) {
        *outGroup = ATTACK_EVENT_SLOT_CANE;
        return self->attackVolumes[ATTACK_VOLUME_CANE];
    }
    volume = self->attackVolumes[ATTACK_VOLUME_DIVE];
    if (volume != 0 && IsObjectAttached(volume) != 0) {
        *outGroup = ATTACK_EVENT_SLOT_DIVE;
        return self->attackVolumes[ATTACK_VOLUME_DIVE];
    }
    volume = self->attackVolumes[ATTACK_VOLUME_JUMP_ATTACK];
    if (volume != 0 && IsObjectAttached(volume) != 0) {
        *outGroup = ATTACK_EVENT_SLOT_JUMP_ATTACK;
        return self->attackVolumes[ATTACK_VOLUME_JUMP_ATTACK];
    }
    volume = self->attackVolumes[ATTACK_VOLUME_DIVE_COLLECTION];
    if (volume != 0 && IsObjectAttached(volume) != 0) {
        *outGroup = ATTACK_EVENT_SLOT_JUMP_ATTACK;
        return self->attackVolumes[ATTACK_VOLUME_DIVE_COLLECTION];
    }
    volume = self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL];
    if (volume != 0 && IsObjectAttached(volume) != 0) {
        *outGroup = ATTACK_EVENT_SLOT_DIVE;
        return self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL];
    }
    return 0;
}

// Sly's collision callback for another collider: adds probe contacts (never on a hook, climbing or
// rolling; when hurt only while recovering or knocked down or back; not when probeContactsDisabled
// is set), updates both foot probes' nearest span and, when an attached attack volume meets a
// collider on whose parent chain something reacts to that attack, adds the mesh contacts between
// the volume and the collider.
void CollidePlayerWithObject(Player* self, Collider* part, s32 count, void* nodes, void* last, void* result)
{
    s32 group;
    Collider* volume;
    Collider* cur;

    // Probe contacts, according to the state.
    switch (self->state)
    {
    case PLAYER_STATE_HURT:
        if (self->probeContactsDisabled == 0)
        {
            switch (self->subState)
            {
            case PLAYER_SUBSTATE_HURT_RECOVER:
            case PLAYER_SUBSTATE_KNOCKED_DOWN:
            case PLAYER_SUBSTATE_KNOCKED_BACK:
                AddTurningColliderProbeContact(self, part, last, result);
                break;
            }
        }
        break;
    case PLAYER_STATE_SWING:
    case PLAYER_STATE_CLIMB:
    case PLAYER_STATE_ROLL:
        break;
    default:
        if (self->probeContactsDisabled == 0)
        {
            AddTurningColliderProbeContact(self, part, last, result);
        }
        break;
    }
    KeepNearestPartSpan(self, part, last, &self->footProbeA);
    KeepNearestPartSpan(self, part, last, &self->footProbeB);
    // An active attack volume meets a collider that reacts to that attack: add their contacts.
    volume = FindFirstAttachedAttackVolume(self, &group);
    if (volume)
    {
        for (cur = part; cur; cur = (Collider*)cur->parent)
        {
            if (cur->eventFlagsByAttack[group])
            {
                if (part->colliderFlags & (1ULL << 40)) // [inference: a sphere collider]
                {
                    AddMeshContacts(part, part->sphereRadius, &part->worldPos, volume, volume->tree.count, (FaceRef*)volume->tree.nodes, 0, (PooledContact**)&self->queryContacts);
                }
                else if (nodes)
                {
                    CreateMeshPairContacts(volume, part, count, (FaceRef*)nodes, (u8*)last, (PooledContact**)&self->queryContacts);
                }
                return;
            }
        }
    }
}

// The contact mode the collision pass uses for Sly: 0 on a hook or rolling, 3 otherwise.
s32 GetPlayerContactMode(Player* self)
{
    if (self->state == PLAYER_STATE_SWING || self->state == PLAYER_STATE_ROLL) {
        return 0;
    }
    return 3;
}

// Fills the pose the camera reads each frame, after the switched collider's. Unless the focus is
// held, the focus is the point along the path in state 7, or the player's position with a clamped,
// ramped camera height. The pose offset is eased to zero, and the flags, weight and stamp time are
// set by state and sub-state.
void CapturePlayerPose(Player* self, ColliderPose* pose, f32 dt)
{
    u8* poseBytes = (u8*)pose;
    Vec4 last = self->focusPoint;
    CaptureSwitchedColliderPose(self, poseBytes, dt);
    if (self->holdFocus == 0) {
        // Climbing: the camera follows the point on the path, moving at the path speed.
        if (self->state == PLAYER_STATE_CLIMB) {
            Vec4 pos;
            Vec4 dir;
            PathCurve* curve = self->aimCurve->curve;
            void (*fn)(PathCurve*, f32, Vec4*, Vec4*) = curve->vt->sampleAtLength;
            if (fn != 0) {
                fn(curve, self->pathPos, &pos, &dir);
            }
            TransformPointBetweenFrames((PlacedObject*)self->aimCurve->parent, 0, &pos, &pos);
            Vu0::Q(pose->position) = Vu0::Q(pos);
            TransformDirectionBetweenFrames((PlacedObject*)self->aimCurve->parent, 0, &dir, &dir);
            u128 unitDir = Vu0::Q(dir);
            unitDir = Vu0::NormalizeOr(unitDir, Vu0::Q(g_zeroVector));
            Vu0::Q(pose->dir) = Vu0::MulX(unitDir, Vu0::ScalarAt(self->pathSpeed));
            Vu0::Q(dir) = unitDir;
            self->cameraHeight = pose->position.z - 125.0f;
        } else {
            // Otherwise the camera height follows the hook, the ground, or snaps under Sly;
            // kept within a band about his position and eased while the camera does not snap.
            if (self->state == PLAYER_STATE_SWING) {
                Vec4 pos;
                GetObjectWorldPosition(self->boundObject, &pos);
                self->cameraHeight = pos.z + g_cameraHeightStartOffset[0];
            } else if (self->groundContact != 0) {
                self->cameraHeight = self->groundContactPoint.z;
            } else if (g_camera->snapping != 0) {
                self->cameraHeight = self->worldPos.z - 75.0f;
            }
            f32 clamped = ClampBetween(self->cameraHeight, self->pos.z + g_cameraHeightMinOffset, self->pos.z + g_cameraHeightMaxOffset);
            self->cameraHeight = clamped;
            f32 focusHeight = clamped + 125.0f;
            if (g_camera->snapping != 0) {
                pose->position.z = focusHeight;
            } else {
                f32 eased = ApproachValueWithRamp(last.z, focusHeight, g_gameClock.dt, (RampProfile*)g_heightApproachRamp, 0);
                pose->position.z = eased;
                pose->position.z = ClampBetween(eased, self->pos.z + g_cameraPoseMinOffset, self->pos.z + g_cameraPoseMaxOffset);
            }
        }
        if (self->state == PLAYER_STATE_CONTEXT && self->contextMode == PLAYER_CONTEXT_MODE_SNEAK) {
            FillPlayerPushRecord(self, (PushRecord*)poseBytes);
        }
        u128 offset = ApproachPointWithRamp(Vu0::Q(self->poseOffset), Vu0::Q(g_zeroVector), dt, (RampProfile*)g_pivotApproachRamp, 0);
        Vu0::Q(self->poseOffset) = offset;
        Vu0::Q(pose->position) = Vu0::Add(Vu0::Q(pose->position), offset);
    }
    // Flag 1 [inference: lets the camera swing freely] in the air with a double jump left, on a
    // hook, hurt, walking eight ways, or in most context moves; sneaking turns about another axis.
    switch (self->state) {
    case PLAYER_STATE_AIR:
        if (self->canDoubleJump != 0) {
            pose->flags |= 1;
        }
        break;
    case PLAYER_STATE_SWING:
    case PLAYER_STATE_HURT:
    case PLAYER_STATE_WALK_EIGHT_WAY:
        pose->flags |= 1;
        break;
    case PLAYER_STATE_CONTEXT:
        switch (self->contextMode) {
        case PLAYER_CONTEXT_MODE_SNEAK:
        case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
            pose->turnAxis = 1;
            break;
        case PLAYER_CONTEXT_MODE_BARREL:
        case PLAYER_CONTEXT_MODE_RAIL:
        case PLAYER_CONTEXT_MODE_SPIRE:
            break;
        default:
            pose->flags |= 1;
            break;
        }
        break;
    }
    // The stamp time stays at the last moment Sly was not idle.
    s32 stamp = 1;
    switch (self->state) {
    case PLAYER_STATE_STAND:
        stamp = 0;
        break;
    case PLAYER_STATE_CONTEXT:
        if (self->subState == PLAYER_SUBSTATE_CONTEXT_IDLE) {
            stamp = 0;
        }
        break;
    case PLAYER_STATE_CLIMB:
        if (self->subState == PLAYER_SUBSTATE_CLIMB_IDLE) {
            stamp = 0;
        }
        break;
    }
    if (stamp != 0) {
        self->poseStampTime = g_gameClock.time;
    }
    pose->stampTime = self->poseStampTime;
    // The pose's weight: scaled by a curve of the turn rate while standing, none while dying,
    // climbing or rolling.
    switch (self->state) {
    case PLAYER_STATE_STAND: {
        f32 turnRate = __builtin_fabsf(self->angularVelocity.z);
        f32 weight = g_standPoseWeightCurve[0] + turnRate * (g_standPoseWeightCurve[1] + turnRate * g_standPoseWeightCurve[2]);
        pose->weight = pose->weight * ClampBetween(weight, g_unitRange.lo, g_unitRange.hi);
        break;
    }
    case PLAYER_STATE_HURT:
        switch (self->subState) {
        case PLAYER_SUBSTATE_PIT_SURVIVE:
        case PLAYER_SUBSTATE_DEATH_KNOCKED:
        case PLAYER_SUBSTATE_DEATH_COLLAPSE:
        case PLAYER_SUBSTATE_DEATH_DROWN:
        case PLAYER_SUBSTATE_DEATH_PIT:
        case PLAYER_SUBSTATE_DEATH_SINK:
            pose->weight = 0.0f;
        }
        break;
    case PLAYER_STATE_CLIMB:
    case PLAYER_STATE_ROLL:
        pose->weight = 0.0f;
        break;
    }
    self->focusPoint = pose->position;
}

#undef POSE
#undef PL

// How far the camera peeks along a sneak: the peek weight squared times this.
#define SNEAK_PEEK_DISTANCE 125.0f
// How far past an open end of the curve the peek may reach (TargetCurve::openEnds).
#define SNEAK_OPEN_END_MARGIN 100.0f
// The look point's height above the curve point when peeking, and above Sly otherwise.
#define SNEAK_PEEK_LOOK_HEIGHT 125.0f
#define SNEAK_LOOK_HEIGHT 50.0f
// Within this of a closed curve end the camera starts to push back, by at most
// SNEAK_END_PUSH_FORCE once it reaches the end; the push ramps in over up to SNEAK_END_PUSH_RAMP.
#define SNEAK_END_DEAD_ZONE 30.0f
#define SNEAK_END_PUSH_RAMP 300.0f
#define SNEAK_END_PUSH_FORCE 150.0f

// Fills the record the pose takes while the player is pushed along an object (state 6, mode 0): the
// heading from the heading matrix's x axis and, by the on/off phase, the point cameraLookPoint the player is
// pushed toward. It also eases the force (+0x300) of the player's on/off object, pushing back near
// each end of the curve.
void FillPlayerPushRecord(Player* self, PushRecord* out)
{
    out->heading = ArctangentOfRatio(self->worldRot.r[0].y, self->worldRot.r[0].x);
    if (self->forcedOnOffObject != self->ownOnOffObject) {
        return;
    }
    out->weight = 0;
    // Where the camera looks while sneaking along a wall: ahead (phase 1) or behind (phase 2)
    // along the curve (or the facing) by the peek weight, or at Sly (phase 0).
    switch (self->onOffPhase) {
    case 1 ... 2: {
        TargetCurve* track = self->targetCurve;
        if (track != 0) {
            // The curve length to look at, kept within the curve (plus a margin past an open end).
            f32 lookLength;
            if (self->onOffPhase == 1) {
                PathCurve* path = track->curve;
                lookLength = self->targetCurvePos + self->sneakPeakWeight * (self->sneakPeakWeight * SNEAK_PEEK_DISTANCE);
                if (path->wrap == 0) {
                    f32 curveEnd = path->lengths[path->count - 1];
                    if (track->openEnds & 2) {
                        curveEnd = curveEnd + SNEAK_OPEN_END_MARGIN;
                    }
                    lookLength = curveEnd <? lookLength;
                }
            } else {
                PathCurve* path = track->curve;
                lookLength = self->targetCurvePos - self->sneakPeakWeight * (self->sneakPeakWeight * SNEAK_PEEK_DISTANCE);
                if (path->wrap == 0) {
                    f32 curveStart = path->lengths[0];
                    if (track->openEnds & 1) {
                        curveStart = curveStart - SNEAK_OPEN_END_MARGIN;
                    }
                    lookLength = curveStart >? lookLength;
                }
            }
            // Look at that point of the curve, in world space.
            Vec4 point;
            PathCurve* curve = self->targetCurve->curve;
            if (curve->vt->sampleAtLength != 0) {
                curve->vt->sampleAtLength(curve, lookLength, &point, 0);
            }
            TransformPointBetweenFrames((PlacedObject*)self->targetCurve->parent, 0, &point, &self->cameraLookPoint);
            self->cameraLookPoint.z = self->cameraLookPoint.z + SNEAK_PEEK_LOOK_HEIGHT;
        } else {
            // No curve: peek along the facing's y axis.
            Vec4 lead;
            if (self->onOffPhase == 1) {
                Vu0::Q(lead) = Vu0::FromFloat(self->sneakPeakWeight * (self->sneakPeakWeight * SNEAK_PEEK_DISTANCE));
                Vu0::Q(self->cameraLookPoint) = Vu0::Add(Vu0::Q(self->worldPos), Vu0::MulX(Vu0::Q(self->worldRot.r[1]), Vu0::Q(lead)));
            } else {
                Vu0::Q(lead) = Vu0::FromFloat(self->sneakPeakWeight * (self->sneakPeakWeight * SNEAK_PEEK_DISTANCE));
                Vu0::Q(self->cameraLookPoint) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::MulX(Vu0::Q(self->worldRot.r[1]), Vu0::Q(lead)));
            }
            self->cameraLookPoint.z = self->cameraLookPoint.z + SNEAK_LOOK_HEIGHT;
        }
        break;
    }
    case 0:
        self->cameraLookPoint = self->worldPos;
        self->cameraLookPoint.z = self->cameraLookPoint.z + SNEAK_LOOK_HEIGHT;
        break;
    case 3:
        break;
    }
    // Push the camera back as Sly nears either end of a curve that does not wrap.
    if (self->targetCurve == 0) {
        return;
    }
    PathCurve* path = self->targetCurve->curve;
    if (path->wrap != 0) {
        return;
    }
    // The push grows with the square of how far Sly is into the ramp at either end: the ramp is
    // SNEAK_END_PUSH_RAMP long, or half the curve when the curve is shorter.
    f32 deadZone = SNEAK_END_DEAD_ZONE;
    f32 usableEnd = path->vt->endLength(path) - deadZone;
    f32 halfUsable = (usableEnd - deadZone) * 0.5f;
    f32 ramp = MinF(halfUsable, SNEAK_END_PUSH_RAMP);
    f32 lowEdge = ramp + deadZone;
    f32 highEdge = usableEnd - ramp;
    f32 position = self->targetCurvePos;
    f32 depth;
    f32 force;
    if (position < lowEdge) {
        f32 fraction = (lowEdge - position) / ramp;
        depth = ClampBetween(fraction, 0.0f, 1.0f);
        force = -depth * depth * SNEAK_END_PUSH_FORCE;
    } else if (highEdge < position) {
        f32 fraction = (position - highEdge) / ramp;
        depth = ClampBetween(fraction, 0.0f, 1.0f);
        force = depth * depth * SNEAK_END_PUSH_FORCE;
    } else {
        force = 0.0f;
    }
    // Ease the on/off object's push toward that force.
    OnOffObject* target = self->ownOnOffObject;
    f32* slot = &target->cameraBlock.orbitPoly[0];
    self->ownOnOffObject->cameraBlock.orbitPoly[0] = ApproachValueWithRamp(*slot, force, g_gameClock.dt, (RampProfile*)g_forceApproachRamp, 0);
}

// Does the switched collider's activation and selects again the power-up the save remembers
// (none when activator is null).
void SetPlayerTracked(Player* self, void* activator)
{
    HandleSwitchedColliderActivation(self, activator);
    s32 powerUp;
    if (activator != 0) {
        powerUp = g_saveData->lastPowerUp;
    } else {
        powerUp = -1;
    }
    SelectPowerUp(powerUp);
}

// The smallest surface normal z that counts as floor (a walkable slope), and how many spans the
// floor probe reads per collider.
#define FLOOR_MIN_NORMAL_Z 0.7f
#define FLOOR_PROBE_MAX_SPANS 8

// Whether there is ground within offset of the player's lowest vertex: gathers the colliders in the
// box from that vertex to vertex + offset and gives 1 if any span they give along that segment has
// a surface normal with z above FLOOR_MIN_NORMAL_Z, 0 otherwise.
s32 HasFloorAtPlayerOffset(Player* self, Vec4* offset)
{
    s32 colliderCount;
    Collider** colliders;
    Vec4 from;
    Vec4 to;
    ColliderSpan spans[FLOOR_PROBE_MAX_SPANS];
    s32 i = 0;
    PushBackMemoryMark();
    from = *self->lowestVertex;
    Vu0::Q(to) = Vu0::Add(Vu0::Q(*self->lowestVertex), Vu0::Q(*offset));
    GatherCollidersInBox(self->world, self, &from, &to, 0, 0, &colliderCount, &colliders);
    for (; i < colliderCount; i++) {
        s32 spanCount = CollectColliderSpans(colliders[i], &from, &to, FLOOR_PROBE_MAX_SPANS, spans);
        for (s32 j = 0; j < spanCount; j++) {
            ColliderSpan* span = &spans[j];
            if (span->time[0] != 0.0f && ((Vec4*)&span->q[2])->z > FLOOR_MIN_NORMAL_Z) {
                PopBackMemoryMark();
                return 1;
            }
        }
    }
    PopBackMemoryMark();
    return 0;
}

// Slot 73 of class 0x07: the player's control for a frame. Without control (an activation queued, the
// entry queue running) the pad is a cleared record. It works out a jump (Cross near a floor), a
// walk off an edge and a caption skip, then changes state until the state it chooses is the one it
// is in, and runs the state's own control. A Cross press that cannot jump yet is remembered in
// jumpPressTime, except while hurt (the goto, past that). In the jump test's default case the probe
// is stored with Vu0::Set, so its address is not a register CSE hands on to the call, which retail
// computes after the time test.
void ControlPlayer(Player* self, PadRecord* pad, f32 dt)
{
    // A stick push or a face button lets go of anything the animation carries; otherwise the
    // frame is ignored.
    if (HasAnimationDrivenAttachment(self)) {
        if (!(0.0f < pad->stickMagnitude) && (pad->flags & (PAD_BUTTON_TRIANGLE | PAD_BUTTON_CIRCLE | PAD_BUTTON_CROSS | PAD_BUTTON_SQUARE)) == 0) {
            return;
        }
        ReleaseAnimationDrivenAttachments(self);
    }
    PadRecord blank;
    // Control blocked (an element holds it, or an activation is queued): cancel the states that
    // need the pad and read a cleared pad record instead.
    if (g_controlBlockingElementCount > 0 || self->walkerActivation != 0 || self->firstActivation != 0 || self->secondActivation != 0) {
        switch (self->state) {
        case PLAYER_STATE_BINOCUCOM:
            if (self->pendingCaption == 0) {
                SetPlayerState(g_player, PLAYER_STATE_BINOCUCOM, PLAYER_SUBSTATE_BINOCUCOM_LOWER);
            }
            break;
        case PLAYER_STATE_LEDGE_HANG:
            if (g_gameClock.time - self->stateStartTime > 0.2f) {
                self->jumpKind = 4;
                SetPlayerState(g_player, PLAYER_STATE_AIR, PLAYER_SUBSTATE_JUMP);
            }
            break;
        case PLAYER_STATE_AIR:
            switch (self->subState) {
            case PLAYER_SUBSTATE_LEAP_INTO_BARREL:
            case PLAYER_SUBSTATE_LEAP_TO_SPIRE:
            case PLAYER_SUBSTATE_LEAP_TO_RAIL:
            case PLAYER_SUBSTATE_LEAP_TO_CURVE:
            case PLAYER_SUBSTATE_LEAP_TO_POINT:
            case PLAYER_SUBSTATE_LEAP_TO_HOOK:
            case PLAYER_SUBSTATE_LEAP_TO_CLIMB:
                SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
                break;
            }
            break;
        }
        FillMemory(&blank, 0, sizeof(blank));
        pad = &blank;
    }
    // While the entry queue walks Sly through a scripted entrance, the pad is cleared and the
    // queue drives him; Start (0x800) skips to the level the queue leads to.
    if (self->state != PLAYER_STATE_HURT) {
    if (self->entryQueue != 0 && IsEntryQueueRunning(self->entryQueue)) {
        EntryQueue* queue = self->entryQueue;
        if ((g_padRecord.flags & PAD_BUTTON_START) && g_screenFadeMode == SCREEN_FADE_MODE_IDLE) {
            s32 start = queue->entryIndex;
            if (start >= 0) {
                for (s32 i = start; i < queue->entryCount; i++) {
                    QueueEntry* entry = &((QueueEntry*)queue->buffer)[i];
                    if (entry->kind == 1) {
                        BaseObject* object = FindFirstObjectById(queue->world, 0x104, entry->id, (void*)queue->lastFoundObject);
                        if (object != 0 && IsObjectOfKind(object, 0x74)) {
                            StartLevelFade(&g_loadedLevelKey, object->id, SCREEN_FADE_STYLE_SLOW);
                            ClearPadPressedBits(&g_padRecord, PAD_BUTTON_START);
                            break;
                        }
                    }
                }
            }
        }
        FillMemory(&blank, 0, sizeof(blank));
        pad = &blank;
        DrivePlayerFromEntryQueue(self->entryQueue, &blank);
    } else {
        if (self->entryQueue != 0) {
            UnbindEntryQueue(self->entryQueue);
        }
        ReadTurningColliderStickHeading(self, pad);
    }
    } else {
        ReadTurningColliderStickHeading(self, pad);
    }
    // Decide whether X (0x40) jumps from here: a floor just below, a hang, a swing or a context
    // move allow it; a press that cannot jump yet is remembered for 0.1 s (jump buffering).
    s32 skipStep = 0;
    s32 noFloor = 0;
    s32 moving;
    s32 falling = 0;
    s32 jump = 0;
    WrapAngle(self->stickHeading - ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x));
    if (pad->flags & PAD_BUTTON_CROSS) {
        switch (self->state) {
        case PLAYER_STATE_CONTEXT:
            if (self->contextMode == PLAYER_CONTEXT_MODE_BARREL || self->contextMode == PLAYER_CONTEXT_MODE_SPIRE || self->contextMode == PLAYER_CONTEXT_MODE_RAIL) {
                jump = 1;
            }
            break;
        case PLAYER_STATE_AIR:
            switch (self->subState) {
            case PLAYER_SUBSTATE_JUMP_ATTACK:
            case PLAYER_SUBSTATE_DIVE_COLLECTION:
                break;
            default:
                if (self->canDoubleJump != 0) {
                    Vec4 probe;
                    Vu0::Q(probe) = Vu0::MulXSum3(Vu0::Q(g_unitZVector), Vu0::Scalar(-self->probeDepth),
                                                Vu0::Q(self->velocity), Vu0::Scalar(0.1f),
                                                Vu0::Q(self->gravity), Vu0::Scalar(0.5f * 0.1f * 0.1f));
                    falling = HasFloorAtPlayerOffset(self, &probe) == 0;
                }
                break;
            }
            break;
        case PLAYER_STATE_HURT:
            goto held; // break with a test before the jumpPressTime stamp, or an if around the switch, change the code
        case PLAYER_STATE_WALK_EIGHT_WAY:
        default: {
            Vec4 probe;
            Vu0::Set(probe, Vu0::MulX(Vu0::Q(g_unitZVector), Vu0::Scalar(-self->probeDepth - 60.0f)));
            if (g_gameClock.time - self->groundContactTime < 0.1f || HasFloorAtPlayerOffset(self, &probe)) {
                jump = 1;
            }
            break;
        }
        case PLAYER_STATE_SWING:
        case PLAYER_STATE_CLIMB:
        case PLAYER_STATE_LEDGE_HANG:
            jump = 1;
            break;
        }
        if (!jump) {
            self->jumpPressTime = g_gameClock.time;
        }
    } else if (g_gameClock.time - self->jumpPressTime < 0.1f && g_gameClock.time - self->groundContactTime < 0.1f) {
        jump = 1;
    }
held:
    // On the ground, losing the floor for more than 0.1 s means Sly walks off an edge.
    switch (self->state) {
    case PLAYER_STATE_STAND:
    case PLAYER_STATE_RUN:
    case PLAYER_STATE_WALK_EIGHT_WAY:
    case PLAYER_STATE_CONTEXT:
    case PLAYER_STATE_DECOY:
    case PLAYER_STATE_STUN:
    case PLAYER_STATE_MINE:
        if (g_gameClock.time - self->groundContactTime > 0.1f) {
            Vec4 probe;
            if (self->state == PLAYER_STATE_CONTEXT && self->contextMode == PLAYER_CONTEXT_MODE_INVISIBLE) {
                Vu0::Q(probe) = Vu0::MulX(Vu0::Q(g_unitZVector), Vu0::Scalar(-self->probeDepth - 200.0f));
            } else {
                Vu0::Q(probe) = Vu0::MulX(Vu0::Q(g_unitZVector), Vu0::Scalar(-self->probeDepth - 60.0f));
            }
            noFloor = !HasFloorAtPlayerOffset(self, &probe);
        }
        break;
    default:
        noFloor = 0;
        break;
    }
    moving = 0.0f < self->stickLevel;
    s32 aim = pad->buttons & PAD_BUTTON_CIRCLE;
    s32 modeKey = 0;
    // Gather the other inputs: the stick, Circle held (0x20) and Triangle with the Dive power-up.
    if (pad->flags & PAD_BUTTON_TRIANGLE) {
        modeKey = g_selectedPowerUp == POWER_UP_DIVE;
    }
    UpdatePowerUps(self, pad);
    // L1/R1 (0xC) skips the current caption, opens the pending step sequence, or asks to
    // close the Binocucom.
    if (!IsTopCameraController((CameraController*)&g_camera->baseController)) {
        PadRecord* routedPad = (g_padRouting & 4) ? &g_padRecord : &g_blankPadRecord;
        StepSequence* seq = (StepSequence*)g_binocucomScreen.sequence;
        if (seq != 0 && seq->state == 3 && seq->buttonSkipBlocked == 0 && (routedPad->flags & (PAD_BUTTON_L1 | PAD_BUTTON_R1)) && *(s32*)seq->playedSlot != 0) {
            if (self->state == PLAYER_STATE_BINOCUCOM) {
                self->pendingCaption = 0;
                skipStep = 1;
            }
            SkipRemainingSteps((StepSequence*)g_binocucomScreen.sequence);
            ClearPadPressedBits(routedPad, PAD_BUTTON_L1 | PAD_BUTTON_R1);
        } else if (self->f2BD4 != 0 || (pad->flags & (PAD_BUTTON_L1 | PAD_BUTTON_R1))) {
            if (self->state == PLAYER_STATE_BINOCUCOM) {
                if (g_binocucomScreen.sequence == 0) {
                    self->pendingCaption = 0;
                    skipStep = 1;
                }
            } else if (g_binocucomScreen.sequence == 0) {
                if ((pad->flags & PAD_BUTTON_L1) && g_playerStepSequence != 0 && (self->f2BD4 == 0 || g_playerStepSequence->mode == 1)) {
                    SetStepSequenceState(g_playerStepSequence, 1);
                } else if (self->f2BD4 == 0) {
                    self->pendingCaption = 0;
                    skipStep = 1;
                }
            }
        }
    }
    // Change state until the chosen state is the current one: each case maps the inputs
    // gathered above to the next state.
    for (;;) {
        s32 state = self->state;
        s32 sub = self->subState;
        s32 target;
        switch (state) {
        // Hurt: the Lucky Charm lets X stamp a press that ends the hit early.
        case PLAYER_STATE_HURT:
            if (HasLuckyCharm()) {
                if (pad->flags & PAD_BUTTON_CROSS) {
                    ClearPadPressedBits(pad, PAD_BUTTON_CROSS);
                    self->buttonPressTime = g_gameClock.time;
                }
            }
            if (self->pressArmed != 0 && g_gameClock.time - self->buttonPressTime < g_playerCallbackWindow[0]) {
                RunPlayerCallback(self);
                state = self->state;
                sub = self->subState;
            }
            break;
        // (Stand, run and eight-way walk as one case, or their shared tests as an inline helper, change the code.)
        // Stand: jump, fall, dive, a Circle target, the Binocucom, or run when the stick moves.
        case PLAYER_STATE_STAND:
            if ((self->caneMode == PLAYER_CANE_MODE_RECOIL_A || self->caneMode == PLAYER_CANE_MODE_RECOIL_B) && self->nextAttackAllowed == 0) {
                break;
            }
            if (jump) {
                state = PLAYER_STATE_AIR;
                sub = PLAYER_SUBSTATE_JUMP;
                break;
            }
            if (noFloor) {
                state = PLAYER_STATE_AIR;
                sub = PLAYER_SUBSTATE_FALL;
                break;
            }
            if (modeKey && (GetUsableVaultRewards() & VAULT_REWARD_DIVE)) {
                state = PLAYER_STATE_DIVE;
                sub = PLAYER_SUBSTATE_DIVE;
                break;
            }
            if (aim) {
                target = ChooseNearbyPlayerTarget(self, 0, &self->contextMode);
                if (target != PLAYER_SUBSTATE_NONE) {
                    state = PLAYER_STATE_CONTEXT;
                    sub = target;
                    break;
                }
                if (pad->flags & PAD_BUTTON_CIRCLE) {
                    StartSoundEffect(0x7E, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect7EVolume, 0.0f, 0.0f, 0, 0);
                }
            }
            if (skipStep) {
                state = PLAYER_STATE_BINOCUCOM;
                sub = PLAYER_SUBSTATE_BINOCUCOM_RAISE;
                break;
            }
            if (moving) {
                state = PLAYER_STATE_RUN;
                sub = PLAYER_SUBSTATE_NONE;
            }
            break;
        // Run: as standing, back to standing when the stick is released.
        case PLAYER_STATE_RUN:
            if (jump) {
                state = PLAYER_STATE_AIR;
                sub = PLAYER_SUBSTATE_JUMP;
                self->jumpKind = 2;
                break;
            }
            if (noFloor) {
                state = PLAYER_STATE_AIR;
                sub = PLAYER_SUBSTATE_FALL;
                break;
            }
            if (modeKey && (GetUsableVaultRewards() & VAULT_REWARD_DIVE)) {
                state = PLAYER_STATE_DIVE;
                sub = PLAYER_SUBSTATE_DIVE;
                break;
            }
            if (aim) {
                target = ChooseNearbyPlayerTarget(self, 0, &self->contextMode);
                if (target != PLAYER_SUBSTATE_NONE) {
                    state = PLAYER_STATE_CONTEXT;
                    sub = target;
                    break;
                }
                if (pad->flags & PAD_BUTTON_CIRCLE) {
                    StartSoundEffect(0x7E, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect7EVolume, 0.0f, 0.0f, 0, 0);
                }
            }
            if (skipStep) {
                state = PLAYER_STATE_BINOCUCOM;
                sub = PLAYER_SUBSTATE_BINOCUCOM_RAISE;
                break;
            }
            if (!moving) {
                state = PLAYER_STATE_STAND;
                sub = PLAYER_SUBSTATE_NONE;
            }
            break;
        // Eight-way walk: always returns to standing unless something else is chosen.
        case PLAYER_STATE_WALK_EIGHT_WAY:
            if (jump) {
                state = PLAYER_STATE_AIR;
                sub = PLAYER_SUBSTATE_JUMP;
                break;
            }
            if (noFloor) {
                state = PLAYER_STATE_AIR;
                sub = PLAYER_SUBSTATE_FALL;
                break;
            }
            if (aim) {
                target = ChooseNearbyPlayerTarget(self, 0, &self->contextMode);
                if (target != PLAYER_SUBSTATE_NONE) {
                    state = PLAYER_STATE_CONTEXT;
                    sub = target;
                    break;
                }
                if (pad->flags & PAD_BUTTON_CIRCLE) {
                    StartSoundEffect(0x7E, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect7EVolume, 0.0f, 0.0f, 0, 0);
                }
            }
            if (skipStep) {
                state = PLAYER_STATE_BINOCUCOM;
                sub = PLAYER_SUBSTATE_BINOCUCOM_RAISE;
                break;
            }
            state = PLAYER_STATE_STAND;
            sub = PLAYER_SUBSTATE_NONE;
            break;
        // Air: once the move allows it, Circle picks a leap target, Square a jump attack, the
        // Dive key a dive collection; a fresh jump starts a double jump.
        case PLAYER_STATE_AIR: {
            s32 ready = !(sub == PLAYER_SUBSTATE_LEAP_TO_SPIRE || sub == PLAYER_SUBSTATE_LEAP_TO_RAIL || sub == PLAYER_SUBSTATE_LEAP_TO_POINT || sub == PLAYER_SUBSTATE_LEAP_TO_CURVE || sub == PLAYER_SUBSTATE_LEAP_TO_HOOK || sub == PLAYER_SUBSTATE_LEAP_TO_CLIMB || sub == PLAYER_SUBSTATE_DIVE_COLLECTION)
                && (sub != PLAYER_SUBSTATE_BARREL_EXIT || g_gameClock.time - self->subStateStartTime > 0.05f);
            if (ready) {
                if (pad->flags & PAD_BUTTON_CIRCLE) {
                    ClearPadPressedBits(pad, PAD_BUTTON_CIRCLE);
                    SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
                    sub = ChoosePlayerTargetByCost(self, 0);
                    break;
                }
                if ((sub != PLAYER_SUBSTATE_LAUNCHED || self->jumpSpeed != 0.0f) && (pad->flags & PAD_BUTTON_SQUARE)) {
                    SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
                    sub = PLAYER_SUBSTATE_JUMP_ATTACK;
                    ClearPadPressedBits(pad, PAD_BUTTON_SQUARE);
                    break;
                }
            }
            if (ready && modeKey && (GetUsableVaultRewards() & VAULT_REWARD_DIVE_COLLECTION)) {
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
                sub = PLAYER_SUBSTATE_DIVE_COLLECTION;
                break;
            }
            if (jump) {
                sub = PLAYER_SUBSTATE_JUMP;
                if (GetUsableVaultRewards() & VAULT_REWARD_PERPETUAL_SLOW) {
                    break;
                }
                if (!(pad->buttons & PAD_BUTTON_TRIANGLE)) {
                    self->slowDownHeld = 0;
                }
                break;
            }
            if (falling) {
                sub = PLAYER_SUBSTATE_DOUBLE_JUMP;
            }
            break;
        }
        // Swing or climb: X jumps off.
        case PLAYER_STATE_SWING:
        case PLAYER_STATE_CLIMB:
            if (jump) {
                state = PLAYER_STATE_AIR;
                sub = PLAYER_SUBSTATE_JUMP;
                self->jumpKind = 1;
            }
            break;
        // Context move: X leaves the barrel, rail or spire; releasing Circle ends the move.
        case PLAYER_STATE_CONTEXT:
            if (self->contextMode == PLAYER_CONTEXT_MODE_BARREL) {
                if (jump) {
                    state = PLAYER_STATE_AIR;
                    sub = PLAYER_SUBSTATE_BARREL_EXIT;
                }
                break;
            }
            if (jump) {
                state = PLAYER_STATE_AIR;
                sub = PLAYER_SUBSTATE_JUMP;
                break;
            }
            if (self->contextMode == PLAYER_CONTEXT_MODE_RAIL || self->contextMode == PLAYER_CONTEXT_MODE_SPIRE) {
                break;
            }
            if (modeKey && (GetUsableVaultRewards() & VAULT_REWARD_DIVE)) {
                state = PLAYER_STATE_DIVE;
                sub = PLAYER_SUBSTATE_DIVE;
                break;
            }
            if (noFloor) {
                state = PLAYER_STATE_AIR;
                sub = PLAYER_SUBSTATE_FALL;
                break;
            }
            if (pad->buttons & PAD_BUTTON_CIRCLE) {
                break;
            }
            if (g_padSelectFlags & 1) {
                break;
            }
            state = ChoosePlayerNextState(self);
            sub = PLAYER_SUBSTATE_NONE;
            break;
        case PLAYER_STATE_LEDGE_HANG:
            if (jump) {
                state = PLAYER_STATE_AIR;
                sub = PLAYER_SUBSTATE_JUMP;
                self->jumpKind = 4;
            }
            break;
        // Binocucom: look once raised, lower when the caption ends or is skipped, then stand.
        case PLAYER_STATE_BINOCUCOM:
            if (skipStep) {
                if (self->subState == PLAYER_SUBSTATE_BINOCUCOM_LOOK) {
                    sub = PLAYER_SUBSTATE_BINOCUCOM_LOWER;
                    PopStackElement(&g_elementStack);
                    break;
                }
            } else if (self->subState == PLAYER_SUBSTATE_BINOCUCOM_LOOK) {
                BinocucomScreen* box = &g_binocucomScreen;
                if (box->state == BINOCUCOM_STATE_OFF || (box->state == BINOCUCOM_STATE_CONVERSATION && box->sequence != 0 && ((StepSequence*)box->sequence)->state == 4)) {
                    sub = PLAYER_SUBSTATE_BINOCUCOM_LOWER;
                    break;
                }
            }
            if (self->subState == PLAYER_SUBSTATE_BINOCUCOM_RAISE && self->binocucomRaiseAnim == 0 && g_gameClock.time - self->subStateStartTime >= 0.5f) {
                sub = PLAYER_SUBSTATE_BINOCUCOM_LOOK;
                break;
            }
            if (self->subState == PLAYER_SUBSTATE_BINOCUCOM_LOWER && self->binocucomLowerAnim == 0 && g_gameClock.time - self->subStateStartTime >= 0.25f) {
                state = PLAYER_STATE_STAND;
                sub = PLAYER_SUBSTATE_NONE;
            }
            break;
        // Roll: ends when Triangle is released after the minimum roll time; steers by the stick.
        case PLAYER_STATE_ROLL:
            if (!(pad->buttons & PAD_BUTTON_TRIANGLE) && g_gameClock.time - self->stateStartTime > g_rollMinDuration) {
                sub = PLAYER_SUBSTATE_ROLL_END;
                break;
            }
            self->heading = self->stickHeading;
            break;
        case PLAYER_STATE_DECOY:
        case PLAYER_STATE_STUN:
        case PLAYER_STATE_MINE:
            if (noFloor) {
                state = PLAYER_STATE_AIR;
                sub = PLAYER_SUBSTATE_FALL;
            }
            break;
        }
        if (state == self->state && sub == self->subState) {
            break;
        }
        SetPlayerState(self, state, sub);
        skipStep = 0;
        jump = 0;
        falling = 0;
    }
    // Run the chosen state's own control for this frame.
    HandlePlayerSquareButton(self, pad);
    switch (self->state) {
    case PLAYER_STATE_WALK_EIGHT_WAY:
        SetPlayerVelocityFromHeading(self, self->eightWaySlots, self->eightWayBlend, self->stickHeading, self->stickLevel);
        break;
    case PLAYER_STATE_RUN:
        SetPlayerBlendWeights(self->stickHeading, self->stickLevel, self, self->sixWayItems, self->sixWayBlend);
        break;
    case PLAYER_STATE_HURT:
    case PLAYER_STATE_DIVE: {
        self->headingVelocity = g_zeroVector;
        PlayerNoticePlayer* animPlayer = (PlayerNoticePlayer*)self->stateAnimPlayer;
        if (animPlayer != 0) {
            AnimationTrack* track = animPlayer->anim->movedTrack;
            if (track != 0) {
                PositionCurve* curve = track->pos;
                if (curve != 0) {
                    Vec4 velocity;
                    curve->vt->eval(curve, self, animPlayer->time, animPlayer->speed, 0, 0, &velocity);
                    Vu0::Q(self->headingVelocity) = Vu0::MulX(Vu0::Q(velocity), Vu0::Scalar(-1.0f));
                }
            }
        }
        break;
    }
    case PLAYER_STATE_SWING:
        ControlPlayerOnLinkedObject(self, pad);
        break;
    case PLAYER_STATE_CLIMB:
        ControlPlayerOnPath(self, (PathPad*)pad);
        break;
    case PLAYER_STATE_AIR:
        ControlPlayerInAir(self, pad);
        break;
    case PLAYER_STATE_CONTEXT:
        ControlPlayerOnTarget(self, pad);
        break;
    case PLAYER_STATE_STAND:
    case PLAYER_STATE_MINE:
        break;
    }
    ApplyPlayerAttackHits(self);
}

struct ContactedObject;
struct ContactedObjectDescriptor {
    u8 pad00[0x12C];
    s32 (*prepareHit)(ContactedObject* self, BodyContact* contact, HitRequest* msg); // 0x12C: slot 71 (ColliderDescriptor::prepareHit)
    u8 pad130[0x140 - 0x130];
    void (*applyHit)(ContactedObject* self, HitRequest* msg); // 0x140: slot 76 (SwitchedColliderDescriptor::applyHit)
    u8 pad144[0x160 - 0x144];
    void (*buildHeadingMatrix)(ContactedObject* self); // 0x160: slot 84 (TurningColliderDescriptor's buildHeadingMatrix)
};

struct ContactedObject {
    ContactedObjectDescriptor* desc;
    u8 pad04[0x18 - 0x04];
    ContactedObject* parent;     // 0x18
    u8 pad1C[0x4E0 - 0x1C];
    s32 partMode;                   // 0x4E0: Collider::partMode: the parents are walked to the first set; 1 or 4 takes the hit
};

// Which end of the contact the object is: 0 when it is end 0's body, else 1.
static inline s32 ContactEndOf(BodyContact* contact, void* obj)
{
    return contact->end[0].body != obj;
}

// How far through its clip the state's animation is (0 to 1), read g_phaseTimeOffset ahead.
static inline f32 StateAnimationPhase(Player* self)
{
    AnimationPlayer* anim = (AnimationPlayer*)self->stateAnimPlayer;
    return WrapModulo((anim->time + g_phaseTimeOffset * anim->speed) / anim->anim->length, 1.0f);
}

// The player's per-frame update: the turning collider's, pending state requests, the
// animation-driven case and the per-state update (blend weights and phase sounds, the ledge hold,
// facing the host or camera). In aim mode 0 it tests the bounds points against the bound object or
// curve; it also hands queued contacts to their owners and runs the spin and target upkeep.
void UpdatePlayer(Player* self, f32 dt)
{
    UpdateTurningCollider(self, dt);
    ApplyPendingPlayerStateRequest(self);
    if (HasAnimationDrivenAttachment(self) != 0) {
        UpdatePlayerWhileAnimationDriven(self);
    }
    if (self->pulseActive != 0 && self->state != PLAYER_STATE_HURT && self->pulseFadeDuration < g_gameClock.time - self->pulseFadeStart) {
        self->pulseActive = 0;
    }
    // The state's own update: footstep sounds at the run and walk clips' phase marks, the
    // ledge hold, facing the key host or the camera, and the roll's end.
    switch (self->state) {
    case PLAYER_STATE_RUN:
        UpdateSixEntryBlendWeights(self, self->sixWayItems, self->sixWayBlend, self->stateAnimPlayer);
        {
            f32 phase = StateAnimationPhase(self);
            PlayPhaseCrossingSound(self, (f32*)&self->phaseSoundStates[0], phase);
        }
        break;
    case PLAYER_STATE_WALK_EIGHT_WAY:
        UpdateEightEntryBlendWeights(self, self->eightWaySlots, self->eightWayBlend);
        {
            f32 phase = StateAnimationPhase(self);
            PlayPhaseCrossingSound(self, (f32*)&self->phaseSoundStates[1], phase);
        }
        break;
    case PLAYER_STATE_AIR:
        UpdatePlayerInAir(self);
        break;
    case PLAYER_STATE_STAND:
        UpdatePlayerStanding(self);
        break;
    case PLAYER_STATE_CONTEXT:
        UpdatePlayerTargetPhase(self);
        break;
    case PLAYER_STATE_LEDGE_HANG: {
        Vec4 ledgePoint;
        Vu0::Q(self->ledgeSlack) = ApproachPointWithRamp(Vu0::Q(self->ledgeSlack), Vu0::Q(g_zeroVector), dt, (RampProfile*)g_positionApproachRamp, 0);
        TransformPointBetweenFrames((PlacedObject*)self->ledgeCollider, 0, (Vec4*)self->ledgeLocalPoint, &ledgePoint);
        if (ComputeLedgeOffsetForContact(self, (Collider*)self->ledgeCollider, &ledgePoint, self->ledgeKind, (void*)self->ledgeKey, &self->ledgeOffset) == 0) {
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
            break;
        }
        self->heading = ArctangentOfRatio(-self->ledgeOffset.y, -self->ledgeOffset.x);
        break;
    }
    case PLAYER_STATE_KEY_SCENE: {
        Vec4 toFocus;
        if (self->walkerHost != 0) {
            Vu0::Q(toFocus) = Vu0::Sub(Vu0::Q(((Player*)self->walkerHost)->worldPos), Vu0::Q(g_player->worldPos));
        } else {
            Vu0::Q(toFocus) = Vu0::Sub(Vu0::Q(g_camera->position), Vu0::Q(g_player->worldPos));
        }
        self->heading = ArctangentOfRatio(toFocus.y, toFocus.x);
        break;
    }
    case PLAYER_STATE_HURT:
        UpdatePlayerHurt(self);
        break;
    case PLAYER_STATE_BINOCUCOM:
        self->heading = *(f32*)&g_camera->targetController.value;
        break;
    // Roll: stop when upright and barely spinning; land from an airborne roll.
    case PLAYER_STATE_ROLL:
        if (self->subState == PLAYER_SUBSTATE_ROLL_END) {
            if (g_uprightThreshold < self->rot.r[2].z) {
                s32 slow = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(self->angularVelocity), Vu0::Q(self->angularVelocity)))) < g_rollEndSpinThreshold[0];
                if (slow) {
                    SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
                }
            }
        } else if (self->subState == PLAYER_SUBSTATE_ROLL_AIRBORNE) {
            if (self->groundContact != 0) {
                SetPlayerState(self, PLAYER_STATE_ROLL, PLAYER_SUBSTATE_ROLL);
            }
        }
        break;
    }
    UpdatePlayerAimTarget(self);
    ((ContactedObject*)self)->desc->buildHeadingMatrix((ContactedObject*)self);
    ReleaseFarPlayerLinks(self);
    NotifyPlayerGroundObject(self);
    ClearRootTries(self);
    // Cane reaching out: catch the hook when the cane's sweep passes near it, or grab the
    // climbing path when the sweep crosses it.
    if (self->caneMode == PLAYER_CANE_MODE_REACH) {
        Vec4 point;
        Vec4 pts[3];
        Vec4 dirs[3];
        Vec4 closest;
        f32 along;
        f32 dist;
        f32 gap;
        if (self->boundObject != 0) {
            GetObjectWorldPosition(self->boundObject, &point);
            for (s32 i = 1; i < self->boundsPointCount; i++) {
                MeasurePointToSegment(&point, &self->boundsPoints[i - 1], &self->boundsPoints[i], &along, &dist);
                if (dist < self->aimTarget->radius + self->boundsRadius) {
                    SetPlayerState(self, PLAYER_STATE_SWING, PLAYER_SUBSTATE_SWING);
                    break;
                }
            }
        } else if (self->aimCurve != 0) {
            s32 i;
            for (i = 0; i < self->boundsPointCount; i++) {
                TransformPointBetweenFrames(0, (PlacedObject*)self->aimCurve->parent, &self->boundsPoints[i], &pts[i]);
                PathCurve* curve = self->aimCurve->curve;
                if (curve->vt->findNearestNearLength != 0) {
                    curve->vt->findNearestNearLength(curve, self->aimCurvePos, &pts[i], 0, &dirs[i], 0, 0, 0);
                }
            }
            for (i = 1; i < self->boundsPointCount; i++) {
                FindClosestPointsOnSegments(&pts[i - 1], &pts[i], &dirs[i - 1], &dirs[i], &point.x, &gap, &closest); // point.x, y: the two segment parameters (a separate f32[2] changes the frame)
                if (gap < self->boundsRadius) {
                    SetPlayerState(self, PLAYER_STATE_CLIMB, PLAYER_SUBSTATE_CLIMB_GRAB);
                    break;
                }
            }
        }
    }
    // Contacts queued against hitting parts (part mode 1 or 4) knock Sly back.
    if (*(BodyContact**)self->contactChainHead != 0) {
        for (BodyContact* contact = *(BodyContact**)self->contactChainHead; contact != 0; contact = contact->next) {
            ContactedObject* part = (ContactedObject*)contact->end[1 - ContactEndOf(contact, self)].part;
            while (part != 0 && part->partMode == 0) {
                part = part->parent;
            }
            if (part != 0 && (part->partMode == 1 || part->partMode == 4)) {
                HitRequest msg;
                InitHitRequest(&msg, HIT_KIND_KNOCKBACK, part);
                for (; part != 0; part = part->parent) {
                    if (part->desc->prepareHit(part, contact, &msg) != 0) {
                        break;
                    }
                }
                ((ContactedObject*)self)->desc->applyHit((ContactedObject*)self, &msg);
            }
        }
        FreePooledContactChain((World*)self->world, *(BodyContact**)self->contactChainHead);
        *(BodyContact**)self->contactChainHead = 0;
    }
    UpdatePlayerSpin(self);
    PosePlayerTargetPart(self);
    RecordPlayerTargetMemo(self);
    RunPlayerQueuedActivations(self);
}

// The update used while an attached object drives the player's animation: leaves state 3 for state
// 2 and puts state 0xD in its sub-state 0x38, clears the aim mode and, in the other states except
// 2, 3 and 13 to 16, takes heading and speed from ComputeObjectSteeringHeading and switches to
// state 0 or 1 by whether the speed is positive (states 4 and 12 only zero the heading velocity).
void UpdatePlayerWhileAnimationDriven(Player* self)
{
    switch (self->state) {
    case PLAYER_STATE_SWING:
        SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
        break;
    case PLAYER_STATE_ROLL:
        SetPlayerState(self, PLAYER_STATE_ROLL, PLAYER_SUBSTATE_ROLL_END);
        break;
    }
    s32 state = self->state;
    SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
    switch (state) {
    // Moves that carry on by themselves.
    case PLAYER_STATE_AIR:
    case PLAYER_STATE_SWING:
    case PLAYER_STATE_ROLL:
    case PLAYER_STATE_DECOY:
    case PLAYER_STATE_STUN:
    case PLAYER_STATE_MINE:
        break;
    // Held in place.
    case PLAYER_STATE_HURT:
    case PLAYER_STATE_BINOCUCOM:
        Vu0::Q(self->headingVelocity) = Vu0::Zero();
        break;
    // Otherwise steer as the attached object leads: run while it moves, stand when it stops.
    default: {
        f32 heading;
        f32 speed;
        state = PLAYER_STATE_STAND;
        ComputeObjectSteeringHeading(g_gameClock.dt, self->heading, self, 0, 0, &heading, 0, &speed);
        if (speed > 0.0f) {
            state = PLAYER_STATE_RUN;
        }
        self->heading = heading;
        Vu0::Q(self->headingVelocity) = Vu0::FromFloats(-speed, 0.0f, 0.0f);
        SetPlayerState(self, state, PLAYER_SUBSTATE_NONE);
    }
    }
}

// Picks the animation node for the player's state and makes the turning collider follow its mesh:
// state 6 by target mode, state 4 by sub-state (falling back along the g_stateFallbackChain chain when a node
// is missing), state 2 sub-states 0xC and 0xD the special node, other states their own node, and
// node 0 when the choice is empty. State 0xD changes nothing.
void SelectPlayerStateAnimation(Player* self)
{
    void* node;
    switch (self->state) {
    case PLAYER_STATE_CONTEXT: {
        s32 mode = self->contextMode;
        if ((mode == PLAYER_CONTEXT_MODE_SNEAK && self->subState == PLAYER_SUBSTATE_CONTEXT_ENTER) || mode == PLAYER_CONTEXT_MODE_VAULT) {
            node = self->specialNode;
        } else {
            node = self->contextModeNodes[mode];
        }
        break;
    }
    case PLAYER_STATE_HURT: {
        // A hurt sub-state without its own node uses the next one along the fallback chain
        // (indexed from the first hurt sub-state) that has one.
        s32 sub = self->subState;
        if (sub != PLAYER_SUBSTATE_NONE) {
            node = self->subStateNodes[sub];
            if (node == 0) {
                do {
                    s32 fallback = g_stateFallbackChain[sub - PLAYER_SUBSTATE_HURT_RECOVER];
                    if (fallback == -1) {
                        break;
                    }
                    node = self->subStateNodes[fallback];
                    sub = fallback;
                } while (node == 0);
            }
        }
        break;
    }
    case PLAYER_STATE_AIR: {
        // The leaps to a curve or a point use the special node; the rest of the air its own.
        s32 sub = self->subState;
        if (sub <= PLAYER_SUBSTATE_LEAP_TO_POINT) {
            if (sub >= PLAYER_SUBSTATE_LEAP_TO_CURVE) {
                node = self->specialNode;
                break;
            }
        }
    }
    // fall through
    default:
        node = self->stateNodes[self->state];
        break;
    case PLAYER_STATE_ROLL:
        return;
    }
    if (node == 0) {
        node = self->stateNodes[PLAYER_STATE_STAND];
    }
    SetTurningColliderFollowedMesh(self, (Collider*)node, 0);
}

// The part layers SetPlayerPartLayers takes, and the Attachment::positionMode of a part that is on
// or off.
#define PLAYER_PART_LAYER_RIG 1
#define PLAYER_PART_LAYER_FEET 2
#define PART_POSITION_MODE_ON 9
#define PART_POSITION_MODE_OFF -1

// Sets which of the player's parts are drawn: PLAYER_PART_LAYER_RIG selects the three rig parts and
// PLAYER_PART_LAYER_FEET the two foot parts, then tells the five objects to choose their active
// attachments again.
void SetPlayerPartLayers(Player* self, s32 flags)
{
    if (self->rigAttachment != 0) {
        s32 rigOn = flags & PLAYER_PART_LAYER_RIG;
        ((Attachment*)self->rigAttachment)->positionMode = rigOn ? PART_POSITION_MODE_ON : PART_POSITION_MODE_OFF;
        ((Attachment*)self->armAttachmentA)->positionMode = rigOn ? PART_POSITION_MODE_ON : PART_POSITION_MODE_OFF;
        ((Attachment*)self->armAttachmentB)->positionMode = rigOn ? PART_POSITION_MODE_ON : PART_POSITION_MODE_OFF;
        s32 footOn = flags & PLAYER_PART_LAYER_FEET;
        ((Attachment*)self->footPartA)->positionMode = footOn ? PART_POSITION_MODE_ON : PART_POSITION_MODE_OFF;
        ((Attachment*)self->footPartB)->positionMode = footOn ? PART_POSITION_MODE_ON : PART_POSITION_MODE_OFF;
        PlacedObject* part = self->rigObject;
        part->desc02()->chooseActiveAttachments(part);
        part = (PlacedObject*)self->armPartA;
        part->desc02()->chooseActiveAttachments(part);
        part = (PlacedObject*)self->armPartB;
        part->desc02()->chooseActiveAttachments(part);
        part = (PlacedObject*)self->linkPartA;
        part->desc02()->chooseActiveAttachments(part);
        part = (PlacedObject*)self->linkPartB;
        part->desc02()->chooseActiveAttachments(part);
    }
}

// The argument id CreateAnimationPlayer binds the held object to.
#define ANIM_ARG_HELD_OBJECT 0x61

// An animation argument CreateAnimationPlayer takes: the held object as argument ANIM_ARG_HELD_OBJECT.
struct AnimationArgument {
    s32 id;
    void* value;
};

// Stops the state's animation player, or destroys its state walker.
static inline void StopPlayerAnimation(Player* self)
{
    if (self->stateAnimPlayer != 0) {
        StopAnimationPlayer((AnimationPlayer*)self->stateAnimPlayer);
        self->stateAnimPlayer = 0;
    } else if (self->stateWalker != 0) {
        DestroyStateWalker((StateWalker*)self->stateWalker);
        self->stateWalker = 0;
    }
}

// The script events an object gets as the player takes hold of it and lets go of it (hooks,
// climbing paths, spires, rails) [inference: from where SetPlayerState sends them].
#define SCRIPT_EVENT_GRABBED 2
#define SCRIPT_EVENT_RELEASED 3

// TransformObject::swingFacing: the way the player faces as he catches a hook.
enum SwingFacing {
    SWING_FACING_BY_STICK = 0,  // the hook's way or the opposite, whichever is nearer the stick
    SWING_FACING_FORWARD = 1,
    SWING_FACING_REVERSED = 2,
};

// The collider flag set while rolling [inference: its meaning; set and cleared with the Roll state].
#define COLLIDER_FLAG_ROLLING ((u64)1 << 40)

// A 16-byte vector in memory as a Vu0::Vec to store to: a structure's store, which the scheduler
// keeps apart from a global scalar's load (docs/TOOLCHAIN.md, "Alias classes in the schedule").
template <class T>
static inline Vu0::Vec& AsStoredVec(T& v)
{
    return *(Vu0::Vec*)&v;
}

// v made unit length, or fallback when shorter than 0.0001, the fallback in the first arm
// (as player_path.cpp's).
static inline Vu0::Vec NormalizeOrFallback(Vu0::Vec v, Vu0::Vec fallback)
{
    u128 len = Vu0::Length(v.q);
    Vu0::Vec result;
    if (Vu0::ToFloatMoved(len) < 0.0001f) {
        result = fallback;
    } else {
        result.q = Vu0::DivX(v.q, len);
    }
    return result;
}

// v held between lo and hi.
static inline f32 ClampPathPosition(f32 v, f32 lo, f32 hi)
{
    f32 clamped;
    if (v < lo) {
        clamped = lo;
    } else if (hi < v) {
        clamped = hi;
    } else {
        clamped = v;
    }
    return clamped;
}

// v made unit length in place, or set to fallback when shorter than 0.0001; its length.
static inline Vu0::Vec NormalizeVecInPlace(Vec4& v, const Vec4& fallback)
{
    Vu0::Vec value = Vu0::Vec::Of(v);
    Vu0::Vec len = Vu0::Length(value);
    if (Vu0::ToFloat(len) < 0.0001f) {
        v = fallback;
    } else {
        Vu0::Set(v, Vu0::DivX(value, len).q);
    }
    return len;
}

// Sets how the player's own pose source places him (4 while a leap carries him to its target,
// -1 to let go) and has him choose his attachments again.
static inline void SetSelfPoseMode(Player* self, s32 mode)
{
    ((Attachment*)self->selfPoseSource)->positionMode = mode;
    self->desc02()->chooseActiveAttachments(self);
}

// Lets the arm and the cane go from their hook snapshot poses (-1).
static inline void ReleaseHookPoses(Player* self)
{
    self->snapshotPoseFirst->positionMode = -1;
    self->snapshotPoseFirst->rotationMode = -1;
    self->armPartB->desc02()->chooseActiveAttachments(self->armPartB);
    self->snapshotPoseSecond->rotationMode = -1;
    self->cane->desc02()->chooseActiveAttachments(self->cane);
}
// Holds the arm and the cane on their hook snapshot poses (2).
static inline void HoldHookPoses(Player* self)
{
    self->snapshotPoseFirst->positionMode = 2;
    self->snapshotPoseFirst->rotationMode = 2;
    self->armPartB->desc02()->chooseActiveAttachments(self->armPartB);
    self->snapshotPoseSecond->rotationMode = 2;
    self->cane->desc02()->chooseActiveAttachments(self->cane);
}

// Takes hold of the hook, path, spire or rail in a field of the player: tells its script and
// listens to it (the field read again after the script ran).
template <class T>
static inline void ListenToGrabbedObject(Player* self, T*& slot)
{
    TriggerScriptEvent(slot, SCRIPT_EVENT_GRABBED, 0, 0);
    T* object = slot;
    object->desc->addListener(object, self);
}

// Lets go of one: tells its script and stops listening to it.
template <class T>
static inline void StopListeningToGrabbedObject(Player* self, T*& slot)
{
    TriggerScriptEvent(slot, SCRIPT_EVENT_RELEASED, 0, 0);
    T* object = slot;
    object->desc->removeListener(object, self);
}

// Takes an object out of the world, if there is one.
static inline void RemoveFromParentIfAny(BaseObject* object)
{
    if (object != 0) {
        object->desc->removeFromParent(object);
    }
}

// Lets go of the held part: forgets it and gives it back its contact pairs.
static inline void DropHeldPart(Player* self)
{
    Collider* held = self->heldObject;
    self->heldObject = 0;
    InitContactPairFlags(held->world, held);
}

// Turns the player to face the camera.
static inline void FaceCamera(Player* self)
{
    Vec4 toCamera;
    Vu0::Q(toCamera) = Vu0::Sub(Vu0::Q(g_camera->position), Vu0::Q(self->worldPos));
    self->heading = ArctangentOfRatio(toCamera.y, toCamera.x);
}

// The sounds SetPlayerState starts itself [inference: named from where it starts them].
enum PlayerSound {
    PLAYER_SOUND_JUMP_ATTACK = 0xA,
    PLAYER_SOUND_DIVE = 0xE,
    PLAYER_SOUND_LAND = 0x49,
    PLAYER_SOUND_BARREL_ENTER = 0x4D,
    PLAYER_SOUND_BARREL_EXIT = 0x4E,
    PLAYER_SOUND_JUMP = 0x4F,
    PLAYER_SOUND_LEAP = 0x50,           // the boosted leap up to a spire or a rail
    PLAYER_SOUND_LEDGE_GRAB = 0x59,
    PLAYER_SOUND_CIRCLE_REFUSED = 0x7E, // a Circle press with nothing to do, or invisibility under alert
    PLAYER_SOUND_CIRCLE_MOVE = 0x94,    // a sneak or invisibility starting unseen
};

// The marker in a jump clip where its fall begins: a fall that does not follow the jump's rise
// starts its clip there.
#define JUMP_CLIP_MARKER_FALL 0x134

// A sneak with no on/off object of its target's own drives the player's: reset and put under the
// target's parent (the target read from its field again after the reset).
template <class T>
static inline void TakeOwnSneakOnOffObject(Player* self, T*& target)
{
    self->forcedOnOffObject = self->ownOnOffObject;
    ResetPlayerOnOffObject(self);
    OnOffObject* onOff = self->forcedOnOffObject;
    onOff->desc->reparent(onOff, target->parent);
}

// The class of a target vector (path_curve_object.h): one that tosses the player turns him along
// his flight.
#define CLASS_TARGET_VECTOR 0x70

// Changes the player's state and sub-state (nothing happens if both are unchanged): runs the
// cleanup for leaving the old ones, then the set-up for the new ones, which picks the animation or
// state graph, sound, part layers and aim mode. It stores them with the time, selects the state's
// animation node and replaces the playing animation.
void SetPlayerState(Player* self, s32 state, s32 sub)
{
    void* walkerGraph;
    s32 entrySound = -1;
    f32 animStart = 0.0f;
    void* stateAnim = 0;
    f32 animSpeed = 1.0f;
    s32 animFlags = 1;
    s32 partLayers = 0;
    s32 walkerEntry = -1;
    s32 keepPlaying = 0;
    walkerGraph = 0;

    if (self->state == state && self->subState == sub) {
        return;
    }
    self->pendingFlags &= ~PLAYER_PENDING_STATE;
    // Leaving the old state: undo what it set up.
    if (self->state != state) {
        switch (self->state) {
        // Landing: the landing sound, the landing listener of what he lands on, and the cane
        // put away unless he catches a hook or a path.
        case PLAYER_STATE_AIR: {
            self->penalizedTarget = 0;
            if (state != PLAYER_STATE_SWING && state != PLAYER_STATE_CLIMB) {
                StartSoundEffect(PLAYER_SOUND_LAND, 0, self, 0, 1000.0f, 500.0f, 0.7f, 0.0f, 0.0f, 0, 0);
            }
            self->jumpKind = PLAYER_JUMP_KIND_NONE;
            if (self->caneMode == PLAYER_CANE_MODE_REACH && state != PLAYER_STATE_CLIMB && state != PLAYER_STATE_SWING) {
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            }
            if (self->containingCollider == 0) {
                MemberObject* listener = 0;
                switch (state) {
                case PLAYER_STATE_CONTEXT:
                    switch (self->contextMode) {
                    case PLAYER_CONTEXT_MODE_RAIL:
                    case PLAYER_CONTEXT_MODE_SPIRE:
                        listener = self->perchLandingListener;
                        break;
                    case PLAYER_CONTEXT_MODE_SNEAK:
                    case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
                    case PLAYER_CONTEXT_MODE_INVISIBLE:
                    case PLAYER_CONTEXT_MODE_REACH:
                    case PLAYER_CONTEXT_MODE_VAULT:
                        listener = self->landingListener;
                        break;
                    }
                    break;
                case PLAYER_STATE_STAND:
                case PLAYER_STATE_RUN:
                case PLAYER_STATE_WALK_EIGHT_WAY:
                case PLAYER_STATE_KEY_SCENE:
                case PLAYER_STATE_DIVE:
                case PLAYER_STATE_BINOCUCOM:
                    listener = self->landingListener;
                    break;
                }
                if (listener != 0) {
                    SendEmptyMessage(listener);
                }
            }
            if (!(GetUsableVaultRewards() & VAULT_REWARD_PERPETUAL_SLOW)) {
                self->slowDownHeld = 0;
            }
            break;
        }
        // Out of the eight-way walk: the blend's half is chosen afresh next time.
        case PLAYER_STATE_WALK_EIGHT_WAY:
            self->eightWayHalf = -1;
            break;
        // Off a hook: remember it (so a leap does not pick it again at once), stop listening
        // to it and release the arm and cane poses.
        case PLAYER_STATE_SWING: {
            if (state == PLAYER_STATE_AIR) {
                self->penalizedTarget = self->boundObject;
            }
            StopListeningToGrabbedObject(self, self->boundObject);
            self->previousBoundObject = self->boundObject;
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            ReleaseHookPoses(self);
            SetTurningColliderLinkFlag(self, 1);
            if (self->linkSystem != 0) {
                ColliderAttachment* link = (ColliderAttachment*)self->linkSystem;
                RemoveColliderAttachment(link->target, link);
                // Read again: retail reloads it after the call.
                ReleaseAttachRecords(self->world, (ColliderAttachment*)self->linkSystem);
                self->linkSystem = 0;
            }
            ResetTrailRing(&self->trail);
            break;
        }
        // Off a climbing path: remember where, and play the release clip when jumping off.
        case PLAYER_STATE_CLIMB: {
            if (state == PLAYER_STATE_AIR) {
                self->penalizedTarget = self->aimCurve;
            }
            StopListeningToGrabbedObject(self, self->aimCurve);
            SetFlaggedLinkContactMask(self, self->aimCurve, 0);
            self->previousAimCurve = self->aimCurve;
            self->previousAimCurvePos = self->aimCurvePos;
            s32 aim = PLAYER_CANE_MODE_NONE;
            if (state == PLAYER_STATE_AIR && self->climbReleaseAnim != 0) {
                aim = PLAYER_CANE_MODE_CLIMB_RELEASE;
            }
            SetPlayerCaneMode(self, aim);
            Vu0::Q(self->poseOffset) = Vu0::Sub(Vu0::Q(self->focusPoint), Vu0::Q(self->pos));
            self->poseOffset.z = 0.0f;
            ResetTrailRing(&self->trail);
            break;
        }
        // Off a ledge: stop touching the ledge's collider.
        case PLAYER_STATE_LEDGE_HANG:
            SetFlaggedLinkContactMask(self, (BaseObject*)self->ledgeCollider, 0);
            self->ledgeCollider = 0;
            break;
        // Out of a hurt: the tail chains hang normally again, pickups can be reached, and the pulse fades.
        case PLAYER_STATE_HURT:
            self->f23DC = -1;
            if (self->tailChain != 0) {
                self->tailChain->gravity = g_zeroVector;
            }
            if (self->secondChain != 0) {
                self->secondChain->gravity = g_zeroVector;
            }
            self->data.pickupReachActive = 1;
            ResetTrailRing(&self->trail);
            self->pulseFadeStart = g_gameClock.time;
            break;
        // Out of a context move: undo the move's own set-up, then clear the targets.
        case PLAYER_STATE_CONTEXT: {
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_BARREL:
                StopPlayerAnimation(self);
                StartSoundEffect(PLAYER_SOUND_BARREL_EXIT, 0, self, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
                SetPartHeldByPlayer(self->heldObject, 0);
                break;
            case PLAYER_CONTEXT_MODE_SPIRE:
                StopListeningToGrabbedObject(self, self->targetNode);
                SetFlaggedLinkContactMask(self, self->targetNode, 0);
                self->heldObject = 0;
                break;
            case PLAYER_CONTEXT_MODE_RAIL:
                StopListeningToGrabbedObject(self, self->targetTrack);
                SetFlaggedLinkContactMask(self, self->targetTrack, 0);
                self->heldObject = 0;
                break;
            case PLAYER_CONTEXT_MODE_REACH:
                if (self->caneMode == PLAYER_CANE_MODE_REACH && state != PLAYER_STATE_CLIMB && state != PLAYER_STATE_SWING) {
                    SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
                }
                break;
            case PLAYER_CONTEXT_MODE_VAULT: {
                PlacedObject* object = self->targetSwitch;
                self->heading = WrapAngle(ArctangentOfRatio(object->worldRot.r[0].y, object->worldRot.r[0].x) + 1.0f);
                self->targetSwitch = 0;
                break;
            }
            case PLAYER_CONTEXT_MODE_INVISIBLE:
            default:
                self->heldObject = 0;
                break;
            }
            if (state == PLAYER_STATE_AIR) {
                if (self->targetCurve != 0) {
                    self->penalizedTarget = self->targetCurve;
                } else if (self->targetPoint != 0) {
                    self->penalizedTarget = self->targetPoint;
                } else if (self->targetNode != 0) {
                    self->penalizedTarget = self->targetNode;
                } else if (self->targetTrack != 0) {
                    self->penalizedTarget = self->targetTrack;
                } else {
                    self->penalizedTarget = 0;
                }
            }
            self->eightWayHalf = -1;
            self->contextMode = PLAYER_CONTEXT_MODE_NONE;
            self->targetCurve = 0;
            self->targetPoint = 0;
            self->targetNode = 0;
            self->targetTrack = 0;
            if (self->forcedOnOffObject != 0) {
                SetOnOffObjectForcedState(self->forcedOnOffObject, 0);
                self->forcedOnOffObject = 0;
            }
            self->cameraSpringMode = CAMERA_SPRING_NORMAL;
            if (self->soundLevelEntry != 0) {
                ReleaseSoundLevel((SoundLevelEntry*)(self->soundLevelEntry));
                self->soundLevelEntry = 0;
            }
            BaseObject* object = self->invisibilityObject;
            RemoveFromParentIfAny(object);
            break;
        }
        // Out of a script's hold: anchors and contacts back to normal.
        case PLAYER_STATE_SCRIPTED:
            SetColliderAnchors(self, 0, 0, 3, 0);
            SetColliderTreeContactsDropped(self, 0);
            break;
        // Out of a dive: forget its target and take the dive's attack volume out.
        case PLAYER_STATE_DIVE: {
            BaseObject* object = self->attackVolumes[ATTACK_VOLUME_DIVE];
            self->aimTarget = 0;
            self->boundObject = 0;
            RemoveFromParentIfAny(object);
            break;
        }
        // Binocucom down: give the camera back and close the screen if it is open.
        case PLAYER_STATE_BINOCUCOM:
            RemoveCameraControllers(g_camera, 0xF, 6, &g_camera->targetController, self, 0);
            if (D_00270454 != 0) {
                PopStackElement(&g_elementStack);
            }
            break;
        // Out of a key scene: forget who started it and let the player's mode go.
        case PLAYER_STATE_KEY_SCENE:
            self->walkerHost = 0;
            self->desc05()->setMode(self, 0);
            break;
        // Standing attacks end in their running forms; a recoil just ends.
        case PLAYER_STATE_STAND:
            switch (self->caneMode) {
            case PLAYER_CANE_MODE_ATTACK_A_STANDING:
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_ATTACK_A);
                break;
            case PLAYER_CANE_MODE_ATTACK_B_STANDING:
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_ATTACK_B);
                break;
            case PLAYER_CANE_MODE_RECOIL_A:
            case PLAYER_CANE_MODE_RECOIL_B:
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
                break;
            }
            break;
        case PLAYER_STATE_RUN:
            break;
        // Out of a roll: the normal collider flag, hook and followed mesh again.
        case PLAYER_STATE_ROLL:
            self->colliderFlags &= ~COLLIDER_FLAG_ROLLING;
            self->hook = self->savedHook;
            if (self->stateNodes[PLAYER_STATE_ROLL] != 0) {
                SetTurningColliderFollowedMesh(self, (Collider*)self->stateNodes[PLAYER_STATE_ROLL], 1);
            }
            break;
        }

        // Entering the new state: its state graph entry, part layers and set-up.
        switch (state) {
        // A hard landing after a long fall plays its own entry.
        case PLAYER_STATE_STAND:
            walkerEntry = PLAYER_WALKER_ENTRY_STAND;
            self->edgeEntered = 0;
            walkerGraph = self->stateGraph;
            if (self->state == PLAYER_STATE_AIR) {
                s32 late = self->landHard;
                if (late == -1) {
                    f32 limit = 0.95f;
                    if (self->subState == PLAYER_SUBSTATE_DOUBLE_JUMP) {
                        limit = 1.25f;
                    }
                    late = limit < g_gameClock.time - self->stateStartTime;
                }
                if (late == 1 && FindStateEntryIndex((StateGraph*)walkerGraph, PLAYER_WALKER_ENTRY_LAND_HARD)) {
                    walkerEntry = PLAYER_WALKER_ENTRY_LAND_HARD;
                } else if (FindStateEntryIndex((StateGraph*)walkerGraph, PLAYER_WALKER_ENTRY_LAND)) {
                    walkerEntry = PLAYER_WALKER_ENTRY_LAND;
                }
            }
            partLayers = PLAYER_PART_LAYER_RIG | PLAYER_PART_LAYER_FEET;
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            break;
        // Running and the eight-way walk play their blends.
        case PLAYER_STATE_RUN:
            stateAnim = self->sixWayBlend;
            break;
        case PLAYER_STATE_WALK_EIGHT_WAY:
            stateAnim = self->eightWayBlend;
            break;
        // Into the air: a jump kind if none was given, no double jump yet, no landing decided.
        case PLAYER_STATE_AIR:
            if (self->jumpKind == PLAYER_JUMP_KIND_NONE) {
                self->jumpKind = PLAYER_JUMP_KIND_STANDING;
            }
            self->landHard = -1;
            self->canDoubleJump = 0;
            self->f249C = 3.40282347e+38f;
            break;
        // Onto a hook: the swing blend at its middle, the arm and cane held on the hook, facing
        // the way the hook allows (or the stick picks), and a link to whatever moves the hook.
        case PLAYER_STATE_SWING: {
            self->linkReturnState = -1;
            self->linkTowardRamp = self->linkMoveRamp = 1.0f;
            stateAnim = self->linkBlend;
            self->linkPushTime = g_gameClock.time;
            animStart = 0.5f;
            SetTurningColliderLinkFlag(self, 0);
            animSpeed = 0.0f;
            HoldHookPoses(self);
            Vec4 pos;
            Mat3 rotA;
            Mat3 rotB;
            f32 heading;
            ComputePlayerLinkPose(self, &pos, &rotA, &rotB);
            Vu0::Q(self->linkPoseOffset) = Vu0::Sub(Vu0::Q(self->armPartB->pos), Vu0::Q(pos));
            MultiplyMatrices3x3(&rotA, &self->armPartB->rot, &self->linkArmRotation);
            MultiplyMatrices3x3(&rotB, &self->cane->rot, &self->linkCaneRotation);
            ListenToGrabbedObject(self, self->boundObject);
            GetLinkedObjectHeading(self, &heading);
            f32 back = WrapAngle(heading + 3.14159274f);
            s32 kind = SWING_FACING_FORWARD;
            if (self->boundObject != 0) {
                kind = self->boundObject->swingFacing;
            }
            switch (kind) {
            case SWING_FACING_REVERSED:
                self->heading = back;
                self->linkReversed = 1;
                break;
            case SWING_FACING_FORWARD:
                self->heading = heading;
                self->linkReversed = 0;
                break;
            case SWING_FACING_BY_STICK:
                if (__builtin_fabsf(WrapAngle(heading - self->stickHeading)) < 1.57079637f) {
                    self->heading = heading;
                    self->linkReversed = 0;
                } else {
                    self->heading = back;
                    self->linkReversed = 1;
                }
                break;
            }
            u128 zero = Vu0::Zero();
            entrySound = self->boundObject->grabSound;
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_HOOK);
            for (Collider* collider = (Collider*)self->boundObject->parent; collider != 0; collider = (Collider*)collider->parent) {
                if (collider->desc->flags & 2) {
                    if ((collider->linearAnchorMode != 3 && collider->positionAttachment != 0 && collider->positionAttachment->positionMode == 1) ||
                        (collider->angularAnchorMode != 3 && collider->orientationAttachment != 0 && collider->orientationAttachment->rotationMode == 1)) {
                        ColliderAttachment* attachment = TakeAttachRecord(self->world);
                        attachment->owner = self;
                        attachment->target = collider;
                        AddColliderAttachment(collider, attachment);
                        self->linkSystem = attachment;
                        break;
                    }
                }
            }
            Vu0::Q(self->headingVelocity) = zero;
            PlacePlayerOnLinkedObject(self);
            break;
        }
        // Onto a climbing path: which way up he climbs (fixed, or by the path's slope), his
        // place on it kept off the ends, and the offset of his hands to the path.
        case PLAYER_STATE_CLIMB: {
            ListenToGrabbedObject(self, self->aimCurve);
            SetFlaggedLinkContactMask(self, self->aimCurve, 1);
            self->pathStickSide = -1;
            TargetVector* track = self->aimCurve;
            PathCurve* curve = track->curve;
            s32 turn = track->climbFlip;
            Vec4 pathPoint;
            Vec4 refPoint;
            switch (turn) {
            case 0:
                self->pathFlipped = 0;
                break;
            case 1:
                self->pathFlipped = 1;
                break;
            default: {
                if (curve->vt->sampleAtLength != 0) {
                    curve->vt->sampleAtLength(curve, self->pathPos + g_pathProbeDistance, &pathPoint, 0);
                    if (curve->vt->sampleAtLength != 0) {
                        curve->vt->sampleAtLength(curve, self->pathPos - g_pathProbeDistance, &refPoint, 0);
                    }
                }
                TransformPointBetweenFrames((PlacedObject*)self->aimCurve->parent, 0, &pathPoint, &pathPoint);
                TransformPointBetweenFrames((PlacedObject*)self->aimCurve->parent, 0, &refPoint, &refPoint);
                Vec4 dir;
                *(u128*)&dir = NormalizeOrFallback(Vu0::Sub(Vu0::Vec::Of(pathPoint), Vu0::Vec::Of(refPoint)), Vu0::Vec::Of(g_unitZVector)).q;
                self->pathFlipped = dir.z < -g_steepSlopeThreshold;
                break;
            }
            }
            f32 len = self->aimCurvePos;
            self->pathPos = len;
            if (curve->wrap == 0) {
                if (self->pathFlipped != 0) {
                    self->pathPos = ClampPathPosition(len, curve->lengths[0] + g_pathFinishMargin, curve->lengths[curve->count - 1] - g_pathStartMargin);
                } else {
                    self->pathPos = ClampPathPosition(len, curve->lengths[0] + g_pathStartMargin, curve->lengths[curve->count - 1] - g_pathFinishMargin);
                }
            }
            if (curve->vt->sampleAtLength != 0) {
                curve->vt->sampleAtLength(curve, self->pathPos, &pathPoint, 0);
            }
            TransformPointBetweenFrames((PlacedObject*)self->aimCurve->parent, 0, &pathPoint, &pathPoint);
            TransformPointBetweenFrames(self, 0, &self->climbHandPoint, &refPoint);
            Vu0::Q(self->pathPoseOffset) = Vu0::Sub(Vu0::Q(pathPoint), Vu0::Q(refPoint));
            entrySound = self->aimCurve->grabSound;
            Vu0::Q(self->poseOffset) = Vu0::Sub(Vu0::Q(self->focusPoint), Vu0::Q(pathPoint));
            break;
        }
        // Onto a ledge: the grab clip and the slack between his hands and the ledge point.
        case PLAYER_STATE_LEDGE_HANG: {
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            entrySound = PLAYER_SOUND_LEDGE_GRAB;
            SetFlaggedLinkContactMask(self, (BaseObject*)self->ledgeCollider, 1);
            Vec4 pos;
            Mat3 frame;
            Vec4 minusOne;
            TransformPointBetweenFrames((PlacedObject*)self->ledgeCollider, 0, (Vec4*)self->ledgeLocalPoint, &pos);
            Vu0::Q(minusOne) = Vu0::FromFloat(-1.0f);
            Vu0::Q(frame.r[0]) = Vu0::MulX(Vu0::Q(self->ledgeOffset), Vu0::Q(minusOne));
            BuildPerpendicularPair(&frame.r[0], &frame.r[1], &g_unitZVector, &g_unitZVector);
            Vu0::Q(pos) = Vu0::Sub(Vu0::Q(pos), Vu0::Rotate(frame, Vu0::Q(self->ledgeHandOffset)));
            stateAnim = self->ledgeGrabAnim;
            Vu0::Q(self->ledgeSlack) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(pos));
            self->pathPoseOffset = g_zeroVector;
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            break;
        }
        // Hurt: the tail chains hang under the hurt gravity, motion stops, the cane goes away, no pickups.
        case PLAYER_STATE_HURT:
            if (self->tailChain != 0) {
                self->tailChain->gravity = *(Vec4*)g_hurtChainGravity;
            }
            if (self->secondChain != 0) {
                self->secondChain->gravity = *(Vec4*)g_hurtChainGravity;
            }
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            self->data.pickupReachActive = 0;
            self->pulseFadeStart = 3.40282347e+38f;
            break;
        // Into a Circle move: its own set-up, and the world's sound turned down in a barrel, at the vault, sneaking or invisible.
        case PLAYER_STATE_CONTEXT: {
            s32 loud = 0;
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_BARREL:
                StopPlayerAnimation(self);
                StartSoundEffect(PLAYER_SOUND_BARREL_ENTER, 0, self, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
                loud = 1;
                SetPartHeldByPlayer(self->heldObject, 1);
                break;
            case PLAYER_CONTEXT_MODE_SPIRE:
                ListenToGrabbedObject(self, self->targetNode);
                SetFlaggedLinkContactMask(self, self->targetNode, 1);
                partLayers = PLAYER_PART_LAYER_RIG;
                break;
            case PLAYER_CONTEXT_MODE_RAIL: {
                Rail* track = self->targetTrack;
                partLayers = PLAYER_PART_LAYER_RIG;
                ListenToGrabbedObject(self, track);
                SetFlaggedLinkContactMask(self, track, 1);
                self->pathStickSide = -1;
                Vec4 dir;
                Vec4 tan;
                PathCurve* curve = track->curve;
                if (curve->vt->sampleAtTime != 0) {
                    curve->vt->sampleAtTime(curve, self->trackPos, 0, &tan);
                }
                TransformDirectionBetweenFrames((PlacedObject*)track->parent, 0, &tan, &dir);
                dir.z = 0.0f;
                AsStoredVec(dir) = NormalizeOrFallback(Vu0::Vec::Of(dir), Vu0::Vec::Of(g_unitXVector));
                s32 back = 1;
                if (!(Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(dir), Vu0::Q(self->worldRot.r[0]))) < g_railReverseFacingDot)) {
                    back = 0;
                }
                self->trackReversed = back;
                break;
            }
            case PLAYER_CONTEXT_MODE_VAULT:
                self->desc02()->setVelocity(self, (Vec4*)&g_zeroVector);
                loud = 1;
                self->desc02()->setSpin(self, (Vec4*)&g_zeroVector);
                Vu0::Q(self->headingVelocity) = Vu0::Zero();
                ActivateSwitchedCollider(self->targetSwitch);
                break;
            case PLAYER_CONTEXT_MODE_INVISIBLE: {
                BaseObject* object = self->invisibilityObject;
                if (object != 0) {
                    object->desc->addToParent(object);
                    loud = 1;
                }
                if (HasNoAlertedGuardSquad(self)) {
                    StartSoundEffect(PLAYER_SOUND_CIRCLE_MOVE, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect94Volume, 0.0f, 0.0f, 0, 0);
                } else {
                    StartSoundEffect(PLAYER_SOUND_CIRCLE_REFUSED, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect7EVolume, 0.0f, 0.0f, 0, 0);
                }
                break;
            }
            case PLAYER_CONTEXT_MODE_SNEAK:
            case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
                loud = 1;
                if (self->state != PLAYER_STATE_AIR || (self->subState != PLAYER_SUBSTATE_LEAP_TO_CURVE && self->subState != PLAYER_SUBSTATE_LEAP_TO_POINT)) {
                    StartSoundEffect(PLAYER_SOUND_CIRCLE_MOVE, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect94Volume, 0.0f, 0.0f, 0, 0);
                }
                break;
            }
            self->onOffPhase = -1;
            if (loud) {
                self->soundLevelEntry = PushSoundLevel(-20);
            }
            break;
        }
        // Key scene: face whoever started it, or the camera.
        case PLAYER_STATE_KEY_SCENE: {
            Vec4 toFocus;
            if (self->walkerHost != 0) {
                Vu0::Q(toFocus) = Vu0::Sub(Vu0::Q(((PlacedObject*)self->walkerHost)->worldPos), Vu0::Q(g_player->worldPos));
            } else {
                Vu0::Q(toFocus) = Vu0::Sub(Vu0::Q(g_camera->position), Vu0::Q(g_player->worldPos));
            }
            self->heading = ArctangentOfRatio(toFocus.y, toFocus.x);
            TurnColliderTowardHeading(self);
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            break;
        }
        // Held by a script: anchored, contacts dropped, motion stopped.
        case PLAYER_STATE_SCRIPTED:
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            SetColliderAnchors(self, 3, 0, 3, 0);
            SetColliderTreeContactsDropped(self, 1);
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->groundContact = 0;
            break;
        // Dive on the ground: aim it ahead.
        case PLAYER_STATE_DIVE:
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            self->foundNodeCount = 0;
            AimPlayerDiveAhead(self);
            break;
        // Binocucom: stand still.
        case PLAYER_STATE_BINOCUCOM:
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            break;
        // Roll: a ball of the roll radius with no hook, following no mesh.
        case PLAYER_STATE_ROLL:
            self->savedHook = self->hook;
            self->hook = 0;
            self->colliderFlags |= COLLIDER_FLAG_ROLLING;
            self->sphereRadius = g_rollRadius;
            if (self->stateNodes[PLAYER_STATE_ROLL] != 0) {
                SetTurningColliderFollowedMesh(self, 0, 0);
            }
            self->headingVelocity = g_zeroVector;
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            break;
        // The mine, decoy and stun power-ups: stand still; the decoy is spawned and let go, the decoy and stun play their clips.
        case PLAYER_STATE_MINE:
            self->headingVelocity = g_zeroVector;
            break;
        case PLAYER_STATE_DECOY: {
            BaseObject* object = self->decoy;
            if (IsObjectAttached(object)) {
                TakeCountedColliderTouch(self->decoy, self, 1);
            }
            // The decoy is read from its field before each call, as retail does: one local read
            // once drops the reloads.
            object = self->decoy;
            object->desc->addToParent(object);
            object = self->decoy;
            object->desc->reparent(object, self);
            object = self->decoy;
            object->desc->removeFromParent(object);
            stateAnim = self->decoyAnim;
            self->headingVelocity = g_zeroVector;
            break;
        }
        case PLAYER_STATE_STUN:
            stateAnim = self->stunAnim;
            self->headingVelocity = g_zeroVector;
            break;
        }
        ReleaseFarPlayerLinks(self);
    }

    // Leaving the old sub-state.
    if (self->subState != sub) {
        switch (self->subState) {
        // Sneak movement over: the blend's half is chosen afresh next time.
        case PLAYER_SUBSTATE_CONTEXT_SNEAK:
            self->eightWayHalf = -1;
            break;
        // Out of the barrel: let go of it.
        case PLAYER_SUBSTATE_BARREL_EXIT: {
            DropHeldPart(self);
            break;
        }
        // The barrel leap over: keep the barrel only if he is now in it, and let the leap's pose go.
        case PLAYER_SUBSTATE_LEAP_INTO_BARREL:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != PLAYER_CONTEXT_MODE_BARREL) {
                DropHeldPart(self);
            }
            SetSelfPoseMode(self, -1);
            self->headingVelocity = g_zeroVector;
            break;
        // The leap to a target over: release the target and the leap's pose.
        case PLAYER_SUBSTATE_LEAP_TO_TARGET:
            if (self->leapTarget != 0) {
                Collider* collider = (Collider*)self->leapTarget->target;
                if (collider != 0) {
                    collider->partMode = 0;
                }
                self->leapTarget = 0;
            }
            SetSelfPoseMode(self, -1);
            self->headingVelocity = g_zeroVector;
            break;
        // The leaps to spires, rails, curves and points over: keep the target only if he now uses it as such.
        case PLAYER_SUBSTATE_LEAP_TO_SPIRE:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != PLAYER_CONTEXT_MODE_SPIRE) {
                self->targetNode = 0;
            }
            SetSelfPoseMode(self, -1);
            break;
        case PLAYER_SUBSTATE_LEAP_TO_RAIL:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != PLAYER_CONTEXT_MODE_RAIL) {
                self->targetTrack = 0;
            }
            SetSelfPoseMode(self, -1);
            break;
        case PLAYER_SUBSTATE_LEAP_TO_POINT:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != self->targetPoint->sneakMode) {
                self->targetPoint = 0;
            }
            SetSelfPoseMode(self, -1);
            break;
        case PLAYER_SUBSTATE_LEAP_TO_CURVE:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != self->targetCurve->sneakMode) {
                self->targetCurve = 0;
            }
            SetSelfPoseMode(self, -1);
            break;
        // An air attack over: forget its target unless the cane still holds it, take its volumes out.
        case PLAYER_SUBSTATE_JUMP_ATTACK:
        case PLAYER_SUBSTATE_DIVE_COLLECTION: {
            if (self->caneMode == PLAYER_CANE_MODE_NONE) {
                self->aimTarget = 0;
                self->boundObject = 0;
            }
            BaseObject* object = self->attackVolumes[ATTACK_VOLUME_JUMP_ATTACK];
            RemoveFromParentIfAny(object);
            object = self->attackVolumes[ATTACK_VOLUME_DIVE_COLLECTION];
            RemoveFromParentIfAny(object);
            break;
        }
        // Tossed to safety over: contacts back, the touch record cleared; every leap lets its pose go.
        case PLAYER_SUBSTATE_TOSSED_TO_SAFETY:
            SetColliderTreeContactsDropped(self, 0);
            FillMemory(&self->touchedObject, 0, 0x20);
        case PLAYER_SUBSTATE_LEAP_TO_HOOK:
        case PLAYER_SUBSTATE_LEAP_TO_CLIMB:
            SetSelfPoseMode(self, -1);
            break;
        // Path grab over: the cane goes to its climb mode.
        case PLAYER_SUBSTATE_CLIMB_GRAB:
            if (state == PLAYER_STATE_CLIMB) {
                SetPlayerCaneMode(self, self->climbGrabAnim != 0 ? PLAYER_CANE_MODE_CLIMB_GRAB : PLAYER_CANE_MODE_CLIMB);
            }
            break;
        // Binocucom look over: the world's sounds back to full.
        case PLAYER_SUBSTATE_BINOCUCOM_LOOK: {
            f32 full = 1.0f;
            SetVolumeChannelFactor(5, 0, full);
            SetVolumeChannelFactor(5, 1, full);
            break;
        }
        // Out of water: the tail hangs normally again.
        case PLAYER_SUBSTATE_WATER_SURVIVE:
        case PLAYER_SUBSTATE_DEATH_DROWN:
            self->tailChain->gravity = g_zeroVector;
            break;
        // Key collected over: let the forced on/off object go.
        case PLAYER_SUBSTATE_KEY_COLLECTED:
            if (self->forcedOnOffObject != 0) {
                SetOnOffObjectForcedState(self->forcedOnOffObject, 0);
                self->forcedOnOffObject = 0;
            }
            break;
        // Roll over: take the electric roll's volume out.
        case PLAYER_SUBSTATE_ROLL: {
            BaseObject* object = self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL];
            RemoveFromParentIfAny(object);
            break;
        }
        }

        // Entering the new sub-state: mostly the clip (or state graph entry) and sound to play.
        switch (sub) {
        case PLAYER_SUBSTATE_NONE:
            break;
        // Jump: start time, speed and velocity from the stick; the clip and speed by where it started.
        case PLAYER_SUBSTATE_JUMP: {
            Vec4 velocity;
            self->steerKeepsDirection = 0;
            self->canDoubleJump = 1;
            self->jumpStickPhase = 0;
            f32 now = g_gameClock.time;
            self->stickReleaseTime = now;
            self->stickFullTime = now;
            self->jumpStartTime = now;
            self->jumpSpeed = g_jumpSpeedBase * Fpu::Sqrt(self->gravityScale);
            self->groundContact = 0;
            StartSoundEffect(PLAYER_SOUND_JUMP, 0, self, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            ComputePlayerJumpVelocity(self, &velocity);
            switch (self->jumpKind) {
            case PLAYER_JUMP_KIND_FROM_HOLD:
                stateAnim = self->jumpAnimFromHold;
                break;
            case PLAYER_JUMP_KIND_FROM_LEDGE:
                self->jumpSpeed *= g_jumpKind4SpeedScale;
                stateAnim = self->jumpAnimFromHold;
                break;
            case PLAYER_JUMP_KIND_3:
                self->jumpSpeed *= g_jumpKind3SpeedScale;
                stateAnim = self->jumpAnimFromHold;
                break;
            case PLAYER_JUMP_KIND_STANDING:
            case PLAYER_JUMP_KIND_RUNNING:
                if (self->jumpKind == PLAYER_JUMP_KIND_RUNNING) {
                    stateAnim = self->jumpAnimRunning;
                } else {
                    stateAnim = self->jumpAnimDefault;
                }
                break;
            }
            if (stateAnim == 0) {
                stateAnim = self->jumpAnimDefault;
            }
            if (self->jumpKind == PLAYER_JUMP_KIND_FROM_LEDGE && self->stickLevel == 0.0f) {
                ComputePolarOffset((Vec3*)&velocity, self->heading, 100.0f, velocity.z);
                self->jumpStickPhase = 3;
            } else {
                ComputePolarOffset((Vec3*)&velocity, self->stickHeading, self->jumpSpeed * self->stickLevel, velocity.z);
            }
            self->desc02()->setVelocity(self, &velocity);
            break;
        }
        // Still rising: keep the jump's clip playing.
        case PLAYER_SUBSTATE_JUMP_RISE:
            keepPlaying = 1;
            break;
        // Falling: after a rise keep the clip; otherwise the jump clip from its fall marker.
        case PLAYER_SUBSTATE_FALL:
            if (self->subState != PLAYER_SUBSTATE_JUMP_RISE && self->subState != PLAYER_SUBSTATE_BARREL_EXIT) {
                switch (self->jumpKind) {
                case PLAYER_JUMP_KIND_FROM_HOLD:
                case PLAYER_JUMP_KIND_3:
                case PLAYER_JUMP_KIND_FROM_LEDGE:
                    stateAnim = self->jumpAnimFromHold;
                    break;
                case PLAYER_JUMP_KIND_STANDING:
                    stateAnim = self->jumpAnimDefault;
                    break;
                case PLAYER_JUMP_KIND_RUNNING:
                    stateAnim = self->jumpAnimRunning;
                    break;
                }
                animStart = GetAnimationMarkerTime((Animation*)stateAnim, JUMP_CLIP_MARKER_FALL);
            } else {
                keepPlaying = 1;
            }
            break;
        // Leaping into a barrel: the leap carries him (pose mode 4), the barrel stops colliding.
        case PLAYER_SUBSTATE_LEAP_INTO_BARREL:
            SetSelfPoseMode(self, 4);
            if (self->state == PLAYER_STATE_AIR) {
                keepPlaying = 1;
            } else {
                stateAnim = self->jumpAnimDefault;
            }
            InitContactPairFlags(self->heldObject->world, self->heldObject);
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            break;
        // Leaping to a target: carried by the leap, the target's part told he is coming.
        case PLAYER_SUBSTATE_LEAP_TO_TARGET: {
            SetSelfPoseMode(self, 4);
            // The same if/else as case 4's: here stateAnim is set again below, so the else is dead and
            // flow deletes it, but it keeps jump.c from turning a lone `keepPlaying = 1` into a
            // conditional move, as retail's branch shows (docs/TOOLCHAIN.md, "Conditional moves").
            if (self->state == PLAYER_STATE_AIR) {
                keepPlaying = 1;
            } else {
                stateAnim = self->jumpAnimDefault;
            }
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            Collider* collider = (Collider*)self->leapTarget->target;
            stateAnim = self->leapAnim;
            if (collider != 0) {
                collider->partMode = 3;
            }
            break;
        }
        // Leaping up to a spire or a rail: an upward boost with its own sound.
        case PLAYER_SUBSTATE_LEAP_TO_SPIRE:
        case PLAYER_SUBSTATE_LEAP_TO_RAIL: {
            Vec4 velocity;
            ComputeUpwardBoostVelocity(self, &velocity);
            self->desc02()->setVelocity(self, &velocity);
            SetSelfPoseMode(self, 4);
            stateAnim = self->leapAnim;
            self->canDoubleJump = 0;
            AsStoredVec(self->headingVelocity) = Vu0::Vec::Zero();
            StartSoundEffect(PLAYER_SOUND_LEAP, 0, 0, 0, 3000.0f, 300.0f, g_soundEffect50Volume, g_soundEffect50Pitch, 0.0f, 0, 0);
            break;
        }
        // Leaping to a curve, point, hook or path: carried by the leap, the clip kept.
        case PLAYER_SUBSTATE_LEAP_TO_CURVE:
        case PLAYER_SUBSTATE_LEAP_TO_POINT:
        case PLAYER_SUBSTATE_LEAP_TO_HOOK:
        case PLAYER_SUBSTATE_LEAP_TO_CLIMB:
            keepPlaying = 1;
            SetSelfPoseMode(self, 4);
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->canDoubleJump = 0;
            if (sub == PLAYER_SUBSTATE_LEAP_TO_CURVE || sub == PLAYER_SUBSTATE_LEAP_TO_POINT) {
                StartSoundEffect(PLAYER_SOUND_CIRCLE_MOVE, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect94Volume, 0.0f, 0.0f, 0, 0);
            }
            break;
        // Out of a barrel: thrown up out of it.
        case PLAYER_SUBSTATE_BARREL_EXIT: {
            Vec4 velocity;
            stateAnim = self->barrelExitAnim;
            Vu0::Q(velocity) = Vu0::Add(Vu0::MulX(Vu0::Q(self->rot.r[2]), Vu0::Scalar(Fpu::Sqrt(self->gravityScale) * 800.0f)), Vu0::Q(self->velocity));
            self->desc02()->setVelocity(self, &velocity);
            self->canDoubleJump = 1;
            break;
        }
        // Launched: a ballistic flight the stick only steers.
        case PLAYER_SUBSTATE_LAUNCHED:
            self->canDoubleJump = 1;
            self->steerKeepsDirection = 1;
            self->jumpStickPhase = 2;
            self->jumpSpeed = g_jumpSpeedBase * Fpu::Sqrt(self->gravityScale);
            self->steerDirection = self->velocity;
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->groundContact = 0;
            stateAnim = self->jumpAnimDefault;
            self->steerDirection.z = 0.0f;
            break;
        // Tossed to safety: the knock-back clip after a hit, faced along the flight if a target vector threw him.
        case PLAYER_SUBSTATE_TOSSED_TO_SAFETY:
            self->canDoubleJump = 1;
            self->groundContact = 0;
            if (self->hitCounted != 0) {
                stateAnim = self->subStateAnims[PLAYER_SUBSTATE_KNOCKED_BACK];
            } else {
                stateAnim = self->jumpAnimDefault;
            }
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            if (self->touchedObject != 0 && IsObjectOfKind((BaseObject*)self->touchedObject, CLASS_TARGET_VECTOR)) {
                self->heading = ArctangentOfRatio(self->velocity.y, self->velocity.x);
                TurnColliderTowardHeading(self);
            }
            SetSelfPoseMode(self, 4);
            SetColliderTreeContactsDropped(self, 1);
            self->groundContact = 0;
            break;
        // Jump attack: the cane strike for a set time, aimed ahead.
        case PLAYER_SUBSTATE_JUMP_ATTACK:
            self->foundNodeCount = 0;
            self->steerKeepsDirection = 1;
            entrySound = PLAYER_SOUND_JUMP_ATTACK;
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            stateAnim = self->jumpAttackAnim;
            AimPlayerJumpAttackAhead(self);
            self->caneModeEndTime = g_gameClock.time + g_jumpAttackStrikeDuration;
            break;
        // Dive Collection in the air: its clip.
        case PLAYER_SUBSTATE_DIVE_COLLECTION:
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->steerKeepsDirection = 1;
            self->foundNodeCount = 0;
            stateAnim = self->markerAnim;
            break;
        // Double jump: a second upward boost.
        case PLAYER_SUBSTATE_DOUBLE_JUMP: {
            Vec4 velocity;
            self->canDoubleJump = 0;
            stateAnim = self->doubleJumpAnim;
            ComputeUpwardBoostVelocityUnitSlope(self, &velocity);
            self->desc02()->setVelocity(self, &velocity);
            break;
        }
        // A Circle move idling or turning into place: the idle clip of its mode (or the state graph's entry).
        case PLAYER_SUBSTATE_CONTEXT_IDLE:
        case PLAYER_SUBSTATE_CONTEXT_ENTER:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_SNEAK:
                stateAnim = self->sneakIdleAnim;
                break;
            case PLAYER_CONTEXT_MODE_BARREL:
                stateAnim = self->barrelIdleAnim;
                break;
            case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
            case PLAYER_CONTEXT_MODE_INVISIBLE:
                stateAnim = self->sneakReversedIdleAnim;
                break;
            case PLAYER_CONTEXT_MODE_SPIRE:
                walkerGraph = self->stateGraph;
                walkerEntry = PLAYER_WALKER_ENTRY_SPIRE_ENTER;
                break;
            case PLAYER_CONTEXT_MODE_RAIL:
                if (self->targetTrack->slides != 0 && self->pathLeanBlend != 0) {
                    stateAnim = self->pathLeanBlend;
                    self->pathLean = self->pathLeanRate = 0.0f;
                } else {
                    walkerGraph = self->stateGraph;
                    walkerEntry = PLAYER_WALKER_ENTRY_RAIL_ENTER;
                }
                partLayers = PLAYER_PART_LAYER_RIG | PLAYER_PART_LAYER_FEET;
                break;
            case PLAYER_CONTEXT_MODE_REACH:
                stateAnim = self->reachIdleAnim;
                break;
            case PLAYER_CONTEXT_MODE_VAULT:
                stateAnim = 0;
                break;
            }
            break;
        // Sneaking: the sneak blend, and the on/off object the sneak drives along the curve or around the point.
        case PLAYER_SUBSTATE_CONTEXT_SNEAK:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_SNEAK:
                animSpeed = 2.0f;
                stateAnim = self->sneakBlend;
                if (self->forcedOnOffObject == 0) {
                    // The curve's and the point's picks stay written out: one helper for the whole
                    // pick (returning whether the player's own was taken) moves code.
                    if (self->targetCurve != 0) {
                        TargetCurve* object = self->targetCurve;
                        if (object->sneakUsesOnOffObject == 0) {
                            self->forcedOnOffObject = 0;
                        } else if (object->target != 0) {
                            self->forcedOnOffObject = (OnOffObject*)object->target;
                        } else {
                            TakeOwnSneakOnOffObject(self, self->targetCurve);
                            self->forcedOnOffObject->curve = self->targetCurve->curve;
                        }
                    } else if (self->targetPoint != 0) {
                        TargetPoint* object = self->targetPoint;
                        if (object->sneakUsesOnOffObject == 0) {
                            self->forcedOnOffObject = 0;
                        } else if (object->target != 0) {
                            self->forcedOnOffObject = (OnOffObject*)object->target;
                        } else {
                            TakeOwnSneakOnOffObject(self, self->targetPoint);
                            self->forcedOnOffObject->orbitsPoint = 1;
                            self->forcedOnOffObject->orbitCentre = *(Vec4*)&self->targetPoint->pos;
                            self->forcedOnOffObject->orbitRadius = self->targetPoint->circleRadius;
                        }
                    }
                    if (self->forcedOnOffObject == self->ownOnOffObject) {
                        const Vec4* zero = &g_zeroVector;
                        OnOffObject* onOff = self->forcedOnOffObject;
                        onOff->desc02()->setPosition(onOff, (Vec4*)zero);
                        onOff = self->forcedOnOffObject;
                        onOff->desc02()->setRotation(onOff, (Mat3*)&g_identityMatrix);
                        onOff = self->forcedOnOffObject;
                        onOff->desc02()->setVelocity(onOff, (Vec4*)zero);
                        onOff = self->forcedOnOffObject;
                        onOff->desc02()->setSpin(onOff, (Vec4*)zero);
                    }
                    if (self->forcedOnOffObject != 0) {
                        self->forcedOnOffObject->switchedCollider = self;
                        SetOnOffObjectForcedState(self->forcedOnOffObject, 1);
                    }
                }
                break;
            case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
                animSpeed = 1.75f;
                stateAnim = self->sneakReversedBlend;
                break;
            case PLAYER_CONTEXT_MODE_INVISIBLE:
                stateAnim = self->eightWayBlend;
                break;
            }
            break;
        // Moving in a barrel, invisible or on a rail: its blend.
        case PLAYER_SUBSTATE_CONTEXT_MOVE:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_BARREL:
                stateAnim = self->barrelBlend;
                break;
            case PLAYER_CONTEXT_MODE_INVISIBLE:
                stateAnim = self->sixWayBlend;
                break;
            case PLAYER_CONTEXT_MODE_RAIL:
                stateAnim = self->railBlend;
                break;
            }
            break;
        // Sub-states nothing sets: one clip each for the two sneaks.
        case PLAYER_SUBSTATE_CONTEXT_SNEAK_19:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_SNEAK:
                stateAnim = self->fB2C;
                break;
            case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
                stateAnim = self->fC3C;
                break;
            }
            break;
        case PLAYER_SUBSTATE_CONTEXT_SNEAK_18:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_SNEAK:
                stateAnim = self->fB28;
                break;
            case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
                stateAnim = self->fC38;
                break;
            }
            break;
        // Grabbing a path: its grab clip, or the turn clip from its middle at half speed.
        case PLAYER_SUBSTATE_CLIMB_GRAB:
            stateAnim = self->pathGrabAnim;
            if (stateAnim == 0) {
                stateAnim = self->pathTurnAnim;
                animStart = ((Animation*)stateAnim)->length * 0.5f;
                animSpeed = 0.5f;
            }
            self->pathSpeedEased = 0.0f;
            break;
        // Climbing: idle, forward and backward (the same blend run backward), and turning round.
        case PLAYER_SUBSTATE_CLIMB_IDLE:
            stateAnim = self->pathIdleAnim;
            break;
        case PLAYER_SUBSTATE_CLIMB_FORWARD:
            stateAnim = self->pathBlendItem;
            break;
        case PLAYER_SUBSTATE_CLIMB_BACKWARD:
            stateAnim = self->pathBlendItem;
            animSpeed = -1.0f;
            break;
        case PLAYER_SUBSTATE_CLIMB_TURN:
            stateAnim = self->pathTurnAnim;
            self->pathFlipped = !self->pathFlipped;
            break;
        // Key scene: the scene's clip; a collected key forces its on/off object, the unlock sets the player's mode.
        case PLAYER_SUBSTATE_KEY_COLLECTED:
        case PLAYER_SUBSTATE_KEY_EFFECT:
        case PLAYER_SUBSTATE_KEY_UNLOCK:
            stateAnim = self->subStateAnims[sub];
            if (sub == PLAYER_SUBSTATE_KEY_COLLECTED && self->keyCollectedOnOffObject != 0) {
                self->forcedOnOffObject = self->keyCollectedOnOffObject;
                SetOnOffObjectForcedState(self->keyCollectedOnOffObject, 1);
            }
            if (sub == PLAYER_SUBSTATE_KEY_UNLOCK) {
                self->desc05()->setMode(self, 3);
            }
            PopActiveSequenceElement(self->world);
            break;
        // Dive on the ground: its clip and sound.
        case PLAYER_SUBSTATE_DIVE:
            stateAnim = self->diveAnim;
            entrySound = PLAYER_SOUND_DIVE;
            break;
        case PLAYER_SUBSTATE_DIVE_32:
            stateAnim = self->f25BC;
            break;
        // Binocucom up: raise clip and the Binocucom camera.
        case PLAYER_SUBSTATE_BINOCUCOM_RAISE:
            if (self->binocucomRaiseAnim != 0) {
                stateAnim = self->binocucomRaiseAnim;
            }
            PushCameraController(g_camera, 6, &g_camera->targetController, self, 0);
            break;
        // Looking through the Binocucom: the world quieter, the camera's sounds, the screen with any caption.
        case PLAYER_SUBSTATE_BINOCUCOM_LOOK: {
            f32 dim = 0.6f;
            SetVolumeChannelFactor(5, 0, dim);
            SetVolumeChannelFactor(5, 1, dim);
            StartCameraSounds(&g_camera->targetController);
            RequestCameraSnap(g_camera, 0);
            g_binocucomScreen.sequence = self->pendingCaption;
            self->pendingCaption = 0;
            PushStackElement(&g_elementStack, &g_binocucomScreen);
            break;
        }
        // Binocucom down: lower clip, the camera given back.
        case PLAYER_SUBSTATE_BINOCUCOM_LOWER:
            if (self->binocucomLowerAnim != 0) {
                stateAnim = self->binocucomLowerAnim;
            }
            RemoveCameraControllers(g_camera, 0xF, 6, &g_camera->targetController, self, 0);
            RequestCameraSnap(g_camera, 0);
            break;
        // Water, the knocked-down death, collapse and drowning: the sub-state's clip, the tail floating in water.
        case PLAYER_SUBSTATE_WATER_SURVIVE:
        case PLAYER_SUBSTATE_DEATH_KNOCKED:
        case PLAYER_SUBSTATE_DEATH_COLLAPSE:
        case PLAYER_SUBSTATE_DEATH_DROWN:
            if (sub == PLAYER_SUBSTATE_DEATH_KNOCKED) {
                u128 vel = Vu0::Q(self->velocity);
                if (-250.0f < Vu0::ToFloatMoved(Vu0::Dot(vel, Vu0::Q(self->headingMatrix.r[0])))) {
                    // Not knocked backward fast: he collapses where he stands.
                    sub = PLAYER_SUBSTATE_DEATH_COLLAPSE;
                } else {
                    // Knocked back: turn him partly to face away from his flight, by a share his speed sets.
                    f32 len = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(vel, vel)));
                    f32 turnBlend = g_knockedTurnCurve[0] + len * (g_knockedTurnCurve[1] + len * g_knockedTurnCurve[2]);
                    f32* range = (f32*)&g_unitRange;
                    f32 lo = range[0];
                    f32 hi = range[1];
                    f32 clamped;
                    if (turnBlend < lo) {
                        clamped = lo;
                    } else if (hi < turnBlend) {
                        clamped = hi;
                    } else {
                        clamped = turnBlend;
                    }
                    self->heading = WrapAngle(self->heading + WrapAngle(ArctangentOfRatio(self->velocity.y, self->velocity.x) + 3.14159274f - self->heading) * clamped);
                    TurnColliderTowardHeading(self);
                }
            }
            stateAnim = self->subStateAnims[sub];
            if (sub == PLAYER_SUBSTATE_DEATH_DROWN || sub == PLAYER_SUBSTATE_WATER_SURVIVE) {
                if (self->tailChain != 0) {
                    self->tailChain->gravity = *(Vec4*)g_waterChainGravity;
                }
            }
            if (sub == PLAYER_SUBSTATE_DEATH_DROWN) {
                FaceCamera(self);
            }
            break;
        // Fell into a pit: face the camera.
        case PLAYER_SUBSTATE_PIT_SURVIVE:
        case PLAYER_SUBSTATE_DEATH_PIT: {
            FaceCamera(self);
            stateAnim = self->subStateAnims[sub];
            break;
        }
        // Recovering or knocked down or back: the sub-state's clip.
        case PLAYER_SUBSTATE_HURT_RECOVER:
        case PLAYER_SUBSTATE_KNOCKED_DOWN:
        case PLAYER_SUBSTATE_KNOCKED_BACK:
            stateAnim = self->subStateAnims[sub];
            break;
        // Sinking: no spin, facing the way he faces.
        case PLAYER_SUBSTATE_SINK_SURVIVE:
        case PLAYER_SUBSTATE_DEATH_SINK:
            self->desc02()->setSpin(self, (Vec4*)&g_zeroVector);
            self->heading = self->stickHeading = ArctangentOfRatio(self->worldRot.r[0].y, self->worldRot.r[0].x);
            stateAnim = self->subStateAnims[sub];
            break;
        // Shocked or burned: the clip played once (frozen when so set).
        case PLAYER_SUBSTATE_HURT_SHOCKED:
        case PLAYER_SUBSTATE_HURT_BURNED:
            animFlags = 0;
            self->heading = self->stickHeading = ArctangentOfRatio(self->worldRot.r[0].y, self->worldRot.r[0].x);
            stateAnim = self->subStateAnims[sub];
            if (g_freezeShockedAnimation != 0) {
                animSpeed = 0.0f;
            }
            break;
        // Swinging: the swing blend from its middle, held there; kept if already playing.
        case PLAYER_SUBSTATE_SWING_PUSH_TOWARD:
        case PLAYER_SUBSTATE_SWING:
        case PLAYER_SUBSTATE_SWING_PUSH_AWAY:
            if (self->stateAnimPlayer != 0 && (void*)self->stateAnimPlayer->key == self->linkBlend) {
                keepPlaying = 1;
                break;
            }
            stateAnim = self->linkBlend;
            animSpeed = 0.0f;
            animStart = ((Animation*)stateAnim)->length * 0.5f;
            break;
        // Hanging still on a hook: the state graph's entry.
        case PLAYER_SUBSTATE_SWING_HANG_STILL:
            walkerGraph = self->stateGraph;
            walkerEntry = PLAYER_WALKER_ENTRY_SWING_HANG_STILL;
            break;
        // Rolling: at least the roll's start speed, spinning to match.
        case PLAYER_SUBSTATE_ROLL: {
            Vec4 velocity;
            u128 vel = Vu0::Q(self->velocity);
            f32 most = g_rollMinStartSpeed;
            Vu0::Q(velocity) = vel;
            s32 slow = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(vel, vel))) < g_rollHeadingStartSpeed[0];
            if (slow) {
                ComputePolarOffset((Vec3*)&velocity, self->heading, most, 0.0f);
            } else {
                f32 len = Vu0::ToFloatMoved(Vu0::Length(vel));
                if (len < most) {
                    Vu0::Q(velocity) = Vu0::MulX(vel, Vu0::Scalar(most / len));
                }
            }
            self->desc02()->setVelocity(self, &velocity);
            velocity.z = 0.0f;
            Vu0::Vec len = NormalizeVecInPlace(velocity, g_zeroVector);
            f32 spinRate = Vu0::ToFloatMoved(len) / self->sphereRadius;
            Vec4 spin;
            Vu0::Q(spin) = Vu0::FromFloats(-spinRate * velocity.y, spinRate * velocity.x, 0.0f);
            self->desc02()->setSpin(self, &spin);
            stateAnim = self->rollAnim;
            if (self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL] != 0) {
                if (GetUsableVaultRewards() & VAULT_REWARD_ELECTRIC_ROLL) {
                    BaseObject* object = self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL];
                    object->desc->addToParent(object);
                }
            }
            break;
        }
        // Airborne in the roll and at its end: the roll clip.
        case PLAYER_SUBSTATE_ROLL_AIRBORNE:
        case PLAYER_SUBSTATE_ROLL_END:
            stateAnim = self->rollAnim;
            break;
        case PLAYER_SUBSTATE_MINE_DROP:
            stateAnim = self->mineDropAnim;
            break;
        case PLAYER_SUBSTATE_MINE_DETONATE:
            stateAnim = self->mineDetonateAnim;
            break;
        }
    }

    // Store the new state and sub-state, choose the animation node and parts, then start the
    // clip or the state walker.
    if (state != self->state) {
        self->state = state;
        self->stateStartTime = g_gameClock.time;
    }
    if (sub != self->subState) {
        self->subState = sub;
        self->subStateStartTime = g_gameClock.time;
    }
    SelectPlayerStateAnimation(self);
    SetPlayerPartLayers(self, partLayers);
    if (entrySound != -1) {
        StartSoundEffect(entrySound, 0, 0, &self->worldPos, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    }
    if (!keepPlaying) {
        StopPlayerAnimation(self);
        if (stateAnim != 0) {
            AnimationArgument args[2];
            AnimationArgument* arg = args;
            if (self->heldObject != 0) {
                arg->id = ANIM_ARG_HELD_OBJECT;
                arg->value = self->heldObject;
                arg++;
            }
            CreateAnimationPlayer((Animation*)stateAnim, self, arg - args, (TargetBinding*)args, animFlags, (AnimationPlayer**)&self->stateAnimPlayer, animStart, animSpeed);
        } else if (walkerGraph != 0) {
            self->stateWalker = CreateStateWalker((StateGraph*)walkerGraph, self, walkerEntry, animFlags);
        }
    }
}

#undef PS

// The player's handler for a script function that does nothing (IgnoreScriptPlayerArgument): the
// value is taken and dropped.
void IgnorePlayerArgument(Player* self, s32 value)
{
}

// Puts the player under a script's control (PLAYER_STATE_SCRIPTED) when flag is non-zero, and back
// to standing otherwise; the sub-state is left to the state's default.
void SetPlayerScripted(void* self, s32 flag)
{
    SetPlayerState((Player*)self, flag ? PLAYER_STATE_SCRIPTED : PLAYER_STATE_STAND, PLAYER_SUBSTATE_NONE);
}

// The script property putter for probeContactsDisabled: sets it, and clears the body's state bits
// so that the contacts already made are dropped too [inference].
void SetPlayerProbeContactsDisabled(Player* self, s32 value)
{
    self->probeContactsDisabled = value;
    self->stateBits = 0;
}

// Delivers an event to the object it hit: starts at the event's target (or its parent, when the
// target's class lacks flag 1) and walks up the parent chain, giving 0 if an object of the
// excluded list (excludedCount long) is met. Each object gives the event its flags from its byte for the event's
// kind of attack and is asked (slot 45) to take it; the first that does is returned, null when
// the chain ends.
PlacedObject* DeliverObjectEvent(ObjectEvent* event, s32 excludedCount, PlacedObject** excluded)
{
    PlacedObject* node;
    if (event->target->desc->flags & 1) {
        node = (PlacedObject*)event->target;
    } else {
        node = (PlacedObject*)event->target->parent;
    }
    for (; node != 0; node = (PlacedObject*)node->parent) {
        s32 i;
        for (i = 0; i < excludedCount; i++) {
            if (node == excluded[i]) return 0;
        }
        switch (event->attackMask) {
        case ATTACK_KIND_CANE: event->eventFlags = node->eventFlagsByAttack[ATTACK_EVENT_SLOT_CANE]; break;
        case ATTACK_KIND_DIVE: event->eventFlags = node->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE]; break;
        case ATTACK_KIND_JUMP_ATTACK: event->eventFlags = node->eventFlagsByAttack[ATTACK_EVENT_SLOT_JUMP_ATTACK]; break;
        case ATTACK_KIND_PROJECTILE: event->eventFlags = node->eventFlagsByAttack[ATTACK_EVENT_SLOT_PROJECTILE]; break;
        case ATTACK_KIND_DIVE_LANDING: event->eventFlags = node->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE_LANDING]; break;
        default: event->eventFlags = 0; break;
        }
        if (node->desc02()->handleEvent(node, event)) return node;
    }
    return node;
}

// Comparison for a sort of events into ascending key order: 1 when the first key is larger, else -1.
s32 CompareKeysAscending(ObjectEvent* a, ObjectEvent* b)
{
    s32 result = -1;
    if (a->sortKey > b->sortKey) result = 1;
    return result;
}

// The hits of Sly's attack this frame. The move picks the attack volume and the attack kinds it
// makes (cane; jump attack for the jump attack and Dive Collection; dive for the Dive and the Electric Roll). Each enabled aim spot
// of those kinds inside the volume's mesh, and each contact the volume made this frame, becomes
// an event (up to 64), sorted along the volume's first axis; each is delivered up its target's
// parent chain, skipping the objects already hit this attack (up to 32 remembered). A recoil
// flag knocks the cane back; a stop flag ends the roll or detaches the volume. The frame's
// contacts go back to the world's pool.
void ApplyPlayerAttackHits(Player* self)
{
    ObjectEvent events[64];
    ListFrame frame;
    Vec4 pos;
    Vec4 motion;
    MeshHitSample hit;
    ObjectEvent* event;
    Collider* volume;
    s32 attackKind;
    s32 count;
    s32 i;

    if (self->state == PLAYER_STATE_HURT) {
        goto done;
    }
    // The move's attack volume and the kind of attack it makes.
    if (self->subState == PLAYER_SUBSTATE_JUMP_ATTACK) {
        volume = self->attackVolumes[ATTACK_VOLUME_JUMP_ATTACK];
        attackKind = ATTACK_KIND_JUMP_ATTACK;
    } else if (self->caneMode == PLAYER_CANE_MODE_ATTACK_A || self->caneMode == PLAYER_CANE_MODE_ATTACK_A_STANDING || self->caneMode == PLAYER_CANE_MODE_ATTACK_B || self->caneMode == PLAYER_CANE_MODE_ATTACK_B_STANDING) {
        volume = self->attackVolumes[ATTACK_VOLUME_CANE];
        attackKind = ATTACK_KIND_CANE;
    } else if (self->state == PLAYER_STATE_DIVE) {
        volume = self->attackVolumes[ATTACK_VOLUME_DIVE];
        attackKind = ATTACK_KIND_DIVE;
    } else if (self->subState == PLAYER_SUBSTATE_DIVE_COLLECTION) {
        volume = self->attackVolumes[ATTACK_VOLUME_DIVE_COLLECTION];
        attackKind = ATTACK_KIND_JUMP_ATTACK;
    } else if (self->subState == PLAYER_SUBSTATE_ROLL && (GetUsableVaultRewards() & VAULT_REWARD_ELECTRIC_ROLL)) {
        volume = self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL];
        attackKind = ATTACK_KIND_DIVE;
    } else {
        goto done;
    }
    // The aim spots inside the attack volume.
    count = 0;
    if (IsObjectAttached(volume)) {
        f32 strengthPerMass = 1000.0f;
        AimSpot* spot;
        for (spot = (AimSpot*)g_aimSpotList.list.head; spot != 0; spot = *(AimSpot**)&spot->link) {
            if (spot->enabled == 0) {
                continue;
            }
            if (!(spot->attackMask & attackKind)) {
                continue;
            }
            GetObjectWorldPosition(spot, &pos);
            if (CollectMeshHits(&pos, spot->radius, volume->tree.count2, (FaceRef*)volume->tree.nodes, 0, &volume->meshCopy, 1, (MeshHitEntry*)&hit) <= 0) {
                continue;
            }
            if (count >= sizeof(events) / sizeof(events[0])) {
                break;
            }
            event = &events[count];
            FillMemory(event, 0, sizeof(ObjectEvent));
            count++;
            // Retail computes the spot's motion twice; the second result is not used.
            ComputeObjectMotionInFrame((PlacedObject*)spot->parent, 0, &pos, &event->velocity, 0, 0, 0);
            ComputeObjectMotionInFrame((PlacedObject*)spot->parent, 0, &pos, (Vec4*)&motion, 0, 0, 0);
            event->source = self;
            event->target = spot;
            event->pos = pos;
            event->attackMask = attackKind;
            event->strength = self->mass * strengthPerMass;
            Vu0::StoreX(event->sortKey, Vu0::Dot(Vu0::Q(volume->worldRot.r[0]), Vu0::Q(pos)));
        }
    }
    if (count == 0 && self->queryContacts == 0) {
        return;
    }
    // The objects the volume touched this frame: the contact's other end is the target.
    for (BodyContact* contact = self->queryContacts; contact != 0; contact = contact->next) {
        s32 side = (Collider*)self != contact->end[0].body;
        if (contact->end[side].part != volume) {
            continue;
        }
        if (count >= sizeof(events) / sizeof(events[0])) {
            break;
        }
        event = &events[count];
        FillMemory(event, 0, sizeof(ObjectEvent));
        count++;
        event->source = self;
        event->target = contact->end[1 - side].part;
        event->pos = contact->end[1 - side].point;
        event->attackMask = attackKind;
        event->strength = self->mass * 1000.0f;
        ComputeObjectMotionInFrame((PlacedObject*)contact->end[side].part, 0, &event->pos, &event->velocity, 0, 0, 0);
        Vu0::StoreX(event->sortKey, Vu0::Dot(Vu0::Q(volume->worldRot.r[0]), Vu0::Q(event->pos)));
    }
    // Deliver the events in order along the volume's axis.
    HeapSortRecords(events, count, sizeof(ObjectEvent), (s32 (*)(void*, void*))CompareKeysAscending);
    for (i = 0; i < count; i++) {
        event = &events[i];
        PlacedObject* node = DeliverObjectEvent(event, self->foundNodeCount, self->foundNodes);
        if (node == 0) {
            continue;
        }
        // The object knocks the cane (or the jump attack) back.
        if (event->eventFlags & OBJECT_EVENT_FLAG_RECOIL) {
            if (attackKind & ATTACK_KIND_CANE) {
                if (self->caneMode == PLAYER_CANE_MODE_ATTACK_A_STANDING || self->caneMode == PLAYER_CANE_MODE_ATTACK_A) {
                    SetPlayerState(self, PLAYER_STATE_STAND, PLAYER_SUBSTATE_NONE);
                    SetPlayerCaneMode(self, PLAYER_CANE_MODE_RECOIL_A);
                } else {
                    SetPlayerState(self, PLAYER_STATE_STAND, PLAYER_SUBSTATE_NONE);
                    SetPlayerCaneMode(self, PLAYER_CANE_MODE_RECOIL_B);
                }
            } else if (attackKind & ATTACK_KIND_JUMP_ATTACK) {
                SetPlayerState(self, PLAYER_STATE_STAND, PLAYER_SUBSTATE_NONE);
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_RECOIL_A);
            }
        }
        // The object stops the attack: the roll ends, any other volume is detached.
        if (event->eventFlags & OBJECT_EVENT_FLAG_STOP) {
            if (self->subState == PLAYER_SUBSTATE_ROLL) {
                SetPlayerState(self, PLAYER_STATE_ROLL, PLAYER_SUBSTATE_ROLL_END);
            } else {
                volume->desc->removeFromParent(volume);
            }
            goto done;
        }
        // Remember the object so this attack does not hit it again.
        if ((u32)self->foundNodeCount < sizeof(self->foundNodes) / sizeof(self->foundNodes[0])) {
            self->foundNodes[self->foundNodeCount++] = node;
        }
    }
done:
    FreePooledContactChain((World*)self->world, self->queryContacts);
    self->queryContacts = 0;
}

// False while Sly looks through the Binocucom; otherwise true when the player's camera controller
// is not the top one (another camera has taken over).
s32 IsPlayerCameraFree(Player* self)
{
    if (self->state == PLAYER_STATE_BINOCUCOM && self->subState == PLAYER_SUBSTATE_BINOCUCOM_LOOK) return 0;
    return IsTopCameraController((CameraController*)&g_camera->baseController) == 0;
}

// The player's slot for starting a switched-collider effect: starts it, and for modes 0 (a treasure
// key flying to Sly) and 1 enters the key scene, with sub-state 29 [inference: its second form]
// for mode 1.
void StartPlayerEffect(Player* self, s32 mode, PlacedObject* other)
{
    StartSwitchedColliderEffect(self, mode, other);
    switch (mode) {
    case 0:
        (void)SetPlayerState(self, PLAYER_STATE_KEY_SCENE, PLAYER_SUBSTATE_KEY_COLLECTED);
        break;
    case 1:
        (void)SetPlayerState(self, PLAYER_STATE_KEY_SCENE, 0x1D);
        break;
    }
}

// Says what the player can do with an interact target, by state: out[0] (can start it) and out[1]
// (can take it), mostly depending on the target's mode being 1. Nothing can be started while the
// element stack is not in its playing state (3, the state the pause menu resumes to).
void GetPlayerInteractFlags(Player* self, InteractTarget* other, s32* out)
{
    s32 flag;
    switch (self->state) {
    case PLAYER_STATE_STAND:
    case PLAYER_STATE_RUN:
    case PLAYER_STATE_WALK_EIGHT_WAY:
        flag = 1;
        goto both;
    case PLAYER_STATE_AIR:
    case PLAYER_STATE_LEDGE_HANG:
    case PLAYER_STATE_DIVE:
    case PLAYER_STATE_ROLL:
    case PLAYER_STATE_DECOY:
    case PLAYER_STATE_STUN:
    case PLAYER_STATE_MINE:
        out[0] = 1;
        out[1] = other->mode == 1;
        break;
    case PLAYER_STATE_SWING:
    case PLAYER_STATE_CONTEXT:
    case PLAYER_STATE_CLIMB:
        flag = other->mode == 1;
    both:
        out[0] = flag;
        out[1] = flag;
        break;
    case PLAYER_STATE_BINOCUCOM:
        out[0] = 0;
        out[1] = (s32)self->pendingCaption == (s32)other;
        break;
    case PLAYER_STATE_HURT:
    case PLAYER_STATE_KEY_SCENE:
        out[0] = 0;
        out[1] = other->mode == 1;
        break;
    case PLAYER_STATE_SCRIPTED:
        out[0] = 0;
        out[1] = 1;
        break;
    }
    if (g_elementStack.state != 3)
        out[0] = 0;
}

// For an interact target of mode 1 or 2 shows it in the Binocucom screen. Otherwise, unless
// already looking through the Binocucom, requests raising it with the target as its caption; the
// request is carried out by ApplyPendingPlayerStateRequest (pending flag 1, a state change).
void ReceivePlayerNode(Player* self, InteractTarget* node)
{
    // (u32)(mode - 1) < 2: mode 1 or 2.
    if ((u32)(node->mode - 1) < 2) {
        g_binocucomScreen.sequence = node;
        PushStackElement(&g_elementStack, &g_binocucomScreen);
        return;
    }
    if (self->state != PLAYER_STATE_BINOCUCOM) {
        s32 flags = self->pendingFlags;
        self->pendingSubState = PLAYER_SUBSTATE_BINOCUCOM_RAISE;
        self->pendingCaption = node;
        self->pendingState = PLAYER_STATE_BINOCUCOM;
        self->pendingFlags = flags | 1;
    }
}

// Moves the player to pos (a teleport): the collider moves, and the trail and the memo of places
// stood start over.
void SetPlayerPosition(Player* self, Vec4* pos)
{
    SetColliderPosition(self, pos);
    ResetTrailRing(&self->trail);
    self->targetMemoCount = 0;
}

// Registers the player as a switched collider, its trail starting empty.
void RegisterPlayer(Player* self)
{
    ResetTrailRing(&self->trail);
    RegisterSwitchedCollider(self);
}

// Runs each frame: in the stand, run and eight-way walk states (0, 1, 5), activates the queued first or second activation object (method 0x2F) if it
// is not running yet. Otherwise it handles a queued walker host whose walker waits locked (KEY_WALKER_LOCKED):
// with a positive level-record count the player goes to state 9 (sub-state 0x1E), else the group's
// walkers are set to KEY_WALKER_MISSING and the player turns toward the host.
void RunPlayerQueuedActivations(Player* self)
{
    s32 state = self->state;
    if (state < 0) {
        return;
    }
    if (state >= 2 && state != 5) {
        return;
    }
    // Start a queued activation object.
    PlacedObject* activation = (PlacedObject*)self->firstActivation;
    if (activation != 0) {
        self->firstActivation = 0;
    } else {
        activation = (PlacedObject*)self->secondActivation;
        if (activation == 0) {
            goto walker;
        }
        self->secondActivation = 0;
    }
    if (((Pickup*)activation)->state == 0) {
        activation->desc02()->setState(activation, 1);
    }
    return;
walker:
    {
        WalkerHost* host = (WalkerHost*)self->walkerActivation;
        if (host == 0) {
            return;
        }
        self->walkerActivation = 0;
        s32 cur;
        s32 target;
        // A key door waiting for Sly: with keys found he plays the unlock scene; without, the locks
        // refuse (KEY_WALKER_MISSING) and he turns to face the door.
        GetStateWalkerCurrentKey((StateWalker*)host->groupWalker, &cur);
        GetStateWalkerTargetKey((StateWalker*)host->groupWalker, &target);
        if (cur != KEY_WALKER_LOCKED) {
            return;
        }
        if (target != cur && target != -1) {
            return;
        }
        if (g_currentEpisode->keysFound > 0) {
            g_player->walkerHost = host;
            SetPlayerState(g_player, PLAYER_STATE_KEY_SCENE, PLAYER_SUBSTATE_KEY_UNLOCK);
            return;
        }
        for (s32 i = 0; i < host->count; i++) {
            SetStateWalkerTarget((StateWalker*)host->list[i]->walker, KEY_WALKER_MISSING);
        }
        Vec4 toHost;
        Vu0::Q(toHost) = Vu0::Sub(Vu0::Q(host->worldPos), Vu0::Q(g_player->worldPos));
        g_player->heading = ArctangentOfRatio(toHost.y, toHost.x);
    }
}

// A walker's current and target keys (GetStateWalkerCurrentKey, GetStateWalkerTargetKey).
struct WalkerKeys { s32 current, target; };

// Remembers a key door's group as the pending walker activation when the player is not in the key
// scene and the group's state walker is locked (KEY_WALKER_LOCKED) and not heading elsewhere.
void QueuePlayerWalkerActivation(Player* self, StateWalkerGroup* other)
{
    WalkerKeys keys;
    if (self->state != PLAYER_STATE_KEY_SCENE) {
        GetStateWalkerCurrentKey((StateWalker*)other->walker, &keys.current);
        GetStateWalkerTargetKey((StateWalker*)other->walker, &keys.target);
        if (keys.current == KEY_WALKER_LOCKED && (keys.target == keys.current || keys.target == -1)) {
            self->walkerActivation = other;
        }
    }
}

// Remembers an interact target of mode 0 as the first pending activation (not during the key
// scene); RunPlayerQueuedActivations starts it.
void QueuePlayerFirstActivation(Player* self, InteractTarget* target)
{
    if (self->state != PLAYER_STATE_KEY_SCENE && target->mode == 0) {
        self->firstActivation = target;
    }
}

// Remembers an interact target of mode 0 as the second pending activation (not during the key
// scene); RunPlayerQueuedActivations starts it when there is no first one.
void QueuePlayerSecondActivation(Player* self, InteractTarget* target)
{
    if (self->state != PLAYER_STATE_KEY_SCENE && target->mode == 0) {
        self->secondActivation = target;
    }
}

LINKER_REMNANT(func_001782A8);

// The classes of object a leap can aim at (IsObjectOfKind), as ComputeTargetArc reads them.
enum TargetClass {
    TARGET_CLASS_PATH_CURVE = 0x6E,     // a path curve object (path_curve_object.h)
    TARGET_CLASS_CURVE = 0x6F,          // TargetCurve
    TARGET_CLASS_VECTOR = 0x70,         // TargetVector
    TARGET_CLASS_HOOK = 0x76,           // HookSpot (transform_object.h)
    TARGET_CLASS_POINT_OBJECT = 0x7E,   // PointObject (point_object.h)
    TARGET_CLASS_POINT = 0x7F,          // TargetPoint
};

// The arc that carries the player to a target in dt seconds under gravity: the end point (by the
// target's class: hook, path, curve, point or plain object, or a bare point), the launch velocity,
// and the velocity at the end, each written when asked for. Gravity is read in each expression
// that weights it, as a value of its own: the -0.5 dt weight then comes before the load in the
// insn order, and sched1 keeps it there (docs/TOOLCHAIN.md, "sched1").
void ComputeTargetArc(Player* self, TargetArcSource* src, f32 dt, Vec4* vel, Vec4* pos, Vec4* acc)
{
    Vec4 endPos;
    Vec4 launchCopy;
    Vec4 endMotion;
    Vec4 endOffset = *(Vec4*)g_targetArcEndOffset;
    BaseObject* parent;
    if (src->target != 0) {
        parent = src->target->parent;
        if (IsObjectOfKind(src->target, TARGET_CLASS_HOOK)) {
            endPos = *(Vec4*)&((TransformObject*)src->target)->pos;
            endOffset = *(Vec4*)g_hookArcEndOffset;
        } else if (IsObjectOfKind(src->target, TARGET_CLASS_VECTOR)) {
            TargetVector* obj = (TargetVector*)src->target;
            PathCurve* shape = obj->curve;
            if (shape->vt->sampleAtLength != 0) {
                shape->vt->sampleAtLength(shape, src->curveDistance, &endPos, 0);
            }
            Mat3 frame;
            PlaceOnPathAt(self, obj, &frame, src->curveDistance);
            Vu0::Q(endOffset) = Vu0::MulX(Vu0::Q(frame.r[0]), Vu0::ScalarAt(g_targetVectorArcBackOffset[0]));
        } else if (IsObjectOfKind(src->target, TARGET_CLASS_CURVE)) {
            PlaceOnTargetCurve((TargetCurve*)src->target, &endPos, 0, src->curveDistance);
            TransformPointBetweenFrames(0, (PlacedObject*)parent, &endPos, &endPos);
        } else if (IsObjectOfKind(src->target, TARGET_CLASS_POINT)) {
            PlaceOnTargetPoint((TargetPoint*)src->target, &endPos, 0, src->curveDistance);
            TransformPointBetweenFrames(0, (PlacedObject*)parent, &endPos, &endPos);
        } else if (IsObjectOfKind(src->target, TARGET_CLASS_PATH_CURVE)) {
            PathCurve* shape = ((PathCurveObject*)src->target)->curve;
            if (shape->vt->sampleAtLength != 0) {
                shape->vt->sampleAtLength(shape, src->curveDistance, &endPos, 0);
            }
        } else if (IsObjectOfKind(src->target, TARGET_CLASS_POINT_OBJECT)) {
            endPos = *(Vec4*)&((TransformObject*)src->target)->pos;
        } else {
            endPos = g_zeroVector;
        }
    } else {
        parent = 0;
        endPos = src->point;
    }
    // Follow the target's motion over dt, then solve the launch for the offset end point.
    endMotion = g_zeroVector;
    TransformPointAtTime((PlacedObject*)parent, 0, dt, &endPos, 0, &endMotion, 0);
    u128 end = Vu0::Add(Vu0::Q(endPos), Vu0::Q(endOffset));
    u128 launch = Vu0::DivX(Vu0::Sub(end, Vu0::Q(self->worldPos)), Vu0::Scalar(dt));
    launch = Vu0::MulAddX(launch, Vu0::Q(self->gravity), Vu0::Scalar(dt * -0.5f));
    Vu0::Q(endPos) = end;
    Vu0::Q(launchCopy) = launch;
    Vu0::Q(endMotion) = Vu0::MulAddX(launch, Vu0::Q(self->gravity), Vu0::Scalar(dt));
    if (vel != 0) {
        Vu0::Q(*vel) = launch;
    }
    if (pos != 0) {
        *pos = endPos;
    }
    if (acc != 0) {
        *acc = endMotion;
    }
}

// The record the player keeps at 0x2514 for a jump at a target: when it lands and the two ends
// of its arc (TossPlayerAtTarget).
struct TargetLaunch {
    u8 pad0[0x18];
    f32 landTime;           // 0x18: the game time it lands
    u8 pad1[0x20 - 0x1C];
    Vec4 arcEnd;            // 0x20
    Vec4 arcEndMotion;      // 0x30
};

// TossPlayerAtTarget's locals: the arc's three points, the chosen target and its time.
struct TargetArcFrame {
    Vec4 endPos;
    Vec4 velocity;
    Vec4 endMotion;
    Vec4 chosenObject;
    Vec4 chosenPoint;
    f32 time;
};

// Starts the player's leap at a target over duration seconds: when target is null the best
// candidate is chosen first (ChooseBestTargetCandidate). Computes the arc, records the landing time and the arc's ends
// in the pose record, gives the player the launch velocity, keeps the target's quads and enters
// PLAYER_SUBSTATE_TOSSED_TO_SAFETY.
void TossPlayerAtTarget(Player* self, TargetHit* target, f32 duration)
{
    TargetArcFrame arc;
    arc.time = duration;
    if (target == 0) {
        ChooseBestTargetCandidate(self, 0, 0, (TargetHit*)&arc.chosenObject, &arc.time);
        target = (TargetHit*)&arc.chosenObject;
    }
    void* velocity = &arc.velocity;
    ComputeTargetArc(self, (TargetArcSource*)target, arc.time, (Vec4*)velocity, &arc.endPos, &arc.endMotion);
    ((TargetLaunch*)self->selfPoseSource)->landTime = g_gameClock.time + arc.time;
    ((TargetLaunch*)self->selfPoseSource)->arcEnd = arc.endPos;
    ((TargetLaunch*)self->selfPoseSource)->arcEndMotion = arc.endMotion;
    self->desc02()->setVelocity(self, (Vec4*)velocity);
    self->contactQuads[0] = target->objectQuad;
    self->contactQuads[1] = target->point;

    SetPlayerState(self, PLAYER_STATE_HURT, PLAYER_SUBSTATE_TOSSED_TO_SAFETY);
}

INCLUDE_RODATA(D_0024AFA0);

// Picks the flight time of a leap to the target: for each of nine durations in g_targetArcDurations
// it samples the arc in quarter-second steps, adds up the length of collider spans the arc passes
// through, and scores that total times the arc's launch strength. The duration with the lowest
// score is written to *out.
void ChooseTargetArcTime(PlacedObject* self, void* target, s32 count, Collider** list, f32* out)
{
    Vec4 start;
    Vec4 endPos;
    Vec4 launch;
    Vec4 endMotion;
    Vec4 cur;
    Vec4 prev;
    ColliderSpan spans[8];
    f32 bestTime = D_0024AFA0;
    f32 bestScore = bestTime;
    start = self->worldPos;
    start.z = start.z - 75.0f;
    for (u32 i = 0; i < 9; i++) {
        ComputeTargetArc((Player*)self, (TargetArcSource*)target, g_targetArcDurations[i], &launch, &endPos, &endMotion);
        endPos.z = endPos.z - 75.0f;
        prev = start;
        f32 total = 1.0f;
        for (f32 elapsed = 0.0f; elapsed < g_targetArcDurations[i]; elapsed += 0.25f) {
            EvaluateHermiteVectorSegment(g_targetArcDurations[i], g_targetArcDurations[i] <? (elapsed + 0.25f), 1.0f, &start, &launch, &endPos, &endMotion, &cur, 0, 0);
            s32 spanCount = CollectSpansFromList(&prev, &cur, count, list, 8, spans);
            for (s32 k = 0; k < spanCount; k++) {
                total += Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(spans[k].q[0]), Vu0::Q(spans[k].q[1]))));
            }
            prev = cur;
        }
        f32 score = total * Vu0::ToFloat(Vu0::Length(Vu0::Q(launch)));
        if (score < bestScore) {
            bestScore = score;
            bestTime = g_targetArcDurations[i];
        }
    }
    *out = bestTime;
}

// Scores a leap target candidate, 0 being a clean one: adds penalties when the landing point has no
// floor (2000), has an obstacle above it (2000) or lacks floor around it (1500), and a cost from
// the distance of each listed object to the landing point. Gives back the score, with the hit (its
// landing point) in *out and the arc time from ChooseTargetArcTime in *outTime.
f32 ScoreTargetCandidate(Player* self, TargetHit* cand, s32 objectCount, TurningCollider** objects, TargetHit* out, f32* outTime)
{
    typedef Vu0::Vec Vec;
    // The colliders around the path from Sly to the landing point.
    f32 sevenTenths = 0.7f;
    PushBackMemoryMark();
    Vec4 lo;
    Vec4 hi;
    Vec4 landing;
    ComputeTargetArc(self, (TargetArcSource*)cand, sevenTenths, 0, &landing, 0);
    f32 score = 0.0f;
    Vu0::Q(hi) = Vu0::Max(Vec::Of(self->worldPos), Vec::Of(landing)).q;
    Vu0::Q(lo) = Vu0::Min(Vec::Of(self->worldPos), Vec::Of(landing)).q;
    hi.z = hi.z + 200.0f;
    Vu0::Q(lo) = Vu0::Sub(Vec::Of(lo), Vec::Of(g_searchBoxMargin)).q;
    Vu0::Q(hi) = Vu0::Add(Vec::Of(hi), Vec::Of(g_searchBoxMargin)).q;
    s32 count;
    Collider** list;
    GatherCollidersInBox(self->world, self, &lo, &hi, 0, 0, &count, &list);
    TargetHit hit = *cand;
    if (cand->obj == 0) {
        // A bare place: drop to the floor under it, then check head room and footing around it.
        Vec4 top;
        Vec4 bottom;
        ColliderSpan span;
        top = bottom = landing;
        top.z = top.z + 125.0f;
        bottom.z = bottom.z - 175.0f;
        if (FindNearestSpanObject(0, &top, &bottom, count, list, &span) == 0 || span.time[0] == score ||
            ((Vec4*)&span.q[2])->z < sevenTenths) {
            f32 penalty = 2000.0f;
            score = penalty >? score;
            hit.point = landing;
        } else {
            hit.point = *(Vec4*)&span.q[0];
        }
        top = bottom = hit.point;
        top.z = top.z + 180.0f;
        bottom.z = bottom.z + 5.0f;
        if (FindNearestSpanObject(0, &top, &bottom, count, list, &span)) {
            f32 penalty = 2000.0f;
            score = penalty >? score;
        }
        for (u32 i = 0; i < 8; i++) {
            Vu0::Q(top) = Vu0::Q(bottom) = Vu0::Add(Vec::Of(hit.point), Vec::Of(((Vec4*)g_hitRingOffsets)[i])).q;
            top.z = top.z + 50.0f;
            bottom.z = bottom.z - 30.0f;
            if (FindNearestSpanObject(0, &top, &bottom, count, list, &span) == 0) {
                f32 penalty = 1500.0f;
                score = penalty >? score;
                break;
            }
        }
    }
    // A cost for landing close to one of the nearby objects of id 5 [inference: the guards].
    for (s32 j = 0; j < objectCount; j++) {
        TurningCollider* object = objects[j];
        Vec4 at;
        if (object->mesh.verts != 0) {
            f32 drop = -object->probeDepth - ((Vec4*)object->mesh.verts)[object->probeIndex].z;
            Vu0::Q(at) = Vu0::MulAddX(Vec::Of(hit.point), Vec::Of(g_unitZVector), Vec::Scalar(drop)).q;
        } else {
            at = hit.point;
        }
        f32 dist = Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vec::Of(object->worldPos), Vec::Of(at))).q) - object->outerRadius;
        f32 cost = g_landingCrowdCostCurve[0] + dist * (g_landingCrowdCostCurve[1] + dist * g_landingCrowdCostCurve[2]);
        f32 costLo = g_landingCrowdCostRange[0];
        f32 costHi = g_landingCrowdCostRange[1];
        if (cost < costLo) {
            cost = costLo;
        } else if (costHi < cost) {
            cost = costHi;
        }
        score = cost >? score;
    }
    f32 time;
    ChooseTargetArcTime(self, &hit, count, list, &time);
    PopBackMemoryMark();
    *out = hit;
    *outTime = time;
    return score;
}

ASM_FUNC(func_00178D18);

// A 0x20-byte candidate, laid out like a TargetHit: an object, its distance along its curve
// (TARGET_CLASS_PATH_CURVE) and the point ComputeTargetArc gives.
struct TargetCandidate {
    BaseObject* node;       // 0x00
    f32 curveDistance;      // 0x04: the distance along the object's curve
    u8 pad08[8];
    u8 point[16];           // 0x10: the point ComputeTargetArc gives
};

// Chooses the player's leap target among the n objects in items: builds a candidate for each
// attached one, sorts them by distance from the player and scores them with ScoreTargetCandidate,
// stopping at a score of 0. If the best is over 1000 it also tries the remembered places of the
// memo. With no candidate at all it gives a point 75 below the player and time 0.75.
void ChooseBestTargetCandidate(Player* self, s32 itemCount, BaseObject** items, TargetHit* out, f32* outTime)
{
    u8 scratch[0x80];
    TargetHit hit;
    Vec4 playerInFrame;
    f32 arcTime;
    f32 score;
    s32 nearbyCount;
    TargetCandidate* candidates;
    f32 best;
    s32 candidateCount = 0;

    // Candidates from the given objects, nearest first; the first clean one wins.
    nearbyCount = GatherObjectsById(self->world, 5, 8, 0, 0x20, (PlacedObject**)scratch);
    PushBackMemoryMark();
    candidates = (TargetCandidate*)AllocateZeroedBackMemory(itemCount * sizeof(TargetCandidate));
    for (s32 i = 0; i < itemCount; i++) {
        BaseObject* node = items[i];
        if (IsObjectAttached(node) != 0) {
            TargetCandidate* candidate = candidates + candidateCount;
            candidateCount = candidateCount + 1;
            candidate->node = node;
            if (IsObjectOfKind(node, TARGET_CLASS_PATH_CURVE) != 0) {
                TransformPointBetweenFrames(0, (PlacedObject*)node->parent, &self->worldPos, &playerInFrame);
                PathCurve* curve = ((PathCurveObject*)node)->curve;
                if (curve->vt->findNearestPoint != 0) {
                    curve->vt->findNearestPoint(curve, &playerInFrame, 0, 0, 0, 0, &candidate->curveDistance);
                }
            } else {
                candidate->curveDistance = 0;
            }
            ComputeTargetArc(self, (TargetArcSource*)candidate, 0.7f, 0, (Vec4*)candidate->point, 0);
        }
    }
    SortElements(candidates, candidateCount, sizeof(TargetCandidate), (s32 (*)(const void*, const void*))CompareDistanceFromPlayer);
    best = 3.40282347e+38f;
    for (s32 i = 0; i < candidateCount; i++) {
        score = ScoreTargetCandidate(self, (TargetHit*)&candidates[i], nearbyCount, (TurningCollider**)scratch, &hit, &arcTime);
        if (score < best) {
            best = score;
            *out = hit;
            *outTime = arcTime;
            if (best == 0.0f)
                goto done;
        }
    }
    // Nothing good: try the places Sly stood recently.
    if (best <= 1000.0f)
        goto done;
    for (s32 i = 0; i < self->targetMemoCount; i++) {
        TargetMemo* memo = &self->targetMemo[i];
        if (memo->key == 0 || IsObjectAttached((BaseObject*)memo->key) != 0) {
            score = ScoreTargetCandidate(self, (TargetHit*)memo, nearbyCount, (TurningCollider**)scratch, &hit, &arcTime);
            if (score < best) {
                best = score;
                *out = hit;
                *outTime = arcTime;
                if (best == 0.0f)
                    goto done;
            }
        }
    }
    // Still nothing: drop straight down.
    if (best == 3.40282347e+38f) {
        FillMemory(out, 0, 0x20);
        *(s32*)out = 0;
        out->point = self->worldPos;
        ((f32*)out)[6] -= 75.0f;
        *outTime = 0.75f;
    }
done:
    PopBackMemoryMark();
}

// Keeps the player's memo of places it has stood (up to 32 entries of key object, position or
// distance along it, and time). Each frame it makes the entry for the current place (the object the
// state is bound to, the path position or the ground contact; some states record nothing), moves an
// existing entry within 50 units to the front, or inserts a new one.
void RecordPlayerTargetMemo(Player* self)
{
    Vec4 pos = g_zeroVector;
    TargetMemo saved;
    void* key = 0;
    f32 along = 0.0f;
    // Where Sly is now: the object he holds or rides, a distance along it, or the ground point.
    switch (self->state) {
    case PLAYER_STATE_SWING: {
        HookSpot* object = self->boundObject;
        if (object->skipsTargetMemo != 0) {
            return;
        }
        key = object;
        break;
    }
    case PLAYER_STATE_CONTEXT:
        switch (self->contextMode) {
        case PLAYER_CONTEXT_MODE_RAIL: {
            Rail* object = self->targetTrack;
            if (object->skipsTargetMemo != 0) {
                return;
            }
            key = object;
            along = self->trackDistance;
            break;
        }
        case PLAYER_CONTEXT_MODE_SPIRE: {
            ListedPointObject* object = self->targetNode;
            if (object->skipsTargetMemo != 0) {
                return;
            }
            key = object;
            break;
        }
        case PLAYER_CONTEXT_MODE_SNEAK: {
            TargetCurve* curve = self->targetCurve;
            if (curve != 0) {
                if (curve->skipsTargetMemo != 0) {
                    return;
                }
                key = curve;
                along = self->targetCurvePos;
            } else {
                TargetPoint* point = self->targetPoint;
                if (point->skipsTargetMemo != 0) {
                    return;
                }
                key = point;
                ConvertPositionToWorld(point, (Vec4*)&saved);
                Vu0::Q(saved.pos) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(*(Vec4*)&saved));
                along = ArctangentOfRatio(saved.pos.y, saved.pos.x) * self->targetPoint->circleRadius;
            }
            break;
        }
        case PLAYER_CONTEXT_MODE_VAULT:
            return;
        default:
            goto probe;
        }
        break;
    case PLAYER_STATE_AIR:
    case PLAYER_STATE_HURT:
    case PLAYER_STATE_LEDGE_HANG:
    case PLAYER_STATE_SCRIPTED:
        return;
    case PLAYER_STATE_STAND:
    case PLAYER_STATE_RUN:
    case PLAYER_STATE_WALK_EIGHT_WAY:
    case PLAYER_STATE_KEY_SCENE:
    case PLAYER_STATE_DIVE:
    case PLAYER_STATE_BINOCUCOM:
    case PLAYER_STATE_ROLL:
    case PLAYER_STATE_DECOY:
    case PLAYER_STATE_STUN:
    case PLAYER_STATE_MINE:
    probe:
        if (self->groundContact == 0) {
            return;
        }
        if (self->groundContactPart == 0) {
            pos = self->groundContactPoint;
        } else {
            if ((((Collider*)self->groundContactPart)->colliderFlags & (1ull << 52)) != 0) {
                return;
            }
            pos = self->groundContactPoint;
        }
        break;
    case PLAYER_STATE_CLIMB: {
        TargetVector* object = self->aimCurve;
        if (object->skipsTargetMemo != 0) {
            return;
        }
        along = self->pathPos;
        key = object;
        break;
    }
    default:
        break;
    }
    // An entry for the same place moves up to just behind the front; otherwise the list shifts
    // down to make room. The front entry becomes the current place.
    s32 i;
    for (i = 1; i < self->targetMemoCount; i++) {
        TargetMemo* entry = &self->targetMemo[i];
        s32 match = 0;
        if (key == entry->key) {
            if (Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(pos), Vu0::Q(entry->pos)))) < 50.0f) {
                if (__builtin_fabsf(along - entry->along) < 50.0f) {
                    match = 1;
                }
            }
        }
        if (match) {
            if (i != 1) {
                saved = *entry;
                MoveMemory(&self->targetMemo[2], &self->targetMemo[1], (i - 1) * sizeof(TargetMemo));
                self->targetMemo[1] = saved;
            }
            break;
        }
    }
    if (i >= self->targetMemoCount) {
        if ((u32)self->targetMemoCount < sizeof(self->targetMemo) / sizeof(self->targetMemo[0])) {
            self->targetMemoCount++;
        }
        MoveMemory(&self->targetMemo[1], &self->targetMemo[0], self->targetMemoCount * sizeof(TargetMemo) - sizeof(TargetMemo));
        FillMemory(&self->targetMemo[0], 0, sizeof(TargetMemo));
    }
    self->targetMemo[0].key = key;
    self->targetMemo[0].pos = pos;
    self->targetMemo[0].along = along;
    self->targetMemo[0].time = g_gameClock.time;
}
