// SPDX-License-Identifier: CC0-1.0
// Class 0x1F (descriptor g_liquidVolumeClass, 0x6B0 bytes), a liquid volume: a collider whose plane
// tree is a body of liquid. What sinks into it floats: each frame UpdateLiquidVolume lists the
// pushing colliders in contact whose height span the tree cuts (MeasureLiquidImmersion, the cut
// fraction), and each of them is pushed up against gravity by that fraction (buoyancy), its
// velocity dragged toward the liquid's flow at its point (GetLiquidFlowAtPoint: the volume's own
// motion, flowVelocity, and the slope of its oscillator's waves), its spin damped toward none, and
// tilted onto the surface (ApplyColliderLiquidContact, every collider's liquid-contact method). A
// collider falling in faster than 100 makes a splash sound and a splash effect where it crossed the
// surface, and colliders moving through it keep splashing (SpawnSurfaceContactEffects). The player
// whose feet are inside it is dealt HIT_KIND_WATER (UpdatePlayerWaterContact), which the Water
// Safety page or a Lucky Charm survives (he is put back at one of trackedNodes,
// ReturnPlayerToTrackedNode) and which otherwise drowns him; swimming, a force holds him at the
// surface. [inference: the game's deep water, and the swamp ooze and lava that act as it; the
// code names none of these] Its list of the colliders floating in it (+0x550, each link also in the
// floater's list at Collider::attached) and itself are registered with the world as one group
// (RegisterLiquidVolumeGroup). Written for this project from what the game's code does.
#ifndef LIQUID_VOLUME_H
#define LIQUID_VOLUME_H

#include "collider.h"
#include "contact_hazard.h"

// The group RegisterLiquidVolumeGroup hands to the world (UnregisterObjectGroup, RegisterObjectGroup):
// the volume itself, then its floaters.
struct LiquidVolumeGroup {
    u8 reserved[8];
    s32 count;              // 0x08
    Collider** items;       // 0x0C: a block of 0x80 bytes (StartLiquidVolume): the volume, then its floaters (RegisterLiquidVolumeGroup)
};

struct LiquidVolume : Collider {
    ColliderAttachment* floaters; // 0x550: the colliders floating in it (linked at ColliderAttachment::nextOwn)
    LiquidVolumeGroup group; // 0x554
    u8 groupPadding[0x570 - 0x564]; // to the 16-aligned flowVelocity
    Vec4 flowVelocity;      // 0x570: the liquid's own velocity, in the volume's frame (a script property);
                            //        GetLiquidFlowAtPoint starts from it, and floaters are dragged toward it
    s32 splashes;           // 0x580: nonzero (the class default), a collider falling in makes a splash
                            //        (UpdateLiquidVolume) and one moving in it keeps splashing (SpawnSurfaceContactEffects)
    s32 splashSoundEnabled; // 0x584: 1 at set-up: those splashes play a sound
    s32 splashBurstEnabled; // 0x588: 1 at set-up: a fast one throws droplets up too
    s32 drownsPlayer;       // 0x58C: nonzero (the class default), the player whose feet are inside its plane tree is
                            //        handed a HIT_KIND_WATER hit (UpdatePlayerWaterContact)
    HazardReturnPoints trackedNodes; // 0x590: the places the player is put back at after that hit (InitLiquidVolume)
};

typedef char check_LiquidVolume[sizeof(LiquidVolume) == 0x6B0 ? 1 : -1];

#endif
