// SPDX-License-Identifier: CC0-1.0
// PAL: menu fields 0x310 further on, menu 15 joins the closing group, a per-language title string, and two new menus (33, 34); the entry table sits at 0x255538, which the tools cannot pair with US's D_002542D8.
struct Menu_195958_eu {
    u8 pad0[0x570];
    s32 f260;
    s32 f264;
    s32 f268;
    u8 pad1[0x27C - 0x26C];
    s32 f27C;
    s32 f280;
};
struct Sub_195958_eu {
    u8 pad0[0x570];
    s32 f260;
};

extern u8 D_eu_00249050[][32];
extern s32 D_eu_00263710;
extern s32 D_eu_00263624;
extern CardSlot D_eu_00255538[];

void CancelPauseMenuPage(Menu_195958_eu* self);
void SetPauseMenuLayerPage(Menu_195958_eu* self, s32 a, s32 b);
void ExitLevelFromPauseMenu(PauseMenu* self, s32 restart, s32 fadeStyle);
void BuildPauseMenuPage(Menu_195958_eu* self);
void PushStackElement(ElementStack* self, ScreenElement* node);
void SelectLanguage(s32 a);
u8* LookupLevelInfo(s32 a);

void ActivatePauseMenuSelection(Menu_195958_eu* self)
{
    s32 sel = g_pauseMenuPages[self->f260].items ? g_pauseMenuPages[self->f260].items[self->f264] : -1;
    if (sel == 0x11) {
        CancelPauseMenuPage(self);
        return;
    }
    switch (self->f260) {
    case 0:
        switch (sel) {
        case 3:
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
            return;
        case 4: {
            Sub_195958_eu* s = (Sub_195958_eu*)&g_mapScreenList;
            if (s->f260 != 0) {
                SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
                PushStackElement(&g_elementStack, (ScreenElement*)s);
                return;
            }
            StartSoundEffect(0x7B, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            return;
        }
        case 18: {
            s32 v;
            void* s2 = (void*)FindObject42CStateWalker();
            void* s0 = GetActiveSwitchedCollider();
            if (s2 != 0 && s0 != 0 && IsObjectOfKind((BaseObject*)s0, 0x19) != 0) {
                GetStateWalkerCurrentKey((StateWalker*)s2, &v);
                if (v < 0x431) {
                    if (v >= 0x42F) {
                        RecordPathFollowerProgress((PathFollower*)s0);
                        TeleportStateWalker((StateWalker*)s2, 0x42E);
                    }
                }
            }
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
            return;
        }
        case 19:
        case 20:
            ExitLevelFromPauseMenu((PauseMenu*)self, 1, 1);
            return;
        case 21:
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
            BeginLevelExit(1, SCREEN_FADE_STYLE_MAP);
            return;
        case 22:
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
            StartLevelFade((IdentityKey*)D_eu_00249050[D_eu_00263710], -1, SCREEN_FADE_STYLE_MAP);
            return;
        case 9:
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_CONFIRM_QUIT);
            return;
        case 5:
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_OPTIONS);
            return;
        case 23:
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_CONTROLS);
            return;
        }
        return;
    case 23:
        switch (sel) {
        case 6:
            SetMemoryCardDisplayMode(&g_memoryCard, 1);
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NEW_GAME);
            return;
        case 7:
            SetMemoryCardDisplayMode(&g_memoryCard, 1);
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_LOAD_GAME);
            return;
        case 8:
            SetMemoryCardDisplayMode(&g_memoryCard, 1);
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_SAVE_GAME);
            return;
        case 13:
            TogglePadPatternSetting(g_saveData);
            {
                s32 keep;
                keep = self->f264;
                BuildPauseMenuPage(self);
                self->f264 = keep;
            }
            return;
        case 15: {
            GameProgress* g = g_saveData;
            g->u19EC ^= 0x80;
            SilenceVolumeChannel3(g->u19EC & 0x80);
            {
                s32 keep;
                keep = self->f264;
                BuildPauseMenuPage(self);
                self->f264 = keep;
            }
            return;
        }
        case 16: {
            GameProgress* g = g_saveData;
            g->u19EC ^= 0x40;
            ApplySoundOptionFlag(g->u19EC & 0x40);
            {
                s32 keep;
                keep = self->f264;
                BuildPauseMenuPage(self);
                self->f264 = keep;
            }
            return;
        }
        case 14:
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_SCREEN_POSITION);
            return;
        case 23:
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_CONTROLS);
            return;
        }
        return;
    case 27:
        if ((ComputeCompletedGoals() & LEVEL_FLAG_SPRINT) != 0) {
            FadeOutToGoalMovie(LEVEL_FLAG_SPRINT);
            return;
        }
        ExitLevelFromPauseMenu((PauseMenu*)self, 0, 2);
        return;
    case 1:
    case 26:
    case 28:
    case 29:
    case 30:
        ExitLevelFromPauseMenu((PauseMenu*)self, (u32)sel < 1, 1);
        return;
    case 25: {
        s32 a = self->f280;
        self->f280 = 0;
        SetStateWalkerTarget((StateWalker*)a, sel == 0 ? 0x434 : 0x435);
        SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
        return;
    }
    case 2:
        if (sel == 0) {
            MemoryCard* b = &g_memoryCard;
            if (b->f4F44 != 0) {
                self->f27C = 2;
                if ((g_saveData->u19EC & 0x100) == 0) {
                    SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_AUTOSAVE_NOTICE);
                } else {
                    SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_SAVING);
                    StartBackgroundJob(&g_backgroundJob, (void*)SaveGameToMemoryCardSlot, b);
                }
            } else {
                StartPauseMenuExitFade();
            }
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
            return;
        }
        SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
        return;
    case 31:
        switch (sel) {
        case 0x18: {
            g_saveData->u19EC ^= 0x200;
            s32 keep = self->f264;
            BuildPauseMenuPage(self);
            self->f264 = keep;
            return;
        }
        case 0x19: {
            g_saveData->u19EC ^= 0x400;
            s32 keep = self->f264;
            BuildPauseMenuPage(self);
            self->f264 = keep;
            return;
        }
        case 0x1A: {
            g_saveData->u19EC ^= 0x800;
            s32 keep = self->f264;
            BuildPauseMenuPage(self);
            self->f264 = keep;
            return;
        }
        }
        return;
    case 33:
        SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
        if (sel >= 0x22) {
            break;
        }
        if (sel < 0x1B) {
            return;
        }
        SelectLanguage(sel - 0x1B);
        StartLevelFade((IdentityKey*)(LookupLevelInfo(3)), 0x1BE, SCREEN_FADE_STYLE_SLOW);
        return;
    case 34:
        SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
        D_eu_00263624 = 1;
        return;
    case 14:
        if (sel == 0) {
            goto c6030;
        }
        SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_NONE);
        return;
    case 4:
        if (sel == 0) {
            StartBackgroundJob(&g_backgroundJob, (void*)RunMemoryCardFormatJob, &g_memoryCard);
            SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_FORMATTING);
            return;
        }
        goto c5EC0;
    case 7:
        if (sel == 0) {
            StartBackgroundJob(&g_backgroundJob, (void*)CreateMemoryCardSaveFiles, &g_memoryCard);
            SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_CREATING_SAVE_FILE);
            return;
        }
        goto c5EC0;
    case 3:
    case 6:
    case 9:
    case 10:
    case 15:
    case 21:
    case 32:
    c5EC0: {
        s32 v;
        SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_NONE);
        SetMemoryCardDisplayMode(&g_memoryCard, 2);
        v = self->f268;
        if (v == 0xB) {
            goto c5F08;
        }
        if (v < 0xB) {
            return;
        }
        if (v >= 0x12) {
            return;
        }
        if (v < 0x10) {
            return;
        }
    }
    case 24:
    c5F08:
        SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_OPTIONS);
        return;
    case 16: {
        CardSlot* e = &D_eu_00255538[sel];
        if (e->f0C == 0.0f) {
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
            g_memoryCard.f4F44 = e;
            ApplyMemoryCardImage(&g_memoryCard);
            ResumeAtSavedLevel();
            return;
        }
        StartSoundEffect(0x7B, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        return;
    }
    case 17:
        SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
        g_memoryCard.f4F44 = &D_eu_00255538[sel];
        ApplyMemoryCardImage(&g_memoryCard);
        ResumeAtSavedLevel();
        return;
    case 11: {
        CardSlot* e;
        u32 p;
        p = sel * sizeof(CardSlot);
        p += (u32)D_eu_00255538;
        e = (CardSlot*)p;
        g_memoryCard.f4F4C = e;
        if (e->f0C == 0.0f) {
        c6030:
            MemoryCard* b;
            b = &g_memoryCard;
            b->f4F44 = b->f4F4C;
            self->f27C = 0xB;
            if ((g_saveData->u19EC & 0x100) == 0) {
                SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_AUTOSAVE_NOTICE);
            } else {
                SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_SAVING);
                StartBackgroundJob(&g_backgroundJob, (void*)SaveGameToMemoryCardSlot, b);
            }
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
            return;
        }
        SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_CONFIRM_OVERWRITE);
        return;
    }
    case 18:
        if (sel == 0) {
            StartBackgroundJob(&g_backgroundJob, (void*)WriteSelectedMemoryCardSlot, &g_memoryCard);
            SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_ERASING);
            return;
        }
        SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_NONE);
        return;
    case 13:
        SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_NONE);
        return;
    case 20: {
        g_saveData->u19EC |= 0x100;
        s32 v = self->f27C;
        switch (v) {
        case 2:
        case 0xB:
            SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_SAVING);
            break;
        case -1:
            SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_NONE);
            g_cyclingGlyphElement.vt->show(&g_cyclingGlyphElement);
            break;
        }
        StartBackgroundJob(&g_backgroundJob, (void*)SaveGameToMemoryCardSlot, &g_memoryCard);
        return;
    }
    }
}
