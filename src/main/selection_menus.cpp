// SPDX-License-Identifier: CC0-1.0
// From 0x16AA18 to 0x16C470: the current object's choices, the selection caption and the grid
// selector (three pick-one screens, each with its input, opening and drawing), and the box styles
// its static initialiser builds. Its name is ours, after that role.
#include "common.h"
#include "key_record.h"
#include "game_clock.h"
#include "screen_fade.h"
#include "movie.h"
#include "pause_menu_page.h"
#include "asm_func.h"
#include "switched_collider.h"
#include "state_trigger.h"
#include "state_walker.h"
#include "listed_collision_part.h"
#include "path_curve_object.h"
#include "point_object.h"
#include "current_placed_object.h"
#include "part_holder_object.h"
#include "list_iter.h"
#include "screen_element.h"
#include "packet_writer.h"
#include "font.h"
#include "game_progress.h"
#include "level_info.h"
#include "attachment.h"
#include "pad_record.h"
#include "globals.h"
#include "strip_mesh.h"
#include "bump_allocator.h"
#include "texture_header.h"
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
#include "functions/pooled_object.h"
#include "functions/screen_element.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/warp_menu.h"
#include "functions/world.h"
#include "functions/font.h"
#include "functions/game_progress.h"
#include "functions/movie_player.h"

// The state-walker keys of each choice (g_choiceKeys): the one walked to, the one targeted.
struct ChoiceKeys { s32 walkerKey; s32 targetKey; };

extern s32 g_previousEpisodeIndex;
extern s32 g_currentPlacedObject;
extern ChoiceKeys g_choiceKeys[6];
extern f32 g_choiceSoundGap;
extern s32 g_streamVoiceActive;
extern BuiltFrameStyle g_selectionCaptionFrame;
extern BuiltFrameStyle g_movieSelectorFrame;
extern s32 D_00272420;

extern "C" f32 Sine(f32 x);
void SetPauseMenuLayerPage(PauseMenu* a, s32 b, s32 c);

// This file's functions.
void SetCurrentObjectChoice(CurrentPlacedObject* self, s32 a, s32 b);
void ShowCurrentObjectCaptions(CurrentPlacedObject* o);
void ConfirmCurrentObjectChoice(CurrentPlacedObject* o);
void MoveCurrentObjectChoice(CurrentPlacedObject* self, PadRecord* pad);

struct CaptionDrawer {
    static void Draw(FrameStyle* h, TextBoxLayout* out, void* tbl)
    {
        if (h->font != 0) {
            const FontVt* vt = h->font->vt;
            // the class's this-adjustment from its vtable, not a field
            vt->drawBox((Font*)((u8*)h->font + vt->adj9), h, out, tbl);
        }
    }
};

// Starts the placed object and resolves its nine part links. Objects 0x515 to 0x519 stand for
// episodes 1 to 5: part i of one is turned on (slot 6) when level i of the episode is done (its key
// found, or for a level without a key, visited), and the ninth when the episode's boss is beaten.
void CallFlaggedParts(PartHolderObject* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, 9, g_partHolderLinks.links);

    // The five episode objects turn their parts on by the save's progress.
    if ((u32)(self->id - 0x515) < 5) {
        s32 t = self->id - 0x514;
        s32 episodeBase = t << 8;

        for (s32 i = 0; i < 9; i++) {
            if (self->parts[i] == 0) {
                continue;
            }
            s32 flag;
            // The ninth part: the boss; the others: level i's key, or its visit for a keyless one.
            if (i == 8) {
                flag = g_saveData->episodes[t].flags & EPISODE_FLAG_BOSS_BEATEN;
            } else {
                s32 id = episodeBase | i;
                u32 has = GetLevelFlags(id);
                LevelRecord* level = GetLevelRecord(id);
                if ((has & LEVEL_FLAG_KEY) != 0) {
                    flag = level->bits & LEVEL_FLAG_KEY;
                } else {
                    flag = level->bits & LEVEL_FLAG_VISITED;
                }
            }
            if (flag != 0) {
                PartObject* obj = self->parts[i];
                obj->vtbl[6](obj);
            }
        }
    }
}

// Sets up the choice screen: creates the state walkers of the four walker slots that have a graph,
// finds the last available choice from the save's level flags (from 5), starts the finished level
// objects, picks the first step sequence whose condition holds as pending, and selects the starting
// choice; then positions walkers 2 and 3 and pushes the caption.
void SetupCurrentObjectChoices(CurrentPlacedObject* self)
{
    // The walkers of the slots that have a state graph.
    if (self->walkers[0].graph) self->walkers[0].walker = CreateStateWalker((StateGraph*)self->walkers[0].graph, 0, -1, 0);
    if (self->walkers[1].graph) self->walkers[1].walker = CreateStateWalker((StateGraph*)self->walkers[1].graph, 0, -1, 0);
    if (self->walkers[2].graph) self->walkers[2].walker = CreateStateWalker((StateGraph*)self->walkers[2].graph, 0, -1, 0);
    if (self->walkers[3].graph) self->walkers[3].walker = CreateStateWalker((StateGraph*)self->walkers[3].graph, 0, -1, 1);
    // The last choice offered: step back from 5 while the episode before it is not yet done.
    self->lastChoice = 5;
    for (;;) {
        s32 c = self->lastChoice;
        if (c < 3) break;
        if (g_saveData->episodes[c - 2].flags & 0x20) break;
        s32 d = c - 1;
        if (g_saveData->episodes[d].flags & 1) break;
        self->lastChoice = d;
    }
    // Show the objects of the episodes already done.
    for (s32 i = 1; i <= self->lastChoice; i++) {
        StateTrigger* o = self->levelObjects[i - 1];
        if (o && (g_saveData->episodes[i].flags & 1)) o->desc->addToParent(o);
    }
    // The first step sequence still to play whose goal condition holds: 0 always, 1 to 3 by the
    // completed goals' bits.
    self->pendingSequence = 0;
    for (s32 i = 0; i < 4; i++) {
        ChoiceSequence* c = self->sequences[i];
        if (c && *c->flagp == 0) {
            s32 v = 0;
            switch (i) {
            case 0: v = 1; break;
            case 1: v = ComputeCompletedGoals() >> 1; goto mask;
            case 2: v = ComputeCompletedGoals() >> 2; goto mask;
            case 3: v = ComputeCompletedGoals() >> 3;
            mask: v &= 1; break;
            default: break;
            }
            if (v) {
                self->pendingSequence = c;
                break;
            }
        }
    }
    // The starting choice: 0 when a sequence is pending, else the episode just left when it is
    // done, else the first one not yet done near the last choice.
    s32 idx;
    if (self->pendingSequence) {
        idx = 0;
    } else {
        s32 a = g_previousEpisodeIndex;
        if (a != -1 && (g_saveData->episodes[a].flags & 1)) {
            idx = a;
        } else {
            s32 c = self->lastChoice;
            if ((g_saveData->episodes[c - 1].flags & 1) == 0) {
                idx = c - 2;
            } else if ((g_saveData->episodes[c].flags & 1) == 0) {
                idx = c - 1;
            } else {
                idx = c;
            }
        }
    }
    SetCurrentObjectChoice(self, idx, 0);
    // Walkers 2 and 3 stand at the choice the walker marks.
    if (self->walkers[2].walker || self->walkers[3].walker) {
        idx = self->lastChoice;
        if (idx != 5) {
            self->walkerChoice = idx;
        } else {
            GameProgress* t = g_saveData;
            if (t->episodes[4].flags & 0x20) self->walkerChoice = 0;
            else if (t->episodes[5].flags & 1) self->walkerChoice = 0;
            else self->walkerChoice = idx;
        }
        if (self->walkers[2].walker) TeleportStateWalker(self->walkers[2].walker, g_choiceKeys[self->walkerChoice].walkerKey);
        if (self->walkers[3].walker) TeleportStateWalker(self->walkers[3].walker, g_choiceKeys[self->walkerChoice].walkerKey);
    }
    PushStackElement(&g_elementStack, &g_selectionCaption);
}

// Starts the placed object as the current one: sets its flag bits, makes it the global current
// object, sets the element stack to state 2, resolves its links and queues the setup of its
// choices.
void BecomeCurrentObject(CurrentPlacedObject* self)
{
    StartPlacedObject(self);
    self->flags = (self->flags & ~(3ULL << 40)) | (1ULL << 40);
    g_currentPlacedObject = (s32)self;
    g_elementStack.resumeState = 2;
    SetElementStackState(&g_elementStack, 2);
    ResolveObjectLinks(self, 0x12, g_currentPlacedObjectLinks);
    self->choice = -1;
    AppendQueuedCall(self->world, (void*)SetupCurrentObjectChoices, self, 0, 0);
}

// Updates the two captions for the current choice: the first shows a name ("Bentley" for choice 0,
// "Murray" for the walker's choice, the counts for a completed level, otherwise empty) and the
// second shows "Press X to Start Mission!" when the choice is not yet done, or is hidden.
void ShowCurrentObjectCaptions(CurrentPlacedObject* self)
{
    s32 canStart = 0;
    StateWalker* walker = self->walkers[0].walker;

    // The name caption, once the walker has arrived.
    if (walker->currentEntry != walker->index) {
        g_copiedTextCaption.vt->setText(&g_copiedTextCaption, "");
    } else if (self->choice == 0) {
        g_copiedTextCaption.vt->setText(&g_copiedTextCaption, "Bentley");
    } else {
        s32 flags = g_saveData->episodes[self->choice].flags;
        if (flags & 1) {
            SetEpisodeSummaryText(&g_copiedTextCaption, self->choice);
        } else if (self->choice == self->walkerChoice) {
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
        g_selectionCaption.vt->setText(&g_selectionCaption, "Press &2X&. to Start Mission!");
        g_selectionCaption.vt->show(&g_selectionCaption);
    } else {
        g_selectionCaption.vt->hide(&g_selectionCaption);
    }
}

// Moves the choice one step left or right with the pad's horizontal step; at an end it wraps only
// when lastChoice is 5, otherwise it stays.
void MoveCurrentObjectChoice(CurrentPlacedObject* self, PadRecord* pad)
{
    s32 n = self->choice;
    s32 r = GetPadHorizontalStep((PadRecord*)pad);
    f32 f = (f32)r;
    s32 v = self->lastChoice;
    s32 k = (v == 5);

    if (f < 0.0f) {
        if (n <= 0) {
            n = k ? v : n;
        } else {
            n--;
        }
    } else if (0.0f < f) {
        if (n >= v) {
            n = k ? 0 : n;
        } else {
            n++;
        }
    }
    SetCurrentObjectChoice(self, n, 0);
}

// Confirms the current choice: for a level not yet done other than the walker's one it marks its
// progress flag and plays its animation, and, unless that animation leads to an event, starts the
// object fade and pops the stack element when it can; for the walker's choice it sets the target of
// walker 3 instead. Then, unless that was the case, it moves on to key index 1.
void ConfirmCurrentObjectChoice(CurrentPlacedObject* self)
{
    s32 callB = 1;
    s32 idx = self->choice;
    // An episode not yet done (other than the walker's): unlock its movie, play its animation and
    // fade to its first level unless the animation raises an event.
    if (idx != 0) {
        if ((g_saveData->episodes[idx].flags & 1) == 0) {
        if (idx != self->walkerChoice) {
            s32 popElement = 1;
            void* elt;
            // address arithmetic over a variable index
            u8* table = (u8*)self->choiceAnimations;
            UnlockEpisodeMovie(idx);
            elt = *(void**)(table + (self->choice << 2));
            if (elt != 0) {
                CreateAnimationPlayerWithoutPresetTargets((Animation*)elt, self, 0.0f, 1.0f, 0, 0);
                elt = *(void**)(table + (self->choice << 2));
                if (elt != 0 && HasAnimationEventKind19((Animation*)elt) != 0) {
                    goto tail;
                }
            }
            {
                LevelInfo* a = (LevelInfo*)LookupLevelInfo(self->choice << 8);
                s32 flag = 0;
                if (a != 0) {
                    flag = (a->key.signedWords[1] != a->key.signedWords[7]);
                }
                if (flag) {
                    StartLevelFade(&a->key, -1, SCREEN_FADE_STYLE_SLOW);
                } else {
                    popElement = 0;
                }
            }
        tail:
            if (popElement) {
                PopStackElement(&g_elementStack);
            }
        } else {
            // The walker's choice: send walker 3 to its target instead.
            void* h = self->walkers[3].walker;
            callB = 0;
            if (h != 0) {
                { SetStateWalkerTarget((StateWalker*)h, g_choiceKeys[idx].targetKey); }
            }
        }
        }
    }
    if (callB) {
        SetCurrentObjectChoice(self, self->choice, 1);
    }
}

// Selects choice a with key index b (does nothing if both are unchanged): plays a sound for a
// choice that is not the walker's (the first-time one when it is done, otherwise a per-choice sound
// spaced by a minimum gap), moves the walker to that choice's keys (teleporting it first if there
// was no choice yet), and records the choice and the time.
void SetCurrentObjectChoice(CurrentPlacedObject* self, s32 a, s32 b)
{
    if (a == self->choice && b == self->keyIndex) return;
    // A sound for an episode: the first-time one once it is done, else its own, no more often
    // than the gap allows.
    if (a != self->walkerChoice && a > 0) {
        KeyRecord* slot = 0;
        if (g_saveData->episodes[a].flags & 1) {
            s32 fl = g_saveData->optionFlags;
            if (!(fl & 2)) {
                g_saveData->optionFlags = fl | 2;
                slot = &g_defaultChoiceSound;
            }
        } else {
            f32 t = g_gameClock.time;
            if (g_choiceSoundGap <= t - g_selectionCaption.lastAt) {
                g_selectionCaption.lastAt = t;
                slot = &g_choiceSounds[a];
            }
        }
        if (slot) {
            OpenKeyRecord(slot);
            g_streamVoiceActive = HasStreamVoice();
        }
    }
    // Send walker 0 toward the choice's key (teleporting it on the first choice).
    void* h = self->walkers[0].walker;
    if (h) {
        if (self->choice == -1) {
            if (a != 0) {
                TeleportStateWalker((StateWalker*)h, g_choiceKeys[a].targetKey);
                SetStateWalkerTarget(self->walkers[0].walker, g_choiceKeys[a].walkerKey);
            }
        } else {
            // address arithmetic over a variable index
            SetStateWalkerTarget((StateWalker*)h, *(s32*)((u8*)g_choiceKeys + (a * 8 + b * 4)));
        }
    }
    self->choice = a;
    self->keyIndex = b;
    self->choiceTime = g_gameClock.time;
}

// Sets up the screen element text with font 2 if loaded, no hold time, no node, a fixed colour and
// the last sound time set back by the choice sound gap.
void InitSelectionCaption(ObjectScreenCaption* self)
{
    SetupScreenElementText(self);
    if (IsFontLoaded(2)) {
        self->frame = &g_selectionCaptionFrame;
        self->frame->font = GetFontById(2);
    }
    SetScreenElementHoldTime(self, 0.0f);
    self->node = 0;
    *(u32*)self->rgba.c = 0xDF7F7F7F;
    self->sound = 0;
    self->lastAt = -g_choiceSoundGap;
}

// If the caption is open, finds the object with id 0x4FD and pushes its camera controller.
void RestoreSelectionCaptionCamera(ObjectScreenCaption* self)
{
    if (self->open != 0) {
        LookupObject* p = (LookupObject*)FindFirstObjectByIdMode4(g_currentWorld, 0x4FD, 0);
        if (p != 0) {
            PushObjectCameraController(p);
        }
    }
}

// Slot 2 of the selection caption's table, every frame: slides it on or off screen.
void UpdateSelectionCaption(ObjectScreenCaption* self)
{
    UpdateScreenElementSlide(self);
}

// Input of the selection caption: (with no step sequence running) starts a pending sequence (saving
// the memory card for the first) and refreshes captions. With key index 1 and the walker arrived
// (or 0.3 s) it pushes the grid selector or the map screen list. Once arrived, 0x800 (or no pad for
// 5 s) opens pause page 0x17, 0x140 confirms, else it moves the choice.
void HandleSelectionCaptionInput(ObjectScreenCaption* self, PadRecord* pad)
{
    if (self->node == 0) {
        return;
    }
    if (((CurrentPlacedObject*)self->node)->walkers[0].walker == 0) {
        return;
    }
    // Keep the voice stream fed while it plays.
    if (self->sound != 0) {
        if (CheckStreamVoicePending() != 0) {
            PollIopCommands();
        }
        self->sound = HasStreamVoice();
    }
    if (D_00272420 != 0) {
        return;
    }
    if (g_activeStepSequence != 0) {
        return;
    }
    // A pending step sequence starts first (saving to the memory card for the first one).
    CurrentPlacedObject* o = (CurrentPlacedObject*)self->node;
    StateWalker* p = o->walkers[0].walker;
    if (o->pendingSequence != 0) {
        if (o->pendingSequence == o->sequences[0]) {
            StartMemoryCardSave(&g_memoryCard);
        }
        ChooseStepSequenceState((StepSequence*)o->pendingSequence);
        o->pendingSequence = 0;
    }
    ShowCurrentObjectCaptions(o);
    // Confirmed and arrived (or 0.3 s on): the movie selector for choice 0, the episode's level
    // list otherwise.
    f32 delay = 0.3f;
    if (o->keyIndex == 1 && (p->currentEntry == p->index || delay <= g_gameClock.time - o->choiceTime)) {
        s32 idx = o->choice;
        if (idx == 0) {
            if (g_movieSelector.mode != 0) {
                return;
            }
            PushStackElement(&g_elementStack, &g_movieSelector);
            return;
        }
        if (g_mapScreenList.mode != 0) {
            return;
        }
        g_mapScreenList.current = g_mapScreenList.nodes[idx];
        PushStackElement(&g_elementStack, &g_mapScreenList);
        return;
    }
    // Arrived: the pause menu, confirming the choice, or moving it.
    if (p->currentEntry != p->index) {
        return;
    }
    if ((pad->flags & 0x800) || (pad->connectionMode == 1 && 5.0f <= g_gameClock.time)) {
        ClearPadPressedBits(pad, 0x800);
        SetPauseMenuLayerPage(&g_pauseMenuElement, 0, PAUSE_MENU_PAGE_OPTIONS);
        return;
    }
    if ((pad->flags & 0x140) != 0) {
        ClearPadPressedBits(pad, 0x140);
        ConfirmCurrentObjectChoice(o);
        return;
    }
    MoveCurrentObjectChoice(o, pad);
}

// Opens or closes the selection caption (no-op if already so). Opening selects the node's current
// choice and sets the pad select flags; closing stops the voice stream, clears the flags and closes
// the caption and the copied text caption.
void SetSelectionCaptionOpen(ObjectScreenCaption* self, s32 v)
{
    s32 flag = (v != 0);
    if (flag != (self->open == 0)) {
        return;
    }
    if (v != 0) {
        SetCurrentObjectChoice((CurrentPlacedObject*)self->node, ((CurrentPlacedObject*)self->node)->choice, 0);
        SetPadSelectFlags(1);
        ResetPadStepRepeat(&g_padRecord);
    } else {
        if (self->sound != 0) {
            StopStreamVoice();
            self->sound = 0;
        }
        ClearPadSelectFlags(1);
        self->vt->hide(self);
        g_copiedTextCaption.vt->hide(&g_copiedTextCaption);
    }
    self->open = v;
}

// Draws the selection caption when it has a node and text: its frame with alpha applied, and the
// text, scaled by a pulse (between 0.9 and 1) driven by the elapsed time.
void DrawSelectionCaption(ObjectScreenCaption* self)
{
    S32P frameColor;
    LayoutBuilder out;
    S32P slot;
    u8 loc[0xB0];

    if (self->node != 0 && self->text[0] != 0) {
        // The frame, faded by the element's blend.
        frameColor = self->colorWord;
        ((u8*)&frameColor)[3] = (u8)((f32)((u8*)&frameColor)[3] * self->blend);
        f32 p = self->w;
        f32 q = self->h;
        s32 held = frameColor.v;
        out.Pos(self->x, self->y);
        out.Size(p, q);
        slot.v = held;
        out.Color(&slot.v);
        out.SetHorizontalAlign(TEXT_ALIGN_CENTER);
        out.SetVerticalAlign(TEXT_ALIGN_CENTER);

        FrameStyle* h = self->frame;
        if (h != 0) {
            slot = *(S32P*)&h->color;
            ((u8*)&h->color)[3] = (u8)((f32)((u8*)&h->color)[3] * self->blend);
            CaptionDrawer::Draw(self->frame, &out, &g_gsPacketWriter);
            *(S32P*)&self->frame->color = slot;
        }
        // The text, pulsing between 0.9 and 1 of its scale.
        f32 r = Sine(g_elapsedTime * 10.0f);
        f32 t = r * 0.5f + 0.5f;
        f32 k = (1.0f - t) * 0.9f + t;
        f32 v = self->scale * k;
        PushFontScale(self->font, v, v);
        InitTextReader((TextReader*)loc, &self->text[0], self->font);
        DrawAlignedText((TextReader*)loc, &out, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}

// Sets the grid selector up: text element, the frame from font 2 (if loaded), a clone of its font,
// its colour (0xDF7F7F7F) and its size, computed from the font heights and four cells of font 4 at
// scale 1.3, plus margins (60 high, 90 wide).
void InitMovieSelector(MovieSelector* self)
{
    SetupScreenElementText(self);
    if (IsFontLoaded(2)) {
        self->frame = &g_movieSelectorFrame;
        self->frame->font = GetFontById(2);
    }
    Font* font = self->font;
    f32 height = 60.0f;
    f32 width = 90.0f;
    const FontVt* vt = font->vt;
    // the class's this-adjustment from its vtable, not a field
    Font* n = vt->clone((Font*)((u8*)font + vt->adj1), 1.0f, 1.0f);
    self->font = n;
    self->color = 0xDF7F7F7F;
    height = (f32)n->height * n->sy + height;
    Font* cellFont = GetFontById(4);
    PushFontScale(cellFont, 1.3f, 1.3f);
    const FontVt* v = cellFont->vt;
    // the class's this-adjustment from its vtable, not a field
    f32 r = v->width((Font*)((u8*)cellFont + v->adj3), 0x5F);
    width = r * 4.0f + width;
    height = height + (f32)cellFont->height * cellFont->sy * 4.0f;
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

// Input of the movie selector: the buttons 0x9B0 (or no pad for 5 s) close it; Cross plays the
// cursor's movie if it is unlocked, else plays sound 0x7B; the d-pad or stick steps move the
// cursor around the 4x4 grid with wrap-around (a horizontal step off an edge also moves a row),
// playing sound 0x79.
void HandleMovieSelectorInput(MovieSelector* self, PadRecord* pad)
{
    s32 stepX;
    s32 stepY;

    // Close, or play the cursor's movie.
    if ((pad->flags & 0x9B0) != 0 || (pad->connectionMode == 1 && 5.0f <= g_gameClock.time)) {
        ClearPadPressedBits(pad, 0x9B0);
        PopStackElement(&g_elementStack);
        return;
    }
    if ((pad->flags & PAD_BUTTON_CROSS) != 0) {
        ClearPadPressedBits(pad, PAD_BUTTON_CROSS);
        if (IsMovieUnlocked(self->cursor) != 0) {
            QueueMovieByIndex(self->cursor);
            return;
        }
        StartSoundEffect(0x7B, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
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
        s32 n = self->cursor;
        s32 q = n / 4;
        s32 r = n % 4;
        if (stepX < 0 && r == 0)
            stepY = -1;
        if (stepX > 0 && r == 3)
            stepY = 1;
        s32 dy = stepY + 4;
        s32 dx = stepX + 4;
        q = (q + dy) % 4;
        r = (r + dx) % 4;
        self->cursor = q * 4 + r;
    }
    StartSoundEffect(0x79, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
}

// Opens or closes the movie selector (no-op if already so). Opening sets the pad select flags,
// shows it and puts the cursor on the last movie unlocked; closing clears the flags and hides it.
void SetMovieSelectorOpen(MovieSelector* self, s32 flag)
{
    if ((flag != 0) != (self->open == 0)) {
        return;
    }
    if (flag != 0) {
        s32 bit = MOVIE_COUNT - 1;
        SetPadSelectFlags(1);
        ResetPadStepRepeat(&g_padRecord);
        self->vt->show(self);
        s32 mask = IsMovieUnlocked(MOVIE_COUNT - 1);
        GameProgress* g = g_saveData;
        for (; bit > 0; bit--) {
            if (g->unlockedMovies & mask) {
                break;
            }
            mask >>= 1;
        }
        self->cursor = bit;
    } else {
        ClearPadSelectFlags(1);
        self->vt->hide(self);
    }
    self->open = flag;
}

// One scale for both axes: the argument goes straight into $f12 and $f13 (an inline's unmodified
// parameter is its constant), so no pseudo of the push's 1.3 is left for the loop's 1.3 to copy.
inline void PushUniformFontScale(Font* font, f32 s) { PushFontScale(font, s, s); }

// Draws the movie selector: the frame (with the element's alpha applied to its colour), the title
// of the cursor's movie ("???" until it is unlocked), sixteen cells of letters 'a'..'p' (an
// underscore for a locked movie) with the cursor's cell pulsing in size, and a line under the
// title.
void DrawMovieSelector(MovieSelector* self)
{
    S32P frameColor;
    LayoutBuilder out;

    frameColor = self->colorWord;
    ((u8*)&frameColor)[3] = (u8)((f32)((u8*)&frameColor)[3] * self->blend);
    f32 p = self->w;
    f32 q = self->h;
    s32 held = frameColor.v;
    out.Pos(self->x, self->y);
    out.Size(p, q);
    {
        // The colour word's slot, reused below for the frame's own colour; its address is named
        // (retail computes it into a register in this block, which gcse then reuses for the
        // string and the line's colour at the same offset).
        S32P slot;
        slot.v = held;
        s32* color = &slot.v;
        out.Color(color);
        out.SetHorizontalAlign(TEXT_ALIGN_CENTER);
        out.SetVerticalAlign(TEXT_ALIGN_START);
        FrameStyle* h = self->frame;
        if (h != 0) {
            slot = *(S32P*)&h->color;
            ((u8*)&h->color)[3] = (u8)((f32)((u8*)&h->color)[3] * self->blend);
            CaptionDrawer::Draw(self->frame, &out, &g_gsPacketWriter);
            *(S32P*)&self->frame->color = slot;
        }
    }
    const char* title = "???";
    if (IsMovieUnlocked(self->cursor) != 0)
        title = GetMovieTitle(self->cursor);
    LayoutBuilder* o = &out;
    f32 half = 0.5f;
    DrawFontString(self->font, title, o, 0, &g_gsPacketWriter);
    f32 left = 18.0f;
    f32 gap = 12.0f;
    Font* f = GetFontById(4);
    PushUniformFontScale(f, 1.3f);
    f32 cellW = f->Width('_');
    f32 cellH = (f32)f->height * f->sy;
    f32 y0 = self->y + (f32)self->font->height * self->font->sy + gap + cellH * half;
    f32 x0 = self->x + left + cellW * half;
    f32 dx = f->Width('_') + left;
    f32 dy = (f32)f->height * f->sy + gap;
    out.w = 0;
    out.h = 0;
    o->horizontalAlign = TEXT_ALIGN_CENTER;
    o->verticalAlign = TEXT_ALIGN_CENTER;
    for (s32 i = 0; i < 4; i++) {
        f32 y = y0 + (f32)i * dy;
        for (s32 j = 0; j < 4; j++) {
            f32 x = x0 + (f32)j * dx;
            s32 n = i * 4 + j;
            char s[2] = { IsMovieUnlocked(n) != 0 ? 'a' + n : '_', 0 };
            out.x = x;
            out.y = y;
            f32 k = 1.0f;
            if (n == self->cursor)
                k = (k - (Sine(g_gameClock.elapsed * 10.0f) * 0.5f + 0.5f)) * 0.1f + k;
            f32 v = self->blend * (k * 1.3f);
            PushFontScale(f, v, v);
            DrawFontString(f, s, &out, 0, &g_gsPacketWriter);
            PopFontScale(f);
        }
    }
    PopFontScale(f);
    s32 y = (s32)(((self->y + (f32)self->font->height * self->font->sy + -1.0f) * 0.45454547f + 1936.0f) * 16.0f);
    S32P slot = *(S32P*)&g_movieSelectorFrame.color;
    DrawLineSegment((s32)((self->x + 1728.0f) * 16.0f), y, 0, (s32)((self->x + self->w + 1728.0f) * 16.0f), y, 0,
                    &slot, 0);
}

// The file's .data, in retail's order from 0x262718. The two styles are built by the static
// initialiser GCC writes for them (ConstructBoxStyles); their bytes are zero until then.
// The rodata from 0x24A7A0 is ShowCurrentObjectCaptions's strings ("" to the mission prompt) and
// DrawMovieSelector's "???", all literals.
PartHolderLinks g_partHolderLinks = {
    { { 2, 0x51A, 0x2D0 }, { 2, 0x51B, 0x2D4 }, { 2, 0x51C, 0x2D8 }, { 2, 0x51D, 0x2DC },
      { 2, 0x51E, 0x2E0 }, { 2, 0x51F, 0x2E4 }, { 2, 0x520, 0x2E8 }, { 2, 0x521, 0x2EC },
      { 2, 0x522, 0x2F0 } },
    0
};
ObjectLink g_currentPlacedObjectLinks[18] = {
    { 0, 0x4F9, 0x2DC }, { 0, 0x4FA, 0x2E4 }, { 0, 0x4FB, 0x2EC }, { 1, 0x4FC, 0x2F4 },
    { 0, 0x50B, 0x328 }, { 0, 0x50C, 0x32C }, { 0, 0x50D, 0x330 }, { 0, 0x50E, 0x334 },
    { 0, 0x50F, 0x338 }, { 1, 0x510, 0x310 }, { 1, 0x511, 0x314 }, { 1, 0x512, 0x318 },
    { 1, 0x513, 0x31C }, { 1, 0x514, 0x320 }, { 7, 0x33B, 0x33C }, { 7, 0x33C, 0x340 },
    { 7, 0x33D, 0x344 }, { 7, 0x33E, 0x348 }
};
ChoiceKeys g_choiceKeys[6] = {
    { 0x4FF, 0x505 }, { 0x500, 0x506 }, { 0x501, 0x507 }, { 0x502, 0x508 }, { 0x503, 0x509 },
    { 0x504, 0x50A }
};
KeyRecord g_choiceSounds[6] = {
    { 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0x635DE216, 0x4EC49A4B, 0xE334472E, 0xCEF69512, 0x21FD26D6, 0x635CED13, 0xE33445A7, 0x4EC400FB },
    { 0x3FB4CB9D, 0xE4C59CDC, 0xB54DAA16, 0x74DAA291, 0x4E0ADF39, 0x3FB04A25, 0xB54DA89D, 0xE4C5FF1C },
    { 0x51EAF76B, 0xB417FD43, 0x999B48BC, 0xA609B70E, 0x7503D2C5, 0x51EAB865, 0x999B4A34, 0xB41790D3 },
    { 0xA46F3D2E, 0x368721CE, 0xF314B84E, 0x702E7249, 0x5011BB12, 0xA47BDDCC, 0xF314BAC4, 0x3687A2FE },
    { 0x4BEF3327, 0x61E51B24, 0x2E2955B0, 0xFEF61D5D, 0x4AC1B015, 0x4BE71C67, 0x2E29573C, 0x61E5EF04 }
};
KeyRecord g_defaultChoiceSound = { 0xAD5AA16C, 0xC4D11624, 0x183E0989, 0x9870DBBF, 0xC74A50B2, 0xAD59F526, 0x183E0BF2, 0xC4D06934 };
// Six words of floats; the code reads only the first (SetCurrentObjectChoice, InitSelectionCaption).
f32 g_choiceSoundGap = 20.0f;
f32 D_00262974 = 0.5f;
f32 D_00262978 = 2.0f;
f32 D_0026297C = 0.0f;
f32 D_00262980 = 0.1f;
f32 D_00262984 = 0.0f;
BuiltFrameStyle g_selectionCaptionFrame(FRAME_LINE_SINGLE, 2, 1, 0.3f);
f32 D_002629A4 = 0.5f;
BuiltFrameStyle g_movieSelectorFrame(FRAME_LINE_SINGLE, 2, 1, 0.3f);  // D_002629C0, which DrawMovieSelector reads, is its colour

// The static initialiser above (ConstructBoxStyles) is followed in retail by 12 bytes the linker left
// of a setter this file wrote out, then the file's _GLOBAL_$I$ (ConstructBoxStylesAtStartup).
LINKER_REMNANT_AFTER_INIT(func_0016C440);
