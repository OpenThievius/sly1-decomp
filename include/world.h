// SPDX-License-Identifier: CC0-1.0
// World (descriptor g_worldClass, 0x2360 bytes): the world, the object every level object has
// as its level (BaseObject::world).
//
// The fields follow the parent's and end at the size the descriptor gives; the pads keep
// every field at its offset. Only the fields the methods read are named, and
// the lists and pools other classes' methods reach through BaseObject::world; the many sub-records
// InitWorldPools sets up are reached by offset (its SUB macro).
#ifndef WORLD_H
#define WORLD_H

#include "placed_object.h"
#include "shapes.h"      // U64P

struct VisibilityAreaTree; // visibility_area_tree.h
struct ScriptValueNode; // script_value.h

struct Vault;
struct KeyRecord;
struct EffectOwner;
struct BodyContactTable;
struct QueuedCall;     // an entry of the callback list at World::queuedCallHead (queued_call.h)

struct UpdatedObject;

// The class descriptor as IsObjectTreeAtRest reads it: the flags (UpdateWorld calls the updated
// bodies' updateBody and notifyContactHandlers through ColliderDescriptor).
struct ActorVtbl6C {
    ClassHead head;         // the parent class's head and the class id
    s32 classFlags;         // the class's CLASS_FLAG_* (BaseObjectDescriptor::flags)
};

// An object in one of the world's lists (UpdateWorld).
struct UpdatedObject {
    ActorVtbl6C* vtable;
    u8 reservedAfterVtable[24];
    UpdatedObject* nextSibling; // the next object of the same parent
    u8 reservedAfterSibling[20];
    UpdatedObject* firstChild; // the first child
    u8 reservedAfterChild[0x1F0];
    s32 restFrames;         // a root's frames at rest in a row, counted to 2 by UpdateWorld while IsObjectTreeAtRest holds; 0 again when it moves (ResetRootRestFrames)
};

// The flag byte of a pair of contact tables (World::tablePairFlags, kept the same at both orders;
// SetContactPairFlags sets and clears them).
enum ContactPairFlag {
    CONTACT_PAIR_OVERLAP_AXIS0 = 0x01,  // the bodies' boxes overlap on sweep axis 0 (SortSweepAxes)
    CONTACT_PAIR_OVERLAP_AXIS1 = 0x02,  // ... on sweep axis 1
    CONTACT_PAIR_OVERLAP_AXIS2 = 0x04,  // ... on sweep axis 2
    CONTACT_PAIR_NOT_EXCLUDED = 0x08,   // neither body's class ignores the other (the contact-ignore test, InitContactPairFlags)
    CONTACT_PAIR_ACTIVE = 0x0F,         // all four: the pair gets contact rows
    CONTACT_PAIR_FORCED = 0x40,         // rows whatever the boxes do (explosive.cpp, player_swing.cpp)
    CONTACT_PAIR_LINKED = 0x80,         // its contact rows are in both tables
};

// A free slot of a FreeListPool: its first word links the next.
struct FreeSlot { FreeSlot* next; };

// A pool of free records of one size (PopFreeSlot takes the first, PopZeroedFreeSlot clears it).
struct FreeListPool { s32 size; u8* base; FreeSlot* head; };

// A sound of the level (20 bytes; AddWorldSoundEntry appends one, StartWorldSoundEntries starts them all):
// an ambient sound repeating at random, its two pairs of floats handed to StartSoundEffect as blocks.
struct WorldSoundEntry {
    s32 sound;              // its g_soundEntries row
    U64P interval;          // the low and high seconds between its plays (4.0, 6.0 at first)
    union {
        U64P distance;      // the low and high distance from the listener it plays at (3000.0, 8000.0 at first)
        struct {
            f32 distanceLow;  // SetLastWorldSoundEntryDistance sets 8000 - 50 y
            f32 distanceHigh; // SetLastWorldSoundEntryDistance sets 8000 - 50 x
        };
    };
};

// A setting of an IOP channel: the index into its table and the value (PushIopChannel2Setting).
struct IopChannelSetting { s32 index; s32 value; };   // base: the records' block (InitSlotPool)

// A batch of copies of one object (PushCloneBatch): how many are left and the copies.
struct CloneBatch { s32 count; PlacedObject** values; };

// An entry of World::scriptEntries: an expression read from the level and the scope it was
// evaluated in (0 until EvalScriptEntry evaluates it).
struct WorldScriptEntry { ScriptValueNode* expr; ScriptScope* scope; };

// The slots of World::keyedObjects the code reads, each the object a level stores under that key
// (ReadSlotObjects): most draw a kind of effect (the effect's object, effect.cpp) or are told of
// something (their receiveMessage method).
enum WorldKeyedSlot {
    WORLD_KEYED_SPLASH_SPAWNERS = 0,    // a group of effect spawner records, each sent a spawn message where a
                                        // fast collider enters a splashing liquid (BroadcastSpawnAtPoint)
    WORLD_KEYED_FALLING_EFFECT = 1,
    WORLD_KEYED_IMPACT_EFFECT = 2,
    WORLD_KEYED_GROWING_EFFECT = 3,
    WORLD_KEYED_STREAK_EFFECT = 4,
    WORLD_KEYED_SCALED_EFFECT = 5,
    WORLD_KEYED_DROPPING_EFFECT = 6,
    WORLD_KEYED_BEAM_EFFECT = 7,        // the beam of trail segments and of a dropping effect's streak
    WORLD_KEYED_SPAWNING_EFFECT = 8,
    WORLD_KEYED_FOLLOW_UP_EFFECT = 9,   // also sent the effect spawners' point events (SendPointEventToWorldListener)
    WORLD_KEYED_WIDE_TRAIL_EFFECT = 10,
    WORLD_KEYED_DEFAULT_BEAM = 11,      // draws the beams of a streaked effect and a security device that name none
                                        // of their own (DrawStreakedEffect, StartSearchlight)
    WORLD_KEYED_STRIP_EFFECT = 16,      // the long streak's and the phased effect's
    WORLD_KEYED_SCALED_DRAW = 17,       // queues the model parts of an object with a positive xyScale, given its
                                        // scaled transform (SubmitScaledPlacedObjectTransform)
    WORLD_KEYED_FACING_EFFECT = 18,
    WORLD_KEYED_CLUE_BOTTLE_MARKER = 23, // the marker the Binocucom shows on a clue bottle
    WORLD_KEYED_BREAKABLE_MARKER = 27,  // the marker the Binocucom shows on a breakable
    WORLD_KEYED_TRAIL_SINK = 29,        // sent the points of a switched collider's trail [inference]
                                        // (EmitSwitchedColliderTrailPoints)
    WORLD_KEYED_PICKUP_LISTENER = 30,   // told when a pickup vanishes or is collected (its message: kind 1, the pickup)
};

struct World : BaseObject {
    s32 colliderCount;      // the colliders in the world (RegisterCollider, UnregisterCollider)
    s32 bodyCount;          // the bodies among them (colliders without a parent)
    ObjectList bodies;      // the bodies, linked at Collider::bodyLink
    ObjectList rootObjects; // the objects without a parent (AddObjectToParentList)
    ObjectList rootPlacedObjects; // the placed objects without a parent (RegisterPlacedObject)
    ObjectList activeRoots; // the awake roots: the placed objects without a parent or a clock of their own whose group is active (RegisterPlacedObject, UpdateGroupsNearCamera); UpdateObjectTree runs them each frame with game time
    ObjectList updatedObjects; // the objects updated every frame
    ObjectList steppedRootObjects; // the placed objects without a parent that are on the frame step clock (PlacedObject::frameStepClock set)
    ObjectList hashLists[0x200]; // the 0x200 hash lists (linked at BaseObject::nextHashed, InitWorldHashLists)
    BaseObject* objectsByClass[0x95]; // the objects of each class by its index, chained at BaseObject::nextOfClass, newest first (CreateTypedRecord; GatherObjectsOfClass)
    u8* sweepAxes;          // 0x4800 bytes, the three sweep axes (world_contacts.cpp)
    u8* tablePairFlags;     // 0x10000 bytes, a byte for each pair of contact tables (ReleaseContactTable)
    BodyContactTable* tables; // the bodies' contact tables (ReleaseContactTable numbers one by its place)
    BodyContactTable* freeTables; // the tables not in use (TakeContactTable takes the first)
    BodyContactTable* usedTables; // the tables in use
    s32 sweepSorted;        // whether the sweep axes are sorted
    FreeListPool contactRowPool; // 0x10-byte records, the contact rows (ReleaseContactTable gives them back)
    FreeListPool contactPool; // 0xE0-byte records, the contacts (ExtractContactsByPartMode)
    FreeListPool attachRecordPool; // the 0x10-byte attach records (TakeAttachRecord, ReleaseAttachRecords)
    FreeListPool queuedCallPool; // the 0x14-byte QueuedCall entries (TakeCallRecord, ReleaseCallRecords)
    FreeListPool attachmentPool; // the Attachment records (CreatePoseSource takes one, ReleasePoseSource gives it back)
    FreeListPool effectPool; // the 0x140-byte Effect records (CreateEffect), 0x180 of them
    EffectOwner* freeEffectOwners; // the unused effect owners, linked through nextFree
    EffectOwner* sharedEffectOwner; // the owner handed to every flag 0 request
    FreeListPool particleChunkPool; // the 0x10C0-byte particle chunks of the particle systems (AcquireParticleChunk)
    FreeListPool particleSecondEndPool; // 0x20 records of a curved particle system's second ends, 0x580 bytes each (AcquireParticleChunk; ReleaseFrameNodes returns them)
    FreeListPool animationPlayerPool; // the 0xEC-byte AnimationPlayer records (NewAnimationPlayer)
    ObjectList animationPlayers; // the animation players (linked at AnimationPlayer::next)
    ObjectList listedAnimationPlayers; // the animation players of listed objects (linked at AnimationPlayer::next)
    ObjectList endedAnimationPlayers; // the players that ended, given back to animationPlayerPool after the update
    FreeListPool walkerHandlePool; // the 0x40-byte StateWalker handles (CreateStateWalker)
    ObjectList walkerHandles; // the handles in use (CreateStateWalker adds each)
    FreeListPool soundRecordPool; // the free sound records (StopWorldSoundRecords)
    ObjectList soundRecords; // the sound records (StopWorldSoundRecords walks them)
    FreeListPool soundLevelEntryPool; // the sound level entries (RemoveSoundLevelEntry gives one back)
    ObjectList soundLevelEntries; // the sound level entries in use (ClearSoundLevels walks them)
    FreeListPool delayedMessagePool; // the 0x70-byte delayed messages SendMessageAfterDelay queues in delayedMessages
    ObjectList delayedMessages; // the queued delayed messages (linked at DelayedMessage::link)
    ObjectList lights; // the lights (Light, linked by Light::next; AddLightToWorldList), which UploadLightVolumes sorts each frame
    FreeListPool rangeRecordPool; // the 0x2E0-byte records of PlacedObject::rangeRecord
    ObjectList rangeRecords; // the PlacedObject::rangeRecord records in use
    FreeListPool touchNodePool; // the 8-byte touch nodes (AllocateTouchNode, FreeTouchNodes)
    FreeListPool clockNodePool; // the nodes of the two lists below (UpdateEffectSpawner's AddObjectNodeToWorld)
    ObjectList worldClockNodes; // the nodes of objects on the world clock
    ObjectList stepClockNodes; // the nodes of objects on the frame step clock
    ObjectList objectGroups; // ObjectGroup's objects
    ObjectList bees; // the bees (Bee) in mode 0 (linked at Bee::beeLink); only appended to and removed from, never read
    ObjectList pickupList;  // the pickups (include/pickup.h)
    ObjectList rats; // Rat's objects (linked at Rat::ratLink)
    ObjectList ratHoles; // RatHole's objects (RegisterRatHole, UnregisterRatHole)
    ObjectList darts; // Dart's objects (offset 0x56C)
    ObjectList spirePoints; // SpirePoint's objects
    ObjectList rails;       // the rails (Rail)
    ObjectList perchCurves; // PerchCurve's objects, the curves bees land on (FindBeeLandingPoint)
    ObjectList lasers; // Laser's objects (linked at Laser::listNext)
    ObjectList activeParticleSystems; // the particle systems in use (ParticleSystem), from their register method (RegisterParticleSystem)
    ObjectList freeParticleSystems; // the free particle systems, from their init method until their register method and again once released (ReleaseFrameNodes)
    ObjectList chickenHuntAgents; // the chicken hunt agents (chickens 0x11, bomb roosters 0x12), linked at ChickenHuntAgent::listLink
    ObjectList runningScreenFlashes; // the screen flashes that are running (StartScreenFlash), linked at +0x34
    Vault* vault;           // the level's vault while it is not opened (StartVault)
    BaseObject* keyedObjects[31]; // objects by key, at the index MapKeyToSlotIndex gives (ReadSlotObjects);
                                   //         [11] is Searchlight's default for its zapBeamObject (StartSearchlight),
                                   //         [30] is told (its message receiver) when a 0x55-family object ends
    union {
        struct {
            u8 fillRed;
            u8 fillGreen;
            u8 fillBlue;
            u8 fillAlpha;   // 0x80 at load (LoadWorld)
        };
        Rgba fillColor;    // the color the screen is filled with at load
    };
    f32 lightingParamB;
    f32 lightingParamA;
    s32 soundBank;          // the level's sound bank (-1 for none), loaded by LoadWorld; StartSoundEffect drops sounds of other banks but 0
    KeyRecord* levelMusic;  // the level music, its bank's disc location (LoadLevelMusic, StartLevelMusic)
    s32 musicOn;            // a level property (1 by default); 0 has LoadWorld silence the level music (SilenceLevelMusic), but ResetVolumeChannelFactors at the end of RunPendingWorldLoad gives it back
    f32 musicVolume;        // a level property (1.0 by default): the music's factor (VOLUME_ROW_LEVEL_MUSIC) after a world load
    s32 soundCount;         // the number of soundEntries (AddWorldSoundEntry)
    WorldSoundEntry soundEntries[16]; // the level's sounds, started by StartWorldSoundEntries
    VisibilityAreaTree* visibilityAreaTree; // the level's visibility area tree (InitVisibilityAreaTree); the areas QueryVisibilityAreaMask and LookupVisibilityTreeLeaf look up
    QueuedCall* queuedCallHead; // the callback list's first entry (AppendQueuedCall appends, RunQueuedCalls runs them)
    QueuedCall* queuedCallTail; // its last
    s32 regroupCount;       // objects queued for regrouping (QueueObjectForRegroup; RegroupQueuedObjects clears it)
    PlacedObject** regroupObjects; // 0x1000 bytes, the queue QueueObjectForRegroup appends to
    u8 reservedAfterRegroup[8];
    Vec4 gravity;           // (0, 0, -1500), or -900 under BUTTON_CODE_FLAG_LOW_GRAVITY (InitWorldPools); each collider's at set-up (InitCollider), which the player replaces (InitPlayer), CLASS_STRAIGHT_SHOT zeroes and the level's gravity property can override; and some effects' acceleration
    s32 scriptEntryCount;   // the number of scriptEntries (LoadScriptEntryTable)
    WorldScriptEntry* scriptEntries; // 8-byte entries, an expression and the scope it was evaluated in (LoadScriptEntryTable, GetScriptEntryScope, EvalScriptEntry)
    s32 scheduledCallsKey;  // the stream's name count (LoadScriptEntryTable), the key of the world scope's list of delayed calls (ScheduleScriptCall adds, RunDueDelayedScriptCalls runs); one past the level's names [inference]
    s32 cloneBatchCount;
    CloneBatch cloneBatches[8]; // the batches of clones PushCloneBatch makes, popped by PopSpawnedClone
    u8 reservedAfterCloneBatches[0x3C0];
    s32 clueBottleCount;    // the level's clue bottles (InitClueBottle numbers them)
    s32 signalRepeaterCount; // numbers SignalRepeater's objects (InitSignalRepeater)
    f32 deadlineTime;       // the game time after which a sprint hourglass at rest vanishes (UpdateSprintHourglass); a level property, 15 at set-up
    f32 timerDuration;      // the Master Thief Sprint's time in seconds (SetSprintCaptionState starts the timer at it plus 0.99); a level property, 180 at set-up, replaced by the level entry's when that is not 0 (InitSprintCaption)
    KeyRecord* commentaryRecord; // the level's commentary stream (LoadWorld's optional key record, else its LevelEntry's: InitSprintCaption); StartLockedStreamVoice plays it
    const char* creditsText; // the credits text (LoadWorld's stream string, else its LevelEntry's: InitSprintCaption) the sprint caption shows with the commentary
    f32 soundLevel;         // a script property: SetWorldSoundLevel sends it to the IOP as it is (no +20), overriding the stepping (g_previousSoundLevel = -100)
    s32 padSelectHolds;     // how many holds of the pad select flag
    s32 letterboxHolds;     // how many holds keep the letterbox bars (g_letterboxElement) shown (ShowLetterbox, HideLetterbox)
    PlacedObject* activeFollower; // the object whose screen elements are shown (SetWorldActiveFollower: the bosses, the minigame managers, the swamp skiff, the path followers); NotifyWorldActiveFollower calls its showScreenElements each frame
    IopChannelSetting channel2[4]; // the stack of IOP channel 2 settings (PushIopChannel2Setting pushes, PopIopChannel2Setting pops)
    s32 channel2Count;
    f32 value;              // the value that approaches valueTarget
    f32 valueTarget;
    s32 coinsEnabled;       // set while guards and breakables drop coins (DropRewardPickups) and the coin counter shows; a level property, 1 at set-up
    s32 beatBossLoaded;     // 1 after InitMzRubyBoss, the beat-keeping MzRubyBoss's set-up
    s32 allowedVaultRewards; // the VaultReward bits usable in this world (GetUsableVaultRewards masks GameProgress::vaultRewards with it): all at set-up (0xF03FFFFF), a level's script takes some out (DisallowScriptVaultRewardBit)
};

typedef char check_World[sizeof(World) == 0x2360 ? 1 : -1];

#endif
