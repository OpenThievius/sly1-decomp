// SPDX-License-Identifier: CC0-1.0
// The conveyor belt (conveyor_belt.h): it carries what touches it along its surface, and its texture scrolls
// with it.
#include "common.h"
#include "collider.h"
#include "conveyor_belt.h"
#include "material.h"
#include "vu0.h"
#include "functions/buffered_stream.h"
#include "functions/collider.h"
#include "functions/placed_object.h"
#include "functions/world_contacts.h"
#include "functions/conveyor_belt.h"

void InitConveyorBelt(ConveyorBelt* self)
{
    InitCollider(self);
    self->speed = 100.0f;
}

void LoadConveyorBelt(ConveyorBelt* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    self->scrollScaleU = ReadStreamFloat(stream);
    self->scrollScaleV = ReadStreamFloat(stream);
}

void StartConveyorBelt(ConveyorBelt* self)
{
    StartPlacedObject(self);
    ApplyConveyorBeltScroll(self);
}

// Moves the touching point on the belt's own end of a contact with its surface, along the surface
// and across the belt's Y axis, at its speed.
void ResolveConveyorBeltContact(ConveyorBelt* self, BodyContact* contact, s32 end)
{
    Vec4 along;
    Vu0::Q(along) = Vu0::Cross(Vu0::Q(self->worldRot.r[1]), Vu0::Q(contact->normal));
    f32 length = Vu0::ToFloat(Vu0::Length(Vu0::Q(along)));
    if (length < 0.0001f) {
        return;
    }
    // Adds the belt's motion: the minus here and the subtraction below cancel.
    ContactEnd* own = &contact->end[end];
    Vu0::Q(along) = Vu0::MulX(Vu0::Q(along), Vu0::Scalar(-(self->speed / length)));
    Vu0::Q(own->velocity) = Vu0::Sub(Vu0::Q(own->velocity), Vu0::Q(along));
}

// Changes the belt's speed and wakes what rests on it, so that it is carried at the new speed.
void SetConveyorBeltSpeed(ConveyorBelt* self, f32 speed)
{
    if (speed != self->speed) {
        self->speed = speed;
        InvalidateContactState(self->world, self, CONTACT_STATE_SETTLED);
        ApplyConveyorBeltScroll(self);
        ResetRootRestFrames(self);
    }
}

// Scrolls the belt's texture with its surface, through the first scroll animator of its model.
void ApplyConveyorBeltScroll(ConveyorBelt* self)
{
    for (s32 i = 0; i < self->model.animatorCount; i++) {
        if (self->model.animators[i]->type == ANIMATOR_SCROLL) {
            ScrollAnimator* animator = (ScrollAnimator*)self->model.animators[i];
            animator->velocityU = -(self->speed * self->scrollScaleU);
            animator->velocityV = -(self->speed * self->scrollScaleV);
            break;
        }
    }
}
