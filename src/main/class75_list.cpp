// SPDX-License-Identifier: CC0-1.0
// The objects of class 0x75 and the list they register in: func_001DFD48 sets the list up,
// func_001DFD70 empties it, and the class's methods add and remove themselves. Its name is ours,
// after that list; what class 0x75 is for is not known yet.
#include "common.h"
#include "attack_kind.h"
#include "switched_collider.h"
#include "world.h"
#include "globals.h"
#include "transform_object.h"
#include "functions/base_object.h"
#include "functions/oscillator.h"
#include "functions/pooled_object.h"

u8 g_aimSpotList[16] = {0};



void InitAimSpotList()
{
    SetListLinkOffset((ObjectList*)g_aimSpotList, 0x80);
}



void ClearAimSpotList()
{
    ClearList((ObjectList*)g_aimSpotList);
}


// Slot 0 of class 0x75, the aim spot: transform object init, answering to every attack but the
// hook and the landing, with a radius of 25.
void InitAimSpot(void* self)
{
    AimSpot* o = (AimSpot*)self;
    InitTransformObject((TransformObject*)self);
    o->attackMask = ATTACK_KIND_CANE | ATTACK_KIND_JUMP_ATTACK | ATTACK_KIND_DIVE | ATTACK_KIND_PROJECTILE;
    o->radius = 25.0f;
}


// Slot 6 of class 0x75: registers the object and appends it to the class's list.
void RegisterAimSpot(void* self)
{
    RegisterObject((BaseObject*)self);
    AppendToList((ObjectList*)g_aimSpotList, self);
}


// Slot 7 of class 0x75: unregisters the object and removes it from the class's list.
void UnregisterAimSpot(void* self)
{
    UnregisterObject((BaseObject*)self);
    RemoveFromList((ObjectList*)g_aimSpotList, self);
}


// Slot 9 of class 0x75: copies the object data but keeps its own list link.
void CopyAimSpotData(AimSpot* self, AimSpot* src)
{
    AimSpotLink tmp;
    tmp = self->link;
    CopyObjectData(self, src);
    self->link = tmp;
}
