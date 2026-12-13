// SPDX-License-Identifier: CC0-1.0
// The file from 0x1E9088 to 0x1E9B30 (its .rodata from 0x24E670, its .data from 0x275BC0): the
// stack of screen elements the menus push and pop (g_elementStack), its handling of the pad by
// state, and the tests of whether the menus and the fade are closed. The range 0x1E88D0 to 0x1F2758
// has one static initializer, warp_menu.cpp's at its end, and retail shows no padding or other file
// edge inside it, so it could have been one file; it is cut by role, and each cut is a choice
// (matching/docs/AGENT_WORKFLOW.md, "Finding and proving a file"). Its start could lie from
// 0x1E8DB0 to 0x1E9088 (raleigh_boss.cpp says why). Its last .rodata is read by
// SetElementStackState, which ends at 0x1E98E8, and the next file's first (StepMemoryChecksum's
// g_memoryChecksumFailed) from 0x1E9B30 on, so its end could lie from 0x1E98E8 to 0x1E9B30; both
// cuts are where the element stack's functions begin and end. Its .data ends with an unread word
// and table; the word must be here, since the next file's .data starts on 8. It reads g_screenFade
// (include/screen_fade.h), defined after it. Its name is ours, after the element stack.
#include "common.h"
#include "sound_volume_channel.h"
#include "pause_menu_page.h"
#include "warp_page.h"
#include "globals.h"
#include "game_clock.h"
#include "pad_record.h"
#include "memory_card.h"
#include "sound_level.h"
#include "screen_fade.h"
#include "functions/disc_access.h"
#include "functions/game_clock.h"
#include "functions/memory_card.h"
#include "functions/screen_element_set.h"
#include "functions/pad_input.h"
#include "functions/chest_hunt.h"
#include "functions/screen_element.h"
#include "functions/sound_system.h"
#include "functions/game_progress.h"
#include "functions/oscillator.h"
#include "functions/world.h"
#include "functions/element_stack.h"
#include "functions/screen_fade.h"
#include "pad_pattern.h"
#ifdef VERSION_EU
#include "pal_language.h"
#endif

// Other files' data.
extern s32 g_binocucomScreenState;
extern s32 g_pauseMenuMode;
void SetPauseMenuLayerPage(PauseMenu* self, s32 idx, s32 value);

// The whole element stack (0x34 bytes, to 0x275BF4): its first word is padding, the rest are the
// state, the elements, their count and the resume state that the readers name by field.
ElementStack g_elementStack = {0};
// Unread and unexplained: a table that ends the file's .data. GCC puts an array of 8 bytes or
// more at a multiple of 8, so a word of padding comes between the stack and it.
s32 g_elementStackUnusedWords[8] = { 3, 10, 6, 63, 3, 11, 5, 31 };

// Initializes the global element stack that the pause and map screens push to and pop from.
void InitGlobalElementStack(void)
{
    InitElementStack(&g_elementStack);
}

// Clears the saved and pending states, enters play and leaves the stack holding only its empty
// base slot.
void InitElementStack(ElementStack* self)
{
    self->resumeState = ELEMENT_STACK_NO_RESUME;
    self->state = -1;
    SetElementStackState(self, ELEMENT_STACK_PLAY);
    self->items[0] = NULL;
    self->count = 1;
}

// Enters play, which resumes the saved state when there is one.
void ResumeElementStackState(void* self)
{
    SetElementStackState((ElementStack*)self, ELEMENT_STACK_PLAY);
}

// Once a frame, from the main loop: the element stack reads the pad (the real one when routing bit
// 4 lets the menus have it) and reacts by its state, then hands the pad to the top element. On the
// title screen Start resumes the newest save (or starts a new game) and Select opens the options
// (in PAL, when more than one language is on offer, Triangle the language page);
// in play Start (or a missing pad, once the level's game time has reached 5 s) pauses and Select
// opens the map. The pause eases the game clock down and back up; a paused state with nothing left
// on the stack resumes play.
void UpdateElementStack(ElementStack* self)
{
    f32 sinceStateSet = g_gameClock.elapsed - self->stateTime;
    s32 nextState = self->state;
    PadRecord* pad;
    s32 resumeWhenEmpty;
    if (g_padRouting & PAD_ROUTING_SCREENS) {
        pad = &g_padRecord;
    } else {
        pad = &g_blankPadRecord;
    }
    resumeWhenEmpty = 0;
    if (g_padSelectFlags & PAD_SELECT_LEVEL_LOAD) {
        if (0.1f < g_gameClock.time) {
            ClearPadSelectFlags(PAD_SELECT_LEVEL_LOAD);
        }
    }
    switch (self->state) {
    // Once the memory card dialog comes up, the active level exit finishes.
    case ELEMENT_STACK_MEMORY_CARD: {
        s32 cardDialogShown = 0;
        if (g_pauseMenuMode == SCREEN_ELEMENT_MODE_HIDDEN) {
            s32 cardDisplay = g_memoryCard.displayMode;
            if (cardDisplay == MEMORY_CARD_DISPLAY_DISMISSED || (cardDisplay == MEMORY_CARD_DISPLAY_REPORT && g_memoryCard.state == MEMORY_CARD_STATE_SLOTS_LOADED)) {
                cardDialogShown = 1;
            }
        }
        if (cardDialogShown) {
            StartLevelExitFinish((LevelExit*)FindActiveLevelExit());
        }
        break;
    }
    // The title screen: Start resumes the newest save (or a new game), Select opens the options;
    // in PAL, Triangle opens the language page when more than one language is offered.
    case ELEMENT_STACK_TITLE: {
        u32 pressed = pad->pressed;
        if (pressed & PAD_BUTTON_START) {
            CardSlot* newestSlot;
            ClearPadPressedBits(pad, PAD_BUTTON_START);
            newestSlot = g_memoryCard.newestSlot;
            g_memoryCard.saveSlot = newestSlot;
            if (newestSlot) {
#ifdef VERSION_EU
                // PAL: the card's report is shown before its image is applied
                SetMemoryCardDisplayMode(&g_memoryCard, MEMORY_CARD_DISPLAY_REPORT);
#endif
                ApplyMemoryCardImage(&g_memoryCard);
            } else {
                ResetGameProgress(g_saveData);
            }
            ResumeAtSavedLevel();
            nextState = self->state;
        } else if (pressed & PAD_BUTTON_SELECT) {
            ClearPadPressedBits(pad, PAD_BUTTON_SELECT);
            SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_OPTIONS);
            nextState = self->state;
        }
#ifdef VERSION_EU
        else if (g_languageCount >= 2 && (pressed & PAD_BUTTON_TRIANGLE)) {
            ClearPadPressedBits(pad, PAD_BUTTON_TRIANGLE);
            SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_LANGUAGE);
            nextState = self->state;
        }
#endif
        break;
    }
    // Play: Start, or a missing pad (PAD_MODE_SEARCHING) once the level's game time has reached 5
    // seconds, pauses; Select opens the map once there is one.
    case ELEMENT_STACK_PLAY: {
        if (g_padSelectFlags & PAD_SELECT_SCENE) break;
        if (g_screenFade.mode) break;
        {
            u32 pressed = pad->pressed;
            if ((pressed & PAD_BUTTON_START) || (pad->connectionMode == PAD_MODE_SEARCHING && 5.0f <= g_gameClock.time)) {
                SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_PAUSED);
                nextState = self->state;
                ClearPadPressedBits(pad, PAD_BUTTON_START);
            } else if ((pressed = pad->pressed) & PAD_BUTTON_SELECT) {
                WarpPageList* map = &g_mapScreenList;
                WarpPage* page = map->current;
                if (page == NULL) break;
                if (page->mode) break;
                PushStackElement(self, map);
                nextState = self->state;
                ClearPadPressedBits(pad, PAD_BUTTON_SELECT);
            }
        }
        break;
    }
    // The game slows to a stop over 0.2 seconds, then stays paused.
    case ELEMENT_STACK_PAUSING:
        if (sinceStateSet <= 0.2f) {
            ApplyStackTimeScale(self, (0.2f - sinceStateSet) * 5.0f);
        } else {
            nextState = ELEMENT_STACK_PAUSED;
        }
        break;
    // The game speeds back up over 0.5 seconds after the pause menu closes.
    case ELEMENT_STACK_UNPAUSING:
        if (sinceStateSet <= 0.5f) {
            ApplyStackTimeScale(self, sinceStateSet + sinceStateSet);
        } else {
            nextState = ELEMENT_STACK_PLAY;
        }
        break;
    // Play resumes once every element is off the stack.
    case ELEMENT_STACK_HIDEOUT:
    case ELEMENT_STACK_PAUSED:
    case ELEMENT_STACK_WARP_MENU:
        resumeWhenEmpty = 1;
        break;
    case ELEMENT_STACK_SCREEN_FADE:
    default:
        break;
    }
    SetElementStackState(self, nextState);
    {
        ScreenElement* top = self->items[self->count - 1];
        if (top) {
            if (top->vt->handlePad) {
                top->vt->handlePad(top, pad);
            }
        } else if (resumeWhenEmpty) {
            SetElementStackState(self, ELEMENT_STACK_PLAY);
        }
    }
    StepDiscSectorCheck();
    UpdateScreenElements();
}

// Pushes a screen element onto the element stack: the stream voice pauses when the first element
// goes on above the base slot, the old top hears it is no longer on top and the new one that it is,
// then the new one runs its pushed slot.
void PushStackElement(ElementStack* self, ScreenElement* element)
{
    if (IsStreamVoiceLocked() && self->count == 1) {
        PauseStreamVoice();
    }
    if (self->count >= 2) {
        ScreenElement* oldTop = self->items[self->count - 1];
        if (oldTop->vt->setTopOfStack) {
            oldTop->vt->setTopOfStack(oldTop, 0);
        }
    }
    if (element->vt->setTopOfStack) {
        element->vt->setTopOfStack(element, 1);
    }
    s32 index = self->count;
    self->items[index] = element;
    self->count = index + 1;
    if (element->vt->pushed) {
        element->vt->pushed(element);
    }
}

// Pops the top screen element off the stack: it hears it is no longer on top and runs its popped
// slot, the element below hears it is on top again, and the stream voice resumes once only the base
// slot is left.
void PopStackElement(ElementStack* self)
{
    ScreenElement* popped = self->items[--self->count];
    if (popped->vt->setTopOfStack) popped->vt->setTopOfStack(popped, 0);
    if (popped->vt->popped) popped->vt->popped(popped);
    if (self->count >= 2) {
        ScreenElement* newTop = self->items[self->count - 1];
        if (newTop->vt->setTopOfStack) newTop->vt->setTopOfStack(newTop, 1);
    }
    if (IsStreamVoiceLocked()) {
        if (self->count == 1) ResumeStreamVoice();
    }
}

// Draws the screen elements; the main loop calls it once a frame after the world draw.
void DrawAllScreenElements(ElementStack* stack)
{
    DrawScreenElements();
}

// Lets each shown screen element queue its draw (queueDraw); the main loop calls it before the
// world is drawn.
void QueueScreenElementDraws(ElementStack* stack)
{
    QueueEachScreenElementDraw();
}

// Pops every element above the base slot, forgets the resume state, puts the pad's pattern player
// in its state 3 and resets the screen elements.
void ResetElementStack(ElementStack* self)
{
    while (self->count >= 2) {
        PopStackElement(self);
    }
    s32 baseCount = 1;
    self->resumeState = ELEMENT_STACK_NO_RESUME;
    PadRecord* pad = &g_padRecord;
    self->count = baseCount;
    self->items[0] = NULL;
    SetPadPatternState(pad->patternPlayer, PAD_PATTERN_RELEASING);
    ResetScreenElements();
}

// Switches the stack's state (play stands for the resume state when one is set). Leaving the title
// screen hides its title and prompt and gives the pad select flag back. Entering a state sets the
// game clock's scale (stopped while paused or in the warp menu, else normal) and does the state's
// set-up: the memory card display and a clear fade, the title screen's title, prompt and select
// flag, a fresh sound level for play, the counter captions hidden for a level fade.
void SetElementStackState(ElementStack* self, s32 state)
{
    if (state == ELEMENT_STACK_PLAY) {
        s32 resume = self->resumeState;
        if (resume != ELEMENT_STACK_NO_RESUME) state = resume;
    }
    if (self->state != state) {
        if (self->state != ELEMENT_STACK_MEMORY_CARD) {
            if (self->state == ELEMENT_STACK_TITLE) {
                g_titleElement.vt->hide(&g_titleElement);
                g_promptElement.vt->hide(&g_promptElement);
                ReleasePadSelectFlag(g_currentWorld);
            }
        }
        self->state = state;
        self->stateTime = g_gameClock.elapsed;
        switch (state) {
        case ELEMENT_STACK_MEMORY_CARD:
            if (g_memoryCard.displayMode == MEMORY_CARD_DISPLAY_OFF) SetMemoryCardDisplayMode(&g_memoryCard, MEMORY_CARD_DISPLAY_REPORT);
            SetScreenFadeMode(&g_screenFade, SCREEN_FADE_MODE_IDLE);
            ApplyStackTimeScale(self, 1.0f);
            break;
        case ELEMENT_STACK_TITLE:
            ApplyStackTimeScale(self, 1.0f);
            g_titleElement.vt->show(&g_titleElement);
            g_promptElement.vt->show(&g_promptElement);
            AcquirePadSelectFlag(g_currentWorld);
            InitPadPatternSetting();
            break;
        case ELEMENT_STACK_HIDEOUT:
            ApplyStackTimeScale(self, 1.0f);
            break;
        case ELEMENT_STACK_PLAY:
            ApplyStackTimeScale(self, 1.0f);
            g_previousSoundLevel = -100;    // none
            break;
        case ELEMENT_STACK_PAUSED:
        case ELEMENT_STACK_WARP_MENU:
            ApplyStackTimeScale(self, 0.0f);
            break;
        case ELEMENT_STACK_SCREEN_FADE:
            g_livesCaption.vt->hide(&g_livesCaption);
            g_clueBottleCaption.vt->hide(&g_clueBottleCaption);
            g_keyCountCaption.vt->hide(&g_keyCountCaption);
            g_coinCountCaption.vt->hide(&g_coinCountCaption);
            break;
        }
    }
}

// Scales the game clock and, while game time runs, the effects' and the music's volume
// (VOLUME_ROW_TIME_SCALE) with it, but only down to 60% (the volume is the scale lifted 0.6 of the
// way to 1), so that sound dims as the game slows to a pause.
void ApplyStackTimeScale(ElementStack* self, f32 scale)
{
    if (0.0f < g_gameClock.time) {
        float volume = (1.0f - scale) * 0.6f + scale;
        SetVolumeChannelFactor(VOLUME_ROW_TIME_SCALE, VOLUME_CHANNEL_MUSIC, volume);
        SetVolumeChannelFactor(VOLUME_ROW_TIME_SCALE, VOLUME_CHANNEL_EFFECTS, volume);
    }
    SetGameClockScale(scale);
}

// True when nothing is covering the game: no screen fade, no pad-select hold, the pause menu not
// open on a page other than the main one ("Paused" counts as clear), the map list closed and
// hidden, and the Binocucom screen showing neither its view, a conversation in it, nor a cutscene
// caption (g_binocucomScreenState).
s32 AreMenusAndFadeClear(void)
{
    if (g_screenFade.mode != SCREEN_FADE_MODE_IDLE || IsPadSelectFlagHeld(g_currentWorld) != 0
        || (g_pauseMenuElement.open != 0 && g_pauseMenuElement.page != PAUSE_MENU_PAGE_PAUSED)
        || g_mapScreenList.open != 0 || g_mapScreenList.mode != SCREEN_ELEMENT_MODE_HIDDEN
        || g_binocucomScreenState == BINOCUCOM_STATE_CONVERSATION || g_binocucomScreenState == BINOCUCOM_STATE_LOOK
        || g_binocucomScreenState == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        return 0;
    }
    return 1;
}

// True when no screen fade is on and neither the pause menu nor the map list is open or on screen.
s32 AreMenusClosed(void)
{
    if (g_screenFade.mode != SCREEN_FADE_MODE_IDLE || g_pauseMenuElement.open != 0 || g_pauseMenuElement.mode != SCREEN_ELEMENT_MODE_HIDDEN
        || g_mapScreenList.open != 0 || g_mapScreenList.mode != SCREEN_ELEMENT_MODE_HIDDEN) {
        return 0;
    }
    return 1;
}

// True when the portrait arc may be drawn: no screen fade, the pause menu and map list closed and
// idle, and the Binocucom screen in neither state 1 (its view) nor 4 (a cutscene caption).
s32 IsArcDrawAllowed(void)
{
    if (g_screenFade.mode != SCREEN_FADE_MODE_IDLE || g_pauseMenuElement.open != 0 || g_pauseMenuElement.mode != SCREEN_ELEMENT_MODE_HIDDEN
        || g_mapScreenList.open != 0 || g_mapScreenList.mode != SCREEN_ELEMENT_MODE_HIDDEN
        || g_binocucomScreenState == BINOCUCOM_STATE_CUTSCENE_CAPTION || g_binocucomScreenState == BINOCUCOM_STATE_LOOK) {
        return 0;
    }
    return 1;
}

// The same test as AreMenusClosed, a separate copy used beside the arc functions.
s32 AreArcMenusClosed(void)
{
    if (g_screenFade.mode != SCREEN_FADE_MODE_IDLE || g_pauseMenuElement.open != 0 || g_pauseMenuElement.mode != SCREEN_ELEMENT_MODE_HIDDEN
        || g_mapScreenList.open != 0 || g_mapScreenList.mode != SCREEN_ELEMENT_MODE_HIDDEN) {
        return 0;
    }
    return 1;
}
