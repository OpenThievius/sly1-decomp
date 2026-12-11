// SPDX-License-Identifier: CC0-1.0
// The item column, 0x14ABD0 to 0x14B0C0 (no .rodata, .data or .bss of its own): a screen
// element (its method table g_stackedCaptionGroupMethods) that stacks four items, their set-up, update, slide,
// draw, resize and clear, and PostItemColumnEntry. Its edges are not proved by retail, only by
// the change of role: the camera's controllers before it (camera_controller.cpp) and the
// symmetric solve after it (symmetric_solve.cpp). The functions from 0x14A7B8 to 0x14B6A8 read
// no .rodata or .data of either neighbor (chicken_hunt.cpp's head), so the cut before could lie
// from 0x14A7B8 to 0x14ABD0 and the one after from 0x14AF38 to 0x14B0C0. The name is ours,
// after its role.
#include "common.h"
#include "asm_func.h"
#include "switched_collider.h"
#include "pickup.h"
#include "world.h"
#include "camera.h"
#include "game_progress.h"
#include "effect.h"
#include "screen_element.h"
#include "font.h"
#include "chicken_hunt.h"
#include "pooled_object.h"
#include "masked_collider.h"
#include "object_link.h"
#include "assist_controller.h"
#include "shapes.h"
#include "object_pool.h"
#include "hit_request.h"
#include "vu0.h"
#include "scope_marker.h"
#include "mul_rotation.h"
#include "pad_record.h"
#include "ramp_profile.h"
#ifdef VERSION_EU
// The PAL-only text lookup (world.cpp's PAL definition), declared here until that file declares it
// in its header.
const char* GetTextTableEntry(s32 i);
#endif

extern f32 g_timeScale;

// The number of items a column owns (StackedCaptionGroup::items).
#define ITEM_COLUMN_ITEM_COUNT 4
// The shortest hold an item is shown for: one frame (PAL's display runs at 50 Hz).
#ifdef VERSION_EU
#define ITEM_COLUMN_MIN_HOLD (1.0f / 50.0f)
#else
#define ITEM_COLUMN_MIN_HOLD (1.0f / 60.0f)
#endif

// Initializer of the item column: the stacked-captions screen element, owning four button-hint
// items (method table g_buttonHintElementMethods), each initialized in turn.
void InitItemColumn(StackedCaptionGroup* self)
{
    u32 i;

    InitScreenElement(self, SCREEN_ELEMENT_STACKED_CAPTIONS);
    ButtonHintElement* item = self->items;
    for (i = 0; i < ITEM_COLUMN_ITEM_COUNT; i++) {
        item->vt = &g_buttonHintElementMethods;
        item->vt->init(item, SCREEN_ELEMENT_BUTTON_HINT);
        item++;
    }
}

// Sets the column up: its text, then each of its four items (font scale 0.8, PAL's element scale
// 0.5, one second to slide in and out, no hold time).
void SetupItemColumn(StackedCaptionGroup* self)
{
    ButtonHintElement* item;
    u32 i;

    SetupScreenElementText(self);
    item = self->items;
    for (i = 0; i < ITEM_COLUMN_ITEM_COUNT; i++) {
        item->vt->setUp(item);
        item->frame = 0;
#ifdef VERSION_EU
        SetScreenElementScale(item, 0.5f);
#else
        item->font->sx = 0.8f;
        item->font->sy = 0.8f;
#endif
        SetScreenElementSlideInTime(item, 1.0f);
        SetScreenElementSlideOutTime(item, 1.0f);
        SetScreenElementHoldTime(item, 0.0f);
        item++;
    }
}

// Gives the column and each of its four items the new clock.
void UpdateItemColumn(StackedCaptionGroup* self, f32* clock)
{
    SetScreenElementClock(self, clock);
    ButtonHintElement* item = self->items;
    for (u32 i = 0; i < ITEM_COLUMN_ITEM_COUNT; i++) {
        item->vt->setClock(item, clock);
        item++;
    }
}

// Updates the column's slide and then that of each item shown.
void UpdateItemColumnSlide(StackedCaptionGroup* self)
{
    UpdateScreenElementSlide(self);
    for (s32 i = 0; i < self->count; i++) {
        ButtonHintElement* item = &self->items[i];
        item->vt->updateSlide(item);
    }
}

// Draws the column's items stacked downward from its position (each placed at the column's x and
// below the previous one), each with its blend scaled by g_timeScale for the draw only; drawn only
// while g_elementStack.count is 1 (no menu pushed over the game [inference]).
void DrawItemColumn(StackedCaptionGroup* self)
{
    if (g_elementStack.count == 1) {
        f32 itemTop = self->y;
        s32 i;
        for (i = 0; i < self->count; i++) {
            ButtonHintElement* item = &self->items[i];
            f32 savedBlend = item->blend;
            f32 columnX = self->x;
            item->y = itemTop;
            item->x = columnX;
            item->blend = savedBlend * g_timeScale;
            item->vt->draw(item);
            item->blend = savedBlend;
            itemTop += item->h;
        }
    }
}

// Sets the column to show itemCount items, with the place offset (x, y), resizes it to itemCount
// lines of the font's height (in PAL the first item's font) and shows it.
void ResizeItemColumn(StackedCaptionGroup* self, s32 itemCount, f32 x, f32 y)
{
    self->place->dx = x;
    self->place->dy = y;
    self->count = itemCount;
#ifdef VERSION_EU
    Font* font = self->items[0].font;
#else
    Font* font = self->font;
#endif
    SetScreenElementSize(self, self->w, (f32)font->height * font->sy * (f32)itemCount);
    self->vt->setMode(self, SCREEN_ELEMENT_MODE_SHOWN);
}

// Hides the column (its setMode slot with SCREEN_ELEMENT_MODE_HIDDEN).
void ClearItemColumn(StackedCaptionGroup* self)
{
    self->vt->setMode(self, SCREEN_ELEMENT_MODE_HIDDEN);
}

// Sets the text of item index in a column of screen items (underscores become spaces; in PAL the
// text is a text id, looked up), resizes the column to the widest item and a line's height times
// the number of items and, with a hold time, shows the item for that time less its own slide-in
// and slide-out time (at least one frame, ITEM_COLUMN_MIN_HOLD).
void PostItemColumnEntry(StackedCaptionGroup* self, s32 index, char* text, f32 hold)
{
    ButtonHintElement* item = &self->items[index];
#ifdef VERSION_EU
    item->vt->setText(item, GetTextTableEntry((s32)text));
#else
    for (char* cursor = text; *cursor != 0; cursor++) {
        if (*cursor == '_') {
            *cursor = ' ';
        }
    }
    item->vt->setText(item, text);
#endif
    f32 width = 0.0f;
    for (s32 i = 0; i < self->count; i++) {
        width = self->items[i].w >? width;
    }
#ifdef VERSION_EU
    Font* font = self->items[0].font;
#else
    Font* font = self->font;
#endif
    SetScreenElementSize(self, width, (f32)font->height * font->sy * (f32)self->count);
    if (hold != 0.0f) {
        item = &self->items[index];
        hold -= item->vt->slideInTime(item) + item->vt->slideOutTime(item);
        if (hold <= 0.0f) {
            hold = ITEM_COLUMN_MIN_HOLD;
        }
        SetScreenElementHoldTime(item, hold);
        item->vt->show(item);
    }
}
