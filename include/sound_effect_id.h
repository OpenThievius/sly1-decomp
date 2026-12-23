// SPDX-License-Identifier: CC0-1.0
// The sounds StartSoundEffect plays: indexes into g_soundEntries, and two special ids.
#ifndef SOUND_EFFECT_ID_H
#define SOUND_EFFECT_ID_H

enum SoundEffectId {
    SOUND_EFFECT_STREAM_VOICE = -2,         // the stream voice already playing (StartStreamVoice)
    SOUND_EFFECT_NONE = -1,                 // plays nothing
    SOUND_EFFECT_TIMER_END = 0x1,           // the timer reaches its limit
    SOUND_EFFECT_GRAB = 0x8,                // the player takes hold of a climbable or a hook (their grabSound)
    SOUND_EFFECT_RELEASE = 0x9,             // and lets go of it (their releaseSound)
    SOUND_EFFECT_JUMP_ATTACK = 0xA,         // the player's jump attack
    SOUND_EFFECT_DIVE = 0xE,                // the player's dive
    SOUND_EFFECT_LIQUID_ENTER = 0x22,       // a body falls into a liquid volume
    SOUND_EFFECT_NITRO_PICKUP = 0x2C,       // a nitro pickup taken
    SOUND_EFFECT_LAND = 0x49,               // the player lands; after a knockback louder the faster
                                            // the fall
    SOUND_EFFECT_BARREL_ENTER = 0x4D,
    SOUND_EFFECT_BARREL_EXIT = 0x4E,
    SOUND_EFFECT_JUMP = 0x4F,
    SOUND_EFFECT_LEAP = 0x50,               // the boosted leap up to a spire or a rail
    SOUND_EFFECT_LEDGE_GRAB = 0x59,
    SOUND_EFFECT_EXTRA_LIFE_PICKUP = 0x69,
    SOUND_EFFECT_TIMER_TICK_ODD = 0x72,     // the timer's tick as each second passes, by the second left
    SOUND_EFFECT_TIMER_TICK_EVEN = 0x73,
    SOUND_EFFECT_LUCKY_CHARM_PICKUP = 0x74,
    SOUND_EFFECT_SNEAK_NOTE = 0x77,         // PlaySneakNote's sound below level 0
    SOUND_EFFECT_COIN_PICKUP = 0x78,
    SOUND_EFFECT_MENU_MOVE = 0x79,          // a menu's cursor moves (the pause menu, the hideout's choices,
                                            // the warp map)
    SOUND_EFFECT_MENU_REFUSE = 0x7B,        // a menu refuses: a locked entry picked, the warp map's cursor
                                            // blocked; Mz. Ruby's dodge plays it for a wrong press
    SOUND_EFFECT_CIRCLE_REFUSED = 0x7E,     // a Circle press with nothing to do, or invisibility
                                            // under alert
    SOUND_EFFECT_TIMER_COUNTDOWN_TICK = SOUND_EFFECT_CIRCLE_REFUSED, // the two ticks a second of a
    SOUND_EFFECT_TIMER_COUNTDOWN_TOCK = 0x7F,                        // countdown's last ten seconds
    SOUND_EFFECT_WARP_MAP_OPEN = 0x8A,      // the warp map opened from the menu
    SOUND_EFFECT_WARP_MAP_CLOSE = 0x8B,     // and closed without a warp
    SOUND_EFFECT_BINOCUCOM_RAISE = 0x8E,    // the Binocucom raised
    SOUND_EFFECT_BINOCUCOM_LOWER = 0x8F,    // and lowered
    SOUND_EFFECT_CIRCLE_MOVE = 0x94,        // a sneak or invisibility starting unseen
    SOUND_EFFECT_HURT_HIT = 0xA3,           // the player knocked back, or knocked down and
                                            // thrown up fast
    SOUND_EFFECT_HURT_KNOCKED_DOWN = 0xA6,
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
