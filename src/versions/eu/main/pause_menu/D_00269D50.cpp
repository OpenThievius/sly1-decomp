// SPDX-License-Identifier: CC0-1.0
// PAL: 35 pages, their titles text ids (0x53 to 0x74, then 0xBD), where US has 33 with pointers
// to the strings. Page 0x21 lists the languages (D_eu_0026B510, filled by PAL's
// BuildPauseMenuPage, 0x1943D8) and page 0x22 is a message page of PAL's own.
extern s32 D_eu_0026B510[];
MenuPage g_pauseMenuPages[35] = {
    { (char*)0x53, 1.0f, 1.0f, 1, 8, g_pauseMenuItems },  // US: "Paused"
    { (char*)0x54, 1.0f, 1.0f, 0, 2, g_yesNoItems },  // US: "Game Over. Try again?"
    { (char*)0x55, 1.0f, 1.0f, 0, 2, g_yesNoItems },  // US: "Really Quit?"
    { (char*)0x56, 0.7f, 1.0f, 1, 1, g_messagePageItems },  // US: "There is no Memory Card (PS2) inserted in Mem..."
    { (char*)0x57, 0.7f, 1.0f, 0, 2, g_yesNoItems },  // US: "The Memory Card (PS2) in Memory Card Slot 1 i..."
    { (char*)0x58, 0.7f, 1.0f, 1, 0, 0 },  // US: "Formatting the Memory Card (PS2) in Memory Ca..."
    { (char*)0x59, 0.7f, 1.0f, 1, 1, g_messagePageItems },  // US: "An error occurred while formatting the Memory..."
    { (char*)0x5A, 0.7f, 1.0f, 0, 2, g_yesNoItems },  // US: "No Sly Cooper Save File on the Memory Card (P..."
    { (char*)0x5B, 0.7f, 1.0f, 1, 0, 0 },  // US: "Creating the Sly Cooper Save File on the Memo..."
    { (char*)0x5C, 0.7f, 1.0f, 1, 1, g_messagePageItems },  // US: "An error occurred while creating the Sly Coop..."
    { (char*)0x5D, 0.7f, 1.0f, 1, 1, g_messagePageItems },  // US: "The Memory Card (PS2) inserted in Memory Card..."
    { (char*)0x5E, 1.0f, 0.7f, 1, 4, g_cardSlotItems },  // US: "Save Game"
    { (char*)0x5F, 0.7f, 1.0f, 1, 0, 0 },  // US: "Saving...  Please do not turn off your system..."
    { (char*)0x60, 1.0f, 1.0f, 1, 1, g_messagePageItems },  // US: "Game Saved"
    { (char*)0x61, 0.7f, 1.0f, 0, 2, g_yesNoItems },  // US: "Do you want to overwrite this game?"
    { (char*)0x62, 0.7f, 1.0f, 1, 1, g_messagePageItems },  // US: "An error occurred while writing to the Sly Co..."
    { (char*)0x63, 1.0f, 0.7f, 1, 4, g_cardSlotItems },  // US: "New Game"
    { (char*)0x64, 1.0f, 0.7f, 1, 4, g_cardSlotItems },  // US: "Load Game"
    { (char*)0x65, 0.7f, 1.0f, 0, 2, g_yesNoItems },  // US: "Do you want to erase this game?"
    { (char*)0x66, 0.7f, 1.0f, 1, 0, 0 },  // US: "Erasing...  Please do not turn off your syste..."
    { (char*)0x67, 0.7f, 1.0f, 1, 1, g_messagePageItems },  // US: "When the following icon appears, your progres..."
    { (char*)0x68, 0.7f, 1.0f, 1, 1, g_messagePageItems },  // US: "The Memory Card (PS2) in Memory Card Slot 1 w..."
    { (char*)0x69, 0.8f, 1.0f, 1, 0, 0 },  // US: "The disc was removed  Please insert the Sly C..."
    { (char*)0x6A, 1.0f, 1.0f, 1, 9, g_optionsMenuItems },  // US: "Options"
    { (char*)0x6B, 0.8f, 1.0f, 1, 0, 0 },  // US: "&2T&. : Cancel &2+&. : Move &2X&. : Accept"
    { (char*)0x6C, 1.0f, 1.0f, 0, 2, g_yesNoItems },  // US: "Try again?"
    { (char*)0x6D, 1.0f, 1.0f, 0, 2, g_yesNoItems },  // US: "Try again?"
    { (char*)0x6E, 0.8f, 1.0f, 0, 1, g_messagePageItems },  // US: "CONGRATULATIONS!  You have beaten the Master..."
    { (char*)0x6F, 0.8f, 1.0f, 0, 2, g_yesNoItems },  // US: "TIME EXPIRED  Would you like to retry the Mas..."
    { (char*)0x70, 0.8f, 1.0f, 0, 2, g_yesNoItems },  // US: "CONGRATULATIONS!  You beat your best Master T..."
    { (char*)0x71, 0.8f, 1.0f, 0, 2, g_yesNoItems },  // US: "You didn't beat your best Master Thief Sprint..."
    { (char*)0x72, 1.0f, 0.8f, 1, 4, g_controlsMenuItems },  // US: "Controls"
    { (char*)0x73, 1.0f, 1.0f, 1, 1, g_messagePageItems },  // US: "Please insert a Memory Card (PS2) in Memory C..."
    { (char*)0x74, 1.0f, 1.0f, 1, 8, D_eu_0026B510 },
    { (char*)0xBD, 1.0f, 1.0f, 1, 1, g_messagePageItems },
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
    { 1, { 0x96, 0x0 } },  // a language [inference]
    { 1, { 0x97, 0x0 } },  // a language [inference]
    { 1, { 0x98, 0x0 } },  // a language [inference]
    { 1, { 0x99, 0x0 } },  // a language [inference]
    { 1, { 0x9A, 0x0 } },  // a language [inference]
    { 1, { 0x9B, 0x0 } },  // a language [inference]
    { 1, { 0x9C, 0x0 } },  // a language [inference]
};
