// SPDX-License-Identifier: CC0-1.0
// The hideout's menus: the hideout's episode choice (its movies, its five episodes and Murray), the
// caption that runs it from the pad, Bentley's movie selector, and the souvenirs each episode's
// levels leave in the hideout.
#include "common.h"
#include "pose_source.h"
#include "element_stack.h"
#include "font.h"
#include "font_frame.h"
#include "frame_style_box.h"
#include "game_clock.h"
#include "game_progress.h"
#include "hideout.h"
#include "disc_file_key.h"
#include "level_data_ids.h"
#include "menu_text.h"
#include "movie.h"
#include "object_link.h"
#include "packet_writer.h"
#include "pad_record.h"
#include "pause_menu_page.h"
#include "placed_object.h"
#include "ramp_profile.h"
#include "screen_element.h"
#include "screen_fade.h"
#include "screen_to_gs.h"
#include "shapes.h"
#include "sound_effect.h"
#include "sound_effect_id.h"
#include "souvenir_display.h"
#include "state_walker.h"
#include "step_sequence.h"
#include "object_finder.h"
#include "functions/effect_spawner.h"
#include "functions/element_stack.h"
#include "functions/font.h"
#include "functions/game_clock.h"
#include "functions/game_progress.h"
#include "functions/iop_commands.h"
#include "functions/memory_card.h"
#include "functions/movie_player.h"
#include "functions/oscillator.h"
#include "functions/pad_input.h"
#include "functions/pause_menu.h"
#include "functions/placed_object.h"
#include "functions/render_frame.h"
#include "functions/screen_element.h"
#include "functions/screen_element_set.h"
#include "functions/screen_fade.h"
#include "functions/selection_menus.h"
#include "functions/sine.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/step_sequence.h"
#include "functions/world.h"
#ifdef VERSION_EU
#include "pal_text.h"
#endif

// The hideout's choices: 0 is Bentley's movie selector, 1 to 5 the five episodes.
#define CHOICE_MOVIES 0
#define CHOICE_LAST_EPISODE EPISODE_LAST
#define CHOICE_NONE (-1)                // choice after loading, before the first is set
#define CHOICE_KEY_BROWSE 0             // keyIndex: the camera is at the choice while the player browses
#define CHOICE_KEY_CONFIRMED 1          // keyIndex: the choice is confirmed
// The souvenir displays SOUVENIR_DISPLAY_FIRST_EPISODE_ID on stand for episodes 1 to 5.
#define SOUVENIR_DISPLAY_EPISODE_COUNT 5
#define SOUVENIR_DISPLAY_BOSS_SOUVENIR 8
#ifdef VERSION_EU
// The world's voice key of the line played once for an episode already entered (GetWorldVoiceKey).
#define HIDEOUT_CHOICE_LINE_VOICE_KEY 5
#endif
#define PAD_IDLE_CLOSE_TIME 5.0f                // level-clock seconds after which a menu with no pad closes
#define HIDEOUT_ARRIVE_TIMEOUT 0.3f             // seconds a confirmed choice waits for the camera to arrive
#define HIDEOUT_CONFIRM_BUTTONS (PAD_BUTTON_SELECT | PAD_BUTTON_CROSS)
#define MOVIE_SELECTOR_CLOSE_BUTTONS                                                                \
    (PAD_BUTTON_START | PAD_BUTTON_SELECT | PAD_BUTTON_SQUARE | PAD_BUTTON_CIRCLE | PAD_BUTTON_TRIANGLE)
// The movie selector's grid: 4 by 4 cells, one per movie.
#define MOVIE_GRID_SIDE 4
#define MOVIE_CELL_SCALE 1.3f                   // the font's scale for the grid's letters
#define MOVIE_SELECTOR_MARGIN_WIDTH 90.0f       // the box's room around the grid
#define MOVIE_SELECTOR_MARGIN_HEIGHT 60.0f
#define MOVIE_GRID_COLUMN_GAP 18.0f             // between the grid's cells
#define MOVIE_GRID_ROW_GAP 12.0f

// A choice's two states in the hideout's state graphs, indexed by keyIndex: the one a walker stands
// at while the choice is browsed, and the one it goes to when the choice is confirmed.
union ChoiceKeys {
    struct { s32 browseKey; s32 confirmKey; };
    s32 keys[2];
};

extern ChoiceKeys g_hideoutChoiceKeys[6];
extern BuiltFrameStyle g_hideoutCaptionStyle;
extern BuiltFrameStyle g_movieSelectorStyle;

// Fades a color by a blend: scales its alpha.
inline void FadeColorAlpha(Rgba* color, f32 blend)
{
    color->a = (u8)((f32)color->a * blend);
}

// The souvenir display's start method. The hideout's five displays, one an episode, show the
// souvenirs of the levels done (the key found, or for a level without a key, visited) and, last,
// the one of the boss beaten.
void StartSouvenirDisplay(SouvenirDisplay* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, EPISODE_LEVEL_COUNT, g_souvenirDisplayLinks);

    if (self->id >= SOUVENIR_DISPLAY_FIRST_EPISODE_ID
        && self->id < SOUVENIR_DISPLAY_FIRST_EPISODE_ID + SOUVENIR_DISPLAY_EPISODE_COUNT) {
        s32 episode = self->id - (SOUVENIR_DISPLAY_FIRST_EPISODE_ID - 1);
        s32 firstLevelId = LEVEL_ID(episode, 0);

        for (s32 i = 0; i < EPISODE_LEVEL_COUNT; i++) {
            if (!self->souvenirs[i]) {
                continue;
            }
            s32 done;
            if (i == SOUVENIR_DISPLAY_BOSS_SOUVENIR) {
                done = g_saveData->episodes[episode].flags & EPISODE_FLAG_BOSS_BEATEN;
            } else {
                s32 levelId = firstLevelId | i;
                u32 goals = GetLevelGoals(levelId);
                LevelProgress* level = GetLevelProgress(levelId);
                if ((goals & LEVEL_FLAG_KEY) != 0) {
                    done = level->flags & LEVEL_FLAG_KEY;
                } else {
                    done = level->flags & LEVEL_FLAG_VISITED;
                }
            }
            if (done != 0) {
                self->souvenirs[i]->desc->addToParent(self->souvenirs[i]);
            }
        }
    }
}

// Sets the hideout's choices up from the save, once the level has started (StartHideout queues it):
// the walkers, the last choice the cursor reaches, the panels of the episodes already entered, the
// step sequence to play first, the starting choice and Murray's place. The hideout caption then runs
// the choice.
//
// In US the cursor reaches one episode past the last open one, where Murray stands and its caption
// is "Murray"; once the last episode is open, Murray stands by Bentley. In PAL no locked episode is
// ever reached, and Murray always stands by Bentley.
void SetupHideoutChoices(Hideout* self)
{
    if (self->camera.graph) {
        self->camera.walker = CreateStateWalker(self->camera.graph, NULL, STATE_WALKER_KEY_NONE, 0);
    }
    if (self->bentley.graph) {
        self->bentley.walker = CreateStateWalker(self->bentley.graph, NULL, STATE_WALKER_KEY_NONE, 0);
    }
    if (self->murrayPlace.graph) {
        self->murrayPlace.walker = CreateStateWalker(self->murrayPlace.graph, NULL, STATE_WALKER_KEY_NONE, 0);
    }
    if (self->murray.graph) {
        self->murray.walker = CreateStateWalker(self->murray.graph, NULL, STATE_WALKER_KEY_NONE,
                                                ANIMATION_PLAYER_FOLLOW_CURVES);
    }
    // An episode is open once it has been entered or the boss of the one before it is beaten.
    self->lastChoice = CHOICE_LAST_EPISODE;
    for (;;) {
        s32 choice = self->lastChoice;
#ifdef VERSION_EU
        if (choice < 2) {
            break;
        }
        s32 previous = choice - 1;
        if (g_saveData->episodes[previous].flags & EPISODE_FLAG_BOSS_BEATEN) {
            break;
        }
        if (g_saveData->episodes[choice].flags & EPISODE_FLAG_VISITED) {
            break;
        }
#else
        if (choice < 3) {
            break;
        }
        if (g_saveData->episodes[choice - 2].flags & EPISODE_FLAG_BOSS_BEATEN) {
            break;
        }
        s32 previous = choice - 1;
        if (g_saveData->episodes[previous].flags & EPISODE_FLAG_VISITED) {
            break;
        }
#endif
        self->lastChoice = previous;
    }
    for (s32 i = 1; i <= self->lastChoice; i++) {
        BaseObject* panel = self->episodePanels[i - 1];
        if (panel && (g_saveData->episodes[i].flags & EPISODE_FLAG_VISITED)) {
            panel->desc->addToParent(panel);
        }
    }
    self->pendingSequence = NULL;
    for (s32 i = 0; i < HIDEOUT_SEQUENCE_COUNT; i++) {
        StepSequence* sequence = self->sequences[i];
        if (sequence && *sequence->playedSlot == 0) {
            bool holds = false;
            switch (i) {
            case HIDEOUT_SEQUENCE_WELCOME: holds = true; break;
            case HIDEOUT_SEQUENCE_STORY_FINISHED: holds = (ComputeCompletedGoals() & LEVEL_FLAG_KEY) != 0; break;
            case HIDEOUT_SEQUENCE_VAULTS_OPENED: holds = (ComputeCompletedGoals() & LEVEL_FLAG_VAULT) != 0; break;
            case HIDEOUT_SEQUENCE_SPRINTS_BEATEN: holds = (ComputeCompletedGoals() & LEVEL_FLAG_SPRINT) != 0; break;
            }
            if (holds) {
                self->pendingSequence = sequence;
                break;
            }
        }
    }
    // The starting choice: Bentley when he has a sequence to play, else the episode just left, else
    // the newest episode entered.
#ifdef VERSION_EU
    s32 startChoice;
    if (self->pendingSequence) {
        startChoice = CHOICE_MOVIES;
    } else if (g_previousEpisodeIndex != EPISODE_NONE
               && (g_saveData->episodes[g_previousEpisodeIndex].flags & EPISODE_FLAG_VISITED)) {
        startChoice = g_previousEpisodeIndex;
    } else {
        s32 last = self->lastChoice;
        startChoice = last;
        if ((g_saveData->episodes[last].flags & EPISODE_FLAG_VISITED) == 0) {
            startChoice = last - 1;
        }
    }
    SetHideoutChoice(self, startChoice, CHOICE_KEY_BROWSE);
    if (self->murrayPlace.walker || self->murray.walker) {
        self->murrayChoice = CHOICE_MOVIES;
        if (self->murrayPlace.walker) {
            s32 key = g_hideoutChoiceKeys[self->murrayChoice].browseKey;
            TeleportStateWalker(self->murrayPlace.walker, key);
        }
        if (self->murray.walker) {
            s32 key = g_hideoutChoiceKeys[self->murrayChoice].browseKey;
            TeleportStateWalker(self->murray.walker, key);
        }
    }
#else
    s32 choice;
    if (self->pendingSequence) {
        choice = CHOICE_MOVIES;
    } else {
        s32 previousEpisode = g_previousEpisodeIndex;
        if (previousEpisode != EPISODE_NONE && (g_saveData->episodes[previousEpisode].flags & EPISODE_FLAG_VISITED)) {
            choice = previousEpisode;
        } else {
            s32 last = self->lastChoice;
            if ((g_saveData->episodes[last - 1].flags & EPISODE_FLAG_VISITED) == 0) {
                choice = last - 2;
            } else if ((g_saveData->episodes[last].flags & EPISODE_FLAG_VISITED) == 0) {
                choice = last - 1;
            } else {
                choice = last;
            }
        }
    }
    SetHideoutChoice(self, choice, CHOICE_KEY_BROWSE);
    if (self->murrayPlace.walker || self->murray.walker) {
        choice = self->lastChoice;
        if (choice == CHOICE_LAST_EPISODE
            && ((g_saveData->episodes[EPISODE_LAST - 1].flags & EPISODE_FLAG_BOSS_BEATEN)
                || (g_saveData->episodes[EPISODE_LAST].flags & EPISODE_FLAG_VISITED))) {
            self->murrayChoice = CHOICE_MOVIES;
        } else {
            self->murrayChoice = choice;
        }
        if (self->murrayPlace.walker) {
            TeleportStateWalker(self->murrayPlace.walker, g_hideoutChoiceKeys[self->murrayChoice].browseKey);
        }
        if (self->murray.walker) {
            TeleportStateWalker(self->murray.walker, g_hideoutChoiceKeys[self->murrayChoice].browseKey);
        }
    }
#endif
    PushStackElement(&g_elementStack, &g_hideoutCaptionText);
}

// The hideout's start method: hands itself to the hideout caption, puts the element stack in its
// hideout state (which is also the state play resumes as) and queues the setup of its choices for
// after the level has started.
void StartHideout(Hideout* self)
{
    StartPlacedObject(self);
    self->flags = (self->flags & ~PLACED_FLAG_GROUP_MODE_MASK) | PLACED_FLAG_GROUP_FORCE_ON;
    g_hideoutCaptionText.hideout = self;
    g_elementStack.resumeState = ELEMENT_STACK_HIDEOUT;
    SetElementStackState(&g_elementStack, ELEMENT_STACK_HIDEOUT);
    ResolveObjectLinks(self, ARRAY_COUNT(g_hideoutLinks), g_hideoutLinks);
    self->choice = CHOICE_NONE;
    AppendQueuedCall(self->world, (QueuedCallFn)SetupHideoutChoices, self, 0, 0);
}

// The hideout captions' texts, and the two ways the name caption's text is set.
#ifdef VERSION_EU
#define TEXT_BENTLEY GetTextTableEntry(PAL_TEXT_BENTLEY)
#define TEXT_MURRAY GetTextTableEntry(PAL_TEXT_MURRAY)
#define TEXT_START_MISSION GetTextTableEntry(PAL_TEXT_START_MISSION)
#define CLEAR_NAME_CAPTION() SetScreenElementByteText(&g_locationCaption, "")
#define SET_NAME_CAPTION_TO_EPISODE(episode) SetEpisodeSummaryWideText(&g_locationCaption, episode)
#else
#define TEXT_BENTLEY "Bentley"
#define TEXT_MURRAY "Murray"
#define TEXT_START_MISSION "Press &2X&. to Start Mission!"
#define CLEAR_NAME_CAPTION() g_locationCaption.vt->setText(&g_locationCaption, "")
#define SET_NAME_CAPTION_TO_EPISODE(episode) SetEpisodeSummaryText(&g_locationCaption, episode)
#endif

// Updates the two captions for the current choice, every frame: the name caption names it once the
// camera has arrived (an episode already entered by its summary), and the hideout caption asks to
// start the mission of an episode not yet entered.
void ShowHideoutCaptions(Hideout* self)
{
    s32 canStart = 0;
    StateWalker* walker = self->camera.walker;

    if (walker->currentState != walker->targetState) {
        CLEAR_NAME_CAPTION();
    } else if (self->choice == CHOICE_MOVIES) {
        g_locationCaption.vt->setText(&g_locationCaption, TEXT_BENTLEY);
    } else {
        s32 flags = g_saveData->episodes[self->choice].flags;
        if (flags & EPISODE_FLAG_VISITED) {
            SET_NAME_CAPTION_TO_EPISODE(self->choice);
        } else if (self->choice == self->murrayChoice) {
            g_locationCaption.vt->setText(&g_locationCaption, TEXT_MURRAY);
        } else {
            canStart = 1;
            CLEAR_NAME_CAPTION();
        }
    }

    SetScreenElementHoldTime(&g_locationCaption, 0.0f);
    g_locationCaption.announcing = 0;
    g_locationCaption.vt->show(&g_locationCaption);

    if (canStart != 0) {
        g_hideoutCaptionText.vt->setText(&g_hideoutCaptionText, TEXT_START_MISSION);
        g_hideoutCaptionText.vt->show(&g_hideoutCaptionText);
    } else {
        g_hideoutCaptionText.vt->hide(&g_hideoutCaptionText);
    }
}

// Moves the choice one step left or right with the pad's horizontal step. It wraps around only once
// the cursor reaches the last episode.
void MoveHideoutChoice(Hideout* self, PadRecord* pad)
{
    s32 choice = self->choice;
    f32 direction = (f32)GetPadHorizontalStep(pad);
    s32 last = self->lastChoice;
    s32 wraps = (last == CHOICE_LAST_EPISODE);

    if (direction < 0.0f) {
        if (choice <= 0) {
            choice = wraps ? last : choice;
        } else {
            choice--;
        }
    } else if (direction > 0.0f) {
        if (choice >= last) {
            choice = wraps ? 0 : choice;
        } else {
            choice++;
        }
    }
    SetHideoutChoice(self, choice, CHOICE_KEY_BROWSE);
}

// Returns whether a level's key names a world on the disc: its size is not 0.
static inline s32 HasWorld(const DiscFileKey* key)
{
    return key && key->maskedSize != key->sizeMask;
}

// Confirms the current choice. An episode not yet entered starts: its start animation plays, and its
// movie is unlocked. On Murray's choice Murray does his act. The camera then goes on to every other
// choice's confirm state, where HandleHideoutCaptionInput opens the movie selector or the episode's
// warp map.
void ConfirmHideoutChoice(Hideout* self)
{
    s32 walkToConfirmed = 1;
    s32 choice = self->choice;
    if (choice != CHOICE_MOVIES && (g_saveData->episodes[choice].flags & EPISODE_FLAG_VISITED) == 0) {
        if (choice != self->murrayChoice) {
            s32 popCaption = 1;
            UnlockEpisodeMovie(choice);
            Animation* animation = self->episodeStartAnimations[self->choice];
            if (animation) {
                CreateAnimationPlayerForObject(animation, self, 0.0f, 1.0f, 0, NULL);
                animation = self->episodeStartAnimations[self->choice];
            }
            // An animation with a screen fade of its own leads into the episode by itself.
            if (!animation || !HasAnimationScreenFade(animation)) {
                const DiscFileKey* introLevel = GetLevelFileKey(LEVEL_ID(self->choice, LEVEL_INDEX_INTRO));
                if (HasWorld(introLevel)) {
                    StartLevelFade(introLevel, OBJECT_ID_NONE, SCREEN_FADE_STYLE_SLOW);
                } else {
                    popCaption = 0;
                }
            }
            if (popCaption) {
                PopStackElement(&g_elementStack);
            }
        } else {
            walkToConfirmed = 0;
            if (self->murray.walker) {
                SetStateWalkerTarget(self->murray.walker, g_hideoutChoiceKeys[choice].confirmKey);
            }
        }
    }
    if (walkToConfirmed) {
        SetHideoutChoice(self, self->choice, CHOICE_KEY_CONFIRMED);
    }
}

// Selects a choice and key index: plays the voice line of an episode other than Murray's (a one-time
// line once it has been entered, else the episode's own line, no sooner than g_hideoutEpisodeLineGap
// seconds after the last) and sends the camera to that state of the choice.
void SetHideoutChoice(Hideout* self, s32 choice, s32 keyIndex)
{
    if (choice == self->choice && keyIndex == self->keyIndex) {
        return;
    }
    if (choice != self->murrayChoice && choice > 0) {
        DiscFileKey* line = NULL;
        if (g_saveData->episodes[choice].flags & EPISODE_FLAG_VISITED) {
            if (!(g_saveData->flags & GAME_FLAG_CHOICE_LINE_PLAYED)) {
#ifdef VERSION_EU
                line = GetWorldVoiceKey(HIDEOUT_CHOICE_LINE_VOICE_KEY);
                g_saveData->flags |= GAME_FLAG_CHOICE_LINE_PLAYED;
#else
                g_saveData->flags |= GAME_FLAG_CHOICE_LINE_PLAYED;
                line = &g_hideoutEnteredEpisodeLine;
#endif
            }
        } else {
#ifdef VERSION_EU
            HideoutCaption* caption = &g_hideoutCaptionText;
            if (g_hideoutEpisodeLineGap <= g_gameClock.time - caption->lastLineTime) {
                line = GetWorldVoiceKey(g_hideoutEpisodeLines[choice]);
                caption->lastLineTime = g_gameClock.time;
            }
#else
            f32 now = g_gameClock.time;
            if (g_hideoutEpisodeLineGap <= now - g_hideoutCaptionText.lastLineTime) {
                g_hideoutCaptionText.lastLineTime = now;
                line = &g_hideoutEpisodeLines[choice];
            }
#endif
        }
        if (line) {
            StartStreamVoice(line);
            g_hideoutCaptionText.voicePlaying = HasStreamVoice();
        }
    }
    StateWalker* walker = self->camera.walker;
    if (walker) {
        if (self->choice == CHOICE_NONE) {
            // The first choice after loading: the camera comes back from the confirmed state.
            if (choice != CHOICE_MOVIES) {
                TeleportStateWalker(walker, g_hideoutChoiceKeys[choice].confirmKey);
                SetStateWalkerTarget(self->camera.walker, g_hideoutChoiceKeys[choice].browseKey);
            }
        } else {
            SetStateWalkerTarget(walker, g_hideoutChoiceKeys[choice].keys[keyIndex]);
        }
    }
    self->choice = choice;
    self->keyIndex = keyIndex;
    self->choiceTime = g_gameClock.time;
}

// The hideout caption's set-up method. An episode's line may play at once.
void InitHideoutCaption(HideoutCaption* self)
{
    SetupScreenElementText(self);
    if (IsFontLoaded(FONT_ID_COUNTER)) {
        self->frame = &g_hideoutCaptionStyle;
        self->frame->font = GetFontById(FONT_ID_COUNTER);
    }
    SetScreenElementHoldTime(self, 0.0f);
    self->hideout = NULL;
    u32& color = self->color.word;
    color = TEXT_COLOR_TRANSLUCENT;
    self->voicePlaying = 0;
    self->lastLineTime = -g_hideoutEpisodeLineGap;
}

// Puts back the hideout's view as a world load ends (RunPendingWorldLoad).
void RestoreHideoutCamera(HideoutCaption* self)
{
    if (self->open != 0) {
        CameraShot* shot = (CameraShot*)FindNearestObjectById(g_currentWorld, HIDEOUT_CAMERA_OBJECT_ID, NULL);
        if (shot) {
            StartCameraShotView(shot);
        }
    }
}

// The hideout caption's updateSlide method.
void UpdateHideoutCaption(HideoutCaption* self)
{
    UpdateScreenElementSlide(self);
}

// The hideout caption's pad handler, which runs the hideout while the caption is on top. Start, or a
// missing pad, opens the options page of the pause menu, Cross or Select confirms the choice, and the
// d-pad moves it. A choice that is confirmed and reached opens the movie selector or the episode's
// warp map.
void HandleHideoutCaptionInput(HideoutCaption* self, PadRecord* pad)
{
    if (!self->hideout) {
        return;
    }
    if (!self->hideout->camera.walker) {
        return;
    }
    // Until the voice has started, poll the IOP for its reply.
    if (self->voicePlaying != 0) {
        if (CheckStreamVoicePending()) {
            PollIopCommands();
        }
        self->voicePlaying = HasStreamVoice();
    }
    if (g_letterboxElement.mode != SCREEN_ELEMENT_MODE_HIDDEN) {
        return;
    }
    if (g_binocucomScreen.sequence) {
        return;
    }
    // A pending step sequence starts first; the game saves before the welcome.
    Hideout* hideout = self->hideout;
    StateWalker* walker = hideout->camera.walker;
    if (hideout->pendingSequence) {
        if (hideout->pendingSequence == hideout->sequences[HIDEOUT_SEQUENCE_WELCOME]) {
            StartMemoryCardSave(&g_memoryCard);
        }
        TriggerStepSequence(hideout->pendingSequence);
        hideout->pendingSequence = NULL;
    }
    ShowHideoutCaptions(hideout);
    f32 arriveTimeout = HIDEOUT_ARRIVE_TIMEOUT;
    if (hideout->keyIndex == CHOICE_KEY_CONFIRMED
        && (walker->currentState == walker->targetState || arriveTimeout <= g_gameClock.time - hideout->choiceTime)) {
        s32 choice = hideout->choice;
        if (choice == CHOICE_MOVIES) {
            if (g_movieSelector.mode != SCREEN_ELEMENT_MODE_HIDDEN) {
                return;
            }
            PushStackElement(&g_elementStack, &g_movieSelector);
            return;
        }
        if (g_warpMenu.mode != SCREEN_ELEMENT_MODE_HIDDEN) {
            return;
        }
        g_warpMenu.current = g_warpMenu.pages[choice];
        PushStackElement(&g_elementStack, &g_warpMenu);
        return;
    }
    if (walker->currentState != walker->targetState) {
        return;
    }
    if ((pad->pressed & PAD_BUTTON_START)
        || (pad->connectionMode == PAD_MODE_SEARCHING && g_gameClock.time >= PAD_IDLE_CLOSE_TIME)) {
        ClearPadPressedBits(pad, PAD_BUTTON_START);
        SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_OPTIONS);
        return;
    }
    if ((pad->pressed & HIDEOUT_CONFIRM_BUTTONS) != 0) {
        ClearPadPressedBits(pad, HIDEOUT_CONFIRM_BUTTONS);
        ConfirmHideoutChoice(hideout);
        return;
    }
    MoveHideoutChoice(hideout, pad);
}

// Opens or closes the hideout caption as it becomes the top of the element stack or stops being so.
// Opening, also when the movie selector or the warp map over it closes, brings the camera back to
// the current choice.
void SetHideoutCaptionOpen(HideoutCaption* self, s32 open)
{
    if (!open == !self->open) {
        return;
    }
    if (open != 0) {
        SetHideoutChoice(self->hideout, self->hideout->choice, CHOICE_KEY_BROWSE);
        SetPadSelectFlags(PAD_SELECT_MENU);
        ResetPadStepRepeat(&g_padRecord);
    } else {
        if (self->voicePlaying != 0) {
            StopStreamVoice();
            self->voicePlaying = 0;
        }
        ClearPadSelectFlags(PAD_SELECT_MENU);
        self->vt->hide(self);
        g_locationCaption.vt->hide(&g_locationCaption);
    }
    self->open = open;
}

// The hideout caption's draw method: draws its frame, and its text centered in it and pulsing.
void DrawHideoutCaption(HideoutCaption* self)
{
    if (!self->hideout || self->text[0] == 0) {
        return;
    }
    Rgba boxColor = self->color;
    FadeColorAlpha(&boxColor, self->blend);
    MenuLayout layout(self->x, self->y, self->w, self->h, boxColor.word, TEXT_ALIGN_CENTER, TEXT_ALIGN_CENTER);

    // The frame, its color faded for the draw and then put back.
    FrameStyle* frame = self->frame;
    if (frame) {
        Rgba color = frame->color;
        frame->color.a = (u8)((f32)frame->color.a * self->blend);
        DrawFrameStyleBox(self->frame, &layout, &g_gsPacketWriter);
        self->frame->color = color;
    }
    // The text pulses between 0.9 and 1 of its scale.
    f32 pulse = Sine(g_gameClock.elapsed * 10.0f) * 0.5f + 0.5f;
    f32 scale = self->scale * ((1.0f - pulse) * 0.9f + pulse);
    PushFontScale(self->font, scale, scale);
    GameTextReader reader(self->text, self->font);
    DrawMenuText(&reader, &layout, NULL, &g_gsPacketWriter);
    PopFontScale(self->font);
}

// The movie selector's set-up method: sizes it to the title line and the grid's cells, each as wide as an
// underscore, with margins around them.
void InitMovieSelector(MovieSelector* self)
{
    SetupScreenElementText(self);
    if (IsFontLoaded(FONT_ID_COUNTER)) {
        self->frame = &g_movieSelectorStyle;
        self->frame->font = GetFontById(FONT_ID_COUNTER);
    }
    f32 height = MOVIE_SELECTOR_MARGIN_HEIGHT;
    f32 width = MOVIE_SELECTOR_MARGIN_WIDTH;
    self->font = self->font->Clone(1.0f, 1.0f);
    self->color.word = TEXT_COLOR_TRANSLUCENT;
    height = (f32)self->font->height * self->font->sy + height;
    Font* cellFont = GetFontById(FONT_ID_LEVEL_ICONS);
    PushFontScale(cellFont, MOVIE_CELL_SCALE, MOVIE_CELL_SCALE);
    width = cellFont->Width('_') * MOVIE_GRID_SIDE + width;
    height += (f32)cellFont->height * cellFont->sy * MOVIE_GRID_SIDE;
    PopFontScale(cellFont);
    SetScreenElementSize(self, width, height);
}

// Returns whether the movie selector may play a movie (Movie); 0 for one out of range.
u32 IsMovieUnlocked(u32 movie)
{
    u32 mask;
    if (movie >= MOVIE_COUNT) {
        mask = 0;
    } else {
        mask = MOVIE_BIT(movie);
    }
    return g_saveData->unlockedMovies & mask;
}

// The movie selector's pad handler: Cross plays the cursor's movie, any other button or a missing
// pad closes the selector, and the d-pad moves the cursor around the grid with wrap-around.
void HandleMovieSelectorInput(MovieSelector* self, PadRecord* pad)
{
    if ((pad->pressed & MOVIE_SELECTOR_CLOSE_BUTTONS) != 0
        || (pad->connectionMode == PAD_MODE_SEARCHING && g_gameClock.time >= PAD_IDLE_CLOSE_TIME)) {
        ClearPadPressedBits(pad, MOVIE_SELECTOR_CLOSE_BUTTONS);
        PopStackElement(&g_elementStack);
        return;
    }
    if ((pad->pressed & PAD_BUTTON_CROSS) != 0) {
        ClearPadPressedBits(pad, PAD_BUTTON_CROSS);
        if (IsMovieUnlocked(self->cursor)) {
            QueueMovieByIndex(self->cursor);
            return;
        }
        PlaySoundEffect(SOUND_EFFECT_MENU_REFUSE);
        return;
    }
    s32 stepX = GetPadHorizontalStep(pad);
    s32 stepY = GetPadVerticalStep(pad);
    if (stepX == 0 && stepY == 0) {
        return;
    }
    pad->nextStepTimeX = g_gameClock.elapsed + pad->stepDelayX;
    pad->nextStepTimeY = g_gameClock.elapsed + pad->stepDelayY;

    // Stepping off a row's end moves to the next or previous row.
    s32 row = self->cursor / MOVIE_GRID_SIDE;
    s32 column = self->cursor % MOVIE_GRID_SIDE;
    if (stepX < 0 && column == 0) {
        stepY = -1;
    }
    if (stepX > 0 && column == MOVIE_GRID_SIDE - 1) {
        stepY = 1;
    }
    // Add a whole side first so that a step of -1 stays positive before the modulo.
    s32 rowStep = stepY + MOVIE_GRID_SIDE;
    s32 columnStep = stepX + MOVIE_GRID_SIDE;
    row = (row + rowStep) % MOVIE_GRID_SIDE;
    column = (column + columnStep) % MOVIE_GRID_SIDE;
    self->cursor = row * MOVIE_GRID_SIDE + column;
    StartSoundEffect(SOUND_EFFECT_MENU_MOVE, NULL, NULL, NULL, SOUND_DEFAULT_FAR_RANGE, SOUND_DEFAULT_NEAR_RANGE, 1.0f, 0.0f,
                     0.0f, NULL, NULL);
}

// Opens or closes the movie selector as it becomes the top of the element stack or stops being so.
void SetMovieSelectorOpen(MovieSelector* self, s32 open)
{
    if (!open == !self->open) {
        return;
    }
    if (open != 0) {
        s32 movie = MOVIE_COUNT - 1;
        SetPadSelectFlags(PAD_SELECT_MENU);
        ResetPadStepRepeat(&g_padRecord);
        self->vt->show(self);
        // Bug: the search for the last movie unlocked starts from the last movie's own test instead of
        // its bit, so until that movie is unlocked the cursor starts on the first one.
        s32 mask = IsMovieUnlocked(MOVIE_COUNT - 1);
        for (; movie > 0; movie--) {
            if (g_saveData->unlockedMovies & mask) {
                break;
            }
            mask >>= 1;
        }
        self->cursor = movie;
    } else {
        ClearPadSelectFlags(PAD_SELECT_MENU);
        self->vt->hide(self);
    }
    self->open = open;
}

// Pushes the same scale for both of a font's axes.
inline void PushUniformFontScale(Font* font, f32 scale)
{
    PushFontScale(font, scale, scale);
}

// The movie selector's draw method: draws the title of the cursor's movie ("???" until it is unlocked)
// with a line under it, and the grid of letters 'a' to 'p' (an underscore for a locked movie), of which
// the one under the cursor pulses.
void DrawMovieSelector(MovieSelector* self)
{
    Rgba boxColor = self->color;
    FadeColorAlpha(&boxColor, self->blend);
    LayoutBuilder layout;
    f32 width = self->w;
    f32 height = self->h;
    s32 boxColorWord = boxColor.word;
    layout.Pos(self->x, self->y);
    layout.Size(width, height);
    {
        Rgba layoutColor;
        layoutColor.word = boxColorWord;
        Rgba* color = &layoutColor;
        layout.Color(color);
#ifdef VERSION_EU
        layout.SetLines(NULL);
        layout.SetVerticalAlign(TEXT_ALIGN_CENTER);     // PAL's horizontal alignment (text_box_layout.h)
        layout.SetVerticalPlacement(TEXT_ALIGN_START);
#else
        layout.SetHorizontalAlign(TEXT_ALIGN_CENTER);
        layout.SetVerticalAlign(TEXT_ALIGN_START);
#endif
    }
    // The frame, its color faded for the draw and then put back.
    FrameStyle* frame = self->frame;
    if (frame) {
        Rgba color = frame->color;
        frame->color.a = (u8)((f32)frame->color.a * self->blend);
        DrawFrameStyleBox(self->frame, &layout, &g_gsPacketWriter);
        self->frame->color = color;
    }
#ifdef VERSION_EU
    u16* title = GetTextTableEntry(PAL_TEXT_LOCKED_MOVIE_TITLE);
    if (IsMovieUnlocked(self->cursor)) {
        title = GetMovieTitle(self->cursor);
    }
    PalTextReader reader(title, self->font, 0);
    DrawWrappedAlignedText(&reader, &layout, NULL, &g_gsPacketWriter);
#else
    const char* title = "???";
    if (IsMovieUnlocked(self->cursor)) {
        title = GetMovieTitle(self->cursor);
    }
    DrawFontString(self->font, title, &layout, NULL, &g_gsPacketWriter);
#endif
    TextBoxLayout* textLayout = &layout;
    // The grid starts under the title. Each letter is centered on its cell.
    f32 columnGap = MOVIE_GRID_COLUMN_GAP;
    f32 rowGap = MOVIE_GRID_ROW_GAP;
    Font* cellFont = GetFontById(FONT_ID_LEVEL_ICONS);
    PushUniformFontScale(cellFont, MOVIE_CELL_SCALE);
    f32 cellWidth = cellFont->Width('_');
    f32 cellHeight = (f32)cellFont->height * cellFont->sy;
    f32 firstRowY = self->y + (f32)self->font->height * self->font->sy + rowGap + cellHeight * 0.5f;
    f32 firstColumnX = self->x + columnGap + cellWidth * 0.5f;
    f32 columnPitch = cellFont->Width('_') + columnGap;
    f32 rowPitch = (f32)cellFont->height * cellFont->sy + rowGap;
    layout.w = 0;
    layout.h = 0;
    textLayout->horizontalAlign = TEXT_ALIGN_CENTER;
    textLayout->verticalAlign = TEXT_ALIGN_CENTER;
    for (s32 row = 0; row < MOVIE_GRID_SIDE; row++) {
        f32 y = firstRowY + (f32)row * rowPitch;
        for (s32 column = 0; column < MOVIE_GRID_SIDE; column++) {
            f32 x = firstColumnX + (f32)column * columnPitch;
            s32 movie = row * MOVIE_GRID_SIDE + column;
            char letter[2] = { IsMovieUnlocked(movie) ? 'a' + movie : '_', 0 };
            layout.x = x;
            layout.y = y;
            f32 factor = 1.0f;
            if (movie == self->cursor) {
                factor = (factor - (Sine(g_gameClock.elapsed * 10.0f) * 0.5f + 0.5f)) * 0.1f + factor;
            }
            f32 scale = self->blend * (factor * MOVIE_CELL_SCALE);
            PushFontScale(cellFont, scale, scale);
            DrawFontString(cellFont, letter, &layout, NULL, &g_gsPacketWriter);
            PopFontScale(cellFont);
        }
    }
    PopFontScale(cellFont);
    s32 lineY = ScreenToGs::Y(self->y + (f32)self->font->height * self->font->sy + -1.0f);
    Rgba lineColor = g_movieSelectorStyle.color;
    DrawLineSegment(ScreenToGs::X(self->x), lineY, 0, ScreenToGs::X(self->x + self->w), lineY, 0, &lineColor, 0);
}

// An episode display's souvenirs, by level index.
ObjectLink g_souvenirDisplayLinks[EPISODE_LEVEL_COUNT] = {
    { OBJECT_LINK_OPTIONAL, SOUVENIR_INTRO_ID, offsetof(SouvenirDisplay, souvenirs[0]) },
    { OBJECT_LINK_OPTIONAL, SOUVENIR_HUB_ID, offsetof(SouvenirDisplay, souvenirs[1]) },
    { OBJECT_LINK_OPTIONAL, SOUVENIR_KEY_LEVEL_1_ID, offsetof(SouvenirDisplay, souvenirs[2]) },
    { OBJECT_LINK_OPTIONAL, SOUVENIR_KEY_LEVEL_2_ID, offsetof(SouvenirDisplay, souvenirs[3]) },
    { OBJECT_LINK_OPTIONAL, SOUVENIR_KEY_LEVEL_3_ID, offsetof(SouvenirDisplay, souvenirs[4]) },
    { OBJECT_LINK_OPTIONAL, SOUVENIR_KEY_LEVEL_4_ID, offsetof(SouvenirDisplay, souvenirs[5]) },
    { OBJECT_LINK_OPTIONAL, SOUVENIR_KEY_LEVEL_5_ID, offsetof(SouvenirDisplay, souvenirs[6]) },
    { OBJECT_LINK_OPTIONAL, SOUVENIR_KEY_LEVEL_6_ID, offsetof(SouvenirDisplay, souvenirs[7]) },
    { OBJECT_LINK_OPTIONAL, SOUVENIR_BOSS_ID, offsetof(SouvenirDisplay, souvenirs[8]) },
};
// The hideout's links: the walkers' graphs, the start animations and panels of episodes 1 to 5, and
// Bentley's step sequences.
#define HIDEOUT_SEQUENCE_LINK (OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START)
ObjectLink g_hideoutLinks[18] = {
    { 0, HIDEOUT_CAMERA_GRAPH_ID, offsetof(Hideout, camera.graph) },
    { 0, HIDEOUT_BENTLEY_GRAPH_ID, offsetof(Hideout, bentley.graph) },
    { 0, HIDEOUT_MURRAY_PLACE_GRAPH_ID, offsetof(Hideout, murrayPlace.graph) },
    { OBJECT_LINK_SEARCH_WORLD, HIDEOUT_MURRAY_GRAPH_ID, offsetof(Hideout, murray.graph) },
    { 0, HIDEOUT_EPISODE_1_START_CLIP, offsetof(Hideout, episodeStartAnimations[1]) },
    { 0, HIDEOUT_EPISODE_2_START_CLIP, offsetof(Hideout, episodeStartAnimations[2]) },
    { 0, HIDEOUT_EPISODE_3_START_CLIP, offsetof(Hideout, episodeStartAnimations[3]) },
    { 0, HIDEOUT_EPISODE_4_START_CLIP, offsetof(Hideout, episodeStartAnimations[4]) },
    { 0, HIDEOUT_EPISODE_5_START_CLIP, offsetof(Hideout, episodeStartAnimations[5]) },
    { OBJECT_LINK_SEARCH_WORLD, HIDEOUT_EPISODE_1_PANEL_ID, offsetof(Hideout, episodePanels[0]) },
    { OBJECT_LINK_SEARCH_WORLD, HIDEOUT_EPISODE_2_PANEL_ID, offsetof(Hideout, episodePanels[1]) },
    { OBJECT_LINK_SEARCH_WORLD, HIDEOUT_EPISODE_3_PANEL_ID, offsetof(Hideout, episodePanels[2]) },
    { OBJECT_LINK_SEARCH_WORLD, HIDEOUT_EPISODE_4_PANEL_ID, offsetof(Hideout, episodePanels[3]) },
    { OBJECT_LINK_SEARCH_WORLD, HIDEOUT_EPISODE_5_PANEL_ID, offsetof(Hideout, episodePanels[4]) },
    { HIDEOUT_SEQUENCE_LINK, SEQUENCE_LEVEL_INTRO,
      offsetof(Hideout, sequences[HIDEOUT_SEQUENCE_WELCOME]) },
    { HIDEOUT_SEQUENCE_LINK, SEQUENCE_STORY_FINISHED,
      offsetof(Hideout, sequences[HIDEOUT_SEQUENCE_STORY_FINISHED]) },
    { HIDEOUT_SEQUENCE_LINK, SEQUENCE_VAULTS_OPENED,
      offsetof(Hideout, sequences[HIDEOUT_SEQUENCE_VAULTS_OPENED]) },
    { HIDEOUT_SEQUENCE_LINK, SEQUENCE_SPRINTS_BEATEN,
      offsetof(Hideout, sequences[HIDEOUT_SEQUENCE_SPRINTS_BEATEN]) },
};
// By choice.
ChoiceKeys g_hideoutChoiceKeys[] = {
    { HIDEOUT_MOVIES_BROWSE, HIDEOUT_MOVIES_CONFIRMED },
    { HIDEOUT_EPISODE_1_BROWSE, HIDEOUT_EPISODE_1_CONFIRMED },
    { HIDEOUT_EPISODE_2_BROWSE, HIDEOUT_EPISODE_2_CONFIRMED },
    { HIDEOUT_EPISODE_3_BROWSE, HIDEOUT_EPISODE_3_CONFIRMED },
    { HIDEOUT_EPISODE_4_BROWSE, HIDEOUT_EPISODE_4_CONFIRMED },
    { HIDEOUT_EPISODE_5_BROWSE, HIDEOUT_EPISODE_5_CONFIRMED },
};
// The voice line of each episode not entered yet, by choice: in PAL an index of the world's voice
// keys (GetWorldVoiceKey).
#ifdef VERSION_EU
s32 g_hideoutEpisodeLines[] = { -1, 0, 1, 2, 3, 4 };
#else
DiscFileKey g_hideoutEpisodeLines[] = {
    { 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0x635DE216, 0x4EC49A4B, 0xE334472E, 0xCEF69512, 0x21FD26D6, 0x635CED13, 0xE33445A7, 0x4EC400FB },
    { 0x3FB4CB9D, 0xE4C59CDC, 0xB54DAA16, 0x74DAA291, 0x4E0ADF39, 0x3FB04A25, 0xB54DA89D, 0xE4C5FF1C },
    { 0x51EAF76B, 0xB417FD43, 0x999B48BC, 0xA609B70E, 0x7503D2C5, 0x51EAB865, 0x999B4A34, 0xB41790D3 },
    { 0xA46F3D2E, 0x368721CE, 0xF314B84E, 0x702E7249, 0x5011BB12, 0xA47BDDCC, 0xF314BAC4, 0x3687A2FE },
    { 0x4BEF3327, 0x61E51B24, 0x2E2955B0, 0xFEF61D5D, 0x4AC1B015, 0x4BE71C67, 0x2E29573C, 0x61E5EF04 }
};
// The one-time line of an episode already entered (PAL's is HIDEOUT_CHOICE_LINE_VOICE_KEY).
DiscFileKey g_hideoutEnteredEpisodeLine = { 0xAD5AA16C, 0xC4D11624, 0x183E0989, 0x9870DBBF, 0xC74A50B2,
                                           0xAD59F526, 0x183E0BF2, 0xC4D06934 };
#endif
// The least time between two episode lines, in seconds.
f32 g_hideoutEpisodeLineGap = 20.0f;
f32 g_hideoutUnusedLockedScale = 0.5f;
RampProfile g_hideoutUnusedScaleRamp = { 2.0f, 0.0f, 0.1f, 0.0f };
BuiltFrameStyle g_hideoutCaptionStyle(FRAME_BOX_OUTLINED, 2, 1, 0.3f);
f32 g_movieSelectorUnusedLockedScale = 0.5f;
BuiltFrameStyle g_movieSelectorStyle(FRAME_BOX_OUTLINED, 2, 1, 0.3f);
