// SPDX-License-Identifier: CC0-1.0
// The world: its set-up and teardown, its load from the level file, its queued calls and records, the searches
// of its colliders, its default lights, and the lines drawn in it. The built-ins scripts call on it are in
// world_builtins.cpp.
#include "common.h"
#include "collider_wake.h"
#include "unaligned_word.h"
#include "class_id.h"
#include "button_code.h"
#include "vu0.h"
#include "float_bits.h"
#include "sound_level.h"
#include "list_iter.h"
#include "chicken_hunt.h"
#include "screen_element.h"
#include "shapes.h"
#include "camera.h"
#include "effect.h"
#include "world.h"
#include "queued_call.h"
#include "game_progress.h"
#include "buffered_stream.h"
#include "script_value.h"
#include "light.h"
#include "delayed_effect_burst.h"
#include "object_group.h"
#include "bee.h"
#include "rat.h"
#include "dart.h"
#include "path_curve_object.h"
#include "pickup.h"
#include "scope_marker.h"
#include "functions/material.h"
#include "functions/base_object.h"
#include "functions/light.h"
#include "functions/camera.h"
#include "functions/aim_spot.h"
#include "functions/collider_contact.h"
#include "functions/display.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/script_entries.h"
#include "functions/pad_input.h"
#include "functions/game_progress.h"
#include "functions/raccoon_logo.h"
#include "functions/leap_target_point.h"
#include "functions/climbable.h"
#include "functions/object_loading.h"
#include "functions/screen_element.h"
#include "functions/script_machine.h"
#include "functions/slot_pool.h"
#include "functions/controllable.h"
#include "functions/sneak_targets.h"
#include "functions/world_contacts.h"
#include "point_object.h"
#include "functions/curve_segment.h"
#include "functions/buffered_stream.h"
#include "functions/assist_controller.h"
#include "functions/object_list.h"
#include "functions/element_stack.h"
#include "pose_source.h"
#include "playing_sound.h"
#include "texture_projector.h"
#include "security_device.h"
#include "particle_system.h"
#include "state_walker.h"
#include "disc_file_key.h"
#include "list_walk.h"
#include "functions/sound_system.h"
#include "functions/sprint_commentary.h"
#include "functions/game_clock.h"
#include "functions/draw_requests.h"
#include "functions/memory_set.h"
#include "functions/player.h"
#include "functions/step_sequence.h"
#include "functions/script_value.h"
#include "functions/world.h"
#include "scalar_math.h"
#include "level_data_ids.h"
#include "math_constants.h"
#include "particle_chunk.h"
#include "screen_flash.h"

struct RaccoonLogo;

// How many points of a curve DrawProjectedCurve draws lines between.
#define PROJECTED_CURVE_SAMPLES 10

// How many copies FillPickupDropPool makes of the first object of a class.
struct ClassCopyCount {
    s32 classId;
    s32 count;
};

// How many spare coins and lucky charms FillPickupDropPool makes.
#define SPARE_COIN_COUNT 35
#define SPARE_LUCKY_CHARM_COUNT 5

// A new world's gravity (World::gravity), without and with the low-gravity button code.
#define GRAVITY_Z -1500.0f
#define LOW_GRAVITY_Z -900.0f

// In seconds (World::hourglassVanishTime, World::sprintDuration).
#define DEFAULT_HOURGLASS_VANISH_TIME 15.0f
#define DEFAULT_SPRINT_DURATION 180.0f

// The bodies a world holds before IsWorldBodyLimitReached refuses colliders.
#define WORLD_BODY_LIMIT 247

// The helpers LoadWorld creates for the effects: owners for the effects that need one of their own,
// and particle systems.
#define POOLED_EFFECT_OWNER_COUNT 10
#define POOLED_PARTICLE_SYSTEM_COUNT 40

// The four World::allowedVaultRewards bits above VAULT_REWARD_CLUE_BOTTLE_MAGNET, which no reward
// uses; a new world allows them too.
#define VAULT_REWARD_SPARE_BITS 0x3C0000

#ifdef VERSION_EU
// The game's text in the language of the loaded world, a wide string per entry (LoadTextTable).
u16** g_textTableEntries = NULL;
#endif
// The lights of a level that has none of its own (CreateDefaultLights): the kinds to make one of,
// and their settings.
#define LIGHT_KIND_BIT(kind) (1 << (kind))
s32 g_defaultLightKinds = LIGHT_KIND_BIT(LIGHT_KIND_DIRECTIONAL);
Vec4 g_defaultLightColor = { 0.0f, 255.0f, 255.0f, 0.0f };
f32 g_defaultLightBrightAngle = 0;
f32 g_defaultLightMidLevel = 255.0f;
f32 g_defaultLightMidAngle = 240.0f;
f32 g_defaultLightDarkLevel = 0;
f32 g_defaultLightDarkAngle = 180.0f;
Vec4 g_defaultLightDirection = { -0.2f, 0.3f, -1.0f, 0.0f };
Vec4 g_defaultLightPosition = { 100.0f, -150.0f, 500.0f, 0.0f };
LightFalloff g_defaultPointLightRange = { 500.0f, 2500.0f };
LightFalloff g_defaultSquareSpotLightRange = { 500.0f, 2500.0f };
LightFalloff g_defaultRoundSpotLightRange = { 500.0f, 2500.0f };
#ifdef VERSION_EU
// The key GetWorldVoiceKey returns for an id past the loaded ones.
DiscFileKey g_emptyVoiceKey = { 0 };
#endif
// The six planes of the clip volume, which ClipSegmentToPlanes keeps a segment inside of.
Vec4 g_clipVolumePlanes[] = {
    { 1.0f, 0.0f, 0.0f, 1.0f }, { -1.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, 1.0f, 0.0f, 1.0f },
    { 0.0f, -1.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 1.0f, 1.0f }, { 0.0f, 0.0f, -1.0f, 1.0f }
};
World* g_currentWorld = NULL;
// Whether the level's scripts were written with their debug strings, which the loaders then skip.
u32 g_scriptStreamHasDebugInfo = 0;
// The level's image data and its header (ReadLevelFileHeader, ReadLevelImageData).
u8* g_levelImageData = NULL;
#ifdef VERSION_EU
// The number of entries of g_textTableEntries.
s32 g_textTableCount = 0;
#endif
s32 g_levelImageDataWanted = 0;
s32 g_levelImageDataSize = 0;
s32 g_levelImageDataKey = 0;
s32 g_levelImageTailBytes = 0;
#ifdef VERSION_EU
// The disc file keys of the level's voices, which LoadWorld reads (GetWorldVoiceKey).
#define WORLD_VOICE_KEY_COUNT 14
DiscFileKey* g_worldVoiceKeys[WORLD_VOICE_KEY_COUNT] = { NULL };
#endif

// Sets up the lists that find objects by id.
void InitWorldHashLists(World* self)
{
    for (u32 i = 0; i < ARRAY_COUNT(self->hashLists); i++) {
        SetListLinkOffset(&self->hashLists[i], offsetof(BaseObject, nextHashed));
    }
}

// Sets up a new world: its pools of records, its lists and its default settings.
void InitWorld(World* self)
{
    InitObject(self);
    SetIopChannel2Setting(self, 0, 0);
    self->sweepAxes = (SweepAxis*)AllocateFrontMemory(SWEEP_AXIS_COUNT * sizeof(SweepAxis));
    self->contactPairFlags = (u8*)AllocateZeroedFrontMemory(WORLD_CONTACT_TABLE_COUNT * WORLD_CONTACT_TABLE_COUNT);
    InitContactTables(self);
    InitSlotPool(&self->contactRowPool, sizeof(ContactRow), 1024);
    InitSlotPool(&self->contactPool, sizeof(BodyContact), 256);
    InitSlotPool(&self->colliderAttachmentPool, sizeof(ColliderAttachment), 128);
    InitSlotPool(&self->queuedCallPool, sizeof(QueuedCall), 1024);
    InitSlotPool(&self->effectPool, sizeof(Effect), 384);
    InitAlignedSlotPool(&self->particleChunkPool, sizeof(ParticleChunk), 128);
    InitSlotPool(&self->particleSecondEndPool, PARTICLE_CHUNK_CAPACITY * sizeof(ParticleSecondEnd), 32);
    InitSlotPool(&self->animationPlayerPool, sizeof(AnimationPlayer), 256);
    InitSlotPool(&self->poseSourcePool, sizeof(StoredPoseSource), 1024);    // the largest kind
    InitSlotPool(&self->playingSoundPool, sizeof(PlayingSound), 128);
    InitSlotPool(&self->soundLevelEntryPool, sizeof(SoundLevelEntry), 32);
    InitSlotPool(&self->stateWalkerPool, sizeof(StateWalker), 256);
    InitSlotPool(&self->projectorPool, sizeof(TextureProjector), 32);
    InitSlotPool(&self->delayedEffectBurstPool, sizeof(DelayedEffectBurst), 32);
    InitSlotPool(&self->touchedPartLinkPool, sizeof(TouchedPartLink), 128);
    InitSlotPool(&self->objectFadePool, sizeof(ObjectFade), 256);
    self->regroupObjects = (PlacedObject**)AllocateFrontMemory(WORLD_REGROUP_CAPACITY * sizeof(PlacedObject*));
    SetListLinkOffset(&self->rootObjects, offsetof(BaseObject, next));
    SetListLinkOffset(&self->rootPlacedObjects, offsetof(PlacedObject, rootListLink));
    SetListLinkOffset(&self->stepClockRoots, offsetof(PlacedObject, rootListLink));
    SetListLinkOffset(&self->activeRoots, offsetof(PlacedObject, activeRootLink));
    SetListLinkOffset(&self->updatedObjects, offsetof(Collider, updatedLink));
    SetListLinkOffset(&self->bodies, offsetof(Collider, bodyLink));
    SetListLinkOffset(&self->animationPlayers, offsetof(AnimationPlayer, next));
    SetListLinkOffset(&self->stepClockAnimationPlayers, offsetof(AnimationPlayer, next));
    SetListLinkOffset(&self->endedAnimationPlayers, offsetof(AnimationPlayer, next));
    SetListLinkOffset(&self->stateWalkers, offsetof(StateWalker, worldNext));
    SetListLinkOffset(&self->playingSounds, offsetof(PlayingSound, link));
    SetListLinkOffset(&self->soundLevelEntries, offsetof(SoundLevelEntry, link));
    SetListLinkOffset(&self->lights, offsetof(Light, nextLight));
    SetListLinkOffset(&self->projectors, offsetof(TextureProjector, next));
    SetListLinkOffset(&self->delayedEffectBursts, offsetof(DelayedEffectBurst, link));
    SetListLinkOffset(&self->objectGroups, offsetof(ObjectGroup, groupLink));
    SetListLinkOffset(&self->bees, offsetof(Bee, beeLink));
    SetListLinkOffset(&self->pickups, offsetof(Pickup, link));
    SetListLinkOffset(&self->rats, offsetof(Rat, ratLink));
    SetListLinkOffset(&self->ratHoles, offsetof(RatHole, holeLink));
    SetListLinkOffset(&self->darts, offsetof(Dart, dartLink));
    SetListLinkOffset(&self->spirePoints, offsetof(SpirePoint, link));
    SetListLinkOffset(&self->rails, offsetof(Rail, link));
    SetListLinkOffset(&self->perchCurves, offsetof(PerchCurve, link));
    SetListLinkOffset(&self->lasers, offsetof(Laser, laserLink));
    SetListLinkOffset(&self->activeParticleSystems, offsetof(ParticleSystem, next));
    SetListLinkOffset(&self->freeParticleSystems, offsetof(ParticleSystem, next));
    SetListLinkOffset(&self->gameClockFades, offsetof(ObjectFade, link));
    SetListLinkOffset(&self->stepClockFades, offsetof(ObjectFade, link));
    SetListLinkOffset(&self->chickenHuntAgents, offsetof(ChickenHuntAgent, listLink));
    SetListLinkOffset(&self->runningScreenFlashes, offsetof(ScreenFlash, link));
    SetWorldGravityZ(self, (g_buttonCodeFlags & BUTTON_CODE_FLAG_LOW_GRAVITY) ? LOW_GRAVITY_Z : GRAVITY_Z);
    self->fillColor.r = 0x10;
    self->fillColor.g = 0x10;
    self->fillColor.b = 0x40;
    self->ambientDarkLevel = 50.0f;
    self->soundBank = -1;
    self->levelMusicKey = NULL;
    self->hourglassVanishTime = DEFAULT_HOURGLASS_VANISH_TIME;
    self->sprintDuration = DEFAULT_SPRINT_DURATION;
    self->brightness = 1.0f;
    self->brightnessTarget = 1.0f;
    self->coinsEnabled = 1;
    self->allowedVaultRewards = VAULT_REWARD_ALL | VAULT_REWARD_INVISIBILITY
                                | VAULT_REWARD_CLUE_BOTTLE_MAGNET | VAULT_REWARD_SPARE_BITS;
}

// Tears down what the subsystems keep of a world before another one loads, and frees all of its
// memory.
void ResetWorldSubsystems(World* world)
{
    if (world) {
        ActivateControllableByIndex(-1);
        g_controllableCount = 0;
        g_player = NULL;
        g_padSelectFlags = 0;
        UpdatePadRouting();
        ClearCameraTrackedObjects(g_camera);
        ClearAimSpotList();
        ClearLeapTargetPointList();
        ClearClimbableList();
        ClearSneakTargetLists();
        StopAllSoundsAndWait();
        ResetGraphics();
        ShutDownScriptValuePools();
        ResetElementStack(&g_elementStack);
        ResetFrontMemory();
        g_camera = NULL;
        g_raccoonLogo = NULL;
        g_stepScale = 1.0f;
        g_waitingSequenceCount = 0;
        CounterCaption* coinCaption = &g_coinCountCaption;
        STORE_POINTER(&coinCaption->onDone, NULL);
        coinCaption->doneArg = NULL;
        TimerElement* timer = &g_timerElement;
        STORE_POINTER(&timer->onWarn, NULL);
        timer->onEnd = NULL;
    }
}

// Reads the level file's header: the size of the level's image data, which ends the file, and its
// key. The buffer for the data is taken at once: the image records read later point into it. As the
// first front allocation of a level it has the same address every time, so when the same level loads
// again (readImageData 0) its image data is still there, and the stream stops short of it.
void ReadLevelFileHeader(s32 readImageData, BufferedStream* stream)
{
    s32 size;
    s32 key;
    if (stream->mode == BUFFERED_STREAM_MODE_SECTORS) {
        if (readImageData == 0) {
            ReduceBufferedStreamBytesLeft(stream, g_levelImageTailBytes);
            stream->bytesToRead -= g_levelImageTailBytes;
        }
        size = ReadStreamS32(stream);
        key = ReadStreamS32(stream);
    } else {
        size = ReadStreamS32(stream);
        key = ReadStreamS32(stream);
        if (key != g_levelImageDataKey) {
            readImageData = 1;
        }
        if (readImageData == 0) {
            stream->bytesToRead = MaxInt(0, stream->bytesToRead - g_levelImageTailBytes);
        }
    }
    u8* data = (u8*)AllocateFrontMemory(size);
    g_levelImageDataKey = key;
    g_levelImageDataSize = size;
    g_levelImageData = data;
    g_levelImageDataWanted = readImageData;
}

// Reads the level's image data, the pixels and colors its image records point into, if
// ReadLevelFileHeader asked for it. Notes how much of the file is left there, for the next load of
// the same level to skip.
void ReadLevelImageData(BufferedStream* stream)
{
    if (g_levelImageDataWanted != 0) {
        g_levelImageTailBytes = stream->bytesToRead;
        AlignStreamPosition(stream, 16);
        ReadStreamBytes(stream, g_levelImageDataSize, g_levelImageData);
    }
}

// Sets the world's gravity vector to (0, 0, z).
void SetWorldGravityZ(World* self, f32 z)
{
    Vu0::Q(self->gravity) = Vu0::FromFloats(0.0f, 0.0f, z);
}

// Script built-in: sets a parameter of the level music.
void SetMusicParamBuiltin(void* unused, s32 index, s32 value)
{
    SetMusicParam(index, value);
}

// Script built-in: the value a parameter of the level music was last set to.
s32 GetMusicParamBuiltin(void* unused, s32 index)
{
    return GetMusicParam(index);
}

// Script built-in: reads a parameter of the level music back from the player.
void ReadBackMusicParamBuiltin(void* unused, s32 index, s32 value)
{
    ReadBackMusicParam(index, value);
}

// Whether a breakable may not let an object out because the world holds too many bodies already; one
// with the id it always releases (matchesId) comes out all the same.
s32 IsWorldBodyLimitReached(World* self, BaseObject* obj, u32 matchesId)
{
    return (obj->desc->flags & CLASS_FLAG_COLLIDER) && self->bodyCount >= WORLD_BODY_LIMIT && matchesId == 0;
}

// PopZeroedFreeSlot for a pool of T, zeroing the T alone and not the whole slot.
// Bug: with an empty pool it zeroes the memory at address 0 instead.
template <class T> static inline T* TakeZeroedSlot(FreeListPool* pool)
{
    T* slot = (T*)TakePoolSlot(pool);
    FillMemory(slot, 0, sizeof(T));
    return slot;
}

// Takes a collider attachment from the world's pool, zeroed.
ColliderAttachment* TakeColliderAttachment(World* self)
{
    return TakeZeroedSlot<ColliderAttachment>(&self->colliderAttachmentPool);
}

// Gives a chain of collider attachments, linked through nextOwn, back to the world.
void ReleaseColliderAttachments(World* self, ColliderAttachment* record)
{
    while (record) {
        ColliderAttachment* next = record->nextOwn;
        PushFreeSlot(&self->colliderAttachmentPool, record);
        record = next;
    }
}

// Takes a call record, a QueuedCall or an ObjectCallback, from the world's pool, zeroed.
void* TakeCallRecord(World* self)
{
    return TakeZeroedSlot<QueuedCall>(&self->queuedCallPool);
}

// Gives a chain of call records back to the world.
void ReleaseCallRecords(World* self, QueuedCall* node)
{
    while (node) {
        QueuedCall* next = node->next;
        PushFreeSlot(&self->queuedCallPool, node);
        node = next;
    }
}

// Queues a call unless the same one is waiting already.
void AppendQueuedCallOnce(World* self, QueuedCallFn fn, void* arg, s32 secondArg, s32 thirdArg)
{
    for (QueuedCall* call = self->queuedCallHead; call; call = call->next) {
        if (call->fn == fn && call->arg == arg && call->secondArg == secondArg && call->thirdArg == thirdArg) {
            return;
        }
    }
    AppendQueuedCall(self, fn, arg, secondArg, thirdArg);
}

// Queues a call of a function with three arguments for the next RunQueuedCalls.
void AppendQueuedCall(World* self, QueuedCallFn fn, void* arg, s32 secondArg, s32 thirdArg)
{
    QueuedCall* call = (QueuedCall*)TakeCallRecord(self);
    call->fn = fn;
    call->arg = arg;
    call->secondArg = secondArg;
    call->thirdArg = thirdArg;
    if (self->queuedCallTail) {
        self->queuedCallTail->next = call;
    } else {
        self->queuedCallHead = call;
    }
    self->queuedCallTail = call;
}

// Removes the queued calls whose fields named by the mask (QueuedCallMatch bits) equal the values
// given.
void RemoveQueuedCalls(World* self, u32 mask, QueuedCallFn fn, void* arg, s32 secondArg, s32 thirdArg)
{
    QueuedCall* prev = NULL;
    QueuedCall* removed = NULL;
    QueuedCall* next;
    for (QueuedCall* cur = self->queuedCallHead; cur; cur = next) {
        next = cur->next;
        for (s32 bit = QUEUED_CALL_MATCH_FN; bit < QUEUED_CALL_MATCH_THIRD_ARG << 1; bit <<= 1) {
            if (mask & bit) {
                switch (bit) {
                case QUEUED_CALL_MATCH_FN:
                    if (cur->fn != fn) {
                        goto keep;
                    }
                    break;
                case QUEUED_CALL_MATCH_ARG:
                    if (cur->arg != arg) {
                        goto keep;
                    }
                    break;
                case QUEUED_CALL_MATCH_SECOND_ARG:
                    if (cur->secondArg != secondArg) {
                        goto keep;
                    }
                    break;
                case QUEUED_CALL_MATCH_THIRD_ARG:
                    if (cur->thirdArg != thirdArg) {
                        goto keep;
                    }
                    break;
                }
            }
        }
        // It matches: move it to the removed chain.
        if (prev) {
            prev->next = next;
        } else {
            self->queuedCallHead = next;
        }
        if (!next) {
            self->queuedCallTail = prev;
        }
        cur->next = removed;
        removed = cur;
        continue;
    keep:
        prev = cur;
    }
    ReleaseCallRecords(self, removed);
}

// Runs the queued calls in order, including those they queue themselves.
void RunQueuedCalls(World* self)
{
    while (self->queuedCallHead) {
        QueuedCall* node = self->queuedCallHead;
        if (node == self->queuedCallTail) {
            self->queuedCallTail = NULL;
        }
        self->queuedCallHead = node->next;
        node->next = NULL;
        node->fn(node->arg, node->secondArg, node->thirdArg);
        ReleaseCallRecords(self, node);
    }
}

// Counts the delayed script calls down and evaluates those that are due. The variable
// scheduledCallsKey of the world's scope holds them, a list of (time left, expression) lists.
void RunDueDelayedScriptCalls(World* self, f32 elapsed)
{
    ScriptValue calls;
    ScriptValue lastResult;
    SetScriptSweepStart(&g_scriptCollector);
    LookupScriptVariable(self->scriptScope, self->scheduledCallsKey, 0, &calls);
    if (calls.tag != SCRIPT_TAG_LIST) {
        return;
    }
    // Count each entry down; run the ones that are due and blank them.
    ScriptCell* node;
    s32 anyDue = 0;
    for (node = calls.list; node; node = node->next) {
        ScriptCell* timeLeft = node->value.list;   // the entry: its time, then its expression
        f32 remaining = timeLeft->value.f - elapsed;
        if (remaining <= 0.0f) {
            anyDue = 1;
            lastResult = EvalScriptExpression(timeLeft->next, self->scriptScope);
            SetScriptValueTag(&node->value, SCRIPT_TAG_EMPTY_LIST);
        } else {
            SetScriptValueFloat(&timeLeft->value, remaining);
        }
    }
    if (!anyDue) {
        return;
    }
    // Drop the blanked entries and store the list back; a call may have added to it.
    LookupScriptVariable(self->scriptScope, self->scheduledCallsKey, 0, &calls);
    ScriptCell* head = calls.list;
    ScriptCell* prev = NULL;
    for (node = calls.list; node; node = node->next) {
        if (node->value.tag == SCRIPT_TAG_LIST) {
            prev = node;
        } else if (prev) {
            prev->next = node->next;
        } else {
            head = node->next;
        }
    }
    if (head != calls.list) {
        if (head) {
            SetScriptValueList(&calls, head);
        } else {
            SetScriptValueTag(&calls, SCRIPT_TAG_EMPTY_LIST);
        }
        AssignScriptVariable(self->scriptScope, self->scheduledCallsKey, &calls);
    }
}

// Takes a link for a part that touches a collider from the world's pool, zeroed.
TouchedPartLink* TakeTouchedPartLink(World* self)
{
    return TakeZeroedSlot<TouchedPartLink>(&self->touchedPartLinkPool);
}

// Gives a chain of those links back to the world.
void ReleaseTouchedPartLinks(World* self, TouchedPartLink* node)
{
    while (node) {
        TouchedPartLink* next = node->next;
        PushFreeSlot(&self->touchedPartLinkPool, node);
        node = next;
    }
}

// Makes copies of the source object ahead of time, as many as make up the total with it, and keeps
// them as the world's next batch for PopCloneFromBatch.
void PushCloneBatch(World* self, BaseObject* source, s32 total)
{
    CloneBatch batch;
    batch.count = total - 1;
    if (batch.count > 0) {
        batch.copies = (PlacedObject**)AllocateFrontMemory(batch.count * sizeof(PlacedObject*));
        for (s32 i = 0; i < batch.count; i++) {
            batch.copies[i] = (PlacedObject*)CreateObjectCopy(source, self, NULL);
        }
    }
    // Bug: the capacity is not checked, so a batch more than WORLD_CLONE_BATCH_CAPACITY is written past the array.
    self->cloneBatches[self->cloneBatchCount++] = batch;
}

// Takes a copy from one of the world's batches.
PlacedObject* PopCloneFromBatch(World* self, s32 index)
{
    CloneBatch* batch = &self->cloneBatches[index];
    batch->count--;
    return batch->copies[batch->count];
}

// Whether either of two bodies leaves the other out of its contacts.
static inline s32 DoBodiesIgnoreContact(Collider* a, Collider* b)
{
    s32 ignores = a->descriptor()->ignoresContact(a, b);
    if (!ignores) {
        ignores = b->descriptor()->ignoresContact(b, a);
    }
    return ignores;
}

// Collects the parts of the awake bodies whose bounding boxes touch the box between corner and
// otherCorner, for the collider skip: neither its own nor those of bodies it does not touch, and only
// the parts the filter takes, when there is one. The array (*out) is in back memory.
void GatherCollidersInBox(World* world, Collider* skip, Vec4* corner, Vec4* otherCorner,
                          ColliderFilterFn filter, void* arg, s32* count, Collider*** out)
{
    s32 size = world->colliderCount * sizeof(Collider*);
    ListWalk walk(&world->updatedObjects);
    *out = (Collider**)AllocateBackMemory(size);
    Collider** cursor = *out;
    if (!skip || (!skip->partUntouchable && !skip->body()->bodyUntouchable)) {
        Vec4 lo;
        Vec4 hi;
        ScopeMarker scope;
        Vu0::Q(lo) = Vu0::Min(Vu0::Q(*corner), Vu0::Q(*otherCorner));
        Vu0::Q(hi) = Vu0::Max(Vu0::Q(*corner), Vu0::Q(*otherCorner));
        Collider* body;
        while ((body = NextInList<Collider>(&walk))) {
            if (body == skip) {
                continue;
            }
            if (body->boundsMin.x > hi.x || body->boundsMax.x < lo.x
                || body->boundsMin.y > hi.y || body->boundsMax.y < lo.y
                || body->boundsMin.z > hi.z || body->boundsMax.z < lo.z) {
                continue;
            }
            if (body->body()->bodyUntouchable || (skip && DoBodiesIgnoreContact(skip, body))) {
                continue;
            }
            for (Collider* part = body->firstPart(); part; part = part->nextPart()) {
                if (filter) {
                    if (filter(arg, part) == 0) {
                        continue;
                    }
                } else if (part->partUntouchable) {
                    continue;
                }
                *cursor++ = part;
            }
        }
    }
    *count = cursor - *out;
}

// The same for the bodies whose bounding spheres touch a sphere.
void GatherCollidersInSphere(World* world, Collider* skip, f32 radius, Vec4* center,
                             ColliderFilterFn filter, void* arg, s32* count, Collider*** out)
{
    s32 size = world->colliderCount * sizeof(Collider*);
    ListWalk walk(&world->updatedObjects);
    *out = (Collider**)AllocateBackMemory(size);
    Collider** cursor = *out;
    if (!skip || (!skip->partUntouchable && !skip->body()->bodyUntouchable)) {
        Collider* body;
        while ((body = NextInList<Collider>(&walk))) {
            if (body == skip) {
                continue;
            }
            Vec4 offset;
            ScopeMarker scope;
            Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*center), Vu0::Q(body->worldPos));
            f32 distanceSquared = Vu0::ToFloat(Vu0::Dot(Vu0::Q(offset), Vu0::Q(offset)));
            f32 reach = radius + body->outerRadius;
            if (reach * reach < distanceSquared) {
                continue;
            }
            if (body->body()->bodyUntouchable || (skip && DoBodiesIgnoreContact(skip, body))) {
                continue;
            }
            for (Collider* part = body->firstPart(); part; part = part->nextPart()) {
                if (filter) {
                    if (filter(arg, part) == 0) {
                        continue;
                    }
                } else if (part->partUntouchable) {
                    continue;
                }
                *cursor++ = part;
            }
        }
    }
    *count = cursor - *out;
}

// Removes a contact table from the doubly linked list whose head is *head.
void UnlinkContactTable(BodyContactTable* table, BodyContactTable** head)
{
    if (table->next) {
        table->next->prev = table->prev;
    }
    if (table->prev) {
        table->prev->next = table->next;
    } else {
        *head = table->next;
    }
}

// Allocates the world's contact tables, all free.
void InitContactTables(World* self)
{
    BodyContactTable* tables = (BodyContactTable*)AllocateZeroedFrontMemory(WORLD_CONTACT_TABLE_COUNT * sizeof(BodyContactTable));
    self->contactTables = tables;
    self->freeContactTables = tables;
    for (s32 i = 0; i < WORLD_CONTACT_TABLE_COUNT; i++) {
        BodyContactTable* table = &self->contactTables[i];
        table->prev = (i > 0) ? table - 1 : NULL;
        table->next = (i < WORLD_CONTACT_TABLE_COUNT - 1) ? table + 1 : NULL;
    }
}

// Puts a contact table at the head of the doubly linked list *head.
void PushContactTable(BodyContactTable* node, BodyContactTable** head)
{
    node->next = *head;
    node->prev = NULL;
    if (*head) {
        (*head)->prev = node;
    }
    *head = node;
}

// Gives a body a contact table.
BodyContactTable* TakeContactTable(World* world, Collider* body)
{
    BodyContactTable* table = world->freeContactTables;
    UnlinkContactTable(table, &world->freeContactTables);
    PushContactTable(table, &world->usedContactTables);
    table->owner = body;
    return table;
}

// Takes a body's contact table back: frees its contacts, with the rows about them in the other
// bodies' tables, and wakes the bodies it touched.
void ReleaseContactTable(World* world, BodyContactTable* table)
{
    ContactRow* row = table->head;
    while (row) {
        ContactRow* next = row->next;
        ContactRow* mirror = UnlinkContactRow(world, &row->other->contacts->head, table);
        if (row->head) {
            FreePooledContactChain(world, row->head);
            WakeUnlockedTree(row->other);
            WakeUnlockedTree(mirror->other);
        }
        mirror->head = NULL;
        row->head = NULL;
        PushFreeSlot(&world->contactRowPool, row);
        PushFreeSlot(&world->contactRowPool, mirror);
        row = next;
    }
    // Clear the table's flags with every other table, at both orders of the pair.
    table->head = NULL;
    s32 tableIndex = table - world->contactTables;
    for (BodyContactTable* used = world->usedContactTables; used; used = used->next) {
        s32 usedIndex = used - world->contactTables;
        u8* pairFlags = world->contactPairFlags;
        u8* tableRow = &pairFlags[tableIndex * WORLD_CONTACT_TABLE_COUNT];
        u8* usedRow = &pairFlags[usedIndex * WORLD_CONTACT_TABLE_COUNT];
        usedRow[tableIndex] = 0;
        tableRow[usedIndex] = 0;
    }
    table->owner = NULL;
    UnlinkContactTable(table, &world->usedContactTables);
    PushContactTable(table, &world->freeContactTables);
}

// Creates a light of a kind for a level that has none, with the shared color, angles and levels.
static inline Light* CreateDefaultLight(World* world, s32 kind)
{
    Light* light = (Light*)CreateObject(CLASS_LIGHT, world, NULL, CREATED_LIGHT_ID, SCRIPT_ENTRY_NONE);
    if (kind != LIGHT_KIND_DIRECTIONAL) { // a new light is directional
        SetLightKind(light, kind);
    }
    SetLightColor(light, &g_defaultLightColor);
    SetLightBrightAngle(light, g_defaultLightBrightAngle);
    SetLightMidLevel(light, g_defaultLightMidLevel);
    SetLightMidAngle(light, g_defaultLightMidAngle);
    SetLightDarkLevel(light, g_defaultLightDarkLevel);
    SetLightDarkAngle(light, g_defaultLightDarkAngle);
    return light;
}

// Creates lights for a level that has none, one of each kind of g_defaultLightKinds.
void CreateDefaultLights(World* self)
{
    if (g_defaultLightKinds & LIGHT_KIND_BIT(LIGHT_KIND_DIRECTIONAL)) {
        Light* light = CreateDefaultLight(self, LIGHT_KIND_DIRECTIONAL);
        SetLightDirection(light, &g_defaultLightDirection);
    }
    if (g_defaultLightKinds & LIGHT_KIND_BIT(LIGHT_KIND_POINT)) {
        Light* light = CreateDefaultLight(self, LIGHT_KIND_POINT);
        SetLightRange(light, &g_defaultPointLightRange);
        light->descriptor()->setPosition(light, &g_defaultLightPosition);
    }
    if (g_defaultLightKinds & LIGHT_KIND_BIT(LIGHT_KIND_SPOT_SQUARE)) {
        Light* light = CreateDefaultLight(self, LIGHT_KIND_SPOT_SQUARE);
        SetLightDirection(light, &g_defaultLightDirection);
        SetLightRange(light, &g_defaultSquareSpotLightRange);
        light->descriptor()->setPosition(light, &g_defaultLightPosition);
    }
    if (g_defaultLightKinds & LIGHT_KIND_BIT(LIGHT_KIND_SPOT_ROUND)) {
        Light* light = CreateDefaultLight(self, LIGHT_KIND_SPOT_ROUND);
        SetLightDirection(light, &g_defaultLightDirection);
        SetLightRange(light, &g_defaultRoundSpotLightRange);
        light->descriptor()->setPosition(light, &g_defaultLightPosition);
    }
}

// Skips the table of debug strings at the start of a level file; its count is there even without
// them.
void SkipDebugStrings(BufferedStream* stream)
{
    s32 count = ReadStreamU32(stream);
    if (g_scriptStreamHasDebugInfo) {
        for (s32 i = 1; i < count; i++) {
            SkipStreamString(stream);
        }
    }
}

#ifdef VERSION_EU
// Reads the text table. Every level file holds the game's whole text in its language (pal_text.h
// names the ids), so loading a level's file of another language is what changes the language.
void LoadTextTable(BufferedStream* stream)
{
    g_textTableCount = ReadStreamU16(stream);
    g_textTableEntries = (u16**)AllocateFrontMemory(g_textTableCount * sizeof(u16*));
    for (s32 i = 0; i < g_textTableCount; i++) {
        ReadStreamWideString(stream, &g_textTableEntries[i]);
    }
}

// Entry i of the text table; an empty string for an index out of range.
u16* GetTextTableEntry(s32 i)
{
    if (i >= 0 && i < g_textTableCount) {
        return g_textTableEntries[i];
    }
    return g_emptyText;
}
#endif

// Makes the spare coins and lucky charms that breakables and guards drop (ScatterPickups), copies of
// the level's first of each, started hidden.
void FillPickupDropPool(World* self)
{
    ClassCopyCount copyCounts[2] = {
        { CLASS_COIN_PICKUP, SPARE_COIN_COUNT }, { CLASS_LUCKY_CHARM_PICKUP, SPARE_LUCKY_CHARM_COUNT }
    };
    for (u32 i = 0; i < ARRAY_COUNT(copyCounts); i++) {
        Pickup* source;
        for (source = (Pickup*)self->pickups.head; source; source = source->link.next) {
            if (source->notPooled == 0 && source->desc->head.id == copyCounts[i].classId) {
                break;
            }
        }
        if (!source) {
            continue;
        }
        for (s32 k = 0; k < copyCounts[i].count; k++) {
            Pickup* copy = (Pickup*)CreateObjectCopy(source, self, NULL);
            copy->initialState = PICKUP_STATE_GONE;    // hidden in the pool until dropped
            if (copy->desc->postLoad) {
                copy->desc->postLoad(copy);
            }
            copy->desc->start(copy);
        }
    }
}

// Creates objects of a class that wait outside the tree until an effect needs one.
static inline void CreatePooledObjects(World* world, s32 classId, s32 id, s32 count)
{
    for (s32 i = 0; i < count; i++) {
        BaseObject* pooled = CreateObject(classId, world, NULL, id, SCRIPT_ENTRY_NONE);
        pooled->desc->removeFromParent(pooled);
    }
}

// Brings the level's objects to life: postLoad over all of the tree, then start, each followed by the calls it queued.
static inline void StartWorldObjects(World* self)
{
    ListFrame postLoadFrame;
    RunQueuedCalls(self);
    for (BaseObject* object = (BaseObject*)self->rootObjects.head; object; object = object->next) {
        if (object->desc->postLoad) {
            object->desc->postLoad(object);
        }
    }
    RunQueuedCalls(self);
    // Starting an object may change the list.
    {
        ListWalk walk(&self->rootObjects);
        while (BaseObject* object = NextInList<BaseObject>(&walk)) {
            object->desc->start(object);
        }
    }
    RunQueuedCalls(self);
}

// Loads a level from its file, whose header ReadLevelFileHeader has read, and starts it: reads the
// level's settings, script, resources and tree of objects, then its image data, and brings every
// object to life in two passes, postLoad over them all and then start, each followed by the calls
// it queued.
void LoadWorld(World* self, BufferedStream* stream)
{
    ResetAssistForLevel(&g_assistController);
    InitScriptValuePools();
    g_scriptStreamHasDebugInfo = ReadStreamU8(stream);
    self->soundBank = ReadStreamS16(stream);
    SkipDebugStrings(stream);
#ifdef VERSION_EU
    LoadTextTable(stream);
#endif
    // The camera, and the effects' helpers, which wait outside the tree.
    g_camera = (Camera*)CreateObject(CLASS_CAMERA, self, NULL, CREATED_CAMERA_ID, SCRIPT_ENTRY_NONE);
    CreatePooledObjects(self, CLASS_EFFECT_SYSTEM, CREATED_EFFECT_SYSTEM_ID, POOLED_EFFECT_OWNER_COUNT);
    CreatePooledObjects(self, CLASS_PARTICLE_SYSTEM, CREATED_PARTICLE_SYSTEM_ID, POOLED_PARTICLE_SYSTEM_COUNT);
    // The level's data.
    LoadScriptEntryTable(self, stream);
    ReadPropertyRecords(self, stream);
    ReadOptionalDiscFileKey(stream, &self->commentaryKey);
    ReadStreamString(stream, (char**)&self->creditsText);
    ReadOptionalDiscFileKey(stream, &self->levelMusicKey);
#ifdef VERSION_EU
    for (s32 k = 0; k < WORLD_VOICE_KEY_COUNT; k++) {
        ReadOptionalDiscFileKey(stream, &g_worldVoiceKeys[k]);
    }
#endif
    LoadGraphics(stream);
    LoadChildObjects(self, NULL, stream);
    ReadLevelImageData(stream);
    // Its sounds, and the images that stay in the GS's memory.
    if (self->soundBank >= 0) {
        EnsureSoundBankLoaded(self->soundBank);
    }
    if (self->musicOn == 0) {
        SilenceLevelMusic();
    }
    LoadLevelMusic(self->levelMusicKey);
    SendResidentImages();
    // Its lights and colors.
    if (IsListEmpty(&self->lights)) {
        CreateDefaultLights(self);
    }
    self->fillColor.a = 0x80;
    Rgba clearColor = self->fillColor;
    BuildScreenClearPacket(g_frameClearPacket, &clearColor, 0);
    self->ambientDarkLevel *= LEVEL_255_TO_UNIT;
    self->ambientMidLevel *= LEVEL_255_TO_UNIT;
    // Bring the objects to life.
    FillPickupDropPool(self);
    StartWorldObjects(self);
    ApplyLevelEntryAssist(&g_assistController);
    ResumeElementStackState(&g_elementStack);
    if (!g_warpMenu.current && g_saveData->episodeIndex != EPISODE_PROLOGUE) {
        // The memory is not used.
        AllocateZeroedFrontMemory(0x80000);
    }
    UpdateCameraLocation(g_camera);
    UpdateWorldContacts(self, 0);
    StartLevelMusic(self->levelMusicKey);
    StartWorldSoundEntries(self);
}

#ifdef VERSION_EU
// The key of one of the level's voices; an empty one for an index out of range.
DiscFileKey* GetWorldVoiceKey(u32 i)
{
    if (i < WORLD_VOICE_KEY_COUNT) {
        return g_worldVoiceKeys[i];
    }
    return &g_emptyVoiceKey;
}
#endif

// Clips a segment in clip space to the clip volume. Returns 0 when nothing of it is left.
s32 ClipSegmentToPlanes(Vec4* ends)
{
    for (u32 i = 0; i < ARRAY_COUNT(g_clipVolumePlanes); i++) {
        const Vec4* plane = &g_clipVolumePlanes[i];
        f32 distance[2];
        for (s32 k = 0; k < 2; k++) {
            distance[k] = ends[k].x * plane->x + ends[k].y * plane->y + ends[k].z * plane->z + ends[k].w * plane->w;
        }
        if (distance[0] >= 0.0f && distance[1] >= 0.0f) {
            continue;
        }
        if (distance[0] < 0.0f && distance[1] < 0.0f) {
            return 0;
        }
        // Move the end outside onto the plane; t is where the segment crosses it, from end 1 to end 0.
        f32 t = distance[1] / (distance[1] - distance[0]);
        if (distance[0] >= 0.0f) {
            f32 u = 1.0f - t;
            ends[1].x = t * ends[0].x + u * ends[1].x;
            ends[1].y = t * ends[0].y + u * ends[1].y;
            ends[1].z = t * ends[0].z + u * ends[1].z;
            ends[1].w = t * ends[0].w + u * ends[1].w;
        } else {
            f32 u = 1.0f - t;
            ends[0].x = t * ends[0].x + u * ends[1].x;
            ends[0].y = t * ends[0].y + u * ends[1].y;
            ends[0].z = t * ends[0].z + u * ends[1].z;
            ends[0].w = t * ends[0].w + u * ends[1].w;
        }
    }
    return 1;
}

// Returns the word a float is stored as.
static inline s32 GetFloatBits(f32 value)
{
    FloatBits bits;
    bits.f = value;
    return bits.i;
}

// Draws a line between two points of the world. Only the drawSegment methods of path curves (path_curve.cpp) use
// it, and nothing calls those.
void DrawProjectedLine(Vec4* from, Vec4* to, const Rgba* color, Camera* camera, s32 depthTest)
{
    Vec4 world[2];
    Vec4 clip[2];
    s32 k;
    world[0] = *from;
    world[0].w = 1.0f;
    world[1] = *to;
    world[1].w = 1.0f;
    for (k = 0; k < 2; k++) {
        Vu0::Q(clip[k]) = TransformVector4(&camera->viewProjection, Vu0::Q(world[k]));
    }
    if (ClipSegmentToPlanes(clip) != 0) {
        // Divide by w and map to the screen. The projection's scale and offset leave the GS's
        // coordinates in the low bits of the floats, which DrawLineSegment takes as words.
        for (k = 0; k < 2; k++) {
            Vec4* screen = &clip[k];
            f32 inverseW = 1.0f / screen->w;
            screen->x = screen->x * inverseW * g_projectionScale[0] + g_projectionOffset[0];
            screen->y = screen->y * inverseW * g_projectionScale[1] + g_projectionOffset[1];
            screen->z = screen->z * inverseW * g_projectionScale[2] + g_projectionOffset[2];
        }
        Rgba lineColor = *color;
        DrawLineSegment(GetFloatBits(clip[0].x), GetFloatBits(clip[0].y), GetFloatBits(clip[0].z),
                        GetFloatBits(clip[1].x), GetFloatBits(clip[1].y), GetFloatBits(clip[1].z),
                        &lineColor, depthTest);
    }
}

// Draws a curve, given by its ends and their tangents, as lines through PROJECTED_CURVE_SAMPLES
// points. Used as DrawProjectedLine is.
void DrawProjectedCurve(Vec4* start, Vec4* startTangent, Vec4* end, Vec4* endTangent, const Rgba* color,
                        Camera* camera, s32 unused, f32 duration)
{
    Vec4 points[PROJECTED_CURVE_SAMPLES];
    SampleHermiteSegment(duration, start, startTangent, end, endTangent, PROJECTED_CURVE_SAMPLES, points,
                      0.0f, duration);
    for (u32 i = 1; i < PROJECTED_CURVE_SAMPLES; i++) {
        Rgba lineColor = *color;
        DrawProjectedLine(&points[i - 1], &points[i], &lineColor, camera, 1);
    }
}
