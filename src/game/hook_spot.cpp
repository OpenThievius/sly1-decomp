// SPDX-License-Identifier: CC0-1.0
// The hook spot (HookSpot, aim_spot.h), which Sly's cane hooks on to, and the draw methods of the two
// classes that draw as the class above them does (draw_forwarding_collider.h, draw_forwarding_object.h).
#include "common.h"
#include "aim_spot.h"
#include "attack_kind.h"
#include "draw_forwarding_collider.h"
#include "draw_forwarding_object.h"
#include "math_constants.h"
#include "sound_effect_id.h"
#include "transform_object.h"
#include "functions/aim_spot.h"
#include "functions/collider.h"
#include "functions/transform_object.h"
#include "functions/placed_object.h"
#include "functions/hook_spot.h"

// Sets up a hook, which only the cane's hook can grab, from any height above it.
void InitHookSpot(HookSpot* self)
{
    InitAimSpot(self);
    self->attackMask = ATTACK_KIND_HOOK;
    self->grabSound = SOUND_EFFECT_GRAB;
    self->releaseSound = SOUND_EFFECT_RELEASE;
    self->maxHeightAbove = F32_MAX;
}

void LoadHookSpot(TransformObject* self, BufferedStream* stream)
{
    ReadTransformObject(self, stream);
}

void ForwardColliderDraw(DrawForwardingCollider* self, Camera* camera, FadedTransform* transform)
{
    DrawCollider(self, camera, transform);
}

void ForwardPlacedObjectDraw(DrawForwardingObject* self, Camera* camera, FadedTransform* transform)
{
    DrawPlacedObject(self, camera, transform);
}
