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
#include "text_reader.h"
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
extern f32 g_letterboxBlend;

extern "C" f32 Power(f32 x, f32 y);
void SetBestTimeState(SprintCaption* self, s32 newState);
void SetPauseMenuLayerPage(PauseMenu* menu, s32 layer, s32 page);

#define LEVEL_ENTRY_COUNT 33            // the records of g_levelEntries
#define CAPTION_FRAME_FONT 2            // the font the caption's frame is drawn with (as the binocucom's)
#define CAPTION_COLOR 0xDF7F7F7F        // the caption's text colour (A B G R: white at 0xDF alpha)
#define SOUND_SPRINT_START 0x6D         // the sound as the Master Thief Sprint begins
#define LETTERBOX_CAPTION_LIFT 66.40000915527344f // the caption moves up this far times g_letterboxBlend

// The key FindLevelEntry and IsSprintUnlocked take for the level being played: episode and level.
static inline s32 CurrentLevelKey()
{
    return LEVEL_KEY(g_saveData->episodeIndex, g_saveData->levelIndex);
}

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

// The entry of g_levelEntries whose level id is levelKey (CurrentLevelKey), or null.
void* FindLevelEntry(s32 levelKey)
{
    const LevelEntry* entry = g_levelEntries;
    const LevelEntry* end = g_levelEntries + LEVEL_ENTRY_COUNT;
    // The test is written the other way round, as `==` with the step after it compiles one
    // instruction longer.
    do {
        if (levelKey != entry->levelId) {
            entry++;
        } else {
            return (void*)entry;
        }
    } while (entry < end);
    return 0;
}

// The record a level entry keeps at +8 (World::commentaryRecord points to it; UpdateBestTimeState streams it):
// its two words at +4 and +0x1C differ while there is commentary to play.
struct CommentaryRecord {
    u8 pad0[4];
    s32 word04;             // 0x04
    u8 pad1[0x1C - 8];
    s32 word1C;             // 0x1C
    static s32 differs(CommentaryRecord* record)
    {
        if (record == 0) return 0;
        return record->word04 != record->word1C;
    }
};

// Sets up the sprint caption as the level starts: the level entry's sprint time, commentary and
// credits (where the world has none), the frame font, the scale 0.6 and the colour; the sprint is
// AVAILABLE once unlocked, and once the level's sprint is beaten the caption prompts for the bonus
// commentary while there is some to play.
void InitCommentaryPromptElement(SprintCaption* self)
{
    const LevelEntry* entry;

    SetupScreenElementText(self);
    // The level's entry supplies the sprint time, the commentary and the credits when the world
    // has none of its own.
    entry = (const LevelEntry*)FindLevelEntry(CurrentLevelKey());
    if (entry) {
        if (entry->timerDuration != 0.0f) {
            g_currentWorld->timerDuration = entry->timerDuration;
        }
        if (!CommentaryRecord::differs((CommentaryRecord*)g_currentWorld->commentaryRecord)) {
            g_currentWorld->commentaryRecord = (CommentaryRecord*)entry->record;
        }
        if (g_currentWorld->creditsText == 0 || !GetStringLength((const char*)g_currentWorld->creditsText)) {
            g_currentWorld->creditsText = (void*)entry->credits;
        }
    }
    if (IsFontLoaded(CAPTION_FRAME_FONT)) {
        self->frame = &g_commentaryFrameStyle;
        self->frame->font = GetFontById(CAPTION_FRAME_FONT);
    }
    SetScreenElementScale(self, 0.6f);
    // retail needs the alias flags of the address (docs/toolchain/alias-classes.md)
    *&self->color = CAPTION_COLOR;
    // The sprint is on offer once unlocked; a level whose sprint is beaten prompts for its
    // commentary while some is left.
    if (IsSprintUnlocked(g_currentWorld, CurrentLevelKey())) {
        SetBestTimeState(self, SPRINT_CAPTION_STATE_AVAILABLE);
    } else {
        SetBestTimeState(self, SPRINT_CAPTION_STATE_OFF);
    }
    if (g_currentLevel->bits & LEVEL_FLAG_SPRINT) {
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

// The per-frame update of the caption element: slides it; while the commentary prompt is up, L1
// starts the commentary's locked stream voice and shows the credits (or five seconds into the
// level the prompt goes away); during the sprint it follows the timer, finishing the run when the
// timer stops and showing the timer and the best time when the menus and fade are clear.
void UpdateBestTimeState(SprintCaption* self)
{
    UpdateScreenElementSlide(self);
    switch (self->state) {
    // Off and available: L1 starts the bonus commentary and shows the level's credits; the prompt
    // goes away after five seconds of play.
    case SPRINT_CAPTION_STATE_OFF:
    case SPRINT_CAPTION_STATE_AVAILABLE:
    {
        if (self->pressed == 0) {
            break;
        }
        if (g_padRecord.flags & PAD_BUTTON_L1) {
            ClearPadPressedBits(&g_padRecord, PAD_BUTTON_L1);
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
        break;
    }
    // Running: the timer counts down; when it stops the run is over. The best time shows while
    // the run is still ahead of it.
    case SPRINT_CAPTION_STATE_RUNNING:
    {
        TimerElement* timer = &g_timerElement;
        s32 visible;
        if (timer->state == 0) {
            SetBestTimeState(self, SPRINT_CAPTION_STATE_FINISHED);
            return;
        }
        SetTimerRate(timer, -Power(2.0f, (f32)g_timerRateExponent));
        visible = AreMenusAndFadeClear();
        if (visible) {
            timer->vt->show(timer);
        } else {
            timer->vt->hide(timer);
        }
        if (g_currentLevel->flags & LEVEL_FLAG_SPRINT) {
            s32 showBest = 0;
            if (visible && D_002701C4 == 0 && g_currentLevel->sprintBestTimeLeft < g_timerElement.time) {
                showBest = 1;
            }
            if (showBest) {
                g_timerCaption.vt->show(&g_timerCaption);
            } else {
                g_timerCaption.vt->hide(&g_timerCaption);
            }
        }
        break;
    }
    }
}

// Changes the state of the sprint caption (SprintCaptionState). Starting the sprint plays a sound
// and starts the timer counting down from the level's time, with the best time as the caption (or
// a start message if none); finishing it compares the time left with the best, records a new best
// (starting a save) and opens the pause menu page for the outcome.
void SetBestTimeState(SprintCaption* self, s32 newState)
{
    if (self->state == newState) {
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
    switch (newState) {
    // Running: no charms, the countdown starts, and the caption shows the best time (tenths under
    // a second) or the start message.
    case SPRINT_CAPTION_STATE_RUNNING: {
        StartSoundEffect(SOUND_SPRINT_START, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        SetLuckyCharms(0);
        PopActiveSequenceElement(g_currentWorld);
        StartTimer(&g_timerElement, g_currentWorld->timerDuration + 0.99f);
        SetTimerRate(&g_timerElement, -Power(2.0f, (f32)g_timerRateExponent));
        SetTimerLimit(&g_timerElement, 0.0f, 0);
        StartTimerCounting(&g_timerElement);
        LevelRecord* level = g_currentLevel;
        if (level->flags & LEVEL_FLAG_SPRINT) {
            f32 bestTimeLeft = level->sprintBestTimeLeft;
            if (bestTimeLeft < 1.0f) {
                FormatToString((char*)&g_bestTimeText, "Best time: &10.%d", (s32)(bestTimeLeft * 10.0f));
            } else {
                s32 wholeSeconds = (s32)bestTimeLeft;
                s32 minutes = wholeSeconds / 60;
                s32 seconds = wholeSeconds % 60;
                FormatToString((char*)&g_bestTimeText, "Best time: &1%d:%02d", minutes, seconds);
            }
            SetScreenElementHoldTime(self, 0.0f);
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
        TimerElement* timer = &g_timerElement;
        s32 page;
        f32 timeLeft = timer->time;
        if (0.0f < timeLeft) {
            LevelRecord* level = g_currentLevel;
            if (level->flags & LEVEL_FLAG_SPRINT) {
                if (level->sprintBestTimeLeft < timeLeft) {
                    level->sprintBestTimeLeft = timeLeft;
                    page = PAUSE_MENU_PAGE_SPRINT_NEW_BEST;
                    StartMemoryCardSave(&g_memoryCard);
                } else {
                    page = PAUSE_MENU_PAGE_SPRINT_NOT_BEST;
                }
            } else {
                page = PAUSE_MENU_PAGE_SPRINT_BEATEN;
                level->flags |= LEVEL_FLAG_SPRINT;
                level->sprintBestTimeLeft = timer->time;
                g_currentEpisode->sprintsBeaten++;
                if (ComputeCompletedGoals() & LEVEL_FLAG_SPRINT) {
                    UnlockGoalRewards(LEVEL_FLAG_SPRINT);
                    StartMemoryCardSave(&g_memoryCard);
                }
            }
        } else {
            page = PAUSE_MENU_PAGE_SPRINT_TIME_EXPIRED;
            if (g_currentLevel->flags & LEVEL_FLAG_SPRINT) {
                page = PAUSE_MENU_PAGE_SPRINT_NOT_BEST;
            }
        }
        SetPauseMenuLayerPage(&g_pauseMenuElement, 0, page);
        break;
    }
    }
    self->state = newState;
    self->stateSince = *self->clock;
    if (newState == SPRINT_CAPTION_STATE_RUNNING) {
        RemoveLuckyCharmPickups(g_currentWorld);
    }
    self->active = (self->state != SPRINT_CAPTION_STATE_OFF);
}

// Draws a frame style's box through its font's drawBox method, when the style has a font.
struct FrameFont {
    static void Draw(FrameStyle* style, LayoutBuilder* layout, void* packet)
    {
        if (style->font != 0) {
            const FontVt* vt = style->font->vt;
            // the class's this-adjustment from its vtable, not a field
            vt->drawBox((Font*)((u8*)style->font + vt->adj9), style, layout, packet);
        }
    }
};

// Scales the alpha (the top byte) of an A B G R colour by blend.
static inline void FadeAlpha(void* color, f32 blend)
{
    u8* alpha = (u8*)color + 3;
    *alpha = (u8)((f32)*alpha * blend);
}

// The caption's draw: with a text set, scales the font, fades the text colour and the frame's by
// the slide's blend, draws the frame box at the shown position (lifted while the letterbox shows)
// and the text in it from its top left corner.
void DrawFramedText(SprintCaption* self)
{
    S32P color;
    LayoutBuilder layout;
    S32P savedColor;
    TextReader reader;

    if (self->text[0] != 0) {
        PushFontScale(self->font, self->scale, self->scale);
        color = self->colorWord;
        FadeAlpha(&color, self->blend);
        // The size and the faded colour are read before the position is set, and the colour is
        // passed from savedColor: setting size and colour straight from self and color compiles
        // to other code.
        f32 width = self->w;
        f32 height = self->h;
        s32 fadedColor = color.v;
        layout.Pos(self->shownX, self->shownY - g_letterboxBlend * LETTERBOX_CAPTION_LIFT);
        layout.Size(width, height);
        savedColor.v = fadedColor;
        layout.Color(&savedColor.v);
        layout.SetHorizontalAlign(TEXT_ALIGN_START);
        layout.SetVerticalAlign(TEXT_ALIGN_START);

        // The frame is drawn with its alpha faded too, then given its own colour back.
        FrameStyle* frame = self->frame;
        if (frame != 0) {
            savedColor = *(S32P*)&frame->color;
            FadeAlpha(&frame->color, self->blend);
            FrameFont::Draw(self->frame, &layout, &g_gsPacketWriter);
            *(S32P*)&self->frame->color = savedColor;
        }
        InitTextReader(&reader, &self->text[0], self->font);
        DrawAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}

LINKER_REMNANT(func_001E0820);

// Ends the Master Thief Sprint run: the caption goes to SPRINT_CAPTION_STATE_FINISHED.
void FinishBestTimeRun(void* self)
{
    SetBestTimeState((SprintCaption*)self, SPRINT_CAPTION_STATE_FINISHED);
}

// The style above is built by the static initialiser GCC writes here (ConstructBestTimeTextStyle), and its
// _GLOBAL_$I$ (ConstructBestTimeTextStyleAtStartup) follows the 12 bytes the linker left of a function this file wrote
// out after it (tools/compile.py moves the block there).
LINKER_REMNANT_AFTER_INIT(func_001E08C8);
