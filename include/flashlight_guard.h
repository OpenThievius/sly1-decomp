// SPDX-License-Identifier: CC0-1.0
// The flashlight guard, an agent that sees with the beam of its flashlight (flashlight_guard.cpp).
#ifndef FLASHLIGHT_GUARD_H
#define FLASHLIGHT_GUARD_H

#include "agent.h"

struct FlashlightBeam;  // flashlight_beam.h
struct SoundLevelEntry; // sound_level.h
struct ZoneShape;       // transform_object.h

// A flashlight guard: it sees what the beam of its flashlight takes in, and what comes close to it.
#define FLASHLIGHT_SEE_THROUGH_CAPACITY 5
struct FlashlightGuard : Agent {
    s32 beamId;
    FlashlightBeam* beam;
    f32 reachRadius;        // outside the beam it sees a target this near, in the ground plane
    f32 reachHeight;        // and no further than this above or below
    f32 sneakMusicRadius;   // the sneaking music plays while the target is this near
    f32 sneakMusicHeight;   // and no further than this above or below
    s32 sneakMusicZoneId;   // or, with one, while the target is in this zone
    ZoneShape* sneakMusicZone;
    BaseObject* lookTarget; // what the beam points at in the current state, or null
    TargetAimPoseSource* beamAim; // aims the beam
    IdObjectSlot stateLookTargets[AGENT_STATE_COUNT]; // the lookTarget of each state
    SoundLevelEntry* sneakSoundLevel; // the sound level of the sneaking music, held while it plays
    s32 searchLoopCount;    // how often the search clip has looped
    s32 alwaysSees;
    s32 blinded;            // it sees nothing
    s32 sightFlags;         // FlashlightSightFlag bits
    s32 seeThroughCount;
    IdObjectSlot seeThroughObjects[FLASHLIGHT_SEE_THROUGH_CAPACITY]; // the objects that do not block its sight
};

// FlashlightGuard::sightFlags.
enum FlashlightSightFlag {
    FLASHLIGHT_SIGHT_FLAG_IGNORES_HIDING = 1,   // sees the player even while he hides
    FLASHLIGHT_SIGHT_FLAG_NO_LINE_OF_SIGHT = 2, // sees through walls
};

typedef char check_FlashlightGuard[sizeof(FlashlightGuard) == 0xD00 ? 1 : -1];

#endif
