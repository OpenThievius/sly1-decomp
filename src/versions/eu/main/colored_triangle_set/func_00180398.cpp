// SPDX-License-Identifier: CC0-1.0
// PAL centres y on 234.30508f (not 246.40001f), clamps it to 452.61017f (not 476.80002f), tests
// 468.61017f (not 492.80002f), scales y by 0.5462963f and offsets it by 1920.0f, and the frame's
// y corners are 0x7800 and 0x8800 (not 0x7900 and 0x8700)
void DrawColoredTriangles(ColoredTriangleSet* self, f32 progress)
{
    f32 mat[16];
    SwitchedCollider* collider;

    // Shrink from filling the screen to a dot, the centre moving to Sly's place on screen while
    // he is in his hit phase 2 [inference: a dying wipe].
    BuildUniformScaleAboutPoint(0, mat, (1.0f - progress) * (1280.0f / self->width) + progress * (4.0f / self->width));
    collider = (SwitchedCollider*)GetActiveSwitchedCollider();
    if (collider != 0 && (collider = collider->desc05()->getTarget(collider)) != 0 && collider->desc05()->getHitPhase(collider) == 2) {
        Vec4 screenPos;
        f32 screenX, screenY;
        ProjectPointToCamera(g_camera, &collider->worldPos, (f32*)&screenPos);
        screenX = ClampHelper::Of(screenPos.x * 320.0f + 320.0f, 10.0f, 630.0f);
        mat[12] = (1.0f - progress) * 320.0f + progress * screenX;
        screenY = ClampHelper::Of(screenPos.y * -234.30508f + 234.30508f, 16.0f, 452.61017f);
        mat[13] = (1.0f - progress) * 234.30508f + progress * screenY;
    } else {
        mat[12] = 320.0f;
        mat[13] = 234.30508f;
    }
    {
        BlendColor base;
        s32 group;
        s32 visible;
        BeginGifTag(&g_gsPacketWriter, 0, 1, 0xE);
        AddGifRegisterWrite(&g_gsPacketWriter, 0x47, 0x31001);
        AddGifRegisterWrite(&g_gsPacketWriter, 0x42, 0x44);
    // The lists, list 0 darkening toward black as the shape shrinks; all fade in at first.
        visible = 0;
        for (group = 4; group >= 0; group--) {
            TriangleList* list = &self->lists[group];
            BlendColor col = *(BlendColor*)&list->col;
            if (group == 0) {
                BlendColor mixed;
                BlendColor from = *(BlendColor*)&list->col;
                BlendColor black;
                *(u32*)&black = 0x80000000;
                mixed.Blend(from, black, progress);
                col = mixed;
            }
            if (progress <= 0.4f) {
                col.c[3] = (s32)((f32)col.c[3] * progress * 2.5f);
            }
            if (group == 0) {
                base = col;
            }
            if (list->count > 0) {
                s32 i;
                BeginGifTag(&g_gsPacketWriter, 0, 1, 1);
                AddGifRgbaEntry(&g_gsPacketWriter, *(u32*)&col);
                BeginGifTag(&g_gsPacketWriter, (s8)col.c[3] >= 0 ? 0x43 : 0x83, 1, 4);
                for (i = 0; i < list->count; i++) {
                    u32* idx = (u32*)&list->triangles[i];
                    s32 j;
                    for (j = 2; j >= 0; j--, idx++) {
                        Quad128Floats point, projected;
                        point.v = *(Quad128*)&self->points[*idx];
                        projected.v = TransformVector4(mat, point.v);
                        AddGifXyzfEntry(&g_gsPacketWriter, (s32)((projected.f[0] + 1728.0f) * 16.0f), (s32)((projected.f[1] * 0.5462963f + 1920.0f) * 16.0f), 0, 0);
                        visible = visible || 0.0f < projected.f[0] || projected.f[0] < 640.0f || 0.0f < projected.f[1] || projected.f[1] < 468.61017f;
                    }
                }
            }
        }
    // Fill the screen around the shape's bounds with list 0's colour (a strip joining the screen
    // corners to the bound corners), and at the very end fade a quad over the bounds too.
        if (visible) {
            Quad128Floats lo, hi;
            f32 remaining;
            lo.v = TransformVector4(mat, *(Quad128*)&self->minX);
            hi.v = TransformVector4(mat, *(Quad128*)&self->maxX);
            BeginGifTag(&g_gsPacketWriter, (s8)base.c[3] >= 0 ? 0x44 : 0x84, 0xB, 0x44444444441ULL);
            AddGifRgbaEntry(&g_gsPacketWriter, *(u32*)&base);
            AddGifXyzfEntry(&g_gsPacketWriter, 0x6C00, 0x7800, 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, (s32)((lo.f[0] + 1728.0f) * 16.0f), (s32)((lo.f[1] * 0.5462963f + 1920.0f) * 16.0f), 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, 0x9400, 0x7800, 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, (s32)((hi.f[0] + 1728.0f) * 16.0f), (s32)((lo.f[1] * 0.5462963f + 1920.0f) * 16.0f), 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, 0x9400, 0x8800, 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, (s32)((hi.f[0] + 1728.0f) * 16.0f), (s32)((hi.f[1] * 0.5462963f + 1920.0f) * 16.0f), 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, 0x6C00, 0x8800, 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, (s32)((lo.f[0] + 1728.0f) * 16.0f), (s32)((hi.f[1] * 0.5462963f + 1920.0f) * 16.0f), 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, 0x6C00, 0x7800, 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, (s32)((lo.f[0] + 1728.0f) * 16.0f), (s32)((lo.f[1] * 0.5462963f + 1920.0f) * 16.0f), 0, 0);
            remaining = 1.0f - progress;
            if (remaining <= 0.1f) {
                BlendColor fade = base;
                fade.c[3] = (s32)((f32)fade.c[3] * (1.0f - remaining * 10.0f));
                BeginGifTag(&g_gsPacketWriter, 0x44, 5, 0x44441);
                AddGifRgbaEntry(&g_gsPacketWriter, *(u32*)&fade);
                AddGifXyzfEntry(&g_gsPacketWriter, (s32)((lo.f[0] + 1728.0f) * 16.0f), (s32)((lo.f[1] * 0.5462963f + 1920.0f) * 16.0f), 0, 0);
                AddGifXyzfEntry(&g_gsPacketWriter, (s32)((hi.f[0] + 1728.0f) * 16.0f), (s32)((lo.f[1] * 0.5462963f + 1920.0f) * 16.0f), 0, 0);
                AddGifXyzfEntry(&g_gsPacketWriter, (s32)((lo.f[0] + 1728.0f) * 16.0f), (s32)((hi.f[1] * 0.5462963f + 1920.0f) * 16.0f), 0, 0);
                AddGifXyzfEntry(&g_gsPacketWriter, (s32)((hi.f[0] + 1728.0f) * 16.0f), (s32)((hi.f[1] * 0.5462963f + 1920.0f) * 16.0f), 0, 0);
            }
        }
    }
}
