// SPDX-License-Identifier: CC0-1.0
// The raccoon logo (raccoon_logo.h).
#include "common.h"
#include "gs_color.h"
#include "raccoon_logo.h"
#include "controllable.h"
#include "scalar_math.h"
#include "gs_registers.h"
#include "screen_to_gs.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/camera.h"
#include "functions/gif_writer.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/object_loading.h"
#include "functions/material.h"
#include "functions/controllable.h"
#include "functions/raccoon_logo.h"
#include "functions/render_frame.h"
#include "level_data_ids.h"
#include "material.h"

// The logo is drawn whatever the depth, and writes none.
#define LOGO_TEST GS_TEST_COLOR_ONLY
// The screen around the logo: a color, then ten strip vertices.
#define FRAME_STRIP_REGISTER_COUNT 11
#define FRAME_STRIP_REGISTERS \
    (GIF_REGS10(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, \
                GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2) | (u64)GIF_REG_XYZF2 << 40)

// The first part of the progress, over which the wipe fades in, and the last, over which it fills the logo itself.
#define LOGO_WIPE_FADE_IN_SHARE 0.4f
#define LOGO_WIPE_CLOSING_SHARE 0.1f
// The logo's width on the screen at the wipe's start and at its end.
#define LOGO_WIPE_START_WIDTH 1280.0f
#define LOGO_WIPE_END_WIDTH 4.0f

// Returns the primitive for a color's alpha: blended when translucent, else antialiased.
static inline s32 GetTrianglePrim(s32 prim, u8 gsAlpha)
{
    return gsAlpha < GS_ALPHA_ONE ? prim | GS_PRIM_BLEND : prim | GS_PRIM_ANTIALIAS;
}

// The logo's own two colors.
GsColor g_logoGray(0xBF, 0xBF, 0xBF, 0x7F);
GsColor g_logoBlue(0x00, 0x87, 0xFF, 0x7F);

RaccoonLogo* g_raccoonLogo;

// Sets up the level's raccoon logo.
void InitRaccoonLogo(RaccoonLogo* self)
{
    InitObject(self);
    g_raccoonLogo = self;
}

// Loads the raccoon logo's points, bounds and parts. Each part takes its color from its own material.
void LoadRaccoonLogo(RaccoonLogo* self, BufferedStream* reader)
{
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
            list->color = *(GsColor*)material->color;
            for (s32 k = 0; k < 4; k++) {
                list->color.channel[k] = HalveColorLevel(list->color.channel[k]);
            }
        } else {
            GsColor gray;
            gray.word = COLOR_UNTINTED;
            list->color = gray;
        }
        list->count = ReadStreamU16(reader);
        list->triangles = (LogoTriangle*)AllocateFrontMemory(list->count * sizeof(LogoTriangle));
        for (s32 j = 0; j < list->count; j++) {
            LogoTriangle* triangle = &list->triangles[j];
            triangle->corners[0] = ReadStreamU16(reader);
            triangle->corners[1] = ReadStreamU16(reader);
            triangle->corners[2] = ReadStreamU16(reader);
        }
    }
}

// Starts drawing the logo: whatever the depth, blended.
static inline void SetUpLogoDrawing()
{
    BeginGifTag(&g_gsPacketWriter, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&g_gsPacketWriter, GS_TEST_1, LOGO_TEST);
    AddGifRegisterWrite(&g_gsPacketWriter, GS_ALPHA_1, GS_ALPHA_NORMAL);
}

// Puts a point of the logo through the matrix that places it on the screen, and adds it to the triangles being drawn.
// projected takes its place on the screen, in pixels.
static inline void AddProjectedLogoPoint(const Mat4A& matrix, const LogoPoint& point, LogoPoint& projected)
{
    projected.v = TransformVector4(&matrix, point.v);
    AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(projected.x), ScreenToGs::Y(projected.y), 0, 0);
}

// Draws the logo at a place on the screen: the mask and the nose in blue, the eyes and the muzzle in gray,
// without the screen around it.
void DrawRaccoonLogo(RaccoonLogo* self, f32 screenX, f32 screenY, f32 scale, f32 alpha)
{
    Mat4A matrix;
    BuildUniformScaleAboutPoint(NULL, &matrix, scale);
    matrix.m[3][0] = screenX;
    matrix.m[3][1] = screenY;
    SetUpLogoDrawing();
    for (s32 part = LOGO_PART_COUNT - 1; part > LOGO_PART_SCREEN; part--) {
        LogoTriangleList* list = &self->lists[part];
        if (list->count > 0) {
            BeginGifTag(&g_gsPacketWriter, 0, 1, GIF_REG_RGBAQ);
            GsColor color = part == LOGO_PART_EYES || part == LOGO_PART_MUZZLE ? g_logoGray : g_logoBlue;
            FadeColorAlpha(&color, alpha);
            AddGifRgbaEntry(&g_gsPacketWriter, color.word);
            BeginGifTag(&g_gsPacketWriter, GetTrianglePrim(GS_PRIM_TRIANGLE, color.a), 1, GIF_REG_XYZF2);
            for (s32 i = 0; i < list->count; i++) {
                LogoTriangle* triangle = &list->triangles[i];
                for (s32 j = 0; j < 3; j++) {
                    LogoPoint point, projected;
                    point.v = self->points[triangle->corners[j]].v;
                    AddProjectedLogoPoint(matrix, point, projected);
                }
            }
        }
    }
}

// Adds a point of the screen, in pixels, to the primitive being drawn.
static inline void AddScreenPoint(f32 x, f32 y)
{
    AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(x), ScreenToGs::Y(y), 0, 0);
}

// Fills the screen around the logo's bounds, and at the very end of the wipe the bounds too.
static inline void FillAroundLogo(RaccoonLogo* self, const Mat4A& matrix, const GsColor& color, f32 progress)
{
    LogoPoint boundsMin, boundsMax;
    boundsMin.v = TransformVector4(&matrix, self->boundsMin.v);
    boundsMax.v = TransformVector4(&matrix, self->boundsMax.v);
    BeginGifTag(&g_gsPacketWriter, GetTrianglePrim(GS_PRIM_TRIANGLE_STRIP, color.a), FRAME_STRIP_REGISTER_COUNT,
                FRAME_STRIP_REGISTERS);
    AddGifRgbaEntry(&g_gsPacketWriter, color.word);
    AddScreenPoint(0.0f, 0.0f);
    AddScreenPoint(boundsMin.x, boundsMin.y);
    AddScreenPoint(SCREEN_WIDTH, 0.0f);
    AddScreenPoint(boundsMax.x, boundsMin.y);
    AddScreenPoint(SCREEN_WIDTH, SCREEN_HEIGHT);
    AddScreenPoint(boundsMax.x, boundsMax.y);
    AddScreenPoint(0.0f, SCREEN_HEIGHT);
    AddScreenPoint(boundsMin.x, boundsMax.y);
    AddScreenPoint(0.0f, 0.0f);
    AddScreenPoint(boundsMin.x, boundsMin.y);
    f32 remaining = 1.0f - progress;
    if (remaining <= LOGO_WIPE_CLOSING_SHARE) {
        GsColor fade = color;
        FadeColorAlpha(&fade, 1.0f - remaining * (1.0f / LOGO_WIPE_CLOSING_SHARE));
        BeginGifTag(&g_gsPacketWriter, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_BLEND, 5,
                    GIF_REGS5(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2));
        AddGifRgbaEntry(&g_gsPacketWriter, fade.word);
        AddScreenPoint(boundsMin.x, boundsMin.y);
        AddScreenPoint(boundsMax.x, boundsMin.y);
        AddScreenPoint(boundsMin.x, boundsMax.y);
        AddScreenPoint(boundsMax.x, boundsMax.y);
    }
}

// Draws the wipe that closes the screen into the logo: at progress 0 it is larger than the screen, at 1
// a dot, at the center of the screen or, when Sly has been beaten, where he is. It fades in over the
// first LOGO_WIPE_FADE_IN_SHARE of the progress.
void DrawRaccoonLogoWipe(RaccoonLogo* self, f32 progress)
{
    Mat4A matrix;
    f32 scale = Lerp(progress, LOGO_WIPE_START_WIDTH / self->width, LOGO_WIPE_END_WIDTH / self->width);
    BuildUniformScaleAboutPoint(NULL, &matrix, scale);
    Controllable* target = GetActiveControllable();
    if (target) {
        target = target->descriptor()->getEnemyTarget(target);
    }
    if (target && target->descriptor()->getHitPhase(target) == HIT_PHASE_DOWN) {
        Vec4 screenPos;
        ProjectPointToCamera(g_camera, &target->worldPos, &screenPos);
        f32 screenX = ClampBetween(ProjectionToScreenX(screenPos.x), 10.0f, SCREEN_WIDTH - 10.0f);
        matrix.m[3][0] = Lerp(progress, SCREEN_CENTER_X, screenX);
        f32 screenY = ClampBetween(ProjectionToScreenY(screenPos.y), 16.0f, SCREEN_HEIGHT - 16.0f);
        matrix.m[3][1] = Lerp(progress, SCREEN_CENTER_Y, screenY);
    } else {
        matrix.m[3][0] = SCREEN_CENTER_X;
        matrix.m[3][1] = SCREEN_CENTER_Y;
    }
    SetUpLogoDrawing();
    GsColor base;
    s32 visible = 0;
    for (s32 part = LOGO_PART_COUNT - 1; part >= LOGO_PART_SCREEN; part--) {
        LogoTriangleList* list = &self->lists[part];
        GsColor col = list->color;
        if (part == LOGO_PART_SCREEN) {
            GsColor mixed;
            GsColor from = list->color;
            GsColor black;
            black.word = COLOR_OPAQUE_BLACK;
            LerpColor(&mixed, from, black, progress);
            col = mixed;
        }
        if (progress <= LOGO_WIPE_FADE_IN_SHARE) {
            col.a = (s32)(col.a * progress * (1.0f / LOGO_WIPE_FADE_IN_SHARE));
        }
        if (part == LOGO_PART_SCREEN) {
            base = col;
        }
        if (list->count > 0) {
            BeginGifTag(&g_gsPacketWriter, 0, 1, GIF_REG_RGBAQ);
            AddGifRgbaEntry(&g_gsPacketWriter, col.word);
            BeginGifTag(&g_gsPacketWriter, GetTrianglePrim(GS_PRIM_TRIANGLE, col.a), 1, GIF_REG_XYZF2);
            for (s32 i = 0; i < list->count; i++) {
                LogoTriangle* triangle = &list->triangles[i];
                for (s32 j = 0; j < 3; j++) {
                    LogoPoint point, projected;
                    point.v = self->points[triangle->corners[j]].v;
                    AddProjectedLogoPoint(matrix, point, projected);
                    // Bug: should need all four tests to pass; every point passes one of them.
                    visible = visible || projected.x > 0.0f || projected.x < SCREEN_WIDTH || projected.y > 0.0f
                        || projected.y < SCREEN_HEIGHT;
                }
            }
        }
    }
    if (visible) {
        FillAroundLogo(self, matrix, base, progress);
    }
}
