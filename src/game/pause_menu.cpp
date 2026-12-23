// SPDX-License-Identifier: CC0-1.0
// The loading bar (LoadProgress), which is never shown, and the pause menu (g_pauseMenuElement,
// PauseMenu in screen_element.h).
//
// The pause menu is one screen element that shows one page at a time (PauseMenuPage; its title,
// scales and choices are in g_pauseMenuPages). Three layers ask for pages (SetPauseMenuLayerPage):
// the menu's own pages, the memory card's questions and notices over them, and the disc-removed
// notice over everything; the highest layer that asks shows its page. While a page is up the menu
// is on g_elementStack, whose top gets the pad (HandlePauseMenuInput). Opening slows the game to a stop
// and closing speeds it up again (SetPauseMenuOpen). A page change while the box is shown slides
// it out and the next page in (SetPauseMenuMode).
//
// Cross takes a choice (ActivatePauseMenuSelection), Triangle or Start backs out
// (CancelPauseMenuPage), and Square erases a save slot. PAL has two pages more: Language, reached
// from the title screen, and a warning about a boot-swap disc.
#include "common.h"
#include "background_job.h"
#include "chest_hunt_manager.h"
#include "class_id.h"
#include "element_stack.h"
#include "font.h"
#include "font_frame.h"
#include "frame_style_box.h"
#include "game_clock.h"
#include "game_progress.h"
#include "gs_color.h"
#include "gs_double_buffer.h"
#include "load_progress.h"
#include "memory_card.h"
#include "menu_text.h"
#include "object_finder.h"
#include "packet_writer.h"
#include "pad_record.h"
#include "vehicle_race.h"
#include "pause_menu_page.h"
#include "scalar_math.h"
#include "screen_element.h"
#include "screen_fade.h"
#include "screen_to_gs.h"
#include "shapes.h"
#include "sound_effect.h"
#include "sound_effect_id.h"
#include "state_graph.h"
#include "controllable.h"
#include "world_load_request.h"
#include "functions/camera_zone.h"
#include "functions/chest_hunt.h"
#include "functions/display.h"
#include "functions/effect_spawner.h"
#include "functions/element_stack.h"
#include "functions/font.h"
#include "functions/game_clock.h"
#include "functions/game_progress.h"
#include "functions/global_tables.h"
#include "functions/draw_requests.h"
#include "functions/iop_commands.h"
#include "functions/math_helpers.h"
#include "functions/memory_card.h"
#include "functions/oscillator.h"
#include "functions/packet_writer.h"
#include "functions/pad_input.h"
#include "functions/vehicle_effects.h"
#include "functions/pause_menu.h"
#include "functions/placed_object.h"
#include "functions/render_frame.h"
#include "functions/screen_element.h"
#include "functions/screen_element_set.h"
#include "functions/screen_fade.h"
#include "functions/sine.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/substring.h"
#include "functions/controllable.h"
#include "functions/text_format.h"
#include "functions/world.h"
#ifdef VERSION_EU
#include "pal_language.h"
#include "pal_text.h"

// The world's voice key of the autosave notice's line (GetWorldVoiceKey).
#define PAL_AUTOSAVE_VOICE_KEY 6
#endif

// A page of the pause menu (g_pauseMenuPages).
struct MenuPage {
#ifdef VERSION_EU
    s32 title;              // a text id, MENU_PAGE_NO_TITLE for none
#else
    char* title;            // MENU_PAGE_NO_TITLE for none
#endif
    f32 titleScale;
    f32 itemScale;
    s32 vertical;           // the items stand in a column, not in a row
    s32 count;
    s32* items;             // PauseMenuChoice values, up to count or a PAUSE_MENU_CHOICE_NONE
};

#ifdef VERSION_EU
#define MENU_PAGE_NO_TITLE (-1)

// The text ids of a choice (g_choiceTextIds): one, two for a choice that shows a setting, or none
// for a save slot, whose label is its summary.
struct ChoiceTextIds {
    s32 count;
    s32 texts[2];
};
#else
#define MENU_PAGE_NO_TITLE NULL

// The texts of a choice that shows a setting, one per state (g_choiceStateTexts).
struct ChoiceStateTexts {
    s32 count;              // 0 for a choice with a fixed label
    char** texts;
};
#endif

// The pause menu's choices: the items of its pages, and the indices of the choices' labels.
enum PauseMenuChoice {
    PAUSE_MENU_CHOICE_NONE = -1,
    PAUSE_MENU_CHOICE_YES = 0,
    PAUSE_MENU_CHOICE_NO = 1,
    PAUSE_MENU_CHOICE_CONTINUE = 2,
    PAUSE_MENU_CHOICE_RETURN_TO_GAME = 3,
    PAUSE_MENU_CHOICE_VIEW_MAP = 4,
    PAUSE_MENU_CHOICE_OPTIONS = 5,
    PAUSE_MENU_CHOICE_NEW_GAME = 6,
    PAUSE_MENU_CHOICE_LOAD_GAME = 7,
    PAUSE_MENU_CHOICE_SAVE_GAME = 8,
    PAUSE_MENU_CHOICE_QUIT = 9,             // "Quit Game" or "Save and Quit"
    PAUSE_MENU_CHOICE_SAVE_SLOT_0 = 10,     // the three save slots' summaries
    PAUSE_MENU_CHOICE_SAVE_SLOT_1 = 11,
    PAUSE_MENU_CHOICE_SAVE_SLOT_2 = 12,
    PAUSE_MENU_CHOICE_VIBRATION = 13,
    PAUSE_MENU_CHOICE_CENTER_SCREEN = 14,
    PAUSE_MENU_CHOICE_MUSIC = 15,
    PAUSE_MENU_CHOICE_SPEAKERS = 16,
    PAUSE_MENU_CHOICE_BACK = 17,
    PAUSE_MENU_CHOICE_RESTART_RACE = 18,
    PAUSE_MENU_CHOICE_RESTART_SPRINT = 19,
    PAUSE_MENU_CHOICE_RESTART_LEVEL = 20,
    PAUSE_MENU_CHOICE_EXIT_LEVEL = 21,
    PAUSE_MENU_CHOICE_EXIT_TO_HIDEOUT = 22,
    PAUSE_MENU_CHOICE_CONTROLS = 23,
    PAUSE_MENU_CHOICE_LOOK_CONTROL = 24,    // the Binocucom's up/down
    PAUSE_MENU_CHOICE_TURRET_CONTROL = 25,
    PAUSE_MENU_CHOICE_JET_PACK_CONTROL = 26,
    PAUSE_MENU_CHOICE_COUNT
};

#define PAUSE_MENU_FONT_ID FONT_ID_COUNTER
#define PAUSE_MENU_TITLE_WIDTH 500.0f       // the width the title wraps at
#define PAUSE_MENU_BOX_MARGIN 10.0f         // added to the width of the widest line

// The limits of the screen-position page, in DISPLAY's DX and DY units.
#ifdef VERSION_EU
#define SCREEN_ADJUST_MIN_X 438.0f
#define SCREEN_ADJUST_MAX_X 874.0f
#define SCREEN_ADJUST_MIN_Y 15.0f
#define SCREEN_ADJUST_MAX_Y 129.0f
#else
#define SCREEN_ADJUST_MIN_X 424.0f
#define SCREEN_ADJUST_MAX_X 848.0f
#define SCREEN_ADJUST_MIN_Y 10.0f
#define SCREEN_ADJUST_MAX_Y 90.0f
#endif

// Blends each channel from a to b by t, rounded.
static inline void LerpColor(Rgba* out, Rgba a, Rgba b, f32 t)
{
    Rgba r;
    r.r = RoundedLerp(a.r, b.r, t);
    r.g = RoundedLerp(a.g, b.g, t);
    r.b = RoundedLerp(a.b, b.b, t);
    r.a = RoundedLerp(a.a, b.a, t);
    *out = r;
}

// The loading bar: from pixel 10, six rows tall at the screen's row scale.
#define LOAD_BAR_LEFT_PIXEL 10
#define LOAD_BAR_LEFT 10.0f
#define LOAD_BAR_FULL_WIDTH 620.0f
#ifdef VERSION_EU
#define LOAD_BAR_ROW 471.03705f            // before the row scale
#define LOAD_BAR_ROW_SCALE 0.91525424f     // 54/59
#define LOAD_BAR_HEIGHT 5.4915257f
#else
#define LOAD_BAR_ROW 412.9091f             // before the row scale
#define LOAD_BAR_ROW_SCALE 1.1f
#define LOAD_BAR_HEIGHT 6.6000004f
#endif

#define LOAD_BAR_TOP (TruncateFloat(LOAD_BAR_ROW) * LOAD_BAR_ROW_SCALE)

// The choices of the main page. BuildPauseMenuPage keeps those the game allows, and turns Exit Level
// into Exit to Hideout where leaving goes there.
s32 g_pausedPageChoices[] = {
    PAUSE_MENU_CHOICE_RETURN_TO_GAME, PAUSE_MENU_CHOICE_RESTART_RACE, PAUSE_MENU_CHOICE_RESTART_SPRINT,
    PAUSE_MENU_CHOICE_RESTART_LEVEL, PAUSE_MENU_CHOICE_VIEW_MAP, PAUSE_MENU_CHOICE_OPTIONS,
    PAUSE_MENU_CHOICE_EXIT_LEVEL, PAUSE_MENU_CHOICE_QUIT
};
s32 g_yesNoPageItems[] = { PAUSE_MENU_CHOICE_YES, PAUSE_MENU_CHOICE_NO };
#define YES_NO_PAGE_ITEM_NO 1           // "No" in g_yesNoPageItems
s32 g_messagePageItems[] = { PAUSE_MENU_CHOICE_CONTINUE };
s32 g_saveSlotPageItems[] = {
    PAUSE_MENU_CHOICE_SAVE_SLOT_0, PAUSE_MENU_CHOICE_SAVE_SLOT_1, PAUSE_MENU_CHOICE_SAVE_SLOT_2, PAUSE_MENU_CHOICE_BACK
};
// The choices of the options page, of which BuildPauseMenuPage keeps those the game allows.
s32 g_optionsPageChoices[] = {
    PAUSE_MENU_CHOICE_NEW_GAME, PAUSE_MENU_CHOICE_LOAD_GAME, PAUSE_MENU_CHOICE_SAVE_GAME, PAUSE_MENU_CHOICE_MUSIC,
    PAUSE_MENU_CHOICE_SPEAKERS, PAUSE_MENU_CHOICE_VIBRATION, PAUSE_MENU_CHOICE_CENTER_SCREEN, PAUSE_MENU_CHOICE_CONTROLS,
    PAUSE_MENU_CHOICE_BACK
};
s32 g_controlsPageItems[] = {
    PAUSE_MENU_CHOICE_LOOK_CONTROL, PAUSE_MENU_CHOICE_TURRET_CONTROL, PAUSE_MENU_CHOICE_JET_PACK_CONTROL,
    PAUSE_MENU_CHOICE_BACK
};
#ifdef VERSION_EU
MenuPage g_pauseMenuPages[] = {
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_PAUSED, 1.0f, 1.0f, 1, 8, g_pausedPageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_GAME_OVER, 1.0f, 1.0f, 0, 2, g_yesNoPageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_CONFIRM_QUIT, 1.0f, 1.0f, 0, 2, g_yesNoPageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_NO_MEMORY_CARD, 0.7f, 1.0f, 1, 1, g_messagePageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_CARD_UNFORMATTED, 0.7f, 1.0f, 0, 2, g_yesNoPageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_FORMATTING, 0.7f, 1.0f, 1, 0, NULL },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_FORMAT_FAILED, 0.7f, 1.0f, 1, 1, g_messagePageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_NO_SAVE_FILE, 0.7f, 1.0f, 0, 2, g_yesNoPageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_CREATING_SAVE_FILE, 0.7f, 1.0f, 1, 0, NULL },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_CREATE_FAILED, 0.7f, 1.0f, 1, 1, g_messagePageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_CARD_FULL, 0.7f, 1.0f, 1, 1, g_messagePageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_SAVE_GAME, 1.0f, 0.7f, 1, 4, g_saveSlotPageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_SAVING, 0.7f, 1.0f, 1, 0, NULL },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_GAME_SAVED, 1.0f, 1.0f, 1, 1, g_messagePageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_CONFIRM_OVERWRITE, 0.7f, 1.0f, 0, 2, g_yesNoPageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_SAVE_FAILED, 0.7f, 1.0f, 1, 1, g_messagePageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_NEW_GAME, 1.0f, 0.7f, 1, 4, g_saveSlotPageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_LOAD_GAME, 1.0f, 0.7f, 1, 4, g_saveSlotPageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_CONFIRM_ERASE, 0.7f, 1.0f, 0, 2, g_yesNoPageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_ERASING, 0.7f, 1.0f, 1, 0, NULL },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_AUTOSAVE_NOTICE, 0.7f, 1.0f, 1, 1, g_messagePageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_CARD_REMOVED, 0.7f, 1.0f, 1, 1, g_messagePageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_DISC_REMOVED, 0.8f, 1.0f, 1, 0, NULL },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_OPTIONS, 1.0f, 1.0f, 1, 9, g_optionsPageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_SCREEN_POSITION, 0.8f, 1.0f, 1, 0, NULL },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_RACE_TRY_AGAIN, 1.0f, 1.0f, 0, 2, g_yesNoPageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_MINIGAME_TRY_AGAIN, 1.0f, 1.0f, 0, 2, g_yesNoPageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_SPRINT_BEATEN, 0.8f, 1.0f, 0, 1, g_messagePageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_SPRINT_TIME_EXPIRED, 0.8f, 1.0f, 0, 2, g_yesNoPageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_SPRINT_NEW_BEST, 0.8f, 1.0f, 0, 2, g_yesNoPageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_SPRINT_NOT_BEST, 0.8f, 1.0f, 0, 2, g_yesNoPageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_CONTROLS, 1.0f, 0.8f, 1, 4, g_controlsPageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_INSERT_CARD_WITH_SAVE, 1.0f, 1.0f, 1, 1, g_messagePageItems },
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_LANGUAGE, 1.0f, 1.0f, 1, 8, g_languagePageItems },
    { PAL_TEXT_BOOT_SWAP_WARNING, 1.0f, 1.0f, 1, 1, g_messagePageItems },
};
// By PauseMenuChoice, then the languages by PalLanguageId, each under its own name.
ChoiceTextIds g_choiceTextIds[PAUSE_MENU_CHOICE_COUNT + PAL_LANGUAGE_ID_COUNT] = {
    { 1, { PAL_TEXT_CHOICE_YES } },
    { 1, { PAL_TEXT_CHOICE_NO } },
    { 1, { PAL_TEXT_CHOICE_CONTINUE } },
    { 1, { PAL_TEXT_CHOICE_RETURN_TO_GAME } },
    { 1, { PAL_TEXT_CHOICE_VIEW_MAP } },
    { 1, { PAL_TEXT_CHOICE_OPTIONS } },
    { 1, { PAL_TEXT_CHOICE_NEW_GAME } },
    { 1, { PAL_TEXT_CHOICE_LOAD_GAME } },
    { 1, { PAL_TEXT_CHOICE_SAVE_GAME } },
    { 2, { PAL_TEXT_CHOICE_QUIT_GAME, PAL_TEXT_CHOICE_SAVE_AND_QUIT } },
    { 0 },      // the save slots
    { 0 },
    { 0 },
    { 2, { PAL_TEXT_CHOICE_VIBRATIONS_ON, PAL_TEXT_CHOICE_VIBRATIONS_OFF } },
    { 1, { PAL_TEXT_CHOICE_CENTER_SCREEN } },
    { 2, { PAL_TEXT_CHOICE_MUSIC_ON, PAL_TEXT_CHOICE_MUSIC_OFF } },
    { 2, { PAL_TEXT_CHOICE_SPEAKERS_STEREO, PAL_TEXT_CHOICE_SPEAKERS_MONO } },
    { 1, { PAL_TEXT_CHOICE_BACK } },
    { 1, { PAL_TEXT_CHOICE_RESTART_RACE } },
    { 1, { PAL_TEXT_CHOICE_RESTART_SPRINT } },
    { 1, { PAL_TEXT_CHOICE_RESTART_LEVEL } },
    { 1, { PAL_TEXT_CHOICE_EXIT_LEVEL } },
    { 1, { PAL_TEXT_CHOICE_EXIT_TO_HIDEOUT } },
    { 1, { PAL_TEXT_CHOICE_CONTROLS } },
    { 2, { PAL_TEXT_CHOICE_LOOK_NORMAL, PAL_TEXT_CHOICE_LOOK_INVERTED } },
    { 2, { PAL_TEXT_CHOICE_TURRET_NORMAL, PAL_TEXT_CHOICE_TURRET_INVERTED } },
    { 2, { PAL_TEXT_CHOICE_JET_PACK_NORMAL, PAL_TEXT_CHOICE_JET_PACK_INVERTED } },
    { 1, { PAL_TEXT_LANGUAGE_NAMES + PAL_LANGUAGE_ID_ENGLISH } },
    { 1, { PAL_TEXT_LANGUAGE_NAMES + PAL_LANGUAGE_ID_FRENCH } },
    { 1, { PAL_TEXT_LANGUAGE_NAMES + PAL_LANGUAGE_ID_ITALIAN } },
    { 1, { PAL_TEXT_LANGUAGE_NAMES + PAL_LANGUAGE_ID_GERMAN } },
    { 1, { PAL_TEXT_LANGUAGE_NAMES + PAL_LANGUAGE_ID_SPANISH } },
    { 1, { PAL_TEXT_LANGUAGE_NAMES + PAL_LANGUAGE_ID_JAPANESE } },
    { 1, { PAL_TEXT_LANGUAGE_NAMES + PAL_LANGUAGE_ID_KOREAN } },
};
#else
MenuPage g_pauseMenuPages[] = {
    { "Paused", 1.0f, 1.0f, 1, 8, g_pausedPageItems },
    { "Game Over. Try again?", 1.0f, 1.0f, 0, 2, g_yesNoPageItems },
    { "Really Quit?", 1.0f, 1.0f, 0, 2, g_yesNoPageItems },
    { "There is no Memory Card (PS2) inserted in\nMemory Card Slot 1\n\n"
      "Sly Cooper requires 49 KB of free space\n\n"
      "Please insert a Memory Card (PS2) containing sufficient space or you will not be able to "
      "save your progress\n",
      0.7f, 1.0f, 1, 1, g_messagePageItems },
    { "The Memory Card (PS2) in Memory Card Slot 1 is unformatted\n\n"
      "If you do not format it then you will not be able to save your progress\n\n"
      "Do you want to format?",
      0.7f, 1.0f, 0, 2, g_yesNoPageItems },
    { "\nFormatting the Memory Card (PS2) in Memory Card Slot 1\n\n"
      "Please do not turn off your system or remove the Memory Card (PS2)\n",
      0.7f, 1.0f, 1, 0, NULL },
    { "An error occurred while formatting the Memory Card (PS2) in Memory Card Slot 1\n\n"
      "You will not be able to save your progress\n",
      0.7f, 1.0f, 1, 1, g_messagePageItems },
    { "No Sly Cooper Save File on the Memory Card (PS2) inserted in Memory Card Slot 1\n\n"
      "Sly Cooper requires 49 KB of free space\n\n"
      "If you do not create a Sly Cooper Save File then you will not be able to save your "
      "progress\n\n"
      "Do you want to create a Sly Cooper Save File?",
      0.7f, 1.0f, 0, 2, g_yesNoPageItems },
    { "\nCreating the Sly Cooper Save File on the Memory Card (PS2) in Memory Card Slot 1\n\n"
      "Please do not turn off your system or remove the Memory Card (PS2)\n",
      0.7f, 1.0f, 1, 0, NULL },
    { "An error occurred while creating the Sly Cooper Save File on the Memory Card (PS2) in "
      "Memory Card Slot 1\n\n"
      "Your progress is not being saved\n",
      0.7f, 1.0f, 1, 1, g_messagePageItems },
    { "The Memory Card (PS2) inserted in Memory Card Slot 1 does not have enough free space to "
      "create a Sly Cooper Save File\n\n"
      "Sly Cooper requires 49 KB of free space\n\n"
      "Please insert a Memory Card (PS2) containing sufficient space or you will not be able to "
      "save your progress\n",
      0.7f, 1.0f, 1, 1, g_messagePageItems },
    { "Save Game", 1.0f, 0.7f, 1, 4, g_saveSlotPageItems },
    { "\nSaving...\n\n"
      "Please do not turn off your system or remove the Memory Card (PS2)\n",
      0.7f, 1.0f, 1, 0, NULL },
    { "Game Saved", 1.0f, 1.0f, 1, 1, g_messagePageItems },
    { "Do you want to overwrite this game?", 0.7f, 1.0f, 0, 2, g_yesNoPageItems },
    { "An error occurred while writing to the Sly Cooper Save File on the Memory Card (PS2) in "
      "Memory Card Slot 1\n\n"
      "Your progress is not being saved\n",
      0.7f, 1.0f, 1, 1, g_messagePageItems },
    { "New Game", 1.0f, 0.7f, 1, 4, g_saveSlotPageItems },
    { "Load Game", 1.0f, 0.7f, 1, 4, g_saveSlotPageItems },
    { "Do you want to erase this game?", 0.7f, 1.0f, 0, 2, g_yesNoPageItems },
    { "\nErasing...\n\n"
      "Please do not turn off your system or remove the Memory Card (PS2)\n",
      0.7f, 1.0f, 1, 0, NULL },
    { "When the following icon appears,\nyour progress is being saved\n\n"
      "^15&2a&.^.\n\n"
      "While this icon is on screen, please\ndo not turn off your system or remove\nthe Memory "
      "Card (PS2)\n",
      0.7f, 1.0f, 1, 1, g_messagePageItems },
    { "The Memory Card (PS2) in Memory Card Slot 1 was removed\n\n"
      "Auto-save has been disabled\n\n"
      "Use the save game option to manually save your game and re-enable auto-save\n",
      0.7f, 1.0f, 1, 1, g_messagePageItems },
    { "The disc was removed\n\n"
      "Please insert the Sly Cooper disc to continue playing",
      0.8f, 1.0f, 1, 0, NULL },
    { "Options", 1.0f, 1.0f, 1, 9, g_optionsPageItems },
    { "&2T&. : Cancel\n&2+&. : Move\n&2X&. : Accept", 0.8f, 1.0f, 1, 0, NULL },
    { "Try again?", 1.0f, 1.0f, 0, 2, g_yesNoPageItems },
    { "Try again?", 1.0f, 1.0f, 0, 2, g_yesNoPageItems },
    { "CONGRATULATIONS!\n\n"
      "You have beaten the\nMaster Thief Sprint!\n\n"
      "Return to this level at any time\nto hear the Bonus Commentary!",
      0.8f, 1.0f, 0, 1, g_messagePageItems },
    { "TIME EXPIRED\n\n"
      "Would you like to retry\nthe Master Thief Sprint?\n\n",
      0.8f, 1.0f, 0, 2, g_yesNoPageItems },
    { "CONGRATULATIONS!\n\n"
      "You beat your best\nMaster Thief Sprint time!\n\n"
      "Try Again?",
      0.8f, 1.0f, 0, 2, g_yesNoPageItems },
    { "You didn't beat your best\nMaster Thief Sprint time\n\n"
      "Try again?",
      0.8f, 1.0f, 0, 2, g_yesNoPageItems },
    { "Controls", 1.0f, 0.8f, 1, 4, g_controlsPageItems },
    { "\nPlease insert a Memory Card (PS2) in Memory Card Slot 1 that contains a Sly Cooper Save "
      "File\n",
      1.0f, 1.0f, 1, 1, g_messagePageItems },
};

// The choices' labels, by PauseMenuChoice. RefreshChoiceLabels writes those that change.
char* g_menuChoiceLabels[] = {
    "Yes",
    "No",
    "Continue",
    "Return to Game",
    "View Map",
    "Options...",
    "New Game...",
    "Load Game...",
    "Save Game...",
    g_quitChoiceLabel,
    g_saveSlotLabel0,
    g_saveSlotLabel1,
    g_saveSlotLabel2,
    g_vibrationChoiceLabel,
    "Center Screen...",
    g_musicChoiceLabel,
    g_speakerChoiceLabel,
    "Back",
    "Restart Race",
    "Restart Sprint",
    "Restart Level",
    "Exit Level",
    "Exit to Hideout",
    "Controls...",
    g_lookControlChoiceLabel,
    g_turretControlChoiceLabel,
    g_jetPackControlChoiceLabel,
    NULL,
};
char* g_newGameSlotText = "New Game";
char* g_emptySlotText = "Empty";
// The texts of the choices that show a setting: with its option flag clear, then with it set.
char* g_quitChoiceTexts[] = { "Quit Game", "Save and Quit" };
char* g_vibrationChoiceTexts[] = { "Vibrations: On", "Vibrations: Off" };
char* g_musicChoiceTexts[] = { "Music: On", "Music: Off" };
char* g_speakerChoiceTexts[] = { "Speakers: Stereo", "Speakers: Mono" };
char* g_lookControlChoiceTexts[] = { "Binoc-u-com: &2(&. Up = Look Down", "Binoc-u-com: &2(&. Up = Look Up" };
char* g_turretControlChoiceTexts[] = { "Turrets: &2(&. Up = Aim Down", "Turrets: &2(&. Up = Aim Up" };
char* g_jetPackControlChoiceTexts[] = { "Jet Pack: &2(&. Up = Fly Down", "Jet Pack: &2(&. Up = Fly Up" };
// The voice line of the autosave notice.
DiscFileKey g_autosaveNoticeLine = { 0x2815A489, 0x4A3840F1, 0xDB146408, 0x9260417F, 0x4CCB23D6, 0x281349F9,
                                    0xDB146685, 0x4A39BF71 };
// By PauseMenuChoice.
ChoiceStateTexts g_choiceStateTexts[PAUSE_MENU_CHOICE_COUNT] = {
    { 0, NULL },
    { 0, NULL },
    { 0, NULL },
    { 0, NULL },
    { 0, NULL },
    { 0, NULL },
    { 0, NULL },
    { 0, NULL },
    { 0, NULL },
    { 2, g_quitChoiceTexts },
    { 0, NULL },
    { 0, NULL },
    { 0, NULL },
    { 2, g_vibrationChoiceTexts },
    { 0, NULL },
    { 2, g_musicChoiceTexts },
    { 2, g_speakerChoiceTexts },
    { 0, NULL },
    { 0, NULL },
    { 0, NULL },
    { 0, NULL },
    { 0, NULL },
    { 0, NULL },
    { 0, NULL },
    { 2, g_lookControlChoiceTexts },
    { 2, g_turretControlChoiceTexts },
    { 2, g_jetPackControlChoiceTexts },
};
#endif

BuiltFrameStyle g_pauseMenuStyle(FRAME_BOX_OUTLINED, 15, 0.6f);

// How fast the d-pad moves the picture on the screen-position page.
f32 g_screenAdjustRateX = 5.0f;
f32 g_screenAdjustRateY = 2.0f;

// The items of the pages BuildPauseMenuPage fills.
s32 g_pausedPageItems[8] = { 0 };
s32 g_optionsPageItems[9] = { 0 };
#ifdef VERSION_EU
s32 g_languagePageItems[8] = { 0 };

// The save slots' summaries.
u16 g_wideSaveSlotLabels[MEMORY_CARD_SLOT_COUNT][256] = { 0 };
#else
char g_unusedMenuText[512] = { 0 };

// The labels that change (RefreshChoiceLabels).
char g_saveSlotLabel0[64] = { 0 };
char g_saveSlotLabel1[64] = { 0 };
char g_saveSlotLabel2[64] = { 0 };
char g_quitChoiceLabel[64] = { 0 };
char g_vibrationChoiceLabel[64] = { 0 };
char g_musicChoiceLabel[64] = { 0 };
char g_speakerChoiceLabel[64] = { 0 };
char g_lookControlChoiceLabel[64] = { 0 };
char g_turretControlChoiceLabel[64] = { 0 };
char g_jetPackControlChoiceLabel[64] = { 0 };
#endif

// The picture's position on the screen-position page, and what it was when the page opened.
f32 g_screenAdjustX = 0;
f32 g_screenAdjustY = 0;
f32 g_screenAdjustSavedX = 0;
f32 g_screenAdjustSavedY = 0;

// Sets the bar's colors and clears its count.
LoadProgress* InitLoadProgress(LoadProgress* self, const Rgba* barColor, const Rgba* restColor,
                               const Rgba* stalledColor, const Rgba* longStalledColor)
{
    self->barColor = *barColor;
    self->restColor = *restColor;
    self->stalledColor = *stalledColor;
    self->longStalledColor = *longStalledColor;
    self->active = 0;
    self->stalls = 0;
    self->remaining = 0;
    self->total = 0;
    self->scale = 0;
    return self;
}

// Clears the count for a new load.
void BeginLoadProgress(LoadProgress* self)
{
    self->active = 0;
    self->stalls = 0;
    self->remaining = 0;
    self->total = 0;
    self->scale = 0;
}

// Takes the loader's count of what remains and redraws the bar, while the bar is active. The first
// count is the whole; a count equal to the last one is a stall.
void UpdateLoadProgress(LoadProgress* self, s32 remaining)
{
    if (self->active != 0) {
        if (self->total == 0) {
            self->scale = remaining << 1;
            self->total = remaining;
            ClearBothFrameBuffers();
        } else if (self->remaining == remaining) {
            self->stalls++;
        } else {
            self->stalls = 0;
        }
        self->remaining = remaining;
        DrawLoadProgressBar(self);
    }
}

// Clears the count once the load is over.
void EndLoadProgress(LoadProgress* self)
{
    self->active = 0;
    self->stalls = 0;
    self->remaining = 0;
    self->total = 0;
    self->scale = 0;
}

// Draws the loading bar near the bottom of the screen, straight to both frame buffers: the part
// loaded in the bar's color, the rest in a color that tells how long the count has stalled.
void DrawLoadProgressBar(LoadProgress* self)
{
    Quad16 packet[64];

    s32 barWidth = (s32)((f32)self->total * LOAD_BAR_FULL_WIDTH / (f32)self->scale);
    s32 loadedWidth = (s32)((f32)barWidth * (f32)(self->total - self->remaining) / (f32)self->total);
    GifWriter writer;
    UsePacketBufferMemory(&writer, ARRAY_COUNT(packet), packet);
    BeginDmaTag(&writer);
    WriteColoredSpritePacket(self->barColor.r, self->barColor.g, self->barColor.b, 255, LOAD_BAR_LEFT,
                             LOAD_BAR_TOP, (f32)(loadedWidth + LOAD_BAR_LEFT_PIXEL),
                             LOAD_BAR_TOP + LOAD_BAR_HEIGHT, &writer);
    Rgba restColor;
    if (self->stalls <= 0) {
        restColor = self->restColor;
    } else if (self->stalls == 1) {
        restColor = self->stalledColor;
    } else {
        restColor = self->longStalledColor;
    }
    WriteColoredSpritePacket(restColor.r, restColor.g, restColor.b, 255, (f32)(loadedWidth + LOAD_BAR_LEFT_PIXEL),
                             LOAD_BAR_TOP, (f32)(barWidth + LOAD_BAR_LEFT_PIXEL), LOAD_BAR_TOP + LOAD_BAR_HEIGHT, &writer);
    EndGifPacket(&writer);
    AddDmaEndTag(&writer);
    CloseDmaTag(&writer);
    DetachPacketBuffer(&writer, NULL, NULL);
    SendPacketToBothBuffers(packet);
}

#ifdef VERSION_EU
// Writes a save slot's summary into dst: the completion percent and the level's name.
void FormatGameSummary(GameProgress* self, u16* dst)
{
    char percentText[16];
    s32 percent = ComputeCompletionPercent(self);
    FormatToString(percentText, "%d%% - ", percent);
    CopyStringToWide(dst, percentText);
    AppendWideString(dst, GetLevelName(LEVEL_ID(self->episodeIndex, self->levelIndex)));
}

// Returns the label of a menu choice: its text, or of its two texts the one for the setting's state, or
// a save slot's summary.
u16* GetMenuChoiceLabel(s32 page, s32 choice)
{
    s32 textId = -1;
    u16* label = NULL;
    ChoiceTextIds* states = &g_choiceTextIds[choice];
    switch (states->count) {
    case 1:
        textId = states->texts[0];
        break;
    case 2:
        switch (choice) {
        case PAUSE_MENU_CHOICE_QUIT:
            textId = g_memoryCard.saveSlot ? states->texts[1] : states->texts[0];
            break;
        case PAUSE_MENU_CHOICE_VIBRATION:
            textId = states->texts[!IsVibrationEnabled(g_saveData)];
            break;
        case PAUSE_MENU_CHOICE_MUSIC:
            textId = states->texts[(g_saveData->flags & GAME_FLAG_MUSIC_OFF) != 0];
            break;
        case PAUSE_MENU_CHOICE_SPEAKERS:
            textId = states->texts[(g_saveData->flags & GAME_FLAG_SPEAKERS_MONO) != 0];
            break;
        case PAUSE_MENU_CHOICE_LOOK_CONTROL:
            textId = states->texts[(g_saveData->flags & GAME_FLAG_INVERT_LOOK) != 0];
            break;
        case PAUSE_MENU_CHOICE_TURRET_CONTROL:
            textId = states->texts[(g_saveData->flags & GAME_FLAG_INVERT_TURRET) != 0];
            break;
        case PAUSE_MENU_CHOICE_JET_PACK_CONTROL:
            textId = states->texts[(g_saveData->flags & GAME_FLAG_INVERT_JET_PACK) != 0];
            break;
        }
        break;
    case 0: {
        s32 slotIndex = choice - PAUSE_MENU_CHOICE_SAVE_SLOT_0;
        CardSlot* slot = &g_memoryCard.slots[slotIndex];
        if (slot->data.totalTime != 0.0f) {
            label = g_wideSaveSlotLabels[slotIndex];
            FormatGameSummary(&slot->data, label);
        } else {
            switch (page) {
            case PAUSE_MENU_PAGE_NEW_GAME:
            case PAUSE_MENU_PAGE_LOAD_GAME:
                textId = PAL_TEXT_NEW_GAME_SLOT;
                break;
            default:
                textId = PAL_TEXT_EMPTY_SLOT;
                break;
            }
        }
        break;
    }
    }
    if (textId != -1) {
        label = GetTextTableEntry(textId);
    }
    return label;
}
#else
// Returns the label of a menu choice, as RefreshChoiceLabels last wrote it.
char* GetMenuChoiceLabel(s32 choice)
{
    return g_menuChoiceLabels[choice];
}

// Writes a save slot's summary into dst: the completion percent, the level's name and the play time
// as hours:minutes (at least one minute).
void FormatGameSummary(GameProgress* self, char* dst)
{
    s32 percent = ComputeCompletionPercent(self);
    void* levelName = GetLevelName(LEVEL_ID(self->episodeIndex, self->levelIndex));
    s32 minutes = (s32)(self->totalTime * (1.0f / 60.0f));
    s32 shownMinutes = minutes > 0 ? minutes : 1;
    FormatToString(dst, "%d%% - %s - %d:%02d", percent, levelName, shownMinutes / 60, shownMinutes % 60);
}
#endif

// Returns the walker of the race's state graph, or null outside a race level.
StateWalker* FindRaceStateWalker(void)
{
    StateGraph* graph = (StateGraph*)FindFirstObjectById(g_currentWorld, OBJECT_SEARCH_WORLD, RACE_GRAPH_ID, NULL);
    return graph ? (StateWalker*)graph->walkers.head : NULL;
}

// A choice's label, on a page.
#ifdef VERSION_EU
#define MENU_CHOICE_LABEL(page, choice) GetMenuChoiceLabel(page, choice)
#else
#define MENU_CHOICE_LABEL(page, choice) GetMenuChoiceLabel(choice)
#endif

#ifndef VERSION_EU
// Writes the labels that change: the settings' and the save slots'.
static inline void RefreshChoiceLabels(s32 page)
{
    for (s32 choice = 0; choice < PAUSE_MENU_CHOICE_COUNT; choice++) {
        char* label = g_menuChoiceLabels[choice];
        ChoiceStateTexts* states = &g_choiceStateTexts[choice];
        switch (choice) {
        case PAUSE_MENU_CHOICE_QUIT:
            if (g_memoryCard.saveSlot != NULL) {
                CopyString(label, states->texts[1]);
            } else {
                CopyString(label, states->texts[0]);
            }
            break;
        case PAUSE_MENU_CHOICE_VIBRATION:
            CopyString(label, states->texts[!IsVibrationEnabled(g_saveData)]);
            break;
        case PAUSE_MENU_CHOICE_MUSIC:
            CopyString(label, states->texts[(g_saveData->flags & GAME_FLAG_MUSIC_OFF) != 0]);
            break;
        case PAUSE_MENU_CHOICE_SPEAKERS:
            CopyString(label, states->texts[(g_saveData->flags & GAME_FLAG_SPEAKERS_MONO) != 0]);
            break;
        case PAUSE_MENU_CHOICE_LOOK_CONTROL:
            CopyString(label, states->texts[(g_saveData->flags & GAME_FLAG_INVERT_LOOK) != 0]);
            break;
        case PAUSE_MENU_CHOICE_TURRET_CONTROL:
            CopyString(label, states->texts[(g_saveData->flags & GAME_FLAG_INVERT_TURRET) != 0]);
            break;
        case PAUSE_MENU_CHOICE_JET_PACK_CONTROL:
            CopyString(label, states->texts[(g_saveData->flags & GAME_FLAG_INVERT_JET_PACK) != 0]);
            break;
        case PAUSE_MENU_CHOICE_SAVE_SLOT_0:
        case PAUSE_MENU_CHOICE_SAVE_SLOT_1:
        case PAUSE_MENU_CHOICE_SAVE_SLOT_2: {
            s32 slotIndex = choice - PAUSE_MENU_CHOICE_SAVE_SLOT_0;
            CardSlot* slot = &g_memoryCard.slots[slotIndex];
            if (slot->data.totalTime != 0.0f) {
                FormatGameSummary(&slot->data, label);
            } else {
                switch (page) {
                case PAUSE_MENU_PAGE_NEW_GAME:
                case PAUSE_MENU_PAGE_LOAD_GAME:
                    FormatToString(label, g_newGameSlotText);
                    break;
                default:
                    FormatToString(label, g_emptySlotText);
                    break;
                }
            }
            break;
        }
        }
    }
}
#endif

// Prepares the page on view: the items the game allows now, the item first highlighted, and the
// size of the box.
void BuildPauseMenuPage(PauseMenu* self)
{
    s32 page = self->page;
    MenuPage* menu = &g_pauseMenuPages[page];
    // The main and options pages hold only the choices the current game allows.
    switch (page) {
    case PAUSE_MENU_PAGE_PAUSED:
        menu->count = 0;
        for (u32 i = 0; i < ARRAY_COUNT(g_pausedPageChoices); i++) {
            s32 choice = g_pausedPageChoices[i];
            s32 show = 1;
            switch (choice) {
            case PAUSE_MENU_CHOICE_VIEW_MAP:
                if (!g_warpMenu.current) {
                    show = 0;
                }
                break;
            case PAUSE_MENU_CHOICE_OPTIONS:
                show = 1;
                break;
            // In the two race levels, until the race is lost.
            case PAUSE_MENU_CHOICE_RESTART_RACE: {
                s32 levelId = LEVEL_ID(g_saveData->episodeIndex, g_saveData->levelIndex);
                if (levelId != LEVEL_AT_THE_DOG_TRACK && levelId != LEVEL_A_DESPERATE_RACE) {
                    show = 0;
                    break;
                }
                show = 0;
                StateWalker* walker = FindRaceStateWalker();
                if (walker) {
                    s32 raceState;
                    GetStateWalkerCurrentKey(walker, &raceState);
                    if (raceState < RACE_KEY_LOST) {
                        show = raceState >= RACE_KEY_RACING;
                    }
                }
                break;
            }
            case PAUSE_MENU_CHOICE_RESTART_SPRINT:
                show = g_sprintCaption.state == SPRINT_CAPTION_STATE_RUNNING;
                break;
            case PAUSE_MENU_CHOICE_RESTART_LEVEL: {
                s32 levelId = LEVEL_ID(g_saveData->episodeIndex, g_saveData->levelIndex);
                show = levelId == LEVEL_PIRANHA_LAKE || levelId == LEVEL_DOWN_HOME_COOKING
                    || levelId == LEVEL_BURNING_RUBBER;
                break;
            }
            // Leaving goes to the episode's hub, or to the hideout from the hub itself, from the last
            // episode, and from an intro level whose hub has not been entered yet.
            case PAUSE_MENU_CHOICE_EXIT_LEVEL:
                if (g_saveData->episodeIndex == EPISODE_PROLOGUE) {
                    show = 0;
                } else if (g_saveData->episodeIndex == EPISODE_LAST || g_saveData->levelIndex == LEVEL_INDEX_HUB ||
                           (g_saveData->levelIndex == LEVEL_INDEX_INTRO &&
                            (g_currentEpisode->levels[LEVEL_INDEX_HUB].flags & LEVEL_FLAG_VISITED) == 0)) {
                    choice = PAUSE_MENU_CHOICE_EXIT_TO_HIDEOUT;
                }
                break;
            }
            if (show != 0) {
                menu->items[menu->count++] = choice;
            }
        }
        break;
    case PAUSE_MENU_PAGE_OPTIONS:
        menu->count = 0;
        for (u32 i = 0; i < ARRAY_COUNT(g_optionsPageChoices); i++) {
            s32 choice = g_optionsPageChoices[i];
            s32 show = 1;
            switch (choice) {
            case PAUSE_MENU_CHOICE_NEW_GAME:
                show = g_elementStack.resumeState == ELEMENT_STACK_TITLE;
                break;
            case PAUSE_MENU_CHOICE_LOAD_GAME:
                break;
            case PAUSE_MENU_CHOICE_SAVE_GAME:
                show = g_elementStack.resumeState != ELEMENT_STACK_TITLE;
                break;
            }
            if (show != 0) {
                menu->items[menu->count++] = choice;
            }
        }
        break;
#ifdef VERSION_EU
    // One choice per language on offer, numbered after the menu's own choices.
    case PAUSE_MENU_PAGE_LANGUAGE:
        menu->count = 0;
        for (s32 i = 0; i < g_languageCount; i++) {
            menu->items[menu->count++] = g_languageIds[i] + PAUSE_MENU_CHOICE_COUNT;
        }
        menu->items[menu->count++] = PAUSE_MENU_CHOICE_BACK;
        break;
#endif
    }
#ifndef VERSION_EU
    RefreshChoiceLabels(page);
#endif
    // The item first highlighted: the first free slot for a new game, the slot in use for save and
    // load, "No" on the questions that would lose something.
#ifdef VERSION_EU
    self->cursor = 0;
#endif
    switch (page) {
    case PAUSE_MENU_PAGE_NEW_GAME:
        for (self->cursor = 0; self->cursor < (s32)ARRAY_COUNT(g_memoryCard.slots) &&
             (g_memoryCard.slots + self->cursor)->data.totalTime != 0.0f;
             self->cursor++) {
        }
        break;
    case PAUSE_MENU_PAGE_SAVE_GAME:
    case PAUSE_MENU_PAGE_LOAD_GAME:
        if (g_memoryCard.saveSlot) {
            self->cursor = g_memoryCard.saveSlot - g_memoryCard.slots;
            break;
        }
#ifndef VERSION_EU
        self->cursor = 0;
#endif
        break;
#ifndef VERSION_EU
    case PAUSE_MENU_PAGE_AUTOSAVE_NOTICE:
        if (!HasStreamVoice()) {
            StartStreamVoice(&g_autosaveNoticeLine);
            self->voicePlaying = HasStreamVoice();
        }
        break;
#endif
    case PAUSE_MENU_PAGE_CONFIRM_QUIT:
    case PAUSE_MENU_PAGE_CARD_UNFORMATTED:
    case PAUSE_MENU_PAGE_NO_SAVE_FILE:
    case PAUSE_MENU_PAGE_CONFIRM_OVERWRITE:
    case PAUSE_MENU_PAGE_CONFIRM_ERASE:
        self->cursor = YES_NO_PAGE_ITEM_NO;
        break;
#ifdef VERSION_EU
    case PAUSE_MENU_PAGE_LANGUAGE:
        self->cursor = g_languageIndex;
        break;
#else
    default:
        self->cursor = 0;
        break;
#endif
    }
    // Size the box: the title wrapped over the items (one row, or one an item when the page is
    // vertical), as wide as the widest label or the row of labels with their gaps.
    f32 width = 0.0f;
    f32 itemsWidth = 0.0f;
    f32 height = 0.0f;
    if (menu->title != MENU_PAGE_NO_TITLE) {
        PushFontScale(self->font, menu->titleScale, menu->titleScale);
        GameTextReader reader(menu->title, self->font);
#ifdef VERSION_EU
        BreakTextIntoLines(&reader, &self->lines, PAUSE_MENU_TITLE_WIDTH);
        PopFontScale(self->font);
        height = self->lines.height;
        width = MaxF(self->lines.width, width);
#else
        f32 titleWidth, titleHeight;
        MeasureText(&reader, PAUSE_MENU_TITLE_WIDTH, &titleWidth, &titleHeight);
        PopFontScale(self->font);
        height = titleHeight;
        width = MaxF(titleWidth, width);
#endif
    }
    PushFontScale(self->font, menu->itemScale, menu->itemScale);
    if (menu->vertical != 0) {
        height += (f32)self->font->height * self->font->sy * (f32)menu->count;
    } else {
        height += (f32)self->font->height * self->font->sy;
    }
    for (s32 i = 0; i < menu->count && menu->items[i] != PAUSE_MENU_CHOICE_NONE; i++) {
#ifdef VERSION_EU
        ChoiceTextIds* states = &g_choiceTextIds[menu->items[i]];
#else
        ChoiceStateTexts* states = &g_choiceStateTexts[menu->items[i]];
#endif
        f32 labelWidth = 0.0f;
        if (states->count != 0) {
            // A two-state choice is as wide as its wider text.
            for (s32 j = 0; j < states->count; j++) {
                GameTextReader reader(states->texts[j], self->font);
                labelWidth = MaxF(SumTextWidth(&reader), labelWidth);
            }
        } else {
            GameTextReader reader(MENU_CHOICE_LABEL(page, menu->items[i]), self->font);
            labelWidth = SumTextWidth(&reader);
        }
        if (menu->vertical != 0) {
            itemsWidth = MaxF(itemsWidth, labelWidth);
        } else {
            if (i != 0) {
                itemsWidth += (f32)self->font->spaceWidth * self->font->sx * 2.0f;
            }
            itemsWidth += labelWidth;
        }
    }
    PopFontScale(self->font);
    width = MaxF(itemsWidth, width);
    SetScreenElementSize(self, width + PAUSE_MENU_BOX_MARGIN, height);
}

// The pause menu's set-up method: no layer asks for a page.
void InitPauseMenu(PauseMenu* self)
{
    SetupScreenElementText(self);
    if (IsFontLoaded(PAUSE_MENU_FONT_ID)) {
        self->frame = &g_pauseMenuStyle;
        self->frame->font = GetFontById(PAUSE_MENU_FONT_ID);
    }
    self->page = PAUSE_MENU_PAGE_NONE;
    self->savePage = PAUSE_MENU_PAGE_NONE;
    for (u32 layer = 0; layer < PAUSE_MENU_LAYER_COUNT; layer++) {
        self->layerPages[layer] = PAUSE_MENU_PAGE_NONE;
    }
    self->fade = 1.0f;
}

static inline void HideCounterCaptions()
{
    g_livesCaption.vt->hide(&g_livesCaption);
    g_clueBottleCaption.vt->hide(&g_clueBottleCaption);
    g_keyCountCaption.vt->hide(&g_keyCountCaption);
    g_coinCountCaption.vt->hide(&g_coinCountCaption);
}

// Does what leaving page `from` and entering page `to` bring along (PAUSE_MENU_PAGE_NONE when the menu
// opens or closes): stops the voice line, sets up or hides the button hint, notes the picture's position
// and hides the counters. SetPauseMenuPage changes the page itself.
void RunPauseMenuPageTransition(PauseMenu* self, s32 from, s32 to)
{
    if (from == to) {
        return;
    }
    if (self->voicePlaying != 0) {
        StopStreamVoice();
        self->voicePlaying = 0;
    }
    switch (from) {
    case PAUSE_MENU_PAGE_SAVE_GAME:
    case PAUSE_MENU_PAGE_NEW_GAME:
    case PAUSE_MENU_PAGE_LOAD_GAME:
        g_buttonHintElement.vt->hide(&g_buttonHintElement);
        break;
    }
    switch (to) {
    case PAUSE_MENU_PAGE_SAVE_GAME:
    case PAUSE_MENU_PAGE_NEW_GAME:
    case PAUSE_MENU_PAGE_LOAD_GAME:
        SetScreenElementHoldTime(&g_buttonHintElement, 0.0f);
        SetScreenElementScale(&g_buttonHintElement, 0.6f);
        break;
#ifdef VERSION_EU
    case PAUSE_MENU_PAGE_AUTOSAVE_NOTICE:
        if (HasStreamVoice()) {
            return;
        }
        StartStreamVoice(GetWorldVoiceKey(PAL_AUTOSAVE_VOICE_KEY));
        self->voicePlaying = HasStreamVoice();
        break;
#endif
    case PAUSE_MENU_PAGE_SCREEN_POSITION:
        g_screenAdjustX = g_screenAdjustSavedX = (f32)g_displayDoubleBuffer.display[0].position.display.x;
        g_screenAdjustY = g_screenAdjustSavedY = (f32)g_displayDoubleBuffer.display[0].position.display.y;
        break;
    case PAUSE_MENU_PAGE_NONE:
        HideCounterCaptions();
        g_completionPercentCaption.vt->hide(&g_completionPercentCaption);
        break;
    }
}

// Opening slows the game to a stop, or stops it at once in A Deadly Dance (whose music pauses too),
// during a step sequence or when it is not playing; closing eases it back from the main page.
void SetPauseMenuOpen(PauseMenu* self, s32 open)
{
    if (self->open == open) {
        return;
    }
    if (open != 0) {
        if (LEVEL_ID(g_saveData->episodeIndex, g_saveData->levelIndex) == LEVEL_A_DEADLY_DANCE) {
            PauseLevelMusic();
            SetElementStackState(&g_elementStack, ELEMENT_STACK_PAUSED);
        } else if (g_binocucomScreen.sequence) {
            SetElementStackState(&g_elementStack, ELEMENT_STACK_PAUSED);
        } else if (g_elementStack.state == ELEMENT_STACK_PLAY) {
            SetElementStackState(&g_elementStack, ELEMENT_STACK_PAUSING);
        } else {
            SetElementStackState(&g_elementStack, ELEMENT_STACK_PAUSED);
        }
        RunPauseMenuPageTransition(self, PAUSE_MENU_PAGE_NONE, self->page);
        self->vt->show(self);
        SetPadSelectFlags(PAD_SELECT_MENU);
        ResetPadStepRepeat(&g_padRecord);
    } else {
        if (LEVEL_ID(g_saveData->episodeIndex, g_saveData->levelIndex) == LEVEL_A_DEADLY_DANCE) {
            ResumeLevelMusic();
            SetElementStackState(&g_elementStack, ELEMENT_STACK_PLAY);
        } else if (g_binocucomScreen.sequence) {
            SetElementStackState(&g_elementStack, ELEMENT_STACK_PLAY);
        } else if (self->page != PAUSE_MENU_PAGE_PAUSED) {
            SetElementStackState(&g_elementStack, ELEMENT_STACK_PLAY);
        } else {
            SetElementStackState(&g_elementStack, ELEMENT_STACK_UNPAUSING);
        }
        RunPauseMenuPageTransition(self, self->page, PAUSE_MENU_PAGE_NONE);
        self->vt->hide(self);
        ClearPadSelectFlags(PAD_SELECT_MENU);
    }
    self->open = open;
}

// Loads the current level again behind a screen fade.
static inline void ReloadLevelWithFade(s32 showLives, s32 fadeStyle)
{
    FadeRequest request;
    request.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
    request.key = &g_worldLoadRequest.current;
    request.arrivalPointId = OBJECT_ID_NONE;
    request.arrivalScopeId = OBJECT_ID_NONE;
    request.flags = showLives ? WORLD_LOAD_FLAG_SHOW_LIVES : 0;
    StartScreenFade(&g_screenFade, &request, fadeStyle);
}

// Restarts the level or leaves it. The chest hunt's level is left through its manager.
void ExitLevelFromPauseMenu(PauseMenu* self, s32 restart, s32 fadeStyle)
{
    SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
    if (LEVEL_ID(g_saveData->episodeIndex, g_saveData->levelIndex) == LEVEL_TREASURE_IN_THE_DEPTHS) {
        if (restart != 0) {
            ReloadLevelWithFade(0, fadeStyle);
        } else {
            ChestHuntManager* manager = (ChestHuntManager*)FindFirstObjectOfClass(g_currentWorld,
                                                                                  OBJECT_SEARCH_WORLD,
                                                                                  CLASS_CHEST_HUNT_MANAGER, NULL);
            SetChestHuntState(manager, CHEST_HUNT_STATE_DONE);
        }
        return;
    }
    if (restart != 0) {
        ReloadLevelWithFade(1, fadeStyle);
    } else {
        BeginLevelExit(0, fadeStyle);
    }
}

// Fades out to the title screen, where a new session starts.
void QuitToTitleScreen(void)
{
    FadeRequest request;
    request.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
#ifdef VERSION_EU
    request.key = &g_frontEndLevelKey[g_languageIndex];
#else
    request.key = &g_frontEndLevelKey;
#endif
    request.arrivalPointId = OBJECT_ID_NONE;
    request.arrivalScopeId = OBJECT_ID_NONE;
    request.flags = WORLD_LOAD_FLAG_NEW_SESSION;
    StartScreenFade(&g_screenFade, &request, SCREEN_FADE_STYLE_QUICK);
}

// The button hints of the save slots.
#ifdef VERSION_EU
#define HINT_ERASE GetTextTableEntry(PAL_TEXT_HINT_ERASE)
#define HINT_NEW GetTextTableEntry(PAL_TEXT_HINT_NEW)
#define HINT_LOAD GetTextTableEntry(PAL_TEXT_HINT_LOAD)
#define HINT_OVERWRITE GetTextTableEntry(PAL_TEXT_HINT_OVERWRITE)
#define HINT_SAVE GetTextTableEntry(PAL_TEXT_HINT_SAVE)
#else
#define HINT_ERASE "&2S&. : Erase Game"
#define HINT_NEW "&2X&. : New Game"
#define HINT_LOAD "&2X&. : Load Game"
#define HINT_OVERWRITE "&2X&. : Overwrite Game\n&2S&. : Erase Game"
#define HINT_SAVE "&2X&. : Save Game"
#endif

// The pause menu's pad handler, each frame it is on top of the element stack: shows the counters, moves the
// cursor, takes the buttons, and goes on from the pages that wait for a memory card job.
void HandlePauseMenuInput(PauseMenu* self, PadRecord* input)
{
    MenuPage* menu = &g_pauseMenuPages[self->page];

    // The main page shows the counters, except in the levels that do not use them.
    s32 showCounters = 0;
    switch (LEVEL_ID(g_saveData->episodeIndex, g_saveData->levelIndex)) {
    case LEVEL_TREASURE_IN_THE_DEPTHS:
    case LEVEL_AT_THE_DOG_TRACK:
    case LEVEL_PIRANHA_LAKE:
    case LEVEL_DOWN_HOME_COOKING:
    case LEVEL_A_DESPERATE_RACE:
    case LEVEL_BURNING_RUBBER:
    case LEVEL_BENTLEY_COMES_THROUGH:
        break;
    default:
        showCounters = self->page == PAUSE_MENU_PAGE_PAUSED;
        break;
    }
    if (showCounters) {
        g_livesCaption.vt->show(&g_livesCaption);
        g_clueBottleCaption.vt->show(&g_clueBottleCaption);
        g_keyCountCaption.vt->show(&g_keyCountCaption);
        g_coinCountCaption.vt->show(&g_coinCountCaption);
    } else {
        HideCounterCaptions();
    }
    switch (self->page) {
    case PAUSE_MENU_PAGE_PAUSED:
    case PAUSE_MENU_PAGE_SAVE_GAME:
    case PAUSE_MENU_PAGE_LOAD_GAME:
        g_completionPercentCaption.ownCount = ComputeCompletionPercent(g_saveData);
        g_completionPercentCaption.target = &g_completionPercentCaption.ownCount;
        g_completionPercentCaption.vt->show(&g_completionPercentCaption);
        break;
    default:
        g_completionPercentCaption.vt->hide(&g_completionPercentCaption);
        break;
    }
    if (self->voicePlaying != 0) {
        if (CheckStreamVoicePending()) {
            PollIopCommands();
        }
        self->voicePlaying = HasStreamVoice();
    }
    // The buttons wait until the page has been up for a moment.
    s32 buttonsReady = 1;
    if (self->queued != 0 || self->mode != SCREEN_ELEMENT_MODE_SHOWN || !(g_gameClock.elapsed - self->modeSince > 0.1f)) {
        buttonsReady = 0;
    }
    PadRecord* pad = &g_padRecord;
    s32 step;
    if (menu->count == 0) {
        step = 0;
    } else if (menu->vertical != 0) {
        step = GetPadVerticalStep(pad);
    } else {
        step = GetPadHorizontalStep(pad);
    }
    if (step > 0) {
        self->cursor = (self->cursor + 1) % menu->count;
        PlaySoundEffect(SOUND_EFFECT_MENU_MOVE);
        return;
    }
    if (step < 0) {
        self->cursor = (self->cursor + menu->count - 1) % menu->count;
        PlaySoundEffect(SOUND_EFFECT_MENU_MOVE);
        return;
    }
    if (!buttonsReady) {
        return;
    }
    if (pad->pressed & (PAD_BUTTON_START | PAD_BUTTON_TRIANGLE)) {
        ClearPadPressedBits(&g_padRecord, PAD_BUTTON_START | PAD_BUTTON_TRIANGLE);
        CancelPauseMenuPage(self);
        return;
    }
    if (pad->pressed & PAD_BUTTON_SQUARE) {
        ClearPadPressedBits(&g_padRecord, PAD_BUTTON_SQUARE);
        if (self->page == PAUSE_MENU_PAGE_SAVE_GAME || self->page == PAUSE_MENU_PAGE_NEW_GAME) {
            // Bug: with the cursor on Back this reads past the three slots, and may ask to erase what is there.
            CardSlot* slot = &g_memoryCard.slots[menu->items[self->cursor] - PAUSE_MENU_CHOICE_SAVE_SLOT_0];
            if (slot->data.totalTime != 0.0f) {
                g_memoryCard.pickedSlot = slot;
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_CONFIRM_ERASE);
            }
        }
        return;
    }
    if (pad->pressed & PAD_BUTTON_CROSS) {
        ClearPadPressedBits(&g_padRecord, PAD_BUTTON_CROSS);
        ActivatePauseMenuSelection(self);
        return;
    }
    switch (self->page) {
    // The d-pad's pressure moves the picture, by an even number of rows.
    case PAUSE_MENU_PAGE_SCREEN_POSITION: {
        f32 right = GetPadButtonPressure(pad, PAD_PRESSURE_RIGHT);
        f32 moveX = right - GetPadButtonPressure(pad, PAD_PRESSURE_LEFT);
        f32 down = GetPadButtonPressure(pad, PAD_PRESSURE_DOWN);
        f32 moveY = down - GetPadButtonPressure(pad, PAD_PRESSURE_UP);
        if (moveX == 0.0f && moveY == 0.0f) {
            return;
        }
        g_screenAdjustX = ClampBetween(g_screenAdjustX + moveX * g_screenAdjustRateX, SCREEN_ADJUST_MIN_X,
                                       SCREEN_ADJUST_MAX_X);
        f32 newY = ClampBetween(g_screenAdjustY + moveY * g_screenAdjustRateY, SCREEN_ADJUST_MIN_Y, SCREEN_ADJUST_MAX_Y);
        g_screenAdjustY = newY;
        DisplayRegisterSet* sets = g_displayDoubleBuffer.display;
        s32 x = (u32)g_screenAdjustX;
        GsDisplayPosition64 displayB = sets[1].position64.display;
        GsDisplayPosition displayA = sets[0].position.display;
        displayB.x = x;
        displayA.x = x;
        sets[1].position64.display = displayB;
        sets[0].position.display = displayA;
        s32 y = (u32)newY;
        displayB.y = y & ~1;
        displayA.y = y & 0x7FE;
        sets[1].position64.display = displayB;
        sets[0].position.display = displayA;
        break;
    }
    case PAUSE_MENU_PAGE_SAVE_GAME:
    case PAUSE_MENU_PAGE_NEW_GAME:
    case PAUSE_MENU_PAGE_LOAD_GAME: {
        if (g_memoryCard.displayMode != MEMORY_CARD_DISPLAY_REPORT) {
            CancelPauseMenuPage(self);
            return;
        }
        s32 choice = menu->items[self->cursor];
        if (choice >= PAUSE_MENU_CHOICE_SAVE_SLOT_0
            && choice < PAUSE_MENU_CHOICE_SAVE_SLOT_0 + ARRAY_COUNT(g_memoryCard.slots)) {
            CardSlot* slot = &g_memoryCard.slots[choice - PAUSE_MENU_CHOICE_SAVE_SLOT_0];
            if (self->page == PAUSE_MENU_PAGE_NEW_GAME) {
                if (slot->data.totalTime != 0.0f) {
                    g_buttonHintElement.vt->setText(&g_buttonHintElement, HINT_ERASE);
                } else {
                    g_buttonHintElement.vt->setText(&g_buttonHintElement, HINT_NEW);
                }
            } else if (self->page == PAUSE_MENU_PAGE_LOAD_GAME) {
                if (slot->data.totalTime != 0.0f) {
                    g_buttonHintElement.vt->setText(&g_buttonHintElement, HINT_LOAD);
                } else {
                    g_buttonHintElement.vt->setText(&g_buttonHintElement, HINT_NEW);
                }
            } else if (slot->data.totalTime != 0.0f) {
                g_buttonHintElement.vt->setText(&g_buttonHintElement, HINT_OVERWRITE);
            } else {
                g_buttonHintElement.vt->setText(&g_buttonHintElement, HINT_SAVE);
            }
            g_buttonHintElement.vt->show(&g_buttonHintElement);
        } else {
            g_buttonHintElement.vt->hide(&g_buttonHintElement);
        }
        break;
    }
    case PAUSE_MENU_PAGE_CONFIRM_ERASE:
        if (g_memoryCard.displayMode != MEMORY_CARD_DISPLAY_REPORT) {
            CancelPauseMenuPage(self);
        }
        break;
    // The icon the notice is about is animated in its title: the glyph after the font mark.
    case PAUSE_MENU_PAGE_AUTOSAVE_NOTICE: {
        if (g_memoryCard.displayMode != MEMORY_CARD_DISPLAY_REPORT) {
            CancelPauseMenuPage(self);
        }
#ifdef VERSION_EU
        s32 found = 0;
        u16* icon = GetTextTableEntry(menu->title);
        while (icon[0] != 0 && icon[1] != 0) {
            if (icon[0] == '&' && (icon[1] == g_fontEscapeWideKeys[1] || icon[1] == (u8)g_fontEscapeKeys[1])) {
                found = 1;
                break;
            }
            icon++;
        }
        if (found) {
            icon[2] = GetSavingIconGlyph();
        }
#else
        char* icon = FindSubstring(menu->title, "&2");
        if (icon != NULL) {
            icon[2] = GetSavingIconGlyph();
        }
#endif
        break;
    }
    // These close by themselves once a card with a save file is in.
    case PAUSE_MENU_PAGE_NO_MEMORY_CARD:
    case PAUSE_MENU_PAGE_CARD_UNFORMATTED:
    case PAUSE_MENU_PAGE_NO_SAVE_FILE:
    case PAUSE_MENU_PAGE_CARD_FULL:
    case PAUSE_MENU_PAGE_INSERT_CARD_WITH_SAVE:
        if (g_memoryCard.state == MEMORY_CARD_STATE_SLOTS_LOADED) {
            SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
        }
        break;
    case PAUSE_MENU_PAGE_FORMATTING:
        if (!IsBackgroundJobRunning(&g_backgroundJob)) {
            if (g_backgroundJob.result == MEMORY_CARD_OK) {
                StartBackgroundJob(&g_backgroundJob, CreateMemoryCardSaveFiles, &g_memoryCard);
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_CREATING_SAVE_FILE);
            } else {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_FORMAT_FAILED);
            }
        }
        break;
    case PAUSE_MENU_PAGE_CREATING_SAVE_FILE:
        if (!IsBackgroundJobRunning(&g_backgroundJob)) {
            if (g_backgroundJob.result == MEMORY_CARD_OK) {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
            } else {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_CREATE_FAILED);
            }
        }
        break;
    case PAUSE_MENU_PAGE_SAVING:
        if (!IsBackgroundJobRunning(&g_backgroundJob)) {
            if (g_backgroundJob.result == MEMORY_CARD_OK) {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
                if (self->savePage == PAUSE_MENU_PAGE_CONFIRM_QUIT) {
                    QuitToTitleScreen();
                }
            } else {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_OPTIONS);
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_SAVE_FAILED);
            }
        }
        break;
    case PAUSE_MENU_PAGE_ERASING:
        if (!IsBackgroundJobRunning(&g_backgroundJob)) {
            g_memoryCard.pickedSlot = NULL;
            if (g_backgroundJob.result == MEMORY_CARD_OK) {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
            } else {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_OPTIONS);
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_SAVE_FAILED);
            }
        }
        break;
    }
}

// Sets the page `layer` asks for (PAUSE_MENU_PAGE_NONE for none) and shows the page of the highest
// layer that asks for one, after the page on view has slid out.
void SetPauseMenuLayerPage(PauseMenu* self, s32 layer, s32 page)
{
    s32 newPage = page;
    self->layerPages[layer] = page;
    for (u32 i = 0; i < PAUSE_MENU_LAYER_COUNT; i++) {
        if (self->layerPages[i] != PAUSE_MENU_PAGE_NONE) {
            newPage = self->layerPages[i];
        }
    }
    s32 oldPage = self->queued ? self->queuedPage : self->page;
    RunPauseMenuPageTransition(self, oldPage, newPage);
    if (oldPage != newPage) {
        switch (self->mode) {
        case SCREEN_ELEMENT_MODE_HIDDEN:
            SetPauseMenuPage(self, newPage);
            break;
        case SCREEN_ELEMENT_MODE_SLIDING_IN:
        case SCREEN_ELEMENT_MODE_SHOWN:
        case SCREEN_ELEMENT_MODE_SLIDING_OUT:
            if (newPage == PAUSE_MENU_PAGE_NONE) {
                self->queued = 0;
                self->queuedPage = newPage;
            } else {
                self->queuedPage = newPage;
                self->queued = 1;
                self->vt->setMode(self, SCREEN_ELEMENT_MODE_SLIDING_OUT);
            }
            break;
        }
    }
    if (newPage == PAUSE_MENU_PAGE_NONE) {
        if (self->open != 0) {
            PopStackElement(&g_elementStack);
        }
    } else if (self->open == 0) {
        PushStackElement(&g_elementStack, self);
    }
}

// Shows the queued page once the last one has slid out, and rebuilds the main page each time it
// shows.
void SetPauseMenuMode(PauseMenu* self, s32 mode)
{
    s32 nextMode = mode;

    if (self->mode == mode) {
        return;
    }
    if (self->mode == SCREEN_ELEMENT_MODE_HIDDEN && self->page == PAUSE_MENU_PAGE_PAUSED) {
        BuildPauseMenuPage(self);
    }
    if (mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        if (self->queued != 0) {
            SetPauseMenuPage(self, self->queuedPage);
            nextMode = SCREEN_ELEMENT_MODE_SLIDING_IN;
            self->queued = 0;
            self->queuedPage = PAUSE_MENU_PAGE_NONE;
        } else if (self->page == PAUSE_MENU_PAGE_PAUSED) {
            BuildPauseMenuPage(self);
        }
    }
    SetScreenElementMode(self, nextMode);
}

// Shows the menu, unless a queued page waits for the slide out: the menu then comes back with it.
void ShowPauseMenu(PauseMenu* self)
{
    if (self->mode == SCREEN_ELEMENT_MODE_SLIDING_OUT && self->queued != 0) return;
    ShowScreenElement(self);
}

// Hides the menu. One that is sliding out for a queued page only drops the page.
void HidePauseMenu(PauseMenu* self)
{
    if (self->mode == SCREEN_ELEMENT_MODE_SLIDING_OUT && self->queued != 0) {
        self->queued = 0;
        self->queuedPage = PAUSE_MENU_PAGE_NONE;
        return;
    }
    HideScreenElement(self);
}

#define PAUSE_MENU_TITLE_GRAY 0x7F
#define PAUSE_MENU_ITEM_GRAY 0x5F           // the items not under the cursor
#define PAUSE_MENU_CURSOR_GRAY 0x6F         // the cursor's red and green
#define PAUSE_MENU_CURSOR_BLUE 0x2F         // the cursor's blue at the pulse's low
#define PAUSE_MENU_CURSOR_BLUE_PULSE 64.0f  // what the pulse adds to it at its high
#define PAUSE_MENU_CURSOR_GROWTH 0.1f       // how much larger the cursor's item is at the pulse's low
#define PAUSE_MENU_WAIT_GRAY 0x6F           // the gray the box pulses toward on a page without choices
#define PAUSE_MENU_PULSE_RATE 10.0f         // radians a second

// The gap between two items of a row: two spaces.
template <class F> static inline f32 PauseMenuItemGap(F* font)
{
    return (f32)font->spaceWidth * font->sx + (f32)font->spaceWidth * font->sx;
}

template <class F> static inline f32 PauseMenuLineHeight(F* font)
{
    return (f32)font->height * font->sy;
}

// Draws the box, which grows from its center as the menu slides in, the title with a rule under it, and
// the items, of which the one under the cursor pulses.
void DrawPauseMenu(PauseMenu* self)
{
    f32 itemX;

    if (self->mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        return;
    }
    f32 fullWidth = self->w;
    f32 fullHeight = self->h;
    f32 slide = self->blend;
    f32 centerX = self->shownX + fullWidth * 0.5f;
    f32 centerY = self->shownY + fullHeight * 0.5f;
    f32 boxWidth = fullWidth * slide;
    f32 boxX = self->shownX * slide + centerX * (1.0f - slide);
    f32 boxY = self->shownY * slide + centerY * (1.0f - slide);
    f32 boxHeight = fullHeight * slide;
    f32 pulse = Sine(g_gameClock.elapsed * PAUSE_MENU_PULSE_RATE) * 0.5f + 0.5f;
    s32 page = self->page;
    MenuPage* menu = &g_pauseMenuPages[page];
    // The main page fades as the player pushes the right stick to look around.
    f32 targetFade = 1.0f;
    if (page == PAUSE_MENU_PAGE_PAUSED && g_elementStack.count == 2) {
        targetFade = 1.0f - g_padRecord.secondStickMagnitude;
    }
    self->fade = ApproachValueWithRamp(self->fade, targetFade, g_gameClock.step, &g_fadeRampProfile.ramp, NULL);
    s32 alpha = (u8)(s32)(self->fade * 255.0f);
    if (self->frame) {
        s32 boxColor = TEXT_COLOR_NO_TINT;
        MenuLayout layout(boxX, boxY, boxWidth, boxHeight, boxColor, TEXT_ALIGN_START, TEXT_ALIGN_START);
        Rgba savedColor = self->frame->color;
        {
            Rgba faded = savedColor;
            faded.a = alpha;
            self->frame->color = faded;
        }
        // A page without choices waits for something: its box pulses.
        if (menu->count == 0) {
            FrameStyle* frame = self->frame;
            GsColor waitGray(PAUSE_MENU_WAIT_GRAY, PAUSE_MENU_WAIT_GRAY, PAUSE_MENU_WAIT_GRAY, alpha);
            Rgba pulsed;
            LerpColor(&pulsed, frame->color, waitGray, pulse * pulse);
            frame->color = pulsed;
        }
        DrawFrameStyleBox(self->frame, &layout, &g_gsPacketWriter);
        self->frame->color = savedColor;
    }
    if (menu->title != MENU_PAGE_NO_TITLE) {
        LayoutBuilder layout;
        f32 scale = menu->titleScale * self->blend;
        PushFontScale(self->font, scale, scale);
        GameTextReader reader(menu->title, self->font);
#ifdef VERSION_EU
        BreakTextIntoLines(&reader, &self->lines, self->blend * PAUSE_MENU_TITLE_WIDTH);
#endif
        GsColor titleColor(PAUSE_MENU_TITLE_GRAY, PAUSE_MENU_TITLE_GRAY, PAUSE_MENU_TITLE_GRAY, alpha);
#ifdef VERSION_EU
        layout.Set(boxX, boxY, boxWidth, boxHeight, titleColor.word, &self->lines, TEXT_ALIGN_CENTER, TEXT_ALIGN_START);
        DrawWrappedAlignedText(&reader, &layout, NULL, &g_gsPacketWriter);
        boxY += self->lines.height;
#else
        layout.Set(boxX, boxY, boxWidth, boxHeight, titleColor.word, TEXT_ALIGN_CENTER, TEXT_ALIGN_START);
        DrawAlignedText(&reader, &layout, NULL, &g_gsPacketWriter);
        boxY += MeasureTextHeight(&reader, PAUSE_MENU_TITLE_WIDTH);
#endif
        PopFontScale(self->font);
    }
    // The items: a row is centered as a whole, a column item by item. boxY is now the top of the
    // current item.
    f32 ruleY = boxY + -1.0f;
    f32 scale = menu->itemScale * self->blend;
    PushFontScale(self->font, scale, scale);
    f32 lineHeight = PauseMenuLineHeight(self->font);
    if (menu->vertical == 0) {
        f32 rowWidth = 0.0f;
        for (s32 item = 0; item < menu->count; item++) {
            if (item != 0) {
                rowWidth += PauseMenuItemGap(self->font);
            }
            GameTextReader reader(MENU_CHOICE_LABEL(page, menu->items[item]), self->font);
            rowWidth += SumTextWidth(&reader);
        }
        itemX = boxX + (boxWidth - rowWidth) * 0.5f;
    }
    for (s32 i = 0; i < menu->count; i++) {
        Rgba itemColor;
        f32 grow;
        f32 width;
        if (i == self->cursor) {
            Rgba c;
            c.r = PAUSE_MENU_CURSOR_GRAY;
            c.g = PAUSE_MENU_CURSOR_GRAY;
            c.b = (s32)(pulse * PAUSE_MENU_CURSOR_BLUE_PULSE) + PAUSE_MENU_CURSOR_BLUE;
            c.a = alpha;
            itemColor = c;
            grow = (1.0f - pulse) * PAUSE_MENU_CURSOR_GROWTH + 1.0f;
        } else {
            Rgba c;
            c.r = PAUSE_MENU_ITEM_GRAY;
            c.g = PAUSE_MENU_ITEM_GRAY;
            c.b = PAUSE_MENU_ITEM_GRAY;
            c.a = alpha;
            itemColor = c;
            grow = 1.0f;
        }
        // The label's width at the items' scale places it; grown, it stays centered on that place.
        ElementChar* label = MENU_CHOICE_LABEL(page, menu->items[i]);
        {
            GameTextReader reader(label, self->font);
            width = SumTextWidth(&reader);
        }
        if (menu->vertical != 0) {
            itemX = boxX + (boxWidth - width) * 0.5f;
        }
        f32 scale = menu->itemScale * self->blend * grow;
        PushFontScale(self->font, scale, scale);
        GameTextReader reader(label, self->font);
        f32 grownWidth = SumTextWidth(&reader);
        f32 grownHeight = PauseMenuLineHeight(self->font);
        MenuLayout layout(itemX + (width - grownWidth) * 0.5f, boxY + (lineHeight - grownHeight) * 0.5f,
                          boxWidth, grownHeight, itemColor.word, TEXT_ALIGN_START, TEXT_ALIGN_START);
        DrawMenuText(&reader, &layout, NULL, &g_gsPacketWriter);
        PopFontScale(self->font);
        if (menu->vertical != 0) {
            boxY += PauseMenuLineHeight(self->font);
        } else {
            itemX += width + PauseMenuItemGap(self->font);
        }
    }
    PopFontScale(self->font);
    if (menu->title != MENU_PAGE_NO_TITLE && menu->count != 0) {
        Rgba ruleColor = g_pauseMenuStyle.color;
        ruleColor.a = alpha;
        s32 gsY = ScreenToGs::Y(ruleY);
        DrawLineSegment(ScreenToGs::X(boxX), gsY, 0, ScreenToGs::X(boxX + boxWidth), gsY, 0, &ruleColor, 0);
    }
}

// Changes the page on view.
void SetPauseMenuPage(PauseMenu* self, s32 page)
{
    if (self->page != page) {
        self->page = page;
        if (page != PAUSE_MENU_PAGE_NONE) {
            BuildPauseMenuPage(self);
        }
    }
}

// Builds the page on view again, for a setting's new label, with the cursor where it was.
static inline void RebuildPauseMenuPageInPlace(PauseMenu* self)
{
    s32 keep = self->cursor;
    BuildPauseMenuPage(self);
    self->cursor = keep;
}

// Takes the choice under the cursor.
void ActivatePauseMenuSelection(PauseMenu* self)
{
    s32 choice = g_pauseMenuPages[self->page].items ? g_pauseMenuPages[self->page].items[self->cursor] : -1;
    if (choice == PAUSE_MENU_CHOICE_BACK) {
        CancelPauseMenuPage(self);
        return;
    }
    switch (self->page) {
    case PAUSE_MENU_PAGE_PAUSED:
        switch (choice) {
        case PAUSE_MENU_CHOICE_RETURN_TO_GAME:
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
            return;
        case PAUSE_MENU_CHOICE_VIEW_MAP:
            if (g_warpMenu.current) {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
                PushStackElement(&g_elementStack, &g_warpMenu);
                return;
            }
            PlaySoundEffect(SOUND_EFFECT_MENU_REFUSE);
            return;
        // Records how far the player got, as for a lost race, and sends the race back to its start.
        case PAUSE_MENU_CHOICE_RESTART_RACE: {
            s32 raceKey;
            StateWalker* race = FindRaceStateWalker();
            Controllable* vehicle = GetActiveControllable();
            if (race && vehicle && IsObjectOfKind(vehicle, CLASS_VEHICLE)) {
                GetStateWalkerCurrentKey(race, &raceKey);
                if (raceKey < RACE_KEY_LOST) {
                    if (raceKey >= RACE_KEY_RACING) {
                        RecordLostRace((Vehicle*)vehicle);
                        TeleportStateWalker(race, RACE_KEY_START);
                    }
                }
            }
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
            return;
        }
        case PAUSE_MENU_CHOICE_RESTART_SPRINT:
        case PAUSE_MENU_CHOICE_RESTART_LEVEL:
            ExitLevelFromPauseMenu(self, 1, SCREEN_FADE_STYLE_SLOW);
            return;
        case PAUSE_MENU_CHOICE_EXIT_LEVEL:
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
            BeginLevelExit(1, SCREEN_FADE_STYLE_MAP);
            return;
        case PAUSE_MENU_CHOICE_EXIT_TO_HIDEOUT:
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
#ifdef VERSION_EU
            StartLevelFade(&g_hideoutLevelKey[g_languageIndex], OBJECT_ID_NONE, SCREEN_FADE_STYLE_MAP);
#else
            StartLevelFade(&g_hideoutLevelKey, OBJECT_ID_NONE, SCREEN_FADE_STYLE_MAP);
#endif
            return;
        case PAUSE_MENU_CHOICE_QUIT:
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_CONFIRM_QUIT);
            return;
        case PAUSE_MENU_CHOICE_OPTIONS:
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_OPTIONS);
            return;
        case PAUSE_MENU_CHOICE_CONTROLS:
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_CONTROLS);
            return;
        }
        return;
    case PAUSE_MENU_PAGE_OPTIONS:
        switch (choice) {
        case PAUSE_MENU_CHOICE_NEW_GAME:
            SetMemoryCardDisplayMode(&g_memoryCard, MEMORY_CARD_DISPLAY_REPORT);
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NEW_GAME);
            return;
        case PAUSE_MENU_CHOICE_LOAD_GAME:
            SetMemoryCardDisplayMode(&g_memoryCard, MEMORY_CARD_DISPLAY_REPORT);
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_LOAD_GAME);
            return;
        case PAUSE_MENU_CHOICE_SAVE_GAME:
            SetMemoryCardDisplayMode(&g_memoryCard, MEMORY_CARD_DISPLAY_REPORT);
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_SAVE_GAME);
            return;
        case PAUSE_MENU_CHOICE_VIBRATION:
            ToggleVibration(g_saveData);
            RebuildPauseMenuPageInPlace(self);
            return;
        case PAUSE_MENU_CHOICE_MUSIC:
            g_saveData->flags ^= GAME_FLAG_MUSIC_OFF;
            ApplyMusicOption(g_saveData->flags & GAME_FLAG_MUSIC_OFF);
            RebuildPauseMenuPageInPlace(self);
            return;
        case PAUSE_MENU_CHOICE_SPEAKERS:
            g_saveData->flags ^= GAME_FLAG_SPEAKERS_MONO;
            ApplySpeakersOption(g_saveData->flags & GAME_FLAG_SPEAKERS_MONO);
            RebuildPauseMenuPageInPlace(self);
            return;
        case PAUSE_MENU_CHOICE_CENTER_SCREEN:
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_SCREEN_POSITION);
            return;
        case PAUSE_MENU_CHOICE_CONTROLS:
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_CONTROLS);
            return;
        }
        return;
    // With every sprint beaten goes to the hideout, whose selector now offers the movies for it.
    case PAUSE_MENU_PAGE_SPRINT_BEATEN:
        if ((ComputeCompletedGoals() & LEVEL_FLAG_SPRINT) != 0) {
            FadeOutToGoalMovie(LEVEL_FLAG_SPRINT);
            return;
        }
        ExitLevelFromPauseMenu(self, 0, SCREEN_FADE_STYLE_MAP);
        return;
    case PAUSE_MENU_PAGE_GAME_OVER:
    case PAUSE_MENU_PAGE_MINIGAME_TRY_AGAIN:
    case PAUSE_MENU_PAGE_SPRINT_TIME_EXPIRED:
    case PAUSE_MENU_PAGE_SPRINT_NEW_BEST:
    case PAUSE_MENU_PAGE_SPRINT_NOT_BEST:
        ExitLevelFromPauseMenu(self, choice == PAUSE_MENU_CHOICE_YES, SCREEN_FADE_STYLE_SLOW);
        return;
    // The answer goes to the walker that opened the page.
    case PAUSE_MENU_PAGE_RACE_TRY_AGAIN: {
        StateWalker* walker = self->walker;
        self->walker = NULL;
        SetStateWalkerTarget(walker, choice == PAUSE_MENU_CHOICE_YES ? RACE_KEY_RETRY : RACE_KEY_GIVE_UP);
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
        return;
    }
    // With a save slot in use, saves first and quits once saved (HandlePauseMenuInput).
    case PAUSE_MENU_PAGE_CONFIRM_QUIT:
        if (choice == PAUSE_MENU_CHOICE_YES) {
            if (g_memoryCard.saveSlot) {
                self->savePage = PAUSE_MENU_PAGE_CONFIRM_QUIT;
                if ((g_saveData->flags & GAME_FLAG_AUTOSAVE_NOTICE_SEEN) == 0) {
                    SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_AUTOSAVE_NOTICE);
                } else {
                    SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_SAVING);
                    StartBackgroundJob(&g_backgroundJob, SaveGameToMemoryCardSlot, &g_memoryCard);
                }
            } else {
                QuitToTitleScreen();
            }
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
            return;
        }
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
        return;
    case PAUSE_MENU_PAGE_CONTROLS:
        switch (choice) {
        case PAUSE_MENU_CHOICE_LOOK_CONTROL:
            g_saveData->flags ^= GAME_FLAG_INVERT_LOOK;
            RebuildPauseMenuPageInPlace(self);
            return;
        case PAUSE_MENU_CHOICE_TURRET_CONTROL:
            g_saveData->flags ^= GAME_FLAG_INVERT_TURRET;
            RebuildPauseMenuPageInPlace(self);
            return;
        case PAUSE_MENU_CHOICE_JET_PACK_CONTROL:
            g_saveData->flags ^= GAME_FLAG_INVERT_JET_PACK;
            RebuildPauseMenuPageInPlace(self);
            return;
        }
        return;
#ifdef VERSION_EU
    // The languages are numbered after the menu's own choices. The front end is loaded again in the
    // language chosen.
    case PAUSE_MENU_PAGE_LANGUAGE:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
        if (choice >= PAUSE_MENU_CHOICE_COUNT + PAL_LANGUAGE_ID_COUNT) {
            break;
        }
        if (choice < PAUSE_MENU_CHOICE_COUNT) {
            return;
        }
        SelectLanguage(choice - PAUSE_MENU_CHOICE_COUNT);
        StartLevelFade(GetLevelFileKey(LEVEL_PARIS_FRANCE), LANGUAGE_CHOSEN_ARRIVAL, SCREEN_FADE_STYLE_SLOW);
        return;
    case PAUSE_MENU_PAGE_BOOT_SWAP_WARNING:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
        g_bootSwapWarningClosed = 1;
        return;
#endif
    case PAUSE_MENU_PAGE_CONFIRM_OVERWRITE:
        if (choice == PAUSE_MENU_CHOICE_YES) {
            goto saveToPickedSlot;
        }
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
        return;
    case PAUSE_MENU_PAGE_CARD_UNFORMATTED:
        if (choice == PAUSE_MENU_CHOICE_YES) {
            StartBackgroundJob(&g_backgroundJob, RunMemoryCardFormatJob, &g_memoryCard);
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_FORMATTING);
            return;
        }
        // fall through
    case PAUSE_MENU_PAGE_NO_SAVE_FILE:
        if (choice == PAUSE_MENU_CHOICE_YES) {
            StartBackgroundJob(&g_backgroundJob, CreateMemoryCardSaveFiles, &g_memoryCard);
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_CREATING_SAVE_FILE);
            return;
        }
        // fall through
    case PAUSE_MENU_PAGE_NO_MEMORY_CARD:
    case PAUSE_MENU_PAGE_FORMAT_FAILED:
    case PAUSE_MENU_PAGE_CREATE_FAILED:
    case PAUSE_MENU_PAGE_CARD_FULL:
    // Bug: in US no case takes the Continue of the page of a failed save or erase, so it stays up until the
    // memory card is taken out.
#ifdef VERSION_EU
    case PAUSE_MENU_PAGE_SAVE_FAILED:
#endif
    case PAUSE_MENU_PAGE_CARD_REMOVED:
    case PAUSE_MENU_PAGE_INSERT_CARD_WITH_SAVE:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
        SetMemoryCardDisplayMode(&g_memoryCard, MEMORY_CARD_DISPLAY_DISMISSED);
        // The save, new and load pages need the card: back to the options.
        switch (self->layerPages[PAUSE_MENU_LAYER_MENU]) {
        case PAUSE_MENU_PAGE_SAVE_GAME:
        case PAUSE_MENU_PAGE_NEW_GAME:
        case PAUSE_MENU_PAGE_LOAD_GAME:
            break;
        default:
            return;
        }
        // fall through
    case PAUSE_MENU_PAGE_SCREEN_POSITION:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_OPTIONS);
        return;
    // Only a free slot takes a new game.
    case PAUSE_MENU_PAGE_NEW_GAME: {
        CardSlot* slot = &g_memoryCard.slots[choice - PAUSE_MENU_CHOICE_SAVE_SLOT_0];
        if (slot->data.totalTime == 0.0f) {
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
            g_memoryCard.saveSlot = slot;
            LoadGameFromMemoryCardSlot(&g_memoryCard);
            ResumeAtSavedLevel();
            return;
        }
        PlaySoundEffect(SOUND_EFFECT_MENU_REFUSE);
        return;
    }
    case PAUSE_MENU_PAGE_LOAD_GAME:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
        g_memoryCard.saveSlot = &g_memoryCard.slots[choice - PAUSE_MENU_CHOICE_SAVE_SLOT_0];
        LoadGameFromMemoryCardSlot(&g_memoryCard);
        ResumeAtSavedLevel();
        return;
    // A free slot is saved to at once.
    case PAUSE_MENU_PAGE_SAVE_GAME:
        g_memoryCard.pickedSlot = &g_memoryCard.slots[choice - PAUSE_MENU_CHOICE_SAVE_SLOT_0];
        if (g_memoryCard.pickedSlot->data.totalTime == 0.0f) {
        saveToPickedSlot:
            g_memoryCard.saveSlot = g_memoryCard.pickedSlot;
            self->savePage = PAUSE_MENU_PAGE_SAVE_GAME;
            if ((g_saveData->flags & GAME_FLAG_AUTOSAVE_NOTICE_SEEN) == 0) {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_AUTOSAVE_NOTICE);
            } else {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_SAVING);
                StartBackgroundJob(&g_backgroundJob, SaveGameToMemoryCardSlot, &g_memoryCard);
            }
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
            return;
        }
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_CONFIRM_OVERWRITE);
        return;
    case PAUSE_MENU_PAGE_CONFIRM_ERASE:
        if (choice == PAUSE_MENU_CHOICE_YES) {
            StartBackgroundJob(&g_backgroundJob, EraseMemoryCardSlot, &g_memoryCard);
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_ERASING);
            return;
        }
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
        return;
    case PAUSE_MENU_PAGE_GAME_SAVED:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
        return;
    // Now that the notice is seen, the save that brought it up goes on. The autosave shows its icon
    // rather than the page.
    case PAUSE_MENU_PAGE_AUTOSAVE_NOTICE:
        g_saveData->flags |= GAME_FLAG_AUTOSAVE_NOTICE_SEEN;
        switch (self->savePage) {
        case PAUSE_MENU_PAGE_CONFIRM_QUIT:
        case PAUSE_MENU_PAGE_SAVE_GAME:
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_SAVING);
            break;
        case PAUSE_MENU_PAGE_NONE:
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
            g_savingIconElement.vt->show(&g_savingIconElement);
            break;
        }
        StartBackgroundJob(&g_backgroundJob, SaveGameToMemoryCardSlot, &g_memoryCard);
        return;
    }
}

// Backs out of the page on view, to the page it was reached from. A page that needs an answer stays.
void CancelPauseMenuPage(PauseMenu* self)
{
    switch (self->page) {
    case PAUSE_MENU_PAGE_PAUSED:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
        break;
    case PAUSE_MENU_PAGE_OPTIONS:
        if (g_elementStack.resumeState == ELEMENT_STACK_TITLE || g_elementStack.resumeState == ELEMENT_STACK_HIDEOUT) {
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
            break;
        }
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_PAUSED);
        break;
    // Puts the picture back where it was.
    case PAUSE_MENU_PAGE_SCREEN_POSITION: {
        DisplayRegisterSet* sets = g_displayDoubleBuffer.display;
        s32 savedX = (u32)g_screenAdjustSavedX;
        GsDisplayPosition64 displayB = sets[1].position64.display;
        GsDisplayPosition displayA = sets[0].position.display;
        displayB.x = savedX;
        displayA.x = savedX;
        sets[1].position64.display = displayB;
        sets[0].position.display = displayA;
        s32 savedY = (u32)g_screenAdjustSavedY;
        displayB.y = savedY;
        displayA.y = savedY;
        sets[1].position64.display = displayB;
        sets[0].position.display = displayA;
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_OPTIONS);
        break;
    }
    case PAUSE_MENU_PAGE_CONFIRM_QUIT:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_PAUSED);
        break;
#ifdef VERSION_EU
    case PAUSE_MENU_PAGE_LANGUAGE:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
        break;
#endif
    case PAUSE_MENU_PAGE_GAME_SAVED:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
        break;
    case PAUSE_MENU_PAGE_SAVE_GAME:
    case PAUSE_MENU_PAGE_NEW_GAME:
    case PAUSE_MENU_PAGE_LOAD_GAME:
    case PAUSE_MENU_PAGE_CONTROLS:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_OPTIONS);
        break;
    case PAUSE_MENU_PAGE_CONFIRM_OVERWRITE:
    case PAUSE_MENU_PAGE_CONFIRM_ERASE:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
        break;
    }
}
