// SPDX-License-Identifier: CC0-1.0
// LiquidVolume (g_liquidVolumeClass): deep water, the swamp's ooze and the like, a collider whose mesh is
// a body of liquid. What sinks into it floats up against gravity and is dragged by its flow
// (ApplyColliderLiquidContact); what falls into it splashes. Water drowns Sly, or takes a charm and puts
// him back at one of its return points.
#ifndef LIQUID_VOLUME_H
#define LIQUID_VOLUME_H

#include "activation_group.h"
#include "collider.h"
#include "contact_hazard.h"

struct LiquidVolume : Collider {
    ColliderAttachment* floaters; // the colliders in it, linked by ColliderAttachment::nextOwn
    ObjectSet group;        // what the world updates together (RegisterActivationGroup): the volume, then its floaters
    Vec4 flowVelocity;      // how the liquid runs, in the volume's frame
    s32 splashes;           // set, what falls in or moves in it splashes
    s32 splashSoundEnabled; // a splash makes a sound
    s32 splashBurstEnabled; // a fast splash throws up droplets
    s32 drownsPlayer;       // set, it is water to Sly (UpdatePlayerWaterContact)
    HazardReturnPoints returnPoints; // where Sly is put back
};

typedef char check_LiquidVolume[sizeof(LiquidVolume) == 0x6B0 ? 1 : -1];

#endif
