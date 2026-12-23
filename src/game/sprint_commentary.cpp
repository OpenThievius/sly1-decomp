// SPDX-License-Identifier: CC0-1.0
// The bonus commentary and the Master Thief Sprint, both by way of the caption above the timer
// (SprintCaption).
//
// A level whose sprint is beaten offers its commentary for the first seconds; L1 plays it and shows the
// level's credits. Collecting the hourglass starts the sprint: Sly loses his charms, and has to reach a
// finishing exit before the timer runs out. The time left is the score: the caption shows the best one
// so far, and a page of the pause menu tells the outcome.
#include "common.h"
#include "current_level.h"
#include "disc_file_key.h"
#include "frame_style_box.h"
#include "game_clock.h"
#include "gs_color.h"
#include "pause_menu_page.h"
#include "world.h"
#include "screen_element.h"
#include "sprint_caption.h"
#include "font.h"
#include "game_progress.h"
#include "level_bonus.h"
#include "pad_record.h"
#include "layout_builder.h"
#include "font_frame.h"
#include "text_reader.h"
#include "functions/game_clock.h"
#include "functions/game_progress.h"
#include "functions/memory_card.h"
#include "functions/pad_input.h"
#include "functions/screen_element.h"
#include "functions/sound_system.h"
#include "functions/pickup.h"
#include "functions/text_format.h"
#include "functions/string_helpers.h"
#include "functions/element_stack.h"
#include "functions/world.h"
#include "functions/world_builtins.h"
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
#include "sound_effect.h"
#include "sound_effect_id.h"

#define LEVEL_BONUS_COUNT 33
// How long the caption offers the commentary, and shows the credits as it plays, in seconds.
#define COMMENTARY_PROMPT_DURATION 5.0f
#define COMMENTARY_CREDITS_DURATION 15.0f
// How long it says that the sprint begins.
#define SPRINT_BEGINNING_DURATION 5.0f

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
    for (u32 i = 0; i < LEVEL_BONUS_COUNT; i++) {
        if (levelId == g_levelBonuses[i].levelId) {
            return &g_levelBonuses[i];
        }
    }
    return NULL;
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
        if (!HasDiscFile(g_currentWorld->commentaryKey)) {
            g_currentWorld->commentaryKey = (DiscFileKey*)&entry->commentary;
        }
#endif
        if (!g_currentWorld->creditsText || GetStringLength(g_currentWorld->creditsText) == 0) {
            g_currentWorld->creditsText = entry->credits;
        }
    }
    if (IsFontLoaded(SCREEN_ELEMENT_FRAME_FONT)) {
        self->frame = &g_sprintCaptionStyle;
        self->frame->font = GetFontById(SCREEN_ELEMENT_FRAME_FONT);
    }
    SetScreenElementScale(self, 0.6f);
    u32& color = self->color.word;
    color = TEXT_COLOR_TRANSLUCENT;
    if (IsSprintUnlocked(g_currentWorld, GetCurrentLevelId())) {
        SetSprintCaptionState(self, SPRINT_CAPTION_STATE_AVAILABLE);
    } else {
        SetSprintCaptionState(self, SPRINT_CAPTION_STATE_OFF);
    }
    if ((g_currentLevel->flags & LEVEL_FLAG_SPRINT) && HasDiscFile(g_currentWorld->commentaryKey)) {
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
        } else if (g_gameClock.time >= COMMENTARY_PROMPT_DURATION) {
            self->vt->hide(self);
            self->commentaryPrompt = 0;
        }
        break;
    case SPRINT_CAPTION_STATE_RUNNING: {
        if (g_timerElement.state == 0) {
            SetSprintCaptionState(self, SPRINT_CAPTION_STATE_FINISHED);
            return;
        }
        SetTimerRate(&g_timerElement, -Power(2.0f, (f32)g_sprintSpeedUpCounter.count));
        s32 visible = AreMenusAndFadeClear();
        if (visible) {
            g_timerElement.vt->show(&g_timerElement);
        } else {
            g_timerElement.vt->hide(&g_timerElement);
        }
        if (g_currentLevel->flags & LEVEL_FLAG_SPRINT) {
            // The best time shows for as long as it can still be beaten.
            s32 showBest = visible && g_pauseMenuElement.open == 0
                && g_currentLevel->sprintBestTimeLeft < g_timerElement.time;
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
        StartSoundEffect(SOUND_EFFECT_SPRINT_START, NULL, NULL, NULL, SOUND_DEFAULT_FAR_RANGE, SOUND_DEFAULT_NEAR_RANGE,
                         1.0f, 0.0f, 0.0f, NULL, NULL);
        SetLuckyCharms(0);
        PopActiveSequenceElement(g_currentWorld);
        ShowTimer(&g_timerElement, g_currentWorld->sprintDuration + 0.99f);
        SetTimerRate(&g_timerElement, -Power(2.0f, (f32)g_sprintSpeedUpCounter.count));
        SetTimerLimit(&g_timerElement, 0.0f, NULL);
        StartTimerCounting(&g_timerElement);
#ifdef VERSION_EU
        if (g_currentLevel->flags & LEVEL_FLAG_SPRINT) {
            char time[32];
            u16 text[128];
            f32 bestTimeLeft = g_currentLevel->sprintBestTimeLeft;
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
        if (g_currentLevel->flags & LEVEL_FLAG_SPRINT) {
            f32 bestTimeLeft = g_currentLevel->sprintBestTimeLeft;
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
            page = (g_currentLevel->flags & LEVEL_FLAG_SPRINT) ? PAUSE_MENU_PAGE_SPRINT_NOT_BEST
                                                               : PAUSE_MENU_PAGE_SPRINT_TIME_EXPIRED;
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

void DrawSprintCaption(SprintCaption* self)
{
    if (self->text[0] != 0) {
        PushFontScale(self->font, self->scale, self->scale);
        Rgba color = self->color;
        FadeColorAlpha(&color, self->blend);
#ifdef VERSION_EU
        LayoutBuilder layout(self->shownX, self->shownY - g_letterboxElement.blend * LETTERBOX_HEIGHT, self->w, self->h,
                             color.word, &self->lines, TEXT_ALIGN_START, TEXT_ALIGN_START);
#else
        LayoutBuilder layout(self->shownX, self->shownY - g_letterboxElement.blend * LETTERBOX_HEIGHT, self->w, self->h,
                             color.word, TEXT_ALIGN_START, TEXT_ALIGN_START);
#endif

        // The frame fades with the caption; its style keeps its own color.
        FrameStyle* frame = self->frame;
        if (frame) {
            Rgba savedColor = frame->color;
            FadeColorAlpha(&frame->color, self->blend);
            DrawFrameStyleBox(self->frame, &layout, &g_gsPacketWriter);
            self->frame->color = savedColor;
        }
#ifdef VERSION_EU
        PalTextReader reader(self->text, self->font, 0);
        DrawWrappedAlignedText(&reader, &layout, NULL, &g_gsPacketWriter);
#else
        TextReader reader(self->text, self->font);
        DrawAlignedText(&reader, &layout, NULL, &g_gsPacketWriter);
#endif
        PopFontScale(self->font);
    }
}

void FinishSprint(SprintCaption* self)
{
    SetSprintCaptionState(self, SPRINT_CAPTION_STATE_FINISHED);
}
