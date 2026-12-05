// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
#include "pal_screen_element.h"
// StartPathFollower, PAL's definition: starts the placed object, its links, heading, state walker,
// engine sounds and partner as US does (config/names/main/path_follower.tsv), at PAL's addresses.
// PAL: the tally captions' target and own count are at 0x574 and 0x58C (US 0x264, 0x27C).

// Starts a path follower (StartPathFollower, as US's).
void StartPathFollower(PathFollower* self)
{
    BaseObject* listeners[16];
    s32 engineBSound;
    s32 engineASound;
    s32 slideSound;
    StartPlacedObject(self);
    ResolveObjectLinks(self, 0x14, g_pathFollowerLinks);
    // Face along its placed forward axis
    self->targetHeading = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
    if (self->walkerGraph != 0) {
        StateWalker* walker = CreateStateWalker((StateGraph*)self->walkerGraph, self, -1, 0);
        self->walker = walker;
        SetStateWalkerTarget(walker, self->kind == 1 ? 0x484 : 0x384);
    }
    // The engine and slide loops of the level's sound bank (the first engine's by `enabled`),
    // each at a slightly different pitch. The shared tail is a goto target: a flag tested after
    // the switch, and the start calls in an inline helper per case, both compile differently.
    switch (g_currentWorld->soundBank) {
    case 3:
        engineBSound = self->enabled ? 0x1D2 : 0x1AD;
        engineASound = 0x1BB;
        slideSound = 0x1AF;
        goto startSounds;
    case 5:
        engineBSound = self->enabled ? 0x2A6 : 0x280;
        engineASound = 0x27F;
        slideSound = 0x27D;
        goto startSounds;
    case 6:
        engineBSound = self->enabled ? 0x2DE : 0x2DC;
        engineASound = 0x2DB;
        slideSound = 0x2DD;
    startSounds:
        StartSoundEffect(engineBSound, (PlayingSound**)self->engineSoundB, self, 0, 6000.0f, 1000.0f, 1.0f, 0.0f, 0.5f, 0, 0);
        StartSoundEffect(engineASound, (PlayingSound**)self->engineSoundA, self, 0, 6000.0f, 1000.0f, 1.0f, 0.0f, 0.5f, 0, 0);
        StartSoundEffect(slideSound, (PlayingSound**)self->slideSound, self, 0, 6000.0f, 1000.0f, 1.0f, 0.0f, 0.5f, 0, 0);
        {
            f32 pitchOffset = RandomFloatInRange(-0.1f, 0.1f);
            self->slidePitchOffset = self->engineBPitchOffset = self->engineAPitchOffset = self->fB98 = pitchOffset;
        }
        break;
    default:
        break;
    }
    // Its partner, the object of id 7 in the world, which it can reach within 200
    {
        void* partner = FindFirstObjectById(g_currentWorld, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, 7, self);
        if (partner != 0) {
            self->data.pickupReachRadius = 200.0f;
            self->partner = partner;
            self->data.pickupReachObject = (PlacedObject*)partner;
        }
    }
    // Kind 1 counts on the tally captions and hears the objects of mode 0x426.
    if (self->kind == 1) {
        s32 count = GatherObjectsByMode(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD, 0x426, 0, 0x10, listeners);
        for (s32 i = 0; i < count; i++) {
            listeners[i]->desc->addListener(listeners[i], self);
        }
        // Each caption counts its own value, from 0
        PalCounterCaption* firstCaption = (PalCounterCaption*)&g_firstTallyCaption;
        PalCounterCaption* secondCaption = (PalCounterCaption*)&g_secondTallyCaption;
        ((U32P*)&firstCaption->own)->v = 0;
        ((U32P*)&secondCaption->own)->v = 0;
        firstCaption->target = &firstCaption->own;
        secondCaption->target = &secondCaption->own;
    }
    // Note where each wheel was placed
    for (s32 i = 0; i < 4; i++) {
        FollowerObjectSlot* wheel = &self->wheels[i];
        wheel->placedPos = wheel->obj->pos;
    }
    ResetPathFollower(self);
}
