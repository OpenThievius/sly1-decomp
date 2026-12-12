// SPDX-License-Identifier: CC0-1.0
// The codes of animation markers (OBJECT_NOTIFY_ANIMATION_MARKER's code: an event of a clip that
// tells the object playing it) that the objects act on, named by what the player does on them. Other
// objects act on the same codes: the turret and the hover blaster on the two press markers.
// Written for this project from what retail's code does.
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
    ANIMATION_MARKER_PRESS_ARM = 0x15E,       // a press window opens: the player's and the turret's
                                              // pressArmed is set, the hover blaster's second stick armed
    ANIMATION_MARKER_PRESS_DISARM = 0x15F,    // it closes again
};

#endif
