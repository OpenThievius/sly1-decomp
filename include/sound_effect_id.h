// SPDX-License-Identifier: CC0-1.0
// The sound ids StartSoundEffect takes (sound_system.cpp): an index into g_soundEntries, or one of
// the two special ids below. The names are from where the code plays them; a sound played in two
// places under one meaning has one name.
#ifndef SOUND_EFFECT_ID_H
#define SOUND_EFFECT_ID_H

enum SoundEffectId {
    SOUND_EFFECT_STREAM_VOICE = -2,         // the stream voice already playing (StartStreamVoice)
    SOUND_EFFECT_NONE = -1,                 // plays nothing
    SOUND_EFFECT_JUMP_ATTACK = 0xA,         // the player's jump attack [inference]
    SOUND_EFFECT_DIVE = 0xE,                // the player's dive [inference]
    SOUND_EFFECT_LIQUID_ENTER = 0x22,       // a body falls into a liquid volume [inference: a splash]
    SOUND_EFFECT_NITRO_PICKUP = 0x2C,       // a nitro pickup taken
    SOUND_EFFECT_LAND = 0x49,               // the player lands; after a knockback louder the faster
                                            // the fall [inference]
    SOUND_EFFECT_BARREL_ENTER = 0x4D,       // [inference]
    SOUND_EFFECT_BARREL_EXIT = 0x4E,        // [inference]
    SOUND_EFFECT_JUMP = 0x4F,               // [inference]
    SOUND_EFFECT_LEAP = 0x50,               // the boosted leap up to a spire or a rail [inference]
    SOUND_EFFECT_LEDGE_GRAB = 0x59,         // [inference]
    SOUND_EFFECT_EXTRA_LIFE_PICKUP = 0x69,
    SOUND_EFFECT_LUCKY_CHARM_PICKUP = 0x74,
    SOUND_EFFECT_LOW_LEVEL_DRONE = 0x77,    // PlaySoundWithWanderingPitch's sound below level 0 [inference]
    SOUND_EFFECT_COIN_PICKUP = 0x78,
    SOUND_EFFECT_MENU_MOVE = 0x79,          // a menu's cursor moves (the pause menu, the hideout's choices,
                                            // the warp map)
    SOUND_EFFECT_MENU_REFUSE = 0x7B,        // a menu refuses: a locked entry picked, the warp map's cursor
                                            // blocked; Mz. Ruby's dodge plays it for a wrong press
    SOUND_EFFECT_CIRCLE_REFUSED = 0x7E,     // a Circle press with nothing to do, or invisibility
                                            // under alert [inference]
    SOUND_EFFECT_WARP_MAP_OPEN = 0x8A,      // the warp map opened from the menu (SetWarpPageMode)
    SOUND_EFFECT_WARP_MAP_CLOSE = 0x8B,     // and closed without a warp
    SOUND_EFFECT_BINOCUCOM_RAISE = 0x8E,    // the Binocucom raised (SetBinocucomState)
    SOUND_EFFECT_BINOCUCOM_LOWER = 0x8F,    // and lowered
    SOUND_EFFECT_CIRCLE_MOVE = 0x94,        // a sneak or invisibility starting unseen [inference]
    SOUND_EFFECT_HURT_HIT = 0xA3,           // the player knocked back, or knocked down and
                                            // thrown up fast [inference]
    SOUND_EFFECT_HURT_KNOCKED_DOWN = 0xA6,  // [inference]
};

#endif
