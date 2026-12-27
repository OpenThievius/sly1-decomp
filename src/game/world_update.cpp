// SPDX-License-Identifier: CC0-1.0
// The world's update each frame, and the checksum of the game's code that runs along with it.
#include "common.h"
#include "crc32.h"
#include "list_iter.h"
#include "list_walk.h"
#include "base_object.h"
#include "placed_object.h"
#include "controllable.h"
#include "world.h"
#include "game_clock.h"
#include "pad_record.h"
#include "functions/material_animator.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/triggered_effect.h"
#include "functions/object_fade.h"
#include "functions/sound_system.h"
#include "functions/world_contacts.h"
#include "functions/activation_group.h"
#include "functions/placed_object.h"
#include "functions/animation.h"
#include "functions/controllable.h"
#include "functions/world.h"
#include "functions/world_builtins.h"
#include "functions/math_helpers.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/object_list.h"
#include "functions/pad_input.h"
#include "functions/world_update.h"
#include "link_symbols.h"

// The checksum in progress: the next word, the bytes left and the CRC so far.
u32* g_memoryChecksumCursor;
s32 g_memoryChecksumRemaining;
u32 g_memoryChecksumValue;

// The checksum starts one word into the executable and takes this many words a frame.
#define MEMORY_CHECKSUM_START ((u32*)(CODE_START_ADDRESS + 4))
#define MEMORY_CHECKSUM_WORDS_PER_FRAME 32

// How fast the world's brightness follows its target, down and up.
RampProfile g_brightnessFallRamp = { 2.0f, 0.0f, 0.1f, 0.0f };
RampProfileHead g_brightnessRiseRamp = { 1.0f, 0.0f, 0.1f };

// Set once a pass of the checksum found the code changed.
s32 g_memoryChecksumFailed = 0;

// Checks a little more of the game's code against changes, once a frame. The executable carries the
// word that brings the CRC-32 of the whole range to 0, so a pass that ends with any other value
// marks the check failed; no further pass starts after that.
void StepMemoryChecksum(void)
{
    if (g_memoryChecksumFailed == 0 && g_memoryChecksumRemaining == 0) {
        g_memoryChecksumCursor = MEMORY_CHECKSUM_START;
        g_memoryChecksumRemaining = (s32)g_memoryChecksumLength;
        g_memoryChecksumValue = CRC32_INITIAL;
    }
    if (g_memoryChecksumRemaining == 0) {
        return;
    }
    u32* cursor = g_memoryChecksumCursor;
    s32 bytesLeft = g_memoryChecksumRemaining;
    u32 crc = g_memoryChecksumValue;
    // Fold this frame's words into the running CRC, low byte first.
    for (s32 i = 0; i < MEMORY_CHECKSUM_WORDS_PER_FRAME && bytesLeft > 0; i++) {
        u32 word = *cursor;
        bytesLeft -= sizeof(*cursor);
        cursor++;
        crc = Crc32AddByte(g_crc32Table, crc, (u8)word);
        crc = Crc32AddByte(g_crc32Table, crc, (u8)(word >> 8));
        crc = Crc32AddByte(g_crc32Table, crc, (u8)(word >> 16));
        crc = Crc32AddByte(g_crc32Table, crc, (u8)(word >> 24));
    }
    g_memoryChecksumCursor = cursor;
    g_memoryChecksumValue = crc;
    g_memoryChecksumRemaining = bytesLeft;
    if (bytesLeft == 0 && crc != 0) {
        g_memoryChecksumFailed = 1;
    }
}

// Updates a list of root objects with everything under them.
static inline void UpdateObjectTreeList(ObjectList* list, f32 dt)
{
    ListWalk walk(list);
    while (PlacedObject* root = NextInList<PlacedObject>(&walk)) {
        UpdateObjectTree(root, dt);
    }
}

// Updates a list of animation players.
static inline void UpdateAnimationPlayerList(ObjectList* list, f32 dt)
{
    ListWalk walk(list);
    while (AnimationPlayer* player = NextInList<AnimationPlayer>(&walk)) {
        UpdateAnimationPlayer(player, dt);
    }
}

// Moves a list of object fades on.
static inline void StepObjectFadeList(ObjectList* list, f32 dt)
{
    ListWalk walk(list);
    while (ObjectFade* fade = NextInList<ObjectFade>(&walk)) {
        StepObjectFade(fade, dt);
    }
}

// The part of the world's update that runs on game time and stops with it: the controlled object's
// input, the groups that wake or sleep by their distance to the camera, the awake object trees,
// the animation players and the fades, then the delayed effect bursts, the sounds and the queued calls.
void UpdateWorldGameTime(World* self, f32 dt)
{
    StepMemoryChecksum();
    Controllable* controlled = GetActiveControllable();
    if (controlled) {
        const ControllableDescriptor* desc = controlled->descriptor();
        if (desc->control) {
            // Only what the player drives gets the real pad.
            PadRecord* pad = (g_padRouting & PAD_ROUTING_PLAYER) ? &g_padRecord : &g_blankPadRecord;
            desc->control(controlled, pad, dt);
        }
    }
    UpdateWorldObjectLists(self);
    UpdateObjectTreeList(&self->activeRoots, dt);
    UpdateAnimationPlayerList(&self->animationPlayers, dt);
    StepObjectFadeList(&self->gameClockFades, dt);
    DispatchDelayedEffectBursts(self);
    UpdateSoundSystem();
    RunQueuedCalls(self);
}

// Saves the position of every part of every updated object as its previous one, before anything moves it. A part
// whose swept contact hit last frame keeps the position it was swept from for one more frame.
void SavePreviousPartPositions(World* self)
{
    ListFrame frame;
    for (Collider* object = (Collider*)self->updatedObjects.head; object; object = (Collider*)object->updatedLink.next) {
        for (Collider* part = object->firstPart(); part; part = part->nextPart()) {
            if (!part->hasSweptContact) {
                part->descriptor()->savePreviousPosition(part);
            }
            part->hasSweptContact = 0;
        }
    }
}

// Moves a list of root objects.
static inline void MoveRootList(ObjectList* list, f32 dt)
{
    ListWalk walk(list);
    while (PlacedObject* root = NextInList<PlacedObject>(&walk)) {
        root->descriptor()->move(root, dt, 0);
    }
}

// The part of the world's update that runs on the step clock and so goes on while the game is
// paused: the object trees, animation players and fades listed for it, then the moves of its root
// objects, then the queued calls.
void UpdateWorldStepClock(World* self, f32 dt)
{
    if (dt == 0.0f) {
        return;
    }
    UpdateObjectTreeList(&self->stepClockRoots, dt);
    UpdateAnimationPlayerList(&self->stepClockAnimationPlayers, dt);
    StepObjectFadeList(&self->stepClockFades, dt);
    MoveRootList(&self->stepClockRoots, dt);
    RunQueuedCalls(self);
}

// Moves the world's brightness toward its target.
void UpdateWorldBrightness(World* self, f32 dt)
{
    f32 brightness = self->brightness;
    f32 target = self->brightnessTarget;
    if (target < brightness) {
        self->brightness = ApproachValueWithRamp(brightness, target, dt, &g_brightnessFallRamp.ramp, NULL);
    } else if (brightness < target) {
        self->brightness = ApproachValueWithRamp(brightness, target, dt, &g_brightnessRiseRamp, NULL);
    }
}

// Moves the awake bodies.
static inline void MoveWorldBodies(World* self)
{
    ListWalk walk(&self->updatedObjects);
    while (Collider* body = NextInList<Collider>(&walk)) {
        if (body->descriptor()->updateBody) {
            body->descriptor()->updateBody(body, g_gameClock.dt);
        }
    }
}

// Counts how long the awake roots have been at rest. One that has rested long enough falls asleep
// (SolveColliderGroups skips it).
static inline void CountRestFrames(World* self)
{
    ListWalk walk(&self->activeRoots);
    while (PlacedObject* root = NextInList<PlacedObject>(&walk)) {
        if (root->restFrames < REST_FRAMES_SETTLED) {
            if (IsObjectTreeAtRest(root)) {
                root->restFrames++;
            } else {
                ResetRootRestFrames(root);
            }
        }
    }
}

// Tells the objects' scripts what they touch.
static inline void NotifyWorldContacts(World* self)
{
    ListWalk walk(&self->updatedObjects);
    while (Collider* body = NextInList<Collider>(&walk)) {
        body->descriptor()->notifyContactHandlers(body);
        if (body->tracksTouching) {
            UpdateTouchingParts(body);
        }
    }
}

// Releases the animation players that ended this frame.
static inline void ReleaseEndedAnimationPlayers(World* self)
{
    ListWalk walk(&self->endedAnimationPlayers);
    while (AnimationPlayer* player = NextInList<AnimationPlayer>(&walk)) {
        RecycleEndedAnimationPlayer(player);
    }
}

// The world's update, once a frame. It takes its times from the game clock, not from dt. The step clock's part, the
// screen elements, the release of ended animation players, the camera and the brightness run every frame; the rest
// only while game time passes.
void UpdateWorld(World* self, f32 dt)
{
    UpdateWorldStepClock(self, g_gameClock.step);
    if (g_gameClock.dt != 0.0f) {
        UpdateWorldGameTime(self, g_gameClock.dt);

        // Move the bodies: the contacts they start the frame with, then the first half of the solve.
        SavePreviousPartPositions(self);
        UpdateWorldContacts(self, 0);
        SolveColliderGroups(self, SOLVE_HALF_STEP, g_gameClock.dt);
        MoveWorldBodies(self);

        // The contacts that caused, and the solve that takes the bodies apart again.
        UpdateWorldContacts(self, 1);
        SolveColliderGroups(self, SOLVE_VELOCITY | SOLVE_DEPTH, g_gameClock.dt);

        CountRestFrames(self);
        NotifyWorldContacts(self);
        RunDueDelayedScriptCalls(self, g_gameClock.dt);
        RunQueuedCalls(self);
        StepAnimators(g_gameClock.dt);
    }
    UpdateWorldHud(self);
    ReleaseEndedAnimationPlayers(self);
    UpdateCamera(g_camera, 1, g_gameClock.dt);
    UpdateWorldBrightness(self, g_gameClock.step);
}
