// SPDX-License-Identifier: CC0-1.0
// The bonus commentary and the Master Thief Sprint, both by way of the caption above the timer
// (SprintCaption).
//
// A level whose sprint is beaten offers its commentary for the first seconds; L1 plays it and shows the
// level's credits. Collecting the hourglass starts the sprint: Sly loses his charms, and has to reach a
// finishing exit before the timer runs out. The time left is the score: the caption shows the best one
// so far, and a page of the pause menu tells the outcome.
#include "common.h"
#include "disc_file_key.h"
#include "game_clock.h"
#include "pause_menu_page.h"
#include "world.h"
#include "screen_element.h"
#include "font.h"
#include "game_progress.h"
#include "level_bonus.h"
#include "pad_record.h"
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
#include "functions/pause_menu.h"
#include "functions/sprint_commentary.h"
#include "functions/global_tables.h"
#include "functions/power.h"
#include "functions/render_frame.h"
#include "functions/screen_element_set.h"

#define LEVEL_BONUS_COUNT 33
#define CAPTION_FRAME_FONT FONT_ID_COUNTER
#define SOUND_SPRINT_START 0x6D
// How long the caption offers the commentary, and shows the credits as it plays, in seconds.
#define COMMENTARY_PROMPT_DURATION 5.0f
#define COMMENTARY_CREDITS_DURATION 15.0f
// How long it says that the sprint begins.
#define SPRINT_BEGINNING_DURATION 5.0f
// How far the caption moves up to clear the letterbox bar.
#ifdef VERSION_EU
#define LETTERBOX_CAPTION_LIFT 54.305084f
#else
#define LETTERBOX_CAPTION_LIFT 66.40001f
#endif

// Returns the id of the level being played.
static inline s32 GetCurrentLevelId()
{
    return LEVEL_ID(g_saveData->episodeIndex, g_saveData->levelIndex);
}

extern const char g_levelCreditsAStealthyApproach[] = "Nate Fox\nHokyo Lim";
extern const char g_levelCreditsHighClassHeist[] = "Rob McDaniel\nSuzanne Kaufmann";
extern const char g_levelCreditsIntoTheMachine[] = "Rob McDaniel\nDev Madan\nAugie Pagan\nKarin Yamagiwa\nHokyo Lim\nSuzanne Kaufmann";
extern const char g_levelCreditsACunningDisguise[] = "Bruce Oberg\nRob McDaniel\nHokyo Lim";
extern const char g_levelCreditsTheFireDownBelow[] = "Rob McDaniel\nChris Heidorn";
extern const char g_levelCreditsTreasureInTheDepths[] = "Brian Fleming\nChris Bentzel";
extern const char g_levelCreditsTheGunboatGraveyard[] = "Brian Fleming\nDJ Stiner\nRob McDaniel";
extern const char g_levelCreditsARockyStart[] = "Brian Fleming\nNate Fox\nTravis Kotzesbue";
extern const char g_levelCreditsBoneyardCasino[] = "Bruce Oberg\nNate Fox\nMatt Olsen";
extern const char g_levelCreditsAtTheDogTrack[] = "Chris Zimmerman\nMatt Olsen\nBruce Oberg";
extern const char g_levelCreditsTwoToTango[] = "Nate Fox\nChris Bentzel";
extern const char g_levelCreditsBackAlleyHeist[] = "Rob McDaniel\nBrian Fleming";
extern const char g_levelCreditsTheDreadSwampPath[] = "Nate Fox\nMatt Olsen\nAndrew Woods";
extern const char g_levelCreditsTheLairOfTheBeast[] = "Nate Fox\nBrian Fleming\nReid Johnson";
extern const char g_levelCreditsAGraveUndertaking[] = "Suzanne Kaufmann\nKelle DeForrest\nRob McDaniel";
extern const char g_levelCreditsPiranhaLake[] = "Chris Bentzel\nKelle DeForrest";
extern const char g_levelCreditsDescentIntoDanger[] = "Rob McDaniel\nSuzanne Kaufmann\nAndrew Woods\nKarin Yamagiwa";
extern const char g_levelCreditsAGhastlyVoyage[] = "Nate Fox\nMatthew Morgaine\nChris Heidorn";
extern const char g_levelCreditsDownHomeCooking[] = "Bruce Oberg\nGary Burd\nChris Bentzel";
extern const char g_levelCreditsAPerilousAscent[] = "Nate Fox\nMatt Olsen";
extern const char g_levelCreditsFlamingTempleOfFlame[] = "Rob McDaniel\nDarrell Plank";
extern const char g_levelCreditsTheUnseenFoe[] = "Nate Fox\nAndrew Woods";
extern const char g_levelCreditsTheKingOfTheHill[] = "Chris Bentzel\nIan Stout\nKelle DeForrest";
extern const char g_levelCreditsRapidFireAssault[] = "Chris Bentzel\nRob McDaniel";
extern const char g_levelCreditsDuelByTheDragon[] = "Rob McDaniel\nAugie Pagan\nAndrew Woods";
extern const char g_levelCreditsADesperateRace[] = "Matthew Morgaine\nChris Zimmerman";
extern const char g_levelCreditsBurningRubber[] = "Nate Fox\nChris Zimmerman";
extern const char g_levelCreditsADaringRescue[] = "Nate Fox\nMatthew Morgaine";
extern const char g_levelCreditsBentleyComesThrough[] = "Matthew Morgaine\nMatt Olsen\nChris Bentzel";
extern const char g_levelCreditsATemporaryTruce[] = "Suzanne Kaufmann\nChris Bentzel";
extern const char g_levelCreditsSinkingPeril[] = "Rob McDaniel\nDev Madan\nTravis Kotzesbue";

BuiltFrameStyle g_sprintCaptionStyle(FRAME_BOX_OUTLINED, 2, 1, 0.3f);

#ifndef VERSION_EU
// The caption's text while it shows the best time.
char g_bestTimeText[64] = { 0 };
#else
// The text for a missing entry of the text tables (GetTextTableEntry, GetLevelName, GetMovieTitle).
u16 g_emptyText[4] = { 0 };
#endif

// Returns the entry of a level in g_levelBonuses, or null.
const LevelBonus* FindLevelBonus(s32 levelId)
{
    const LevelBonus* entry = g_levelBonuses;
    const LevelBonus* end = g_levelBonuses + LEVEL_BONUS_COUNT;
    do {
        if (levelId != entry->levelId) {
            entry++;
        } else {
            return entry;
        }
    } while (entry < end);
    return NULL;
}

// Returns whether a commentary's key names a file that is not empty.
static inline s32 HasCommentaryVoice(const DiscFileKey* key)
{
    if (!key) {
        return 0;
    }
    return key->maskedSize != key->sizeMask;
}

// Sets the caption up as a level starts. A level whose sprint is beaten offers its commentary, if it has one.
void InitSprintCaption(SprintCaption* self)
{
    SetupScreenElementText(self);
    const LevelBonus* entry = FindLevelBonus(GetCurrentLevelId());
    if (entry) {
        if (entry->sprintDuration != 0.0f) {
            g_currentWorld->sprintDuration = entry->sprintDuration;
        }
#ifndef VERSION_EU
        if (!HasCommentaryVoice(g_currentWorld->commentaryKey)) {
            g_currentWorld->commentaryKey = (DiscFileKey*)&entry->commentary;
        }
#endif
        if (!g_currentWorld->creditsText || !GetStringLength(g_currentWorld->creditsText)) {
            g_currentWorld->creditsText = entry->credits;
        }
    }
    if (IsFontLoaded(CAPTION_FRAME_FONT)) {
        self->frame = &g_sprintCaptionStyle;
        self->frame->font = GetFontById(CAPTION_FRAME_FONT);
    }
    SetScreenElementScale(self, 0.6f);
    u32& color = self->color.word;
    color = TEXT_COLOR_TRANSLUCENT;
    if (IsSprintUnlocked(g_currentWorld, GetCurrentLevelId())) {
        SetSprintCaptionState(self, SPRINT_CAPTION_STATE_AVAILABLE);
    } else {
        SetSprintCaptionState(self, SPRINT_CAPTION_STATE_OFF);
    }
    if (g_currentLevel->flags & LEVEL_FLAG_SPRINT) {
        if (HasCommentaryVoice(g_currentWorld->commentaryKey)) {
#ifdef VERSION_EU
            self->vt->setText(self, GetTextTableEntry(PAL_TEXT_COMMENTARY_PROMPT));
#else
            self->vt->setText(self, "Press &2L&. for Bonus Commentary");
#endif
            SetScreenElementHoldTime(self, COMMENTARY_PROMPT_DURATION);
            self->vt->show(self);
            self->commentaryPrompt = 1;
        } else {
            self->commentaryPrompt = 0;
        }
    } else {
        self->commentaryPrompt = 0;
    }
    self->hourglass = NULL;
}

void UpdateSprintCaption(SprintCaption* self)
{
    UpdateScreenElementSlide(self);
    switch (self->state) {
    case SPRINT_CAPTION_STATE_OFF:
    case SPRINT_CAPTION_STATE_AVAILABLE:
        if (self->commentaryPrompt == 0) {
            break;
        }
        if (g_padRecord.pressed & PAD_BUTTON_L1) {
            ClearPadPressedBits(&g_padRecord, PAD_BUTTON_L1);
            StartLockedStreamVoice(g_currentWorld->commentaryKey);
            if (g_currentWorld->creditsText) {
                SetScreenElementHoldTime(self, COMMENTARY_CREDITS_DURATION);
#ifdef VERSION_EU
                SetScreenElementByteText(self, g_currentWorld->creditsText);
#else
                self->vt->setText(self, g_currentWorld->creditsText);
#endif
            } else {
                self->vt->hide(self);
            }
            self->commentaryPrompt = 0;
        } else if (g_gameTime >= COMMENTARY_PROMPT_DURATION) {
            self->vt->hide(self);
            self->commentaryPrompt = 0;
        }
        break;
    case SPRINT_CAPTION_STATE_RUNNING: {
        TimerElement* timer = &g_timerElement;
        if (timer->state == 0) {
            SetSprintCaptionState(self, SPRINT_CAPTION_STATE_FINISHED);
            return;
        }
        SetTimerRate(timer, -Power(2.0f, (f32)g_sprintSpeedUpCounter.count));
        s32 visible = AreMenusAndFadeClear();
        if (visible) {
            timer->vt->show(timer);
        } else {
            timer->vt->hide(timer);
        }
        if (g_currentLevel->flags & LEVEL_FLAG_SPRINT) {
            // The best time shows for as long as it can still be beaten.
            s32 showBest = 0;
            if (visible && g_pauseMenuElement.open == 0 && g_currentLevel->sprintBestTimeLeft < g_timerElement.time) {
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

void SetSprintCaptionState(SprintCaption* self, s32 newState)
{
    if (self->state == newState) {
        return;
    }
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
    switch (newState) {
    case SPRINT_CAPTION_STATE_RUNNING: {
        StartSoundEffect(SOUND_SPRINT_START, NULL, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
        SetLuckyCharms(0);
        PopActiveSequenceElement(g_currentWorld);
        ShowTimer(&g_timerElement, g_currentWorld->sprintDuration + 0.99f);
        SetTimerRate(&g_timerElement, -Power(2.0f, (f32)g_sprintSpeedUpCounter.count));
        SetTimerLimit(&g_timerElement, 0.0f, NULL);
        StartTimerCounting(&g_timerElement);
        LevelProgress* level = g_currentLevel;
#ifdef VERSION_EU
        if (level->flags & LEVEL_FLAG_SPRINT) {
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
            CopyWideString(text, GetTextTableEntry(PAL_TEXT_BEST_TIME));
            AppendStringToWide(text, time);
            SetScreenElementHoldTime(self, 0.0f);
            self->vt->setText(self, text);
        } else {
            SetScreenElementHoldTime(self, SPRINT_BEGINNING_DURATION);
            self->vt->setText(self, GetTextTableEntry(PAL_TEXT_SPRINT_BEGINNING));
        }
#else
        if (level->flags & LEVEL_FLAG_SPRINT) {
            f32 bestTimeLeft = level->sprintBestTimeLeft;
            if (bestTimeLeft < 1.0f) {
                FormatToString(g_bestTimeText, "Best time: &10.%d", (s32)(bestTimeLeft * 10.0f));
            } else {
                s32 wholeSeconds = (s32)bestTimeLeft;
                s32 minutes = wholeSeconds / 60;
                s32 seconds = wholeSeconds % 60;
                FormatToString(g_bestTimeText, "Best time: &1%d:%02d", minutes, seconds);
            }
            SetScreenElementHoldTime(self, 0.0f);
            self->vt->setText(self, g_bestTimeText);
        } else {
            SetScreenElementHoldTime(self, SPRINT_BEGINNING_DURATION);
            self->vt->setText(self, "Beginning Master Thief Sprint!");
        }
#endif
        self->vt->show(self);
        break;
    }
    case SPRINT_CAPTION_STATE_FINISHED: {
        s32 page;
        f32 timeLeft = g_timerElement.time;
        if (timeLeft > 0.0f) {
            LevelProgress* level = g_currentLevel;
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
                level->sprintBestTimeLeft = g_timerElement.time;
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
        SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_MENU, page);
        break;
    }
    }
    self->state = newState;
    self->stateSince = *self->clock;
    if (newState == SPRINT_CAPTION_STATE_RUNNING) {
        RemoveLuckyCharmPickups(g_currentWorld);
    }
    self->active = self->state != SPRINT_CAPTION_STATE_OFF;
}

static inline void DrawFrameStyleBox(FrameStyle* style, LayoutBuilder* layout, GifWriter* packet)
{
    if (style->font) {
        style->font->DrawFrame(style, layout, packet);
    }
}

static inline void FadeAlpha(Rgba* color, f32 blend)
{
    u8* alpha = &color->a;
    *alpha = (u8)((f32)*alpha * blend);
}

#ifdef VERSION_EU
void DrawSprintCaption(SprintCaption* self)
{
    Rgba color;
    LayoutBuilder layout;
    Rgba savedColor;

    if (self->text[0] != 0) {
        PalTextLines* lines = &self->lines;
        PushFontScale(self->font, self->scale, self->scale);
        color = self->color;
        FadeAlpha(&color, self->blend);
        f32 width = self->w;
        f32 height = self->h;
        s32 fadedColor = color.word;
        layout.Pos(self->shownX, self->shownY - g_letterboxElement.blend * LETTERBOX_CAPTION_LIFT);
        layout.Size(width, height);
        savedColor.word = fadedColor;
        layout.Color(&savedColor);
        layout.SetLines(lines);
        layout.SetVerticalAlign(0);
        layout.SetVerticalPlacement(0);

        FrameStyle* frame = self->frame;
        if (frame) {
            savedColor = frame->color;
            FadeAlpha(&frame->color, self->blend);
            DrawFrameStyleBox(self->frame, &layout, &g_gsPacketWriter);
            self->frame->color = savedColor;
        }
        PalTextReader reader(self->text, self->font, 0);
        DrawWrappedAlignedText(&reader, &layout, NULL, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}
#else
void DrawSprintCaption(SprintCaption* self)
{
    Rgba color;
    LayoutBuilder layout;
    Rgba savedColor;

    if (self->text[0] != 0) {
        PushFontScale(self->font, self->scale, self->scale);
        color = self->color;
        FadeAlpha(&color, self->blend);
        f32 width = self->w;
        f32 height = self->h;
        s32 fadedColor = color.word;
        layout.Pos(self->shownX, self->shownY - g_letterboxElement.blend * LETTERBOX_CAPTION_LIFT);
        layout.Size(width, height);
        savedColor.word = fadedColor;
        layout.Color(&savedColor);
        layout.SetHorizontalAlign(TEXT_ALIGN_START);
        layout.SetVerticalAlign(TEXT_ALIGN_START);

        // The frame fades with the caption; its style keeps its own color.
        FrameStyle* frame = self->frame;
        if (frame != NULL) {
            savedColor = frame->color;
            FadeAlpha(&frame->color, self->blend);
            DrawFrameStyleBox(self->frame, &layout, &g_gsPacketWriter);
            self->frame->color = savedColor;
        }
        TextReader reader(&self->text[0], self->font);
        DrawAlignedText(&reader, &layout, NULL, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}
#endif

void FinishSprint(SprintCaption* self)
{
    SetSprintCaptionState(self, SPRINT_CAPTION_STATE_FINISHED);
}
