// SPDX-License-Identifier: CC0-1.0
// PAL's CollectCoin: the same rule as US's (src/main/state_notifier.cpp), but PAL's counter
// captions are larger, so the coin counter's rate, onDone and doneArg are at 0x57C, 0x584 and
// 0x588 (US 0x26C, 0x274, 0x278).
struct Sys_1481A0_eu {
    u8 pad0[0x57C];
    f32 rate;
    u8 pad1[0x4];
    void (*onDone)(void);
    void* doneArg;
};

// The rate as a byte-packed field: the first store to it is unaligned in retail, as in US.
struct __attribute__((packed)) PSys_1481A0_eu {
    u8 pad0[0x57C];
    f32 rate;
};

void CollectCoin(TimeRangeNotifier* coin)
{
    GameProgress* save = g_saveData;
    if (++save->coins >= 100) {
        if (save->luckyCharms < GetSpareCountLimit()) {
            g_saveData->coins = 0;
            ((PSys_1481A0_eu*)&g_coinCountCaption)->rate = 250.0f;
            ((Sys_1481A0_eu*)&g_coinCountCaption)->onDone = (void (*)(void))PlaceSpareSoundNotifier;
            ((Sys_1481A0_eu*)&g_coinCountCaption)->doneArg = coin->world;
            return;
        }
        if (g_saveData->lives < 99) {
            g_saveData->coins = 0;
            ((Sys_1481A0_eu*)&g_coinCountCaption)->rate = 250.0f;
            ((Sys_1481A0_eu*)&g_coinCountCaption)->doneArg = 0;
            ((Sys_1481A0_eu*)&g_coinCountCaption)->onDone = AddReserveUnit;
            g_livesCaption.vt->show(&g_livesCaption);
        } else {
            g_saveData->coins = 99;
        }
    }
}
