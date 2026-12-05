// SPDX-License-Identifier: CC0-1.0
// PAL scales y by 0.5462963f (not 0.45454547f) and offsets it by 1920.0f (not 1936.0f)
void DrawTriangleGroups(ColoredTriangleSet* self, f32 screenX, f32 screenY, f32 scale, f32 alpha)
{
    f32 matrix[16];
    TriangleColor col;
    Quad128Floats point, projected;
    s32 group;
    BuildUniformScaleAboutPoint(0, matrix, scale);
    matrix[12] = screenX;
    matrix[13] = screenY;
    // Alpha blending on, then each group as a triangle list in its colour.
    BeginGifTag(&g_gsPacketWriter, 0, 1, 0xE);
    AddGifRegisterWrite(&g_gsPacketWriter, 0x47, 0x31001);
    AddGifRegisterWrite(&g_gsPacketWriter, 0x42, 0x44);
    for (group = 4; group > 0; group--) {
        TriangleList* grp = &self->lists[group];
        if (grp->count > 0) {
            BeginGifTag(&g_gsPacketWriter, 0, 1, 1);
            col = *(TriangleColor*)((u32)(group - 3) < 2 ? &g_triangleGroupGrey : &g_triangleGroupBlue);
            col.c[3] = (u8)(s32)((f32)col.c[3] * alpha);
            AddGifRgbaEntry(&g_gsPacketWriter, *(u32*)&col);
            BeginGifTag(&g_gsPacketWriter, (s8)col.c[3] >= 0 ? 0x43 : 0x83, 1, 4);
            {
                s32 i;
                for (i = 0; i < grp->count; i++) {
                    u32* idx = (u32*)((u8*)grp->triangles + i * 12);
                    s32 j;
                    for (j = 2; j >= 0; j--) {
                        point.v = *(Quad128*)&self->points[*idx++];
                        projected.v = TransformVector4(matrix, point.v);
                        AddGifXyzfEntry(&g_gsPacketWriter, (s32)((projected.f[0] + 1728.0f) * 16.0f), (s32)((projected.f[1] * 0.5462963f + 1920.0f) * 16.0f), 0, 0);
                    }
                }
            }
        }
    }
}
