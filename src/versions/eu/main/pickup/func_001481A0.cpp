// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's CollectCoin: the same rule as US's (src/main/pickup.cpp), but PAL's counter
// captions are larger, so the coin counter's rate, onDone and doneArg are at 0x57C, 0x584 and
// 0x588 (US 0x26C, 0x274, 0x278).

// The rate as a byte-packed field: the first store to it is unaligned in retail, as in US
// (CaptionBoxView).
struct __attribute__((packed)) PalCounterCaptionPacked {
    u8 pad0[0x57C];
    f32 rate;               // 0x57C
};

void CollectCoin(CoinPickup* coin)
{
    GameProgress* save = g_saveData;
    if (++save->coins >= 100) {
        if (save->luckyCharms < GetMaxLuckyCharms()) {
            g_saveData->coins = 0;
            ((PalCounterCaptionPacked*)&g_coinCountCaption)->rate = 250.0f;
            ((PalCounterCaption*)&g_coinCountCaption)->onDone = (void (*)(void*))AwardLuckyCharm;
            ((PalCounterCaption*)&g_coinCountCaption)->doneArg = coin->world;
            return;
        }
        if (g_saveData->lives < PICKUP_MAX_LIVES) {
            g_saveData->coins = 0;
            ((PalCounterCaption*)&g_coinCountCaption)->rate = 250.0f;
            ((PalCounterCaption*)&g_coinCountCaption)->doneArg = 0;
            ((PalCounterCaption*)&g_coinCountCaption)->onDone = (void (*)(void*))AddLife;
            g_livesCaption.vt->show(&g_livesCaption);
        } else {
            g_saveData->coins = 99;   // held at 99 until a life is free
        }
    }
}
