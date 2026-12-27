// SPDX-License-Identifier: CC0-1.0
// The caption speakers (CaptionSpeaker): their set-up and the state graph each walks.
#include "common.h"
#include "base_object.h"
#include "caption_speaker.h"
#include "shapes.h"
#include "vu0.h"
#include "object_finder.h"
#include "pose_source.h"
#include "state_walker.h"
#include "functions/placed_object.h"
#include "functions/state_walker.h"
#include "functions/object_finder.h"
#include "functions/caption_speaker.h"

// CaptionSpeaker's init method: an untinted caption, the defaults of its portrait window and close-up,
// and no state graph yet.
void InitCaptionSpeaker(CaptionSpeaker* self)
{
    InitPlacedObject(self);
    self->color.word = COLOR_UNTINTED;
    self->portraitFieldOfView = 0.5f;
    self->portraitDistance = 400.0f;
    self->portraitPlace.x = 0.5f;
    self->portraitPlace.y = 0.5f;
    self->closeUpScreenX = 0.3f;
    self->closeUpScreenY = 0.5f;
    Vu0::Q(self->portraitLightOffset) = Vu0::FromFloats(0.0f, 0.0f, 50.0f);
    Vu0::Q(self->closeUpLightOffset) = Vu0::FromFloats(100.0f, 80.0f, 50.0f);
    self->stateGraphId = OBJECT_ID_NONE;
}

// CaptionSpeaker's start method: starts its state graph and takes it out of the drawn world.
void StartCaptionSpeaker(CaptionSpeaker* self)
{
    StartPlacedObject(self);
    SetCaptionSpeakerStateGraph(self, self->stateGraphId);
    self->desc->removeFromParent(self);
}

// Sets the state graph the speaker walks, by the id of one of its descendants, and starts walking
// it; an id that names none leaves it without.
void SetCaptionSpeakerStateGraph(CaptionSpeaker* self, s32 id)
{
    DestroyAndClearStateWalker(&self->stateWalker);
    BaseObject* target = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_DESCENDANTS,
                                             id, self);
    self->unusedStateGraph = target;
    if (target) {
        self->stateWalker = CreateStateWalker((StateGraph*)target, self, STATE_WALKER_KEY_NONE,
                                              ANIMATION_PLAYER_FOLLOW_CURVES);
    }
    self->stateGraphId = id;
}
