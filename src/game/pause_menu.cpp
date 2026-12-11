// SPDX-License-Identifier: CC0-1.0
// The file from 0x193210 to 0x1963D8 (its .rodata from 0x24B660, its .data from 0x269CD8): the
// loading bar drawn while the game starts (LoadProgress), and the pause menu (g_pauseMenuElement,
// PauseMenu in screen_element.h), with the static initializer that builds its box style.
//
// The pause menu is one screen element showing one page at a time (PauseMenuPage,
// pause_menu_page.h; g_pauseMenuPages holds each page's title, scales and choices). Three layers
// ask for pages (SetPauseMenuLayerPage): layer 0 the menu's own pages (Start in play, Select on the
// title screen, Start in the hideout, Game Over, the sprint's and minigames' outcome pages,
// scripts), layer 1 the memory card's questions and notices over them, layer 2 the disc-removed
// notice (disc_access.cpp); the highest layer asking shows its page. A
// page appearing pushes the menu on g_elementStack, whose top gets the pad (UpdatePauseMenu); the
// last page going pops it. Opening slows the game to a stop (ELEMENT_STACK_PAUSING), closing
// speeds it up again (SetPauseMenuOpen). A page change while the box is shown slides it out and
// the next page in (SetPauseMenuMode).
//
// The d-pad or stick moves the cursor (wrapping), Cross takes the choice
// (ActivatePauseMenuSelection), Triangle or Start backs out (CancelPauseMenuPage), Square erases a
// save slot on the save and new game pages. The main page ("Paused") offers Return to Game,
// Restart Race/Sprint/Level where they apply, View Map, Options, Exit Level (or Exit to Hideout)
// and Quit Game ("Save and Quit" with a save slot in use, which saves before fading to the front
// end). Options offers New/Load/Save Game, Music On/Off, Speakers Stereo/Mono, Vibrations On/Off,
// Center Screen (the d-pad moves the picture through the DISPLAY registers) and Controls, whose
// three choices flip the up/down of the Binoc-u-com, the turrets and the jet pack (GameProgress's
// GAME_OPTION_INVERT_* bits, saved with the game). PAL's titles and labels are text ids of the
// language's text table, and it has two pages more: Language (Triangle on the title screen when
// more than one language is offered; a choice reloads Paris in that language) and a boot-swap
// warning.
#include "common.h"
#include "class_id.h"
#include "state_graph.h"
#include "warp_page.h"
#include "step_sequence.h"
#include "world.h"
#include "game_clock.h"
#include "pause_menu_page.h"
#include "asm_func.h"
#include "list_iter.h"
#include "screen_element.h"
#include "packet_writer.h"
#include "font.h"
#include "shapes.h"
#include "load_progress.h"
#include "text_reader.h"
#include "text_box_layout.h"
#include "font_frame.h"
#include "game_progress.h"
#include "pad_record.h"
#include "memory_card.h"
#include "background_job.h"
#include "screen_fade.h"
#include "object_finder.h"
#include "clamp_helper.h"
#include "identity_key.h"
#include "globals.h"
#include "functions/display.h"
#include "functions/iop_commands.h"
#include "functions/memory_card.h"
#include "functions/oscillator.h"
#include "functions/pad_input.h"
#include "functions/pair_controller.h"
#include "functions/path_follower_helpers.h"
#include "functions/placed_object.h"
#include "functions/packet_writer.h"
#include "functions/screen_element.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/text_format.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/screen_fade.h"
#include "functions/font.h"
#include "functions/group_marker.h"
#include "functions/game_progress.h"
#include "functions/world.h"
#include "path_race.h"
#include "screen_to_gs.h"
#ifdef VERSION_EU
#include "pal_text_reader.h"
#include "pal_language.h"
#include "pal_text.h"

// PAL hands the layout's word at 0x14 the lines it wraps where US passes flags (DrawPauseMenu): the
// layout's horizontal alignment setter, declared as the free function on that word.
void SetTextLayoutHorizontalAlign(TextBoxLayout* out, PalTextLines* lines);

// PAL's own data: the 16-bit escape keys of the font (font.cpp's g_fontEscapeKeys in 16 bits) and
// a flag PAL's page 34, the boot-swap warning, sets (what it gates is not known).
extern s8 g_fontEscapeKeys[];
extern u16 g_fontEscapeWideKeys[];
extern s32 D_eu_00263624;

// The loaded key record of the autosave notice's voice line (ChangePauseMenuPage).
#define PAL_AUTOSAVE_VOICE_RECORD 6
#endif

// The two DISPLAY registers at g_displayRegisters (the screen's position: DX, 12 bits, and DY,
// 11 bits), one described with 32-bit bit-fields, the other with 64-bit ones.
struct DisplayReg64 { u64 x : 12; u64 y : 11; u64 rest : 41; };
struct DisplayReg32 { u32 x : 12; u32 y : 11; u32 rest : 9; u32 hi; } __attribute__((aligned(8)));
struct DisplayPositionRegs {
    u8 pad0[0x18];
    DisplayReg32 displayRegA;
    u8 pad20[0x20];
    DisplayReg64 displayRegB;
};

// The packet DrawLoadProgressBar builds on its stack: its memory, then the writer.
struct BarPacket { u8 bytes[0x400]; PacketWriter f; };

// The glyph mark FindSubstring finds in a page title: the glyph is its third byte.
struct GlyphMark {
    u8 pad0[2];
    u8 glyph;
};

// The speeds the screen-position page moves the screen at (x is g_screenAdjustRateX); the
// second word is never read.
struct ScreenAdjustRate { f32 verticalRate; f32 unused; };

// A page of the pause menu (g_pauseMenuPages): its title (PAL's a text id), the scales of the
// title and the items, whether the items stand in a column, and the items (indices of choice
// labels).
struct MenuPage {
#ifdef VERSION_EU
    s32 title;
#else
    char* title;
#endif
    f32 titleScale; f32 itemScale; s32 vertical; s32 count; s32* items;
};

// A choice's labels, one per state (g_menuChoiceStates).
struct ChoiceLabels { s32 count; char** labels; };

// The pause menu's choices: indices into g_menuChoiceLabels and g_choiceTextSets, and the items
// of the pages (MenuPage::items).
enum PauseMenuChoice {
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
    PAUSE_MENU_CHOICE_LOOK_CONTROL = 24,    // the binoc-u-com's up/down
    PAUSE_MENU_CHOICE_TURRET_CONTROL = 25,
    PAUSE_MENU_CHOICE_JET_PACK_CONTROL = 26,
    PAUSE_MENU_CHOICE_COUNT = 27,
};

// Levels the pause menu tells apart (LEVEL_KEY, game_progress.h), named by their titles in
// g_levelInfos.
#define LEVEL_KEY_RACE_A LEVEL_KEY(2, 4)        // "At the Dog Track": the two race levels (FindRaceStateWalker)
#define LEVEL_KEY_RACE_B LEVEL_KEY(4, 7)        // "A Desperate Race"
#define LEVEL_KEY_DEADLY_DANCE LEVEL_KEY(3, 8)  // "A Deadly Dance": its level music pauses with the menu
#define LEVEL_KEY_CHEST_HUNT LEVEL_KEY(1, 6)    // "Treasure in the Depths": leaving it goes through its chest hunt manager
#define LEVEL_KEY_PIRANHA_LAKE LEVEL_KEY(3, 4)  // "Piranha Lake", "Down Home Cooking" and "Burning Rubber": they offer
#define LEVEL_KEY_DOWN_HOME_COOKING LEVEL_KEY(3, 7) // Restart Level and show no counters with the menu
#define LEVEL_KEY_BURNING_RUBBER LEVEL_KEY(5, 2)
#define LEVEL_KEY_BENTLEY_COMES_THROUGH LEVEL_KEY(5, 4) // "Bentley Comes Through": no counters with the menu

// The menu's layers of pages (PauseMenu::want): the highest layer asking for a page shows it.
enum PauseMenuLayer {
    PAUSE_MENU_LAYER_MENU = 0,          // the menu's own pages
    PAUSE_MENU_LAYER_CARD_DIALOG = 1,   // memory card questions and notices over them
    PAUSE_MENU_LAYER_COUNT = 3,
};

// The pause menu's font, its menu-move sound, and the chest hunt manager that LEVEL_KEY_CHEST_HUNT
// is left through (its id and the state it is put in).
#define PAUSE_MENU_FONT_ID FONT_ID_COUNTER
#define SOUND_MENU_MOVE 0x79
#define CHEST_HUNT_MANAGER_CLASS_ID 0x5F
#define CHEST_HUNT_EXIT_STATE 6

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

// The number of entries of an array.
#define ARRAY_COUNT(array) (sizeof(array) / sizeof((array)[0]))

// Other files' data.
extern DisplayPositionRegs g_displayRegisters;
extern u8 g_hideoutLevelKey[];
extern f32 g_padSecondStickMagnitude;
extern u8 g_fadeRampProfile[];
extern s32 g_sprintCaptionState;

// This file's buffers, defined after the tables that point to them.
extern s32 g_pauseMenuItems[];
extern s32 g_optionsMenuItems[];
#ifdef VERSION_EU
extern s32 D_eu_0026B510[];
#endif
extern char g_saveSlotLabel0[];
extern char g_saveSlotLabel1[];
extern char g_saveSlotLabel2[];
extern char g_quitChoiceLabel[];
extern char g_vibrationChoiceLabel[];
extern char g_musicChoiceLabel[];
extern char g_speakerChoiceLabel[];
extern char g_lookControlChoiceLabel[];
extern char g_turretControlChoiceLabel[];
extern char g_jetPackControlChoiceLabel[];

extern "C" s32 ConvertFloatToU32(f32 value);
extern "C" f32 Sine(f32 x);
GlyphMark* FindSubstring(char* s, char* t);
s32 GetSavingIconGlyph(void);

// This file's functions, in the order they are defined.
LoadProgress* InitLoadProgress(LoadProgress* self, U32P* barColor, U32P* color0, U32P* color1, U32P* color2);
void BeginLoadProgress(LoadProgress* progress);
void UpdateLoadProgress(LoadProgress* self, s32 remaining);
void EndLoadProgress(LoadProgress* progress);
void DrawLoadProgressBar(LoadProgress* progress);
#ifdef VERSION_EU
void FormatGameSummary(GameProgress* self, u16* dst);
void* GetMenuChoiceLabel(s32 page, s32 choice);
#else
char* GetMenuChoiceLabel(s32 index);
void FormatGameSummary(GameProgress* self, char* dst);
#endif
StateWalker* FindRaceStateWalker(void);
void BuildPauseMenuPage(PauseMenu* self);
void InitPauseMenu(PauseMenu* self);
void ChangePauseMenuPage(PauseMenu* self, s32 from, s32 to);
void SetPauseMenuOpen(PauseMenu* self, s32 open);
void ExitLevelFromPauseMenu(PauseMenu* self, s32 restart, s32 fadeStyle);
void StartPauseMenuExitFade(void);
void UpdatePauseMenu(PauseMenu* self);
void SetPauseMenuLayerPage(PauseMenu* self, s32 layer, s32 page);
void SetPauseMenuMode(PauseMenu* self, s32 mode);
void ShowPauseMenu(PauseMenu* self);
void HidePauseMenu(PauseMenu* self);
void DrawPauseMenu(PauseMenu* self);
void SetPauseMenuPage(PauseMenu* self, s32 page);
void ActivatePauseMenuSelection(PauseMenu* self);
void CancelPauseMenuPage(PauseMenu* self);

// Places a text box: position, size, color, the given horizontal alignment and top alignment.
struct SetupLayout { static void Do(TextBoxLayout* out, f32 x, f32 y, f32 w, f32 h, s32 color, s32 horizontalAlign)
{
    out->Pos(x, y);
    out->Size(w, h);
    Quad4 colorWords;
    colorWords.w[0] = color;
    out->Color(colorWords.w);
    out->SetHorizontalAlign(horizontalAlign);
    out->SetVerticalAlign(TEXT_ALIGN_START);
} };

// Draws a frame style's box through its font, when the style has a font.
struct DrawBoxWithFont { static void Do(FrameStyle* style, TextBoxLayout* out, PacketWriter* d)
{
    Font* font = style->font;
    if (font != 0) {
        font->DrawFrame(style, out, d);
    }
} };

// Steps one color channel from a to b by t, rounding so that t = 1 reaches b exactly.
struct LerpChannel { static s32 Do(s32 a, s32 b, f32 t)
{
    if (a == b) {
        return b;
    }
    if (a < b) {
        return a + (s32)(t * ((f32)b + 0.999f - (f32)a));
    }
    return b + (s32)((1.0f - t) * ((f32)a + 0.999f - (f32)b));
} };

// Blends two colors channel by channel (LerpChannel).
struct LerpColor { static void Do(Rgba4* out, Rgba4 a, Rgba4 b, f32 t)
{
    Rgba4 r;
    r.r = LerpChannel::Do(a.r, b.r, t);
    r.g = LerpChannel::Do(a.g, b.g, t);
    r.b = LerpChannel::Do(a.b, b.b, t);
    r.a = LerpChannel::Do(a.a, b.a, t);
    *out = r;
} };

// The loading bar (DrawLoadProgressBar): 6 rows tall at the screen's row scale, starting at
// pixel 10, twice the first count's width at its full scale.
#define LOAD_BAR_LEFT_PIXEL 10
#define LOAD_BAR_LEFT 10.0f
#define LOAD_BAR_FULL_WIDTH 620.0f
#ifdef VERSION_EU
#define LOAD_BAR_ROW 471.037048f            // the bar's row before the row scale
#define LOAD_BAR_ROW_SCALE 0.915254235f     // PAL's row scale (54/59)
#define LOAD_BAR_HEIGHT 5.49152565f         // 6 rows at that scale
#else
#define LOAD_BAR_ROW 412.909088f            // the bar's row before the row scale
#define LOAD_BAR_ROW_SCALE 1.1f             // NTSC's row scale
#define LOAD_BAR_HEIGHT 6.6000004f          // 6 rows at that scale
#endif

// The loading bar's row on screen: its row before the row scale, truncated, then scaled.
#define LOAD_BAR_TOP (TruncateFloat(LOAD_BAR_ROW) * LOAD_BAR_ROW_SCALE)

// The file's .data, from 0x269CD8, and the strings of its menus, which open its .rodata. The
// style (ConstructMenuBoxStyle, the static initializer, builds it) and the buffers the menus'
// labels are written into at run time are zeros until then.
// The main page's choices, of which BuildPauseMenuPage keeps those the game allows (Exit Level
// may become Exit to Hideout).
s32 g_pauseMenuCandidates[8] = {
    PAUSE_MENU_CHOICE_RETURN_TO_GAME, PAUSE_MENU_CHOICE_RESTART_RACE, PAUSE_MENU_CHOICE_RESTART_SPRINT,
    PAUSE_MENU_CHOICE_RESTART_LEVEL, PAUSE_MENU_CHOICE_VIEW_MAP, PAUSE_MENU_CHOICE_OPTIONS,
    PAUSE_MENU_CHOICE_EXIT_LEVEL, PAUSE_MENU_CHOICE_QUIT
};
s32 g_yesNoItems[2] = { PAUSE_MENU_CHOICE_YES, PAUSE_MENU_CHOICE_NO };
// A notice's one choice ("Continue"); the second word is never shown (the pages count 1).
s32 g_messagePageItems[2] = { PAUSE_MENU_CHOICE_CONTINUE, 0 };
s32 g_cardSlotItems[4] = {
    PAUSE_MENU_CHOICE_SAVE_SLOT_0, PAUSE_MENU_CHOICE_SAVE_SLOT_1, PAUSE_MENU_CHOICE_SAVE_SLOT_2, PAUSE_MENU_CHOICE_BACK
};
// The options page's choices, of which BuildPauseMenuPage keeps those the game allows (New Game on
// the title screen only, Save Game elsewhere); it never reads the last word.
s32 g_optionsMenuCandidates[10] = {
    PAUSE_MENU_CHOICE_NEW_GAME, PAUSE_MENU_CHOICE_LOAD_GAME, PAUSE_MENU_CHOICE_SAVE_GAME, PAUSE_MENU_CHOICE_MUSIC,
    PAUSE_MENU_CHOICE_SPEAKERS, PAUSE_MENU_CHOICE_VIBRATION, PAUSE_MENU_CHOICE_CENTER_SCREEN, PAUSE_MENU_CHOICE_CONTROLS,
    PAUSE_MENU_CHOICE_BACK, 0
};
s32 g_controlsMenuItems[4] = {
    PAUSE_MENU_CHOICE_LOOK_CONTROL, PAUSE_MENU_CHOICE_TURRET_CONTROL, PAUSE_MENU_CHOICE_JET_PACK_CONTROL, PAUSE_MENU_CHOICE_BACK
};
#ifdef VERSION_EU
// PAL: 35 pages, their titles text ids (0x53 to 0x74, then 0xBD), where US has 33 with pointers
// to the strings: page n's title is PAL_TEXT_PAGE_TITLES + n, the same message as US's title (with
// the game's PAL name, and "console" for "system"), up to page 0x21, which lists the languages
// (D_eu_0026B510, filled by PAL's BuildPauseMenuPage, 0x1943D8) under "Language...", and page 0x22
// is PAL's boot-swap warning.
MenuPage g_pauseMenuPages[35] = {
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_PAUSED, 1.0f, 1.0f, 1, 8, g_pauseMenuItems },  // US: "Paused"
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_GAME_OVER, 1.0f, 1.0f, 0, 2, g_yesNoItems },  // US: "Game Over. Try again?"
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_CONFIRM_QUIT, 1.0f, 1.0f, 0, 2, g_yesNoItems },  // US: "Really Quit?"
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_NO_MEMORY_CARD, 0.7f, 1.0f, 1, 1, g_messagePageItems },  // US: "There is no Memory Card (PS2) inserted in Mem..."
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_CARD_UNFORMATTED, 0.7f, 1.0f, 0, 2, g_yesNoItems },  // US: "The Memory Card (PS2) in Memory Card Slot 1 i..."
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_FORMATTING, 0.7f, 1.0f, 1, 0, 0 },  // US: "Formatting the Memory Card (PS2) in Memory Ca..."
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_FORMAT_FAILED, 0.7f, 1.0f, 1, 1, g_messagePageItems },  // US: "An error occurred while formatting the Memory..."
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_NO_SAVE_FILE, 0.7f, 1.0f, 0, 2, g_yesNoItems },  // US: "No Sly Cooper Save File on the Memory Card (P..."
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_CREATING_SAVE_FILE, 0.7f, 1.0f, 1, 0, 0 },  // US: "Creating the Sly Cooper Save File on the Memo..."
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_CREATE_FAILED, 0.7f, 1.0f, 1, 1, g_messagePageItems },  // US: "An error occurred while creating the Sly Coop..."
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_CARD_FULL, 0.7f, 1.0f, 1, 1, g_messagePageItems },  // US: "The Memory Card (PS2) inserted in Memory Card..."
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_SAVE_GAME, 1.0f, 0.7f, 1, 4, g_cardSlotItems },  // US: "Save Game"
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_SAVING, 0.7f, 1.0f, 1, 0, 0 },  // US: "Saving...  Please do not turn off your system..."
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_GAME_SAVED, 1.0f, 1.0f, 1, 1, g_messagePageItems },  // US: "Game Saved"
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_CONFIRM_OVERWRITE, 0.7f, 1.0f, 0, 2, g_yesNoItems },  // US: "Do you want to overwrite this game?"
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_SAVE_FAILED, 0.7f, 1.0f, 1, 1, g_messagePageItems },  // US: "An error occurred while writing to the Sly Co..."
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_NEW_GAME, 1.0f, 0.7f, 1, 4, g_cardSlotItems },  // US: "New Game"
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_LOAD_GAME, 1.0f, 0.7f, 1, 4, g_cardSlotItems },  // US: "Load Game"
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_CONFIRM_ERASE, 0.7f, 1.0f, 0, 2, g_yesNoItems },  // US: "Do you want to erase this game?"
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_ERASING, 0.7f, 1.0f, 1, 0, 0 },  // US: "Erasing...  Please do not turn off your syste..."
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_AUTOSAVE_NOTICE, 0.7f, 1.0f, 1, 1, g_messagePageItems },  // US: "When the following icon appears, your progres..."
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_CARD_REMOVED, 0.7f, 1.0f, 1, 1, g_messagePageItems },  // US: "The Memory Card (PS2) in Memory Card Slot 1 w..."
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_DISC_REMOVED, 0.8f, 1.0f, 1, 0, 0 },  // US: "The disc was removed  Please insert the Sly C..."
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_OPTIONS, 1.0f, 1.0f, 1, 9, g_optionsMenuItems },  // US: "Options"
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_SCREEN_POSITION, 0.8f, 1.0f, 1, 0, 0 },  // US: "&2T&. : Cancel &2+&. : Move &2X&. : Accept"
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_RACE_TRY_AGAIN, 1.0f, 1.0f, 0, 2, g_yesNoItems },  // US: "Try again?"
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_MINIGAME_TRY_AGAIN, 1.0f, 1.0f, 0, 2, g_yesNoItems },  // US: "Try again?"
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_SPRINT_BEATEN, 0.8f, 1.0f, 0, 1, g_messagePageItems },  // US: "CONGRATULATIONS!  You have beaten the Master..."
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_SPRINT_TIME_EXPIRED, 0.8f, 1.0f, 0, 2, g_yesNoItems },  // US: "TIME EXPIRED  Would you like to retry the Mas..."
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_SPRINT_NEW_BEST, 0.8f, 1.0f, 0, 2, g_yesNoItems },  // US: "CONGRATULATIONS!  You beat your best Master T..."
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_SPRINT_NOT_BEST, 0.8f, 1.0f, 0, 2, g_yesNoItems },  // US: "You didn't beat your best Master Thief Sprint..."
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_CONTROLS, 1.0f, 0.8f, 1, 4, g_controlsMenuItems },  // US: "Controls"
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_INSERT_CARD_WITH_SAVE, 1.0f, 1.0f, 1, 1, g_messagePageItems },  // US: "Please insert a Memory Card (PS2) in Memory C..."
    { PAL_TEXT_PAGE_TITLES + PAUSE_MENU_PAGE_LANGUAGE, 1.0f, 1.0f, 1, 8, D_eu_0026B510 },
    { PAL_TEXT_BOOT_SWAP_WARNING, 1.0f, 1.0f, 1, 1, g_messagePageItems },
};
// PAL only, after the pages where US has its labels' pointers: by pause menu choice, how many text
// ids it has and the ids. 0 ids: a save slot's summary; 1: that text; 2: one of the two, by a
// setting. PAL's GetMenuChoiceLabel (0x194190) and BuildPauseMenuPage (0x1943D8) read it.
struct MenuChoiceTexts {
    s32 count;
    s32 textIds[2];
};
MenuChoiceTexts g_choiceTextIds[34] = {
    { 1, { 0x75, 0x0 } },  // US: Yes
    { 1, { 0x76, 0x0 } },  // US: No
    { 1, { 0x77, 0x0 } },  // US: Continue
    { 1, { 0x78, 0x0 } },  // US: Return to Game
    { 1, { 0x79, 0x0 } },  // US: View Map
    { 1, { 0x7A, 0x0 } },  // US: Options...
    { 1, { 0x7B, 0x0 } },  // US: New Game...
    { 1, { 0x7C, 0x0 } },  // US: Load Game...
    { 1, { 0x7D, 0x0 } },  // US: Save Game...
    { 2, { 0x88, 0x89 } },  // US: Quit Game / Save and Quit
    { 0, { 0x0, 0x0 } },  // US: save slot 0: its summary
    { 0, { 0x0, 0x0 } },  // US: save slot 1
    { 0, { 0x0, 0x0 } },  // US: save slot 2
    { 2, { 0x8A, 0x8B } },  // US: Vibrations: On / Off
    { 1, { 0x7E, 0x0 } },  // US: Center Screen...
    { 2, { 0x8C, 0x8D } },  // US: Music: On / Off
    { 2, { 0x8E, 0x8F } },  // US: Speakers: Stereo / Mono
    { 1, { 0x7F, 0x0 } },  // US: Back
    { 1, { 0x80, 0x0 } },  // US: Restart Race
    { 1, { 0x81, 0x0 } },  // US: Restart Sprint
    { 1, { 0x82, 0x0 } },  // US: Restart Level
    { 1, { 0x83, 0x0 } },  // US: Exit Level
    { 1, { 0x84, 0x0 } },  // US: Exit to Hideout
    { 1, { 0x85, 0x0 } },  // US: Controls...
    { 2, { 0x90, 0x91 } },  // US: Binoc-u-com: look up or down
    { 2, { 0x92, 0x93 } },  // US: Turrets: aim up or down
    { 2, { 0x94, 0x95 } },  // US: Jet Pack: fly up or down
    // The languages, by PalLanguageId: each one's own name
    { 1, { PAL_TEXT_LANGUAGE_NAMES + PAL_LANGUAGE_ID_ENGLISH, 0x0 } },  // English
    { 1, { PAL_TEXT_LANGUAGE_NAMES + PAL_LANGUAGE_ID_FRENCH, 0x0 } },  // French
    { 1, { PAL_TEXT_LANGUAGE_NAMES + PAL_LANGUAGE_ID_ITALIAN, 0x0 } },  // Italian
    { 1, { PAL_TEXT_LANGUAGE_NAMES + PAL_LANGUAGE_ID_GERMAN, 0x0 } },  // German
    { 1, { PAL_TEXT_LANGUAGE_NAMES + PAL_LANGUAGE_ID_SPANISH, 0x0 } },  // Spanish
    { 1, { PAL_TEXT_LANGUAGE_NAMES + PAL_LANGUAGE_ID_JAPANESE, 0x0 } },  // Japanese, named in English; not offered
    { 1, { PAL_TEXT_LANGUAGE_NAMES + PAL_LANGUAGE_ID_KOREAN, 0x0 } },  // Korean, named in English; not offered
};
#else
MenuPage g_pauseMenuPages[33] = {
    { "Paused", 1.0f, 1.0f, 1, 8, g_pauseMenuItems },
    { "Game Over. Try again?", 1.0f, 1.0f, 0, 2, g_yesNoItems },
    { "Really Quit?", 1.0f, 1.0f, 0, 2, g_yesNoItems },
    { "There is no Memory Card (PS2) inserted in\nMemory Card Slot 1\n\nSly Cooper requires 49 KB of free space\n\nPlease insert a Memory Card (PS2) containing sufficient space or you will not be able to save your progress\n", 0.7f, 1.0f, 1, 1, g_messagePageItems },
    { "The Memory Card (PS2) in Memory Card Slot 1 is unformatted\n\nIf you do not format it then you will not be able to save your progress\n\nDo you want to format?", 0.7f, 1.0f, 0, 2, g_yesNoItems },
    { "\nFormatting the Memory Card (PS2) in Memory Card Slot 1\n\nPlease do not turn off your system or remove the Memory Card (PS2)\n", 0.7f, 1.0f, 1, 0, 0 },
    { "An error occurred while formatting the Memory Card (PS2) in Memory Card Slot 1\n\nYou will not be able to save your progress\n", 0.7f, 1.0f, 1, 1, g_messagePageItems },
    { "No Sly Cooper Save File on the Memory Card (PS2) inserted in Memory Card Slot 1\n\nSly Cooper requires 49 KB of free space\n\nIf you do not create a Sly Cooper Save File then you will not be able to save your progress\n\nDo you want to create a Sly Cooper Save File?", 0.7f, 1.0f, 0, 2, g_yesNoItems },
    { "\nCreating the Sly Cooper Save File on the Memory Card (PS2) in Memory Card Slot 1\n\nPlease do not turn off your system or remove the Memory Card (PS2)\n", 0.7f, 1.0f, 1, 0, 0 },
    { "An error occurred while creating the Sly Cooper Save File on the Memory Card (PS2) in Memory Card Slot 1\n\nYour progress is not being saved\n", 0.7f, 1.0f, 1, 1, g_messagePageItems },
    { "The Memory Card (PS2) inserted in Memory Card Slot 1 does not have enough free space to create a Sly Cooper Save File\n\nSly Cooper requires 49 KB of free space\n\nPlease insert a Memory Card (PS2) containing sufficient space or you will not be able to save your progress\n", 0.7f, 1.0f, 1, 1, g_messagePageItems },
    { "Save Game", 1.0f, 0.7f, 1, 4, g_cardSlotItems },
    { "\nSaving...\n\nPlease do not turn off your system or remove the Memory Card (PS2)\n", 0.7f, 1.0f, 1, 0, 0 },
    { "Game Saved", 1.0f, 1.0f, 1, 1, g_messagePageItems },
    { "Do you want to overwrite this game?", 0.7f, 1.0f, 0, 2, g_yesNoItems },
    { "An error occurred while writing to the Sly Cooper Save File on the Memory Card (PS2) in Memory Card Slot 1\n\nYour progress is not being saved\n", 0.7f, 1.0f, 1, 1, g_messagePageItems },
    { "New Game", 1.0f, 0.7f, 1, 4, g_cardSlotItems },
    { "Load Game", 1.0f, 0.7f, 1, 4, g_cardSlotItems },
    { "Do you want to erase this game?", 0.7f, 1.0f, 0, 2, g_yesNoItems },
    { "\nErasing...\n\nPlease do not turn off your system or remove the Memory Card (PS2)\n", 0.7f, 1.0f, 1, 0, 0 },
    { "When the following icon appears,\nyour progress is being saved\n\n^15&2a&.^.\n\nWhile this icon is on screen, please\ndo not turn off your system or remove\nthe Memory Card (PS2)\n", 0.7f, 1.0f, 1, 1, g_messagePageItems },
    { "The Memory Card (PS2) in Memory Card Slot 1 was removed\n\nAuto-save has been disabled\n\nUse the save game option to manually save your game and re-enable auto-save\n", 0.7f, 1.0f, 1, 1, g_messagePageItems },
    { "The disc was removed\n\nPlease insert the Sly Cooper disc to continue playing", 0.8f, 1.0f, 1, 0, 0 },
    { "Options", 1.0f, 1.0f, 1, 9, g_optionsMenuItems },
    { "&2T&. : Cancel\n&2+&. : Move\n&2X&. : Accept", 0.8f, 1.0f, 1, 0, 0 },
    { "Try again?", 1.0f, 1.0f, 0, 2, g_yesNoItems },
    { "Try again?", 1.0f, 1.0f, 0, 2, g_yesNoItems },
    { "CONGRATULATIONS!\n\nYou have beaten the\nMaster Thief Sprint!\n\nReturn to this level at any time\nto hear the Bonus Commentary!", 0.8f, 1.0f, 0, 1, g_messagePageItems },
    { "TIME EXPIRED\n\nWould you like to retry\nthe Master Thief Sprint?\n\n", 0.8f, 1.0f, 0, 2, g_yesNoItems },
    { "CONGRATULATIONS!\n\nYou beat your best\nMaster Thief Sprint time!\n\nTry Again?", 0.8f, 1.0f, 0, 2, g_yesNoItems },
    { "You didn't beat your best\nMaster Thief Sprint time\n\nTry again?", 0.8f, 1.0f, 0, 2, g_yesNoItems },
    { "Controls", 1.0f, 0.8f, 1, 4, g_controlsMenuItems },
    { "\nPlease insert a Memory Card (PS2) in Memory Card Slot 1 that contains a Sly Cooper Save File\n", 1.0f, 1.0f, 1, 1, g_messagePageItems },
};
#endif
#ifndef VERSION_EU
// PAL has none of these: its choices' labels are text ids (g_choiceTextIds, PAL's own after the
// pages) and PAL's BuildPauseMenuPage starts no voice from a key of the file's.
char* g_menuChoiceLabels[28] = {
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
    0,
};
char* g_newGameSlotText = "New Game";
char* g_emptySlotText = "Empty";
char* g_quitChoiceTexts[2] = { "Quit Game", "Save and Quit" };
char* g_vibrationChoiceTexts[2] = { "Vibrations: On", "Vibrations: Off" };
char* g_musicChoiceTexts[2] = { "Music: On", "Music: Off" };
char* g_speakerChoiceTexts[2] = { "Speakers: Stereo", "Speakers: Mono" };
char* g_lookControlChoiceTexts[2] = { "Binoc-u-com: &2(&. Up = Look Down", "Binoc-u-com: &2(&. Up = Look Up" };
char* g_turretControlChoiceTexts[2] = { "Turrets: &2(&. Up = Aim Down", "Turrets: &2(&. Up = Aim Up" };
char* g_jetPackControlChoiceTexts[2] = { "Jet Pack: &2(&. Up = Fly Down", "Jet Pack: &2(&. Up = Fly Up" };
u32 g_pauseStreamKey[8] = { 0x2815A489, 0x4A3840F1, 0xDB146408, 0x9260417F, 0x4CCB23D6, 0x281349F9, 0xDB146685, 0x4A39BF71 };
ChoiceLabels g_choiceTextSets[27] = {
    { 0, 0 },
    { 0, 0 },
    { 0, 0 },
    { 0, 0 },
    { 0, 0 },
    { 0, 0 },
    { 0, 0 },
    { 0, 0 },
    { 0, 0 },
    { 2, g_quitChoiceTexts },
    { 0, 0 },
    { 0, 0 },
    { 0, 0 },
    { 2, g_vibrationChoiceTexts },
    { 0, 0 },
    { 2, g_musicChoiceTexts },
    { 2, g_speakerChoiceTexts },
    { 0, 0 },
    { 0, 0 },
    { 0, 0 },
    { 0, 0 },
    { 0, 0 },
    { 0, 0 },
    { 0, 0 },
    { 2, g_lookControlChoiceTexts },
    { 2, g_turretControlChoiceTexts },
    { 2, g_jetPackControlChoiceTexts },
};
#endif
// The style of the menu's box, which the menu installs as its frame.
BuiltFrameStyle g_pauseMenuBoxStyle(FRAME_LINE_SINGLE, 15, 0.6f);
f32 g_screenAdjustRateX = 5.0f;
ScreenAdjustRate g_screenAdjustRateY = { 2.0f, 0.0f };
s32 g_pauseMenuItems[8] = { 0 };
#ifdef VERSION_EU
// PAL: the options page's items run 10 words, to PAL's next label (0x26B510), where US's run 138.
s32 g_optionsMenuItems[10] = { 0 };
// PAL only: the items of the language page (page 0x21 of g_pauseMenuPages, 8 words to the next
// label): PAL's BuildPauseMenuPage (0x1943D8) writes a choice per language on offer, then Back.
s32 D_eu_0026B510[8] = { 0 };
// PAL only, where US has its label buffers: a 16-bit summary per save slot, 0x200 bytes apart,
// that PAL's GetMenuChoiceLabel (0x194190) fills (FormatGameSummary) and returns.
u16 g_wideSaveSlotLabels[3][0x100] = { 0 };
#else
s32 g_optionsMenuItems[138] = { 0 };
#endif
#ifndef VERSION_EU
// PAL has a 16-bit summary per save slot here (g_wideSaveSlotLabels) and no other label buffer.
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
f32 g_screenAdjustX = 0;
f32 g_screenAdjustY = 0;
f32 g_screenAdjustSavedX = 0;
f32 g_screenAdjustSavedY = 0;

// Sets up the loading bar: its color and the three colors of the part still to load (by how
// long the count has stalled), and an idle state.
LoadProgress* InitLoadProgress(LoadProgress* self, U32P* barColor, U32P* color0, U32P* color1, U32P* color2)
{
    self->barColorWord = *barColor;
    self->color0Word = *color0;
    self->color1Word = *color1;
    self->color2Word = *color2;
    self->active = 0;
    self->stalls = 0;
    self->current = 0;
    self->total = 0;
    self->scale = 0;
    return self;
}

// Clears the loading bar's state; the caller turns it on through `active`.
void BeginLoadProgress(LoadProgress* progress)
{
    progress->active = 0;
    progress->stalls = 0;
    progress->current = 0;
    progress->total = 0;
    progress->scale = 0;
}

// Takes the loader's count of what remains: the first value fixes the bar's scale (and resets the
// display); a value equal to the last one counts a stall. Redraws the bar while active.
void UpdateLoadProgress(LoadProgress* self, s32 remaining)
{
    if (self->active != 0) {
        if (self->total == 0) {
            // The first count is the whole: the bar is drawn at half the full width per count.
            self->scale = remaining << 1;
            self->total = remaining;
            SendDisplayResetPacket();
        } else if (self->current == remaining) {
            self->stalls++;
        } else {
            self->stalls = 0;
        }
        self->current = remaining;
        DrawLoadProgressBar(self);
    }
}

// Clears the loading bar's state once loading is over.
void EndLoadProgress(LoadProgress* progress)
{
    progress->active = 0;
    progress->stalls = 0;
    progress->current = 0;
    progress->total = 0;
    progress->scale = 0;
}

// Draws the loading bar near the bottom of the screen straight to both frame buffers: the part
// loaded in the bar color, the rest in the color of the current stall count (0, 1, 2 or more).
void DrawLoadProgressBar(LoadProgress* progress)
{
    BarPacket packet;
    s32 barWidth;
    s32 loadedWidth;
    BarColor restColor;

    // The whole bar's width (310 pixels for the first count) and the loaded part's.
    barWidth = (s32)((f32)progress->total * LOAD_BAR_FULL_WIDTH / (f32)progress->scale);
    loadedWidth = (s32)((f32)barWidth * (f32)(progress->total - progress->current) / (f32)progress->total);
    InitGifPacket(&packet.f);
    UsePacketBufferMemory(&packet.f, 0x40, &packet);
    BeginDmaTag(&packet.f);
    // The loaded part, from the left edge.
    WriteColoredSpritePacket(progress->barColor.r, progress->barColor.g, progress->barColor.b, 255, LOAD_BAR_LEFT,
                             LOAD_BAR_TOP, (f32)(loadedWidth + LOAD_BAR_LEFT_PIXEL), LOAD_BAR_TOP + LOAD_BAR_HEIGHT, &packet.f);
    // The part still to load turns from color0 to color1 to color2 while the count stalls.
    if (progress->stalls <= 0) {
        restColor = progress->color0;
    } else if (progress->stalls == 1) {
        restColor = progress->color1;
    } else {
        restColor = progress->color2;
    }
    WriteColoredSpritePacket(restColor.r, restColor.g, restColor.b, 255, (f32)(loadedWidth + LOAD_BAR_LEFT_PIXEL),
                             LOAD_BAR_TOP, (f32)(barWidth + LOAD_BAR_LEFT_PIXEL), LOAD_BAR_TOP + LOAD_BAR_HEIGHT, &packet.f);
    EndGifPacket(&packet.f);
    AddDmaEndTag(&packet.f);
    CloseDmaTag(&packet.f);
    DetachPacketBuffer(&packet.f, 0, 0);
    SendPacketToBothBuffers(&packet);
}

#ifdef VERSION_EU
// PAL orders these two the other way round (0x194120, then 0x194190), and writes each function's
// literals as it compiles it, so each version's run is written in its own order.

// Writes a save slot's summary in PAL as a 16-bit string: completion percent and level name.
// PAL: the line is built as a 16-bit string: the percentage formatted as "%d%% - " on the stack,
// widened into dst, then the translated name of the level key appended; PAL drops the time.
void FormatGameSummary(GameProgress* self, u16* dst)
{
    char pct[16];
    s32 percent = ComputeCompletionPercent(self);
    FormatToString(pct, "%d%% - ", percent);
    CopyStringToWide(dst, (u8*)pct);
    AppendWideString(dst, (u16*)GetLevelName((self->episodeIndex << 8) | self->levelIndex));
}

// The label of a menu choice in PAL: its text id, or one of two by the setting it shows, from
// the language's text table; a save slot's choice gets its summary (or "New Game"/"Empty").
// PAL: the text lookup grew a switch: each row of g_choiceTextIds holds a count and two text
// ids, and a count of 2 picks one by the setting the choice shows before the id is turned into
// text.
void* GetMenuChoiceLabel(s32 page, s32 choice)
{
    s32 textId = -1;
    MenuChoiceTexts* texts;
    void* label = 0;
    texts = &g_choiceTextIds[choice];

    switch (texts->count) {
    case 1:
        textId = texts->textIds[0];
        break;
    case 2:
        switch (choice) {
        case PAUSE_MENU_CHOICE_QUIT:
            textId = g_memoryCard.saveSlot != 0 ? texts->textIds[1] : texts->textIds[0];
            break;
        case PAUSE_MENU_CHOICE_VIBRATION:
            textId = texts->textIds[IsPadPatternEnabled(g_saveData) == 0];
            break;
        case PAUSE_MENU_CHOICE_MUSIC:
            textId = texts->textIds[(g_saveData->optionBits & GAME_OPTION_MUSIC_OFF) != 0];
            break;
        case PAUSE_MENU_CHOICE_SPEAKERS:
            textId = texts->textIds[(g_saveData->optionBits & GAME_OPTION_SPEAKERS_MONO) != 0];
            break;
        case PAUSE_MENU_CHOICE_LOOK_CONTROL:
            textId = texts->textIds[(g_saveData->optionBits & GAME_OPTION_INVERT_LOOK) != 0];
            break;
        case PAUSE_MENU_CHOICE_TURRET_CONTROL:
            textId = texts->textIds[(g_saveData->optionBits & GAME_OPTION_INVERT_TURRET) != 0];
            break;
        case PAUSE_MENU_CHOICE_JET_PACK_CONTROL:
            textId = texts->textIds[(g_saveData->optionBits & GAME_OPTION_INVERT_JET_PACK) != 0];
            break;
        }
        break;
    // A save slot: its summary when used; when free "New Game" on the new and load pages
    // (PAL text ids PAL_TEXT_NEW_GAME_SLOT, PAL_TEXT_EMPTY_SLOT), "Empty" elsewhere.
    case 0: {
        s32 slotIndex = choice - PAUSE_MENU_CHOICE_SAVE_SLOT_0;
        CardSlot* slot = &g_memoryCard.slots[slotIndex];
        if (slot->data.totalTime != 0.0f) {
            label = g_wideSaveSlotLabels[slotIndex];
            FormatGameSummary(&slot->data, (u16*)label);
        } else {
            textId = PAL_TEXT_EMPTY_SLOT;
            if (page <= PAUSE_MENU_PAGE_LOAD_GAME) {
                if (page >= PAUSE_MENU_PAGE_NEW_GAME) {
                    textId = PAL_TEXT_NEW_GAME_SLOT;
                }
            }
        }
        break;
    }
    }
    if (textId != -1) {
        label = (void*)GetTextTableEntry(textId);
    }
    return label;
}
#else
// The label of a menu choice (g_menuChoiceLabels), by its index.
char* GetMenuChoiceLabel(s32 index)
{
    return g_menuChoiceLabels[index];
}

// Writes a save slot's summary into dst: completion percent, the level's name and the play time
// as hours:minutes (at least one minute).
void FormatGameSummary(GameProgress* self, char* dst)
{
    s32 percent = ComputeCompletionPercent(self);
    void* levelName = GetLevelName(LEVEL_KEY(self->episodeIndex, self->levelIndex));
    s32 minutes = (s32)(self->totalTime * (1.0f / 60.0f)); // the time is in seconds
    s32 shownMinutes = minutes > 0 ? minutes : 1;
    FormatToString(dst, "%d%% - %s - %d:%02d", percent, levelName, shownMinutes / 60, shownMinutes % 60);
}
#endif

// The walker of the race's state graph (id RACE_GRAPH_ID), or 0 outside a race level.
StateWalker* FindRaceStateWalker(void)
{
    StateGraph* graph = (StateGraph*)FindFirstObjectById(g_currentWorld, OBJECT_SEARCH_WORLD, RACE_GRAPH_ID, 0);
    return graph != 0 ? (StateWalker*)graph->walkers.head : 0;
}

// The label of a two-state choice: its second text when the setting is on, else its first.
#define CHOOSE_LABEL(labels, second) (*((second) ? (labels) + 1 : (labels)))

// Builds the page on view (from SetPauseMenuLayerPage and SetPauseMenuMode): the items of the
// main and options pages as the game's state allows, the labels that depend on the state, the row
// first highlighted, and the box's size.
#ifdef VERSION_EU
// PAL: titles and labels as text ids (rows of g_choiceTextIds by item), a language page
// (PAUSE_MENU_PAGE_LANGUAGE) listing the languages offered, the cursor of that page on the
// language being played, no labels written ahead and no sound for the autosave notice, and the
// title measured into the element's line record.
void BuildPauseMenuPage(PauseMenu* self)
{
    s32 page = self->page;
    MenuPage* row = &g_pauseMenuPages[page];
    // The main and options pages hold only the choices the current game allows, as in US.
    switch (page) {
    case PAUSE_MENU_PAGE_PAUSED:
        row->count = 0;
        for (u32 i = 0; i < ARRAY_COUNT(g_pauseMenuCandidates); i++) {
            s32 choice = g_pauseMenuCandidates[i];
            s32 show = 1;
            switch (choice) {
            case PAUSE_MENU_CHOICE_VIEW_MAP:
                if (g_currentWarpPage == 0) {
                    show = 0;
                }
                break;
            case PAUSE_MENU_CHOICE_OPTIONS:
                show = 1;
                break;
            case PAUSE_MENU_CHOICE_RESTART_RACE: {
                s32 levelKey = LEVEL_KEY(g_saveData->episodeIndex, g_saveData->levelIndex);
                if (levelKey != LEVEL_KEY_RACE_A && levelKey != LEVEL_KEY_RACE_B) {
                    show = 0;
                    break;
                }
                show = 0;
                StateWalker* walker = FindRaceStateWalker();
                if (walker != 0) {
                    s32 raceState;
                    GetStateWalkerCurrentKey(walker, &raceState);
                    if (raceState < RACE_KEY_LOST) {
                        show = raceState >= RACE_KEY_RACING;
                    }
                }
                break;
            }
            case PAUSE_MENU_CHOICE_RESTART_SPRINT:
                show = g_sprintCaptionState == SPRINT_CAPTION_STATE_RUNNING;
                break;
            case PAUSE_MENU_CHOICE_RESTART_LEVEL: {
                s32 levelKey = LEVEL_KEY(g_saveData->episodeIndex, g_saveData->levelIndex);
                show = 0;
                if (levelKey == LEVEL_KEY_PIRANHA_LAKE || levelKey == LEVEL_KEY_DOWN_HOME_COOKING || levelKey == LEVEL_KEY_BURNING_RUBBER) {
                    show = 1;
                }
                break;
            }
            case PAUSE_MENU_CHOICE_EXIT_LEVEL:
                if (g_saveData->episodeIndex == 0) {
                    show = 0;
                } else if (g_saveData->episodeIndex == 5 || g_saveData->levelIndex == 1 ||
                           (g_saveData->levelIndex == 0 && (g_currentEpisode->levels[1].flags & LEVEL_FLAG_VISITED) == 0)) {
                    choice = PAUSE_MENU_CHOICE_EXIT_TO_HIDEOUT;
                }
                break;
            }
            if (show != 0) {
                row->items[row->count++] = choice;
            }
        }
        break;
    case PAUSE_MENU_PAGE_OPTIONS:
        row->count = 0;
        for (u32 i = 0; i < ARRAY_COUNT(g_optionsMenuCandidates) - 1; i++) {
            s32 choice = g_optionsMenuCandidates[i];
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
                row->items[row->count++] = choice;
            }
        }
        break;
    // The language page: one choice per language on offer (PAL's choices after US's), then "Back".
    case PAUSE_MENU_PAGE_LANGUAGE:
        row->count = 0;
        for (s32 i = 0; i < g_languageCount; i++) {
            row->items[row->count++] = g_languageIds[i] + PAUSE_MENU_CHOICE_COUNT;
        }
        row->items[row->count++] = PAUSE_MENU_CHOICE_BACK;
        break;
    }
    // The row first highlighted: the first free slot for a new game, the slot in use for save and
    // load, "No" on the yes/no questions, the current language on the language page.
    self->cursor = 0;
    switch (page) {
    case PAUSE_MENU_PAGE_NEW_GAME:
        for (self->cursor = 0; self->cursor < (s32)ARRAY_COUNT(g_memoryCard.slots) && ((CardSlot*)g_memoryCard.slots)[self->cursor].data.totalTime != 0.0f;
             self->cursor++) {
        }
        break;
    case PAUSE_MENU_PAGE_SAVE_GAME:
    case PAUSE_MENU_PAGE_LOAD_GAME:
        if (g_memoryCard.saveSlot != 0) {
            self->cursor = g_memoryCard.saveSlot - g_memoryCard.slots;
        }
        break;
    case PAUSE_MENU_PAGE_CONFIRM_QUIT:
    case PAUSE_MENU_PAGE_CARD_UNFORMATTED:
    case PAUSE_MENU_PAGE_NO_SAVE_FILE:
    case PAUSE_MENU_PAGE_CONFIRM_OVERWRITE:
    case PAUSE_MENU_PAGE_CONFIRM_ERASE:
        self->cursor = PAUSE_MENU_CHOICE_NO;
        break;
    case PAUSE_MENU_PAGE_LANGUAGE:
        self->cursor = g_languageIndex;
        break;
    }
    // Size the box: the title wrapped into the element's lines over the item rows, as wide as the
    // widest label or the row of labels with their gaps.
    f32 width = 0.0f;
    f32 itemsWidth = 0.0f;
    f32 height = 0.0f;
    if (row->title != -1) {
        PushFontScale(self->font, row->titleScale, row->titleScale);
        PalTextReader reader(row->title, self->font, 0);
        BreakTextIntoLines(&reader, &self->lines, 500.0f);
        PopFontScale(self->font);
        height = self->lines.height;
        width = self->lines.width >? width;
    }
    PushFontScale(self->font, row->itemScale, row->itemScale);
    if (row->vertical != 0) {
        height += (f32)self->font->height * self->font->sy * (f32)row->count;
    } else {
        height += (f32)self->font->height * self->font->sy;
    }
    for (s32 i = 0; i < row->count && row->items[i] != -1; i++) {
        MenuChoiceTexts* texts = &g_choiceTextIds[row->items[i]];
        f32 labelWidth = 0.0f;
        if (texts->count != 0) {
            for (s32 j = 0; j < texts->count; j++) {
                PalTextReader reader(texts->textIds[j], self->font, 0);
                labelWidth = SumTextWidth(&reader) >? labelWidth;
            }
        } else {
            PalTextReader reader((u16*)GetMenuChoiceLabel(page, row->items[i]), self->font, 0);
            labelWidth = SumTextWidth(&reader);
        }
        if (row->vertical != 0) {
            itemsWidth = itemsWidth >? labelWidth;
        } else {
            if (i != 0) {
                itemsWidth += (f32)self->font->advance * self->font->sx * 2.0f;
            }
            itemsWidth += labelWidth;
        }
    }
    PopFontScale(self->font);
    width = itemsWidth >? width;
    SetScreenElementSize(self, width + 10.0f, height);
}
#else
void BuildPauseMenuPage(PauseMenu* self)
{
    s32 page = self->page;
    MenuPage* row = &g_pauseMenuPages[page];
    // The main and options pages hold only the choices the current game allows.
    switch (page) {
    case PAUSE_MENU_PAGE_PAUSED:
        row->count = 0;
        for (u32 i = 0; i < ARRAY_COUNT(g_pauseMenuCandidates); i++) {
            s32 choice = g_pauseMenuCandidates[i];
            s32 show = 1;
            switch (choice) {
            // View Map: only once a map page exists.
            case PAUSE_MENU_CHOICE_VIEW_MAP:
                if (g_currentWarpPage == 0) {
                    show = 0;
                }
                break;
            case PAUSE_MENU_CHOICE_OPTIONS: // always shown
                show = 1;
                break;
            // Restart Race: in the two race levels while the player is still racing.
            case PAUSE_MENU_CHOICE_RESTART_RACE: {
                s32 levelKey = LEVEL_KEY(g_saveData->episodeIndex, g_saveData->levelIndex);
                if (levelKey != LEVEL_KEY_RACE_A && levelKey != LEVEL_KEY_RACE_B) {
                    show = 0;
                    break;
                }
                show = 0;
                StateWalker* walker = FindRaceStateWalker();
                if (walker != 0) {
                    s32 raceState;
                    GetStateWalkerCurrentKey(walker, &raceState);
                    if (raceState < RACE_KEY_LOST) {
                        show = raceState >= RACE_KEY_RACING;
                    }
                }
                break;
            }
            // Restart Sprint: while a Master Thief Sprint runs.
            case PAUSE_MENU_CHOICE_RESTART_SPRINT:
                show = g_sprintCaptionState == SPRINT_CAPTION_STATE_RUNNING;
                break;
            // Restart Level: in Piranha Lake, Down Home Cooking and Burning Rubber only.
            case PAUSE_MENU_CHOICE_RESTART_LEVEL: {
                s32 levelKey = LEVEL_KEY(g_saveData->episodeIndex, g_saveData->levelIndex);
                show = 0;
                if (levelKey == LEVEL_KEY_PIRANHA_LAKE || levelKey == LEVEL_KEY_DOWN_HOME_COOKING || levelKey == LEVEL_KEY_BURNING_RUBBER) {
                    show = 1;
                }
                break;
            }
            // Exit Level: never in the hideout; "Exit to Hideout" where leaving goes there (the
            // last episode, a level 1, or a level 0 while its episode's level 1 is unvisited).
            case PAUSE_MENU_CHOICE_EXIT_LEVEL:
                if (g_saveData->episodeIndex == 0) {
                    show = 0;
                } else if (g_saveData->episodeIndex == 5 || g_saveData->levelIndex == 1 ||
                           (g_saveData->levelIndex == 0 && (g_currentEpisode->levels[1].flags & LEVEL_FLAG_VISITED) == 0)) {
                    choice = PAUSE_MENU_CHOICE_EXIT_TO_HIDEOUT;
                }
                break;
            }
            if (show != 0) {
                row->items[row->count++] = choice;
            }
        }
        break;
    case PAUSE_MENU_PAGE_OPTIONS:
        row->count = 0;
        // The candidates but the table's last (zero) word.
        for (u32 i = 0; i < ARRAY_COUNT(g_optionsMenuCandidates) - 1; i++) {
            s32 choice = g_optionsMenuCandidates[i];
            s32 show = 1;
            // New Game only from the title screen, Save Game elsewhere.
            switch (choice) {
            case PAUSE_MENU_CHOICE_NEW_GAME:
                show = g_elementStack.resumeState == ELEMENT_STACK_TITLE;
                break;
            case PAUSE_MENU_CHOICE_LOAD_GAME: // always shown
                break;
            case PAUSE_MENU_CHOICE_SAVE_GAME:
                show = g_elementStack.resumeState != ELEMENT_STACK_TITLE;
                break;
            }
            if (show != 0) {
                row->items[row->count++] = choice;
            }
        }
        break;
    }
    // Refresh the labels that depend on the state: quit, vibration, music, speakers, the three
    // control inversions, and the three save slots' summaries ("New Game" or "Empty" when free).
    for (s32 choice = 0; choice < PAUSE_MENU_CHOICE_COUNT; choice++) {
        char* label = g_menuChoiceLabels[choice];
        ChoiceLabels* texts = &g_choiceTextSets[choice];
        switch (choice) {
        case PAUSE_MENU_CHOICE_QUIT:
            if (g_memoryCard.saveSlot != 0) {
                CopyString(label, texts->labels[1]);
            } else {
                CopyString(label, texts->labels[0]);
            }
            break;
        // The two-state choices show the text of their setting.
        case PAUSE_MENU_CHOICE_VIBRATION: {
            char** labels = texts->labels;
            CopyString(label, CHOOSE_LABEL(labels, !IsPadPatternEnabled(g_saveData)));
            break;
        }
        case PAUSE_MENU_CHOICE_MUSIC: {
            char** labels = texts->labels;
            CopyString(label, CHOOSE_LABEL(labels, g_saveData->optionFlags & GAME_OPTION_MUSIC_OFF));
            break;
        }
        case PAUSE_MENU_CHOICE_SPEAKERS: {
            char** labels = texts->labels;
            CopyString(label, CHOOSE_LABEL(labels, g_saveData->optionFlags & GAME_OPTION_SPEAKERS_MONO));
            break;
        }
        case PAUSE_MENU_CHOICE_LOOK_CONTROL: {
            char** labels = texts->labels;
            CopyString(label, CHOOSE_LABEL(labels, g_saveData->optionFlags & GAME_OPTION_INVERT_LOOK));
            break;
        }
        case PAUSE_MENU_CHOICE_TURRET_CONTROL: {
            char** labels = texts->labels;
            CopyString(label, CHOOSE_LABEL(labels, g_saveData->optionFlags & GAME_OPTION_INVERT_TURRET));
            break;
        }
        case PAUSE_MENU_CHOICE_JET_PACK_CONTROL: {
            char** labels = texts->labels;
            CopyString(label, CHOOSE_LABEL(labels, g_saveData->optionFlags & GAME_OPTION_INVERT_JET_PACK));
            break;
        }
        case PAUSE_MENU_CHOICE_SAVE_SLOT_0:
        case PAUSE_MENU_CHOICE_SAVE_SLOT_1:
        case PAUSE_MENU_CHOICE_SAVE_SLOT_2: {
            s32 slotIndex = choice - PAUSE_MENU_CHOICE_SAVE_SLOT_0;
            CardSlot* slot = &g_memoryCard.slots[slotIndex];
            if (slot->data.totalTime != 0.0f) {
                FormatGameSummary(&slot->data, label);
            } else {
                // "New Game" on the new and load pages, "Empty" elsewhere.
                if (page <= PAUSE_MENU_PAGE_LOAD_GAME) {
                    if (page >= PAUSE_MENU_PAGE_NEW_GAME) {
                        FormatToString(label, g_newGameSlotText);
                        break;
                    }
                }
                FormatToString(label, g_emptySlotText);
            }
            break;
        }
        }
    }
    // The row first highlighted: the first free slot for a new game, the slot in use for save and
    // load, "No" on the yes/no questions; the autosave notice plays its voice line.
    switch (page) {
    case PAUSE_MENU_PAGE_NEW_GAME:
        // The first empty slot.
        for (self->cursor = 0; self->cursor < (s32)ARRAY_COUNT(g_memoryCard.slots) && ((CardSlot*)g_memoryCard.slots)[self->cursor].data.totalTime != 0.0f;
             self->cursor++) {
        }
        break;
    case PAUSE_MENU_PAGE_SAVE_GAME:
    case PAUSE_MENU_PAGE_LOAD_GAME:
        if (g_memoryCard.saveSlot != 0) {
            self->cursor = g_memoryCard.saveSlot - g_memoryCard.slots;
            break;
        }
        self->cursor = 0;
        break;
    case PAUSE_MENU_PAGE_AUTOSAVE_NOTICE:
        if (HasStreamVoice() == 0) {
            StartStreamVoice((KeyRecord*)g_pauseStreamKey);
            self->sound = HasStreamVoice();
        }
        break;
    case PAUSE_MENU_PAGE_CONFIRM_QUIT:
    case PAUSE_MENU_PAGE_CARD_UNFORMATTED:
    case PAUSE_MENU_PAGE_NO_SAVE_FILE:
    case PAUSE_MENU_PAGE_CONFIRM_OVERWRITE:
    case PAUSE_MENU_PAGE_CONFIRM_ERASE:
        self->cursor = PAUSE_MENU_CHOICE_NO;
        break;
    default:
        self->cursor = 0;
        break;
    }
    // Size the box: the title's measured text over the item rows (one row, or one per item when
    // the page is vertical), as wide as the widest label or the row of labels with their gaps.
    f32 width = 0.0f;
    f32 itemsWidth = 0.0f;
    f32 height = 0.0f;
    if (row->title != 0) {
        PushFontScale(self->font, row->titleScale, row->titleScale);
        TextReader reader(row->title, self->font);
        f32 titleWidth, titleHeight;
        MeasureText(&reader, 500.0f, &titleWidth, &titleHeight);
        PopFontScale(self->font);
        height = titleHeight;
        width = titleWidth >? width;
    }
    PushFontScale(self->font, row->itemScale, row->itemScale);
    if (row->vertical != 0) {
        height += (f32)self->font->height * self->font->sy * (f32)row->count;
    } else {
        height += (f32)self->font->height * self->font->sy;
    }
    for (s32 i = 0; i < row->count && row->items[i] != -1; i++) {
        ChoiceLabels* texts = &g_choiceTextSets[row->items[i]];
        f32 labelWidth = 0.0f;
        if (texts->count != 0) {
            // A two-state choice is as wide as its wider text.
            for (s32 j = 0; j < texts->count; j++) {
                TextReader reader(texts->labels[j], self->font);
                labelWidth = SumTextWidth(&reader) >? labelWidth;
            }
        } else {
            TextReader reader(GetMenuChoiceLabel(row->items[i]), self->font);
            labelWidth = SumTextWidth(&reader);
        }
        if (row->vertical != 0) {
            itemsWidth = itemsWidth >? labelWidth;
        } else {
            // Side by side, two character widths apart.
            if (i != 0) {
                itemsWidth += (f32)self->font->advance * self->font->sx * 2.0f;
            }
            itemsWidth += labelWidth;
        }
    }
    PopFontScale(self->font);
    width = itemsWidth >? width;
    SetScreenElementSize(self, width + 10.0f, height);
}
#endif

// Slot 1 of the pause menu's methods (g_pauseMenuElement): installs the menu's box style when its
// font is loaded and starts with no page and no layer asking for one.
void InitPauseMenu(PauseMenu* self)
{
    SetupScreenElementText(self);
    if (IsFontLoaded(PAUSE_MENU_FONT_ID)) {
        self->frame = &g_pauseMenuBoxStyle;
        self->frame->font = GetFontById(PAUSE_MENU_FONT_ID);
    }
    self->page = PAUSE_MENU_PAGE_NONE;
    self->savePage = PAUSE_MENU_PAGE_NONE;
    for (u32 layer = 0; layer < PAUSE_MENU_LAYER_COUNT; layer++) {
        self->want[layer] = PAUSE_MENU_PAGE_NONE;
    }
    self->fade = 1.0f;
}

// Handles leaving page `from` for page `to` (PAUSE_MENU_PAGE_NONE when the menu opens or
// closes): stops the page's voice line, hides the button hint that the save, new and load pages
// show, sets the hint up for them, saves the screen's position for the screen-position page, and
// hides the counter captions when the menu closes.
void ChangePauseMenuPage(PauseMenu* self, s32 from, s32 to)
{
    if (from == to) {
        return;
    }
    if (self->sound != 0) {
        StopStreamVoice();
        self->sound = 0;
    }
    // Leaving the save, new or load page.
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
    // PAL starts the autosave notice's voice line here, from loaded key record 6.
    case PAUSE_MENU_PAGE_AUTOSAVE_NOTICE:
        if (HasStreamVoice() != 0) {
            return;
        }
        StartStreamVoice((KeyRecord*)(GetLoadedKeyRecord(PAL_AUTOSAVE_VOICE_RECORD)));
        self->sound = HasStreamVoice();
        break;
#endif
    case PAUSE_MENU_PAGE_SCREEN_POSITION: {
        // The picture's position now (DISPLAY's DX and DY), to move from and to go back to.
        g_screenAdjustX = g_screenAdjustSavedX = (f32)g_displayRegisters.displayRegA.x;
        g_screenAdjustY = g_screenAdjustSavedY = (f32)g_displayRegisters.displayRegA.y;
        break;
    }
    case PAUSE_MENU_PAGE_NONE:
        g_livesCaption.vt->hide(&g_livesCaption);
        g_clueBottleCaption.vt->hide(&g_clueBottleCaption);
        g_keyCountCaption.vt->hide(&g_keyCountCaption);
        g_coinCountCaption.vt->hide(&g_coinCountCaption);
        g_completionPercentCaption.vt->hide(&g_completionPercentCaption);
        break;
    }
}

// Slot 3 (setTopOfStack): opening (1) slows the game to a pause, or stops it at once in A Deadly
// Dance (whose level music pauses too), during a step sequence or when not playing, and shows the
// menu; closing (0) resumes play, eased back in from the main page, and hides it.
void SetPauseMenuOpen(PauseMenu* self, s32 open)
{
    if (self->open == open) return;
    if (open != 0) {
        s32 levelKey = LEVEL_KEY(g_saveData->episodeIndex, g_saveData->levelIndex);
        if (levelKey == LEVEL_KEY_DEADLY_DANCE) {
            PauseLevelMusic();
            SetElementStackState(&g_elementStack, ELEMENT_STACK_PAUSED);
        } else if (g_activeStepSequence != 0) {
            SetElementStackState(&g_elementStack, ELEMENT_STACK_PAUSED);
        } else {
            if (g_elementStack.state == ELEMENT_STACK_PLAY) {
                SetElementStackState(&g_elementStack, ELEMENT_STACK_PAUSING);
            } else {
                SetElementStackState(&g_elementStack, ELEMENT_STACK_PAUSED);
            }
        }
        ChangePauseMenuPage(self, PAUSE_MENU_PAGE_NONE, self->page);
        self->vt->show(self);
        SetPadSelectFlags(PAD_SELECT_MENU);
        ResetPadStepRepeat(&g_padRecord);
    } else {
        s32 levelKey = LEVEL_KEY(g_saveData->episodeIndex, g_saveData->levelIndex);
        if (levelKey == LEVEL_KEY_DEADLY_DANCE) {
            ResumeLevelMusic();
            SetElementStackState(&g_elementStack, ELEMENT_STACK_PLAY);
        } else if (g_activeStepSequence != 0) {
            SetElementStackState(&g_elementStack, ELEMENT_STACK_PLAY);
        } else if (self->page != PAUSE_MENU_PAGE_PAUSED) {
            SetElementStackState(&g_elementStack, ELEMENT_STACK_PLAY);
        } else {
            SetElementStackState(&g_elementStack, ELEMENT_STACK_UNPAUSING);
        }
        ChangePauseMenuPage(self, self->page, PAUSE_MENU_PAGE_NONE);
        self->vt->hide(self);
        ClearPadSelectFlags(PAD_SELECT_MENU);
    }
    self->open = open;
}

// Leaves the level from the pause menu (Restart and Exit choices), in a fade style: restart
// reloads the level just played (showing the lives counter); otherwise BeginLevelExit takes the
// player out. In LEVEL_KEY_CHEST_HUNT, leaving hands over to its chest hunt manager instead.
void ExitLevelFromPauseMenu(PauseMenu* self, s32 restart, s32 fadeStyle)
{
    SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
    s32 levelKey = LEVEL_KEY(g_saveData->episodeIndex, g_saveData->levelIndex);
    if (levelKey == LEVEL_KEY_CHEST_HUNT) {
        if (restart != 0) {
            FadeRequest request;
            request.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
            request.key = &g_loadedLevelKey;
            request.arrivalKeyA = -1;
            request.arrivalKeyB = -1;
            request.flags = 0;
            StartScreenFade(&g_screenFade, &request, fadeStyle);
        } else {
            void* controller = FindFirstObjectByIdGathered(g_currentWorld, OBJECT_SEARCH_WORLD, CHEST_HUNT_MANAGER_CLASS_ID, 0);
            SetChestHuntState((ChestHuntManager*)controller, CHEST_HUNT_EXIT_STATE);
        }
        return;
    }
    if (restart != 0) {
        FadeRequest request;
        request.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
        request.key = &g_loadedLevelKey;
        request.arrivalKeyA = -1;
        request.arrivalKeyB = -1;
        request.flags = WORLD_LOAD_FLAG_SHOW_LIVES;
        StartScreenFade(&g_screenFade, &request, fadeStyle);
    } else {
        BeginLevelExit(0, fadeStyle);
    }
}

// Fades out to the front end's level, starting a new session (Quit Game, and Save and Quit once
// saved). PAL's front end level is the one of the language being played, among the keys at
// g_frontEndLevelKey.
void StartPauseMenuExitFade(void)
{
    FadeRequest request;
    request.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
#ifdef VERSION_EU
    request.key = (IdentityKey*)&g_frontEndLevelKey + g_languageIndex;
#else
    request.key = (IdentityKey*)&g_frontEndLevelKey;
#endif
    request.arrivalKeyA = -1;
    request.arrivalKeyB = -1;
    request.flags = WORLD_LOAD_FLAG_NEW_SESSION;
    StartScreenFade(&g_screenFade, &request, SCREEN_FADE_STYLE_QUICK);
}

// Slot 4 (handlePad): the menu's input each frame while it is on top of the element stack.
void UpdatePauseMenu(PauseMenu* self)
{
    MenuPage* row = &g_pauseMenuPages[self->page];

    // The four counter captions show on the main page, except in seven levels (the chest hunt, the
    // two races, the three restartable levels and Bentley Comes Through).
    s32 showCounters = 0;
    switch (LEVEL_KEY(g_saveData->episodeIndex, g_saveData->levelIndex)) {
    case LEVEL_KEY_CHEST_HUNT:
    case LEVEL_KEY_RACE_A:
    case LEVEL_KEY_PIRANHA_LAKE:
    case LEVEL_KEY_DOWN_HOME_COOKING:
    case LEVEL_KEY_RACE_B:
    case LEVEL_KEY_BURNING_RUBBER:
    case LEVEL_KEY_BENTLEY_COMES_THROUGH:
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
        g_livesCaption.vt->hide(&g_livesCaption);
        g_clueBottleCaption.vt->hide(&g_clueBottleCaption);
        g_keyCountCaption.vt->hide(&g_keyCountCaption);
        g_coinCountCaption.vt->hide(&g_coinCountCaption);
    }
    // The completion percent shows on the main, save and load pages.
    switch (self->page) {
    case PAUSE_MENU_PAGE_PAUSED:
    case PAUSE_MENU_PAGE_SAVE_GAME:
    case PAUSE_MENU_PAGE_LOAD_GAME:
        g_completionPercentCaption.own = ComputeCompletionPercent(g_saveData);
        g_completionPercentCaption.target = &g_completionPercentCaption.own;
        g_completionPercentCaption.vt->show(&g_completionPercentCaption);
        break;
    default:
        g_completionPercentCaption.vt->hide(&g_completionPercentCaption);
        break;
    }
    // Keep the page's voice line streaming.
    if (self->sound != 0) {
        if (CheckStreamVoicePending() != 0) {
            PollIopCommands();
        }
        self->sound = HasStreamVoice();
    }
    // Moving the cursor works at once; the buttons wait until the box has been shown 0.1 seconds.
    s32 buttonsReady = 1;
    if (self->queued != 0 || self->mode != SCREEN_ELEMENT_MODE_SHOWN || !(0.1f < g_elapsedTime - self->since)) {
        buttonsReady = 0;
    }
    PadRecord* pad = &g_padRecord;
    s32 step;
    if (row->count == 0) {
        step = 0;
    } else if (row->vertical != 0) {
        step = GetPadVerticalStep(pad);
    } else {
        step = GetPadHorizontalStep(pad);
    }
    // The cursor wraps around the page's items.
    if (step > 0) {
        self->cursor = (self->cursor + 1) % row->count;
        StartSoundEffect(SOUND_MENU_MOVE, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        return;
    }
    if (step < 0) {
        self->cursor = (self->cursor + row->count - 1) % row->count;
        StartSoundEffect(SOUND_MENU_MOVE, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        return;
    }
    if (!buttonsReady) {
        return;
    }
    // Triangle or Start cancels, Square erases the slot under the cursor, Cross accepts.
    if (pad->pressed & (PAD_BUTTON_START | PAD_BUTTON_TRIANGLE)) {
        ClearPadPressedBits(&g_padRecord, PAD_BUTTON_START | PAD_BUTTON_TRIANGLE);
        CancelPauseMenuPage(self);
        return;
    }
    if (pad->pressed & PAD_BUTTON_SQUARE) {
        ClearPadPressedBits(&g_padRecord, PAD_BUTTON_SQUARE);
        if (self->page == PAUSE_MENU_PAGE_SAVE_GAME || self->page == PAUSE_MENU_PAGE_NEW_GAME) {
            CardSlot* slot = &g_memoryCard.slots[row->items[self->cursor] - PAUSE_MENU_CHOICE_SAVE_SLOT_0];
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
    // What each page does every frame.
    switch (self->page) {
    // Screen position: the d-pad's pressure moves the picture, clamped, in both DISPLAY registers
    // (DY kept even).
    case PAUSE_MENU_PAGE_SCREEN_POSITION: {
        f32 right = GetPadButtonAnalog(pad, PAD_PRESSURE_RIGHT);
        f32 moveX = right - GetPadButtonAnalog(pad, PAD_PRESSURE_LEFT);
        f32 down = GetPadButtonAnalog(pad, PAD_PRESSURE_DOWN);
        f32 moveY = down - GetPadButtonAnalog(pad, PAD_PRESSURE_UP);
        if (moveX == 0.0f && moveY == 0.0f) {
            return;
        }
        g_screenAdjustX = ClampHelper::Of(g_screenAdjustX + moveX * g_screenAdjustRateX, SCREEN_ADJUST_MIN_X, SCREEN_ADJUST_MAX_X);
        f32 newY = ClampHelper::Of(g_screenAdjustY + moveY * g_screenAdjustRateY.verticalRate, SCREEN_ADJUST_MIN_Y, SCREEN_ADJUST_MAX_Y);
        g_screenAdjustY = newY;
        {
            DisplayPositionRegs* regs = &g_displayRegisters;
            s32 x = ConvertFloatToU32(g_screenAdjustX);
            DisplayReg64 displayB = regs->displayRegB;
            DisplayReg32 displayA = regs->displayRegA;
            displayB.x = x;
            displayA.x = x;
            regs->displayRegB = displayB;
            regs->displayRegA = displayA;
            s32 y = ConvertFloatToU32(newY);
            displayB.y = y & ~1;
            displayA.y = y & 0x7FE;
            regs->displayRegB = displayB;
            regs->displayRegA = displayA;
        }
        break;
    }
    // Save, new and load game: close when the card goes; the hint names what Cross and Square do.
    case PAUSE_MENU_PAGE_SAVE_GAME:
    case PAUSE_MENU_PAGE_NEW_GAME:
    case PAUSE_MENU_PAGE_LOAD_GAME:
        if (g_memoryCard.displayMode != MEMORY_CARD_DISPLAY_REPORT) {
            CancelPauseMenuPage(self);
            return;
        } else {
            s32 choice = row->items[self->cursor];
            if ((u32)(choice - PAUSE_MENU_CHOICE_SAVE_SLOT_0) < ARRAY_COUNT(g_memoryCard.slots)) {
                CardSlot* slot = &g_memoryCard.slots[choice - PAUSE_MENU_CHOICE_SAVE_SLOT_0];
#ifdef VERSION_EU
                // PAL: the hint's texts from the text table.
                if (self->page == PAUSE_MENU_PAGE_NEW_GAME) {
                    if (slot->data.totalTime != 0.0f) {
                        g_buttonHintElement.vt->setText(&g_buttonHintElement, GetTextTableEntry(PAL_TEXT_HINT_ERASE));
                    } else {
                        g_buttonHintElement.vt->setText(&g_buttonHintElement, GetTextTableEntry(PAL_TEXT_HINT_NEW));
                    }
                } else if (self->page == PAUSE_MENU_PAGE_LOAD_GAME) {
                    if (slot->data.totalTime != 0.0f) {
                        g_buttonHintElement.vt->setText(&g_buttonHintElement, GetTextTableEntry(PAL_TEXT_HINT_LOAD));
                    } else {
                        g_buttonHintElement.vt->setText(&g_buttonHintElement, GetTextTableEntry(PAL_TEXT_HINT_NEW));
                    }
                } else {
                    if (slot->data.totalTime != 0.0f) {
                        g_buttonHintElement.vt->setText(&g_buttonHintElement, GetTextTableEntry(PAL_TEXT_HINT_OVERWRITE));
                    } else {
                        g_buttonHintElement.vt->setText(&g_buttonHintElement, GetTextTableEntry(PAL_TEXT_HINT_SAVE));
                    }
                }
#else
                if (self->page == PAUSE_MENU_PAGE_NEW_GAME) {
                    if (slot->data.totalTime != 0.0f) {
                        g_buttonHintElement.vt->setText(&g_buttonHintElement, "&2S&. : Erase Game");
                    } else {
                        g_buttonHintElement.vt->setText(&g_buttonHintElement, "&2X&. : New Game");
                    }
                } else if (self->page == PAUSE_MENU_PAGE_LOAD_GAME) {
                    if (slot->data.totalTime != 0.0f) {
                        g_buttonHintElement.vt->setText(&g_buttonHintElement, "&2X&. : Load Game");
                    } else {
                        g_buttonHintElement.vt->setText(&g_buttonHintElement, "&2X&. : New Game");
                    }
                } else {
                    if (slot->data.totalTime != 0.0f) {
                        g_buttonHintElement.vt->setText(&g_buttonHintElement, "&2X&. : Overwrite Game\n&2S&. : Erase Game");
                    } else {
                        g_buttonHintElement.vt->setText(&g_buttonHintElement, "&2X&. : Save Game");
                    }
                }
#endif
                g_buttonHintElement.vt->show(&g_buttonHintElement);
            } else {
                g_buttonHintElement.vt->hide(&g_buttonHintElement);
            }
        }
        break;
    case PAUSE_MENU_PAGE_CONFIRM_ERASE:
        if (g_memoryCard.displayMode != MEMORY_CARD_DISPLAY_REPORT) {
            CancelPauseMenuPage(self);
        }
        break;
    // The autosave notice: its title's save icon cycles through its glyphs. PAL finds the icon's
    // glyph code ("&" and the font mark of either table) in the 16-bit title itself.
    case PAUSE_MENU_PAGE_AUTOSAVE_NOTICE: {
#ifdef VERSION_EU
        u16* scan;
        s32 found;
        if (g_memoryCard.displayMode != MEMORY_CARD_DISPLAY_REPORT) {
            CancelPauseMenuPage(self);
        }
        found = 0;
        scan = (u16*)GetTextTableEntry(row->title);
        for (;;) {
            u16 c = scan[0];
            u16 next;
            if (c == 0) {
                break;
            }
            next = scan[1];
            if (next == 0) {
                break;
            }
            if (c == '&' && (next == g_fontEscapeWideKeys[1] || next == (u8)g_fontEscapeKeys[1])) {
                found = 1;
                break;
            }
            scan++;
        }
        if (found) {
            scan[2] = GetSavingIconGlyph();
        }
#else
        GlyphMark* icon;
        if (g_memoryCard.displayMode != MEMORY_CARD_DISPLAY_REPORT) {
            CancelPauseMenuPage(self);
        }
        icon = FindSubstring(row->title, "&2");
        if (icon != 0) {
            icon->glyph = GetSavingIconGlyph();
        }
#endif
        break;
    }
    // The card notices close themselves once the card's save slots are read.
    case PAUSE_MENU_PAGE_NO_MEMORY_CARD:
    case PAUSE_MENU_PAGE_CARD_UNFORMATTED:
    case PAUSE_MENU_PAGE_NO_SAVE_FILE:
    case PAUSE_MENU_PAGE_CARD_FULL:
    case PAUSE_MENU_PAGE_INSERT_CARD_WITH_SAVE:
        if (g_memoryCard.state == MEMORY_CARD_STATE_SLOTS_LOADED) {
            SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
        }
        break;
    // Formatting, creating the save file, saving and erasing wait for the background job, then
    // show the next step or the error.
    case PAUSE_MENU_PAGE_FORMATTING:
        if (IsBackgroundJobRunning(&g_backgroundJob) == 0) {
            if (g_backgroundJob.result == 0) {
                StartBackgroundJob(&g_backgroundJob, (void*)CreateMemoryCardSaveFiles, &g_memoryCard);
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_CREATING_SAVE_FILE);
            } else {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_FORMAT_FAILED);
            }
        }
        break;
    case PAUSE_MENU_PAGE_CREATING_SAVE_FILE:
        if (IsBackgroundJobRunning(&g_backgroundJob) == 0) {
            if (g_backgroundJob.result == 0) {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
            } else {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_CREATE_FAILED);
            }
        }
        break;
    case PAUSE_MENU_PAGE_SAVING:
        if (IsBackgroundJobRunning(&g_backgroundJob) == 0) {
            if (g_backgroundJob.result == 0) {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
                // Save and Quit: leave once saved.
                if (self->savePage == PAUSE_MENU_PAGE_CONFIRM_QUIT) {
                    StartPauseMenuExitFade();
                }
            } else {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_OPTIONS);
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_SAVE_FAILED);
            }
        }
        break;
    case PAUSE_MENU_PAGE_ERASING:
        if (IsBackgroundJobRunning(&g_backgroundJob) == 0) {
            g_memoryCard.pickedSlot = 0;
            if (g_backgroundJob.result == 0) {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
            } else {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_OPTIONS);
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_SAVE_FAILED);
            }
        }
        break;
    }
}

// Sets the page `layer` asks for (PAUSE_MENU_PAGE_NONE for none) and shows the highest layer's
// page: at once while the menu is hidden, after the slide out while it is shown. Pushes the menu
// on the element stack when a page appears, pops it when none is left.
void SetPauseMenuLayerPage(PauseMenu* self, s32 layer, s32 page)
{
    s32 newPage = page;
    self->want[layer] = newPage;
    for (u32 i = 0; i < PAUSE_MENU_LAYER_COUNT; i++) {
        if (self->want[i] != PAUSE_MENU_PAGE_NONE) {
            newPage = self->want[i];
        }
    }
    // The page on view, or the one already waiting for the slide out.
    s32 oldPage;
    if (self->queued != 0) {
        oldPage = self->queuedPage;
    } else {
        oldPage = self->page;
    }
    ChangePauseMenuPage(self, oldPage, newPage);
    if (oldPage != newPage) {
        switch (self->mode) {
        case SCREEN_ELEMENT_MODE_HIDDEN:
            SetPauseMenuPage(self, newPage);
            break;
        case SCREEN_ELEMENT_MODE_SLIDING_IN:
        case SCREEN_ELEMENT_MODE_SHOWN:
        case SCREEN_ELEMENT_MODE_SLIDING_OUT:
            // Shown: slide out first; SetPauseMenuMode switches to the queued page once hidden.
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
    } else {
        if (self->open == 0) {
            PushStackElement(&g_elementStack, self);
        }
    }
}

// Slot 16 (setMode): rebuilds the main page when the menu starts to show, and once the slide out
// finishes switches to the queued page and slides it back in.
void SetPauseMenuMode(PauseMenu* self, s32 mode)
{
    s32 nextMode = mode;

    if (self->mode == mode) return;
    if (self->mode == SCREEN_ELEMENT_MODE_HIDDEN && self->page == PAUSE_MENU_PAGE_PAUSED) {
        BuildPauseMenuPage(self);
    }
    if (mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        if (self->queued != 0) {
            SetPauseMenuPage(self, self->queuedPage);
            nextMode = SCREEN_ELEMENT_MODE_SLIDING_IN;
            self->queued = 0;
            self->queuedPage = PAUSE_MENU_PAGE_NONE;
        } else {
            if (self->page == PAUSE_MENU_PAGE_PAUSED) {
                BuildPauseMenuPage(self);
            }
        }
    }
    SetScreenElementMode(self, nextMode);
}

// Slot 14 (show): ignored while a queued page waits for the slide out.
void ShowPauseMenu(PauseMenu* self)
{
    if (self->mode == SCREEN_ELEMENT_MODE_SLIDING_OUT && self->queued != 0) return;
    ShowScreenElement(self);
}

// Slot 15 (hide): while a slide out waits to show a queued page, drops that page instead.
void HidePauseMenu(PauseMenu* self)
{
    if (self->mode == SCREEN_ELEMENT_MODE_SLIDING_OUT && self->queued != 0) {
        self->queued = 0;
        self->queuedPage = PAUSE_MENU_PAGE_NONE;
        return;
    }
    HideScreenElement(self);
}

// The colors of the menu (an alpha of the menu's fade is added to each).
#define PAUSE_MENU_TITLE_GRAY 0x7F          // the title
#define PAUSE_MENU_ITEM_GRAY 0x5F           // the items not under the cursor
#define PAUSE_MENU_CURSOR_GRAY 0x6F         // the cursor's red and green; its blue pulses from 0x2F up by 64
#define PAUSE_MENU_WAIT_GRAY 0x6F           // the gray a page without choices pulses the box toward
#define PAUSE_MENU_PULSE_RATE 10.0f         // the pulse's angular speed, in radians a second
#define PAUSE_MENU_CURSOR_GROWTH 0.1f       // how much larger the cursor's item is at the pulse's low

// The gap between two items of a row: two spaces at the font's scale.
struct PauseMenuItemGap { template <class F> static f32 Of(F* font)
{
    return (f32)font->advance * font->sx + (f32)font->advance * font->sx;
} };

// The height of a line at the font's scale.
struct PauseMenuLineHeight { template <class F> static f32 Of(F* font)
{
    return (f32)font->height * font->sy;
} };

// Slot 9 (draw): the box, grown from its center by the slide, the title, the items (the cursor's
// pulsing and slightly larger) and a rule under the title.
#ifdef VERSION_EU
// PAL: the title wrapped into the element's line record and the labels as 16-bit text, through
// PAL's layout, a word longer (TextBoxLayout): the base's horizontal alignment is PAL's line
// record, its vertical alignment PAL's horizontal one, and the word added PAL's vertical one.

// SetupLayout on PAL's layout, its line record handed on. PAL hands the layout's word at 0x14 the
// lines it wraps where US passes flags: left as the free function it was on that word (a 64-bit
// hazard for a port), not a cast to the method's s32.
struct PalSetupLayout { static void Do(TextBoxLayout* out, f32 x, f32 y, f32 w, f32 h, s32 color, PalTextLines* lines, s32 flag)
{
    out->Pos(x, y);
    out->Size(w, h);
    LayoutRgba tmp;
    tmp.value = color;
    out->Color((s32*)&tmp);
    SetTextLayoutHorizontalAlign(out, lines);
    out->SetVerticalAlign(flag);
    SetTextLayoutVerticalPlacement(out, 0);
} };

void DrawPauseMenu(PauseMenu* self)
{
    f32 boxX;
    f32 boxY;
    f32 boxHeight;
    f32 boxWidth;
    f32 pulse;
    f32 targetFade;
    s32 alpha;
    MenuPage* menu;
    f32 lineHeight;
    f32 ruleY;
    f32 itemX;
    s32 i;
    s32 page;

    if (self->mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        return;
    }
    // The box at the slide's blend: from a point at its center to its full size.
    {
        f32 fullWidth = self->w;
        f32 fullHeight = self->h;
        f32 slide = self->blend;
        f32 centerX = self->shownX + fullWidth * 0.5f;
        f32 centerY = self->shownY + fullHeight * 0.5f;
        boxWidth = fullWidth * slide;
        boxX = self->shownX * slide + centerX * (1.0f - slide);
        boxY = self->shownY * slide + centerY * (1.0f - slide);
        boxHeight = fullHeight * slide;
    }
    // A pulse from 0 to 1; on the paused page with nothing above the menu the menu fades as the
    // second stick is pushed (g_padSecondStickMagnitude).
    pulse = Sine(g_gameClock.elapsed * PAUSE_MENU_PULSE_RATE) * 0.5f + 0.5f;
    page = self->page;
    menu = &g_pauseMenuPages[page];
    targetFade = 1.0f;
    if (page == PAUSE_MENU_PAGE_PAUSED && g_elementStack.count == 2) {
        targetFade = 1.0f - g_padSecondStickMagnitude;
    }
    self->fade = ApproachValueWithRamp(self->fade, targetFade, g_gameClock.step, (RampProfile*)g_fadeRampProfile, 0);
    alpha = (u8)(s32)(self->fade * 255.0f);
    // The box, pulsing toward gray on pages without choices (the "please wait" pages).
    if (self->frame != 0) {
        TextBoxLayout layout;
        s32 backColor = 0xFF808080;
        layout.Pos(boxX, boxY);
        layout.Size(boxWidth, boxHeight);
        {
            LayoutRgba colorWords;
            colorWords.value = backColor;
            layout.Color((s32*)&colorWords);
        }
        layout.SetHorizontalAlign(TEXT_ALIGN_START);
        layout.SetVerticalAlign(TEXT_ALIGN_START);
        SetTextLayoutVerticalPlacement(&layout, 0);
        Rgba4 savedColor = *(Rgba4*)&self->frame->color;
        {
            Rgba4 faded = savedColor;
            faded.a = alpha;
            *(Rgba4*)&self->frame->color = faded;
        }
        if (menu->count == 0) {
            FrameStyle* frame = self->frame;
            Rgba4 waitGray;
            waitGray.r = PAUSE_MENU_WAIT_GRAY;
            waitGray.g = PAUSE_MENU_WAIT_GRAY;
            waitGray.b = PAUSE_MENU_WAIT_GRAY;
            waitGray.a = alpha;
            Rgba4 pulsed;
            LerpColor::Do(&pulsed, *(Rgba4*)&frame->color, waitGray, pulse * pulse);
            *(Rgba4*)&frame->color = pulsed;
        }
        DrawBoxWithFont::Do(self->frame, &layout, &g_gsPacketWriter);
        *(Rgba4*)&self->frame->color = savedColor;
    }
    // The title (a text id, -1 for none), wrapped into the element's lines and centered at the
    // top; the items start under it.
    if (menu->title != -1) {
        TextBoxLayout layout;
        Rgba4 titleColor;
        f32 scale = menu->titleScale * self->blend;
        PushFontScale(self->font, scale, scale);
        PalTextReader reader(menu->title, self->font, 0);
        BreakTextIntoLines(&reader, &self->lines, self->blend * 500.0f);
        titleColor.r = PAUSE_MENU_TITLE_GRAY;
        titleColor.g = PAUSE_MENU_TITLE_GRAY;
        titleColor.b = PAUSE_MENU_TITLE_GRAY;
        titleColor.a = alpha;
        PalSetupLayout::Do(&layout, boxX, boxY, boxWidth, boxHeight, *(s32*)&titleColor, &self->lines, 1);
        DrawWrappedAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
        boxY += self->lines.height;
        PopFontScale(self->font);
    }
    // The items: a horizontal row is centered as a whole (two spaces between items), a column item
    // by item. boxY is now the top of the current item.
    ruleY = boxY + -1.0f;
    {
        f32 scale = menu->itemScale * self->blend;
        PushFontScale(self->font, scale, scale);
    }
    lineHeight = PauseMenuLineHeight::Of(self->font);
    if (menu->vertical == 0) {
        f32 rowWidth = 0.0f;
        for (s32 item = 0; item < menu->count; item++) {
            if (item != 0) {
                rowWidth += PauseMenuItemGap::Of(self->font);
            }
            void* label = GetMenuChoiceLabel(page, menu->items[item]);
            PalTextReader reader((u16*)label, self->font, 0);
            rowWidth += SumTextWidth(&reader);
        }
        itemX = boxX + (boxWidth - rowWidth) * 0.5f;
    }
    for (i = 0; i < menu->count; i++) {
        Rgba4 itemColor;
        f32 grow;
        f32 width;
        void* label;
        f32 grownHeight;
        if (i == self->cursor) {
            Rgba4 c;
            c.r = PAUSE_MENU_CURSOR_GRAY;
            c.g = PAUSE_MENU_CURSOR_GRAY;
            c.b = (s32)(pulse * 64.0f) + 0x2F;
            c.a = alpha;
            itemColor = c;
            grow = (1.0f - pulse) * PAUSE_MENU_CURSOR_GROWTH + 1.0f;
        } else {
            Rgba4 c;
            c.r = PAUSE_MENU_ITEM_GRAY;
            c.g = PAUSE_MENU_ITEM_GRAY;
            c.b = PAUSE_MENU_ITEM_GRAY;
            c.a = alpha;
            itemColor = c;
            grow = 1.0f;
        }
        // The label's width at the items' scale places it; grown, it stays centered on that place.
        label = GetMenuChoiceLabel(page, menu->items[i]);
        {
            PalTextReader reader((u16*)label, self->font, 0);
            width = SumTextWidth(&reader);
        }
        if (menu->vertical != 0) {
            itemX = boxX + (boxWidth - width) * 0.5f;
        }
        {
            f32 scale = menu->itemScale * self->blend * grow;
            PushFontScale(self->font, scale, scale);
        }
        PalTextReader reader((u16*)label, self->font, 0);
        f32 grownWidth = SumTextWidth(&reader);
        grownHeight = PauseMenuLineHeight::Of(self->font);
        TextBoxLayout layout;
        PalSetupLayout::Do(&layout, itemX + (width - grownWidth) * 0.5f, boxY + (lineHeight - grownHeight) * 0.5f, boxWidth, grownHeight, *(s32*)&itemColor, 0, 0);
        DrawWrappedAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
        if (menu->vertical != 0) {
            boxY += PauseMenuLineHeight::Of(self->font);
        } else {
            itemX += width + PauseMenuItemGap::Of(self->font);
        }
    }
    PopFontScale(self->font);
    // The rule between the title and the choices, across the box, in the menu style's color.
    if (menu->title != -1 && menu->count != 0) {
        Rgba4 ruleColor = *(Rgba4*)&g_pauseMenuBoxStyle.color;
        ruleColor.a = alpha;
        s32 gsY = ScreenToGs::Y(ruleY);
        DrawLineSegment(ScreenToGs::X(boxX), gsY, 0, ScreenToGs::X(boxX + boxWidth), gsY, 0, &ruleColor, 0);
    }
}
#else
void DrawPauseMenu(PauseMenu* self)
{
    f32 boxX;
    f32 boxY;
    f32 boxHeight;
    f32 boxWidth;
    f32 pulse;
    f32 targetFade;
    s32 alpha;
    MenuPage* menu;
    f32 lineHeight;
    f32 ruleY;
    f32 itemX;
    s32 i;

    if (self->mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        return;
    }
    // The box at the slide's blend: from a point at its center to its full size.
    {
        f32 fullWidth = self->w;
        f32 fullHeight = self->h;
        f32 slide = self->blend;
        f32 centerX = self->shownX + fullWidth * 0.5f;
        f32 centerY = self->shownY + fullHeight * 0.5f;
        boxWidth = fullWidth * slide;
        boxX = self->shownX * slide + centerX * (1.0f - slide);
        boxY = self->shownY * slide + centerY * (1.0f - slide);
        boxHeight = fullHeight * slide;
    }
    // A pulse from 0 to 1; on the paused page with nothing above the menu the menu fades as the
    // second stick is pushed (g_padSecondStickMagnitude).
    pulse = Sine(g_gameClock.elapsed * PAUSE_MENU_PULSE_RATE) * 0.5f + 0.5f;
    menu = &g_pauseMenuPages[self->page];
    targetFade = 1.0f;
    if (self->page == PAUSE_MENU_PAGE_PAUSED && g_elementStack.count == 2) {
        targetFade = 1.0f - g_padSecondStickMagnitude;
    }
    self->fade = ApproachValueWithRamp(self->fade, targetFade, g_gameClock.step, (RampProfile*)g_fadeRampProfile, 0);
    alpha = (u8)(s32)(self->fade * 255.0f);
    // The box, pulsing toward gray on pages without choices (the "please wait" pages).
    if (self->frame != 0) {
        TextBoxLayout layout;
        s32 backColor = 0xFF808080;
        layout.Pos(boxX, boxY);
        layout.Size(boxWidth, boxHeight);
        {
            Quad4 colorWords;
            colorWords.w[0] = backColor;
            layout.Color(colorWords.w);
        }
        layout.SetHorizontalAlign(TEXT_ALIGN_START);
        layout.SetVerticalAlign(TEXT_ALIGN_START);
        Rgba4 savedColor = *(Rgba4*)&self->frame->color;
        {
            Rgba4 faded = savedColor;
            faded.a = alpha;
            *(Rgba4*)&self->frame->color = faded;
        }
        if (menu->count == 0) {
            FrameStyle* frame = self->frame;
            Rgba4 waitGray;
            waitGray.r = PAUSE_MENU_WAIT_GRAY;
            waitGray.g = PAUSE_MENU_WAIT_GRAY;
            waitGray.b = PAUSE_MENU_WAIT_GRAY;
            waitGray.a = alpha;
            Rgba4 pulsed;
            LerpColor::Do(&pulsed, *(Rgba4*)&frame->color, waitGray, pulse * pulse);
            *(Rgba4*)&frame->color = pulsed;
        }
        DrawBoxWithFont::Do(self->frame, &layout, &g_gsPacketWriter);
        *(Rgba4*)&self->frame->color = savedColor;
    }
    // The title, centered at the top; the items start under it.
    if (menu->title != 0) {
        TextBoxLayout layout;
        Rgba4 titleColor;
        f32 scale = menu->titleScale * self->blend;
        PushFontScale(self->font, scale, scale);
        TextReader reader(menu->title, self->font);
        titleColor.r = PAUSE_MENU_TITLE_GRAY;
        titleColor.g = PAUSE_MENU_TITLE_GRAY;
        titleColor.b = PAUSE_MENU_TITLE_GRAY;
        titleColor.a = alpha;
        SetupLayout::Do(&layout, boxX, boxY, boxWidth, boxHeight, *(s32*)&titleColor, TEXT_ALIGN_CENTER);
        DrawAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
        boxY += MeasureTextHeight(&reader, 500.0f);
        PopFontScale(self->font);
    }
    // The items: a horizontal row is centered as a whole (two spaces between items), a column item
    // by item. boxY is now the top of the current item.
    ruleY = boxY + -1.0f;
    {
        f32 scale = menu->itemScale * self->blend;
        PushFontScale(self->font, scale, scale);
    }
    lineHeight = PauseMenuLineHeight::Of(self->font);
    if (menu->vertical == 0) {
        f32 rowWidth = 0.0f;
        for (s32 item = 0; item < menu->count; item++) {
            if (item != 0) {
                rowWidth += PauseMenuItemGap::Of(self->font);
            }
            TextReader reader(GetMenuChoiceLabel(menu->items[item]), self->font);
            rowWidth += SumTextWidth(&reader);
        }
        itemX = boxX + (boxWidth - rowWidth) * 0.5f;
    }
    for (i = 0; i < menu->count; i++) {
        Rgba4 itemColor;
        f32 grow;
        f32 width;
        char* label;
        f32 grownHeight;
        if (i == self->cursor) {
            Rgba4 c;
            c.r = PAUSE_MENU_CURSOR_GRAY;
            c.g = PAUSE_MENU_CURSOR_GRAY;
            c.b = (s32)(pulse * 64.0f) + 0x2F;
            c.a = alpha;
            itemColor = c;
            grow = (1.0f - pulse) * PAUSE_MENU_CURSOR_GROWTH + 1.0f;
        } else {
            Rgba4 c;
            c.r = PAUSE_MENU_ITEM_GRAY;
            c.g = PAUSE_MENU_ITEM_GRAY;
            c.b = PAUSE_MENU_ITEM_GRAY;
            c.a = alpha;
            itemColor = c;
            grow = 1.0f;
        }
        // The label's width at the items' scale places it; grown, it stays centered on that place.
        label = GetMenuChoiceLabel(menu->items[i]);
        {
            TextReader reader(label, self->font);
            width = SumTextWidth(&reader);
        }
        if (menu->vertical != 0) {
            itemX = boxX + (boxWidth - width) * 0.5f;
        }
        {
            f32 scale = menu->itemScale * self->blend * grow;
            PushFontScale(self->font, scale, scale);
        }
        TextReader reader(label, self->font);
        f32 grownWidth = SumTextWidth(&reader);
        grownHeight = PauseMenuLineHeight::Of(self->font);
        TextBoxLayout layout;
        SetupLayout::Do(&layout, itemX + (width - grownWidth) * 0.5f, boxY + (lineHeight - grownHeight) * 0.5f, boxWidth, grownHeight, *(s32*)&itemColor, TEXT_ALIGN_START);
        DrawAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
        if (menu->vertical != 0) {
            boxY += PauseMenuLineHeight::Of(self->font);
        } else {
            itemX += width + PauseMenuItemGap::Of(self->font);
        }
    }
    PopFontScale(self->font);
    // The rule between the title and the choices, across the box, in the menu style's color.
    if (menu->title != 0 && menu->count != 0) {
        Rgba4 ruleColor = *(Rgba4*)&g_pauseMenuBoxStyle.color;
        ruleColor.a = alpha;
        s32 gsY = ScreenToGs::Y(ruleY);
        DrawLineSegment(ScreenToGs::X(boxX), gsY, 0, ScreenToGs::X(boxX + boxWidth), gsY, 0, (u8*)&ruleColor, 0);
    }
}
#endif

// Shows `page` and builds it (PAUSE_MENU_PAGE_NONE shows none). SetPauseMenuLayerPage and
// SetPauseMenuMode call it.
void SetPauseMenuPage(PauseMenu* self, s32 page)
{
    if (self->page != page) {
        self->page = page;
        if (page != PAUSE_MENU_PAGE_NONE) BuildPauseMenuPage(self);
    }
}

// The sound of a choice that cannot be taken (no map yet, a used slot for a new game).
#define SOUND_MENU_REFUSE 0x7B

// Rebuilds the page on view (its toggles' labels changed) with the cursor left where it was.
struct RebuildPauseMenuPageInPlace { template <class Menu> static void Do(Menu* self)
{
    s32 keep = self->cursor;
    BuildPauseMenuPage(self);
    self->cursor = keep;
} };

// Carries out the highlighted choice of the page on view (Cross, UpdatePauseMenu). "Back"
// cancels the page as Triangle does.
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
        // The map opens over the game once a map page exists.
        case PAUSE_MENU_CHOICE_VIEW_MAP: {
            if (g_mapScreenList.current != 0) {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
                PushStackElement(&g_elementStack, &g_mapScreenList);
                return;
            }
            StartSoundEffect(SOUND_MENU_REFUSE, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            return;
        }
        // While the race is on, the vehicle goes back to its last progress point and the race
        // walker back to the start.
        case PAUSE_MENU_CHOICE_RESTART_RACE: {
            s32 raceKey;
            StateWalker* race = FindRaceStateWalker();
            void* vehicle = GetActiveSwitchedCollider();
            if (race != 0 && vehicle != 0 && IsObjectOfKind((BaseObject*)vehicle, CLASS_PATH_FOLLOWER) != 0) {
                GetStateWalkerCurrentKey(race, &raceKey);
                // Only while racing or after the rival has finished.
                if (raceKey < RACE_KEY_LOST) {
                    if (raceKey >= RACE_KEY_RACING) {
                        RecordPathFollowerProgress((PathFollower*)vehicle);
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
            StartLevelFade((IdentityKey*)g_hideoutLevelKey + g_languageIndex, -1, SCREEN_FADE_STYLE_MAP);
#else
            StartLevelFade((IdentityKey*)g_hideoutLevelKey, -1, SCREEN_FADE_STYLE_MAP);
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
    // Options: the card pages (which start reporting the card's state) and the toggles.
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
            TogglePadPatternSetting(g_saveData);
            RebuildPauseMenuPageInPlace::Do(self);
            return;
        case PAUSE_MENU_CHOICE_MUSIC:
            g_saveData->optionBits ^= GAME_OPTION_MUSIC_OFF;
            ApplyMusicOption(g_saveData->optionBits & GAME_OPTION_MUSIC_OFF);
            RebuildPauseMenuPageInPlace::Do(self);
            return;
        case PAUSE_MENU_CHOICE_SPEAKERS:
            g_saveData->optionBits ^= GAME_OPTION_SPEAKERS_MONO;
            ApplySpeakersOption(g_saveData->optionBits & GAME_OPTION_SPEAKERS_MONO);
            RebuildPauseMenuPageInPlace::Do(self);
            return;
        case PAUSE_MENU_CHOICE_CENTER_SCREEN:
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_SCREEN_POSITION);
            return;
        case PAUSE_MENU_CHOICE_CONTROLS:
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_CONTROLS);
            return;
        }
        return;
    // Sprint beaten: play the goal movie once every goal is done, else leave to the map.
    case PAUSE_MENU_PAGE_SPRINT_BEATEN:
        if ((ComputeCompletedGoals() & LEVEL_FLAG_SPRINT) != 0) {
            FadeOutToGoalMovie(LEVEL_FLAG_SPRINT);
            return;
        }
        ExitLevelFromPauseMenu(self, 0, SCREEN_FADE_STYLE_MAP);
        return;
    // Game over and the sprint's "try again" pages: Yes restarts the level, No leaves it.
    case PAUSE_MENU_PAGE_GAME_OVER:
    case PAUSE_MENU_PAGE_MINIGAME_TRY_AGAIN:
    case PAUSE_MENU_PAGE_SPRINT_TIME_EXPIRED:
    case PAUSE_MENU_PAGE_SPRINT_NEW_BEST:
    case PAUSE_MENU_PAGE_SPRINT_NOT_BEST:
        ExitLevelFromPauseMenu(self, choice == PAUSE_MENU_CHOICE_YES, SCREEN_FADE_STYLE_SLOW);
        return;
    // The race's "try again": the walker that opened the page goes on to Yes's or No's key.
    case PAUSE_MENU_PAGE_RACE_TRY_AGAIN: {
        s32 walker = self->walker;
        self->walker = 0;
        SetStateWalkerTarget((StateWalker*)walker, choice == PAUSE_MENU_CHOICE_YES ? RACE_KEY_RETRY : RACE_KEY_GIVE_UP);
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
        return;
    }
    // Really quit: save first (after the autosave notice the first time) when a slot is in use;
    // the save's end (UpdatePauseMenu) then fades out to the title.
    case PAUSE_MENU_PAGE_CONFIRM_QUIT:
        if (choice == PAUSE_MENU_CHOICE_YES) {
            if (g_memoryCard.saveSlot != 0) {
                self->savePage = PAUSE_MENU_PAGE_CONFIRM_QUIT;
                if ((g_saveData->optionBits & GAME_OPTION_AUTOSAVE_NOTICE_SEEN) == 0) {
                    SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_AUTOSAVE_NOTICE);
                } else {
                    SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_SAVING);
                    StartBackgroundJob(&g_backgroundJob, (void*)SaveGameToMemoryCardSlot, &g_memoryCard);
                }
            } else {
                StartPauseMenuExitFade();
            }
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
            return;
        }
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
        return;
    // Controls: the three up/down inversions.
    case PAUSE_MENU_PAGE_CONTROLS:
        switch (choice) {
        case PAUSE_MENU_CHOICE_LOOK_CONTROL:
            g_saveData->optionBits ^= GAME_OPTION_INVERT_LOOK;
            RebuildPauseMenuPageInPlace::Do(self);
            return;
        case PAUSE_MENU_CHOICE_TURRET_CONTROL:
            g_saveData->optionBits ^= GAME_OPTION_INVERT_TURRET;
            RebuildPauseMenuPageInPlace::Do(self);
            return;
        case PAUSE_MENU_CHOICE_JET_PACK_CONTROL:
            g_saveData->optionBits ^= GAME_OPTION_INVERT_JET_PACK;
            RebuildPauseMenuPageInPlace::Do(self);
            return;
        }
        return;
#ifdef VERSION_EU
    // PAL's language page: a language choice (numbered after US's choices) switches the language
    // and fades to level 3 ("Paris, France") in the new language: the world of that language is
    // loaded, and with it its text table and voices.
    case PAUSE_MENU_PAGE_LANGUAGE:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
        if (choice >= PAUSE_MENU_CHOICE_COUNT + PAL_LANGUAGE_ID_COUNT) {
            break;
        }
        if (choice < PAUSE_MENU_CHOICE_COUNT) {
            return;
        }
        SelectLanguage(choice - PAUSE_MENU_CHOICE_COUNT);
        StartLevelFade((IdentityKey*)(LookupLevelInfo(3)), 0x1BE, SCREEN_FADE_STYLE_SLOW);
        return;
    // PAL's boot-swap warning: closes and sets D_eu_00263624 (what that flag gates is not known).
    case PAUSE_MENU_PAGE_BOOT_SWAP_WARNING:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
        D_eu_00263624 = 1;
        return;
#endif
    // Overwrite? Yes saves to the picked slot, as the save page does for a free one.
    case PAUSE_MENU_PAGE_CONFIRM_OVERWRITE:
        if (choice == PAUSE_MENU_CHOICE_YES) {
            goto saveToPickedSlot;
        }
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
        return;
    // Unformatted card, no save file: Yes formats it or creates the file; No, like the notices,
    // closes the card dialog.
    case PAUSE_MENU_PAGE_CARD_UNFORMATTED:
        if (choice == PAUSE_MENU_CHOICE_YES) {
            StartBackgroundJob(&g_backgroundJob, (void*)RunMemoryCardFormatJob, &g_memoryCard);
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_FORMATTING);
            return;
        }
        goto closeCardDialog;
    case PAUSE_MENU_PAGE_NO_SAVE_FILE:
        if (choice == PAUSE_MENU_CHOICE_YES) {
            StartBackgroundJob(&g_backgroundJob, (void*)CreateMemoryCardSaveFiles, &g_memoryCard);
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_CREATING_SAVE_FILE);
            return;
        }
        goto closeCardDialog;
    // The notices: close the card dialog and stop reporting; from the save, new and load
    // pages, which need the card, go back to options.
    case PAUSE_MENU_PAGE_NO_MEMORY_CARD:
    case PAUSE_MENU_PAGE_FORMAT_FAILED:
    case PAUSE_MENU_PAGE_CREATE_FAILED:
    case PAUSE_MENU_PAGE_CARD_FULL:
#ifdef VERSION_EU
    case PAUSE_MENU_PAGE_SAVE_FAILED:   // PAL's "save failed" notice closes like the others
#endif
    case PAUSE_MENU_PAGE_CARD_REMOVED:
    case PAUSE_MENU_PAGE_INSERT_CARD_WITH_SAVE:
    closeCardDialog: {
        s32 menuPage;
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
        SetMemoryCardDisplayMode(&g_memoryCard, MEMORY_CARD_DISPLAY_DISMISSED);
        menuPage = self->want[PAUSE_MENU_LAYER_MENU];
        switch (menuPage) {
        case PAUSE_MENU_PAGE_SAVE_GAME:
        case PAUSE_MENU_PAGE_NEW_GAME:
        case PAUSE_MENU_PAGE_LOAD_GAME:
            break;
        default:
            return;
        }
    }
    // Screen position accepted (the picture stays where it was moved).
    case PAUSE_MENU_PAGE_SCREEN_POSITION:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_OPTIONS);
        return;
    // New game: only a free slot starts one there.
    case PAUSE_MENU_PAGE_NEW_GAME: {
        CardSlot* slot = &g_memoryCard.slots[choice - PAUSE_MENU_CHOICE_SAVE_SLOT_0];
        if (slot->data.totalTime == 0.0f) {
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
            g_memoryCard.saveSlot = slot;
            ApplyMemoryCardImage(&g_memoryCard);
            ResumeAtSavedLevel();
            return;
        }
        StartSoundEffect(SOUND_MENU_REFUSE, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        return;
    }
    case PAUSE_MENU_PAGE_LOAD_GAME:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
        g_memoryCard.saveSlot = &g_memoryCard.slots[choice - PAUSE_MENU_CHOICE_SAVE_SLOT_0];
        ApplyMemoryCardImage(&g_memoryCard);
        ResumeAtSavedLevel();
        return;
    // Save game: a free slot saves at once, a used one asks to overwrite.
    case PAUSE_MENU_PAGE_SAVE_GAME: {
        CardSlot* slot;
        slot = &g_memoryCard.slots[choice - PAUSE_MENU_CHOICE_SAVE_SLOT_0];
        g_memoryCard.pickedSlot = slot;
        if (slot->data.totalTime == 0.0f) {
        saveToPickedSlot:
            MemoryCard* card;
            card = &g_memoryCard;
            card->saveSlot = card->pickedSlot;
            self->savePage = PAUSE_MENU_PAGE_SAVE_GAME;
            if ((g_saveData->optionBits & GAME_OPTION_AUTOSAVE_NOTICE_SEEN) == 0) {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_AUTOSAVE_NOTICE);
            } else {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_SAVING);
                StartBackgroundJob(&g_backgroundJob, (void*)SaveGameToMemoryCardSlot, card);
            }
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
            return;
        }
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_CONFIRM_OVERWRITE);
        return;
    }
    // Erase? Yes erases the slot.
    case PAUSE_MENU_PAGE_CONFIRM_ERASE:
        if (choice == PAUSE_MENU_CHOICE_YES) {
            StartBackgroundJob(&g_backgroundJob, (void*)WriteSelectedMemoryCardSlot, &g_memoryCard);
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_ERASING);
            return;
        }
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
        return;
    case PAUSE_MENU_PAGE_GAME_SAVED:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
        return;
    // The autosave notice is seen: save now, for whichever page asked (`savePage`; none for the
    // memory card's own autosave, which shows the saving icon instead of the page).
    case PAUSE_MENU_PAGE_AUTOSAVE_NOTICE: {
        g_saveData->optionBits |= GAME_OPTION_AUTOSAVE_NOTICE_SEEN;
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
        StartBackgroundJob(&g_backgroundJob, (void*)SaveGameToMemoryCardSlot, &g_memoryCard);
        return;
    }
    }
}

// Backs out of the page on view (Triangle, Start, or the "Back" choice through
// ActivatePauseMenuSelection): to the page before it, closing the menu from the paused page, or
// from options when they were opened from the title screen or the hideout.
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
    // Screen position: put the picture back where it was when the page opened (both DISPLAY
    // registers get the saved x, then the saved y).
    case PAUSE_MENU_PAGE_SCREEN_POSITION: {
        DisplayPositionRegs* regs = &g_displayRegisters;
        s32 savedX = ConvertFloatToU32(g_screenAdjustSavedX);
        DisplayReg64 displayB = regs->displayRegB;
        DisplayReg32 displayA = regs->displayRegA;
        displayB.x = savedX;
        displayA.x = savedX;
        regs->displayRegB = displayB;
        regs->displayRegA = displayA;
        s32 savedY = ConvertFloatToU32(g_screenAdjustSavedY);
        displayB.y = savedY;
        displayA.y = savedY;
        regs->displayRegB = displayB;
        regs->displayRegA = displayA;
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_OPTIONS);
        break;
    }
    case PAUSE_MENU_PAGE_CONFIRM_QUIT:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_PAUSED);
        break;
#ifdef VERSION_EU
    // The language page closes the menu.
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

// The style above is built by the file's static initializer (ConstructMenuBoxStyle), and its
// startup entry (ConstructMenuBoxStyleAtStartup) follows the 16 bytes left of two layout setters
// this file wrote out after it.
LINKER_REMNANT_AFTER_INIT(func_001963A8);
