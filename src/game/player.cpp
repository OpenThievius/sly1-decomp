// SPDX-License-Identifier: CC0-1.0
// Sly as the player: his physics, his answer to the pad, his states and their animations, and what
// his attacks strike (struct Player in include/controllable.h).
#include "common.h"
#include "world_load_request.h"
#include "sound_effect.h"
#include "sound_effect_id.h"
#include "sound_volume_channel.h"
#include "class_id.h"
#include "game_clock.h"
#include "screen_fade.h"
#include "hit_kind.h"
#include "power_up.h"
#include "shapes.h"
#include "controllable.h"
#include "active_set_solver.h"
#include "player_command_queue.h"
#include "object_link.h"
#include "object_event.h"
#include "attack_kind.h"
#include "screen_element.h"
#include "element_stack.h"
#include "base_object.h"
#include "placed_object.h"
#include "world.h"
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
#include "pose_source.h"
#include "player_state.h"
#include "object_message.h"
#include "faded_transform.h"
#include "pickup.h"
#include "state_walker.h"
#include "camera_zone.h"
#include "mul_rotation.h"
#include "scaled_quadword.h"
#include "value_range.h"
#include "decoy.h"
#include "chain_link.h"
#include "key_lock.h"
#include "padlock.h"
#include "warp_page.h"
#include "target_binding.h"
#include "point_object.h"
#include "barrel.h"
#include "shadow_caster.h"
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
#include "functions/player_command_queue.h"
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
#include "functions/shadow_caster.h"
#include "functions/pose_source.h"
#include "functions/script_builtins.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/controllable.h"
#include "functions/sneak_targets.h"
#include "functions/player_leap.h"
#include "functions/trail_ribbon.h"
#include "functions/character.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/screen_fade.h"
#include "functions/world_contacts.h"
#include "functions/material.h"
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
#include "math_constants.h"
#include "scalar_math.h"
#include "libm.h"
#include "normalize.h"
#include "level_data_ids.h"
#include "sound_level.h"

// The keys that fly between Sly and the padlocks of a key lock: how far each at least counts as
// flying, and how fast it flies out and back, in units a second.
#define KEY_EFFECT_MIN_DISTANCE 300.0f
#define KEY_EFFECT_OUT_SPEED 1800.0f
#define KEY_EFFECT_BACK_SPEED 600.0f

Player* g_player = NULL;
f32 g_airSteerSpeed = 455.0f;
f32 g_highJumpAirSteerScale = 0.7f;
f32 g_ledgeJumpAirSteerScale = 0.6f;
f32 g_circleMoveSoundVolume = 0.7f;
f32 g_circleRefusedSoundVolume = 0.6f;
f32 g_rollSpeed = 1000.0f;
f32 g_rollMinStartSpeed = 850.0f;
f32 g_rollRadius = 50.0f;
f32 g_rollContactFriction = 0.8f;
f32 g_rollContactBounce = 0.5f;
f32 g_rollMinDuration = 0.25f;

// The objects of the level that Sly is made of: his clips and shapes, then his parts.
ObjectLink g_playerCharacterLinks[] = {
    { 0, PLAYER_GRAPH_ID, offsetof(Player, stateGraph) },
    { 0, RUN_LEVEL_SLOW_CLIP, offsetof(Player, runClips[GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_SLOW)].anim) },
    { 0, RUN_LEVEL_FAST_CLIP, offsetof(Player, runClips[GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_FAST)].anim) },
    { OBJECT_LINK_OPTIONAL, RUN_UP_SLOW_CLIP, offsetof(Player, runClips[GAIT_CLIP(GAIT_SLOPE_UP, GAIT_SPEED_SLOW)].anim) },
    { OBJECT_LINK_OPTIONAL, RUN_UP_FAST_CLIP, offsetof(Player, runClips[GAIT_CLIP(GAIT_SLOPE_UP, GAIT_SPEED_FAST)].anim) },
    { OBJECT_LINK_OPTIONAL, RUN_DOWN_SLOW_CLIP, offsetof(Player, runClips[GAIT_CLIP(GAIT_SLOPE_DOWN, GAIT_SPEED_SLOW)].anim) },
    { OBJECT_LINK_OPTIONAL, RUN_DOWN_FAST_CLIP, offsetof(Player, runClips[GAIT_CLIP(GAIT_SLOPE_DOWN, GAIT_SPEED_FAST)].anim) },
    { 0, PLAYER_STRAFE_SIDEWAYS_RIGHT_CLIP, offsetof(Player, strafeClips[STRAFE_CLIP(STRAFE_SIDEWAYS, STRAFE_SIDE_RIGHT)].anim) },
    { 0, PLAYER_STRAFE_SIDEWAYS_LEFT_CLIP, offsetof(Player, strafeClips[STRAFE_CLIP(STRAFE_SIDEWAYS, STRAFE_SIDE_LEFT)].anim) },
    { 0, PLAYER_STRAFE_AHEAD_RIGHT_CLIP, offsetof(Player, strafeClips[STRAFE_CLIP(STRAFE_AHEAD, STRAFE_SIDE_RIGHT)].anim) },
    { 0, PLAYER_STRAFE_AHEAD_LEFT_CLIP, offsetof(Player, strafeClips[STRAFE_CLIP(STRAFE_AHEAD, STRAFE_SIDE_LEFT)].anim) },
    { 0, PLAYER_STRAFE_BACK_RIGHT_CLIP, offsetof(Player, strafeClips[STRAFE_CLIP(STRAFE_BACK, STRAFE_SIDE_RIGHT)].anim) },
    { 0, PLAYER_STRAFE_BACK_LEFT_CLIP, offsetof(Player, strafeClips[STRAFE_CLIP(STRAFE_BACK, STRAFE_SIDE_LEFT)].anim) },
    { 0, PLAYER_STRAFE_STILL_RIGHT_CLIP, offsetof(Player, strafeClips[STRAFE_CLIP(STRAFE_STILL, STRAFE_SIDE_RIGHT)].anim) },
    { 0, PLAYER_STRAFE_STILL_LEFT_CLIP, offsetof(Player, strafeClips[STRAFE_CLIP(STRAFE_STILL, STRAFE_SIDE_LEFT)].anim) },
    { 0, PLAYER_SNEAK_SIDEWAYS_RIGHT_CLIP, offsetof(Player, sneakClips[STRAFE_CLIP(STRAFE_SIDEWAYS, STRAFE_SIDE_RIGHT)].anim) },
    { 0, PLAYER_SNEAK_SIDEWAYS_LEFT_CLIP, offsetof(Player, sneakClips[STRAFE_CLIP(STRAFE_SIDEWAYS, STRAFE_SIDE_LEFT)].anim) },
    { 0, PLAYER_SNEAK_AHEAD_RIGHT_CLIP, offsetof(Player, sneakClips[STRAFE_CLIP(STRAFE_AHEAD, STRAFE_SIDE_RIGHT)].anim) },
    { 0, PLAYER_SNEAK_AHEAD_LEFT_CLIP, offsetof(Player, sneakClips[STRAFE_CLIP(STRAFE_AHEAD, STRAFE_SIDE_LEFT)].anim) },
    { 0, PLAYER_SNEAK_BACK_RIGHT_CLIP, offsetof(Player, sneakClips[STRAFE_CLIP(STRAFE_BACK, STRAFE_SIDE_RIGHT)].anim) },
    { 0, PLAYER_SNEAK_BACK_LEFT_CLIP, offsetof(Player, sneakClips[STRAFE_CLIP(STRAFE_BACK, STRAFE_SIDE_LEFT)].anim) },
    { 0, PLAYER_SNEAK_STILL_RIGHT_CLIP, offsetof(Player, sneakClips[STRAFE_CLIP(STRAFE_STILL, STRAFE_SIDE_RIGHT)].anim) },
    { 0, PLAYER_SNEAK_STILL_LEFT_CLIP, offsetof(Player, sneakClips[STRAFE_CLIP(STRAFE_STILL, STRAFE_SIDE_LEFT)].anim) },
    { 0, PLAYER_SNEAK_IDLE_CLIP, offsetof(Player, sneakIdleAnim) },
    { 0, PLAYER_SNEAK_END_LEFT_CLIP, offsetof(Player, sneakEndLeftAnim) },
    { 0, PLAYER_SNEAK_END_RIGHT_CLIP, offsetof(Player, sneakEndRightAnim) },
    { 0, PLAYER_SNEAK_REVERSED_SIDEWAYS_RIGHT_CLIP,
      offsetof(Player, sneakReversedClips[STRAFE_CLIP(STRAFE_SIDEWAYS, STRAFE_SIDE_RIGHT)].anim) },
    { 0, PLAYER_SNEAK_REVERSED_SIDEWAYS_LEFT_CLIP,
      offsetof(Player, sneakReversedClips[STRAFE_CLIP(STRAFE_SIDEWAYS, STRAFE_SIDE_LEFT)].anim) },
    { 0, PLAYER_SNEAK_REVERSED_AHEAD_RIGHT_CLIP,
      offsetof(Player, sneakReversedClips[STRAFE_CLIP(STRAFE_AHEAD, STRAFE_SIDE_RIGHT)].anim) },
    { 0, PLAYER_SNEAK_REVERSED_AHEAD_LEFT_CLIP,
      offsetof(Player, sneakReversedClips[STRAFE_CLIP(STRAFE_AHEAD, STRAFE_SIDE_LEFT)].anim) },
    { 0, PLAYER_SNEAK_REVERSED_BACK_RIGHT_CLIP,
      offsetof(Player, sneakReversedClips[STRAFE_CLIP(STRAFE_BACK, STRAFE_SIDE_RIGHT)].anim) },
    { 0, PLAYER_SNEAK_REVERSED_BACK_LEFT_CLIP,
      offsetof(Player, sneakReversedClips[STRAFE_CLIP(STRAFE_BACK, STRAFE_SIDE_LEFT)].anim) },
    { 0, PLAYER_SNEAK_REVERSED_STILL_RIGHT_CLIP,
      offsetof(Player, sneakReversedClips[STRAFE_CLIP(STRAFE_STILL, STRAFE_SIDE_RIGHT)].anim) },
    { 0, PLAYER_SNEAK_REVERSED_STILL_LEFT_CLIP,
      offsetof(Player, sneakReversedClips[STRAFE_CLIP(STRAFE_STILL, STRAFE_SIDE_LEFT)].anim) },
    { 0, PLAYER_SNEAK_REVERSED_IDLE_CLIP, offsetof(Player, sneakReversedIdleAnim) },
    { 0, PLAYER_SNEAK_REVERSED_END_LEFT_CLIP, offsetof(Player, sneakReversedEndLeftAnim) },
    { 0, PLAYER_SNEAK_REVERSED_END_RIGHT_CLIP, offsetof(Player, sneakReversedEndRightAnim) },
    { 0, PLAYER_BARREL_LEVEL_SLOW_CLIP,
      offsetof(Player, barrelClips[GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_SLOW)].anim) },
    { 0, PLAYER_BARREL_LEVEL_FAST_CLIP,
      offsetof(Player, barrelClips[GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_FAST)].anim) },
    { OBJECT_LINK_OPTIONAL, PLAYER_BARREL_UP_SLOW_CLIP,
      offsetof(Player, barrelClips[GAIT_CLIP(GAIT_SLOPE_UP, GAIT_SPEED_SLOW)].anim) },
    { OBJECT_LINK_OPTIONAL, PLAYER_BARREL_UP_FAST_CLIP,
      offsetof(Player, barrelClips[GAIT_CLIP(GAIT_SLOPE_UP, GAIT_SPEED_FAST)].anim) },
    { OBJECT_LINK_OPTIONAL, PLAYER_BARREL_DOWN_SLOW_CLIP,
      offsetof(Player, barrelClips[GAIT_CLIP(GAIT_SLOPE_DOWN, GAIT_SPEED_SLOW)].anim) },
    { OBJECT_LINK_OPTIONAL, PLAYER_BARREL_DOWN_FAST_CLIP,
      offsetof(Player, barrelClips[GAIT_CLIP(GAIT_SLOPE_DOWN, GAIT_SPEED_FAST)].anim) },
    { 0, PLAYER_BARREL_IDLE_CLIP, offsetof(Player, barrelIdleAnim) },
    { 0, PLAYER_BARREL_ENTER_CLIP, offsetof(Player, barrelEnterAnim) },
    { 0, PLAYER_BARREL_EXIT_CLIP, offsetof(Player, barrelExitAnim) },
    { OBJECT_LINK_OPTIONAL, PLAYER_RAIL_LEVEL_SLOW_CLIP,
      offsetof(Player, railClips[GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_SLOW)].anim) },
    { OBJECT_LINK_OPTIONAL, PLAYER_RAIL_LEVEL_FAST_CLIP,
      offsetof(Player, railClips[GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_FAST)].anim) },
    { OBJECT_LINK_OPTIONAL, PLAYER_RAIL_UP_SLOW_CLIP,
      offsetof(Player, railClips[GAIT_CLIP(GAIT_SLOPE_UP, GAIT_SPEED_SLOW)].anim) },
    { OBJECT_LINK_OPTIONAL, PLAYER_RAIL_UP_FAST_CLIP,
      offsetof(Player, railClips[GAIT_CLIP(GAIT_SLOPE_UP, GAIT_SPEED_FAST)].anim) },
    { OBJECT_LINK_OPTIONAL, PLAYER_RAIL_DOWN_SLOW_CLIP,
      offsetof(Player, railClips[GAIT_CLIP(GAIT_SLOPE_DOWN, GAIT_SPEED_SLOW)].anim) },
    { OBJECT_LINK_OPTIONAL, PLAYER_RAIL_DOWN_FAST_CLIP,
      offsetof(Player, railClips[GAIT_CLIP(GAIT_SLOPE_DOWN, GAIT_SPEED_FAST)].anim) },
    { OBJECT_LINK_OPTIONAL, PLAYER_REACH_IDLE_CLIP, offsetof(Player, reachIdleAnim) },
    { OBJECT_LINK_OPTIONAL, PLAYER_CANE_CLIMB_GRAB_CLIP, offsetof(Player, caneClimbGrabAnim) },
    { OBJECT_LINK_OPTIONAL, PLAYER_CANE_CLIMB_RELEASE_CLIP, offsetof(Player, caneClimbReleaseAnim) },
    { 0, PLAYER_JUMP_CLIP, offsetof(Player, jumpAnimDefault) },
    { 0, PLAYER_JUMP_RUNNING_CLIP, offsetof(Player, jumpAnimRunning) },
    { 0, PLAYER_JUMP_FROM_HOLD_CLIP, offsetof(Player, jumpAnimFromHold) },
    { 0, PLAYER_LEAP_CLIP, offsetof(Player, leapAnim) },
    { 0, PLAYER_DOUBLE_JUMP_CLIP, offsetof(Player, doubleJumpAnim) },
    { 0, PLAYER_SWING_TOWARD_CLIP, offsetof(Player, swingClips[SWING_CLIP_TOWARD].clip) },
    { 0, PLAYER_SWING_AWAY_CLIP, offsetof(Player, swingClips[SWING_CLIP_AWAY].clip) },
    { 0, PLAYER_SWING_IDLE_CLIP, offsetof(Player, swingClips[SWING_CLIP_IDLE].clip) },
    { 0, PLAYER_LEDGE_GRAB_CLIP, offsetof(Player, ledgeGrabAnim) },
    { OBJECT_LINK_OPTIONAL, PLAYER_CLIMB_GRAB_CLIP, offsetof(Player, climbGrabAnim) },
    { 0, PLAYER_CLIMB_IDLE_CLIP, offsetof(Player, climbIdleAnim) },
    { 0, PLAYER_CLIMB_TURN_CLIP, offsetof(Player, climbTurnAnim) },
    { 0, PLAYER_CLIMB_SLOW_CLIP, offsetof(Player, climbClips[0].anim) },
    { 0, PLAYER_CLIMB_FAST_CLIP, offsetof(Player, climbClips[1].anim) },
    { 0, PLAYER_AIM_GRID_ID, offsetof(Player, aimGrid) },
    { 0, PLAYER_FOREHAND_LOW_CLIP, offsetof(Player, forehandClips[CANE_SWING_LOW].clip) },
    { 0, PLAYER_FOREHAND_HIGH_CLIP, offsetof(Player, forehandClips[CANE_SWING_HIGH].clip) },
    { 0, PLAYER_BACKHAND_LOW_CLIP, offsetof(Player, backhandClips[CANE_SWING_LOW].clip) },
    { 0, PLAYER_BACKHAND_HIGH_CLIP, offsetof(Player, backhandClips[CANE_SWING_HIGH].clip) },
    { OBJECT_LINK_OPTIONAL, PLAYER_STANDING_FOREHAND_LOW_CLIP, offsetof(Player, standingForehandClips[CANE_SWING_LOW].clip) },
    { OBJECT_LINK_OPTIONAL, PLAYER_STANDING_FOREHAND_HIGH_CLIP, offsetof(Player, standingForehandClips[CANE_SWING_HIGH].clip) },
    { OBJECT_LINK_OPTIONAL, PLAYER_STANDING_BACKHAND_LOW_CLIP, offsetof(Player, standingBackhandClips[CANE_SWING_LOW].clip) },
    { OBJECT_LINK_OPTIONAL, PLAYER_STANDING_BACKHAND_HIGH_CLIP, offsetof(Player, standingBackhandClips[CANE_SWING_HIGH].clip) },
    { OBJECT_LINK_OPTIONAL, PLAYER_FOREHAND_RECOIL_CLIP, offsetof(Player, forehandRecoilAnim) },
    { OBJECT_LINK_OPTIONAL, PLAYER_BACKHAND_RECOIL_CLIP, offsetof(Player, backhandRecoilAnim) },
    { 0, PLAYER_DIVE_CLIP, offsetof(Player, diveAnim) },
    { 0, PLAYER_JUMP_ATTACK_CLIP, offsetof(Player, jumpAttackAnim) },
    { 0, PLAYER_DIVE_COLLECTION_CLIP, offsetof(Player, diveCollectionAnim) },
    { OBJECT_LINK_OPTIONAL, PLAYER_UNUSED_DIVE_CLIP, offsetof(Player, unusedDiveAnim) },
    { OBJECT_LINK_OPTIONAL, 0x108, offsetof(Player, unusedAttackAnim) },
    { OBJECT_LINK_OPTIONAL, PLAYER_ROLL_CLIP, offsetof(Player, rollAnim) },
    { 0, PLAYER_STAND_SHAPE_ID, offsetof(Player, stateShapes[PLAYER_STATE_STAND]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_RUN_SHAPE_ID, offsetof(Player, stateShapes[PLAYER_STATE_RUN]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_AIR_SHAPE_ID, offsetof(Player, stateShapes[PLAYER_STATE_AIR]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_CLIMB_SHAPE_ID, offsetof(Player, stateShapes[PLAYER_STATE_CLIMB]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_LEDGE_HANG_SHAPE_ID, offsetof(Player, stateShapes[PLAYER_STATE_LEDGE_HANG]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_SNEAK_SHAPE_ID,
      offsetof(Player, contextModeShapes[PLAYER_CONTEXT_MODE_SNEAK]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_SNEAK_REVERSED_SHAPE_ID,
      offsetof(Player, contextModeShapes[PLAYER_CONTEXT_MODE_SNEAK_REVERSED]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_BARREL_SHAPE_ID,
      offsetof(Player, contextModeShapes[PLAYER_CONTEXT_MODE_BARREL]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_INVISIBLE_SHAPE_ID,
      offsetof(Player, contextModeShapes[PLAYER_CONTEXT_MODE_INVISIBLE]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_REACH_SHAPE_ID,
      offsetof(Player, contextModeShapes[PLAYER_CONTEXT_MODE_REACH]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_HURT_RECOVER_SHAPE_ID, offsetof(Player, subStateShapes[PLAYER_SUBSTATE_HURT_RECOVER]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_HURT_SHOCKED_SHAPE_ID, offsetof(Player, subStateShapes[PLAYER_SUBSTATE_HURT_SHOCKED]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_HURT_BURNED_SHAPE_ID, offsetof(Player, subStateShapes[PLAYER_SUBSTATE_HURT_BURNED]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_WATER_SURVIVE_SHAPE_ID, offsetof(Player, subStateShapes[PLAYER_SUBSTATE_WATER_SURVIVE]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_SINK_SURVIVE_SHAPE_ID, offsetof(Player, subStateShapes[PLAYER_SUBSTATE_SINK_SURVIVE]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_PIT_SURVIVE_SHAPE_ID, offsetof(Player, subStateShapes[PLAYER_SUBSTATE_PIT_SURVIVE]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_KNOCKED_DOWN_SHAPE_ID, offsetof(Player, subStateShapes[PLAYER_SUBSTATE_KNOCKED_DOWN]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_KNOCKED_BACK_SHAPE_ID, offsetof(Player, subStateShapes[PLAYER_SUBSTATE_KNOCKED_BACK]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_DEATH_KNOCKED_SHAPE_ID, offsetof(Player, subStateShapes[PLAYER_SUBSTATE_DEATH_KNOCKED]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_DEATH_COLLAPSE_SHAPE_ID, offsetof(Player, subStateShapes[PLAYER_SUBSTATE_DEATH_COLLAPSE]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_DEATH_DROWN_SHAPE_ID, offsetof(Player, subStateShapes[PLAYER_SUBSTATE_DEATH_DROWN]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_DEATH_PIT_SHAPE_ID, offsetof(Player, subStateShapes[PLAYER_SUBSTATE_DEATH_PIT]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_DEATH_SINK_SHAPE_ID, offsetof(Player, subStateShapes[PLAYER_SUBSTATE_DEATH_SINK]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_CONTEXT_ENTER_SHAPE_ID, offsetof(Player, subStateShapes[PLAYER_SUBSTATE_CONTEXT_ENTER]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_ROLL_SHAPE_ID, offsetof(Player, stateShapes[PLAYER_STATE_ROLL]) },
    { 0, PLAYER_HURT_RECOVER_CLIP, offsetof(Player, subStateAnims[PLAYER_SUBSTATE_HURT_RECOVER]) },
    { 0, PLAYER_HURT_SHOCKED_CLIP, offsetof(Player, subStateAnims[PLAYER_SUBSTATE_HURT_SHOCKED]) },
    { 0, PLAYER_HURT_BURNED_CLIP, offsetof(Player, subStateAnims[PLAYER_SUBSTATE_HURT_BURNED]) },
    { 0, PLAYER_WATER_SURVIVE_CLIP, offsetof(Player, subStateAnims[PLAYER_SUBSTATE_WATER_SURVIVE]) },
    { 0, PLAYER_SINK_SURVIVE_CLIP, offsetof(Player, subStateAnims[PLAYER_SUBSTATE_SINK_SURVIVE]) },
    { 0, PLAYER_PIT_SURVIVE_CLIP, offsetof(Player, subStateAnims[PLAYER_SUBSTATE_PIT_SURVIVE]) },
    { 0, PLAYER_KNOCKED_DOWN_CLIP, offsetof(Player, subStateAnims[PLAYER_SUBSTATE_KNOCKED_DOWN]) },
    { 0, PLAYER_KNOCKED_BACK_CLIP, offsetof(Player, subStateAnims[PLAYER_SUBSTATE_KNOCKED_BACK]) },
    { 0, PLAYER_DEATH_KNOCKED_CLIP, offsetof(Player, subStateAnims[PLAYER_SUBSTATE_DEATH_KNOCKED]) },
    { 0, PLAYER_DEATH_COLLAPSE_CLIP, offsetof(Player, subStateAnims[PLAYER_SUBSTATE_DEATH_COLLAPSE]) },
    { 0, PLAYER_DEATH_DROWN_CLIP, offsetof(Player, subStateAnims[PLAYER_SUBSTATE_DEATH_DROWN]) },
    { 0, PLAYER_DEATH_PIT_CLIP, offsetof(Player, subStateAnims[PLAYER_SUBSTATE_DEATH_PIT]) },
    { 0, PLAYER_DEATH_SINK_CLIP, offsetof(Player, subStateAnims[PLAYER_SUBSTATE_DEATH_SINK]) },
    { OBJECT_LINK_OPTIONAL, KEY_COLLECTED_CLIP, offsetof(Player, subStateAnims[PLAYER_SUBSTATE_KEY_COLLECTED]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_KEY_EFFECT_CLIP, offsetof(Player, subStateAnims[PLAYER_SUBSTATE_KEY_EFFECT]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_KEY_UNLOCK_CLIP, offsetof(Player, subStateAnims[PLAYER_SUBSTATE_KEY_UNLOCK]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_BINOCUCOM_RAISE_CLIP, offsetof(Player, binocucomRaiseAnim) },
    { OBJECT_LINK_OPTIONAL, PLAYER_BINOCUCOM_LOWER_CLIP, offsetof(Player, binocucomLowerAnim) },
    { OBJECT_LINK_OPTIONAL, PLAYER_SHADOW_CASTER_ID, offsetof(Player, shadowCaster) },
    { OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START, TAIL_PART_1_ID, offsetof(Player, tailChain) },
    { OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START, MASK_TAIL_ID, offsetof(Player, maskTailChain) },
    { OBJECT_LINK_OPTIONAL, PLAYER_SPLASH_EMITTER0_ID, offsetof(Player, splashEmitters[0].emitter) },
    { OBJECT_LINK_OPTIONAL, PLAYER_SPLASH_EMITTER1_ID, offsetof(Player, splashEmitters[1].emitter) },
    { OBJECT_LINK_OPTIONAL, PLAYER_SPLASH_EMITTER2_ID, offsetof(Player, splashEmitters[2].emitter) },
    { OBJECT_LINK_OPTIONAL, PLAYER_SPLASH_EMITTER3_ID, offsetof(Player, splashEmitters[3].emitter) },
    { OBJECT_LINK_OPTIONAL, PLAYER_SPLASH_EMITTER4_ID, offsetof(Player, splashEmitters[4].emitter) },
    { OBJECT_LINK_OPTIONAL, PLAYER_SPLASH_EMITTER5_ID, offsetof(Player, splashEmitters[5].emitter) },
    { OBJECT_LINK_OPTIONAL, PLAYER_SPLASH_EMITTER6_ID, offsetof(Player, splashEmitters[6].emitter) },
    { OBJECT_LINK_OPTIONAL, PLAYER_SPLASH_EMITTER7_ID, offsetof(Player, splashEmitters[7].emitter) },
    { OBJECT_LINK_OPTIONAL, PLAYER_LANDING_EFFECT_ID, offsetof(Player, landingEffect) },
    { OBJECT_LINK_OPTIONAL, PLAYER_PERCH_LANDING_EFFECT_ID, offsetof(Player, perchLandingEffect) },
    { OBJECT_LINK_OPTIONAL, PLAYER_INVISIBILITY_EFFECT_ID, offsetof(Player, invisibilityObject) },
    { OBJECT_LINK_SEARCH_UNATTACHED, LOST_CHARM_ID, offsetof(Player, charmLossObject) },
    { OBJECT_LINK_OPTIONAL, PLAYER_RAIL_LEAN_RIGHT_CLIP, offsetof(Player, railLeanClips[RAIL_LEAN_RIGHT].clip) },
    { OBJECT_LINK_OPTIONAL, PLAYER_RAIL_LEAN_CENTER_CLIP, offsetof(Player, railLeanClips[RAIL_LEAN_CENTER].clip) },
    { OBJECT_LINK_OPTIONAL, PLAYER_RAIL_LEAN_LEFT_CLIP, offsetof(Player, railLeanClips[RAIL_LEAN_LEFT].clip) },
    { OBJECT_LINK_OPTIONAL, PLAYER_DECOY_CLIP, offsetof(Player, decoyAnim) },
    { OBJECT_LINK_OPTIONAL, PLAYER_STUN_CLIP, offsetof(Player, stunAnim) },
    { OBJECT_LINK_OPTIONAL, PLAYER_MINE_DROP_CLIP, offsetof(Player, mineDropAnim) },
    { OBJECT_LINK_OPTIONAL, PLAYER_MINE_DETONATE_CLIP, offsetof(Player, mineDetonateAnim) }
};
ObjectLink g_playerObjectLinks[] = {
    { OBJECT_LINK_NO_START, BODY_ID, offsetof(Player, bodyRoot) },
    { OBJECT_LINK_OPTIONAL, CHARM_DISPLAY0_ID, offsetof(Player, collector.charmDisplays[0]) },
    { OBJECT_LINK_OPTIONAL, CHARM_DISPLAY1_ID, offsetof(Player, collector.charmDisplays[1]) },
    { OBJECT_LINK_OPTIONAL, CHARM_DISPLAY2_ID, offsetof(Player, collector.charmDisplays[2]) },
    { OBJECT_LINK_NO_START, PLAYER_BODY_MESH_ID, offsetof(Player, bodyMeshes[0]) },
    { OBJECT_LINK_OPTIONAL, 0x62, offsetof(Player, bodyMeshes[1]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_BURNED_BODY_MESH_ID, offsetof(Player, bodyMeshes[2]) },
    { OBJECT_LINK_NO_START, CANE_ID, offsetof(Player, cane) },
    { OBJECT_LINK_NO_START, CANE_TIP_ID, offsetof(Player, caneTip) },
    { OBJECT_LINK_OPTIONAL, CLIMB_CANE_ID, offsetof(Player, climbCane) },
    { OBJECT_LINK_NO_START, CHARM_ANCHOR_ID, offsetof(Player, collector.charmAnchor) },
    { OBJECT_LINK_SEARCH_UNATTACHED, PLAYER_KEY_TRAIL_SOURCE0_ID, offsetof(Player, collector.trailSources[0]) },
    { OBJECT_LINK_SEARCH_UNATTACHED, PLAYER_KEY_TRAIL_SOURCE1_ID, offsetof(Player, collector.trailSources[1]) },
    { OBJECT_LINK_SEARCH_UNATTACHED, PLAYER_KEY_TRAIL_SOURCE2_ID, offsetof(Player, collector.trailSources[2]) },
    { OBJECT_LINK_OPTIONAL | OBJECT_LINK_SEARCH_UNATTACHED, KEY_COLLECTED_CAMERA_ZONE_ID,
      offsetof(Player, keyCollectedCameraZone) },
    { OBJECT_LINK_OPTIONAL | OBJECT_LINK_SEARCH_UNATTACHED, PLAYER_CANE_VOLUME_ID,
      offsetof(Player, attackVolumes[ATTACK_VOLUME_CANE]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_JUMP_ATTACK_VOLUME_ID,
      offsetof(Player, attackVolumes[ATTACK_VOLUME_JUMP_ATTACK]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_DIVE_VOLUME_ID,
      offsetof(Player, attackVolumes[ATTACK_VOLUME_DIVE]) },
    { OBJECT_LINK_OPTIONAL, PLAYER_DIVE_COLLECTION_VOLUME_ID,
      offsetof(Player, attackVolumes[ATTACK_VOLUME_DIVE_COLLECTION]) },
    { OBJECT_LINK_OPTIONAL | OBJECT_LINK_SEARCH_UNATTACHED, PLAYER_ELECTRIC_ROLL_VOLUME_ID,
      offsetof(Player, attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL]) },
    { OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START, HEAD_ID, offsetof(Player, headBone) },
    { OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START | OBJECT_LINK_SEARCH_UNATTACHED, HAT_WORN_ID,
      offsetof(Player, hatParts[PLAYER_HAT_WORN]) },
    { OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START | OBJECT_LINK_SEARCH_UNATTACHED, HAT_BURNED_ID,
      offsetof(Player, hatParts[PLAYER_HAT_BURNED]) },
    { OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START | OBJECT_LINK_SEARCH_UNATTACHED, HAT_HELD_ID,
      offsetof(Player, hatParts[PLAYER_HAT_HELD]) },
    { OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START | OBJECT_LINK_SEARCH_UNATTACHED, HAT_TOSSED_ID,
      offsetof(Player, hatParts[PLAYER_HAT_TOSSED]) },
    { OBJECT_LINK_OPTIONAL | OBJECT_LINK_SEARCH_UNATTACHED, MINE_ID, offsetof(Player, mine) },
    { OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START | OBJECT_LINK_SEARCH_UNATTACHED, DECOY_ID, offsetof(Player, decoy) }
};
FootstepCues g_runFootstepCues = { 0.0f, 0.5f, 0.5f, 0.5f };
FootstepCues g_strafeFootstepCues = { 0.0f, 0.25f, 0.45f, 0.45f };
FootstepCues g_climbFootstepCues = { 0.0f, 0.25f, 0.45f, 0.45f };
FootstepCues g_sneakFootstepCues = { 0.0f, 0.5f, 0.5f, 0.5f };
FootstepCues g_reversedSneakFootstepCues = { 0.0f, 0.5f, 0.5f, 0.5f };
Vec4 g_ledgeHandOffsetInitial = { 37.0f, 0.0f, 25.0f, 0.0f };
f32 g_playerGravityScale = 1.3f;
f32 g_playerMass = 238689.0f;
Vec4 g_caneTrailSpeedAlphaCurve = { -1.5f, 0.001f, 0.0f, 0.0f };
Vec4 g_caneTrailAgeAlphaCurve = { 1.0f, -4.0f, 0.0f, 0.0f };
RampProfile g_playerTiltRampProfile = { 10.0f, 0.0f, 0.5f, 50.0f };
RampProfile g_steeringRampProfileSlow = { 40.0f, 0.0f, 0.25f, 200.0f };
RampProfile g_steeringRampProfileFast = { 15.0f, 0.0f, 0.25f, 100.0f };
PaddedQuadratic g_steeringBlendBySpeedCurve = { { -0.2f, 0.002f, 0.0f } };
PaddedQuadratic g_steeringScaleByStickCurve = { { 0.2f, 0.0f, 0.8f } };
RampProfile g_rollEndTurnGain = { { 40.0f, 0.0f, 0.1f }, 0.0f };
SpringGains g_rollSpinGain = { { 0.0f, 2.5f, 0.0f, 0.0f } };
SpringGains g_keySceneStopGain = { { 0.0f, 5.0f, 0.0f, 0.0f } };
f32 g_hurtContactFriction = 1.0f;
f32 g_hurtContactBounce = 0.3f;
f32 g_standContactFriction = 1.5f;
f32 g_hurtContactLimitRate = 2.0f;
f32 g_hurtContactLimitScale[] = { 0.1f, 2.0f, 0.0f }; // only the first is used
f32 g_keyEffectScale = 0.876f;
s32 g_spinTargetRateDefault = 50;
s32 g_diveCollectionSpinRate = 100;
f32 g_motionLookaheadTime = 0.1f;
f32 g_bodySwayRange = 1000.0f;
f32 g_bodySwayOffset = 20.0f;
f32 g_bodySwayDrop = -7.5f;
f32 g_bodySwayHandScale = 0.5f;
PaddedQuadratic g_bodySwayCurve = { { 0.0f, 2.0f, -1.0f } };
Vec4 g_railWalkAttackBodyOffset = { -20.0f, 5.0f, -25.0f, 0.0f };
Vec4 g_railWalkAttackBodyAngles = { 0.0f, -0.6f, 0.5f, 0.0f };
Vec4 g_railSlideAttackBodyOffset = { -20.0f, 5.0f, -25.0f, 0.0f };
Vec4 g_railSlideAttackBodyAngles = { 0.0f, -0.6f, 0.5f, 0.0f };
Vec4 g_railWalkAttackBodyPivot = { 0.0f, 0.0f, -100.0f, 0.0f };
f32 g_railWalkAttackTiltScale = -0.5f;
f32 g_railWalkFootSpan = 100.0f;
RampProfile g_railLeanRamp = { 4.0f, 0.0f, 0.5f, 10.0f };
PaddedQuadratic g_bodySwayFootCurve = { { 0.0f, 0.5f, 0.0f } };
f32 g_footProbeTopOffset = 50.0f;
f32 g_footProbeBottomOffset = -50.0f;
RampProfileHead g_playerFadeScaleRamp = { 5.0f, 0.0f, 0.1f };
f32 g_invisibleOuterFadeScale = 0.35f;
f32 g_invisibleInnerFadeScale = 0.0f;
RampProfile g_spinStopRamp = { 50.0f, 0.0f, 0.25f, 0.0f };
s32 g_unusedCaneIds[] = { CANE_ID, CANE_TIP_ID }; // unused
f32 g_focusMaxOffset = 75.0f;
f32 g_focusMinOffset = -325.0f;
f32 g_cameraGroundHeightMaxOffset = -50.0f;
f32 g_cameraGroundHeightMinOffset = -350.0f;
f32 g_hookCameraGroundHeightOffset = -300.0f;
PaddedQuadratic g_standLookAheadCurve = { { 1.5f, -0.5f, 0.0f } };
RampProfile g_poseOffsetRamp = { 1500.0f, 0.0f, 0.5f, 0.0f };
RampProfile g_focusHeightRamp = { 4000.0f, 0.0f, 4.0f, 0.0f };
RampProfile g_sneakEndPushRamp = { 600.0f, 300.0f, 0.1f, 50.0f };
f32 g_hurtRecoverPressWindow[] = { 0.15f, 0.25f }; // only the first is used
RampProfileHead g_ledgeSlackRamp = { 1000.0f, 0.0f, 0.25f };
f32 g_uprightThreshold = 0.9f;
f32 g_rollEndSpinThreshold = 8.0f;
// For each hurt sub-state from PLAYER_SUBSTATE_HURT_RECOVER on, the one whose shape he takes when it
// has none of its own (SelectPlayerStateShape).
s32 g_hurtShapeFallbacks[] = {
    PLAYER_SUBSTATE_NONE,           // HURT_RECOVER
    PLAYER_SUBSTATE_HURT_RECOVER,   // HURT_SHOCKED
    PLAYER_SUBSTATE_HURT_RECOVER,   // HURT_BURNED
    PLAYER_SUBSTATE_HURT_RECOVER,   // WATER_SURVIVE
    PLAYER_SUBSTATE_NONE,           // SINK_SURVIVE
    PLAYER_SUBSTATE_HURT_RECOVER,   // PIT_SURVIVE
    PLAYER_SUBSTATE_HURT_RECOVER,   // KNOCKED_DOWN
    PLAYER_SUBSTATE_HURT_RECOVER,   // KNOCKED_BACK
    PLAYER_SUBSTATE_HURT_RECOVER,   // TOSSED_TO_SAFETY
    PLAYER_SUBSTATE_NONE,           // DEATH_KNOCKED
    PLAYER_SUBSTATE_DEATH_KNOCKED,  // DEATH_COLLAPSE
    PLAYER_SUBSTATE_DEATH_KNOCKED,  // DEATH_DROWN
    PLAYER_SUBSTATE_PIT_SURVIVE,    // DEATH_PIT
    PLAYER_SUBSTATE_SINK_SURVIVE,   // DEATH_SINK
};
Vec4 g_hurtTailGravity = { 0.0f, 0.0f, -750.0f, 0.0f };
Vec4 g_waterTailGravity = { 0.0f, 0.0f, 500.0f, 0.0f };
f32 g_railReverseFacingDot = -0.2f;
f32 g_leapSoundVolume = 1.0f;
f32 g_leapSoundPitch = 0.5f;
f32 g_jumpAttackStrikeDuration = 0.25f;
PaddedQuadratic g_knockedTurnCurve = { { -1.0f, 0.004f, 0.0f } };
f32 g_rollHeadingStartSpeed[] = { 150.0f, -0.75f }; // only the first is used
s32 g_freezeShockedAnimation = 0;   // for testing: holds the shocked and burned clips on their first frame

// Sets Sly up as he is made: in no state yet, with a gravity of his own that StartPlayer scales.
void InitPlayer(Player* self)
{
    InitCharacter(self);
    self->state = PLAYER_STATE_NONE;
    self->caneMode = PLAYER_CANE_MODE_NONE;
    self->subState = PLAYER_SUBSTATE_NONE;
    self->jumpKind = PLAYER_JUMP_KIND_NONE;
    self->footstepCues[FOOTSTEP_GAIT_RUN] = g_runFootstepCues;
    self->footstepCues[FOOTSTEP_GAIT_STRAFE] = g_strafeFootstepCues;
    self->footstepCues[FOOTSTEP_GAIT_CLIMB] = g_climbFootstepCues;
    self->footstepCues[FOOTSTEP_GAIT_SNEAK] = g_sneakFootstepCues;
    self->footstepCues[FOOTSTEP_GAIT_SNEAK_REVERSED] = g_reversedSneakFootstepCues;
    self->caneReachRadius = 15.0f;
    Vu0::Q(self->gravity) = Vu0::FromFloats(0.0f, 0.0f, -1750.0f);
    self->flags = (self->flags & ~PLACED_FLAG_GROUP_MODE_MASK) | PLACED_FLAG_GROUP_FORCE_ON;
    self->ledgeHandOffset = g_ledgeHandOffsetInitial;
    self->trailEnabled = 1;
    self->climbDrive = CLIMB_DRIVE_STICK;
    self->innerFadeScale = 1.0f;
    self->outerFadeScale = 1.0f;
    self->stunTime = -F32_MAX;
    self->pulseFadeDuration = 2.0f;
}

// Loads Sly from the level and makes him the current player (g_player).
void LoadPlayer(Player* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, ARRAY_COUNT(g_playerCharacterLinks), g_playerCharacterLinks);
    FindOrGroupTriggeredEffects(&self->unusedEffect, self);
    self->jumpPressTime = -1.0f;
    self->squarePressTime = -1.0f;
    g_player = self;
}

// The order of the pose sources on Sly's parts, the highest first (PoseSource::key).
enum PlayerPoseOrder {
    PLAYER_POSE_ORDER_BODY = 1,     // bodyPoseSource
    PLAYER_POSE_ORDER_BODY_SUM = 3, // bodySumPoseSource
    PLAYER_POSE_ORDER_HOOK = 5,     // hookHandPose, hookCanePose
    PLAYER_POSE_ORDER_FOOT = 7,     // leftFootOffset, rightFootOffset
};

// Marks an attack volume, if there is one, so that nothing collides with it.
static inline void MarkAttackVolume(Collider* volume)
{
    if (volume) {
        volume->colliderFlags |= COLLIDER_FLAG_PART_UNTOUCHABLE;
    }
}

// A pose source that holds an object where it was told to be (StoredPoseSource).
static inline StoredPoseSource* CreateStoredPoseSource(World* world, PlacedObject* object)
{
    return (StoredPoseSource*)CreatePoseSource(world, object, &g_storedPoseSourceMethods);
}

// Starts Sly once his level is loaded: builds his blends, his pose sources, the cane's trail and his
// camera zone, and stands him up.
void StartPlayer(Player* self)
{
    StartCharacter(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_playerObjectLinks), g_playerObjectLinks);
    CreateGaitBlend(self, self->runClips, &self->runBlend);
    CreatePlayerClimbBlend(self);
    CreateStrafeBlend(self, self->sneakClips, &self->sneakBlend);
    CreateStrafeBlend(self, self->sneakReversedClips, &self->sneakReversedBlend);
    CreateGaitBlend(self, self->barrelClips, &self->barrelBlend);
    CreateSwingBlend(self, self->swingClips, &self->swingBlend);
    CreateGaitBlend(self, self->railClips, &self->railBlend);
    self->collector.pickupReachObject = self;
    self->collector.keyAnimation = self->subStateAnims[PLAYER_SUBSTATE_KEY_COLLECTED];
    LayerSumPoseSource* sumSource = (LayerSumPoseSource*)CreatePoseSource(self->world, self->bodyRoot,
                                                                          &g_layerSumPoseSourceMethods);
    sumSource->positionMode = POSE_SOURCE_MODE_RAMP_HOLD;
    sumSource->rotationMode = POSE_SOURCE_MODE_RAMP_HOLD;
    sumSource->key = PLAYER_POSE_ORDER_BODY_SUM;
    sumSource->count = 2;
    InsertPoseSource(self->bodyRoot, sumSource);
    self->bodySumPoseSource = sumSource;
    AddOffsetPoseSource(self->bodyRoot, POSE_SOURCE_KEY_PART_OFFSET, &self->bodyOffset);
    AddOffsetPoseSource(self->leftHand, POSE_SOURCE_KEY_PART_OFFSET, &self->leftHandOffset);
    AddOffsetPoseSource(self->rightHand, POSE_SOURCE_KEY_PART_OFFSET, &self->rightHandOffset);
    AddOffsetPoseSource(self->leftFoot, PLAYER_POSE_ORDER_FOOT, &self->leftFootOffset);
    AddOffsetPoseSource(self->rightFoot, PLAYER_POSE_ORDER_FOOT, &self->rightFootOffset);
    self->bodyPoseSource = CreateStoredPoseSource(self->world, self->bodyRoot);
    self->bodyPoseSource->key = PLAYER_POSE_ORDER_BODY;
    InsertPoseSource(self->bodyRoot, self->bodyPoseSource);
    // The cane's trail reaches as far past its tip as the cane catches things.
    self->trail.target = self->cane;
    self->trail.material = FindMaterial(CANE_TRAIL_RECORD);
    self->trail.edgeAlphaScale = 0.5f;
    self->trail.speedAlphaCurve = g_caneTrailSpeedAlphaCurve;
    self->trail.ageAlphaCurve = g_caneTrailAgeAlphaCurve;
    self->trail.edgeCount = 2;
    TransformPointBetweenFrames(NULL, self->cane, &self->caneTip->worldPos, &self->trail.edgeOffsets[0]);
    f32 length = Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(self->trail.edgeOffsets[0])));
    Vu0::Q(self->trail.edgeOffsets[0]) = Vu0::MulX(Vu0::Q(self->trail.edgeOffsets[0]),
                                                   Vu0::Scalar((length + self->caneReachRadius) / length));
    BuildCombinedBlendAnimation(self, sizeof(BlendItemSlot), CANE_SWING_CLIP_COUNT, self->forehandClips, 0,
                                NULL, NULL, &self->forehandBlend);
    BuildCombinedBlendAnimation(self, sizeof(BlendItemSlot), CANE_SWING_CLIP_COUNT, self->backhandClips, 0,
                                NULL, NULL, &self->backhandBlend);
    BuildCombinedBlendAnimation(self, sizeof(BlendItemSlot), CANE_SWING_CLIP_COUNT, self->standingForehandClips,
                                0, NULL, NULL, &self->standingForehandBlend);
    BuildCombinedBlendAnimation(self, sizeof(BlendItemSlot), CANE_SWING_CLIP_COUNT, self->standingBackhandClips,
                                0, NULL, NULL, &self->standingBackhandBlend);
    if (self->shadowCaster) {
        self->shadowCaster->desc->addToParent(self->shadowCaster);
        BuildShadowPackets(self->shadowCaster, self->projector);
    }
    self->ownCameraZone = (CameraZone*)CreateObject(CLASS_CAMERA_ZONE, self->world, NULL, PLAYER_CAMERA_ZONE_ID, OBJECT_ID_NONE);
    ResetPlayerCameraZone(self);
    CreateStrafeBlend(self, self->strafeClips, &self->strafeBlend);
    ResolvePlayerRingAnchors(self);
    self->descriptor()->copyMeshesInFrame(self, self->stateShapes[PLAYER_STATE_STAND], 1);
    SetPlayerState(self, PLAYER_STATE_STAND, PLAYER_SUBSTATE_NONE);
    self->cameraGroundHeight = self->worldPos.z - PLAYER_FOOT_DEPTH;
    SetCharacterGravityScale(self, g_playerGravityScale);
    SetColliderMass(self, g_playerMass);
    MarkAttackVolume(self->attackVolumes[ATTACK_VOLUME_CANE]);
    MarkAttackVolume(self->attackVolumes[ATTACK_VOLUME_DIVE]);
    MarkAttackVolume(self->attackVolumes[ATTACK_VOLUME_JUMP_ATTACK]);
    MarkAttackVolume(self->attackVolumes[ATTACK_VOLUME_DIVE_COLLECTION]);
    Collider* volume = self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL];
    if (volume) {
        volume->colliderFlags |= COLLIDER_FLAG_PART_UNTOUCHABLE;
        // The electric roll's volume does not turn with the ball.
        if (!self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL]->linkRecord) {
            self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL]->linkRecord =
                (LinkRecord*)AllocateZeroedFrontMemory(sizeof(LinkRecord));
        }
        self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL]->linkRecord->flags |= LINK_FOLLOW_ROTATION;
        self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL]->linkRecord->followed = NULL;
    }
    if (!self->stateShapes[PLAYER_STATE_LEDGE_HANG]) {
        self->stateShapes[PLAYER_STATE_LEDGE_HANG] = self->stateShapes[PLAYER_STATE_AIR];
    }
    self->landingPoseSource = CreateStoredPoseSource(self->world, self);
    InsertPoseSource(self, self->landingPoseSource);
    self->hookHandPose = CreateStoredPoseSource(self->world, self->rightHand);
    self->hookHandPose->key = PLAYER_POSE_ORDER_HOOK;
    InsertPoseSource(self->rightHand, self->hookHandPose);
    self->hookCanePose = CreateStoredPoseSource(self->world, self->cane);
    self->hookCanePose->key = PLAYER_POSE_ORDER_HOOK;
    InsertPoseSource(self->cane, self->hookCanePose);
    self->flags &= ~PLACED_FLAG_AREA_CULL_MODE_MASK;
    self->flags &= ~PLACED_FLAG_FADE_CULL_MODE_MASK;
    BuildCombinedBlendAnimation(self, sizeof(BlendItemSlot), RAIL_LEAN_CLIP_COUNT, self->railLeanClips, 0, NULL,
                                NULL, &self->railLeanBlend);
    self->railLeanClips[RAIL_LEAN_CENTER].weight = 1.0f;
    if (self->railLeanBlend) {
        SetBlendItemWeights(self->railLeanBlend, sizeof(BlendItemSlot), RAIL_LEAN_CLIP_COUNT, self->railLeanClips);
    }
    if (self->tailChain) {
        self->tailChain->iterations = 2;
    }
}

// The angle between a matrix's z axis and up, with the axis it takes to turn one onto the other
// and, in out, the matrix turned by it: upright, its heading kept.
static inline f32 TiltRotationUpright(Mat3* out, Mat3* turn, const Mat3& m, const Vec4& up, Vec4* axis)
{
    const u128* rows = (const u128*)&m;
    f32 angle = ComputeAngleBetweenVectors(&m.r[2], &up, axis);
    BuildAxisAngleMatrix(axis, angle, turn);
    const u128* turnRows = (const u128*)turn;
    u128 turn0 = turnRows[0];
    u128 turn1 = turnRows[1];
    u128 turn2 = turnRows[2];
    Vec4 row0;
    Vec4 row1;
    Vec4 row2;
    Mat3 upright;
    Vu0::Set(row0, Vu0::RotateRows(turn0, turn1, turn2, rows[0]));
    upright.r[0] = row0;
    Vu0::Set(row1, Vu0::RotateRows(turn0, turn1, turn2, rows[1]));
    upright.r[1] = row1;
    u128 lastRow = Vu0::RotateRows(turn0, turn1, turn2, rows[2]);
    Vu0::Set(upright.r[2], lastRow);
    Vu0::Set(row2, lastRow);
    *out = upright;
    return angle;
}

// Keeps Sly upright and turns him to his heading, about the point he stands on. Running, he turns
// slower the faster he goes, and slower on a light push of the stick.
void ApplyPlayerDefaultSteering(Player* self)
{
    Vec4 tiltAxis;
    Vec4 headingAxis;
    Vec4 tiltSpin;
    Vec4 otherSpin;
    Vec4 spin;
    Vec4 torque;
    Mat3 turn;
    Mat3 upright;
    RampProfile profile;
    f32 tiltSpeed;
    f32 headingSpeed;
    if (self->state == PLAYER_STATE_RUN) {
        f32 groundSpeed = Vu0::ToFpuFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(self->velocity), Vu0::Q(self->velocity))));
        f32 blend = g_unitRange.Limit(g_steeringBlendBySpeedCurve.Eval(groundSpeed));
        profile.ramp.maxSpeed = Lerp(blend, g_steeringRampProfileSlow.ramp.maxSpeed, g_steeringRampProfileFast.ramp.maxSpeed);
        profile.ramp.endSpeed = Lerp(blend, g_steeringRampProfileSlow.ramp.endSpeed, g_steeringRampProfileFast.ramp.endSpeed);
        profile.ramp.rampTime = Lerp(blend, g_steeringRampProfileSlow.ramp.rampTime, g_steeringRampProfileFast.ramp.rampTime);
        profile.maxAccel = Lerp(blend, g_steeringRampProfileSlow.maxAccel, g_steeringRampProfileFast.maxAccel);
        blend = g_unitRange.Limit(g_steeringScaleByStickCurve.Eval(self->stickLevel));
        profile.ramp.maxSpeed *= blend;
        profile.ramp.endSpeed *= blend;
    } else {
        profile = g_steeringRampProfileSlow;
    }
    // How far he is off upright, and then off his heading.
    Mat3* goal = &self->headingMatrix;
    f32 tilt = TiltRotationUpright(&upright, &turn, self->rot, goal->r[2], &tiltAxis);
    f32 heading = ComputeAngleBetweenVectors(&upright.r[0], &goal->r[0], &headingAxis);
    u128 up = Vu0::Q(goal->r[2]);
    if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(headingAxis), up)) < 0.0f) {
        heading = -heading;
    }
    Vu0::Q(headingAxis) = up;
    // The spin that takes him there, reached in this step.
    f32 tiltRate = SplitVectorAlongAxis(&self->spin, &tiltAxis, &tiltSpin, &otherSpin);
    f32 headingRate = Vu0::ToFloat(Vu0::Dot(Vu0::Q(otherSpin), Vu0::Q(headingAxis)));
    ApproachValueLimitingAcceleration(0.0f, tiltRate, tilt, g_gameClock.dt, &g_playerTiltRampProfile, &tiltSpeed);
    ApproachValueLimitingAcceleration(0.0f, headingRate, heading, g_gameClock.dt, &profile, &headingSpeed);
    f32 dt = g_gameClock.dt;
    Vu0::Q(spin) = Vu0::MulXSum(Vu0::Q(tiltAxis), Vu0::LoadScalar(tiltSpeed), Vu0::Q(headingAxis), Vu0::LoadScalar(headingSpeed));
    Vu0::Q(torque) = Vu0::MulXSum(Vu0::Q(spin), Vu0::Scalar(1.0f / dt), Vu0::Q(self->spin), Vu0::Scalar(-1.0f / dt));
    AddColliderTorque(self, &torque);
    // The forces that keep the pivot still while he turns about it.
    Vec4* pivot;
    if (self->groundContact) {
        pivot = &self->groundContactPoint;
    } else {
        pivot = self->probeVertex;
    }
    Vec4 arm;
    Vec4 force;
    Vec4 armVelocity;
    Vu0::Q(arm) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(*pivot));
    Vu0::Q(force) = Vu0::Cross(Vu0::Q(self->spinAcceleration), Vu0::Q(arm));
    AddColliderForce(self, &force);
    Vu0::Q(armVelocity) = Vu0::Cross(Vu0::Q(self->spin), Vu0::Q(arm));
    Vu0::Q(force) = Vu0::Cross(Vu0::Q(self->spin), Vu0::Q(armVelocity));
    AddColliderForce(self, &force);
}

// Sly's physics step: each state steers him its own way, the others as ApplyPlayerDefaultSteering
// does.
void StepPlayer(Player* self, f32 dt)
{
    StepCollider(self, dt);
    switch (self->state) {
    case PLAYER_STATE_AIR:
        StepPlayerInAir(self);
        break;
    case PLAYER_STATE_SWING:
        StepPlayerOnHook(self);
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
        case PLAYER_SUBSTATE_ROLL_END: {
            Mat3 upright;
            BuildAxisAngleMatrix(&g_unitZVector, self->heading, &upright);
            TurnColliderTowardRotation(self, g_gameClock.dt, &upright, &g_rollEndTurnGain.ramp);
            break;
        }
        case PLAYER_SUBSTATE_ROLL_AIRBORNE:
        case PLAYER_SUBSTATE_ROLL: {
            // The spin of a ball rolling along the heading at the speed the stick asks for.
            Vec4 spin;
            SpringGains gain;
            ComputePolarOffset(&spin, self->heading + HALF_PI, self->stickLevel * g_rollSpeed / self->sphereRadius, 0.0f);
            StoreScaledQuadword(&gain, self->stickLevel, &g_rollSpinGain);
            SteerColliderTowardRotation(self, NULL, NULL, &spin, gain.gains, dt);
            break;
        }
        }
        break;
    case PLAYER_STATE_KEY_SCENE:
        // He floats in place after a quarter second.
        if (g_gameClock.time - self->stateStartTime > 0.25f) {
            Vec4 force;
            Vec4 minusOne;
            Vu0::Q(minusOne) = Vu0::FromFloat(-1.0f);
            Vu0::Q(force) = Vu0::MulX(Vu0::Q(self->gravity), Vu0::Q(minusOne));
            AddColliderForce(self, &force);
            SteerColliderTowardPosition(self, NULL, NULL, &g_zeroVector, g_keySceneStopGain.gains, dt);
            TurnColliderTowardRotation(self, g_gameClock.dt, &self->headingMatrix, &self->turnRamp);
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

// Sets the friction and bounce of a contact of Sly's.
void ComputePlayerContactMaterial(Player* self, BodyContact* contact, s32 side)
{
    if (self->state == PLAYER_STATE_ROLL) {
        contact->friction = g_rollContactFriction;
        contact->bounce = g_rollContactBounce;
    } else if (self->state == PLAYER_STATE_CLIMB) {
        contact->friction = 0.0f;
        contact->bounce = 0.0f;
    } else if (self->descriptor()->isGroundContact(self, contact, side)) {
        if (self->state == PLAYER_STATE_CONTEXT && self->contextMode == PLAYER_CONTEXT_MODE_RAIL && self->rail->slides) {
            contact->friction = 0.0f;
            contact->bounce = 0.0f;
        } else {
            contact->friction = g_standContactFriction;
            contact->bounce = 0.0f;
        }
    } else if (self->state == PLAYER_STATE_HURT) {
        if (self->subState == PLAYER_SUBSTATE_SINK_SURVIVE || self->subState == PLAYER_SUBSTATE_DEATH_SINK) {
            contact->friction = g_hurtContactFriction;
            contact->bounce = 0.0f;
        } else {
            contact->friction = g_hurtContactFriction;
            contact->bounce = g_hurtContactBounce;
        }
    } else {
        contact->friction = 0.0f;
        contact->bounce = 0.0f;
    }
    // His weight is scaled with his gravity; his grip on the ground is not to be.
    contact->friction /= self->gravityScale;
}

// Bounds the friction of a hurt Sly's contacts by his weight, so that he slides; otherwise a
// contact is limited like any collider's.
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

// Makes the changes that waited for this frame (PlayerPendingFlag).
void ApplyPendingPlayerStateRequest(Player* self)
{
    if (!self->pendingFlags) {
        return;
    }
    if (self->pendingFlags & PLAYER_PENDING_JUMP_KIND) {
        self->pendingFlags &= ~PLAYER_PENDING_JUMP_KIND;
        self->jumpKind = self->pendingJumpKind;
    }
    if (self->pendingFlags & PLAYER_PENDING_STATE) {
        SetPlayerState(self, self->pendingState, self->pendingSubState);
    }
    if (self->pendingFlags & PLAYER_PENDING_CANE_MODE) {
        SetPlayerCaneMode(self, self->pendingCaneMode);
    }
    if (self->pendingFlags & PLAYER_PENDING_HURT_CALLBACK) {
        RunPlayerHurtCallback(self);
    }
}

// Drops the contacts of the last step, then pins Sly to what he holds: a climbable, a spire or a
// rail, or a ledge.
void ReleasePlayerContacts(Player* self)
{
    FreePooledContactChain(self->world, self->extraContacts);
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
        Mat3 facing;
        Vec4 minusOne;
        TransformPointBetweenFrames(self->ledgeCollider, NULL, &self->ledgeLocalPoint, &pos);
        Vu0::Q(minusOne) = Vu0::FromFloat(-1.0f);
        Vu0::Q(facing.r[0]) = Vu0::MulX(Vu0::Q(self->ledgeFacing), Vu0::Q(minusOne));
        Vu0::Q(pos) = Vu0::Add(Vu0::Q(pos), Vu0::Q(self->ledgeSlack));
        BuildPerpendicularPair(&facing.r[0], &facing.r[1], &g_unitZVector, &g_unitZVector);
        Vu0::Q(pos) = Vu0::Sub(Vu0::Q(pos), Vu0::Rotate(facing, Vu0::Q(self->ledgeHandOffset)));
        AddPlayerObjectContacts(self, PLAYER_CONTACT_HOLD_ALL, self->ledgeCollider, &pos, NULL, &self->worldPos);
        break;
    }
    }
}

// Whether Sly stands on a contact. Rolling, he stands on any part of a mesh under the ball.
s32 IsPlayerGroundContact(Player* self, BodyContact* contact, s32 side)
{
    if (self->state != PLAYER_STATE_ROLL) {
        return IsCharacterGroundContact(self, contact, side);
    }
    if (contact->normal.z * g_contactSideSigns[side] < FLOOR_MIN_NORMAL_Z) {
        return 0;
    }
    switch (contact->kind) {
    case CONTACT_KIND_SPHERE_VERTEX:
    case CONTACT_KIND_SPHERE_EDGE:
    case CONTACT_KIND_SPHERE_FACE:
        return side == 0;
    }
    return 0;
}

// Adds to one end of a contact the motion Sly means to have there: hurt, his lowest point slides
// along with headingVelocity; in the other states but the roll, the ground carries him as it does
// any walking character, and a contact on his side does not feel him turn.
void ResolvePlayerContact(Player* self, BodyContact* contact, s32 side)
{
    ContactEnd* end = &contact->end[side];
    if (self->state == PLAYER_STATE_HURT) {
        if (contact->kind == CONTACT_KIND_VERTEX_FACE && side == 0 && contact->featureEnd0.vertex == self->lowestVertex) {
            Vec4 slide;
            u128 motion = Vu0::Rotate(self->headingMatrix, Vu0::Q(self->headingVelocity));
            Vu0::Q(slide) = Vu0::Sub(motion, Vu0::MulX(Vu0::Q(contact->normal), Vu0::Dot(motion, Vu0::Q(contact->normal))));
            Vu0::Q(contact->end[0].velocity) = Vu0::Add(Vu0::Q(contact->end[0].velocity), Vu0::Q(slide));
        }
    } else if (self->state != PLAYER_STATE_ROLL) {
        if (self->descriptor()->isGroundContact(self, contact, side)) {
            ResolveCharacterGroundContact(self, contact, side);
        } else if (end->part == self) {
            Vu0::Q(end->velocity) = Vu0::Sub(Vu0::Q(end->velocity),
                                             Vu0::Cross(Vu0::Q(self->spin),
                                                        Vu0::Sub(Vu0::Q(end->point), Vu0::Q(self->worldPos))));
        }
    }
}

// What Sly's own clips and what he touches tell him: a clip's end moves him on to the state or cane
// mode after it, its markers drive his motion, his cane's spin, the camera, the key scene and the
// combo; a liquid volume takes him in or lets him out; and he falls when what he holds goes away.
void HandlePlayerNotification(Player* self, s32 kind, void* arg)
{
    HandleControllableNotification(self, kind, arg);
    switch (kind) {
    case OBJECT_NOTIFY_ANIMATION_ENDED:
        if (arg == self->caneAnimPlayer) {
            self->pendingFlags |= PLAYER_PENDING_CANE_MODE;
            if (self->caneMode == PLAYER_CANE_MODE_CLIMB_GRAB) {
                self->pendingCaneMode = PLAYER_CANE_MODE_CLIMB;
            } else {
                self->pendingCaneMode = PLAYER_CANE_MODE_NONE;
            }
        } else if (arg == self->stateAnimPlayer) {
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
                // fall through
            case PLAYER_STATE_KEY_SCENE:
            case PLAYER_STATE_DIVE:
            case PLAYER_STATE_DECOY:
            case PLAYER_STATE_STUN:
            case PLAYER_STATE_MINE:
                self->pendingState = PLAYER_STATE_STAND;
                self->pendingSubState = PLAYER_SUBSTATE_NONE;
                self->pendingFlags |= PLAYER_PENDING_STATE;
                break;
            case PLAYER_STATE_HURT:
                self->pendingFlags |= PLAYER_PENDING_HURT_CALLBACK;
                break;
            }
        }
        break;
    case OBJECT_NOTIFY_ANIMATION_LOOPED:
        if (arg == self->stateAnimPlayer) {
            switch (self->state) {
            case PLAYER_STATE_STRAFE:
            case PLAYER_STATE_CONTEXT:
                self->strafeSide = STRAFE_SIDE_NONE;
                break;
            }
        }
        break;
    case OBJECT_NOTIFY_ANIMATION_MARKER: {
        ObjectNotice* notice = (ObjectNotice*)arg;
        AnimationPlayer* animPlayer = notice->player;
        if (animPlayer != self->stateAnimPlayer && animPlayer != self->caneAnimPlayer
            && (!self->stateWalker || animPlayer != self->stateWalker->animationPlayer)) {
            break;
        }
        switch (notice->code) {
        case ANIMATION_MARKER_ROOT_MOTION: {
            Vec4 velocity;
            AnimationTrack* track = animPlayer->anim->rootMotionTrack;
            if (!track) {
                break;
            }
            PositionCurve* curve = track->pos;
            curve->vt->evaluate(curve, self, animPlayer->time, animPlayer->speed, 0, NULL, &velocity);
            Vu0::Q(velocity) = Vu0::Rotate(self->headingMatrix, Vu0::Q(velocity));
            self->descriptor()->setVelocity(self, &velocity);
            if (animPlayer == self->stateAnimPlayer) {
                Vec4 minusOne;
                Vu0::Q(minusOne) = Vu0::FromFloat(-1.0f);
                Vu0::Q(self->headingVelocity) = Vu0::MulX(Vu0::Q(velocity), Vu0::Q(minusOne));
            }
            break;
        }
        case ANIMATION_MARKER_SPIN_START:
            if (self->subState == PLAYER_SUBSTATE_DIVE_COLLECTION) {
                self->spinTargetRate = g_diveCollectionSpinRate;
            } else {
                self->spinTargetRate = g_spinTargetRateDefault;
            }
            break;
        case ANIMATION_MARKER_SPIN_STOP:
            self->spinTargetRate = 0.0f;
            break;
        case ANIMATION_MARKER_HOLD_FOCUS:
            self->holdFocus = 1;
            break;
        case ANIMATION_MARKER_RELEASE_FOCUS:
            Vu0::Q(self->poseOffset) = Vu0::Sub(Vu0::Q(self->focusPoint), Vu0::Q(self->pos));
            self->holdFocus = 0;
            self->poseOffset.z = 0.0f;
            break;
        case ANIMATION_MARKER_KEYS_FLY_OUT: {
            // A key flies from Sly to each padlock that it opens.
            f32 timeLeft = GetAnimationMarkerTime(self->stateAnimPlayer->anim, ANIMATION_MARKER_KEYS_OPEN) - notice->time;
            self->collector.keyInFlightCount = 0;
            s32 keyCount = MinInt(self->keyLock->padlockCount, g_currentEpisode->keysFound);
            for (s32 i = 0; i < keyCount; i++) {
                Padlock* padlock = self->keyLock->padlocks[i];
                Effect* keyEffect = CreateEffect(EFFECT_KIND_KEY_FLIGHT, NULL);
                self->collector.keysInFlight[self->collector.keyInFlightCount++] = keyEffect;
                if (keyEffect) {
                    keyEffect->vt->init(keyEffect, &self->collector.trailSources[0]->worldPos, g_keyEffectScale, NULL);
                    AddEffectListener(keyEffect, self);
                    PlacedObject* target = padlock->keyTarget;
                    f32 distance =
                        Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(target->worldPos),
                                                          Vu0::Q(self->collector.trailSources[0]->worldPos))));
                    keyEffect->object = target;
                    distance = MaxF(KEY_EFFECT_MIN_DISTANCE, distance);
                    keyEffect->life = MinF(timeLeft, distance * (1.0f / KEY_EFFECT_OUT_SPEED));
                    keyEffect->acceleration = g_currentWorld->gravity;
                    keyEffect->source = self->collector.trailSources[0];
                }
            }
            break;
        }
        case ANIMATION_MARKER_KEYS_OPEN: {
            // Each padlock with a key opens; the lock does only when every key is found, for good.
            s32 i;
#ifdef VERSION_EU
            s32 allFound = g_currentEpisode->keysFound >= self->keyLock->padlockCount && !g_memoryChecksumFailed;
            for (i = 0; i < self->keyLock->padlockCount; i++) {
                Padlock* padlock = self->keyLock->padlocks[i];
                if (i < g_currentEpisode->keysFound) {
                    if (allFound) {
                        SetStateWalkerTarget(padlock->walker, KEY_LOCK_OPEN_ALL);
                    } else {
                        SetStateWalkerTarget(padlock->walker, KEY_LOCK_OPEN_SOME);
                    }
                } else {
                    SetStateWalkerTarget(padlock->walker, KEY_LOCK_MISSING);
                }
            }
            if (allFound) {
                SetStateWalkerTarget(self->keyLock->walker, KEY_LOCK_OPEN_ALL);
                g_currentEpisode->flags |= self->keyLock->episodeFlag;
            } else {
                SetStateWalkerTarget(self->keyLock->walker, KEY_LOCK_OPEN_SOME);
            }
#else
            for (i = 0; i < self->keyLock->padlockCount; i++) {
                Padlock* padlock = self->keyLock->padlocks[i];
                if (i < g_currentEpisode->keysFound) {
                    if (g_currentEpisode->keysFound >= self->keyLock->padlockCount) {
                        SetStateWalkerTarget(padlock->walker, KEY_LOCK_OPEN_ALL);
                    } else {
                        SetStateWalkerTarget(padlock->walker, KEY_LOCK_OPEN_SOME);
                    }
                } else {
                    SetStateWalkerTarget(padlock->walker, KEY_LOCK_MISSING);
                }
            }
            if (g_currentEpisode->keysFound >= self->keyLock->padlockCount) {
                SetStateWalkerTarget(self->keyLock->walker, KEY_LOCK_OPEN_ALL);
                g_currentEpisode->flags |= self->keyLock->episodeFlag;
            } else {
                SetStateWalkerTarget(self->keyLock->walker, KEY_LOCK_OPEN_SOME);
            }
#endif
            // The keys fly back to Sly, all to arrive at the same time.
            AnimEvent* returnEnd = FindAnimationMarkerEvent(self->stateAnimPlayer->anim, ANIMATION_MARKER_KEYS_RETURN_END);
            if (!returnEnd) {
                break;
            }
            f32 timeLeft = returnEnd->time.f - self->stateAnimPlayer->time;
            self->collector.keyInFlightCount = 0;
            s32 keyCount = MinInt(self->keyLock->padlockCount, g_currentEpisode->keysFound);
            for (i = 0; i < keyCount; i++) {
                Padlock* padlock = self->keyLock->padlocks[i];
                Effect* keyEffect = CreateEffect(EFFECT_KIND_KEY_FLIGHT, NULL);
                self->collector.keysInFlight[self->collector.keyInFlightCount++] = keyEffect;
                if (keyEffect) {
                    f32 minDistance = KEY_EFFECT_MIN_DISTANCE;
                    keyEffect->vt->init(keyEffect, &padlock->keyTarget->worldPos, 1.0f / g_keyEffectScale, NULL);
                    AddEffectListener(keyEffect, self);
                    f32 distance =
                        Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(padlock->keyTarget->worldPos),
                                                          Vu0::Q(self->collector.trailSources[0]->worldPos))));
                    keyEffect->object = self->collector.trailSources[0];
                    distance = MaxF(minDistance, distance);
                    f32 life = MinF(timeLeft, distance * (1.0f / KEY_EFFECT_BACK_SPEED));
                    keyEffect->life = life;
                    keyEffect->acceleration = g_currentWorld->gravity;
                    keyEffect->source = padlock->keyTarget;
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
            self->pendingFlags |= PLAYER_PENDING_HURT_CALLBACK;
            break;
        case ANIMATION_MARKER_NEXT_ATTACK:
            self->nextAttackAllowed = 1;
            break;
        }
        break;
    }
    case OBJECT_NOTIFY_CONTACT_BEGAN: {
        ObjectNotice* notice = (ObjectNotice*)arg;
        if (notice->object == self) {
            self->liquidVolume = (LiquidVolume*)notice->source;
            for (u32 i = 0; i < PLAYER_SPLASH_EMITTER_COUNT; i++) {
                self->splashEmitters[i].time = 0.0f;
            }
        }
        break;
    }
    case OBJECT_NOTIFY_CONTACT_ENDED: {
        ObjectNotice* notice = (ObjectNotice*)arg;
        if (notice->object == self && notice->source == (Collider*)self->liquidVolume) {
            self->liquidVolume = NULL;
        }
        break;
    }
    case OBJECT_NOTIFY_DETACHED:
        switch (self->state) {
        case PLAYER_STATE_SWING:
            if (self->swingHook == arg) {
                DropPlayerFromHold(self);
            }
            break;
        case PLAYER_STATE_CLIMB:
            if (self->climbable == arg) {
                DropPlayerFromHold(self);
            }
            break;
        case PLAYER_STATE_CONTEXT:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_SPIRE:
                if (self->spire == arg) {
                    DropPlayerFromHold(self);
                }
                break;
            case PLAYER_CONTEXT_MODE_RAIL:
                if (self->rail == arg) {
                    DropPlayerFromHold(self);
                }
                break;
            }
            break;
        }
        break;
    }
}

// Turns Sly's heading to the aim spot or the climbable he aims at. Returns 0 when there is neither.
s32 AimPlayerAtTarget(Player* self)
{
    Vec4 pos;
    Vec4 delta;
    Vec4 curveDelta;
    f32 y;
    f32 x;
    if (self->aimTarget) {
        GetObjectWorldPosition(self->aimTarget, &pos);
        Vu0::Q(delta) = Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->worldPos));
        y = delta.y;
        x = delta.x;
    } else if (self->climbable) {
        PathCurve* curve = self->climbable->curve;
        if (curve->vt->sampleAtLength) {
            curve->vt->sampleAtLength(curve, self->climbGrabPos, &pos, NULL);
        }
        TransformPointBetweenFrames(self->climbable->parent, NULL, &pos, &delta);
        Vu0::Q(curveDelta) = Vu0::Sub(Vu0::Q(delta), Vu0::Q(self->worldPos));
        y = curveDelta.y;
        x = curveDelta.x;
    } else {
        return 0;
    }
    self->heading = ArctangentOfRatio(y, x);
    return 1;
}

// The direction in the world of a curve at a length along it.
static inline void SampleCurveDirection(PathCurve* curve, PlacedObject* frame, f32 length, Vec4* dir)
{
    if (curve->vt->sampleAtLength) {
        curve->vt->sampleAtLength(curve, length, NULL, dir);
    }
    TransformDirectionBetweenFrames(frame, NULL, dir, dir);
}

// Poses Sly's body over his clips. A cane attack on a rail holds it in a pose of its own. While he
// stands on something that moves, his body and hands sway with its acceleration, and while he slides
// along a rail he leans into its turns.
void PosePlayerBody(Player* self)
{
    s32 mode;
    if (self->state == PLAYER_STATE_CONTEXT
        && self->contextMode == PLAYER_CONTEXT_MODE_RAIL && self->subState == PLAYER_SUBSTATE_CONTEXT_IDLE
        && (self->caneMode == PLAYER_CANE_MODE_FOREHAND || self->caneMode == PLAYER_CANE_MODE_BACKHAND)) {
        const Vec4* angles;
        mode = POSE_SOURCE_MODE_SNAP;
        if (self->rail->slides) {
            self->bodyPoseSource->pos = g_railSlideAttackBodyOffset;
            angles = &g_railSlideAttackBodyAngles;
        } else {
            // Tilted with the slope between his feet.
            Vec4 footDelta;
            Mat3 tilt;
            Vu0::Q(footDelta) = Vu0::Sub(Vu0::Q(self->leftFootOffset->pos), Vu0::Q(self->rightFootOffset->pos));
            f32 angle = g_railWalkAttackTiltScale * ArctangentOfRatio(footDelta.z, g_railWalkFootSpan);
            BuildAxisAngleMatrix(&g_unitYVector, angle, &tilt);
            Vu0::Q(self->bodyPoseSource->pos) =
                Vu0::Add(Vu0::Q(g_railWalkAttackBodyPivot),
                         Vu0::Rotate(tilt, Vu0::Sub(Vu0::Q(g_railWalkAttackBodyOffset),
                                                    Vu0::Q(g_railWalkAttackBodyPivot))));
            angles = &g_railWalkAttackBodyAngles;
        }
        BuildEulerRotationMatrix(angles, &self->bodyPoseSource->rot);
    } else {
        mode = POSE_SOURCE_MODE_UNSET;
    }
    StoredPoseSource* pose = self->bodyPoseSource;
    if (pose->positionMode != mode) {
        pose->rotationMode = mode;
        s32 rotationMode = self->bodyPoseSource->rotationMode;
        pose->positionMode = rotationMode;
        self->bodyRoot->descriptor()->chooseActivePoseSources(self->bodyRoot);
    }
    Vec4 turnDelta;
    Vec4 pos;
    Vec4 vel;
    Vec4 along;
    Vec4 side;
    Vec4 work;
    Vec4 push;
    turnDelta = g_zeroVector;
    PlacedObject* frame = NULL;
    Vec4* contactPoint = NULL;
    if (!self->bodyOffset || self->bodyOffset->positionMode == POSE_SOURCE_MODE_UNSET) {
        return;
    }
    switch (self->state) {
    case PLAYER_STATE_STAND:
        if (self->groundContact) {
            frame = self->groundContactPart;
            contactPoint = &self->groundContactPoint;
        }
        break;
    case PLAYER_STATE_CONTEXT:
        if (self->subState == PLAYER_SUBSTATE_CONTEXT_IDLE) {
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_SPIRE:
                frame = self->spire->parent;
                ConvertPositionToWorld(self->spire, &pos);
                contactPoint = &pos;
                break;
            case PLAYER_CONTEXT_MODE_RAIL: {
                PathCurve* curve = self->rail->curve;
                frame = self->rail->parent;
                if (curve->vt->sampleAtTime) {
                    curve->vt->sampleAtTime(curve, self->railTime, &pos, &vel);
                }
                TransformPointBetweenFrames(frame, NULL, &pos, &pos);
                contactPoint = &pos;
                if (self->rail->slides) {
                    // How the rail turns his velocity in the time ahead.
                    Vu0::Q(vel) = Vu0::DivX(Vu0::Q(vel), Vu0::Length(Vu0::Q(vel)));
                    f32 speed = Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->velocity), Vu0::Q(vel)));
                    Vu0::Q(work) = Vu0::FromFloat(speed);
                    Vu0::Q(along) = Vu0::MulX(Vu0::Q(vel), Vu0::Q(work));
                    f32 ahead = self->railDistance + speed * g_motionLookaheadTime;
                    f32 end = curve->vt->endLength(curve);
                    if (curve->wrap) {
                        ahead = WrapModulo(ahead, end);
                    } else {
                        ahead = ClampBetween(ahead, curve->lengths[0], end);
                    }
                    SampleCurveDirection(curve, frame, ahead, &vel);
                    Vu0::Set(work, Vu0::FromFloat(speed));
                    Vu0::Q(side) = Vu0::MulX(Vu0::DivX(Vu0::Q(vel), Vu0::Length(Vu0::Q(vel))), *(const u128*)&work);
                    Vu0::Q(turnDelta) = Vu0::Sub(Vu0::Q(side), Vu0::Q(along));
                    if (self->railLeanBlend) {
                        u128 normal = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(vel));
                        Vu0::Q(work) = Vu0::DivX(normal, Vu0::Length(normal));
                        f32 turn = ClampBetween(SplitVectorAlongAxis(&turnDelta, &work, NULL,
                                                                     &turnDelta) / g_bodySwayRange, -1.0f,
                                                1.0f);
                        if (self->railReversed) {
                            turn = -turn;
                        }
                        self->railLean = ApproachValueLimitingAcceleration(self->railLean, self->railLeanRate,
                                                                       turn * (2.0f - fabsf(turn)),
                                                                       g_gameClock.dt, &g_railLeanRamp,
                                                                       &self->railLeanRate);
                        f32 right = MaxF(self->railLean, 0.0f);
                        f32 left = MaxF(-self->railLean, 0.0f);
                        self->railLeanClips[RAIL_LEAN_RIGHT].weight = right;
                        self->railLeanClips[RAIL_LEAN_LEFT].weight = left;
                        self->railLeanClips[RAIL_LEAN_CENTER].weight = 1.0f - right - left;
                        SetBlendItemWeights(self->railLeanBlend, sizeof(BlendItemSlot), RAIL_LEAN_CLIP_COUNT,
                                            self->railLeanClips);
                    }
                    goto sway;
                }
                break;
            }
            }
        }
        break;
    }
    if (!frame) {
        return;
    }
sway:
    // The acceleration of the point he stands on, from its velocity now and in the time ahead.
    ComputeObjectMotionInFrame(frame, NULL, contactPoint, &vel, NULL, NULL, NULL);
    TransformPointBetweenFrames(NULL, frame, contactPoint, &along);
    Vu0::Q(side) = Vu0::Zero();
    TransformStateAhead(frame, NULL, g_motionLookaheadTime, &along, NULL, &side, NULL);
    Vu0::Q(work) = Vu0::DivX(Vu0::Sub(Vu0::Add(Vu0::Q(turnDelta), Vu0::Q(side)), Vu0::Q(vel)),
                             Vu0::LoadScalar(g_motionLookaheadTime));
    f32 acceleration = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(work), Vu0::Q(work))));
    if (acceleration > 0.0001f) {
        f32 sway = g_unitRange.Limit(g_bodySwayCurve.Eval(MinF(1.0f, acceleration / g_bodySwayRange)));
        Vu0::Q(work) = Vu0::RotateTransposed(self->headingMatrix, Vu0::Q(work));
        Vu0::Q(push) = Vu0::FromFloats(work.x * g_bodySwayOffset * sway / acceleration,
                                       work.y * g_bodySwayOffset * sway / acceleration, g_bodySwayDrop * sway);
    } else {
        push = g_zeroVector;
    }
    self->bodyOffset->pos = push;
    // The body stays low enough for the lower foot to reach the ground.
    f32 leftLimit = g_bodySwayFootCurve.Eval(self->leftFootOffset->pos.z);
    f32 rightLimit = g_bodySwayFootCurve.Eval(self->rightFootOffset->pos.z);
    f32 height;
    if (push.z < leftLimit) {
        height = MinF(rightLimit, push.z);
    } else {
        height = MinF(rightLimit, leftLimit);
    }
    self->bodyOffset->pos.z = height;
    if (self->caneMode == PLAYER_CANE_MODE_NONE) {
        u128 handPush = Vu0::MulX(Vu0::Q(push), Vu0::LoadScalar(g_bodySwayHandScale));
        Vu0::Q(self->leftHandOffset->pos) = handPush;
        Vu0::Q(self->rightHandOffset->pos) = handPush;
    } else {
        self->rightHandOffset->pos = self->leftHandOffset->pos = g_zeroVector;
    }
}

// Measures where a foot is to stand on the ground in the clip Sly plays now, at its foot probe
// marker: the segment through the foot that ProbePlayerFootGround casts, cut to what the leg
// reaches. Done again only when the clip changes.
void MeasurePlayerFootProbe(Player* self, PlacedObject* footTip, PlacedObject* ankle, StoredPoseSource* offset,
                            f32 footLift, FootProbe* probe)
{
    AnimationPlayer* player;
    if (self->state == PLAYER_STATE_STAND) {
        switch (self->caneMode) {
        case PLAYER_CANE_MODE_FOREHAND_STANDING:
        case PLAYER_CANE_MODE_BACKHAND_STANDING:
        case PLAYER_CANE_MODE_FOREHAND_RECOIL:
        case PLAYER_CANE_MODE_BACKHAND_RECOIL:
            player = self->caneAnimPlayer;
            break;
        default:
            player = self->stateWalker->animationPlayer;
            break;
        }
    } else if (self->stateWalker) {
        player = self->stateWalker->animationPlayer;
    } else {
        player = self->stateAnimPlayer;
    }
    if (player->anim == probe->animation) {
        return;
    }
    probe->animation = player->anim;
    f32 markerTime = 0.0f;
    AnimEvent* marker = FindAnimationMarkerEvent(player->anim, FOOT_PROBE_MARKER_EVENT);
    if (marker) {
        markerTime = marker->time.f;
    }
    Vec4 footPoint;
    Vec4 hipPoint;
    Vec4 legEnd;
    Mat3 ankleRotation;
    Vec4 segmentTop;
    Vec4 segmentBottom;
    ColliderSpan span;
    SampleAnimationFrameChain(player->anim, markerTime, 0.0f, footTip, self, 1, &footPoint, NULL, NULL, NULL);
    LinkRecord* leg = ankle->linkRecord;
    footPoint.z -= footLift;
    SampleAnimationFrameChain(player->anim, markerTime, 0.0f, leg->upperSegment, self, 1, &hipPoint, NULL, NULL, NULL);
    SampleAnimationFrameChain(player->anim, markerTime, 0.0f, ankle, self, 1, &legEnd, &ankleRotation, NULL, NULL);
    Vu0::Q(legEnd) = Vu0::Add(Vu0::Vec::Of(legEnd), Vu0::Rotate(ankleRotation, Vu0::Vec::Of(ankle->linkRecord->chainTarget))).q;
    Vu0::V(probe->hipPoint) = Vu0::Add(Vu0::Vec::Of(hipPoint), Vu0::Sub(Vu0::Vec::Of(footPoint), Vu0::Vec::Of(legEnd)));
    LinkRecord* chain = ankle->linkRecord;
    probe->legReach = Vu0::ToFpuFloat(Vu0::Length(Vu0::Vec::Of(chain->lowerSegment->pos)))
        + Vu0::ToFpuFloat(Vu0::Length(Vu0::Vec::Of(chain->chainTipOffset))) + 10.0f;
    Vu0::Vec up = Vu0::Vec::Of(g_unitZVector);
    Vu0::Q(segmentTop) = Vu0::MulAddX(Vu0::Vec::Of(footPoint), up, Vu0::Vec::LoadScalar(g_footProbeTopOffset)).q;
    Vu0::Q(segmentBottom) = Vu0::MulAddX(Vu0::Vec::Of(footPoint), up, Vu0::Vec::LoadScalar(g_footProbeBottomOffset)).q;
    probe->inReach = CollectSphereSpans(&probe->hipPoint, &segmentTop, &segmentBottom, probe->legReach, 1, &span) > 0;
    probe->footPoint = footPoint;
    probe->segmentStart = span.point[0];
    probe->segmentEnd = span.point[1];
}

// Sets a foot on the ground its probe finds. Returns 0 when Sly stands but there is no ground under
// this foot, though the leg reaches well below him.
s32 ProbePlayerFootGround(Player* self, FootProbe* probe, StoredPoseSource* offset)
{
    if (!probe->inReach) {
        return 1;
    }
    PushBackMemoryMark();
    ColliderSpan span;
    Vec4 from;
    Vec4 to;
    Vec4 ground;
    s32 count;
    Collider** colliders;
    TransformPointBetweenFrames(self, NULL, &probe->segmentStart, &from);
    TransformPointBetweenFrames(self, NULL, &probe->segmentEnd, &to);
    GatherCollidersInBox(self->world, (Collider*)self->root, &from, &to, NULL, NULL, &count, &colliders);
    Collider* found = FindFirstColliderOnSegment(0, &from, &to, count, colliders, &span);
    PopBackMemoryMark();
    if (found) {
        Vu0::Q(span.point[0]) = Vu0::Sub(Vu0::Q(span.point[0]), Vu0::Q(g_unitZVector));
        TransformPointBetweenFrames(NULL, self, &span.point[0], &ground);
        Vu0::Q(offset->pos) = Vu0::Sub(Vu0::Q(ground), Vu0::Q(probe->footPoint));
        return 1;
    }
    offset->pos = g_zeroVector;
    if (self->groundContact && probe->segmentEnd.z < -85.0f) {
        return 0;
    }
    return 1;
}

// The update of PLAYER_STATE_STAND: Sly faces what he aims at, or turns with the ground under him;
// his feet are set on the ground, and he teeters, once, when one finds none.
void UpdatePlayerStanding(Player* self)
{
    Vec4 spin;
    if (!AimPlayerAtTarget(self) && self->groundContact) {
        ComputeObjectMotionInFrame(self->groundContactPart, NULL, &self->groundContactPoint, NULL, &spin, NULL, NULL);
        spin.z = ClampToMagnitude(spin.z, 10.0f);
        self->heading += spin.z * g_gameClock.dt;
    }
    if (!self->leftFootOffset) {
        return;
    }
    MeasurePlayerFootProbe(self, self->leftFootTip, self->leftAnkle, self->leftFootOffset, 5.0f, &self->leftFootProbe);
    MeasurePlayerFootProbe(self, self->rightFootTip, self->rightAnkle, self->rightFootOffset, 5.0f, &self->rightFootProbe);
    if (ProbePlayerFootGround(self, &self->leftFootProbe, self->leftFootOffset)
        && ProbePlayerFootGround(self, &self->rightFootProbe, self->rightFootOffset)) {
        return;
    }
    if (!self->edgeEntered && self->stateGraph) {
        if (FindGraphStateIndex(self->stateGraph, PLAYER_WALKER_ENTRY_EDGE) >= 0) {
            TeleportStateWalker(self->stateWalker, PLAYER_WALKER_ENTRY_EDGE);
        }
        self->edgeEntered = 1;
    }
}

// Throws Sly from his feet to a point, leaving at an angle, with steerScale of his steering in the
// air; with none he cannot double-jump either.
void LaunchPlayerOnArc(Player* self, Vec4* target, f32 angle, f32 steerScale)
{
    Vec4 start = self->worldPos;
    start.z -= PLAYER_FOOT_DEPTH;
    Vec4 launch;
    ComputeLaunchVelocityForPitch(angle, &start, target, &launch, self);
    self->descriptor()->setVelocity(self, &launch);
    if (self->state != PLAYER_STATE_HURT) {
        SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_LAUNCHED);
        self->airSteerSpeed *= steerScale;
        if (steerScale == 0.0f) {
            self->canDoubleJump = 0;
        }
    }
}

// Sly falls from what he hangs on or stands on.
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

// The rotation of Sly's right hand as the cane spins in it, a fraction of a frame ago: head over
// heels, or flat round him in a Dive Collection.
void BuildPlayerSpinRotation(Player* self, Mat3* out, f32 frameFraction)
{
    Vec4 axis;
    Mat3 spin;
    if (self->subState == PLAYER_SUBSTATE_DIVE_COLLECTION) {
        axis = g_unitZVector;
    } else {
        axis = g_unitXVector;
    }
    BuildAxisAngleMatrix(&axis, self->spinAngle - g_gameClock.dt * self->spinRate * frameFraction, &spin);
    Mat3 via;
    Mat3 turned;
    MulRotationThenSet(&turned, self->rot, spin);
    MulRotationIntoBoth(out, via, turned, self->rightHand->rot);
}

// Culls, fades and draws Sly: he is faint while invisible to the guards, and not drawn while the
// Binocucom or the map fills the screen. Also adds this frame's point to the cane's trail.
void ApplyPlayerTransform(Player* self, Camera* camera, FadedTransform* transform)
{
    FadedTransform faded;
    Vec4 canePos;
    Mat3 caneRot;
    Mat3 spinRotation;
    if (self->flags & PLACED_FLAG_HIDDEN) {
        return;
    }
    f32 innerTarget;
    if (self->state == PLAYER_STATE_CONTEXT && self->contextMode == PLAYER_CONTEXT_MODE_INVISIBLE
        && AreGuardSquadsCalm(self)) {
        // The outer fade gets there half a second into the move.
        f32 since = g_gameClock.time - self->stateStartTime;
        f32 blend;
        if (since >= 0.5f) {
            blend = 1.0f;
        } else {
            blend = g_gameClock.dt / (0.5f - since);
        }
        f32 outer = self->outerFadeScale;
        innerTarget = g_invisibleInnerFadeScale;
        self->outerFadeScale = blend * g_invisibleOuterFadeScale + (1.0f - blend) * outer;
    } else {
        self->outerFadeScale = ApproachValueWithRamp(self->outerFadeScale, 1.0f, g_gameClock.dt, &g_playerFadeScaleRamp, NULL);
        innerTarget = 1.0f;
    }
    self->innerFadeScale = ApproachValueWithRamp(self->innerFadeScale, innerTarget, g_gameClock.dt, &g_playerFadeScaleRamp, NULL);
    if (self->outerFadeScale < 1.0f || self->innerFadeScale < 1.0f) {
        BuildPlacedObjectTransform(self, transform, &faded);
        transform = &faded;
        faded.innerFade = self->innerFadeScale;
        faded.outerFade *= self->outerFadeScale;
    }
    self->boundRadius = 500.0f;
    if (self->spinAngle != 0.0f || self->spinRate != 0.0f) {
        BuildPlayerSpinRotation(self, &spinRotation, 0.0f);
        PlacedObject* cane = self->cane;
        Vu0::Q(canePos) = Vu0::Rotate(spinRotation, Vu0::Q(cane->pos));
        Vu0::Q(canePos) = Vu0::Add(Vu0::Q(self->rightHand->worldPos), Vu0::Q(canePos));
        MulRotationInto(&caneRot, spinRotation, cane->rot);
        AddTrailPoint(&self->trail, &canePos, &caneRot, 0, self->spinRate, g_gameClock.dt);
        // DrawPlayer draws the hand and its cane.
        self->rightHand->flags |= PLACED_FLAG_HIDDEN;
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
    if (g_warpMenu.current && (g_warpMenu.current->mode == WARP_PAGE_BROWSING || g_warpMenu.current->mode == WARP_PAGE_WARPING)) {
        return;
    }
    DrawPlacedObjectTree(self, camera, transform);
    self->rightHand->flags &= ~PLACED_FLAG_HIDDEN;
}

// Works out Sly's frame anew, with the probes that set his feet on the ground.
void RecomputePlayerFrame(Player* self)
{
    RecomputeCharacterFrame(self);
    if (!(self->state == PLAYER_STATE_CONTEXT && self->contextMode == PLAYER_CONTEXT_MODE_VAULT)) {
        if (self->leftFoot && self->rightFoot) {
            BuildFootProbe(self, self->leftFoot, self->leftFoot, self->leftAnkle, 6.0f, &self->leftFootProbe);
            BuildFootProbe(self, self->rightFoot, self->rightFoot, self->rightAnkle, 6.0f, &self->rightFootProbe);
            return;
        }
    }
    self->leftFootProbe.valid = 0;
    self->rightFootProbe.valid = 0;
}

// Draws Sly, his feet set on the ground and his spinning cane blurred, then queues the cane's trail
// and his effects.
void DrawPlayer(Player* self, Camera* camera, FadedTransform* transform)
{
    Mat3 spinRotation;
    FadedTransform copy;
    if (!(self->state == PLAYER_STATE_CONTEXT && self->contextMode == PLAYER_CONTEXT_MODE_VAULT)) {
        PlaceFootAtProbeHit(self, self->leftFoot, self->leftFoot, &self->leftFootProbe);
        PlaceFootAtProbeHit(self, self->rightFoot, self->rightFoot, &self->rightFootProbe);
    }
    if (self->spinAngle != 0.0f || self->spinRate != 0.0f) {
        // Four faint copies of the hand and its cane, a quarter of a frame apart.
        self->rightHand->flags &= ~PLACED_FLAG_HIDDEN;
        BuildPlacedObjectTransform(self, transform, &copy);
        copy.outerFade *= 0.25f;
        for (s32 i = 0; i < 4; i++) {
            BuildPlayerSpinRotation(self, &spinRotation, (f32)i * 0.25f);
            BuildMatrixFromRotationAndTranslation(&self->rightHand->worldPos, &spinRotation, &copy.matrix);
            self->rightHand->descriptor()->drawTree(self->rightHand, camera, &copy);
        }
        self->rightHand->flags |= PLACED_FLAG_HIDDEN;
    }
    if (self->state == PLAYER_STATE_SWING) {
        UpdateHookArmPose(self);
    }
    DrawCharacter(self, camera, transform);
    if (self->trailEnabled) {
        QueueTrailRibbonDraw(&self->trail, camera);
    }
    QueuePlayerEffectRingDraw(self, camera, transform);
}

// Turns the cane while it spins; once it is to stop, it slows to the end of its turn.
void UpdatePlayerSpin(Player* self)
{
    if (self->spinTargetRate == 0.0f && self->spinAngle == 0.0f) {
        return;
    }
    if (self->spinTargetRate != 0.0f) {
        self->spinRate = self->spinTargetRate;
        self->spinAngle = FloatRemainder(self->spinAngle + self->spinTargetRate * g_gameClock.dt, TWO_PI);
    } else {
        if (self->spinAngle == 0.0f) {
            return;
        }
        self->spinAngle = ApproachValueWithRamp(self->spinAngle, TWO_PI, g_gameClock.dt, &g_spinStopRamp.ramp, &self->spinRate);
        if (self->spinAngle == TWO_PI) {
            self->spinAngle = 0.0f;
        }
    }
}

// Sorts out the contacts of the step before the solver sees them: those with what Sly holds are
// dropped, but for the darts it catches, and those he stands on the decoy with become the decoy's.
// Hanging from a ledge he stands on the ledge, and nothing but his hold touches it.
void PrunePlayerContacts(Player* self)
{
    BodyContact** link;
    BodyContact* contact;
    BodyContact* dropped = NULL;
    ExtractContactsByPartMode(self, &self->hittingPartContacts);
    ContactRow* row = self->contacts->head;
    while (row) {
        link = &row->head;
        contact = row->head;
        while (contact) {
            s32 side = contact->end[0].body != self;
            if (contact->end[side].part == self->barrel) {
                Collider* other = contact->end[1 - side].body;
                if (!other || !IsObjectOfKind(other, CLASS_DART)) {
                    *link = contact->next;
                    contact->next = dropped;
                    dropped = contact;
                } else {
                    link = &contact->next;
                }
            } else if (contact->end[1 - side].body == self->decoy && self->descriptor()->isGroundContact(self, contact, side)) {
                *link = contact->next;
                contact->next = self->decoy->contacts;
                self->decoy->contacts = contact;
            } else {
                link = &contact->next;
            }
            contact = *link;
        }
        *row->mirrorHead = row->head;
        row = row->next;
    }
    CollectCharacterContacts(self);
    if (self->state == PLAYER_STATE_LEDGE_HANG) {
        self->groundContact = 1;
        self->groundContactTime = g_gameClock.time;
        TransformPointBetweenFrames(self->ledgeCollider, NULL, &self->ledgeLocalPoint, &self->groundContactPoint);
        self->groundContactNormal = g_unitZVector;
        self->groundContactPart = self->ledgeCollider;
        row = self->contacts->head;
        while (row) {
            link = &row->head;
            contact = row->head;
            while (contact) {
                s32 side = self != contact->end[0].body;
                if (contact->kind == CONTACT_KIND_TWO_SIDED) {
                    link = &contact->next;
                } else if (contact->end[1 - side].body == self->ledgeCollider->root) {
                    *link = contact->next;
                    contact->next = dropped;
                    dropped = contact;
                } else {
                    link = &contact->next;
                }
                contact = *link;
            }
            *row->mirrorHead = row->head;
            row = row->next;
        }
    }
    FreePooledContactChain(self->world, dropped);
}

// Remembers where Sly was before the step.
void SavePlayerPreviousPosition(Player* self)
{
    SaveColliderPreviousPosition(self);
    self->caneReachPointCount = 0;
}

// Moves Sly by his velocity. While his cane reaches out, his bounds take in what its tip swept.
void MovePlayer(Player* self)
{
    self->caneReachPoints[1] = self->caneTip->worldPos;
    self->caneReachPointCount = 0;
    MoveCollider(self, g_gameClock.dt, 0);
    if (self->caneMode == PLAYER_CANE_MODE_REACH) {
        self->caneReachPoints[0] = self->worldPos;
        self->caneReachPoints[2] = self->caneTip->worldPos;
        self->caneReachPointCount = ARRAY_COUNT(self->caneReachPoints);
        self->descriptor()->updateBounds(self);
    } else {
        self->caneReachPointCount = 0;
    }
}

// Sly's bounds: his collider's, and a sphere round each point his cane's tip swept.
void UpdatePlayerBounds(Player* self)
{
    UpdateColliderBounds(self);
    for (s32 i = 0; i < self->caneReachPointCount; i++) {
        ExpandColliderBoundsBySphere(self, &self->caneReachPoints[i], self->caneReachRadius);
    }
}

// Returns the volume of the attack Sly makes now, or null when he makes none. slot takes the
// AttackEventSlot its hits count under: a Dive Collection counts as a jump attack and an electric
// roll as a dive.
Collider* FindFirstAttachedAttackVolume(Player* self, s32* slot)
{
    Collider* volume = self->attackVolumes[ATTACK_VOLUME_CANE];
    if (volume && IsObjectAttached(volume)) {
        *slot = ATTACK_EVENT_SLOT_CANE;
        return self->attackVolumes[ATTACK_VOLUME_CANE];
    }
    volume = self->attackVolumes[ATTACK_VOLUME_DIVE];
    if (volume && IsObjectAttached(volume)) {
        *slot = ATTACK_EVENT_SLOT_DIVE;
        return self->attackVolumes[ATTACK_VOLUME_DIVE];
    }
    volume = self->attackVolumes[ATTACK_VOLUME_JUMP_ATTACK];
    if (volume && IsObjectAttached(volume)) {
        *slot = ATTACK_EVENT_SLOT_JUMP_ATTACK;
        return self->attackVolumes[ATTACK_VOLUME_JUMP_ATTACK];
    }
    volume = self->attackVolumes[ATTACK_VOLUME_DIVE_COLLECTION];
    if (volume && IsObjectAttached(volume)) {
        *slot = ATTACK_EVENT_SLOT_JUMP_ATTACK;
        return self->attackVolumes[ATTACK_VOLUME_DIVE_COLLECTION];
    }
    volume = self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL];
    if (volume && IsObjectAttached(volume)) {
        *slot = ATTACK_EVENT_SLOT_DIVE;
        return self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL];
    }
    return NULL;
}

// Collides Sly with another collider: his probe finds the ground he stands on, his foot probes the
// nearest ground under each foot, and the volume of his attack meets whatever reacts to it.
void CollidePlayerWithObject(Player* self, Collider* other, s32 count, FaceTreeNode* nodes, FaceTreeNode* last,
                             BodyContact** contacts)
{
    s32 slot;
    switch (self->state) {
    case PLAYER_STATE_HURT:
        if (!self->probeContactsDisabled) {
            switch (self->subState) {
            case PLAYER_SUBSTATE_HURT_RECOVER:
            case PLAYER_SUBSTATE_KNOCKED_DOWN:
            case PLAYER_SUBSTATE_KNOCKED_BACK:
                AddCharacterProbeContact(self, other, last, contacts);
                break;
            }
        }
        break;
    case PLAYER_STATE_SWING:
    case PLAYER_STATE_CLIMB:
    case PLAYER_STATE_ROLL:
        break;
    default:
        if (!self->probeContactsDisabled) {
            AddCharacterProbeContact(self, other, last, contacts);
        }
        break;
    }
    KeepNearestFootProbeHit(self, other, last, &self->leftFootProbe);
    KeepNearestFootProbeHit(self, other, last, &self->rightFootProbe);
    Collider* volume = FindFirstAttachedAttackVolume(self, &slot);
    if (volume) {
        for (Collider* part = other; part; part = (Collider*)part->parent) {
            if (part->eventFlagsByAttack[slot]) {
                if (other->colliderFlags & COLLIDER_FLAG_SPHERE) {
                    AddSphereMeshContacts(other, other->sphereRadius, &other->worldPos,
                                          volume, volume->tree.count, volume->tree.nodes, NULL,
                                          &self->attackVolumeContacts);
                } else if (nodes) {
                    AddMeshMeshContacts(volume, other, count, nodes, last, &self->attackVolumeContacts);
                }
                return;
            }
        }
    }
}

// Contacts turn Sly only on a hook and in a roll.
s32 GetPlayerContactAnchorMode(Player* self)
{
    if (self->state == PLAYER_STATE_SWING || self->state == PLAYER_STATE_ROLL) {
        return ANCHOR_FREE;
    }
    return ANCHOR_LOCKED;
}

// How far above what Sly stands on, hangs from or climbs along the camera looks.
#define PLAYER_FOCUS_HEIGHT 125.0f

// Tells the camera where to look (focusPoint) and how to follow Sly, for this frame.
void CapturePlayerPose(Player* self, f32 dt, ColliderPose* pose)
{
    Vec4 lastFocus = self->focusPoint;
    CaptureControllablePose(self, dt, pose);
    if (!self->holdFocus) {
        if (self->state == PLAYER_STATE_CLIMB) {
            // The point he climbs at, whatever his body does.
            Vec4 pos;
            Vec4 dir;
            PathCurve* curve = self->climbable->curve;
            if (curve->vt->sampleAtLength) {
                curve->vt->sampleAtLength(curve, self->climbPos, &pos, &dir);
            }
            TransformPointBetweenFrames(self->climbable->parent, NULL, &pos, &pos);
            pose->position = pos;
            TransformDirectionBetweenFrames(self->climbable->parent, NULL, &dir, &dir);
            u128 unitDir = Vu0::Q(dir);
            unitDir = Vu0::NormalizeOr(unitDir, Vu0::Q(g_zeroVector));
            Vu0::Q(dir) = unitDir;
            Vu0::Q(pose->dir) = Vu0::MulX(unitDir, Vu0::LoadScalar(self->climbSpeed));
            self->cameraGroundHeight = pose->position.z - PLAYER_FOCUS_HEIGHT;
        } else {
            // In the air the camera keeps to the height of the ground he left, within limits.
            if (self->state == PLAYER_STATE_SWING) {
                Vec4 pos;
                GetObjectWorldPosition(self->swingHook, &pos);
                self->cameraGroundHeight = pos.z + g_hookCameraGroundHeightOffset;
            } else if (self->groundContact) {
                self->cameraGroundHeight = self->groundContactPoint.z;
            } else if (g_camera->snapping) {
                self->cameraGroundHeight = self->worldPos.z - PLAYER_FOOT_DEPTH;
            }
            self->cameraGroundHeight = ClampBetween(self->cameraGroundHeight, self->pos.z + g_cameraGroundHeightMinOffset,
                                              self->pos.z + g_cameraGroundHeightMaxOffset);
            f32 focusHeight = self->cameraGroundHeight + PLAYER_FOCUS_HEIGHT;
            if (g_camera->snapping) {
                pose->position.z = focusHeight;
            } else {
                pose->position.z = ApproachValueWithRamp(lastFocus.z, focusHeight, g_gameClock.dt, &g_focusHeightRamp.ramp, NULL);
                pose->position.z = ClampBetween(pose->position.z, self->pos.z + g_focusMinOffset, self->pos.z + g_focusMaxOffset);
            }
        }
        if (self->state == PLAYER_STATE_CONTEXT && self->contextMode == PLAYER_CONTEXT_MODE_SNEAK) {
            FillPlayerSneakPose(self, pose);
        }
        Vu0::Q(self->poseOffset) = ApproachPointWithRamp(Vu0::Q(self->poseOffset), Vu0::Q(g_zeroVector), dt,
                                                         &g_poseOffsetRamp.ramp, NULL);
        Vu0::Q(pose->position) = Vu0::Add(Vu0::Q(pose->position), Vu0::Q(self->poseOffset));
    }
    // Where he faces need not be where he goes: the camera does not swing round behind him.
    switch (self->state) {
    case PLAYER_STATE_AIR:
        if (self->canDoubleJump) {
            pose->flags |= COLLIDER_POSE_FLAG_NO_CAMERA_TURN;
        }
        break;
    case PLAYER_STATE_SWING:
    case PLAYER_STATE_HURT:
    case PLAYER_STATE_STRAFE:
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
    s32 busy = 1;
    switch (self->state) {
    case PLAYER_STATE_STAND:
        busy = 0;
        break;
    case PLAYER_STATE_CONTEXT:
        if (self->subState == PLAYER_SUBSTATE_CONTEXT_IDLE) {
            busy = 0;
        }
        break;
    case PLAYER_STATE_CLIMB:
        if (self->subState == PLAYER_SUBSTATE_CLIMB_IDLE) {
            busy = 0;
        }
        break;
    }
    if (busy) {
        self->lastBusyTime = g_gameClock.time;
    }
    pose->stampTime = self->lastBusyTime;
    switch (self->state) {
    case PLAYER_STATE_STAND: {
        f32 turnRate = fabsf(self->spin.z);
        pose->lookAheadDistance *= g_unitRange.Limit(g_standLookAheadCurve.Eval(turnRate));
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
            break;
        }
        break;
    case PLAYER_STATE_CLIMB:
    case PLAYER_STATE_ROLL:
        pose->lookAheadDistance = 0.0f;
        break;
    }
    self->focusPoint = pose->position;
}

// How far along the wall the camera looks at the full peek weight (its square scales it), and how
// far past an open end of the target's curve it may (SneakCurve::openEnds).
#define SNEAK_PEEK_DISTANCE 125.0f
#define SNEAK_OPEN_END_MARGIN 100.0f
// How far above Sly the camera looks when it does not look along a curve.
#define SNEAK_LOOK_HEIGHT 50.0f
// Near a closed end of the curve the camera is pushed back, by SNEAK_END_PUSH_FORCE from the dead
// zone on; the push grows over SNEAK_END_PUSH_RAMP, or half the curve when that is shorter.
#define SNEAK_END_DEAD_ZONE 30.0f
#define SNEAK_END_PUSH_RAMP 300.0f
#define SNEAK_END_PUSH_FORCE 150.0f

// How far along the wall the camera looks now.
static inline f32 SneakPeekDistance(Player* self)
{
    return self->sneakPeakWeight * (self->sneakPeakWeight * SNEAK_PEEK_DISTANCE);
}

// The camera of a sneak along a wall: it looks at cameraLookPoint, ahead of Sly on the side he
// sneaks to, and swings back as he nears an end of the target's curve.
void FillPlayerSneakPose(Player* self, ColliderPose* pose)
{
    pose->heading = ArctangentOfRatio(self->worldRot.r[0].y, self->worldRot.r[0].x);
    if (self->forcedCameraZone != self->ownCameraZone) {
        return;
    }
    pose->lookAheadDistance = 0.0f;
    switch (self->sneakPhase) {
    case SNEAK_PHASE_LEFT:
    case SNEAK_PHASE_RIGHT:
        if (self->sneakCurve) {
            f32 lookLength;
            if (self->sneakPhase == SNEAK_PHASE_LEFT) {
                PathCurve* curve = self->sneakCurve->curve;
                lookLength = self->sneakCurvePos + SneakPeekDistance(self);
                if (!curve->wrap) {
                    f32 curveEnd = curve->lengths[curve->count - 1];
                    if (self->sneakCurve->openEnds & SNEAK_CURVE_OPEN_END) {
                        curveEnd += SNEAK_OPEN_END_MARGIN;
                    }
                    lookLength = MinF(curveEnd, lookLength);
                }
            } else {
                PathCurve* curve = self->sneakCurve->curve;
                lookLength = self->sneakCurvePos - SneakPeekDistance(self);
                if (!curve->wrap) {
                    f32 curveStart = curve->lengths[0];
                    if (self->sneakCurve->openEnds & SNEAK_CURVE_OPEN_START) {
                        curveStart -= SNEAK_OPEN_END_MARGIN;
                    }
                    lookLength = MaxF(curveStart, lookLength);
                }
            }
            Vec4 point;
            PathCurve* curve = self->sneakCurve->curve;
            if (curve->vt->sampleAtLength) {
                curve->vt->sampleAtLength(curve, lookLength, &point, NULL);
            }
            TransformPointBetweenFrames(self->sneakCurve->parent, NULL, &point, &self->cameraLookPoint);
            self->cameraLookPoint.z += PLAYER_FOCUS_HEIGHT;
        } else {
            Vec4 distance;
            if (self->sneakPhase == SNEAK_PHASE_LEFT) {
                Vu0::Q(distance) = Vu0::FromFloat(SneakPeekDistance(self));
                Vu0::Q(self->cameraLookPoint) =
                    Vu0::Add(Vu0::Q(self->worldPos), Vu0::MulX(Vu0::Q(self->worldRot.r[1]), Vu0::Q(distance)));
            } else {
                Vu0::Q(distance) = Vu0::FromFloat(SneakPeekDistance(self));
                Vu0::Q(self->cameraLookPoint) =
                    Vu0::Sub(Vu0::Q(self->worldPos), Vu0::MulX(Vu0::Q(self->worldRot.r[1]), Vu0::Q(distance)));
            }
            self->cameraLookPoint.z += SNEAK_LOOK_HEIGHT;
        }
        break;
    case SNEAK_PHASE_CLOSING_IN:
        self->cameraLookPoint = self->worldPos;
        self->cameraLookPoint.z += SNEAK_LOOK_HEIGHT;
        break;
    case SNEAK_PHASE_STILL:
        break;
    }
    if (!self->sneakCurve) {
        return;
    }
    PathCurve* path = self->sneakCurve->curve;
    if (path->wrap) {
        return;
    }
    f32 start = SNEAK_END_DEAD_ZONE;
    f32 end = path->vt->endLength(path) - start;
    f32 ramp = MinF((end - start) * 0.5f, SNEAK_END_PUSH_RAMP);
    f32 rampStart = ramp + start;
    f32 rampEnd = end - ramp;
    f32 position = self->sneakCurvePos;
    f32 force;
    f32 depth;
    if (position < rampStart) {
        f32 fraction = (rampStart - position) / ramp;
        depth = ClampBetween(fraction, 0.0f, 1.0f);
        force = -depth * depth * SNEAK_END_PUSH_FORCE;
    } else if (rampEnd < position) {
        f32 fraction = (position - rampEnd) / ramp;
        depth = ClampBetween(fraction, 0.0f, 1.0f);
        force = depth * depth * SNEAK_END_PUSH_FORCE;
    } else {
        force = 0.0f;
    }
    self->ownCameraZone->cameraSettings.placementCurves[0].c[0] =
        ApproachValueWithRamp(self->ownCameraZone->cameraSettings.placementCurves[0].c[0], force,
                              g_gameClock.dt, &g_sneakEndPushRamp.ramp, NULL);
}

// Sly takes up the power-up he last had when he becomes active, and puts it down when he stops.
void HandlePlayerActivation(Player* self, s32 active)
{
    HandleControllableActivation(self, active);
    SelectPowerUp(active ? g_saveData->lastPowerUp : POWER_UP_NONE);
}

// Whether there is a floor between Sly's lowest point and an offset from it.
s32 HasFloorAtPlayerOffset(Player* self, Vec4* offset)
{
    s32 colliderCount;
    Collider** colliders;
    Vec4 from;
    Vec4 to;
    ColliderSpan spans[8];
    PushBackMemoryMark();
    from = *self->lowestVertex;
    Vu0::Q(to) = Vu0::Add(Vu0::Q(*self->lowestVertex), Vu0::Q(*offset));
    GatherCollidersInBox(self->world, self, &from, &to, NULL, NULL, &colliderCount, &colliders);
    for (s32 i = 0; i < colliderCount; i++) {
        s32 spanCount = CollectColliderSpans(colliders[i], &from, &to, ARRAY_COUNT(spans), spans);
        for (s32 j = 0; j < spanCount; j++) {
            ColliderSpan* span = &spans[j];
            if (span->time[0] != 0.0f && span->normal[0].z > FLOOR_MIN_NORMAL_Z) {
                PopBackMemoryMark();
                return 1;
            }
        }
    }
    PopBackMemoryMark();
    return 0;
}

// How long after he last touched the ground Sly may still jump, and how long before he touches it a
// press of Cross counts, in seconds.
#define JUMP_GRACE_TIME 0.1f
// How far below his lowest point Sly still stands on a floor, and while he sneaks about invisible.
#define PLAYER_FLOOR_REACH 60.0f
#define PLAYER_FLOOR_REACH_INVISIBLE 200.0f

// Sounds that there is nothing near for Circle to work on.
static inline void PlayCircleRefusedSound(Player* self)
{
    StartSoundEffect(SOUND_EFFECT_COUNTDOWN_TICK, NULL, NULL, &self->worldPos, SOUND_DEFAULT_FAR_RANGE,
                     SOUND_DEFAULT_NEAR_RANGE, g_circleRefusedSoundVolume, 0.0f, 0.0f, NULL, NULL);
}

// Sly's answer to the pad for a frame: what the buttons ask for, the state that follows from it,
// and that state's own control. Without control he reads a blank pad.
void ControlPlayer(Player* self, PadRecord* pad, f32 dt)
{
    // The stick or a face button breaks him loose from an animation that carries him.
    if (HasSelfDrivenPoseSource(self)) {
        if (!(pad->stickMagnitude > 0.0f) && !(pad->pressed & (PAD_BUTTON_TRIANGLE | PAD_BUTTON_CIRCLE
                                                               | PAD_BUTTON_CROSS | PAD_BUTTON_SQUARE))) {
            return;
        }
        ReleaseSelfDrivenPoseSources(self);
    }
    PadRecord blank;
    // A sequence is about to show, or something waits for him to stand still
    // (RunPlayerPendingInteractions): he leaves the states he would be stuck in.
    if (g_waitingSequenceCount > 0 || self->pendingKeyLock || self->pendingTreasureKey || self->pendingPickup) {
        switch (self->state) {
        case PLAYER_STATE_BINOCUCOM:
            if (!self->pendingConversation) {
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
    if (self->state != PLAYER_STATE_HURT) {
        if (self->commandQueue && IsPlayerCommandQueueRunning(self->commandQueue)) {
            // The command queue walks him through a scripted entrance. Start skips it: the level
            // loads again at the first arrival point the rest of the queue places him at.
            PlayerCommandQueue* queue = self->commandQueue;
            if ((g_padRecord.pressed & PAD_BUTTON_START) && g_screenFade.mode == SCREEN_FADE_MODE_IDLE) {
                s32 start = queue->commandIndex;
                if (start >= 0) {
                    for (s32 i = start; i < queue->commandCount; i++) {
                        PlayerCommand* command = &queue->commands[i];
                        if (command->kind == PLAYER_COMMAND_PLACE) {
                            BaseObject* object =
                                FindFirstObjectById(queue->world,
                                                    OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                                    command->id, queue->lastFoundObject);
                            if (object && IsObjectOfKind(object, CLASS_ARRIVAL_POINT)) {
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
            DrivePlayerFromCommandQueue(self->commandQueue, &blank);
        } else {
            if (self->commandQueue) {
                UnbindPlayerCommandQueue(self->commandQueue);
            }
            ReadCharacterStickHeading(self, pad);
        }
    } else {
        ReadCharacterStickHeading(self, pad);
    }
    s32 toggleBinocucom = 0;
    s32 walkedOff = 0;
    s32 stickPushed;
    s32 doubleJump = 0;
    s32 jump = 0;
    // The angle he has yet to turn (unused).
    WrapAngle(self->stickHeading - ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x));
    if (pad->pressed & PAD_BUTTON_CROSS) {
        switch (self->state) {
        case PLAYER_STATE_CONTEXT:
            if (self->contextMode == PLAYER_CONTEXT_MODE_BARREL
                || self->contextMode == PLAYER_CONTEXT_MODE_SPIRE
                || self->contextMode == PLAYER_CONTEXT_MODE_RAIL) {
                jump = 1;
            }
            break;
        case PLAYER_STATE_AIR:
            switch (self->subState) {
            case PLAYER_SUBSTATE_JUMP_ATTACK:
            case PLAYER_SUBSTATE_DIVE_COLLECTION:
                break;
            default:
                if (self->canDoubleJump) {
                    // About to land, he waits for the ground and jumps from there.
                    Vec4 probe;
                    Vu0::Q(probe) = Vu0::MulXSum3(Vu0::Q(g_unitZVector), Vu0::Scalar(-self->probeDepth),
                                                Vu0::Q(self->velocity), Vu0::Scalar(JUMP_GRACE_TIME),
                                                Vu0::Q(self->gravity), Vu0::Scalar(0.5f * JUMP_GRACE_TIME * JUMP_GRACE_TIME));
                    doubleJump = !HasFloorAtPlayerOffset(self, &probe);
                }
                break;
            }
            break;
        case PLAYER_STATE_HURT:
            goto jumpChosen;
        default: {
            Vec4 probe;
            Vu0::Set(probe, Vu0::MulX(Vu0::Q(g_unitZVector), Vu0::Scalar(-self->probeDepth - PLAYER_FLOOR_REACH)));
            if (g_gameClock.time - self->groundContactTime < JUMP_GRACE_TIME || HasFloorAtPlayerOffset(self, &probe)) {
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
    } else if (g_gameClock.time - self->jumpPressTime < JUMP_GRACE_TIME
               && g_gameClock.time - self->groundContactTime < JUMP_GRACE_TIME) {
        jump = 1;
    }
jumpChosen:
    switch (self->state) {
    case PLAYER_STATE_STAND:
    case PLAYER_STATE_RUN:
    case PLAYER_STATE_STRAFE:
    case PLAYER_STATE_CONTEXT:
    case PLAYER_STATE_DECOY:
    case PLAYER_STATE_STUN:
    case PLAYER_STATE_MINE:
        if (g_gameClock.time - self->groundContactTime > JUMP_GRACE_TIME) {
            Vec4 probe;
            if (self->state == PLAYER_STATE_CONTEXT && self->contextMode == PLAYER_CONTEXT_MODE_INVISIBLE) {
                Vu0::Q(probe) = Vu0::MulX(Vu0::Q(g_unitZVector), Vu0::Scalar(-self->probeDepth - PLAYER_FLOOR_REACH_INVISIBLE));
            } else {
                Vu0::Q(probe) = Vu0::MulX(Vu0::Q(g_unitZVector), Vu0::Scalar(-self->probeDepth - PLAYER_FLOOR_REACH));
            }
            walkedOff = !HasFloorAtPlayerOffset(self, &probe);
        }
        break;
    default:
        walkedOff = 0;
        break;
    }
    stickPushed = self->stickLevel > 0.0f;
    s32 circleHeld = pad->buttons & PAD_BUTTON_CIRCLE;
    s32 divePressed = 0;
    if (pad->pressed & PAD_BUTTON_TRIANGLE) {
        divePressed = g_selectedPowerUp == POWER_UP_DIVE;
    }
    UpdatePowerUps(self, pad);
    // L1 and R1 skip a sequence that has played before, or raise and lower the Binocucom; L1 also
    // starts the sequence the replay prompt offers, only a framed caption while the Binocucom is
    // blocked.
    if (!IsTopCameraController(&g_camera->idleController)) {
        PadRecord* routedPad = (g_padRouting & PAD_ROUTING_SCREENS) ? &g_padRecord : &g_blankPadRecord;
        StepSequence* sequence = g_binocucomScreen.sequence;
        if (sequence && sequence->state == SEQUENCE_STATE_RUNNING && !sequence->buttonSkipBlocked
            && (routedPad->pressed & (PAD_BUTTON_L1 | PAD_BUTTON_R1)) && *sequence->playedSlot) {
            if (self->state == PLAYER_STATE_BINOCUCOM) {
                self->pendingConversation = NULL;
                toggleBinocucom = 1;
            }
            SkipRemainingSteps(g_binocucomScreen.sequence);
            ClearPadPressedBits(routedPad, PAD_BUTTON_L1 | PAD_BUTTON_R1);
        } else if (self->binocucomBlocked || (pad->pressed & (PAD_BUTTON_L1 | PAD_BUTTON_R1))) {
            if (self->state == PLAYER_STATE_BINOCUCOM) {
                if (!g_binocucomScreen.sequence) {
                    self->pendingConversation = NULL;
                    toggleBinocucom = 1;
                }
            } else if (!g_binocucomScreen.sequence) {
                if ((pad->pressed & PAD_BUTTON_L1) && g_replayPromptElement.owner
                    && (!self->binocucomBlocked
                        || g_replayPromptElement.owner->mode == SEQUENCE_MODE_FRAMED_CAPTION)) {
                    SetStepSequenceState(g_replayPromptElement.owner, SEQUENCE_STATE_WAITING);
                } else if (!self->binocucomBlocked) {
                    self->pendingConversation = NULL;
                    toggleBinocucom = 1;
                }
            }
        }
    }
    // Changes state until the one he is in is the one that follows.
    for (;;) {
        s32 state = self->state;
        s32 subState = self->subState;
        s32 contextSub;
        switch (state) {
        case PLAYER_STATE_HURT:
            // With a Lucky Charm left, Cross pressed in time ends the hit early.
            if (HasLuckyCharm() && (pad->pressed & PAD_BUTTON_CROSS)) {
                ClearPadPressedBits(pad, PAD_BUTTON_CROSS);
                self->recoverPressTime = g_gameClock.time;
            }
            if (self->pressArmed && g_gameClock.time - self->recoverPressTime < g_hurtRecoverPressWindow[0]) {
                RunPlayerHurtCallback(self);
                state = self->state;
                subState = self->subState;
            }
            break;
        case PLAYER_STATE_STAND:
            if ((self->caneMode == PLAYER_CANE_MODE_FOREHAND_RECOIL
                 || self->caneMode == PLAYER_CANE_MODE_BACKHAND_RECOIL) && !self->nextAttackAllowed) {
                break;
            }
            if (jump) {
                state = PLAYER_STATE_AIR;
                subState = PLAYER_SUBSTATE_JUMP;
                break;
            }
            if (walkedOff) {
                state = PLAYER_STATE_AIR;
                subState = PLAYER_SUBSTATE_FALL;
                break;
            }
            if (divePressed && (GetUsableVaultRewards() & VAULT_REWARD_DIVE)) {
                state = PLAYER_STATE_DIVE;
                subState = PLAYER_SUBSTATE_DIVE;
                break;
            }
            if (circleHeld) {
                contextSub = ChooseNearbyPlayerTarget(self, NULL, &self->contextMode);
                if (contextSub != PLAYER_SUBSTATE_NONE) {
                    state = PLAYER_STATE_CONTEXT;
                    subState = contextSub;
                    break;
                }
                if (pad->pressed & PAD_BUTTON_CIRCLE) {
                    PlayCircleRefusedSound(self);
                }
            }
            if (toggleBinocucom) {
                state = PLAYER_STATE_BINOCUCOM;
                subState = PLAYER_SUBSTATE_BINOCUCOM_RAISE;
                break;
            }
            if (stickPushed) {
                state = PLAYER_STATE_RUN;
                subState = PLAYER_SUBSTATE_NONE;
            }
            break;
        case PLAYER_STATE_RUN:
            if (jump) {
                state = PLAYER_STATE_AIR;
                subState = PLAYER_SUBSTATE_JUMP;
                self->jumpKind = PLAYER_JUMP_KIND_RUNNING;
                break;
            }
            if (walkedOff) {
                state = PLAYER_STATE_AIR;
                subState = PLAYER_SUBSTATE_FALL;
                break;
            }
            if (divePressed && (GetUsableVaultRewards() & VAULT_REWARD_DIVE)) {
                state = PLAYER_STATE_DIVE;
                subState = PLAYER_SUBSTATE_DIVE;
                break;
            }
            if (circleHeld) {
                contextSub = ChooseNearbyPlayerTarget(self, NULL, &self->contextMode);
                if (contextSub != PLAYER_SUBSTATE_NONE) {
                    state = PLAYER_STATE_CONTEXT;
                    subState = contextSub;
                    break;
                }
                if (pad->pressed & PAD_BUTTON_CIRCLE) {
                    PlayCircleRefusedSound(self);
                }
            }
            if (toggleBinocucom) {
                state = PLAYER_STATE_BINOCUCOM;
                subState = PLAYER_SUBSTATE_BINOCUCOM_RAISE;
                break;
            }
            if (!stickPushed) {
                state = PLAYER_STATE_STAND;
                subState = PLAYER_SUBSTATE_NONE;
            }
            break;
        case PLAYER_STATE_STRAFE:
            if (jump) {
                state = PLAYER_STATE_AIR;
                subState = PLAYER_SUBSTATE_JUMP;
                break;
            }
            if (walkedOff) {
                state = PLAYER_STATE_AIR;
                subState = PLAYER_SUBSTATE_FALL;
                break;
            }
            if (circleHeld) {
                contextSub = ChooseNearbyPlayerTarget(self, NULL, &self->contextMode);
                if (contextSub != PLAYER_SUBSTATE_NONE) {
                    state = PLAYER_STATE_CONTEXT;
                    subState = contextSub;
                    break;
                }
                if (pad->pressed & PAD_BUTTON_CIRCLE) {
                    PlayCircleRefusedSound(self);
                }
            }
            if (toggleBinocucom) {
                state = PLAYER_STATE_BINOCUCOM;
                subState = PLAYER_SUBSTATE_BINOCUCOM_RAISE;
                break;
            }
            state = PLAYER_STATE_STAND;
            subState = PLAYER_SUBSTATE_NONE;
            break;
        case PLAYER_STATE_AIR: {
            // Neither a leap to a target nor a Dive Collection can be broken off.
            s32 canAct = !(subState == PLAYER_SUBSTATE_LEAP_TO_SPIRE || subState == PLAYER_SUBSTATE_LEAP_TO_RAIL
                           || subState == PLAYER_SUBSTATE_LEAP_TO_POINT || subState == PLAYER_SUBSTATE_LEAP_TO_CURVE
                           || subState == PLAYER_SUBSTATE_LEAP_TO_HOOK || subState == PLAYER_SUBSTATE_LEAP_TO_CLIMB
                           || subState == PLAYER_SUBSTATE_DIVE_COLLECTION)
                && (subState != PLAYER_SUBSTATE_BARREL_EXIT || g_gameClock.time - self->subStateStartTime > 0.05f);
            if (canAct) {
                if (pad->pressed & PAD_BUTTON_CIRCLE) {
                    ClearPadPressedBits(pad, PAD_BUTTON_CIRCLE);
                    SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
                    subState = ChoosePlayerLeapTarget(self, NULL);
                    break;
                }
                if ((subState != PLAYER_SUBSTATE_LAUNCHED || self->airSteerSpeed != 0.0f) && (pad->pressed & PAD_BUTTON_SQUARE)) {
                    SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
                    subState = PLAYER_SUBSTATE_JUMP_ATTACK;
                    ClearPadPressedBits(pad, PAD_BUTTON_SQUARE);
                    break;
                }
            }
            if (canAct && divePressed && (GetUsableVaultRewards() & VAULT_REWARD_DIVE_COLLECTION)) {
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
                subState = PLAYER_SUBSTATE_DIVE_COLLECTION;
                break;
            }
            if (jump) {
                subState = PLAYER_SUBSTATE_JUMP;
                // Slow motion lasts into the next jump only while Triangle is held, or for good
                // once he has Perpetual Slow Motion.
                if (GetUsableVaultRewards() & VAULT_REWARD_PERPETUAL_SLOW) {
                    break;
                }
                if (!(pad->buttons & PAD_BUTTON_TRIANGLE)) {
                    self->slowMotionOn = 0;
                }
                break;
            }
            if (doubleJump) {
                subState = PLAYER_SUBSTATE_DOUBLE_JUMP;
            }
            break;
        }
        case PLAYER_STATE_SWING:
        case PLAYER_STATE_CLIMB:
            if (jump) {
                state = PLAYER_STATE_AIR;
                subState = PLAYER_SUBSTATE_JUMP;
                self->jumpKind = PLAYER_JUMP_KIND_FROM_HOLD;
            }
            break;
        case PLAYER_STATE_CONTEXT:
            if (self->contextMode == PLAYER_CONTEXT_MODE_BARREL) {
                if (jump) {
                    state = PLAYER_STATE_AIR;
                    subState = PLAYER_SUBSTATE_BARREL_EXIT;
                }
                break;
            }
            if (jump) {
                state = PLAYER_STATE_AIR;
                subState = PLAYER_SUBSTATE_JUMP;
                break;
            }
            if (self->contextMode == PLAYER_CONTEXT_MODE_RAIL || self->contextMode == PLAYER_CONTEXT_MODE_SPIRE) {
                break;
            }
            if (divePressed && (GetUsableVaultRewards() & VAULT_REWARD_DIVE)) {
                state = PLAYER_STATE_DIVE;
                subState = PLAYER_SUBSTATE_DIVE;
                break;
            }
            if (walkedOff) {
                state = PLAYER_STATE_AIR;
                subState = PLAYER_SUBSTATE_FALL;
                break;
            }
            // The other moves last as long as Circle is held.
            if (pad->buttons & PAD_BUTTON_CIRCLE) {
                break;
            }
            if (g_padSelectFlags & PAD_SELECT_MENU) {
                break;
            }
            state = ChoosePlayerGroundState(self);
            subState = PLAYER_SUBSTATE_NONE;
            break;
        case PLAYER_STATE_LEDGE_HANG:
            if (jump) {
                state = PLAYER_STATE_AIR;
                subState = PLAYER_SUBSTATE_JUMP;
                self->jumpKind = PLAYER_JUMP_KIND_FROM_LEDGE;
            }
            break;
        case PLAYER_STATE_BINOCUCOM:
            if (toggleBinocucom) {
                if (self->subState == PLAYER_SUBSTATE_BINOCUCOM_LOOK) {
                    subState = PLAYER_SUBSTATE_BINOCUCOM_LOWER;
                    PopStackElement(&g_elementStack);
                    break;
                }
            } else if (self->subState == PLAYER_SUBSTATE_BINOCUCOM_LOOK) {
                BinocucomScreen* screen = &g_binocucomScreen;
                if (screen->state == BINOCUCOM_STATE_OFF
                    || (screen->state == BINOCUCOM_STATE_CONVERSATION && screen->sequence
                        && screen->sequence->state == SEQUENCE_STATE_CLOSING)) {
                    subState = PLAYER_SUBSTATE_BINOCUCOM_LOWER;
                    break;
                }
            }
            // The times he takes where he has no animation for it.
            if (self->subState == PLAYER_SUBSTATE_BINOCUCOM_RAISE && !self->binocucomRaiseAnim
                && g_gameClock.time - self->subStateStartTime >= 0.5f) {
                subState = PLAYER_SUBSTATE_BINOCUCOM_LOOK;
                break;
            }
            if (self->subState == PLAYER_SUBSTATE_BINOCUCOM_LOWER && !self->binocucomLowerAnim
                && g_gameClock.time - self->subStateStartTime >= 0.25f) {
                state = PLAYER_STATE_STAND;
                subState = PLAYER_SUBSTATE_NONE;
            }
            break;
        case PLAYER_STATE_ROLL:
            if (!(pad->buttons & PAD_BUTTON_TRIANGLE) && g_gameClock.time - self->stateStartTime > g_rollMinDuration) {
                subState = PLAYER_SUBSTATE_ROLL_END;
                break;
            }
            self->heading = self->stickHeading;
            break;
        case PLAYER_STATE_DECOY:
        case PLAYER_STATE_STUN:
        case PLAYER_STATE_MINE:
            if (walkedOff) {
                state = PLAYER_STATE_AIR;
                subState = PLAYER_SUBSTATE_FALL;
            }
            break;
        }
        if (state == self->state && subState == self->subState) {
            break;
        }
        SetPlayerState(self, state, subState);
        toggleBinocucom = 0;
        jump = 0;
        doubleJump = 0;
    }
    HandlePlayerSquareButton(self, pad);
    switch (self->state) {
    case PLAYER_STATE_STRAFE:
        SetStrafeVelocityFromStick(self, self->strafeClips, self->strafeBlend, self->stickHeading, self->stickLevel);
        break;
    case PLAYER_STATE_RUN:
        SetGaitBlendFromStick(self->stickHeading, self->stickLevel, self, self->runClips, self->runBlend);
        break;
    case PLAYER_STATE_HURT:
    case PLAYER_STATE_DIVE:
        // The animation's own motion carries him.
        self->headingVelocity = g_zeroVector;
        if (self->stateAnimPlayer) {
            AnimationPlayer* animPlayer = self->stateAnimPlayer;
            AnimationTrack* track = animPlayer->anim->rootMotionTrack;
            if (track) {
                PositionCurve* curve = track->pos;
                if (curve) {
                    Vec4 velocity;
                    curve->vt->evaluate(curve, self, animPlayer->time, animPlayer->speed, 0, NULL, &velocity);
                    Vu0::Q(self->headingVelocity) = Vu0::MulX(Vu0::Q(velocity), Vu0::Scalar(-1.0f));
                }
            }
        }
        break;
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

// Which end of a contact a body is: 0 when it is end 0's, else 1.
static inline s32 ContactEndOf(BodyContact* contact, Collider* body)
{
    return contact->end[0].body != body;
}

// How far through its clip the state's animation is (0 to 1), read g_phaseTimeOffset ahead.
static inline f32 StateAnimationPhase(Player* self)
{
    AnimationPlayer* animPlayer = self->stateAnimPlayer;
    return WrapModulo((animPlayer->time + g_phaseTimeOffset * animPlayer->speed) / animPlayer->anim->length, 1.0f);
}

// Turns Sly to the lock his key goes to, or to the camera.
static inline void FaceKeySceneFocus(Player* self)
{
    Vec4 toFocus;
    if (self->keyLock) {
        Vu0::Q(toFocus) = Vu0::Sub(Vu0::Q(self->keyLock->worldPos), Vu0::Q(g_player->worldPos));
    } else {
        Vu0::Q(toFocus) = Vu0::Sub(Vu0::Q(g_camera->position), Vu0::Q(g_player->worldPos));
    }
    self->heading = ArctangentOfRatio(toFocus.y, toFocus.x);
}

// Sly's update for a frame, after his pose and his motion are known: his state's own update, the
// catch of a hook or a climbable his cane reaches for, and the hits of what struck him.
void UpdatePlayer(Player* self, f32 dt)
{
    UpdateCharacter(self, dt);
    ApplyPendingPlayerStateRequest(self);
    if (HasSelfDrivenPoseSource(self)) {
        UpdatePlayerWhileAnimationDriven(self);
    }
    if (self->pulseActive && self->state != PLAYER_STATE_HURT
        && self->pulseFadeDuration < g_gameClock.time - self->pulseFadeStart) {
        self->pulseActive = 0;
    }
    switch (self->state) {
    case PLAYER_STATE_RUN: {
        UpdateGaitBlendWeights(self, self->runClips, self->runBlend, self->stateAnimPlayer);
        f32 phase = StateAnimationPhase(self);
        PlayFootstepSound(self, &self->footstepCues[FOOTSTEP_GAIT_RUN], phase);
        break;
    }
    case PLAYER_STATE_STRAFE: {
        UpdateStrafeBlendWeights(self, self->strafeClips, self->strafeBlend);
        f32 phase = StateAnimationPhase(self);
        PlayFootstepSound(self, &self->footstepCues[FOOTSTEP_GAIT_STRAFE], phase);
        break;
    }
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
        Vu0::Q(self->ledgeSlack) = ApproachPointWithRamp(Vu0::Q(self->ledgeSlack), Vu0::Q(g_zeroVector), dt,
                                                         &g_ledgeSlackRamp, NULL);
        TransformPointBetweenFrames(self->ledgeCollider, NULL, &self->ledgeLocalPoint, &ledgePoint);
        if (!ComputeLedgeFacing(self, self->ledgeCollider, &ledgePoint, self->ledgeKind,
                                          self->ledgeFeature, &self->ledgeFacing)) {
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
            break;
        }
        self->heading = ArctangentOfRatio(-self->ledgeFacing.y, -self->ledgeFacing.x);
        break;
    }
    case PLAYER_STATE_KEY_SCENE:
        FaceKeySceneFocus(self);
        break;
    case PLAYER_STATE_HURT:
        UpdatePlayerHurt(self);
        break;
    case PLAYER_STATE_BINOCUCOM:
        self->heading = g_camera->targetController.yaw;
        break;
    case PLAYER_STATE_ROLL:
        if (self->subState == PLAYER_SUBSTATE_ROLL_END) {
            if (g_uprightThreshold < self->rot.r[2].z) {
                s32 slow =
                    Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(self->spin),
                                                      Vu0::Q(self->spin)))) < g_rollEndSpinThreshold;
                if (slow) {
                    SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
                }
            }
        } else if (self->subState == PLAYER_SUBSTATE_ROLL_AIRBORNE) {
            if (self->groundContact) {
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
    if (self->caneMode == PLAYER_CANE_MODE_REACH) {
        Vec4 hookPos;
        Vec4 reachPoints[3];
        Vec4 curvePoints[3];
        Vec4 closest;
        f32 along;
        f32 distance;
        f32 gap;
        if (self->swingHook) {
            GetObjectWorldPosition(self->swingHook, &hookPos);
            for (s32 i = 1; i < self->caneReachPointCount; i++) {
                MeasurePointToSegment(&hookPos, &self->caneReachPoints[i - 1], &self->caneReachPoints[i], &along, &distance);
                if (distance < self->aimTarget->radius + self->caneReachRadius) {
                    SetPlayerState(self, PLAYER_STATE_SWING, PLAYER_SUBSTATE_SWING);
                    break;
                }
            }
        } else if (self->climbable) {
            s32 i;
            for (i = 0; i < self->caneReachPointCount; i++) {
                TransformPointBetweenFrames(NULL, self->climbable->parent, &self->caneReachPoints[i], &reachPoints[i]);
                PathCurve* curve = self->climbable->curve;
                if (curve->vt->findNearestNearLength) {
                    curve->vt->findNearestNearLength(curve, &reachPoints[i], self->climbGrabPos, NULL,
                                                     &curvePoints[i], NULL, NULL, NULL);
                }
            }
            for (i = 1; i < self->caneReachPointCount; i++) {
                FindClosestPointsOnSegments(&reachPoints[i - 1], &reachPoints[i], &curvePoints[i - 1],
                                            &curvePoints[i], &hookPos.x, &gap, &closest);
                if (gap < self->caneReachRadius) {
                    SetPlayerState(self, PLAYER_STATE_CLIMB, PLAYER_SUBSTATE_CLIMB_GRAB);
                    break;
                }
            }
        }
    }
    // What struck him knocks him back, in the way the part of it that struck him says.
    if (self->hittingPartContacts) {
        for (BodyContact* contact = self->hittingPartContacts; contact; contact = contact->next) {
            Collider* part = contact->end[1 - ContactEndOf(contact, self)].part;
            while (part && part->partMode == PART_MODE_NONE) {
                part = (Collider*)part->parent;
            }
            if (part && (part->partMode == PART_MODE_COPY || part->partMode == PART_MODE_MOVE)) {
                HitRequest hit;
                InitHitRequest(&hit, HIT_KIND_KNOCKBACK, part);
                for (; part; part = (Collider*)part->parent) {
                    if (part->descriptor()->prepareHit(part, contact, &hit)) {
                        break;
                    }
                }
                self->descriptor()->applyHit(self, &hit);
            }
        }
        FreePooledContactChain(self->world, self->hittingPartContacts);
        self->hittingPartContacts = NULL;
    }
    UpdatePlayerSpin(self);
    PosePlayerBody(self);
    RecordPlayerSafePlace(self);
    RunPlayerPendingInteractions(self);
}

// While an animation carries Sly, he lets go of a hook, uncurls from a roll and, unless in a move
// of its own, runs or stands as fast as it carries him.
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
    case PLAYER_STATE_AIR:
    case PLAYER_STATE_SWING:
    case PLAYER_STATE_ROLL:
    case PLAYER_STATE_DECOY:
    case PLAYER_STATE_STUN:
    case PLAYER_STATE_MINE:
        break;
    case PLAYER_STATE_HURT:
    case PLAYER_STATE_BINOCUCOM:
        Vu0::Q(self->headingVelocity) = Vu0::Zero();
        break;
    default: {
        f32 heading;
        f32 speed;
        ComputeFollowSteering(g_gameClock.dt, self->heading, self, NULL, NULL, &heading, NULL, &speed);
        state = PLAYER_STATE_STAND;
        if (speed > 0.0f) {
            state = PLAYER_STATE_RUN;
        }
        self->heading = heading;
        Vu0::Q(self->headingVelocity) = Vu0::FromFloats(-speed, 0.0f, 0.0f);
        SetPlayerState(self, state, PLAYER_SUBSTATE_NONE);
        break;
    }
    }
}

// Selects the collision shape of the state Sly is in, or the standing one where that has none. A roll
// keeps the ball it set up.
void SelectPlayerStateShape(Player* self)
{
    Collider* shape;
    switch (self->state) {
    case PLAYER_STATE_CONTEXT:
        if ((self->contextMode == PLAYER_CONTEXT_MODE_SNEAK && self->subState == PLAYER_SUBSTATE_CONTEXT_ENTER)
            || self->contextMode == PLAYER_CONTEXT_MODE_VAULT) {
            shape = self->subStateShapes[PLAYER_SUBSTATE_CONTEXT_ENTER];
        } else {
            shape = self->contextModeShapes[self->contextMode];
        }
        break;
    case PLAYER_STATE_HURT: {
        s32 subState = self->subState;
        if (subState != PLAYER_SUBSTATE_NONE) {
            shape = self->subStateShapes[subState];
            if (!shape) {
                do {
                    subState = g_hurtShapeFallbacks[subState - PLAYER_SUBSTATE_HURT_RECOVER];
                    if (subState == PLAYER_SUBSTATE_NONE) {
                        break;
                    }
                    shape = self->subStateShapes[subState];
                } while (!shape);
            }
        }
        break;
    }
    case PLAYER_STATE_AIR:
        switch (self->subState) {
        case PLAYER_SUBSTATE_LEAP_TO_CURVE:
        case PLAYER_SUBSTATE_LEAP_TO_POINT:
            shape = self->subStateShapes[PLAYER_SUBSTATE_CONTEXT_ENTER];
            break;
        default:
            shape = self->stateShapes[self->state];
            break;
        }
        break;
    default:
        shape = self->stateShapes[self->state];
        break;
    case PLAYER_STATE_ROLL:
        return;
    }
    if (!shape) {
        shape = self->stateShapes[PLAYER_STATE_STAND];
    }
    SetCharacterTargetShape(self, shape, 0);
}

// The parts of Sly that can move with the ground under him (SetPlayerPartLayers).
#define PLAYER_PART_LAYER_BODY 1 // his body and his hands (PosePlayerBody)
#define PLAYER_PART_LAYER_FEET 2 // his feet (ProbePlayerFootGround)

// Lets the parts of Sly in layers sway with the ground under him, and holds the others to his clips.
void SetPlayerPartLayers(Player* self, s32 layers)
{
    if (self->bodyOffset) {
        s32 body = layers & PLAYER_PART_LAYER_BODY;
        self->bodyOffset->positionMode = body ? POSE_SOURCE_MODE_RAMP_HOLD : POSE_SOURCE_MODE_UNSET;
        self->leftHandOffset->positionMode = body ? POSE_SOURCE_MODE_RAMP_HOLD : POSE_SOURCE_MODE_UNSET;
        self->rightHandOffset->positionMode = body ? POSE_SOURCE_MODE_RAMP_HOLD : POSE_SOURCE_MODE_UNSET;
        s32 feet = layers & PLAYER_PART_LAYER_FEET;
        self->leftFootOffset->positionMode = feet ? POSE_SOURCE_MODE_RAMP_HOLD : POSE_SOURCE_MODE_UNSET;
        self->rightFootOffset->positionMode = feet ? POSE_SOURCE_MODE_RAMP_HOLD : POSE_SOURCE_MODE_UNSET;
        self->bodyRoot->descriptor()->chooseActivePoseSources(self->bodyRoot);
        self->leftHand->descriptor()->chooseActivePoseSources(self->leftHand);
        self->rightHand->descriptor()->chooseActivePoseSources(self->rightHand);
        self->leftFoot->descriptor()->chooseActivePoseSources(self->leftFoot);
        self->rightFoot->descriptor()->chooseActivePoseSources(self->rightFoot);
    }
}

// Stops the animation of Sly's state, a clip or a walk of his state graph.
static inline void StopPlayerAnimation(Player* self)
{
    if (self->stateAnimPlayer) {
        StopAnimationPlayer(self->stateAnimPlayer);
        self->stateAnimPlayer = NULL;
    } else if (self->stateWalker) {
        DestroyStateWalker(self->stateWalker);
        self->stateWalker = NULL;
    }
}

// Makes v unit length, or sets it to fallback when it is shorter than 0.0001. Returns its old length.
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

// Sets whether landingPoseSource carries Sly through a leap to a target
// (POSE_SOURCE_MODE_TIMED_BLEND) or leaves him alone (POSE_SOURCE_MODE_UNSET).
static inline void SetSelfPoseMode(Player* self, s32 mode)
{
    self->landingPoseSource->positionMode = mode;
    self->descriptor()->chooseActivePoseSources(self);
}

// Lets Sly's hand and his cane go from the hook.
static inline void ReleaseHookPoses(Player* self)
{
    self->hookHandPose->positionMode = POSE_SOURCE_MODE_UNSET;
    self->hookHandPose->rotationMode = POSE_SOURCE_MODE_UNSET;
    self->rightHand->descriptor()->chooseActivePoseSources(self->rightHand);
    self->hookCanePose->rotationMode = POSE_SOURCE_MODE_UNSET;
    self->cane->descriptor()->chooseActivePoseSources(self->cane);
}

// Holds Sly's hand and his cane on the hook (hookHandPose, hookCanePose).
static inline void HoldHookPoses(Player* self)
{
    self->hookHandPose->positionMode = POSE_SOURCE_MODE_SNAP;
    self->hookHandPose->rotationMode = POSE_SOURCE_MODE_SNAP;
    self->rightHand->descriptor()->chooseActivePoseSources(self->rightHand);
    self->hookCanePose->rotationMode = POSE_SOURCE_MODE_SNAP;
    self->cane->descriptor()->chooseActivePoseSources(self->cane);
}

// Takes hold of a hook, a climbable, a spire or a rail: tells its script, then listens to hear
// when it goes away. The script may change what he holds.
template <class T>
static inline void ListenToGrabbedObject(Player* self, T*& slot)
{
    TriggerScriptEvent(slot, SCRIPT_EVENT_ACTIVATED, 0, NULL);
    T* object = slot;
    object->desc->addListener(object, self);
}

// Lets go of what ListenToGrabbedObject took hold of.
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
    if (object) {
        object->desc->removeFromParent(object);
    }
}

// Lets go of the barrel Sly leapt at or was in, which collides with him again.
static inline void ReleaseBarrel(Player* self)
{
    Barrel* barrel = self->barrel;
    self->barrel = NULL;
    InitContactPairFlags(barrel->world, barrel);
}

// Turns Sly to the camera.
static inline void FaceCamera(Player* self)
{
    Vec4 toCamera;
    Vu0::Q(toCamera) = Vu0::Sub(Vu0::Q(g_camera->position), Vu0::Q(self->worldPos));
    self->heading = ArctangentOfRatio(toCamera.y, toCamera.x);
}

// Uses Sly's own camera zone for a sneak along a target that has none, and attaches the zone to what
// the target is on.
template <class T>
static inline void TakeOwnSneakCameraZone(Player* self, T*& target)
{
    self->forcedCameraZone = self->ownCameraZone;
    ResetPlayerCameraZone(self);
    CameraZone* zone = self->forcedCameraZone;
    zone->desc->reparent(zone, target->parent);
}

// Puts Sly in a state and a sub-state: undoes what the old ones set up, sets up the new ones and
// starts their animation, a clip from its beginning or an entry of his state graph.
void SetPlayerState(Player* self, s32 state, s32 subState)
{
    StateGraph* walkerGraph = NULL;
    s32 entrySound = SOUND_EFFECT_NONE;
    f32 animStart = 0.0f;
    Animation* stateAnim = NULL;
    f32 animSpeed = 1.0f;
    s32 animFlags = 1;
    s32 partLayers = 0;
    s32 walkerEntry = STATE_WALKER_KEY_NONE;
    s32 keepPlaying = 0;

    if (self->state == state && self->subState == subState) {
        return;
    }
    self->pendingFlags &= ~PLAYER_PENDING_STATE;
    if (self->state != state) {
        switch (self->state) {
        case PLAYER_STATE_AIR:
            self->penalizedTarget = NULL;
            if (state != PLAYER_STATE_SWING && state != PLAYER_STATE_CLIMB) {
                StartSoundEffect(SOUND_EFFECT_LAND, NULL, self, NULL, 1000.0f, 500.0f, 0.7f, 0.0f, 0.0f, NULL, NULL);
            }
            self->jumpKind = PLAYER_JUMP_KIND_NONE;
            if (self->caneMode == PLAYER_CANE_MODE_REACH && state != PLAYER_STATE_CLIMB && state != PLAYER_STATE_SWING) {
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            }
            if (!self->liquidVolume) {
                TriggeredEffect* effect = NULL;
                switch (state) {
                case PLAYER_STATE_CONTEXT:
                    switch (self->contextMode) {
                    case PLAYER_CONTEXT_MODE_RAIL:
                    case PLAYER_CONTEXT_MODE_SPIRE:
                        effect = self->perchLandingEffect;
                        break;
                    case PLAYER_CONTEXT_MODE_SNEAK:
                    case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
                    case PLAYER_CONTEXT_MODE_INVISIBLE:
                    case PLAYER_CONTEXT_MODE_REACH:
                    case PLAYER_CONTEXT_MODE_VAULT:
                        effect = self->landingEffect;
                        break;
                    }
                    break;
                case PLAYER_STATE_STAND:
                case PLAYER_STATE_RUN:
                case PLAYER_STATE_STRAFE:
                case PLAYER_STATE_KEY_SCENE:
                case PLAYER_STATE_DIVE:
                case PLAYER_STATE_BINOCUCOM:
                    effect = self->landingEffect;
                    break;
                }
                if (effect) {
                    TriggerEffect(effect);
                }
            }
            // Landing ends slow motion, but not once he has Perpetual Slow Motion.
            if (!(GetUsableVaultRewards() & VAULT_REWARD_PERPETUAL_SLOW)) {
                self->slowMotionOn = 0;
            }
            break;
        case PLAYER_STATE_STRAFE:
            self->strafeSide = STRAFE_SIDE_NONE;
            break;
        case PLAYER_STATE_SWING:
            if (state == PLAYER_STATE_AIR) {
                self->penalizedTarget = self->swingHook;
            }
            StopListeningToGrabbedObject(self, self->swingHook);
            self->releasedHook = self->swingHook;
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            ReleaseHookPoses(self);
            SetCharacterArmReachLimit(self, 1);
            if (self->hookAttachment) {
                ColliderAttachment* link = self->hookAttachment;
                RemoveColliderAttachment(link->target, link);
                ReleaseColliderAttachments(self->world, self->hookAttachment);
                self->hookAttachment = NULL;
            }
            ResetTrailRing(&self->trail);
            break;
        case PLAYER_STATE_CLIMB: {
            if (state == PLAYER_STATE_AIR) {
                self->penalizedTarget = self->climbable;
            }
            StopListeningToGrabbedObject(self, self->climbable);
            SetContactForcedWithOwner(self, self->climbable, 0);
            self->releasedClimbable = self->climbable;
            self->releasedClimbablePos = self->climbGrabPos;
            s32 caneMode = PLAYER_CANE_MODE_NONE;
            if (state == PLAYER_STATE_AIR && self->caneClimbReleaseAnim) {
                caneMode = PLAYER_CANE_MODE_CLIMB_RELEASE;
            }
            SetPlayerCaneMode(self, caneMode);
            Vu0::Q(self->poseOffset) = Vu0::Sub(Vu0::Q(self->focusPoint), Vu0::Q(self->pos));
            self->poseOffset.z = 0.0f;
            ResetTrailRing(&self->trail);
            break;
        }
        case PLAYER_STATE_LEDGE_HANG:
            SetContactForcedWithOwner(self, self->ledgeCollider, 0);
            self->ledgeCollider = NULL;
            break;
        case PLAYER_STATE_HURT:
            self->hurtExitMark = -1;
            if (self->tailChain) {
                self->tailChain->gravity = g_zeroVector;
            }
            if (self->maskTailChain) {
                self->maskTailChain->gravity = g_zeroVector;
            }
            self->collector.pickupReachActive = 1;
            ResetTrailRing(&self->trail);
            self->pulseFadeStart = g_gameClock.time;
            break;
        case PLAYER_STATE_CONTEXT:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_BARREL:
                StopPlayerAnimation(self);
                StartSoundEffect(SOUND_EFFECT_BARREL_EXIT, NULL, self, NULL, SOUND_DEFAULT_FAR_RANGE,
                                 SOUND_DEFAULT_NEAR_RANGE, 1.0f, 0.0f, 0.0f, NULL, NULL);
                SetBarrelOccupied(self->barrel, 0);
                break;
            case PLAYER_CONTEXT_MODE_SPIRE:
                StopListeningToGrabbedObject(self, self->spire);
                SetContactForcedWithOwner(self, self->spire, 0);
                self->barrel = NULL;
                break;
            case PLAYER_CONTEXT_MODE_RAIL:
                StopListeningToGrabbedObject(self, self->rail);
                SetContactForcedWithOwner(self, self->rail, 0);
                self->barrel = NULL;
                break;
            case PLAYER_CONTEXT_MODE_REACH:
                if (self->caneMode == PLAYER_CANE_MODE_REACH && state != PLAYER_STATE_CLIMB && state != PLAYER_STATE_SWING) {
                    SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
                }
                break;
            case PLAYER_CONTEXT_MODE_VAULT: {
                // He steps away from it to the side.
                PlacedObject* vault = self->vault;
                self->heading = WrapAngle(ArctangentOfRatio(vault->worldRot.r[0].y, vault->worldRot.r[0].x) + 1.0f);
                self->vault = NULL;
                break;
            }
            default:
                self->barrel = NULL;
                break;
            }
            if (state == PLAYER_STATE_AIR) {
                if (self->sneakCurve) {
                    self->penalizedTarget = self->sneakCurve;
                } else if (self->sneakPoint) {
                    self->penalizedTarget = self->sneakPoint;
                } else if (self->spire) {
                    self->penalizedTarget = self->spire;
                } else if (self->rail) {
                    self->penalizedTarget = self->rail;
                } else {
                    self->penalizedTarget = NULL;
                }
            }
            self->strafeSide = STRAFE_SIDE_NONE;
            self->contextMode = PLAYER_CONTEXT_MODE_NONE;
            self->sneakCurve = NULL;
            self->sneakPoint = NULL;
            self->spire = NULL;
            self->rail = NULL;
            if (self->forcedCameraZone) {
                SetCameraZoneForcedState(self->forcedCameraZone, CAMERA_ZONE_STATE_OFF);
                self->forcedCameraZone = NULL;
            }
            self->cameraSpringMode = CAMERA_SPRING_NORMAL;
            if (self->soundLevelEntry) {
                ReleaseSoundLevel(self->soundLevelEntry);
                self->soundLevelEntry = NULL;
            }
            RemoveFromParentIfAny(self->invisibilityObject);
            break;
        case PLAYER_STATE_SCRIPTED:
            SetColliderAnchors(self, ANCHOR_FREE, NULL, ANCHOR_LOCKED, NULL);
            SetColliderBodyUntouchable(self, 0);
            break;
        case PLAYER_STATE_DIVE:
            self->aimTarget = NULL;
            self->swingHook = NULL;
            RemoveFromParentIfAny(self->attackVolumes[ATTACK_VOLUME_DIVE]);
            break;
        case PLAYER_STATE_BINOCUCOM:
            RemoveCameraControllers(g_camera, CAMERA_MATCH_ALL, CAMERA_PRIORITY_TARGET, &g_camera->targetController, self, NULL);
            if (g_binocucomScreen.open) {
                PopStackElement(&g_elementStack);
            }
            break;
        case PLAYER_STATE_KEY_SCENE:
            self->keyLock = NULL;
            self->descriptor()->setKeySceneMode(self, KEY_SCENE_MODE_NONE);
            break;
        case PLAYER_STATE_STAND:
            switch (self->caneMode) {
            case PLAYER_CANE_MODE_FOREHAND_STANDING:
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_FOREHAND);
                break;
            case PLAYER_CANE_MODE_BACKHAND_STANDING:
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_BACKHAND);
                break;
            case PLAYER_CANE_MODE_FOREHAND_RECOIL:
            case PLAYER_CANE_MODE_BACKHAND_RECOIL:
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
                break;
            }
            break;
        case PLAYER_STATE_RUN:
            break;
        case PLAYER_STATE_ROLL:
            self->colliderFlags &= ~COLLIDER_FLAG_SPHERE;
            self->meshMotion = self->savedMeshMotion;
            if (self->stateShapes[PLAYER_STATE_ROLL]) {
                SetCharacterTargetShape(self, self->stateShapes[PLAYER_STATE_ROLL], 1);
            }
            break;
        }

        switch (state) {
        case PLAYER_STATE_STAND:
            walkerEntry = PLAYER_WALKER_ENTRY_STAND;
            self->edgeEntered = 0;
            walkerGraph = self->stateGraph;
            if (self->state == PLAYER_STATE_AIR) {
                s32 hard = self->landHard;
                if (hard == -1) {
                    // He lands hard after a long time in the air.
                    f32 limit = 0.95f;
                    if (self->subState == PLAYER_SUBSTATE_DOUBLE_JUMP) {
                        limit = 1.25f;
                    }
                    hard = limit < g_gameClock.time - self->stateStartTime;
                }
                // Bug: takes a graph without the entry (-1) for one that has it, and one whose first state
                // it is (0) for one without.
                if (hard == 1 && FindGraphStateIndex(walkerGraph, PLAYER_WALKER_ENTRY_LAND_HARD)) {
                    walkerEntry = PLAYER_WALKER_ENTRY_LAND_HARD;
                } else if (FindGraphStateIndex(walkerGraph, PLAYER_WALKER_ENTRY_LAND)) {
                    walkerEntry = PLAYER_WALKER_ENTRY_LAND;
                }
            }
            partLayers = PLAYER_PART_LAYER_BODY | PLAYER_PART_LAYER_FEET;
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            break;
        case PLAYER_STATE_RUN:
            stateAnim = self->runBlend;
            break;
        case PLAYER_STATE_STRAFE:
            stateAnim = self->strafeBlend;
            break;
        case PLAYER_STATE_AIR:
            if (self->jumpKind == PLAYER_JUMP_KIND_NONE) {
                self->jumpKind = PLAYER_JUMP_KIND_STANDING;
            }
            self->landHard = -1;
            self->canDoubleJump = 0;
            self->airEntryMark = F32_MAX;
            break;
        case PLAYER_STATE_SWING: {
            self->swingSpentPush = PLAYER_SUBSTATE_NONE;
            self->swingTowardWeight = self->swingPushWeight = 1.0f;
            stateAnim = self->swingBlend;
            self->swingPushTime = g_gameClock.time;
            animStart = 0.5f;
            SetCharacterArmReachLimit(self, 0);
            animSpeed = 0.0f;
            HoldHookPoses(self);
            // The hand and the cane start from where they are and settle on the hook.
            Vec4 handPos;
            Mat3 handRot;
            Mat3 caneRot;
            f32 heading;
            ComputeHookArmPose(self, &handPos, &handRot, &caneRot);
            Vu0::Q(self->swingArmOffset) = Vu0::Sub(Vu0::Q(self->rightHand->pos), Vu0::Q(handPos));
            ComputeTurnBetweenRotations(&handRot, &self->rightHand->rot, &self->swingArmRotation);
            ComputeTurnBetweenRotations(&caneRot, &self->cane->rot, &self->swingCaneRotation);
            ListenToGrabbedObject(self, self->swingHook);
            GetHookHeading(self, &heading);
            f32 back = WrapAngle(heading + PI);
            s32 facing = SWING_FACING_FORWARD;
            if (self->swingHook) {
                facing = self->swingHook->swingFacing;
            }
            switch (facing) {
            case SWING_FACING_REVERSED:
                self->heading = back;
                self->swingReversed = 1;
                break;
            case SWING_FACING_FORWARD:
                self->heading = heading;
                self->swingReversed = 0;
                break;
            case SWING_FACING_BY_STICK:
                if (fabsf(WrapAngle(heading - self->stickHeading)) < HALF_PI) {
                    self->heading = heading;
                    self->swingReversed = 0;
                } else {
                    self->heading = back;
                    self->swingReversed = 1;
                }
                break;
            }
            entrySound = self->swingHook->grabSound;
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_HOOK);
            // His weight pulls on what the hook hangs from, if a spring holds that.
            for (Collider* collider = (Collider*)self->swingHook->parent; collider; collider = (Collider*)collider->parent) {
                if (collider->desc->flags & CLASS_FLAG_COLLIDER) {
                    if ((collider->linearAnchor.mode != ANCHOR_LOCKED && collider->positionSource
                         && collider->positionSource->positionMode == POSE_SOURCE_MODE_SPRING)
                        || (collider->angularAnchor.mode != ANCHOR_LOCKED && collider->rotationSource
                            && collider->rotationSource->rotationMode == POSE_SOURCE_MODE_SPRING)) {
                        ColliderAttachment* attachment = TakeColliderAttachment(self->world);
                        attachment->owner = self;
                        attachment->target = collider;
                        AddColliderAttachment(collider, attachment);
                        self->hookAttachment = attachment;
                        break;
                    }
                }
            }
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            ComputePlayerSwingAcceleration(self);
            break;
        }
        case PLAYER_STATE_CLIMB: {
            ListenToGrabbedObject(self, self->climbable);
            SetContactForcedWithOwner(self, self->climbable, 1);
            self->pathStickSide = PATH_STICK_NONE;
            Climbable* climbable = self->climbable;
            PathCurve* curve = climbable->curve;
            Vec4 pathPoint;
            Vec4 refPoint;
            // Which way he climbs: as the climbable says, or up its slope.
            switch (climbable->climbFlip) {
            case CLIMB_FLIP_NONE:
                self->climbReversed = 0;
                break;
            case CLIMB_FLIP_FLIPPED:
                self->climbReversed = 1;
                break;
            default: {
                // Bug: takes the slope at climbPos, still the place of his last climb, not at climbGrabPos.
                if (curve->vt->sampleAtLength) {
                    curve->vt->sampleAtLength(curve, self->climbPos + g_climbProbeDistance, &pathPoint, NULL);
                    if (curve->vt->sampleAtLength) {
                        curve->vt->sampleAtLength(curve, self->climbPos - g_climbProbeDistance, &refPoint, NULL);
                    }
                }
                TransformPointBetweenFrames(self->climbable->parent, NULL, &pathPoint, &pathPoint);
                TransformPointBetweenFrames(self->climbable->parent, NULL, &refPoint, &refPoint);
                Vec4 dir;
                Vu0::Set(dir, NormalizeOrElse(Vu0::Sub(Vu0::Vec::Of(pathPoint), Vu0::Vec::Of(refPoint)),
                                              Vu0::Vec::Of(g_unitZVector)).q);
                self->climbReversed = dir.z < -g_climbSteepSlope;
                break;
            }
            }
            self->climbPos = self->climbGrabPos;
            if (!curve->wrap) {
                if (self->climbReversed) {
                    self->climbPos = ClampBetween(self->climbPos, curve->lengths[0] + g_climbFinishMargin,
                                                  curve->lengths[curve->count - 1] - g_climbStartMargin);
                } else {
                    self->climbPos = ClampBetween(self->climbPos, curve->lengths[0] + g_climbStartMargin,
                                                  curve->lengths[curve->count - 1] - g_climbFinishMargin);
                }
            }
            if (curve->vt->sampleAtLength) {
                curve->vt->sampleAtLength(curve, self->climbPos, &pathPoint, NULL);
            }
            TransformPointBetweenFrames(self->climbable->parent, NULL, &pathPoint, &pathPoint);
            TransformPointBetweenFrames(self, NULL, &self->climbHandPoint, &refPoint);
            Vu0::Q(self->climbPoseOffset) = Vu0::Sub(Vu0::Q(pathPoint), Vu0::Q(refPoint));
            entrySound = self->climbable->grabSound;
            Vu0::Q(self->poseOffset) = Vu0::Sub(Vu0::Q(self->focusPoint), Vu0::Q(pathPoint));
            break;
        }
        case PLAYER_STATE_LEDGE_HANG: {
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            entrySound = SOUND_EFFECT_LEDGE_GRAB;
            SetContactForcedWithOwner(self, self->ledgeCollider, 1);
            Vec4 pos;
            Mat3 frame;
            Vec4 minusOne;
            TransformPointBetweenFrames(self->ledgeCollider, NULL, &self->ledgeLocalPoint, &pos);
            Vu0::Q(minusOne) = Vu0::FromFloat(-1.0f);
            Vu0::Q(frame.r[0]) = Vu0::MulX(Vu0::Q(self->ledgeFacing), Vu0::Q(minusOne));
            BuildPerpendicularPair(&frame.r[0], &frame.r[1], &g_unitZVector, &g_unitZVector);
            Vu0::Q(pos) = Vu0::Sub(Vu0::Q(pos), Vu0::Rotate(frame, Vu0::Q(self->ledgeHandOffset)));
            stateAnim = self->ledgeGrabAnim;
            Vu0::Q(self->ledgeSlack) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(pos));
            self->climbPoseOffset = g_zeroVector;
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            break;
        }
        case PLAYER_STATE_HURT:
            if (self->tailChain) {
                self->tailChain->gravity = g_hurtTailGravity;
            }
            if (self->maskTailChain) {
                self->maskTailChain->gravity = g_hurtTailGravity;
            }
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            self->collector.pickupReachActive = 0;
            self->pulseFadeStart = F32_MAX;
            break;
        case PLAYER_STATE_CONTEXT: {
            s32 hushed = 0;
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_BARREL:
                StopPlayerAnimation(self);
                StartSoundEffect(SOUND_EFFECT_BARREL_ENTER, NULL, self, NULL, SOUND_DEFAULT_FAR_RANGE,
                                 SOUND_DEFAULT_NEAR_RANGE, 1.0f, 0.0f, 0.0f, NULL, NULL);
                hushed = 1;
                SetBarrelOccupied(self->barrel, 1);
                break;
            case PLAYER_CONTEXT_MODE_SPIRE:
                ListenToGrabbedObject(self, self->spire);
                SetContactForcedWithOwner(self, self->spire, 1);
                partLayers = PLAYER_PART_LAYER_BODY;
                break;
            case PLAYER_CONTEXT_MODE_RAIL: {
                Rail* rail = self->rail;
                partLayers = PLAYER_PART_LAYER_BODY;
                ListenToGrabbedObject(self, rail);
                SetContactForcedWithOwner(self, rail, 1);
                self->pathStickSide = PATH_STICK_NONE;
                Vec4 dir;
                Vec4 tangent;
                PathCurve* curve = rail->curve;
                if (curve->vt->sampleAtTime) {
                    curve->vt->sampleAtTime(curve, self->railTime, NULL, &tangent);
                }
                TransformDirectionBetweenFrames(rail->parent, NULL, &tangent, &dir);
                dir.z = 0.0f;
                Vu0::V(dir) = NormalizeOrElse(Vu0::Vec::Of(dir), Vu0::Vec::Of(g_unitXVector));
                self->railReversed = Vu0::ToFloat(Vu0::Dot(Vu0::Q(dir), Vu0::Q(self->worldRot.r[0]))) < g_railReverseFacingDot;
                break;
            }
            case PLAYER_CONTEXT_MODE_VAULT:
                self->descriptor()->setVelocity(self, &g_zeroVector);
                hushed = 1;
                self->descriptor()->setSpin(self, &g_zeroVector);
                Vu0::Q(self->headingVelocity) = Vu0::Zero();
                ActivateControllable(self->vault);
                break;
            case PLAYER_CONTEXT_MODE_INVISIBLE:
                if (self->invisibilityObject) {
                    self->invisibilityObject->desc->addToParent(self->invisibilityObject);
                    hushed = 1;
                }
                if (AreGuardSquadsCalm(self)) {
                    StartSoundEffect(SOUND_EFFECT_CIRCLE_MOVE, NULL, NULL, &self->worldPos, SOUND_DEFAULT_FAR_RANGE,
                                     SOUND_DEFAULT_NEAR_RANGE, g_circleMoveSoundVolume, 0.0f, 0.0f, NULL, NULL);
                } else {
                    StartSoundEffect(SOUND_EFFECT_COUNTDOWN_TICK, NULL, NULL, &self->worldPos, SOUND_DEFAULT_FAR_RANGE,
                                     SOUND_DEFAULT_NEAR_RANGE, g_circleRefusedSoundVolume, 0.0f, 0.0f, NULL, NULL);
                }
                break;
            case PLAYER_CONTEXT_MODE_SNEAK:
            case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
                hushed = 1;
                if (self->state != PLAYER_STATE_AIR || (self->subState != PLAYER_SUBSTATE_LEAP_TO_CURVE
                                                        && self->subState != PLAYER_SUBSTATE_LEAP_TO_POINT)) {
                    StartSoundEffect(SOUND_EFFECT_CIRCLE_MOVE, NULL, NULL, &self->worldPos, SOUND_DEFAULT_FAR_RANGE,
                                     SOUND_DEFAULT_NEAR_RANGE, g_circleMoveSoundVolume, 0.0f, 0.0f, NULL, NULL);
                }
                break;
            }
            self->sneakPhase = SNEAK_PHASE_NONE;
            if (hushed) {
                self->soundLevelEntry = PushSoundLevel(SOUND_LEVEL_MIN);
            }
            break;
        }
        case PLAYER_STATE_KEY_SCENE:
            FaceKeySceneFocus(self);
            TurnCharacterTowardHeading(self);
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            break;
        case PLAYER_STATE_SCRIPTED:
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
            SetColliderBodyUntouchable(self, 1);
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->groundContact = 0;
            break;
        case PLAYER_STATE_DIVE:
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            self->attackedObjectCount = 0;
            AimPlayerDiveAhead(self);
            break;
        case PLAYER_STATE_BINOCUCOM:
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            break;
        case PLAYER_STATE_ROLL:
            self->savedMeshMotion = self->meshMotion;
            self->meshMotion = NULL;
            self->colliderFlags |= COLLIDER_FLAG_SPHERE;
            self->sphereRadius = g_rollRadius;
            if (self->stateShapes[PLAYER_STATE_ROLL]) {
                SetCharacterTargetShape(self, NULL, 0);
            }
            self->headingVelocity = g_zeroVector;
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
            break;
        case PLAYER_STATE_MINE:
            self->headingVelocity = g_zeroVector;
            break;
        case PLAYER_STATE_DECOY:
            // He has only one decoy: the last one goes, to be set out again by the animation.
            if (IsObjectAttached(self->decoy)) {
                TakeDecoyHit(self->decoy, self, 1);
            }
            self->decoy->desc->addToParent(self->decoy);
            self->decoy->desc->reparent(self->decoy, self);
            self->decoy->desc->removeFromParent(self->decoy);
            stateAnim = self->decoyAnim;
            self->headingVelocity = g_zeroVector;
            break;
        case PLAYER_STATE_STUN:
            stateAnim = self->stunAnim;
            self->headingVelocity = g_zeroVector;
            break;
        }
        ForgetReleasedGrabTargets(self);
    }

    if (self->subState != subState) {
        switch (self->subState) {
        case PLAYER_SUBSTATE_CONTEXT_SNEAK:
            self->strafeSide = STRAFE_SIDE_NONE;
            break;
        case PLAYER_SUBSTATE_BARREL_EXIT:
            ReleaseBarrel(self);
            break;
        case PLAYER_SUBSTATE_LEAP_INTO_BARREL:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != PLAYER_CONTEXT_MODE_BARREL) {
                ReleaseBarrel(self);
            }
            SetSelfPoseMode(self, POSE_SOURCE_MODE_UNSET);
            self->headingVelocity = g_zeroVector;
            break;
        case PLAYER_SUBSTATE_LEAP_TO_TARGET:
            if (self->leapTarget) {
                Collider* target = self->leapTarget->passThroughCollider;
                if (target) {
                    target->partMode = PART_MODE_NONE;
                }
                self->leapTarget = NULL;
            }
            SetSelfPoseMode(self, POSE_SOURCE_MODE_UNSET);
            self->headingVelocity = g_zeroVector;
            break;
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
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != self->sneakPoint->sneakMode) {
                self->sneakPoint = NULL;
            }
            SetSelfPoseMode(self, POSE_SOURCE_MODE_UNSET);
            break;
        case PLAYER_SUBSTATE_LEAP_TO_CURVE:
            if (state != PLAYER_STATE_CONTEXT || self->contextMode != self->sneakCurve->sneakMode) {
                self->sneakCurve = NULL;
            }
            SetSelfPoseMode(self, POSE_SOURCE_MODE_UNSET);
            break;
        case PLAYER_SUBSTATE_JUMP_ATTACK:
        case PLAYER_SUBSTATE_DIVE_COLLECTION:
            if (self->caneMode == PLAYER_CANE_MODE_NONE) {
                self->aimTarget = NULL;
                self->swingHook = NULL;
            }
            RemoveFromParentIfAny(self->attackVolumes[ATTACK_VOLUME_JUMP_ATTACK]);
            RemoveFromParentIfAny(self->attackVolumes[ATTACK_VOLUME_DIVE_COLLECTION]);
            break;
        case PLAYER_SUBSTATE_TOSSED_TO_SAFETY:
            SetColliderBodyUntouchable(self, 0);
            FillMemory(&self->tossTarget, 0, sizeof(self->tossTarget));
            // fall through
        case PLAYER_SUBSTATE_LEAP_TO_HOOK:
        case PLAYER_SUBSTATE_LEAP_TO_CLIMB:
            SetSelfPoseMode(self, POSE_SOURCE_MODE_UNSET);
            break;
        case PLAYER_SUBSTATE_CLIMB_GRAB:
            if (state == PLAYER_STATE_CLIMB) {
                SetPlayerCaneMode(self, self->caneClimbGrabAnim ? PLAYER_CANE_MODE_CLIMB_GRAB : PLAYER_CANE_MODE_CLIMB);
            }
            break;
        case PLAYER_SUBSTATE_BINOCUCOM_LOOK:
            SetVolumeChannelFactor(VOLUME_ROW_BINOCUCOM, VOLUME_CHANNEL_EFFECTS, 1.0f);
            SetVolumeChannelFactor(VOLUME_ROW_BINOCUCOM, VOLUME_CHANNEL_MUSIC, 1.0f);
            break;
        case PLAYER_SUBSTATE_WATER_SURVIVE:
        case PLAYER_SUBSTATE_DEATH_DROWN:
            // Bug: does not test tailChain, which is null where the level has no tail for him.
            self->tailChain->gravity = g_zeroVector;
            break;
        case PLAYER_SUBSTATE_KEY_COLLECTED:
            if (self->forcedCameraZone) {
                SetCameraZoneForcedState(self->forcedCameraZone, CAMERA_ZONE_STATE_OFF);
                self->forcedCameraZone = NULL;
            }
            break;
        case PLAYER_SUBSTATE_ROLL:
            RemoveFromParentIfAny(self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL]);
            break;
        }

        switch (subState) {
        case PLAYER_SUBSTATE_NONE:
            break;
        case PLAYER_SUBSTATE_JUMP: {
            Vec4 velocity;
            self->airMomentumReleased = 0;
            self->canDoubleJump = 1;
            self->jumpStickPhase = JUMP_STICK_WAITING;
            self->jumpStartTime = self->stickFullTime = self->stickReleaseTime = g_gameClock.time;
            self->airSteerSpeed = g_airSteerSpeed * Fpu::Sqrt(self->gravityScale);
            self->groundContact = 0;
            StartSoundEffect(SOUND_EFFECT_JUMP, NULL, self, NULL, SOUND_DEFAULT_FAR_RANGE, SOUND_DEFAULT_NEAR_RANGE, 1.0f,
                             0.0f, 0.0f, NULL, NULL);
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
                stateAnim = self->jumpKind == PLAYER_JUMP_KIND_RUNNING ? self->jumpAnimRunning : self->jumpAnimDefault;
                break;
            }
            if (!stateAnim) {
                stateAnim = self->jumpAnimDefault;
            }
            if (self->jumpKind == PLAYER_JUMP_KIND_FROM_LEDGE && self->stickLevel == 0.0f) {
                ComputePolarOffset(&velocity, self->heading, 100.0f, velocity.z);
                self->jumpStickPhase = JUMP_STICK_NONE;
            } else {
                ComputePolarOffset(&velocity, self->stickHeading, self->airSteerSpeed * self->stickLevel, velocity.z);
            }
            self->descriptor()->setVelocity(self, &velocity);
            break;
        }
        case PLAYER_SUBSTATE_JUMP_RISE:
            keepPlaying = 1;
            break;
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
        case PLAYER_SUBSTATE_LEAP_INTO_BARREL:
            SetSelfPoseMode(self, POSE_SOURCE_MODE_TIMED_BLEND);
            if (self->state == PLAYER_STATE_AIR) {
                keepPlaying = 1;
            } else {
                stateAnim = self->jumpAnimDefault;
            }
            InitContactPairFlags(self->barrel->world, self->barrel);
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            break;
        case PLAYER_SUBSTATE_LEAP_TO_TARGET: {
            SetSelfPoseMode(self, POSE_SOURCE_MODE_TIMED_BLEND);
            if (self->state == PLAYER_STATE_AIR) {
                keepPlaying = 1;
            } else {
                stateAnim = self->jumpAnimDefault;
            }
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            Collider* target = self->leapTarget->passThroughCollider;
            stateAnim = self->leapAnim;
            if (target) {
                target->partMode = PART_MODE_DROP;
            }
            break;
        }
        case PLAYER_SUBSTATE_LEAP_TO_SPIRE:
        case PLAYER_SUBSTATE_LEAP_TO_RAIL: {
            Vec4 velocity;
            ComputeLeapLaunchVelocity(self, &velocity);
            self->descriptor()->setVelocity(self, &velocity);
            SetSelfPoseMode(self, POSE_SOURCE_MODE_TIMED_BLEND);
            stateAnim = self->leapAnim;
            self->canDoubleJump = 0;
            Vu0::V(self->headingVelocity) = Vu0::Vec::Zero();
            StartSoundEffect(SOUND_EFFECT_LEAP, NULL, NULL, NULL, SOUND_DEFAULT_FAR_RANGE, SOUND_DEFAULT_NEAR_RANGE,
                             g_leapSoundVolume, g_leapSoundPitch, 0.0f, NULL, NULL);
            break;
        }
        case PLAYER_SUBSTATE_LEAP_TO_CURVE:
        case PLAYER_SUBSTATE_LEAP_TO_POINT:
        case PLAYER_SUBSTATE_LEAP_TO_HOOK:
        case PLAYER_SUBSTATE_LEAP_TO_CLIMB:
            keepPlaying = 1;
            SetSelfPoseMode(self, POSE_SOURCE_MODE_TIMED_BLEND);
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->canDoubleJump = 0;
            if (subState == PLAYER_SUBSTATE_LEAP_TO_CURVE || subState == PLAYER_SUBSTATE_LEAP_TO_POINT) {
                StartSoundEffect(SOUND_EFFECT_CIRCLE_MOVE, NULL, NULL, &self->worldPos, SOUND_DEFAULT_FAR_RANGE,
                                 SOUND_DEFAULT_NEAR_RANGE, g_circleMoveSoundVolume, 0.0f, 0.0f, NULL, NULL);
            }
            break;
        case PLAYER_SUBSTATE_BARREL_EXIT: {
            Vec4 velocity;
            stateAnim = self->barrelExitAnim;
            Vu0::Q(velocity) =
                Vu0::Add(Vu0::MulX(Vu0::Q(self->rot.r[2]), Vu0::Scalar(Fpu::Sqrt(self->gravityScale) * 800.0f)),
                         Vu0::Q(self->velocity));
            self->descriptor()->setVelocity(self, &velocity);
            self->canDoubleJump = 1;
            break;
        }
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
        case PLAYER_SUBSTATE_TOSSED_TO_SAFETY:
            self->canDoubleJump = 1;
            self->groundContact = 0;
            if (self->hitCounted) {
                stateAnim = self->subStateAnims[PLAYER_SUBSTATE_KNOCKED_BACK];
            } else {
                stateAnim = self->jumpAnimDefault;
            }
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            if (self->tossTarget.obj && IsObjectOfKind(self->tossTarget.obj, CLASS_CLIMBABLE)) {
                self->heading = ArctangentOfRatio(self->velocity.y, self->velocity.x);
                TurnCharacterTowardHeading(self);
            }
            SetSelfPoseMode(self, POSE_SOURCE_MODE_TIMED_BLEND);
            SetColliderBodyUntouchable(self, 1);
            self->groundContact = 0;
            break;
        case PLAYER_SUBSTATE_JUMP_ATTACK:
            self->attackedObjectCount = 0;
            self->airMomentumReleased = 1;
            entrySound = SOUND_EFFECT_JUMP_ATTACK;
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            stateAnim = self->jumpAttackAnim;
            AimPlayerJumpAttackAhead(self);
            self->caneModeEndTime = g_gameClock.time + g_jumpAttackStrikeDuration;
            break;
        case PLAYER_SUBSTATE_DIVE_COLLECTION:
            Vu0::Q(self->headingVelocity) = Vu0::Zero();
            self->airMomentumReleased = 1;
            self->attackedObjectCount = 0;
            stateAnim = self->diveCollectionAnim;
            break;
        case PLAYER_SUBSTATE_DOUBLE_JUMP: {
            Vec4 velocity;
            self->canDoubleJump = 0;
            stateAnim = self->doubleJumpAnim;
            ComputeDoubleJumpVelocity(self, &velocity);
            self->descriptor()->setVelocity(self, &velocity);
            break;
        }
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
                if (self->rail->slides && self->railLeanBlend) {
                    stateAnim = self->railLeanBlend;
                    self->railLean = self->railLeanRate = 0.0f;
                } else {
                    walkerGraph = self->stateGraph;
                    walkerEntry = PLAYER_WALKER_ENTRY_RAIL_ENTER;
                }
                partLayers = PLAYER_PART_LAYER_BODY | PLAYER_PART_LAYER_FEET;
                break;
            case PLAYER_CONTEXT_MODE_REACH:
                stateAnim = self->reachIdleAnim;
                break;
            case PLAYER_CONTEXT_MODE_VAULT:
                stateAnim = NULL;
                break;
            }
            break;
        case PLAYER_SUBSTATE_CONTEXT_SNEAK:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_SNEAK:
                animSpeed = 2.0f;
                stateAnim = self->sneakBlend;
                if (!self->forcedCameraZone) {
                    // The camera zone of what he sneaks along, or his own, moving along it.
                    if (self->sneakCurve) {
                        SneakCurve* curve = self->sneakCurve;
                        if (!curve->sneakUsesCameraZone) {
                            self->forcedCameraZone = NULL;
                        } else if (curve->cameraZone) {
                            self->forcedCameraZone = curve->cameraZone;
                        } else {
                            TakeOwnSneakCameraZone(self, self->sneakCurve);
                            self->forcedCameraZone->curve = self->sneakCurve->curve;
                        }
                    } else if (self->sneakPoint) {
                        SneakPoint* point = self->sneakPoint;
                        if (!point->sneakUsesCameraZone) {
                            self->forcedCameraZone = NULL;
                        } else if (point->cameraZone) {
                            self->forcedCameraZone = point->cameraZone;
                        } else {
                            TakeOwnSneakCameraZone(self, self->sneakPoint);
                            self->forcedCameraZone->hasCircularRail = 1;
                            self->forcedCameraZone->railCenter = self->sneakPoint->pos;
                            self->forcedCameraZone->railRadius = self->sneakPoint->circleRadius;
                        }
                    }
                    if (self->forcedCameraZone == self->ownCameraZone) {
                        self->forcedCameraZone->descriptor()->setPosition(self->forcedCameraZone, &g_zeroVector);
                        self->forcedCameraZone->descriptor()->setRotation(self->forcedCameraZone, &g_identityMatrix);
                        self->forcedCameraZone->descriptor()->setVelocity(self->forcedCameraZone, &g_zeroVector);
                        self->forcedCameraZone->descriptor()->setSpin(self->forcedCameraZone, &g_zeroVector);
                    }
                    if (self->forcedCameraZone) {
                        self->forcedCameraZone->watchedControllable = self;
                        SetCameraZoneForcedState(self->forcedCameraZone, CAMERA_ZONE_STATE_ON);
                    }
                }
                break;
            case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
                animSpeed = 1.75f;
                stateAnim = self->sneakReversedBlend;
                break;
            case PLAYER_CONTEXT_MODE_INVISIBLE:
                stateAnim = self->strafeBlend;
                break;
            }
            break;
        case PLAYER_SUBSTATE_CONTEXT_MOVE:
            switch (self->contextMode) {
            case PLAYER_CONTEXT_MODE_BARREL:
                stateAnim = self->barrelBlend;
                break;
            case PLAYER_CONTEXT_MODE_INVISIBLE:
                stateAnim = self->runBlend;
                break;
            case PLAYER_CONTEXT_MODE_RAIL:
                stateAnim = self->railBlend;
                break;
            }
            break;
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
        case PLAYER_SUBSTATE_CLIMB_GRAB:
            stateAnim = self->climbGrabAnim;
            if (!stateAnim) {
                stateAnim = self->climbTurnAnim;
                animStart = stateAnim->length * 0.5f;
                animSpeed = 0.5f;
            }
            self->climbSpeedEased = 0.0f;
            break;
        case PLAYER_SUBSTATE_CLIMB_IDLE:
            stateAnim = self->climbIdleAnim;
            break;
        case PLAYER_SUBSTATE_CLIMB_FORWARD:
            stateAnim = self->climbBlend;
            break;
        case PLAYER_SUBSTATE_CLIMB_BACKWARD:
            stateAnim = self->climbBlend;
            animSpeed = -1.0f;
            break;
        case PLAYER_SUBSTATE_CLIMB_TURN:
            stateAnim = self->climbTurnAnim;
            self->climbReversed = !self->climbReversed;
            break;
        case PLAYER_SUBSTATE_KEY_COLLECTED:
        case PLAYER_SUBSTATE_KEY_EFFECT:
        case PLAYER_SUBSTATE_KEY_UNLOCK:
            stateAnim = self->subStateAnims[subState];
            if (subState == PLAYER_SUBSTATE_KEY_COLLECTED && self->keyCollectedCameraZone) {
                self->forcedCameraZone = self->keyCollectedCameraZone;
                SetCameraZoneForcedState(self->keyCollectedCameraZone, CAMERA_ZONE_STATE_ON);
            }
            if (subState == PLAYER_SUBSTATE_KEY_UNLOCK) {
                self->descriptor()->setKeySceneMode(self, KEY_SCENE_MODE_UNLOCKING);
            }
            PopActiveSequenceElement(self->world);
            break;
        case PLAYER_SUBSTATE_DIVE:
            stateAnim = self->diveAnim;
            entrySound = SOUND_EFFECT_DIVE;
            break;
        case PLAYER_SUBSTATE_UNUSED_DIVE:
            stateAnim = self->unusedDiveAnim;
            break;
        case PLAYER_SUBSTATE_BINOCUCOM_RAISE:
            if (self->binocucomRaiseAnim) {
                stateAnim = self->binocucomRaiseAnim;
            }
            PushCameraController(g_camera, CAMERA_PRIORITY_TARGET, &g_camera->targetController, self, NULL);
            break;
        case PLAYER_SUBSTATE_BINOCUCOM_LOOK:
            SetVolumeChannelFactor(VOLUME_ROW_BINOCUCOM, VOLUME_CHANNEL_EFFECTS, 0.6f);
            SetVolumeChannelFactor(VOLUME_ROW_BINOCUCOM, VOLUME_CHANNEL_MUSIC, 0.6f);
            StartTargetCameraSounds(&g_camera->targetController);
            SnapCamera(g_camera, NULL);
            g_binocucomScreen.sequence = self->pendingConversation;
            self->pendingConversation = NULL;
            PushStackElement(&g_elementStack, &g_binocucomScreen);
            break;
        case PLAYER_SUBSTATE_BINOCUCOM_LOWER:
            if (self->binocucomLowerAnim) {
                stateAnim = self->binocucomLowerAnim;
            }
            RemoveCameraControllers(g_camera, CAMERA_MATCH_ALL, CAMERA_PRIORITY_TARGET, &g_camera->targetController, self, NULL);
            SnapCamera(g_camera, NULL);
            break;
        case PLAYER_SUBSTATE_WATER_SURVIVE:
        case PLAYER_SUBSTATE_DEATH_KNOCKED:
        case PLAYER_SUBSTATE_DEATH_COLLAPSE:
        case PLAYER_SUBSTATE_DEATH_DROWN:
            if (subState == PLAYER_SUBSTATE_DEATH_KNOCKED) {
                u128 vel = Vu0::Q(self->velocity);
                if (Vu0::ToFloat(Vu0::Dot(vel, Vu0::Q(self->headingMatrix.r[0]))) > -250.0f) {
                    // Not knocked back fast, he collapses where he stands.
                    subState = PLAYER_SUBSTATE_DEATH_COLLAPSE;
                } else {
                    // The faster he flies, the more he turns his back to where he is going.
                    f32 speed = Vu0::ToFpuFloat(Vu0::Sqrt(Vu0::DotXY(vel, vel)));
                    f32 share = g_unitRange.Limit(g_knockedTurnCurve.Eval(speed));
                    self->heading = WrapAngle(
                        self->heading
                        + WrapAngle(ArctangentOfRatio(self->velocity.y, self->velocity.x) + PI - self->heading) * share);
                    TurnCharacterTowardHeading(self);
                }
            }
            stateAnim = self->subStateAnims[subState];
            if ((subState == PLAYER_SUBSTATE_DEATH_DROWN || subState == PLAYER_SUBSTATE_WATER_SURVIVE) && self->tailChain) {
                self->tailChain->gravity = g_waterTailGravity;
            }
            if (subState == PLAYER_SUBSTATE_DEATH_DROWN) {
                FaceCamera(self);
            }
            break;
        case PLAYER_SUBSTATE_PIT_SURVIVE:
        case PLAYER_SUBSTATE_DEATH_PIT:
            FaceCamera(self);
            stateAnim = self->subStateAnims[subState];
            break;
        case PLAYER_SUBSTATE_HURT_RECOVER:
        case PLAYER_SUBSTATE_KNOCKED_DOWN:
        case PLAYER_SUBSTATE_KNOCKED_BACK:
            stateAnim = self->subStateAnims[subState];
            break;
        case PLAYER_SUBSTATE_SINK_SURVIVE:
        case PLAYER_SUBSTATE_DEATH_SINK:
            self->descriptor()->setSpin(self, &g_zeroVector);
            self->heading = self->stickHeading = ArctangentOfRatio(self->worldRot.r[0].y, self->worldRot.r[0].x);
            stateAnim = self->subStateAnims[subState];
            break;
        case PLAYER_SUBSTATE_HURT_SHOCKED:
        case PLAYER_SUBSTATE_HURT_BURNED:
            animFlags = 0;
            self->heading = self->stickHeading = ArctangentOfRatio(self->worldRot.r[0].y, self->worldRot.r[0].x);
            stateAnim = self->subStateAnims[subState];
            if (g_freezeShockedAnimation) {
                animSpeed = 0.0f;
            }
            break;
        case PLAYER_SUBSTATE_SWING_PUSH_TOWARD:
        case PLAYER_SUBSTATE_SWING:
        case PLAYER_SUBSTATE_SWING_PUSH_AWAY:
            if (self->stateAnimPlayer && self->stateAnimPlayer->anim == self->swingBlend) {
                keepPlaying = 1;
                break;
            }
            stateAnim = self->swingBlend;
            animSpeed = 0.0f;
            animStart = stateAnim->length * 0.5f;
            break;
        case PLAYER_SUBSTATE_SWING_HANG_STILL:
            walkerGraph = self->stateGraph;
            walkerEntry = PLAYER_WALKER_ENTRY_SWING_HANG_STILL;
            break;
        case PLAYER_SUBSTATE_ROLL: {
            Vec4 velocity;
            u128 vel = Vu0::Q(self->velocity);
            f32 minSpeed = g_rollMinStartSpeed;
            Vu0::Q(velocity) = vel;
            s32 slow = Vu0::ToFpuFloat(Vu0::Sqrt(Vu0::DotXY(vel, vel))) < g_rollHeadingStartSpeed[0];
            if (slow) {
                ComputePolarOffset(&velocity, self->heading, minSpeed, 0.0f);
            } else {
                f32 speed = Vu0::ToFloat(Vu0::Length(vel));
                if (speed < minSpeed) {
                    Vu0::Q(velocity) = Vu0::MulX(vel, Vu0::Scalar(minSpeed / speed));
                }
            }
            self->descriptor()->setVelocity(self, &velocity);
            velocity.z = 0.0f;
            // He rolls without slipping.
            Vu0::Vec speed = NormalizeVecInPlace(velocity, g_zeroVector);
            f32 spinRate = Vu0::ToFpuFloat(speed) / self->sphereRadius;
            Vec4 spin;
            Vu0::Q(spin) = Vu0::FromFloats(-spinRate * velocity.y, spinRate * velocity.x, 0.0f);
            self->descriptor()->setSpin(self, &spin);
            stateAnim = self->rollAnim;
            if (self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL] && (GetUsableVaultRewards() & VAULT_REWARD_ELECTRIC_ROLL)) {
                self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL]->desc->addToParent(self->attackVolumes[ATTACK_VOLUME_ELECTRIC_ROLL]);
            }
            break;
        }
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

    if (state != self->state) {
        self->state = state;
        self->stateStartTime = g_gameClock.time;
    }
    if (subState != self->subState) {
        self->subState = subState;
        self->subStateStartTime = g_gameClock.time;
    }
    SelectPlayerStateShape(self);
    SetPlayerPartLayers(self, partLayers);
    if (entrySound != SOUND_EFFECT_NONE) {
        StartSoundEffect(entrySound, NULL, NULL, &self->worldPos, SOUND_DEFAULT_FAR_RANGE, SOUND_DEFAULT_NEAR_RANGE, 1.0f,
                         0.0f, 0.0f, NULL, NULL);
    }
    if (!keepPlaying) {
        StopPlayerAnimation(self);
        if (stateAnim) {
            TargetBinding bindings[2];
            TargetBinding* binding = bindings;
            if (self->barrel) {
                binding->key = BINDING_KEY_BARREL;
                binding->object = self->barrel;
                binding++;
            }
            CreateAnimationPlayer(stateAnim, self, binding - bindings, bindings, animFlags,
                                  &self->stateAnimPlayer, animStart, animSpeed);
        } else if (walkerGraph) {
            self->stateWalker = CreateStateWalker(walkerGraph, self, walkerEntry, animFlags);
        }
    }
}

// Does nothing; a script function calls it (IgnoreScriptPlayerArgument).
void IgnorePlayerArgument(Player* self, s32 value)
{
}

// Hands Sly over to a script, which moves him from then on, or takes him back.
void SetPlayerScripted(Player* self, s32 scripted)
{
    SetPlayerState(self, scripted ? PLAYER_STATE_SCRIPTED : PLAYER_STATE_STAND, PLAYER_SUBSTATE_NONE);
}

// Sets whether Sly's probe is kept from finding the ground, and has his contacts found again.
void SetPlayerProbeContactsDisabled(Player* self, s32 disabled)
{
    self->probeContactsDisabled = disabled;
    self->stateBits = 0;
}

// Offers an attack to the object it struck, then to each of its parents, with the event flags that
// object has for the kind of attack. Returns the object that takes it, or null when none does or one
// on the way is in the excluded list.
PlacedObject* DeliverObjectEvent(ObjectEvent* event, s32 excludedCount, PlacedObject** excluded)
{
    PlacedObject* object;
    if (event->target->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
        object = (PlacedObject*)event->target;
    } else {
        object = event->target->parent;
    }
    for (; object; object = object->parent) {
        for (s32 i = 0; i < excludedCount; i++) {
            if (object == excluded[i]) {
                return NULL;
            }
        }
        switch (event->attackMask) {
        case ATTACK_KIND_CANE:
            event->eventFlags = object->eventFlagsByAttack[ATTACK_EVENT_SLOT_CANE];
            break;
        case ATTACK_KIND_DIVE:
            event->eventFlags = object->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE];
            break;
        case ATTACK_KIND_JUMP_ATTACK:
            event->eventFlags = object->eventFlagsByAttack[ATTACK_EVENT_SLOT_JUMP_ATTACK];
            break;
        case ATTACK_KIND_PROJECTILE:
            event->eventFlags = object->eventFlagsByAttack[ATTACK_EVENT_SLOT_PROJECTILE];
            break;
        case ATTACK_KIND_DIVE_LANDING:
            event->eventFlags = object->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE_LANDING];
            break;
        default:
            event->eventFlags = 0;
            break;
        }
        if (object->descriptor()->handleEvent(object, event)) {
            return object;
        }
    }
    return object;
}

// Orders the hits of an attack along its volume (ApplyPlayerAttackHits).
s32 CompareEventsBySortKey(ObjectEvent* a, ObjectEvent* b)
{
    return a->sortKey > b->sortKey ? 1 : -1;
}

// Works out what Sly's attack strikes in this frame: the enabled aim spots within the volume of the
// attack and what touches it, in order along the volume. An object takes an attack only once
// (attackedObjects); it may knock Sly's cane back or stop the attack.
void ApplyPlayerAttackHits(Player* self)
{
    ObjectEvent events[64];
    ObjectEvent* event;
    Collider* volume;
    s32 attackKind;
    s32 count;
    if (self->state != PLAYER_STATE_HURT) {
        if (self->subState == PLAYER_SUBSTATE_JUMP_ATTACK) {
            volume = self->attackVolumes[ATTACK_VOLUME_JUMP_ATTACK];
            attackKind = ATTACK_KIND_JUMP_ATTACK;
        } else if (self->caneMode == PLAYER_CANE_MODE_FOREHAND
                   || self->caneMode == PLAYER_CANE_MODE_FOREHAND_STANDING
                   || self->caneMode == PLAYER_CANE_MODE_BACKHAND
                   || self->caneMode == PLAYER_CANE_MODE_BACKHAND_STANDING) {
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
        count = 0;
        if (IsObjectAttached(volume)) {
            ListFrame frame;
            Vec4 pos;
            Vec4 unusedVelocity;
            MeshHitEntry hit;
            for (AimSpot* spot = (AimSpot*)g_aimSpotList.list.head; spot; spot = (AimSpot*)spot->link.next) {
                if (!spot->enabled || !(spot->attackMask & attackKind)) {
                    continue;
                }
                GetObjectWorldPosition(spot, &pos);
                if (CollectSphereMeshHits(&pos, spot->radius, volume->tree.cutNodeCapacity, volume->tree.nodes,
                                          NULL, &volume->meshCopy, 1, &hit) <= 0) {
                    continue;
                }
                if (count >= ARRAY_COUNT(events)) {
                    break;
                }
                event = &events[count++];
                FillMemory(event, 0, sizeof(ObjectEvent));
                ComputeObjectMotionInFrame(spot->parent, NULL, &pos, &event->velocity, NULL, NULL, NULL);
                ComputeObjectMotionInFrame(spot->parent, NULL, &pos, &unusedVelocity, NULL, NULL, NULL);
                event->source = self;
                event->target = spot;
                event->pos = pos;
                event->attackMask = attackKind;
                event->strength = self->mass * 1000.0f;
                Vu0::StoreX(event->sortKey, Vu0::Dot(Vu0::Q(volume->worldRot.r[0]), Vu0::Q(pos)));
            }
        }
        if (count == 0 && !self->attackVolumeContacts) {
            return;
        }
        for (BodyContact* contact = self->attackVolumeContacts; contact; contact = contact->next) {
            s32 side = self != contact->end[0].body;
            if (contact->end[side].part != volume) {
                continue;
            }
            if (count >= ARRAY_COUNT(events)) {
                break;
            }
            event = &events[count++];
            FillMemory(event, 0, sizeof(ObjectEvent));
            event->source = self;
            event->target = contact->end[1 - side].part;
            event->pos = contact->end[1 - side].point;
            event->attackMask = attackKind;
            event->strength = self->mass * 1000.0f;
            ComputeObjectMotionInFrame(contact->end[side].part, NULL, &event->pos, &event->velocity, NULL, NULL, NULL);
            Vu0::StoreX(event->sortKey, Vu0::Dot(Vu0::Q(volume->worldRot.r[0]), Vu0::Q(event->pos)));
        }
        HeapSortRecords(events, count, sizeof(ObjectEvent), (SortCompareFn)CompareEventsBySortKey);
        for (s32 i = 0; i < count; i++) {
            event = &events[i];
            PlacedObject* object = DeliverObjectEvent(event, self->attackedObjectCount, self->attackedObjects);
            if (!object) {
                continue;
            }
            if (event->eventFlags & OBJECT_EVENT_FLAG_RECOIL) {
                if (attackKind & ATTACK_KIND_CANE) {
                    if (self->caneMode == PLAYER_CANE_MODE_FOREHAND_STANDING || self->caneMode == PLAYER_CANE_MODE_FOREHAND) {
                        SetPlayerState(self, PLAYER_STATE_STAND, PLAYER_SUBSTATE_NONE);
                        SetPlayerCaneMode(self, PLAYER_CANE_MODE_FOREHAND_RECOIL);
                    } else {
                        // Bug: a second object that recoils a forehand swing in the same frame lands here, as
                        // the cane is in its recoil by then.
                        SetPlayerState(self, PLAYER_STATE_STAND, PLAYER_SUBSTATE_NONE);
                        SetPlayerCaneMode(self, PLAYER_CANE_MODE_BACKHAND_RECOIL);
                    }
                } else if (attackKind & ATTACK_KIND_JUMP_ATTACK) {
                    SetPlayerState(self, PLAYER_STATE_STAND, PLAYER_SUBSTATE_NONE);
                    SetPlayerCaneMode(self, PLAYER_CANE_MODE_FOREHAND_RECOIL);
                }
            }
            if (event->eventFlags & OBJECT_EVENT_FLAG_STOP) {
                if (self->subState == PLAYER_SUBSTATE_ROLL) {
                    SetPlayerState(self, PLAYER_STATE_ROLL, PLAYER_SUBSTATE_ROLL_END);
                } else {
                    volume->desc->removeFromParent(volume);
                }
                break;
            }
            if ((u32)self->attackedObjectCount < ARRAY_COUNT(self->attackedObjects)) {
                self->attackedObjects[self->attackedObjectCount++] = object;
            }
        }
    }
done:
    FreePooledContactChain(self->world, self->attackVolumeContacts);
    self->attackVolumeContacts = NULL;
}

// Whether the player may move the camera: not while Sly looks through the Binocucom, nor while no
// controller moves the camera at all.
s32 IsPlayerCameraFree(Player* self)
{
    if (self->state == PLAYER_STATE_BINOCUCOM && self->subState == PLAYER_SUBSTATE_BINOCUCOM_LOOK) {
        return 0;
    }
    return !IsTopCameraController(&g_camera->idleController);
}

// Starts a key scene (a KeySceneStart) and puts Sly in its state.
void StartPlayerKeyScene(Player* self, s32 start, PlacedObject* other)
{
    StartControllableKeyScene(self, start, other);
    switch (start) {
    case KEY_SCENE_START_COLLECTED:
        SetPlayerState(self, PLAYER_STATE_KEY_SCENE, PLAYER_SUBSTATE_KEY_COLLECTED);
        break;
    case KEY_SCENE_START_UNUSED:
        SetPlayerState(self, PLAYER_STATE_KEY_SCENE, PLAYER_SUBSTATE_KEY_EFFECT);
        break;
    }
}

// Sets whether a sequence may have its replay offered (permissions[0]) and whether it may start
// (permissions[1]) in the state Sly is in. While he is busy only a framed caption may start, which does
// not stop him.
void GetPlayerSequencePermissions(Player* self, StepSequence* sequence, s32* permissions)
{
    switch (self->state) {
    case PLAYER_STATE_STAND:
    case PLAYER_STATE_RUN:
    case PLAYER_STATE_STRAFE:
        permissions[0] = 1;
        permissions[1] = 1;
        break;
    case PLAYER_STATE_AIR:
    case PLAYER_STATE_LEDGE_HANG:
    case PLAYER_STATE_DIVE:
    case PLAYER_STATE_ROLL:
    case PLAYER_STATE_DECOY:
    case PLAYER_STATE_STUN:
    case PLAYER_STATE_MINE:
        permissions[0] = 1;
        permissions[1] = sequence->mode == SEQUENCE_MODE_FRAMED_CAPTION;
        break;
    case PLAYER_STATE_SWING:
    case PLAYER_STATE_CONTEXT:
    case PLAYER_STATE_CLIMB:
        permissions[1] = permissions[0] = sequence->mode == SEQUENCE_MODE_FRAMED_CAPTION;
        break;
    case PLAYER_STATE_BINOCUCOM:
        permissions[0] = 0;
        permissions[1] = self->pendingConversation == sequence;
        break;
    case PLAYER_STATE_HURT:
    case PLAYER_STATE_KEY_SCENE:
        permissions[0] = 0;
        permissions[1] = sequence->mode == SEQUENCE_MODE_FRAMED_CAPTION;
        break;
    case PLAYER_STATE_SCRIPTED:
        permissions[0] = 0;
        permissions[1] = 1;
        break;
    }
    if (g_elementStack.state != ELEMENT_STACK_PLAY) {
        permissions[0] = 0;
    }
}

// Shows a sequence on the Binocucom screen: a framed caption or a cutscene at once, a conversation
// once Sly has raised the Binocucom for it.
void ShowSequenceToPlayer(Player* self, StepSequence* sequence)
{
    if (sequence->mode == SEQUENCE_MODE_FRAMED_CAPTION || sequence->mode == SEQUENCE_MODE_CUTSCENE) {
        g_binocucomScreen.sequence = sequence;
        PushStackElement(&g_elementStack, &g_binocucomScreen);
        return;
    }
    if (self->state != PLAYER_STATE_BINOCUCOM) {
        self->pendingSubState = PLAYER_SUBSTATE_BINOCUCOM_RAISE;
        self->pendingConversation = sequence;
        self->pendingState = PLAYER_STATE_BINOCUCOM;
        self->pendingFlags |= PLAYER_PENDING_STATE;
    }
}

// Puts Sly somewhere else, his cane's trail and the places he remembers left behind.
void SetPlayerPosition(Player* self, const Vec4* pos)
{
    SetColliderPosition(self, pos);
    ResetTrailRing(&self->trail);
    self->safePlaceCount = 0;
}

// Registers Sly with the world, his cane's trail empty.
void RegisterPlayer(Player* self)
{
    ResetTrailRing(&self->trail);
    RegisterControllable(self);
}

// Once Sly is on his feet, has him collect the treasure key or the pickup that waits for it, or try
// the lock: with keys he opens it in a key scene; without, its padlocks show it and he looks at it.
void RunPlayerPendingInteractions(Player* self)
{
    switch (self->state) {
    case PLAYER_STATE_STAND:
    case PLAYER_STATE_RUN:
    case PLAYER_STATE_STRAFE:
        break;
    default:
        return;
    }
    Pickup* treasureKey = self->pendingTreasureKey;
    if (treasureKey) {
        self->pendingTreasureKey = NULL;
        if (treasureKey->state == PICKUP_STATE_IDLE) {
            treasureKey->descriptor()->setState(treasureKey, PICKUP_STATE_COLLECTED);
        }
        return;
    }
    Pickup* pickup = self->pendingPickup;
    if (pickup) {
        self->pendingPickup = NULL;
        if (pickup->state == PICKUP_STATE_IDLE) {
            pickup->descriptor()->setState(pickup, PICKUP_STATE_COLLECTED);
        }
        return;
    }
    KeyLock* lock = self->pendingKeyLock;
    if (!lock) {
        return;
    }
    self->pendingKeyLock = NULL;
    s32 current;
    s32 target;
    GetStateWalkerCurrentKey(lock->walker, &current);
    GetStateWalkerTargetKey(lock->walker, &target);
    if (current != KEY_LOCK_LOCKED || (target != current && target != STATE_WALKER_KEY_NONE)) {
        return;
    }
    if (g_currentEpisode->keysFound > 0) {
        g_player->keyLock = lock;
        SetPlayerState(g_player, PLAYER_STATE_KEY_SCENE, PLAYER_SUBSTATE_KEY_UNLOCK);
        return;
    }
    for (s32 i = 0; i < lock->padlockCount; i++) {
        SetStateWalkerTarget(lock->padlocks[i]->walker, KEY_LOCK_MISSING);
    }
    Vec4 toLock;
    Vu0::Q(toLock) = Vu0::Sub(Vu0::Q(lock->worldPos), Vu0::Q(g_player->worldPos));
    g_player->heading = ArctangentOfRatio(toLock.y, toLock.x);
}

// Queues a lock for Sly to try when he can (RunPlayerPendingInteractions), if it is still locked.
void QueuePlayerKeyLock(Player* self, KeyLock* lock)
{
    s32 current;
    s32 target;
    if (self->state != PLAYER_STATE_KEY_SCENE) {
        GetStateWalkerCurrentKey(lock->walker, &current);
        GetStateWalkerTargetKey(lock->walker, &target);
        if (current == KEY_LOCK_LOCKED && (target == current || target == STATE_WALKER_KEY_NONE)) {
            self->pendingKeyLock = lock;
        }
    }
}

// Queues a treasure key for Sly to collect when he can (RunPlayerPendingInteractions).
void QueuePlayerTreasureKey(Player* self, Pickup* treasureKey)
{
    if (self->state != PLAYER_STATE_KEY_SCENE && treasureKey->state == PICKUP_STATE_IDLE) {
        self->pendingTreasureKey = treasureKey;
    }
}

// Queues another pickup for Sly to collect when he can (RunPlayerPendingInteractions).
void QueuePlayerPickup(Player* self, Pickup* pickup)
{
    if (self->state != PLAYER_STATE_KEY_SCENE && pickup->state == PICKUP_STATE_IDLE) {
        self->pendingPickup = pickup;
    }
}
