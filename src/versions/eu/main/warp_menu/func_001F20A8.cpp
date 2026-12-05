// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the warp map reads its label sizes from PAL's own addresses (D_eu_0027FDAC and D_eu_0027FDB0 are
// US g_warpCircleScale and g_warpInnerCircleScale).
// PAL's warp menu (PalWarpPageList): its colour and blend 0x310 later than US's, and the page.
extern f32 D_eu_0027FDA0[];
extern char D_eu_0024FAF8[];
extern char D_eu_0024FB00[];
void SetTextLayoutVerticalPlacement(TextBoxLayout* self, s32 f);

// PAL's layout (PalLayoutBuilder), its vertical alignment set through PAL's own setter.
struct PalPlacedLayout : PalLayoutBuilder {
    void SetVerticalPlacement(s32 f) { SetTextLayoutVerticalPlacement(this, f); }
};

// Slot 9 (draw): the map's cursor ring and the rings and glyphs of its entries, as US's, in PAL's
// screen scale.
void DrawWarpMenu(PalWarpPageList* self)
{
    if (self->current == 0) {
        return;
    }
    f32 one = 1.0f;
    // Draw with the camera zoom at 1, as the page itself is (ApplyWarpPageTransform).
    Camera* camera = g_camera;
    f32 savedZoom = camera->zoom;
    f32 savedZoomGoal = camera->zoomGoal;
    SnapCameraZoom(camera, one);
    // The marker: a dark spinning shadow ring under the pulsing triangle set, at the smoothed point.
    if (g_coloredTriangleSet != 0) {
        Vec4 v;
        f32 out[2];
        WarpColor inner;
        WarpColor outer;
        f32 fade = self->blend * self->blend;
        Vu0::Q(v) = Vu0::Q(self->current->smoothPoint);
        Camera* view = g_camera;
        Vu0::Q(v) = Vu0::Rotate(view->rotation, Vu0::Q(v));
        Vu0::Q(v) = Vu0::Add(Vu0::Q(view->position), Vu0::Q(v));
        ProjectPointToCamera(view, &v, out);
        out[0] = out[0] * 320.0f + 320.0f;
        out[1] = out[1] * -234.305084f + 234.305084f;
        inner.r = 0;
        inner.g = 0;
        inner.b = 0;
        inner.a = (u8)(s32)(fade * 145.0f);
        outer.r = 0;
        outer.g = 0;
        outer.b = 0;
        outer.a = 0;
        DrawColoredCircle(out[0], out[1], 40.0f, WrapAngle(g_gameClock.elapsed), 12, (s32*)&inner, (s32*)&outer, 2);
        f32 pulse = Sine(g_gameClock.elapsed * 10.0f);
        DrawTriangleGroups(g_coloredTriangleSet, out[0], out[1], pulse * 0.2f + one, fade);
    }
    // Each reachable entry: two counter-spinning rings and, on a level with flag 2, its glyph.
    for (s32 i = 0; i < WARP_ENTRY_COUNT; i++) {
        WarpEntry* entry = &self->current->entries[i];
        if (entry->reachable == 0) {
            continue;
        }
        WarpColor c0, c1, c2;
        if (entry->brightColors != 0) {
            c0 = WarpColor(0x9F, 0xFF, 0xE8, 0x4B);
            c1 = WarpColor(0x5C, 0xFF, 0xB6, 0);
            c2 = WarpColor(0x19, 0xFF, 0x64, 0);
        } else {
            c0 = WarpColor(0xE8, 0xE8, 0xE8, 0x4B);
            c1 = WarpColor(0xB6, 0xB6, 0xB6, 0);
            c2 = WarpColor(0x4B, 0x4B, 0x4B, 0);
        }
        f32 pos[2];
        ProjectWarpEntryToScreen(self->current, i, 0, pos);
        f32 size = entry->dim * self->blend;
        // A shown level with flag 2 whose save lacks flag 2 pulses.
        if (AreFloatsNearlyEqual(size, 1.0f, 0.0001f) && i < WARP_ENTRY_LEVEL_COUNT) {
            s32 slot = self->current->slot;
            if ((GetLevelFlags((slot << 8) | i) & 2)
                && !(g_saveData->episodes[slot].levels[i].flags & 2)) {
                size = Sine(g_gameClock.elapsed * 20.0f) * 0.2f + 0.8f;
            }
        }
        WarpColor a = c0;
        WarpColor b = c1;
        DrawColoredCircle(pos[0], pos[1], size * D_eu_0027FDAC, entry->phase, 14, (s32*)&a, (s32*)&b, 3);
        b = c0;
        a = c1;
        DrawColoredCircle(pos[0], pos[1], size * D_eu_0027FDB0, -entry->phase, 10, (s32*)&b, (s32*)&a, 3);
        if (i < WARP_ENTRY_LEVEL_COUNT) {
            s32 slot = self->current->slot;
            if (GetLevelFlags((slot << 8) | i) & 2) {
                f32 scale = entry->dim;
                s32 flags = g_saveData->episodes[slot].levels[i].flags;
                Font* font = GetFontById(3);
                f32 fontScale = D_eu_0027FDA0[0] * scale;
                PushFontScale(font, fontScale, fontScale);
                PalPlacedLayout layout;
                f32 x = pos[0];
                f32 y = pos[1];
                b = *(WarpColor*)&self->rgba;
                b.SetAlpha(0xFF);
                s32 held = *(s32*)&b;
                layout.Pos(x, y);
                layout.Size(0.0f, 0.0f);
                S32P colorWord;
                colorWord.v = held;
                layout.Color(&colorWord.v);
                layout.SetHorizontalAlign(TEXT_ALIGN_START);
                layout.SetVerticalAlign(TEXT_ALIGN_CENTER);
                layout.SetVerticalPlacement(1);
                DrawFontString(font, (flags & 2) ? D_eu_0024FAF8 : D_eu_0024FB00, &layout, 0, &g_gsPacketWriter);
                PopFontScale(font);
            }
        }
    }
    SnapCameraZoom(g_camera, savedZoom);
    g_camera->zoomGoal = savedZoomGoal;
}
