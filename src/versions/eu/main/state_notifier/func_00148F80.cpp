// SPDX-License-Identifier: CC0-1.0
// PAL's CollectExtraLife: the same as US's (src/main/state_notifier.cpp), but PAL's counter
// captions are larger, so the lives counter's rate, onDone and doneArg are at 0x57C, 0x584 and
// 0x588 (US 0x26C, 0x274, 0x278).
struct Obj_148F80_eu {
    const ScreenElementMethods* vt;
    u8 pad004[0x57C - 0x004];
    f32 rate;
    s32 f270;
    s32 onDone;
    s32 doneArg;
};

void CollectExtraLife(CountdownNotifier* pickup)
{
    Obj_148F80_eu* caption = (Obj_148F80_eu*)&g_livesCaption;
    caption->vt->show((ScreenElement*)caption);
    GameProgress* save = g_saveData;
    if (save->lives < 99) {
        save->lives = save->lives + 1;
        caption->rate = 250.0f;
        caption->onDone = 0;
        caption->doneArg = 0;
    } else {
        save->lives = 99;
    }
}
