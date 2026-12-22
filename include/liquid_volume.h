// SPDX-License-Identifier: CC0-1.0
// LiquidVolume (g_liquidVolumeClass): deep water, the swamp's ooze and the like, a collider whose mesh is
// a body of liquid. What sinks into it floats up against gravity and is dragged by its flow
// (ApplyColliderLiquidContact); what falls into it splashes. Water drowns Sly, or takes a charm and puts
// him back at one of its return points.
#ifndef LIQUID_VOLUME_H
#define LIQUID_VOLUME_H

#include "collider.h"
#include "contact_hazard.h"

// The objects the world updates with the volume (RegisterActivationGroup): the volume, then its floaters.
struct LiquidVolumeGroup {
    u8 reserved[8];
    s32 count;
    Collider** items;
};

struct LiquidVolume : Collider {
    ColliderAttachment* floaters; // the colliders in it (ColliderAttachment::nextOwn)
    LiquidVolumeGroup group;
    Vec4 flowVelocity;      // how the liquid runs, in the volume's frame
    s32 splashes;           // nonzero, what falls in or moves in it splashes...
    s32 splashSoundEnabled; // ...with a sound...
    s32 splashBurstEnabled; // ...and droplets when it is fast
    s32 drownsPlayer;       // nonzero, water to Sly (UpdatePlayerWaterContact)
    HazardReturnPoints returnPoints; // where Sly is put back
};

typedef char check_LiquidVolume[sizeof(LiquidVolume) == 0x6B0 ? 1 : -1];

#endif
