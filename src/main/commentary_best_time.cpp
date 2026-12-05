// SPDX-License-Identifier: CC0-1.0
// The bonus commentary and the Master Thief Sprint's best time, as the level's screen element
// shows them. Its .rodata opens with the names the commentary table (g_levelEntries, read only by
// FindLevelEntry here) points to; its .data is the style its static initialiser builds and the
// buffer the best time is written into.
#include "common.h"
#include "game_clock.h"
#include "pause_menu_page.h"
#include "asm_func.h"
#include "switched_collider.h"
#include "state_trigger.h"
#include "world.h"
#include "screen_element.h"
#include "font.h"
#include "globals.h"
#include "game_progress.h"
#include "level_entry.h"
#include "pad_record.h"
#include "memory_card.h"
#include "layout_builder.h"
#include "font_frame.h"
#include "functions/game_progress.h"
#include "functions/memory_card.h"
#include "functions/pad_input.h"
#include "functions/screen_element.h"
#include "functions/sound_system.h"
#include "functions/pickup.h"
#include "functions/text_format.h"
#include "functions/warp_menu.h"
#include "functions/world.h"
#include "functions/font.h"

// The buffer the best time is written into.
struct BestTimeTextBuffer { char c[0x40]; };

extern s32 D_002701C4;
extern s32 g_timerRateExponent;
extern f32 D_0027240C;

extern "C" f32 Power(f32 x, f32 y);
void SetBestTimeState(SprintCaption* self, s32 n);
void SetPauseMenuLayerPage(PauseMenu* y, s32 a, s32 b);

extern const char g_levelCredits0100[24] = "Nate Fox\nHokyo Lim";
extern const char g_levelCredits0102[32] = "Rob McDaniel\nSuzanne Kaufmann";
extern const char g_levelCredits0103[80] = "Rob McDaniel\nDev Madan\nAugie Pagan\nKarin Yamagiwa\nHokyo Lim\nSuzanne Kaufmann";
extern const char g_levelCredits0104[40] = "Bruce Oberg\nRob McDaniel\nHokyo Lim";
extern const char g_levelCredits0105[32] = "Rob McDaniel\nChris Heidorn";
extern const char g_levelCredits0106[32] = "Brian Fleming\nChris Bentzel";
extern const char g_levelCredits0107[40] = "Brian Fleming\nDJ Stiner\nRob McDaniel";
extern const char g_levelCredits0200[40] = "Brian Fleming\nNate Fox\nTravis Kotzesbue";
extern const char g_levelCredits0202[32] = "Bruce Oberg\nNate Fox\nMatt Olsen";
extern const char g_levelCredits0204[40] = "Chris Zimmerman\nMatt Olsen\nBruce Oberg";
extern const char g_levelCredits0205[24] = "Nate Fox\nChris Bentzel";
extern const char g_levelCredits0207[32] = "Rob McDaniel\nBrian Fleming";
extern const char g_levelCredits0300[40] = "Nate Fox\nMatt Olsen\nAndrew Woods";
extern const char g_levelCredits0302[40] = "Nate Fox\nBrian Fleming\nReid Johnson";
extern const char g_levelCredits0303[48] = "Suzanne Kaufmann\nKelle DeForrest\nRob McDaniel";
extern const char g_levelCredits0304[32] = "Chris Bentzel\nKelle DeForrest";
extern const char g_levelCredits0305[64] = "Rob McDaniel\nSuzanne Kaufmann\nAndrew Woods\nKarin Yamagiwa";
extern const char g_levelCredits0306[40] = "Nate Fox\nMatthew Morgaine\nChris Heidorn";
extern const char g_levelCredits0307[40] = "Bruce Oberg\nGary Burd\nChris Bentzel";
extern const char g_levelCredits0400[24] = "Nate Fox\nMatt Olsen";
extern const char g_levelCredits0402[32] = "Rob McDaniel\nDarrell Plank";
extern const char g_levelCredits0403[24] = "Nate Fox\nAndrew Woods";
extern const char g_levelCredits0404[40] = "Chris Bentzel\nIan Stout\nKelle DeForrest";
extern const char g_levelCredits0405[32] = "Chris Bentzel\nRob McDaniel";
extern const char g_levelCredits0406[40] = "Rob McDaniel\nAugie Pagan\nAndrew Woods";
extern const char g_levelCredits0407[40] = "Matthew Morgaine\nChris Zimmerman";
extern const char g_levelCredits0502[32] = "Nate Fox\nChris Zimmerman";
extern const char g_levelCredits0503[32] = "Nate Fox\nMatthew Morgaine";
extern const char g_levelCredits0504[48] = "Matthew Morgaine\nMatt Olsen\nChris Bentzel";
extern const char g_levelCredits0505[32] = "Suzanne Kaufmann\nChris Bentzel";
extern const char g_levelCredits0506[40] = "Rob McDaniel\nDev Madan\nTravis Kotzesbue";

// The frame style the sprint caption draws its box with.
BuiltFrameStyle g_commentaryFrameStyle(FRAME_LINE_SINGLE, 2, 1, 0.3f);

BestTimeTextBuffer g_bestTimeText = {};

// The entry of the table of 33 level entries whose level id is key, or null.
void* FindLevelEntry(s32 key)
{
    const LevelEntry* p = g_levelEntries;
    const LevelEntry* end = g_levelEntries + 33;
    do {
        if (key != p->levelId) {
            p++;
        } else {
            return (void*)p;
        }
    } while (p < end);
    return 0;
}

// The record a level entry keeps at +8 (World::commentaryRecord points to it; UpdateBestTimeState streams it):
// its two words at +4 and +0x1C differ while there is commentary to play.
struct CommentaryRecord { u8 pad0[4]; s32 a; u8 pad1[0x1C - 8]; s32 b; static s32 differs(CommentaryRecord* r) { if (r == 0) return 0; return r->a != r->b; } };

// Sets up the commentary prompt element: its text, the level entry's timer length, commentary
// record and credits (where the world has none), the frame font and the scale 0.6; it starts in
// state 1 when the entry's requirement is met, else 0, and when the entry has its bit set and the
// commentary differs, it shows the prompt text and notes that a press is awaited.
void InitCommentaryPromptElement(SprintCaption* self)
{
    const LevelEntry* e;

    SetupScreenElementText(self);
    // The level's entry supplies the sprint time, the commentary and the credits when the world
    // has none of its own.
    e = (const LevelEntry*)FindLevelEntry((g_saveData->episodeIndex << 8) | g_saveData->levelIndex);
    if (e) {
        if (e->timerDuration != 0.0f) {
            g_currentWorld->timerDuration = e->timerDuration;
        }
        if (!CommentaryRecord::differs((CommentaryRecord*)g_currentWorld->commentaryRecord)) {
            g_currentWorld->commentaryRecord = (CommentaryRecord*)e->record;
        }
        if (g_currentWorld->creditsText == 0 || !GetStringLength((const char*)g_currentWorld->creditsText)) {
            g_currentWorld->creditsText = (void*)e->credits;
        }
    }
    if (IsFontLoaded(2)) {
        self->frame = &g_commentaryFrameStyle;
        self->frame->font = GetFontById(2);
    }
    SetScreenElementScale(self, 0.6f);
    // retail needs the alias flags of the address (docs/toolchain/alias-classes.md)
    *&self->color = 0xDF7F7F7F;
    // The sprint is on offer once unlocked; a level with bit 8 (its sprint beaten [inference])
    // prompts for its commentary while some is left.
    if (IsSprintUnlocked(g_currentWorld, (g_saveData->episodeIndex << 8) | g_saveData->levelIndex)) {
        SetBestTimeState(self, SPRINT_CAPTION_STATE_AVAILABLE);
    } else {
        SetBestTimeState(self, SPRINT_CAPTION_STATE_OFF);
    }
    if (g_currentLevel->bits & 8) {
        if (CommentaryRecord::differs((CommentaryRecord*)g_currentWorld->commentaryRecord)) {
            self->vt->setText(self, "Press &2L&. for Bonus Commentary");
            SetScreenElementHoldTime(self, 5.0f);
            self->vt->show(self);
            self->pressed = 1;
        } else {
            self->pressed = 0;
        }
    } else {
        self->pressed = 0;
    }
    self->f270 = 0;
}

// The per-frame update of the caption element: slides it, and in states 0 and 1 handles a pending
// prompt (a press of the pad bit 4 starts the commentary's locked stream voice and shows the
// credits text, or after five seconds the prompt is hidden); in state 2 follows the timer, moving
// to state 3 when it stops and showing the best-time caption when the menus and fade are clear.
void UpdateBestTimeState(SprintCaption* self)
{
    UpdateScreenElementSlide(self);
    switch (self->state) {
    // Off and available: L1 starts the bonus commentary and shows the level's credits; the prompt
    // goes away after five seconds of play.
    case SPRINT_CAPTION_STATE_OFF:
    case SPRINT_CAPTION_STATE_AVAILABLE:
    {
        if (self->pressed != 0) {
        if (g_padRecord.flags & 4) {
            ClearPadPressedBits(&g_padRecord, 4);
            StartLockedStreamVoice((KeyRecord*)g_currentWorld->commentaryRecord);
            if (g_currentWorld->creditsText != 0) {
                SetScreenElementHoldTime(self, 15.0f);
                self->vt->setText(self, (const char*)g_currentWorld->creditsText);
            } else {
                self->vt->hide(self);
            }
            self->pressed = 0;
        } else if (g_gameTime >= 5.0f) {
            self->vt->hide(self);
            self->pressed = 0;
        }
        }
    break;
    }
    // Running: the timer counts down; when it stops the run is over. The best time shows while
    // the run is still ahead of it.
    case SPRINT_CAPTION_STATE_RUNNING:
    {
        TimerElement* o = &g_timerElement;
        s32 r;
        if (o->state == 0) {
            SetBestTimeState(self, SPRINT_CAPTION_STATE_FINISHED);
            return;
        }
        SetTimerRate(o, -Power(2.0f, (f32)g_timerRateExponent));
        r = AreMenusAndFadeClear();
        if (r) o->vt->show(o); else o->vt->hide(o);
        if (g_currentLevel->flags & 8) {
            s32 b = 0;
            if (r && D_002701C4 == 0 && g_currentLevel->sprintBestTimeLeft < g_timerElement.time) b = 1;
            if (b) g_timerCaption.vt->show(&g_timerCaption); else g_timerCaption.vt->hide(&g_timerCaption);
        }
    }
    break;
    }
}

// Changes the state of the timer's caption element (0 off, 1 prompt, 2 timer running, 3 finished).
// Entering 2 plays a sound and starts the timer counting down from the level's time, with the best
// time as the caption (or a start message if none); entering 3 compares the time left with the
// best, records a new best (starting a save) and sets the pause menu page for the outcome.
void SetBestTimeState(SprintCaption* self, s32 n)
{
    if (self->state == n) {
        return;
    }
    // Leaving the old state.
    switch (self->state) {
    case SPRINT_CAPTION_STATE_AVAILABLE:
        if (self->pressed != 0) {
            self->vt->hide(self);
            self->pressed = 0;
        }
        break;
    case SPRINT_CAPTION_STATE_RUNNING:
        StopTimer(&g_timerElement);
        g_timerElement.vt->hide(&g_timerElement);
        self->vt->hide(self);
        break;
    }
    // Entering the new one.
    switch (n) {
    // Running: no charms, the countdown starts, and the caption shows the best time (tenths under
    // a second) or the start message.
    case SPRINT_CAPTION_STATE_RUNNING: {
        f32 zero = 0.0f;
        f32 one = 1.0f;
        StartSoundEffect(0x6D, 0, 0, 0, 3000.0f, 300.0f, one, zero, zero, 0, 0);
        SetLuckyCharms(0);
        PopActiveSequenceElement(g_currentWorld);
        StartTimer(&g_timerElement, g_currentWorld->timerDuration + 0.99f);
        SetTimerRate(&g_timerElement, -Power(2.0f, (f32)g_timerRateExponent));
        SetTimerLimit(&g_timerElement, zero, 0);
        StartTimerCounting(&g_timerElement);
        LevelRecord* cam = g_currentLevel;
        if (cam->flags & 8) {
            f32 t = cam->sprintBestTimeLeft;
            if (t < one) {
                FormatToString((char*)&g_bestTimeText, "Best time: &10.%d", (s32)(t * 10.0f));
            } else {
                s32 s = (s32)t;
                s32 minutes = s / 60;
                s32 seconds = s % 60;
                FormatToString((char*)&g_bestTimeText, "Best time: &1%d:%02d", minutes, seconds);
            }
            SetScreenElementHoldTime(self, zero);
            self->vt->setText(self, g_bestTimeText.c);
        } else {
            SetScreenElementHoldTime(self, 5.0f);
            self->vt->setText(self, "Beginning Master Thief Sprint!");
        }
        self->vt->show(self);
        break;
    }
    // Finished: time left beats the sprint (first time: count it, maybe unlock the reward),
    // a better time is kept and saved; no time left is a fail. The pause menu tells the outcome.
    case SPRINT_CAPTION_STATE_FINISHED: {
        TimerElement* o = &g_timerElement;
        s32 id;
        f32 t = o->time;
        if (0.0f < t) {
            LevelRecord* cam = g_currentLevel;
            if (cam->flags & 8) {
                if (cam->sprintBestTimeLeft < t) {
                    cam->sprintBestTimeLeft = t;
                    id = PAUSE_MENU_PAGE_SPRINT_NEW_BEST;
                    StartMemoryCardSave(&g_memoryCard);
                } else {
                    id = PAUSE_MENU_PAGE_SPRINT_NOT_BEST;
                }
            } else {
                id = PAUSE_MENU_PAGE_SPRINT_BEATEN;
                cam->flags |= 8;
                cam->sprintBestTimeLeft = o->time;
                g_currentEpisode->sprintsBeaten = g_currentEpisode->sprintsBeaten + 1;
                if (ComputeCompletedGoals() & LEVEL_FLAG_SPRINT) {
                    UnlockGoalRewards(LEVEL_FLAG_SPRINT);
                    StartMemoryCardSave(&g_memoryCard);
                }
            }
        } else {
            id = PAUSE_MENU_PAGE_SPRINT_TIME_EXPIRED;
            if (g_currentLevel->flags & 8) {
                id = PAUSE_MENU_PAGE_SPRINT_NOT_BEST;
            }
        }
        SetPauseMenuLayerPage(&g_pauseMenuElement, 0, id);
        break;
    }
    }
    self->state = n;
    self->stateSince = *self->clock;
    if (n == SPRINT_CAPTION_STATE_RUNNING) {
        RemoveLuckyCharmPickups(g_currentWorld);
    }
    self->active = (self->state != SPRINT_CAPTION_STATE_OFF);
}

// Draws a frame style's box through its font's drawBox method, when the style has a font.
struct FrameFont {
    static void Draw(FrameStyle* h, LayoutBuilder* out, void* tbl)
    {
        if (h->font != 0) {
            const FontVt* vt = h->font->vt;
            // the class's this-adjustment from its vtable, not a field
            vt->drawBox((Font*)((u8*)h->font + vt->adj9), h, out, tbl);
        }
    }
};

// Draws the element's text in its frame: with a text set, scales the font, fades the colour and the
// frame's by blend, draws the frame font box at the shown position (the vertical offset applied)
// and the text aligned in it.
void DrawFramedText(SprintCaption* self)
{
    S32P color;
    LayoutBuilder out;
    S32P slot;
    u8 loc[0xB0];

    if (self->text[0] != 0) {
        PushFontScale(self->font, self->scale, self->scale);
        color = self->colorWord;
        ((u8*)&color)[3] = (u8)((f32)((u8*)&color)[3] * self->blend);
        f32 p = self->w;
        f32 q = self->h;
        s32 held = color.v;
        out.Pos(self->shownX, self->shownY - D_0027240C * 66.40000915527344f);
        out.Size(p, q);
        slot.v = held;
        out.Color(&slot.v);
        out.SetHorizontalAlign(TEXT_ALIGN_START);
        out.SetVerticalAlign(TEXT_ALIGN_START);

        FrameStyle* h = self->frame;
        if (h != 0) {
            slot = *(S32P*)&h->color;
            ((u8*)&h->color)[3] = (u8)((f32)((u8*)&h->color)[3] * self->blend);
            FrameFont::Draw(self->frame, &out, &g_gsPacketWriter);
            *(S32P*)&self->frame->color = slot;
        }
        InitTextReader((TextReader*)loc, &self->text[0], self->font);
        DrawAlignedText((TextReader*)loc, &out, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}

LINKER_REMNANT(func_001E0820);

// Sets the best time display to state 3.
void FinishBestTimeRun(void* self)
{
    SetBestTimeState((SprintCaption*)self, 3);
}

// The style above is built by the static initialiser GCC writes here (ConstructBestTimeTextStyle), and its
// _GLOBAL_$I$ (ConstructBestTimeTextStyleAtStartup) follows the 12 bytes the linker left of a function this file wrote
// out after it (tools/compile.py moves the block there).
LINKER_REMNANT_AFTER_INIT(func_001E08C8);
