// SPDX-License-Identifier: CC0-1.0
// The aim spots (AimSpot, class 0x75) and the list they register in: InitAimSpotList sets the list
// up, ClearAimSpotList empties it, and the class's methods add and remove themselves.
#include "common.h"
#include "attack_kind.h"
#include "switched_collider.h"
#include "world.h"
#include "globals.h"
#include "transform_object.h"
#include "functions/base_object.h"
#include "functions/oscillator.h"
#include "functions/pooled_object.h"

AimSpotList g_aimSpotList = {0};

// Sets up the aim spot list, linked through each spot's link (AimSpot::link).
void InitAimSpotList()
{
    SetListLinkOffset(&g_aimSpotList.list, offsetof(AimSpot, link));
}

// Empties the aim spot list.
void ClearAimSpotList()
{
    ClearList(&g_aimSpotList.list);
}

// Slot 0 of class 0x75, the aim spot: transform object init, answering to every attack but the
// hook and the landing, with a radius of 25.
void InitAimSpot(void* self)
{
    AimSpot* spot = (AimSpot*)self;
    InitTransformObject((TransformObject*)self);
    spot->attackMask = ATTACK_KIND_CANE | ATTACK_KIND_JUMP_ATTACK | ATTACK_KIND_DIVE | ATTACK_KIND_PROJECTILE;
    spot->radius = 25.0f;
}

// Slot 6 of class 0x75: registers the object and appends it to the class's list.
void RegisterAimSpot(void* self)
{
    RegisterObject((BaseObject*)self);
    AppendToList(&g_aimSpotList.list, self);
}

// Slot 7 of class 0x75: unregisters the object and removes it from the class's list.
void UnregisterAimSpot(void* self)
{
    UnregisterObject((BaseObject*)self);
    RemoveFromList(&g_aimSpotList.list, self);
}

// Slot 9 of class 0x75: copies the object data but keeps its own list link.
void CopyAimSpotData(AimSpot* self, AimSpot* src)
{
    AimSpotLink savedLink = self->link;
    CopyObjectData(self, src);
    self->link = savedLink;
}
