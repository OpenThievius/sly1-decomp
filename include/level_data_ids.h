// SPDX-License-Identifier: CC0-1.0
// The ids of the level data the code knows: of objects, of the nodes of state graphs, of the markers of
// animation clips, of step sequences and of textures. All levels number them from one list, so an id
// means the same thing in every level. The list is in the order of each section's first id.
#ifndef LEVEL_DATA_IDS_H
#define LEVEL_DATA_IDS_H

enum LevelDataId {
    // Objects the code creates itself.
    CREATED_WORLD_ID = 0x003,
    CREATED_CAMERA_ID = 0x004,
    CREATED_EFFECT_SYSTEM_ID = 0x00A,
    CREATED_PARTICLE_SYSTEM_ID = 0x00B,

    // Sly's animation of collecting a key, and an agent's.
    KEY_COLLECTED_CLIP = 0x0EF,

    // The markers where each foot comes down and lifts in a gait's clips (GaitClip).
    GAIT_MARKER_LEFT_FOOT_DOWN = 0x11E,
    GAIT_MARKER_LEFT_FOOT_UP = 0x11F,
    GAIT_MARKER_RIGHT_FOOT_DOWN = 0x120,
    GAIT_MARKER_RIGHT_FOOT_UP = 0x121,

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
    FOOT_PROBE_MARKER_EVENT = 0x142,

    // The player's state graph.
    PLAYER_WALKER_ENTRY_STAND = 0x146,
    PLAYER_WALKER_ENTRY_EDGE = 0x148,             // teetering at an edge
    PLAYER_WALKER_ENTRY_LAND = 0x149,
    PLAYER_WALKER_ENTRY_LAND_HARD = 0x14A,        // landing after a long fall
    PLAYER_WALKER_ENTRY_SWING_HANG_STILL = 0x14B,
    PLAYER_WALKER_ENTRY_SPIRE_ENTER = 0x14C,
    PLAYER_WALKER_ENTRY_RAIL_ENTER = 0x14D,
    PLAYER_WALKER_ENTRY_STANDING_ATTACK = 0x14F,

    // The texture of the cane's trail.
    CANE_TRAIL_RECORD = 0x15A,

    // The textures of the rings around Sly when a shock or fire hurts him; Muggshot's fire has them too.
    RING_TEXTURE_ELECTRIC = 0x15C,
    RING_TEXTURE_FIRE = 0x15D,

    // Where the lucky charms hang on a vehicle, and the first of the three displays that show them.
    CHARM_ANCHOR_ID = 0x160,
    FIRST_CHARM_DISPLAY_ID = 0x161,

    // Murray's clips for a hit that defeats him or only hurts him, and for sinking.
    MURRAY_DEFEAT_SINK_CLIP = 0x16A,
    MURRAY_HURT_SINK_CLIP = 0x16B,
    MURRAY_DEFEAT_CLIP = 0x16C,
    MURRAY_HURT_CLIP = 0x16D,

    // The animation of a charm lost on a vehicle.
    CHARM_LOSS_ANIMATION_ID = 0x18C,

    // The markers of the Dive Attack's clip.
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

    // The slide point a switch rests at while it is off.
    SWITCH_OFF_MARKER_ID = 0x200,

    // Lights and effect groups the code creates.
    CREATED_LIGHT_ID = 0x201,
    TRIGGERED_EFFECT_GROUP_ID = 0x202,

    // An alarm's state graph.
    ALARM_GRAPH_IDLE = 0x21A,
    ALARM_GRAPH_SOUNDING = 0x21F,
    ALARM_GRAPH_DISABLED = 0x220,

    // The aim spot of a placed object.
    AIM_SPOT_ID = 0x22A,

    // The state graphs of a key lock and of its padlocks.
    KEY_LOCK_LOCKED = 0x22E,            // the lock waits for Sly
    KEY_LOCK_OPEN_ALL = 0x22F,          // every key found: the lock and each padlock open
    KEY_LOCK_OPEN_SOME = 0x230,         // a padlock given a key, or the lock, while keys are still missing
    KEY_LOCK_MISSING = 0x231,           // a padlock whose key is not found yet

    // The first of a swarm's 16 flying bees, and of its 8 perched ones.
    BEE_FLY_FRAME_FIRST_ID = 0x23C,
    BEE_PERCH_FRAME_FIRST_ID = 0x24D,

    // A pickup's state graph. A pickup may have its own node in place of the idle one.
    PICKUP_KEY_FALLING = 0x260,
    PICKUP_KEY_IDLE = 0x261,
    PICKUP_KEY_PULLED = 0x262,
    PICKUP_KEY_VANISHING = 0x263,

    // The models a rat runs through as it wanders, then those as it flees.
    RAT_WANDER_FRAME_FIRST_ID = 0x269,
    RAT_FLEE_FRAME_FIRST_ID = 0x279,
    RAT_FRAME_LAST_ID = 0x287,

    // The effect a laser shows only where a body that is locked to another cuts its beam. It shows its
    // other effects where anything does.
    LASER_LOCKED_BODY_SPAWNER_ID = 0x289,

    // The chest hunt's submarine: its two state graphs, and the messages that each start an effect.
    SUBMARINE_KEY_IDLE = 0x28F,
    SUBMARINE_KEY_MOVING = 0x290,
    SUBMARINE_AIM_KEY_RESTING = 0x293,
    SUBMARINE_AIM_KEY_AIMING = 0x294,
    SUBMARINE_MARKER_FIRE_LEFT = 0x295,
    SUBMARINE_MARKER_FIRE_RIGHT = 0x296,

    // The clip binding that hands a crab its chest to grab and carry.
    BINDING_KEY_CHEST = 0x2A0,

    // A dart shooter's state graph.
    DART_SHOOTER_KEY_IDLE = 0x2B7,        // closed, or resting
    DART_SHOOTER_KEY_AIM_AT_SLY = 0x2B8,
    DART_SHOOTER_KEY_AIM_AT_RAT = 0x2B9,
    DART_SHOOTER_KEY_FIRE_AT_SLY = 0x2BA,
    DART_SHOOTER_KEY_FIRE_AT_RAT = 0x2BB,

    // The state graph of Sir Raleigh's fight: a phase for each hit he takes, by what his platforms do.
    RALEIGH_PHASE_INTRO = 0x2D7,
    RALEIGH_PHASE_1 = 0x2D8,              // all stay up
    RALEIGH_PHASE_2 = 0x2D9,              // all sink but the one nearest Sly
    RALEIGH_PHASE_3 = 0x2DA,              // each sinks as he lands on it, but the last
    RALEIGH_PHASE_4 = 0x2DB,              // all sink but Sly's, and he spins his tongue at him
    RALEIGH_PHASE_AFTER_LAST_HIT = 0x2DC,
    RALEIGH_PHASE_DEFEATED = 0x2DD,

    // The state graph of each of his platforms.
    RALEIGH_PLATFORM_RAISED = 0x2DE,
    RALEIGH_PLATFORM_SUNK = 0x2DF,
    RALEIGH_PLATFORM_SINKING = 0x2E0,

    // Inspector Carmelita Fox's state graph, by her modes and shots.
    CARMELITA_KEY_TURN = 0x2EF,
    CARMELITA_KEY_LEAP = 0x2F0,
    CARMELITA_KEY_FIRE_STRAIGHT = 0x2F1,
    CARMELITA_KEY_FIRE_LOBBED = 0x2F2,
    CARMELITA_KEY_IDLE = 0x2F3,
    CARMELITA_KEY_ATTACK = 0x2F4,       // the stance for any shot
    CARMELITA_KEY_ATTACK_STRAIGHT = 0x2F5,
    CARMELITA_KEY_ATTACK_LOBBED = 0x2F6,

    // The markers of her clips.
    CARMELITA_MARKER_FIRE = 0x2FD,
    CARMELITA_MARKER_BARK = 0x2FE,      // she may call after Sly
    CARMELITA_MARKER_ATTACK = 0x2FF,    // the shot is over: takes aim again
    CARMELITA_MARKER_LEAP = 0x300,

    // The target she puts where Sly stands (Carmelita::playerSpot).
    CARMELITA_PLAYER_SPOT_ID = 0x302,

    // The player's own camera zone.
    PLAYER_CAMERA_ZONE_ID = 0x316,

    // The first of the 32 objects that hold the poses of a clue bottle's bobbing.
    CLUE_BOTTLE_KEYFRAME_FIRST = 0x318,

    // The scenes of the chest hunt.
    CHEST_HUNT_SEQUENCE_INTRO = 0x33B,
    CHEST_HUNT_SEQUENCE_SUCCESS = 0x33D,
    CHEST_HUNT_SEQUENCE_FAILURE = 0x33E,

    // The step sequences of the first clue bottle found, and of the last one of a level.
    SEQUENCE_FIRST_BOTTLE = 0x348,
    SEQUENCE_LAST_BOTTLE = 0x34A,

    // The node of a speaker's state graph while its portrait is up.
    SPEAKER_PORTRAIT_STATE = 0x34C,

    // The hover blaster's state graph.
    HOVER_BLASTER_KEY_PARK = 0x351,
    HOVER_BLASTER_KEY_STAND = 0x352,    // Sly flies it
    HOVER_BLASTER_KEY_FIRE = 0x353,     // and fires
    HOVER_BLASTER_KEY_HIT = 0x354,
    HOVER_BLASTER_KEY_THROWN = 0x355,   // Sly was thrown off

    // The turret's state graph, and the marker of its clip that fires.
    TURRET_KEY_OFF = 0x358,
    TURRET_KEY_AIMING = 0x359,
    TURRET_KEY_FIRE = 0x35A,
    TURRET_MESSAGE_LAUNCH = 0x35B,

    // The turret van's state graph.
    TURRET_VAN_KEY_OFF = 0x35E,
    TURRET_VAN_KEY_READY = 0x35F,
    TURRET_VAN_KEY_FIRE = 0x360,        // while Square is held
    TURRET_VAN_KEY_HIT = 0x361,
    TURRET_VAN_KEY_THROWN = 0x362,

    // The texture of the jetpack's and the turret van's aim reticle.
    RETICLE_ICON = 0x36A,

    // The robo-falcon's state graph: its flight, then its dive.
    ROBO_FALCON_KEY_START = 0x36E,
    ROBO_FALCON_KEY_NEAR_END = 0x36F,

    // The state graph of a vault dial, under its wheel.
    VAULT_DIAL_GRAPH_ID = 0x37A,

    // What starts when a vault opens, under the vault: Paris's, and every other vault's.
    VAULT_OPENED_SEQUENCE_POLICE_FILE = 0x37E,
    VAULT_OPENED_SEQUENCE_PAGE = 0x37F,

    // A vault's state graph: at rest, each of the three dials selected and turned, opening and open. A
    // dial's own has a node for each digit, from VAULT_KEY_DIGIT0.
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
    VAULT_KEY_DIGIT0 = 0x390,

    // Bentley's lines the first and the second time Sly works a lock.
    SEQUENCE_VAULT_FIRST = 0x39A,
    SEQUENCE_VAULT_SECOND = 0x39B,

    // The state graph of the swamp skiff's flamethrower.
    FLAMETHROWER_KEY_READY = 0x3DB,
    FLAMETHROWER_KEY_FIRING = 0x3DC,

    // The state graph of the game of Piranha Lake.
    SWAMP_SKIFF_STAGE_PLAYING = 0x3F3,
    SWAMP_SKIFF_STAGE_WON = 0x3F4,          // every torch is lit
    SWAMP_SKIFF_STAGE_TIMED_OUT = 0x3F5,

    // What a chicken spawn has under it: where the chickens come out, and the clip that lets one out.
    CHICKEN_SPAWN_EXIT_POINT_ID = 0x3F6,
    CHICKEN_SPAWN_ANIMATION_ID = 0x3F7,

    // The state graph of the chicken hunt of Down Home Cooking.
    CHICKEN_HUNT_STAGE_START = 0x3FB,
    CHICKEN_HUNT_STAGE_PLAYING = 0x3FD,
    CHICKEN_HUNT_STAGE_WON = 0x3FE,         // enough chickens are whacked
    CHICKEN_HUNT_STAGE_TIMED_OUT = 0x3FF,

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
    MUGGSHOT_STAGE_START = 0x438,       // Sly is not there yet
    MUGGSHOT_STAGE_INTRO = 0x439,
    MUGGSHOT_STAGE_FIGHT_1 = 0x43A,
    MUGGSHOT_STAGE_RETREAT_1 = 0x43B,
    MUGGSHOT_STAGE_FIGHT_2 = 0x43C,
    MUGGSHOT_STAGE_RETREAT_2 = 0x43D,
    MUGGSHOT_STAGE_FIGHT_3 = 0x43E,
    MUGGSHOT_STAGE_DEFEATED = 0x43F,

    // The markers of Muggshot's clips.
    MUGGSHOT_MARKER_FIRE_LEFT = 0x442,
    MUGGSHOT_MARKER_FIRE_RIGHT = 0x443,
    MUGGSHOT_MARKER_BURN_ON = 0x444,
    MUGGSHOT_MARKER_BURN_OFF = 0x445,

    // Two fixtures of Muggshot's second floor that never block his line of fire.
    MUGGSHOT_SEE_THROUGH_ID_A = 0x449,
    MUGGSHOT_SEE_THROUGH_ID_B = 0x44A,

    // The jetpack's state graph: each launcher in turn is ready, then has fired.
    JETPACK_KEY_LEFT_READY = 0x44F,
    JETPACK_KEY_LEFT_FIRED = 0x450,
    JETPACK_KEY_RIGHT_READY = 0x451,
    JETPACK_KEY_RIGHT_FIRED = 0x452,

    // The marker of the jetpack's fall where Sly lets go.
    JETPACK_CLIP_EVENT_RELEASE = 0x467,

    // The state graphs of the hacking avatar and of a vehicle that scores: at rest, and firing.
    WALKER_KEY_IDLE = 0x484,
    WALKER_KEY_ATTACK = 0x485,

    // The first of the materials that give the colors of the raccoon logo's five parts (LoadRaccoonLogo).
    RACCOON_LOGO_MATERIAL = 0x48E,

    // The texture of the title screen's logo.
    TITLE_LOGO_MATERIAL = 0x493,

    // The animation that stops when play goes on from the title screen.
    RESUME_ANIMATIONS_ID = 0x494,

    // The animation that stands still while the Binocucom is up.
    FROZEN_ANIMATIONS_ID = 0x495,

    // The state graph of Sly's dodges in Mz. Ruby's fight, by the notes they answer (MzRubyNote).
    MZ_RUBY_DODGE_STATE_IDLE = 0x4CA,
    MZ_RUBY_DODGE_STATE_JUDGING = 0x4CB,
    MZ_RUBY_DODGE_STATE_RIGHT = 0x4CC,
    MZ_RUBY_DODGE_STATE_LEFT = 0x4CD,
    MZ_RUBY_DODGE_STATE_DUCK = 0x4CE,
    MZ_RUBY_DODGE_STATE_JUMP = 0x4CF,

    // The state graph of Mz. Ruby's fight: four rounds in which she casts at Sly, then
    // slams her tail and can be hit; after each hit she goes to her next place. In the first round she
    // sends the temple's crocodile jaws at him, in the others the notes he answers on her beat.
    MZ_RUBY_STAGE_INTRO = 0x4EC,
    MZ_RUBY_STAGE_CAST_1 = 0x4ED,
    MZ_RUBY_STAGE_SLAM_1 = 0x4EE,
    MZ_RUBY_STAGE_AFTER_HIT_1 = 0x4EF,
    MZ_RUBY_STAGE_CAST_2 = 0x4F0,       // riding Chumley
    MZ_RUBY_STAGE_SLAM_2 = 0x4F1,
    MZ_RUBY_STAGE_AFTER_HIT_2 = 0x4F2,
    MZ_RUBY_STAGE_CAST_3 = 0x4F3,       // on rising spires
    MZ_RUBY_STAGE_SLAM_3 = 0x4F4,
    MZ_RUBY_STAGE_AFTER_HIT_3 = 0x4F5,
    MZ_RUBY_STAGE_CAST_4 = 0x4F6,       // riding a mosquito
    MZ_RUBY_STAGE_SLAM_4 = 0x4F7,
    MZ_RUBY_STAGE_DEFEATED = 0x4F8,

    // The camera shot of the hideout.
    HIDEOUT_CAMERA_OBJECT_ID = 0x4FD,

    // The first of the souvenir displays, one for each episode with a boss.
    SOUVENIR_DISPLAY_FIRST_EPISODE_ID = 0x515,

    // The security codes a hacking avatar collects.
    HACKING_CODE_ID = 0x52F,

    // The marker of Murray's defeat where Sly loses a life.
    MURRAY_MARKER_LOSE_LIFE = 0x53A,

    // A signal repeater's state graph.
    SIGNAL_REPEATER_STATE_INACTIVE = 0x546,
    SIGNAL_REPEATER_STATE_ACTIVE_BEFORE = 0x547, // already active as the level was reloaded
    SIGNAL_REPEATER_STATE_ACTIVATED = 0x548,
    SIGNAL_REPEATER_STATE_REACTIVATED = 0x549,   // saves once more

    // A speaker's talking animation.
    SPEAKER_TALK_ANIMATION_ID = 0x54A,
};

#endif
