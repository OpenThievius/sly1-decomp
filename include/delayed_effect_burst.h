// SPDX-License-Identifier: CC0-1.0
// An effect burst that waits for its delay.
#ifndef DELAYED_EFFECT_BURST_H
#define DELAYED_EFFECT_BURST_H

#include "common.h"
#include "base_object.h"
#include "object_message.h"

struct EffectBurst;     // transform_object.h

// A spawn message to an effect burst with a delay, in World::delayedEffectBursts until it is due
// (DispatchDelayedEffectBursts).
struct DelayedEffectBurst {
    EffectBurst* receiver;
    ObjectMessage body;
    f32 due;                // the game time
    ListLink link;          // in World::delayedEffectBursts
};

#endif
