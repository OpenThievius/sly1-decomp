// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the element's fields from color on sit 0x310 later; the commentary record is not taken
// from the level entry, whose credits are at offset 8, and the prompt is text id 0xAA.
void SetupScreenElementText(PalScreenElement* self);
void SetScreenElementScale(PalScreenElement* self, f32 v);
void SetScreenElementHoldTime(PalScreenElement* self, f32 v);
void SetBestTimeState(PalSprintCaption* self, s32 n);
const char* GetTextTableEntry(s32 id);

// Sets up the commentary prompt element, as US's InitCommentaryPromptElement.
void InitCommentaryPromptElement(PalSprintCaption* self)
{
    PalLevelEntry* e;

    SetupScreenElementText(self);
    // The level's entry supplies the sprint time and the credits when the world has none.
    e = (PalLevelEntry*)FindLevelEntry((g_saveData->episodeIndex << 8) | g_saveData->levelIndex);
    if (e) {
        if (e->timerDuration != 0.0f) {
            g_currentWorld->timerDuration = e->timerDuration;
        }
        if (g_currentWorld->creditsText == 0 || !GetStringLength((const char*)g_currentWorld->creditsText)) {
            g_currentWorld->creditsText = (void*)e->credits;
        }
    }
    if (IsFontLoaded(2)) {
        self->frame = &g_commentaryFrameStyle;
        self->frame->font = GetFontById(2);
    }
    SetScreenElementScale(self, 0.6f);
    *(s32*)&self->color = (s32)0xDF7F7F7Fu;
    // The sprint is on offer once unlocked; a level with bit 8 (its sprint beaten [inference])
    // prompts for its commentary while some is left.
    if (IsSprintUnlocked(g_currentWorld, (g_saveData->episodeIndex << 8) | g_saveData->levelIndex)) {
        SetBestTimeState(self, SPRINT_CAPTION_STATE_AVAILABLE);
    } else {
        SetBestTimeState(self, SPRINT_CAPTION_STATE_OFF);
    }
    if (g_currentLevel->bits & 8) {
        if (CommentaryRecord::differs((CommentaryRecord*)g_currentWorld->commentaryRecord)) {
            self->vt->setText((ScreenElement*)self, GetTextTableEntry(0xAA));
            SetScreenElementHoldTime(self, 5.0f);
            self->vt->show((ScreenElement*)self);
            self->pressed = 1;
        } else {
            self->pressed = 0;
        }
    } else {
        self->pressed = 0;
    }
    self->f270 = 0;
}
