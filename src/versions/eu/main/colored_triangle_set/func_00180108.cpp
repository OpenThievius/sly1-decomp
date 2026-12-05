// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL maps the points onto its 256-line field (PalScreenToGs).
void DrawTriangleGroups(ColoredTriangleSet* self, f32 screenX, f32 screenY, f32 scale, f32 alpha)
{
    f32 matrix[16];
    TriangleColor color;
    Quad128Floats point, projected;
    s32 group;
    BuildUniformScaleAboutPoint(0, matrix, scale);
    matrix[12] = screenX;
    matrix[13] = screenY;
    // Alpha blending on, then each group as a triangle list in its colour.
    BeginGifTag(&g_gsPacketWriter, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&g_gsPacketWriter, GS_TEST_1, TRIANGLE_SET_TEST);
    AddGifRegisterWrite(&g_gsPacketWriter, GS_ALPHA_1, GS_ALPHA_NORMAL);
    for (group = 4; group > 0; group--) {
        TriangleList* list = &self->lists[group];
        if (list->count > 0) {
            BeginGifTag(&g_gsPacketWriter, 0, 1, GIF_REG_RGBAQ);
            color = *(TriangleColor*)((u32)(group - 3) < 2 ? &g_triangleGroupGrey : &g_triangleGroupBlue);
            color.c[3] = (u8)(s32)((f32)color.c[3] * alpha);
            AddGifRgbaEntry(&g_gsPacketWriter, *(u32*)&color);
            BeginGifTag(&g_gsPacketWriter, TrianglePrim(GS_PRIM_TRIANGLE, color.c[3]), 1, GIF_REG_XYZF2);
            {
                s32 i;
                for (i = 0; i < list->count; i++) {
                    u32* corner = (u32*)((u8*)list->triangles + i * sizeof(TriangleIndices));
                    s32 j;
                    for (j = 2; j >= 0; j--) {
                        point.v = *(Quad128*)&self->points[*corner++];
                        projected.v = TransformVector4(matrix, point.v);
                        AddGifXyzfEntry(&g_gsPacketWriter, PalScreenToGs::X(projected.f[0]), PalScreenToGs::Y(projected.f[1]), 0, 0);
                    }
                }
            }
        }
    }
}
