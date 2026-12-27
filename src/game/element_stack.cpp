// SPDX-License-Identifier: CC0-1.0
// The stack of screen elements the menus push and pop (g_elementStack), its handling of the pad by
// state, and the tests of whether the menus and the fade are closed.
#include "common.h"
#include "scalar_math.h"
#include "sound_volume_channel.h"
#include "pause_menu_page.h"
#include "warp_page.h"
#include "game_clock.h"
#include "pad_record.h"
#include "memory_card.h"
#include "screen_fade.h"
#include "functions/disc_access.h"
#include "functions/game_clock.h"
#include "functions/memory_card.h"
#include "functions/screen_element.h"
#include "functions/screen_element_set.h"
#include "functions/pad_input.h"
#include "functions/pad_pattern.h"
#include "binocucom.h"
#include "pause_menu.h"
#include "screen_element.h"
#include "element_stack.h"
#include "functions/sound_system.h"
#include "functions/game_progress.h"
#include "functions/level_exit.h"
#include "functions/world.h"
#include "functions/world_builtins.h"
#include "functions/element_stack.h"
#include "functions/screen_fade.h"
#include "pad_pattern.h"
#include "sound_level.h"
#include "functions/pause_menu.h"

ElementStack g_elementStack = {0};

// Probably how a 16-bit LZSS copy code divides between its offset and its length.
struct LzssFormat {
    s32 minLength;          // the length a code of 0 stands for
    s32 offsetBits;
    s32 lengthBits;
    s32 lengthMask;
};

// Unused.
LzssFormat g_unusedLzssFormats[] = {
    { 3, 10, 6, 0x3F },
    { 3, 11, 5, 0x1F },
};

// How long the game takes to slow to a stop for a pause, and to speed back up after it, in seconds.
#define PAUSE_SECONDS 0.2f
#define UNPAUSE_SECONDS 0.5f
// A level load keeps the pad from everyone until the new level has run this long, in seconds.
#define LEVEL_LOAD_PAD_HOLD_TIME 0.1f
// The volume of the music and the effects while the game stands still, as a share of the full one.
#define STOPPED_VOLUME 0.6f

// Initializes the game's element stack, which the pause menu and the map are pushed on.
void InitGlobalElementStack(void)
{
    InitElementStack(&g_elementStack);
}

// Enters play with no resume state, with nothing on the stack but its empty base slot.
void InitElementStack(ElementStack* self)
{
    self->resumeState = ELEMENT_STACK_NONE;
    self->state = ELEMENT_STACK_NONE;
    SetElementStackState(self, ELEMENT_STACK_PLAY);
    self->items[0] = NULL;
    self->count = 1;
}

// Whether the boot memory card check has nothing left to show: no menu page is up, and the player
// dismissed the card's report or its saves were read without trouble.
static inline s32 IsMemoryCardCheckOver()
{
    return g_pauseMenuElement.mode == SCREEN_ELEMENT_MODE_HIDDEN
        && (g_memoryCard.displayMode == MEMORY_CARD_DISPLAY_DISMISSED
            || (g_memoryCard.displayMode == MEMORY_CARD_DISPLAY_REPORT
                && g_memoryCard.state == MEMORY_CARD_STATE_SLOTS_LOADED));
}

// Enters play, which resumes the saved state when there is one.
void ResumeElementStackState(ElementStack* self)
{
    SetElementStackState(self, ELEMENT_STACK_PLAY);
}

// Once a frame: reads the pad (a blank one while the menus may not have it), reacts to it by the
// stack's state, then hands it to the top element and updates the screen elements. Opening a page or the map and
// loading a level may set the state themselves; it then stays as they left it.
void UpdateElementStack(ElementStack* self)
{
    f32 sinceStateSet = g_gameClock.elapsed - self->stateTime;
    s32 nextState = self->state;
    PadRecord* pad = (g_padRouting & PAD_ROUTING_SCREENS) ? &g_padRecord : &g_blankPadRecord;
    s32 resumeWhenEmpty = 0;
    if ((g_padSelectFlags & PAD_SELECT_LEVEL_LOAD) && g_gameClock.time > LEVEL_LOAD_PAD_HOLD_TIME) {
        ClearPadSelectFlags(PAD_SELECT_LEVEL_LOAD);
    }
    switch (self->state) {
    // Goes on to the next level once the memory card check is over and its page closed.
    case ELEMENT_STACK_MEMORY_CARD:
        if (IsMemoryCardCheckOver()) {
            TakeLevelExit(FindDefaultLevelExit());
        }
        break;
    // The title screen: Start resumes the newest save or starts a new game, Select opens the
    // options and, in PAL, Triangle the language page when there is a choice of languages.
    case ELEMENT_STACK_TITLE: {
        u32 pressed = pad->pressed;
        if (pressed & PAD_BUTTON_START) {
            ClearPadPressedBits(pad, PAD_BUTTON_START);
            CardSlot* newestSlot = g_memoryCard.newestSlot;
            g_memoryCard.saveSlot = newestSlot;
            if (newestSlot) {
#ifdef VERSION_EU
                // PAL: the card's report is shown before its image is applied
                SetMemoryCardDisplayMode(&g_memoryCard, MEMORY_CARD_DISPLAY_REPORT);
#endif
                LoadGameFromMemoryCardSlot(&g_memoryCard);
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
    // Play: Start pauses, and so does a controller unplugged once the level has run 5 seconds;
    // Select opens the map if the level has one.
    case ELEMENT_STACK_PLAY:
        if ((g_padSelectFlags & PAD_SELECT_SCENE) || g_screenFade.mode != SCREEN_FADE_MODE_IDLE) {
            break;
        }
        if ((pad->pressed & PAD_BUTTON_START)
            || (pad->connectionMode == PAD_MODE_SEARCHING && g_gameClock.time >= PAD_MISSING_CHECK_START)) {
            SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_PAUSED);
            nextState = self->state;
            ClearPadPressedBits(pad, PAD_BUTTON_START);
        } else if ((pad->pressed & PAD_BUTTON_SELECT) && g_warpMenu.current
                   && g_warpMenu.current->mode == WARP_PAGE_CLOSED) {
            PushStackElement(self, &g_warpMenu);
            nextState = self->state;
            ClearPadPressedBits(pad, PAD_BUTTON_SELECT);
        }
        break;
    // The game slows to a stop, then stays paused.
    case ELEMENT_STACK_PAUSING:
        if (sinceStateSet <= PAUSE_SECONDS) {
            ApplyStackTimeScale(self, (PAUSE_SECONDS - sinceStateSet) * (1.0f / PAUSE_SECONDS));
        } else {
            nextState = ELEMENT_STACK_PAUSED;
        }
        break;
    // The game speeds back up, then plays on.
    case ELEMENT_STACK_UNPAUSING:
        if (sinceStateSet <= UNPAUSE_SECONDS) {
            ApplyStackTimeScale(self, sinceStateSet * (1.0f / UNPAUSE_SECONDS));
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
    ScreenElement* top = self->items[self->count - 1];
    if (top) {
        if (top->vt->handlePad) {
            top->vt->handlePad(top, pad);
        }
    } else if (resumeWhenEmpty) {
        SetElementStackState(self, ELEMENT_STACK_PLAY);
    }
    StepDiscSectorCheck();
    UpdateScreenElements();
}

// Pushes a screen element onto the stack and tells the old top and the new one. The first element
// pushed over the game pauses the voice line that is playing.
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
    self->items[self->count++] = element;
    if (element->vt->pushed) {
        element->vt->pushed(element);
    }
}

// Pops the top screen element off the stack and tells it and the element below. The voice line
// resumes once the stack is back to the game.
void PopStackElement(ElementStack* self)
{
    ScreenElement* popped = self->items[--self->count];
    if (popped->vt->setTopOfStack) {
        popped->vt->setTopOfStack(popped, 0);
    }
    if (popped->vt->popped) {
        popped->vt->popped(popped);
    }
    if (self->count >= 2) {
        ScreenElement* newTop = self->items[self->count - 1];
        if (newTop->vt->setTopOfStack) {
            newTop->vt->setTopOfStack(newTop, 1);
        }
    }
    if (IsStreamVoiceLocked() && self->count == 1) {
        ResumeStreamVoice();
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

// Pops every element above the base slot, forgets the resume state, stops the pad's vibration
// pattern and resets the screen elements.
void ResetElementStack(ElementStack* self)
{
    while (self->count >= 2) {
        PopStackElement(self);
    }
    self->items[0] = NULL;
    self->count = 1;
    self->resumeState = ELEMENT_STACK_NONE;
    SetPadPatternState(g_padRecord.patternPlayer, PAD_PATTERN_RELEASING);
    ResetScreenElements();
}

// Switches the stack's state (play stands for the resume state when one is set). Leaving the title
// screen hides its logo and prompt. Each state does its own setup as it is entered and, but for the pausing, unpausing
// and fade states, sets the game clock's scale: stopped while paused or in the warp menu, else normal.
void SetElementStackState(ElementStack* self, s32 state)
{
    if (state == ELEMENT_STACK_PLAY && self->resumeState != ELEMENT_STACK_NONE) {
        state = self->resumeState;
    }
    if (self->state == state) {
        return;
    }
    switch (self->state) {
    case ELEMENT_STACK_MEMORY_CARD:
        break;
    case ELEMENT_STACK_TITLE:
        g_titleElement.vt->hide(&g_titleElement);
        g_titlePromptElement.vt->hide(&g_titlePromptElement);
        ReleasePadSelectFlag(g_currentWorld);
        break;
    }
    self->state = state;
    self->stateTime = g_gameClock.elapsed;
    switch (state) {
    case ELEMENT_STACK_MEMORY_CARD:
        if (g_memoryCard.displayMode == MEMORY_CARD_DISPLAY_OFF) {
            SetMemoryCardDisplayMode(&g_memoryCard, MEMORY_CARD_DISPLAY_REPORT);
        }
        SetScreenFadeMode(&g_screenFade, SCREEN_FADE_MODE_IDLE);
        ApplyStackTimeScale(self, 1.0f);
        break;
    case ELEMENT_STACK_TITLE:
        ApplyStackTimeScale(self, 1.0f);
        g_titleElement.vt->show(&g_titleElement);
        g_titlePromptElement.vt->show(&g_titlePromptElement);
        AcquirePadSelectFlag(g_currentWorld);
        InitVibrationSetting();
        break;
    case ELEMENT_STACK_HIDEOUT:
        ApplyStackTimeScale(self, 1.0f);
        break;
    case ELEMENT_STACK_PLAY:
        ApplyStackTimeScale(self, 1.0f);
        g_previousSoundLevel = SOUND_LEVEL_SETTLED;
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

// Scales the game clock and dims the music and the effects with it.
void ApplyStackTimeScale(ElementStack* self, f32 scale)
{
    if (g_gameClock.time > 0.0f) {
        f32 volume = Lerp(scale, STOPPED_VOLUME, 1.0f);
        SetVolumeChannelFactor(VOLUME_ROW_TIME_SCALE, VOLUME_CHANNEL_MUSIC, volume);
        SetVolumeChannelFactor(VOLUME_ROW_TIME_SCALE, VOLUME_CHANNEL_EFFECTS, volume);
    }
    SetGameClockScale(scale);
}

// Whether no fade is on and neither the pause menu nor the map is open or on screen.
static inline s32 IsFadeIdleAndMenusClosed()
{
    if (g_screenFade.mode != SCREEN_FADE_MODE_IDLE || g_pauseMenuElement.open != 0
        || g_pauseMenuElement.mode != SCREEN_ELEMENT_MODE_HIDDEN
        || g_warpMenu.open != 0 || g_warpMenu.mode != SCREEN_ELEMENT_MODE_HIDDEN) {
        return 0;
    }
    return 1;
}

// Whether nothing covers the game: no fade, no scene that holds the pad, no pause menu page but the
// main one, no map, and no Binocucom view, conversation or cutscene caption.
s32 AreMenusAndFadeClear(void)
{
    if (g_screenFade.mode != SCREEN_FADE_MODE_IDLE || IsPadSelectFlagHeld(g_currentWorld)
        || (g_pauseMenuElement.open != 0 && g_pauseMenuElement.page != PAUSE_MENU_PAGE_PAUSED)
        || g_warpMenu.open != 0 || g_warpMenu.mode != SCREEN_ELEMENT_MODE_HIDDEN
        || g_binocucomScreen.state == BINOCUCOM_STATE_CONVERSATION
        || g_binocucomScreen.state == BINOCUCOM_STATE_LOOK
        || g_binocucomScreen.state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        return 0;
    }
    return 1;
}

// The test the Binocucom's screen is drawn by (DrawBinocucomScreen).
s32 AreMenusClosed(void)
{
    return IsFadeIdleAndMenusClosed();
}

// Whether the portrait windows may be drawn: AreMenusClosed holds, and neither Sly's own look through
// the Binocucom nor a cutscene caption is up.
s32 IsPortraitWindowDrawAllowed(void)
{
    if (g_screenFade.mode != SCREEN_FADE_MODE_IDLE || g_pauseMenuElement.open != 0
        || g_pauseMenuElement.mode != SCREEN_ELEMENT_MODE_HIDDEN
        || g_warpMenu.open != 0 || g_warpMenu.mode != SCREEN_ELEMENT_MODE_HIDDEN
        || g_binocucomScreen.state == BINOCUCOM_STATE_CUTSCENE_CAPTION
        || g_binocucomScreen.state == BINOCUCOM_STATE_LOOK) {
        return 0;
    }
    return 1;
}

// Whether the speakers' models may be drawn in their portrait windows: the same test as AreMenusClosed.
s32 AreMenusClosedForPortraits(void)
{
    return IsFadeIdleAndMenusClosed();
}
