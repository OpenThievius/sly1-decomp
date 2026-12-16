// SPDX-License-Identifier: CC0-1.0
// The player, class 0x07 (struct Player in include/switched_collider.h), its methods, its state
// changes and its activation queue. Its name is ours, after the class.
#include "common.h"
#include "world_load_request.h"
#include "sort_compare_fn.h"
#include "animation_marker.h"
#include "sound_effect_id.h"
#include "sound_volume_channel.h"
#include "class_id.h"
#include "game_clock.h"
#include "screen_fade.h"
#include "hit_kind.h"
#include "power_up.h"
#include "globals.h"
#include "shapes.h"
#include "switched_collider.h"
#include "active_set_solver.h"
#include "entry_queue.h"
#include "object_link.h"
#include "object_event.h"
#include "attack_kind.h"
#include "screen_element.h"
#include "element_stack.h"
#include "base_object.h"
#include "placed_object.h"
#include "world.h"
#include "font.h"
#include "vu0.h"
#include "game_progress.h"
#include "camera.h"
#include "path_curve_object.h"
#include "hit_request.h"
#include "transform_object.h"
#include "list_iter.h"
#include "ramp_profile.h"
#include "animation.h"
#include "effect.h"
#include "anim_curve.h"
#include "fpu.h"
#include "attachment.h"
#include "player_state.h"
#include "object_message.h"
#include "scaled_transform.h"
#include "pickup.h"
#include "state_walker.h"
#include "camera_zone.h"
#include "mul_rotation.h"
#include "value_range.h"
#include "decoy.h"
#include "chain_link.h"
#include "key_lock.h"
#include "padlock.h"
#include "warp_page.h"
#include "target_binding.h"
#include "point_object.h"
#include "barrel.h"
#include "texture_render_object.h"
#include "object_finder.h"
#include "collider_pose.h"
#include "mesh_hit_entry.h"
#include "functions/base_object.h"
#include "functions/blend_animation.h"
#include "functions/camera.h"
#include "functions/camera_controller.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/effect_spawner.h"
#include "functions/entry_queue.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/camera_zone.h"
#include "functions/oscillator.h"
#include "functions/pad_input.h"
#include "functions/player_contact.h"
#include "functions/explosive_hat.h"
#include "functions/player_aim.h"
#include "functions/player_swing.h"
#include "functions/power_up.h"
#include "functions/player_climb.h"
#include "functions/player_blend.h"
#include "functions/player_hurt.h"
#include "functions/player_air.h"
#include "functions/player_target.h"
#include "functions/climbable.h"
#include "functions/step_sequence.h"
#include "functions/texture_render_object.h"
#include "functions/pose_source.h"
#include "functions/script_builtins.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/target_lists.h"
#include "functions/target_arc.h"
#include "functions/trail_ribbon.h"
#include "functions/turning_collider.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/screen_fade.h"
#include "functions/world_contacts.h"
#include "functions/anim_record.h"
#include "functions/collider_span.h"
#include "functions/effect.h"
#include "functions/placed_object.h"
#include "functions/world.h"
#include "functions/aim_spot.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/class_descriptors.h"
#include "functions/float_remainder.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/memory_set.h"
#include "functions/player.h"
#include "functions/screen_element_set.h"
#include "functions/world_update.h"
#include "pad_record.h"
#include "step_sequence.h"
#include "identity_key.h"
#include "math_constants.h"

#define KEY_EFFECT_KIND 0x1A           // the effect that flies between Sly and a key
#define KEY_EFFECT_MIN_DISTANCE 300.0f // the shortest distance a key effect's flight time is based on
#define KEY_EFFECT_OUT_SPEED 1800.0f   // units a second, flying out (life = distance / speed)
#define KEY_EFFECT_BACK_SPEED 600.0f   // units a second, flying back

// The ramp ApproachValueWithRamp turns the player's spin angle (0x2434) back to zero with
// (UpdatePlayerSpin), followed by two link ids no code reads: those of Player::cane (0x16F)
// and Player::caneTip (0x170).
struct SpinRamp { RampProfile ramp; s32 caneLinkId; s32 caneTipLinkId; };

Player* g_player = NULL;
f32 g_airSteerSpeed = 455.0f;
f32 g_highJumpAirSteerScale = 0.699999988f;
f32 g_ledgeJumpAirSteerScale = 0.600000024f;
f32 g_circleMoveSoundVolume = 0.699999988f;
f32 g_circleRefusedSoundVolume = 0.600000024f;
f32 g_rollSpeed = 1000.0f;
f32 g_rollMinStartSpeed = 850.0f;
f32 g_rollRadius = 50.0f;

f32 g_rollContactFriction = 0.8f;
f32 g_rollContactBounce = 0.5f;
f32 g_rollMinDuration = 0.25f;

ObjectLink g_playerCharacterLinks[151] = {
    {0, 0x145, offsetof(Player, stateGraph)},
    {0, 0x82, offsetof(Player, sixWayItems[0].anim)},
    {0, 0x83, offsetof(Player, sixWayItems[1].anim)},
    {OBJECT_LINK_UNREAD, 0x84, offsetof(Player, sixWayItems[2].anim)},
    {OBJECT_LINK_UNREAD, 0x85, offsetof(Player, sixWayItems[3].anim)},
    {OBJECT_LINK_UNREAD, 0x86, offsetof(Player, sixWayItems[4].anim)},
    {OBJECT_LINK_UNREAD, 0x87, offsetof(Player, sixWayItems[5].anim)},
    {0, 0x92, offsetof(Player, eightWaySlots[0].anim)},
    {0, 0x93, offsetof(Player, eightWaySlots[1].anim)},
    {0, 0x94, offsetof(Player, eightWaySlots[2].anim)},
    {0, 0x95, offsetof(Player, eightWaySlots[3].anim)},
    {0, 0x96, offsetof(Player, eightWaySlots[4].anim)},
    {0, 0x97, offsetof(Player, eightWaySlots[5].anim)},
    {0, 0x98, offsetof(Player, eightWaySlots[6].anim)},
    {0, 0x99, offsetof(Player, eightWaySlots[7].anim)},
    {0, 0x9F, offsetof(Player, sneakSlots[0].anim)},
    {0, 0xA0, offsetof(Player, sneakSlots[1].anim)},
    {0, 0xA1, offsetof(Player, sneakSlots[2].anim)},
    {0, 0xA2, offsetof(Player, sneakSlots[3].anim)},
    {0, 0xA3, offsetof(Player, sneakSlots[4].anim)},
    {0, 0xA4, offsetof(Player, sneakSlots[5].anim)},
    {0, 0xA5, offsetof(Player, sneakSlots[6].anim)},
    {0, 0xA6, offsetof(Player, sneakSlots[7].anim)},
    {0, 0xA7, offsetof(Player, sneakIdleAnim)},
    {0, 0xA9, offsetof(Player, sneakEndLeftAnim)},
    {0, 0xA8, offsetof(Player, sneakEndRightAnim)},
    {0, 0xAA, offsetof(Player, sneakReversedSlots[0].anim)},
    {0, 0xAB, offsetof(Player, sneakReversedSlots[1].anim)},
    {0, 0xAC, offsetof(Player, sneakReversedSlots[2].anim)},
    {0, 0xAD, offsetof(Player, sneakReversedSlots[3].anim)},
    {0, 0xAE, offsetof(Player, sneakReversedSlots[4].anim)},
    {0, 0xAF, offsetof(Player, sneakReversedSlots[5].anim)},
    {0, 0xB0, offsetof(Player, sneakReversedSlots[6].anim)},
    {0, 0xB1, offsetof(Player, sneakReversedSlots[7].anim)},
    {0, 0xB2, offsetof(Player, sneakReversedIdleAnim)},
    {0, 0xB4, offsetof(Player, sneakReversedEndLeftAnim)},
    {0, 0xB3, offsetof(Player, sneakReversedEndRightAnim)},
    {0, 0xB5, offsetof(Player, barrelItems[0].anim)},
    {0, 0xB6, offsetof(Player, barrelItems[1].anim)},
    {OBJECT_LINK_UNREAD, 0xB7, offsetof(Player, barrelItems[2].anim)},
    {OBJECT_LINK_UNREAD, 0xB8, offsetof(Player, barrelItems[3].anim)},
    {OBJECT_LINK_UNREAD, 0xB9, offsetof(Player, barrelItems[4].anim)},
    {OBJECT_LINK_UNREAD, 0xBA, offsetof(Player, barrelItems[5].anim)},
    {0, 0xBB, offsetof(Player, barrelIdleAnim)},
    {0, 0xBC, offsetof(Player, unreadBarrelAnim)},
    {0, 0xBD, offsetof(Player, barrelExitAnim)},
    {OBJECT_LINK_UNREAD, 0xBE, offsetof(Player, railItems[0].anim)},
    {OBJECT_LINK_UNREAD, 0xBF, offsetof(Player, railItems[1].anim)},
    {OBJECT_LINK_UNREAD, 0xC0, offsetof(Player, railItems[2].anim)},
    {OBJECT_LINK_UNREAD, 0xC1, offsetof(Player, railItems[3].anim)},
    {OBJECT_LINK_UNREAD, 0xC2, offsetof(Player, railItems[4].anim)},
    {OBJECT_LINK_UNREAD, 0xC3, offsetof(Player, railItems[5].anim)},
    {OBJECT_LINK_UNREAD, 0xC4, offsetof(Player, reachIdleAnim)},
    {OBJECT_LINK_UNREAD, 0xDD, offsetof(Player, climbGrabAnim)},
    {OBJECT_LINK_UNREAD, 0xDE, offsetof(Player, climbReleaseAnim)},
    {0, 0x8C, offsetof(Player, jumpAnimDefault)},
    {0, 0x8D, offsetof(Player, jumpAnimRunning)},
    {0, 0x8E, offsetof(Player, jumpAnimFromHold)},
    {0, 0x90, offsetof(Player, leapAnim)},
    {0, 0x91, offsetof(Player, doubleJumpAnim)},
    {0, 0x157, offsetof(Player, linkBlendItems[0].clip)},
    {0, 0x158, offsetof(Player, linkBlendItems[1].clip)},
    {0, 0x159, offsetof(Player, linkBlendItems[2].clip)},
    {0, 0x8B, offsetof(Player, ledgeGrabAnim)},
    {OBJECT_LINK_UNREAD, 0x9E, offsetof(Player, pathGrabAnim)},
    {0, 0x9A, offsetof(Player, pathIdleAnim)},
    {0, 0x9D, offsetof(Player, pathTurnAnim)},
    {0, 0x9B, offsetof(Player, pathBlendEntries[0].anim)},
    {0, 0x9C, offsetof(Player, pathBlendEntries[1].anim)},
    {0, 0x7D, offsetof(Player, aimGrid)},
    {0, 0xF3, offsetof(Player, attackBlendA[0].clip)},
    {0, 0xF7, offsetof(Player, attackBlendA[1].clip)},
    {0, 0xF5, offsetof(Player, attackBlendB[0].clip)},
    {0, 0xF9, offsetof(Player, attackBlendB[1].clip)},
    {OBJECT_LINK_UNREAD, 0xFB, offsetof(Player, attackBlendAStanding[0].clip)},
    {OBJECT_LINK_UNREAD, 0xFF, offsetof(Player, attackBlendAStanding[1].clip)},
    {OBJECT_LINK_UNREAD, 0xFD, offsetof(Player, attackBlendBStanding[0].clip)},
    {OBJECT_LINK_UNREAD, 0x101, offsetof(Player, attackBlendBStanding[1].clip)},
    {OBJECT_LINK_UNREAD, 0x103, offsetof(Player, recoilAnimA)},
    {OBJECT_LINK_UNREAD, 0x104, offsetof(Player, recoilAnimB)},
    {0, 0x105, offsetof(Player, diveAnim)},
    {0, 0x107, offsetof(Player, jumpAttackAnim)},
    {0, 0x1B8, offsetof(Player, markerAnim)},
    {OBJECT_LINK_UNREAD, 0x106, offsetof(Player, unusedDiveAnim)},
    {OBJECT_LINK_UNREAD, 0x108, offsetof(Player, unreadAnim)},
    {OBJECT_LINK_UNREAD, 0x11A, offsetof(Player, rollAnim)},
    {0, 0x64, offsetof(Player, stateNodes[0])},
    {OBJECT_LINK_UNREAD, 0x65, offsetof(Player, stateNodes[1])},
    {OBJECT_LINK_UNREAD, 0x66, offsetof(Player, stateNodes[2])},
    {OBJECT_LINK_UNREAD, 0x67, offsetof(Player, stateNodes[7])},
    {OBJECT_LINK_UNREAD, 0x68, offsetof(Player, stateNodes[8])},
    {OBJECT_LINK_UNREAD, 0x69, offsetof(Player, contextModeNodes[0])},
    {OBJECT_LINK_UNREAD, 0x6A, offsetof(Player, contextModeNodes[1])},
    {OBJECT_LINK_UNREAD, 0x6B, offsetof(Player, contextModeNodes[2])},
    {OBJECT_LINK_UNREAD, 0x6C, offsetof(Player, contextModeNodes[3])},
    {OBJECT_LINK_UNREAD, 0x6D, offsetof(Player, contextModeNodes[6])},
    {OBJECT_LINK_UNREAD, 0x6E, offsetof(Player, unreadNodes[0])},
    {OBJECT_LINK_UNREAD, 0x6F, offsetof(Player, unreadNodes[1])},
    {OBJECT_LINK_UNREAD, 0x70, offsetof(Player, unreadNodes[2])},
    {OBJECT_LINK_UNREAD, 0x71, offsetof(Player, unreadNodes[3])},
    {OBJECT_LINK_UNREAD, 0x72, offsetof(Player, unreadNodes[4])},
    {OBJECT_LINK_UNREAD, 0x73, offsetof(Player, unreadNodes[5])},
    {OBJECT_LINK_UNREAD, 0x74, offsetof(Player, unreadNodes[6])},
    {OBJECT_LINK_UNREAD, 0x75, offsetof(Player, unreadNodes[7])},
    {OBJECT_LINK_UNREAD, 0x76, offsetof(Player, unreadNodes[9])},
    {OBJECT_LINK_UNREAD, 0x78, offsetof(Player, unreadNodes[10])},
    {OBJECT_LINK_UNREAD, 0x77, offsetof(Player, unreadNodes[11])},
    {OBJECT_LINK_UNREAD, 0x79, offsetof(Player, unreadNodes[12])},
    {OBJECT_LINK_UNREAD, 0x7A, offsetof(Player, unreadNodes[13])},
    {OBJECT_LINK_UNREAD, 0x7B, offsetof(Player, specialNode)},
    {OBJECT_LINK_UNREAD, 0x7C, offsetof(Player, stateNodes[13])},
    {0, 0xE2, offsetof(Player, subStateAnims[36])},
    {0, 0xE3, offsetof(Player, subStateAnims[37])},
    {0, 0xE4, offsetof(Player, subStateAnims[38])},
    {0, 0xE5, offsetof(Player, subStateAnims[39])},
    {0, 0xE6, offsetof(Player, subStateAnims[40])},
    {0, 0xE7, offsetof(Player, subStateAnims[41])},
    {0, 0xE8, offsetof(Player, subStateAnims[42])},
    {0, 0xE9, offsetof(Player, subStateAnims[43])},
    {0, 0xEA, offsetof(Player, subStateAnims[45])},
    {0, 0xEC, offsetof(Player, subStateAnims[46])},
    {0, 0xEB, offsetof(Player, subStateAnims[47])},
    {0, 0xED, offsetof(Player, subStateAnims[48])},
    {0, 0xEE, offsetof(Player, subStateAnims[49])},
    {OBJECT_LINK_UNREAD, 0xEF, offsetof(Player, subStateAnims[28])},
    {OBJECT_LINK_UNREAD, 0xF1, offsetof(Player, subStateAnims[29])},
    {OBJECT_LINK_UNREAD, 0xF2, offsetof(Player, subStateAnims[30])},
    {OBJECT_LINK_UNREAD, 0x109, offsetof(Player, binocucomRaiseAnim)},
    {OBJECT_LINK_UNREAD, 0x10A, offsetof(Player, binocucomLowerAnim)},
    {OBJECT_LINK_UNREAD, 0x172, offsetof(Player, textureObject)},
    {OBJECT_LINK_UNREAD | OBJECT_LINK_NO_START, 0x51, offsetof(Player, tailChain)},
    {OBJECT_LINK_UNREAD | OBJECT_LINK_NO_START, 0x5A, offsetof(Player, secondChain)},
    {OBJECT_LINK_UNREAD, 0x17D, offsetof(Player, hitStamps[0].obj)},
    {OBJECT_LINK_UNREAD, 0x17E, offsetof(Player, hitStamps[1].obj)},
    {OBJECT_LINK_UNREAD, 0x17F, offsetof(Player, hitStamps[2].obj)},
    {OBJECT_LINK_UNREAD, 0x180, offsetof(Player, hitStamps[3].obj)},
    {OBJECT_LINK_UNREAD, 0x181, offsetof(Player, hitStamps[4].obj)},
    {OBJECT_LINK_UNREAD, 0x182, offsetof(Player, hitStamps[5].obj)},
    {OBJECT_LINK_UNREAD, 0x183, offsetof(Player, hitStamps[6].obj)},
    {OBJECT_LINK_UNREAD, 0x184, offsetof(Player, hitStamps[7].obj)},
    {OBJECT_LINK_UNREAD, 0x185, offsetof(Player, landingListener)},
    {OBJECT_LINK_UNREAD, 0x186, offsetof(Player, perchLandingListener)},
    {OBJECT_LINK_UNREAD, 0x18B, offsetof(Player, invisibilityObject)},
    {OBJECT_LINK_SEARCH_UNATTACHED, 0x18D, offsetof(Player, charmLossObject)},
    {OBJECT_LINK_UNREAD, 0x11B, offsetof(Player, pathLeanItems[PATH_LEAN_RIGHT].clip)},
    {OBJECT_LINK_UNREAD, 0x11C, offsetof(Player, pathLeanItems[PATH_LEAN_CENTER].clip)},
    {OBJECT_LINK_UNREAD, 0x11D, offsetof(Player, pathLeanItems[PATH_LEAN_LEFT].clip)},
    {OBJECT_LINK_UNREAD, 0x153, offsetof(Player, decoyAnim)},
    {OBJECT_LINK_UNREAD, 0x154, offsetof(Player, stunAnim)},
    {OBJECT_LINK_UNREAD, 0x155, offsetof(Player, mineDropAnim)},
    {OBJECT_LINK_UNREAD, 0x156, offsetof(Player, mineDetonateAnim)}
};
ObjectLink g_playerObjectLinks[27] = {
    { OBJECT_LINK_NO_START, 0x60, offsetof(Player, rigObject) },
    { OBJECT_LINK_UNREAD, 0x161, offsetof(Player, data.charmDisplays[0]) },
    { OBJECT_LINK_UNREAD, 0x162, offsetof(Player, data.charmDisplays[1]) },
    { OBJECT_LINK_UNREAD, 0x163, offsetof(Player, data.charmDisplays[2]) },
    { OBJECT_LINK_NO_START, 0x5B, offsetof(Player, unreadLinkObjects[0]) },
    { OBJECT_LINK_UNREAD, 0x62, offsetof(Player, unreadLinkObjects[1]) },
    { OBJECT_LINK_UNREAD, 0x63, offsetof(Player, unreadLinkObjects[2]) },
    { OBJECT_LINK_NO_START, 0x16F, offsetof(Player, cane) },
    { OBJECT_LINK_NO_START, 0x170, offsetof(Player, caneTip) },
    { OBJECT_LINK_UNREAD, 0x173, offsetof(Player, climbCane) },
    { OBJECT_LINK_NO_START, 0x160, offsetof(Player, data.charmAnchor) },
    { OBJECT_LINK_SEARCH_UNATTACHED, 0x164, offsetof(Player, data.trailSources[0]) },
    { OBJECT_LINK_SEARCH_UNATTACHED, 0x165, offsetof(Player, data.trailSources[1]) },
    { OBJECT_LINK_SEARCH_UNATTACHED, 0x166, offsetof(Player, data.trailSources[2]) },
    { OBJECT_LINK_UNREAD | OBJECT_LINK_SEARCH_UNATTACHED, 0x169, offsetof(Player, keyCollectedCameraZone) },
    { OBJECT_LINK_UNREAD | OBJECT_LINK_SEARCH_UNATTACHED, 0x7E, offsetof(Player, attackVolumes[0]) },
    { OBJECT_LINK_UNREAD, 0x7F, offsetof(Player, attackVolumes[1]) },
    { OBJECT_LINK_UNREAD, 0x80, offsetof(Player, attackVolumes[2]) },
    { OBJECT_LINK_UNREAD, 0x1B9, offsetof(Player, attackVolumes[3]) },
    { OBJECT_LINK_UNREAD | OBJECT_LINK_SEARCH_UNATTACHED, 0x81, offsetof(Player, attackVolumes[4]) },
    { OBJECT_LINK_UNREAD | OBJECT_LINK_NO_START, 0x50, offsetof(Player, hatDropMount) },
    { OBJECT_LINK_UNREAD | OBJECT_LINK_NO_START | OBJECT_LINK_SEARCH_UNATTACHED, 0x18E, offsetof(Player, wornHats[0]) },
    { OBJECT_LINK_UNREAD | OBJECT_LINK_NO_START | OBJECT_LINK_SEARCH_UNATTACHED, 0x18F, offsetof(Player, wornHats[1]) },
    { OBJECT_LINK_UNREAD | OBJECT_LINK_NO_START | OBJECT_LINK_SEARCH_UNATTACHED, 0x190, offsetof(Player, wornHats[2]) },
    { OBJECT_LINK_UNREAD | OBJECT_LINK_NO_START | OBJECT_LINK_SEARCH_UNATTACHED, 0x191, offsetof(Player, wornHats[3]) },
    { OBJECT_LINK_UNREAD | OBJECT_LINK_SEARCH_UNATTACHED, 0x192, offsetof(Player, mine) },
    { OBJECT_LINK_UNREAD | OBJECT_LINK_NO_START | OBJECT_LINK_SEARCH_UNATTACHED, 0x151, offsetof(Player, decoy) }
};
Vec4U g_runFootstepCues = { 0.0f, 0.5f, 0.5f, 0.5f };
Vec4U g_eightWayFootstepCues = { 0.0f, 0.25f, 0.449999988f, 0.449999988f };
Vec4U g_unreadFootstepCues = { 0.0f, 0.25f, 0.449999988f, 0.449999988f };
Vec4U g_sneakFootstepCues = { 0.0f, 0.5f, 0.5f, 0.5f };
Vec4U g_reversedSneakFootstepCues = { 0.0f, 0.5f, 0.5f, 0.5f };
Vec4 g_ledgeHandOffsetInitial = { 37.0f, 0.0f, 25.0f, 0.0f };
f32 g_playerGravityScale = 1.29999995f;
f32 g_playerMass = 238689.0f;
Vec4 g_caneTrailSpeedAlphaCurve = { -1.5f, 0.00100000005f, 0.0f, 0.0f };
Vec4 g_caneTrailAgeAlphaCurve = { 1.0f, -4.0f, 0.0f, 0.0f };
RampProfile g_playerTiltRampProfile = { 10.0f, 0.0f, 0.5f, 50.0f };
RampProfile g_steeringRampProfileSlow = { 40.0f, 0.0f, 0.25f, 200.0f };
RampProfile g_steeringRampProfileFast = { 15.0f, 0.0f, 0.25f, 100.0f };
f32 g_steeringBlendBySpeedCurve[4] = { -0.200000003f, 0.00200000009f, 0.0f, 0.0f };
f32 g_steeringBlendByLeanCurve[4] = { 0.200000003f, 0.0f, 0.800000012f, 0.0f };
f32 g_rollEndTurnGain[4] = { 40.0f, 0.0f, 0.100000001f, 0.0f };
f32 g_rollSpinGain[4] = { 0.0f, 2.5f, 0.0f, 0.0f };
f32 g_keySceneStopGain[4] = { 0.0f, 5.0f, 0.0f, 0.0f };
f32 g_hurtContactFriction = 1.0f;
f32 g_hurtContactBounce = 0.3f;
f32 g_standContactFriction = 1.5f;

f32 g_hurtContactLimitRate = 2.0f;

f32 g_hurtContactLimitScale[3] = { 0.1f, 2.0f, 0.0f };
f32 g_keyEffectScale = 0.875999987f;
s32 g_spinTargetRateDefault = 50;
s32 g_diveCollectionSpinRate = 100;
f32 g_motionLookaheadTime = 0.100000001f;
f32 g_followPullRange = 1000.0f;
f32 g_followPullOffset = 20.0f;
f32 g_followPullDrop = -7.5f;
f32 g_followPullArmScale[2] = { 0.5f, 0.0f };
f32 g_followPullCurve[4] = { 0.0f, 2.0f, -1.0f, 0.0f };
Vec4 g_railWalkAttackRigOffset = { -20.0f, 5.0f, -25.0f, 0.0f };
f32 g_railWalkAttackRigAngles[4] = { 0.0f, -0.600000024f, 0.5f, 0.0f };
Vec4 g_railSlideAttackRigOffset = { -20.0f, 5.0f, -25.0f, 0.0f };
f32 g_railSlideAttackRigAngles[4] = { 0.0f, -0.600000024f, 0.5f, 0.0f };
Vec4 g_railWalkAttackRigPivot = { 0.0f, 0.0f, -100.0f, 0.0f };
f32 g_railWalkAttackTiltScale = -0.5f;
f32 g_railWalkFootSpan = 100.0f;
f32 g_hookTurnRamp[6] = { 4.0f, 0.0f, 0.5f, 10.0f, 0.0f, 0.0f };
f32 g_followPullFootCurve[4] = { 0.0f, 0.5f, 0.0f, 0.0f };
f32 g_footProbeTopOffset = 50.0f;
f32 g_footProbeBottomOffset = -50.0f;
f32 g_playerFadeScaleRamp[3] = { 5.0f, 0.0f, 0.100000001f };
f32 g_invisibleOuterFadeScale = 0.349999994f;
f32 g_invisibleInnerFadeScale = 0.0f;
SpinRamp g_spinRampParams = { { 50.0f, 0.0f, 0.25f, 0.0f }, 0x16F, 0x170 };
f32 g_cameraPoseMaxOffset = 75.0f;
f32 g_cameraPoseMinOffset = -325.0f;
f32 g_cameraHeightMaxOffset = -50.0f;
f32 g_cameraHeightMinOffset = -350.0f;
f32 g_cameraHeightStartOffset[2] = { -300.0f, 0.0f };
f32 g_standPoseWeightCurve[4] = { 1.5f, -0.5f, 0.0f, 0.0f };
RampProfile g_pivotApproachRamp = { 1500.0f, 0.0f, 0.5f, 0.0f };
RampProfile g_heightApproachRamp = { 4000.0f, 0.0f, 4.0f, 0.0f };
RampProfile g_forceApproachRamp = { 600.0f, 300.0f, 0.100000001f, 50.0f };
f32 g_hurtRecoverPressWindow[2] = { 0.150000006f, 0.25f };
f32 g_positionApproachRamp[3] = { 1000.0f, 0.0f, 0.25f };
f32 g_uprightThreshold = 0.899999976f;
f32 g_rollEndSpinThreshold[2] = { 8.0f, 0.0f };

s32 g_stateFallbackChain[16] = { -1, 36, 36, 36, -1, 36, 36, 36, 36, -1, 45, 45, 41, 40, 0, 0 };
Vec4 g_hurtChainGravity = { 0.0f, 0.0f, -750.0f, 0.0f };
Vec4 g_waterChainGravity = { 0.0f, 0.0f, 500.0f, 0.0f };
f32 g_railReverseFacingDot = -0.200000003f;
f32 g_leapSoundVolume = 1.0f;
f32 g_leapSoundPitch = 0.5f;
f32 g_jumpAttackStrikeDuration = 0.25f;
f32 g_knockedTurnCurve[4] = { -1.0f, 0.00400000019f, 0.0f, 0.0f };
f32 g_rollHeadingStartSpeed[2] = { 150.0f, -0.75f };
s32 g_freezeShockedAnimation = 0;

// The player's init method (class 0x07), run when the object is created, after the turning
// collider's set-up: no state, cane mode, sub-state or jump kind yet (-1), the five phase-sound
// tables copied in, the bounds radius (15), his own gravity (0, 0, -1750) in place of the world's
// (-1500, or -900 under the low-gravity code; StartPlayer scales it to -2275 unless the level sets
// his gravity), the ledge hand offset, the trail on, both fade scales at 1 and the stun never set.
void InitPlayer(Player* self)
{
    InitTurningCollider(self);
    self->state = PLAYER_STATE_NONE;
    self->caneMode = PLAYER_CANE_MODE_NONE;
    self->subState = PLAYER_SUBSTATE_NONE;
    self->jumpKind = PLAYER_JUMP_KIND_NONE;
    self->footstepCues[0] = g_runFootstepCues;
    self->footstepCues[1] = g_eightWayFootstepCues;
    self->footstepCues[2] = g_unreadFootstepCues;
    self->footstepCues[3] = g_sneakFootstepCues;
    self->footstepCues[4] = g_reversedSneakFootstepCues;
    self->boundsRadius = 15.0f;
    Vu0::Q(self->gravity) = Vu0::FromFloats(0.0f, 0.0f, -1750.0f);
    self->flags = (self->flags & ~PLACED_FLAG_GROUP_MODE_MASK) | PLACED_FLAG_GROUP_FORCE_ON;
    self->ledgeHandOffset = g_ledgeHandOffsetInitial;
    self->trailEnabled = 1;
    self->padSelectMode = PATH_MOVE_STICK;
    self->innerFadeScale = 1.0f;
    self->outerFadeScale = 1.0f;
    self->stunTime = -F32_MAX; // -FLT_MAX: long before any clock time
    self->pulseFadeDuration = 2.0f;
}

// The player's load method (class 0x07), run as the level file is read: the collider's load,
// then the links to Sly's animations and parts resolved, his member group built, no press of
// Cross or Square yet (-1), and this object made the current player (g_player).
void LoadPlayer(Player* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, sizeof(g_playerCharacterLinks) / sizeof(g_playerCharacterLinks[0]), g_playerCharacterLinks);
    FindOrBuildMemberGroup((void**)&self->memberGroup, self);
    self->jumpPressTime = -1.0f;
    self->squarePressTime = -1.0f;
    g_player = self;
}

// Marks a collider, if there is one, as an attack volume.
static inline void MarkAttackVolume(Collider* volume)
{
    if (volume != NULL) {
        volume->colliderFlags |= COLLIDER_FLAG_PART_UNTOUCHABLE;
    }
}

// The player's start method (class 0x07), run once every object of the level is loaded: builds
// the animation blends (six-, eight- and three-entry), the pose sources and matrix attachments on
// its rig object and parts, the cane trail and the attack blends, the camera zone and the table
// objects, then enters the standing state, sets the camera height (75 below the position), the
// gravity scale (g_playerGravityScale, 1.3: gravity -2275 unless the level sets his gravity) and
// then the mass itself, and marks its five attack volumes.
void StartPlayer(Player* self)
{
    StartTurningCollider(self);
    ResolveObjectLinks(self, sizeof(g_playerObjectLinks) / sizeof(g_playerObjectLinks[0]), g_playerObjectLinks);
    // The locomotion blends: run, sneak, barrel, link and rail.
    CreateSixEntryBlend(self, self->sixWayItems, &self->sixWayBlend);
    CreatePlayerClimbBlend(self);
    CreateEightEntryBlend(self, self->sneakSlots, &self->sneakBlend);
    CreateEightEntryBlend(self, self->sneakReversedSlots, &self->sneakReversedBlend);
    CreateSixEntryBlend(self, self->barrelItems, &self->barrelBlend);
    CreateThreeEntryBlend(self, self->linkBlendItems, &self->linkBlend);
    CreateSixEntryBlend(self, self->railItems, &self->railBlend);
    self->data.pickupReachObject = self;
    self->data.keyAnimation = self->subStateAnims[28];
    // Pose sources and matrix attachments on the rig, arms and feet.
    ChildSumPoseSource* sumSource = (ChildSumPoseSource*)CreatePoseSource(self->world, self->rigObject, &g_childSumPoseSourceMethods);
    sumSource->positionMode = POSE_SOURCE_MODE_RAMP_HOLD;
    sumSource->rotationMode = POSE_SOURCE_MODE_RAMP_HOLD;
    sumSource->key = 3;
    sumSource->count = 2;
    InsertAttachment(self->rigObject, sumSource);
    self->rigSumPoseSource = sumSource;
    AddMatrixAttachment(self->rigObject, 5, (Attachment**)&self->rigAttachment);
    AddMatrixAttachment((PlacedObject*)self->armPartA, 5, (Attachment**)&self->armAttachmentA);
    AddMatrixAttachment((PlacedObject*)self->armPartB, 5, (Attachment**)&self->armAttachmentB);
    AddMatrixAttachment(self->footA, 7, (Attachment**)&self->footAttachmentA);
    AddMatrixAttachment(self->footB, 7, (Attachment**)&self->footAttachmentB);
    self->rigPoseSource = (OwnerSnapshotAttachment*)CreatePoseSource(self->world, self->rigObject, &g_snapshotPoseSourceMethods);
    self->rigPoseSource->key = 1;
    InsertAttachment(self->rigObject, self->rigPoseSource);
    // The cane's swoosh trail, its edge pushed out past the tip by the bounds radius.
    self->trail.target = self->cane;
    self->trail.batchMode = FindAnimRecord(0x15A);
    self->trail.edgeAlphaScale = 0.5f;
    self->trail.speedAlphaCurve = g_caneTrailSpeedAlphaCurve;
    self->trail.ageAlphaCurve = g_caneTrailAgeAlphaCurve;
    self->trail.edgeCount = 2;
    TransformPointBetweenFrames(NULL, (PlacedObject*)self->cane, &((PlacedObject*)self->caneTip)->worldPos, &self->trail.edgeOffsets[0]);
    f32 len = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->trail.edgeOffsets[0])));
    Vu0::Q(self->trail.edgeOffsets[0]) = Vu0::MulX(Vu0::Q(self->trail.edgeOffsets[0]), Vu0::Scalar((len + self->boundsRadius) / len));
    BuildCombinedBlendAnimation(self, sizeof(BlendItemSlot), 2, (u8*)self->attackBlendA, 0, NULL, NULL, (BlendAnimation**)&self->attackAnimA);
    BuildCombinedBlendAnimation(self, sizeof(BlendItemSlot), 2, (u8*)self->attackBlendB, 0, NULL, NULL, (BlendAnimation**)&self->attackAnimB);
    BuildCombinedBlendAnimation(self, sizeof(BlendItemSlot), 2, (u8*)self->attackBlendAStanding, 0, NULL, NULL, (BlendAnimation**)&self->attackAnimAStanding);
    BuildCombinedBlendAnimation(self, sizeof(BlendItemSlot), 2, (u8*)self->attackBlendBStanding, 0, NULL, NULL, (BlendAnimation**)&self->attackAnimBStanding);
    if (self->textureObject != NULL) {
        self->textureObject->desc->addToParent(self->textureObject);
        BuildTexturePackets(self->textureObject, self->rangeRecord);
    }
    // The camera zone, the table objects, and the first state.
    self->ownCameraZone = (CameraZone*)CreateTypedRecord(CLASS_CAMERA_ZONE, self->world, NULL, 0x316, -1);
    ResetPlayerCameraZone(self);
    CreateEightEntryBlend(self, self->eightWaySlots, &self->eightWayBlend);
    ResolvePlayerRingAnchors(self);
    self->descriptor()->copyMeshesInFrame(self, self->stateNodes[PLAYER_STATE_STAND], 1);
    SetPlayerState(self, PLAYER_STATE_STAND, PLAYER_SUBSTATE_NONE);
    self->cameraHeight = self->worldPos.z - 75.0f;
    SetTurningColliderGravityScale(self, g_playerGravityScale);
    SetColliderMass(self, g_playerMass);
    // Mark the attack volumes (cane, dive, jump attack, dive collection, electric roll); the
    // electric roll's also gets a link record, flagged LINK_FOLLOW_ROTATION and following nothing.
    MarkAttackVolume(self->attackVolumes[ATTACK_VOLUME_CANE]);
    MarkAttackVolume(self->attackVolumes[ATTACK_VOLUME_DIVE]);
    MarkAttackVolume(self->attackVolumes[ATTACK_VOLUME_JUMP_ATTACK]);
    MarkAttackVolume(self->attackVolumes[ATTACK_VOLUME_DIVE_COLLECTION]);
    Collider* volume = self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL];
    if (volume != NULL) {
        volume->colliderFlags |= COLLIDER_FLAG_PART_UNTOUCHABLE;
        if (self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL]->linkRecord == NULL) {
            self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL]->linkRecord = (LinkRecord*)AllocateZeroedFrontMemory(sizeof(LinkRecord));
        }
        self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL]->linkRecord->flags |= LINK_FOLLOW_ROTATION;
        self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL]->linkRecord->followed = NULL;
    }
    // No ledge-hang animation node of its own: hang with the air state's.
    if (self->stateNodes[PLAYER_STATE_LEDGE_HANG] == NULL) {
        self->stateNodes[PLAYER_STATE_LEDGE_HANG] = self->stateNodes[PLAYER_STATE_AIR];
    }
    // Snapshot pose sources on Sly, his arm and the cane; the path-lean blend; the tail chain.
    self->selfPoseSource = (OwnerSnapshotAttachment*)CreatePoseSource(self->world, self, &g_snapshotPoseSourceMethods);
    InsertAttachment(self, self->selfPoseSource);
    self->snapshotPoseFirst = (OwnerSnapshotAttachment*)CreatePoseSource(self->world, (PlacedObject*)self->armPartB, &g_snapshotPoseSourceMethods);
    self->snapshotPoseFirst->key = 5;
    InsertAttachment((PlacedObject*)self->armPartB, self->snapshotPoseFirst);
    self->snapshotPoseSecond = (OwnerSnapshotAttachment*)CreatePoseSource(self->world, (PlacedObject*)(self->cane), &g_snapshotPoseSourceMethods);
    self->snapshotPoseSecond->key = 5;
    InsertAttachment((PlacedObject*)(self->cane), self->snapshotPoseSecond);
    self->flags &= ~PLACED_FLAG_AREA_CULL_MODE_MASK;
    self->flags &= ~PLACED_FLAG_FADE_CULL_MODE_MASK;
    BuildCombinedBlendAnimation(self, sizeof(BlendItemSlot), PATH_LEAN_ITEM_COUNT, (u8*)self->pathLeanItems, 0, NULL, NULL, (BlendAnimation**)&self->pathLeanBlend);
    self->pathLeanItems[PATH_LEAN_CENTER].weight = 1.0f;
    if (self->pathLeanBlend != NULL) {
        SetBlendItemWeights(self->pathLeanBlend, sizeof(BlendItemSlot), PATH_LEAN_ITEM_COUNT, self->pathLeanItems);
    }
    if (self->tailChain != NULL) {
        self->tailChain->iterations = 2;
    }
}

// x + t (y + t z) of a curve's three coefficients.
static inline f32 EvalCurve3(const f32* coeffs, f32 t) { return coeffs[0] + t * (coeffs[1] + t * coeffs[2]); }

// a blended toward b by t.
static inline f32 BlendRamp(f32 t, f32 a, f32 b)
{
    return (1.0f - t) * a + t * b;
}

// m turned so that its z axis lies along to: returns the angle between them, with the axis in
// axis, the turn about it in turn, and m's rows each rotated by the turn into out.
static inline f32 TiltRotation(Mat3* out, Mat3* turn, const Mat3& m, const Vec4& to, Vec4* axis)
{
    const u128* mRows = (const u128*)&m;
    f32 angle = ComputeAngleBetweenVectors(&m.r[2], &to, axis);
    BuildAxisAngleMatrix((const Vec4*)axis, angle, turn);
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
// and the forces that keep the pivot still under the spin.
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
        blend = g_unitRange.Limit(EvalCurve3(g_steeringBlendByLeanCurve, self->stickLevel));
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
            pivot = self->probeVertex;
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

// Stores value as the direction at dir and steers the player toward the offset along it.
static inline void SteerAlongDirection(Player* self, Vec4* aim, Vec4* dir, s128 value, f32 limit)
{
    StoreQuadword((u128*)dir, value);
    SteerColliderTowardRotation(self, NULL, NULL, aim, (f32*)dir, limit);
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
        TurnPlayerTowardHook(self);
        break;
    case PLAYER_STATE_CLIMB:
        StepPlayerClimbing(self);
        break;
    case PLAYER_STATE_HURT:
        StepPlayerHurt(self);
        break;
    case PLAYER_STATE_CONTEXT:
        StepPlayerInContext(self);
        break;
    case PLAYER_STATE_ROLL:
        switch (self->subState) {
        case PLAYER_SUBSTATE_ROLL_END:
            // Ending a roll: turn back upright to the heading.
            BuildAxisAngleMatrix(&g_unitZVector, self->heading, &frame);
            TurnColliderTowardRotation(self, g_gameClock.dt, &frame, g_rollEndTurnGain);
            break;
        case PLAYER_SUBSTATE_ROLL_AIRBORNE:
        case PLAYER_SUBSTATE_ROLL: {
            // Rolling: spin about the axis across the heading (a quarter turn from it) at the
            // rate that rolls the ball at the speed the stick asks for.
            ComputePolarOffset((Vec3*)&frame.r[0], self->heading + HALF_PI, self->stickLevel * g_rollSpeed / self->sphereRadius, 0.0f);
            f32* gainTable = g_rollSpinGain;
            StoreFloatAsQuadword((u128*)&levelWord, self->stickLevel);
            level = levelWord;
            CopyQuadword((u128*)&gain, gainTable);
            SteerAlongDirection(self, &frame.r[0], &frame.r[1], ScaleQuadword(level, gain), dt);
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
            SteerColliderTowardPosition(self, NULL, NULL, &g_zeroVector, g_keySceneStopGain, dt);
            TurnColliderTowardRotation(self, g_gameClock.dt, &self->headingMatrix, &self->turnRamp.maxSpeed);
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
void ComputePlayerSlideRates(Player* self, BodyContact* out, s32 end)
{
    if (self->state == PLAYER_STATE_ROLL) {
        out->friction = g_rollContactFriction;
        out->bounce = g_rollContactBounce;
    } else if (self->state == PLAYER_STATE_CLIMB) {
        out->friction = 0.0f;
        out->bounce = 0.0f;
    } else if (self->descriptor()->isGroundContact(self, out, end) != 0) {
        // On ground, but a sliding rail keeps no friction.
        if (self->state == PLAYER_STATE_CONTEXT && self->contextMode == PLAYER_CONTEXT_MODE_RAIL && self->rail->slides != 0) {
            out->friction = 0.0f;
            out->bounce = 0.0f;
        } else {
            f32 friction = g_standContactFriction;
            out->bounce = 0.0f;
            out->friction = friction;
        }
    } else if (self->state == PLAYER_STATE_HURT) {
        s32 subState = self->subState;
        if (subState == PLAYER_SUBSTATE_SINK_SURVIVE || subState == PLAYER_SUBSTATE_DEATH_SINK) {
            f32 friction = g_hurtContactFriction;
            out->bounce = 0.0f;
            out->friction = friction;
        } else {
            out->friction = g_hurtContactFriction;
            out->bounce = g_hurtContactBounce;
        }
    } else {
        out->friction = 0.0f;
        out->bounce = 0.0f;
    }
    out->friction = out->friction / self->gravityScale;
}

// The player's contact-limit method (class 0x07). Hurt, for a friction item, the limit drops to at
// most a share of Sly's weight (mass times gravity): per step's time in the half-step solve, a
// fixed share in the others; in every other state the collider's clamp applies.
void ClampPlayerContactLimit(Player* self, s32 flags, ActiveSetItem* item)
{
    if (self->state == PLAYER_STATE_HURT) {
        if (flags & SOLVE_ITEM_FRICTION) {
            f32 limit;
            if (flags & SOLVE_HALF_STEP) {
                limit = -self->mass * self->gravity.z * g_gameClock.dt * g_hurtContactLimitRate;
            } else {
                limit = -self->mass * self->gravity.z * g_hurtContactLimitScale[0];
            }
            if (limit < item->limit) {
                item->limit = limit;
            }
        }
    } else {
        ClampColliderContactLimit(self, flags, item);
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
    self->extraContacts = NULL;
    switch (self->state) {
    case PLAYER_STATE_CLIMB:
        PinPlayerToClimbable(self);
        break;
    case PLAYER_STATE_CONTEXT:
        PinPlayerToSpireOrRail(self);
        break;
    case PLAYER_STATE_LEDGE_HANG: {
        Vec4 pos;
        Mat3 frame;
        Vec4 flip;
        TransformPointBetweenFrames(self->ledgeCollider, NULL, (Vec4*)self->ledgeLocalPoint, &pos);
        Vu0::Q(flip) = Vu0::FromFloat(-1.0f);
        Vu0::Q(frame.r[0]) = Vu0::MulX(Vu0::Q(self->ledgeOffset), Vu0::Q(flip));
        Vu0::Q(pos) = Vu0::Add(Vu0::Q(pos), Vu0::Q(self->ledgeSlack));
        BuildPerpendicularPair(&frame.r[0], &frame.r[1], &g_unitZVector, &g_unitZVector);
        Vu0::Q(pos) = Vu0::Sub(Vu0::Q(pos), Vu0::Rotate(frame, Vu0::Q(self->ledgeHandOffset)));
        AddPlayerObjectContacts(self, PLAYER_CONTACT_HOLD_ALL, self->ledgeCollider, &pos, NULL, &self->worldPos);
        break;
    }
    }
}

// The player's ground-contact test (class 0x07, virtual method 90). Rolling, a contact is ground
// when its normal, signed by the side (g_contactSideSigns), points up at least 0.7 and it is a
// sphere on a mesh vertex, edge or face on side 0; in every other state the turning collider's
// test decides.
s32 IsPlayerGroundContact(Player* self, BodyContact* contact, s32 side)
{
    if (self->state != PLAYER_STATE_ROLL) {
        return IsTurningColliderGroundContact(self, contact, side);
    }
    if (contact->normal.z * g_contactSideSigns[side] < 0.7f) {
        return 0;
    }
    s32 kind = contact->kind;
    if (kind < CONTACT_KIND_SPHERE_SPHERE) {
        if (kind >= CONTACT_KIND_SPHERE_VERTEX) {
            return side == 0;
        }
    }
    return 0;
}

// The player's contact resolution for one end of a contact (class 0x07). Hurt, the contact of
// the lowest vertex (CONTACT_KIND_VERTEX_FACE, side 0) gains the part of the heading velocity
// along the surface.
// In every other state but the roll, a ground contact goes through the turning collider's
// resolution, and a contact on Sly himself loses the velocity of his spin at the point.
void ResolvePlayerContact(Player* self, BodyContact* contact, s32 side)
{
    ContactEnd* end = &contact->end[side];
    if (self->state == PLAYER_STATE_HURT) {
        if (contact->kind == CONTACT_KIND_VERTEX_FACE && side == 0 && contact->featureEnd0.vertex == self->lowestVertex) {
            Vec4 tangential;
            u128 heading = Vu0::Rotate(self->headingMatrix, Vu0::Q(self->headingVelocity));
            Vu0::Q(tangential) = Vu0::Sub(heading, Vu0::MulX(Vu0::Q(contact->normal), Vu0::Dot(heading, Vu0::Q(contact->normal))));
            Vu0::Q(contact->end[0].velocity) = Vu0::Add(Vu0::Q(contact->end[0].velocity), Vu0::Q(tangential));
        }
    } else if (self->state != PLAYER_STATE_ROLL) {
        if (self->descriptor()->isGroundContact(self, contact, side)) {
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
void HandlePlayerNotification(Player* self, s32 kind, ObjectNotice* msg)
{
    HandleSwitchedColliderNotification(self, kind, msg);
    switch (kind) {
    // An animation player ended: queue the state that follows the finished clip.
    case OBJECT_NOTIFY_ANIMATION_ENDED:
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
    case OBJECT_NOTIFY_ANIMATION_LOOPED:
        if ((void*)msg == self->stateAnimPlayer) {
            switch (self->state) {
            case PLAYER_STATE_WALK_EIGHT_WAY:
            case PLAYER_STATE_CONTEXT:
                self->eightWayHalf = EIGHT_WAY_HALF_UNCHOSEN;
                break;
            }
        }
        break;
    // An animation marker of one of Sly's clips.
    case OBJECT_NOTIFY_ANIMATION_MARKER: {
        AnimationPlayer* animPlayer = msg->player;
        if (animPlayer != self->stateAnimPlayer && animPlayer != self->caneAnimPlayer) {
            StateWalker* walker = self->stateWalker;
            if (walker == NULL || animPlayer != (void*)walker->player) {
                break;
            }
        }
        switch (msg->code) {
        // Root motion: set the velocity from the clip's moved track.
        case ANIMATION_MARKER_ROOT_MOTION: {
            Vec4 velocity;
            AnimationTrack* track = animPlayer->anim->movedTrack;
            if (track == NULL) {
                break;
            }
            PositionCurve* curve = track->pos;
            curve->vt->eval(curve, self, animPlayer->time, animPlayer->speed, 0, NULL, &velocity);
            Vu0::Q(velocity) = Vu0::Rotate(self->headingMatrix, Vu0::Q(velocity));
            self->descriptor()->setVelocity(self, &velocity);
            if (animPlayer == self->stateAnimPlayer) {
                Vec4 flip;
                u128 minus = Vu0::FromFloat(-1.0f);
                Vu0::Q(self->headingVelocity) = Vu0::MulX(Vu0::Q(velocity), minus);
                Vu0::Q(flip) = minus;
            }
            break;
        }
        case ANIMATION_MARKER_SPIN_START:
            if (self->subState == PLAYER_SUBSTATE_DIVE_COLLECTION) {
                self->spinTargetRate = (f32)g_diveCollectionSpinRate;
            } else {
                self->spinTargetRate = (f32)g_spinTargetRateDefault;
            }
            break;
        case ANIMATION_MARKER_SPIN_STOP:
            self->spinTargetRate = 0;
            break;
        case ANIMATION_MARKER_HOLD_FOCUS:
            self->holdFocus = 1;
            break;
        case ANIMATION_MARKER_RELEASE_FOCUS:
            Vu0::Q(self->poseOffset) = Vu0::Sub(Vu0::Q(self->focusPoint), Vu0::Q(self->pos));
            self->holdFocus = 0;
            self->poseOffset.z = 0.0f;
            break;
        // Key scene: a key effect (0x1A) flies from Sly to the keyTarget of each of the key lock's
        // padlocks, one for each key found in the episode.
        case ANIMATION_MARKER_KEYS_FLY_OUT: {
            f32 timeLeft = GetAnimationMarkerTime(self->stateAnimPlayer->anim, ANIMATION_MARKER_KEYS_OPEN) - msg->time;
            self->data.effectCount = 0;
            s32 most = g_currentEpisode->keysFound;
            s32 count = self->keyLock->objectCount;
            s32 keyCount = MinOfCounts(count, most);
            for (s32 i = 0; i < keyCount; i++) {
                Padlock* padlock = self->keyLock->objects[i];
                Effect* keyEffect = CreateEffect(KEY_EFFECT_KIND, NULL);
                self->data.effects[self->data.effectCount++] = keyEffect;
                if (keyEffect != NULL) {
                    f32 nearest = KEY_EFFECT_MIN_DISTANCE;
                    keyEffect->vt->init(keyEffect, (u8*)&self->data.trailSources[0]->worldPos, g_keyEffectScale, NULL);
                    AddEffectListener(keyEffect, self);
                    PlacedObject* key = padlock->keyTarget;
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
        // Key scene: each padlock given a key opens (KEY_LOCK_OPEN_ALL when every key is found, else
        // KEY_LOCK_OPEN_SOME), the others show KEY_LOCK_MISSING; the lock itself opens, and sets its
        // flag in the episode's flags, only when every key is found. Then the effects fly back.
        case ANIMATION_MARKER_KEYS_OPEN: {
            s32 i;
#ifdef VERSION_EU
            // PAL opens them all only when every key is found and the memory checksum has not failed.
            s32 all = !(g_currentEpisode->keysFound < self->keyLock->objectCount) && g_memoryChecksumFailed == 0;
            for (i = 0; i < self->keyLock->objectCount; i++) {
                Padlock* padlock = self->keyLock->objects[i];
                if (i < g_currentEpisode->keysFound) {
                    if (all) {
                        SetStateWalkerTarget(padlock->walker, KEY_LOCK_OPEN_ALL);
                    } else {
                        SetStateWalkerTarget(padlock->walker, KEY_LOCK_OPEN_SOME);
                    }
                } else {
                    SetStateWalkerTarget(padlock->walker, KEY_LOCK_MISSING);
                }
            }
            if (all) {
                SetStateWalkerTarget(self->keyLock->walker, KEY_LOCK_OPEN_ALL);
                g_currentEpisode->flags |= self->keyLock->flagMask;
            } else {
                SetStateWalkerTarget(self->keyLock->walker, KEY_LOCK_OPEN_SOME);
            }
#else
            for (i = 0; i < self->keyLock->objectCount; i++) {
                Padlock* padlock = self->keyLock->objects[i];
                s32 most = g_currentEpisode->keysFound;
                if (i < most) {
                    if (!(most < self->keyLock->objectCount)) {
                        SetStateWalkerTarget(padlock->walker, KEY_LOCK_OPEN_ALL);
                    } else {
                        SetStateWalkerTarget(padlock->walker, KEY_LOCK_OPEN_SOME);
                    }
                } else {
                    SetStateWalkerTarget(padlock->walker, KEY_LOCK_MISSING);
                }
            }
            if (!(g_currentEpisode->keysFound < self->keyLock->objectCount)) {
                SetStateWalkerTarget(self->keyLock->walker, KEY_LOCK_OPEN_ALL);
                g_currentEpisode->flags |= self->keyLock->flagMask;
            } else {
                SetStateWalkerTarget(self->keyLock->walker, KEY_LOCK_OPEN_SOME);
            }
#endif
            f32* marker = (f32*)FindAnimationMarkerEvent(self->stateAnimPlayer->anim, ANIMATION_MARKER_KEYS_RETURN_END);
            if (marker == NULL) {
                break;
            }
            f32 timeLeft = marker[0] - self->stateAnimPlayer->time;
            self->data.effectCount = 0;
            s32 most = g_currentEpisode->keysFound;
            s32 count = self->keyLock->objectCount;
            s32 keyCount = MinOfCounts(count, most);
            for (i = 0; i < keyCount; i++) {
                Padlock* padlock = self->keyLock->objects[i];
                Effect* keyEffect = CreateEffect(KEY_EFFECT_KIND, NULL);
                self->data.effects[self->data.effectCount++] = keyEffect;
                if (keyEffect != NULL) {
                    f32 nearest = KEY_EFFECT_MIN_DISTANCE;
                    keyEffect->vt->init(keyEffect, (u8*)&padlock->keyTarget->worldPos, 1.0f / g_keyEffectScale, NULL);
                    AddEffectListener(keyEffect, self);
                    f32 distance = Vu0::ToFloatMoved(Vu0::Length(Vu0::Sub(Vu0::Q(padlock->keyTarget->worldPos), Vu0::Q(self->data.trailSources[0]->worldPos))));
                    keyEffect->object = self->data.trailSources[0];
                    distance = nearest >? distance;
                    f32 life = timeLeft <? (distance * (1.0f / KEY_EFFECT_BACK_SPEED));
                    keyEffect->life = life;
                    keyEffect->acceleration = g_currentWorld->gravity;
                    keyEffect->source = (BaseObject*)padlock->keyTarget;
                    keyEffect->start = g_gameClock.time + (timeLeft - life);
                }
            }
            break;
        }
        case ANIMATION_MARKER_PRESS_ARM:
            self->pressArmed = 1;
            break;
        case ANIMATION_MARKER_PRESS_DISARM:
            self->pressArmed = 0;
            break;
        case ANIMATION_MARKER_CALLBACK:
            self->pendingFlags |= PLAYER_PENDING_CALLBACK;
            break;
        case ANIMATION_MARKER_NEXT_ATTACK:
            self->nextAttackAllowed = 1;
            break;
        }
        break;
    }
    // Entered or left a containing collider.
    case OBJECT_NOTIFY_CONTACT_BEGAN:
        if (msg->object == self) {
            self->containingCollider = msg->source;
            for (u32 slot = 0; slot < 8; slot++) {
                self->hitStamps[slot].time = 0;
            }
        }
        break;
    case OBJECT_NOTIFY_CONTACT_ENDED:
        if (msg->object == self && msg->source == self->containingCollider) {
            self->containingCollider = NULL;
        }
        break;
    // The object Sly holds (hook, path, spire or rail) goes away: drop him.
    case OBJECT_NOTIFY_DETACHED: {
        // Each hold has its own object; on a rail, the track is the object that goes away.
        switch (self->state) {
        case PLAYER_STATE_SWING:
            if (self->swingHook == (void*)msg) {
                DropPlayerFromHold(self);
            }
            break;
        case PLAYER_STATE_CLIMB:
            if (self->climbable == (void*)msg) {
                DropPlayerFromHold(self);
            }
            break;
        case PLAYER_STATE_CONTEXT:
            if (self->contextMode != PLAYER_CONTEXT_MODE_RAIL) {
                if (self->contextMode != PLAYER_CONTEXT_MODE_SPIRE) {
                    break;
                }
                if (self->spire == (void*)msg) {
                    DropPlayerFromHold(self);
                }
                break;
            }
            if (self->rail == (void*)msg) {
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
    if (self->aimTarget != NULL) {
        GetObjectWorldPosition(self->aimTarget, &pos);
        Vu0::Q(delta) = Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->worldPos));
        y = delta.y;
        x = delta.x;
    } else if (self->climbable != NULL) {
        PathCurve* curve = self->climbable->curve;
        if (curve->vt->sampleAtLength != NULL) {
            curve->vt->sampleAtLength(curve, self->climbablePos, &pos, NULL);
        }
        TransformPointBetweenFrames((PlacedObject*)self->climbable->parent, NULL, &pos, &delta);
        Vu0::Q(curveDelta) = Vu0::Sub(Vu0::Q(delta), Vu0::Q(self->worldPos));
        y = curveDelta.y;
        x = curveDelta.x;
    } else {
        return 0;
    }
    self->heading = ArctangentOfRatio(y, x);
    return 1;
}

// The smaller of two floats.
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

// The direction of a path curve at t (its sampleAtLength method, when it has one) turned from the
// curve's frame into the world.
static inline void SampleCurveDirection(PathCurve* curve, PlacedObject* frame, f32 t, Vec4* dir)
{
    if (curve->vt->sampleAtLength != NULL)
        ((void (*)(PathCurve*, f32, s32, Vec4*))curve->vt->sampleAtLength)(curve, t, 0, dir);
    TransformDirectionBetweenFrames(frame, NULL, dir, dir);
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
        mode = POSE_SOURCE_MODE_SNAP;
        if (self->rail->slides != 0) {
            Vu0::Q(self->rigPoseSource->pos) = Vu0::Q(g_railSlideAttackRigOffset);
            angles = g_railSlideAttackRigAngles;
        } else {
            Vec4 footDelta;
            Mat3 tilt;
            Vu0::Q(footDelta) = Vu0::Sub(Vu0::Q(self->footAttachmentA->pos), Vu0::Q(self->footAttachmentB->pos));
            f32 angle = g_railWalkAttackTiltScale * ArctangentOfRatio(footDelta.z, g_railWalkFootSpan);
            BuildAxisAngleMatrix(&g_unitYVector, angle, &tilt);
            Vu0::Q(self->rigPoseSource->pos) = Vu0::Add(Vu0::Q(g_railWalkAttackRigPivot), Vu0::Rotate(tilt, Vu0::Sub(Vu0::Q(g_railWalkAttackRigOffset), Vu0::Q(g_railWalkAttackRigPivot))));
            angles = g_railWalkAttackRigAngles;
        }
        BuildEulerRotationMatrix((const Vec4*)angles, &self->rigPoseSource->rot);
    } else {
        mode = POSE_SOURCE_MODE_UNSET;
    }
    OwnerSnapshotAttachment* part = self->rigPoseSource;
    if (part->positionMode != mode) {
        part->rotationMode = mode;
        s32 next = self->rigPoseSource->rotationMode;
        part->positionMode = next;
        self->rigObject->descriptor()->chooseActiveAttachments(self->rigObject);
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
    PlacedObject* frame = NULL;
    Vec4* contactPoint = NULL;
    OwnerSnapshotAttachment* lead = self->rigAttachment;
    if (lead == NULL || lead->positionMode == POSE_SOURCE_MODE_UNSET)
        return;
    switch (self->state) {
    case PLAYER_STATE_STAND:
        if (self->groundContact != 0) {
            frame = self->groundContactPart;
            contactPoint = &self->groundContactPoint;
        }
        break;
    case PLAYER_STATE_CONTEXT:
        if (self->subState == PLAYER_SUBSTATE_CONTEXT_IDLE) {
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_SPIRE: {
                SpirePoint* target = self->spire;
                frame = (PlacedObject*)target->parent;
                ConvertPositionToWorld(target, &pos);
                contactPoint = &pos;
                break;
            }
            case PLAYER_CONTEXT_MODE_RAIL: {
                Rail* target = self->rail;
                PathCurve* curve = target->curve;
                frame = (PlacedObject*)target->parent;
                if (curve->vt->sampleAtTime != NULL)
                    ((void (*)(PathCurve*, f32, Vec4*, Vec4*))curve->vt->sampleAtTime)(curve, self->railTime, &pos, &vel);
                TransformPointBetweenFrames(frame, NULL, &pos, &pos);
                contactPoint = &pos;
                // Sliding on a rail: the change of velocity between now and a point ahead on
                // the rail, which also leans Sly into the curve.
                if (self->rail->slides != 0) {
                    Vu0::Q(vel) = Vu0::DivX(Vu0::Q(vel), Vu0::Length(Vu0::Q(vel)));
                    f32 speed = Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->velocity), Vu0::Q(vel)));
                    Vu0::Q(work) = Vu0::FromFloat(speed);
                    Vu0::Q(along) = Vu0::MulX(Vu0::Q(vel), Vu0::Q(work));
                    f32 ahead = self->railDistance + speed * g_motionLookaheadTime;
                    f32 len = curve->vt->endLength(curve);
                    if (curve->wrap != 0) {
                        ahead = WrapModulo(ahead, len);
                    } else {
                        ahead = ClampBetween(ahead, *curve->lengths, len);
                    }
                    SampleCurveDirection(curve, frame, ahead, &vel);
                    Vu0::Set(work, Vu0::FromFloat(speed));
                    Vu0::Q(side) = Vu0::MulX(Vu0::DivX(Vu0::Q(vel), Vu0::Length(Vu0::Q(vel))), *(const u128*)&work);
                    Vu0::Q(turnDelta) = Vu0::Sub(Vu0::Q(side), Vu0::Q(along));
                    if (self->pathLeanBlend != NULL) {
                        u128 normal = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(vel));
                        Vu0::Q(work) = Vu0::DivX(normal, Vu0::Length(normal));
                        f32 turn = ClampBetween(SplitVectorAlongAxis(&turnDelta, &work, NULL, &turnDelta) / g_followPullRange, -1.0f, 1.0f);
                        if (self->railReversed != 0)
                            turn = -turn;
                        f32 lean = ApproachValueClampingVelocity(self->pathLean, self->pathLeanRate, turn * (2.0f - __builtin_fabsf(turn)), g_gameClock.dt, g_hookTurnRamp, &self->pathLeanRate);
                        self->pathLean = lean;
                        f32 right = lean >? 0.0f;
                        f32 left = -lean >? 0.0f;
                        self->pathLeanItems[PATH_LEAN_RIGHT].weight = right;
                        self->pathLeanItems[PATH_LEAN_LEFT].weight = left;
                        self->pathLeanItems[PATH_LEAN_CENTER].weight = 1.0f - right - left;
                        SetBlendItemWeights(self->pathLeanBlend, sizeof(BlendItemSlot), PATH_LEAN_ITEM_COUNT, self->pathLeanItems);
                    }
                    goto motion;
                }
                break;
            }
            }
        }
        break;
    }
    if (frame == NULL)
        return;
motion:
    // The acceleration of that point (plus the rail's turn) gives a pull on the hips, sideways
    // and down, limited by the feet's heights; the arms follow unless the cane is in use.
    ComputeObjectMotionInFrame(frame, NULL, contactPoint, &vel, NULL, NULL, NULL);
    TransformPointBetweenFrames(NULL, (PlacedObject*)frame, contactPoint, &along);
    Vu0::Q(side) = Vu0::Zero();
    TransformPointAtTime(frame, NULL, g_motionLookaheadTime, &along, NULL, &side, NULL);
    Vu0::Q(work) = Vu0::DivX(Vu0::Sub(Vu0::Add(Vu0::Q(turnDelta), Vu0::Q(side)), Vu0::Q(vel)), Vu0::ScalarAt(g_motionLookaheadTime));
    f32 dist = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(work), Vu0::Q(work))));
    if (0.0001f < dist) {
        f32 pull = g_unitRange.Limit(EvalCurve3(g_followPullCurve, MinF(1.0f, dist / g_followPullRange)));
        Vu0::Q(work) = Vu0::RotateTransposed(self->headingMatrix, Vu0::Q(work));
        Vu0::Q(push) = Vu0::FromFloats(work.x * g_followPullOffset * pull / dist, work.y * g_followPullOffset * pull / dist, g_followPullDrop * pull);
    } else {
        Vu0::Q(push) = Vu0::Q(g_zeroVector);
    }
    Vu0::Q(self->rigAttachment->pos) = Vu0::Q(push);
    f32 footLimitA = EvalCurve3(g_followPullFootCurve, self->footAttachmentA->pos.z);
    f32 footLimitB = EvalCurve3(g_followPullFootCurve, self->footAttachmentB->pos.z);
    f32 height;
    if (push.z < footLimitA)
        height = footLimitB <? push.z;
    else
        height = footLimitB <? footLimitA;
    self->rigAttachment->pos.z = height;
    if (self->caneMode == PLAYER_CANE_MODE_NONE) {
        u128 armPush = Vu0::MulX(Vu0::Q(push), Vu0::ScalarAt(g_followPullArmScale[0]));
        Vu0::Q(self->armAttachmentA->pos) = armPush;
        Vu0::Q(self->armAttachmentB->pos) = armPush;
    } else {
        self->armAttachmentB->pos = self->armAttachmentA->pos = g_zeroVector;
    }
}

// The leg part's link record (PlacedObject::linkRecord, a two-segment chain) as MeasurePlayerFootProbe
// reads it: the part's offset and extent in the union LinkRecord gives the followed objects (0x60, 0x70),
// then the chain's upper joint (LinkRecord::linkParent, read as an object) and its lower segment
// (LinkRecord::chainEnd), whose position is the second extent. It reads LinkRecord's
// union as two vectors where attachment.h names the followed objects.
struct ProbeBody { u8 recordHead[0x60]; Vec4 partOffset; Vec4 extent; void* probeOrigin; PlacedObject* extentSource; };

// The clip marker event whose time is the pose a foot probe is measured at [inference: the foot
// planted]; time 0 when the clip has none.
#define FOOT_PROBE_MARKER_EVENT 0x142

// Measures a foot probe for a part, only when the state's animation has changed since the record
// was filled: samples the animation (at its FOOT_PROBE_MARKER_EVENT time) for the foot, the part
// and the body, then stores in the record the probe's start, the segment's ends, the radius (the
// body's two extents plus 10) and the first collider span hit by the segment. UpdatePlayerStanding
// calls it for each foot.
void MeasurePlayerFootProbe(Player* self, PlacedObject* footTip, PlacedObject* leg, void* part, f32 footLift, FootProbe* record)
{
    FootProbe* rec = record;
    AnimationPlayer* node;
    // The clip that drives Sly now: the state walker's, or the cane's during a standing attack.
    if (self->state == PLAYER_STATE_STAND) {
        if (self->caneMode < PLAYER_CANE_MODE_CLIMB_GRAB) {
            if (self->caneMode < PLAYER_CANE_MODE_ATTACK_A_STANDING) {
                node = (self->stateWalker)->player;
            } else {
                node = self->caneAnimPlayer;
            }
        } else {
            node = (self->stateWalker)->player;
        }
    } else if (self->stateWalker != NULL) {
        node = (self->stateWalker)->player;
    } else {
        node = self->stateAnimPlayer;
    }
    if (node->anim == rec->animation) {
        return;
    }
    rec->animation = node->anim;
    f32 markerTime = 0.0f;
    f32* found = (f32*)FindAnimationMarkerEvent(node->anim, FOOT_PROBE_MARKER_EVENT);
    if (found != NULL) {
        markerTime = *found;
    }
    Vec4 footPoint;
    Vec4 probeOrigin;
    Vec4 partPoint;
    Mat3 partRotation;
    Vec4 segmentTop;
    Vec4 segmentBottom;
    ColliderSpan span;
    // Sample the foot, the probe origin and the leg at the marker time, then cast a vertical
    // segment through the foot point against the world.
    SampleAnimationFrameChain((Animation*)node->anim, markerTime, 0.0f, footTip, (PlacedObject*)self, 1, &footPoint, NULL, NULL, NULL);
    ProbeBody* legBody = (ProbeBody*)leg->linkRecord;
    footPoint.z = footPoint.z - footLift;
    SampleAnimationFrameChain((Animation*)node->anim, markerTime, 0.0f, (PlacedObject*)legBody->probeOrigin, (PlacedObject*)self, 1, &probeOrigin, NULL, NULL, NULL);
    SampleAnimationFrameChain((Animation*)node->anim, markerTime, 0.0f, (PlacedObject*)leg, (PlacedObject*)self, 1, &partPoint, &partRotation, NULL, NULL);
    Vu0::Q(partPoint) = Vu0::Add(Vu0::Vec::Of(partPoint), Vu0::Rotate(partRotation, Vu0::Vec::Of(((ProbeBody*)leg->linkRecord)->partOffset))).q;
    *(Vu0::Vec*)&rec->probeStart = Vu0::Add(Vu0::Vec::Of(probeOrigin), Vu0::Sub(Vu0::Vec::Of(footPoint), Vu0::Vec::Of(partPoint)));
    ProbeBody* body = (ProbeBody*)leg->linkRecord;
    rec->radius = Vu0::ToFloatMoved(Vu0::Length(Vu0::Vec::Of(body->extentSource->pos))) + Vu0::ToFloatMoved(Vu0::Length(Vu0::Vec::Of(body->extent))) + 10.0f;
    Vu0::Vec up = Vu0::Vec::Of(g_unitZVector);
    Vu0::Q(segmentTop) = Vu0::MulAddX(Vu0::Vec::Of(footPoint), up, Vu0::Vec::ScalarAtValue(g_footProbeTopOffset)).q;
    Vu0::Q(segmentBottom) = Vu0::MulAddX(Vu0::Vec::Of(footPoint), up, Vu0::Vec::ScalarAtValue(g_footProbeBottomOffset)).q;
    rec->hit = 0 < CollectBoundsSpans(&rec->probeStart, &segmentTop, &segmentBottom, rec->radius, 1, &span);
    rec->footPoint = footPoint;
    rec->segmentStart = span.q[0];
    rec->segmentEnd = span.q[1];
}

// Checks one foot's ground with the probe MeasurePlayerFootProbe stored: casts the stored segment
// against the colliders in its box, and on a hit writes the offset from the hit to the probe's
// start into the part's record. Gives 0 only when nothing is hit while the player is on the ground
// and the segment's far end is below -85; every other case gives 1.
s32 ProbePlayerFootGround(Player* self, FootProbe* record, OwnerSnapshotAttachment* part)
{
    FootProbe* probe = record;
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
    TransformPointBetweenFrames(self, NULL, &probe->segmentStart, &from);
    TransformPointBetweenFrames(self, NULL, &probe->segmentEnd, &to);
    GatherCollidersInBox(self->world, (Collider*)self->root, &from, &to, NULL, NULL, &count, &list);
    Collider* found = FindNearestSpanObject(0, &from, &to, count, list, &span);
    PopBackMemoryMark();
    if (found != NULL) {
        Vu0::Q(span.q[0]) = Vu0::Sub(Vu0::Q(span.q[0]), Vu0::Q(g_unitZVector));
        TransformPointBetweenFrames(NULL, (PlacedObject*)self, (Vec4*)&span, &hitPoint);
        Vu0::Q(part->pos) = Vu0::Sub(Vu0::Q(hitPoint), Vu0::Q(probe->footPoint));
        return 1;
    }
    part->pos = g_zeroVector;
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
            ComputeObjectMotionInFrame(self->groundContactPart, NULL, &self->groundContactPoint, NULL, (Vec4*)&spin, NULL, NULL);
            spin.z = ClampToMagnitude(spin.z, 10.0f);
            self->heading = self->heading + spin.z * g_gameClock.dt;
        }
    }
    if (self->footAttachmentA == NULL) {
        return;
    }
    // Both feet probe for ground 5 units below their posed height.
    MeasurePlayerFootProbe(self, self->footTipA, self->legPartA, self->footAttachmentA, 5.0f, &self->footProbeA);
    MeasurePlayerFootProbe(self, self->footTipB, self->legPartB, self->footAttachmentB, 5.0f, &self->footProbeB);
    if (ProbePlayerFootGround(self, &self->footProbeA, self->footAttachmentA) != 0 && ProbePlayerFootGround(self, &self->footProbeB, self->footAttachmentB) != 0) {
        return;
    }
    // A foot over nothing: teeter at the edge, once.
    if (self->edgeEntered == 0 && self->stateGraph != NULL) {
        if (FindStateEntryIndex(self->stateGraph, PLAYER_WALKER_ENTRY_EDGE) >= 0) {
            TeleportStateWalker(self->stateWalker, PLAYER_WALKER_ENTRY_EDGE);
        }
        self->edgeEntered = 1;
    }
}

// Launches Sly along a ballistic arc to target (from 75 units below his position, at the given
// angle); unless he is hurt, he goes into the air (PLAYER_SUBSTATE_LAUNCHED) with his steering in
// the air scaled, losing the double jump when scale is 0.
void LaunchPlayerOnArc(Player* self, void* target, f32 angle, f32 scale)
{
    Vec4 start = self->worldPos;
    start.z = start.z - 75.0f;
    Vec4 launch;
    ComputeBallisticLaunchVelocity(angle, &start, (Vec4*)target, &launch, self);
    self->descriptor()->setVelocity(self, &launch);
    if (self->state != PLAYER_STATE_HURT) {
        SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_LAUNCHED);
        self->airSteerSpeed = self->airSteerSpeed * scale;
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
        self->jumpKind = PLAYER_JUMP_KIND_FROM_HOLD;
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
    BuildAxisAngleMatrix((const Vec4*)&axis, self->spinAngle - g_gameClock.dt * self->spinRate * t, &spinTurn);
    Mat3 via;
    Mat3 turned;
    MulRotationThenCopy(&turned, self->rot, spinTurn);
    MulRotationCopiedVia(out, via, turned, ((PlacedObject*)self->armPartB)->rot);
}

// Sly's draw-time pose: eases the two fade scales (outerFadeScale, innerFadeScale) toward 1, or
// toward the see-through values while invisible and unseen, and fades the transform while either
// is under 1. It then sets the bounds radius to 500, adds a cane trail point (from the spinning
// cane) and, except while looking through the Binocucom or in the warp menu's modes 2 and 3,
// applies the transform to the object.
void BlendPlayerPose(Player* self, Camera* camera, ScaledTransform* transform)
{
    ScaledTransform out;
    Vec4 pos;
    Mat3 turned;
    Mat3 spinRotation;
    if (self->flags & PLACED_FLAG_HIDDEN) {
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
        self->outerFadeScale = ApproachValueWithRamp(self->outerFadeScale, 1.0f, g_gameClock.dt, (RampProfile*)g_playerFadeScaleRamp, NULL);
        target = 1.0f;
    }
    f32 inner = ApproachValueWithRamp(self->innerFadeScale, target, g_gameClock.dt, (RampProfile*)g_playerFadeScaleRamp, NULL);
    self->innerFadeScale = inner;
    if (self->outerFadeScale < 1.0f || inner < 1.0f) {
        BuildPlacedObjectTransform(self, transform, &out);
        transform = &out;
        out.innerFade = self->innerFadeScale;
        out.outerFade = out.outerFade * self->outerFadeScale;
    }
    // The cane's swoosh trail: a point from the spinning cane, or a break in the trail.
    self->boundRadius = 500.0f;
    if (self->spinAngle != 0.0f || self->spinRate != 0.0f) {
        OrientPlayerSpinPart(self, &spinRotation, 0.0f);
        PlacedObject* cane = (PlacedObject*)self->cane;
        Vu0::Q(pos) = Vu0::Rotate(spinRotation, Vu0::Q(cane->pos));
        Vu0::Q(pos) = Vu0::Add(Vu0::Q(((Collider*)self->armPartB)->worldPos), Vu0::Q(pos));
        MulRotationCopied(&turned, spinRotation, cane->rot);
        AddTrailPoint(&self->trail, &pos, &turned, 0, self->spinRate, g_gameClock.dt);
        ((Collider*)self->armPartB)->flags |= PLACED_FLAG_HIDDEN;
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
        AddTrailPoint(&self->trail, NULL, NULL, breakTrail, 0.0f, g_gameClock.dt);
    }
    if (self->state == PLAYER_STATE_BINOCUCOM && self->subState == PLAYER_SUBSTATE_BINOCUCOM_LOOK) {
        return;
    }
    if (g_mapScreenList.current != NULL && (u32)(g_mapScreenList.current->mode - WARP_PAGE_BROWSING) < 2) {
        return;
    }
    ApplyPlacedObjectTransform(self, camera, transform);
    ((Collider*)self->armPartB)->flags &= ~PLACED_FLAG_HIDDEN;
}

// Recomputes the collider frame, then the two feet's ground probes (BuildFootProbe on footA and
// footB), or marks both invalid when a foot is missing or Sly is at the vault.
void RecomputePlayerFrame(Player* self)
{
    RecomputeTurningColliderFrame(self);
    if (!(self->state == PLAYER_STATE_CONTEXT && self->contextMode == PLAYER_CONTEXT_MODE_VAULT)) {
        if (self->footA != NULL && self->footB != NULL) {
            BuildFootProbe(self, self->footA, self->footA, (PlacedObject*)self->legPartA, 6.0f, &self->footProbeA);
            BuildFootProbe(self, self->footB, self->footB, (PlacedObject*)self->legPartB, 6.0f, &self->footProbeB);
            return;
        }
    }
    self->footProbeA.valid = 0;
    self->footProbeB.valid = 0;
}

// Draws Sly: places the two feet on the ground their probes hit (not at the vault), and while the
// cane spins draws it four times at quarter steps back through the frame, each a quarter as
// opaque (a motion blur). Then, on a hook, updates the link pose; draws the turning collider,
// queues the cane trail ribbon if it is enabled and queues the effect ring.
void DrawPlayer(Player* self, Camera* camera, ScaledTransform* transform)
{
    Mat3 spinRotation;
    ScaledTransform matrix;

    if (!(self->state == PLAYER_STATE_CONTEXT && self->contextMode == PLAYER_CONTEXT_MODE_VAULT))
    {
        PlaceFootAtProbeHit(self, self->footA, self->footA, &self->footProbeA);
        PlaceFootAtProbeHit(self, self->footB, self->footB, &self->footProbeB);
    }
    if (self->spinAngle != 0.0f || self->spinRate != 0.0f)
    {
        ((PlacedObject*)self->armPartB)->flags &= ~PLACED_FLAG_HIDDEN;
        BuildPlacedObjectTransform(self, transform, &matrix);
        matrix.outerFade *= 0.25f; // each copy a quarter as opaque
        for (s32 i = 0; i < 4; i++)
        {
            OrientPlayerSpinPart(self, &spinRotation, (f32)i * 0.25f);
            BuildMatrixFromRotationAndTranslation(&((PlacedObject*)self->armPartB)->worldPos, &spinRotation, &matrix.matrix);
            ((PlacedObject*)self->armPartB)->descriptor()->applyTransform((PlacedObject*)self->armPartB, camera, &matrix);
        }
        ((PlacedObject*)self->armPartB)->flags |= PLACED_FLAG_HIDDEN;
    }
    if (self->state == PLAYER_STATE_SWING)
    {
        UpdateHookArmPose(self);
    }
    DrawTurningCollider(self, camera, transform);
    if (self->trailEnabled)
    {
        QueueTrailRibbonDraw(&self->trail, (u8*)camera);
    }
    QueuePlayerEffectRingDraw(self, camera, transform);
}

// Advances the cane's spin angle (radians): at the target rate while one is set, wrapped at 2 pi;
// with no target it ramps the angle on to a full turn (spinRate follows the ramp) and zeroes it
// on arrival.
void UpdatePlayerSpin(Player* self)
{
    // Not spinning and at rest: nothing to do.
    if (self->spinTargetRate == 0.0f) {
        if (self->spinAngle == 0.0f) {
            return;
        }
    }
    if (self->spinTargetRate != 0.0f) {
        self->spinRate = self->spinTargetRate;
        self->spinAngle = FloatRemainder(self->spinAngle + self->spinTargetRate * g_gameClock.dt, TWO_PI);
    } else {
        if (self->spinAngle == 0.0f) {
            return;
        }
        self->spinAngle = ApproachValueWithRamp(self->spinAngle, TWO_PI, g_gameClock.dt, &g_spinRampParams.ramp, &self->spinRate);
        if (self->spinAngle == TWO_PI) {
            self->spinAngle = 0.0f;
        }
    }
}

// Filters Sly's contact list after collision: contacts with the held object go back to the pool
// unless the other side is a dart, and contacts with the decoy that isGroundContact accepts
// move onto the decoy's chain. Hanging from a ledge, it also makes the ledge point the ground
// contact and drops the contacts with the ledge's root, except the path pins and the held axes
// of AddPlayerObjectContacts (CONTACT_KIND_TWO_SIDED).
void PrunePlayerContacts(Player* self)
{
    ContactRow* row;
    BodyContact** slot;
    BodyContact* contact;
    BodyContact* head = NULL;
    // Drop the contacts with what Sly holds, and hand those standing on the decoy to it.
    ExtractContactsByPartMode(self, &self->contactChainHead);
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
                        if (other == NULL || IsObjectOfKind((BaseObject*)other, CLASS_DART) == 0) {
                            *slot = contact->next;
                            contact->next = head;
                            head = contact;
                        } else {
                            slot = &contact->next;
                        }
                    } else if ((void*)contact->end[1 - side].body == self->decoy && self->descriptor()->isGroundContact(self, contact, side)) {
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
        TransformPointBetweenFrames(self->ledgeCollider, NULL, (Vec4*)self->ledgeLocalPoint, &self->groundContactPoint);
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
                        if (contact->kind == CONTACT_KIND_TWO_SIDED) {
                            slot = &contact->next;
                        } else {
                            if ((void*)contact->end[1 - side].body == self->ledgeCollider->root) {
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
        self->descriptor()->updateBounds(self);
    } else {
        self->boundsPointCount = 0;
    }
}

// Updates the collider's bounds, then grows them by a sphere around each of the player's extra
// bound points.
void UpdatePlayerBounds(Player* self)
{
    UpdateColliderBounds(self);
    for (s32 i = 0; i < self->boundsPointCount; i++) {
        ExpandColliderBoundsBySphere(self, &self->boundsPoints[i], self->boundsRadius);
    }
}

// Looks through the five attack volumes in the order cane, dive, jump attack, dive collection,
// electric roll and gives back the first that is attached, with *outGroup set to the AttackEventSlot
// a hit by it counts as (a Dive Collection as a jump attack, an electric roll as a dive); null
// when none is.
Collider* FindFirstAttachedAttackVolume(Player* self, s32* outGroup)
{
    Collider* volume = self->attackVolumes[ATTACK_VOLUME_CANE];
    if (volume != NULL && IsObjectAttached(volume) != 0) {
        *outGroup = ATTACK_EVENT_SLOT_CANE;
        return self->attackVolumes[ATTACK_VOLUME_CANE];
    }
    volume = self->attackVolumes[ATTACK_VOLUME_DIVE];
    if (volume != NULL && IsObjectAttached(volume) != 0) {
        *outGroup = ATTACK_EVENT_SLOT_DIVE;
        return self->attackVolumes[ATTACK_VOLUME_DIVE];
    }
    volume = self->attackVolumes[ATTACK_VOLUME_JUMP_ATTACK];
    if (volume != NULL && IsObjectAttached(volume) != 0) {
        *outGroup = ATTACK_EVENT_SLOT_JUMP_ATTACK;
        return self->attackVolumes[ATTACK_VOLUME_JUMP_ATTACK];
    }
    volume = self->attackVolumes[ATTACK_VOLUME_DIVE_COLLECTION];
    if (volume != NULL && IsObjectAttached(volume) != 0) {
        *outGroup = ATTACK_EVENT_SLOT_JUMP_ATTACK;
        return self->attackVolumes[ATTACK_VOLUME_DIVE_COLLECTION];
    }
    volume = self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL];
    if (volume != NULL && IsObjectAttached(volume) != 0) {
        *outGroup = ATTACK_EVENT_SLOT_DIVE;
        return self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL];
    }
    return NULL;
}

// Sly's collision callback for another collider: adds probe contacts (never on a hook, climbing or
// rolling; when hurt only while recovering or knocked down or back; not when probeContactsDisabled
// is set), updates both foot probes' nearest span and, when an attached attack volume meets a
// collider on whose parent chain something reacts to that attack, adds the mesh contacts between
// the volume and the collider.
void CollidePlayerWithObject(Player* self, Collider* part, s32 count, FaceTreeNode* nodes, FaceTreeNode* last, BodyContact** result)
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
    KeepNearestFootProbeHit(self, part, last, &self->footProbeA);
    KeepNearestFootProbeHit(self, part, last, &self->footProbeB);
    // An active attack volume meets a collider that reacts to that attack: add their contacts.
    volume = FindFirstAttachedAttackVolume(self, &group);
    if (volume)
    {
        for (cur = part; cur; cur = (Collider*)cur->parent)
        {
            if (cur->eventFlagsByAttack[group])
            {
                if (part->colliderFlags & COLLIDER_FLAG_SPHERE) // [inference: a sphere collider]
                {
                    AddMeshContacts(part, part->sphereRadius, &part->worldPos, volume, volume->tree.count, volume->tree.nodes, NULL, &self->queryContacts);
                }
                else if (nodes)
                {
                    CreateMeshPairContacts(volume, part, count, nodes, last, &self->queryContacts);
                }
                return;
            }
        }
    }
}

// The angular anchor mode Sly's contacts' impulse response uses: free on a hook or rolling,
// locked (no spin from contacts) otherwise.
s32 GetPlayerContactMode(Player* self)
{
    if (self->state == PLAYER_STATE_SWING || self->state == PLAYER_STATE_ROLL) {
        return ANCHOR_FREE;
    }
    return ANCHOR_LOCKED;
}

// Fills the pose the camera reads each frame, after the switched collider's. Unless the focus is
// held, the focus is the point along the path in state 7, or the player's position with a clamped,
// ramped camera height. The pose offset is eased to zero, and the flags, look-ahead distance and stamp time are
// set by state and sub-state.
void CapturePlayerPose(Player* self, ColliderPose* pose, f32 dt)
{
    Vec4 last = self->focusPoint;
    CaptureSwitchedColliderPose(self, (u8*)pose, dt);
    if (self->holdFocus == 0) {
        // Climbing: the camera follows the point on the path, moving at the path speed.
        if (self->state == PLAYER_STATE_CLIMB) {
            Vec4 pos;
            Vec4 dir;
            PathCurve* curve = self->climbable->curve;
            if (curve->vt->sampleAtLength != NULL) {
                curve->vt->sampleAtLength(curve, self->pathPos, &pos, &dir);
            }
            TransformPointBetweenFrames((PlacedObject*)self->climbable->parent, NULL, &pos, &pos);
            Vu0::Q(pose->position) = Vu0::Q(pos);
            TransformDirectionBetweenFrames((PlacedObject*)self->climbable->parent, NULL, &dir, &dir);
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
                GetObjectWorldPosition(self->swingHook, &pos);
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
                f32 eased = ApproachValueWithRamp(last.z, focusHeight, g_gameClock.dt, &g_heightApproachRamp, NULL);
                pose->position.z = eased;
                pose->position.z = ClampBetween(eased, self->pos.z + g_cameraPoseMinOffset, self->pos.z + g_cameraPoseMaxOffset);
            }
        }
        if (self->state == PLAYER_STATE_CONTEXT && self->contextMode == PLAYER_CONTEXT_MODE_SNEAK) {
            FillPlayerPushRecord(self, pose);
        }
        u128 offset = ApproachPointWithRamp(Vu0::Q(self->poseOffset), Vu0::Q(g_zeroVector), dt, &g_pivotApproachRamp, NULL);
        Vu0::Q(self->poseOffset) = offset;
        Vu0::Q(pose->position) = Vu0::Add(Vu0::Q(pose->position), offset);
    }
    // COLLIDER_POSE_FLAG_NO_CAMERA_TURN (the follow camera stops swinging round behind his motion:
    // its turnScale fades to 0, UpdateFollowCameraController) in the air with a double jump left, on a
    // hook, hurt, walking eight ways, or in most context moves; sneaking turns about another axis.
    switch (self->state) {
    case PLAYER_STATE_AIR:
        if (self->canDoubleJump != 0) {
            pose->flags |= COLLIDER_POSE_FLAG_NO_CAMERA_TURN;
        }
        break;
    case PLAYER_STATE_SWING:
    case PLAYER_STATE_HURT:
    case PLAYER_STATE_WALK_EIGHT_WAY:
        pose->flags |= COLLIDER_POSE_FLAG_NO_CAMERA_TURN;
        break;
    case PLAYER_STATE_CONTEXT:
        switch (self->contextMode) {
        case PLAYER_CONTEXT_MODE_SNEAK:
        case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
            pose->turnAxis = CAMERA_TURN_AXIS_ALONG;
            break;
        case PLAYER_CONTEXT_MODE_BARREL:
        case PLAYER_CONTEXT_MODE_RAIL:
        case PLAYER_CONTEXT_MODE_SPIRE:
            break;
        default:
            pose->flags |= COLLIDER_POSE_FLAG_NO_CAMERA_TURN;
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
    // The pose's look-ahead distance: scaled by a curve of the turn rate while standing, none while dying,
    // climbing or rolling.
    switch (self->state) {
    case PLAYER_STATE_STAND: {
        f32 turnRate = __builtin_fabsf(self->angularVelocity.z);
        f32 weight = g_standPoseWeightCurve[0] + turnRate * (g_standPoseWeightCurve[1] + turnRate * g_standPoseWeightCurve[2]);
        pose->lookAheadDistance = pose->lookAheadDistance * ClampBetween(weight, g_unitRange.lo, g_unitRange.hi);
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
            pose->lookAheadDistance = 0.0f;
        }
        break;
    case PLAYER_STATE_CLIMB:
    case PLAYER_STATE_ROLL:
        pose->lookAheadDistance = 0.0f;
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
// heading from the heading matrix's x axis and, by the sneak phase, the point cameraLookPoint the player is
// pushed toward. It also eases the force (+0x300) of the player's camera zone, pushing back near
// each end of the curve.
void FillPlayerPushRecord(Player* self, ColliderPose* out)
{
    out->heading = ArctangentOfRatio(self->worldRot.r[0].y, self->worldRot.r[0].x);
    if (self->forcedCameraZone != self->ownCameraZone) {
        return;
    }
    out->lookAheadDistance = 0.0f;
    // Where the camera looks while sneaking along a wall: ahead (SNEAK_PHASE_BACKWARD) or behind
    // (SNEAK_PHASE_FORWARD) along the curve (or the facing) by the peek weight, or at Sly.
    switch (self->sneakPhase) {
    case SNEAK_PHASE_BACKWARD ... SNEAK_PHASE_FORWARD: {
        TargetCurve* track = self->targetCurve;
        if (track != NULL) {
            // The curve length to look at, kept within the curve (plus a margin past an open end).
            f32 lookLength;
            if (self->sneakPhase == SNEAK_PHASE_BACKWARD) {
                PathCurve* path = track->curve;
                lookLength = self->targetCurvePos + self->sneakPeakWeight * (self->sneakPeakWeight * SNEAK_PEEK_DISTANCE);
                if (path->wrap == 0) {
                    f32 curveEnd = path->lengths[path->count - 1];
                    if (track->openEnds & TARGET_CURVE_OPEN_END) {
                        curveEnd = curveEnd + SNEAK_OPEN_END_MARGIN;
                    }
                    lookLength = curveEnd <? lookLength;
                }
            } else {
                PathCurve* path = track->curve;
                lookLength = self->targetCurvePos - self->sneakPeakWeight * (self->sneakPeakWeight * SNEAK_PEEK_DISTANCE);
                if (path->wrap == 0) {
                    f32 curveStart = path->lengths[0];
                    if (track->openEnds & TARGET_CURVE_OPEN_START) {
                        curveStart = curveStart - SNEAK_OPEN_END_MARGIN;
                    }
                    lookLength = curveStart >? lookLength;
                }
            }
            // Look at that point of the curve, in world space.
            Vec4 point;
            PathCurve* curve = self->targetCurve->curve;
            if (curve->vt->sampleAtLength != NULL) {
                curve->vt->sampleAtLength(curve, lookLength, &point, NULL);
            }
            TransformPointBetweenFrames((PlacedObject*)self->targetCurve->parent, NULL, &point, &self->cameraLookPoint);
            self->cameraLookPoint.z = self->cameraLookPoint.z + SNEAK_PEEK_LOOK_HEIGHT;
        } else {
            // No curve: peek along the facing's y axis.
            Vec4 lead;
            if (self->sneakPhase == SNEAK_PHASE_BACKWARD) {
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
    case SNEAK_PHASE_FAST:
        self->cameraLookPoint = self->worldPos;
        self->cameraLookPoint.z = self->cameraLookPoint.z + SNEAK_LOOK_HEIGHT;
        break;
    case SNEAK_PHASE_STILL:
        break;
    }
    // Push the camera back as Sly nears either end of a curve that does not wrap.
    if (self->targetCurve == NULL) {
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
    f32 ramp = MinF((usableEnd - deadZone) * 0.5f, SNEAK_END_PUSH_RAMP);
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
    // Ease the camera zone's push toward that force.
    self->ownCameraZone->cameraSettings.orbitPoly[0] = ApproachValueWithRamp(self->ownCameraZone->cameraSettings.orbitPoly[0], force, g_gameClock.dt, &g_forceApproachRamp, NULL);
}

// Does the switched collider's activation and selects again the power-up the save remembers
// (none when activator is null).
void SetPlayerTracked(Player* self, void* activator)
{
    HandleSwitchedColliderActivation(self, activator);
    s32 powerUp;
    if (activator != NULL) {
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
    PushBackMemoryMark();
    from = *self->lowestVertex;
    Vu0::Q(to) = Vu0::Add(Vu0::Q(*self->lowestVertex), Vu0::Q(*offset));
    GatherCollidersInBox(self->world, self, &from, &to, NULL, NULL, &colliderCount, &colliders);
    for (s32 i = 0; i < colliderCount; i++) {
        s32 spanCount = CollectColliderSpans(colliders[i], &from, &to, FLOOR_PROBE_MAX_SPANS, spans);
        for (s32 j = 0; j < spanCount; j++) {
            ColliderSpan* span = &spans[j];
            if (span->time[0] != 0.0f && span->q[2].z > FLOOR_MIN_NORMAL_Z) {
                PopBackMemoryMark();
                return 1;
            }
        }
    }
    PopBackMemoryMark();
    return 0;
}

// The player's control method (class 0x07), for a frame. Without control (an activation queued, the
// entry queue running) the pad is a cleared record. It works out a jump (Cross near a floor), a
// double jump, a walk off an edge and a caption skip, then changes state until the state it
// chooses is the one it is in, and runs the state's own control. A Cross press that cannot jump
// yet is remembered in jumpPressTime, except while hurt (the goto, past that).
void ControlPlayer(Player* self, PadRecord* pad, f32 dt)
{
    // A stick push or a face button lets go of anything the animation carries; otherwise the
    // frame is ignored.
    if (HasAnimationDrivenAttachment(self)) {
        if (!(0.0f < pad->stickMagnitude) && (pad->pressed & (PAD_BUTTON_TRIANGLE | PAD_BUTTON_CIRCLE | PAD_BUTTON_CROSS | PAD_BUTTON_SQUARE)) == 0) {
            return;
        }
        ReleaseAnimationDrivenAttachments(self);
    }
    PadRecord blank;
    // Control blocked (a triggered sequence waits to show, or an activation is queued): cancel the
    // states that need the pad and read a cleared pad record instead.
    if (g_waitingSequenceCount > 0 || self->keyLockActivation != NULL || self->firstActivation != NULL || self->secondActivation != NULL) {
        switch (self->state) {
        case PLAYER_STATE_BINOCUCOM:
            if (self->pendingCaption == NULL) {
                SetPlayerState(g_player, PLAYER_STATE_BINOCUCOM, PLAYER_SUBSTATE_BINOCUCOM_LOWER);
            }
            break;
        case PLAYER_STATE_LEDGE_HANG:
            if (g_gameClock.time - self->stateStartTime > 0.2f) {
                self->jumpKind = PLAYER_JUMP_KIND_FROM_LEDGE;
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
    // queue drives him; Start (0x800) reloads the level, with the slow fade, at the first arrival
    // point the queue's remaining entries name (the opening before the title screen skips this way).
    if (self->state != PLAYER_STATE_HURT) {
        if (self->entryQueue != NULL && IsEntryQueueRunning(self->entryQueue)) {
            EntryQueue* queue = self->entryQueue;
            if ((g_padRecord.pressed & PAD_BUTTON_START) && g_screenFade.mode == SCREEN_FADE_MODE_IDLE) {
                s32 start = queue->entryIndex;
                if (start >= 0) {
                    for (s32 i = start; i < queue->entryCount; i++) {
                        QueueEntry* entry = &((QueueEntry*)queue->buffer)[i];
                        if (entry->kind == QUEUE_ENTRY_PLACE_PLAYER) {
                            BaseObject* object = FindFirstObjectById(queue->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, entry->id, (void*)queue->lastFoundObject);
                            if (object != NULL && IsObjectOfKind(object, CLASS_ARRIVAL_POINT)) {
                                StartLevelFade(&g_worldLoadRequest.current, object->id, SCREEN_FADE_STYLE_SLOW);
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
            if (self->entryQueue != NULL) {
                UnbindEntryQueue(self->entryQueue);
            }
            ReadTurningColliderStickHeading(self, pad);
        }
    } else {
        ReadTurningColliderStickHeading(self, pad);
    }
    // Decide whether X (0x40) jumps from here: on the ground, a floor within 60 below the probe or
    // a ground contact in the last 0.1 s (so a jump still works just after walking off an edge); a
    // hang, a swing, a climb or a barrel, spire or rail move. In the air, X double-jumps once per
    // jump (canDoubleJump) unless the floor is under where Sly will be in 0.1 s. A press that
    // cannot jump is remembered, and jumps on a later frame while both it and the last ground
    // contact are less than 0.1 s old, in either order (jump buffering).
    s32 toggleBinocucom = 0;
    s32 noFloor = 0;
    s32 moving;
    s32 doubleJump = 0;
    s32 jump = 0;
    WrapAngle(self->stickHeading - ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x));
    if (pad->pressed & PAD_BUTTON_CROSS) {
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
                    doubleJump = HasFloorAtPlayerOffset(self, &probe) == 0;
                }
                break;
            }
            break;
        case PLAYER_STATE_HURT:
            goto held; // hurt: no jump and no press remembered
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
    s32 circleHeld = pad->buttons & PAD_BUTTON_CIRCLE;
    s32 divePressed = 0;
    // Gather the other inputs: the stick, Circle held (0x20) and Triangle with the Dive power-up.
    if (pad->pressed & PAD_BUTTON_TRIANGLE) {
        divePressed = g_selectedPowerUp == POWER_UP_DIVE;
    }
    UpdatePowerUps(self, pad);
    // L1/R1 (0xC) skips the running sequence the Binocucom screen shows (once played and not
    // blocked), otherwise L1 starts the sequence the replay prompt offers, or L1/R1 raises or
    // lowers the Binocucom; with binocucomBlocked the Binocucom is lowered and only a framed
    // caption may be replayed.
    if (!IsTopCameraController(&g_camera->baseController)) {
        PadRecord* routedPad = (g_padRouting & PAD_ROUTING_SCREENS) ? &g_padRecord : &g_blankPadRecord;
        StepSequence* seq = g_binocucomScreen.sequence;
        if (seq != NULL && seq->state == SEQUENCE_STATE_RUNNING && seq->buttonSkipBlocked == 0 && (routedPad->pressed & (PAD_BUTTON_L1 | PAD_BUTTON_R1)) && *seq->playedSlot != 0) {
            if (self->state == PLAYER_STATE_BINOCUCOM) {
                self->pendingCaption = NULL;
                toggleBinocucom = 1;
            }
            SkipRemainingSteps(g_binocucomScreen.sequence);
            ClearPadPressedBits(routedPad, PAD_BUTTON_L1 | PAD_BUTTON_R1);
        } else if (self->binocucomBlocked != 0 || (pad->pressed & (PAD_BUTTON_L1 | PAD_BUTTON_R1))) {
            if (self->state == PLAYER_STATE_BINOCUCOM) {
                if (g_binocucomScreen.sequence == NULL) {
                    self->pendingCaption = NULL;
                    toggleBinocucom = 1;
                }
            } else if (g_binocucomScreen.sequence == NULL) {
                if ((pad->pressed & PAD_BUTTON_L1) && g_replayPromptElement.owner != NULL && (self->binocucomBlocked == 0 || g_replayPromptElement.owner->mode == SEQUENCE_MODE_FRAMED_CAPTION)) {
                    SetStepSequenceState(g_replayPromptElement.owner, SEQUENCE_STATE_WAITING);
                } else if (self->binocucomBlocked == 0) {
                    self->pendingCaption = NULL;
                    toggleBinocucom = 1;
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
                if (pad->pressed & PAD_BUTTON_CROSS) {
                    ClearPadPressedBits(pad, PAD_BUTTON_CROSS);
                    self->buttonPressTime = g_gameClock.time;
                }
            }
            if (self->pressArmed != 0 && g_gameClock.time - self->buttonPressTime < g_hurtRecoverPressWindow[0]) {
                RunPlayerCallback(self);
                state = self->state;
                sub = self->subState;
            }
            break;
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
            if (divePressed && (GetUsableVaultRewards() & VAULT_REWARD_DIVE)) {
                state = PLAYER_STATE_DIVE;
                sub = PLAYER_SUBSTATE_DIVE;
                break;
            }
            if (circleHeld) {
                target = ChooseNearbyPlayerTarget(self, NULL, &self->contextMode);
                if (target != PLAYER_SUBSTATE_NONE) {
                    state = PLAYER_STATE_CONTEXT;
                    sub = target;
                    break;
                }
                if (pad->pressed & PAD_BUTTON_CIRCLE) {
                    StartSoundEffect(SOUND_EFFECT_CIRCLE_REFUSED, NULL, NULL, &self->worldPos, 3000.0f, 300.0f, g_circleRefusedSoundVolume, 0.0f, 0.0f, NULL, NULL);
                }
            }
            if (toggleBinocucom) {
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
                self->jumpKind = PLAYER_JUMP_KIND_RUNNING;
                break;
            }
            if (noFloor) {
                state = PLAYER_STATE_AIR;
                sub = PLAYER_SUBSTATE_FALL;
                break;
            }
            if (divePressed && (GetUsableVaultRewards() & VAULT_REWARD_DIVE)) {
                state = PLAYER_STATE_DIVE;
                sub = PLAYER_SUBSTATE_DIVE;
                break;
            }
            if (circleHeld) {
                target = ChooseNearbyPlayerTarget(self, NULL, &self->contextMode);
                if (target != PLAYER_SUBSTATE_NONE) {
                    state = PLAYER_STATE_CONTEXT;
                    sub = target;
                    break;
                }
                if (pad->pressed & PAD_BUTTON_CIRCLE) {
                    StartSoundEffect(SOUND_EFFECT_CIRCLE_REFUSED, NULL, NULL, &self->worldPos, 3000.0f, 300.0f, g_circleRefusedSoundVolume, 0.0f, 0.0f, NULL, NULL);
                }
            }
            if (toggleBinocucom) {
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
            if (circleHeld) {
                target = ChooseNearbyPlayerTarget(self, NULL, &self->contextMode);
                if (target != PLAYER_SUBSTATE_NONE) {
                    state = PLAYER_STATE_CONTEXT;
                    sub = target;
                    break;
                }
                if (pad->pressed & PAD_BUTTON_CIRCLE) {
                    StartSoundEffect(SOUND_EFFECT_CIRCLE_REFUSED, NULL, NULL, &self->worldPos, 3000.0f, 300.0f, g_circleRefusedSoundVolume, 0.0f, 0.0f, NULL, NULL);
                }
            }
            if (toggleBinocucom) {
                state = PLAYER_STATE_BINOCUCOM;
                sub = PLAYER_SUBSTATE_BINOCUCOM_RAISE;
                break;
            }
            state = PLAYER_STATE_STAND;
            sub = PLAYER_SUBSTATE_NONE;
            break;
        // Air: once the move allows it, Circle picks a leap target, Square a jump attack, the
        // Dive key a dive collection; a remembered press with a ground contact in the last 0.1 s
        // jumps again, and X with no floor just ahead double-jumps.
        case PLAYER_STATE_AIR: {
            s32 ready = !(sub == PLAYER_SUBSTATE_LEAP_TO_SPIRE || sub == PLAYER_SUBSTATE_LEAP_TO_RAIL || sub == PLAYER_SUBSTATE_LEAP_TO_POINT || sub == PLAYER_SUBSTATE_LEAP_TO_CURVE || sub == PLAYER_SUBSTATE_LEAP_TO_HOOK || sub == PLAYER_SUBSTATE_LEAP_TO_CLIMB || sub == PLAYER_SUBSTATE_DIVE_COLLECTION)
                && (sub != PLAYER_SUBSTATE_BARREL_EXIT || g_gameClock.time - self->subStateStartTime > 0.05f);
            if (ready) {
                if (pad->pressed & PAD_BUTTON_CIRCLE) {
                    ClearPadPressedBits(pad, PAD_BUTTON_CIRCLE);
                    SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
                    sub = ChoosePlayerTargetByCost(self, NULL);
                    break;
                }
                if ((sub != PLAYER_SUBSTATE_LAUNCHED || self->airSteerSpeed != 0.0f) && (pad->pressed & PAD_BUTTON_SQUARE)) {
                    SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
                    sub = PLAYER_SUBSTATE_JUMP_ATTACK;
                    ClearPadPressedBits(pad, PAD_BUTTON_SQUARE);
                    break;
                }
            }
            if (ready && divePressed && (GetUsableVaultRewards() & VAULT_REWARD_DIVE_COLLECTION)) {
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
                sub = PLAYER_SUBSTATE_DIVE_COLLECTION;
                break;
            }
            if (jump) {
                sub = PLAYER_SUBSTATE_JUMP;
                // The jump ends a Slow Motion Jump's slow unless Triangle is held or Sly has the
                // Perpetual Slow Motion page
                if (GetUsableVaultRewards() & VAULT_REWARD_PERPETUAL_SLOW) {
                    break;
                }
                if (!(pad->buttons & PAD_BUTTON_TRIANGLE)) {
                    self->slowMotionOn = 0;
                }
                break;
            }
            if (doubleJump) {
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
                self->jumpKind = PLAYER_JUMP_KIND_FROM_HOLD;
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
            if (divePressed && (GetUsableVaultRewards() & VAULT_REWARD_DIVE)) {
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
            if (g_padSelectFlags & PAD_SELECT_MENU) {
                break;
            }
            state = ChoosePlayerNextState(self);
            sub = PLAYER_SUBSTATE_NONE;
            break;
        case PLAYER_STATE_LEDGE_HANG:
            if (jump) {
                state = PLAYER_STATE_AIR;
                sub = PLAYER_SUBSTATE_JUMP;
                self->jumpKind = PLAYER_JUMP_KIND_FROM_LEDGE;
            }
            break;
        // Binocucom: look once raised, lower when the caption ends or is skipped, then stand.
        case PLAYER_STATE_BINOCUCOM:
            if (toggleBinocucom) {
                if (self->subState == PLAYER_SUBSTATE_BINOCUCOM_LOOK) {
                    sub = PLAYER_SUBSTATE_BINOCUCOM_LOWER;
                    PopStackElement(&g_elementStack);
                    break;
                }
            } else if (self->subState == PLAYER_SUBSTATE_BINOCUCOM_LOOK) {
                BinocucomScreen* box = &g_binocucomScreen;
                if (box->state == BINOCUCOM_STATE_OFF || (box->state == BINOCUCOM_STATE_CONVERSATION && box->sequence != NULL && box->sequence->state == SEQUENCE_STATE_CLOSING)) {
                    sub = PLAYER_SUBSTATE_BINOCUCOM_LOWER;
                    break;
                }
            }
            if (self->subState == PLAYER_SUBSTATE_BINOCUCOM_RAISE && self->binocucomRaiseAnim == NULL && g_gameClock.time - self->subStateStartTime >= 0.5f) {
                sub = PLAYER_SUBSTATE_BINOCUCOM_LOOK;
                break;
            }
            if (self->subState == PLAYER_SUBSTATE_BINOCUCOM_LOWER && self->binocucomLowerAnim == NULL && g_gameClock.time - self->subStateStartTime >= 0.25f) {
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
        toggleBinocucom = 0;
        jump = 0;
        doubleJump = 0;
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
        AnimationPlayer* animPlayer = self->stateAnimPlayer;
        if (animPlayer != NULL) {
            AnimationTrack* track = animPlayer->anim->movedTrack;
            if (track != NULL) {
                PositionCurve* curve = track->pos;
                if (curve != NULL) {
                    Vec4 velocity;
                    curve->vt->eval(curve, self, animPlayer->time, animPlayer->speed, 0, NULL, &velocity);
                    Vu0::Q(self->headingVelocity) = Vu0::MulX(Vu0::Q(velocity), Vu0::Scalar(-1.0f));
                }
            }
        }
        break;
    }
    case PLAYER_STATE_SWING:
        ControlPlayerOnHook(self, pad);
        break;
    case PLAYER_STATE_CLIMB:
        ControlPlayerClimbing(self, pad);
        break;
    case PLAYER_STATE_AIR:
        ControlPlayerInAir(self, pad);
        break;
    case PLAYER_STATE_CONTEXT:
        ControlPlayerInContext(self, pad);
        break;
    case PLAYER_STATE_STAND:
    case PLAYER_STATE_MINE:
        break;
    }
    ApplyPlayerAttackHits(self);
}

// Which end of the contact the object is: 0 when it is end 0's body, else 1.
static inline s32 ContactEndOf(BodyContact* contact, void* obj)
{
    return contact->end[0].body != obj;
}

// How far through its clip the state's animation is (0 to 1), read g_phaseTimeOffset ahead.
static inline f32 StateAnimationPhase(Player* self)
{
    AnimationPlayer* anim = self->stateAnimPlayer;
    return WrapModulo((anim->time + g_phaseTimeOffset * anim->speed) / anim->anim->length, 1.0f);
}

// The player's per-frame update: the turning collider's, pending state requests, the
// animation-driven case and the per-state update (blend weights and footstep sounds, the ledge hold,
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
            PlayFootstepSound(self, (f32*)&self->footstepCues[0], phase);
        }
        break;
    case PLAYER_STATE_WALK_EIGHT_WAY:
        UpdateEightEntryBlendWeights(self, self->eightWaySlots, self->eightWayBlend);
        {
            f32 phase = StateAnimationPhase(self);
            PlayFootstepSound(self, (f32*)&self->footstepCues[1], phase);
        }
        break;
    case PLAYER_STATE_AIR:
        UpdatePlayerInAir(self);
        break;
    case PLAYER_STATE_STAND:
        UpdatePlayerStanding(self);
        break;
    case PLAYER_STATE_CONTEXT:
        UpdatePlayerContextAnimation(self);
        break;
    case PLAYER_STATE_LEDGE_HANG: {
        Vec4 ledgePoint;
        Vu0::Q(self->ledgeSlack) = ApproachPointWithRamp(Vu0::Q(self->ledgeSlack), Vu0::Q(g_zeroVector), dt, (RampProfile*)g_positionApproachRamp, NULL);
        TransformPointBetweenFrames(self->ledgeCollider, NULL, (Vec4*)self->ledgeLocalPoint, &ledgePoint);
        if (ComputeLedgeOffsetForContact(self, self->ledgeCollider, &ledgePoint, self->ledgeKind, self->ledgeFeature, &self->ledgeOffset) == 0) {
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
            break;
        }
        self->heading = ArctangentOfRatio(-self->ledgeOffset.y, -self->ledgeOffset.x);
        break;
    }
    case PLAYER_STATE_KEY_SCENE: {
        Vec4 toFocus;
        if (self->keyLock != NULL) {
            Vu0::Q(toFocus) = Vu0::Sub(Vu0::Q(self->keyLock->worldPos), Vu0::Q(g_player->worldPos));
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
        self->heading = g_camera->targetController.yaw;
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
    self->descriptor()->buildHeadingMatrix(self);
    ForgetReleasedGrabTargets(self);
    UpdatePlayerWaterContact(self);
    ResetRootRestFrames(self);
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
        if (self->swingHook != NULL) {
            GetObjectWorldPosition(self->swingHook, &point);
            for (s32 i = 1; i < self->boundsPointCount; i++) {
                MeasurePointToSegment(&point, &self->boundsPoints[i - 1], &self->boundsPoints[i], &along, &dist);
                if (dist < self->aimTarget->radius + self->boundsRadius) {
                    SetPlayerState(self, PLAYER_STATE_SWING, PLAYER_SUBSTATE_SWING);
                    break;
                }
            }
        } else if (self->climbable != NULL) {
            s32 i;
            for (i = 0; i < self->boundsPointCount; i++) {
                TransformPointBetweenFrames(NULL, (PlacedObject*)self->climbable->parent, &self->boundsPoints[i], &pts[i]);
                PathCurve* curve = self->climbable->curve;
                if (curve->vt->findNearestNearLength != NULL) {
                    curve->vt->findNearestNearLength(curve, self->climbablePos, &pts[i], NULL, &dirs[i], NULL, NULL, NULL);
                }
            }
            for (i = 1; i < self->boundsPointCount; i++) {
                FindClosestPointsOnSegments(&pts[i - 1], &pts[i], &dirs[i - 1], &dirs[i], &point.x, &gap, &closest); // point.x, y: the two segment parameters
                if (gap < self->boundsRadius) {
                    SetPlayerState(self, PLAYER_STATE_CLIMB, PLAYER_SUBSTATE_CLIMB_GRAB);
                    break;
                }
            }
        }
    }
    // Contacts queued against hitting parts (PART_MODE_COPY or PART_MODE_MOVE) knock Sly back.
    if (self->contactChainHead != NULL) {
        for (BodyContact* contact = self->contactChainHead; contact != NULL; contact = contact->next) {
            Collider* part = contact->end[1 - ContactEndOf(contact, self)].part;
            while (part != NULL && part->partMode == PART_MODE_NONE) {
                part = (Collider*)part->parent;
            }
            if (part != NULL && (part->partMode == PART_MODE_COPY || part->partMode == PART_MODE_MOVE)) {
                HitRequest msg;
                InitHitRequest(&msg, HIT_KIND_KNOCKBACK, part);
                for (; part != NULL; part = (Collider*)part->parent) {
                    if (part->descriptor()->prepareHit(part, contact, &msg) != 0) {
                        break;
                    }
                }
                self->descriptor()->applyHit(self, &msg);
            }
        }
        FreePooledContactChain((World*)self->world, self->contactChainHead);
        self->contactChainHead = NULL;
    }
    UpdatePlayerSpin(self);
    PosePlayerTargetPart(self);
    RecordPlayerTargetMemo(self);
    RunPlayerQueuedActivations(self);
}

// The update used while an attached object drives the player's animation: a swing drops into a
// fall and a roll ends (PLAYER_SUBSTATE_ROLL_END), the cane mode is cleared and, in the states
// that do not carry on by themselves (all but AIR, SWING, ROLL, DECOY, STUN and MINE), the heading
// and speed come from ComputeObjectSteeringHeading, standing or running by whether the speed is
// positive (HURT and BINOCUCOM only zero the heading velocity).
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
        ComputeObjectSteeringHeading(g_gameClock.dt, self->heading, self, NULL, NULL, &heading, NULL, &speed);
        if (speed > 0.0f) {
            state = PLAYER_STATE_RUN;
        }
        self->heading = heading;
        Vu0::Q(self->headingVelocity) = Vu0::FromFloats(-speed, 0.0f, 0.0f);
        SetPlayerState(self, state, PLAYER_SUBSTATE_NONE);
    }
    }
}

// Picks the mesh node for the player's state and makes the turning collider follow its mesh:
// PLAYER_STATE_CONTEXT by context mode, HURT by sub-state (falling back along g_stateFallbackChain
// when a node is missing), the leaps to a curve or a point and the sneak's turn into place and the
// vault the special node, other states their own node, and STAND's when the choice is empty.
// ROLL changes nothing.
void SelectPlayerStateAnimation(Player* self)
{
    Collider* node;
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
            if (node == NULL) {
                do {
                    s32 fallback = g_stateFallbackChain[sub - PLAYER_SUBSTATE_HURT_RECOVER];
                    if (fallback == -1) {
                        break;
                    }
                    node = self->subStateNodes[fallback];
                    sub = fallback;
                } while (node == NULL);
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
    if (node == NULL) {
        node = self->stateNodes[PLAYER_STATE_STAND];
    }
    SetTurningColliderTargetShape(self, node, 0);
}

// The part layers SetPlayerPartLayers takes.
#define PLAYER_PART_LAYER_RIG 1
#define PLAYER_PART_LAYER_FEET 2

// Sets which of the player's parts are drawn: PLAYER_PART_LAYER_RIG selects the three rig parts and
// PLAYER_PART_LAYER_FEET the two foot parts (their attachments' positionMode ramped and held when
// on, unset when off), then tells the five objects to choose their active attachments again.
void SetPlayerPartLayers(Player* self, s32 flags)
{
    if (self->rigAttachment != NULL) {
        s32 rigOn = flags & PLAYER_PART_LAYER_RIG;
        self->rigAttachment->positionMode = rigOn ? POSE_SOURCE_MODE_RAMP_HOLD : POSE_SOURCE_MODE_UNSET;
        self->armAttachmentA->positionMode = rigOn ? POSE_SOURCE_MODE_RAMP_HOLD : POSE_SOURCE_MODE_UNSET;
        self->armAttachmentB->positionMode = rigOn ? POSE_SOURCE_MODE_RAMP_HOLD : POSE_SOURCE_MODE_UNSET;
        s32 footOn = flags & PLAYER_PART_LAYER_FEET;
        self->footAttachmentA->positionMode = footOn ? POSE_SOURCE_MODE_RAMP_HOLD : POSE_SOURCE_MODE_UNSET;
        self->footAttachmentB->positionMode = footOn ? POSE_SOURCE_MODE_RAMP_HOLD : POSE_SOURCE_MODE_UNSET;
        PlacedObject* part = self->rigObject;
        part->descriptor()->chooseActiveAttachments(part);
        part = (PlacedObject*)self->armPartA;
        part->descriptor()->chooseActiveAttachments(part);
        part = (PlacedObject*)self->armPartB;
        part->descriptor()->chooseActiveAttachments(part);
        part = self->footA;
        part->descriptor()->chooseActiveAttachments(part);
        part = self->footB;
        part->descriptor()->chooseActiveAttachments(part);
    }
}

// The argument id CreateAnimationPlayer binds the held object to.
#define ANIM_ARG_HELD_OBJECT 0x61

// Stops the state's animation player, or destroys its state walker.
static inline void StopPlayerAnimation(Player* self)
{
    if (self->stateAnimPlayer != NULL) {
        StopAnimationPlayer(self->stateAnimPlayer);
        self->stateAnimPlayer = NULL;
    } else if (self->stateWalker != NULL) {
        DestroyStateWalker(self->stateWalker);
        self->stateWalker = NULL;
    }
}

// A 16-byte vector in memory viewed as a Vu0::Vec to store to.
template <class T>
static inline Vu0::Vec& AsStoredVec(T& v)
{
    return *(Vu0::Vec*)&v;
}

// v made unit length, or fallback when shorter than 0.0001, the fallback in the first arm
// (as player_climb.cpp's).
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

// Sets how the player's own pose source places him (POSE_SOURCE_MODE_TIMED_BLEND while a leap
// carries him to its target, POSE_SOURCE_MODE_UNSET to let go) and has him choose his attachments
// again.
static inline void SetSelfPoseMode(Player* self, s32 mode)
{
    self->selfPoseSource->positionMode = mode;
    self->descriptor()->chooseActiveAttachments(self);
}

// Lets the arm and the cane go from their hook snapshot poses.
static inline void ReleaseHookPoses(Player* self)
{
    self->snapshotPoseFirst->positionMode = POSE_SOURCE_MODE_UNSET;
    self->snapshotPoseFirst->rotationMode = POSE_SOURCE_MODE_UNSET;
    self->armPartB->descriptor()->chooseActiveAttachments(self->armPartB);
    self->snapshotPoseSecond->rotationMode = POSE_SOURCE_MODE_UNSET;
    self->cane->descriptor()->chooseActiveAttachments(self->cane);
}
// Holds the arm and the cane on their hook snapshot poses.
static inline void HoldHookPoses(Player* self)
{
    self->snapshotPoseFirst->positionMode = POSE_SOURCE_MODE_SNAP;
    self->snapshotPoseFirst->rotationMode = POSE_SOURCE_MODE_SNAP;
    self->armPartB->descriptor()->chooseActiveAttachments(self->armPartB);
    self->snapshotPoseSecond->rotationMode = POSE_SOURCE_MODE_SNAP;
    self->cane->descriptor()->chooseActiveAttachments(self->cane);
}

// Takes hold of the hook, path, spire or rail in a field of the player: tells its script and
// listens to it (the field read again after the script ran).
template <class T>
static inline void ListenToGrabbedObject(Player* self, T*& slot)
{
    TriggerScriptEvent(slot, SCRIPT_EVENT_ACTIVATED, 0, NULL);
    T* object = slot;
    object->desc->addListener(object, self);
}

// Lets go of one: tells its script and stops listening to it.
template <class T>
static inline void StopListeningToGrabbedObject(Player* self, T*& slot)
{
    TriggerScriptEvent(slot, SCRIPT_EVENT_DEACTIVATED, 0, NULL);
    T* object = slot;
    object->desc->removeListener(object, self);
}

// Takes an object out of the world, if there is one.
static inline void RemoveFromParentIfAny(BaseObject* object)
{
    if (object != NULL) {
        object->desc->removeFromParent(object);
    }
}

// Lets go of the held part: forgets it and gives it back its contact pairs.
static inline void DropHeldPart(Player* self)
{
    Collider* held = self->heldObject;
    self->heldObject = NULL;
    InitContactPairFlags(held->world, held);
}

// Turns the player to face the camera.
static inline void FaceCamera(Player* self)
{
    Vec4 toCamera;
    Vu0::Q(toCamera) = Vu0::Sub(Vu0::Q(g_camera->position), Vu0::Q(self->worldPos));
    self->heading = ArctangentOfRatio(toCamera.y, toCamera.x);
}

// The marker in a jump clip where its fall begins: a fall that does not follow the jump's rise
// starts its clip there.
#define JUMP_CLIP_MARKER_FALL 0x134

// A sneak with no camera zone of its target's own drives the player's: reset and put under the
// target's parent (the target read from its field again after the reset).
template <class T>
static inline void TakeOwnSneakCameraZone(Player* self, T*& target)
{
    self->forcedCameraZone = self->ownCameraZone;
    ResetPlayerCameraZone(self);
    CameraZone* zone = self->forcedCameraZone;
    zone->desc->reparent(zone, target->parent);
}

// Changes the player's state and sub-state (nothing happens if both are unchanged): runs the
// cleanup for leaving the old ones, then the set-up for the new ones, which picks the animation or
// state graph, sound, part layers and aim mode. It stores them with the time, selects the state's
// animation node and replaces the playing animation.
void SetPlayerState(Player* self, s32 state, s32 sub)
{
    StateGraph* walkerGraph = NULL;
    s32 entrySound = -1;
    f32 animStart = 0.0f;
    Animation* stateAnim = NULL;
    f32 animSpeed = 1.0f;
    s32 animFlags = 1;
    s32 partLayers = 0;
    s32 walkerEntry = -1;
    s32 keepPlaying = 0;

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
            self->penalizedTarget = NULL;
            if (state != PLAYER_STATE_SWING && state != PLAYER_STATE_CLIMB) {
                StartSoundEffect(SOUND_EFFECT_LAND, NULL, self, NULL, 1000.0f, 500.0f, 0.7f, 0.0f, 0.0f, NULL, NULL);
            }
            self->jumpKind = PLAYER_JUMP_KIND_NONE;
            if (self->caneMode == PLAYER_CANE_MODE_REACH && state != PLAYER_STATE_CLIMB && state != PLAYER_STATE_SWING) {
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            }
            if (self->containingCollider == NULL) {
                MemberObject* listener = NULL;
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
                if (listener != NULL) {
                    SendEmptyMessage(listener);
                }
            }
            // Landing ends a Slow Motion Jump's slow, unless Sly has the Perpetual Slow Motion
            // page (UpdatePowerUps then keeps it while Triangle is held)
            if (!(GetUsableVaultRewards() & VAULT_REWARD_PERPETUAL_SLOW)) {
                self->slowMotionOn = 0;
            }
            break;
        }
        // Out of the eight-way walk: the blend's half is chosen afresh next time.
        case PLAYER_STATE_WALK_EIGHT_WAY:
            self->eightWayHalf = EIGHT_WAY_HALF_UNCHOSEN;
            break;
        // Off a hook: remember it (so a leap does not pick it again at once), stop listening
        // to it and release the arm and cane poses.
        case PLAYER_STATE_SWING: {
            if (state == PLAYER_STATE_AIR) {
                self->penalizedTarget = self->swingHook;
            }
            StopListeningToGrabbedObject(self, self->swingHook);
            self->releasedHook = self->swingHook;
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            ReleaseHookPoses(self);
            SetTurningColliderArmReachLimit(self, 1);
            if (self->hookAttachment != NULL) {
                ColliderAttachment* link = self->hookAttachment;
                RemoveColliderAttachment(link->target, link);
                ReleaseAttachRecords(self->world, self->hookAttachment);
                self->hookAttachment = NULL;
            }
            ResetTrailRing(&self->trail);
            break;
        }
        // Off a climbing path: remember where, and play the release clip when jumping off.
        case PLAYER_STATE_CLIMB: {
            if (state == PLAYER_STATE_AIR) {
                self->penalizedTarget = self->climbable;
            }
            StopListeningToGrabbedObject(self, self->climbable);
            SetContactForcedWithOwner(self, self->climbable, 0);
            self->releasedClimbable = self->climbable;
            self->releasedClimbablePos = self->climbablePos;
            s32 aim = PLAYER_CANE_MODE_NONE;
            if (state == PLAYER_STATE_AIR && self->climbReleaseAnim != NULL) {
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
            SetContactForcedWithOwner(self, self->ledgeCollider, 0);
            self->ledgeCollider = NULL;
            break;
        // Out of a hurt: the tail chains hang normally again, pickups can be reached, and the pulse fades.
        case PLAYER_STATE_HURT:
            self->hurtExitMark = -1;
            if (self->tailChain != NULL) {
                self->tailChain->gravity = g_zeroVector;
            }
            if (self->secondChain != NULL) {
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
                StartSoundEffect(SOUND_EFFECT_BARREL_EXIT, NULL, self, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
                SetBarrelHeldByPlayer(self->heldObject, 0);
                break;
            case PLAYER_CONTEXT_MODE_SPIRE:
                StopListeningToGrabbedObject(self, self->spire);
                SetContactForcedWithOwner(self, self->spire, 0);
                self->heldObject = NULL;
                break;
            case PLAYER_CONTEXT_MODE_RAIL:
                StopListeningToGrabbedObject(self, self->rail);
                SetContactForcedWithOwner(self, self->rail, 0);
                self->heldObject = NULL;
                break;
            case PLAYER_CONTEXT_MODE_REACH:
                if (self->caneMode == PLAYER_CANE_MODE_REACH && state != PLAYER_STATE_CLIMB && state != PLAYER_STATE_SWING) {
                    SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
                }
                break;
            case PLAYER_CONTEXT_MODE_VAULT: {
                PlacedObject* object = self->vault;
                self->heading = WrapAngle(ArctangentOfRatio(object->worldRot.r[0].y, object->worldRot.r[0].x) + 1.0f);
                self->vault = NULL;
                break;
            }
            case PLAYER_CONTEXT_MODE_INVISIBLE:
            default:
                self->heldObject = NULL;
                break;
            }
            if (state == PLAYER_STATE_AIR) {
                if (self->targetCurve != NULL) {
                    self->penalizedTarget = self->targetCurve;
                } else if (self->targetPoint != NULL) {
                    self->penalizedTarget = self->targetPoint;
                } else if (self->spire != NULL) {
                    self->penalizedTarget = self->spire;
                } else if (self->rail != NULL) {
                    self->penalizedTarget = self->rail;
                } else {
                    self->penalizedTarget = NULL;
                }
            }
            self->eightWayHalf = EIGHT_WAY_HALF_UNCHOSEN;
            self->contextMode = PLAYER_CONTEXT_MODE_NONE;
            self->targetCurve = NULL;
            self->targetPoint = NULL;
            self->spire = NULL;
            self->rail = NULL;
            if (self->forcedCameraZone != NULL) {
                SetCameraZoneForcedState(self->forcedCameraZone, 0);
                self->forcedCameraZone = NULL;
            }
            self->cameraSpringMode = CAMERA_SPRING_NORMAL;
            if (self->soundLevelEntry != NULL) {
                ReleaseSoundLevel(self->soundLevelEntry);
                self->soundLevelEntry = NULL;
            }
            BaseObject* object = self->invisibilityObject;
            RemoveFromParentIfAny(object);
            break;
        }
        // Out of a script's hold: anchors and contacts back to normal.
        case PLAYER_STATE_SCRIPTED:
            SetColliderAnchors(self, ANCHOR_FREE, NULL, ANCHOR_LOCKED, NULL);
            SetColliderTreeContactsDropped(self, 0);
            break;
        // Out of a dive: forget its target and take the dive's attack volume out.
        case PLAYER_STATE_DIVE: {
            BaseObject* object = self->attackVolumes[ATTACK_VOLUME_DIVE];
            self->aimTarget = NULL;
            self->swingHook = NULL;
            RemoveFromParentIfAny(object);
            break;
        }
        // Binocucom down: give the camera back and close the screen if it is open.
        case PLAYER_STATE_BINOCUCOM:
            RemoveCameraControllers(g_camera, CAMERA_MATCH_ALL, CAMERA_KEY_TARGET, &g_camera->targetController, self, NULL);
            if (g_binocucomScreen.open != 0) {
                PopStackElement(&g_elementStack);
            }
            break;
        // Out of a key scene: forget the key lock and let the player's mode go.
        case PLAYER_STATE_KEY_SCENE:
            self->keyLock = NULL;
            self->descriptor()->setMode(self, KEY_SCENE_MODE_NONE);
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
        // Out of a roll: the normal collider flag, hook and target shape again.
        case PLAYER_STATE_ROLL:
            self->colliderFlags &= ~COLLIDER_FLAG_SPHERE;
            self->hook = self->savedHook;
            if (self->stateNodes[PLAYER_STATE_ROLL] != NULL) {
                SetTurningColliderTargetShape(self, self->stateNodes[PLAYER_STATE_ROLL], 1);
            }
            break;
        }

        // Entering the new state: its state graph entry, part layers and set-up.
        switch (state) {
        // Standing, landing from the air: the hard landing's entry after more than 0.95 s in the
        // air (1.25 s when landing from a double jump), or as landHard forces; else the
        // landing's entry.
        case PLAYER_STATE_STAND:
            walkerEntry = PLAYER_WALKER_ENTRY_STAND;
            self->edgeEntered = 0;
            walkerGraph = self->stateGraph;
            if (self->state == PLAYER_STATE_AIR) {
                s32 hard = self->landHard;
                if (hard == -1) {
                    f32 limit = 0.95f;
                    if (self->subState == PLAYER_SUBSTATE_DOUBLE_JUMP) {
                        limit = 1.25f;
                    }
                    hard = limit < g_gameClock.time - self->stateStartTime;
                }
                if (hard == 1 && FindStateEntryIndex(walkerGraph, PLAYER_WALKER_ENTRY_LAND_HARD)) {
                    walkerEntry = PLAYER_WALKER_ENTRY_LAND_HARD;
                } else if (FindStateEntryIndex(walkerGraph, PLAYER_WALKER_ENTRY_LAND)) {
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
            self->airEntryMark = F32_MAX;
            break;
        // Onto a hook: the swing blend at its middle, the arm and cane held on the hook, facing
        // the way the hook allows (or the stick picks), and a link to whatever moves the hook.
        case PLAYER_STATE_SWING: {
            self->linkReturnState = PLAYER_SUBSTATE_NONE;
            self->linkTowardRamp = self->linkMoveRamp = 1.0f;
            stateAnim = self->linkBlend;
            self->linkPushTime = g_gameClock.time;
            animStart = 0.5f;
            SetTurningColliderArmReachLimit(self, 0);
            animSpeed = 0.0f;
            HoldHookPoses(self);
            Vec4 pos;
            Mat3 rotA;
            Mat3 rotB;
            f32 heading;
            ComputeHookArmPose(self, &pos, &rotA, &rotB);
            Vu0::Q(self->linkPoseOffset) = Vu0::Sub(Vu0::Q(self->armPartB->pos), Vu0::Q(pos));
            MultiplyTransposedByMatrix3x3(&rotA, &self->armPartB->rot, &self->linkArmRotation);
            MultiplyTransposedByMatrix3x3(&rotB, &self->cane->rot, &self->linkCaneRotation);
            ListenToGrabbedObject(self, self->swingHook);
            GetHookHeading(self, &heading);
            f32 back = WrapAngle(heading + PI);
            s32 kind = SWING_FACING_FORWARD;
            if (self->swingHook != NULL) {
                kind = self->swingHook->swingFacing;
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
                if (__builtin_fabsf(WrapAngle(heading - self->stickHeading)) < HALF_PI) {
                    self->heading = heading;
                    self->linkReversed = 0;
                } else {
                    self->heading = back;
                    self->linkReversed = 1;
                }
                break;
            }
            entrySound = self->swingHook->grabSound;
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_HOOK);
            for (Collider* collider = (Collider*)self->swingHook->parent; collider != NULL; collider = (Collider*)collider->parent) {
                if (collider->desc->flags & CLASS_FLAG_COLLIDER) {
                    if ((collider->linearAnchorMode != ANCHOR_LOCKED && collider->positionAttachment != NULL && collider->positionAttachment->positionMode == POSE_SOURCE_MODE_SPRING) ||
                        (collider->angularAnchorMode != ANCHOR_LOCKED && collider->orientationAttachment != NULL && collider->orientationAttachment->rotationMode == POSE_SOURCE_MODE_SPRING)) {
                        ColliderAttachment* attachment = TakeAttachRecord(self->world);
                        attachment->owner = self;
                        attachment->target = collider;
                        AddColliderAttachment(collider, attachment);
                        self->hookAttachment = attachment;
                        break;
                    }
                }
            }
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            SwingPlayerOnHook(self);
            break;
        }
        // Onto a climbing path: which way up he climbs (fixed, or by the path's slope), his
        // place on it kept off the ends, and the offset of his hands to the path.
        case PLAYER_STATE_CLIMB: {
            ListenToGrabbedObject(self, self->climbable);
            SetContactForcedWithOwner(self, self->climbable, 1);
            self->pathStickSide = PATH_STICK_NONE;
            Climbable* track = self->climbable;
            PathCurve* curve = track->curve;
            s32 turn = track->climbFlip;
            Vec4 pathPoint;
            Vec4 refPoint;
            switch (turn) {
            case CLIMB_FLIP_NONE:
                self->pathFlipped = 0;
                break;
            case CLIMB_FLIP_FLIPPED:
                self->pathFlipped = 1;
                break;
            default: {
                if (curve->vt->sampleAtLength != NULL) {
                    curve->vt->sampleAtLength(curve, self->pathPos + g_pathProbeDistance, &pathPoint, NULL);
                    if (curve->vt->sampleAtLength != NULL) {
                        curve->vt->sampleAtLength(curve, self->pathPos - g_pathProbeDistance, &refPoint, NULL);
                    }
                }
                TransformPointBetweenFrames((PlacedObject*)self->climbable->parent, NULL, &pathPoint, &pathPoint);
                TransformPointBetweenFrames((PlacedObject*)self->climbable->parent, NULL, &refPoint, &refPoint);
                Vec4 dir;
                Vu0::Set(dir, NormalizeOrFallback(Vu0::Sub(Vu0::Vec::Of(pathPoint), Vu0::Vec::Of(refPoint)), Vu0::Vec::Of(g_unitZVector)).q);
                self->pathFlipped = dir.z < -g_steepSlopeThreshold;
                break;
            }
            }
            f32 len = self->climbablePos;
            self->pathPos = len;
            if (curve->wrap == 0) {
                if (self->pathFlipped != 0) {
                    self->pathPos = ClampPathPosition(len, curve->lengths[0] + g_pathFinishMargin, curve->lengths[curve->count - 1] - g_pathStartMargin);
                } else {
                    self->pathPos = ClampPathPosition(len, curve->lengths[0] + g_pathStartMargin, curve->lengths[curve->count - 1] - g_pathFinishMargin);
                }
            }
            if (curve->vt->sampleAtLength != NULL) {
                curve->vt->sampleAtLength(curve, self->pathPos, &pathPoint, NULL);
            }
            TransformPointBetweenFrames((PlacedObject*)self->climbable->parent, NULL, &pathPoint, &pathPoint);
            TransformPointBetweenFrames(self, NULL, &self->climbHandPoint, &refPoint);
            Vu0::Q(self->pathPoseOffset) = Vu0::Sub(Vu0::Q(pathPoint), Vu0::Q(refPoint));
            entrySound = self->climbable->grabSound;
            Vu0::Q(self->poseOffset) = Vu0::Sub(Vu0::Q(self->focusPoint), Vu0::Q(pathPoint));
            break;
        }
        // Onto a ledge: the grab clip and the slack between his hands and the ledge point.
        case PLAYER_STATE_LEDGE_HANG: {
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            entrySound = SOUND_EFFECT_LEDGE_GRAB;
            SetContactForcedWithOwner(self, self->ledgeCollider, 1);
            Vec4 pos;
            Mat3 frame;
            Vec4 minusOne;
            TransformPointBetweenFrames(self->ledgeCollider, NULL, (Vec4*)self->ledgeLocalPoint, &pos);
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
            if (self->tailChain != NULL) {
                self->tailChain->gravity = g_hurtChainGravity;
            }
            if (self->secondChain != NULL) {
                self->secondChain->gravity = g_hurtChainGravity;
            }
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            self->data.pickupReachActive = 0;
            self->pulseFadeStart = F32_MAX;
            break;
        // Into a Circle move: its own set-up, and the world's sound turned down in a barrel, at the vault, sneaking or invisible.
        case PLAYER_STATE_CONTEXT: {
            s32 loud = 0;
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_BARREL:
                StopPlayerAnimation(self);
                StartSoundEffect(SOUND_EFFECT_BARREL_ENTER, NULL, self, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
                loud = 1;
                SetBarrelHeldByPlayer(self->heldObject, 1);
                break;
            case PLAYER_CONTEXT_MODE_SPIRE:
                ListenToGrabbedObject(self, self->spire);
                SetContactForcedWithOwner(self, self->spire, 1);
                partLayers = PLAYER_PART_LAYER_RIG;
                break;
            case PLAYER_CONTEXT_MODE_RAIL: {
                Rail* track = self->rail;
                partLayers = PLAYER_PART_LAYER_RIG;
                ListenToGrabbedObject(self, track);
                SetContactForcedWithOwner(self, track, 1);
                self->pathStickSide = PATH_STICK_NONE;
                Vec4 dir;
                Vec4 tan;
                PathCurve* curve = track->curve;
                if (curve->vt->sampleAtTime != NULL) {
                    curve->vt->sampleAtTime(curve, self->railTime, NULL, &tan);
                }
                TransformDirectionBetweenFrames((PlacedObject*)track->parent, NULL, &tan, &dir);
                dir.z = 0.0f;
                AsStoredVec(dir) = NormalizeOrFallback(Vu0::Vec::Of(dir), Vu0::Vec::Of(g_unitXVector));
                self->railReversed = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(dir), Vu0::Q(self->worldRot.r[0]))) < g_railReverseFacingDot;
                break;
            }
            case PLAYER_CONTEXT_MODE_VAULT:
                self->descriptor()->setVelocity(self, &g_zeroVector);
                loud = 1;
                self->descriptor()->setSpin(self, &g_zeroVector);
                Vu0::Q(self->headingVelocity) = Vu0::Zero();
                ActivateSwitchedCollider(self->vault);
                break;
            case PLAYER_CONTEXT_MODE_INVISIBLE: {
                BaseObject* object = self->invisibilityObject;
                if (object != NULL) {
                    object->desc->addToParent(object);
                    loud = 1;
                }
                if (HasNoAlertedGuardSquad(self)) {
                    StartSoundEffect(SOUND_EFFECT_CIRCLE_MOVE, NULL, NULL, &self->worldPos, 3000.0f, 300.0f, g_circleMoveSoundVolume, 0.0f, 0.0f, NULL, NULL);
                } else {
                    StartSoundEffect(SOUND_EFFECT_CIRCLE_REFUSED, NULL, NULL, &self->worldPos, 3000.0f, 300.0f, g_circleRefusedSoundVolume, 0.0f, 0.0f, NULL, NULL);
                }
                break;
            }
            case PLAYER_CONTEXT_MODE_SNEAK:
            case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
                loud = 1;
                if (self->state != PLAYER_STATE_AIR || (self->subState != PLAYER_SUBSTATE_LEAP_TO_CURVE && self->subState != PLAYER_SUBSTATE_LEAP_TO_POINT)) {
                    StartSoundEffect(SOUND_EFFECT_CIRCLE_MOVE, NULL, NULL, &self->worldPos, 3000.0f, 300.0f, g_circleMoveSoundVolume, 0.0f, 0.0f, NULL, NULL);
                }
                break;
            }
            self->sneakPhase = SNEAK_PHASE_NONE;
            if (loud) {
                self->soundLevelEntry = PushSoundLevel(-20);
            }
            break;
        }
        // Key scene: face the key lock, or the camera.
        case PLAYER_STATE_KEY_SCENE: {
            Vec4 toFocus;
            if (self->keyLock != NULL) {
                Vu0::Q(toFocus) = Vu0::Sub(Vu0::Q(self->keyLock->worldPos), Vu0::Q(g_player->worldPos));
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
            SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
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
            self->hook = NULL;
            self->colliderFlags |= COLLIDER_FLAG_SPHERE;
            self->sphereRadius = g_rollRadius;
            if (self->stateNodes[PLAYER_STATE_ROLL] != NULL) {
                SetTurningColliderTargetShape(self, NULL, 0);
            }
            self->headingVelocity = g_zeroVector;
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            break;
        // The mine, decoy and stun power-ups: stand still. A decoy already out goes away first
        // (TakeDecoyHit); the decoy is then put back under Sly and out of the world (parent Sly, not
        // attached), and the clip sets it out [inference: decoyAnim's script]. The decoy and stun
        // states play their clips, the mine's sub-states theirs (drop or detonate).
        case PLAYER_STATE_MINE:
            self->headingVelocity = g_zeroVector;
            break;
        case PLAYER_STATE_DECOY: {
            if (IsObjectAttached(self->decoy)) {
                TakeDecoyHit(self->decoy, self, 1);
            }
            self->decoy->desc->addToParent(self->decoy);
            self->decoy->desc->reparent(self->decoy, self);
            self->decoy->desc->removeFromParent(self->decoy);
            stateAnim = self->decoyAnim;
            self->headingVelocity = g_zeroVector;
            break;
        }
        case PLAYER_STATE_STUN:
            stateAnim = self->stunAnim;
            self->headingVelocity = g_zeroVector;
            break;
        }
        ForgetReleasedGrabTargets(self);
    }

    // Leaving the old sub-state.
    if (self->subState != sub) {
        switch (self->subState) {
        // Sneak movement over: the blend's half is chosen afresh next time.
        case PLAYER_SUBSTATE_CONTEXT_SNEAK:
            self->eightWayHalf = EIGHT_WAY_HALF_UNCHOSEN;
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
            SetSelfPoseMode(self, POSE_SOURCE_MODE_UNSET);
            self->headingVelocity = g_zeroVector;
            break;
        // The leap to a target over: release the target and the leap's pose.
        case PLAYER_SUBSTATE_LEAP_TO_TARGET:
            if (self->leapTarget != NULL) {
                Collider* collider = (Collider*)self->leapTarget->target;
                if (collider != NULL) {
                    collider->partMode = PART_MODE_NONE;
                }
                self->leapTarget = NULL;
            }
            SetSelfPoseMode(self, POSE_SOURCE_MODE_UNSET);
            self->headingVelocity = g_zeroVector;
            break;
        // The leaps to spires, rails, curves and points over: keep the target only if he now uses it as such.
        case PLAYER_SUBSTATE_LEAP_TO_SPIRE:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != PLAYER_CONTEXT_MODE_SPIRE) {
                self->spire = NULL;
            }
            SetSelfPoseMode(self, POSE_SOURCE_MODE_UNSET);
            break;
        case PLAYER_SUBSTATE_LEAP_TO_RAIL:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != PLAYER_CONTEXT_MODE_RAIL) {
                self->rail = NULL;
            }
            SetSelfPoseMode(self, POSE_SOURCE_MODE_UNSET);
            break;
        case PLAYER_SUBSTATE_LEAP_TO_POINT:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != self->targetPoint->sneakMode) {
                self->targetPoint = NULL;
            }
            SetSelfPoseMode(self, POSE_SOURCE_MODE_UNSET);
            break;
        case PLAYER_SUBSTATE_LEAP_TO_CURVE:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != self->targetCurve->sneakMode) {
                self->targetCurve = NULL;
            }
            SetSelfPoseMode(self, POSE_SOURCE_MODE_UNSET);
            break;
        // An air attack over: forget its target unless the cane still holds it, take its volumes out.
        case PLAYER_SUBSTATE_JUMP_ATTACK:
        case PLAYER_SUBSTATE_DIVE_COLLECTION: {
            if (self->caneMode == PLAYER_CANE_MODE_NONE) {
                self->aimTarget = NULL;
                self->swingHook = NULL;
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
            SetSelfPoseMode(self, POSE_SOURCE_MODE_UNSET);
            break;
        // Path grab over: the cane goes to its climb mode.
        case PLAYER_SUBSTATE_CLIMB_GRAB:
            if (state == PLAYER_STATE_CLIMB) {
                SetPlayerCaneMode(self, self->climbGrabAnim != NULL ? PLAYER_CANE_MODE_CLIMB_GRAB : PLAYER_CANE_MODE_CLIMB);
            }
            break;
        // Binocucom look over: the world's sounds back to full.
        case PLAYER_SUBSTATE_BINOCUCOM_LOOK: {
            SetVolumeChannelFactor(VOLUME_ROW_BINOCUCOM, VOLUME_CHANNEL_EFFECTS, 1.0f);
            SetVolumeChannelFactor(VOLUME_ROW_BINOCUCOM, VOLUME_CHANNEL_MUSIC, 1.0f);
            break;
        }
        // Out of water: the tail hangs normally again.
        case PLAYER_SUBSTATE_WATER_SURVIVE:
        case PLAYER_SUBSTATE_DEATH_DROWN:
            self->tailChain->gravity = g_zeroVector;
            break;
        // Key collected over: let the forced camera zone go.
        case PLAYER_SUBSTATE_KEY_COLLECTED:
            if (self->forcedCameraZone != NULL) {
                SetCameraZoneForcedState(self->forcedCameraZone, 0);
                self->forcedCameraZone = NULL;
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
        // Jump: start time, air steering and launch velocity; the clip and steering by where it started.
        case PLAYER_SUBSTATE_JUMP: {
            Vec4 velocity;
            self->airMomentumReleased = 0;
            self->canDoubleJump = 1;
            self->jumpStickPhase = JUMP_STICK_WAITING;
            f32 now = g_gameClock.time;
            self->stickReleaseTime = now;
            self->stickFullTime = now;
            self->jumpStartTime = now;
            self->airSteerSpeed = g_airSteerSpeed * Fpu::Sqrt(self->gravityScale);
            self->groundContact = 0;
            StartSoundEffect(SOUND_EFFECT_JUMP, NULL, self, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
            ComputePlayerJumpVelocity(self, &velocity);
            switch (self->jumpKind) {
            case PLAYER_JUMP_KIND_FROM_HOLD:
                stateAnim = self->jumpAnimFromHold;
                break;
            case PLAYER_JUMP_KIND_FROM_LEDGE:
                self->airSteerSpeed *= g_ledgeJumpAirSteerScale;
                stateAnim = self->jumpAnimFromHold;
                break;
            case PLAYER_JUMP_KIND_HIGH:
                self->airSteerSpeed *= g_highJumpAirSteerScale;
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
            if (stateAnim == NULL) {
                stateAnim = self->jumpAnimDefault;
            }
            if (self->jumpKind == PLAYER_JUMP_KIND_FROM_LEDGE && self->stickLevel == 0.0f) {
                ComputePolarOffset((Vec3*)&velocity, self->heading, 100.0f, velocity.z);
                self->jumpStickPhase = JUMP_STICK_NONE;
            } else {
                ComputePolarOffset((Vec3*)&velocity, self->stickHeading, self->airSteerSpeed * self->stickLevel, velocity.z);
            }
            self->descriptor()->setVelocity(self, &velocity);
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
                case PLAYER_JUMP_KIND_HIGH:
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
                animStart = GetAnimationMarkerTime(stateAnim, JUMP_CLIP_MARKER_FALL);
            } else {
                keepPlaying = 1;
            }
            break;
        // Leaping into a barrel: the leap carries him (his pose blended to arrive at its end), the
        // barrel stops colliding.
        case PLAYER_SUBSTATE_LEAP_INTO_BARREL:
            SetSelfPoseMode(self, POSE_SOURCE_MODE_TIMED_BLEND);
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
            SetSelfPoseMode(self, POSE_SOURCE_MODE_TIMED_BLEND);
            // As in the barrel leap: a leap from the air keeps the clip playing.
            if (self->state == PLAYER_STATE_AIR) {
                keepPlaying = 1;
            } else {
                stateAnim = self->jumpAnimDefault;
            }
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            Collider* collider = (Collider*)self->leapTarget->target;
            stateAnim = self->leapAnim;
            if (collider != NULL) {
                collider->partMode = PART_MODE_DROP;
            }
            break;
        }
        // Leaping up to a spire or a rail: an upward boost with its own sound.
        case PLAYER_SUBSTATE_LEAP_TO_SPIRE:
        case PLAYER_SUBSTATE_LEAP_TO_RAIL: {
            Vec4 velocity;
            ComputeLeapLaunchVelocity(self, &velocity);
            self->descriptor()->setVelocity(self, &velocity);
            SetSelfPoseMode(self, POSE_SOURCE_MODE_TIMED_BLEND);
            stateAnim = self->leapAnim;
            self->canDoubleJump = 0;
            AsStoredVec(self->headingVelocity) = Vu0::Vec::Zero();
            StartSoundEffect(SOUND_EFFECT_LEAP, NULL, NULL, NULL, 3000.0f, 300.0f, g_leapSoundVolume, g_leapSoundPitch, 0.0f, NULL, NULL);
            break;
        }
        // Leaping to a curve, point, hook or path: carried by the leap, the clip kept.
        case PLAYER_SUBSTATE_LEAP_TO_CURVE:
        case PLAYER_SUBSTATE_LEAP_TO_POINT:
        case PLAYER_SUBSTATE_LEAP_TO_HOOK:
        case PLAYER_SUBSTATE_LEAP_TO_CLIMB:
            keepPlaying = 1;
            SetSelfPoseMode(self, POSE_SOURCE_MODE_TIMED_BLEND);
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->canDoubleJump = 0;
            if (sub == PLAYER_SUBSTATE_LEAP_TO_CURVE || sub == PLAYER_SUBSTATE_LEAP_TO_POINT) {
                StartSoundEffect(SOUND_EFFECT_CIRCLE_MOVE, NULL, NULL, &self->worldPos, 3000.0f, 300.0f, g_circleMoveSoundVolume, 0.0f, 0.0f, NULL, NULL);
            }
            break;
        // Out of a barrel: thrown up out of it.
        case PLAYER_SUBSTATE_BARREL_EXIT: {
            Vec4 velocity;
            stateAnim = self->barrelExitAnim;
            Vu0::Q(velocity) = Vu0::Add(Vu0::MulX(Vu0::Q(self->rot.r[2]), Vu0::Scalar(Fpu::Sqrt(self->gravityScale) * 800.0f)), Vu0::Q(self->velocity));
            self->descriptor()->setVelocity(self, &velocity);
            self->canDoubleJump = 1;
            break;
        }
        // Launched: a ballistic flight the stick only steers.
        case PLAYER_SUBSTATE_LAUNCHED:
            self->canDoubleJump = 1;
            self->airMomentumReleased = 1;
            self->jumpStickPhase = JUMP_STICK_RELEASED;
            self->airSteerSpeed = g_airSteerSpeed * Fpu::Sqrt(self->gravityScale);
            self->steerDirection = self->velocity;
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->groundContact = 0;
            stateAnim = self->jumpAnimDefault;
            self->steerDirection.z = 0.0f;
            break;
        // Tossed to safety: the knock-back clip after a hit, faced along the flight when it aims at a climbable.
        case PLAYER_SUBSTATE_TOSSED_TO_SAFETY:
            self->canDoubleJump = 1;
            self->groundContact = 0;
            if (self->hitCounted != 0) {
                stateAnim = self->subStateAnims[PLAYER_SUBSTATE_KNOCKED_BACK];
            } else {
                stateAnim = self->jumpAnimDefault;
            }
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            if (self->touchedObject != NULL && IsObjectOfKind(self->touchedObject, CLASS_CLIMBABLE)) {
                self->heading = ArctangentOfRatio(self->velocity.y, self->velocity.x);
                TurnColliderTowardHeading(self);
            }
            SetSelfPoseMode(self, POSE_SOURCE_MODE_TIMED_BLEND);
            SetColliderTreeContactsDropped(self, 1);
            self->groundContact = 0;
            break;
        // Jump attack: the cane strike for a set time, aimed ahead.
        case PLAYER_SUBSTATE_JUMP_ATTACK:
            self->foundNodeCount = 0;
            self->airMomentumReleased = 1;
            entrySound = SOUND_EFFECT_JUMP_ATTACK;
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            stateAnim = self->jumpAttackAnim;
            AimPlayerJumpAttackAhead(self);
            self->caneModeEndTime = g_gameClock.time + g_jumpAttackStrikeDuration;
            break;
        // Dive Collection in the air: its clip.
        case PLAYER_SUBSTATE_DIVE_COLLECTION:
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->airMomentumReleased = 1;
            self->foundNodeCount = 0;
            stateAnim = self->markerAnim;
            break;
        // Double jump: a second upward boost.
        case PLAYER_SUBSTATE_DOUBLE_JUMP: {
            Vec4 velocity;
            self->canDoubleJump = 0;
            stateAnim = self->doubleJumpAnim;
            ComputeDoubleJumpVelocity(self, &velocity);
            self->descriptor()->setVelocity(self, &velocity);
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
                if (self->rail->slides != 0 && self->pathLeanBlend != NULL) {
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
                stateAnim = NULL;
                break;
            }
            break;
        // Sneaking: the sneak blend, and the camera zone the sneak drives along the curve or around the point.
        case PLAYER_SUBSTATE_CONTEXT_SNEAK:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_SNEAK:
                animSpeed = 2.0f;
                stateAnim = self->sneakBlend;
                if (self->forcedCameraZone == NULL) {
                    // The curve's and the point's picks stay written out: one helper for the whole
                    // pick (returning whether the player's own was taken) moves code.
                    if (self->targetCurve != NULL) {
                        TargetCurve* object = self->targetCurve;
                        if (object->sneakUsesCameraZone == 0) {
                            self->forcedCameraZone = NULL;
                        } else if (object->target != NULL) {
                            self->forcedCameraZone = (CameraZone*)object->target;
                        } else {
                            TakeOwnSneakCameraZone(self, self->targetCurve);
                            self->forcedCameraZone->curve = self->targetCurve->curve;
                        }
                    } else if (self->targetPoint != NULL) {
                        TargetPoint* object = self->targetPoint;
                        if (object->sneakUsesCameraZone == 0) {
                            self->forcedCameraZone = NULL;
                        } else if (object->target != NULL) {
                            self->forcedCameraZone = (CameraZone*)object->target;
                        } else {
                            TakeOwnSneakCameraZone(self, self->targetPoint);
                            self->forcedCameraZone->orbitsPoint = 1;
                            self->forcedCameraZone->orbitCenter = self->targetPoint->pos;
                            self->forcedCameraZone->orbitRadius = self->targetPoint->circleRadius;
                        }
                    }
                    if (self->forcedCameraZone == self->ownCameraZone) {
                        self->forcedCameraZone->descriptor()->setPosition(self->forcedCameraZone, &g_zeroVector);
                        self->forcedCameraZone->descriptor()->setRotation(self->forcedCameraZone, &g_identityMatrix);
                        self->forcedCameraZone->descriptor()->setVelocity(self->forcedCameraZone, &g_zeroVector);
                        self->forcedCameraZone->descriptor()->setSpin(self->forcedCameraZone, &g_zeroVector);
                    }
                    if (self->forcedCameraZone != NULL) {
                        self->forcedCameraZone->switchedCollider = self;
                        SetCameraZoneForcedState(self->forcedCameraZone, 1);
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
        // Pushing at an open end of the curve: one clip each for the two sneaks.
        case PLAYER_SUBSTATE_CONTEXT_END_RIGHT:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_SNEAK:
                stateAnim = self->sneakEndRightAnim;
                break;
            case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
                stateAnim = self->sneakReversedEndRightAnim;
                break;
            }
            break;
        case PLAYER_SUBSTATE_CONTEXT_END_LEFT:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_SNEAK:
                stateAnim = self->sneakEndLeftAnim;
                break;
            case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
                stateAnim = self->sneakReversedEndLeftAnim;
                break;
            }
            break;
        // Grabbing a path: its grab clip, or the turn clip from its middle at half speed.
        case PLAYER_SUBSTATE_CLIMB_GRAB:
            stateAnim = self->pathGrabAnim;
            if (stateAnim == NULL) {
                stateAnim = self->pathTurnAnim;
                animStart = stateAnim->length * 0.5f;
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
        // Key scene: the scene's clip; a collected key forces its camera zone, the unlock sets the player's mode.
        case PLAYER_SUBSTATE_KEY_COLLECTED:
        case PLAYER_SUBSTATE_KEY_EFFECT:
        case PLAYER_SUBSTATE_KEY_UNLOCK:
            stateAnim = self->subStateAnims[sub];
            if (sub == PLAYER_SUBSTATE_KEY_COLLECTED && self->keyCollectedCameraZone != NULL) {
                self->forcedCameraZone = self->keyCollectedCameraZone;
                SetCameraZoneForcedState(self->keyCollectedCameraZone, 1);
            }
            if (sub == PLAYER_SUBSTATE_KEY_UNLOCK) {
                self->descriptor()->setMode(self, KEY_SCENE_MODE_UNLOCKING);
            }
            PopActiveSequenceElement(self->world);
            break;
        // Dive on the ground: its clip and sound.
        case PLAYER_SUBSTATE_DIVE:
            stateAnim = self->diveAnim;
            entrySound = SOUND_EFFECT_DIVE;
            break;
        case PLAYER_SUBSTATE_UNUSED_DIVE:
            stateAnim = self->unusedDiveAnim;
            break;
        // Binocucom up: raise clip and the Binocucom camera.
        case PLAYER_SUBSTATE_BINOCUCOM_RAISE:
            if (self->binocucomRaiseAnim != NULL) {
                stateAnim = self->binocucomRaiseAnim;
            }
            PushCameraController(g_camera, CAMERA_KEY_TARGET, &g_camera->targetController, self, NULL);
            break;
        // Looking through the Binocucom: the world quieter, the camera's sounds, the screen with any caption.
        case PLAYER_SUBSTATE_BINOCUCOM_LOOK: {
            SetVolumeChannelFactor(VOLUME_ROW_BINOCUCOM, VOLUME_CHANNEL_EFFECTS, 0.6f);
            SetVolumeChannelFactor(VOLUME_ROW_BINOCUCOM, VOLUME_CHANNEL_MUSIC, 0.6f);
            StartCameraSounds(&g_camera->targetController);
            RequestCameraSnap(g_camera, NULL);
            g_binocucomScreen.sequence = self->pendingCaption;
            self->pendingCaption = NULL;
            PushStackElement(&g_elementStack, &g_binocucomScreen);
            break;
        }
        // Binocucom down: lower clip, the camera given back.
        case PLAYER_SUBSTATE_BINOCUCOM_LOWER:
            if (self->binocucomLowerAnim != NULL) {
                stateAnim = self->binocucomLowerAnim;
            }
            RemoveCameraControllers(g_camera, CAMERA_MATCH_ALL, CAMERA_KEY_TARGET, &g_camera->targetController, self, NULL);
            RequestCameraSnap(g_camera, NULL);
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
                    f32 lo = g_unitRange.lo;
                    f32 hi = g_unitRange.hi;
                    f32 clamped;
                    if (turnBlend < lo) {
                        clamped = lo;
                    } else if (hi < turnBlend) {
                        clamped = hi;
                    } else {
                        clamped = turnBlend;
                    }
                    self->heading = WrapAngle(self->heading + WrapAngle(ArctangentOfRatio(self->velocity.y, self->velocity.x) + PI - self->heading) * clamped);
                    TurnColliderTowardHeading(self);
                }
            }
            stateAnim = self->subStateAnims[sub];
            if (sub == PLAYER_SUBSTATE_DEATH_DROWN || sub == PLAYER_SUBSTATE_WATER_SURVIVE) {
                if (self->tailChain != NULL) {
                    self->tailChain->gravity = g_waterChainGravity;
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
            self->descriptor()->setSpin(self, &g_zeroVector);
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
            if (self->stateAnimPlayer != NULL && self->stateAnimPlayer->anim == self->linkBlend) {
                keepPlaying = 1;
                break;
            }
            stateAnim = self->linkBlend;
            animSpeed = 0.0f;
            animStart = stateAnim->length * 0.5f;
            break;
        // Hanging still on a hook: the state graph's entry.
        case PLAYER_SUBSTATE_SWING_HANG_STILL:
            walkerGraph = self->stateGraph;
            walkerEntry = PLAYER_WALKER_ENTRY_SWING_HANG_STILL;
            break;
        // Rolling: at least the roll's start speed, the spin following the speed.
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
            self->descriptor()->setVelocity(self, &velocity);
            velocity.z = 0.0f;
            Vu0::Vec len = NormalizeVecInPlace(velocity, g_zeroVector);
            f32 spinRate = Vu0::ToFloatMoved(len) / self->sphereRadius;
            Vec4 spin;
            Vu0::Q(spin) = Vu0::FromFloats(-spinRate * velocity.y, spinRate * velocity.x, 0.0f);
            self->descriptor()->setSpin(self, &spin);
            stateAnim = self->rollAnim;
            if (self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL] != NULL) {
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
        StartSoundEffect(entrySound, NULL, NULL, &self->worldPos, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
    }
    if (!keepPlaying) {
        StopPlayerAnimation(self);
        if (stateAnim != NULL) {
            TargetBinding args[2];
            TargetBinding* arg = args;
            if (self->heldObject != NULL) {
                arg->key = ANIM_ARG_HELD_OBJECT;
                arg->object = self->heldObject;
                arg++;
            }
            CreateAnimationPlayer(stateAnim, self, arg - args, args, animFlags, &self->stateAnimPlayer, animStart, animSpeed);
        } else if (walkerGraph != NULL) {
            self->stateWalker = CreateStateWalker(walkerGraph, self, walkerEntry, animFlags);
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
void SetPlayerScripted(Player* self, s32 flag)
{
    SetPlayerState(self, flag ? PLAYER_STATE_SCRIPTED : PLAYER_STATE_STAND, PLAYER_SUBSTATE_NONE);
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
// kind of attack and is asked (its event handler) to take it; the first that does is returned, null
// when the chain ends.
PlacedObject* DeliverObjectEvent(ObjectEvent* event, s32 excludedCount, PlacedObject** excluded)
{
    PlacedObject* node;
    if (event->target->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
        node = (PlacedObject*)event->target;
    } else {
        node = (PlacedObject*)event->target->parent;
    }
    for (; node != NULL; node = (PlacedObject*)node->parent) {
        s32 i;
        for (i = 0; i < excludedCount; i++) {
            if (node == excluded[i]) return NULL;
        }
        switch (event->attackMask) {
        case ATTACK_KIND_CANE: event->eventFlags = node->eventFlagsByAttack[ATTACK_EVENT_SLOT_CANE]; break;
        case ATTACK_KIND_DIVE: event->eventFlags = node->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE]; break;
        case ATTACK_KIND_JUMP_ATTACK: event->eventFlags = node->eventFlagsByAttack[ATTACK_EVENT_SLOT_JUMP_ATTACK]; break;
        case ATTACK_KIND_PROJECTILE: event->eventFlags = node->eventFlagsByAttack[ATTACK_EVENT_SLOT_PROJECTILE]; break;
        case ATTACK_KIND_DIVE_LANDING: event->eventFlags = node->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE_LANDING]; break;
        default: event->eventFlags = 0; break;
        }
        if (node->descriptor()->handleEvent(node, event)) return node;
    }
    return node;
}

// Comparison for a sort of events into ascending key order: 1 when the first key is larger, else -1.
s32 CompareKeysAscending(ObjectEvent* a, ObjectEvent* b)
{
    return a->sortKey > b->sortKey ? 1 : -1;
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
    MeshHitEntry hit;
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
        AimSpot* spot;
        for (spot = (AimSpot*)g_aimSpotList.list.head; spot != NULL; spot = *(AimSpot**)&spot->link) {
            if (spot->enabled == 0) {
                continue;
            }
            if (!(spot->attackMask & attackKind)) {
                continue;
            }
            GetObjectWorldPosition(spot, &pos);
            if (CollectMeshHits(&pos, spot->radius, volume->tree.cutNodeCapacity, volume->tree.nodes, NULL, &volume->meshCopy, 1, &hit) <= 0) {
                continue;
            }
            if (count >= sizeof(events) / sizeof(events[0])) {
                break;
            }
            event = &events[count];
            FillMemory(event, 0, sizeof(ObjectEvent));
            count++;
            // The spot's motion is computed twice; the second result is not used.
            ComputeObjectMotionInFrame((PlacedObject*)spot->parent, NULL, &pos, &event->velocity, NULL, NULL, NULL);
            ComputeObjectMotionInFrame((PlacedObject*)spot->parent, NULL, &pos, &motion, NULL, NULL, NULL);
            event->source = self;
            event->target = spot;
            event->pos = pos;
            event->attackMask = attackKind;
            event->strength = self->mass * 1000.0f;
            Vu0::StoreX(event->sortKey, Vu0::Dot(Vu0::Q(volume->worldRot.r[0]), Vu0::Q(pos)));
        }
    }
    if (count == 0 && self->queryContacts == NULL) {
        return;
    }
    // The objects the volume touched this frame: the contact's other end is the target.
    for (BodyContact* contact = self->queryContacts; contact != NULL; contact = contact->next) {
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
        ComputeObjectMotionInFrame((PlacedObject*)contact->end[side].part, NULL, &event->pos, &event->velocity, NULL, NULL, NULL);
        Vu0::StoreX(event->sortKey, Vu0::Dot(Vu0::Q(volume->worldRot.r[0]), Vu0::Q(event->pos)));
    }
    // Deliver the events in order along the volume's axis.
    HeapSortRecords(events, count, sizeof(ObjectEvent), (s32 (*)(void*, void*))CompareKeysAscending);
    for (i = 0; i < count; i++) {
        event = &events[i];
        PlacedObject* node = DeliverObjectEvent(event, self->foundNodeCount, self->foundNodes);
        if (node == NULL) {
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
            break;
        }
        // Remember the object so this attack does not hit it again.
        if ((u32)self->foundNodeCount < sizeof(self->foundNodes) / sizeof(self->foundNodes[0])) {
            self->foundNodes[self->foundNodeCount++] = node;
        }
    }
done:
    FreePooledContactChain(self->world, self->queryContacts);
    self->queryContacts = NULL;
}

// False while Sly looks through the Binocucom; otherwise true when the player's camera controller
// is not the top one (another camera has taken over).
s32 IsPlayerCameraFree(Player* self)
{
    if (self->state == PLAYER_STATE_BINOCUCOM && self->subState == PLAYER_SUBSTATE_BINOCUCOM_LOOK) return 0;
    return IsTopCameraController(&g_camera->baseController) == 0;
}

// The player's slot for starting a switched-collider effect: starts it, and for
// KEY_EFFECT_MODE_COLLECTED (a treasure key flying to Sly) and KEY_EFFECT_MODE_KEY_EFFECT enters
// the key scene, with PLAYER_SUBSTATE_KEY_EFFECT for the second.
void StartPlayerEffect(Player* self, s32 mode, PlacedObject* other)
{
    StartSwitchedColliderEffect(self, mode, other);
    switch (mode) {
    case KEY_EFFECT_MODE_COLLECTED:
        SetPlayerState(self, PLAYER_STATE_KEY_SCENE, PLAYER_SUBSTATE_KEY_COLLECTED);
        break;
    case KEY_EFFECT_MODE_KEY_EFFECT:
        SetPlayerState(self, PLAYER_STATE_KEY_SCENE, PLAYER_SUBSTATE_KEY_EFFECT);
        break;
    }
}

// What the player allows a step sequence (UpdateStepSequence) by his state: out[0] (its replay may
// be offered) and out[1] (it may start). On the ground any may; in the air, hurt or busy mostly a
// framed caption only; scripted (a cutscene's Sly) every one may start; in the Binocucom only the
// conversation he raised it for. No replay is offered while the element stack does not play.
void GetPlayerInteractFlags(Player* self, StepSequence* other, s32* out)
{
    s32 flag;
    switch (self->state) {
    case PLAYER_STATE_STAND:
    case PLAYER_STATE_RUN:
    case PLAYER_STATE_WALK_EIGHT_WAY:
        out[0] = 1;
        out[1] = 1;
        break;
    case PLAYER_STATE_AIR:
    case PLAYER_STATE_LEDGE_HANG:
    case PLAYER_STATE_DIVE:
    case PLAYER_STATE_ROLL:
    case PLAYER_STATE_DECOY:
    case PLAYER_STATE_STUN:
    case PLAYER_STATE_MINE:
        out[0] = 1;
        out[1] = other->mode == SEQUENCE_MODE_FRAMED_CAPTION;
        break;
    case PLAYER_STATE_SWING:
    case PLAYER_STATE_CONTEXT:
    case PLAYER_STATE_CLIMB:
        flag = other->mode == SEQUENCE_MODE_FRAMED_CAPTION;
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
        out[1] = other->mode == SEQUENCE_MODE_FRAMED_CAPTION;
        break;
    case PLAYER_STATE_SCRIPTED:
        out[0] = 0;
        out[1] = 1;
        break;
    }
    if (g_elementStack.state != ELEMENT_STACK_PLAY)
        out[0] = 0;
}

// The player's receiveNode (ShowStepSequenceText): a framed caption or a cutscene goes straight
// into the Binocucom screen, pushed at once. A conversation is shown through the Binocucom: unless
// already looking through it, Sly is asked to raise it with the sequence as its caption (pushed in
// PLAYER_SUBSTATE_BINOCUCOM_LOOK); the request is carried out by ApplyPendingPlayerStateRequest
// (pending flag 1, a state change).
void ReceivePlayerNode(Player* self, StepSequence* node)
{
    if (node->mode == SEQUENCE_MODE_FRAMED_CAPTION || node->mode == SEQUENCE_MODE_CUTSCENE) {
        g_binocucomScreen.sequence = node;
        PushStackElement(&g_elementStack, &g_binocucomScreen);
        return;
    }
    if (self->state != PLAYER_STATE_BINOCUCOM) {
        self->pendingSubState = PLAYER_SUBSTATE_BINOCUCOM_RAISE;
        self->pendingCaption = node;
        self->pendingState = PLAYER_STATE_BINOCUCOM;
        self->pendingFlags |= PLAYER_PENDING_STATE;
    }
}

// Moves the player to pos (a teleport): the collider moves, and the trail and the memo of places
// stood start over.
void SetPlayerPosition(Player* self, const Vec4* pos)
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

// Runs each frame: in the stand, run and eight-way walk states, activates the queued first or
// second activation object (method 0x2F) if it is not running yet. Otherwise it handles a queued
// key lock still locked (KEY_LOCK_LOCKED): with keys found in the episode the player enters the
// key scene's unlock, else the lock's padlocks are set to KEY_LOCK_MISSING and the player turns
// toward the lock.
void RunPlayerQueuedActivations(Player* self)
{
    if (self->state < PLAYER_STATE_STAND) {
        return;
    }
    if (self->state > PLAYER_STATE_RUN && self->state != PLAYER_STATE_WALK_EIGHT_WAY) {
        return;
    }
    // Start a queued activation object.
    Pickup* first = self->firstActivation;
    if (first != NULL) {
        self->firstActivation = NULL;
        if (first->state == PICKUP_STATE_IDLE) {
            first->descriptor()->setState(first, PICKUP_STATE_COLLECTED);
        }
        return;
    }
    Pickup* second = self->secondActivation;
    if (second != NULL) {
        self->secondActivation = NULL;
        if (second->state == PICKUP_STATE_IDLE) {
            second->descriptor()->setState(second, PICKUP_STATE_COLLECTED);
        }
        return;
    }
    KeyLock* lock = self->keyLockActivation;
    if (lock == NULL) {
        return;
    }
    self->keyLockActivation = NULL;
    s32 cur;
    s32 target;
    // A key lock waiting for Sly: with keys found he plays the unlock scene; without, the padlocks
    // refuse (KEY_LOCK_MISSING) and he turns to face the lock.
    GetStateWalkerCurrentKey(lock->walker, &cur);
    GetStateWalkerTargetKey(lock->walker, &target);
    if (cur != KEY_LOCK_LOCKED) {
        return;
    }
    if (target != cur && target != -1) {
        return;
    }
    if (g_currentEpisode->keysFound > 0) {
        g_player->keyLock = lock;
        SetPlayerState(g_player, PLAYER_STATE_KEY_SCENE, PLAYER_SUBSTATE_KEY_UNLOCK);
        return;
    }
    for (s32 i = 0; i < lock->objectCount; i++) {
        SetStateWalkerTarget(lock->objects[i]->walker, KEY_LOCK_MISSING);
    }
    Vec4 toLock;
    Vu0::Q(toLock) = Vu0::Sub(Vu0::Q(lock->worldPos), Vu0::Q(g_player->worldPos));
    g_player->heading = ArctangentOfRatio(toLock.y, toLock.x);
}

// Remembers a key lock as the pending key-lock activation when the player is not in the key scene
// and the lock's state walker is locked (KEY_LOCK_LOCKED) and not heading elsewhere.
void QueuePlayerWalkerActivation(Player* self, KeyLock* other)
{
    s32 current;
    s32 target;
    if (self->state != PLAYER_STATE_KEY_SCENE) {
        GetStateWalkerCurrentKey(other->walker, &current);
        GetStateWalkerTargetKey(other->walker, &target);
        if (current == KEY_LOCK_LOCKED && (target == current || target == -1)) {
            self->keyLockActivation = other;
        }
    }
}

// Remembers an idle pickup (PICKUP_STATE_IDLE) as the first pending activation
// (not during the key scene); RunPlayerQueuedActivations starts it.
void QueuePlayerFirstActivation(Player* self, Pickup* target)
{
    if (self->state != PLAYER_STATE_KEY_SCENE && target->state == PICKUP_STATE_IDLE) {
        self->firstActivation = target;
    }
}

// Remembers an idle pickup as the second pending activation (not during
// the key scene); RunPlayerQueuedActivations starts it when there is no first one.
void QueuePlayerSecondActivation(Player* self, Pickup* target)
{
    if (self->state != PLAYER_STATE_KEY_SCENE && target->state == PICKUP_STATE_IDLE) {
        self->secondActivation = target;
    }
}
