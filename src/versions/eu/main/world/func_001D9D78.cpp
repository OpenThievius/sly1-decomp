// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
#include "pal_screen_element.h"
// PAL's ControlPathFollower: the two tally captions' own counts are at 0x58C (US 0x27C).

// Class 0x19's pad control: the heading from the stick, and driven by the pad (mode 2) the
// speed from the stick and Square's action by kind; a zone's speed limit; then the contest by
// kind: a race's place among the vehicles, or a tally contest's end.
void ControlPathFollower(PathFollower* self, PadRecord* pad, f32 dt)
{
    // The heading: toward the stick (camera-relative), or kept as it is; the path drives it in
    // mode 1
    if (self->mode != PATH_FOLLOWER_MODE_PATH) {
        if (0.0f < pad->stickMagnitude) {
            ComputeCameraRelativeStickHeading(g_camera, pad, 0, &self->targetHeading);
        } else {
            self->targetHeading = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
        }
    }
    // Driven by the pad: the speed from the stick (cut when the movie checksum failed), and Square
    // for the kind's action
    if (self->mode == PATH_FOLLOWER_MODE_PAD) {
        self->targetSpeed = self->maxSpeed * pad->stickMagnitude;
        if (g_movieChecksumFailed != 0) {
            self->targetSpeed = self->targetSpeed * 0.4f;
        }
        if ((pad->flags & PAD_BUTTON_SQUARE) != 0) {
            ClearPadPressedBits(pad, PAD_BUTTON_SQUARE);
            switch (self->kind) {
            case PATH_FOLLOWER_KIND_RACE:
                // A nitro, at most one per g_nitroCooldown; with none, a refusal sound
                if (self->nitros > 0 && g_nitroCooldown < g_gameTime - self->nitroTime) {
                    UseNitro(self);
                    StartSoundEffect(SOUND_NITRO_BOOST, 0, 0, 0, 0.0f, 0.0f, 2.0f, -0.25f, 0.0f, 0, 0);
                } else {
                    StartSoundEffect(SOUND_NITRO_REFUSED, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
                }
                break;
            case PATH_FOLLOWER_KIND_TALLY:
                // Its walker's Square state; it may push every body again
                if (self->walkerGraph != 0) {
                    SetStateWalkerTarget((StateWalker*)self->walker, PATH_FOLLOWER_WALKER_KEY_SQUARE);
                    self->pushedCount = 0;
                }
                break;
            case PATH_FOLLOWER_KIND_PLAIN:  // nothing to do: retail's compare tree has the case
                break;
            }
        }
    }
    HandleStepSequenceSkipButtons(self, pad);
    // A zone limits the speed
    if (self->activeZone != 0) {
        self->targetSpeed = self->activeZone->maxSpeed <? self->targetSpeed;
    }
    // The contest, by kind
    switch (self->kind) {
    // A race: while it is on, the place from the vehicles ahead, changed at most twice a second
    case PATH_FOLLOWER_KIND_RACE: {
        StateGraph* graph = (StateGraph*)FindFirstObjectById(self->world, OBJECT_SEARCH_WORLD, RACE_GRAPH_ID, 0);
        if (graph != 0) {
            s32 key = GetRaceWalkerKey((StateWalker*)graph->walkers.head);
            if (key <= RACE_KEY_RIVAL_FINISHED) {
                if (key >= RACE_KEY_RACING && 0.5f < g_gameClock.time - self->placeChangeTime && self->path != 0) {
                    PathFollower* vehicles[16];
                    s32 vehicleCount = GatherObjectsById(self->world, OBJECT_SEARCH_WORLD, CLASS_PATH_FOLLOWER, 0, 16, vehicles);
                    s32 place = 1;
                    for (s32 i = 0; i < vehicleCount; i++) {
                        if (self != vehicles[i] && IsPathFollowerAhead(vehicles[i], self) != 0) {
                            place++;
                        }
                    }
                    if (place != self->place || vehicleCount != self->placeCount) {
                        self->place = place;
                        self->placeCount = vehicleCount;
                        self->placeChangeTime = g_gameClock.time;
                    }
                }
            }
        }
        break;
    }
    // A tally contest: the first tally to reach the goal wins the race; the second loses it and
    // raises the assist level
    case PATH_FOLLOWER_KIND_TALLY: {
        StateGraph* graph = (StateGraph*)FindFirstObjectById(self->world, OBJECT_SEARCH_WORLD, RACE_GRAPH_ID, 0);
        if (graph != 0) {
            StateWalker* walker = (StateWalker*)graph->walkers.head;
            if (GetRaceWalkerKey(walker) == RACE_KEY_RACING) {
                if (((PalCounterCaption*)&g_firstTallyCaption)->own >= g_pathFollowerTallyGoal) {
                    SetStateWalkerTarget(walker, RACE_KEY_WON);
                } else if (((PalCounterCaption*)&g_secondTallyCaption)->own >= g_pathFollowerTallyGoal) {
                    SetStateWalkerTarget(walker, RACE_KEY_LOST);
                    RaiseAssistForFailure(&g_assistController, 1.0f);
                }
            }
        }
        break;
    }
    case PATH_FOLLOWER_KIND_PLAIN:  // as above
        break;
    }
}
