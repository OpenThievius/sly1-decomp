// SPDX-License-Identifier: CC0-1.0
// The ids of the level data. Every level numbers its names from one list: the objects the code
// finds by id (FindFirstObjectById), the keys of state walkers, the markers of animation clips,
// step sequences, textures and animation records. So one id means one thing in every level, and
// the class code names the ids it looks for here. Sections are in the order of their first ids;
// each holds one class's or one subsystem's ids.
#ifndef LEVEL_IDS_H
#define LEVEL_IDS_H

enum LevelId {
    // The ids of the records the code creates itself (CreateTypedRecord): the world, the camera, and
    // the pooled effect owners and particle systems the world keeps.
    WORLD_RECORD_ID = 0x003,
    CAMERA_RECORD_ID = 0x004,
    EFFECT_OWNER_RECORD_ID = 0x00A,
    PARTICLE_SYSTEM_RECORD_ID = 0x00B,

    // The animation of collecting a key: the player's sub-state animation for it and an agent's clip.
    KEY_COLLECTED_CLIP = 0x0EF,

    // The marker in a jump clip where its fall begins: a fall that does not follow the jump's rise
    // starts its clip there.
    JUMP_CLIP_MARKER_FALL = 0x134,

    // The codes of animation markers (OBJECT_NOTIFY_ANIMATION_MARKER's code: an event of a clip
    // that tells the object playing it) that the objects act on, named by what the player or the guards
    // (the agents) do on them. Other objects act on the same codes: the turret, the turret van, the
    // hover blaster and the jetpack on the two press markers, Mz. Ruby on the projectile marker.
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
    ANIMATION_MARKER_PRESS_ARM = 0x15E,         // a press window opens: the player's, the turret's,
                                                // the turret van's and the jetpack's pressArmed is
                                                // set, the hover blaster's second stick armed
    ANIMATION_MARKER_PRESS_DISARM = 0x15F,      // it closes again
    // The guards' (HandleAgentNotification's).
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

    // The clip marker event whose time is the pose a foot probe is measured at [inference: the foot
    // planted]; time 0 when the clip has none.
    FOOT_PROBE_MARKER_EVENT = 0x142,

    // Entries of the player's state graph (Player::stateGraph) the code moves its walker to.
    PLAYER_WALKER_ENTRY_STAND = 0x146,            // standing still; a standing attack or recoil returns here
    PLAYER_WALKER_ENTRY_EDGE = 0x148,             // standing where the foot probes find no ground [inference: teetering at an edge]
    PLAYER_WALKER_ENTRY_LAND = 0x149,             // landing from the air
    PLAYER_WALKER_ENTRY_LAND_HARD = 0x14A,        // landing after a long fall
    PLAYER_WALKER_ENTRY_SWING_HANG_STILL = 0x14B, // PLAYER_SUBSTATE_SWING_HANG_STILL
    PLAYER_WALKER_ENTRY_SPIRE_ENTER = 0x14C,      // turning onto a spire
    PLAYER_WALKER_ENTRY_RAIL_ENTER = 0x14D,       // turning onto a rail without its lean blend
    PLAYER_WALKER_ENTRY_STANDING_ATTACK = 0x14F,  // PLAYER_CANE_MODE_ATTACK_A/B_STANDING, when the graph has it

    // The animation record of the cane's swoosh trail (Player::trail).
    CANE_TRAIL_RECORD = 0x15A,

    // The textures (animation records) of the player's hurt rings [inference: the shock and burn
    // effects]; Muggshot's burn ring draws the fire one too.
    RING_TEXTURE_ELECTRIC = 0x15C,
    RING_TEXTURE_FIRE = 0x15D,

    // A charm anchor and the three charm displays after it, which the turret (through its agent), the
    // jetpack and the hacking avatar link.
    CHARM_ANCHOR_ID = 0x160,
    FIRST_CHARM_DISPLAY_ID = 0x161,

    // Murray's clips for a hit that defeats him and one that only hurts him, each with the alternate
    // for a HIT_KIND_SINK hit.
    MURRAY_DEFEAT_SINK_CLIP = 0x16A,
    MURRAY_HURT_SINK_CLIP = 0x16B,
    MURRAY_DEFEAT_CLIP = 0x16C,
    MURRAY_HURT_CLIP = 0x16D,

    // The animation of charmLossObject that FinishSwitchedCollider plays (its id).
    SWITCHED_CHARM_LOSS_ANIMATION_ID = 0x18C,

    // The markers of the Dive Collection animation (Player::markerAnim) that StepPlayerInAir and
    // UpdatePlayerInAir read.
    DIVE_MARKER_REST = 0x1BA,           // until it: hold still in the air
    DIVE_MARKER_LIFT = 0x1BB,           // until it: float against gravity; at it, land the dive

    // The arrival point in the hub that an episode's intro level leads to (BeginLevelExit).
    HUB_ARRIVAL_FROM_INTRO = 0x1BD,

    // The arrival point the game starts at, in level 3, once PAL's language is chosen.
    LANGUAGE_CHOSEN_ARRIVAL = 0x1BE,

    // The warp pages of the map screen's episodes 1 to 5 (WarpPage::slot).
    WARP_PAGE_EPISODE_4 = 0x1C6,
    WARP_PAGE_EPISODE_1 = 0x1C7,
    WARP_PAGE_EPISODE_2 = 0x1C8,
    WARP_PAGE_EPISODE_3 = 0x1C9,
    WARP_PAGE_EPISODE_5 = 0x1CA,

    // A switch's markers: the one with this id goes first in its list, the off end.
    SWITCH_OFF_MARKER_ID = 0x200,

    // The ids of the lights and the member groups the code creates (CreateTypedRecord).
    CREATED_LIGHT_ID = 0x201,
    MEMBER_GROUP_ID = 0x202,

    // The nodes of an alarm's state graph its walker heads for in each AlarmState (alarm.h).
    ALARM_GRAPH_IDLE = 0x21A,
    ALARM_GRAPH_SOUNDING = 0x21F,
    ALARM_GRAPH_DISABLED = 0x220,

    AIM_SPOT_ID = 0x22A,                // the id of a placed object's own aim spot (class CLASS_AIM_SPOT)

    // The keys the state walkers of the lock and its padlocks are set to. StartKeyLock starts every
    // walker at KEY_LOCK_OPEN_ALL when the current episode has the lock's flag, else at
    // KEY_LOCK_LOCKED; the player's key scene sets the others (HandlePlayerNotification,
    // RunPlayerQueuedActivations).
    KEY_LOCK_LOCKED = 0x22E,            // the lock waits for Sly
    KEY_LOCK_OPEN_ALL = 0x22F,          // every key found: the lock and each padlock open
    KEY_LOCK_OPEN_SOME = 0x230,         // a padlock given a key, or the lock, while keys are still missing
    KEY_LOCK_MISSING = 0x231,           // a padlock whose key is not found yet

    // The first ids of the objects a bee swarm shows: up to 16 flying ones and, in perch mode, 8
    // perched ones, each run numbered on from its first.
    BEE_FLY_OBJECT_ID_FIRST = 0x23C,
    BEE_PERCH_OBJECT_ID_FIRST = 0x24D,

    // The state walker keys SetPickupState starts for each state (idleKey replaces the rest key).
    PICKUP_KEY_FALLING = 0x260,
    PICKUP_KEY_IDLE = 0x261,
    PICKUP_KEY_PULLED = 0x262,
    PICKUP_KEY_VANISHING = 0x263,

    // The ids of the frames a rat draws itself with (LoadRat): the wandering cycle below
    // RAT_FLEE_FRAME_FIRST_ID, the fleeing cycle from it to RAT_FRAME_LAST_ID.
    RAT_FRAME_FIRST_ID = 0x269,
    RAT_FLEE_FRAME_FIRST_ID = 0x279,
    RAT_FRAME_LAST_ID = 0x287,

    // A laser's cut effect (an effect spawner) of this id is held at a beam's cut only by bodies
    // carrying COLLIDER_FLAG_LOCKED_TO_BODY; the others by any body that cuts the beam.
    LASER_LOCKED_BODY_SPAWNER_ID = 0x289,

    // The chest hunt's submarine: the keys its state and sub-state walkers are sent to, and the two
    // messages that each resume one of its spawners.
    SUBMARINE_KEY_IDLE = 0x28F,
    SUBMARINE_KEY_MOVING = 0x290,
    SUBMARINE_AIM_KEY_RESTING = 0x293,
    SUBMARINE_AIM_KEY_AIMING = 0x294,
    SUBMARINE_MESSAGE_START_SPAWNER_A = 0x295,
    SUBMARINE_MESSAGE_START_SPAWNER_B = 0x296,

    // The binding key that hands a crab's partner to its grab and carry animations.
    BINDING_KEY_PARTNER = 0x2A0,

    // The keys of a dart shooter's state walker (DartShooter::walker).
    SHOOTER_KEY_IDLE = 0x2B7,           // nothing to aim at; the aim part rests at its initial pose
    SHOOTER_KEY_AIM_AT_SLY = 0x2B8,     // Sly is near: aims at him
    SHOOTER_KEY_AIM_AT_RAT = 0x2B9,     // aims at a rat in range
    SHOOTER_KEY_THROW_AT_SLY = 0x2BA,   // throws, then back to SHOOTER_KEY_AIM_AT_SLY
    SHOOTER_KEY_THROW_AT_RAT = 0x2BB,   // throws, then back to SHOOTER_KEY_AIM_AT_RAT

    // Sir Raleigh (RaleighBoss::phase): he bounces after Sly over a ring of six platforms (bouncesLeft);
    // when they run out he gives the chase up and stands facing Sly [inference: deflated, open to the
    // cane]; each hit (AGENT_STATE_HURT) moves to the next phase.
    RALEIGH_PHASE_INTRO = 0x2D7,          // the walker's first key
    RALEIGH_PHASE_1 = 0x2D8,              // every platform raised
    RALEIGH_PHASE_2 = 0x2D9,              // every platform sunk but the one nearest Sly
    RALEIGH_PHASE_3 = 0x2DA,              // each new platform he lands on starts sinking, but not the one his last bounce lands on; landings count his bounces
    RALEIGH_PHASE_4 = 0x2DB,              // every platform sunk but Sly's; the only phase he attacks in (his tongue spin)
    RALEIGH_PHASE_AFTER_LAST_HIT = 0x2DC, // a hurt state in RALEIGH_PHASE_4 moves here
    RALEIGH_PHASE_DEFEATED = 0x2DD,

    // The keys Sir Raleigh gives each platform's state walker.
    RALEIGH_PLATFORM_RAISED = 0x2DE,
    RALEIGH_PLATFORM_SUNK = 0x2DF,
    RALEIGH_PLATFORM_SINKING = 0x2E0,   // landed on in RALEIGH_PHASE_3 [inference: it lights up, then sinks]

    // The follower's (carmelita.cpp) state walker keys, one per mode (and clip variant).
    FOLLOWER_KEY_TURN = 0x2EF,
    FOLLOWER_KEY_LEAP = 0x2F0,
    FOLLOWER_KEY_LAUNCH_0 = 0x2F1,      // attack pattern follower mode 0 (and others)
    FOLLOWER_KEY_LAUNCH_1 = 0x2F2,      // attack pattern follower mode 1
    FOLLOWER_KEY_IDLE = 0x2F3,
    FOLLOWER_KEY_ATTACK = 0x2F4,        // attack pattern follower modes other than 0 and 1, or mode 0 at random
    FOLLOWER_KEY_ATTACK_0 = 0x2F5,      // attack pattern follower mode 0
    FOLLOWER_KEY_ATTACK_1 = 0x2F6,      // attack pattern follower mode 1

    // The codes of the animation markers (notification 0x13) the follower acts on.
    FOLLOWER_MARKER_LAUNCH_ITEM = 0x2FD, // launch the pool item at the look target
    FOLLOWER_MARKER_VOICE = 0x2FE,       // start a random voice line, 20 times in 101 (StartRandomStreamVoice)
    FOLLOWER_MARKER_ATTACK = 0x2FF,      // back to attacking
    FOLLOWER_MARKER_LEAP = 0x300,        // leap at the followed object

    // The id of the object the follower's trail follows (Carmelita::trailObject).
    FOLLOWER_TRAIL_OBJECT_ID = 0x302,

    // The id of the player's own camera zone (Player::ownCameraZone).
    PLAYER_CAMERA_ZONE_ID = 0x316,

    // The first of a clue bottle's 32 keyframe objects (its bob).
    CLUE_BOTTLE_KEYFRAME_FIRST = 0x318,

    // The step sequences the chest hunt manager shows (object ids, searched for over the whole world).
    CHEST_HUNT_SEQUENCE_INTRO = 0x33B,
    CHEST_HUNT_SEQUENCE_SUCCESS = 0x33D,
    CHEST_HUNT_SEQUENCE_FAILURE = 0x33E,

    // The scenes a clue bottle starts once each: on the first bottle found, and on the last of the level.
    SEQUENCE_FIRST_BOTTLE = 0x348,
    SEQUENCE_LAST_BOTTLE = 0x34A,

    // The state a speaker's state walker is sent to when it takes a portrait [inference: its talk pose].
    SPEAKER_PORTRAIT_STATE = 0x34C,

    // The hover blaster's state walker keys.
    HOVER_BLASTER_KEY_PARK = 0x351,     // HOVER_BLASTER_STATE_PARKED's target
    HOVER_BLASTER_KEY_STAND = 0x352,    // HOVER_BLASTER_STATE_STEERED's target, and where it stands while steered
    HOVER_BLASTER_KEY_AIMED = 0x353,    // steered, the right stick pushed about the way it faces [inference: its clip fires]
    HOVER_BLASTER_KEY_HIT = 0x354,      // HOVER_BLASTER_STATE_HIT's (teleported to)
    HOVER_BLASTER_KEY_THROWN = 0x355,   // HOVER_BLASTER_STATE_THROWN's (teleported to)

    // The keys of the turret's state walker and the message it reacts to.
    TURRET_KEY_OFF = 0x358,             // switched off
    TURRET_KEY_AIMING = 0x359,          // switched on, the sight up
    TURRET_KEY_FIRE = 0x35A,            // the pool's chosen object is launched
    TURRET_MESSAGE_LAUNCH = 0x35B,      // from the walker's animation: launch now

    // The turret van's state walker keys.
    TURRET_VAN_KEY_OFF = 0x35E,
    TURRET_VAN_KEY_READY = 0x35F,
    TURRET_VAN_KEY_FIRE = 0x360,        // while Square is held
    TURRET_VAN_KEY_HIT = 0x361,
    TURRET_VAN_KEY_THROWN = 0x362,

    // The animation record of the aim reticle's icon (the jetpack's and the turret van's).
    RETICLE_ICON = 0x36A,

    // The robo falcon's state walker keys: the start of the run, and the near end.
    ROBO_FALCON_KEY_START = 0x36E,
    ROBO_FALCON_KEY_NEAR_END = 0x36F,

    // A vault dial's digit wheel, found under the vault.
    VAULT_DIAL_OBJECT_ID = 0x37A,

    // What OpenVault starts once a vault with a reward opens: the object (in its group, unattached
    // ones included) with one of these ids, the Police File's own sequence or every other vault's.
    VAULT_OPENED_SEQUENCE_POLICE_FILE = 0x37E,
    VAULT_OPENED_SEQUENCE_PAGE = 0x37F,

    // The vault's state walker keys: at rest, each of the three dials selected and turned up or down,
    // opening and open; a dial's own walker rests on VAULT_KEY_DIGIT0 plus its digit.
    WALKER_KEY_REST = 0x384,            // the vault's at rest, and where a path follower not of the tally kind starts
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

    // The scenes a vault queues the first and the second time Sly works one.
    SEQUENCE_VAULT_FIRST = 0x39A,
    SEQUENCE_VAULT_SECOND = 0x39B,

    // The flamethrower's carry walker keys (SwampSkiff::carryWalker).
    SWAMP_SKIFF_CARRY_AT_REST = 0x3DB,  // ready to fire
    SWAMP_SKIFF_CARRY_FIRING = 0x3DC,

    // Piranha Lake (SwampSkiff::stageWalker, whose first key the level gives).
    SWAMP_SKIFF_STAGE_PLAYING = 0x3F3,
    SWAMP_SKIFF_STAGE_WON = 0x3F4,       // every torch lit [inference: the count reached its limit]
    SWAMP_SKIFF_STAGE_TIMED_OUT = 0x3F5, // the time ran out first (EndSwampSkiffOnTimeout)

    // A chicken spawn's children.
    CHICKEN_SPAWN_ANCHOR_ID = 0x3F6,    // a spawn's child the chicken is placed at
    CHICKEN_SPAWN_ANIMATION_ID = 0x3F7, // a spawn's child animation played as one comes out

    // The chicken hunt of Down Home Cooking (ChickenHuntManager::stageWalker). Key 0x3FC is not in the
    // code.
    CHICKEN_HUNT_STAGE_START = 0x3FB,     // the walker's first key
    CHICKEN_HUNT_STAGE_PLAYING = 0x3FD,   // the timer and the count shown; chickens and roosters released
    CHICKEN_HUNT_STAGE_WON = 0x3FE,       // the count reached its goal (CountWhackedChicken)
    CHICKEN_HUNT_STAGE_TIMED_OUT = 0x3FF, // the time ran out first (EndChickenHuntOnTimeout)

    // The id of the contact breakables whose breaking (OBJECT_NOTIFY_MASKED_BROKEN) scores one
    // for a tally-kind follower's side (path_follower.cpp's StartPathFollower listens to them).
    PATH_FOLLOWER_TALLY_COLLIDER_ID = 0x426,

    // The id of the state graph whose walker runs the race.
    RACE_GRAPH_ID = 0x42C,

    // The keys of the race's walker.
    RACE_KEY_START = 0x42E,             // before the race is on: "Restart Race" sends the walker back here [inference]
    RACE_KEY_RACING = 0x42F,            // the race is on
    RACE_KEY_RIVAL_FINISHED = 0x430,    // a rival finished first, the player still drives
    RACE_KEY_LOST = 0x431,              // the player lost
    RACE_KEY_WON = 0x432,               // the player won
    RACE_KEY_RETRY = 0x434,             // "Try again?" answered Yes (ActivatePauseMenuSelection)
    RACE_KEY_GIVE_UP = 0x435,           // "Try again?" answered No

    // The id of the guard squads the code creates (CreateGuardSquad).
    GUARD_SQUAD_ID = 0x436,

    // Muggshot (MuggshotBoss::walker's key): he fights from three places in turn and retreats after
    // each fight, which the level's script ends (AdvanceMuggshotBossPhase,
    // g_muggshotBossRetreatStages).
    MUGGSHOT_STAGE_START = 0x438,       // stays at home; idle while his squad is calm
    MUGGSHOT_STAGE_WAITING = 0x439,     // stays at home (role not shown)
    MUGGSHOT_STAGE_FIGHT_1 = 0x43A,     // fires when he has a clear line to Sly
    MUGGSHOT_STAGE_RETREAT_1 = 0x43B,
    MUGGSHOT_STAGE_FIGHT_2 = 0x43C,     // the same
    MUGGSHOT_STAGE_RETREAT_2 = 0x43D,
    MUGGSHOT_STAGE_FIGHT_3 = 0x43E,     // fires with no line test, aiming higher
    MUGGSHOT_STAGE_DEFEATED = 0x43F,

    // Muggshot's: the markers of his clips he acts on, and two objects that never block his line.
    MUGGSHOT_MARKER_FIRE_FIRST = 0x442,  // fire from the first pool
    MUGGSHOT_MARKER_FIRE_SECOND = 0x443, // fire from the second pool
    MUGGSHOT_MARKER_BURN_ON = 0x444,     // start drawing the burn ring
    MUGGSHOT_MARKER_BURN_OFF = 0x445,
    MUGGSHOT_SEE_THROUGH_ID_A = 0x449,   // two objects that never block his line
    MUGGSHOT_SEE_THROUGH_ID_B = 0x44A,

    // The keys of the jetpack's state walker (stateGraph, level data) that Square moves it between:
    // two pairs, the first from JETPACK_WALKER_FIRST_PAIR and the second from JETPACK_WALKER_SECOND_PAIR
    // [inference: each pair fires a rocket from one of the two launchers (turnedParts), so that
    // holding Square fires from each in turn].
    JETPACK_WALKER_FIRST_PAIR = 0x44F,
    JETPACK_WALKER_SECOND_PAIR = 0x451,

    // The jetpack's clips' event for the moment Sly lets go in the fall (the window for Cross to end a
    // charm hit opens and closes on ANIMATION_MARKER_PRESS_ARM and ANIMATION_MARKER_PRESS_DISARM).
    JETPACK_CLIP_EVENT_RELEASE = 0x467,

    // The hacking avatar's state walker keys while the right stick rests and while it aims, which a
    // tally path follower's walker also uses: it starts at the first, and Square sends it to the
    // second [inference: idle, and firing or attacking].
    WALKER_KEY_IDLE = 0x484,
    WALKER_KEY_ATTACK = 0x485,          // a hacking avatar's walker while the right stick aims, a tally path follower's
                                        // on Square [inference: firing, attacking]

    // The first animated color record of a colored triangle set's five lists.
    TRIANGLE_LIST_COLOR_RECORD = 0x48E,

    // The title screen logo's animation record.
    TITLE_LOGO_ANIM_RECORD = 0x493,

    // The world object whose animation players stop when a saved game resumes on the title level,
    // as FindFirstObjectById finds it.
    RESUME_ANIMATIONS_ID = 0x494,

    // The world object whose animation players run only while no Binocucom screen is up, as
    // FindFirstObjectById finds it (search flags 0x105).
    FROZEN_ANIMATIONS_ID = 0x495,

    // Mz. Ruby's dodge collider's walker keys [inference: idle, judging Sly's answers, and the
    // dodge of each button: Square dodges right, Circle left, Triangle ducks and Cross jumps].
    MZ_RUBY_DODGE_STATE_IDLE = 0x4CA,
    MZ_RUBY_DODGE_STATE_JUDGING = 0x4CB,
    MZ_RUBY_DODGE_STATE_RIGHT = 0x4CC,
    MZ_RUBY_DODGE_STATE_LEFT = 0x4CD,
    MZ_RUBY_DODGE_STATE_DUCK = 0x4CE,
    MZ_RUBY_DODGE_STATE_JUMP = 0x4CF,

    // Mz. Ruby (MzRubyBoss::walker's key): four rounds, each a spell she casts (notes Sly answers
    // with the buttons, MzRubyNote) and then a slam that opens her to a hit, between them the
    // stages after each hit. The rounds' order and the hits follow the fight's four; which round
    // is which spell is [inference]. The code sets the first round apart: in INTRO, CAST_1 and SLAM_1
    // her idle loops every two beats, and SLAM_1's slam spans two beats rather than a bar
    // (EnterMzRubyBossState) [inference: the first round is the temple's jaws, the next three the
    // button rounds].
    MZ_RUBY_STAGE_INTRO = 0x4EC,
    MZ_RUBY_STAGE_CAST_1 = 0x4ED,       // she casts notes; she attacks only with a note's clip pending
    MZ_RUBY_STAGE_SLAM_1 = 0x4EE,       // her power meter shown; she attacks only on a beat (MzRubySlamGate)
    MZ_RUBY_STAGE_AFTER_HIT_1 = 0x4EF,
    MZ_RUBY_STAGE_CAST_2 = 0x4F0,
    MZ_RUBY_STAGE_SLAM_2 = 0x4F1,
    MZ_RUBY_STAGE_AFTER_HIT_2 = 0x4F2,
    MZ_RUBY_STAGE_CAST_3 = 0x4F3,
    MZ_RUBY_STAGE_SLAM_3 = 0x4F4,
    MZ_RUBY_STAGE_AFTER_HIT_3 = 0x4F5,
    MZ_RUBY_STAGE_CAST_4 = 0x4F6,
    MZ_RUBY_STAGE_SLAM_4 = 0x4F7,
    MZ_RUBY_STAGE_DEFEATED = 0x4F8,     // only in the music's sections [inference: defeated]

    // The camera shot the open hideout caption hands the camera back to [inference: the hideout view].
    HIDEOUT_CAMERA_OBJECT_ID = 0x4FD,

    // The souvenir display of episode 1; those of episodes 2 to 5 follow it.
    SOUVENIR_DISPLAY_FIRST_EPISODE_ID = 0x515,

    // The id of the objects a hacking avatar collects (NoteHackingAvatarContact) [inference: the
    // security codes].
    HACKING_CODE_ID = 0x52F,

    // The marker of Murray's state player's clip that costs the player a life.
    SEEK_MARKER_LOSE_LIFE = 0x53A,

    // The keys of a signal repeater's state graph its walker is sent to.
    SIGNAL_REPEATER_STATE_INACTIVE = 0x546,      // started with its flag clear
    SIGNAL_REPEATER_STATE_ACTIVE_BEFORE = 0x547, // started with its flag set (activated before the last death)
    SIGNAL_REPEATER_STATE_ACTIVATED = 0x548,     // activated now for the first time
    SIGNAL_REPEATER_STATE_REACTIVATED = 0x549,   // activated again

    // The id of a speaker's own talking animation, among its group's objects.
    SPEAKER_TALK_ANIMATION_ID = 0x54A,
};

#endif
