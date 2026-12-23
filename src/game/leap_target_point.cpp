// SPDX-License-Identifier: CC0-1.0
// The points the player leaps to by himself (LeapTargetPoint, point_object.h) and the list of them.
#include "common.h"
#include "object_finder.h"
#include "point_object.h"
#include "functions/base_object.h"
#include "functions/object_finder.h"
#include "functions/object_list.h"
#include "functions/leap_target_point.h"

ObjectList g_leapTargetPointList = {NULL};

void InitLeapTargetPointList(void)
{
    SetListLinkOffset(&g_leapTargetPointList, offsetof(LeapTargetPoint, link));
}

void ClearLeapTargetPointList(void)
{
    ClearList(&g_leapTargetPointList);
}

void RegisterLeapTargetPoint(LeapTargetPoint* self)
{
    RegisterObject(self);
    AppendToList(&g_leapTargetPointList, self);
}

void UnregisterLeapTargetPoint(LeapTargetPoint* self)
{
    UnregisterObject(self);
    RemoveFromList(&g_leapTargetPointList, self);
}

// Copies the leap target point but keeps its own list link.
void CopyLeapTargetPoint(LeapTargetPoint* self, LeapTargetPoint* src)
{
    PointObjectLink savedLink = self->link;
    CopyObjectData(self, src);
    self->link = savedLink;
}

// Starts the leap target point and finds the collider a leap to it passes through, if it has one.
void StartLeapTargetPoint(LeapTargetPoint* self)
{
    StartObject(self);
    if (self->passThroughColliderId != OBJECT_ID_NONE) {
        self->passThroughCollider =
            (Collider*)FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST | OBJECT_SEARCH_UNATTACHED,
                                           self->passThroughColliderId, self);
    }
}
