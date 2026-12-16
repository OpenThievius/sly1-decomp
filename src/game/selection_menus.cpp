// SPDX-License-Identifier: CC0-1.0
// The hideout's choices, the hideout caption and Bentley's movie
// selector (three pick-one screens, each with its input, opening and drawing), and the box styles
// its static initializer builds. Its name is ours, after that role.
#include "common.h"
#include "sound_effect_id.h"
#include "frame_style_box.h"
#include "key_record.h"
#include "game_clock.h"
#include "screen_fade.h"
#include "movie.h"
#include "pause_menu_page.h"
#include "hit_request.h"
#include "placed_object.h"
#include "attachment.h"
#include "value_range.h"
#include "state_walker.h"
#include "hideout.h"
#include "souvenir_display.h"
#include "screen_element.h"
#include "element_stack.h"
#include "packet_writer.h"
#include "font.h"
#include "screen_to_gs.h"
#include "text_reader.h"
#include "game_progress.h"
#include "level_info.h"
#include "pad_record.h"
#include "globals.h"
#include "world.h"
#include "shapes.h"
#include "object_finder.h"
#include "layout_builder.h"
#include "font_frame.h"
#include "memory_card.h"
#include "object_link.h"
#include "functions/iop_commands.h"
#include "functions/memory_card.h"
#include "functions/oscillator.h"
#include "functions/pad_input.h"
#include "functions/placed_object.h"
#include "functions/step_sequence.h"
#include "functions/screen_element.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/element_stack.h"
#include "functions/screen_fade.h"
#include "functions/world.h"
#include "functions/font.h"
#include "functions/game_progress.h"
#include "functions/movie_player.h"
#ifdef VERSION_EU
#include "pal_text_reader.h"
#include "pal_text.h"
#endif

// The hideout's choices: 0 is Bentley's movie selector, 1 to 5 the five episodes.
#define CHOICE_MOVIES 0
#define CHOICE_LAST_EPISODE 5
#define CHOICE_NONE -1                  // choice after loading, before the first is set
#define CHOICE_KEY_BROWSE 0             // keyIndex: walker 0 stands at the choice while the player browses
#define CHOICE_KEY_CONFIRMED 1          // keyIndex: the choice is confirmed
// The souvenir displays 0x515..0x519 stand for episodes 1 to 5. A souvenir's first word is its
// class descriptor, and that descriptor's word 6 (+0x18) is its addToParent method: calling it
// puts the souvenir into its parent's list, so it shows.
#define SOUVENIR_DISPLAY_FIRST_EPISODE_ID 0x515
#define SOUVENIR_DISPLAY_EPISODE_COUNT 5
#define SOUVENIR_DISPLAY_BOSS_SOUVENIR 8
#define SOUVENIR_DESCRIPTOR_ADD_TO_PARENT 6
// The camera shot the open hideout caption hands the camera back to [inference: the hideout view].
#define HIDEOUT_CAMERA_OBJECT_ID 0x4FD
#define HIDEOUT_TEXT_COLOR 0xDF7F7F7F         // RGBA bytes 7F 7F 7F DF
#define PAD_IDLE_CLOSE_TIME 5.0f                // level-clock seconds after which a menu with no pad closes
#define HIDEOUT_CONFIRM_BUTTONS (PAD_BUTTON_SELECT | PAD_BUTTON_CROSS)
#define MOVIE_SELECTOR_CLOSE_BUTTONS                                                                \
    (PAD_BUTTON_START | PAD_BUTTON_SELECT | PAD_BUTTON_SQUARE | PAD_BUTTON_CIRCLE | PAD_BUTTON_TRIANGLE)
// The movie selector's grid: 4 by 4 cells, one per movie.
#define MOVIE_GRID_SIDE 4
#define MOVIE_CELL_SCALE 1.3f                   // font 4's scale for the grid's letters
#define MOVIE_SELECTOR_MARGIN_WIDTH 90.0f       // the box's room around the grid
#define MOVIE_SELECTOR_MARGIN_HEIGHT 60.0f
#define MOVIE_GRID_COLUMN_GAP 18.0f             // between the grid's cells
#define MOVIE_GRID_ROW_GAP 12.0f

// The two states of a choice in the hideout's state graphs (g_hideoutChoiceKeys), indexed by
// keyIndex: the one walker 0 stands at while the choice is browsed, the one it goes to when the
// choice is confirmed (also where it starts on the first choice, and where Murray's walker 3 goes
// when his choice is confirmed).
union ChoiceKeys {
    struct { s32 browseKey; s32 confirmKey; };
    s32 keys[2];
};

extern ChoiceKeys g_hideoutChoiceKeys[6];
extern BuiltFrameStyle g_hideoutCaptionFrame;
extern BuiltFrameStyle g_movieSelectorFrame;

#include "functions/pause_menu.h"
#include "functions/effect_spawner.h"
#include "functions/game_clock.h"
#include "functions/render_frame.h"
#include "functions/screen_element_set.h"
#include "functions/selection_menus.h"
#include "functions/sine.h"

// Fades a color by a blend: scales its alpha.
inline void FadeColorAlpha(Rgba* color, f32 blend)
{
    color->a = (u8)((f32)color->a * blend);
}

// The souvenir display's start method (class 0x6A), after loading: starts the placed object and
// resolves its nine souvenir links. The displays 0x515 to 0x519 stand for episodes 1 to 5 in the
// hideout: souvenir i of one is shown (added to its parent) when level i of the episode is done
// (its key found, or for a level without a key, visited), and the ninth when the episode's boss
// is beaten.
void StartSouvenirDisplay(SouvenirDisplay* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, 9, g_souvenirDisplayLinks.links);

    // The five episode displays show their souvenirs by the save's progress.
    if ((u32)(self->id - SOUVENIR_DISPLAY_FIRST_EPISODE_ID) < SOUVENIR_DISPLAY_EPISODE_COUNT) {
        s32 episode = self->id - (SOUVENIR_DISPLAY_FIRST_EPISODE_ID - 1);
        s32 episodeLevelBase = episode << 8;

        for (s32 i = 0; i < 9; i++) {
            if (self->souvenirs[i] == NULL) {
                continue;
            }
            s32 done;
            // The ninth souvenir: the boss; the others: level i's key, or its visit for a keyless
            // one.
            if (i == SOUVENIR_DISPLAY_BOSS_SOUVENIR) {
                done = g_saveData->episodes[episode].flags & EPISODE_FLAG_BOSS_BEATEN;
            } else {
                s32 levelId = episodeLevelBase | i;
                u32 levelHas = GetLevelFlags(levelId);
                LevelRecord* level = GetLevelRecord(levelId);
                if ((levelHas & LEVEL_FLAG_KEY) != 0) {
                    done = level->bits & LEVEL_FLAG_KEY;
                } else {
                    done = level->bits & LEVEL_FLAG_VISITED;
                }
            }
            if (done != 0) {
                Souvenir* souvenir = self->souvenirs[i];
                souvenir->descriptor[SOUVENIR_DESCRIPTOR_ADD_TO_PARENT](souvenir);
            }
        }
    }
}

// The hideout's choice screen, queued by StartHideout: creates the state walkers of the four walker
// slots that have a graph, finds the last choice the cursor reaches from the save, shows the
// objects of the episodes already entered, picks the first step sequence whose condition holds as
// pending, and selects the starting choice; then stands walkers 2 and 3 at Murray's choice and
// pushes the hideout caption, which then runs the choice from the pad (HandleHideoutCaptionInput).
//
// US: lastChoice is the episode after the last open one (at most 5; an episode is open once the
// boss of the one before is beaten or it has been entered), and Murray stands there, so the
// cursor reaches the next locked episode and shows "Murray" there; once episode 5 is open
// (episode 4's boss beaten, or episode 5 entered) Murray stands at Bentley's choice instead.
#ifdef VERSION_EU
// PAL: lastChoice is the last open episode itself (the countdown tests the episode before it for
// EPISODE_FLAG_BOSS_BEATEN and its own for EPISODE_FLAG_VISITED, where US looks one episode
// lower), the start choice falls back one episode at most, and Murray's walkers always stand at
// Bentley's choice, so no locked episode is ever reached.
void SetupHideoutChoices(Hideout* self)
{
    // The walkers of the slots that have a state graph
    if (self->walkers[0].graph) self->walkers[0].walker = CreateStateWalker((StateGraph*)self->walkers[0].graph, NULL, -1, 0);
    if (self->walkers[1].graph) self->walkers[1].walker = CreateStateWalker((StateGraph*)self->walkers[1].graph, NULL, -1, 0);
    if (self->walkers[2].graph) self->walkers[2].walker = CreateStateWalker((StateGraph*)self->walkers[2].graph, NULL, -1, 0);
    if (self->walkers[3].graph) self->walkers[3].walker = CreateStateWalker((StateGraph*)self->walkers[3].graph, NULL, -1, ANIMATION_PLAYER_FOLLOW_CURVES);
    // The last choice the cursor reaches: step back from 5 while neither the boss of the episode
    // before is beaten nor this episode entered.
    self->lastChoice = CHOICE_LAST_EPISODE;
    for (;;) {
        s32 choice = self->lastChoice;
        if (choice < 2) break;
        s32 previous = choice - 1;
        if (g_saveData->episodes[previous].flags & EPISODE_FLAG_BOSS_BEATEN) break;
        if (g_saveData->episodes[choice].flags & EPISODE_FLAG_VISITED) break;
        self->lastChoice = previous;
    }
    // Show the objects of the episodes already entered.
    for (s32 i = 1; i <= self->lastChoice; i++) {
        BaseObject* episodeObject = self->episodeObjects[i - 1];
        if (episodeObject && (g_saveData->episodes[i].flags & EPISODE_FLAG_VISITED)) episodeObject->desc->addToParent(episodeObject);
    }
    // The first step sequence still to play whose condition holds: sequence 0 always; 1, 2 and 3
    // once the story is finished, every vault opened and every sprint beaten (the LEVEL_FLAG_KEY,
    // LEVEL_FLAG_VAULT and LEVEL_FLAG_SPRINT bits of ComputeCompletedGoals). The first one played
    // saves to the memory card before it starts (HandleHideoutCaptionInput).
    self->pendingSequence = NULL;
    for (s32 i = 0; i < 4; i++) {
        ChoiceSequence* sequence = self->sequences[i];
        if (sequence && *sequence->playedSlot == 0) {
            s32 holds = 0;
            switch (i) {
            case 0: holds = 1; break;
            case 1: holds = ComputeCompletedGoals() >> 1; holds &= 1; break;
            case 2: holds = ComputeCompletedGoals() >> 2; holds &= 1; break;
            case 3: holds = ComputeCompletedGoals() >> 3; holds &= 1; break;
            }
            if (holds) {
                self->pendingSequence = sequence;
                break;
            }
        }
    }
    // The starting choice: Bentley when a sequence is pending, else the episode just left when it
    // was entered, else the last choice, or the one before it when the last is not yet entered.
    s32 startChoice;
    if (self->pendingSequence) {
        startChoice = CHOICE_MOVIES;
    } else if (g_previousEpisodeIndex != -1 && (g_saveData->episodes[g_previousEpisodeIndex].flags & EPISODE_FLAG_VISITED)) {
        startChoice = g_previousEpisodeIndex;
    } else {
        s32 last = self->lastChoice;
        startChoice = last;
        if ((g_saveData->episodes[last].flags & EPISODE_FLAG_VISITED) == 0) startChoice = last - 1;
    }
    SetHideoutChoice(self, startChoice, CHOICE_KEY_BROWSE);
    // Walkers 2 and 3 (Murray) stand at Bentley's choice.
    if (self->walkers[2].walker || self->walkers[3].walker) {
        self->murrayChoice = CHOICE_MOVIES;
        if (self->walkers[2].walker) {
            s32 key = g_hideoutChoiceKeys[self->murrayChoice].browseKey;
            TeleportStateWalker(self->walkers[2].walker, key);
        }
        if (self->walkers[3].walker) {
            s32 key = g_hideoutChoiceKeys[self->murrayChoice].browseKey;
            TeleportStateWalker(self->walkers[3].walker, key);
        }
    }
    PushStackElement(&g_elementStack, &g_hideoutCaptionText);
}
#else
void SetupHideoutChoices(Hideout* self)
{
    // The walkers of the slots that have a state graph
    if (self->walkers[0].graph) self->walkers[0].walker = CreateStateWalker((StateGraph*)self->walkers[0].graph, NULL, -1, 0);
    if (self->walkers[1].graph) self->walkers[1].walker = CreateStateWalker((StateGraph*)self->walkers[1].graph, NULL, -1, 0);
    if (self->walkers[2].graph) self->walkers[2].walker = CreateStateWalker((StateGraph*)self->walkers[2].graph, NULL, -1, 0);
    if (self->walkers[3].graph) self->walkers[3].walker = CreateStateWalker((StateGraph*)self->walkers[3].graph, NULL, -1, ANIMATION_PLAYER_FOLLOW_CURVES);
    // The last choice the cursor reaches: step back from 5 while neither the boss two episodes
    // before is beaten nor the episode before entered, so that it stops one past the last open
    // episode.
    self->lastChoice = CHOICE_LAST_EPISODE;
    for (;;) {
        s32 choice = self->lastChoice;
        if (choice < 3) break;
        if (g_saveData->episodes[choice - 2].flags & EPISODE_FLAG_BOSS_BEATEN) break;
        s32 previous = choice - 1;
        if (g_saveData->episodes[previous].flags & EPISODE_FLAG_VISITED) break;
        self->lastChoice = previous;
    }
    // Show the objects of the episodes already entered.
    for (s32 i = 1; i <= self->lastChoice; i++) {
        BaseObject* episodeObject = self->episodeObjects[i - 1];
        if (episodeObject && (g_saveData->episodes[i].flags & EPISODE_FLAG_VISITED)) episodeObject->desc->addToParent(episodeObject);
    }
    // The first step sequence still to play whose condition holds: sequence 0 always; 1, 2 and 3
    // once the story is finished, every vault opened and every sprint beaten (the LEVEL_FLAG_KEY,
    // LEVEL_FLAG_VAULT and LEVEL_FLAG_SPRINT bits of ComputeCompletedGoals). The first one played
    // saves to the memory card before it starts (HandleHideoutCaptionInput).
    self->pendingSequence = NULL;
    for (s32 i = 0; i < 4; i++) {
        ChoiceSequence* sequence = self->sequences[i];
        if (sequence && *sequence->playedSlot == 0) {
            s32 holds = 0;
            switch (i) {
            case 0: holds = 1; break;
            case 1: holds = ComputeCompletedGoals() >> 1; goto mask;
            case 2: holds = ComputeCompletedGoals() >> 2; goto mask;
            case 3: holds = ComputeCompletedGoals() >> 3;
            mask: holds &= 1; break;
            default: break;
            }
            if (holds) {
                self->pendingSequence = sequence;
                break;
            }
        }
    }
    // The starting choice: Bentley when a sequence is pending, else the episode just left when it
    // was entered, else the newest episode entered: two before the last choice when the one before
    // it is not entered yet, else the one before it when the last is not entered, else the last.
    s32 startChoice;
    if (self->pendingSequence) {
        startChoice = CHOICE_MOVIES;
    } else {
        s32 previousEpisode = g_previousEpisodeIndex;
        if (previousEpisode != -1 && (g_saveData->episodes[previousEpisode].flags & EPISODE_FLAG_VISITED)) {
            startChoice = previousEpisode;
        } else {
            s32 last = self->lastChoice;
            if ((g_saveData->episodes[last - 1].flags & EPISODE_FLAG_VISITED) == 0) {
                startChoice = last - 2;
            } else if ((g_saveData->episodes[last].flags & EPISODE_FLAG_VISITED) == 0) {
                startChoice = last - 1;
            } else {
                startChoice = last;
            }
        }
    }
    SetHideoutChoice(self, startChoice, CHOICE_KEY_BROWSE);
    // Walkers 2 and 3 (Murray) stand at the last choice (the next locked episode), or at Bentley's
    // once episode 5 is open (episode 4's boss beaten, or episode 5 entered).
    if (self->walkers[2].walker || self->walkers[3].walker) {
        startChoice = self->lastChoice;
        if (startChoice != CHOICE_LAST_EPISODE) {
            self->murrayChoice = startChoice;
        } else {
            if (g_saveData->episodes[4].flags & EPISODE_FLAG_BOSS_BEATEN) self->murrayChoice = CHOICE_MOVIES;
            else if (g_saveData->episodes[5].flags & EPISODE_FLAG_VISITED) self->murrayChoice = CHOICE_MOVIES;
            else self->murrayChoice = startChoice;
        }
        if (self->walkers[2].walker) TeleportStateWalker(self->walkers[2].walker, g_hideoutChoiceKeys[self->murrayChoice].browseKey);
        if (self->walkers[3].walker) TeleportStateWalker(self->walkers[3].walker, g_hideoutChoiceKeys[self->murrayChoice].browseKey);
    }
    PushStackElement(&g_elementStack, &g_hideoutCaptionText);
}
#endif

// The hideout's start method (class 0x69), after loading: starts the placed object, sets the
// two-bit field at bits 40-41 of its flags to 1 (as InitLight clears it; its meaning is not
// known), records it in the hideout caption (g_hideoutCaptionText.hideout, HideoutCaption::hideout),
// puts the element stack in its hideout state (also the state play resumes as, so warps count from
// the hideout, GetCurrentWarpEntry), resolves its links (g_hideoutLinks) and queues the setup of
// its choices for after the level has started.
void StartHideout(Hideout* self)
{
    StartPlacedObject(self);
    self->flags = (self->flags & ~PLACED_FLAG_GROUP_MODE_MASK) | PLACED_FLAG_GROUP_FORCE_ON;
    g_hideoutCaptionText.hideout = self;
    g_elementStack.resumeState = ELEMENT_STACK_HIDEOUT;
    SetElementStackState(&g_elementStack, ELEMENT_STACK_HIDEOUT);
    ResolveObjectLinks(self, 0x12, g_hideoutLinks);
    self->choice = CHOICE_NONE;
    AppendQueuedCall(self->world, (void*)SetupHideoutChoices, self, 0, 0);
}

// Updates the two captions for the current choice, every frame of the hideout caption's input:
// the copied text caption shows a name once walker 0 has arrived ("Bentley" for the movies,
// the episode's counts for one entered, "Murray" for Murray's choice, otherwise empty), and the
// hideout caption shows "Press X to Start Mission!" for an episode not yet entered, or is hidden.
#ifdef VERSION_EU
// PAL: the names and the prompt come from the text table (GetTextTableEntry), and the empty
// label and the done episode go through PAL's own SetScreenElementByteText and
// SetEpisodeSummaryWideText.
void ShowHideoutCaptions(Hideout* self)
{
    s32 canStart = 0;
    StateWalker* walker = self->walkers[0].walker;

    // The name caption, once the walker has arrived.
    if (walker->currentState != walker->targetState) {
        SetScreenElementByteText(&g_copiedTextCaption, "");
    } else if (self->choice == CHOICE_MOVIES) {
        g_copiedTextCaption.vt->setText(&g_copiedTextCaption, GetTextTableEntry(PAL_TEXT_BENTLEY));
    } else {
        s32 flags = g_saveData->episodes[self->choice].flags;
        if (flags & EPISODE_FLAG_VISITED) {
            SetEpisodeSummaryWideText(&g_copiedTextCaption, self->choice);
        } else if (self->choice == self->murrayChoice) {
            g_copiedTextCaption.vt->setText(&g_copiedTextCaption, GetTextTableEntry(PAL_TEXT_MURRAY));
        } else {
            canStart = 1;
            SetScreenElementByteText(&g_copiedTextCaption, "");
        }
    }

    SetScreenElementHoldTime(&g_copiedTextCaption, 0.0f);
    g_copiedTextCaption.announce = 0;
    g_copiedTextCaption.vt->show(&g_copiedTextCaption);

    // The start prompt, for an episode that can be started.
    if (canStart != 0) {
        g_hideoutCaptionText.vt->setText(&g_hideoutCaptionText, GetTextTableEntry(PAL_TEXT_START_MISSION));
        g_hideoutCaptionText.vt->show(&g_hideoutCaptionText);
    } else {
        g_hideoutCaptionText.vt->hide(&g_hideoutCaptionText);
    }
}
#else
void ShowHideoutCaptions(Hideout* self)
{
    s32 canStart = 0;
    StateWalker* walker = self->walkers[0].walker;

    // The name caption, once the walker has arrived.
    if (walker->currentState != walker->targetState) {
        g_copiedTextCaption.vt->setText(&g_copiedTextCaption, "");
    } else if (self->choice == CHOICE_MOVIES) {
        g_copiedTextCaption.vt->setText(&g_copiedTextCaption, "Bentley");
    } else {
        s32 flags = g_saveData->episodes[self->choice].flags;
        if (flags & EPISODE_FLAG_VISITED) {
            SetEpisodeSummaryText(&g_copiedTextCaption, self->choice);
        } else if (self->choice == self->murrayChoice) {
            g_copiedTextCaption.vt->setText(&g_copiedTextCaption, "Murray");
        } else {
            canStart = 1;
            g_copiedTextCaption.vt->setText(&g_copiedTextCaption, "");
        }
    }

    SetScreenElementHoldTime(&g_copiedTextCaption, 0.0f);
    g_copiedTextCaption.announce = 0;
    g_copiedTextCaption.vt->show(&g_copiedTextCaption);

    // The start prompt, for an episode that can be started.
    if (canStart != 0) {
        g_hideoutCaptionText.vt->setText(&g_hideoutCaptionText, "Press &2X&. to Start Mission!");
        g_hideoutCaptionText.vt->show(&g_hideoutCaptionText);
    } else {
        g_hideoutCaptionText.vt->hide(&g_hideoutCaptionText);
    }
}
#endif

// Moves the choice one step left or right with the pad's horizontal step; at an end it wraps
// around only when the cursor reaches episode 5 (lastChoice is the last episode), otherwise it
// stays.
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
    } else if (0.0f < direction) {
        if (choice >= last) {
            choice = wraps ? 0 : choice;
        } else {
            choice++;
        }
    }
    SetHideoutChoice(self, choice, CHOICE_KEY_BROWSE);
}

// Confirms the current choice (Cross or Select on the hideout caption). An episode not yet
// entered, other than Murray's: unlocks its movie, plays its start animation, and unless that
// animation has a screen fade of its own, fades to the episode's level 0 (when its key names a
// world) and pops the caption. Murray's choice sends walker 3 to its confirm state and stops there;
// every other choice (the movies, an episode already entered, one just started) then moves walker
// 0 to the choice's confirm state, where HandleHideoutCaptionInput opens the movie selector or the
// episode's warp map.
void ConfirmHideoutChoice(Hideout* self)
{
    s32 walkToConfirmed = 1;
    s32 choice = self->choice;
    if (choice != CHOICE_MOVIES && (g_saveData->episodes[choice].flags & EPISODE_FLAG_VISITED) == 0) {
        if (choice != self->murrayChoice) {
            s32 popCaption = 1;
            Animation* animation;
            UnlockEpisodeMovie(choice);
            animation = self->episodeStartAnimations[self->choice];
            if (animation != NULL) {
                CreateAnimationPlayerWithoutPresetTargets(animation, self, 0.0f, 1.0f, 0, NULL);
                animation = self->episodeStartAnimations[self->choice];
            }
            // An animation with a screen fade of its own (HasAnimationScreenFade) leads into the
            // episode by itself; otherwise fade to the episode's first level (level 0) when its key
            // names a world: words 1 and 7 differ, the sector range RunPendingWorldLoad reads from
            // their XOR (every key of g_levelInfos passes).
            if (animation == NULL || HasAnimationScreenFade(animation) == 0) {
                const IdentityKey* firstLevel = LookupLevelInfo(self->choice << 8);
                s32 hasLevel = 0;
                if (firstLevel != NULL) {
                    hasLevel = (firstLevel->signedWords[1] != firstLevel->signedWords[7]);
                }
                if (hasLevel) {
                    StartLevelFade(firstLevel, -1, SCREEN_FADE_STYLE_SLOW);
                } else {
                    popCaption = 0;
                }
            }
            if (popCaption) {
                PopStackElement(&g_elementStack);
            }
        } else {
            // Murray's choice: send walker 3 to its target instead.
            StateWalker* murrayWalker = self->walkers[3].walker;
            walkToConfirmed = 0;
            if (murrayWalker != NULL) {
                SetStateWalkerTarget(murrayWalker, g_hideoutChoiceKeys[choice].confirmKey);
            }
        }
    }
    if (walkToConfirmed) {
        SetHideoutChoice(self, self->choice, CHOICE_KEY_CONFIRMED);
    }
}

// Selects a choice and key index (nothing if both are unchanged): plays a voice line for an
// episode other than Murray's (a one-time line once it is entered, else the episode's own line,
// no sooner than g_hideoutChoiceSoundGap seconds after the last), sends walker 0 to that state of
// the choice (on the first choice after loading, when it is an episode, it is put at the choice's
// confirm state and walks back to its browse state), and records the choice and the time.
#ifdef VERSION_EU
// PAL: picks a sound through GetLoadedKeyRecord, by the id g_hideoutChoiceSounds holds
// (include/key_record.h), where US takes the record's address from that table.
void SetHideoutChoice(Hideout* self, s32 choice, s32 keyIndex)
{
    if (choice == self->choice && keyIndex == self->keyIndex) return;
    // The voice line for an episode: the one-time line (id 5) once it is entered, else its own.
    if (choice != self->murrayChoice && choice > 0) {
        KeyRecord* line = NULL;
        if (g_saveData->episodes[choice].flags & EPISODE_FLAG_VISITED) {
            if (!(g_saveData->optionFlags & GAME_OPTION_CHOICE_LINE_PLAYED)) {
                line = GetLoadedKeyRecord(5);
                g_saveData->optionFlags |= GAME_OPTION_CHOICE_LINE_PLAYED;
            }
        } else {
            HideoutCaption* caption = &g_hideoutCaptionText;
            if (g_hideoutChoiceSoundGap <= g_gameClock.time - caption->lastLineTime) {
                line = GetLoadedKeyRecord(g_hideoutChoiceSounds[choice]);
                caption->lastLineTime = g_gameClock.time;
            }
        }
        if (line) {
            StartStreamVoice(line);
            g_hideoutCaptionText.voicePlaying = HasStreamVoice();
        }
    }
    // Send walker 0 toward the choice's key (teleporting it on the first choice).
    StateWalker* walker = self->walkers[0].walker;
    if (walker) {
        if (self->choice == CHOICE_NONE) {
            if (choice != CHOICE_MOVIES) {
                TeleportStateWalker(walker, g_hideoutChoiceKeys[choice].confirmKey);
                SetStateWalkerTarget(self->walkers[0].walker, g_hideoutChoiceKeys[choice].browseKey);
            }
        } else {
            SetStateWalkerTarget(walker, g_hideoutChoiceKeys[choice].keys[keyIndex]);
        }
    }
    self->choice = choice;
    self->keyIndex = keyIndex;
    self->choiceTime = g_gameClock.time;
}
#else
void SetHideoutChoice(Hideout* self, s32 choice, s32 keyIndex)
{
    if (choice == self->choice && keyIndex == self->keyIndex) return;
    // The voice line for an episode.
    if (choice != self->murrayChoice && choice > 0) {
        KeyRecord* line = NULL;
        if (g_saveData->episodes[choice].flags & EPISODE_FLAG_VISITED) {
            if (!(g_saveData->optionFlags & GAME_OPTION_CHOICE_LINE_PLAYED)) {
                g_saveData->optionFlags |= GAME_OPTION_CHOICE_LINE_PLAYED;
                line = &g_hideoutEnteredEpisodeSound;
            }
        } else {
            f32 now = g_gameClock.time;
            if (g_hideoutChoiceSoundGap <= now - g_hideoutCaptionText.lastLineTime) {
                g_hideoutCaptionText.lastLineTime = now;
                line = &g_hideoutChoiceSounds[choice];
            }
        }
        if (line) {
            StartStreamVoice(line);
            g_hideoutCaptionText.voicePlaying = HasStreamVoice();
        }
    }
    // Send walker 0 toward the choice's key (teleporting it on the first choice).
    StateWalker* walker = self->walkers[0].walker;
    if (walker) {
        if (self->choice == CHOICE_NONE) {
            if (choice != CHOICE_MOVIES) {
                TeleportStateWalker(walker, g_hideoutChoiceKeys[choice].confirmKey);
                SetStateWalkerTarget(self->walkers[0].walker, g_hideoutChoiceKeys[choice].browseKey);
            }
        } else {
            SetStateWalkerTarget(walker, g_hideoutChoiceKeys[choice].keys[keyIndex]);
        }
    }
    self->choice = choice;
    self->keyIndex = keyIndex;
    self->choiceTime = g_gameClock.time;
}
#endif

// Slot of the hideout caption set-up: text element, font 2's frame when that font is loaded,
// no hold time, no hideout, its color, no voice playing, and the voice timer already past the gap.
void InitHideoutCaption(HideoutCaption* self)
{
    SetupScreenElementText(self);
    if (IsFontLoaded(FONT_ID_COUNTER)) {
        self->frame = &g_hideoutCaptionFrame;
        self->frame->font = GetFontById(FONT_ID_COUNTER);
    }
    SetScreenElementHoldTime(self, 0.0f);
    self->hideout = NULL;
    *&self->color.word = HIDEOUT_TEXT_COLOR;
    self->voicePlaying = 0;
    self->lastLineTime = -g_hideoutChoiceSoundGap;
}

// Puts back the hideout view: while the caption is open, hands the camera to the camera shot
// HIDEOUT_CAMERA_OBJECT_ID (RunPendingWorldLoad, as a world load ends).
void RestoreHideoutCamera(HideoutCaption* self)
{
    if (self->open != 0) {
        CameraShot* shot = (CameraShot*)FindNearestObjectById(g_currentWorld, HIDEOUT_CAMERA_OBJECT_ID, NULL);
        if (shot != NULL) {
            PushObjectCameraController(shot);
        }
    }
}

// The hideout caption's updateSlide method, every frame: slides it on or off screen.
void UpdateHideoutCaption(HideoutCaption* self)
{
    UpdateScreenElementSlide(self);
}

// Slot of the hideout caption's input, every frame while it is on top: keeps the voice stream
// fed; then, unless the letterbox is up or a step sequence is running, starts a pending sequence
// (saving to the memory card before the first) and refreshes the captions. Once a choice is
// confirmed and walker 0 has arrived (or 0.3 s passed) it opens the movie selector, or for an
// episode its warp map (the hideout level's warp page of that episode, g_mapScreenList.nodes,
// StartWarpPage). Otherwise, with walker 0 arrived, Start (or a missing pad once the level clock
// has passed 5 s) opens the options page of the pause menu, Cross or Select confirms, and the d-pad
// moves the choice.
void HandleHideoutCaptionInput(HideoutCaption* self, PadRecord* pad)
{
    if (self->hideout == NULL) {
        return;
    }
    if (self->hideout->walkers[0].walker == NULL) {
        return;
    }
    // Keep the voice stream fed while it plays.
    if (self->voicePlaying != 0) {
        if (CheckStreamVoicePending() != 0) {
            PollIopCommands();
        }
        self->voicePlaying = HasStreamVoice();
    }
    if (g_letterboxElement.mode != 0) {
        return;
    }
    if (g_binocucomScreen.sequence != NULL) {
        return;
    }
    // A pending step sequence starts first (saving to the memory card for the first one).
    Hideout* hideout = self->hideout;
    StateWalker* walker = hideout->walkers[0].walker;
    if (hideout->pendingSequence != NULL) {
        if (hideout->pendingSequence == hideout->sequences[0]) {
            StartMemoryCardSave(&g_memoryCard);
        }
        TriggerStepSequence((StepSequence*)hideout->pendingSequence);
        hideout->pendingSequence = NULL;
    }
    ShowHideoutCaptions(hideout);
    // Confirmed and arrived (or 0.3 s on): the movie selector for Bentley, the episode's warp map
    // otherwise.
    f32 arriveTimeout = 0.3f;
    if (hideout->keyIndex == CHOICE_KEY_CONFIRMED
        && (walker->currentState == walker->targetState || arriveTimeout <= g_gameClock.time - hideout->choiceTime)) {
        s32 choice = hideout->choice;
        if (choice == CHOICE_MOVIES) {
            if (g_movieSelector.mode != 0) {
                return;
            }
            PushStackElement(&g_elementStack, &g_movieSelector);
            return;
        }
        if (g_mapScreenList.mode != 0) {
            return;
        }
        g_mapScreenList.current = g_mapScreenList.nodes[choice];
        PushStackElement(&g_elementStack, &g_mapScreenList);
        return;
    }
    // Arrived: the pause menu, confirming the choice, or moving it.
    if (walker->currentState != walker->targetState) {
        return;
    }
    if ((pad->pressed & PAD_BUTTON_START)
        || (pad->connectionMode == PAD_MODE_SEARCHING && PAD_IDLE_CLOSE_TIME <= g_gameClock.time)) {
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

// Slot of the hideout caption's opening and closing (nothing if already so). Opening (also when
// the movie selector or the warp map above it closes and it is on top again) reselects the
// current choice at its browse state, so walker 0 walks back from the confirm state, and takes the
// pad's select repeat; closing stops the voice stream, releases the pad and hides this caption and
// the copied text caption.
void SetHideoutCaptionOpen(HideoutCaption* self, s32 open)
{
    s32 opening = (open != 0);
    if (opening != (self->open == 0)) {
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
        g_copiedTextCaption.vt->hide(&g_copiedTextCaption);
    }
    self->open = open;
}

// Slot of the hideout caption's drawing, every frame: when it has a hideout and text, draws its
// frame (box color and frame color faded by the element's blend) and its text centered in the
// box, the text's scale pulsing between 0.9 and 1 with the elapsed time.
#ifdef VERSION_EU
// PAL: the 16-bit text, through PAL's text reader and layout.
// PAL's layout (LayoutBuilder) with its draw through PAL's wrapped text.
struct PalCaptionLayout : LayoutBuilder {
    void Draw(PalTextReader* reader, s32 z, GifWriter* gs) { DrawWrappedAlignedText(reader, this, (Vec4U*)z, gs); }
};

void DrawHideoutCaption(HideoutCaption* self)
{
    Rgba boxColor;
    PalCaptionLayout layout;
    Rgba color;

    if (self->hideout != NULL && self->wideText[0] != 0) {
        // The box, faded by the element's blend (byte 3 is the alpha).
        boxColor = self->color;
        FadeColorAlpha(&boxColor, self->blend);
        f32 width = self->w;
        f32 height = self->h;
        s32 boxColorBits = boxColor.word;
        layout.Pos(self->x, self->y);
        layout.Size(width, height);
        color.word = boxColorBits;
        layout.Color(&color);
        layout.SetHorizontalAlign(0);
        layout.SetVerticalAlign(1);
        layout.SetVerticalPlacement(1);

        // The frame, its color faded for the draw and then put back.
        FrameStyle* frame = self->frame;
        if (frame != NULL) {
            color = frame->color;
            frame->color.a = (u8)((f32)frame->color.a * self->blend);
            FrameStyleBox::Draw(self->frame, &layout, &g_gsPacketWriter);
            self->frame->color = color;
        }
        // The text, pulsing between 0.9 and 1 of its scale: pulse = sin(10 t) / 2 + 1/2, scale
        // factor = lerp(0.9, 1, pulse).
        f32 sine = Sine(g_gameClock.elapsed * 10.0f);
        f32 pulse = sine * 0.5f + 0.5f;
        f32 factor = (1.0f - pulse) * 0.9f + pulse;
        f32 scale = self->scale * factor;
        PushFontScale(self->font, scale, scale);
        PalTextReader reader(self->wideText, self->font, 0);
        layout.Draw(&reader, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}
#else
void DrawHideoutCaption(HideoutCaption* self)
{
    Rgba boxColor;
    LayoutBuilder layout;
    Rgba color;

    if (self->hideout != NULL && self->text[0] != 0) {
        // The box, faded by the element's blend (byte 3 is the alpha).
        boxColor = self->color;
        FadeColorAlpha(&boxColor, self->blend);
        f32 width = self->w;
        f32 height = self->h;
        s32 boxColorBits = boxColor.word;
        layout.Pos(self->x, self->y);
        layout.Size(width, height);
        color.word = boxColorBits;
        layout.Color(&color);
        layout.SetHorizontalAlign(TEXT_ALIGN_CENTER);
        layout.SetVerticalAlign(TEXT_ALIGN_CENTER);

        // The frame, its color faded for the draw and then put back.
        FrameStyle* frame = self->frame;
        if (frame != NULL) {
            color = frame->color;
            frame->color.a = (u8)((f32)frame->color.a * self->blend);
            FrameStyleBox::Draw(self->frame, &layout, &g_gsPacketWriter);
            self->frame->color = color;
        }
        // The text, pulsing between 0.9 and 1 of its scale: pulse = sin(10 t) / 2 + 1/2, scale
        // factor = lerp(0.9, 1, pulse).
        f32 sine = Sine(g_gameClock.elapsed * 10.0f);
        f32 pulse = sine * 0.5f + 0.5f;
        f32 factor = (1.0f - pulse) * 0.9f + pulse;
        f32 scale = self->scale * factor;
        PushFontScale(self->font, scale, scale);
        TextReader reader(&self->text[0], self->font);
        DrawAlignedText(&reader, &layout, NULL, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}
#endif

// Slot of the movie selector's set-up: text element, font 2's frame when that font is loaded, a
// copy of its font, its color, and its size: the title line plus four rows and four columns of
// font 4's cells at 1.3 times their size, plus margins (60 high, 90 wide).
void InitMovieSelector(MovieSelector* self)
{
    SetupScreenElementText(self);
    if (IsFontLoaded(FONT_ID_COUNTER)) {
        self->frame = &g_movieSelectorFrame;
        self->frame->font = GetFontById(FONT_ID_COUNTER);
    }
    f32 height = MOVIE_SELECTOR_MARGIN_HEIGHT;
    f32 width = MOVIE_SELECTOR_MARGIN_WIDTH;
    Font* titleFont = self->font->Clone(1.0f, 1.0f);
    self->font = titleFont;
    self->color.word = HIDEOUT_TEXT_COLOR;
    height = (f32)titleFont->height * titleFont->sy + height;
    Font* cellFont = GetFontById(FONT_ID_FALLBACK_B);
    PushFontScale(cellFont, MOVIE_CELL_SCALE, MOVIE_CELL_SCALE);
    width = cellFont->Width('_') * MOVIE_GRID_SIDE + width;
    height = height + (f32)cellFont->height * cellFont->sy * MOVIE_GRID_SIDE;
    PopFontScale(cellFont);
    SetScreenElementSize(self, width, height);
}

// Whether the hideout's movie selector may play a movie (Movie); 0 for one out of range.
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

// Slot of the movie selector's input, every frame while it is on top: Start, Select, Square,
// Circle or Triangle (or a missing pad, past 5 s of the level clock) closes it; Cross plays the
// cursor's movie when it is unlocked, else gives the refusal sound; a d-pad or stick step moves
// the cursor around the 4x4 grid with wrap-around (a horizontal step off a row's end also moves
// a row), with the cursor sound.
void HandleMovieSelectorInput(MovieSelector* self, PadRecord* pad)
{
    s32 stepX;
    s32 stepY;

    // Close, or play the cursor's movie.
    if ((pad->pressed & MOVIE_SELECTOR_CLOSE_BUTTONS) != 0
        || (pad->connectionMode == PAD_MODE_SEARCHING && PAD_IDLE_CLOSE_TIME <= g_gameClock.time)) {
        ClearPadPressedBits(pad, MOVIE_SELECTOR_CLOSE_BUTTONS);
        PopStackElement(&g_elementStack);
        return;
    }
    if ((pad->pressed & PAD_BUTTON_CROSS) != 0) {
        ClearPadPressedBits(pad, PAD_BUTTON_CROSS);
        if (IsMovieUnlocked(self->cursor) != 0) {
            QueueMovieByIndex(self->cursor);
            return;
        }
        StartSoundEffect(SOUND_EFFECT_MENU_REFUSE, NULL, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
        return;
    }
    // Move the cursor; stepping off a row's end moves to the next or previous row.
    stepX = GetPadHorizontalStep(pad);
    stepY = GetPadVerticalStep(pad);
    if (stepX == 0 && stepY == 0) {
        return;
    }
    pad->nextStepTimeX = g_gameClock.elapsed + pad->stepDelayX;
    pad->nextStepTimeY = g_gameClock.elapsed + pad->stepDelayY;

    {
        s32 cursor = self->cursor;
        s32 row = cursor / MOVIE_GRID_SIDE;
        s32 column = cursor % MOVIE_GRID_SIDE;
        if (stepX < 0 && column == 0)
            stepY = -1;
        if (stepX > 0 && column == MOVIE_GRID_SIDE - 1)
            stepY = 1;
        // Add a whole side first so that a step of -1 stays positive before the modulo.
        s32 rowStep = stepY + MOVIE_GRID_SIDE;
        s32 columnStep = stepX + MOVIE_GRID_SIDE;
        row = (row + rowStep) % MOVIE_GRID_SIDE;
        column = (column + columnStep) % MOVIE_GRID_SIDE;
        self->cursor = row * MOVIE_GRID_SIDE + column;
    }
    StartSoundEffect(SOUND_EFFECT_MENU_MOVE, NULL, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
}

// Slot of the movie selector's opening and closing (nothing if already so). Opening takes the
// pad's select repeat, shows it and places the cursor; closing releases the pad and hides it.
void SetMovieSelectorOpen(MovieSelector* self, s32 open)
{
    if ((open != 0) != (self->open == 0)) {
        return;
    }
    if (open != 0) {
        s32 movie = MOVIE_COUNT - 1;
        SetPadSelectFlags(PAD_SELECT_MENU);
        ResetPadStepRepeat(&g_padRecord);
        self->vt->show(self);
        // The search for the last movie unlocked starts from a mask that is already the last
        // movie's unlock test (its bit, or 0): so the cursor lands on the last movie when it is
        // unlocked, and on movie 0 otherwise.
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

// Pushes one scale for both axes.
inline void PushUniformFontScale(Font* font, f32 s) { PushFontScale(font, s, s); }

// Slot of the movie selector's drawing, every frame: the box and frame (their colors faded by the
// element's blend), the title of the cursor's movie ("???" until it is unlocked), the 4x4 grid of
// letters 'a'..'p' (an underscore for a locked movie) in font 4 at 1.3 times its size, the
// cursor's cell pulsing between 0.9 and 1 of that, and a line in the frame's color under the
// title.
#ifdef VERSION_EU
// PAL: the alignment flags are (0, 1) and PAL's third flag (SetTextLayoutVerticalPlacement) is
// cleared; the default title is PAL_TEXT_LOCKED_MOVIE_TITLE ("???"), drawn through a text reader
// (DrawWrappedAlignedText); the grid's letters are centered through the vertical alignment and
// placement (PAL's layout words).
void DrawMovieSelector(MovieSelector* self)
{
    Rgba boxColor;
    PalCaptionLayout layout;

    // The box, faded by the element's blend.
    boxColor = self->color;
    FadeColorAlpha(&boxColor, self->blend);
    f32 width = self->w;
    f32 height = self->h;
    s32 boxColorBits = boxColor.word;
    layout.Pos(self->x, self->y);
    layout.Size(width, height);
    {
        Rgba slot;
        slot.word = boxColorBits;
        Rgba* color = &slot;
        layout.Color(color);
        layout.SetHorizontalAlign(0);
        layout.SetVerticalAlign(1);
        layout.SetVerticalPlacement(0);
        // The frame, its color faded for the draw and then put back.
        FrameStyle* frame = self->frame;
        if (frame != NULL) {
            slot = frame->color;
            frame->color.a = (u8)((f32)frame->color.a * self->blend);
            FrameStyleBox::Draw(self->frame, &layout, &g_gsPacketWriter);
            self->frame->color = slot;
        }
    }
    // The title, then the grid of cells with the cursor's pulsing.
    u16* title = GetTextTableEntry(PAL_TEXT_LOCKED_MOVIE_TITLE);
    if (IsMovieUnlocked(self->cursor) != 0)
        title = GetMovieTitle(self->cursor);
    PalTextReader reader(title, self->font, 0);
    PalCaptionLayout* textLayout = &layout;
    textLayout->Draw(&reader, 0, &g_gsPacketWriter);
    f32 columnGap = MOVIE_GRID_COLUMN_GAP;
    f32 rowGap = MOVIE_GRID_ROW_GAP;
    Font* cellFont = GetFontById(FONT_ID_FALLBACK_B);
    PushUniformFontScale(cellFont, MOVIE_CELL_SCALE);
    f32 cellWidth = cellFont->Width('_');
    f32 cellHeight = (f32)cellFont->height * cellFont->sy;
    f32 firstRowY = self->y + (f32)self->font->height * self->font->sy + rowGap + cellHeight * 0.5f;
    f32 firstColumnX = self->x + columnGap + cellWidth * 0.5f;
    f32 columnPitch = cellFont->Width('_') + columnGap;
    f32 rowPitch = (f32)cellFont->height * cellFont->sy + rowGap;
    layout.w = 0;
    layout.h = 0;
    textLayout->verticalAlign = TEXT_ALIGN_CENTER;
    textLayout->verticalPlacement = TEXT_ALIGN_CENTER;
    for (s32 row = 0; row < MOVIE_GRID_SIDE; row++) {
        f32 y = firstRowY + (f32)row * rowPitch;
        for (s32 column = 0; column < MOVIE_GRID_SIDE; column++) {
            f32 x = firstColumnX + (f32)column * columnPitch;
            s32 movie = row * MOVIE_GRID_SIDE + column;
            char letter[2] = { IsMovieUnlocked(movie) != 0 ? 'a' + movie : '_', 0 };
            layout.x = x;
            layout.y = y;
            f32 factor = 1.0f;
            if (movie == self->cursor)
                factor = (factor - (Sine(g_gameClock.elapsed * 10.0f) * 0.5f + 0.5f)) * 0.1f + factor;
            f32 scale = self->blend * (factor * MOVIE_CELL_SCALE);
            PushFontScale(cellFont, scale, scale);
            DrawFontString(cellFont, (u8*)letter, (TextBoxLayout*)&layout, NULL, &g_gsPacketWriter);
            PopFontScale(cellFont);
        }
    }
    // The line under the title.
    PopFontScale(cellFont);
    s32 lineY = ScreenToGs::Y(self->y + (f32)self->font->height * self->font->sy + -1.0f);
    Rgba lineColor = g_movieSelectorFrame.color;
    DrawLineSegment(ScreenToGs::X(self->x), lineY, 0, ScreenToGs::X(self->x + self->w), lineY, 0, &lineColor, 0);
}
#else
void DrawMovieSelector(MovieSelector* self)
{
    Rgba boxColor;
    LayoutBuilder layout;

    boxColor = self->color;
    FadeColorAlpha(&boxColor, self->blend);
    f32 width = self->w;
    f32 height = self->h;
    s32 boxColorBits = boxColor.word;
    layout.Pos(self->x, self->y);
    layout.Size(width, height);
    {
        // The color word, reused below for the frame's own color.
        Rgba slot;
        slot.word = boxColorBits;
        Rgba* color = &slot;
        layout.Color(color);
        layout.SetHorizontalAlign(TEXT_ALIGN_CENTER);
        layout.SetVerticalAlign(TEXT_ALIGN_START);
        // The frame, its color faded for the draw and then put back.
        FrameStyle* frame = self->frame;
        if (frame != NULL) {
            slot = frame->color;
            frame->color.a = (u8)((f32)frame->color.a * self->blend);
            FrameStyleBox::Draw(self->frame, &layout, &g_gsPacketWriter);
            self->frame->color = slot;
        }
    }
    // The title, at the top of the box.
    const char* title = "???";
    if (IsMovieUnlocked(self->cursor) != 0)
        title = GetMovieTitle(self->cursor);
    LayoutBuilder* textLayout = &layout;
    DrawFontString(self->font, title, textLayout, NULL, &g_gsPacketWriter);
    // The grid: cells of one underscore's width and one line's height, 18 apart across and 12
    // down, starting under the title; each letter is centered on its cell.
    f32 columnGap = MOVIE_GRID_COLUMN_GAP;
    f32 rowGap = MOVIE_GRID_ROW_GAP;
    Font* cellFont = GetFontById(FONT_ID_FALLBACK_B);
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
            char letter[2] = { IsMovieUnlocked(movie) != 0 ? 'a' + movie : '_', 0 };
            layout.x = x;
            layout.y = y;
            // The cursor's cell: factor = 1 - (1 - pulse) / 10, pulse = sin(10 t) / 2 + 1/2.
            f32 factor = 1.0f;
            if (movie == self->cursor)
                factor = (factor - (Sine(g_gameClock.elapsed * 10.0f) * 0.5f + 0.5f)) * 0.1f + factor;
            f32 scale = self->blend * (factor * MOVIE_CELL_SCALE);
            PushFontScale(cellFont, scale, scale);
            DrawFontString(cellFont, letter, &layout, NULL, &g_gsPacketWriter);
            PopFontScale(cellFont);
        }
    }
    PopFontScale(cellFont);
    // The line under the title, one unit above the title's bottom, across the box.
    s32 lineY = ScreenToGs::Y(self->y + (f32)self->font->height * self->font->sy + -1.0f);
    Rgba lineColor = g_movieSelectorFrame.color;
    DrawLineSegment(ScreenToGs::X(self->x), lineY, 0, ScreenToGs::X(self->x + self->w), lineY, 0, &lineColor, 0);
}
#endif

// The two styles are built by the file's static initializer (ConstructBoxStyles); their bytes are
// zero until then.
SouvenirDisplayLinks g_souvenirDisplayLinks = {
    { { OBJECT_LINK_UNREAD, 0x51A, offsetof(SouvenirDisplay, souvenirs[0]) },
      { OBJECT_LINK_UNREAD, 0x51B, offsetof(SouvenirDisplay, souvenirs[1]) },
      { OBJECT_LINK_UNREAD, 0x51C, offsetof(SouvenirDisplay, souvenirs[2]) },
      { OBJECT_LINK_UNREAD, 0x51D, offsetof(SouvenirDisplay, souvenirs[3]) },
      { OBJECT_LINK_UNREAD, 0x51E, offsetof(SouvenirDisplay, souvenirs[4]) },
      { OBJECT_LINK_UNREAD, 0x51F, offsetof(SouvenirDisplay, souvenirs[5]) },
      { OBJECT_LINK_UNREAD, 0x520, offsetof(SouvenirDisplay, souvenirs[6]) },
      { OBJECT_LINK_UNREAD, 0x521, offsetof(SouvenirDisplay, souvenirs[7]) },
      { OBJECT_LINK_UNREAD, 0x522, offsetof(SouvenirDisplay, souvenirs[8]) } },
    0
};
// The hideout's links: the four walker graphs, the start animations of episodes 1 to 5, the
// episode objects, and the step sequences 0x33B to 0x33E.
#define HIDEOUT_SEQUENCE_LINK (OBJECT_LINK_SEARCH_WORLD | OBJECT_LINK_UNREAD | OBJECT_LINK_NO_START)
ObjectLink g_hideoutLinks[18] = {
    { 0, 0x4F9, offsetof(Hideout, walkers[0].graph) },
    { 0, 0x4FA, offsetof(Hideout, walkers[1].graph) },
    { 0, 0x4FB, offsetof(Hideout, walkers[2].graph) },
    { OBJECT_LINK_SEARCH_WORLD, 0x4FC, offsetof(Hideout, walkers[3].graph) },
    { 0, 0x50B, offsetof(Hideout, episodeStartAnimations[1]) },
    { 0, 0x50C, offsetof(Hideout, episodeStartAnimations[2]) },
    { 0, 0x50D, offsetof(Hideout, episodeStartAnimations[3]) },
    { 0, 0x50E, offsetof(Hideout, episodeStartAnimations[4]) },
    { 0, 0x50F, offsetof(Hideout, episodeStartAnimations[5]) },
    { OBJECT_LINK_SEARCH_WORLD, 0x510, offsetof(Hideout, episodeObjects[0]) },
    { OBJECT_LINK_SEARCH_WORLD, 0x511, offsetof(Hideout, episodeObjects[1]) },
    { OBJECT_LINK_SEARCH_WORLD, 0x512, offsetof(Hideout, episodeObjects[2]) },
    { OBJECT_LINK_SEARCH_WORLD, 0x513, offsetof(Hideout, episodeObjects[3]) },
    { OBJECT_LINK_SEARCH_WORLD, 0x514, offsetof(Hideout, episodeObjects[4]) },
    { HIDEOUT_SEQUENCE_LINK, 0x33B, offsetof(Hideout, sequences[0]) },
    { HIDEOUT_SEQUENCE_LINK, 0x33C, offsetof(Hideout, sequences[1]) },
    { HIDEOUT_SEQUENCE_LINK, 0x33D, offsetof(Hideout, sequences[2]) },
    { HIDEOUT_SEQUENCE_LINK, 0x33E, offsetof(Hideout, sequences[3]) }
};
// By choice, the browse and confirm states of the hideout's state graphs.
ChoiceKeys g_hideoutChoiceKeys[6] = {
    { 0x4FF, 0x505 }, { 0x500, 0x506 }, { 0x501, 0x507 }, { 0x502, 0x508 }, { 0x503, 0x509 },
    { 0x504, 0x50A }
};
#ifdef VERSION_EU
// PAL: by choice, the id of the key record whose voice line SetHideoutChoice opens
// through GetLoadedKeyRecord, where US holds the records themselves.
s32 g_hideoutChoiceSounds[6] = { -1, 0, 1, 2, 3, 4 };
#else
KeyRecord g_hideoutChoiceSounds[6] = {
    { 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0x635DE216, 0x4EC49A4B, 0xE334472E, 0xCEF69512, 0x21FD26D6, 0x635CED13, 0xE33445A7, 0x4EC400FB },
    { 0x3FB4CB9D, 0xE4C59CDC, 0xB54DAA16, 0x74DAA291, 0x4E0ADF39, 0x3FB04A25, 0xB54DA89D, 0xE4C5FF1C },
    { 0x51EAF76B, 0xB417FD43, 0x999B48BC, 0xA609B70E, 0x7503D2C5, 0x51EAB865, 0x999B4A34, 0xB41790D3 },
    { 0xA46F3D2E, 0x368721CE, 0xF314B84E, 0x702E7249, 0x5011BB12, 0xA47BDDCC, 0xF314BAC4, 0x3687A2FE },
    { 0x4BEF3327, 0x61E51B24, 0x2E2955B0, 0xFEF61D5D, 0x4AC1B015, 0x4BE71C67, 0x2E29573C, 0x61E5EF04 }
};
#endif
// The one-time line of an episode already entered (GAME_OPTION_CHOICE_LINE_PLAYED). PAL has no
// record here: it passes the literal id 5 (SetHideoutChoice).
#ifndef VERSION_EU
KeyRecord g_hideoutEnteredEpisodeSound = { 0xAD5AA16C, 0xC4D11624, 0x183E0989, 0x9870DBBF, 0xC74A50B2, 0xAD59F526, 0x183E0BF2, 0xC4D06934 };
#endif
// Six words of floats; the code reads only the first (SetHideoutChoice, InitHideoutCaption).
f32 g_hideoutChoiceSoundGap = 20.0f;
f32 g_hideoutChoiceUnusedFloat1 = 0.5f;
f32 g_hideoutChoiceUnusedFloat2 = 2.0f;
f32 g_hideoutChoiceUnusedFloat3 = 0.0f;
f32 g_hideoutChoiceUnusedFloat4 = 0.1f;
f32 g_hideoutChoiceUnusedFloat5 = 0.0f;
BuiltFrameStyle g_hideoutCaptionFrame(FRAME_LINE_SINGLE, 2, 1, 0.3f);
f32 g_hideoutCaptionUnusedFloat = 0.5f;
BuiltFrameStyle g_movieSelectorFrame(FRAME_LINE_SINGLE, 2, 1, 0.3f);  // DrawMovieSelector draws the line under the title in its color
