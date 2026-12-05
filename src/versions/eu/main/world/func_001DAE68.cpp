// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's HandlePathFollowerActivation: the captions' counter pointers lie 0x310 further in (0x574,
// 0x578 instead of 0x264, 0x268), PAL's CounterCaption layout.

void HandlePathFollowerActivation(PathFollower* self, void* active)
{
    HandleSwitchedColliderActivation(self, active);
    if (active != 0) {
        PalCounterCaption* lapCaption = (PalCounterCaption*)&g_raceLapCaption;
        PalCounterCaption* placeCaption = (PalCounterCaption*)&g_racePlaceCaption;
        ((PalCounterCaption*)&g_nitroCountCaption)->target = &self->nitros;
        lapCaption->target = &self->lap;
        lapCaption->limit = &self->lapCount;
        placeCaption->target = &self->place;
        placeCaption->limit = &self->placeCount;
        SetWorldActiveFollower(self->world, self);
    } else {
        if (self->mode == PATH_FOLLOWER_MODE_PAD) {
            SetPathFollowerMode(self, PATH_FOLLOWER_MODE_IDLE);
        }
    }
}
