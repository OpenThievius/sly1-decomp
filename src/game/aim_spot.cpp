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
#include "functions/object_list.h"

AimSpotList g_aimSpotList = {NULL};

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

// The init method of class 0x75, the aim spot: transform object init, answering to every attack but
// the hook and the landing, with a radius of 25.
void InitAimSpot(void* self)
{
    AimSpot* spot = (AimSpot*)self;
    InitTransformObject((TransformObject*)self);
    spot->attackMask = ATTACK_KIND_CANE | ATTACK_KIND_JUMP_ATTACK | ATTACK_KIND_DIVE | ATTACK_KIND_PROJECTILE;
    spot->radius = 25.0f;
}

// Class 0x75's register method: registers the object and appends it to the class's list.
void RegisterAimSpot(void* self)
{
    RegisterObject((BaseObject*)self);
    AppendToList(&g_aimSpotList.list, self);
}

// Class 0x75's unregister method: unregisters the object and removes it from the class's list.
void UnregisterAimSpot(void* self)
{
    UnregisterObject((BaseObject*)self);
    RemoveFromList(&g_aimSpotList.list, self);
}

// Class 0x75's copy method: copies the object data but keeps its own list link.
void CopyAimSpotData(AimSpot* self, AimSpot* src)
{
    AimSpotLink savedLink = self->link;
    CopyObjectData(self, src);
    self->link = savedLink;
}
