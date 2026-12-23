// SPDX-License-Identifier: CC0-1.0
// The controllables: the list of the enabled ones and the active one, which the player's pad drives,
// and the methods they share: the Lucky Charms they wear and lose, the treasure keys they take and
// the step sequences shown over them.
#include "common.h"
#include "game_clock.h"
#include "button_code.h"
#include "controllable.h"
#include "shapes.h"
#include "world.h"
#include "step_sequence.h"
#include "screen_element.h"
#include "camera.h"
#include "game_progress.h"
#include "pad_record.h"
#include "effect.h"
#include "effect_spawner.h"
#include "vu0.h"
#include "object_message.h"
#include "object_finder.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/camera_controller.h"
#include "functions/collider.h"
#include "functions/effect_spawner.h"
#include "functions/matrix.h"
#include "functions/pad_input.h"
#include "functions/placed_object.h"
#include "functions/step_sequence.h"
#include "functions/sound_system.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/world.h"
#include "functions/effect.h"
#include "functions/game_clock.h"
#include "functions/game_progress.h"
#include "functions/global_tables.h"
#include "functions/memory_move.h"
#include "functions/player.h"
#include "functions/screen_element_set.h"
#include "functions/controllable.h"
#include "libm.h"
#include "level_data_ids.h"
#include "unaligned_word.h"

// The most controllables the list holds.
#define CONTROLLABLE_CAPACITY 16

// Either skips a running step sequence, or replays the last one.
#define STEP_SKIP_BUTTONS (PAD_BUTTON_L1 | PAD_BUTTON_R1)

// How far apart the points of a key's trail are.
#define TRAIL_POINT_SPACING 5.0f

// Sly's object id in every level.
#define PLAYER_OBJECT_ID 5

static inline s32 ClampInt(s32 v, s32 lo, s32 hi)
{
    if (v < lo) {
        return lo;
    }
    if (hi < v) {
        return hi;
    }
    return v;
}

// Whether x, y and z are all zero, give or take 0.0001.
static inline s32 IsZeroVector(const u128& v)
{
    return fabsf(Vu0::ToFpuFloat(v)) < 0.0001f && fabsf(Vu0::ToFloatY(v)) < 0.0001f
        && fabsf(Vu0::ToFloatZ(v)) < 0.0001f;
}

RampProfileHead g_cameraFocusHeightRamp = { 1000.0f, 10.0f, 1.0f };
s32 g_activeControllableIndex = -1;
// The Lucky Charm that a hit costs, drawn as an effect: how it spins. FinishControllableHit sets the
// object it shows.
SpawnEffectParams g_lostCharmEffectParams = { EFFECT_KIND_DEBRIS, -1, { 0 }, { 1.0f, 2.0f, 0.0f },
                                             { 1.0f, 2.0f }, NULL, NULL, NULL, 1, 0.0f, { 0 } };

// The pickup collector while no controllable is active: pickups have nothing to fly to.
static PickupCollector g_defaultPickupCollector = {
    0, NULL, { NULL, NULL, NULL }, 0.0f, NULL, { NULL, NULL, NULL, NULL },
    { NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL }, 0, *(Quad16*)&g_zeroVector, NULL
};
// How that charm moves: it is thrown straight up at 1000 to 1200, falls, and fades out over its 2 seconds.
SpawnMotion g_lostCharmSpawnData = {
    { 1000.0f, 1200.0f }, 1.0f, { 0 }, { 0.0f, 0.0f, -1750.0f }, -0.5f, 0.0f, { 0 }, *(Quad16*)&g_unitZVector, 0,
    { 0.0f, 0.0f }, 1, 0.5f, 2.0f, { 0.0f, 0.0f }, { 0.0f, 0.0f }, { 0 }, { 1.0f, -1.0f, 0.0f }
};
s32 g_controllableCount;
Controllable* g_controllables[CONTROLLABLE_CAPACITY];

// Sets a controllable up as it is made: enabled, with pickups flying to the object itself.
void InitControllable(Controllable* self)
{
    InitCollider(self);
    self->collector.pickupReachObject = self;
    self->collector.pickupReachActive = 1;
    SetControllableEnabled(self, 1);
}

// A copy of a disabled controllable is enabled and disabled again, which takes it off the list.
void CopyControllable(Controllable* self, Controllable* src)
{
    CopyCollider(self, src);
    if (self->enabled != 0) {
        return;
    }
    self->enabled = 1;
    SetControllableEnabled(self, 0);
}

// Leaving a liquid stops the splash sound, and a key that has landed leaves the list of keys in
// flight.
void HandleControllableNotification(Controllable* self, s32 kind, void* arg)
{
    HandlePlacedObjectNotification(self, kind, arg);
    switch (kind) {
    case OBJECT_NOTIFY_CONTACT_ENDED:
        EndPlayingSound(self->splashSound, 0);
        break;
    case OBJECT_NOTIFY_EFFECT_ENDED:
        for (s32 i = 0; i < self->collector.keyInFlightCount; i++) {
            if (self->collector.keysInFlight[i] == arg) {
                self->collector.keysInFlight[i] = NULL;
                break;
            }
        }
        break;
    }
}

// The camera follows the active controllable; when it stops being active its camera controllers go.
void HandleControllableActivation(Controllable* self, s32 active)
{
    if (active) {
        self->focusPoint = self->worldPos;
        PushCameraController(g_camera, CAMERA_PRIORITY_FOLLOW, &g_camera->followController, self, NULL);
        return;
    }
    for (s32 key = CAMERA_PRIORITY_FOLLOW; key <= CAMERA_PRIORITY_TARGET; key++) {
        RemoveCameraControllers(g_camera, CAMERA_MATCH_PRIORITY | CAMERA_MATCH_TARGET, key, NULL, self, NULL);
    }
}

// The pose the camera follows. Its focus rises and falls with a ramp, so that the camera does not
// bounce with every step, except when the camera snaps; or it stays put while holdFocus is set.
void CaptureControllablePose(Controllable* self, f32 dt, ColliderPose* pose)
{
    CaptureColliderPose(self, dt, pose);
    if (self->holdFocus != 0) {
        pose->position = self->focusPoint;
        return;
    }
    if (g_camera->snapping == 0) {
        pose->position.z = ApproachValueWithRamp(self->focusPoint.z, self->worldPos.z, dt, &g_cameraFocusHeightRamp, NULL);
    }
    self->focusPoint = pose->position;
}

// The player may move the camera around it.
s32 IsControllableCameraFree(Controllable* self)
{
    return 1;
}

// Makes a controllable the active one unless it already is.
void ActivateControllableUnlessActive(Controllable* self)
{
    if (self != GetActiveControllable()) {
        ActivateControllable(self);
    }
}

// Nothing hits it under the invincibility code or while a scene holds the pad.
s32 IsControllableImmuneToHit(Controllable* self, s32 kind)
{
    if ((g_buttonCodeFlags & BUTTON_CODE_FLAG_INVINCIBLE) || IsPadSelectFlagHeld(self->world)) {
        return 1;
    }
    return 0;
}

// Takes no hits.
s32 ApplyHitToControllable(Controllable* self, HitRequest* request)
{
    return 0;
}

s32 GetControllableHitPhase(Controllable* self)
{
    return HIT_PHASE_NONE;
}

// Script property getter: its hit phase.
void StoreControllableHitPhase(Controllable* self, s32* out)
{
    *out = self->descriptor()->getHitPhase(self);
}

// Starts a key scene (a KeySceneStart): a collected key (other) flies into its hand in time with the
// clip of taking it.
void StartControllableKeyScene(Controllable* self, s32 start, PlacedObject* other)
{
    switch (start) {
    case KEY_SCENE_START_COLLECTED: {
        if (!self->collector.keyAnimation) {
            return;
        }
        Effect* key = CreateEffect(EFFECT_KIND_KEY_FLIGHT, NULL);
        self->collector.keysInFlight[0] = key;
        self->collector.keyInFlightCount = 1;
        if (key) {
            key->vt->init(key, &other->worldPos, 1.0f, NULL);
            AddEffectListener(key, self);
            key->life = GetAnimationMarkerTime(self->collector.keyAnimation, ANIMATION_MARKER_KEYS_RETURN_END);
            key->object = self->collector.trailSources[0];
            key->acceleration = other->world->gravity;
            key->source = other;
        }
        self->descriptor()->setKeySceneMode(self, KEY_SCENE_MODE_COLLECTING);
        break;
    }
    case KEY_SCENE_START_UNUSED:
        self->descriptor()->setKeySceneMode(self, KEY_SCENE_MODE_UNUSED);
        break;
    }
}

// Changes the KeySceneMode; the modes with a key trail start a new one.
void SetControllableKeySceneMode(Controllable* self, s32 mode)
{
    if (self->keySceneMode != mode) {
        self->keySceneMode = mode;
        if (mode == KEY_SCENE_MODE_COLLECTING || mode == KEY_SCENE_MODE_UNLOCKING) {
            Vu0::Q(self->collector.keyTrailPoint) = Vu0::Zero();
        }
    }
}

// Returns the active controllable, or null.
Controllable* GetActiveControllable()
{
    s32 index = g_activeControllableIndex;
    if (index < 0) {
        return NULL;
    }
    return g_controllables[index];
}

// Returns the active controllable, else the player when he is enabled, else the first of the list, else null.
Controllable* GetCurrentControllable(void)
{
    Controllable* current = GetActiveControllable();
    if (!current && g_player && g_player->enabled != 0) {
        current = g_player;
    }
    if (!current && g_controllableCount != 0) {
        current = g_controllables[0];
    }
    return current;
}

// Returns the index of a controllable in the list, or -1.
s32 FindControllableIndex(Controllable* obj)
{
    for (s32 i = 0; i < g_controllableCount; i++) {
        if (obj == g_controllables[i]) {
            return i;
        }
    }
    return -1;
}

// Lists an enabled controllable that is in the world with no parent. When the list is full, Sly still
// gets in, in the place of the first.
void AddToControllableList(Controllable* self)
{
    if (self->enabled == 0) {
        return;
    }
    if (self->parent) {
        return;
    }
    if (!IsObjectAttached(self)) {
        return;
    }
    if (FindControllableIndex(self) >= 0) {
        return;
    }
    s32 count = g_controllableCount;
    if ((u32)count < CONTROLLABLE_CAPACITY) {
        g_controllables[count] = self;
        g_controllableCount = count + 1;
    } else if (self->id == PLAYER_OBJECT_ID && !g_player) {
        g_controllables[0] = self;
    }
}

// Takes a controllable off the list, and stops it first if it is the active one.
void RemoveFromControllableList(Controllable* self)
{
    s32 index = FindControllableIndex(self);
    if (index < 0) {
        return;
    }
    if (index == g_activeControllableIndex) {
        ActivateControllableByIndex(-1);
    }
    s32 count = g_controllableCount;
    MoveMemory(&g_controllables[index], &g_controllables[index + 1],
               (count - index) * sizeof(g_controllables[0]) - sizeof(g_controllables[0]));
    if (index < g_activeControllableIndex) {
        g_activeControllableIndex--;
    }
    g_controllableCount--;
}

void RegisterControllable(Controllable* self)
{
    RegisterCollider(self);
    AddToControllableList(self);
}

void UnregisterControllable(Controllable* self)
{
    UnregisterCollider(self);
    RemoveFromControllableList(self);
}

// Hands control to the controllable at index in the list (-1 for none): the old one is told that it is
// no longer active, then the new one that it is, each with the other.
void ActivateControllableByIndex(s32 index)
{
    if (index == g_activeControllableIndex) {
        return;
    }
    if (g_activeControllableIndex >= 0) {
        Controllable** slot = &g_controllables[g_activeControllableIndex];
        (*slot)->colliderFlags &= ~COLLIDER_FLAG_ACTIVE_CONTROLLABLE;
        const ControllableDescriptor* desc = (*slot)->descriptor();
        Controllable* next = index >= 0 ? g_controllables[index] : NULL;
        desc->handleActivation(*slot, 0, next);
    }
    s32 old = g_activeControllableIndex;
    g_activeControllableIndex = index;
    if (index >= 0) {
        Controllable** slot = &g_controllables[index];
        (*slot)->colliderFlags |= COLLIDER_FLAG_ACTIVE_CONTROLLABLE;
        const ControllableDescriptor* desc = (*slot)->descriptor();
        Controllable* prev = old >= 0 ? g_controllables[old] : NULL;
        desc->handleActivation(*slot, 1, prev);
    }
}

// Enables or disables a controllable. An enabled one is listed and may be made active.
void SetControllableEnabled(Controllable* self, s32 enabled)
{
    if (self->enabled == enabled) {
        return;
    }
    self->enabled = enabled;
    if (enabled) {
        AddToControllableList(self);
    } else {
        RemoveFromControllableList(self);
    }
}

// Makes a controllable the active one, or makes none active when it is not listed.
void ActivateControllable(Controllable* self)
{
    ActivateControllableByIndex(FindControllableIndex(self));
}

// Returns the pickup collector of the active controllable, which says where pickups fly to.
PickupCollector* GetActivePickupCollector()
{
    Controllable* active = GetActiveControllable();
    if (active) {
        return &active->collector;
    }
    return &g_defaultPickupCollector;
}

// Any sequence may start, and have its replay offered.
void GetControllableSequencePermissions(Controllable* self, StepSequence* sequence, s32* permissions)
{
    permissions[1] = 1;
    permissions[0] = 1;
}

// Raises the Binocucom screen with the sequence's text.
void ShowSequenceOnBinocucomScreen(Controllable* self, StepSequence* sequence)
{
    BinocucomScreen* screen = &g_binocucomScreen;
    STORE_POINTER(&screen->sequence, sequence);
    PushStackElement(&g_elementStack, &g_binocucomScreen);
}

// L1 or R1 skips the rest of the step sequence that is running, once it has been played in full
// before, or replays the one the replay prompt offers.
void HandleStepSequenceSkipButtons(Controllable* self, PadRecord* pad)
{
    if (IsTopCameraController(&g_camera->idleController)) {
        return;
    }
    PadRecord* routedPad = (g_padRouting & PAD_ROUTING_SCREENS) ? &g_padRecord : &g_blankPadRecord;
    StepSequence* sequence = g_binocucomScreen.sequence;
    if (sequence && sequence->state == SEQUENCE_STATE_RUNNING && sequence->buttonSkipBlocked == 0
        && (routedPad->pressed & STEP_SKIP_BUTTONS) != 0 && *sequence->playedSlot != 0) {
        SkipRemainingSteps(sequence);
    } else if ((pad->pressed & STEP_SKIP_BUTTONS) != 0 && g_replayPromptElement.owner) {
        SetStepSequenceState(g_replayPromptElement.owner, SEQUENCE_STATE_WAITING);
    }
    ClearPadPressedBits(pad, STEP_SKIP_BUTTONS);
}

// Shows the charms the save counts, and the trail of a key that is flying or held to a lock.
void UpdateControllable(Controllable* self, f32 dt)
{
    UpdateCollider(self, dt);

    s32 shown = ClampInt(g_saveData->luckyCharms, 0, 2);

    for (s32 i = 0; i < CHARM_DISPLAY_COUNT; i++) {
        BaseObject* display = self->collector.charmDisplays[i];
        if ((self->flags & PLACED_FLAG_HIDDEN) == 0 && i == shown) {
            if (display) {
                display->desc->addToParent(display);
            }
        } else if (display) {
            display->desc->removeFromParent(display);
        }
    }

    if (self->keySceneMode == KEY_SCENE_MODE_COLLECTING || self->keySceneMode == KEY_SCENE_MODE_UNLOCKING) {
        EmitControllableKeyTrail(self);
    }
}

// The end of a hit that a Lucky Charm took: the charm is lost, and seen to break.
void FinishControllableHit(Controllable* self)
{
    s32 infinite = g_buttonCodeFlags & BUTTON_CODE_FLAG_INFINITE_CHARMS;
    if (infinite == 0) {
        s32 charms = g_saveData->luckyCharms - 1;
        g_saveData->luckyCharms = infinite < charms ? charms : 0;
    }

    // The broken charm drops from the anchor, or a charm is thrown up from it as an effect
    PlacedObject* lossObject = self->charmLossObject;
    if (lossObject) {
        Mat3 upright;
        lossObject->desc->addToParent(lossObject);
        lossObject->desc->reparent(lossObject, NULL);
        RotateMatrixUpright(&self->collector.charmAnchor->worldRot, NULL, &upright);
        lossObject->descriptor()->setPosition(lossObject, &self->collector.charmAnchor->worldPos);
        lossObject->descriptor()->setRotation(lossObject, &upright);
        lossObject->descriptor()->setVelocity(lossObject, &g_zeroVector);
        lossObject->descriptor()->setSpin(lossObject, &g_zeroVector);
        Animation* animation = (Animation*)FindFirstObjectById(self->world, OBJECT_SEARCH_DESCENDANTS,
                                                               CHARM_LOSS_ANIMATION_ID, lossObject);
        if (animation) {
            CreateAnimationPlayerForObject(animation, lossObject, 0.0f, 1.0f, 0, NULL);
        }
    } else {
        PlacedObject* charmDisplay = self->collector.charmDisplays[1];
        if (charmDisplay) {
            g_lostCharmEffectParams.shownObject = charmDisplay;
            SpawnEffectsAt(&self->collector.charmAnchor->worldPos, &g_unitZVector, 1, &g_lostCharmEffectParams,
                           &g_lostCharmSpawnData, NULL, NULL);
        }
    }
}

// Adds this frame's stretch to the trail of the key: behind the object that holds it, or behind each
// key in flight. The world's trail sink is sent a point for every TRAIL_POINT_SPACING units.
void EmitControllableKeyTrail(Controllable* self)
{
    Vec4 from[KEY_EFFECT_CAPACITY];
    Vec4 to[KEY_EFFECT_CAPACITY];
    ObjectMessage msg;
    Vec4 segmentStart;
    Vec4 segmentEnd;
    BaseObject* sink = self->world->keyedObjects[WORLD_KEYED_TRAIL_SINK];
    s32 count;
    if (sink) {
        PlacedObject* target = NULL;
        PlacedObject** sources = self->collector.trailSources;
        for (u32 k = 0; k < KEY_TRAIL_SOURCE_CAPACITY; k++) {
            if (sources[k] && IsObjectAttached(sources[k])) {
                target = sources[k];
                break;
            }
        }
        if (target) {
            // One segment, from the last point sent; a new trail starts where the key is
            count = 1;
            if (IsZeroVector(Vu0::Q(self->collector.keyTrailPoint))) {
                from[0] = target->worldPos;
            } else {
                Vu0::Q(from[0]) = Vu0::Q(self->collector.keyTrailPoint);
            }
            to[0] = target->worldPos;
        } else {
            count = 0;
            for (s32 k = 0; k < self->collector.keyInFlightCount; k++) {
                Effect* key = self->collector.keysInFlight[k];
                if (key && g_gameClock.time >= key->start) {
                    from[count] = key->prevPos;
                    to[count] = key->pos;
                    count++;
                }
            }
        }
        // A point for every TRAIL_POINT_SPACING units along each segment, and one at its end
        msg.flags = SPAWN_MESSAGE_POINT;
        for (s32 i = 0; i < count; i++) {
            segmentStart = from[i];
            segmentEnd = to[i];
            f32 length = Vu0::Distance(segmentStart, segmentEnd);
            f32 step;
            if (length < 0.0001f) {
                step = 1.0f;
            } else {
                step = TRAIL_POINT_SPACING / length;
            }
            for (f32 t = step; t < 1.0f; t += step) {
                Vu0::Q(msg.point) = Vu0::MulXSum(Vu0::Vec::Of(segmentStart), Vu0::Vec::Scalar(1.0f - t),
                                                 Vu0::Vec::Of(segmentEnd), Vu0::Vec::Scalar(t)).q;
                sink->desc->receiveMessage(sink, &msg);
            }
            Vu0::V(msg.point) = Vu0::Vec::Of(segmentEnd);
            sink->desc->receiveMessage(sink, &msg);
            Vu0::Q(self->collector.keyTrailPoint) = Vu0::Q(segmentEnd);
        }
    }
}

// Enemies hunt the active controllable itself.
Controllable* GetControllableEnemyTarget(Controllable* self)
{
    return self;
}
