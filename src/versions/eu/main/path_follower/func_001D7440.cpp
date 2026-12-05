// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
#include "pal_screen_element.h"
// StartPathFollower, PAL's definition: starts the placed object, its links, heading, state walker,
// engine sounds and partner as US does (config/names/main/path_follower.tsv), at PAL's addresses.
// PAL: the tally captions' target and own count are at 0x574 and 0x58C (US 0x264, 0x27C).

// Starts a path follower (StartPathFollower, as US's).
void StartPathFollower(PathFollower* self)
{
    BaseObject* buf[16];
    s32 id0;
    s32 id1;
    s32 id2;
    StartPlacedObject(self);
    ResolveObjectLinks(self, 0x14, g_pathFollowerLinks);
    self->targetHeading = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
    if (self->walkerGraph != 0) {
        StateWalker* v = CreateStateWalker((StateGraph*)self->walkerGraph, self, -1, 0);
        self->walker = v;
        SetStateWalkerTarget(v, self->kind == 1 ? 0x484 : 0x384);
    }
    // The engine and slide loops of the level's sound bank (the first engine's by `enabled`),
    // each at a slightly different pitch.
    switch (g_currentWorld->soundBank) {
    case 3:
        id0 = self->enabled ? 0x1D2 : 0x1AD;
        id1 = 0x1BB;
        id2 = 0x1AF;
        goto spawn;
    case 5:
        id0 = self->enabled ? 0x2A6 : 0x280;
        id1 = 0x27F;
        id2 = 0x27D;
        goto spawn;
    case 6:
        id0 = self->enabled ? 0x2DE : 0x2DC;
        id1 = 0x2DB;
        id2 = 0x2DD;
    spawn:
        StartSoundEffect(id0, (PlayingSound**)self->engineSoundB, self, 0, 6000.0f, 1000.0f, 1.0f, 0.0f, 0.5f, 0, 0);
        StartSoundEffect(id1, (PlayingSound**)self->engineSoundA, self, 0, 6000.0f, 1000.0f, 1.0f, 0.0f, 0.5f, 0, 0);
        StartSoundEffect(id2, (PlayingSound**)self->slideSound, self, 0, 6000.0f, 1000.0f, 1.0f, 0.0f, 0.5f, 0, 0);
        {
            f32 r = RandomFloatInRange(-0.1f, 0.1f);
            self->slidePitchOffset = self->engineBPitchOffset = self->engineAPitchOffset = self->fB98 = r;
        }
        break;
    default:
        break;
    }
    {
        void* c = FindFirstObjectById(g_currentWorld, 0x104, 7, self);
        if (c != 0) {
            self->data.pickupReachRadius = 200.0f;
            self->partner = c;
            self->data.pickupReachObject = (PlacedObject*)c;
        }
    }
    // Kind 1 counts on the tally captions and hears the objects of mode 0x426.
    if (self->kind == 1) {
        s32 n = GatherObjectsByMode((self->world), 0x105, 0x426, 0, 0x10, buf);
        for (s32 i = 0; i < n; i++) {
            buf[i]->desc->addListener(buf[i], self);
        }
        PalCounterCaption* boxA = (PalCounterCaption*)&g_firstTallyCaption;
        PalCounterCaption* boxB = (PalCounterCaption*)&g_secondTallyCaption;
        ((U32P*)&boxA->own)->v = 0;
        ((U32P*)&boxB->own)->v = 0;
        boxA->target = &boxA->own;
        boxB->target = &boxB->own;
    }
    for (s32 k = 0; k < 4; k++) {
        FollowerObjectSlot* s = &self->wheels[k];
        s->placedPos = s->obj->pos;
    }
    ResetPathFollower(self);
}
