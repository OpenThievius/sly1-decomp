// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the Binocucom screen g_binocucomScreen keeps its reticle palette at 0x5AC (US 0x320), and the screen is 234.3
// rows high where US has 246.4 (the unprojection's vertical scale).

#define PAL_SCREEN_TO_PROJECTION_Y 0.00426794f  // 2 / 468.6

// Each control step while an object of the pool is chosen: casts the ray through the sight's
// crosshair, aims the pool at the first collider it hits (or at the ray's far end), colours the
// crosshair by what it hits and turns the pool's launcher toward the aim point.
void ChoosePlayerLinkedColliderTarget(PlayerLinkedCollider* self)
{
    if (HasObjectPoolChoice(self->pool) != 0) {
        ObjectPool* pool = self->pool;
        ObjectPoolLaunch* launch = &pool->launch;
        ObjectPoolTarget* target = &pool->target;
        ObjectPoolHeading* heading = &pool->heading;
        f32 centerX;
        f32 centerY;
        Vec4 nearScreen;
        Vec4 farScreen;
        Vec4 rayStart;
        Vec4 rayEnd;
        Collider** colliders;
        s32 colliderCount;

        // The ray through the crosshair, from depth 10 to 80000: the centre in -1..1 screen units
        GetBinocucomReticleCenter(&g_binocucomScreen, &centerX, &centerY);
        Vu0::Set(nearScreen, Vu0::FromFloats(centerX * SCREEN_TO_PROJECTION_X - 1.0f, 1.0f - centerY * PAL_SCREEN_TO_PROJECTION_Y, 10.0f));
        Vu0::Set(farScreen, Vu0::FromFloats(centerX * SCREEN_TO_PROJECTION_X - 1.0f, 1.0f - centerY * PAL_SCREEN_TO_PROJECTION_Y, 80000.0f));
        UnprojectCameraPoint(g_camera, &nearScreen.x, &rayStart);
        UnprojectCameraPoint(g_camera, &farScreen.x, &rayEnd);
        Vec4 aimPoint;
        SpanHit hit;
        // The nearest collider along it is the aim; the crosshair turns red on the player or an
        // agent of class 0x0E, yellow on a guard or one of the linked objects (or their parts)
        PushBackMemoryMark();
        GatherCollidersInBox(self->world, 0, &rayStart, &rayEnd, (s32 (*)(void*, Collider*))IsPlayerLinkedColliderCandidate, self, &colliderCount, &colliders);
        Collider* found = FindNearestSpanObject(0, &rayStart, &rayEnd, colliderCount, colliders, (ColliderSpan*)&hit);
        if (found != 0 && found->id != 1) {
            target->frameObject = found;
            TransformPointBetweenFrames(0, found, &hit.point, &pool->target.point);
            aimPoint = hit.point;
            if (IsObjectOfKind(found->root, CLASS_SEEKING_AGENT) != 0 || IsObjectOfKind(found->root, CLASS_PLAYER) != 0) {
                ((PalBinocucomScreen*)&g_binocucomScreen)->reticlePalette = RETICLE_PALETTE_RED;
            } else if (IsObjectOfKind(found->root, CLASS_AGENT) != 0) {
                ((PalBinocucomScreen*)&g_binocucomScreen)->reticlePalette = RETICLE_PALETTE_YELLOW;
            } else {
                // Climb from the hit part toward the root until one of the linked objects
                BaseObject* part = found;
                while (part != 0) {
                    s32 i;
                    for (i = 0; i < self->linkedCount; i++) {
                        if (self->linkedObjects[i] == part) {
                            break;
                        }
                    }
                    if (i < self->linkedCount) {
                        break;
                    }
                    part = part->parent;
                }
                if (part != 0) {
                    ((PalBinocucomScreen*)&g_binocucomScreen)->reticlePalette = RETICLE_PALETTE_YELLOW;
                } else {
                    ((PalBinocucomScreen*)&g_binocucomScreen)->reticlePalette = RETICLE_PALETTE_BLUE;
                }
            }
        } else {
            // Nothing hit: aim at the ray's far end
            target->frameObject = 0;
            target->point = rayEnd;
            ((PalBinocucomScreen*)&g_binocucomScreen)->reticlePalette = RETICLE_PALETTE_BLUE;
            aimPoint = rayEnd;
        }
        PopBackMemoryMark();
        // Turn the pool's launcher toward the aim point
        Vec4 launchPos;
        Mat3 launchRot;
        Vec4 toAim;
        GetObjectPoolLaunchTransform(launch, &launchPos, launchRot.r, 0);
        Vu0::Q(toAim) = Vu0::Sub(Vu0::Q(aimPoint), Vu0::Q(launchPos));
        heading->yaw = ArctangentOfRatio(toAim.y, toAim.x);
        heading->pitch = ArctangentOfRatio(toAim.z, Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(toAim), Vu0::Q(toAim)))));
    }
}
