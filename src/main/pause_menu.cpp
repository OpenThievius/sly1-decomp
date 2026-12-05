// SPDX-License-Identifier: CC0-1.0
#include "common.h"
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
#include "functions/pooled_object.h"
#include "functions/screen_element.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/text_format.h"
#include "functions/warp_menu.h"
#include "functions/font.h"
#include "functions/group_marker.h"
#include "functions/game_progress.h"

// The DISPLAY register pair at g_displayRegisters (0x18 and 0x40), read as ChangePauseMenuPage reads them.
struct DisplayRegRead {
    u8 pad[0x18];
    union {
        struct {
            u32 x : 12;
        } position;
        s64 word;
    };
};

// The two DISPLAY registers at g_displayRegisters (the screen's position: 12 bits of x, 11 of y).
// The register at +0x18 is described with 32-bit bit-fields, the one at +0x40 with 64-bit ones;
// the mixed types are what give retail's copy of the masked value.
struct DisplayReg64 { u64 lo : 12; u64 mid : 11; u64 rest : 41; };
struct DisplayReg32 { u32 lo : 12; u32 mid : 11; u32 rest : 9; u32 hi; } __attribute__((aligned(8)));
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

// The speeds the screen-position page moves the screen at (x is g_screenAdjustRateX).
struct ScreenAdjustRate { f32 verticalRate; f32 f4; };

// A page of the pause menu (g_pauseMenuPages): its title, the scales of the title and the items,
// whether the items stand in a column, and the items (indices of choice labels).
struct MenuPage { char* title; f32 titleScale; f32 itemScale; s32 vertical; s32 count; s32* items; };

// A choice's labels, one per state (g_menuChoiceStates).
struct ChoiceLabels { s32 count; char** labels; };

enum PadSelectBits {
    PAD_SELECT_NONE = 0
};

// Other files' data.
extern DisplayPositionRegs g_displayRegisters;
extern u8 g_hideoutLevelKey[];
extern CardSlot g_cardSlots[];
extern CardSlot* g_cardSlotInAction;
extern s32 D_00264A4C;
extern f32 D_00262CEC;
extern u8 g_fadeRampProfile[];
extern s32 g_timerCaptionState;
extern s32 D_00269984;

// This file's buffers, defined after the tables that point to them.
extern s32 g_pauseMenuItems[];
extern s32 g_optionsMenuItems[];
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
s32 GetCyclingGlyph(void);

// This file's functions, in the order they are defined.
LoadProgress* InitLoadProgress(LoadProgress* self, U32P* barColor, U32P* color0, U32P* color1, U32P* color2);
void BeginLoadProgress(LoadProgress* p);
void UpdateLoadProgress(LoadProgress* self, s32 value);
void EndLoadProgress(LoadProgress* p);
void DrawLoadProgressBar(LoadProgress* o);
char* GetMenuChoiceLabel(s32 index);
void FormatGameSummary(GameProgress* self, char* dst);
StateWalker* FindRaceStateWalker(void);
void BuildPauseMenuPage(PauseMenu* self);
void InitPauseMenu(PauseMenu* self);
void ChangePauseMenuPage(PauseMenu* self, s32 from, s32 to);
void SetPauseMenuOpen(PauseMenu* self, s32 mode);
void ExitLevelFromPauseMenu(PauseMenu* self, s32 restart, s32 fadeStyle);
void StartPauseMenuExitFade(void);
void UpdatePauseMenu(PauseMenu* self);
void SetPauseMenuLayerPage(PauseMenu* self, s32 idx, s32 value);
void SetPauseMenuMode(PauseMenu* self, s32 v);
void ShowPauseMenu(PauseMenu* self);
void HidePauseMenu(PauseMenu* self);
void DrawPauseMenu(PauseMenu* self);
void SetPauseMenuPage(PauseMenu* self, s32 v);
void ActivatePauseMenuSelection(PauseMenu* self);
void CancelPauseMenuPage(PauseMenu* self);

// Places a text box: position, size, colour, the given horizontal alignment and top alignment.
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

// Draws a frame style's box through its font's drawBox method, when the style has a font.
struct DrawBoxWithFont { static void Do(FrameStyle* style, TextBoxLayout* out, void* d)
{
    Font* hk = style->font;
    if (hk != 0) {
        // the class's this-adjustment from its vtable, not a field
        hk->vt->drawBox((Font*)((u8*)hk + hk->vt->adj9), style, out, d);
    }
} };

// Steps one colour channel from a to b by t, rounding so that t = 1 reaches b exactly.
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

// Blends two colours channel by channel (LerpChannel).
struct LerpColor { static void Do(Rgba4* out, Rgba4 a, Rgba4 b, f32 t)
{
    Rgba4 r;
    r.r = LerpChannel::Do(a.r, b.r, t);
    r.g = LerpChannel::Do(a.g, b.g, t);
    r.b = LerpChannel::Do(a.b, b.b, t);
    r.a = LerpChannel::Do(a.a, b.a, t);
    *out = r;
} };

// The file's .data, in retail's order from 0x269CD8, and the strings of its menus, which open
// its .rodata. The style (ConstructMenuBoxStyle, the static initialiser, builds it) and the buffers the
// menus' labels are written into at run time are zeros until then.
s32 g_pauseMenuCandidates[8] = { 3, 18, 19, 20, 4, 5, 21, 9 };
s32 g_yesNoItems[2] = { 0, 1 };
s32 g_messagePageItems[2] = { 2, 0 };
s32 g_cardSlotItems[4] = { 10, 11, 12, 17 };
s32 g_optionsMenuCandidates[10] = { 6, 7, 8, 15, 16, 13, 14, 23, 17, 0 };
s32 g_controlsMenuItems[4] = { 24, 25, 26, 17 };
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
// The style of the menu's box, which the menu installs as its frame.
BuiltFrameStyle g_pauseMenuBoxStyle(FRAME_LINE_SINGLE, 15, 0.6f);
f32 g_screenAdjustRateX = 5.0f;
ScreenAdjustRate g_screenAdjustRateY = { 2.0f, 0.0f };
s32 g_pauseMenuItems[8] = { 0 };
s32 g_optionsMenuItems[138] = { 0 };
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
f32 g_screenAdjustX = 0;
f32 g_screenAdjustY = 0;
f32 g_screenAdjustSavedX = 0;
f32 g_screenAdjustSavedY = 0;

// Sets up the loading bar: its colour and the three colours of the part still to load (by how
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
void BeginLoadProgress(LoadProgress* p) { p->active=0; p->stalls=0; p->current=0; p->total=0; p->scale=0; }

// Takes the loader's count of what remains: the first value fixes the bar's scale (and resets the
// display); a value equal to the last one counts a stall. Redraws the bar while active.
void UpdateLoadProgress(LoadProgress* self, s32 value)
{
    if (self->active != 0) {
        if (self->total == 0) { self->scale = value << 1; self->total = value; SendDisplayResetPacket(); }
        else if (self->current == value) self->stalls++;
        else self->stalls = 0;
        self->current = value;
        DrawLoadProgressBar(self);
    }
}

// Clears the loading bar's state once loading is over.
void EndLoadProgress(LoadProgress* p) { p->active=0; p->stalls=0; p->current=0; p->total=0; p->scale=0; }

// Draws the loading bar near the bottom of the screen straight to both frame buffers: the part
// loaded in the bar colour, the rest in the colour of the current stall count (0, 1, 2 or more).
void DrawLoadProgressBar(LoadProgress* o)
{
    BarPacket buf;
    s32 n1;
    s32 n2;
    BarColor c;

    // Full width (310 pixels for the first count), and where the loaded part ends.
    n1 = (s32)((f32)o->total * 620.0f / (f32)o->scale);
    n2 = (s32)((f32)n1 * (f32)(o->total - o->current) / (f32)o->total);
    InitGifPacket(&buf.f);
    UsePacketBufferMemory(&buf.f, 0x40, &buf);
    BeginDmaTag(&buf.f);
    {
        u8 r = o->barColor.r;
        u8 g = o->barColor.g;
        u8 b = o->barColor.b;
        f32 y = TruncateFloat(412.909088f) * 1.1f;
        f32 z = (f32)(n2 + 10);
        WriteColoredSpritePacket(r, g, b, 255, 10.0f, y, z, TruncateFloat(412.909088f) * 1.1f + 6.6000004f, &buf.f);
    }
    // The part still to load turns from color0 to color1 to color2 while the count stalls.
    if (o->stalls <= 0) {
        c = o->color0;
    } else if (o->stalls == 1) {
        c = o->color1;
    } else {
        c = o->color2;
    }
    {
        u8 r = c.r;
        u8 g = c.g;
        u8 b = c.b;
        f32 x = (f32)(n2 + 10);
        f32 y = TruncateFloat(412.909088f) * 1.1f;
        f32 z = (f32)(n1 + 10);
        WriteColoredSpritePacket(r, g, b, 255, x, y, z, TruncateFloat(412.909088f) * 1.1f + 6.6000004f, &buf.f);
    }
    EndGifPacket(&buf.f);
    AddDmaEndTag(&buf.f);
    CloseDmaTag(&buf.f);
    DetachPacketBuffer(&buf.f, 0, 0);
    SendPacketToBothBuffers(&buf);
}

// The label of a menu choice (g_menuChoiceLabels), by its index.
char* GetMenuChoiceLabel(s32 index)
{
    return g_menuChoiceLabels[index];
}

// Writes a save slot's summary into dst: completion percent, the level's name and the play time
// as minutes:seconds (at least one second).
void FormatGameSummary(GameProgress* self, char* dst)
{
    s32 a = ComputeCompletionPercent(self);
    void* b = GetLevelName((self->episodeIndex << 8) | self->levelIndex);
    s32 v = (s32)(self->totalTime * (1.0f / 60.0f));
    s32 t = v > 0 ? v : 1;
    FormatToString(dst, "%d%% - %s - %d:%02d", a, b, t / 60, t % 60);
}

// The first walker of the state graph (class 0x88) that id 0x42C names, or 0 when there is none.
StateWalker* FindRaceStateWalker(void)
{
    StateGraph* graph = (StateGraph*)FindFirstObjectById(g_currentWorld, 5, 0x42C, 0);
    StateWalker* v;
    if (graph == 0) {
        v = 0;
    } else {
        v = (StateWalker*)graph->walkers.head;
    }
    return v;
}

// Builds the page on view: the items of the main and options pages as the game's state allows,
// the labels that depend on the state, the row first highlighted, and the box's size.
void BuildPauseMenuPage(PauseMenu* self)
{
    s32 page = self->page;
    MenuPage* row = &g_pauseMenuPages[page];
    // The main and options pages hold only the choices the current game allows.
    switch (page) {
    case 0:
        row->count = 0;
        for (u32 i = 0; i < 8; i++) {
            s32 item = g_pauseMenuCandidates[i];
            s32 show = 1;
            // 4 View Map: only once a map page exists. 18 Restart Race: in the two race levels
            // while the race walker stands in its racing states (0x42F, 0x430). 19 Restart Sprint:
            // while a Master Thief Sprint runs. 20 Restart Level: in three levels. 21 Exit Level:
            // never in the hideout, and "Exit to Hideout" in its place where leaving goes there.
            switch (item) {
            case 4:
                if (g_currentWarpPage == 0) {
                    show = 0;
                }
                break;
            case 5:             // shown always: retail's table sends it to case 20's `show = 1`
                show = 1;
                break;
            case 18: {
                s32 key = (g_saveData->episodeIndex << 8) | g_saveData->levelIndex;
                if (key != 0x204 && key != 0x407) {
                    show = 0;
                    break;
                }
                show = 0;
                StateWalker* walker = FindRaceStateWalker();
                if (walker != 0) {
                    s32 code;
                    GetStateWalkerCurrentKey(walker, &code);
                    if (code < 0x431) {
                        show = code >= 0x42F;
                    }
                }
                break;
            }
            case 19:
                show = g_timerCaptionState == SPRINT_CAPTION_STATE_RUNNING;
                break;
            case 20: {
                s32 key = (g_saveData->episodeIndex << 8) | g_saveData->levelIndex;
                show = 0;
                if (key == 0x304 || key == 0x307 || key == 0x502) {
                    show = 1;
                }
                break;
            }
            case 21:
                if (g_saveData->episodeIndex == 0) {
                    show = 0;
                } else if (g_saveData->episodeIndex == 5 || g_saveData->levelIndex == 1 ||
                           (g_saveData->levelIndex == 0 && (g_currentEpisode->levels[1].flags & LEVEL_FLAG_VISITED) == 0)) {
                    item = 0x16;
                }
                break;
            }
            if (show != 0) {
                row->items[row->count++] = item;
            }
        }
        break;
    case 0x17:
        row->count = 0;
        for (u32 i = 0; i < 9; i++) {
            s32 item = g_optionsMenuCandidates[i];
            s32 show = 1;
            // 6 New Game only from the title screen (resume state 1), 8 Save Game elsewhere.
            switch (item) {
            case 6:
                show = g_elementStack.resumeState == 1;
                break;
            case 7:             // shown always: retail's compare tree tests it
                break;
            case 8:
                show = g_elementStack.resumeState != 1;
                break;
            }
            if (show != 0) {
                row->items[row->count++] = item;
            }
        }
        break;
    }
    // Refresh the labels that depend on the state: quit, vibration, music, speakers, the three
    // control inversions, and the three save slots' summaries ("New Game" or "Empty" when free).
    for (s32 i = 0; i < 27; i++) {
        char* dst = g_menuChoiceLabels[i];
        ChoiceLabels* cl = &g_choiceTextSets[i];
        switch (i) {
        case 9:
            if (D_00269984 != 0) {
                CopyString(dst, cl->labels[1]);
            } else {
                CopyString(dst, cl->labels[0]);
            }
            break;
        case 13: {
            char** l = cl->labels;
            CopyString(dst, *(IsPadPatternEnabled(g_saveData) ? l : l + 1));
            break;
        }
        case 15:
        {
            char** l = cl->labels;
            CopyString(dst, *((g_saveData->optionFlags & 0x80) ? l + 1 : l));
            break;
        }
        case 16:
        {
            char** l = cl->labels;
            CopyString(dst, *((g_saveData->optionFlags & 0x40) ? l + 1 : l));
            break;
        }
        case 24:
        {
            char** l = cl->labels;
            CopyString(dst, *((g_saveData->optionFlags & 0x200) ? l + 1 : l));
            break;
        }
        case 25:
        {
            char** l = cl->labels;
            CopyString(dst, *((g_saveData->optionFlags & 0x400) ? l + 1 : l));
            break;
        }
        case 26:
        {
            char** l = cl->labels;
            CopyString(dst, *((g_saveData->optionFlags & 0x800) ? l + 1 : l));
            break;
        }
        case 10:
        case 11:
        case 12: {
            s32 k = i - 10;
            CardSlot* slot = &g_memoryCard.slots[k];
            if (slot->totalTime != 0.0f) {
                FormatGameSummary(&slot->data, dst);
            } else {
                if (page < 0x12) {
                    if (page >= 0x10) {
                        FormatToString(dst, g_newGameSlotText);
                        break;
                    }
                }
                FormatToString(dst, g_emptySlotText);
            }
            break;
        }
        }
    }
    // The row first highlighted: the first free slot for a new game, the slot in use for save and
    // load, "No" on the yes/no questions; the autosave notice plays its voice line.
    switch (page) {
    case 16:
        // The first empty slot. The slots read as a CardSlot pointer: as an array the base folds
        // with the field's offset, where retail keeps the base in a register.
        for (self->cursor = 0; self->cursor < 3 && ((CardSlot*)g_memoryCard.slots)[self->cursor].totalTime != 0.0f;
             self->cursor++) {
        }
        break;
    case 11:
    case 17:
        if (g_memoryCard.saveSlot != 0) {
            self->cursor = (CardSlot*)g_memoryCard.saveSlot - g_memoryCard.slots;
            break;
        }
        self->cursor = 0;
        break;
    case 20:
        if (HasStreamVoice() == 0) {
            OpenKeyRecord((KeyRecord*)g_pauseStreamKey);
            self->sound = HasStreamVoice();
        }
        break;
    case 2:
    case 4:
    case 7:
    case 14:
    case 18:
        self->cursor = 1;
        break;
    default:
        self->cursor = 0;
        break;
    }
    // Size the box: the title's measured text over the item rows (one row, or one per item when
    // the page is vertical), as wide as the widest label or the row of labels with their gaps.
    f32 width = 0.0f;
    f32 items = width;
    f32 height = width;
    TextReader tr;
    if (row->title != 0) {
        PushFontScale(self->font, row->titleScale, row->titleScale);
        InitTextReader(&tr, row->title, self->font);
        f32 tw, th;
        MeasureText(&tr, 500.0f, &tw, &th);
        PopFontScale(self->font);
        height = th;
        width = tw >? width;
    }
    PushFontScale(self->font, row->itemScale, row->itemScale);
    if (row->vertical != 0) {
        height += (f32)self->font->height * self->font->sy * (f32)row->count;
    } else {
        height += (f32)self->font->height * self->font->sy;
    }
    for (s32 i = 0; i < row->count && row->items[i] != -1; i++) {
        ChoiceLabels* cl = &g_choiceTextSets[row->items[i]];
        f32 w = 0.0f;
        if (cl->count != 0) {
            for (s32 j = 0; j < cl->count; j++) {
                InitTextReader(&tr, cl->labels[j], self->font);
                w = SumTextWidth(&tr) >? w;
            }
        } else {
            InitTextReader(&tr, GetMenuChoiceLabel(row->items[i]), self->font);
            w = SumTextWidth(&tr);
        }
        if (row->vertical != 0) {
            items = items >? w;
        } else {
            if (i != 0) {
                items += (f32)self->font->advance * self->font->sx * 2.0f;
            }
            items += w;
        }
    }
    PopFontScale(self->font);
    width = items >? width;
    SetScreenElementSize(self, width + 10.0f, height);
}

// Slot 1 of the pause menu's methods (g_pauseMenuElement): installs the menu's box style when its
// font is loaded and starts with no page and no layer asking for one.
void InitPauseMenu(PauseMenu* self)
{
    SetupScreenElementText(self);
    if (IsFontLoaded(2)) {
        self->frame = &g_pauseMenuBoxStyle;
        self->frame->font = GetFontById(2);
    }
    self->page = -1;
    self->stage = -1;
    for (u32 i = 0; i < 3; i++) {
        self->want[i] = -1;
    }
    self->fade = 1.0f;
}

// Handles leaving page `from` for page `to`: stops the page's voice line, hides the button hint
// that the save, new and load pages show, sets the hint up for them, saves the screen's position
// for the screen-position page, and hides the counter captions when the menu closes (-1).
void ChangePauseMenuPage(PauseMenu* self, s32 from, s32 to)
{
    if (from == to) {
        return;
    }
    if (self->sound != 0) {
        StopStreamVoice();
        self->sound = 0;
    }
    if (from == 11) {
        goto call;
    }
    if (from > 10) {
        if (from < 18) {
            if (from > 15) {
            call:
                g_buttonHintElement.vt->hide(&g_buttonHintElement);
            }
        }
    }
    switch (to) {
    case 11:
    case 16:
    case 17: {
        ButtonHintElement* o = &g_buttonHintElement;
        SetScreenElementHoldTime(o, 0.0f);
        SetScreenElementScale(o, 0.6f);
        break;
    }
    case 24: {
        g_screenAdjustX = g_screenAdjustSavedX = (f32)(u32)((DisplayRegRead*)&g_displayRegisters)->position.x;
        g_screenAdjustY = g_screenAdjustSavedY = (f32)((u32)(((DisplayRegRead*)&g_displayRegisters)->word >> 12) & 0x7FF);
        break;
    }
    case -1:
        g_livesCaption.vt->hide(&g_livesCaption);
        g_clueBottleCaption.vt->hide(&g_clueBottleCaption);
        g_keyCountCaption.vt->hide(&g_keyCountCaption);
        g_coinCountCaption.vt->hide(&g_coinCountCaption);
        g_completionPercentCaption.vt->hide(&g_completionPercentCaption);
        break;
    }
}

// Slot 3 (setTopOfStack): opening (1) slows the game to a pause, or stops it at once in the level
// 0x308, during a step sequence or when not playing, and shows the menu; closing (0) resumes play,
// eased back in from the main page, and hides it.
void SetPauseMenuOpen(PauseMenu* self, s32 mode)
{
    if (self->open == mode) return;
    if (mode != 0) {
        s32 key = (g_saveData->episodeIndex << 8) | g_saveData->levelIndex;
        if (key == 0x308) {
            PauseStagedBankVoice();
            SetElementStackState(&g_elementStack, 5);
        } else if (g_activeStepSequence != 0) {
            SetElementStackState(&g_elementStack, 5);
        } else {
            ElementStack* base = &g_elementStack;
            if (base->state == 3) {
                SetElementStackState(base, 4);
            } else {
                SetElementStackState(base, 5);
            }
        }
        ChangePauseMenuPage(self, -1, self->page);
        self->vt->show(self);
        SetPadSelectFlags((PadSelectBits)1);
        ResetPadStepRepeat(&g_padRecord);
    } else {
        s32 key = (g_saveData->episodeIndex << 8) | g_saveData->levelIndex;
        if (key == 0x308) {
            ResumeStagedBankVoice();
            SetElementStackState(&g_elementStack, 3);
        } else if (g_activeStepSequence != 0) {
            SetElementStackState(&g_elementStack, 3);
        } else if (self->page != 0) {
            SetElementStackState(&g_elementStack, 3);
        } else {
            SetElementStackState(&g_elementStack, 6);
        }
        ChangePauseMenuPage(self, self->page, -1);
        self->vt->hide(self);
        ClearPadSelectFlags((PadSelectBits)1);
    }
    self->open = mode;
}

// Leaves the level from the pause menu, in a fade style: restart reloads the level just played
// (showing the lives counter); otherwise BeginLevelExit takes the player out. In the level with
// the key 0x106, leaving hands over to its pair controller instead.
void ExitLevelFromPauseMenu(PauseMenu* self, s32 restart, s32 fadeStyle)
{
    SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
    GameProgress* g = g_saveData;
    s32 key = (g->episodeIndex << 8) | g->levelIndex;
    if (key == 0x106) {
        if (restart != 0) {
            FadeRequest r;
            r.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
            r.key = &g_loadedLevelKey;
            r.arrivalKeyA = -1;
            r.arrivalKeyB = -1;
            r.flags = 0;
            StartScreenFade(&g_screenFade, &r, fadeStyle);
        } else {
            void* p = FindFirstObjectByIdGathered(g_currentWorld, 5, 0x5F, 0);
            SetPairControllerState((PairController*)p, 6);
        }
        return;
    }
    if (restart != 0) {
        FadeRequest r;
        r.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
        r.key = &g_loadedLevelKey;
        r.arrivalKeyA = -1;
        r.arrivalKeyB = -1;
        r.flags = WORLD_LOAD_FLAG_SHOW_LIVES;
        StartScreenFade(&g_screenFade, &r, fadeStyle);
    } else {
        BeginLevelExit(0, fadeStyle);
    }
}

// Fades out to the title level, starting a new session (Quit Game, and Save and Quit once saved).
void StartPauseMenuExitFade(void)
{
    FadeRequest args;
    args.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
    args.key = (IdentityKey*)&g_titleLevelKey;
    args.arrivalKeyA = -1;
    args.arrivalKeyB = -1;
    args.flags = WORLD_LOAD_FLAG_NEW_SESSION;
    StartScreenFade(&g_screenFade, &args, SCREEN_FADE_STYLE_QUICK);
}

// Slot 4 (handlePad): the menu's input each frame while it is on top of the element stack.
void UpdatePauseMenu(PauseMenu* self)
{
    GameProgress* g = g_saveData;
    MenuPage* row = &g_pauseMenuPages[self->page];
    s32 on;
    s32 n;
    PadRecord* pad;

    // The counter captions show on the main page, except in seven special levels.
    on = 0;
    switch ((g->episodeIndex << 8) | g->levelIndex) {
    case 0x106:
    case 0x204:
    case 0x304:
    case 0x307:
    case 0x407:
    case 0x502:
    case 0x504:
        break;
    default:
        on = self->page == 0;
        break;
    }
    if (on) {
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
    switch (self->page) {
    case 0:
    case 11:
    case 17:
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
    s32 ready = 1;
    if (self->queued != 0 || self->mode != 2 || !(0.1f < g_elapsedTime - self->since)) {
        ready = 0;
    }
    pad = &g_padRecord;
    if (row->count == 0) {
        n = 0;
    } else if (row->vertical != 0) {
        n = GetPadVerticalStep(pad);
    } else {
        n = GetPadHorizontalStep(pad);
    }
    if (n > 0) {
        self->cursor = (self->cursor + 1) % row->count;
        StartSoundEffect(0x79, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        return;
    }
    if (n < 0) {
        self->cursor = (self->cursor + row->count - 1) % row->count;
        StartSoundEffect(0x79, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        return;
    }
    if (!ready) {
        return;
    }
    // Triangle or Start cancels, Square erases the slot under the cursor, Cross accepts.
    if (pad->flags & 0x810) {
        ClearPadPressedBits(&g_padRecord, 0x810);
        CancelPauseMenuPage(self);
        return;
    }
    if (pad->flags & 0x80) {
        ClearPadPressedBits(&g_padRecord, 0x80);
        if (self->page == 11 || self->page == 16) {
            CardSlot* e = &g_cardSlots[row->items[self->cursor]];
            if (e->totalTime != 0.0f) {
                g_cardSlotInAction = e;
                SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_CONFIRM_ERASE);
            }
        }
        return;
    }
    if (pad->flags & 0x40) {
        ClearPadPressedBits(&g_padRecord, 0x40);
        ActivatePauseMenuSelection(self);
        return;
    }
    // What each page does every frame.
    switch (self->page) {
    // Screen position: the d-pad's pressure moves the picture, clamped, in both DISPLAY registers.
    case 24: {
        f32 a = GetPadButtonAnalog(pad, 0);
        f32 dx = a - GetPadButtonAnalog(pad, 1);
        f32 b = GetPadButtonAnalog(pad, 3);
        f32 dy = b - GetPadButtonAnalog(pad, 2);
        f32 v;
        if (dx == 0.0f && dy == 0.0f) {
            return;
        }
        g_screenAdjustX = ClampHelper::Of(g_screenAdjustX + dx * g_screenAdjustRateX, 424.0f, 848.0f);
        v = ClampHelper::Of(g_screenAdjustY + dy * g_screenAdjustRateY.verticalRate, 10.0f, 90.0f);
        g_screenAdjustY = v;
        {
            DisplayPositionRegs* gs = &g_displayRegisters;
            s32 h = ConvertFloatToU32(g_screenAdjustX);
            DisplayReg64 ra = gs->displayRegB;
            DisplayReg32 rb = gs->displayRegA;
            ra.lo = h;
            rb.lo = h;
            gs->displayRegB = ra;
            gs->displayRegA = rb;
            s32 w = ConvertFloatToU32(v);
            ra.mid = w & ~1;
            rb.mid = w & 0x7FE;
            gs->displayRegB = ra;
            gs->displayRegA = rb;
        }
        break;
    }
    // Save, new and load game: close when the card goes; the hint names what Cross and Square do.
    case 11:
    case 16:
    case 17:
        if (g_memoryCard.displayMode != 1) {
            CancelPauseMenuPage(self);
            return;
        } else {
            s32 id = row->items[self->cursor];
            if ((u32)(id - 10) < 3) {
                CardSlot* e = &g_cardSlots[id];
                if (self->page == 16) {
                    if (e->totalTime != 0.0f) {
                        g_buttonHintElement.vt->setText(&g_buttonHintElement, "&2S&. : Erase Game");
                    } else {
                        g_buttonHintElement.vt->setText(&g_buttonHintElement, "&2X&. : New Game");
                    }
                } else if (self->page == 17) {
                    if (e->totalTime != 0.0f) {
                        g_buttonHintElement.vt->setText(&g_buttonHintElement, "&2X&. : Load Game");
                    } else {
                        g_buttonHintElement.vt->setText(&g_buttonHintElement, "&2X&. : New Game");
                    }
                } else {
                    if (e->totalTime != 0.0f) {
                        g_buttonHintElement.vt->setText(&g_buttonHintElement, "&2X&. : Overwrite Game\n&2S&. : Erase Game");
                    } else {
                        g_buttonHintElement.vt->setText(&g_buttonHintElement, "&2X&. : Save Game");
                    }
                }
                g_buttonHintElement.vt->show(&g_buttonHintElement);
            } else {
                g_buttonHintElement.vt->hide(&g_buttonHintElement);
            }
        }
        break;
    case 18:
        if (g_memoryCard.displayMode != 1) {
            CancelPauseMenuPage(self);
        }
        break;
    case 20: {
        GlyphMark* it;
        if (g_memoryCard.displayMode != 1) {
            CancelPauseMenuPage(self);
        }
        it = FindSubstring(row->title, "&2");
        if (it != 0) {
            it->glyph = GetCyclingGlyph();
        }
        break;
    }
    // The card notices close themselves once D_00264A4C reaches 5.
    case 3:
    case 4:
    case 7:
    case 10:
    case 32:
        if (D_00264A4C == 5) {
            SetPauseMenuLayerPage(&g_pauseMenuElement, 1, PAUSE_MENU_PAGE_NONE);
        }
        break;
    // Formatting, creating the save file, saving and erasing wait for the background job.
    case 5: {
        BackgroundJob* p = &g_backgroundJob;
        if (IsBackgroundJobRunning(p) == 0) {
            if (p->result == 0) {
                StartBackgroundJob(p, (void*)(void (*)(MemoryCard*))CreateMemoryCardSaveFiles, ((u8*)&g_memoryCard));
                SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_CREATING_SAVE_FILE);
            } else {
                SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_FORMAT_FAILED);
            }
        }
        break;
    }
    case 8: {
        BackgroundJob* p = &g_backgroundJob;
        if (IsBackgroundJobRunning(p) == 0) {
            if (p->result == 0) {
                SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_NONE);
            } else {
                SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_CREATE_FAILED);
            }
        }
        break;
    }
    case 12: {
        BackgroundJob* p = &g_backgroundJob;
        if (IsBackgroundJobRunning(p) == 0) {
            if (p->result == 0) {
                SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_NONE);
                if (self->stage == 2) {
                    StartPauseMenuExitFade();
                }
            } else {
                SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_OPTIONS);
                SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_SAVE_FAILED);
            }
        }
        break;
    }
    case 19: {
        BackgroundJob* p = &g_backgroundJob;
        if (IsBackgroundJobRunning(p) == 0) {
            g_cardSlotInAction = 0;
            if (p->result == 0) {
                SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_NONE);
            } else {
                SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_OPTIONS);
                SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_SAVE_FAILED);
            }
        }
        break;
    }
    }
}

// Sets the page layer idx asks for (-1 for none) and shows the highest layer's page: at once when
// the menu is hidden, after the slide out when it is shown. Pushes the menu on the element stack
// when a page appears, pops it when none is left.
void SetPauseMenuLayerPage(PauseMenu* self, s32 idx, s32 value)
{
    s32 oldPage;
    s32 newPage;
    u32 i;
    s32* p;

    newPage = value;
    self->want[idx] = newPage;
    p = self->want;
    for (i = 0; i < 3; i++) {
        if (*p != -1) {
            newPage = *p;
        }
        p++;
    }
    if (self->queued != 0) {
        oldPage = self->queuedPage;
    } else {
        oldPage = self->page;
    }
    ChangePauseMenuPage(self, oldPage, newPage);
    if (oldPage != newPage) {
        if (self->mode == 0) {
            SetPauseMenuPage(self, newPage);
        } else if (self->mode >= 0) {
          if (self->mode < 4) {
            if (newPage == -1) {
                self->queued = 0;
                self->queuedPage = newPage;
            } else {
                self->queuedPage = newPage;
                self->queued = 1;
                self->vt->setMode(self, 3);
            }
          }
        }
    }
    if (newPage == -1) {
        if (self->open != 0) {
            PopStackElement(&g_elementStack);
        }
    } else {
        if (self->open == 0) {
            PushStackElement(&g_elementStack, self);
        }
    }
}

// Slot 16 (setMode): rebuilds the main page when the menu starts to show, and switches to the
// queued page once the slide out finishes, sliding it back in.
void SetPauseMenuMode(PauseMenu* self, s32 v)
{
    s32 flag = v;

    if (self->mode == v) return;
    if (self->mode == 0 && self->page == 0) {
        BuildPauseMenuPage(self);
    }
    if (v == 0) {
        if (self->queued != 0) {
            SetPauseMenuPage(self, self->queuedPage);
            flag = 1;
            self->queued = 0;
            self->queuedPage = -1;
        } else {
            if (self->page == 0) {
                BuildPauseMenuPage(self);
            }
        }
    }
    SetScreenElementMode(self, flag);
}

// Slot 14 (show): ignored while a queued page waits for the slide out.
void ShowPauseMenu(PauseMenu* self)
{
    if (self->mode == 3 && self->queued != 0) return;
    ShowScreenElement(self);
}

// Slot 15 (hide): while a slide out waits to show a queued page, drops that page instead.
void HidePauseMenu(PauseMenu* self)
{
    if (self->mode == 3 && self->queued != 0) {
        self->queued = 0;
        self->queuedPage = -1;
        return;
    }
    HideScreenElement(self);
}

// Slot 9 (draw): the box, scaled about its centre by the slide, the title, the items (the cursor's
// pulsing and slightly larger) and a line under the title.
void DrawPauseMenu(PauseMenu* self)
{
    f32 cx;
    f32 cy;
    f32 h;
    f32 w;
    f32 pulse;
    f32 fade;
    s32 alpha;
    MenuPage* menu;
    f32 lineH;
    f32 base;
    f32 x;
    s32 i;

    if (self->mode == 0) {
        return;
    }
    {
        f32 ww = self->w;
        f32 hh = self->h;
        f32 s = self->blend;
        f32 centerX = self->shownX + ww * 0.5f;
        f32 centerY = self->shownY + hh * 0.5f;
        w = ww * s;
        cx = self->shownX * s + centerX * (1.0f - s);
        cy = self->shownY * s + centerY * (1.0f - s);
        h = hh * s;
    }
    // On the main page with nothing above the menu, the box fades by D_00262CEC.
    pulse = Sine(g_gameClock.elapsed * 10.0f) * 0.5f + 0.5f;
    menu = &g_pauseMenuPages[self->page];
    fade = 1.0f;
    if (self->page == 0 && g_elementStack.count == 2) {
        fade = 1.0f - D_00262CEC;
    }
    self->fade = ApproachValueWithRamp(self->fade, fade, g_gameClock.step, (RampProfile*)g_fadeRampProfile, 0);
    alpha = (u8)(s32)(self->fade * 255.0f);
    // The box, pulsing toward grey on pages without choices (the "please wait" pages).
    if (self->frame != 0) {
        TextBoxLayout out;
        s32 backColor = 0xFF808080;
        out.Pos(cx, cy);
        out.Size(w, h);
        {
            Quad4 colorWords;
            colorWords.w[0] = backColor;
            out.Color(colorWords.w);
        }
        out.SetHorizontalAlign(TEXT_ALIGN_START);
        out.SetVerticalAlign(TEXT_ALIGN_START);
        Rgba4 saved = *(Rgba4*)&self->frame->color;
        {
            Rgba4 t = saved;
            t.a = alpha;
            *(Rgba4*)&self->frame->color = t;
        }
        if (menu->count == 0) {
            FrameStyle* cur = self->frame;
            Rgba4 gray;
            gray.r = 0x6F;
            gray.g = 0x6F;
            gray.b = 0x6F;
            gray.a = alpha;
            Rgba4 res;
            LerpColor::Do(&res, *(Rgba4*)&cur->color, gray, pulse * pulse);
            *(Rgba4*)&cur->color = res;
        }
        DrawBoxWithFont::Do(self->frame, &out, &g_gsPacketWriter);
        *(Rgba4*)&self->frame->color = saved;
    }
    if (menu->title != 0) {
        TextReader buf;
        TextBoxLayout out;
        Rgba4 c;
        f32 sc = menu->titleScale * self->blend;
        PushFontScale(self->font, sc, sc);
        InitTextReader(&buf, menu->title, self->font);
        c.r = 0x7F;
        c.g = 0x7F;
        c.b = 0x7F;
        c.a = alpha;
        SetupLayout::Do(&out, cx, cy, w, h, *(s32*)&c, TEXT_ALIGN_CENTER);
        DrawAlignedText(&buf, &out, 0, &g_gsPacketWriter);
        cy += MeasureTextHeight(&buf, 500.0f);
        PopFontScale(self->font);
    }
    // The items: a horizontal row is centred as a whole, a vertical one item by item.
    base = cy + -1.0f;
    {
        f32 sc = menu->itemScale * self->blend;
        PushFontScale(self->font, sc, sc);
    }
    lineH = (f32)self->font->height * self->font->sy;
    if (menu->vertical == 0) {
        f32 total = 0.0f;
        for (s32 k = 0; k < menu->count; k++) {
            TextReader buf;
            if (k != 0) {
                total += (f32)self->font->advance * self->font->sx + (f32)self->font->advance * self->font->sx;
            }
            void* str = GetMenuChoiceLabel(menu->items[k]);
            InitTextReader(&buf, (char*)str, self->font);
            total += SumTextWidth(&buf);
        }
        x = cx + (w - total) * 0.5f;
    }
    for (i = 0; i < menu->count; i++) {
        Rgba4 col;
        f32 grow;
        f32 width;
        void* str;
        f32 th;
        if (i == self->cursor) {
            Rgba4 c;
            c.r = 0x6F;
            c.g = 0x6F;
            c.b = (s32)(pulse * 64.0f) + 0x2F;
            c.a = alpha;
            col = c;
            grow = (1.0f - pulse) * 0.1f + 1.0f;
        } else {
            Rgba4 c;
            c.r = 0x5F;
            c.g = 0x5F;
            c.b = 0x5F;
            c.a = alpha;
            col = c;
            grow = 1.0f;
        }
        TextReader buf;
        str = GetMenuChoiceLabel(menu->items[i]);
        InitTextReader(&buf, (char*)str, self->font);
        width = SumTextWidth(&buf);
        if (menu->vertical != 0) {
            x = cx + (w - width) * 0.5f;
        }
        {
            f32 sc = menu->itemScale * self->blend * grow;
            PushFontScale(self->font, sc, sc);
        }
        InitTextReader(&buf, (char*)str, self->font);
        f32 width2 = SumTextWidth(&buf);
        th = (f32)self->font->height * self->font->sy;
        TextBoxLayout out;
        SetupLayout::Do(&out, x + (width - width2) * 0.5f, cy + (lineH - th) * 0.5f, w, th, *(s32*)&col, TEXT_ALIGN_START);
        DrawAlignedText(&buf, &out, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
        if (menu->vertical != 0) {
            cy += (f32)self->font->height * self->font->sy;
        } else {
            x += width + ((f32)self->font->advance * self->font->sx + (f32)self->font->advance * self->font->sx);
        }
    }
    PopFontScale(self->font);
    // The rule between the title and the choices.
    if (menu->title != 0 && menu->count != 0) {
        Rgba4 c = *(Rgba4*)&g_pauseMenuBoxStyle.color;
        c.a = alpha;
        s32 y = (s32)((base * 0.45454547f + 1936.0f) * 16.0f);
        DrawLineSegment((s32)((cx + 1728.0f) * 16.0f), y, 0, (s32)((cx + w + 1728.0f) * 16.0f), y, 0, (u8*)&c, 0);
    }
}

// Shows page v and builds it (but for -1, no page).
void SetPauseMenuPage(PauseMenu* self, s32 v)
{
    if (self->page != v) {
        self->page = v;
        if (v != -1) BuildPauseMenuPage(self);
    }
}

// Carries out the highlighted choice of the page on view (Cross). "Back" (0x11) cancels.
void ActivatePauseMenuSelection(PauseMenu* self)
{
    s32 sel = g_pauseMenuPages[self->page].items ? g_pauseMenuPages[self->page].items[self->cursor] : -1;
    if (sel == 0x11) {
        CancelPauseMenuPage(self);
        return;
    }
    switch (self->page) {
    // Paused: return, map, restart race, sprint or level, exit, quit, options, controls.
    case 0:
        switch (sel) {
        case 3:
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
            return;
        case 4: {
            WarpPageList* s = &g_mapScreenList;
            if (s->current != 0) {
                SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
                PushStackElement(&g_elementStack, s);
                return;
            }
            StartSoundEffect(0x7B, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            return;
        }
        case 18: {
            s32 v;
            StateWalker* race = FindRaceStateWalker();
            void* racer = GetActiveSwitchedCollider();
            if (race != 0 && racer != 0 && IsObjectOfKind((BaseObject*)racer, 0x19) != 0) {
                GetStateWalkerCurrentKey(race, &v);
                if (v < 0x431) {
                    if (v >= 0x42F) {
                        RecordPathFollowerProgress((PathFollower*)racer);
                        TeleportStateWalker(race, 0x42E);
                    }
                }
            }
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
            return;
        }
        case 19:
        case 20:
            ExitLevelFromPauseMenu(self, 1, SCREEN_FADE_STYLE_SLOW);
            return;
        case 21:
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
            BeginLevelExit(1, SCREEN_FADE_STYLE_MAP);
            return;
        case 22:
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
            StartLevelFade((IdentityKey*)g_hideoutLevelKey, -1, SCREEN_FADE_STYLE_MAP);
            return;
        case 9:
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_CONFIRM_QUIT);
            return;
        case 5:
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_OPTIONS);
            return;
        case 23:
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_CONTROLS);
            return;
        }
        return;
    // Options: the card pages and the toggles, rebuilt in place so the cursor stays.
    case 23:
        switch (sel) {
        case 6:
            SetMemoryCardDisplayMode(&g_memoryCard, 1);
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NEW_GAME);
            return;
        case 7:
            SetMemoryCardDisplayMode(&g_memoryCard, 1);
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_LOAD_GAME);
            return;
        case 8:
            SetMemoryCardDisplayMode(&g_memoryCard, 1);
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_SAVE_GAME);
            return;
        case 13:
            TogglePadPatternSetting(g_saveData);
            {
                s32 keep;
                keep = self->cursor;
                BuildPauseMenuPage(self);
                self->cursor = keep;
            }
            return;
        case 15: {
            GameProgress* g = g_saveData;
            g->optionBits ^= 0x80;
            SilenceVolumeChannel3(g->optionBits & 0x80);
            {
                s32 keep;
                keep = self->cursor;
                BuildPauseMenuPage(self);
                self->cursor = keep;
            }
            return;
        }
        case 16: {
            GameProgress* g = g_saveData;
            g->optionBits ^= 0x40;
            ApplySoundOptionFlag(g->optionBits & 0x40);
            {
                s32 keep;
                keep = self->cursor;
                BuildPauseMenuPage(self);
                self->cursor = keep;
            }
            return;
        }
        case 14:
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_SCREEN_POSITION);
            return;
        case 23:
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_CONTROLS);
            return;
        }
        return;
    // Sprint beaten: play the goal movie once every goal is done, else leave to the map.
    case 27:
        if ((ComputeCompletedGoals() & LEVEL_FLAG_SPRINT) != 0) {
            FadeOutToGoalMovie(LEVEL_FLAG_SPRINT);
            return;
        }
        ExitLevelFromPauseMenu(self, 0, SCREEN_FADE_STYLE_MAP);
        return;
    // Game over and the sprint's "try again" pages: Yes (0) restarts the level, No leaves it.
    case 1:
    case 26:
    case 28:
    case 29:
    case 30:
        ExitLevelFromPauseMenu(self, (u32)sel < 1, SCREEN_FADE_STYLE_SLOW);
        return;
    // The race's "try again": the race walker goes on to the state for Yes (0x434) or No (0x435).
    case 25: {
        s32 a = self->walker;
        self->walker = 0;
        SetStateWalkerTarget((StateWalker*)a, sel == 0 ? 0x434 : 0x435);
        SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
        return;
    }
    // Really quit: save first (after the autosave notice the first time) when a slot is in use.
    case 2:
        if (sel == 0) {
            MemoryCard* b = &g_memoryCard;
            if (b->saveSlot != 0) {
                self->stage = 2;
                if ((g_saveData->optionBits & 0x100) == 0) {
                    SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_AUTOSAVE_NOTICE);
                } else {
                    SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_SAVING);
                    StartBackgroundJob(&g_backgroundJob, (void*)SaveGameToMemoryCardSlot, b);
                }
            } else {
                StartPauseMenuExitFade();
            }
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
            return;
        }
        SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
        return;
    // Controls: the three up/down inversions.
    case 31:
        switch (sel) {
        case 0x18: {
            g_saveData->optionBits ^= 0x200;
            s32 keep = self->cursor;
            BuildPauseMenuPage(self);
            self->cursor = keep;
            return;
        }
        case 0x19: {
            g_saveData->optionBits ^= 0x400;
            s32 keep = self->cursor;
            BuildPauseMenuPage(self);
            self->cursor = keep;
            return;
        }
        case 0x1A: {
            g_saveData->optionBits ^= 0x800;
            s32 keep = self->cursor;
            BuildPauseMenuPage(self);
            self->cursor = keep;
            return;
        }
        }
        return;
    // Overwrite? Yes saves to the picked slot.
    case 14:
        if (sel == 0) {
            goto c6030;
        }
        SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_NONE);
        return;
    // Unformatted card, no save file: Yes formats or creates it; No, like the notices, closes
    // the card dialogue and goes back to options from the save, new and load pages.
    case 4:
        if (sel == 0) {
            StartBackgroundJob(&g_backgroundJob, (void*)RunMemoryCardFormatJob, &g_memoryCard);
            SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_FORMATTING);
            return;
        }
        goto c5EC0;
    case 7:
        if (sel == 0) {
            StartBackgroundJob(&g_backgroundJob, (void*)CreateMemoryCardSaveFiles, &g_memoryCard);
            SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_CREATING_SAVE_FILE);
            return;
        }
        goto c5EC0;
    case 3:
    case 6:
    case 9:
    case 10:
    case 21:
    case 32:
    c5EC0: {
        s32 v;
        SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_NONE);
        SetMemoryCardDisplayMode(&g_memoryCard, 2);
        v = self->want[0];
        if (v == 0xB) {
            goto c5F08;
        }
        if (v < 0xB) {
            return;
        }
        if (v >= 0x12) {
            return;
        }
        if (v < 0x10) {
            return;
        }
    }
    case 24:
    c5F08:
        SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_OPTIONS);
        return;
    // New game: only a free slot starts one there.
    case 16: {
        CardSlot* e = &g_cardSlots[sel];
        if (e->totalTime == 0.0f) {
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
            g_memoryCard.saveSlot = e;
            ApplyMemoryCardImage(&g_memoryCard);
            ResumeAtSavedLevel();
            return;
        }
        StartSoundEffect(0x7B, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        return;
    }
    case 17:
        SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
        g_memoryCard.saveSlot = &g_cardSlots[sel];
        ApplyMemoryCardImage(&g_memoryCard);
        ResumeAtSavedLevel();
        return;
    // Save game: a free slot saves at once, a used one asks to overwrite.
    case 11: {
        CardSlot* e;
        u32 p;
        p = sel * sizeof(CardSlot);
        p += (u32)g_cardSlots;
        e = (CardSlot*)p;
        g_memoryCard.pickedSlot = e;
        if (e->totalTime == 0.0f) {
        c6030:
            MemoryCard* b;
            b = &g_memoryCard;
            b->saveSlot = b->pickedSlot;
            self->stage = 0xB;
            if ((g_saveData->optionBits & 0x100) == 0) {
                SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_AUTOSAVE_NOTICE);
            } else {
                SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_SAVING);
                StartBackgroundJob(&g_backgroundJob, (void*)SaveGameToMemoryCardSlot, b);
            }
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
            return;
        }
        SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_CONFIRM_OVERWRITE);
        return;
    }
    // Erase? Yes erases the slot.
    case 18:
        if (sel == 0) {
            StartBackgroundJob(&g_backgroundJob, (void*)WriteSelectedMemoryCardSlot, &g_memoryCard);
            SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_ERASING);
            return;
        }
        SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_NONE);
        return;
    case 13:
        SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_NONE);
        return;
    // The autosave notice is seen: save now, for whichever action asked.
    case 20: {
        g_saveData->optionBits |= 0x100;
        s32 v = self->stage;
        switch (v) {
        case 2:
        case 0xB:
            SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_SAVING);
            break;
        case -1:
            SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_NONE);
            g_cyclingGlyphElement.vt->show(&g_cyclingGlyphElement);
            break;
        }
        StartBackgroundJob(&g_backgroundJob, (void*)SaveGameToMemoryCardSlot, &g_memoryCard);
        return;
    }
    }
}

// Backs out of the page on view (Triangle, Start, "Back"): to the page before it, closing the
// menu from the main page, or from options when it was opened from the title or the map.
void CancelPauseMenuPage(PauseMenu* self)
{
    switch (self->page) {
    case 0:
        SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
        break;
    case 23:
        if ((u32)(g_elementStack.resumeState - 1) < 2) {
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
            break;
        }
        SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_PAUSED);
        break;
    // Screen position: put the picture back where it was.
    case 24: {
        DisplayPositionRegs* g = &g_displayRegisters;
        s32 v = ConvertFloatToU32(g_screenAdjustSavedX);
        DisplayReg64 a = g->displayRegB;
        DisplayReg32 b = g->displayRegA;
        a.lo = v;
        b.lo = v;
        g->displayRegB = a;
        g->displayRegA = b;
        s32 w = ConvertFloatToU32(g_screenAdjustSavedY);
        a.mid = w;
        b.mid = w;
        g->displayRegB = a;
        g->displayRegA = b;
        SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_OPTIONS);
        break;
    }
    case 2:
        SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_PAUSED);
        break;
    case 13:
        SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_NONE);
        break;
    case 11:
    case 16:
    case 17:
    case 31:
        SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_OPTIONS);
        break;
    case 14:
    case 18:
        SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_NONE);
        break;
    }
}

// The style above is built by the static initialiser GCC writes here (ConstructMenuBoxStyle), and its
// _GLOBAL_$I$ (ConstructMenuBoxStyleAtStartup) follows the 16 bytes the linker left of two layout setters this
// file wrote out after it (tools/compile.py moves the block there).
LINKER_REMNANT_AFTER_INIT(func_001963A8);
