// SPDX-License-Identifier: CC0-1.0
// The ids of the level data the code knows: of objects, of the nodes of state graphs, of the markers of
// animation clips, of step sequences and of textures. All levels number them from one list, so an id
// means the same thing in every level. The list is in the order of each section's first id.
#ifndef LEVEL_DATA_IDS_H
#define LEVEL_DATA_IDS_H

enum LevelDataId {
    // Every level's first object, a collider at the origin: its ground and walls.
    OBJECT_ID_LEVEL = 0x001,

    // Sly.
    OBJECT_ID_PLAYER = 0x005,

    // Objects the code creates itself.
    CREATED_WORLD_ID = 0x003,
    CREATED_CAMERA_ID = 0x004,
    CREATED_EFFECT_SYSTEM_ID = 0x00A,
    CREATED_PARTICLE_SYSTEM_ID = 0x00B,

    // The character a turret or a vehicle stands for: Murray, Sly's partner.
    OBJECT_ID_PARTNER = 0x007,

    // The texture of a projector that names none: the round drop shadow every level has.
    PROJECTOR_DEFAULT_IMAGE = 0x02C,

    // The texture of particles that name none. Then those of the large and small drops of g_liquidSplashes, which nothing
    // uses: a splash's drops are effects.
    PARTICLE_DEFAULT_MATERIAL = 0x02D,
    SPLASH_LARGE_DROP_MATERIAL = 0x02E,
    SPLASH_SMALL_DROP_MATERIAL = 0x032,

    // The parts of a body, Sly's or another character's.
    LEFT_HAND_ID = 0x035,
    RIGHT_HAND_ID = 0x036,              // Sly's holds the cane
    LEFT_FOOT_TIP_ID = 0x037,           // the ball of the foot, which carries the ankle and the toes
    LEFT_ANKLE_ID = 0x038,
    LEFT_TOES_ID = 0x039,
    RIGHT_FOOT_TIP_ID = 0x03A,
    RIGHT_ANKLE_ID = 0x03B,
    RIGHT_TOES_ID = 0x03C,
    JETPACK_MOUNT_ID = 0x045,           // the part of Sly his jetpack hangs on
    HEAD_ID = 0x050,
    TAIL_PART_1_ID = 0x051,             // where the chain of Sly's tail begins
    TAIL_PART_2_ID = 0x052,
    TAIL_PART_3_ID = 0x053,
    TAIL_PART_4_ID = 0x054,
    TAIL_END_ID = 0x058,
    MASK_TAIL_ID = 0x05A,               // the loose end of Sly's mask
    PLAYER_BODY_MESH_ID = 0x05B,
    BODY_ID = 0x060,                    // the bone above the spine, the hips and the tail
    PLAYER_UNUSED_BODY_MESH_ID = 0x062, // no level has it
    PLAYER_BURNED_BODY_MESH_ID = 0x063, // shown in place of his body by the clip of his burn

    // The clip binding that hands Sly's clips the barrel he is in.
    BINDING_KEY_BARREL = 0x061,

    // The collision shapes Sly's body takes, by what he is doing (PlayerState, PlayerContextMode and PlayerSubState).
    PLAYER_STAND_SHAPE_ID = 0x064,
    PLAYER_RUN_SHAPE_ID = 0x065,
    PLAYER_AIR_SHAPE_ID = 0x066,
    PLAYER_CLIMB_SHAPE_ID = 0x067,
    PLAYER_LEDGE_HANG_SHAPE_ID = 0x068,
    PLAYER_SNEAK_SHAPE_ID = 0x069,
    PLAYER_SNEAK_REVERSED_SHAPE_ID = 0x06A,
    PLAYER_BARREL_SHAPE_ID = 0x06B,
    PLAYER_INVISIBLE_SHAPE_ID = 0x06C,
    PLAYER_REACH_SHAPE_ID = 0x06D,
    PLAYER_HURT_RECOVER_SHAPE_ID = 0x06E,
    PLAYER_HURT_SHOCKED_SHAPE_ID = 0x06F,
    PLAYER_HURT_BURNED_SHAPE_ID = 0x070,
    PLAYER_WATER_SURVIVE_SHAPE_ID = 0x071,
    PLAYER_SINK_SURVIVE_SHAPE_ID = 0x072,
    PLAYER_PIT_SURVIVE_SHAPE_ID = 0x073,
    PLAYER_KNOCKED_DOWN_SHAPE_ID = 0x074,
    PLAYER_KNOCKED_BACK_SHAPE_ID = 0x075,
    PLAYER_DEATH_KNOCKED_SHAPE_ID = 0x076,
    PLAYER_DEATH_DROWN_SHAPE_ID = 0x077,
    PLAYER_DEATH_COLLAPSE_SHAPE_ID = 0x078,
    PLAYER_DEATH_PIT_SHAPE_ID = 0x079,
    PLAYER_DEATH_SINK_SHAPE_ID = 0x07A,
    PLAYER_CONTEXT_ENTER_SHAPE_ID = 0x07B,
    PLAYER_ROLL_SHAPE_ID = 0x07C,

    // The grid of poses by which Sly's cane reaches for a point.
    PLAYER_AIM_GRID_ID = 0x07D,

    // What each of Sly's attacks reaches (AttackVolume).
    PLAYER_CANE_VOLUME_ID = 0x07E,
    PLAYER_JUMP_ATTACK_VOLUME_ID = 0x07F,
    PLAYER_DIVE_VOLUME_ID = 0x080,
    PLAYER_ELECTRIC_ROLL_VOLUME_ID = 0x081,

    // The clips of Sly's tiptoe walk and his run, by slope. Muggshot has the level ones.
    RUN_LEVEL_SLOW_CLIP = 0x082,
    RUN_LEVEL_FAST_CLIP = 0x083,
    RUN_UP_SLOW_CLIP = 0x084,
    RUN_UP_FAST_CLIP = 0x085,
    RUN_DOWN_SLOW_CLIP = 0x086,
    RUN_DOWN_FAST_CLIP = 0x087,

    // Sly's clips of hanging on a ledge, of the jumps by where they start, and of the leap to a target.
    PLAYER_LEDGE_GRAB_CLIP = 0x08B,
    PLAYER_JUMP_CLIP = 0x08C,           // a standing jump, and the fallback for the others
    PLAYER_JUMP_RUNNING_CLIP = 0x08D,
    PLAYER_JUMP_FROM_HOLD_CLIP = 0x08E, // off a hook, a climbable or a ledge
    PLAYER_LEAP_CLIP = 0x090,
    PLAYER_DOUBLE_JUMP_CLIP = 0x091,

    // Sly's strafing walk, by the way he moves and the side he strafes to (StrafeDirection, StrafeSide).
    PLAYER_STRAFE_SIDEWAYS_RIGHT_CLIP = 0x092,
    PLAYER_STRAFE_SIDEWAYS_LEFT_CLIP = 0x093,
    PLAYER_STRAFE_AHEAD_RIGHT_CLIP = 0x094,
    PLAYER_STRAFE_AHEAD_LEFT_CLIP = 0x095,
    PLAYER_STRAFE_BACK_RIGHT_CLIP = 0x096,
    PLAYER_STRAFE_BACK_LEFT_CLIP = 0x097,
    PLAYER_STRAFE_STILL_RIGHT_CLIP = 0x098,
    PLAYER_STRAFE_STILL_LEFT_CLIP = 0x099,

    // Sly's climbing.
    PLAYER_CLIMB_IDLE_CLIP = 0x09A,
    PLAYER_CLIMB_SLOW_CLIP = 0x09B,
    PLAYER_CLIMB_FAST_CLIP = 0x09C,
    PLAYER_CLIMB_TURN_CLIP = 0x09D,
    PLAYER_CLIMB_GRAB_CLIP = 0x09E,

    // Sly's sneak along a wall, the clips as the strafing walk's, and the end of the wall. Then the same the
    // other way round.
    PLAYER_SNEAK_SIDEWAYS_RIGHT_CLIP = 0x09F,
    PLAYER_SNEAK_SIDEWAYS_LEFT_CLIP = 0x0A0,
    PLAYER_SNEAK_AHEAD_RIGHT_CLIP = 0x0A1,
    PLAYER_SNEAK_AHEAD_LEFT_CLIP = 0x0A2,
    PLAYER_SNEAK_BACK_RIGHT_CLIP = 0x0A3,
    PLAYER_SNEAK_BACK_LEFT_CLIP = 0x0A4,
    PLAYER_SNEAK_STILL_RIGHT_CLIP = 0x0A5,
    PLAYER_SNEAK_STILL_LEFT_CLIP = 0x0A6,
    PLAYER_SNEAK_IDLE_CLIP = 0x0A7,
    PLAYER_SNEAK_END_RIGHT_CLIP = 0x0A8,
    PLAYER_SNEAK_END_LEFT_CLIP = 0x0A9,
    PLAYER_SNEAK_REVERSED_SIDEWAYS_RIGHT_CLIP = 0x0AA,
    PLAYER_SNEAK_REVERSED_SIDEWAYS_LEFT_CLIP = 0x0AB,
    PLAYER_SNEAK_REVERSED_AHEAD_RIGHT_CLIP = 0x0AC,
    PLAYER_SNEAK_REVERSED_AHEAD_LEFT_CLIP = 0x0AD,
    PLAYER_SNEAK_REVERSED_BACK_RIGHT_CLIP = 0x0AE,
    PLAYER_SNEAK_REVERSED_BACK_LEFT_CLIP = 0x0AF,
    PLAYER_SNEAK_REVERSED_STILL_RIGHT_CLIP = 0x0B0,
    PLAYER_SNEAK_REVERSED_STILL_LEFT_CLIP = 0x0B1,
    PLAYER_SNEAK_REVERSED_IDLE_CLIP = 0x0B2,
    PLAYER_SNEAK_REVERSED_END_RIGHT_CLIP = 0x0B3,
    PLAYER_SNEAK_REVERSED_END_LEFT_CLIP = 0x0B4,

    // Sly's moves in a barrel.
    PLAYER_BARREL_LEVEL_SLOW_CLIP = 0x0B5,
    PLAYER_BARREL_LEVEL_FAST_CLIP = 0x0B6,
    PLAYER_BARREL_UP_SLOW_CLIP = 0x0B7,
    PLAYER_BARREL_UP_FAST_CLIP = 0x0B8,
    PLAYER_BARREL_DOWN_SLOW_CLIP = 0x0B9,
    PLAYER_BARREL_DOWN_FAST_CLIP = 0x0BA,
    PLAYER_BARREL_IDLE_CLIP = 0x0BB,
    PLAYER_BARREL_ENTER_CLIP = 0x0BC,   // unused: the leap into a barrel plays a jump clip
    PLAYER_BARREL_EXIT_CLIP = 0x0BD,

    // Sly's walk along a rail, and his slide by the side he leans to.
    PLAYER_RAIL_LEVEL_SLOW_CLIP = 0x0BE,
    PLAYER_RAIL_LEVEL_FAST_CLIP = 0x0BF,
    PLAYER_RAIL_UP_SLOW_CLIP = 0x0C0,
    PLAYER_RAIL_UP_FAST_CLIP = 0x0C1,
    PLAYER_RAIL_DOWN_SLOW_CLIP = 0x0C2,
    PLAYER_RAIL_DOWN_FAST_CLIP = 0x0C3,
    PLAYER_RAIL_LEAN_TURN_LEFT_CLIP = 0x11B,
    PLAYER_RAIL_LEAN_CENTER_CLIP = 0x11C,
    PLAYER_RAIL_LEAN_TURN_RIGHT_CLIP = 0x11D,

    // Sly reaching for a hook or a climbable.
    PLAYER_REACH_IDLE_CLIP = 0x0C4,

    // Sly's cane taking hold of a climbable and letting go of it.
    PLAYER_CANE_CLIMB_GRAB_CLIP = 0x0DD,
    PLAYER_CANE_CLIMB_RELEASE_CLIP = 0x0DE,

    // Sly hurt or dying (PlayerSubState).
    PLAYER_HURT_RECOVER_CLIP = 0x0E2,
    PLAYER_HURT_SHOCKED_CLIP = 0x0E3,
    PLAYER_HURT_BURNED_CLIP = 0x0E4,
    PLAYER_WATER_SURVIVE_CLIP = 0x0E5,
    PLAYER_SINK_SURVIVE_CLIP = 0x0E6,
    PLAYER_PIT_SURVIVE_CLIP = 0x0E7,
    PLAYER_KNOCKED_DOWN_CLIP = 0x0E8,
    PLAYER_KNOCKED_BACK_CLIP = 0x0E9,
    PLAYER_DEATH_KNOCKED_CLIP = 0x0EA,
    PLAYER_DEATH_DROWN_CLIP = 0x0EB,
    PLAYER_DEATH_COLLAPSE_CLIP = 0x0EC,
    PLAYER_DEATH_PIT_CLIP = 0x0ED,
    PLAYER_DEATH_SINK_CLIP = 0x0EE,

    // Sly's clips of the key scenes. An agent collects a key with the first too.
    KEY_COLLECTED_CLIP = 0x0EF,
    PLAYER_KEY_EFFECT_CLIP = 0x0F1, // KEY_SCENE_START_UNUSED's
    PLAYER_KEY_UNLOCK_CLIP = 0x0F2,

    // The swings of Sly's cane, low and high, then those he makes standing still, and its bouncing off what it
    // strikes.
    PLAYER_FOREHAND_LOW_CLIP = 0x0F3,
    PLAYER_BACKHAND_LOW_CLIP = 0x0F5,
    PLAYER_FOREHAND_HIGH_CLIP = 0x0F7,
    PLAYER_BACKHAND_HIGH_CLIP = 0x0F9,
    PLAYER_STANDING_FOREHAND_LOW_CLIP = 0x0FB,
    PLAYER_STANDING_BACKHAND_LOW_CLIP = 0x0FD,
    PLAYER_STANDING_FOREHAND_HIGH_CLIP = 0x0FF,
    PLAYER_STANDING_BACKHAND_HIGH_CLIP = 0x101,
    PLAYER_FOREHAND_RECOIL_CLIP = 0x103,
    PLAYER_BACKHAND_RECOIL_CLIP = 0x104,

    // Sly's dives on the ground and his jump attack.
    PLAYER_DIVE_CLIP = 0x105,
    PLAYER_UNUSED_DIVE_CLIP = 0x106,    // PLAYER_SUBSTATE_UNUSED_DIVE's
    PLAYER_JUMP_ATTACK_CLIP = 0x107,
    PLAYER_UNUSED_ATTACK_CLIP = 0x108,  // loaded, never played

    // Sly raising and lowering the Binocucom.
    PLAYER_BINOCUCOM_RAISE_CLIP = 0x109,
    PLAYER_BINOCUCOM_LOWER_CLIP = 0x10A,

    // Sly's Roll.
    PLAYER_ROLL_CLIP = 0x11A,

    // The markers where each foot comes down and lifts in a gait's clips (GaitClip).
    GAIT_MARKER_LEFT_FOOT_DOWN = 0x11E,
    GAIT_MARKER_LEFT_FOOT_UP = 0x11F,
    GAIT_MARKER_RIGHT_FOOT_DOWN = 0x120,
    GAIT_MARKER_RIGHT_FOOT_UP = 0x121,

    // Where the two parts of an aim grid's poses begin, by which their clips are kept in step.
    AIM_GRID_MARKER_FIRST_PART = 0x130,
    AIM_GRID_MARKER_SECOND_PART = 0x132,

    // Where the fall begins in a jump's clip. A fall that follows no jump starts its clip there.
    JUMP_CLIP_MARKER_FALL = 0x134,

    // The markers of clips, which tell the object playing the clip (OBJECT_NOTIFY_ANIMATION_MARKER). These
    // are the player's; the vehicles he drives also use the two press markers.
    ANIMATION_MARKER_ROOT_MOTION = 0x138,       // take the velocity from the clip's moved track
    ANIMATION_MARKER_HOLD_FOCUS = 0x13A,
    ANIMATION_MARKER_RELEASE_FOCUS = 0x13B,
    ANIMATION_MARKER_SPIN_START = 0x13C,
    ANIMATION_MARKER_SPIN_STOP = 0x13D,
    ANIMATION_MARKER_KEYS_FLY_OUT = 0x13E,      // key scene: effects fly from Sly to the keys
    ANIMATION_MARKER_KEYS_RETURN_END = 0x13F,   // key scene: the time the returning effects arrive
    ANIMATION_MARKER_KEYS_OPEN = 0x140,         // key scene: the keys open their locks
    ANIMATION_MARKER_NEXT_ATTACK = 0x143,       // the next attack may start
    ANIMATION_MARKER_CALLBACK = 0x144,          // run the player's callback
    ANIMATION_MARKER_PRESS_ARM = 0x15E,         // a button press counts from here
    ANIMATION_MARKER_PRESS_DISARM = 0x15F,      // to here
    // The guards', and Mz. Ruby's for a projectile.
    ANIMATION_MARKER_FIRE_PROJECTILE = 0x1A5,   // launch the next object of the projectile pool
    ANIMATION_MARKER_FOLLOW_MOTION_ON = 0x1A6,  // follow the clip's motion until ..._OFF
    ANIMATION_MARKER_FOLLOW_MOTION_OFF = 0x1A7,
    ANIMATION_MARKER_FACING_LOCK_ON = 0x1A8,
    ANIMATION_MARKER_FACING_LOCK_OFF = 0x1A9,
    ANIMATION_MARKER_STATE_LOCK_ON = 0x1AA,
    ANIMATION_MARKER_STATE_LOCK_OFF = 0x1AB,
    ANIMATION_MARKER_LEAP_BEGIN = 0x1AC,        // measure the leap from the next three markers
    ANIMATION_MARKER_LEAP_END = 0x1AD,
    ANIMATION_MARKER_TAKE_OFF = 0x1AE,          // launch toward the next path point
    ANIMATION_MARKER_ARM_LOOP_BACK = 0x1AF,     // loop the airborne part until landing
    ANIMATION_MARKER_AIRBORNE_LOOP = 0x1B0,     // where the airborne loop starts again
    ANIMATION_MARKER_LANDING = 0x1B1,           // the end of the airborne part; landing restarts here
    ANIMATION_MARKER_HIT_IMMUNE_ON = 0x1B2,
    ANIMATION_MARKER_HIT_IMMUNE_OFF = 0x1B3,

    // Where in a clip the foot is planted, the pose the foot probes are measured at.
    FOOT_PROBE_MARKER_PLANTED = 0x142,

    // The player's state graph.
    PLAYER_GRAPH_ID = 0x145,
    PLAYER_KEY_STAND = 0x146,
    PLAYER_KEY_EDGE = 0x148,            // teetering at an edge
    PLAYER_KEY_LAND = 0x149,
    PLAYER_KEY_LAND_HARD = 0x14A,       // landing after a long fall
    PLAYER_KEY_SWING_HANG_STILL = 0x14B,
    PLAYER_KEY_SPIRE_ENTER = 0x14C,
    PLAYER_KEY_RAIL_ENTER = 0x14D,
    PLAYER_KEY_STANDING_ATTACK = 0x14F,

    // The Decoy power-up's cutout and what goes off as it goes away, and Sly's clips of the power-ups.
    DECOY_ID = 0x151,
    DECOY_SPENT_EFFECT_ID = 0x152,
    PLAYER_DECOY_CLIP = 0x153,
    PLAYER_STUN_CLIP = 0x154,
    PLAYER_MINE_DROP_CLIP = 0x155,
    PLAYER_MINE_DETONATE_CLIP = 0x156,

    // Sly swinging on a hook.
    PLAYER_SWING_TOWARD_CLIP = 0x157,
    PLAYER_SWING_AWAY_CLIP = 0x158,
    PLAYER_SWING_IDLE_CLIP = 0x159,

    // The texture of the cane's trail.
    CANE_TRAIL_MATERIAL = 0x15A,

    // The textures of the rings around Sly when a shock or fire hurts him; Muggshot's fire has them too.
    RING_TEXTURE_ELECTRIC = 0x15C,
    RING_TEXTURE_FIRE = 0x15D,

    // Where the lucky charms hang on Sly or on what he rides, and what shows none, one and two of them.
    CHARM_ANCHOR_ID = 0x160,
    CHARM_DISPLAY0_ID = 0x161,
    CHARM_DISPLAY1_ID = 0x162,
    CHARM_DISPLAY2_ID = 0x163,

    // What holds the key in a key scene, from which its trail comes, and the scene's camera zone.
    PLAYER_KEY_TRAIL_SOURCE0_ID = 0x164,
    PLAYER_KEY_TRAIL_SOURCE1_ID = 0x165,
    PLAYER_KEY_TRAIL_SOURCE2_ID = 0x166,
    MURRAY_KEY_TRAIL_SOURCE0_ID = 0x167,
    MURRAY_KEY_TRAIL_SOURCE1_ID = 0x168,
    KEY_COLLECTED_CAMERA_ZONE_ID = 0x169,

    // Murray's clips for a hit that defeats him or only hurts him, and for sinking.
    MURRAY_DEFEAT_SINK_CLIP = 0x16A,
    MURRAY_HURT_SINK_CLIP = 0x16B,
    MURRAY_DEFEAT_CLIP = 0x16C,
    MURRAY_HURT_CLIP = 0x16D,

    // Sly's cane, its tip, and the cane upright on his back while he climbs.
    CANE_ID = 0x16F,
    CANE_TIP_ID = 0x170,
    CLIMB_CANE_ID = 0x173,

    // What draws Sly's shadow.
    PLAYER_SHADOW_CASTER_ID = 0x172,

    // The effects on Sly: the splashes of his body in water, the dust of his landings, on the ground and on a
    // rail or a spire, and his Invisibility.
    PLAYER_SPLASH_EMITTER0_ID = 0x17D,
    PLAYER_SPLASH_EMITTER1_ID = 0x17E,
    PLAYER_SPLASH_EMITTER2_ID = 0x17F,
    PLAYER_SPLASH_EMITTER3_ID = 0x180,
    PLAYER_SPLASH_EMITTER4_ID = 0x181,
    PLAYER_SPLASH_EMITTER5_ID = 0x182,
    PLAYER_SPLASH_EMITTER6_ID = 0x183,
    PLAYER_SPLASH_EMITTER7_ID = 0x184,
    PLAYER_LANDING_EFFECT_ID = 0x185,
    PLAYER_PERCH_LANDING_EFFECT_ID = 0x186,
    PLAYER_INVISIBILITY_EFFECT_ID = 0x18B,

    // The broken charm that drops when a hit costs one, and its animation.
    CHARM_LOSS_ANIMATION_ID = 0x18C,
    LOST_CHARM_ID = 0x18D,

    // Sly's cap (PlayerHat), and the explosive one of the Mine power-up.
    HAT_WORN_ID = 0x18E,
    HAT_BURNED_ID = 0x18F,
    HAT_HELD_ID = 0x190,
    HAT_TOSSED_ID = 0x191,
    MINE_ID = 0x192,

    // The clip an agent's patrol follows, and the shape its body takes then.
    AGENT_PATROL_CLIP = 0x194,
    AGENT_PATROL_SHAPE_ID = 0x195,

    // The Dive Attack in the air: its clip, what it reaches, and the markers of the clip.
    PLAYER_DIVE_COLLECTION_CLIP = 0x1B8,
    PLAYER_DIVE_COLLECTION_VOLUME_ID = 0x1B9,
    DIVE_MARKER_REST = 0x1BA,           // until it: hold still in the air
    DIVE_MARKER_LIFT = 0x1BB,           // until it: float against gravity; at it, land the dive

    // Where Sly arrives in the hub from the episode's first level.
    HUB_ARRIVAL_FROM_INTRO = 0x1BD,

    // Where the game starts in Paris once the language is chosen (PAL).
    LANGUAGE_CHOSEN_ARRIVAL = 0x1BE,

    // The map screen's page of each episode.
    WARP_PAGE_EPISODE_4 = 0x1C6,
    WARP_PAGE_EPISODE_1 = 0x1C7,
    WARP_PAGE_EPISODE_2 = 0x1C8,
    WARP_PAGE_EPISODE_3 = 0x1C9,
    WARP_PAGE_EPISODE_5 = 0x1CA,

    // A page of the map: its clips, and what it has for each entry (WarpEntryIndex). That is the clip of a warp,
    // the picture, its highlight, the point its rings stand at and an unused one on the picture's other side.
    WARP_OPEN_CLIP = 0x1CB,
    WARP_CLOSE_CLIP = 0x1CC,
    WARP_INTRO_CLIP = 0x1CD,
    WARP_HUB_CLIP = 0x1CE,
    WARP_KEY_LEVEL_1_CLIP = 0x1CF,
    WARP_KEY_LEVEL_2_CLIP = 0x1D0,
    WARP_KEY_LEVEL_3_CLIP = 0x1D1,
    WARP_KEY_LEVEL_4_CLIP = 0x1D2,
    WARP_KEY_LEVEL_5_CLIP = 0x1D3,
    WARP_KEY_LEVEL_6_CLIP = 0x1D4,
    WARP_BOSS_CLIP = 0x1D5,
    WARP_HIDEOUT_CLIP = 0x1D6,
    WARP_INTRO_PICTURE_ID = 0x1D7,
    WARP_HUB_PICTURE_ID = 0x1D8,
    WARP_KEY_LEVEL_1_PICTURE_ID = 0x1D9,
    WARP_KEY_LEVEL_2_PICTURE_ID = 0x1DA,
    WARP_KEY_LEVEL_3_PICTURE_ID = 0x1DB,
    WARP_KEY_LEVEL_4_PICTURE_ID = 0x1DC,
    WARP_KEY_LEVEL_5_PICTURE_ID = 0x1DD,
    WARP_KEY_LEVEL_6_PICTURE_ID = 0x1DE,
    WARP_BOSS_PICTURE_ID = 0x1DF,
    WARP_HUB_GATE_PICTURE_ID = 0x1E0,
    WARP_HIDEOUT_PICTURE_ID = 0x1E1,
    WARP_INTRO_HIGHLIGHT_ID = 0x1E2,
    WARP_HUB_HIGHLIGHT_ID = 0x1E3,
    WARP_KEY_LEVEL_1_HIGHLIGHT_ID = 0x1E4,
    WARP_KEY_LEVEL_2_HIGHLIGHT_ID = 0x1E5,
    WARP_KEY_LEVEL_3_HIGHLIGHT_ID = 0x1E6,
    WARP_KEY_LEVEL_4_HIGHLIGHT_ID = 0x1E7,
    WARP_KEY_LEVEL_5_HIGHLIGHT_ID = 0x1E8,
    WARP_KEY_LEVEL_6_HIGHLIGHT_ID = 0x1E9,
    WARP_BOSS_HIGHLIGHT_ID = 0x1EA,
    WARP_HUB_GATE_HIGHLIGHT_ID = 0x1EB,
    WARP_HIDEOUT_HIGHLIGHT_ID = 0x1EC,
    WARP_INTRO_RING_ID = 0x1ED,
    WARP_HUB_RING_ID = 0x1EE,
    WARP_KEY_LEVEL_1_RING_ID = 0x1EF,
    WARP_KEY_LEVEL_2_RING_ID = 0x1F0,
    WARP_KEY_LEVEL_3_RING_ID = 0x1F1,
    WARP_KEY_LEVEL_4_RING_ID = 0x1F2,
    WARP_KEY_LEVEL_5_RING_ID = 0x1F3,
    WARP_KEY_LEVEL_6_RING_ID = 0x1F4,
    WARP_BOSS_RING_ID = 0x1F5,
    WARP_HIDEOUT_RING_ID = 0x1F7,
    WARP_INTRO_SIDE_ID = 0x1F8,
    WARP_KEY_LEVEL_1_SIDE_ID = 0x1F9,
    WARP_KEY_LEVEL_2_SIDE_ID = 0x1FA,
    WARP_KEY_LEVEL_3_SIDE_ID = 0x1FB,
    WARP_KEY_LEVEL_4_SIDE_ID = 0x1FC,
    WARP_KEY_LEVEL_5_SIDE_ID = 0x1FD,
    WARP_KEY_LEVEL_6_SIDE_ID = 0x1FE,
    WARP_BOSS_SIDE_ID = 0x1FF,

    // The slide point a switch rests at while it is off.
    SWITCH_OFF_MARKER_ID = 0x200,

    // Lights and effect groups the code creates.
    CREATED_LIGHT_ID = 0x201,
    TRIGGERED_EFFECT_GROUP_ID = 0x202,

    // An alarm's state graph.
    ALARM_KEY_IDLE = 0x21A,
    ALARM_KEY_SOUNDING = 0x21F,
    ALARM_KEY_DISABLED = 0x220,

    // The aim spot of a placed object.
    AIM_SPOT_ID = 0x22A,

    // The state graphs of a padlock and of its key lock, where a key flies to on a padlock, and the graphs'
    // nodes.
    PADLOCK_GRAPH_ID = 0x22B,
    KEY_LOCK_GRAPH_ID = 0x22C,
    PADLOCK_KEY_TARGET_ID = 0x22D,
    KEY_LOCK_KEY_LOCKED = 0x22E,        // the lock waits for Sly
    KEY_LOCK_KEY_OPEN_ALL = 0x22F,      // every key found: the lock and each padlock open
    KEY_LOCK_KEY_OPEN_SOME = 0x230,     // a padlock given a key, or the lock, while keys are still missing
    KEY_LOCK_KEY_MISSING = 0x231,       // a padlock whose key is not found yet

    // The first of the 16 frames a flying bee is drawn with, and of the 8 of a perched one.
    BEE_FLY_FRAME_FIRST_ID = 0x23C,
    BEE_PERCH_FRAME_FIRST_ID = 0x24D,

    // What a bee shows while struck, where attacks aim at it, and the effects it leaves behind it.
    BEE_STRUCK_MODEL_ID = 0x256,
    BEE_AIM_SPOT_ID = 0x258,
    BEE_TRAIL_SPAWNER_ID = 0x259,
    BEE_TRAIL_POINT_ID = 0x25A,

    // Where a pickup glints, as its face points at the camera and away from it, and its effects: for each unit
    // counted while it is pulled, and as it is collected.
    PICKUP_GLINT_FACING_CAMERA_ID = 0x25B,
    PICKUP_GLINT_FACING_AWAY_ID = 0x25C,
    PICKUP_COUNT_EFFECT_ID = 0x25D,
    PICKUP_COLLECTED_EFFECT_ID = 0x25E,

    // A pickup's state graph. A pickup may have its own node in place of the idle one.
    PICKUP_GRAPH_ID = 0x25F,
    PICKUP_KEY_FALLING = 0x260,
    PICKUP_KEY_IDLE = 0x261,
    PICKUP_KEY_PULLED = 0x262,
    PICKUP_KEY_VANISHING = 0x263,

    // Where attacks aim at a rat, and what it shows while it stands still.
    RAT_AIM_SPOT_ID = 0x267,
    RAT_IDLE_MODEL_ID = 0x268,

    // The models a rat runs through as it wanders, then those as it flees.
    RAT_WANDER_FRAME_FIRST_ID = 0x269,
    RAT_FLEE_FRAME_FIRST_ID = 0x279,
    RAT_FRAME_LAST_ID = 0x287,

    // The effect a laser shows only where a body that is locked to another cuts its beam. It shows its
    // other effects where anything does.
    LASER_LOCKED_BODY_SPAWNER_ID = 0x289,

    // What a laser's beams are drawn with, in idle mode and in alarm mode.
    LASER_IDLE_BEAM_ID = 0x28A,
    LASER_ALARM_BEAM_ID = 0x28B,

    // A searchlight's light in alarm mode, and the beam with which it burns Sly.
    SEARCHLIGHT_ALARM_MODEL_ID = 0x28C,
    SEARCHLIGHT_ZAP_BEAM_ID = 0x28D,

    // The chest hunt's submarine: its two state graphs, its own and its gun's, the markers that fire its
    // two barrels, its parts and its clips.
    SUBMARINE_GRAPH_ID = 0x28E,
    SUBMARINE_KEY_IDLE = 0x28F,
    SUBMARINE_KEY_MOVING = 0x290,
    SUBMARINE_GUN_ID = 0x291,
    SUBMARINE_AIM_GRAPH_ID = 0x292,
    SUBMARINE_AIM_KEY_RESTING = 0x293,
    SUBMARINE_AIM_KEY_AIMING = 0x294,
    SUBMARINE_MARKER_FIRE_LEFT = 0x295,
    SUBMARINE_MARKER_FIRE_RIGHT = 0x296,
    SUBMARINE_LEFT_GUN_SPAWNER_ID = 0x297,
    SUBMARINE_RIGHT_GUN_SPAWNER_ID = 0x298,
    SUBMARINE_WAKE_ID = 0x299,
    SUBMARINE_START_CLIP = 0x29A,
    SUBMARINE_EXIT_CLIP = 0x29B,

    // A crab's clips, and the state graphs it runs once the hunt is over.
    CRAB_ROAM_CLIP = 0x29C,
    CRAB_CARRY_CLIP = 0x29D,
    CRAB_GRAB_CLIP = 0x29E,
    CRAB_HIT_CLIP = 0x29F,
    CRAB_HUNT_LOST_GRAPH_ID = 0x2A1,
    CRAB_HUNT_WON_GRAPH_ID = 0x2A2,

    // The clip binding that hands a crab its chest to grab and carry.
    BINDING_KEY_CHEST = 0x2A0,

    // A treasure chest's state graph, by the hits it has taken, and the bubbles it trails while it sinks.
    TREASURE_CHEST_GRAPH_ID = 0x2A3,
    TREASURE_CHEST_KEY_UNTOUCHED = 0x2A4,
    TREASURE_CHEST_KEY_HIT_1 = 0x2A5,
    TREASURE_CHEST_KEY_HIT_2 = 0x2A6,
    TREASURE_CHEST_KEY_HIT_3 = 0x2A7,
    TREASURE_CHEST_KEY_HIT_4 = 0x2A8,
    TREASURE_CHEST_KEY_HIT_5 = 0x2A9,
    TREASURE_CHEST_KEY_HIT_6 = 0x2AA,
    TREASURE_CHEST_KEY_HIT_7 = 0x2AB,
    TREASURE_CHEST_KEY_HIT_8 = 0x2AC,
    TREASURE_CHEST_KEY_BROKEN = 0x2AD,
    TREASURE_CHEST_BUBBLE_SPAWNER_ID = 0x2AE,

    // The state graph of a tube of the chest hunt or a spawn point of the piranhas.
    SPAWN_POINT_GRAPH_ID = 0x2AF,
    SPAWN_POINT_KEY_IDLE = 0x2B0,
    SPAWN_POINT_KEY_ACTIVE = 0x2B1,

    // The opening of what holds the chest hunt's key.
    KEY_HOLDER_OPEN_CLIP = 0x2B3,

    // A dart shooter's part that aims, and what that sits on.
    DART_SHOOTER_LAUNCHER_ID = 0x2B4,
    DART_SHOOTER_MOUNT_ID = 0x2B5,

    // A dart shooter's state graph.
    DART_SHOOTER_GRAPH_ID = 0x2B6,
    DART_SHOOTER_KEY_IDLE = 0x2B7,        // closed, or resting
    DART_SHOOTER_KEY_AIM_AT_SLY = 0x2B8,
    DART_SHOOTER_KEY_AIM_AT_RAT = 0x2B9,
    DART_SHOOTER_KEY_FIRE_AT_SLY = 0x2BA,
    DART_SHOOTER_KEY_FIRE_AT_RAT = 0x2BB,

    // A dart quivering as it sticks.
    DART_LANDING_CLIP = 0x2BC,

    // The state graph of Sir Raleigh's fight: a phase for each hit he takes, by what his platforms do.
    RALEIGH_GRAPH_ID = 0x2D5,
    RALEIGH_KEY_INTRO = 0x2D7,
    RALEIGH_KEY_PHASE_1 = 0x2D8,            // all stay up
    RALEIGH_KEY_PHASE_2 = 0x2D9,            // all sink but the one nearest Sly
    RALEIGH_KEY_PHASE_3 = 0x2DA,            // each sinks as he lands on it, but the last
    RALEIGH_KEY_PHASE_4 = 0x2DB,            // all sink but Sly's, and he spins his tongue at him
    RALEIGH_KEY_AFTER_LAST_HIT = 0x2DC,
    RALEIGH_KEY_DEFEATED = 0x2DD,

    // The state graph of each of his platforms.
    RALEIGH_PLATFORM_KEY_RAISED = 0x2DE,
    RALEIGH_PLATFORM_KEY_SUNK = 0x2DF,
    RALEIGH_PLATFORM_KEY_SINKING = 0x2E0,

    // His platforms, and the dais in the middle of their ring.
    RALEIGH_PLATFORM0_ID = 0x2E1,
    RALEIGH_PLATFORM1_ID = 0x2E2,
    RALEIGH_PLATFORM2_ID = 0x2E3,
    RALEIGH_PLATFORM3_ID = 0x2E4,
    RALEIGH_PLATFORM4_ID = 0x2E5,
    RALEIGH_PLATFORM5_ID = 0x2E6,
    RALEIGH_DAIS_ID = 0x2E7,

    // What a guard does at a patrol stop.
    PATROL_STOP_CLIP = 0x2EB,

    // Inspector Carmelita Fox's state graph, by her modes and shots.
    CARMELITA_GRAPH_ID = 0x2EE,
    CARMELITA_KEY_TURN = 0x2EF,
    CARMELITA_KEY_LEAP = 0x2F0,
    CARMELITA_KEY_FIRE_STRAIGHT = 0x2F1,
    CARMELITA_KEY_FIRE_LOBBED = 0x2F2,
    CARMELITA_KEY_IDLE = 0x2F3,
    CARMELITA_KEY_ATTACK = 0x2F4,       // the stance for any shot
    CARMELITA_KEY_ATTACK_STRAIGHT = 0x2F5,
    CARMELITA_KEY_ATTACK_LOBBED = 0x2F6,

    // A point at her feet. The others the code finds and does not use.
    CARMELITA_FOOT_POINT_ID = 0x2F7,
    CARMELITA_TOP_PROP_ID = 0x2F8,
    CARMELITA_LOWER_MODEL_ID = 0x2F9,
    CARMELITA_HAND_POINT_ID = 0x2FA,
    CARMELITA_SHORT_PROP_CLIP = 0x2FB,
    CARMELITA_LONG_PROP_CLIP = 0x2FC,

    // The markers of her clips.
    CARMELITA_MARKER_FIRE = 0x2FD,
    CARMELITA_MARKER_BARK = 0x2FE,      // she may call after Sly
    CARMELITA_MARKER_ATTACK = 0x2FF,    // the shot is over: takes aim again
    CARMELITA_MARKER_LEAP = 0x300,

    // The target she puts where Sly stands (Carmelita::playerSpot).
    CARMELITA_PLAYER_SPOT_ID = 0x302,

    // The player's own camera zone.
    PLAYER_CAMERA_ZONE_ID = 0x316,

    // What a shot plays from its launch on.
    EXPLOSIVE_SHOT_CLIP = 0x317,

    // The first of the 32 objects that hold the poses of a clue bottle's bobbing.
    CLUE_BOTTLE_KEYFRAME_FIRST = 0x318,

    // The model of a clue bottle that flies to the bottle counter.
    CLUE_BOTTLE_FLYING_MODEL_ID = 0x339,

    // The step sequences of a level's beginning and of its goals. The hideout and the chest hunt each use the
    // last two for goals of their own.
    SEQUENCE_LEVEL_INTRO = 0x33B,                   // in the hideout, the welcome
    SEQUENCE_STORY_FINISHED = 0x33C,                // the hideout's, once every level's key is found
    SEQUENCE_CHESTS_WON = 0x33D,
    SEQUENCE_VAULTS_OPENED = SEQUENCE_CHESTS_WON,   // in the hideout: once every vault is opened
    SEQUENCE_CHESTS_LOST = 0x33E,
    SEQUENCE_SPRINTS_BEATEN = SEQUENCE_CHESTS_LOST, // in the hideout: once every sprint is beaten

    // The step sequences of the first clue bottle found, and of the last one of a level.
    SEQUENCE_FIRST_BOTTLE = 0x348,
    SEQUENCE_LAST_BOTTLE = 0x34A,

    // The node of a speaker's state graph while its portrait is up.
    SPEAKER_KEY_PORTRAIT = 0x34C,

    // The hover blaster's collision shape, and the model of Sly on it.
    HOVER_BLASTER_SHAPE_ID = 0x34D,
    HOVER_BLASTER_RIDER_ID = 0x34E,

    // The hover blaster's state graph.
    HOVER_BLASTER_GRAPH_ID = 0x350,
    HOVER_BLASTER_KEY_PARK = 0x351,
    HOVER_BLASTER_KEY_STAND = 0x352,    // Sly flies it
    HOVER_BLASTER_KEY_FIRE = 0x353,     // and fires
    HOVER_BLASTER_KEY_HIT = 0x354,
    HOVER_BLASTER_KEY_THROWN = 0x355,   // Sly was thrown off

    // The turret's shots, its state graph, the marker of its clip that fires a shot, and where the camera looks from.
    TURRET_SHOT_POOL_ID = 0x356,
    TURRET_GRAPH_ID = 0x357,
    TURRET_KEY_OFF = 0x358,
    TURRET_KEY_AIMING = 0x359,
    TURRET_KEY_FIRE = 0x35A,
    TURRET_MARKER_FIRE = 0x35B,
    TURRET_CAMERA_ANCHOR_ID = 0x35C,

    // The turret van's state graph.
    TURRET_VAN_GRAPH_ID = 0x35D,
    TURRET_VAN_KEY_OFF = 0x35E,
    TURRET_VAN_KEY_READY = 0x35F,
    TURRET_VAN_KEY_FIRE = 0x360,        // while Square is held
    TURRET_VAN_KEY_HIT = 0x361,
    TURRET_VAN_KEY_THROWN = 0x362,

    // The van's gun, what turns under it, Sly's figure at it, and what is carried along the path with the van.
    TURRET_VAN_GUN_ID = 0x363,
    TURRET_VAN_MOUNT_ID = 0x364,
    TURRET_VAN_RIDER_ID = 0x365,
    TURRET_VAN_PATH_FRAME_ID = 0x366,

    // The texture of the jetpack's and the turret van's aim reticle.
    RETICLE_ICON = 0x36A,

    // The robo-falcon's state graph: its flight, then its dive. And the effect of its strike.
    ROBO_FALCON_GRAPH_ID = 0x36B,
    ROBO_FALCON_IMPACT_EFFECT_ID = 0x36C,
    ROBO_FALCON_KEY_START = 0x36E,
    ROBO_FALCON_KEY_NEAR_END = 0x36F,

    // What a vault has: its state graph, the wheels of its dials, and where Sly stands to work it.
    VAULT_GRAPH_ID = 0x376,
    VAULT_DIAL0_WHEEL_ID = 0x377,
    VAULT_DIAL1_WHEEL_ID = 0x378,
    VAULT_DIAL2_WHEEL_ID = 0x379,
    VAULT_USE_POINT_ID = 0x37C,

    // The state graph of a vault dial, under its wheel.
    VAULT_DIAL_GRAPH_ID = 0x37A,

    // What starts when a vault opens, under the vault: Paris's, and every other vault's.
    VAULT_OPENED_SEQUENCE_POLICE_FILE = 0x37E,
    VAULT_OPENED_SEQUENCE_PAGE = 0x37F,

    // A vault's state graph: at rest, each of the three dials selected and turned, opening and open. A
    // dial's own has a node for each digit, from VAULT_DIAL_KEY_DIGIT0.
    WALKER_KEY_REST = 0x384,            // also where most vehicles start
    VAULT_KEY_DIAL0 = 0x385,
    VAULT_KEY_DIAL0_UP = 0x386,
    VAULT_KEY_DIAL0_DOWN = 0x387,
    VAULT_KEY_DIAL1 = 0x388,
    VAULT_KEY_DIAL1_UP = 0x389,
    VAULT_KEY_DIAL1_DOWN = 0x38A,
    VAULT_KEY_DIAL2 = 0x38B,
    VAULT_KEY_DIAL2_UP = 0x38C,
    VAULT_KEY_DIAL2_DOWN = 0x38D,
    VAULT_KEY_OPENING = 0x38E,
    VAULT_KEY_OPEN = 0x38F,
    VAULT_DIAL_KEY_DIGIT0 = 0x390,

    // Bentley's lines the first and the second time Sly works a lock.
    SEQUENCE_VAULT_FIRST = 0x39A,
    SEQUENCE_VAULT_SECOND = 0x39B,

    // Bentley's lines that present what a vault gives (VaultReward).
    SEQUENCE_REWARD_DIVE = 0x3A2,
    SEQUENCE_REWARD_ROLL = 0x3A4,
    SEQUENCE_REWARD_SLOW_MOTION = 0x3A5,
    SEQUENCE_REWARD_DIVE_COLLECTION = 0x3A6,
    SEQUENCE_REWARD_COIN_MAGNET = 0x3A7,
    SEQUENCE_REWARD_MINE = 0x3A8,
    SEQUENCE_REWARD_FAST = 0x3A9,
    SEQUENCE_REWARD_WATER_SAFETY = 0x3AB,
    SEQUENCE_REWARD_DECOY = 0x3AC,
    SEQUENCE_REWARD_CLUE_BOTTLE_MAGNET = 0x3AD,
    SEQUENCE_REWARD_ELECTRIC_ROLL = 0x3AE,
    SEQUENCE_REWARD_COMPUTER_HACKING = 0x3AF,
    SEQUENCE_REWARD_INVISIBLE_MOVE = 0x3B0,
    SEQUENCE_REWARD_PERPETUAL_SLOW = 0x3B1,
    SEQUENCE_REWARD_DEFY_GRAVITY = 0x3B2,
    SEQUENCE_REWARD_STUN = 0x3B3,
    SEQUENCE_REWARD_BLUEPRINTS_4 = 0x3B4,
    SEQUENCE_REWARD_BLUEPRINTS_1 = 0x3B5,
    SEQUENCE_REWARD_BLUEPRINTS_2 = 0x3B6,
    SEQUENCE_REWARD_BLUEPRINTS_3 = 0x3B7,
    SEQUENCE_REWARD_POLICE_FILE = 0x3D8,

    // The state graph of the swamp skiff's flamethrower.
    FLAMETHROWER_GRAPH_ID = 0x3D9,
    FLAMETHROWER_KEY_READY = 0x3DB,
    FLAMETHROWER_KEY_FIRING = 0x3DC,

    // What the swamp skiff has: the zone it runs piranhas over in, the points under which it measures the
    // ground, its flamethrower, and where that points and its flames end with no torch to light.
    SWAMP_SKIFF_RUN_OVER_ZONE_ID = 0x3DD,
    SWAMP_SKIFF_FLAME_ZONE_ID = 0x3DE,          // unused
    SWAMP_SKIFF_GROUND_PROBE0_ID = 0x3E7,
    SWAMP_SKIFF_GROUND_PROBE1_ID = 0x3E8,
    SWAMP_SKIFF_GROUND_PROBE2_ID = 0x3E9,
    SWAMP_SKIFF_GROUND_PROBE3_ID = 0x3EA,
    SWAMP_SKIFF_AHEAD_FLAME_END_ID = 0x3EB,
    SWAMP_SKIFF_FLAME_REACH_POINT_ID = 0x3EC,   // a torch near it can be lit
    SWAMP_SKIFF_FLAMETHROWER_ID = 0x3ED,
    SWAMP_SKIFF_FLAME_SPAWNER_ID = 0x3EE,
    SWAMP_SKIFF_AHEAD_TARGET_ID = 0x3EF,
    SWAMP_SKIFF_SPRAY_SPAWNER_ID = 0x3F0,       // unused: the water thrown up behind it

    // A tiki torch's fire, what the flamethrower aims at on it, and where the flames end.
    TIKI_TORCH_FLAME_ID = 0x3E4,
    TIKI_TORCH_AIM_POINT_ID = 0x3E5,
    TIKI_TORCH_FLAME_END_ID = 0x3E6,

    // The state graph of the game of Piranha Lake.
    SWAMP_SKIFF_STAGE_GRAPH_ID = 0x3F1,
    SWAMP_SKIFF_STAGE_KEY_PLAYING = 0x3F3,
    SWAMP_SKIFF_STAGE_KEY_WON = 0x3F4,      // every torch is lit
    SWAMP_SKIFF_STAGE_KEY_TIMED_OUT = 0x3F5,

    // What a chicken spawn has under it: where the chickens come out, and the clip that lets one out.
    CHICKEN_SPAWN_EXIT_POINT_ID = 0x3F6,
    CHICKEN_SPAWN_ANIMATION_ID = 0x3F7,

    // What the roosters and the chickens of the chicken hunt come from.
    BOMB_ROOSTER_POOL_ID = 0x3F8,
    CHICKEN_POOL_ID = 0x3F9,

    // The state graph of the chicken hunt of Down Home Cooking.
    CHICKEN_HUNT_STAGE_GRAPH_ID = 0x3FA,
    CHICKEN_HUNT_STAGE_KEY_START = 0x3FB,
    CHICKEN_HUNT_STAGE_KEY_PLAYING = 0x3FD,
    CHICKEN_HUNT_STAGE_KEY_WON = 0x3FE,     // enough chickens are whacked
    CHICKEN_HUNT_STAGE_KEY_TIMED_OUT = 0x3FF,

    // A vehicle's wheels, the highest each can go, and the bones of the body that move with them. Then its shadow,
    // its effects, its axles, its state graph and the ram it touches others with.
    VEHICLE_FRONT_RIGHT_WHEEL_ID = 0x416,
    VEHICLE_FRONT_LEFT_WHEEL_ID = 0x417,
    VEHICLE_REAR_RIGHT_WHEEL_ID = 0x418,
    VEHICLE_REAR_LEFT_WHEEL_ID = 0x419,
    VEHICLE_FRONT_RIGHT_STRUT_TOP_ID = 0x41A,
    VEHICLE_FRONT_LEFT_STRUT_TOP_ID = 0x41B,
    VEHICLE_REAR_RIGHT_STRUT_TOP_ID = 0x41C,
    VEHICLE_REAR_LEFT_STRUT_TOP_ID = 0x41D,
    VEHICLE_FRONT_RIGHT_SUSPENSION_ID = 0x41E,
    VEHICLE_FRONT_LEFT_SUSPENSION_ID = 0x41F,
    VEHICLE_REAR_RIGHT_SUSPENSION_ID = 0x420,
    VEHICLE_REAR_LEFT_SUSPENSION_ID = 0x421,
    VEHICLE_SHADOW_ID = 0x422,
    VEHICLE_NITRO_EFFECT_ID = 0x423,
    VEHICLE_SPIN_EMITTER_ID = 0x424,
    VEHICLE_TRAIL_EMITTER_ID = 0x425,
    VEHICLE_FRONT_AXLE_ID = 0x428,
    VEHICLE_REAR_AXLE_ID = 0x429,
    VEHICLE_GRAPH_ID = 0x42A,
    VEHICLE_BUMPER_ID = 0x42B,

    // The breakables that score for a vehicle's side when they break.
    VEHICLE_TALLY_COLLIDER_ID = 0x426,

    // The state graph that runs a race.
    RACE_GRAPH_ID = 0x42C,
    RACE_KEY_START = 0x42E,             // before the start; "Restart Race" goes back here
    RACE_KEY_RACING = 0x42F,
    RACE_KEY_RIVAL_FINISHED = 0x430,    // a rival finished first, the player still drives
    RACE_KEY_LOST = 0x431,
    RACE_KEY_WON = 0x432,
    RACE_KEY_RETRY = 0x434,             // "Try again?" answered Yes
    RACE_KEY_GIVE_UP = 0x435,           // "Try again?" answered No

    // The guard squads the code creates.
    GUARD_SQUAD_ID = 0x436,

    // The state graph of Muggshot's fight: three fights, each in its own place.
    MUGGSHOT_STAGE_GRAPH_ID = 0x437,
    MUGGSHOT_STAGE_KEY_START = 0x438,   // Sly is not there yet
    MUGGSHOT_STAGE_KEY_INTRO = 0x439,
    MUGGSHOT_STAGE_KEY_FIGHT_1 = 0x43A,
    MUGGSHOT_STAGE_KEY_RETREAT_1 = 0x43B,
    MUGGSHOT_STAGE_KEY_FIGHT_2 = 0x43C,
    MUGGSHOT_STAGE_KEY_RETREAT_2 = 0x43D,
    MUGGSHOT_STAGE_KEY_FIGHT_3 = 0x43E,
    MUGGSHOT_STAGE_KEY_DEFEATED = 0x43F,

    // The shots of Muggshot's two guns, and the clips in which he burns at the end of each fight.
    MUGGSHOT_LEFT_GUN_POOL_ID = 0x440,
    MUGGSHOT_RIGHT_GUN_POOL_ID = 0x441,
    MUGGSHOT_FIGHT_1_END_CLIP = 0x446,
    MUGGSHOT_FIGHT_2_END_CLIP = 0x447,
    MUGGSHOT_FIGHT_3_END_CLIP = 0x448,

    // The markers of Muggshot's clips.
    MUGGSHOT_MARKER_FIRE_LEFT = 0x442,
    MUGGSHOT_MARKER_FIRE_RIGHT = 0x443,
    MUGGSHOT_MARKER_BURN_ON = 0x444,
    MUGGSHOT_MARKER_BURN_OFF = 0x445,

    // Two fixtures of Muggshot's second floor that never block his line of fire.
    MUGGSHOT_SEE_THROUGH_ID_A = 0x449,
    MUGGSHOT_SEE_THROUGH_ID_B = 0x44A,

    // Sly's body on the jetpack, and the pack itself.
    JETPACK_RIDER_ID = 0x44C,
    JETPACK_PACK_ID = 0x44D,

    // The jetpack's state graph: each launcher in turn is ready, then has fired.
    JETPACK_GRAPH_ID = 0x44E,
    JETPACK_KEY_LEFT_READY = 0x44F,
    JETPACK_KEY_LEFT_FIRED = 0x450,
    JETPACK_KEY_RIGHT_READY = 0x451,
    JETPACK_KEY_RIGHT_FIRED = 0x452,

    // The jetpack's clips: its lean (JetpackLeanClip), then those of its modes.
    JETPACK_LEAN_REST_CLIP = 0x453,
    JETPACK_LEAN_LEFT_CLIP = 0x454,
    JETPACK_LEAN_RIGHT_CLIP = 0x455,
    JETPACK_LEAN_UP_CLIP = 0x456,
    JETPACK_LEAN_DOWN_CLIP = 0x457,
    JETPACK_UNUSED_MODE_CLIP = 0x458,   // JETPACK_MODE_UNUSED's
    JETPACK_CHARM_HIT_CLIP = 0x459,
    JETPACK_FALL_CLIP = 0x45A,

    // The jetpack's launchers and rockets, what its reticle stays about and in whose frame it moves, and the frame
    // it flies about.
    JETPACK_LEFT_LAUNCHER_ID = 0x45B,
    JETPACK_RIGHT_LAUNCHER_ID = 0x45C,
    JETPACK_ROCKET_POOL_ID = 0x45D,
    JETPACK_RETICLE_CENTER_ID = 0x45E,
    JETPACK_AIM_FRAME_ID = 0x45F,
    JETPACK_ANCHOR_FRAME_ID = 0x460,
    JETPACK_FLIGHT_PATH_ID = 0x461, // unused, as the two flame spawners are
    JETPACK_FLAME_SPAWNER0_ID = 0x465,
    JETPACK_FLAME_SPAWNER1_ID = 0x466,

    // The marker of the jetpack's fall where Sly lets go.
    JETPACK_MARKER_RELEASE = 0x467,

    // Clockwerk's clips in the air (ClockwerkFlightClip, ClockwerkHoverClip, ClockwerkLookClip).
    CLOCKWERK_FLIGHT_REST_CLIP = 0x468,
    CLOCKWERK_FLIGHT_LEVEL_CLIP = 0x469,
    CLOCKWERK_FLIGHT_FORWARD_CLIP = 0x46A,
    CLOCKWERK_FLIGHT_BACKWARD_CLIP = 0x46B,
    CLOCKWERK_HOVER_REST_CLIP = 0x46C,
    CLOCKWERK_HOVER_FORWARD_CLIP = 0x46D,
    CLOCKWERK_HOVER_LEFT_CLIP = 0x46E,
    CLOCKWERK_HOVER_RIGHT_CLIP = 0x46F,
    CLOCKWERK_LOOK_AHEAD_CLIP = 0x470,
    CLOCKWERK_LOOK_UP_CLIP = 0x471,
    CLOCKWERK_LOOK_DOWN_CLIP = 0x472,
    CLOCKWERK_LOOK_LEFT_CLIP = 0x473,
    CLOCKWERK_LOOK_RIGHT_CLIP = 0x474,

    // What Clockwerk's head plays when hit, by the attack.
    CLOCKWERK_HEAD_HIT_CLIP = 0x478,
    CLOCKWERK_HEAD_BACKHAND_HIT_CLIP = 0x479,
    CLOCKWERK_HEAD_JUMP_ATTACK_HIT_CLIP = 0x47A,

    // The state graphs of the hacking avatar and of a vehicle that scores: at rest, and firing.
    WALKER_KEY_IDLE = 0x484,
    WALKER_KEY_ATTACK = 0x485,

    // The first of the materials that give the colors of the raccoon logo's five parts (LoadRaccoonLogo).
    RACCOON_LOGO_MATERIAL = 0x48E,

    // The texture of the title screen's logo.
    TITLE_LOGO_MATERIAL = 0x493,

    // The animation that stops when play goes on from the title screen.
    TITLE_ANIMATION_ID = 0x494,

    // The animation that stands still while the Binocucom is up.
    FROZEN_ANIMATIONS_ID = 0x495,

    // The state graph of Sly's dodges in Mz. Ruby's fight, by the notes they answer (MzRubyNote).
    MZ_RUBY_DODGE_GRAPH_ID = 0x4C9,
    MZ_RUBY_DODGE_KEY_IDLE = 0x4CA,
    MZ_RUBY_DODGE_KEY_JUDGING = 0x4CB,
    MZ_RUBY_DODGE_KEY_RIGHT = 0x4CC,
    MZ_RUBY_DODGE_KEY_LEFT = 0x4CD,
    MZ_RUBY_DODGE_KEY_DUCK = 0x4CE,
    MZ_RUBY_DODGE_KEY_JUMP = 0x4CF,

    // Mz. Ruby's notes (MzRubyNote): where each flies to, the clip she casts it with and its projectiles.
    MZ_RUBY_NOTE_TARGET_SQUARE_ID = 0x4D0,
    MZ_RUBY_NOTE_TARGET_TRIANGLE_ID = 0x4D1,
    MZ_RUBY_NOTE_TARGET_CIRCLE_ID = 0x4D2,
    MZ_RUBY_NOTE_TARGET_CROSS_ID = 0x4D3,
    MZ_RUBY_CAST_SQUARE_CLIP = 0x4DF,
    MZ_RUBY_CAST_TRIANGLE_CLIP = 0x4E0,
    MZ_RUBY_CAST_CIRCLE_CLIP = 0x4E1,
    MZ_RUBY_CAST_CROSS_CLIP = 0x4E2,
    MZ_RUBY_NOTE_POOL_SQUARE_ID = 0x4E7,
    MZ_RUBY_NOTE_POOL_TRIANGLE_ID = 0x4E8,
    MZ_RUBY_NOTE_POOL_CIRCLE_ID = 0x4E9,
    MZ_RUBY_NOTE_POOL_CROSS_ID = 0x4EA,

    // The state graph of Mz. Ruby's fight: four rounds in which she casts at Sly, then
    // slams her tail and can be hit; after each hit she goes to her next place. In the first round she
    // sends the temple's crocodile jaws at him, in the others the notes he answers on her beat.
    MZ_RUBY_STAGE_GRAPH_ID = 0x4EB,
    MZ_RUBY_STAGE_KEY_INTRO = 0x4EC,
    MZ_RUBY_STAGE_KEY_CAST_1 = 0x4ED,
    MZ_RUBY_STAGE_KEY_SLAM_1 = 0x4EE,
    MZ_RUBY_STAGE_KEY_AFTER_HIT_1 = 0x4EF,
    MZ_RUBY_STAGE_KEY_CAST_2 = 0x4F0,   // riding Chumley
    MZ_RUBY_STAGE_KEY_SLAM_2 = 0x4F1,
    MZ_RUBY_STAGE_KEY_AFTER_HIT_2 = 0x4F2,
    MZ_RUBY_STAGE_KEY_CAST_3 = 0x4F3,   // on rising spires
    MZ_RUBY_STAGE_KEY_SLAM_3 = 0x4F4,
    MZ_RUBY_STAGE_KEY_AFTER_HIT_3 = 0x4F5,
    MZ_RUBY_STAGE_KEY_CAST_4 = 0x4F6,   // riding a mosquito
    MZ_RUBY_STAGE_KEY_SLAM_4 = 0x4F7,
    MZ_RUBY_STAGE_KEY_DEFEATED = 0x4F8,

    // The hideout's state graphs, for the camera, Bentley, the place Murray stands at and Murray, and its camera
    // shot.
    HIDEOUT_CAMERA_GRAPH_ID = 0x4F9,
    HIDEOUT_BENTLEY_GRAPH_ID = 0x4FA,
    HIDEOUT_MURRAY_PLACE_GRAPH_ID = 0x4FB,
    HIDEOUT_MURRAY_GRAPH_ID = 0x4FC,
    HIDEOUT_CAMERA_OBJECT_ID = 0x4FD,

    // The states of those graphs at each choice, the movies or an episode, and once it is confirmed.
    HIDEOUT_KEY_MOVIES_BROWSE = 0x4FF,
    HIDEOUT_KEY_EPISODE_1_BROWSE = 0x500,
    HIDEOUT_KEY_EPISODE_2_BROWSE = 0x501,
    HIDEOUT_KEY_EPISODE_3_BROWSE = 0x502,
    HIDEOUT_KEY_EPISODE_4_BROWSE = 0x503,
    HIDEOUT_KEY_EPISODE_5_BROWSE = 0x504,
    HIDEOUT_KEY_MOVIES_CONFIRMED = 0x505,
    HIDEOUT_KEY_EPISODE_1_CONFIRMED = 0x506,
    HIDEOUT_KEY_EPISODE_2_CONFIRMED = 0x507,
    HIDEOUT_KEY_EPISODE_3_CONFIRMED = 0x508,
    HIDEOUT_KEY_EPISODE_4_CONFIRMED = 0x509,
    HIDEOUT_KEY_EPISODE_5_CONFIRMED = 0x50A,

    // What the hideout plays as an episode starts, and the panel of each.
    HIDEOUT_EPISODE_1_START_CLIP = 0x50B,
    HIDEOUT_EPISODE_2_START_CLIP = 0x50C,
    HIDEOUT_EPISODE_3_START_CLIP = 0x50D,
    HIDEOUT_EPISODE_4_START_CLIP = 0x50E,
    HIDEOUT_EPISODE_5_START_CLIP = 0x50F,
    HIDEOUT_EPISODE_1_PANEL_ID = 0x510,
    HIDEOUT_EPISODE_2_PANEL_ID = 0x511,
    HIDEOUT_EPISODE_3_PANEL_ID = 0x512,
    HIDEOUT_EPISODE_4_PANEL_ID = 0x513,
    HIDEOUT_EPISODE_5_PANEL_ID = 0x514,

    // The first of the souvenir displays, one for each episode with a boss.
    SOUVENIR_DISPLAY_FIRST_EPISODE_ID = 0x515,

    // The souvenirs of a display, one for each level of its episode.
    SOUVENIR_INTRO_ID = 0x51A,
    SOUVENIR_HUB_ID = 0x51B,
    SOUVENIR_KEY_LEVEL_1_ID = 0x51C,
    SOUVENIR_KEY_LEVEL_2_ID = 0x51D,
    SOUVENIR_KEY_LEVEL_3_ID = 0x51E,
    SOUVENIR_KEY_LEVEL_4_ID = 0x51F,
    SOUVENIR_KEY_LEVEL_5_ID = 0x520,
    SOUVENIR_KEY_LEVEL_6_ID = 0x521,
    SOUVENIR_BOSS_ID = 0x522,

    // The hacking avatar's parts, its state graph, its clips by its states and as a touch takes a health bar, and the
    // security codes it collects.
    HACKING_TURRET_ID = 0x525,
    HACKING_GRAPH_ID = 0x527,
    HACKING_EXHAUST_SPAWNER_ID = 0x528,
    HACKING_IDLE_CLIP = 0x529,
    HACKING_DRIVING_CLIP = 0x52A,
    HACKING_SAVED_CLIP = 0x52B,
    HACKING_FAILED_CLIP = 0x52C,
    HACKING_BODY_MODEL_ID = 0x52D,  // unused
    HACKING_HIT_CLIP = 0x52E,
    HACKING_CODE_ID = 0x52F,

    // The marker of Murray's defeat where Sly loses a life.
    MURRAY_MARKER_LOSE_LIFE = 0x53A,

    // A signal repeater's state graph.
    SIGNAL_REPEATER_GRAPH_ID = 0x545,
    SIGNAL_REPEATER_KEY_INACTIVE = 0x546,
    SIGNAL_REPEATER_KEY_ACTIVE_BEFORE = 0x547,  // already active as the level was reloaded
    SIGNAL_REPEATER_KEY_ACTIVATED = 0x548,
    SIGNAL_REPEATER_KEY_REACTIVATED = 0x549,    // saves once more

    // A speaker's talking animation.
    SPEAKER_TALK_ANIMATION_ID = 0x54A,
};

#endif
