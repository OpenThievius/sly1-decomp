// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the caption box g_typedTextCaptionBox keeps its palette at 0x5AC (US 0x320), and the screen is 234.3
// rows high where US has 246.4 (the unprojection's vertical scale).

void ChoosePlayerLinkedColliderTarget(PlayerLinkedCollider* self)
{
    if (HasObjectPoolChoice(self->pool) != 0) {
        ObjectPool* pool = self->pool;
        ObjectPoolLaunch* launch = &pool->launch;
        ObjectPoolTarget* target = &pool->target;
        ObjectPoolHeading* heading = &pool->heading;
        f32 cx;
        f32 cy;
        Vec4 a;
        Vec4 b;
        Vec4 lo;
        Vec4 hi;
        Collider** list;
        s32 n;

        GetTextPanelCenter(&g_typedTextCaptionBox, &cx, &cy);
        Vu0::Set(a, Vu0::FromFloats(cx * 0.003125f - 1.0f, 1.0f - cy * 0.00426794f, 10.0f));
        Vu0::Set(b, Vu0::FromFloats(cx * 0.003125f - 1.0f, 1.0f - cy * 0.00426794f, 80000.0f));
        UnprojectCameraPoint(g_camera, (f32*)&a, &lo);
        UnprojectCameraPoint(g_camera, (f32*)&b, &hi);
        Vec4 pos;
        SpanHit hit;
        PushBackMemoryMark();
        GatherCollidersInBox(self->world, 0, &lo, &hi, (s32 (*)(void*, Collider*))IsPlayerLinkedColliderCandidate, self, &n, &list);
        Collider* found = FindNearestSpanObject(0, &lo, &hi, n, (Collider**)list, (ColliderSpan*)&hit);
        if (found != 0 && found->id != 1) {
            target->frameObject = found;
            TransformPointBetweenFrames(0, found, &hit.point, &pool->target.point);
            pos = hit.point;
            if (IsObjectOfKind(found->root, 0xE) != 0 || IsObjectOfKind(found->root, 7) != 0) {
                ((PalCaptionBox*)&g_typedTextCaptionBox)->palette = 2;
            } else if (IsObjectOfKind(found->root, 8) != 0) {
                ((PalCaptionBox*)&g_typedTextCaptionBox)->palette = 1;
            } else {
                u8* c = (u8*)found;
                while (c != 0) {
                    s32 i;
                    for (i = 0; i < self->linkedCount; i++) {
                        if (((u8**)self->linkedObjects)[i] == c) {
                            break;
                        }
                    }
                    if (i < self->linkedCount) {
                        break;
                    }
                    c = (u8*)((BaseObject*)c)->parent;
                }
                if (c != 0) {
                    ((PalCaptionBox*)&g_typedTextCaptionBox)->palette = 1;
                } else {
                    ((PalCaptionBox*)&g_typedTextCaptionBox)->palette = 0;
                }
            }
        } else {
            target->frameObject = 0;
            target->point = hi;
            ((PalCaptionBox*)&g_typedTextCaptionBox)->palette = 0;
            pos = hi;
        }
        PopBackMemoryMark();
        Vec4 c0;
        Mat3 rot;
        Vec4 d;
        GetObjectPoolLaunchTransform(launch, &c0, rot.r, 0);
        Vu0::Q(d) = Vu0::Sub(Vu0::Q(pos), Vu0::Q(c0));
        heading->yaw = ArctangentOfRatio(d.y, d.x);
        heading->pitch = ArctangentOfRatio(d.z, Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(d), Vu0::Q(d)))));
    }
}
