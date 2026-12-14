// SPDX-License-Identifier: CC0-1.0
// Class 0x6C (descriptor g_worldClass, 0x2360 bytes): the world, the object every level object
// has as its level (BaseObject::world). Written for this project from what the game's code does.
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
struct QueuedCall;     // an entry of the callback list at 0x1EC8 (queued_call.h)

struct UpdatedObject;

// The class descriptor as IsObjectTreeAtRest reads it: the flags (UpdateWorld calls the updated
// bodies' updateBody and notifyContactHandlers through ColliderDescriptor).
struct ActorVtbl6C {
    u8 pad0[0x8];
    s32 classFlags;         // 0x8: the class's CLASS_FLAG_* (BaseObjectDescriptor::flags)
};

// An object in one of the world's lists (UpdateWorld).
struct UpdatedObject {
    ActorVtbl6C* vtable;    // 0x00
    u8 pad4[0x1C - 0x4];
    UpdatedObject* nextSibling; // 0x1C: the next object of the same parent
    u8 pad20[0x34 - 0x20];
    UpdatedObject* firstChild; // 0x34: the first child
    u8 pad38[0x228 - 0x38];
    s32 restFrames;         // 0x228: a root's frames at rest in a row, counted to 2 by UpdateWorld while IsObjectTreeAtRest holds; 0 again when it moves (ResetRootRestFrames)
};

// A list head typed for the objects it holds: the first element, the last, and the offset of the link in an element.
struct UpdatedObjectList { UpdatedObject* head; u8 pad4[4]; s32 offset; };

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
    s32 sound;              // 0x00: its g_soundEntries row
    U64P interval;          // 0x04: the low and high seconds between its plays (4.0, 6.0 at first)
    union {
        U64P distance;      // 0x0C: the low and high distance from the listener it plays at (3000.0, 8000.0 at first)
        struct {
            f32 distanceLow;  // 0x0C: SetLastWorldSoundEntryDistance sets 8000 - 50 y
            f32 distanceHigh; // 0x10: SetLastWorldSoundEntryDistance sets 8000 - 50 x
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

struct World : BaseObject {
    s32 colliderCount;      // 0x34: the 0x03 objects in the world (RegisterCollider, UnregisterCollider)
    s32 bodyCount;          // 0x38: the bodies among them (0x03 objects without a parent)
    ObjectList bodies;      // 0x3C: the bodies, linked at Collider::bodyLink (offset 0x2D0)
    ObjectList rootObjects; // 0x48: the objects without a parent (AddObjectToParentList)
    ObjectList rootPlacedObjects; // 0x54: the placed objects without a parent (RegisterPlacedObject)
    UpdatedObjectList activeRoots; // 0x60: the awake roots: the placed objects without a parent or a clock of their own whose group is active (RegisterPlacedObject, UpdateGroupsNearCamera); UpdateObjectTree runs them each frame with game time
    UpdatedObjectList updatedObjects; // 0x6C: the objects updated every frame
    ObjectList steppedRootObjects; // 0x78: the placed objects without a parent that are on the frame step clock (+0x294 set)
    ObjectList hashLists[0x200]; // 0x84: the 0x200 hash lists (link offset 0xC, InitWorldHashLists)
    BaseObject* objectsByClass[0x95]; // 0x1884: the objects of each class by its index, chained at BaseObject::nextOfClass, newest first (CreateTypedRecord; GatherObjectsOfClass)
    u8* sweepAxes;          // 0x1AD8: 0x4800 bytes, the three sweep axes (world_contacts.cpp)
    u8* tablePairFlags;     // 0x1ADC: 0x10000 bytes, a byte for each pair of contact tables (ReleaseContactTable)
    BodyContactTable* tables; // 0x1AE0: the bodies' contact tables (ReleaseContactTable numbers one by its place)
    BodyContactTable* freeTables; // 0x1AE4: the tables not in use (TakeContactTable takes the first)
    BodyContactTable* usedTables; // 0x1AE8: the tables in use
    s32 sweepSorted;        // 0x1AEC: whether the sweep axes are sorted
    FreeListPool contactRowPool; // 0x1AF0: 0x10-byte records, the contact rows (ReleaseContactTable gives them back)
    FreeListPool contactPool; // 0x1AFC: 0xE0-byte records, the contacts (ExtractContactsByPartMode)
    FreeListPool attachRecordPool; // 0x1B08: the 0x10-byte attach records (TakeAttachRecord, ReleaseAttachRecords)
    FreeListPool queuedCallPool; // 0x1B14: the 0x14-byte QueuedCall entries (TakeCallRecord, ReleaseCallRecords)
    FreeListPool attachmentPool; // 0x1B20: the Attachment records (CreatePoseSource takes one, ReleasePoseSource gives it back)
    FreeListPool effectPool; // 0x1B2C: the 0x140-byte Effect records (CreateEffect), 0x180 of them
    EffectOwner* freeEffectOwners; // 0x1B38: the unused effect owners, linked through nextFree
    EffectOwner* sharedEffectOwner; // 0x1B3C: the owner handed to every flag 0 request
    FreeListPool particleChunkPool; // 0x1B40: the 0x10C0-byte particle chunks of the particle systems (AcquireParticleChunk)
    FreeListPool particleSecondEndPool; // 0x1B4C: 0x20 records of a curved particle system's second ends, 0x580 bytes each (AcquireParticleChunk; ReleaseFrameNodes returns them)
    FreeListPool animationPlayerPool; // 0x1B58: the 0xEC-byte AnimationPlayer records (NewAnimationPlayer)
    ObjectList animationPlayers; // 0x1B64: the animation players (link offset 0x34)
    ObjectList listedAnimationPlayers; // 0x1B70: the animation players of listed objects (link offset 0x34)
    UpdatedObjectList endedAnimationPlayers; // 0x1B7C: the players that ended, given back to animationPlayerPool after the update
    FreeListPool walkerHandlePool; // 0x1B88: the 0x40-byte StateWalker handles (CreateStateWalker)
    ObjectList walkerHandles; // 0x1B94: the handles in use (CreateStateWalker adds each)
    FreeListPool soundRecordPool; // 0x1BA0: the free sound records (StopWorldSoundRecords)
    ObjectList soundRecords; // 0x1BAC: the sound records (StopWorldSoundRecords walks them)
    FreeListPool soundLevelEntryPool; // 0x1BB8: the sound level entries (RemoveSoundLevelEntry gives one back)
    ObjectList soundLevelEntries; // 0x1BC4: the sound level entries in use (ClearSoundLevels walks them)
    FreeListPool delayedMessagePool; // 0x1BD0: the 0x70-byte delayed messages SendMessageAfterDelay queues in delayedMessages
    ObjectList delayedMessages; // 0x1BDC: the queued delayed messages (link offset 0x64)
    ObjectList lights; // 0x1BE8: the lights (class 0x51, linked by Light::next; AddLightToWorldList), which UploadLightVolumes sorts each frame
    FreeListPool rangeRecordPool; // 0x1BF4: the 0x2E0-byte records of PlacedObject::rangeRecord
    ObjectList rangeRecords; // 0x1C00: the PlacedObject::rangeRecord records in use
    FreeListPool touchNodePool; // 0x1C0C: the 8-byte touch nodes (AllocateTouchNode, FreeTouchNodes)
    FreeListPool clockNodePool; // 0x1C18: the nodes of the two lists below (UpdateEffectSpawner's AddObjectNodeToWorld)
    ObjectList worldClockNodes; // 0x1C24: the nodes of objects on the world clock
    ObjectList stepClockNodes; // 0x1C30: the nodes of objects on the frame step clock
    ObjectList objectGroups; // 0x1C3C: class 0x53's objects
    ObjectList flyingCritters; // 0x1C48: the flying critters (class 0x40) in mode 0 (linked at 0x5DC); only appended to and removed from, never read
    ObjectList pickupList;  // 0x1C54: the pickups (include/pickup.h)
    ObjectList rats; // 0x1C60: class 0x41's objects (offset 0x600)
    ObjectList ratHoles; // 0x1C6C: class 0x7C's objects (RegisterRatHole, UnregisterRatHole)
    ObjectList darts; // 0x1C78: class 0x46's objects (offset 0x56C)
    ObjectList spirePoints; // 0x1C84: class 0x81's objects
    ObjectList rails;       // 0x1C90: the rails (class 0x71)
    ObjectList perchCurves; // 0x1C9C: class 0x72's objects, the curves flying critters land on (FindFlyingCritterLandingPoint)
    ObjectList lasers; // 0x1CA8: class 0x31's objects (offset 0xAF0)
    ObjectList activeParticleSystems; // 0x1CB4: the particle systems in use (class 0x4D), from their register method (RegisterParticleSystem)
    ObjectList freeParticleSystems; // 0x1CC0: the free particle systems, from their init method until their register method and again once released (ReleaseFrameNodes)
    ObjectList chickenHuntAgents; // 0x1CCC: the chicken hunt agents (chickens 0x11, bomb roosters 0x12), linked at ChickenHuntAgent::listLink (0xC10)
    ObjectList runningColorFades; // 0x1CD8: the color fades that are running (StartColorFade), linked at +0x34
    Vault* vault;           // 0x1CE4: the level's vault while it is not opened (StartVault)
    BaseObject* keyedObjects[31]; // 0x1CE8: objects by key, at the index MapKeyToSlotIndex gives (ReadSlotObjects);
                                   //         [11] is class 0x32's default for its +0x5D4 (StartSearchlight),
                                   //         [30] is told (its message receiver) when a 0x55-family object ends
    union {
        struct {
            u8 fillRed;     // 0x1D64
            u8 fillGreen;
            u8 fillBlue;
            u8 fillAlpha;   // 0x1D67: 0x80 at load (LoadWorld)
        };
        Rgba4 fillColor;    // 0x1D64: the color the screen is filled with at load
    };
    f32 lightingParamB;     // 0x1D68
    f32 lightingParamA;     // 0x1D6C
    s32 soundBank;          // 0x1D70: the level's sound bank (-1 for none), loaded by LoadWorld; StartSoundEffect drops sounds of other banks but 0
    KeyRecord* levelMusic;  // 0x1D74: the level music, its bank's disc location (LoadLevelMusic, StartLevelMusic)
    s32 musicOn;            // 0x1D78: a level property (1 by default); 0 has LoadWorld silence the level music (SilenceLevelMusic), but ResetVolumeChannelFactors at the end of RunPendingWorldLoad gives it back
    f32 musicVolume;        // 0x1D7C: a level property (1.0 by default): the music's factor (VOLUME_ROW_LEVEL_MUSIC) after a world load
    s32 soundCount;         // 0x1D80: the number of soundEntries (AddWorldSoundEntry)
    WorldSoundEntry soundEntries[16]; // 0x1D84: the level's sounds, started by StartWorldSoundEntries
    VisibilityAreaTree* visibilityAreaTree; // 0x1EC4: the level's visibility area tree (class 0x86, InitVisibilityAreaTree); the areas QueryVisibilityAreaMask and LookupVisibilityTreeLeaf look up
    QueuedCall* queuedCallHead; // 0x1EC8: the callback list's first entry (AppendQueuedCall appends, RunQueuedCalls runs them)
    QueuedCall* queuedCallTail; // 0x1ECC: its last
    s32 regroupCount;       // 0x1ED0: objects queued for regrouping (QueueObjectForRegroup; RegroupQueuedObjects clears it)
    PlacedObject** regroupObjects; // 0x1ED4: 0x1000 bytes, the queue QueueObjectForRegroup appends to
    u8 pad1ED8[0x1EE0 - 0x1ED8];
    Vec4 gravity;           // 0x1EE0: (0, 0, -1500), or -900 under BUTTON_CODE_FLAG_LOW_GRAVITY (InitWorldPools); each 0x03 object's at set-up (InitCollider), which the player replaces (InitPlayer), class 0x3D zeroes and the level's gravity property can override; and some effects' acceleration
    s32 scriptEntryCount;   // 0x1EF0: the number of scriptEntries (LoadScriptEntryTable)
    WorldScriptEntry* scriptEntries; // 0x1EF4: 8-byte entries, an expression and the scope it was evaluated in (LoadScriptEntryTable, GetScriptEntryScope, EvalScriptEntry)
    s32 scheduledCallsKey;  // 0x1EF8: the stream's name count (LoadScriptEntryTable), the key of the world scope's list of delayed calls (ScheduleScriptCall adds, RunDueDelayedScriptCalls runs); one past the level's names [inference]
    s32 cloneBatchCount;    // 0x1EFC
    CloneBatch cloneBatches[8]; // 0x1F00: the batches of clones PushCloneBatch makes, popped by PopSpawnedClone
    u8 pad1F40[0x2300 - 0x1F40];
    s32 clueBottleCount;    // 0x2300: the level's clue bottles (InitClueBottle numbers them)
    s32 signalRepeaterCount; // 0x2304: numbers class 0x38's objects (InitSignalRepeater)
    f32 deadlineTime;       // 0x2308: the game time after which a sprint hourglass at rest vanishes (UpdateSprintHourglass); a level property, 15 at set-up
    f32 timerDuration;      // 0x230C: the Master Thief Sprint's time in seconds (SetSprintCaptionState starts the timer at it plus 0.99); a level property, 180 at set-up, replaced by the level entry's when that is not 0 (InitSprintCaption)
    KeyRecord* commentaryRecord; // 0x2310: the level's commentary stream (LoadWorld's optional key record, else its LevelEntry's: InitSprintCaption); StartLockedStreamVoice plays it
    const char* creditsText; // 0x2314: the credits text (LoadWorld's stream string, else its LevelEntry's: InitSprintCaption) the sprint caption shows with the commentary
    f32 soundLevel;         // 0x2318: a script property: SetWorldSoundLevel sends it to the IOP as it is (no +20), overriding the stepping (g_previousSoundLevel = -100)
    s32 padSelectHolds;     // 0x231C: how many holds of the pad select flag
    s32 letterboxHolds;     // 0x2320: how many holds keep the letterbox bars (g_letterboxElement) shown (ShowLetterbox, HideLetterbox)
    PlacedObject* activeFollower; // 0x2324: the object whose screen elements are shown (SetWorldActiveFollower: the bosses, the minigame managers, the swamp skiff, the path followers); NotifyWorldActiveFollower calls its showScreenElements each frame
    IopChannelSetting channel2[4]; // 0x2328: the stack of IOP channel 2 settings (PushIopChannel2Setting pushes, PopIopChannel2Setting pops)
    s32 channel2Count;      // 0x2348
    f32 value;              // 0x234C: the value that approaches valueTarget
    f32 valueTarget;        // 0x2350
    s32 coinsEnabled;       // 0x2354: set while guards and breakables drop coins (DropRewardPickups) and the coin counter shows; a level property, 1 at set-up
    s32 beatBossLoaded;     // 0x2358: 1 after InitMzRubyBoss, the beat-keeping class 0x13's set-up
    s32 allowedVaultRewards; // 0x235C: the VaultReward bits usable in this world (GetUsableVaultRewards masks GameProgress::vaultRewards with it): all at set-up (0xF03FFFFF), a level's script takes some out (DisallowScriptVaultRewardBit)
};

typedef char check_World[sizeof(World) == 0x2360 ? 1 : -1];

// The world: every view in the sources reaches it through this pointer. world.cpp defines it (= 0).
extern World* g_currentWorld;

void InitWorldPools(World* self);      // 0x6C's init
void UpdateWorld(World* self, f32 dt); // 0x6C's update (every frame)

#endif
