// SPDX-License-Identifier: CC0-1.0
// The loading bar (load_progress.h): the loads report how much is left to it, and it would draw that at the
// bottom of the screen. It is never shown.
#include "common.h"
#include "load_progress.h"
#include "packet_writer.h"
#include "screen_to_gs.h"
#include "functions/display.h"
#include "functions/draw_requests.h"
#include "functions/gif_writer.h"
#include "functions/math_helpers.h"
#include "functions/packet_writer.h"
#include "functions/load_progress.h"

// The loading bar: from pixel 10, six screen lines tall.
#define LOAD_BAR_LEFT_PIXEL 10
#define LOAD_BAR_LEFT 10.0f
#define LOAD_BAR_FULL_WIDTH 620.0f
#ifdef VERSION_EU
#define LOAD_BAR_ROW 471.03705f            // in screen lines
#define LOAD_BAR_HEIGHT 5.4915257f
#else
#define LOAD_BAR_ROW 412.9091f             // in screen lines
#define LOAD_BAR_HEIGHT 6.6000004f
#endif

#define LOAD_BAR_TOP (TruncateFloat(LOAD_BAR_ROW) * SCREEN_LINE_HEIGHT)

// Turns the bar off and clears its count.
static inline void ClearLoadProgress(LoadProgress* self)
{
    self->active = 0;
    self->stalls = 0;
    self->remaining = 0;
    self->total = 0;
    self->scale = 0;
}

// Sets the bar's colors and clears its count.
LoadProgress* InitLoadProgress(LoadProgress* self, const Rgba* barColor, const Rgba* restColor,
                               const Rgba* stalledColor, const Rgba* longStalledColor)
{
    self->barColor = *barColor;
    self->restColor = *restColor;
    self->stalledColor = *stalledColor;
    self->longStalledColor = *longStalledColor;
    ClearLoadProgress(self);
    return self;
}

// Clears the count for a new load.
void BeginLoadProgress(LoadProgress* self)
{
    ClearLoadProgress(self);
}

// Takes the loader's count of what remains and redraws the bar, while the bar is active. The first
// count is the whole; a count equal to the last one is a stall.
void UpdateLoadProgress(LoadProgress* self, s32 remaining)
{
    if (self->active != 0) {
        if (self->total == 0) {
            self->scale = remaining << 1;
            self->total = remaining;
            ClearBothFrameBuffers();
        } else if (self->remaining == remaining) {
            self->stalls++;
        } else {
            self->stalls = 0;
        }
        self->remaining = remaining;
        DrawLoadProgressBar(self);
    }
}

// Clears the count once the load is over.
void EndLoadProgress(LoadProgress* self)
{
    ClearLoadProgress(self);
}

// Draws the loading bar near the bottom of the screen, straight to both frame buffers: the part
// loaded in the bar's color, the rest in a color that tells how long the count has stalled.
void DrawLoadProgressBar(LoadProgress* self)
{
    Quad16 packet[64];

    s32 barWidth = (s32)((f32)self->total * LOAD_BAR_FULL_WIDTH / (f32)self->scale);
    s32 loadedWidth = (s32)((f32)barWidth * (f32)(self->total - self->remaining) / (f32)self->total);
    GifWriter writer;
    UsePacketBufferMemory(&writer, ARRAY_COUNT(packet), packet);
    BeginDmaTag(&writer);
    WriteColoredSpritePacket(self->barColor.r, self->barColor.g, self->barColor.b, 255, LOAD_BAR_LEFT,
                             LOAD_BAR_TOP, (f32)(loadedWidth + LOAD_BAR_LEFT_PIXEL),
                             LOAD_BAR_TOP + LOAD_BAR_HEIGHT, &writer);
    Rgba restColor;
    if (self->stalls <= 0) {
        restColor = self->restColor;
    } else if (self->stalls == 1) {
        restColor = self->stalledColor;
    } else {
        restColor = self->longStalledColor;
    }
    WriteColoredSpritePacket(restColor.r, restColor.g, restColor.b, 255, (f32)(loadedWidth + LOAD_BAR_LEFT_PIXEL),
                             LOAD_BAR_TOP, (f32)(barWidth + LOAD_BAR_LEFT_PIXEL), LOAD_BAR_TOP + LOAD_BAR_HEIGHT, &writer);
    EndGifPacket(&writer);
    AddDmaEndTag(&writer);
    CloseDmaTag(&writer);
    DetachPacketBuffer(&writer, NULL, NULL);
    SendPacketToBothBuffers(packet);
}
