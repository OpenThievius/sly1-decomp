// SPDX-License-Identifier: CC0-1.0
// The places Sly's attacks and his aim are drawn to (AimSpot: aim_spot.cpp), and the hooks he swings from among them.
#ifndef AIM_SPOT_H
#define AIM_SPOT_H

#include "transform_object.h"

struct AimSpot;
struct AimSpotLink {
    AimSpot* next;
    AimSpot* prev;
};

// A place that Sly's attacks hit and his aim snaps to (FindNearestAimSpotAhead, ApplyPlayerAttackHits), on its own
// or made for a placed object (FindOrCreateAimSpot).
struct AimSpot : TransformObject {
    AimSpotLink link;       // in g_aimSpotList; a copy keeps its own
    s32 attackMask;         // the AttackKinds it answers to
    f32 radius;
    s32 enabled;
    u8 reserved[12];
};

// The way Sly faces when he catches a hook.
enum SwingFacing {
    SWING_FACING_BY_STICK = 0,  // the hook's way or the opposite, whichever is nearer the stick
    SWING_FACING_FORWARD = 1,
    SWING_FACING_REVERSED = 2,
};

// A hook Sly can swing from by his cane.
struct HookSpot : AimSpot {
    s32 swingFacing;        // SwingFacing
    f32 unusedProperty;     // unused
    s32 grabSound;
    s32 releaseSound;
    f32 tipOvershoot;       // how far from the hook the cane holds on, which shortens the swing by as much
    f32 maxHeightAbove;     // how far above it he may be to leap to it; no limit at set-up
    s32 isUnsafePlace;      // never one of the player's safe places (RecordPlayerSafePlace)
    u8 reserved[4];
};

// The aim spots in the level (g_aimSpotList).
struct AimSpotList {
    ObjectList list;
    u8 reserved[4];
};

typedef char check_AimSpot[sizeof(AimSpot) == 0xA0 ? 1 : -1];
typedef char check_HookSpot[sizeof(HookSpot) == 0xC0 ? 1 : -1];
typedef char check_AimSpotList[sizeof(AimSpotList) == 0x10 ? 1 : -1];

#endif
