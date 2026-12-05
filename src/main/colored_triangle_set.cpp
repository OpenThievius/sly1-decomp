// SPDX-License-Identifier: CC0-1.0
// The file from 0x17FE00 to 0x180EB0: two methods of the point object (class 0x80) and the
// colored triangle set (class 0x8E, include/colored_triangle_set.h) with its drawing. Its name is
// ours, after the class that holds most of its code.
#include "common.h"
#include "asm_functions.h"
#include "asm_func.h"
#include "point_object.h"
#include "colored_triangle_set.h"
#include "camera.h"
#include "globals.h"
#include "packet_writer.h"
#include "switched_collider.h"
#include "object_finder.h"
#include "clamp_helper.h"
#include "gs_registers.h"
#include "screen_to_gs.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/camera.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/pose_source.h"
#include "functions/anim_record.h"
#include "functions/switched_collider.h"

typedef int Quad128 __attribute__((mode(TI)));

union Quad128Floats {
    Quad128 v;
    f32 f[4];
};

void DrawTriangleGroups(ColoredTriangleSet* self, f32 screenX, f32 screenY, f32 scale, f32 alpha);

// The screen in layout units (screen_to_gs.h).
#define TRIANGLE_SCREEN_WIDTH 640.0f
#define TRIANGLE_SCREEN_HEIGHT 492.80002f
#define TRIANGLE_SCREEN_CENTER_X (TRIANGLE_SCREEN_WIDTH / 2)
#define TRIANGLE_SCREEN_CENTER_Y (TRIANGLE_SCREEN_HEIGHT / 2)
// The triangles draw whatever the depth (the alpha test always fails but still writes the
// frame), blended source over destination.
#define TRIANGLE_SET_TEST GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS)
// The frame around the shape: a colour, then ten strip vertices.
#define FRAME_STRIP_REGISTERS \
    (GIF_REGS10(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, \
                GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2) | (u64)GIF_REG_XYZF2 << 40)
// A list's grey when it has no animated colour, and the colour list 0 darkens to (both at GS
// alpha 0x80, opaque).
#define TRIANGLE_COLOR_GREY 0x80808080
#define TRIANGLE_COLOR_BLACK 0x80000000
// The first animated colour record of the five lists.
#define TRIANGLE_LIST_COLOR_RECORD 0x48E

// The primitive for a colour's GS alpha: blended when translucent (below 0x80), else antialiased.
static inline s32 TrianglePrim(s32 prim, u8 gsAlpha)
{
    return (s8)gsAlpha >= 0 ? prim | GS_PRIM_BLEND : prim | GS_PRIM_ANTIALIAS;
}

// Built at startup: the compiler's initialiser and constructor for this file are ConstructTriangleGroupColors
// and ConstructTriangleGroupColorsAtStartup (config/us/generated.tsv).
// The colour of a group of triangles, made by the file's static initialiser.
struct TriangleGroupColor {
    u8 r, g, b, a;
    TriangleGroupColor(u8 r_, u8 g_, u8 b_, u8 a_) : r(r_), g(g_), b(b_), a(a_) {}
};
TriangleGroupColor g_triangleGroupGrey(0xBF, 0xBF, 0xBF, 0x7F);
TriangleGroupColor g_triangleGroupBlue(0x00, 0x87, 0xFF, 0x7F);

ColoredTriangleSet* g_coloredTriangleSet;

// Copies the object's data but keeps its own list link.
void CopyPointObject(TargetFindingPoint* self, TargetFindingPoint* src)
{
    PointObjectLink savedLink = self->link;
    CopyObjectData(self, src);
    self->link = savedLink;
}

// Starts the object and finds its target object by id (lookup mode 0x104) unless it has none.
void StartPointObject(TargetFindingPoint* self)
{
    StartObject(self);
    if (self->targetId != -1) {
        self->target = FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST | OBJECT_SEARCH_UNATTACHED, self->targetId, self);
    }
}

// Initialises the object and makes it the game's colored triangle set (global).
void InitColoredTriangles(ColoredTriangleSet* self)
{
    InitObject(self);
    g_coloredTriangleSet = self;
}

// Reads a coloured triangle set from a stream: its property records, its points (x, negated y, w =
// 1), the bounds, and five lists of triangles as point indexes, each list's colour taken from the
// animated record 0x48E plus the list number (halved), or grey when there is none.
void LoadColoredTriangles(ColoredTriangleSet* self, Stream8E* reader)
{
    s32 i;
    s32 listIndex;
    s32 j;
    s32 k;

    ReadPropertyRecords(self, reader);
    // The points, flipped to screen y, and the bounds.
    self->pointCount = ReadBufferedU16((BufferedStream*)reader);
    self->points = (TrianglePoint*)AllocateZeroedFrontMemory(self->pointCount * sizeof(TrianglePoint));
    for (i = 0; i < self->pointCount; i++) {
        self->points[i].x = ReadBufferedFloat((BufferedStream*)reader);
        self->points[i].y = -ReadBufferedFloat((BufferedStream*)reader);
        self->points[i].w = 1.0f;
    }
    self->minX = ReadBufferedFloat((BufferedStream*)reader);
    self->minY = ReadBufferedFloat((BufferedStream*)reader);
    self->minW = 1.0f;
    self->maxX = ReadBufferedFloat((BufferedStream*)reader);
    self->maxY = ReadBufferedFloat((BufferedStream*)reader);
    self->width = self->maxX - self->minX;
    self->maxW = 1.0f;
    // Five lists of triangles, each with its colour from the animated record (halved to GS
    // brightness) or grey.
    for (listIndex = 0; listIndex < 5; listIndex++) {
        TriangleColor* animColors = (TriangleColor*)FindAnimRecord(listIndex + TRIANGLE_LIST_COLOR_RECORD);
        TriangleList* list = &self->lists[listIndex];
        if (animColors != 0) {
            list->col = animColors[1];
            for (k = 0; k < 4; k++) {
                list->col.c[k] = (list->col.c[k] + 1) >> 1;
            }
        } else {
            TriangleColor grey;
            *(u32*)&grey = TRIANGLE_COLOR_GREY;
            list->col = grey;
        }
        list->count = ReadBufferedU16((BufferedStream*)reader);
        list->triangles = (TriangleIndices*)AllocateFrontMemory(list->count * sizeof(TriangleIndices));
        for (j = 0; j < list->count; j++) {
            TriangleIndices* triangle = &list->triangles[j];
            triangle->a = ReadBufferedU16((BufferedStream*)reader);
            triangle->b = ReadBufferedU16((BufferedStream*)reader);
            triangle->c = ReadBufferedU16((BufferedStream*)reader);
        }
    }
}

// Draws the triangle lists 4 down to 1 of a set at the screen position (screenX, screenY), scaled
// by scale and with alpha multiplied by alpha: groups 3 and 4 in one fixed grey, groups 1 and 2 in a
// fixed blue.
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
                        AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(projected.f[0]), ScreenToGs::Y(projected.f[1]), 0, 0);
                    }
                }
            }
        }
    }
}

struct BlendColor {
    u8 c[4];
    // One channel moved from `from` towards `to` by amount, rounding up towards `to`.
    static s32 Mix(s32 from, s32 to, f32 amount)
    {
        if (from == to) return to;
        if (from < to) return from + (s32)(amount * ((f32)to + 0.999f - (f32)from));
        return to + (s32)((1.0f - amount) * ((f32)from + 0.999f - (f32)to));
    }
    // Sets this colour to `from` moved towards `to` by amount.
    void Blend(const BlendColor& from, const BlendColor& to, f32 amount)
    {
        BlendColor result;
        result.c[0] = Mix(from.c[0], to.c[0], amount);
        result.c[1] = Mix(from.c[1], to.c[1], amount);
        result.c[2] = Mix(from.c[2], to.c[2], amount);
        result.c[3] = Mix(from.c[3], to.c[3], amount);
        *this = result;
    }
};

// Draws the five coloured triangle lists of a set (the last first) as GS triangles, scaled about a
// centre from full size at progress = 0 to a small one at progress = 1 and faded in over the first 0.4 of progress; the
// centre follows the active collider's projected position, clamped to the screen, when its target
// is in state 2. When visible it adds a box between the bounds, with a fading outline at the end.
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
        screenY = ClampHelper::Of(screenPos.y * -TRIANGLE_SCREEN_CENTER_Y + TRIANGLE_SCREEN_CENTER_Y, 16.0f, TRIANGLE_SCREEN_HEIGHT - 16.0f);
        matrix[13] = (1.0f - progress) * TRIANGLE_SCREEN_CENTER_Y + progress * screenY;
    } else {
        matrix[12] = TRIANGLE_SCREEN_CENTER_X;
        matrix[13] = TRIANGLE_SCREEN_CENTER_Y;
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
                        AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(projected.f[0]), ScreenToGs::Y(projected.f[1]), 0, 0);
                        visible = visible || 0.0f < projected.f[0] || projected.f[0] < TRIANGLE_SCREEN_WIDTH || 0.0f < projected.f[1] || projected.f[1] < TRIANGLE_SCREEN_HEIGHT;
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
            AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(0.0f), ScreenToGs::Y(0.0f), 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(boundsMin.f[0]), ScreenToGs::Y(boundsMin.f[1]), 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(TRIANGLE_SCREEN_WIDTH), ScreenToGs::Y(0.0f), 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(boundsMax.f[0]), ScreenToGs::Y(boundsMin.f[1]), 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(TRIANGLE_SCREEN_WIDTH), ScreenToGs::Y(TRIANGLE_SCREEN_HEIGHT), 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(boundsMax.f[0]), ScreenToGs::Y(boundsMax.f[1]), 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(0.0f), ScreenToGs::Y(TRIANGLE_SCREEN_HEIGHT), 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(boundsMin.f[0]), ScreenToGs::Y(boundsMax.f[1]), 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(0.0f), ScreenToGs::Y(0.0f), 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(boundsMin.f[0]), ScreenToGs::Y(boundsMin.f[1]), 0, 0);
            remaining = 1.0f - progress;
            if (remaining <= 0.1f) {
                BlendColor fade = base;
                fade.c[3] = (s32)((f32)fade.c[3] * (1.0f - remaining * 10.0f));
                BeginGifTag(&g_gsPacketWriter, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_BLEND, 5, GIF_REGS5(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2));
                AddGifRgbaEntry(&g_gsPacketWriter, *(u32*)&fade);
                AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(boundsMin.f[0]), ScreenToGs::Y(boundsMin.f[1]), 0, 0);
                AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(boundsMax.f[0]), ScreenToGs::Y(boundsMin.f[1]), 0, 0);
                AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(boundsMin.f[0]), ScreenToGs::Y(boundsMax.f[1]), 0, 0);
                AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(boundsMax.f[0]), ScreenToGs::Y(boundsMax.f[1]), 0, 0);
            }
        }
    }
}
