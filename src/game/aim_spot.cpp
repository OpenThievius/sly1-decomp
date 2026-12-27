// SPDX-License-Identifier: CC0-1.0
// The aim spots, the points Sly's attacks are drawn to (AimSpot, aim_spot.h), and the list of
// those in the world.
#include "common.h"
#include "attack_kind.h"
#include "aim_spot.h"
#include "functions/aim_spot.h"
#include "functions/base_object.h"
#include "functions/object_list.h"
#include "functions/transform_object.h"

#define AIM_SPOT_DEFAULT_RADIUS 25.0f

AimSpotList g_aimSpotList = { NULL };

void InitAimSpotList()
{
    SetListLinkOffset(&g_aimSpotList.list, offsetof(AimSpot, link));
}

void ClearAimSpotList()
{
    ClearList(&g_aimSpotList.list);
}

void InitAimSpot(AimSpot* self)
{
    InitTransformObject(self);
    self->attackMask = ATTACK_KIND_CANE | ATTACK_KIND_JUMP_ATTACK | ATTACK_KIND_DIVE | ATTACK_KIND_PROJECTILE;
    self->radius = AIM_SPOT_DEFAULT_RADIUS;
}

void RegisterAimSpot(AimSpot* self)
{
    RegisterObject(self);
    AppendToList(&g_aimSpotList.list, self);
}

void UnregisterAimSpot(AimSpot* self)
{
    UnregisterObject(self);
    RemoveFromList(&g_aimSpotList.list, self);
}

// Copies the spot, keeping its own link in the list.
void CopyAimSpot(AimSpot* self, AimSpot* src)
{
    AimSpotLink link = self->link;
    CopyObjectData(self, src);
    self->link = link;
}
