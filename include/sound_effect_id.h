// SPDX-License-Identifier: CC0-1.0
// The sounds StartSoundEffect plays: indexes into g_soundEntries, and two special ids. These are the sounds the
// code itself plays; the level data and its scripts give others by number.
#ifndef SOUND_EFFECT_ID_H
#define SOUND_EFFECT_ID_H

enum SoundEffectId {
    SOUND_EFFECT_STREAM_VOICE = -2,         // the stream voice already playing (StartStreamVoice)
    SOUND_EFFECT_NONE = -1,                 // plays nothing
    // Sound bank 0, always loaded.
    SOUND_EFFECT_MZ_RUBY_PHRASE_CUE = 0x0,  // Mz. Ruby's call or Sly's answer begins
    SOUND_EFFECT_TIMER_END = 0x1,           // the timer reaches its limit
    SOUND_EFFECT_TRIGGER_ON = 0x2,          // a trigger that is not silent turned on
    SOUND_EFFECT_CAMERA_TURN = 0x3,         // the player starts to turn the follow camera or recenters it
    SOUND_EFFECT_GRAB = 0x8,                // the player takes hold of a climbable or a hook (their grabSound)
    SOUND_EFFECT_RELEASE = 0x9,             // and lets go of it (their releaseSound)
    SOUND_EFFECT_JUMP_ATTACK = 0xA,         // the player's jump attack
    SOUND_EFFECT_CANE_SWING = 0xB,          // his cane attack
    SOUND_EFFECT_CANE_REACH = 0xD,          // the cane reaching for a hook or climbable
    SOUND_EFFECT_DIVE = 0xE,                // the player's dive
    SOUND_EFFECT_FLOOR_SENSOR_ARMED = 0xF,  // while a floor sensor waits for a touch
    SOUND_EFFECT_ALARM_SIREN = 0x15,        // while an alarm that is not silent sounds
    SOUND_EFFECT_LASER_HUM = 0x1A,          // while a laser is on
    SOUND_EFFECT_SECURITY_SHOCK = 0x1B,     // while a searchlight's beam burns Sly, and while a floor sensor
                                            // in alarm mode waits to shock him
    SOUND_EFFECT_LAST_BOTTLE_COLLECTED = 0x21, // a level's last clue bottle starts to fly to the counter
    SOUND_EFFECT_LIQUID_ENTER = 0x22,       // a body falls into a liquid volume
    SOUND_EFFECT_TREASURE_CHEST_BROKEN = 0x23,
    SOUND_EFFECT_BREAK = 0x2A,              // a breakable without a break sound of its own breaks
    SOUND_EFFECT_NITRO_PICKUP = 0x2C,       // a nitro pickup taken
    SOUND_EFFECT_DART_LAND = 0x33,          // a dart strikes something
    SOUND_EFFECT_DART_STICK = 0x34,         // a dart sticks in a barrel
    SOUND_EFFECT_EXPLOSION = 0x35,          // an explosive without a blast sound of its own goes off
    SOUND_EFFECT_CRAB_HIT = 0x37,
    SOUND_EFFECT_CRITTER_HIT = 0x3A,        // Sly strikes a bee or catches a rat
    SOUND_EFFECT_RAT_SQUEAK = 0x3B,
    SOUND_EFFECT_GUARD_WHISTLE = 0x3F,      // a squad of flashlight guards has spotted Sly
    SOUND_EFFECT_BEE_BUZZ = 0x41,           // a loop
    // The footsteps, of which each step picks one from the first to the last.
    SOUND_EFFECT_FOOTSTEP_FIRST = 0x47,
    SOUND_EFFECT_LAND = 0x49,               // one of the footsteps, also the player landing; after a knockback
                                            // louder the faster the fall
    SOUND_EFFECT_FOOTSTEP_LAST = 0x4A,
    SOUND_EFFECT_BARREL_ENTER = 0x4D,
    SOUND_EFFECT_BARREL_EXIT = 0x4E,
    SOUND_EFFECT_JUMP = 0x4F,
    SOUND_EFFECT_LEAP = 0x50,               // the boosted leap up to a spire or a rail
    SOUND_EFFECT_FAILURE = 0x51,            // a crab gets away with a chest, or a note of Mz. Ruby's hits Sly
    // The splashes of a body moving in a liquid, of which one is picked at random.
    SOUND_EFFECT_SPLASH_1 = 0x52,
    SOUND_EFFECT_SPLASH_2 = 0x53,
    SOUND_EFFECT_SPLASH_3 = 0x54,
    SOUND_EFFECT_SPLASH_4 = 0x55,
    SOUND_EFFECT_LEDGE_GRAB = 0x59,
    SOUND_EFFECT_NITRO_BOOST = 0x5A,        // a nitro is spent
    SOUND_EFFECT_DECOY_SPENT = 0x67,        // a Decoy goes away after its last hit
    SOUND_EFFECT_EXTRA_LIFE_PICKUP = 0x69,
    SOUND_EFFECT_LAST_BOTTLE_RECORDED = 0x6A, // the level's last clue bottle reaches the counter
    SOUND_EFFECT_SPRINT_START = 0x6D,       // a Master Thief Sprint begins
    SOUND_EFFECT_BINOCUCOM_AMBIENT = 0x70,  // a loop while Sly looks through the Binocucom
    SOUND_EFFECT_BINOCUCOM_ZOOM = 0x71,     // a loop while its zoom moves
    // The timer's two ticks, by whether the seconds left are odd. The second also refuses a nitro: with none left,
    // or too soon after the last.
    SOUND_EFFECT_TICK = 0x72,
    SOUND_EFFECT_TOCK = 0x73,
    SOUND_EFFECT_LUCKY_CHARM_PICKUP = 0x74,
    SOUND_EFFECT_SNEAK_NOTE = 0x77,         // PlaySneakNote's sound below level 0
    SOUND_EFFECT_COIN_PICKUP = 0x78,
    SOUND_EFFECT_MENU_MOVE = 0x79,          // a menu's cursor moves (the pause menu, the hideout's choices,
                                            // the warp map), or a button code is entered
    SOUND_EFFECT_MENU_REFUSE = 0x7B,        // a menu refuses: a locked entry picked, the warp map's cursor
                                            // blocked; Mz. Ruby's dodge plays it for a wrong press
    // The two ticks a second of a countdown's last ten seconds. The first also refuses a Circle press: with nothing
    // to do, or invisibility under alert.
    SOUND_EFFECT_COUNTDOWN_TICK = 0x7E,
    SOUND_EFFECT_COUNTDOWN_TOCK = 0x7F,
    SOUND_EFFECT_WARP_MAP_OPEN = 0x8A,      // the warp map opened from the menu
    SOUND_EFFECT_WARP_MAP_CLOSE = 0x8B,     // and closed without a warp
    SOUND_EFFECT_PORTRAIT_OPEN = 0x8C,      // a speaker's portrait window opens
    SOUND_EFFECT_PORTRAIT_CLOSE = 0x8D,     // and closes
    SOUND_EFFECT_BINOCUCOM_RAISE = 0x8E,    // the Binocucom raised
    SOUND_EFFECT_BINOCUCOM_LOWER = 0x8F,    // and lowered
    SOUND_EFFECT_CIRCLE_MOVE = 0x94,        // a sneak or invisibility starting unseen
    SOUND_EFFECT_HURT_HIT = 0xA3,           // the player knocked back, or knocked down and
                                            // thrown up fast
    SOUND_EFFECT_HURT_KNOCKED_DOWN = 0xA6,
    // Treasure in the Depths.
    SOUND_EFFECT_SUBMARINE_ENGINE = 0x14D,  // a loop while the submarine moves
    SOUND_EFFECT_CRAB_LEAVES_TUBE = 0x14E,
    SOUND_EFFECT_TREASURE_CHEST_HIT = 0x14F,
    SOUND_EFFECT_SUBMARINE_GUN_AIM = 0x150, // a loop while the submarine's gun is aimed
    SOUND_EFFECT_CRAB_GRAB = 0x151,         // a crab takes hold of a chest
    SOUND_EFFECT_SUBMARINE_FIRE = 0x152,
    SOUND_EFFECT_MUGGSHOT_FOOTFALL = 0x1CC, // Muggshot's heavy step
    // Sly dodges Mz. Ruby's note.
    SOUND_EFFECT_MZ_RUBY_DODGE_RIGHT = 0x23E,
    SOUND_EFFECT_MZ_RUBY_DODGE_LEFT = 0x23F,
    SOUND_EFFECT_MZ_RUBY_DODGE_DUCK = 0x240,
    SOUND_EFFECT_MZ_RUBY_DODGE_JUMP = 0x241,
    // A vehicle's three loops (StartVehicle), in the sound banks 3, 5 and 6: its idling engine, the
    // engine's revving (the player's own or a rival's) and its slide.
    SOUND_EFFECT_BANK3_VEHICLE_ENGINE_REV_RIVAL = 0x1AD,
    SOUND_EFFECT_BANK3_VEHICLE_SLIDE = 0x1AF,
    SOUND_EFFECT_BANK3_VEHICLE_ENGINE_IDLE = 0x1BB,
    SOUND_EFFECT_BANK3_VEHICLE_ENGINE_REV_PLAYER = 0x1D2,
    SOUND_EFFECT_BANK5_VEHICLE_SLIDE = 0x27D,
    SOUND_EFFECT_BANK5_VEHICLE_ENGINE_IDLE = 0x27F,
    SOUND_EFFECT_BANK5_VEHICLE_ENGINE_REV_RIVAL = 0x280,
    SOUND_EFFECT_BANK5_VEHICLE_ENGINE_REV_PLAYER = 0x2A6,
    SOUND_EFFECT_BANK6_VEHICLE_ENGINE_IDLE = 0x2DB,
    SOUND_EFFECT_BANK6_VEHICLE_ENGINE_REV_RIVAL = 0x2DC,
    SOUND_EFFECT_BANK6_VEHICLE_SLIDE = 0x2DD,
    SOUND_EFFECT_BANK6_VEHICLE_ENGINE_REV_PLAYER = 0x2DE,
};

#endif
