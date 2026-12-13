// SPDX-License-Identifier: CC0-1.0
// The codes of animation markers (OBJECT_NOTIFY_ANIMATION_MARKER's code: an event of a clip that
// tells the object playing it) that the objects act on, named by what the player or the guards (the
// agents) do on them. Other objects act on the same codes: the turret, the turret van, the hover
// blaster and the jetpack on the two press markers, Mz. Ruby on the projectile marker.
// Written for this project from what the game's code does.
#ifndef ANIMATION_MARKER_H
#define ANIMATION_MARKER_H

enum AnimationMarker {
    ANIMATION_MARKER_ROOT_MOTION = 0x138,     // take the velocity from the clip's moved track
    ANIMATION_MARKER_HOLD_FOCUS = 0x13A,
    ANIMATION_MARKER_RELEASE_FOCUS = 0x13B,
    ANIMATION_MARKER_SPIN_START = 0x13C,
    ANIMATION_MARKER_SPIN_STOP = 0x13D,
    ANIMATION_MARKER_KEYS_FLY_OUT = 0x13E,    // key scene: effects fly from Sly to the keys
    ANIMATION_MARKER_KEYS_RETURN_END = 0x13F, // key scene: the time the returning effects arrive
    ANIMATION_MARKER_KEYS_OPEN = 0x140,       // key scene: the keys open their locks
    ANIMATION_MARKER_NEXT_ATTACK = 0x143,     // the next attack may start
    ANIMATION_MARKER_CALLBACK = 0x144,        // run the player's callback
    ANIMATION_MARKER_PRESS_ARM = 0x15E,       // a press window opens: the player's, the turret's,
                                              // the turret van's and the jetpack's pressArmed is
                                              // set, the hover blaster's second stick armed
    ANIMATION_MARKER_PRESS_DISARM = 0x15F,    // it closes again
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
};

#endif
