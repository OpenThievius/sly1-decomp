// SPDX-License-Identifier: CC0-1.0
// The fades of whole objects (ObjectFade, placed_object.h), in and out of the scene.
#include "common.h"
#include "world.h"
#include "functions/slot_pool.h"
#include "functions/world.h"
#include "functions/base_object.h"
#include "functions/object_list.h"
#include "functions/object_fade.h"

// Steps an object's fade. An object that has faded out is taken out of its parent; the fade ends then,
// once the object is fully shown, or when it is no longer in the world.
void StepObjectFade(ObjectFade* self, f32 dt)
{
    if (self->rate != 0.0f && !IsObjectAttached(self->owner)) {
        RemoveObjectFade(self);
        return;
    }
    f32 old = self->level;
    self->level += self->rate * dt;
    if (self->level <= 0.0f && old > 0.0f) {
        PlacedObject* owner = self->owner;
        owner->desc->removeFromParent(owner);
        RemoveObjectFade(self);
        return;
    }
    if (self->level >= 1.0f && old < 1.0f) {
        RemoveObjectFade(self);
    }
}

// Starts a fade of an object, which runs on the same clock as the object.
ObjectFade* AddObjectFade(PlacedObject* object)
{
    ObjectFade* fade = (ObjectFade*)PopZeroedFreeSlot(&g_currentWorld->objectFadePool);
    fade->owner = object;
    if (object->frameStepClock != 0) {
        AppendToList(&g_currentWorld->stepClockFades, fade);
    } else {
        AppendToList(&g_currentWorld->gameClockFades, fade);
    }
    return fade;
}

// Ends a fade.
void RemoveObjectFade(ObjectFade* self)
{
    if (self->owner->frameStepClock != 0) {
        RemoveFromList(&g_currentWorld->stepClockFades, self);
    } else {
        RemoveFromList(&g_currentWorld->gameClockFades, self);
    }
    self->owner->objectFade = NULL;
    PushFreeSlot(&g_currentWorld->objectFadePool, self);
}
