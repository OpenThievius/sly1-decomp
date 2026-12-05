// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the element's fields from color on sit 0x310 later; the commentary record is not taken
// from the level entry, whose credits are at offset 8, and the prompt is text id 0xAA.
void SetupScreenElementText(PalScreenElement* self);
void SetScreenElementScale(PalScreenElement* self, f32 scale);
void SetScreenElementHoldTime(PalScreenElement* self, f32 seconds);
void SetBestTimeState(PalSprintCaption* self, s32 newState);
const char* GetTextTableEntry(s32 id);

// Sets up the commentary prompt element, as US's InitCommentaryPromptElement.
void InitCommentaryPromptElement(PalSprintCaption* self)
{
    PalLevelEntry* entry;

    SetupScreenElementText(self);
    // The level's entry supplies the sprint time and the credits when the world has none.
    entry = (PalLevelEntry*)FindLevelEntry(CurrentLevelKey());
    if (entry) {
        if (entry->timerDuration != 0.0f) {
            g_currentWorld->timerDuration = entry->timerDuration;
        }
        if (g_currentWorld->creditsText == 0 || !GetStringLength((const char*)g_currentWorld->creditsText)) {
            g_currentWorld->creditsText = (void*)entry->credits;
        }
    }
    if (IsFontLoaded(CAPTION_FRAME_FONT)) {
        self->frame = &g_commentaryFrameStyle;
        self->frame->font = GetFontById(CAPTION_FRAME_FONT);
    }
    SetScreenElementScale(self, 0.6f);
    *(s32*)&self->color = (s32)CAPTION_COLOR;
    // The sprint is on offer once unlocked; a level whose sprint is beaten prompts for its
    // commentary while some is left.
    if (IsSprintUnlocked(g_currentWorld, CurrentLevelKey())) {
        SetBestTimeState(self, SPRINT_CAPTION_STATE_AVAILABLE);
    } else {
        SetBestTimeState(self, SPRINT_CAPTION_STATE_OFF);
    }
    if (g_currentLevel->bits & LEVEL_FLAG_SPRINT) {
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
