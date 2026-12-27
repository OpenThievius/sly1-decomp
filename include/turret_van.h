// SPDX-License-Identifier: CC0-1.0
// The Cooper Van with its roof turret, in A Hazardous Path (turret_van.cpp).
#ifndef TURRET_VAN_H
#define TURRET_VAN_H

#include "vehicle.h"

struct StateGraph;       // state_graph.h
struct StateWalker;      // state_walker.h
struct StoredPoseSource; // pose_source.h

// The Cooper Van with its roof turret, in A Hazardous Path: the van drives along its path while Sly
// aims a reticle and fires with Square. A hit with a Lucky Charm makes its outlines pulse red
// (TURRET_VAN_MODE_HIT); one without throws Sly off (TURRET_VAN_MODE_THROWN).
struct TurretVan : Vehicle {
    s32 turretMode;         // a TurretVanMode
    f32 turretModeTime;     // the clock when it was set; unused
    StateGraph* stateGraph;
    StateWalker* stateWalker; // at a TURRET_VAN_KEY_*
    PlacedObject* gun;      // pointed at the reticle; Sly's hands are on it, and the camera follows it
    PlacedObject* turretMount; // turns about the van's up axis with the camera
    PlacedObject* playerFrameObject; // Sly's figure in the turret, whose place he takes when he is thrown off
    PlacedObject* riderBody; // the figure's body, which sways with the gun on springs
    StoredPoseSource* riderPose; // sways riderBody
    Vec4 riderOffset;       // riderBody's position in the gun's frame at rest
    s32 pulseActive;        // the red pulse of the outlines; no hit lands while it lasts
    f32 pulseStartTime;     // the clock at the hit
    f32 pulseFadeStart;     // the clock when TURRET_VAN_MODE_HIT ended
    f32 recoverPressTime;   // the clock when Cross was last pressed in TURRET_VAN_MODE_HIT
    s32 pressArmed;         // Cross ends the hit now (set between the clip's PRESS markers)
    BodyContact* hittingPartContacts; // the contacts with parts that hurt
    PlacedObject* pathFrameObject; // carried along the path with the van, turned as the path runs
};

typedef char check_TurretVan[sizeof(TurretVan) == 0xC10 ? 1 : -1];

#endif
