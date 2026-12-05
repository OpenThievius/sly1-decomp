// SPDX-License-Identifier: CC0-1.0
#define PAL_TRIANGLE_SCREEN_CENTER_Y (PAL_SCREEN_HEIGHT / 2)

#include "pal_screen_element.h"
// PAL's screen is 468.6 units high (PAL_SCREEN_HEIGHT, not 492.8): the centre, the clamp, the
// visibility test and the frame's corners follow it, and points map onto its 256-line field
// (PalScreenToGs).
void DrawColoredTriangles(ColoredTriangleSet* self, f32 progress)
{
    f32 matrix[16];
    SwitchedCollider* collider;

    // Shrink from filling the screen to a dot, the centre moving to Sly's place on screen while
    // he is in his hit phase 2 [inference: a dying wipe].
    BuildUniformScaleAboutPoint(0, matrix, (1.0f - progress) * (1280.0f / self->width) + progress * (4.0f / self->width));
    collider = (SwitchedCollider*)GetActiveSwitchedCollider();
    if (collider != 0 && (collider = collider->desc05()->getTarget(collider)) != 0 && collider->desc05()->getHitPhase(collider) == 2) {
        Vec4 screenPos;
        f32 screenX, screenY;
        ProjectPointToCamera(g_camera, &collider->worldPos, (f32*)&screenPos);
        screenX = ClampHelper::Of(screenPos.x * TRIANGLE_SCREEN_CENTER_X + TRIANGLE_SCREEN_CENTER_X, 10.0f, TRIANGLE_SCREEN_WIDTH - 10.0f);
        matrix[12] = (1.0f - progress) * TRIANGLE_SCREEN_CENTER_X + progress * screenX;
        screenY = ClampHelper::Of(screenPos.y * -PAL_TRIANGLE_SCREEN_CENTER_Y + PAL_TRIANGLE_SCREEN_CENTER_Y, 16.0f, PAL_SCREEN_HEIGHT - 16.0f);
        matrix[13] = (1.0f - progress) * PAL_TRIANGLE_SCREEN_CENTER_Y + progress * screenY;
    } else {
        matrix[12] = TRIANGLE_SCREEN_CENTER_X;
        matrix[13] = PAL_TRIANGLE_SCREEN_CENTER_Y;
    }
    {
        BlendColor base;
        s32 group;
        s32 visible;
        BeginGifTag(&g_gsPacketWriter, 0, 1, GIF_REG_AD);
        AddGifRegisterWrite(&g_gsPacketWriter, GS_TEST_1, TRIANGLE_SET_TEST);
        AddGifRegisterWrite(&g_gsPacketWriter, GS_ALPHA_1, GS_ALPHA_NORMAL);
        // The lists, list 0 darkening toward black as the shape shrinks; all fade in at first.
        visible = 0;
        for (group = 4; group >= 0; group--) {
            TriangleList* list = &self->lists[group];
            BlendColor col = *(BlendColor*)&list->col;
            if (group == 0) {
                BlendColor mixed;
                BlendColor from = *(BlendColor*)&list->col;
                BlendColor black;
                *(u32*)&black = TRIANGLE_COLOR_BLACK;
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
                BeginGifTag(&g_gsPacketWriter, 0, 1, GIF_REG_RGBAQ);
                AddGifRgbaEntry(&g_gsPacketWriter, *(u32*)&col);
                BeginGifTag(&g_gsPacketWriter, TrianglePrim(GS_PRIM_TRIANGLE, col.c[3]), 1, GIF_REG_XYZF2);
                for (i = 0; i < list->count; i++) {
                    u32* corner = (u32*)&list->triangles[i];
                    s32 j;
                    for (j = 2; j >= 0; j--, corner++) {
                        Quad128Floats point, projected;
                        point.v = *(Quad128*)&self->points[*corner];
                        projected.v = TransformVector4(matrix, point.v);
                        AddGifXyzfEntry(&g_gsPacketWriter, PalScreenToGs::X(projected.f[0]), PalScreenToGs::Y(projected.f[1]), 0, 0);
                        visible = visible || 0.0f < projected.f[0] || projected.f[0] < TRIANGLE_SCREEN_WIDTH || 0.0f < projected.f[1] || projected.f[1] < PAL_SCREEN_HEIGHT;
                    }
                }
            }
        }
        // Fill the screen around the shape's bounds with list 0's colour (a strip joining the screen
        // corners to the bound corners), and at the very end fade a quad over the bounds too.
        if (visible) {
            Quad128Floats boundsMin, boundsMax;
            f32 remaining;
            boundsMin.v = TransformVector4(matrix, *(Quad128*)&self->minX);
            boundsMax.v = TransformVector4(matrix, *(Quad128*)&self->maxX);
            BeginGifTag(&g_gsPacketWriter, TrianglePrim(GS_PRIM_TRIANGLE_STRIP, base.c[3]), 0xB, FRAME_STRIP_REGISTERS);
            AddGifRgbaEntry(&g_gsPacketWriter, *(u32*)&base);
            AddGifXyzfEntry(&g_gsPacketWriter, PalScreenToGs::X(0.0f), PalScreenToGs::Y(0.0f), 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, PalScreenToGs::X(boundsMin.f[0]), PalScreenToGs::Y(boundsMin.f[1]), 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, PalScreenToGs::X(TRIANGLE_SCREEN_WIDTH), PalScreenToGs::Y(0.0f), 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, PalScreenToGs::X(boundsMax.f[0]), PalScreenToGs::Y(boundsMin.f[1]), 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, PalScreenToGs::X(TRIANGLE_SCREEN_WIDTH), PalScreenToGs::Y(PAL_SCREEN_HEIGHT), 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, PalScreenToGs::X(boundsMax.f[0]), PalScreenToGs::Y(boundsMax.f[1]), 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, PalScreenToGs::X(0.0f), PalScreenToGs::Y(PAL_SCREEN_HEIGHT), 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, PalScreenToGs::X(boundsMin.f[0]), PalScreenToGs::Y(boundsMax.f[1]), 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, PalScreenToGs::X(0.0f), PalScreenToGs::Y(0.0f), 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, PalScreenToGs::X(boundsMin.f[0]), PalScreenToGs::Y(boundsMin.f[1]), 0, 0);
            remaining = 1.0f - progress;
            if (remaining <= 0.1f) {
                BlendColor fade = base;
                fade.c[3] = (s32)((f32)fade.c[3] * (1.0f - remaining * 10.0f));
                BeginGifTag(&g_gsPacketWriter, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_BLEND, 5, GIF_REGS5(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2));
                AddGifRgbaEntry(&g_gsPacketWriter, *(u32*)&fade);
                AddGifXyzfEntry(&g_gsPacketWriter, PalScreenToGs::X(boundsMin.f[0]), PalScreenToGs::Y(boundsMin.f[1]), 0, 0);
                AddGifXyzfEntry(&g_gsPacketWriter, PalScreenToGs::X(boundsMax.f[0]), PalScreenToGs::Y(boundsMin.f[1]), 0, 0);
                AddGifXyzfEntry(&g_gsPacketWriter, PalScreenToGs::X(boundsMin.f[0]), PalScreenToGs::Y(boundsMax.f[1]), 0, 0);
                AddGifXyzfEntry(&g_gsPacketWriter, PalScreenToGs::X(boundsMax.f[0]), PalScreenToGs::Y(boundsMax.f[1]), 0, 0);
            }
        }
    }
}
