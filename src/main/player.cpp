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

// Set-up of a new player object after the turning collider's: marks the state, aim mode, sub-state
// and jump kind as none (-1), copies the five phase-sound tables, sets the bounds radius (15), the
// gravity (0, 0, -1750), the ledge hand offset and the trail, and starts the blend scales at 1.
void InitPlayer(Player* self)
{
    InitTurningCollider(self);
    self->state = -1;
    self->caneMode = PLAYER_CANE_MODE_NONE;
    self->subState = -1;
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
    self->stunTime = -3.4028235e+38f;
    self->pulseFadeDuration = 2.0f;
}

// Loads the collider, resolves the player's links, builds its member group, resets two timestamps
// to -1 and makes this the current player.
void LoadPlayer(Player* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, 0x97, g_playerCharacterLinks);
    FindOrBuildMemberGroup((void**)self->pad2428, self);
    self->jumpPressTime = -1.0f;
    self->squarePressTime = -1.0f;
    g_player = self;
}

// The player's start method, once its links are resolved: builds the animation blends (six-, eight-
// and three-entry), the pose sources and matrix attachments on its rig object and parts, the trail
// and the aim blends, the on/off record and the table objects, then enters state 0, sets the camera
// height (75 below the position) and the gravity scale and mass, and flags its five collider parts.
void StartPlayer(Player* self)
{
    StartTurningCollider(self);
    ResolveObjectLinks(self, 27, g_playerObjectLinks);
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
    self->desc03()->copyMeshesInFrame(self, self->stateNodes[0], 1);
    SetPlayerState(self, PLAYER_STATE_STAND, PLAYER_SUBSTATE_NONE);
    self->cameraHeight = self->worldPos.z - 75.0f;
    SetTurningColliderGravityScale(self, g_playerGravityScale);
    SetColliderMass(self, g_playerMass);
    // Flag the attack volumes (cane, dive, jump attack, dive collection, electric roll).
    Collider* volume = self->attackVolumes[ATTACK_VOLUME_CANE];
    if (volume != 0) {
        volume->colliderFlags |= (u64)0x8000 << 28;
    }
    volume = self->attackVolumes[ATTACK_VOLUME_DIVE];
    if (volume != 0) {
        volume->colliderFlags |= (u64)0x8000 << 28;
    }
    volume = self->attackVolumes[ATTACK_VOLUME_JUMP_ATTACK];
    if (volume != 0) {
        volume->colliderFlags |= (u64)0x8000 << 28;
    }
    volume = self->attackVolumes[ATTACK_VOLUME_DIVE_COLLECTION];
    if (volume != 0) {
        volume->colliderFlags |= (u64)0x8000 << 28;
    }
    volume = self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL];
    if (volume != 0) {
        volume->colliderFlags |= (u64)0x8000 << 28;
        if (self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL]->linkRecord == 0) {
            self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL]->linkRecord = (LinkRecord*)AllocateZeroedFrontMemory(0xC0);
        }
        self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL]->linkRecord->flags |= 8;
        self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL]->linkRecord->followed = 0;
    }
    if (self->stateNodes[8] == 0) {
        self->stateNodes[8] = self->stateNodes[2];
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

#undef PS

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

// The player's upright torque: the ramp profile blended by the ground speed and scaled by 0x634
// (g_steeringRampProfileSlow alone off the ground), the tilt and the heading to the goal matrix 0x660, the
// two speeds ApproachValueClampingVelocity gives, the torque that reaches them in one step,
// and the pull to the pivot. The two speeds are scalars whose addresses are passed, so they
// live in the frame's last slots (put there after every local); an array of two would be a
// local below the product's locals.
void ApplyPlayerDefaultSteering(Player* self)
{
    Vec4 axis;
    Vec4 axis2;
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
    f32 tilt = TiltRotation(&rot, &turn, self->rot, goal->r[2], &axis);
    f32 heading = ComputeAngleBetweenVectors(&rot.r[0], &goal->r[0], &axis2);
    u128 up = Vu0::Q(goal->r[2]);
    if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(axis2), up)) < 0.0f) {
        heading = -heading;
    }
    Vu0::Q(axis2) = up;
    // The spin that reaches both in a step, applied as a torque.
    f32 tiltRate = SplitVectorAlongAxis(&self->angularVelocity, &axis, &along, &rest);
    f32 headingRate = Vu0::ToFloat(Vu0::Dot(Vu0::Q(rest), Vu0::Q(axis2)));
    ApproachValueClampingVelocity(0.0f, tiltRate, tilt, g_gameClock.dt, &g_playerTiltRampProfile, &tiltSpeed);
    ApproachValueClampingVelocity(0.0f, headingRate, heading, g_gameClock.dt, &ramp, &headingSpeed);
    f32 dt = g_gameClock.dt;
    Vu0::Q(spin) = Vu0::MulXSum(Vu0::Q(axis), Vu0::ScalarAt(tiltSpeed), Vu0::Q(axis2), Vu0::ScalarAt(headingSpeed));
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

// The player's per-step physics: steps the collider, then applies the steering of the current
// state: states 2, 3, 7, 4 and 6 have their own step functions, state 13 steers by its sub-state,
// state 9 holds against gravity for the first quarter second, state 11 does nothing, and the rest
// use ApplyPlayerDefaultSteering.
void StepPlayer(Player* self, f32 t)
{
    Mat3 frame;
    s128 level;
    s128 levelWord;
    s128 gain;
    StepCollider(self, t);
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
            // Rolling: spin about the axis across the heading, at the speed the stick asks for.
            ComputePolarOffset((Vec3*)&frame.r[0], self->heading + 1.5707964f, self->stickLevel * g_rollSpeed / self->sphereRadius, 0.0f);
            u8* table = (u8*)g_rollSpinGain;
            StoreFloatAsQuadword((u128*)&levelWord, self->stickLevel);
            level = levelWord;
            CopyQuadword((u128*)&gain, table);
            s128 prod = ScaleQuadword(level, gain);
            SteerAlongDirection(self, &frame.r[0], &frame.r[1], prod, t);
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
            SteerColliderTowardPosition(self, 0, 0, (Vec4*)&g_zeroVector, g_keySceneStopGain, t);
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

// Fills in the friction and bounce of a contact for the player from its state: state 13 uses two
// fixed rates, state 7 none, a contact the player can stand on (virtual method 90) a fixed
// friction, and state 4 other fixed rates for most sub-states. The friction is divided by the
// gravity scale at the end.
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
        if (subState == 0x28 || subState == 0x31) {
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

// In state 4 with flag 0x10, lowers the contact limit to the weight (mass times gravity), scaled by
// the frame time with flag 1; in other states uses the collider's clamp.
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

// Carries out what was asked of the player since the last frame, by flags: 8 takes the jump kind, 1
// sets the state and sub-state, 2 the aim mode, 0x10 runs the callback.
void ApplyPendingPlayerStateRequest(Player* self)
{
    s32 flags = self->pendingFlags;
    if (flags == 0) {
        return;
    }
    if (flags & 8) {
        self->pendingFlags = flags & ~8;
        self->jumpKind = self->pendingJumpKind;
    }
    if (self->pendingFlags & 1) {
        SetPlayerState(self, self->pendingState, self->pendingSubState);
    }
    if (self->pendingFlags & 2) {
        SetPlayerCaneMode(self, self->pendingCaneMode);
    }
    if (self->pendingFlags & 0x10) {
        RunPlayerCallback(self);
    }
}

// Frees the player's chain of pooled contacts and, for the states that are pinned to something,
// puts a contact back: state 7 pins to the path, state 6 to the target, and state 8 (holding a
// ledge) adds an object contact at the ledge point, offset by the ledge slack and the hand offset.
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

// Outside state 0xD uses the collider's test. In state 0xD a contact counts as ground when its
// normal points up enough (z 0.7 or more on the side) and its kind is 4 to 6 on side 0.
s32 IsPlayerGroundContact(Player* self, BodyContact* contact, s32 idx)
{
    if (self->state != PLAYER_STATE_ROLL) {
        return IsTurningColliderGroundContact(self, contact, idx);
    }
    f32 scale = g_contactSideSigns[idx];
    if (contact->normal.z * scale < 0.7f) {
        return 0;
    }
    s32 kind = contact->kind;
    if (kind < 7) {
        if (kind >= 4) {
            return idx == 0;
        }
    }
    return 0;
}

// The player's contact resolution for one end of a contact. In state 4, the lowest-vertex contact
// takes the heading velocity's part along the surface. In other states but 0xD, a ground contact
// goes through the turning collider's resolution, and a contact on the player's own part gets the
// velocity of the player's spin at the point subtracted.
void ResolvePlayerContact(Player* self, BodyContact* contact, s32 idx)
{
    ContactEnd* end = &contact->end[idx];
    if (self->state == PLAYER_STATE_HURT) {
        if (contact->kind == 1 && idx == 0 && (Vec4*)contact->featureEnd0 == self->lowestVertex) {
            Vec4 tangential;
            u128 heading = Vu0::Rotate(self->headingMatrix, Vu0::Q(self->headingVelocity));
            Vu0::Q(tangential) = Vu0::Sub(heading, Vu0::MulX(Vu0::Q(contact->normal), Vu0::Dot(heading, Vu0::Q(contact->normal))));
            Vu0::Q(contact->end[0].velocity) = Vu0::Add(Vu0::Q(contact->end[0].velocity), Vu0::Q(tangential));
        }
    } else if (self->state != PLAYER_STATE_ROLL) {
        if (((s32 (*)(Player*, BodyContact*, s32))self->desc06()->isGroundContact)(self, contact, idx)) {
            ResolveTurningColliderGroundContact(self, contact, idx);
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

// The player's message handler, after the switched collider's: kinds 5 and 7 (an animation player
// ended) queue the follow-up state or aim mode, kind 0x13 is an animation marker (spin rate, focus
// hold, root motion, effects, flags by code), kinds 0xA and 0xB set or clear the hit collider, and
// kind 2 releases the player to state 2 when the object it is bound to goes away.
void HandlePlayerNotification(Player* self, s32 kind, PlayerNotification* msg)
{
    HandleSwitchedColliderNotification(self, kind, msg);
    switch (kind) {
    // An animation player ended: queue the state that follows the finished clip.
    case 5:
        if ((void*)msg == self->caneAnimPlayer) {
            self->pendingFlags |= 2;
            if (self->caneMode == PLAYER_CANE_MODE_CLIMB_GRAB) {
                self->pendingCaneMode = PLAYER_CANE_MODE_CLIMB;
            } else {
                self->pendingCaneMode = PLAYER_CANE_MODE_NONE;
            }
        } else if ((void*)msg == self->stateAnimPlayer) {
            switch (self->state) {
            case PLAYER_STATE_CLIMB:
                if (self->subState == PLAYER_SUBSTATE_CLIMB_TURN || self->subState == PLAYER_SUBSTATE_CLIMB_GRAB) {
                    self->pendingState = 7;
                    self->pendingSubState = 0x18;
                    self->pendingFlags |= 1;
                }
                break;
            case PLAYER_STATE_AIR:
                if (self->subState != PLAYER_SUBSTATE_JUMP_ATTACK) {
                    if (self->subState != PLAYER_SUBSTATE_DIVE_COLLECTION) {
                        break;
                    }
                }
                self->pendingState = 2;
                self->pendingSubState = 2;
                self->pendingFlags |= 1;
                break;
            case PLAYER_STATE_BINOCUCOM:
                if (self->subState == PLAYER_SUBSTATE_BINOCUCOM_RAISE) {
                    self->pendingState = 0xC;
                    self->pendingSubState = 0x22;
                    self->pendingFlags |= 1;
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
                self->pendingSubState = -1;
                self->pendingState = 0;
                self->pendingFlags |= 1;
                break;
            case PLAYER_STATE_HURT:
                self->pendingFlags |= 0x10;
                break;
            }
        }
        break;
    // Kind 7 from the state clip [inference: it looped]: the eight-way blend picks its half again.
    case 7:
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
    case 0x13: {
        PlayerNoticePlayer* animPlayer = (PlayerNoticePlayer*)msg->source;
        if (animPlayer != (void*)self->stateAnimPlayer && animPlayer != (void*)self->caneAnimPlayer) {
            void* walker = self->stateWalker;
            if (walker == 0 || animPlayer != (void*)((StateWalker*)walker)->player) {
                break;
            }
        }
        switch (msg->code) {
        // Root motion: set the velocity from the clip's moved track.
        case 0x138: {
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
        case 0x13C:
            if (self->subState == PLAYER_SUBSTATE_DIVE_COLLECTION) {
                self->spinTargetRate = (f32)g_spinTargetRateSubState8;
            } else {
                self->spinTargetRate = (f32)g_spinTargetRateDefault;
            }
            break;
        case 0x13D:
            self->spinTargetRate = 0;
            break;
        case 0x13A:
            self->holdFocus = 1;
            break;
        case 0x13B:
            Vu0::Q(self->poseOffset) = Vu0::Sub(Vu0::Q(self->focusPoint), Vu0::Q(self->pos));
            self->holdFocus = 0;
            self->poseOffset.z = 0.0f;
            break;
        // Key scene: send an effect (0x1A) from Sly to each key collected so far.
        case 0x13E: {
            f32 left = GetAnimationMarkerTime(((PlayerNoticePlayer*)self->stateAnimPlayer)->anim, 0x140) - msg->time;
            self->data.effectCount = 0;
            s32 most = g_currentEpisode->keysFound;
            s32 count = ((WalkerHost*)self->walkerHost)->count;
            s32 keyCount = MinOfCounts(count, most);
            for (s32 i = 0; i < keyCount; i++) {
                WalkerHost* host = ((WalkerHost*)self->walkerHost)->list[i];
                Effect* fx = CreateEffect(0x1A, 0);
                self->data.effects[self->data.effectCount++] = fx;
                if (fx != 0) {
                    f32 nearest = 300.0f;
                    fx->vt->init(fx, (u8*)&self->data.trailSources[0]->worldPos, g_keyEffectScale, 0);
                    AddEffectListener(fx, self);
                    PlacedObject* to = (PlacedObject*)host->keyTarget;
                    f32 distance = Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vu0::Q(to->worldPos), Vu0::Q(self->data.trailSources[0]->worldPos))));
                    fx->object = to;
                    distance = nearest >? distance;
                    fx->life = left <? (distance * 0.00055555557f);
                    fx->acceleration = g_currentWorld->gravity;
                    fx->source = self->data.trailSources[0];
                }
            }
            break;
        }
        // Key scene: the keys open their locks (all found, or not yet), and effects fly back.
        case 0x140: {
            s32 i;
            for (i = 0; i < ((WalkerHost*)self->walkerHost)->count; i++) {
                WalkerHost* host = ((WalkerHost*)self->walkerHost)->list[i];
                s32 most = g_currentEpisode->keysFound;
                if (i < most) {
                    if (!(most < ((WalkerHost*)self->walkerHost)->count)) {
                        SetStateWalkerTarget((StateWalker*)host->walker, 0x22F);
                    } else {
                        SetStateWalkerTarget((StateWalker*)host->walker, 0x230);
                    }
                } else {
                    SetStateWalkerTarget((StateWalker*)host->walker, 0x231);
                }
            }
            if (!(g_currentEpisode->keysFound < ((WalkerHost*)self->walkerHost)->count)) {
                SetStateWalkerTarget((StateWalker*)(((WalkerHost*)self->walkerHost)->groupWalker), 0x22F);
                g_currentEpisode->flags |= ((WalkerHost*)self->walkerHost)->levelFlag;
            } else {
                SetStateWalkerTarget((StateWalker*)(((WalkerHost*)self->walkerHost)->groupWalker), 0x230);
            }
            f32* marker = (f32*)FindAnimationMarkerEvent(((PlayerNoticePlayer*)self->stateAnimPlayer)->anim, 0x13F);
            if (marker == 0) {
                break;
            }
            f32 left = marker[0] - ((PlayerNoticePlayer*)self->stateAnimPlayer)->time;
            self->data.effectCount = 0;
            s32 most = g_currentEpisode->keysFound;
            s32 count = ((WalkerHost*)self->walkerHost)->count;
            s32 keyCount = MinOfCounts(count, most);
            for (i = 0; i < keyCount; i++) {
                WalkerHost* host = ((WalkerHost*)self->walkerHost)->list[i];
                Effect* fx = CreateEffect(0x1A, 0);
                self->data.effects[self->data.effectCount++] = fx;
                if (fx != 0) {
                    f32 nearest = 300.0f;
                    fx->vt->init(fx, (u8*)&((PlacedObject*)host->keyTarget)->worldPos, 1.0f / g_keyEffectScale, 0);
                    AddEffectListener(fx, self);
                    f32 distance = Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vu0::Q(((PlacedObject*)host->keyTarget)->worldPos), Vu0::Q(self->data.trailSources[0]->worldPos))));
                    fx->object = self->data.trailSources[0];
                    distance = nearest >? distance;
                    f32 life = left <? (distance * 0.0016666667f);
                    fx->life = life;
                    fx->acceleration = g_currentWorld->gravity;
                    fx->source = host->keyTarget;
                    fx->start = g_gameClock.time + (left - life);
                }
            }
            break;
        }
        case 0x15E:
            self->pressArmed = 1;
            break;
        case 0x15F:
            self->pressArmed = 0;
            break;
        case 0x144:
            self->pendingFlags |= 0x10;
            break;
        case 0x143:
            self->nextAttackAllowed = 1;
            break;
        }
        break;
    }
    // Entered or left a containing collider.
    case 0xA:
        if (msg->obj == self) {
            self->containingCollider = (Collider*)msg->source;
            for (u32 slot = 0; slot < 8; slot++) {
                self->hitStamps[slot].time = 0;
            }
        }
        break;
    case 0xB:
        if (msg->obj == self && msg->source == self->containingCollider) {
            self->containingCollider = 0;
        }
        break;
    // The object Sly holds (hook, path, spire or rail) goes away: drop him.
    case 2: {
        void* held;
        switch (self->state) {
        case PLAYER_STATE_SWING:
            held = self->boundObject;
            goto check;
        case PLAYER_STATE_CLIMB:
            held = self->aimCurve;
            goto check;
        case PLAYER_STATE_CONTEXT:
            if (self->contextMode == PLAYER_CONTEXT_MODE_RAIL) {
                goto pushed;
            }
            if (self->contextMode != PLAYER_CONTEXT_MODE_SPIRE) {
                break;
            }
            held = self->targetNode;
        check:
            if (held == (void*)msg) {
                DropPlayerFromHold(self);
            }
            break;
        pushed:
            if (self->targetTrack == (void*)msg) {
                DropPlayerFromHold(self);
            }
            break;
        }
        break;
    }
    }
}
#undef PS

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

// Poses the player's rig parts each frame. On a track in state 6 (sub-state 0x10, aim mode 4 or 5)
// the rig gets one of two fixed poses. Then the motion of what the player stands on or rides
// (ground contact, target node, track) is turned into an offset for the lead part and two others
// through a pull curve; on a rail the path lean and its three blend weights are eased too.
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
    Vec4 rest;
    Vec4 pos;
    Vec4 vel;
    Vec4 along;
    Vec4 side;
    Vec4 work;
    Vec4 push;
    // Find what Sly stands on or rides, and the point he touches it at.
    Vu0::Q(rest) = Vu0::Q(g_zeroVector);
    PlacedObject* frame = 0;
    Vec4* at = 0;
    PosedPart* lead = (PosedPart*)self->rigAttachment;
    if (lead == 0 || lead->state == -1)
        return;
    switch (self->state) {
    case PLAYER_STATE_STAND:
        if (self->groundContact != 0) {
            frame = (PlacedObject*)self->groundContactPart;
            at = &self->groundContactPoint;
        }
        break;
    case PLAYER_STATE_CONTEXT:
        if (self->subState == PLAYER_SUBSTATE_CONTEXT_IDLE) {
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_SPIRE: {
                ListedPointObject* rec = self->targetNode;
                frame = (PlacedObject*)rec->parent;
                ConvertPositionToWorld(rec, &pos);
                at = &pos;
                break;
            }
            case PLAYER_CONTEXT_MODE_RAIL: {
                Rail* rec = self->targetTrack;
                PathCurve* curve = rec->curve;
                frame = (PlacedObject*)rec->parent;
                if (curve->vt->sampleAtTime != 0)
                    ((void (*)(PathCurve*, f32, Vec4*, Vec4*))curve->vt->sampleAtTime)(curve, self->trackPos, &pos, &vel);
                TransformPointBetweenFrames(frame, 0, &pos, &pos);
                at = &pos;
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
                        f32 lo = *curve->lengths;
                        if (ahead < lo)
                            ahead = lo;
                        else if (len < ahead)
                            ahead = len;
                    }
                    SampleCurveDirection(curve, frame, ahead, &vel);
                    *(u128*)&work = Vu0::FromFloat(speed);
                    Vu0::Q(side) = Vu0::MulX(Vu0::DivX(Vu0::Q(vel), Vu0::Length(Vu0::Q(vel))), *(const u128*)&work);
                    Vu0::Q(rest) = Vu0::Sub(Vu0::Q(side), Vu0::Q(along));
                    if (self->pathLeanBlend != 0) {
                        u128 normal = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(vel));
                        Vu0::Q(work) = Vu0::DivX(normal, Vu0::Length(normal));
                        f32 turn = ClampBetween(SplitVectorAlongAxis(&rest, &work, 0, &rest) / g_followPullRange, -1.0f, 1.0f);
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
    ComputeObjectMotionInFrame(frame, 0, at, &vel, 0, 0, 0);
    TransformPointBetweenFrames(0, (PlacedObject*)frame, at, &along);
    Vu0::Q(side) = Vu0::Zero();
    TransformPointAtTime(frame, 0, g_motionLookaheadTime, &along, 0, &side, 0);
    Vu0::Q(work) = Vu0::DivX(Vu0::Sub(Vu0::Add(Vu0::Q(rest), Vu0::Q(side)), Vu0::Q(vel)), Vu0::ScalarAt(g_motionLookaheadTime));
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

// Measures a foot probe for a part, only when the state's animation has changed since the record
// was filled: samples the animation (at its marker 0x142 time, or 0) for the foot, the part and the
// body, then stores in the record the probe's start, the segment's ends, the radius (the body's two
// extents plus 10) and the first collider span hit by the segment.
void MeasurePlayerFootProbe(void* self, void* footTip, void* legPart, void* part, f32 footLift, void* record)
{
    Player* player = (Player*)self;
    ProbeHolder* leg = (ProbeHolder*)legPart;
    ProbeRecord* rec = (ProbeRecord*)record;
    ProbeNode* node;
    // The clip that drives Sly now: the state walker's, or the cane's during a standing attack.
    if (player->state == 0) {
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
    f32* found = (f32*)FindAnimationMarkerEvent(node->animation, 0x142);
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
    if (self->groundContact != 0 && probe->segmentEnd.z < -85.0f) {
        return 0;
    }
    return 1;
}

// The per-frame update of PLAYER_STATE_STAND: turns the heading toward the aim target or, standing on a moving
// object, with its spin (limited to 10), then measures and tests both foot probes. The first time
// one finds no ground, it moves the state walker to its entry 0x148 and latches that with edgeEntered.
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
    if (self->footPartA == 0) return;
    u8* probeA = (u8*)&self->footProbeA;
    f32 footLift = 5.0f;
    MeasurePlayerFootProbe(self, self->footTipA, self->legPartA, self->footPartA, footLift, probeA);
    u8* probeB = (u8*)&self->footProbeB;
    MeasurePlayerFootProbe(self, self->footTipB, self->legPartB, self->footPartB, footLift, probeB);
    if (ProbePlayerFootGround(self, probeA, self->footPartA) != 0) {
        if (ProbePlayerFootGround(self, probeB, self->footPartB) != 0) return;
    }
    if (self->edgeEntered != 0) return;
    if (self->stateGraph == 0) return;
    if (FindStateEntryIndex((StateGraph*)self->stateGraph, PLAYER_WALKER_ENTRY_EDGE) >= 0) TeleportStateWalker((StateWalker*)self->stateWalker, PLAYER_WALKER_ENTRY_EDGE);
    self->edgeEntered = 1;
}

// Launches the player along a ballistic arc to target (starting 75 units below its position, at the
// given angle), unless it is in state 4; then goes to state 2 and scales the jump speed, clearing
// f2498 when scale is 0.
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

// Drops the player from a hook or a climb (jump kind 1), or from a context move with target mode 4
// or 5, into the air (PLAYER_SUBSTATE_FALL).
void DropPlayerFromHold(Player* self)
{
    s32 state = self->state;
    if (state != 6) {
        if (state < 7) {
            if (state == 3) {
                goto act;
            }
        } else if (state == 7) {
            goto act;
        }
        return;
    act:
        self->jumpKind = 1;
        SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
    } else {
        s32 mode = self->contextMode;
        if (mode >= 6) {
            return;
        }
        if (mode < 4) {
            return;
        }
        SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
    }
}

// Builds the rotation of the spin part (armPartB) at a point in the frame: the player's rotation turned
// by the spin angle minus the rate times the frame time times t (about the z axis in sub-state 8,
// the x axis otherwise), then combined with the part's own rotation, into *out.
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

// The player's draw-time pose: eases the two scale factors (f2724, f2728) toward 1, or toward fixed
// values in state 6 mode 3 when no object is active, and scales the transform while they are under
// 1. It then sets the bounds radius to 500, adds a trail point (from the spin part while spinning)
// and, except in state 12 sub-state 0x22, applies the transform to the object.
void BlendPlayerPose(Player* self, void* camera, void* transform)
{
    ScaledTransform out;
    Vec4 pos;
    Mat3 turned;
    Mat3 spinRotation;
    if (self->flags & (0x8000ULL << 17)) {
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
        u128 r0 = Vu0::Q(spinRotation.r[0]);
        u128 r1 = Vu0::Q(spinRotation.r[1]);
        u128 r2 = Vu0::Q(spinRotation.r[2]);
        Vu0::Q(pos) = Vu0::RotateRows(r0, r1, r2, Vu0::Q(cane->pos));
        Vu0::Q(pos) = Vu0::Add(Vu0::Q(((Collider*)self->armPartB)->worldPos), Vu0::Q(pos));
        MulRotationCopied(&turned, spinRotation, *caneRotation);
        AddTrailPoint(&self->trail, &pos, &turned, 0, self->spinRate, g_gameClock.dt);
        ((Collider*)self->armPartB)->flags |= (0x8000ULL << 17);
    } else {
        s32 flag;
        switch (self->state) {
        case PLAYER_STATE_SWING:
        case PLAYER_STATE_HURT:
        case PLAYER_STATE_CLIMB:
            flag = 1;
            break;
        default:
            flag = 0;
            break;
        }
        AddTrailPoint(&self->trail, 0, 0, flag, 0.0f, g_gameClock.dt);
    }
    if (self->state == PLAYER_STATE_BINOCUCOM && self->subState == PLAYER_SUBSTATE_BINOCUCOM_LOOK) {
        return;
    }
    if (g_currentWarpPage != 0 && (u32)(g_currentWarpPage->mode - 2) < 2) {
        return;
    }
    ApplyPlacedObjectTransform(self, (Camera*)camera, (ScaledTransform*)transform);
    ((Collider*)self->armPartB)->flags &= ~(0x8000ULL << 17);
}

// Recomputes the collider frame, then the two follow probes toward the linked parts (f610 and
// f614), or marks them invalid when there are none or the player is in state 6 with target mode 7.
void RecomputePlayerFrame(Player* self)
{
    RecomputeTurningColliderFrame(self);
    if (self->state == PLAYER_STATE_CONTEXT && self->contextMode == PLAYER_CONTEXT_MODE_VAULT) {
        self->footProbeB.valid = 0;
        goto clear;
    }
    {
        void* linkA = self->linkPartA;
        if (linkA == 0) {
            self->footProbeB.valid = 0;
            goto clear;
        }
        if (self->linkPartB == 0) {
            self->footProbeB.valid = 0;
            goto clear;
        }
        f32 radius = 6.0f;
        BuildPartProbeTowardLink(self, (PlacedObject*)linkA, linkA, (PlacedObject*)self->legPartA, radius, &self->footProbeA);
        BuildPartProbeTowardLink(self, (PlacedObject*)self->linkPartB, self->linkPartB, (PlacedObject*)self->legPartB, radius, &self->footProbeB);
    }
    return;
clear:
    self->footProbeA.valid = 0;
}

// Draws the player: places the two foot parts at their probe spans, and while the spin is on draws
// the spin part four times at quarter steps of the spin (OrientPlayerSpinPart with t = 0, 0.25,
// 0.5, 0.75). Then, in state 3, updates the link pose, draws the turning collider, queues the trail
// ribbon if it is enabled and queues the marker ring.
void DrawPlayer(Player* self, void* camera, void* transform)
{
    f32 spinRotation[12];
    f32 matrix[20];
    s32 i;

    if (!(self->state == PLAYER_STATE_CONTEXT && self->contextMode == PLAYER_CONTEXT_MODE_VAULT))
    {
        PlacePartAtProbeSpan(self, (PlacedObject*)self->linkPartA, (PlacedObject*)self->linkPartA, &self->footProbeA);
        PlacePartAtProbeSpan(self, (PlacedObject*)self->linkPartB, (PlacedObject*)self->linkPartB, &self->footProbeB);
    }
    if (self->spinAngle != 0.0f || self->spinRate != 0.0f)
    {
        ((PlacedObject*)self->armPartB)->flags &= ~(1ULL << 32);
        BuildPlacedObjectTransform(self, (Quad16*)transform, (ScaledTransform*)matrix);
        matrix[16] *= 0.25f;
        for (i = 0; i < 4; i++)
        {
            OrientPlayerSpinPart(self, (Mat3*)spinRotation, (f32)i * 0.25f);
            BuildMatrixFromRotationAndTranslation((const Vec4*)&((PlacedObject*)self->armPartB)->worldPos, (const Mat3*)spinRotation, (Mat4A*)matrix);
            ((PlacedObject*)self->armPartB)->desc02()->applyTransform((PlacedObject*)self->armPartB, camera, matrix);
        }
        ((PlacedObject*)self->armPartB)->flags |= 0x100000000UL;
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

// Advances the player's spin angle (radians): at the target rate while one is set, wrapped at 2 pi;
// with no target it ramps the angle back to a full turn (spinRate follows the ramp) and zeroes it
// on arrival.
void UpdatePlayerSpin(Player* self)
{
    if (self->spinTargetRate == 0.0f) {
        if (self->spinAngle == 0.0f) {
            return;
        }
    }
    if (self->spinTargetRate != 0.0f) {
        self->spinRate = self->spinTargetRate;
        self->spinAngle = FloatRemainder(self->spinAngle + self->spinTargetRate * g_gameClock.dt, 6.2831855f);
    } else {
        if (self->spinAngle == 0.0f) {
            return;
        }
        f32 angle = ApproachValueWithRamp(self->spinAngle, 6.2831855f, g_gameClock.dt, (RampProfile*)&g_spinRampParams, &self->spinRate);
        self->spinAngle = angle;
        if (angle == 6.2831855f) {
            self->spinAngle = 0.0f;
        }
    }
}

// Filters the player's contact list after collision: contacts with the held object go back to the
// pool unless the other side is of kind 0x46, and contacts with the decoy that method 56
// accepts are moved onto the decoy's chain. In state 8 it also makes the ledge point the ground
// contact and drops the contacts with the ledge's root, except kind 0xB.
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
                        if (other == 0 || IsObjectOfKind((BaseObject*)other, 0x46) == 0) {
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
                        if (contact->kind == 0xB) {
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
// electric roll and gives back the first that is attached, with *outGroup set to its group (0, 1, 2, 2,
// 1 for those); null when none is.
Collider* FindFirstAttachedAttackVolume(Player* self, s32* outGroup)
{
    Collider* volume = self->attackVolumes[ATTACK_VOLUME_CANE];
    if (volume != 0 && IsObjectAttached(volume) != 0) {
        *outGroup = 0;
        return self->attackVolumes[ATTACK_VOLUME_CANE];
    }
    volume = self->attackVolumes[ATTACK_VOLUME_DIVE];
    if (volume != 0 && IsObjectAttached(volume) != 0) {
        *outGroup = 1;
        return self->attackVolumes[ATTACK_VOLUME_DIVE];
    }
    volume = self->attackVolumes[ATTACK_VOLUME_JUMP_ATTACK];
    if (volume != 0 && IsObjectAttached(volume) != 0) {
        *outGroup = 2;
        return self->attackVolumes[ATTACK_VOLUME_JUMP_ATTACK];
    }
    volume = self->attackVolumes[ATTACK_VOLUME_DIVE_COLLECTION];
    if (volume != 0 && IsObjectAttached(volume) != 0) {
        *outGroup = 2;
        return self->attackVolumes[ATTACK_VOLUME_DIVE_COLLECTION];
    }
    volume = self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL];
    if (volume != 0 && IsObjectAttached(volume) != 0) {
        *outGroup = 1;
        return self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL];
    }
    return 0;
}

// The player's collision callback for another collider: adds probe contacts (never in states 3, 7
// and 0xD; in state 4 only for sub-states 0x24, 0x2A and 0x2B; not when probeContactsDisabled is
// set), updates both foot probes' nearest span and, if an attached slot object is on the other
// collider's parent chain, adds the mesh contacts between them.
void CollidePlayerWithObject(Player* self, Collider* part, s32 count, void* nodes, void* last, void* result)
{
    s32 group;
    Collider* volume;
    Collider* cur;

    // Probe contacts, according to the state.
    switch (self->state)
    {
    case 4:
        if (self->probeContactsDisabled == 0)
        {
            switch (self->subState)
            {
            case 0x24:
            case 0x2A:
            case 0x2B:
                AddTurningColliderProbeContact(self, part, last, result);
                break;
            }
        }
        break;
    case 3:
    case 7:
    case 0xD:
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
                if (part->colliderFlags & (1ULL << 40))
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

// 0 in state 3 or 0xD, 3 otherwise.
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
            f32 height = self->cameraHeight;
            f32 lo = self->pos.z + g_cameraHeightMinOffset;
            f32 hi = self->pos.z + g_cameraHeightMaxOffset;
            f32 clamped;
            if (height < lo) {
                clamped = lo;
            } else if (hi < height) {
                clamped = hi;
            } else {
                clamped = height;
            }
            self->cameraHeight = clamped;
            f32 focusHeight = clamped + 125.0f;
            if (g_camera->snapping != 0) {
                pose->position.z = focusHeight;
            } else {
                f32 eased = ApproachValueWithRamp(last.z, focusHeight, g_gameClock.dt, (RampProfile*)g_heightApproachRamp, 0);
                pose->position.z = eased;
                f32 zlo = self->pos.z + g_cameraPoseMinOffset;
                f32 zhi = self->pos.z + g_cameraPoseMaxOffset;
                f32 limited;
                if (eased < zlo) {
                    limited = zlo;
                } else if (zhi < eased) {
                    limited = zhi;
                } else {
                    limited = eased;
                }
                pose->position.z = limited;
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
        f32* range = (f32*)&g_unitRange;
        f32 lo = range[0];
        f32 hi = range[1];
        f32 clamped;
        if (weight < lo) {
            clamped = lo;
        } else if (hi < weight) {
            clamped = hi;
        } else {
            clamped = weight;
        }
        weight = clamped;
        pose->weight = pose->weight * weight;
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
    // Where the camera looks while sneaking along a wall: ahead or behind along the curve (or
    // the facing) by the peek weight, or at Sly.
    switch (self->onOffPhase) {
    case 1 ... 2: {
        TargetCurve* track = self->targetCurve;
        if (track != 0) {
            f32 limit;
            if (self->onOffPhase == 1) {
                PathCurve* path = track->curve;
                limit = self->targetCurvePos + self->sneakPeakWeight * (self->sneakPeakWeight * 125.0f);
                if (path->wrap == 0) {
                    f32 top = path->lengths[path->count - 1];
                    if (track->openEnds & 2) {
                        top = top + 100.0f;
                    }
                    limit = top <? limit;
                }
            } else {
                PathCurve* path = track->curve;
                limit = self->targetCurvePos - self->sneakPeakWeight * (self->sneakPeakWeight * 125.0f);
                if (path->wrap == 0) {
                    f32 bottom = path->lengths[0];
                    if (track->openEnds & 1) {
                        bottom = bottom - 100.0f;
                    }
                    limit = bottom >? limit;
                }
            }
            Vec4 point;
            PathCurve* curve = self->targetCurve->curve;
            if (curve->vt->sampleAtLength != 0) {
                curve->vt->sampleAtLength(curve, limit, &point, 0);
            }
            TransformPointBetweenFrames((PlacedObject*)self->targetCurve->parent, 0, &point, &self->cameraLookPoint);
            self->cameraLookPoint.z = self->cameraLookPoint.z + 125.0f;
        } else {
            Vec4 lead;
            if (self->onOffPhase == 1) {
                Vu0::Q(lead) = Vu0::FromFloat(self->sneakPeakWeight * (self->sneakPeakWeight * 125.0f));
                Vu0::Q(self->cameraLookPoint) = Vu0::Add(Vu0::Q(self->worldPos), Vu0::MulX(Vu0::Q(self->worldRot.r[1]), Vu0::Q(lead)));
            } else {
                Vu0::Q(lead) = Vu0::FromFloat(self->sneakPeakWeight * (self->sneakPeakWeight * 125.0f));
                Vu0::Q(self->cameraLookPoint) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::MulX(Vu0::Q(self->worldRot.r[1]), Vu0::Q(lead)));
            }
            self->cameraLookPoint.z = self->cameraLookPoint.z + 50.0f;
        }
        break;
    }
    case 0:
        self->cameraLookPoint = self->worldPos;
        self->cameraLookPoint.z = self->cameraLookPoint.z + 50.0f;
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
    f32 base = 30.0f;
    f32 len = path->vt->endLength(path) - base;
    f32 span = (len - base) * 0.5f;
    f32 reach = MinF(span, 300.0f);
    f32 lowEdge = reach + base;
    f32 highEdge = len - reach;
    f32 at = self->targetCurvePos;
    f32 depth;
    f32 force;
    if (at < lowEdge) {
        f32 fraction = (lowEdge - at) / reach;
        depth = ClampBetween(fraction, 0.0f, 1.0f);
        force = -depth * depth * 150.0f;
    } else if (highEdge < at) {
        f32 fraction = (at - highEdge) / reach;
        depth = ClampBetween(fraction, 0.0f, 1.0f);
        force = depth * depth * 150.0f;
    } else {
        force = 0.0f;
    }
    OnOffObject* target = self->ownOnOffObject;
    f32* slot = &target->cameraBlock.orbitPoly[0];
    self->ownOnOffObject->cameraBlock.orbitPoly[0] = ApproachValueWithRamp(*slot, force, g_gameClock.dt, (RampProfile*)g_forceApproachRamp, 0);
}

// Does the switched collider's activation and selects again the power-up the save remembers
// (none when activator is null).
void SetPlayerTracked(Player* self, void* activator)
{
    HandleSwitchedColliderActivation(self, activator);
    s32 id;
    if (activator != 0) id = g_saveData->lastPowerUp;
    else id = -1;
    SelectPowerUp(id);
}

// Whether there is ground within offset of the player's lowest vertex: gathers the colliders in the
// box from that vertex to vertex + offset and gives 1 if any span they give along that segment has
// a surface normal with z above 0.7 (a walkable slope), 0 otherwise.
s32 HasFloorAtPlayerOffset(Player* self, Vec4* offset)
{
    s32 count;
    Collider** list;
    Vec4 from;
    Vec4 to;
    ColliderSpan spans[8];
    s32 i = 0;
    PushBackMemoryMark();
    from = *self->lowestVertex;
    Vu0::Q(to) = Vu0::Add(Vu0::Q(*self->lowestVertex), Vu0::Q(*offset));
    GatherCollidersInBox(self->world, self, &from, &to, 0, 0, &count, &list);
    for (; i < count; i++) {
        s32 spanCount = CollectColliderSpans(list[i], &from, &to, 8, spans);
        for (s32 j = 0; j < spanCount; j++) {
            ColliderSpan* span = &spans[j];
            if (span->time[0] != 0.0f && ((Vec4*)&span->q[2])->z > 0.7f) {
                PopBackMemoryMark();
                return 1;
            }
        }
    }
    PopBackMemoryMark();
    return 0;
}

// Slot 73 of class 0x07: the player's control for a frame. Without control (an activation queued, the
// entry queue running) the pad is a cleared record. It works out a jump (the pad's 0x40 bit near a
// floor), a fall and a step skip, then changes state until the state it chooses is the one it is in,
// and runs the state's own control. A 0x40 press without a jump stamps 0x2284, except in state 4
// (the goto, past the stamp). In the
// default case the offset is stored through a cast, so its address is not a register CSE hands on to
// the call, which retail computes after the time test.
void ControlPlayer(Player* self, PadRecord* pad, f32 dt)
{
    // A stick push or a face button lets go of anything the animation carries; otherwise the
    // frame is ignored.
    if (HasAnimationDrivenAttachment(self)) {
        if (!(0.0f < pad->stickMagnitude) && (pad->flags & 0xF0) == 0) {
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
        if ((g_padRecord.flags & 0x800) && g_screenFadeMode == SCREEN_FADE_MODE_IDLE) {
            s32 start = queue->entryIndex;
            if (start >= 0) {
                for (s32 i = start; i < queue->entryCount; i++) {
                    QueueEntry* entry = &((QueueEntry*)queue->buffer)[i];
                    if (entry->kind == 1) {
                        BaseObject* object = FindFirstObjectById(queue->world, 0x104, entry->id, (void*)queue->lastFoundObject);
                        if (object != 0 && IsObjectOfKind(object, 0x74)) {
                            StartLevelFade(&g_loadedLevelKey, object->id, SCREEN_FADE_STYLE_SLOW);
                            ClearPadPressedBits(&g_padRecord, 0x800);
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
    if (pad->flags & 0x40) {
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
            goto held;
        case PLAYER_STATE_WALK_EIGHT_WAY:
        default: {
            Vec4 probe;
            *(u128*)&probe = Vu0::MulX(Vu0::Q(g_unitZVector), Vu0::Scalar(-self->probeDepth - 60.0f));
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
    s32 aim = pad->buttons & 0x20;
    s32 modeKey = 0;
    // Gather the other inputs: the stick, Circle held (0x20) and Triangle with the Dive power-up.
    if (pad->flags & 0x10) {
        modeKey = g_selectedPowerUp == POWER_UP_DIVE;
    }
    UpdatePowerUps(self, pad);
    // L1/R1 (0xC) skips the current caption, opens the pending step sequence, or asks to
    // close the Binocucom.
    if (!IsTopCameraController((CameraController*)((u8*)&g_camera->baseController))) {
        PadRecord* routedPad = (g_padRouting & 4) ? &g_padRecord : &g_blankPadRecord;
        StepSequence* seq = (StepSequence*)g_binocucomScreen.sequence;
        if (seq != 0 && seq->state == 3 && seq->buttonSkipBlocked == 0 && (routedPad->flags & 0xC) && *(s32*)seq->playedSlot != 0) {
            if (self->state == PLAYER_STATE_BINOCUCOM) {
                self->pendingCaption = 0;
                skipStep = 1;
            }
            SkipRemainingSteps((StepSequence*)g_binocucomScreen.sequence);
            ClearPadPressedBits(routedPad, 0xC);
        } else if (self->f2BD4 != 0 || (pad->flags & 0xC)) {
            if (self->state == PLAYER_STATE_BINOCUCOM) {
                if (g_binocucomScreen.sequence == 0) {
                    self->pendingCaption = 0;
                    skipStep = 1;
                }
            } else if (g_binocucomScreen.sequence == 0) {
                if ((pad->flags & 4) && g_playerStepSequence != 0 && (self->f2BD4 == 0 || g_playerStepSequence->mode == 1)) {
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
        case 4:
            if (HasLuckyCharm()) {
                if (pad->flags & 0x40) {
                    ClearPadPressedBits(pad, 0x40);
                    self->buttonPressTime = g_gameClock.time;
                }
            }
            if (self->pressArmed != 0 && g_gameClock.time - self->buttonPressTime < g_playerCallbackWindow[0]) {
                RunPlayerCallback(self);
                state = self->state;
                sub = self->subState;
            }
            break;
        // Stand: jump, fall, dive, a Circle target, the Binocucom, or run when the stick moves.
        case 0:
            if ((self->caneMode == PLAYER_CANE_MODE_RECOIL_A || self->caneMode == PLAYER_CANE_MODE_RECOIL_B) && self->nextAttackAllowed == 0) {
                break;
            }
            if (jump) {
                state = 2;
                sub = 0;
                break;
            }
            if (noFloor) {
                state = 2;
                sub = 2;
                break;
            }
            if (modeKey && (GetUsableVaultRewards() & 2)) {
                state = 10;
                sub = 0x1F;
                break;
            }
            if (aim) {
                target = ChooseNearbyPlayerTarget(self, 0, &self->contextMode);
                if (target != -1) {
                    state = 6;
                    sub = target;
                    break;
                }
                if (pad->flags & 0x20) {
                    StartSoundEffect(0x7E, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect7EVolume, 0.0f, 0.0f, 0, 0);
                }
            }
            if (skipStep) {
                state = 12;
                sub = 0x21;
                break;
            }
            if (moving) {
                state = 1;
                sub = -1;
            }
            break;
        // Run: as standing, back to standing when the stick is released.
        case 1:
            if (jump) {
                state = 2;
                sub = 0;
                self->jumpKind = state;
                break;
            }
            if (noFloor) {
                state = 2;
                sub = 2;
                break;
            }
            if (modeKey && (GetUsableVaultRewards() & 2)) {
                state = 10;
                sub = 0x1F;
                break;
            }
            if (aim) {
                target = ChooseNearbyPlayerTarget(self, 0, &self->contextMode);
                if (target != -1) {
                    state = 6;
                    sub = target;
                    break;
                }
                if (pad->flags & 0x20) {
                    StartSoundEffect(0x7E, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect7EVolume, 0.0f, 0.0f, 0, 0);
                }
            }
            if (skipStep) {
                state = 12;
                sub = 0x21;
                break;
            }
            if (!moving) {
                state = 0;
                sub = -1;
            }
            break;
        // Eight-way walk: always returns to standing unless something else is chosen.
        case 5:
            if (jump) {
                state = 2;
                sub = 0;
                break;
            }
            if (noFloor) {
                state = 2;
                sub = 2;
                break;
            }
            if (aim) {
                target = ChooseNearbyPlayerTarget(self, 0, &self->contextMode);
                if (target != -1) {
                    state = 6;
                    sub = target;
                    break;
                }
                if (pad->flags & 0x20) {
                    StartSoundEffect(0x7E, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect7EVolume, 0.0f, 0.0f, 0, 0);
                }
            }
            if (skipStep) {
                state = 12;
                sub = 0x21;
                break;
            }
            state = 0;
            sub = -1;
            break;
        // Air: once the move allows it, Circle picks a leap target, Square a jump attack, the
        // Dive key a dive collection; a fresh jump starts a double jump.
        case 2: {
            s32 ready = !(sub == 10 || sub == 11 || sub == 13 || sub == 12 || sub == 14 || sub == 15 || sub == 8)
                && (sub != 5 || g_gameClock.time - self->subStateStartTime > 0.05f);
            if (ready) {
                if (pad->flags & 0x20) {
                    ClearPadPressedBits(pad, 0x20);
                    SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
                    sub = ChoosePlayerTargetByCost(self, 0);
                    break;
                }
                if ((sub != 6 || self->jumpSpeed != 0.0f) && (pad->flags & 0x80)) {
                    SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
                    sub = 7;
                    ClearPadPressedBits(pad, 0x80);
                    break;
                }
            }
            if (ready && modeKey && (GetUsableVaultRewards() & VAULT_REWARD_DIVE_COLLECTION)) {
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
                sub = 8;
                break;
            }
            if (jump) {
                sub = 0;
                if (GetUsableVaultRewards() & VAULT_REWARD_PERPETUAL_SLOW) {
                    break;
                }
                if (!(pad->buttons & 0x10)) {
                    self->slowDownHeld = 0;
                }
                break;
            }
            if (falling) {
                sub = 3;
            }
            break;
        }
        // Swing or climb: X jumps off.
        case 3:
        case 7:
            if (jump) {
                state = 2;
                sub = 0;
                self->jumpKind = 1;
            }
            break;
        // Context move: X leaves the barrel, rail or spire; releasing Circle ends the move.
        case 6:
            if (self->contextMode == PLAYER_CONTEXT_MODE_BARREL) {
                if (jump) {
                    state = 2;
                    sub = 5;
                }
                break;
            }
            if (jump) {
                state = 2;
                sub = 0;
                break;
            }
            if (self->contextMode == PLAYER_CONTEXT_MODE_RAIL || self->contextMode == PLAYER_CONTEXT_MODE_SPIRE) {
                break;
            }
            if (modeKey && (GetUsableVaultRewards() & 2)) {
                state = 10;
                sub = 0x1F;
                break;
            }
            if (noFloor) {
                state = 2;
                sub = 2;
                break;
            }
            if (pad->buttons & 0x20) {
                break;
            }
            if (g_padSelectFlags & 1) {
                break;
            }
            state = ChoosePlayerNextState(self);
            sub = -1;
            break;
        case 8:
            if (jump) {
                state = 2;
                sub = 0;
                self->jumpKind = 4;
            }
            break;
        // Binocucom: look once raised, lower when the caption ends or is skipped, then stand.
        case 12:
            if (skipStep) {
                if (self->subState == PLAYER_SUBSTATE_BINOCUCOM_LOOK) {
                    sub = 0x23;
                    PopStackElement(&g_elementStack);
                    break;
                }
            } else if (self->subState == PLAYER_SUBSTATE_BINOCUCOM_LOOK) {
                BinocucomScreen* box = &g_binocucomScreen;
                if (box->state == BINOCUCOM_STATE_OFF || (box->state == BINOCUCOM_STATE_CONVERSATION && box->sequence != 0 && ((StepSequence*)box->sequence)->state == 4)) {
                    sub = 0x23;
                    break;
                }
            }
            if (self->subState == PLAYER_SUBSTATE_BINOCUCOM_RAISE && self->binocucomRaiseAnim == 0 && g_gameClock.time - self->subStateStartTime >= 0.5f) {
                sub = 0x22;
                break;
            }
            if (self->subState == PLAYER_SUBSTATE_BINOCUCOM_LOWER && self->binocucomLowerAnim == 0 && g_gameClock.time - self->subStateStartTime >= 0.25f) {
                state = 0;
                sub = -1;
            }
            break;
        // Roll: ends when Triangle is released after the minimum roll time; steers by the stick.
        case 13:
            if (!(pad->buttons & 0x10) && g_gameClock.time - self->stateStartTime > g_rollMinDuration) {
                sub = 0x38;
                break;
            }
            self->heading = self->stickHeading;
            break;
        case 14:
        case 15:
        case 16:
            if (noFloor) {
                state = 2;
                sub = 2;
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
            f32 phase = WrapModulo((((AnimationPlayer*)self->stateAnimPlayer)->time + g_phaseTimeOffset * ((AnimationPlayer*)self->stateAnimPlayer)->speed) / ((AnimationPlayer*)self->stateAnimPlayer)->anim->length, 1.0f);
            PlayPhaseCrossingSound(self, (f32*)&self->phaseSoundStates[0], phase);
        }
        break;
    case PLAYER_STATE_WALK_EIGHT_WAY:
        UpdateEightEntryBlendWeights(self, self->eightWaySlots, self->eightWayBlend);
        {
            f32 phase = WrapModulo((((AnimationPlayer*)self->stateAnimPlayer)->time + g_phaseTimeOffset * ((AnimationPlayer*)self->stateAnimPlayer)->speed) / ((AnimationPlayer*)self->stateAnimPlayer)->anim->length, 1.0f);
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
                FindClosestPointsOnSegments(&pts[i - 1], &pts[i], &dirs[i - 1], &dirs[i], (f32*)&point, &gap, &closest);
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
    case 2:
    case 3:
    case 13:
    case 14:
    case 15:
    case 16:
        break;
    case 4:
    case 12:
        Vu0::Q(self->headingVelocity) = Vu0::Zero();
        break;
    default: {
        f32 heading;
        f32 speed;
        state = 0;
        ComputeObjectSteeringHeading(g_gameClock.dt, self->heading, self, 0, 0, &heading, 0, &speed);
        if (speed > 0.0f) {
            state = 1;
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
        s32 sub = self->subState;
        if (sub != -1) {
            node = self->subStateNodes[sub];
            if (node == 0) {
                do {
                    s32 fallback = g_stateFallbackChain[sub - 0x24];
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
        s32 sub = self->subState;
        if (sub < 0xE) {
            if (sub >= 0xC) {
                node = self->specialNode;
                break;
            }
        }
    }
    default:
        node = self->stateNodes[self->state];
        break;
    case PLAYER_STATE_ROLL:
        return;
    }
    if (node == 0) {
        node = self->stateNodes[0];
    }
    SetTurningColliderFollowedMesh(self, (Collider*)node, 0);
}

// Sets which of the player's parts are drawn: bit 0 of flags selects the three rig parts and bit 1
// the two foot parts (each part's Attachment::positionMode becomes 9 when on, -1 when off), then tells the five
// objects to refresh through method 0x2B.
void SetPlayerPartLayers(Player* self, s32 flags)
{
    if (self->rigAttachment != 0) {
        s32 rigOn = flags & 1;
        ((Attachment*)self->rigAttachment)->positionMode = rigOn ? 9 : -1;
        ((Attachment*)self->armAttachmentA)->positionMode = rigOn ? 9 : -1;
        ((Attachment*)self->armAttachmentB)->positionMode = rigOn ? 9 : -1;
        s32 footOn = flags & 2;
        ((Attachment*)self->footPartA)->positionMode = footOn ? 9 : -1;
        ((Attachment*)self->footPartB)->positionMode = footOn ? 9 : -1;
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

// An animation argument CreateAnimationPlayer takes: the held object as argument 0x61.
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

// Changes the player's state and sub-state (nothing happens if both are unchanged): runs the
// cleanup for leaving the old ones, then the set-up for the new ones, which picks the animation or
// state graph, sound, part layers and aim mode. It stores them with the time, selects the state's
// animation node and replaces the playing animation.
void SetPlayerState(Player* self, s32 state, s32 sub)
{
    void* walker;
    s32 sound = -1;
    f32 start = 0.0f;
    void* anim = 0;
    f32 speed = 1.0f;
    s32 flag = 1;
    s32 layers = 0;
    s32 walkerId = -1;
    s32 skip = 0;
    walker = 0;

    if (self->state == state && self->subState == sub) {
        return;
    }
    self->pendingFlags &= ~1;
    // Leaving the old state: undo what it set up.
    if (self->state != state) {
        switch (self->state) {
        // Landing: the landing sound, the landing listener of what he lands on, and the cane
        // put away unless he catches a hook or a path.
        case PLAYER_STATE_AIR: {
            self->penalizedTarget = 0;
            if (state != PLAYER_STATE_SWING && state != PLAYER_STATE_CLIMB) {
                StartSoundEffect(0x49, 0, self, 0, 1000.0f, 500.0f, 0.7f, 0.0f, 0.0f, 0, 0);
            }
            self->jumpKind = -1;
            if (self->caneMode == PLAYER_CANE_MODE_REACH && state != PLAYER_STATE_CLIMB && state != PLAYER_STATE_SWING) {
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            }
            if (self->containingCollider == 0) {
                void* listener = 0;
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
                    SendEmptyMessage((MemberObject*)listener);
                }
            }
            if (!(GetUsableVaultRewards() & VAULT_REWARD_PERPETUAL_SLOW)) {
                self->slowDownHeld = 0;
            }
            break;
        }
        case PLAYER_STATE_WALK_EIGHT_WAY:
            self->eightWayHalf = -1;
            break;
        // Off a hook: remember it (so a leap does not pick it again at once), stop listening
        // to it and release the arm and cane poses.
        case PLAYER_STATE_SWING: {
            if (state == PLAYER_STATE_AIR) {
                self->penalizedTarget = self->boundObject;
            }
            TriggerScriptEvent(self->boundObject, 3, 0, 0);
            BaseObject* object = self->boundObject;
            object->desc->removeListener(object, self);
            self->previousBoundObject = self->boundObject;
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            ((Attachment*)self->snapshotPoseFirst)->positionMode = -1;
            ((Attachment*)self->snapshotPoseFirst)->rotationMode = -1;
            PlacedObject* part = (PlacedObject*)self->armPartB;
            part->desc02()->chooseActiveAttachments(part);
            ((Attachment*)self->snapshotPoseSecond)->rotationMode = -1;
            part = (PlacedObject*)self->cane;
            part->desc02()->chooseActiveAttachments(part);
            SetTurningColliderLinkFlag(self, 1);
            if (self->linkSystem != 0) {
                RemoveColliderAttachment(((ColliderAttachment*)self->linkSystem)->target, (ColliderAttachment*)self->linkSystem);
                ReleaseAttachRecords((World*)self->world, (ColliderAttachment*)self->linkSystem);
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
            TriggerScriptEvent(self->aimCurve, 3, 0, 0);
            BaseObject* object = self->aimCurve;
            object->desc->removeListener(object, self);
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
        case PLAYER_STATE_LEDGE_HANG:
            SetFlaggedLinkContactMask(self, (BaseObject*)self->ledgeCollider, 0);
            self->ledgeCollider = 0;
            break;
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
                StartSoundEffect(0x4E, 0, self, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
                SetPartHeldByPlayer(self->heldObject, 0);
                break;
            case PLAYER_CONTEXT_MODE_SPIRE:
                TriggerScriptEvent(self->targetNode, 3, 0, 0);
                self->targetNode->desc->removeListener(self->targetNode, self);
                SetFlaggedLinkContactMask(self, self->targetNode, 0);
                self->heldObject = 0;
                break;
            case PLAYER_CONTEXT_MODE_RAIL:
                TriggerScriptEvent(self->targetTrack, 3, 0, 0);
                self->targetTrack->desc->removeListener(self->targetTrack, self);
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
            self->cameraSpringMode = 0;
            if (self->soundLevelEntry != 0) {
                ReleaseSoundLevel((SoundLevelEntry*)(self->soundLevelEntry));
                self->soundLevelEntry = 0;
            }
            BaseObject* object = self->invisibilityObject;
            if (object != 0) {
                object->desc->removeFromParent(object);
            }
            break;
        }
        case PLAYER_STATE_SCRIPTED:
            SetColliderAnchors(self, 0, 0, 3, 0);
            SetColliderTreeContactsDropped(self, 0);
            break;
        case PLAYER_STATE_DIVE: {
            BaseObject* object = self->attackVolumes[ATTACK_VOLUME_DIVE];
            self->aimTarget = 0;
            self->boundObject = 0;
            if (object != 0) {
                object->desc->removeFromParent(object);
            }
            break;
        }
        case PLAYER_STATE_BINOCUCOM:
            RemoveCameraControllers(g_camera, 0xF, 6, (CameraController*)&g_camera->targetController, self, 0);
            if (D_00270454 != 0) {
                PopStackElement(&g_elementStack);
            }
            break;
        case PLAYER_STATE_KEY_SCENE:
            self->walkerHost = 0;
            self->desc05()->setMode(self, 0);
            break;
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
        case PLAYER_STATE_ROLL:
            self->colliderFlags &= ~((u64)1 << 40);
            self->hook = self->savedHook;
            if (self->stateNodes[13] != 0) {
                SetTurningColliderFollowedMesh(self, (Collider*)self->stateNodes[13], 1);
            }
            break;
        }

        // Entering the new state: its state graph entry, part layers and set-up.
        switch (state) {
        // A hard landing after a long fall plays its own entry.
        case PLAYER_STATE_STAND:
            walkerId = PLAYER_WALKER_ENTRY_STAND;
            self->edgeEntered = 0;
            walker = self->stateGraph;
            if (self->state == PLAYER_STATE_AIR) {
                s32 late = self->landHard;
                if (late == -1) {
                    f32 limit = 0.95f;
                    if (self->subState == PLAYER_SUBSTATE_DOUBLE_JUMP) {
                        limit = 1.25f;
                    }
                    late = limit < g_gameClock.time - self->stateStartTime;
                }
                if (late == 1 && FindStateEntryIndex((StateGraph*)walker, PLAYER_WALKER_ENTRY_LAND_HARD)) {
                    walkerId = PLAYER_WALKER_ENTRY_LAND_HARD;
                } else if (FindStateEntryIndex((StateGraph*)walker, PLAYER_WALKER_ENTRY_LAND)) {
                    walkerId = PLAYER_WALKER_ENTRY_LAND;
                }
            }
            layers = 3;
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            break;
        case PLAYER_STATE_RUN:
            anim = (void*)self->sixWayBlend;
            break;
        case PLAYER_STATE_WALK_EIGHT_WAY:
            anim = (void*)self->eightWayBlend;
            break;
        case PLAYER_STATE_AIR:
            if (self->jumpKind == -1) {
                self->jumpKind = 0;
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
            anim = self->linkBlend;
            self->linkPushTime = g_gameClock.time;
            start = 0.5f;
            SetTurningColliderLinkFlag(self, 0);
            speed = 0.0f;
            ((Attachment*)self->snapshotPoseFirst)->positionMode = 2;
            ((Attachment*)self->snapshotPoseFirst)->rotationMode = 2;
            PlacedObject* part = (PlacedObject*)self->armPartB;
            part->desc02()->chooseActiveAttachments(part);
            ((Attachment*)self->snapshotPoseSecond)->rotationMode = 2;
            part = (PlacedObject*)self->cane;
            part->desc02()->chooseActiveAttachments(part);
            Vec4 pos;
            Mat3 rotA;
            Mat3 rotB;
            f32 heading;
            ComputePlayerLinkPose(self, &pos, &rotA, &rotB);
            Vu0::Q(self->linkPoseOffset) = Vu0::Sub(Vu0::Q(((PlacedObject*)self->armPartB)->pos), Vu0::Q(pos));
            MultiplyMatrices3x3(&rotA, &((PlacedObject*)self->armPartB)->rot, &self->linkArmRotation);
            MultiplyMatrices3x3(&rotB, &((PlacedObject*)self->cane)->rot, &self->linkCaneRotation);
            TriggerScriptEvent(self->boundObject, 2, 0, 0);
            BaseObject* object = self->boundObject;
            object->desc->addListener(object, self);
            GetLinkedObjectHeading(self, &heading);
            f32 back = WrapAngle(heading + 3.14159274f);
            s32 kind = 1;
            if (self->boundObject != 0) {
                kind = self->boundObject->swingFacing;
            }
            switch (kind) {
            case 2:
                self->heading = back;
                self->linkReversed = 1;
                break;
            case 1:
                self->heading = heading;
                self->linkReversed = 0;
                break;
            case 0:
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
            sound = self->boundObject->grabSound;
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_HOOK);
            for (Collider* collider = (Collider*)self->boundObject->parent; collider != 0; collider = (Collider*)collider->parent) {
                if (collider->desc->flags & 2) {
                    if ((collider->linearAnchorMode != 3 && collider->positionAttachment != 0 && collider->positionAttachment->positionMode == 1) ||
                        (collider->angularAnchorMode != 3 && collider->orientationAttachment != 0 && collider->orientationAttachment->rotationMode == 1)) {
                        ColliderAttachment* attachment = TakeAttachRecord((World*)self->world);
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
            TriggerScriptEvent(self->aimCurve, 2, 0, 0);
            BaseObject* object = self->aimCurve;
            object->desc->addListener(object, self);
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
            sound = self->aimCurve->grabSound;
            Vu0::Q(self->poseOffset) = Vu0::Sub(Vu0::Q(self->focusPoint), Vu0::Q(pathPoint));
            break;
        }
        // Onto a ledge: the grab clip and the slack between his hands and the ledge point.
        case PLAYER_STATE_LEDGE_HANG: {
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            sound = 0x59;
            SetFlaggedLinkContactMask(self, (BaseObject*)self->ledgeCollider, 1);
            Vec4 pos;
            Mat3 frame;
            Vec4 minusOne;
            TransformPointBetweenFrames((PlacedObject*)self->ledgeCollider, 0, (Vec4*)self->ledgeLocalPoint, &pos);
            Vu0::Q(minusOne) = Vu0::FromFloat(-1.0f);
            Vu0::Q(frame.r[0]) = Vu0::MulX(Vu0::Q(self->ledgeOffset), Vu0::Q(minusOne));
            BuildPerpendicularPair(&frame.r[0], &frame.r[1], &g_unitZVector, &g_unitZVector);
            Vu0::Q(pos) = Vu0::Sub(Vu0::Q(pos), Vu0::Rotate(frame, Vu0::Q(self->ledgeHandOffset)));
            anim = self->ledgeGrabAnim;
            Vu0::Q(self->ledgeSlack) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(pos));
            self->pathPoseOffset = g_zeroVector;
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            break;
        }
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
        case PLAYER_STATE_CONTEXT: {
            s32 loud = 0;
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_BARREL:
                StopPlayerAnimation(self);
                StartSoundEffect(0x4D, 0, self, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
                loud = 1;
                SetPartHeldByPlayer(self->heldObject, 1);
                break;
            case PLAYER_CONTEXT_MODE_SPIRE:
                TriggerScriptEvent(self->targetNode, 2, 0, 0);
                self->targetNode->desc->addListener(self->targetNode, self);
                SetFlaggedLinkContactMask(self, self->targetNode, 1);
                layers = 1;
                break;
            case PLAYER_CONTEXT_MODE_RAIL: {
                Rail* track = self->targetTrack;
                layers = 1;
                TriggerScriptEvent(track, 2, 0, 0);
                track->desc->addListener(track, self);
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
                    StartSoundEffect(0x94, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect94Volume, 0.0f, 0.0f, 0, 0);
                } else {
                    StartSoundEffect(0x7E, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect7EVolume, 0.0f, 0.0f, 0, 0);
                }
                break;
            }
            case PLAYER_CONTEXT_MODE_SNEAK:
            case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
                loud = 1;
                if (self->state != PLAYER_STATE_AIR || (self->subState != PLAYER_SUBSTATE_LEAP_TO_CURVE && self->subState != PLAYER_SUBSTATE_LEAP_TO_POINT)) {
                    StartSoundEffect(0x94, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect94Volume, 0.0f, 0.0f, 0, 0);
                }
                break;
            }
            self->onOffPhase = -1;
            if (loud) {
                self->soundLevelEntry = PushSoundLevel(-20);
            }
            break;
        }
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
        case PLAYER_STATE_SCRIPTED:
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            SetColliderAnchors(self, 3, 0, 3, 0);
            SetColliderTreeContactsDropped(self, 1);
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->groundContact = 0;
            break;
        case PLAYER_STATE_DIVE:
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            self->foundNodeCount = 0;
            AimPlayerDiveAhead(self);
            break;
        case PLAYER_STATE_BINOCUCOM:
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            break;
        case PLAYER_STATE_ROLL:
            self->savedHook = self->hook;
            self->hook = 0;
            self->colliderFlags |= (u64)1 << 40;
            self->sphereRadius = g_rollRadius;
            if (self->stateNodes[13] != 0) {
                SetTurningColliderFollowedMesh(self, 0, 0);
            }
            self->headingVelocity = g_zeroVector;
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            break;
        case PLAYER_STATE_MINE:
            self->headingVelocity = g_zeroVector;
            break;
        case PLAYER_STATE_DECOY: {
            BaseObject* object = self->decoy;
            if (IsObjectAttached(object)) {
                TakeCountedColliderTouch(self->decoy, self, 1);
            }
            object = self->decoy;
            object->desc->addToParent(object);
            object = self->decoy;
            object->desc->reparent(object, self);
            object = self->decoy;
            object->desc->removeFromParent(object);
            anim = self->decoyAnim;
            self->headingVelocity = g_zeroVector;
            break;
        }
        case PLAYER_STATE_STUN:
            anim = self->stunAnim;
            self->headingVelocity = g_zeroVector;
            break;
        }
        ReleaseFarPlayerLinks(self);
    }

    // Leaving the old sub-state.
    if (self->subState != sub) {
        switch (self->subState) {
        case PLAYER_SUBSTATE_CONTEXT_SNEAK:
            self->eightWayHalf = -1;
            break;
        case PLAYER_SUBSTATE_BARREL_EXIT: {
            Collider* held = self->heldObject;
            self->heldObject = 0;
            InitContactPairFlags(held->world, held);
            break;
        }
        case PLAYER_SUBSTATE_LEAP_INTO_BARREL:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != PLAYER_CONTEXT_MODE_BARREL) {
                Collider* held = self->heldObject;
                self->heldObject = 0;
                InitContactPairFlags(held->world, held);
            }
            ((Attachment*)self->selfPoseSource)->positionMode = -1;
            self->desc02()->chooseActiveAttachments(self);
            self->headingVelocity = g_zeroVector;
            break;
        case 9:
            if (self->leapTarget != 0) {
                Collider* collider = (Collider*)self->leapTarget->target;
                if (collider != 0) {
                    collider->partMode = 0;
                }
                self->leapTarget = 0;
            }
            ((Attachment*)self->selfPoseSource)->positionMode = -1;
            self->desc02()->chooseActiveAttachments(self);
            self->headingVelocity = g_zeroVector;
            break;
        case PLAYER_SUBSTATE_LEAP_TO_SPIRE:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != PLAYER_CONTEXT_MODE_SPIRE) {
                self->targetNode = 0;
            }
            ((Attachment*)self->selfPoseSource)->positionMode = -1;
            self->desc02()->chooseActiveAttachments(self);
            break;
        case PLAYER_SUBSTATE_LEAP_TO_RAIL:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != PLAYER_CONTEXT_MODE_RAIL) {
                self->targetTrack = 0;
            }
            ((Attachment*)self->selfPoseSource)->positionMode = -1;
            self->desc02()->chooseActiveAttachments(self);
            break;
        case PLAYER_SUBSTATE_LEAP_TO_POINT:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != self->targetPoint->sneakMode) {
                self->targetPoint = 0;
            }
            ((Attachment*)self->selfPoseSource)->positionMode = -1;
            self->desc02()->chooseActiveAttachments(self);
            break;
        case PLAYER_SUBSTATE_LEAP_TO_CURVE:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != self->targetCurve->sneakMode) {
                self->targetCurve = 0;
            }
            ((Attachment*)self->selfPoseSource)->positionMode = -1;
            self->desc02()->chooseActiveAttachments(self);
            break;
        case PLAYER_SUBSTATE_JUMP_ATTACK:
        case PLAYER_SUBSTATE_DIVE_COLLECTION: {
            if (self->caneMode == PLAYER_CANE_MODE_NONE) {
                self->aimTarget = 0;
                self->boundObject = 0;
            }
            BaseObject* object = self->attackVolumes[ATTACK_VOLUME_JUMP_ATTACK];
            if (object != 0) {
                object->desc->removeFromParent(object);
            }
            object = self->attackVolumes[ATTACK_VOLUME_DIVE_COLLECTION];
            if (object != 0) {
                object->desc->removeFromParent(object);
            }
            break;
        }
        case PLAYER_SUBSTATE_TOSSED_TO_SAFETY:
            SetColliderTreeContactsDropped(self, 0);
            FillMemory(&self->touchedObject, 0, 0x20);
        case PLAYER_SUBSTATE_LEAP_TO_HOOK:
        case PLAYER_SUBSTATE_LEAP_TO_CLIMB:
            ((Attachment*)self->selfPoseSource)->positionMode = -1;
            self->desc02()->chooseActiveAttachments(self);
            break;
        case PLAYER_SUBSTATE_CLIMB_GRAB:
            if (state == PLAYER_STATE_CLIMB) {
                SetPlayerCaneMode(self, self->climbGrabAnim != 0 ? PLAYER_CANE_MODE_CLIMB_GRAB : PLAYER_CANE_MODE_CLIMB);
            }
            break;
        case PLAYER_SUBSTATE_BINOCUCOM_LOOK: {
            f32 full = 1.0f;
            SetVolumeChannelFactor(5, 0, full);
            SetVolumeChannelFactor(5, 1, full);
            break;
        }
        case PLAYER_SUBSTATE_WATER_SURVIVE:
        case PLAYER_SUBSTATE_DEATH_DROWN:
            self->tailChain->gravity = g_zeroVector;
            break;
        case PLAYER_SUBSTATE_KEY_COLLECTED:
            if (self->forcedOnOffObject != 0) {
                SetOnOffObjectForcedState(self->forcedOnOffObject, 0);
                self->forcedOnOffObject = 0;
            }
            break;
        case PLAYER_SUBSTATE_ROLL: {
            BaseObject* object = self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL];
            if (object != 0) {
                object->desc->removeFromParent(object);
            }
            break;
        }
        }

        // Entering the new sub-state: mostly the clip (or state graph entry) and sound to play.
        switch (sub) {
        case PLAYER_SUBSTATE_NONE:
            break;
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
            StartSoundEffect(0x4F, 0, self, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            ComputePlayerJumpVelocity(self, &velocity);
            switch (self->jumpKind) {
            case 1:
                anim = self->jumpAnimKinds134;
                break;
            case 4:
                self->jumpSpeed *= g_jumpKind4SpeedScale;
                anim = self->jumpAnimKinds134;
                break;
            case 3:
                self->jumpSpeed *= g_jumpKind3SpeedScale;
                anim = self->jumpAnimKinds134;
                break;
            case 0:
            case 2:
                if (self->jumpKind == 2) {
                    anim = self->jumpAnimKind2;
                } else {
                    anim = self->jumpAnimDefault;
                }
                break;
            }
            if (anim == 0) {
                anim = self->jumpAnimDefault;
            }
            if (self->jumpKind == 4 && self->stickLevel == 0.0f) {
                ComputePolarOffset((Vec3*)&velocity, self->heading, 100.0f, velocity.z);
                self->jumpStickPhase = 3;
            } else {
                ComputePolarOffset((Vec3*)&velocity, self->stickHeading, self->jumpSpeed * self->stickLevel, velocity.z);
            }
            self->desc02()->setVelocity(self, &velocity);
            break;
        }
        case PLAYER_SUBSTATE_JUMP_RISE:
            skip = 1;
            break;
        case PLAYER_SUBSTATE_FALL:
            if (self->subState != PLAYER_SUBSTATE_JUMP_RISE && self->subState != PLAYER_SUBSTATE_BARREL_EXIT) {
                switch (self->jumpKind) {
                case 1:
                case 3:
                case 4:
                    anim = self->jumpAnimKinds134;
                    break;
                case 0:
                    anim = self->jumpAnimDefault;
                    break;
                case 2:
                    anim = self->jumpAnimKind2;
                    break;
                }
                start = GetAnimationMarkerTime((Animation*)anim, 0x134);
            } else {
                skip = 1;
            }
            break;
        case PLAYER_SUBSTATE_LEAP_INTO_BARREL:
            ((Attachment*)self->selfPoseSource)->positionMode = 4;
            self->desc02()->chooseActiveAttachments(self);
            if (self->state == PLAYER_STATE_AIR) {
                skip = 1;
            } else {
                anim = self->jumpAnimDefault;
            }
            InitContactPairFlags(self->heldObject->world, self->heldObject);
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            break;
        case 9: {
            ((Attachment*)self->selfPoseSource)->positionMode = 4;
            self->desc02()->chooseActiveAttachments(self);
            // The same if/else as case 4's: here anim is set again below, so the else is dead and
            // flow deletes it, but it keeps jump.c from turning a lone `skip = 1` into a
            // conditional move, as retail's branch shows (docs/TOOLCHAIN.md, "Conditional moves").
            if (self->state == PLAYER_STATE_AIR) {
                skip = 1;
            } else {
                anim = self->jumpAnimDefault;
            }
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            Collider* collider = (Collider*)self->leapTarget->target;
            anim = self->leapAnim;
            if (collider != 0) {
                collider->partMode = 3;
            }
            break;
        }
        case PLAYER_SUBSTATE_LEAP_TO_SPIRE:
        case PLAYER_SUBSTATE_LEAP_TO_RAIL: {
            Vec4 velocity;
            ComputeUpwardBoostVelocity(self, &velocity);
            self->desc02()->setVelocity(self, &velocity);
            ((Attachment*)self->selfPoseSource)->positionMode = 4;
            self->desc02()->chooseActiveAttachments(self);
            anim = self->leapAnim;
            self->canDoubleJump = 0;
            AsStoredVec(self->headingVelocity) = Vu0::Vec::Zero();
            StartSoundEffect(0x50, 0, 0, 0, 3000.0f, 300.0f, g_soundEffect50Volume, g_soundEffect50Pitch, 0.0f, 0, 0);
            break;
        }
        case PLAYER_SUBSTATE_LEAP_TO_CURVE:
        case PLAYER_SUBSTATE_LEAP_TO_POINT:
        case PLAYER_SUBSTATE_LEAP_TO_HOOK:
        case PLAYER_SUBSTATE_LEAP_TO_CLIMB:
            skip = 1;
            ((Attachment*)self->selfPoseSource)->positionMode = 4;
            self->desc02()->chooseActiveAttachments(self);
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->canDoubleJump = 0;
            if (sub == PLAYER_SUBSTATE_LEAP_TO_CURVE || sub == PLAYER_SUBSTATE_LEAP_TO_POINT) {
                StartSoundEffect(0x94, 0, 0, &self->worldPos, 3000.0f, 300.0f, g_soundEffect94Volume, 0.0f, 0.0f, 0, 0);
            }
            break;
        case PLAYER_SUBSTATE_BARREL_EXIT: {
            Vec4 velocity;
            anim = self->barrelExitAnim;
            Vu0::Q(velocity) = Vu0::Add(Vu0::MulX(Vu0::Q(self->rot.r[2]), Vu0::Scalar(Fpu::Sqrt(self->gravityScale) * 800.0f)), Vu0::Q(self->velocity));
            self->desc02()->setVelocity(self, &velocity);
            self->canDoubleJump = 1;
            break;
        }
        case PLAYER_SUBSTATE_LAUNCHED:
            self->canDoubleJump = 1;
            self->steerKeepsDirection = 1;
            self->jumpStickPhase = 2;
            self->jumpSpeed = g_jumpSpeedBase * Fpu::Sqrt(self->gravityScale);
            self->steerDirection = self->velocity;
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->groundContact = 0;
            anim = self->jumpAnimDefault;
            self->steerDirection.z = 0.0f;
            break;
        case PLAYER_SUBSTATE_TOSSED_TO_SAFETY:
            self->canDoubleJump = 1;
            self->groundContact = 0;
            if (self->hitCounted != 0) {
                anim = self->subStateAnims[43];
            } else {
                anim = self->jumpAnimDefault;
            }
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            if (self->touchedObject != 0 && IsObjectOfKind((BaseObject*)self->touchedObject, 0x70)) {
                self->heading = ArctangentOfRatio(self->velocity.y, self->velocity.x);
                TurnColliderTowardHeading(self);
            }
            ((Attachment*)self->selfPoseSource)->positionMode = 4;
            self->desc02()->chooseActiveAttachments(self);
            SetColliderTreeContactsDropped(self, 1);
            self->groundContact = 0;
            break;
        case PLAYER_SUBSTATE_JUMP_ATTACK:
            self->foundNodeCount = 0;
            self->steerKeepsDirection = 1;
            sound = 10;
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            anim = self->jumpAttackAnim;
            AimPlayerJumpAttackAhead(self);
            self->caneModeEndTime = g_gameClock.time + g_jumpAttackStrikeDuration;
            break;
        case PLAYER_SUBSTATE_DIVE_COLLECTION:
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->steerKeepsDirection = 1;
            self->foundNodeCount = 0;
            anim = self->markerAnim;
            break;
        case PLAYER_SUBSTATE_DOUBLE_JUMP: {
            Vec4 velocity;
            self->canDoubleJump = 0;
            anim = self->doubleJumpAnim;
            ComputeUpwardBoostVelocityUnitSlope(self, &velocity);
            self->desc02()->setVelocity(self, &velocity);
            break;
        }
        case PLAYER_SUBSTATE_CONTEXT_IDLE:
        case PLAYER_SUBSTATE_CONTEXT_ENTER:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_SNEAK:
                anim = self->sneakIdleAnim;
                break;
            case PLAYER_CONTEXT_MODE_BARREL:
                anim = self->barrelIdleAnim;
                break;
            case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
            case PLAYER_CONTEXT_MODE_INVISIBLE:
                anim = self->sneakReversedIdleAnim;
                break;
            case PLAYER_CONTEXT_MODE_SPIRE:
                walker = self->stateGraph;
                walkerId = PLAYER_WALKER_ENTRY_SPIRE_ENTER;
                break;
            case PLAYER_CONTEXT_MODE_RAIL:
                if (self->targetTrack->slides != 0 && self->pathLeanBlend != 0) {
                    anim = self->pathLeanBlend;
                    self->pathLean = self->pathLeanRate = 0.0f;
                } else {
                    walker = self->stateGraph;
                    walkerId = PLAYER_WALKER_ENTRY_RAIL_ENTER;
                }
                layers = 3;
                break;
            case PLAYER_CONTEXT_MODE_REACH:
                anim = self->reachIdleAnim;
                break;
            case PLAYER_CONTEXT_MODE_VAULT:
                anim = 0;
                break;
            }
            break;
        case PLAYER_SUBSTATE_CONTEXT_SNEAK:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_SNEAK:
                speed = 2.0f;
                anim = self->sneakBlend;
                if (self->forcedOnOffObject == 0) {
                    if (self->targetCurve != 0) {
                        TargetCurve* object = self->targetCurve;
                        if (object->sneakUsesOnOffObject == 0) {
                            self->forcedOnOffObject = 0;
                        } else if (object->target != 0) {
                            self->forcedOnOffObject = (OnOffObject*)object->target;
                        } else {
                            self->forcedOnOffObject = self->ownOnOffObject;
                            ResetPlayerOnOffObject(self);
                            OnOffObject* onOff = self->forcedOnOffObject;
                            onOff->desc->reparent(onOff, self->targetCurve->parent);
                            self->forcedOnOffObject->curve = self->targetCurve->curve;
                        }
                    } else if (self->targetPoint != 0) {
                        TargetPoint* object = self->targetPoint;
                        if (object->sneakUsesOnOffObject == 0) {
                            self->forcedOnOffObject = 0;
                        } else if (object->target != 0) {
                            self->forcedOnOffObject = (OnOffObject*)object->target;
                        } else {
                            self->forcedOnOffObject = self->ownOnOffObject;
                            ResetPlayerOnOffObject(self);
                            OnOffObject* onOff = self->forcedOnOffObject;
                            onOff->desc->reparent(onOff, self->targetPoint->parent);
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
                speed = 1.75f;
                anim = self->sneakReversedBlend;
                break;
            case PLAYER_CONTEXT_MODE_INVISIBLE:
                anim = (void*)self->eightWayBlend;
                break;
            }
            break;
        case PLAYER_SUBSTATE_CONTEXT_MOVE:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_BARREL:
                anim = self->barrelBlend;
                break;
            case PLAYER_CONTEXT_MODE_INVISIBLE:
                anim = (void*)self->sixWayBlend;
                break;
            case PLAYER_CONTEXT_MODE_RAIL:
                anim = self->railBlend;
                break;
            }
            break;
        case 19:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_SNEAK:
                anim = self->fB2C;
                break;
            case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
                anim = self->fC3C;
                break;
            }
            break;
        case 18:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_SNEAK:
                anim = self->fB28;
                break;
            case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
                anim = self->fC38;
                break;
            }
            break;
        case PLAYER_SUBSTATE_CLIMB_GRAB:
            anim = self->pathGrabAnim;
            if (anim == 0) {
                anim = self->pathTurnAnim;
                start = ((Animation*)anim)->length * 0.5f;
                speed = 0.5f;
            }
            self->pathSpeedEased = 0.0f;
            break;
        case PLAYER_SUBSTATE_CLIMB_IDLE:
            anim = self->pathIdleAnim;
            break;
        case PLAYER_SUBSTATE_CLIMB_FORWARD:
            anim = self->pathBlendItem;
            break;
        case PLAYER_SUBSTATE_CLIMB_BACKWARD:
            anim = self->pathBlendItem;
            speed = -1.0f;
            break;
        case PLAYER_SUBSTATE_CLIMB_TURN:
            anim = self->pathTurnAnim;
            self->pathFlipped = !self->pathFlipped;
            break;
        case PLAYER_SUBSTATE_KEY_COLLECTED:
        case 29:
        case PLAYER_SUBSTATE_KEY_UNLOCK:
            anim = self->subStateAnims[sub];
            if (sub == PLAYER_SUBSTATE_KEY_COLLECTED && self->keyCollectedOnOffObject != 0) {
                self->forcedOnOffObject = self->keyCollectedOnOffObject;
                SetOnOffObjectForcedState(self->keyCollectedOnOffObject, 1);
            }
            if (sub == PLAYER_SUBSTATE_KEY_UNLOCK) {
                self->desc05()->setMode(self, 3);
            }
            PopActiveSequenceElement(self->world);
            break;
        case PLAYER_SUBSTATE_DIVE:
            anim = self->diveAnim;
            sound = 14;
            break;
        case 32:
            anim = self->f25BC;
            break;
        case PLAYER_SUBSTATE_BINOCUCOM_RAISE:
            if (self->binocucomRaiseAnim != 0) {
                anim = self->binocucomRaiseAnim;
            }
            PushCameraController(g_camera, 6, (CameraController*)&g_camera->targetController, self, 0);
            break;
        case PLAYER_SUBSTATE_BINOCUCOM_LOOK: {
            f32 dim = 0.6f;
            SetVolumeChannelFactor(5, 0, dim);
            SetVolumeChannelFactor(5, 1, dim);
            StartCameraSounds((CameraSoundOwner*)&g_camera->targetController);
            RequestCameraSnap(g_camera, 0);
            g_binocucomScreen.sequence = self->pendingCaption;
            self->pendingCaption = 0;
            PushStackElement(&g_elementStack, &g_binocucomScreen);
            break;
        }
        case PLAYER_SUBSTATE_BINOCUCOM_LOWER:
            if (self->binocucomLowerAnim != 0) {
                anim = self->binocucomLowerAnim;
            }
            RemoveCameraControllers(g_camera, 0xF, 6, (CameraController*)&g_camera->targetController, self, 0);
            RequestCameraSnap(g_camera, 0);
            break;
        case PLAYER_SUBSTATE_WATER_SURVIVE:
        case PLAYER_SUBSTATE_DEATH_KNOCKED:
        case PLAYER_SUBSTATE_DEATH_COLLAPSE:
        case PLAYER_SUBSTATE_DEATH_DROWN:
            if (sub == PLAYER_SUBSTATE_DEATH_KNOCKED) {
                u128 vel = Vu0::Q(self->velocity);
                if (-250.0f < Vu0::ToFloatMoved(Vu0::Dot(vel, Vu0::Q(self->headingMatrix.r[0])))) {
                    sub = 46;
                } else {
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
            anim = self->subStateAnims[sub];
            if (sub == PLAYER_SUBSTATE_DEATH_DROWN || sub == PLAYER_SUBSTATE_WATER_SURVIVE) {
                if (self->tailChain != 0) {
                    self->tailChain->gravity = *(Vec4*)g_waterChainGravity;
                }
            }
            if (sub == PLAYER_SUBSTATE_DEATH_DROWN) {
                Vec4 toFocus;
                Vu0::Q(toFocus) = Vu0::Sub(Vu0::Q(g_camera->position), Vu0::Q(self->worldPos));
                self->heading = ArctangentOfRatio(toFocus.y, toFocus.x);
            }
            break;
        case PLAYER_SUBSTATE_PIT_SURVIVE:
        case PLAYER_SUBSTATE_DEATH_PIT: {
            Vec4 toFocus;
            Vu0::Q(toFocus) = Vu0::Sub(Vu0::Q(g_camera->position), Vu0::Q(self->worldPos));
            self->heading = ArctangentOfRatio(toFocus.y, toFocus.x);
            anim = self->subStateAnims[sub];
            break;
        }
        case PLAYER_SUBSTATE_HURT_RECOVER:
        case PLAYER_SUBSTATE_KNOCKED_DOWN:
        case PLAYER_SUBSTATE_KNOCKED_BACK:
            anim = self->subStateAnims[sub];
            break;
        case PLAYER_SUBSTATE_SINK_SURVIVE:
        case PLAYER_SUBSTATE_DEATH_SINK:
            self->desc02()->setSpin(self, (Vec4*)&g_zeroVector);
            self->heading = self->stickHeading = ArctangentOfRatio(self->worldRot.r[0].y, self->worldRot.r[0].x);
            anim = self->subStateAnims[sub];
            break;
        case PLAYER_SUBSTATE_HURT_SHOCKED:
        case PLAYER_SUBSTATE_HURT_BURNED:
            flag = 0;
            self->heading = self->stickHeading = ArctangentOfRatio(self->worldRot.r[0].y, self->worldRot.r[0].x);
            anim = self->subStateAnims[sub];
            if (g_freezeShockedAnimation != 0) {
                speed = 0.0f;
            }
            break;
        case PLAYER_SUBSTATE_SWING_PUSH_TOWARD:
        case PLAYER_SUBSTATE_SWING:
        case PLAYER_SUBSTATE_SWING_PUSH_AWAY:
            if (self->stateAnimPlayer != 0 && (void*)self->stateAnimPlayer->key == self->linkBlend) {
                skip = 1;
                break;
            }
            anim = self->linkBlend;
            speed = 0.0f;
            start = ((Animation*)anim)->length * 0.5f;
            break;
        case PLAYER_SUBSTATE_SWING_HANG_STILL:
            walker = self->stateGraph;
            walkerId = PLAYER_WALKER_ENTRY_SWING_HANG_STILL;
            break;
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
            anim = self->rollAnim;
            if (self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL] != 0) {
                if (GetUsableVaultRewards() & VAULT_REWARD_ELECTRIC_ROLL) {
                    BaseObject* object = self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL];
                    object->desc->addToParent(object);
                }
            }
            break;
        }
        case PLAYER_SUBSTATE_ROLL_AIRBORNE:
        case PLAYER_SUBSTATE_ROLL_END:
            anim = self->rollAnim;
            break;
        case PLAYER_SUBSTATE_MINE_DROP:
            anim = self->mineDropAnim;
            break;
        case PLAYER_SUBSTATE_MINE_DETONATE:
            anim = self->mineDetonateAnim;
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
    SetPlayerPartLayers(self, layers);
    if (sound != -1) {
        StartSoundEffect(sound, 0, 0, &self->worldPos, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    }
    if (!skip) {
        StopPlayerAnimation(self);
        if (anim != 0) {
            AnimationArgument args[2];
            AnimationArgument* arg = args;
            if (self->heldObject != 0) {
                arg->id = 0x61;
                arg->value = self->heldObject;
                arg++;
            }
            CreateAnimationPlayer((Animation*)anim, self, arg - args, (TargetBinding*)args, flag, (AnimationPlayer**)&self->stateAnimPlayer, start, speed);
        } else if (walker != 0) {
            self->stateWalker = CreateStateWalker((StateGraph*)walker, self, walkerId, flag);
        }
    }
}

#undef PS

// An empty method: takes a value and ignores it.
void IgnorePlayerArgument(Player* self, s32 value)
{
}

// Puts the player under a script's control (PLAYER_STATE_SCRIPTED) when flag is non-zero, and back
// to standing otherwise.
void SetPlayerScripted(void* self, s32 flag)
{
    SetPlayerState((Player*)self, flag ? 11 : 0, -1);
}

// Sets the flag that disables the probe contacts and clears f4B8.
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
// hits (2 cane, 4 jump attack or dive collection, 8 dive or electric roll). Each enabled aim spot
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
    Collider* target;
    s32 mask;
    s32 count;
    s32 i;

    if (self->state == PLAYER_STATE_HURT) {
        goto done;
    }
    if (self->subState == PLAYER_SUBSTATE_JUMP_ATTACK) {
        target = self->attackVolumes[ATTACK_VOLUME_JUMP_ATTACK];
        mask = 4;
    } else if (self->caneMode == PLAYER_CANE_MODE_ATTACK_A || self->caneMode == PLAYER_CANE_MODE_ATTACK_A_STANDING || self->caneMode == PLAYER_CANE_MODE_ATTACK_B || self->caneMode == PLAYER_CANE_MODE_ATTACK_B_STANDING) {
        target = self->attackVolumes[ATTACK_VOLUME_CANE];
        mask = 2;
    } else if (self->state == PLAYER_STATE_DIVE) {
        target = self->attackVolumes[ATTACK_VOLUME_DIVE];
        mask = 8;
    } else if (self->subState == PLAYER_SUBSTATE_DIVE_COLLECTION) {
        target = self->attackVolumes[ATTACK_VOLUME_DIVE_COLLECTION];
        mask = 4;
    } else if (self->subState == PLAYER_SUBSTATE_ROLL && (GetUsableVaultRewards() & VAULT_REWARD_ELECTRIC_ROLL)) {
        target = self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL];
        mask = 8;
    } else {
        goto done;
    }
    // The aim spots inside the attack volume.
    count = 0;
    if (IsObjectAttached(target)) {
        f32 scale = 1000.0f;
        AimSpot* spot;
        for (spot = (AimSpot*)g_aimSpotList.list.head; spot != 0; spot = *(AimSpot**)&spot->link) {
            if (spot->enabled == 0) {
                continue;
            }
            if (!(spot->attackMask & mask)) {
                continue;
            }
            GetObjectWorldPosition(spot, &pos);
            if (CollectMeshHits(&pos, spot->radius, target->tree.count2, (FaceRef*)target->tree.nodes, 0, &target->meshCopy, 1, (MeshHitEntry*)&hit) <= 0) {
                continue;
            }
            if (count >= sizeof(events) / sizeof(events[0])) {
                break;
            }
            event = &events[count];
            FillMemory(event, 0, 0x40);
            count++;
            ComputeObjectMotionInFrame((PlacedObject*)spot->parent, 0, &pos, &event->velocity, 0, 0, 0);
            ComputeObjectMotionInFrame((PlacedObject*)spot->parent, 0, &pos, (Vec4*)&motion, 0, 0, 0);
            event->source = self;
            event->target = spot;
            event->pos = pos;
            event->attackMask = mask;
            event->strength = self->mass * scale;
            Vu0::StoreX(event->sortKey, Vu0::Dot(Vu0::Q(target->worldRot.r[0]), Vu0::Q(pos)));
        }
    }
    if (count == 0 && self->queryContacts == 0) {
        return;
    }
    // The volume's contacts of this frame.
    for (BodyContact* contact = self->queryContacts; contact != 0; contact = contact->next) {
        s32 side = (Collider*)self != contact->end[0].body;
        if (contact->end[side].part != target) {
            continue;
        }
        if (count >= sizeof(events) / sizeof(events[0])) {
            break;
        }
        event = &events[count];
        FillMemory(event, 0, 0x40);
        count++;
        event->source = self;
        event->target = contact->end[1 - side].part;
        event->pos = contact->end[1 - side].point;
        event->attackMask = mask;
        event->strength = self->mass * 1000.0f;
        ComputeObjectMotionInFrame((PlacedObject*)contact->end[side].part, 0, &event->pos, &event->velocity, 0, 0, 0);
        Vu0::StoreX(event->sortKey, Vu0::Dot(Vu0::Q(target->worldRot.r[0]), Vu0::Q(event->pos)));
    }
    // Deliver the events in order along the volume's axis.
    HeapSortRecords(events, count, 0x40, (s32 (*)(void*, void*))CompareKeysAscending);
    for (i = 0; i < count; i++) {
        event = &events[i];
        PlacedObject* node = DeliverObjectEvent(event, self->foundNodeCount, self->foundNodes);
        if (node == 0) {
            continue;
        }
        if (event->eventFlags & OBJECT_EVENT_FLAG_RECOIL) {
            if (mask & 2) {
                if (self->caneMode == PLAYER_CANE_MODE_ATTACK_A_STANDING || self->caneMode == PLAYER_CANE_MODE_ATTACK_A) {
                    SetPlayerState(self, PLAYER_STATE_STAND, PLAYER_SUBSTATE_NONE);
                    SetPlayerCaneMode(self, PLAYER_CANE_MODE_RECOIL_A);
                } else {
                    SetPlayerState(self, PLAYER_STATE_STAND, PLAYER_SUBSTATE_NONE);
                    SetPlayerCaneMode(self, PLAYER_CANE_MODE_RECOIL_B);
                }
            } else if (mask & 4) {
                SetPlayerState(self, PLAYER_STATE_STAND, PLAYER_SUBSTATE_NONE);
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_RECOIL_A);
            }
        }
        if (event->eventFlags & OBJECT_EVENT_FLAG_STOP) {
            if (self->subState == PLAYER_SUBSTATE_ROLL) {
                SetPlayerState(self, PLAYER_STATE_ROLL, PLAYER_SUBSTATE_ROLL_END);
            } else {
                target->desc->removeFromParent(target);
            }
            goto done;
        }
        if ((u32)self->foundNodeCount < 32) {
            self->foundNodes[self->foundNodeCount++] = node;
        }
    }
done:
    FreePooledContactChain((World*)self->world, self->queryContacts);
    self->queryContacts = 0;
}

// False in state 12 with sub-state 0x22; otherwise true when the player's camera controller is not
// the top one.
s32 IsPlayerCameraFree(Player* self)
{
    if (self->state == PLAYER_STATE_BINOCUCOM && self->subState == PLAYER_SUBSTATE_BINOCUCOM_LOOK) return 0;
    return IsTopCameraController((CameraController*)&g_camera->baseController) == 0;
}

// Starts the collider effect, and for effect modes 0 and 1 puts the player in state 9 with sub-
// state 0x1C and 0x1D.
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
// (can take it), mostly depending on the target's mode being 1. out[0] is cleared unless g_elementStack.state
// is 3.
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
// in state 0xC, requests state 0xC (sub-state 0x21) with the target as its caption.
void ReceivePlayerNode(Player* self, InteractTarget* node)
{
    if ((u32)(node->mode - 1) < 2) {
        g_binocucomScreen.sequence = node;
        PushStackElement(&g_elementStack, &g_binocucomScreen);
        return;
    }
    if (self->state != PLAYER_STATE_BINOCUCOM) {
        s32 flags = self->pendingFlags;
        self->pendingSubState = 0x21;
        self->pendingCaption = node;
        self->pendingState = 0xC;
        self->pendingFlags = flags | 1;
    }
}

// Moves the collider, clears the trail ring and f2768.
void SetPlayerPosition(Player* self, Vec4* pos)
{
    SetColliderPosition(self, pos);
    ResetTrailRing(&self->trail);
    self->targetMemoCount = 0;
}

// Clears the trail ring and registers the switched collider.
void RegisterPlayer(Player* self)
{
    ResetTrailRing(&self->trail);
    RegisterSwitchedCollider(self);
}

// In states 0, 1 and 5, activates the queued first or second activation object (method 0x2F) if it
// is not running yet. Otherwise it handles a queued walker host whose walker waits at key 0x22E:
// with a positive level-record count the player goes to state 9 (sub-state 0x1E), else the group's
// walkers are set to target 0x231 and the player turns toward the host.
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
        // refuse (target 0x231) and he turns to face the door.
        GetStateWalkerCurrentKey((StateWalker*)host->groupWalker, &cur);
        GetStateWalkerTargetKey((StateWalker*)host->groupWalker, &target);
        if (cur != 0x22E) {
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
            SetStateWalkerTarget((StateWalker*)host->list[i]->walker, 0x231);
        }
        Vec4 toHost;
        Vu0::Q(toHost) = Vu0::Sub(Vu0::Q(host->worldPos), Vu0::Q(g_player->worldPos));
        g_player->heading = ArctangentOfRatio(toHost.y, toHost.x);
    }
}

// A walker's current and target keys (GetStateWalkerCurrentKey, GetStateWalkerTargetKey).
struct WalkerKeys { s32 current, target; };

// Remembers the group as the pending walker activation when the player is not in state 9 and the
// group's state walker is at (or heading to) state 0x22E.
void QueuePlayerWalkerActivation(Player* self, StateWalkerGroup* other)
{
    WalkerKeys keys;
    if (self->state != PLAYER_STATE_KEY_SCENE) {
        GetStateWalkerCurrentKey((StateWalker*)other->walker, &keys.current);
        GetStateWalkerTargetKey((StateWalker*)other->walker, &keys.target);
        if (keys.current == 0x22E && (keys.target == keys.current || keys.target == -1)) {
            self->walkerActivation = other;
        }
    }
}

// Remembers an interact target of mode 0 as the first pending activation (not in state 9).
void QueuePlayerFirstActivation(Player* self, InteractTarget* target)
{
    if (self->state != 9 && target->mode == 0) {
        self->firstActivation = target;
    }
}

// Remembers an interact target of mode 0 as the second pending activation (not in state 9).
void QueuePlayerSecondActivation(Player* self, InteractTarget* target)
{
    if (self->state != 9 && target->mode == 0) {
        self->secondActivation = target;
    }
}

LINKER_REMNANT(func_001782A8);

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
        if (IsObjectOfKind(src->target, 0x76)) {
            endPos = *(Vec4*)&((TransformObject*)src->target)->pos;
            endOffset = *(Vec4*)g_hookArcEndOffset;
        } else if (IsObjectOfKind(src->target, 0x70)) {
            TargetVector* obj = (TargetVector*)src->target;
            PathCurve* shape = obj->curve;
            if (shape->vt->sampleAtLength != 0) {
                shape->vt->sampleAtLength(shape, src->curveDistance, &endPos, 0);
            }
            Mat3 frame;
            PlaceOnPathAt(self, obj, &frame, src->curveDistance);
            Vu0::Q(endOffset) = Vu0::MulX(Vu0::Q(frame.r[0]), Vu0::ScalarAt(g_targetVectorArcBackOffset[0]));
        } else if (IsObjectOfKind(src->target, 0x6F)) {
            PlaceOnTargetCurve((TargetCurve*)src->target, &endPos, 0, src->curveDistance);
            TransformPointBetweenFrames(0, (PlacedObject*)parent, &endPos, &endPos);
        } else if (IsObjectOfKind(src->target, 0x7F)) {
            PlaceOnTargetPoint((TargetPoint*)src->target, &endPos, 0, src->curveDistance);
            TransformPointBetweenFrames(0, (PlacedObject*)parent, &endPos, &endPos);
        } else if (IsObjectOfKind(src->target, 0x6E)) {
            PathCurve* shape = ((PathCurveObject*)src->target)->curve;
            if (shape->vt->sampleAtLength != 0) {
                shape->vt->sampleAtLength(shape, src->curveDistance, &endPos, 0);
            }
        } else if (IsObjectOfKind(src->target, 0x7E)) {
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

// A 0x20-byte candidate: an object, its distance along its curve (class 0x6E) and the point
// ComputeTargetArc gives. The player keeps f2768 of them at 0x2770.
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
    candidates = (TargetCandidate*)AllocateZeroedBackMemory(itemCount << 5);
    for (s32 i = 0; i < itemCount; i++) {
        BaseObject* node = items[i];
        if (IsObjectAttached(node) != 0) {
            TargetCandidate* candidate = candidates + candidateCount;
            candidateCount = candidateCount + 1;
            candidate->node = node;
            if (IsObjectOfKind(node, 0x6E) != 0) {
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
    SortElements(candidates, candidateCount, 0x20, (s32 (*)(const void*, const void*))CompareDistanceFromPlayer);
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
                MoveMemory(&self->targetMemo[2], &self->targetMemo[1], (i - 1) * 0x20);
                self->targetMemo[1] = saved;
            }
            break;
        }
    }
    if (i >= self->targetMemoCount) {
        if ((u32)self->targetMemoCount < 0x20) {
            self->targetMemoCount++;
        }
        MoveMemory(&self->targetMemo[1], &self->targetMemo[0], self->targetMemoCount * 0x20 - 0x20);
        FillMemory(&self->targetMemo[0], 0, 0x20);
    }
    self->targetMemo[0].key = key;
    self->targetMemo[0].pos = pos;
    self->targetMemo[0].along = along;
    self->targetMemo[0].time = g_gameClock.time;
}
