// SPDX-License-Identifier: CC0-1.0
// The screen flashes (screen_flash.h): a color over the whole screen that comes, is held and goes.
#include "common.h"
#include "binocucom.h"
#include "element_stack.h"
#include "shapes.h"
#include "world.h"
#include "packet_writer.h"
#include "deferred_request.h"
#include "screen_flash.h"
#include "functions/display.h"
#include "functions/draw_requests.h"
#include "functions/world.h"
#include "functions/object_list.h"
#include "functions/packet_writer.h"
#include "functions/vif_writer.h"
#include "functions/screen_flash.h"
#include "functions/element_stack.h"
#include "functions/game_clock.h"
#include "functions/render_frame.h"
#include "functions/screen_element.h"
#include "gs_display.h"
#include "scalar_math.h"

struct ScreenFillPacket {
    u8 buf[SCREEN_CLEAR_PACKET_QWORDS * 16];
    AlignedRgba color;
};

// The deferred draw of a screen flash: fills the screen with the request's color.
void DrawScreenFill(DeferredRequest* request)
{
    ScreenFillPacket packet;
    packet.color = request->color;
    BuildScreenClearPacket(packet.buf, &packet.color, 0);
    VifWriter* writer = &g_vifPacketWriter;
    BeginDmaTag(writer);
    WriteVifDirect(writer, SCREEN_CLEAR_PACKET_QWORDS, &packet, 0);
    CloseDmaTag(writer);
}

// Steps a screen flash: from its start color to its hold color, held, then on to its end color, where it
// ends. It is not drawn outside play or while the Binocucom is up, though its time runs on with the game's.
void UpdateScreenFlash(ScreenFlash* self)
{
    if (g_elementStack.state != ELEMENT_STACK_PLAY) {
        return;
    }
    s32 binocucomState = g_binocucomScreen.state;
    if (binocucomState == BINOCUCOM_STATE_LOOK) {
        return;
    }
    if (binocucomState == BINOCUCOM_STATE_CONVERSATION) {
        return;
    }
    AlignedRgba blended;
    Rgba from;
    Rgba to;
    f32 elapsed = g_gameClock.time - self->startTime;
    f32 span;
    if (elapsed < self->fadeInTime) {
        from = self->startColor;
        to = self->holdColor;
        span = self->fadeInTime;
    } else {
        elapsed -= self->fadeInTime;
        if (elapsed < self->holdTime) {
            from = self->holdColor;
            to = self->holdColor;
            span = self->holdTime;
        } else {
            elapsed -= self->holdTime;
            if (!(elapsed < self->fadeOutTime)) {
                self->running = 0;
                RemoveFromList(&g_currentWorld->runningScreenFlashes, self);
                return;
            }
            from = self->holdColor;
            to = self->endColor;
            span = self->fadeOutTime;
        }
    }
    f32 blend = elapsed / span;
    for (s32 i = 0; i < 4; i++) {
        blended.channel[i] = (s32)Lerp(blend, from.channel[i], to.channel[i]);
    }
    DeferredRequest request;
    request.depth = -1.0f;
    request.callback = DrawScreenFill;
    request.color = blended;
    switch (self->mode) {
    case SCREEN_FLASH_BACKGROUND:
        request.group = DRAW_GROUP_BACKGROUND;
        break;
    case SCREEN_FLASH_OVERLAY:
        request.group = DRAW_GROUP_OVERLAY;
        break;
    }
    QueueDeferredRequest(&request);
}

// Starts a screen flash that is not running.
void StartScreenFlash(ScreenFlash* self)
{
    if (self->running == 0) {
        self->startTime = g_gameClock.time;
        self->running = 1;
        AppendToList(&g_currentWorld->runningScreenFlashes, self);
    }
}
