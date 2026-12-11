// SPDX-License-Identifier: CC0-1.0
// The file from 0x1DFE80 to 0x1E08F8 (its .rodata from 0x24DCB0, its .data from 0x2758E0): the
// bonus commentary and the Master Thief Sprint, as the sprint caption (g_sprintCaption, above the
// timer) shows them. Its .rodata opens with the names the commentary table (g_levelEntries, read
// only by FindLevelEntry here) points to; its .data is the style its static initializer builds and
// the buffer the best time is written into.
//
// As a level starts (InitSprintCaption) its LevelEntry gives the sprint's time, the commentary's
// voice and the credits. A level whose sprint is beaten prompts "Press L for Bonus Commentary" for
// five seconds; L1 plays the commentary and shows the level's credits. Collecting the sprint's
// hourglass starts the sprint (SetSprintCaptionState, RUNNING): the charms are taken away and the
// timer counts down from the level's time, the caption showing the best time. Reaching a finishing
// exit or the timer's end finishes it (FINISHED): with time left, a first win counts the sprint
// (PAUSE_MENU_PAGE_SPRINT_BEATEN) and a better time is kept and saved (SPRINT_NEW_BEST, else
// SPRINT_NOT_BEST); no time left opens TIME EXPIRED (NOT_BEST once the sprint was beaten
// before). On TIME EXPIRED, NEW_BEST and NOT_BEST, Yes restarts the level and No leaves it;
// SPRINT_BEATEN offers only Continue, which leaves to the map, or plays the goal movie once every
// sprint is beaten (ActivatePauseMenuSelection).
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
#include "functions/element_stack.h"
#include "functions/world.h"
#include "functions/font.h"
#ifdef VERSION_EU
#include "pal_text_reader.h"
#include "pal_text.h"
#endif

// The buffer the best time is written into.
struct BestTimeTextBuffer { char c[0x40]; };

extern s32 g_pauseMenuOpen;
extern s32 g_timerRateExponent;
extern f32 g_letterboxBlend;

extern "C" f32 Power(f32 x, f32 y);
void SetSprintCaptionState(SprintCaption* self, s32 newState);
void SetPauseMenuLayerPage(PauseMenu* menu, s32 layer, s32 page);

#define LEVEL_ENTRY_COUNT 33                    // the records of g_levelEntries
#define CAPTION_FRAME_FONT FONT_ID_COUNTER      // the font the caption's frame is drawn with (as the binocucom's)
#define CAPTION_COLOR 0xDF7F7F7F                // the caption's text color (A B G R: white at 0xDF alpha)
#define SOUND_SPRINT_START 0x6D                 // the sound as the Master Thief Sprint begins
// The caption moves up this far times g_letterboxBlend (the letterbox's height at full blend).
#ifdef VERSION_EU
#define LETTERBOX_CAPTION_LIFT 54.305084228515625f
#else
#define LETTERBOX_CAPTION_LIFT 66.40000915527344f
#endif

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
BuiltFrameStyle g_sprintCaptionStyle(FRAME_LINE_SINGLE, 2, 1, 0.3f);

#ifndef VERSION_EU
BestTimeTextBuffer g_bestTimeText = {};
#else
// PAL only: the empty text GetTextTableEntry (func_eu_001DDAB0), GetLevelName and GetMovieTitle
// return. PAL formats the best time on SetSprintCaptionState's stack and has no buffer here.
char g_emptyText[8] = "";
#endif

// The entry of g_levelEntries whose level id is levelKey (CurrentLevelKey), or null.
void* FindLevelEntry(s32 levelKey)
{
    const LevelEntry* entry = g_levelEntries;
    const LevelEntry* end = g_levelEntries + LEVEL_ENTRY_COUNT;
    do {
        if (levelKey != entry->levelId) {
            entry++;
        } else {
            return (void*)entry;
        }
    } while (entry < end);
    return 0;
}

// The commentary's voice key a level entry keeps at +8 (World::commentaryRecord points to it;
// UpdateSprintCaption streams it with StartLockedStreamVoice): a KeyRecord, whose wordB and maskB
// (+4 and +0x1C) differ while it names a stream, as StartStreamVoice tests their XOR.
struct CommentaryRecord {
    u8 pad0[4];
    s32 wordB;              // 0x04: KeyRecord::wordB
    u8 pad1[0x1C - 8];
    s32 maskB;              // 0x1C: KeyRecord::maskB
    static s32 HasVoice(CommentaryRecord* record)
    {
        if (record == 0) return 0;
        return record->wordB != record->maskB;
    }
};

// Sets up the sprint caption as the level starts: the level entry's sprint time, commentary and
// credits (where the world has none), the frame font, the scale 0.6 and the color; the sprint is
// AVAILABLE once unlocked, and once the level's sprint is beaten the caption prompts for the bonus
// commentary while there is some to play.
void InitSprintCaption(SprintCaption* self)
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
#ifndef VERSION_EU
        // (PAL's entries have no commentary record)
        if (!CommentaryRecord::HasVoice((CommentaryRecord*)g_currentWorld->commentaryRecord)) {
            g_currentWorld->commentaryRecord = (CommentaryRecord*)entry->commentary;
        }
#endif
        if (g_currentWorld->creditsText == 0 || !GetStringLength((const char*)g_currentWorld->creditsText)) {
            g_currentWorld->creditsText = (void*)entry->credits;
        }
    }
    if (IsFontLoaded(CAPTION_FRAME_FONT)) {
        self->frame = &g_sprintCaptionStyle;
        self->frame->font = GetFontById(CAPTION_FRAME_FONT);
    }
    SetScreenElementScale(self, 0.6f);
    *&self->color = CAPTION_COLOR;
    // The sprint is on offer once unlocked; a level whose sprint is beaten prompts for its
    // commentary while some is left.
    if (IsSprintUnlocked(g_currentWorld, CurrentLevelKey())) {
        SetSprintCaptionState(self, SPRINT_CAPTION_STATE_AVAILABLE);
    } else {
        SetSprintCaptionState(self, SPRINT_CAPTION_STATE_OFF);
    }
    if (g_currentLevel->bits & LEVEL_FLAG_SPRINT) {
        if (CommentaryRecord::HasVoice((CommentaryRecord*)g_currentWorld->commentaryRecord)) {
#ifdef VERSION_EU
            self->vt->setText((ScreenElement*)self, GetTextTableEntry(PAL_TEXT_COMMENTARY_PROMPT));
#else
            self->vt->setText(self, "Press &2L&. for Bonus Commentary");
#endif
            SetScreenElementHoldTime(self, 5.0f);
            self->vt->show(self);
            self->commentaryPrompt = 1;
        } else {
            self->commentaryPrompt = 0;
        }
    } else {
        self->commentaryPrompt = 0;
    }
    self->f270 = 0;
}

// The per-frame update of the caption element: slides it; while the commentary prompt is up, L1
// starts the commentary's locked stream voice and shows the credits (or five seconds into the
// level the prompt goes away); during the sprint it follows the timer, finishing the run when the
// timer stops and showing the timer and the best time when the menus and fade are clear.
void UpdateSprintCaption(SprintCaption* self)
{
    UpdateScreenElementSlide(self);
    switch (self->state) {
    // Off and available: L1 starts the bonus commentary and shows the level's credits; the prompt
    // goes away after five seconds of play.
    case SPRINT_CAPTION_STATE_OFF:
    case SPRINT_CAPTION_STATE_AVAILABLE:
    {
        if (self->commentaryPrompt == 0) {
            break;
        }
        if (g_padRecord.pressed & PAD_BUTTON_L1) {
            ClearPadPressedBits(&g_padRecord, PAD_BUTTON_L1);
            StartLockedStreamVoice((KeyRecord*)g_currentWorld->commentaryRecord);
            if (g_currentWorld->creditsText != 0) {
                SetScreenElementHoldTime(self, 15.0f);
#ifdef VERSION_EU
                SetScreenElementByteText(self, (const char*)g_currentWorld->creditsText);
#else
                self->vt->setText(self, (const char*)g_currentWorld->creditsText);
#endif
            } else {
                self->vt->hide(self);
            }
            self->commentaryPrompt = 0;
        } else if (g_gameTime >= 5.0f) {
            self->vt->hide(self);
            self->commentaryPrompt = 0;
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
            SetSprintCaptionState(self, SPRINT_CAPTION_STATE_FINISHED);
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
            if (visible && g_pauseMenuOpen == 0 && g_currentLevel->sprintBestTimeLeft < g_timerElement.time) {
                showBest = 1;
            }
            if (showBest) {
                g_sprintCaption.vt->show(&g_sprintCaption);
            } else {
                g_sprintCaption.vt->hide(&g_sprintCaption);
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
void SetSprintCaptionState(SprintCaption* self, s32 newState)
{
    if (self->state == newState) {
        return;
    }
    // Leaving the old state.
    switch (self->state) {
    case SPRINT_CAPTION_STATE_AVAILABLE:
        if (self->commentaryPrompt != 0) {
            self->vt->hide(self);
            self->commentaryPrompt = 0;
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
#ifdef VERSION_EU
        if (level->flags & LEVEL_FLAG_SPRINT) {
            // PAL: a translated label (PAL_TEXT_BEST_TIME), then the time, built in a 16-bit string on
            // the stack.
            char time[32];
            u16 text[128];
            f32 bestTimeLeft = level->sprintBestTimeLeft;
            if (bestTimeLeft < 1.0f) {
                FormatToString(time, " &10.%d", (s32)(bestTimeLeft * 10.0f));
            } else {
                s32 wholeSeconds = (s32)bestTimeLeft;
                s32 minutes = wholeSeconds / 60;
                s32 seconds = wholeSeconds % 60;
                FormatToString(time, " &1%d:%02d", minutes, seconds);
            }
            CopyWideString(text, (const u16*)GetTextTableEntry(PAL_TEXT_BEST_TIME));
            AppendStringToWide(text, (u8*)time);
            SetScreenElementHoldTime(self, 0.0f);
            self->vt->setText((ScreenElement*)self, (const char*)text);
        } else {
            SetScreenElementHoldTime(self, 5.0f);
            self->vt->setText((ScreenElement*)self, GetTextTableEntry(PAL_TEXT_SPRINT_BEGINNING));
        }
#else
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
#endif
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

// Draws a frame style's box through its font, when the style has a font.
struct FrameFont {
    static void Draw(FrameStyle* style, LayoutBuilder* layout, PacketWriter* packet)
    {
        if (style->font != 0) {
            style->font->DrawFrame(style, layout, packet);
        }
    }
};

// Scales the alpha (the top byte) of an A B G R color by blend.
static inline void FadeAlpha(void* color, f32 blend)
{
    u8* alpha = &ColorAlpha(color);
    *alpha = (u8)((f32)*alpha * blend);
}

// The caption's draw: with a text set, scales the font, fades the text color and the frame's by
// the slide's blend, draws the frame box at the shown position (lifted while the letterbox shows)
// and the text in it from its top left corner.
#ifdef VERSION_EU
// PAL: draws the 16-bit text with its line record set on the layout.
// PAL hands the layout's word at 0x14 an address where the US build passes flags: left as the free
// function it was on that word (a 64-bit hazard for a port), not a cast to the method's s32.
void SetTextLayoutHorizontalAlign(TextBoxLayout* out, void* lines);

// PAL's layout filled through forwarders, as LayoutBuilder's are: PAL's line record and its
// vertical alignment.
struct PalFrameLayout : LayoutBuilder {
    void Lines(PalTextLines* lines) { SetTextLayoutHorizontalAlign(this, lines); }
    void SetVerticalPlacement(s32 flag) { SetTextLayoutVerticalPlacement(this, flag); }
};

void DrawSprintCaption(SprintCaption* self)
{
    S32P color;
    PalFrameLayout layout;
    S32P savedColor;

    if (self->wideText[0] != 0) {
        PalTextLines* lines = &self->lines;
        PushFontScale(self->font, self->scale, self->scale);
        color = self->colorWord;
        FadeAlpha(&color, self->blend);
        f32 width = self->w;
        f32 height = self->h;
        s32 fadedColor = color.v;
        layout.Pos(self->shownX, self->shownY - g_letterboxBlend * LETTERBOX_CAPTION_LIFT);
        layout.Size(width, height);
        savedColor.v = fadedColor;
        layout.Color(&savedColor.v);
        layout.Lines(lines);
        layout.SetVerticalAlign(0);
        layout.SetVerticalPlacement(0);

        FrameStyle* frame = self->frame;
        if (frame != 0) {
            savedColor = *(S32P*)&frame->color;
            FadeAlpha(&frame->color, self->blend);
            FrameFont::Draw(self->frame, &layout, &g_gsPacketWriter);
            *(S32P*)&self->frame->color = savedColor;
        }
        PalTextReader reader(self->wideText, self->font, 0);
        DrawWrappedAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}
#else
void DrawSprintCaption(SprintCaption* self)
{
    S32P color;
    LayoutBuilder layout;
    S32P savedColor;

    if (self->text[0] != 0) {
        PushFontScale(self->font, self->scale, self->scale);
        color = self->colorWord;
        FadeAlpha(&color, self->blend);
        f32 width = self->w;
        f32 height = self->h;
        s32 fadedColor = color.v;
        layout.Pos(self->shownX, self->shownY - g_letterboxBlend * LETTERBOX_CAPTION_LIFT);
        layout.Size(width, height);
        savedColor.v = fadedColor;
        layout.Color(&savedColor.v);
        layout.SetHorizontalAlign(TEXT_ALIGN_START);
        layout.SetVerticalAlign(TEXT_ALIGN_START);

        // The frame is drawn with its alpha faded too, then given its own color back.
        FrameStyle* frame = self->frame;
        if (frame != 0) {
            savedColor = *(S32P*)&frame->color;
            FadeAlpha(&frame->color, self->blend);
            FrameFont::Draw(self->frame, &layout, &g_gsPacketWriter);
            *(S32P*)&self->frame->color = savedColor;
        }
        TextReader reader(&self->text[0], self->font);
        DrawAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}
#endif

LINKER_REMNANT(func_001E0820);

// Ends the Master Thief Sprint run: the caption goes to SPRINT_CAPTION_STATE_FINISHED.
void FinishSprint(void* self)
{
    SetSprintCaptionState((SprintCaption*)self, SPRINT_CAPTION_STATE_FINISHED);
}

// The static initializer that builds the style above (ConstructSprintCaptionStyle) and its startup
// entry (ConstructSprintCaptionStyleAtStartup) follow the 12 bytes left of a function after it.
LINKER_REMNANT_AFTER_INIT(func_001E08C8);
