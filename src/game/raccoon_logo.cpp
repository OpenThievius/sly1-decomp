// SPDX-License-Identifier: CC0-1.0
// The raccoon logo (raccoon_logo.h), and two methods of the leap target point (point_object.h).
#include "common.h"
#include "point_object.h"
#include "raccoon_logo.h"
#include "controllable.h"
#include "object_finder.h"
#include "scalar_math.h"
#include "gs_registers.h"
#include "screen_to_gs.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/camera.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/pose_source.h"
#include "functions/material.h"
#include "functions/controllable.h"
#include "functions/raccoon_logo.h"
#include "functions/effect_spawner.h"
#include "functions/render_frame.h"
#include "level_data_ids.h"
#include "material.h"

// The logo is drawn whatever the depth, and writes none.
#define LOGO_TEST GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS)
// The screen around the logo: a color, then ten strip vertices.
#define FRAME_STRIP_REGISTER_COUNT 11
#define FRAME_STRIP_REGISTERS \
    (GIF_REGS10(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, \
                GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2) | (u64)GIF_REG_XYZF2 << 40)
// The color of a part without a material, and the one the screen around the logo darkens to.
#define LOGO_DEFAULT_COLOR 0x80808080
#define LOGO_BLACK 0x80000000

// Returns the primitive for a color's alpha: blended when translucent (below 0x80), else antialiased.
static inline s32 GetTrianglePrim(s32 prim, u8 gsAlpha)
{
    return (s8)gsAlpha >= 0 ? prim | GS_PRIM_BLEND : prim | GS_PRIM_ANTIALIAS;
}

// A logo color given by its channels.
struct BuiltLogoColor : LogoColor {
    BuiltLogoColor(u8 r_, u8 g_, u8 b_, u8 a_)
    {
        r = r_;
        g = g_;
        b = b_;
        a = a_;
    }
};

// The logo's own two colors.
BuiltLogoColor g_logoGray(0xBF, 0xBF, 0xBF, 0x7F);
BuiltLogoColor g_logoBlue(0x00, 0x87, 0xFF, 0x7F);

RaccoonLogo* g_raccoonLogo;

// Copies the leap target point but keeps its own list link.
void CopyLeapTargetPoint(LeapTargetPoint* self, LeapTargetPoint* src)
{
    PointObjectLink savedLink = self->link;
    CopyObjectData(self, src);
    self->link = savedLink;
}

// Starts the leap target point and finds the collider a leap to it passes through, if it has one.
void StartLeapTargetPoint(LeapTargetPoint* self)
{
    StartObject(self);
    if (self->passThroughColliderId != OBJECT_ID_NONE) {
        self->passThroughCollider =
            (Collider*)FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST | OBJECT_SEARCH_UNATTACHED,
                                           self->passThroughColliderId, self);
    }
}

// Sets up the level's raccoon logo.
void InitRaccoonLogo(RaccoonLogo* self)
{
    InitObject(self);
    g_raccoonLogo = self;
}

// Loads the raccoon logo's points, bounds and parts. Each part takes its color from its own material.
void LoadRaccoonLogo(RaccoonLogo* self, BufferedStream* reader)
{
    s32 j;
    s32 k;

    ReadPropertyRecords(self, reader);
    self->pointCount = ReadStreamU16(reader);
    self->points = (LogoPoint*)AllocateZeroedFrontMemory(self->pointCount * sizeof(LogoPoint));
    for (s32 i = 0; i < self->pointCount; i++) {
        self->points[i].x = ReadStreamFloat(reader);
        self->points[i].y = -ReadStreamFloat(reader);
        self->points[i].w = 1.0f;
    }
    self->boundsMin.x = ReadStreamFloat(reader);
    self->boundsMin.y = ReadStreamFloat(reader);
    self->boundsMin.w = 1.0f;
    self->boundsMax.x = ReadStreamFloat(reader);
    self->boundsMax.y = ReadStreamFloat(reader);
    self->width = self->boundsMax.x - self->boundsMin.x;
    self->boundsMax.w = 1.0f;
    for (s32 part = 0; part < LOGO_PART_COUNT; part++) {
        Material* material = FindMaterial(part + RACCOON_LOGO_MATERIAL);
        LogoTriangleList* list = &self->lists[part];
        if (material) {
            list->color = *(LogoColor*)material->color;
            for (k = 0; k < 4; k++) {
                list->color.channel[k] = (list->color.channel[k] + 1) >> 1;
            }
        } else {
            LogoColor gray;
            gray.word = LOGO_DEFAULT_COLOR;
            list->color = gray;
        }
        list->count = ReadStreamU16(reader);
        list->triangles = (LogoTriangle*)AllocateFrontMemory(list->count * sizeof(LogoTriangle));
        for (j = 0; j < list->count; j++) {
            LogoTriangle* triangle = &list->triangles[j];
            triangle->corners[0] = ReadStreamU16(reader);
            triangle->corners[1] = ReadStreamU16(reader);
            triangle->corners[2] = ReadStreamU16(reader);
        }
    }
}

// Draws the logo at a place on the screen: the mask in blue and the rest in gray, without the screen
// around it.
void DrawRaccoonLogo(RaccoonLogo* self, f32 screenX, f32 screenY, f32 scale, f32 alpha)
{
    Mat4A matrix;
    BuildUniformScaleAboutPoint(NULL, &matrix, scale);
    matrix.m[3][0] = screenX;
    matrix.m[3][1] = screenY;
    BeginGifTag(&g_gsPacketWriter, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&g_gsPacketWriter, GS_TEST_1, LOGO_TEST);
    AddGifRegisterWrite(&g_gsPacketWriter, GS_ALPHA_1, GS_ALPHA_NORMAL);
    for (s32 part = LOGO_PART_COUNT - 1; part > LOGO_PART_SCREEN; part--) {
        LogoTriangleList* list = &self->lists[part];
        if (list->count > 0) {
            LogoColor color;
            s32 i;
            BeginGifTag(&g_gsPacketWriter, 0, 1, GIF_REG_RGBAQ);
            color = *(part == LOGO_PART_EYES || part == LOGO_PART_MUZZLE ? &g_logoGray : &g_logoBlue);
            color.a = (u8)(s32)((f32)color.a * alpha);
            AddGifRgbaEntry(&g_gsPacketWriter, color.word);
            BeginGifTag(&g_gsPacketWriter, GetTrianglePrim(GS_PRIM_TRIANGLE, color.a), 1, GIF_REG_XYZF2);
            for (i = 0; i < list->count; i++) {
                s32* corner = list->triangles[i].corners;
                s32 j;
                for (j = 2; j >= 0; j--) {
                    LogoPoint point, projected;
                    point.v = self->points[*corner++].v;
                    projected.v = TransformVector4(&matrix, point.v);
                    AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(projected.x), ScreenToGs::Y(projected.y), 0, 0);
                }
            }
        }
    }
}

// Draws the wipe that closes the screen into the logo: at progress 0 it is larger than the screen, at 1
// a dot, at the center of the screen or, when Sly has been beaten, where he is. It fades in over the
// first 0.4 of the progress.
void DrawRaccoonLogoWipe(RaccoonLogo* self, f32 progress)
{
    Mat4A matrix;
    BuildUniformScaleAboutPoint(NULL, &matrix, (1.0f - progress) * (1280.0f / self->width) + progress * (4.0f / self->width));
    Controllable* player = GetActiveControllable();
    if (player && (player = player->descriptor()->getEnemyTarget(player))
        && player->descriptor()->getHitPhase(player) == HIT_PHASE_DOWN) {
        Vec4 screenPos;
        f32 screenX, screenY;
        ProjectPointToCamera(g_camera, &player->worldPos, &screenPos);
        screenX = ClampBetween(screenPos.x * SCREEN_CENTER_X + SCREEN_CENTER_X, 10.0f, SCREEN_WIDTH - 10.0f);
        matrix.m[3][0] = (1.0f - progress) * SCREEN_CENTER_X + progress * screenX;
        screenY = ClampBetween(screenPos.y * -SCREEN_CENTER_Y + SCREEN_CENTER_Y, 16.0f, SCREEN_HEIGHT - 16.0f);
        matrix.m[3][1] = (1.0f - progress) * SCREEN_CENTER_Y + progress * screenY;
    } else {
        matrix.m[3][0] = SCREEN_CENTER_X;
        matrix.m[3][1] = SCREEN_CENTER_Y;
    }
    LogoColor base;
    BeginGifTag(&g_gsPacketWriter, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&g_gsPacketWriter, GS_TEST_1, LOGO_TEST);
    AddGifRegisterWrite(&g_gsPacketWriter, GS_ALPHA_1, GS_ALPHA_NORMAL);
    s32 visible = 0;
    for (s32 part = LOGO_PART_COUNT - 1; part >= LOGO_PART_SCREEN; part--) {
        LogoTriangleList* list = &self->lists[part];
        LogoColor col = list->color;
        if (part == LOGO_PART_SCREEN) {
            LogoColor mixed;
            LogoColor from = list->color;
            LogoColor black;
            black.word = LOGO_BLACK;
            mixed.Blend(from, black, progress);
            col = mixed;
        }
        if (progress <= 0.4f) {
            col.a = (s32)((f32)col.a * progress * 2.5f);
        }
        if (part == LOGO_PART_SCREEN) {
            base = col;
        }
        if (list->count > 0) {
            s32 i;
            BeginGifTag(&g_gsPacketWriter, 0, 1, GIF_REG_RGBAQ);
            AddGifRgbaEntry(&g_gsPacketWriter, col.word);
            BeginGifTag(&g_gsPacketWriter, GetTrianglePrim(GS_PRIM_TRIANGLE, col.a), 1, GIF_REG_XYZF2);
            for (i = 0; i < list->count; i++) {
                s32* corner = list->triangles[i].corners;
                s32 j;
                for (j = 2; j >= 0; j--, corner++) {
                    LogoPoint point, projected;
                    point.v = self->points[*corner].v;
                    projected.v = TransformVector4(&matrix, point.v);
                    AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(projected.x), ScreenToGs::Y(projected.y), 0, 0);
                    // Bug: should need all four tests to pass; every point passes one of them.
                    visible = visible || projected.x > 0.0f || projected.x < SCREEN_WIDTH || projected.y > 0.0f
                        || projected.y < SCREEN_HEIGHT;
                }
            }
        }
    }
    // Fill the rest of the screen around the logo's bounds, and at the very end the bounds too.
    if (visible) {
        LogoPoint boundsMin, boundsMax;
        boundsMin.v = TransformVector4(&matrix, self->boundsMin.v);
        boundsMax.v = TransformVector4(&matrix, self->boundsMax.v);
        BeginGifTag(&g_gsPacketWriter, GetTrianglePrim(GS_PRIM_TRIANGLE_STRIP, base.a), FRAME_STRIP_REGISTER_COUNT,
                    FRAME_STRIP_REGISTERS);
        AddGifRgbaEntry(&g_gsPacketWriter, base.word);
        AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(0.0f), ScreenToGs::Y(0.0f), 0, 0);
        AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(boundsMin.x), ScreenToGs::Y(boundsMin.y), 0, 0);
        AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(0.0f), 0, 0);
        AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(boundsMax.x), ScreenToGs::Y(boundsMin.y), 0, 0);
        AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(SCREEN_WIDTH), ScreenToGs::Y(SCREEN_HEIGHT), 0, 0);
        AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(boundsMax.x), ScreenToGs::Y(boundsMax.y), 0, 0);
        AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(0.0f), ScreenToGs::Y(SCREEN_HEIGHT), 0, 0);
        AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(boundsMin.x), ScreenToGs::Y(boundsMax.y), 0, 0);
        AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(0.0f), ScreenToGs::Y(0.0f), 0, 0);
        AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(boundsMin.x), ScreenToGs::Y(boundsMin.y), 0, 0);
        f32 remaining = 1.0f - progress;
        if (remaining <= 0.1f) {
            LogoColor fade = base;
            fade.a = (s32)((f32)fade.a * (1.0f - remaining * 10.0f));
            BeginGifTag(&g_gsPacketWriter, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_BLEND, 5,
                        GIF_REGS5(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2));
            AddGifRgbaEntry(&g_gsPacketWriter, fade.word);
            AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(boundsMin.x), ScreenToGs::Y(boundsMin.y), 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(boundsMax.x), ScreenToGs::Y(boundsMin.y), 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(boundsMin.x), ScreenToGs::Y(boundsMax.y), 0, 0);
            AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(boundsMax.x), ScreenToGs::Y(boundsMax.y), 0, 0);
        }
    }
}
