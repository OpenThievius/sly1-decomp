// SPDX-License-Identifier: CC0-1.0
// World: the level being played, which every one of its objects points to (BaseObject::world). It
// holds the tree's root and the lists the frame's work goes through, the pools the level's records
// come from, and the level's own settings.
#ifndef WORLD_H
#define WORLD_H

#include "placed_object.h"
#include "shapes.h"
#include "value_range.h"

struct VisibilityAreaTree; // visibility_area_tree.h
struct ScriptCell;         // script_value.h
struct Vault;
struct DiscFileKey;
struct EffectSystem;
struct BodyContactTable;   // collider.h
struct Collider;
struct QueuedCall;         // queued_call.h

// The state of a pair of contact tables (World::contactPairFlags, the same at both orders;
// SetContactPairFlags).
enum ContactPairFlag {
    CONTACT_PAIR_OVERLAP_AXIS0 = 0x01,  // the bodies' boxes overlap on sweep axis 0 (SortSweepAxes)
    CONTACT_PAIR_OVERLAP_AXIS1 = 0x02,  // ... on sweep axis 1
    CONTACT_PAIR_OVERLAP_AXIS2 = 0x04,  // ... on sweep axis 2
    CONTACT_PAIR_NOT_EXCLUDED = 0x08,   // neither body's class ignores the other (InitContactPairFlags)
    CONTACT_PAIR_ACTIVE = 0x0F,         // all four: the pair gets contact rows
    CONTACT_PAIR_FORCED = 0x40,         // rows whatever the boxes do
    CONTACT_PAIR_LINKED = 0x80,         // its contact rows are in both tables
};

#define WORLD_CONTACT_TABLE_COUNT 256  // World::contactTables, one for each body
#define SWEEP_AXIS_COUNT 3
#define SWEEP_AXIS_ENTRIES 512          // two for each contact table; more bodies than those are never
                                        // spawned (IsWorldBodyLimitReached), and nothing checks it

// One end of a body's bounding box on a sweep axis.
struct SweepEntry {
    s32 end;                // 0 the low end, 1 the high one
    Collider* body;
    f32* bound;             // the end's place on the axis, in the body's bounds
};

typedef char check_SweepEntry[sizeof(SweepEntry) == 12 ? 1 : -1];

// The ends of every body's box on one axis of the world, sorted by place (SortSweepAxes).
struct SweepAxis {
    SweepEntry entries[SWEEP_AXIS_ENTRIES];
};

// A free slot of a FreeListPool.
struct FreeSlot {
    FreeSlot* next;
};

// A pool of records of one size, the free ones linked through their first word (PopFreeSlot,
// PushFreeSlot).
struct FreeListPool {
    s32 size;
    u8* base;
    FreeSlot* head;
};

// An ambient sound of the level, played at random (AddWorldSoundEntry, StartWorldSoundEntries).
struct WorldSoundEntry {
    s32 sound;              // its g_soundEntries row
    ValueRange interval;    // the seconds between its plays; 4 to 6 by default
    ValueRange distance;    // the distance from the listener it plays at; 3000 to 8000 by default
};

// A setting of an IOP channel: the index into its table and the value (PushIopChannel2Setting).
struct IopChannelSetting {
    s32 index;
    s32 value;
};

// Copies of one object made ahead of time (PushCloneBatch): how many are left, and the copies.
struct CloneBatch {
    s32 count;
    PlacedObject** copies;
};

// An expression of the level's script and the scope it was evaluated in, 0 until EvalScriptEntry
// evaluates it.
struct WorldScriptEntry {
    ScriptCell* expr;
    ScriptScope* scope;
};

// The slots of World::keyedObjects the code reads, each the object a level stores under that key:
// most draw a kind of effect (effect.cpp), or are told of something (their receiveMessage method).
enum WorldKeyedSlot {
    WORLD_KEYED_SPLASH_SPAWNERS = 0,    // a group of effect spawners, sent a spawn message where a fast collider
                                        // enters a splashing liquid (SpawnSplashAtPoint)
    WORLD_KEYED_DROPLET_EFFECT = 1,
    WORLD_KEYED_RIPPLE_EFFECT = 2,
    WORLD_KEYED_GROWING_EFFECT = 3,
    WORLD_KEYED_SPARK_EFFECT = 4,
    WORLD_KEYED_SCALED_EFFECT = 5,
    WORLD_KEYED_DROPPING_EFFECT = 6,
    WORLD_KEYED_BEAM_EFFECT = 7,        // the beam of trail segments and of a dropping effect's streak
    WORLD_KEYED_BLAST_EFFECT = 8,
    WORLD_KEYED_SMOKE_PUFF = 9,         // also sent the effect spawners' point events (SpawnSmokePuff)
    WORLD_KEYED_WIDE_TRAIL_EFFECT = 10,
    WORLD_KEYED_DEFAULT_BEAM = 11,      // draws the beams of a streaked effect or a security device that names none
    WORLD_KEYED_OUTLINE_DASH = 16,      // the long streak's and the phased effect's
    WORLD_KEYED_SHADOW_CONE = 17,       // the drop shadow of every placed object with a shadow radius: a cone 100
                                        // units in radius and depth, scaled to each (QueueObjectShadow)
    WORLD_KEYED_GLINT_EFFECT = 18,
    WORLD_KEYED_CLUE_BOTTLE_MARKER = 23, // the marker the Binocucom shows on a clue bottle
    WORLD_KEYED_BREAKABLE_MARKER = 27,  // the marker the Binocucom shows on a breakable
    WORLD_KEYED_TRAIL_SINK = 29,        // sent the points of a controllable's trail
                                        // (EmitControllableKeyTrail)
    WORLD_KEYED_PICKUP_VANISH_EFFECT = 30,   // told when a pickup vanishes or is collected
};

#define KEYED_OBJECT_COUNT 31           // World::keyedObjects
#define WORLD_HASH_LIST_COUNT 512       // World::hashLists, a power of two (the hash is masked to it)
#define CLASS_DESCRIPTOR_COUNT 149      // the entries of g_classDescriptorTable, ending with g_emptyClass
#define WORLD_SOUND_ENTRY_MAX 16        // World::soundEntries
#define WORLD_CLONE_BATCH_CAPACITY 8    // World::cloneBatches
#define IOP_CHANNEL2_STACK_MAX 4        // World::channel2
#define WORLD_REGROUP_CAPACITY 1024     // World::regroupObjects

struct World : BaseObject {
    // The objects.
    s32 colliderCount;
    s32 bodyCount;          // the bodies: the colliders without a parent
    ObjectList bodies;      // linked at Collider::bodyLink
    ObjectList rootObjects; // the objects without a parent
    ObjectList rootPlacedObjects; // the placed objects without a parent
    ObjectList activeRoots; // those of them that are awake (their group is active) and run on game time
    ObjectList updatedObjects; // the awake colliders: the contact passes, updateBody and the post-update
    ObjectList stepClockRoots; // the root placed objects that run on the frame step clock, while paused too
                            // (PlacedObject::frameStepClock)
    ObjectList hashLists[WORLD_HASH_LIST_COUNT]; // the objects by the hash of their id (GetObjectHashList)
    BaseObject* objectsByClass[CLASS_DESCRIPTOR_COUNT]; // the objects of each class, newest first

    // Contacts (world_contacts.cpp).
    SweepAxis* sweepAxes;   // the three axes the bodies' boxes are sorted along
    u8* contactPairFlags;   // ContactPairFlag bits for each pair of contact tables
    BodyContactTable* contactTables; // one for each body
    BodyContactTable* freeContactTables;
    BodyContactTable* usedContactTables;
    s32 sweepAxesSorted;
    FreeListPool contactRowPool; // ContactRow
    FreeListPool contactPool; // BodyContact

    // The pools and lists of the level's other records.
    FreeListPool colliderAttachmentPool; // ColliderAttachment
    FreeListPool queuedCallPool; // QueuedCall, and ObjectCallback
    FreeListPool poseSourcePool; // PoseSource and its kinds
    FreeListPool effectPool; // Effect
    EffectSystem* freeEffectSystems;
    EffectSystem* sharedEffectSystem; // owns the effects that ask for no owner of their own
    FreeListPool particleChunkPool; // ParticleChunk
    FreeListPool particleSecondEndPool; // the second ends of a curved particle system's chunk
    FreeListPool animationPlayerPool; // AnimationPlayer
    ObjectList animationPlayers; // the players that run on game time
    ObjectList stepClockAnimationPlayers; // the players of objects on the frame step clock
    ObjectList endedAnimationPlayers; // the players that ended this frame, given back after the update
    FreeListPool stateWalkerPool; // StateWalker
    ObjectList stateWalkers;
    FreeListPool playingSoundPool; // PlayingSound
    ObjectList playingSounds;
    FreeListPool soundLevelEntryPool; // SoundLevelEntry
    ObjectList soundLevelEntries;
    FreeListPool delayedEffectBurstPool; // DelayedEffectBurst
    ObjectList delayedEffectBursts;
    ObjectList lights;      // UploadLightVolumes sorts them each frame
    FreeListPool projectorPool; // TextureProjector
    ObjectList projectors;
    FreeListPool touchedPartLinkPool; // TouchedPartLink
    FreeListPool objectFadePool; // ObjectFade
    ObjectList gameClockFades; // the fades of the objects that run on game time
    ObjectList stepClockFades; // the fades of the objects on the frame step clock

    // The objects of some classes.
    ObjectList objectGroups;
    ObjectList bees;        // the bees in mode 0; unused
    ObjectList pickups;
    ObjectList rats;
    ObjectList ratHoles;
    ObjectList darts;
    ObjectList spirePoints;
    ObjectList rails;
    ObjectList perchCurves; // the curves bees land on (FindBeeLandingPoint)
    ObjectList lasers;
    ObjectList activeParticleSystems;
    ObjectList freeParticleSystems;
    ObjectList chickenHuntAgents;
    ObjectList runningScreenFlashes;

    Vault* vault;           // the level's vault while it is not opened
    BaseObject* keyedObjects[KEYED_OBJECT_COUNT]; // the objects the level stores by key (WorldKeyedSlot)

    // The level's look and sound.
    Rgba fillColor;         // the color the screen is cleared to
    f32 ambientDarkLevel;   // the light every surface gets in its dark tone (LightTone), 0 to 1; read as 0 to 255
    f32 ambientMidLevel;    // and in its middle tone
    s32 soundBank;          // the level's sound bank, -1 for none; sounds of other banks but 0 are not played
    DiscFileKey* levelMusicKey;
    s32 musicOn;            // 0 silences the level music while the level loads
    f32 musicVolume;        // the music's volume factor
    s32 soundCount;
    WorldSoundEntry soundEntries[WORLD_SOUND_ENTRY_MAX];
    VisibilityAreaTree* visibilityAreaTree;

    QueuedCall* queuedCallHead; // the calls RunQueuedCalls runs next (AppendQueuedCall)
    QueuedCall* queuedCallTail;
    s32 regroupCount;
    PlacedObject** regroupObjects; // the objects RegroupQueuedObjects will sort into groups again
    Vec4 gravity;           // each collider's at set-up, and some effects' acceleration

    // The level's script (object_properties.cpp).
    s32 scriptEntryCount;
    WorldScriptEntry* scriptEntries;
    s32 scheduledCallsKey;  // the key of the scope's list of delayed calls, one past the level's names

    s32 cloneBatchCount;
    CloneBatch cloneBatches[WORLD_CLONE_BATCH_CAPACITY];
    u8 reservedAfterCloneBatches[960];
    s32 clueBottleCount;
    s32 signalRepeaterCount;

    // The Master Thief Sprint.
    f32 hourglassVanishTime; // the game time after which an hourglass at rest vanishes; 15 at set-up
    f32 sprintDuration;     // the sprint's time in seconds; 180 at set-up
    DiscFileKey* commentaryKey; // the developer commentary the sprint unlocks
    const char* creditsText; // the credits shown with it

    f32 soundLevel;         // the sound level a script sets in place of the stepped one (SetWorldSoundLevel)
    s32 padSelectHolds;     // the holds on PAD_SELECT_SCENE (AcquirePadSelectFlag)
    s32 letterboxHolds;     // the holds that keep the letterbox bars shown (ShowLetterbox)
    PlacedObject* hudOwner; // the boss, minigame manager or vehicle whose screen elements are shown (UpdateWorldHud)
    IopChannelSetting channel2[IOP_CHANNEL2_STACK_MAX]; // the stack of IOP channel 2 settings
    s32 channel2Count;
    f32 brightness;         // multiplies the color of everything but the model parts at full brightness
    f32 brightnessTarget;   // eased to (UpdateWorldBrightness)
    s32 coinsEnabled;       // guards and breakables drop coins and the coin counter shows
    s32 beatBossLoaded;     // the level has Mz. Ruby, whose fight keeps the beat of the music
    s32 allowedVaultRewards; // the VaultReward bits usable in the level (GetUsableVaultRewards)
};

typedef char check_World[sizeof(World) == 0x2360 ? 1 : -1];

#endif
