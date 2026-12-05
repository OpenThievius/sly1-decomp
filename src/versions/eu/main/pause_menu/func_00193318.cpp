// SPDX-License-Identifier: CC0-1.0
// PAL: the loading bar (DrawLoadProgressBar) at PAL's own screen row and row scale (54/59); the
// part loaded in the bar colour, the rest in the colour of the current stall count.
#define PAL_LOAD_BAR_ROW 471.037048f        // the bar's row before the row scale
#define PAL_LOAD_BAR_ROW_SCALE 0.915254235f // PAL's row scale
#define PAL_LOAD_BAR_HEIGHT 5.49152565f     // 6 rows at that scale
#define PAL_LOAD_BAR_TOP (TruncateFloat(PAL_LOAD_BAR_ROW) * PAL_LOAD_BAR_ROW_SCALE)
void DrawLoadProgressBar(LoadProgress* progress)
{
    BarPacket packet;
    s32 barWidth;
    s32 loadedWidth;
    BarColor restColor;

    // The whole bar's width (310 pixels for the first count) and the loaded part's.
    barWidth = (s32)((f32)progress->total * LOAD_BAR_FULL_WIDTH / (f32)progress->scale);
    loadedWidth = (s32)((f32)barWidth * (f32)(progress->total - progress->current) / (f32)progress->total);
    InitGifPacket(&packet.f);
    UsePacketBufferMemory(&packet.f, 0x40, &packet);
    BeginDmaTag(&packet.f);
    // The loaded part, from the left edge.
    WriteColoredSpritePacket(progress->barColor.r, progress->barColor.g, progress->barColor.b, 255, LOAD_BAR_LEFT,
                             PAL_LOAD_BAR_TOP, (f32)(loadedWidth + LOAD_BAR_LEFT_PIXEL), PAL_LOAD_BAR_TOP + PAL_LOAD_BAR_HEIGHT, &packet.f);
    // The part still to load turns from color0 to color1 to color2 while the count stalls.
    if (progress->stalls <= 0) {
        restColor = progress->color0;
    } else if (progress->stalls == 1) {
        restColor = progress->color1;
    } else {
        restColor = progress->color2;
    }
    WriteColoredSpritePacket(restColor.r, restColor.g, restColor.b, 255, (f32)(loadedWidth + LOAD_BAR_LEFT_PIXEL),
                             PAL_LOAD_BAR_TOP, (f32)(barWidth + LOAD_BAR_LEFT_PIXEL), PAL_LOAD_BAR_TOP + PAL_LOAD_BAR_HEIGHT, &packet.f);
    EndGifPacket(&packet.f);
    AddDmaEndTag(&packet.f);
    CloseDmaTag(&packet.f);
    DetachPacketBuffer(&packet.f, 0, 0);
    SendPacketToBothBuffers(&packet);
}
