// SPDX-License-Identifier: CC0-1.0
// The game's progress (game_progress.h) with the level names and the level table's queries, the
// activation groups that freeze what is far from the camera, collision mesh copies, the GIF writer
// (packet_writer.h) and the vertex batch (vertex_batch.h).
#include "common.h"
#include "float_bits.h"
#include "world_load_request.h"
#include "class_id.h"
#include "movie.h"
#include "button_code.h"
#include "pause_menu_page.h"
#include "activation_group.h"
#include "placed_object.h"
#include "world.h"
#include "animation.h"
#include "sound_params.h"
#include "vu0.h"
#include "collider.h"
#include "list_iter.h"
#include "list_walk.h"
#include "packet_writer.h"
#include "game_progress.h"
#include "memory_card.h"
#include "screen_fade.h"
#include "level_definition.h"
#include "vertex_batch.h"
#include "shapes.h"
#include "word_copy.h"
#include "camera.h"
#include "light.h"
#include "object_finder.h"
#include "element_stack.h"
#include "mesh_collision.h"
#include "trigger_volume.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/signal_repeater.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/movie_player.h"
#include "functions/chest_hunt.h"
#include "functions/placed_object.h"
#include "functions/placed_object_model.h"
#include "functions/sound_system.h"
#include "functions/world.h"
#include "functions/switch.h"
#include "functions/main_loop.h"
#include "functions/assist_controller.h"
#include "functions/object_list.h"
#include "functions/packet_writer.h"
#include "functions/element_stack.h"
#include "functions/vif_writer.h"
#include "vif_unpack.h"
#include "functions/screen_fade.h"
#include "placed_model_parts.h"
#include "model_part.h"
#include "gs_registers.h"
#include "functions/pause_menu.h"
#include "functions/camera.h"
#include "functions/camera_zone.h"
#include "functions/sprint_commentary.h"
#include "functions/effect_spawner.h"
#include "functions/game_progress.h"
#include "functions/global_tables.h"
#include "functions/memory_card.h"
#include "functions/memory_move.h"
#include "functions/memory_set.h"
#include "functions/pad_input.h"
#include "functions/render_frame.h"
#include "functions/screen_element_set.h"
#include "vu_programs.h"
#include "level_data_ids.h"
#include "unaligned_word.h"
#include "power_up.h"
#ifdef VERSION_EU
#include "pal_language.h"
#endif

// A position with a fourth word, as the vertex packets write them.
struct VifPoint {
    Vec3 v;
    f32 w;
};

// The headers of the unlit and the lit vertex packet, as VU1 reads them (docs/VU_MICROCODE.md): the
// addresses of the packet's parts, in quadwords.
struct UnlitUnpackHeader {
    u16 arrayOffset;        // the vertices, arrayCount quadwords each
    u16 frameDataOffset;
    u8 reserved0[4];
    u16 frameOffsets[4];    // the GIF tags of each of the material's passes
    u16 arrayCount;
    u8 reserved1[6];
};

struct LitUnpackHeader {
    u16 arrayOffset;
    u16 arraysEnd;          // where the lit programs' loops over the vertices stop
    u8 reserved0[4];
    u16 frameOffsets[3];
    u16 lightAccumulators;  // a quadword of light per vertex, which the programs add into
    u16 arrayCount;
    u8 reserved1[6];
};

#ifdef VERSION_EU
extern "C" u32 GetSystemLanguage(void);
#endif

// Returns v clamped between lo and hi.
static inline s32 ClampInt(s32 v, s32 lo, s32 hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

GameProgress g_saveDataBlock;

#ifdef VERSION_EU
// The languages the menus offer, in the order of each level's keys.
s32 g_languageIds[PAL_LANGUAGE_COUNT] = {
    PAL_LANGUAGE_ID_ENGLISH, PAL_LANGUAGE_ID_FRENCH, PAL_LANGUAGE_ID_GERMAN, PAL_LANGUAGE_ID_SPANISH, PAL_LANGUAGE_ID_ITALIAN
};
s32 g_languageCount = PAL_LANGUAGE_COUNT;
#endif

// The game being played: its progress, and the records in it of the episode and the level.
GameProgress* g_saveData = &g_saveDataBlock;
EpisodeProgress* g_currentEpisode = g_saveDataBlock.episodes;
LevelProgress* g_currentLevel = g_saveDataBlock.episodes[0].levels;
s32 g_previousEpisodeIndex = EPISODE_NONE;
char g_missingLevelName[] = "<none>";
Counter g_sprintSpeedUpCounter = { { 0 }, 0 };
#ifdef VERSION_EU
// The language being played, an index in g_languageIds.
s32 g_languageIndex = 0;
#endif

#ifndef VERSION_EU
extern const char g_levelNameSplash[] = "Splash";
extern const char g_levelNameParisFrance[] = "Paris, France";
extern const char g_levelNameTheHideout[] = "The Hideout";
extern const char g_levelNameAStealthyApproach[] = "A Stealthy Approach";
extern const char g_levelNameProwlingTheGrounds[] = "Prowling the Grounds";
extern const char g_levelNameHighClassHeist[] = "High Class Heist";
extern const char g_levelNameIntoTheMachine[] = "Into the Machine";
extern const char g_levelNameACunningDisguise[] = "A Cunning Disguise";
extern const char g_levelNameTheFireDownBelow[] = "The Fire Down Below";
extern const char g_levelNameTreasureInTheDepths[] = "Treasure in the Depths";
extern const char g_levelNameTheGunboatGraveyard[] = "The Gunboat Graveyard";
extern const char g_levelNameTheEyeOfTheStorm[] = "The Eye of the Storm";
extern const char g_levelNameARockyStart[] = "A Rocky Start";
extern const char g_levelNameMuggshotsTurf[] = "Muggshot's Turf";
extern const char g_levelNameBoneyardCasino[] = "Boneyard Casino";
extern const char g_levelNameMurraysBigGamble[] = "Murray's Big Gamble";
extern const char g_levelNameAtTheDogTrack[] = "At the Dog Track";
extern const char g_levelNameTwoToTango[] = "Two to Tango";
extern const char g_levelNameStraightToTheTop[] = "Straight to the Top";
extern const char g_levelNameBackAlleyHeist[] = "Back Alley Heist";
extern const char g_levelNameLastCall[] = "Last Call";
extern const char g_levelNameTheDreadSwampPath[] = "The Dread Swamp Path";
extern const char g_levelNameTheSwampsDarkCenter[] = "The Swamp's Dark Center";
extern const char g_levelNameTheLairOfTheBeast[] = "The Lair of the Beast";
extern const char g_levelNameAGraveUndertaking[] = "A Grave Undertaking";
extern const char g_levelNamePiranhaLake[] = "Piranha Lake";
extern const char g_levelNameDescentIntoDanger[] = "Descent into Danger";
extern const char g_levelNameAGhastlyVoyage[] = "A Ghastly Voyage";
extern const char g_levelNameDownHomeCooking[] = "Down Home Cooking";
extern const char g_levelNameADeadlyDance[] = "A Deadly Dance";
extern const char g_levelNameAPerilousAscent[] = "A Perilous Ascent";
extern const char g_levelNameInsideTheStronghold[] = "Inside the Stronghold";
extern const char g_levelNameFlamingTempleOfFlame[] = "Flaming Temple of Flame";
extern const char g_levelNameTheUnseenFoe[] = "The Unseen Foe";
extern const char g_levelNameTheKingOfTheHill[] = "The King of the Hill";
extern const char g_levelNameRapidFireAssault[] = "Rapid Fire Assault";
extern const char g_levelNameDuelByTheDragon[] = "Duel by the Dragon";
extern const char g_levelNameADesperateRace[] = "A Desperate Race";
extern const char g_levelNameFlameFu[] = "Flame Fu!";
extern const char g_levelNameAHazardousPath[] = "A Hazardous Path";
extern const char g_levelNameBurningRubber[] = "Burning Rubber";
extern const char g_levelNameADaringRescue[] = "A Daring Rescue";
extern const char g_levelNameBentleyComesThrough[] = "Bentley Comes Through";
extern const char g_levelNameATemporaryTruce[] = "A Temporary Truce";
extern const char g_levelNameSinkingPeril[] = "Sinking Peril";
extern const char g_levelNameAStrangeReunion[] = "A Strange Reunion";
#else
// The console's language setting (SystemLanguage) for each of the game's language ids.
struct PalSystemLanguageCodes {
    s32 codes[PAL_LANGUAGE_ID_COUNT];
};
extern const PalSystemLanguageCodes g_systemLanguageCodes = { {
    SYSTEM_LANGUAGE_ENGLISH, SYSTEM_LANGUAGE_FRENCH, SYSTEM_LANGUAGE_ITALIAN, SYSTEM_LANGUAGE_GERMAN,
    SYSTEM_LANGUAGE_SPANISH, SYSTEM_LANGUAGE_JAPANESE, SYSTEM_LANGUAGE_NONE
} };
#endif

// Queues an object to have its cluster built again this frame (RegroupQueuedObjects), once.
void QueueObjectForRegroup(World* world, PlacedObject* obj)
{
    u64 flags = obj->flags;
    if (!(flags & PLACED_FLAG_REGROUP_QUEUED)) {
        obj->flags = flags | PLACED_FLAG_REGROUP_QUEUED;
        world->regroupObjects[world->regroupCount++] = obj;
    }
}

// Joins other's cluster onto the end of self's, whose members then all have self as their owner.
void MergeObjectClusters(World* world, PlacedObject* self, PlacedObject* other)
{
    ListFrame frame;
    if (self != other) {
        for (PlacedObject* member = (PlacedObject*)other->cluster.head; member;
             member = (PlacedObject*)member->clusterLink.next) {
            member->clusterOwner = self;
        }
        SpliceListToEnd(&self->cluster, &other->cluster);
    }
}

// Breaks the cluster of an owner apart: each member gets a cluster of its own again and is queued for
// regrouping.
void DissolveObjectCluster(World* world, PlacedObject* owner)
{
    ListFrame walk;
    PlacedObject* member;
    BeginListWalk(&walk, &owner->cluster);
    while ((member = NextInList<PlacedObject>(&walk))) {
        if (member != owner) {
            RemoveFromList(&owner->cluster, member);
            member->clusterOwner = member;
            member->cluster.tail = member;
            member->cluster.head = member;
        }
        QueueObjectForRegroup(world, member);
    }
    EndListWalk(&walk);
}

// Joins the clusters of an activation group's attached members into the first one's.
void MergeActivationGroup(World* self, ObjectSet* group)
{
    s32 i;
    for (i = 0; i < group->count; i++) {
        if (IsObjectAttached(group->objects[i])) {
            break;
        }
    }
    s32 first = i;
    for (; i < group->count; i++) {
        if (IsObjectAttached(group->objects[i])) {
            MergeObjectClusters(self, group->objects[first]->clusterOwner, group->objects[i]->clusterOwner);
        }
    }
}

// Adds an activation group of two or more objects to its members' lists of groups and joins their clusters.
void RegisterActivationGroup(World* world, ObjectSet* group)
{
    if (group->count >= 2) {
        for (s32 i = 0; i < group->count; i++) {
            PlacedObject* member = group->objects[i];
            if ((u32)member->activationGroupCount < PLACED_OBJECT_GROUP_CAPACITY) {
                member->activationGroups[member->activationGroupCount++] = group;
            }
        }
        MergeActivationGroup(world, group);
    }
}

// Removes the last entry equal to value from an array of pointers, if there is one.
void RemoveFromPointerArray(s32* count, void** entries, void* value)
{
    s32 i = *count;
    do {
        i--;
        if (i < 0) {
            return;
        }
    } while (entries[i] != value);
    // Bug: moves down the first entries, not those after the one removed.
    MoveMemory(entries, entries + 1, (*count - i) * sizeof(void*) - sizeof(void*));
    (*count)--;
}

// Takes an activation group of two or more objects out of its members' lists of groups and breaks their
// common cluster apart.
void UnregisterActivationGroup(World* world, ObjectSet* group)
{
    s32 i;
    PlacedObject* member;
    if (group->count >= 2) {
        for (i = 0; i < group->count; i++) {
            member = group->objects[i];
            RemoveFromPointerArray(&member->activationGroupCount, (void**)member->activationGroups, group);
        }
        for (i = 0; i < group->count; i++) {
            member = group->objects[i];
            if (member->clusterOwner) {
                DissolveObjectCluster(world, member->clusterOwner);
                break;
            }
        }
    }
}

// Builds the clusters of the queued objects again: each that owns its cluster joins those of the
// activation groups it belongs to.
void RegroupQueuedObjects(World* world)
{
    s32 i = world->regroupCount;
    for (i--; i >= 0; i--) {
        PlacedObject* obj = world->regroupObjects[i];
        obj->flags &= ~PLACED_FLAG_REGROUP_QUEUED;
        if (obj->clusterOwner == obj) {
            s32 j = obj->activationGroupCount;
            for (j--; j >= 0; j--) {
                MergeActivationGroup(world, obj->activationGroups[j]);
            }
        }
    }
    world->regroupCount = 0;
}

// Freezes or unfreezes an object and the placed objects under it.
void SetObjectTreeFrozen(PlacedObject* self, s32 frozen)
{
    ListFrame frame;
    if (self->desc->setFrozen) {
        self->desc->setFrozen(self, frozen);
    }
    for (PlacedObject* child = (PlacedObject*)self->children.head; child; child = (PlacedObject*)child->next) {
        if (child->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
            SetObjectTreeFrozen(child, frozen);
        }
    }
}

// Returns whether a placed object is frozen, also through out.
s32 GetPlacedObjectFrozen(PlacedObject* self, s32* out)
{
    s32 frozen = (self->flags & PLACED_FLAG_FROZEN) != 0;
    *out = frozen;
    return frozen;
}

// Freezes a placed object, stopping its motion and its sound, or unfreezes it and restores them.
void SetPlacedObjectFrozen(PlacedObject* self, s32 frozen)
{
    if (frozen != 0) {
        self->frozenVelocity = self->velocity;
        self->frozenSpin = self->spin;
        self->eventTimer = 0.0f;
        if (self->soundParams) {
            EndPlayingSound(self->soundParams->sound, 0);
        }
        self->descriptor()->setVelocity(self, &g_zeroVector);
        self->descriptor()->setSpin(self, &g_zeroVector);
        self->flags |= PLACED_FLAG_FROZEN;
    } else {
        self->flags &= ~PLACED_FLAG_FROZEN;
        self->descriptor()->setVelocity(self, &self->frozenVelocity);
        self->descriptor()->setSpin(self, &self->frozenSpin);
        SoundParams* sound = self->soundParams;
        if (sound) {
            StartSoundEffect(sound->soundId, &sound->sound, self, NULL, sound->farRange, sound->nearRange,
                             sound->baseVolume, sound->pitch, sound->dopplerScale, &sound->interval, NULL);
        }
    }
}

// Freezes a collider, also locking its anchors and forgetting what it touches, or unfreezes it and restores
// its anchors.
void SetColliderFrozen(Collider* self, s32 frozen)
{
    if (frozen != 0) {
        self->savedLinearAnchorMode = self->linearAnchor.mode;
        self->savedAngularAnchorMode = self->angularAnchor.mode;
        SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
        Vu0::Q(self->acceleration) = Vu0::Zero();
        Vu0::Q(self->spinAcceleration) = Vu0::Zero();
        ReleaseTouchedPartLinks(self->world, self->touching);
        self->touching = NULL;
        SetPlacedObjectFrozen(self, 1);
    } else {
        SetPlacedObjectFrozen(self, 0);
        SetColliderAnchors(self, self->savedLinearAnchorMode, NULL, self->savedAngularAnchorMode, NULL);
    }
}

// Chooses each frame which clusters of root objects are active. An active cluster moves and is updated
// (World::activeRoots and updatedObjects), an inactive one is frozen. A cluster is active as soon as one
// member is forced on or can be seen by the camera within its fade distance, and inactive as soon as one
// is forced off.
void UpdateGroupsNearCamera(World* world)
{
    for (PlacedObject* root = (PlacedObject*)world->rootPlacedObjects.head; root;
         root = (PlacedObject*)root->rootListLink.next) {
        if (root->clusterOwner != root) {
            continue;
        }
        PlacedObject* member = (PlacedObject*)root->cluster.head;
        PlacedObject* first = member;
        // The first member that decides ends the search; member is left null when the cluster is to be inactive
        if (member) {
            do {
                Camera* camera = g_camera;
                s32 mode = (s32)(member->flags >> PLACED_FLAG_GROUP_MODE_SHIFT) & 3;
                if (mode == PLACED_GROUP_MODE_FORCE_ON) {
                    break;
                }
                if (mode == PLACED_GROUP_MODE_FORCE_OFF) {
                    member = NULL;
                    break;
                }
                if ((member->visibilityMask & camera->areaMask) == camera->areaMask) {
                    f32 reach = member->outerFadeDistance + member->boundRadius;
                    u128 offset = Vu0::Sub(Vu0::Q(member->worldPos), Vu0::Q(camera->position));
                    f32 distanceSquared = Vu0::ToFpuFloat(Vu0::Dot(offset, offset));
                    if (!(reach * reach < distanceSquared)) {
                        break;
                    }
                }
                member = (PlacedObject*)member->clusterLink.next;
            } while (member);
        }
        s32 active = member != NULL;
        member = first;
        if (!member) {
            continue;
        }
        u64 activeBit = (u64)active << PLACED_FLAG_IN_ACTIVE_LISTS_BIT;
        u64 keepMask = ~(u64)PLACED_FLAG_IN_ACTIVE_LISTS;
        for (; member; member = (PlacedObject*)member->clusterLink.next) {
            if (active != ((member->flags & PLACED_FLAG_IN_ACTIVE_LISTS) != 0)) {
                if (active != 0) {
                    SetObjectTreeFrozen(member, 0);
                    AppendToList(&world->activeRoots, member);
                    if (member->desc->flags & CLASS_FLAG_COLLIDER) {
                        AppendToList(&world->updatedObjects, member);
                    }
                } else {
                    SetObjectTreeFrozen(member, 1);
                    RemoveFromList(&world->activeRoots, member);
                    if (member->desc->flags & CLASS_FLAG_COLLIDER) {
                        RemoveFromList(&world->updatedObjects, member);
                    }
                }
                member->flags = (member->flags & keepMask) | activeBit;
            }
        }
    }
}

// Brings the clusters and the lists of active objects up to date, each frame.
void UpdateWorldObjectLists(World* world)
{
    RegroupQueuedObjects(world);
    UpdateGroupsNearCamera(world);
}

// Starts an activation group: finds its members under its parent and registers them as a group.
void StartActivationGroup(ActivationGroup* self)
{
    StartObject(self);
    World* world = self->world;
    ObjectSet* members = &self->members;
    members->items = (BaseObject**)AllocateFrontMemory(self->idCount * sizeof(BaseObject*));
    for (s32 i = 0; i < self->idCount; i++) {
        BaseObject* obj = FindDescendantById(world, self->ids[i], self->parent);
        if (obj) {
            members->items[members->count++] = obj;
        }
    }
    RegisterActivationGroup(world, &self->members);
}

// Adds a member's id to an activation group.
void AddActivationGroupId(ActivationGroup* self, s32 id)
{
    self->ids[self->idCount++] = id;
}

// Starts the first game session. PAL first picks the language of the console's setting, or English
// when the game does not offer it.
void InitGameSession()
{
#ifdef VERSION_EU
    g_languageIndex = 0;
    SelectLanguageFromSystem(GetSystemLanguage());
#endif
    ResetGameSessionAndFade();
}

#ifdef VERSION_EU
// Selects the offered language of a console language setting (SystemLanguage), if there is one.
void SelectLanguageFromSystem(s32 systemLanguage)
{
    PalSystemLanguageCodes systemLanguages = g_systemLanguageCodes;
    for (u32 i = 0; i < PAL_LANGUAGE_COUNT; i++) {
        if (systemLanguage == systemLanguages.codes[g_languageIds[i]]) {
            g_languageIndex = i;
            break;
        }
    }
}

// Selects the offered language with a language id (PalLanguageId).
void SelectLanguage(s32 languageId)
{
    for (u32 i = 0; i < PAL_LANGUAGE_COUNT; i++) {
        if (languageId == g_languageIds[i]) {
            g_languageIndex = i;
            break;
        }
    }
}

// Returns the level whose world file has this key in any language, or null.
const LevelDefinition* FindLevelDefinitionByAnyKey(const DiscFileKey* worldKey)
{
    const LevelDefinition* level = g_levelDefinitions;
    const LevelDefinition* end = level + LEVEL_COUNT;
    do {
        for (u32 language = 0; language < PAL_LANGUAGE_COUNT; language++) {
            if (IsSameDiscFile(worldKey, &level->keys[language])) {
                return level;
            }
        }
        level++;
    } while (level < end);
    return NULL;
}

#endif

#ifndef VERSION_EU
// Returns the level whose world file has this key, or null.
const LevelDefinition* FindLevelDefinitionByKey(const DiscFileKey* worldKey)
{
    const LevelDefinition* level = g_levelDefinitions;
    const LevelDefinition* end = g_levelDefinitions + LEVEL_COUNT;
    do {
        if (!IsSameDiscFile(worldKey, &level->key)) {
            level++;
        } else {
            return level;
        }
    } while (level < end);
    return NULL;
}
#endif

// Returns the level with this LevelId, or null.
const LevelDefinition* FindLevelDefinition(s32 id)
{
    const LevelDefinition* level = g_levelDefinitions;
    const LevelDefinition* end = g_levelDefinitions + LEVEL_COUNT;
    do {
        if (id != level->id) {
            level++;
        } else {
            return level;
        }
    } while (level < end);
    return NULL;
}

// Returns the name of the level with this id; "<none>", in PAL the empty text, when there is none.
#ifdef VERSION_EU
u16* GetLevelName(s32 id)
{
    const LevelDefinition* level = FindLevelDefinition(id);
    if (level) {
        return GetTextTableEntry(level->nameId);
    }
    return g_emptyText;
}
#else
char* GetLevelName(s32 id)
{
    const LevelDefinition* level = FindLevelDefinition(id);
    return level ? (char*)level->name : g_missingLevelName;
}
#endif

// Returns the key of a level's world file, in PAL the one of the language being played, or null for an id
// that no level has.
#ifdef VERSION_EU
const DiscFileKey* GetLevelFileKey(s32 id)
{
    const LevelDefinition* level = FindLevelDefinition(id);
    if (!level) {
        return NULL;
    }
    return &level->keys[g_languageIndex];
}
#else
const DiscFileKey* GetLevelFileKey(s32 id)
{
    return &FindLevelDefinition(id)->key;
}
#endif

// Returns the id of the level whose world file has this key, or LEVEL_NONE.
s32 GetLevelIdByKey(const DiscFileKey* worldKey)
{
#ifdef VERSION_EU
    const LevelDefinition* level = FindLevelDefinitionByAnyKey(worldKey);
#else
    const LevelDefinition* level = FindLevelDefinitionByKey(worldKey);
#endif
    return level ? level->id : LEVEL_NONE;
}

// Returns the goals of the level with this id (LevelFlag bits), none for an id that no level has.
u32 GetLevelGoals(s32 id)
{
    const LevelDefinition* level = FindLevelDefinition(id);
    return level ? level->goalFlags : 0;
}

// Counts the levels of an episode that have a treasure key, a vault and a Master Thief Sprint.
void CountEpisodeGoals(s32 episode, s32* keys, s32* vaults, s32* sprints)
{
    *keys = *vaults = *sprints = 0;
    const LevelDefinition* level = g_levelDefinitions;
    const LevelDefinition* end = g_levelDefinitions + LEVEL_COUNT;
    do {
        if (LEVEL_EPISODE(level->id) == episode) {
            if (level->goalFlags & LEVEL_FLAG_KEY) {
                (*keys)++;
            }
            if (level->goalFlags & LEVEL_FLAG_VAULT) {
                (*vaults)++;
            }
            if (level->goalFlags & LEVEL_FLAG_SPRINT) {
                (*sprints)++;
            }
        }
        level++;
    } while (level < end);
}

// Returns the goals reached over the whole game (LevelFlag bits): every key found, every vault opened,
// every sprint beaten. The key goal is the story, so it also needs the five bosses beaten.
s32 ComputeCompletedGoals(void)
{
    s32 goals = LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT;
    const LevelDefinition* level = g_levelDefinitions;
    const LevelDefinition* end = g_levelDefinitions + LEVEL_COUNT;
    do {
        LevelProgress* progress = GetLevelProgress(level->id);
        goals &= ~level->goalFlags | progress->flags;
        level++;
    } while (level < end);
    for (s32 i = EPISODE_TIDE_OF_TERROR; i <= EPISODE_LAST; i++) {
        if (!(g_saveData->episodes[i].flags & EPISODE_FLAG_BOSS_BEATEN)) {
            goals &= ~LEVEL_FLAG_KEY;
        }
    }
    return goals;
}

// Unlocks the movie an episode opens with.
void UnlockEpisodeMovie(s32 episode)
{
    switch (episode) {
    case EPISODE_TIDE_OF_TERROR: g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_TIDE_OF_TERROR); break;
    case EPISODE_SUNSET_SNAKE_EYES: g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_SUNSET_SNAKE_EYES); break;
    case EPISODE_VICIOUS_VOODOO: g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_VICIOUS_VOODOO); break;
    case EPISODE_FIRE_IN_THE_SKY: g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_FIRE_IN_THE_SKY); break;
    case EPISODE_COLD_HEART_OF_HATE: g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_COLD_HEART_OF_HATE); break;
    }
}

// Records an episode's boss as beaten and unlocks the movie of the defeat. Beating Mz. Ruby also earns her
// page, invisibility; beating the last boss finishes the story.
void MarkBossBeaten(s32 episode)
{
    g_saveData->episodes[episode].flags |= EPISODE_FLAG_BOSS_BEATEN;
    switch (episode) {
    case EPISODE_TIDE_OF_TERROR:
        g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_RALEIGH_HUNG_OUT_TO_DRY);
        break;
    case EPISODE_SUNSET_SNAKE_EYES:
        g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_MUGGSHOT_BUSTED);
        break;
    case EPISODE_VICIOUS_VOODOO:
        g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_MZ_RUBY_VEXED);
        g_saveData->vaultRewards |= VAULT_REWARD_INVISIBILITY;
        break;
    case EPISODE_FIRE_IN_THE_SKY:
        g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_PANDA_KING_ON_ICE);
        break;
    case EPISODE_COLD_HEART_OF_HATE:
        UnlockGoalRewards(LEVEL_FLAG_KEY);
        break;
    }
}

// Unlocks the movies earned by a goal reached over the whole game. The bonus movies may be skipped from the
// start.
void UnlockGoalRewards(s32 goal)
{
    switch (goal) {
    case LEVEL_FLAG_KEY:
        g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_TOKYO_POLICE_FILE) | MOVIE_BIT(MOVIE_TEN_SECONDS)
            | MOVIE_BIT(MOVIE_CREDITS);
        g_saveData->watchedMovies |= MOVIE_BIT(MOVIE_TOKYO_POLICE_FILE);
        break;
    case LEVEL_FLAG_VAULT:
        if (ComputeCompletedGoals() & LEVEL_FLAG_VAULT) {
            g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_THIEVIUS_RACCOONUS) | MOVIE_BIT(MOVIE_CREDITS);
        }
        break;
    case LEVEL_FLAG_SPRINT:
        if (ComputeCompletedGoals() & LEVEL_FLAG_SPRINT) {
            g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_MAKING_OF) | MOVIE_BIT(MOVIE_COMMERCIALS_AND_OUTTAKES);
            g_saveData->watchedMovies |= MOVIE_BIT(MOVIE_MAKING_OF) | MOVIE_BIT(MOVIE_COMMERCIALS_AND_OUTTAKES);
        }
        break;
    }
}

// Fades out to the hideout for a goal reached over the whole game, with the goal's movie and the credits
// playing first. The sprints' goal has no movie.
void FadeOutToGoalMovie(s32 goal)
{
    s32 movie = MOVIE_NONE;

    switch (goal) {
    case LEVEL_FLAG_KEY: movie = MOVIE_TEN_SECONDS; break;
    case LEVEL_FLAG_VAULT: movie = MOVIE_THIEVIUS_RACCOONUS; break;
    case LEVEL_FLAG_SPRINT: break;
    }
#ifdef VERSION_EU
    StartLevelFade(&g_hideoutLevelKey[g_languageIndex], OBJECT_ID_NONE, SCREEN_FADE_STYLE_SLOW);
#else
    StartLevelFade(&g_hideoutLevelKey, OBJECT_ID_NONE, SCREEN_FADE_STYLE_SLOW);
#endif
    if (movie != MOVIE_NONE) {
        QueueMovieWithSuccessor(movie, MOVIE_CREDITS);
    }
}

#define SLY_STARTING_LIVES 5

// Starts a new saved game, in Paris.
void ResetGameProgress(GameProgress* self)
{
    FillMemory(self, 0, sizeof(GameProgress));
    self->formatVersion = GAME_PROGRESS_FORMAT_VERSION;
    self->episodeIndex = EPISODE_PROLOGUE;
    self->vaultRewards = 0;
    self->size = sizeof(GameProgress);
    self->levelIndex = LEVEL_INDEX(LEVEL_PARIS_FRANCE);
    self->lives = SLY_STARTING_LIVES;
    self->lastPowerUp = POWER_UP_NONE;
    ApplyVibrationSetting(self);
}

// Returns the sum of the bytes of a saved game from totalTime to its end.
s32 ChecksumGameProgress(GameProgress* progress)
{
    u8* byte = (u8*)&progress->totalTime;
    s32 sum = 0;
    for (s32 i = 0; i < (u8*)(progress + 1) - (u8*)&progress->totalTime; i++) {
        sum += *byte++;
    }
    return sum;
}

// Makes the level of a world file the one being played, and marks it and its episode visited. The
// load's flags (WorldLoadFlag) say what happens to the session: lives and charms start again (always
// after a game over), the last checkpoint's flag table comes back, or everything starts again;
// otherwise the flag table is cleared.
void EnterLevel(const DiscFileKey* worldKey, s32 flags)
{
    s32 id = GetLevelIdByKey(worldKey);
    s32 episodeIndex = id != LEVEL_NONE ? LEVEL_EPISODE(id) : 0;
    s32 levelIndex = id != LEVEL_NONE ? LEVEL_INDEX(id) : 0;
    EpisodeProgress* episode = &g_saveData->episodes[episodeIndex];
    s32 lives = g_saveData->lives;
    g_currentEpisode = episode;
    g_currentLevel = &episode->levels[levelIndex];
    if (lives < 0 || (flags & WORLD_LOAD_FLAG_RESET_LIVES) != 0) {
        ResetLivesAndCharms();
    } else if ((flags & WORLD_LOAD_FLAG_RESTORE_CHECKPOINT) != 0) {
        RestoreFlagTableSnapshot(&g_flagTable);
    } else if ((flags & WORLD_LOAD_FLAG_NEW_SESSION) != 0) {
        ResetGameSession();
    } else {
        ResetFlagTable(&g_flagTable);
    }
    g_previousEpisodeIndex = g_saveData->episodeIndex;
    g_saveData->episodeIndex = episodeIndex;
    g_saveData->levelIndex = levelIndex;
    g_currentEpisode->flags |= EPISODE_FLAG_VISITED;
    g_currentLevel->flags |= LEVEL_FLAG_VISITED;
}

// Adds to the time played in the game, the episode and the level.
void AddElapsedTime(f32 seconds)
{
    g_saveData->totalTime += seconds;
    g_currentEpisode->elapsedTime += seconds;
    g_currentLevel->elapsedTime += seconds;
}

// Returns the progress of the level with this id, or null for LEVEL_NONE.
LevelProgress* GetLevelProgress(s32 id)
{
    return id == LEVEL_NONE ? NULL : &g_saveData->episodes[LEVEL_EPISODE(id)].levels[LEVEL_INDEX(id)];
}

// Returns what has been done in the level with this id (LevelFlag bits).
s32 GetLevelProgressFlags(s32 id)
{
    LevelProgress* level = GetLevelProgress(id);
    return level ? level->flags : 0;
}

// Starts a new game session: a new saved game, with no save slot in use (so no autosave).
void ResetGameSession(void)
{
    ResetGameProgress(g_saveData);
    STORE_POINTER(&g_memoryCard.saveSlot, NULL);
    ClearCounter(&g_sprintSpeedUpCounter);
    ClearAssistController(&g_assistController);
    g_buttonCodeFlags = 0;
    g_previousEpisodeIndex = EPISODE_NONE;
    ResetLivesAndCharms();
}

// Resets Sly to his starting lives and no charms, and clears the flag table. A game over does this too.
void ResetLivesAndCharms(void)
{
    g_saveData->lives = SLY_STARTING_LIVES;
    g_saveData->luckyCharms = 0;
    ResetFlagTable(&g_flagTable);
}

// Starts a new game session at the front end's level.
void ResetGameSessionAndFade(void)
{
    ResetGameSession();
#ifdef VERSION_EU
    StartLevelFade(&g_frontEndLevelKey[g_languageIndex], OBJECT_ID_NONE, SCREEN_FADE_STYLE_QUICK);
#else
    StartLevelFade(&g_frontEndLevelKey, OBJECT_ID_NONE, SCREEN_FADE_STYLE_QUICK);
#endif
}

// Goes to the saved level. When the title screen stands in that very level and no time has been
// played, play goes on there instead, once no fade is running.
void ResumeAtSavedLevel(void)
{
    const DiscFileKey* key = GetLevelFileKey(LEVEL_ID(g_saveData->episodeIndex, g_saveData->levelIndex));
    if (!key) {
#ifdef VERSION_EU
        key = &g_frontEndLevelKey[g_languageIndex];
#else
        key = &g_frontEndLevelKey;
#endif
    }
    ClearCounter(&g_sprintSpeedUpCounter);
    if (g_elementStack.resumeState != ELEMENT_STACK_TITLE || g_saveData->totalTime != 0.0f
        || !IsSameDiscFile(key, &g_worldLoadRequest.current)) {
        StartLevelFade(key, OBJECT_ID_NONE, SCREEN_FADE_STYLE_SLOW);
    } else if (g_elementStack.resumeState == ELEMENT_STACK_TITLE) {
        if (g_screenFade.mode == SCREEN_FADE_MODE_IDLE) {
            ApplyMusicOption(g_saveData->flags & GAME_FLAG_MUSIC_OFF);
            ApplySpeakersOption(g_saveData->flags & GAME_FLAG_SPEAKERS_MONO);
            Animation* animation = (Animation*)FindFirstObjectById(
                g_currentWorld, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD, RESUME_ANIMATIONS_ID, NULL);
            if (animation) {
                ListWalk walk(&animation->players);
                for (AnimationPlayer* player = (AnimationPlayer*)walk.Next(); player;
                     player = (AnimationPlayer*)walk.Next()) {
                    StopAnimationPlayer(player);
                }
            }
            g_elementStack.resumeState = ELEMENT_STACK_NONE;
            SetElementStackState(&g_elementStack, ELEMENT_STACK_PLAY);
        }
    }
}

// The bosses, one in each episode but the prologue.
#define BOSS_COUNT 5

// Returns the completion percentage the pause menu shows: a point for each level visited and each of its
// goals done, the prologue's levels aside, and a point for each boss. 0 means that nothing is done, 100
// that everything is.
s32 ComputeCompletionPercent(GameProgress* progress)
{
    s32 total = 0;
    s32 done = 0;
    for (u32 i = 0; i < LEVEL_COUNT; i++) {
        const LevelDefinition* level = &g_levelDefinitions[i];
        s32 id = level->id;
        s32 episode = LEVEL_EPISODE(id);
        if (episode != EPISODE_PROLOGUE) {
            LevelProgress* reached = &progress->episodes[episode].levels[LEVEL_INDEX(id)];
            total++;
            done += reached->flags & LEVEL_FLAG_VISITED;
            for (s32 goal = LEVEL_FLAG_KEY; goal & (LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT); goal <<= 1) {
                if (level->goalFlags & goal) {
                    total++;
                    if (reached->flags & goal) {
                        done++;
                    }
                }
            }
        }
    }
    for (s32 i = 0; i < BOSS_COUNT; i++) {
        total++;
        if ((&progress->episodes[EPISODE_TIDE_OF_TERROR])[i].flags & EPISODE_FLAG_BOSS_BEATEN) {
            done++;
        }
    }
    if (done == 0) {
        return 0;
    }
    if (done == total) {
        return 100;
    }
    return ClampInt(done * 100 / total, 1, 99);
}

void SetLuckyCharms(s32 charms)
{
    g_saveData->luckyCharms = charms;
}

// Returns whether a hit takes a lucky charm instead of a life.
s32 HasLuckyCharm()
{
    return g_saveData->luckyCharms > 0 || (g_buttonCodeFlags & BUTTON_CODE_FLAG_INFINITE_CHARMS);
}

// The first of the step sequences a level's progress keeps a played flag for, by object id.
#define PLAYED_FLAG_FIRST_ID SEQUENCE_LEVEL_INTRO

// Returns the played flag of a step sequence in a level's progress, or null when it keeps none for the id.
s32* GetSequencePlayedSlot(LevelProgress* self, s32 id)
{
    if (id < PLAYED_FLAG_FIRST_ID || id >= PLAYED_FLAG_FIRST_ID + PLAYED_FLAG_COUNT) return NULL;
    return &self->playedFlags[id - PLAYED_FLAG_FIRST_ID];
}

void ClearCounter(Counter* counter)
{
    FillMemory(counter, 0, sizeof(Counter));
}

void ResetCounter(Counter* counter)
{
    counter->count = 0;
}

// Adds one and returns the new count.
s32 IncrementCounter(Counter* counter)
{
    return ++counter->count;
}

void DecrementCounter(Counter* counter)
{
    counter->count--;
}

// Returns the vault rewards Sly has and can use in this world.
s32 GetUsableVaultRewards()
{
    return g_saveData->vaultRewards & g_currentWorld->allowedVaultRewards;
}

// Finds the blueprints of the episode being played (VaultReward), 0 for an episode that has none.
void GetEpisodeBlueprintsReward(u32* out)
{
    s32 reward;
    switch (g_saveData->episodeIndex) {
    case EPISODE_FIRE_IN_THE_SKY: reward = VAULT_REWARD_BLUEPRINTS_4; break;
    case EPISODE_TIDE_OF_TERROR: reward = VAULT_REWARD_BLUEPRINTS_1; break;
    case EPISODE_SUNSET_SNAKE_EYES: reward = VAULT_REWARD_BLUEPRINTS_2; break;
    case EPISODE_VICIOUS_VOODOO: reward = VAULT_REWARD_BLUEPRINTS_3; break;
    case EPISODE_PROLOGUE:
    case EPISODE_COLD_HEART_OF_HATE: reward = 0; break;
    }
    if (out) *out = reward;
}

// The most lucky charms Sly can wear: a silver one, then a gold one over it.
#define SLY_MAX_LUCKY_CHARMS 2

s32 GetMaxLuckyCharms(void)
{
    return SLY_MAX_LUCKY_CHARMS;
}

// Takes a life when Sly dies, and restarts play: a hub reloads where he arrived in it, even on the last
// life; elsewhere the level restarts at the last signal repeater reached, or at its start; and when no
// life is left the pause menu asks whether to try again. Each death raises the level's assist level.
void LoseLife(void)
{
    g_saveData->lives--;
    PopActiveSequenceElement(g_currentWorld);
    StopLockedStreamVoice();
    if (g_saveData->levelIndex == LEVEL_INDEX_HUB) {
        FadeRequest reload;
        reload.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
        reload.key = &g_worldLoadRequest.current;
        reload.arrivalPointId = g_worldLoadRequest.arrivalPointId;
        reload.arrivalScopeId = g_worldLoadRequest.arrivalScopeId;
        reload.flags = WORLD_LOAD_FLAG_SHOW_LIVES;
        StartScreenFade(&g_screenFade, &reload, SCREEN_FADE_STYLE_SLOW);
    } else if (g_saveData->lives >= 0) {
        ReloadLevelFromCheckpoint(&g_flagTable);
    } else {
        SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_GAME_OVER);
    }
    RaiseAssistForFailure(&g_assistController, 1.0f);
}

// Empties a collision mesh, keeping its radius.
void ClearCollisionMesh(CollisionMesh* self)
{
    self->vertCount = 0;
    self->verts = NULL;
    self->faceCount = 0;
    self->faces = NULL;
    self->edgeCount = 0;
    self->edges = NULL;
}

// Copies a collision mesh into front memory, transformed by a matrix when one is given; the copy
// shares the edge list.
void CopyMeshTransformed(CollisionMesh* src, const Mat4A* matrix, CollisionMesh* dst)
{
    dst->vertCount = src->vertCount;
    dst->verts = (Vec4*)CopyToFrontMemory(src->vertCount * sizeof(Vec4), src->verts);
    dst->faceCount = src->faceCount;
    dst->faces = (MeshFace*)CopyToFrontMemory(src->faceCount * sizeof(MeshFace), src->faces);
    dst->faceCenters = (Vec4*)CopyToFrontMemory(src->faceCount * sizeof(Vec4), src->faceCenters);
    dst->faceRadii = (f32*)CopyToFrontMemory(src->faceCount * sizeof(f32), src->faceRadii);
    dst->edgeCount = src->edgeCount;
    dst->edges = src->edges;
    if (matrix) {
        // Points move with w 1, normals with w 0; a face's distance comes from its first vertex.
        for (s32 i = 0; i < dst->vertCount; i++) {
            Vec4* vertex = &dst->verts[i];
            TransformByMatrixWithW(matrix, vertex, 1.0f, vertex);
        }
        for (s32 i = 0; i < dst->faceCount; i++) {
            MeshFace* face = &dst->faces[i];
            TransformByMatrixWithW(matrix, &face->normal, 0.0f, &face->normal);
            Vu0::StoreX(face->dist, Vu0::ToBits(Vu0::Dot(Vu0::Q(face->normal), Vu0::Q(dst->verts[face->ref]))));
            Vec4* point = &dst->faceCenters[i];
            TransformByMatrixWithW(matrix, point, 1.0f, point);
        }
    }
}

// Collects the edges of a mesh that end at a vertex, each once and at most maxOut, from the faces its
// tree finds near the vertex. Returns how many.
s32 CollectVertexEdges(CollisionMesh* mesh, MeshTree* tree, s32 vertex, s32 maxOut, MeshEdge** out)
{
    PushBackMemoryMark();
    FaceTreeNode* hits = (FaceTreeNode*)AllocateBackMemory(tree->cutNodeCapacity * sizeof(FaceTreeNode));
    FaceTreeNode* hitsEnd = hits;
    if (ClassifySphereInFaceTree(tree->nodes, &mesh->verts[vertex], 1.0f, &hitsEnd) != FACE_TREE_CUT) {
        PopBackMemoryMark();
        return 0;
    }
    s32 hitCount = hitsEnd - hits;
    s32 found = 0;
    for (s32 i = 0; i < hitCount; i++) {
        for (MeshEdge* edge = hits[i].face->edges; edge; edge = edge->next) {
            if (vertex == edge->v[0] || vertex == edge->v[1]) {
                s32 j;
                for (j = 0; j < found; j++) {
                    if (edge == out[j]) {
                        break;
                    }
                }
                if (j >= found && found < maxOut) {
                    out[found++] = edge;
                }
            }
        }
    }
    PopBackMemoryMark();
    return found;
}

GifWriter::GifWriter()
{
    closesOwnPacket = 1;
    openGifTag = NULL;
    registerCount = 0;
    entryCount = 0;
}

// Ends the packet. With no tag open it writes an empty one to carry the end-of-packet bit.
void EndGifPacket(GifWriter* self)
{
    if (self->openGifTag) {
        self->Close(1);
    } else {
        BeginGifTag(self, 0, 1, GIF_REG_AD);
        self->Close(1);
    }
}

void GifWriter::Close(s32 endPacket)
{
    if (!openGifTag) {
        return;
    }
    u32 loops = entryCount / registerCount;
    if ((uptr)cur & 0xF) {
        u64* pad = (u64*)cur;
        cur = (u8*)(pad + 1);
        *pad = 0;
    }
    u32* tag = openGifTag;
    u32 word;
    if (endPacket) {
        word = *tag | GIF_TAG_EOP;
    } else {
        word = *tag;
    }
    *tag = word | loops;
    openGifTag = NULL;
}

enum GifEntryFormat {
    GIF_ENTRY_REGLIST = 0,
    GIF_ENTRY_PACKED = 1,
};

// Counts an entry of the open tag. The format and register it is written for are not used.
void CountGifEntry(GifWriter* self, s32 format, s32 reg)
{
    ++self->entryCount;
}

// Writes a PACKED GIF tag with loopCount loops of registerCount registers and leaves room for its
// data, whose start goes to out.
void ReserveGifPackedData(GifWriter* self, u64 prim, s32 loopCount, s32 registerCount, u64 registers, u8** out)
{
    self->Close(0);

    u64* tagStart = (u64*)self->cur;
    u64 tag = (prim << GIF_TAG_PRIM_SHIFT) | (1ULL << GIF_TAG_PRE_SHIFT) | (u64)loopCount
        | ((u64)registerCount << GIF_TAG_NREG_SHIFT);
    self->cur = (u8*)(tagStart + 2);
    tagStart[1] = registers;
    tagStart[0] = tag;
    if (out) {
        *out = self->cur;
    }
    self->cur += loopCount * registerCount * 16;
}

// Starts a PACKED GIF tag, whose loop count Close fills in.
void BeginGifTag(GifWriter* self, s32 prim, s32 registerCount, u64 registers)
{
    self->Close(0);
    u64* tagStart = (u64*)self->cur;
    s64 fields = ((s64)registerCount << GIF_TAG_NREG_SHIFT) | ((s64)1 << GIF_TAG_PRE_SHIFT);
    s64 tag = ((s64)prim << GIF_TAG_PRIM_SHIFT) | fields;
    self->cur = (u8*)(tagStart + 2);
    tagStart[0] = tag;
    tagStart[1] = registers;
    self->openGifTag = (u32*)tagStart;
    self->registerCount = registerCount;
    self->entryCount = 0;
}

// Adds a color, each of its bytes in a word of its own.
void AddGifRgbaEntry(GifWriter* self, u32 color)
{
    CountGifEntry(self, GIF_ENTRY_PACKED, GIF_REG_RGBAQ);
    u32* entry = (u32*)self->cur;
    self->cur = (u8*)(entry + 4);
    entry[0] = color & 0xFF;
    entry[1] = (color & 0xFF00) >> 8;
    entry[2] = (color >> 16) & 0xFF;
    entry[3] = color >> 24;
}

void AddGifUvEntry(GifWriter* self, s32 u, s32 v)
{
    CountGifEntry(self, GIF_ENTRY_PACKED, GIF_REG_UV);
    s32* entry = (s32*)self->cur;
    self->cur += 16;
    entry[0] = u;
    entry[1] = v;
}

void AddGifStEntry(GifWriter* self, f32 s, f32 t, f32 q)
{
    CountGifEntry(self, GIF_ENTRY_PACKED, GIF_REG_ST);
    f32* entry = (f32*)self->cur;
    self->cur += 16;
    entry[0] = s;
    entry[1] = t;
    entry[2] = q;
}

// A PACKED XYZ2 entry: x and y words, then z as a doubleword.
struct GifXyzEntry {
    s32 x;
    s32 y;
    u64 z;
};

void AddGifXyzEntry(GifWriter* self, s32 x, s32 y, u64 z)
{
    CountGifEntry(self, GIF_ENTRY_PACKED, GIF_REG_XYZ2);
    GifXyzEntry* entry = (GifXyzEntry*)self->cur;
    self->cur = (u8*)(entry + 1);
    entry->x = x;
    entry->y = y;
    entry->z = z;
}

// Adds a vertex. z is taken as it stands in the entry, four bits up (GS_DEPTH_NEAREST).
void AddGifXyzfEntry(GifWriter* self, u32 x, u32 y, u32 z, u32 fog)
{
    CountGifEntry(self, GIF_ENTRY_PACKED, GIF_REG_XYZF2);
    u32* entry = (u32*)self->cur;
    self->cur = (u8*)(entry + 4);
    entry[0] = x;
    entry[1] = y;
    entry[2] = z;
    entry[3] = (fog & 0xFF) << 4;
}

// The ADC bit of a PACKED XYZF2 entry, in its last word: the vertex draws nothing.
#define GIF_PACKED_XYZ_NO_KICK 0x8000

// Adds a vertex that draws nothing, with a plain 24-bit z, which it shifts itself.
void AddGifXyzfNoDrawEntry(GifWriter* self, u32 x, u32 y, u32 z, u32 fog)
{
    CountGifEntry(self, GIF_ENTRY_PACKED, GIF_REG_XYZF2);
    u32* entry = (u32*)self->cur;
    self->cur = (u8*)(entry + 4);
    entry[0] = x;
    entry[1] = y;
    entry[2] = (z & 0xFFFFFF) << 4;
    entry[3] = ((fog & 0xFF) << 4) | GIF_PACKED_XYZ_NO_KICK;
}

// Adds a write of a GS register (GsRegister).
void AddGifRegisterWrite(GifWriter* self, u64 reg, u64 data)
{
    CountGifEntry(self, GIF_ENTRY_PACKED, GIF_REG_AD);
    u64* entry = (u64*)self->cur;
    self->cur = (u8*)(entry + 2);
    entry[0] = data;
    entry[1] = reg;
}

// Starts a REGLIST GIF tag, whose entries are 64 bits each.
void BeginGifRegListTag(GifWriter* self, u32 registerCount, u64 registers)
{
    self->Close(0);
    u64* tag = (u64*)self->cur;
    self->cur = (u8*)(tag + 2);
    tag[1] = registers;
    tag[0] = ((u64)registerCount << GIF_TAG_NREG_SHIFT) | ((u64)GIF_FLG_REGLIST << GIF_TAG_FLG_SHIFT);
    self->registerCount = registerCount;
    self->openGifTag = (u32*)tag;
    self->entryCount = 0;
}

// Adds an RGBAQ entry to a REGLIST tag: the color, then q.
void AddGifRgbaqRegListEntry(GifWriter* self, s32 color, f32 q)
{
    CountGifEntry(self, GIF_ENTRY_REGLIST, GIF_REG_RGBAQ);
    FloatBits bits;
    bits.f = q;
    u64 hi = (u64)(s64)bits.i << 32;
    u64 lo = (u64)(u32)color;
    u64* entry = (u64*)self->cur;
    self->cur = (u8*)(entry + 1);
    *entry = lo | hi;
}

void AddGifUvRegListEntry(GifWriter* self, s32 u, s32 v)
{
    CountGifEntry(self, GIF_ENTRY_REGLIST, GIF_REG_UV);
    u64 packed = (u64)u | (u64)(v << 16);
    u64* entry = (u64*)self->cur;
    self->cur = (u8*)(entry + 1);
    *entry = packed;
}

// Adds an XYZF2 entry to a REGLIST tag, with a 24-bit z.
void AddGifXyzfRegListEntry(GifWriter* self, s32 x, s32 y, u32 z, u32 fog)
{
    CountGifEntry(self, GIF_ENTRY_REGLIST, GIF_REG_XYZF2);
    u64 xy = (u64)x | (u64)(y << 16);
    u64 depth = z & 0xFFFFFF;
    u64* entry = (u64*)self->cur;
    self->cur = (u8*)(entry + 1);
    *entry = (xy | (depth << 32)) | ((u64)fog << 56);
}

// Writes an IMAGE GIF tag for count quadwords.
void AddGifImageTag(GifWriter* self, s32 count)
{
    self->Close(0);
    u64* tag = (u64*)self->cur;
    self->cur = (u8*)(tag + 2);
    tag[0] = (u64)count | ((u64)GIF_FLG_IMAGE << GIF_TAG_FLG_SHIFT);
    tag[1] = 0;
}

VertexBatch::VertexBatch()
{
    FillMemory(&current, 0, sizeof(BatchVertex));
    FillMemory(this, 0, offsetof(VertexBatch, staticLightCount));
    Camera* camera = g_camera;
    cullBackfaces = 1;
    alphaScale = 1.0f;
    fogTerms = camera->fogTermBytes;
    staticLightCount = 0;
    lightCount = 0;
    lightingMode = LIGHTING_MODE_UNLIT;
    worldBrightness = 1.0f;
    ResetVertexBatch(this);
}

VertexBatch::~VertexBatch()
{
}

// Sets the transform of the vertices that follow.
void SetVertexBatchTransform(VertexBatch* batch, const Vec4* pos, const Mat3* rot)
{
    FlushVertexBatch(batch);
    BuildMatrixFromRotationAndTranslation(pos, rot, &batch->transform);
    InvertRigidTransform(pos, rot, &batch->rigidInverse);
}

// Chooses the static lights that reach a sphere for the vertices that follow, or none when the batch's
// material is not lit.
void SelectVertexBatchLights(VertexBatch* batch, const Vec4* center, f32 radius)
{
    if (batch->material->kind != MATERIAL_KIND_LIT) {
        batch->lightCount = 0;
        batch->lightingMode = LIGHTING_MODE_UNLIT;
        batch->staticLightCount = 0;
    } else {
        batch->brightestTone = CollectLightsForSphere(g_currentWorld, center, radius, LIGHT_GROUP_STATIC,
                                                      ARRAY_COUNT(batch->lights),
                                                       &batch->staticLightCount, &batch->lightCount, batch->lights);
        batch->lightingMode = LIGHTING_MODE_GROUPED;
    }
}

// Empties the batch.
void ResetVertexBatch(VertexBatch* batch)
{
    batch->material = NULL;
    batch->vertexCount = 0;
    FillMemory(batch->vertex, 0, sizeof(batch->vertex));
}

// Sets the material the vertices that follow are drawn with, and their color to white.
void SetVertexBatchMaterial(VertexBatch* batch, Material* material)
{
    FlushVertexBatch(batch);
    batch->material = material;
    Rgba white;
    white.word = 0xFFFFFFFF;
    SetVertexColor(batch, &white);
}

// Writes the packet of an unlit batch to the VIF writer: the header, the vertices' texture
// coordinates, positions and colors, and the GIF tags of the material.
void BuildUnlitVertexPacket(VertexBatch* batch)
{
    UnlitUnpackHeader* header;
    f32* texCoords;
    VifPoint* points;
    u8* colors;
    s32 copySize;
    u32* tags;
    s32 i;
    BatchVertex* vertex;

    s32 address = VERTEX_PACKET_ARRAYS_ADDR;
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_16, 3, VERTEX_PACKET_HEADER_ADDR, NULL, &header);
    FillMemory(header, 0, sizeof(UnlitUnpackHeader));
    header->arrayCount = VERTEX_PACKET_UNLIT_STRIDE;
    header->arrayOffset = address;
    address = batch->vertexCount * VERTEX_PACKET_UNLIT_STRIDE + VERTEX_PACKET_ARRAYS_ADDR;
    header->frameDataOffset = address;
    WriteVifStcycl(&g_vifPacketWriter, 1, VERTEX_PACKET_UNLIT_STRIDE);
    // The w of a position is its fog term, with 0x8000 over it for a vertex that draws nothing.
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V3_32, batch->vertexCount, header->arrayOffset, NULL, &texCoords);
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, batch->vertexCount, header->arrayOffset + 2, NULL, &points);
    WriteVifStcycl(&g_vifPacketWriter, 1, 1);
    for (i = 0; i < batch->vertexCount; i++) {
        vertex = &batch->vertex[i];
        texCoords[0] = vertex->texCoord.x;
        texCoords[1] = vertex->texCoord.y;
        texCoords[2] = 1.0f;
        points->v = vertex->pos;
        points->w = vertex->noDraw != 0 ? batch->fogBase + 32768.0f : batch->fogBase;
        texCoords += 3;
        points++;
    }
    WriteVifMscal(&g_vifPacketWriter, g_unlitBatchProjectProgram);
    WriteVifStcycl(&g_vifPacketWriter, 1, VERTEX_PACKET_UNLIT_STRIDE);
    // The material's color times the vertex's, 255 by 255 giving 128 (full).
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_8, batch->vertexCount, header->arrayOffset + 1, NULL, &colors);
    WriteVifStcycl(&g_vifPacketWriter, 1, 1);
    for (i = 0; i < batch->vertexCount; i++) {
        s32 channel;
        vertex = &batch->vertex[i];
        for (channel = 0; channel < 4; channel++) {
            colors[channel] = (batch->material->color[channel] * vertex->color.channel[channel] + 0x100) / 0x1FE;
        }
        colors += 4;
    }
    // The material's GIF tags for the current frame of its animator, with the vertex count filled in.
    for (s32 passIndex = 0; passIndex < batch->material->passCount; passIndex++) {
        MaterialPass* pass = &batch->material->passes[passIndex];
        ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, pass->frameQuadwords, address, &copySize, &tags);
        s32 frame = 0;
        if (batch->material->animator) {
            frame = batch->material->animator->cursor.frame;
        }
        CopyMemory(tags, pass->frames + frame * pass->frameQuadwords, copySize);
        tags[0] |= GIF_TAG_EOP | batch->vertexCount;
        tags[4] |= GIF_TAG_EOP;
        header->frameOffsets[passIndex] = address;
        address += pass->frameQuadwords;
    }
    WriteVifMscalf(&g_vifPacketWriter, g_unlitBatchFinishProgram);
}

// Writes the packet of a lit batch to the VIF writer: the same with normals, and with the packets of
// its lights between the programs that light and draw it.
void BuildLitVertexPacket(VertexBatch* batch)
{
    LitUnpackHeader* header;
    VifPoint* points;
    Mat4* normals;
    u8* colors;
    Vec3* texCoords;
    s32 copySize;
    u32* tags;
    s32 address = VERTEX_PACKET_ARRAYS_ADDR;
    s32 column;
    s32 i;
    BatchVertex* vertex;

    // The vertices are padded to a multiple of four, as the programs light four at a time.
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_16, 3, VERTEX_PACKET_HEADER_ADDR, NULL, &header);
    FillMemory(header, 0, sizeof(LitUnpackHeader));
    header->arrayCount = VERTEX_PACKET_LIT_STRIDE;
    header->arrayOffset = address;
    address += batch->vertexCount * VERTEX_PACKET_LIT_STRIDE;
    header->arraysEnd = address;
    address += (((batch->vertexCount + 3) & ~3) - batch->vertexCount) * VERTEX_PACKET_LIT_STRIDE;
    header->lightAccumulators = address;
    address += batch->vertexCount;
    WriteVifStcycl(&g_vifPacketWriter, 1, VERTEX_PACKET_LIT_STRIDE);
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, batch->vertexCount, header->arrayOffset + 3, NULL, &points);
    WriteVifStcycl(&g_vifPacketWriter, 1, 1);
    for (i = 0; i < batch->vertexCount; i++) {
        vertex = &batch->vertex[i];
        points->v = vertex->pos;
        if (vertex->noDraw != 0) {
            points->w = batch->fogBase + 32768.0f;
        } else {
            points->w = batch->fogBase + 28672.0f;
        }
        points++;
    }
    WriteVifStcycl(&g_vifPacketWriter, 1, VERTEX_PACKET_LIT_STRIDE);
    // The normals go four vertices at a time, as the rows of a matrix with x, y and z columns.
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, (batch->vertexCount + 3) & ~3, header->arrayOffset,
                     NULL, &normals);
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_8, batch->vertexCount, header->arrayOffset + 1, NULL, &colors);
    WriteVifStcycl(&g_vifPacketWriter, 1, 1);
    WriteVifMscal(&g_vifPacketWriter, g_startLightingProgram);
    for (i = 0; i < batch->vertexCount; i += 4) {
        for (column = 0; column < 4; column++) {
            if (i + column < batch->vertexCount) {
                normals->m[0][column] = batch->vertex[i + column].normal.x;
                normals->m[1][column] = batch->vertex[i + column].normal.y;
                normals->m[2][column] = batch->vertex[i + column].normal.z;
            } else {
                normals->m[0][column] = normals->m[1][column] = normals->m[2][column] = 0.0f;
            }
        }
        FillMemory(normals->m[3], 0, sizeof(normals->m[3]));
        normals++;
    }
    for (i = 0; i < batch->vertexCount; i++) {
        vertex = &batch->vertex[i];
        for (s32 channel = 0; channel < 4; channel++) {
            colors[channel] = (batch->material->color[channel] * vertex->color.channel[channel] + 0x100) / 0x1FE;
        }
        colors += 4;
    }
    CloseDmaTag(&g_vifPacketWriter);
    for (s32 lightIndex = 0; lightIndex < batch->lightCount; lightIndex++) {
        AddDmaRefTag(&g_vifPacketWriter, batch->lights[lightIndex]->packetSize, batch->lights[lightIndex]->packet);
    }
    BeginDmaTag(&g_vifPacketWriter);
    WriteVifMscal(&g_vifPacketWriter, g_finishLightingProgram);
    WriteVifFlushE(&g_vifPacketWriter);
    WriteVifStcycl(&g_vifPacketWriter, 1, VERTEX_PACKET_LIT_STRIDE);
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V3_32, batch->vertexCount, header->arrayOffset, NULL, &texCoords);
    WriteVifStcycl(&g_vifPacketWriter, 1, 1);
    WriteVifMscal(&g_vifPacketWriter, g_litBatchProjectProgram);
    for (i = 0; i < batch->vertexCount; i++) {
        vertex = &batch->vertex[i];
        texCoords->x = vertex->texCoord.x;
        texCoords->y = vertex->texCoord.y;
        texCoords->z = 1.0f;
        texCoords++;
    }
    // The material's GIF tags for the current frame of its animator, with the vertex count filled in.
    s32 slot = 0;
    for (s32 passIndex = 0; passIndex < batch->material->passCount; passIndex++) {
        MaterialPass* pass = &batch->material->passes[passIndex];
        ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, pass->frameQuadwords, address, &copySize, &tags);
        MaterialAnimator* animator = batch->material->animator;
        s32 frame = animator ? animator->cursor.frame : 0;
        CopyMemory(tags, pass->frames + frame * pass->frameQuadwords, copySize);
        tags[0] |= GIF_TAG_EOP | batch->vertexCount;
        tags[4] |= GIF_TAG_EOP;
        header->frameOffsets[slot++] = address;
        address += pass->frameQuadwords;
    }
    WriteVifMscalf(&g_vifPacketWriter, g_litBatchFinishProgram);
}

// The quadwords of the batch before its lights, which VU1 reads as they are.
#define VERTEX_BATCH_HEADER_QUADS 11

// Sends the batch to VU1 by its material's kind, and empties it. A batch of fewer than three vertices
// makes no triangle and is dropped.
void FlushVertexBatch(VertexBatch* batch)
{
    if (!batch->material) {
        return;
    }
    if (batch->vertexCount < 3) {
        ResetVertexBatch(batch);
        return;
    }
    SwitchVu1Buffer();
    VifWriter* writer = &g_vifPacketWriter;
    s32 size = WriteVifUnpackHeader(writer, VIF_UNPACK_V4_32, VERTEX_BATCH_HEADER_QUADS, 0);
    CopyWords((s32*)writer->cur, (s32*)batch, size >> 2);
    writer->cur += size;
    WriteVifMscal(&g_vifPacketWriter, g_batchTransformProgram);
    switch (batch->material->kind) {
    case MATERIAL_KIND_UNLIT:
    case MATERIAL_KIND_SKY:
    case MATERIAL_KIND_OVERLAY:
    case MATERIAL_KIND_WARP_PAGE:
        BuildUnlitVertexPacket(batch);
        break;
    case MATERIAL_KIND_LIT:
        BuildLitVertexPacket(batch);
        break;
    }
    ResetVertexBatch(batch);
}

// Sets the position, the color and the texture coordinates of the vertices that follow.
void SetVertexPosition(VertexBatch* batch, Vec3* position)
{
    batch->current.pos.x = position->x;
    batch->current.pos.y = position->y;
    batch->current.pos.z = position->z;
}

void SetVertexColor(VertexBatch* batch, const Rgba* color)
{
    batch->current.color = *color;
}

void SetVertexTexCoord(VertexBatch* batch, Point2* texCoord)
{
    batch->current.texCoord = *texCoord;
}

// The most vertices of a batch: fewer in a lit one, whose vertices take more VU memory.
#define VERTEX_BATCH_MAX_LIT 80
#define VERTEX_BATCH_MAX_UNLIT VERTEX_BATCH_VERTEX_CAPACITY

// Adds the current vertex to the batch; nonzero noDraw starts a new strip with it. A full batch is
// sent, and its last two vertices start the next one, so that the strip goes on.
void AddVertex(VertexBatch* batch, s32 noDraw)
{
    batch->current.noDraw = noDraw;
    s32 count = batch->vertexCount;
    s64 max = batch->material->kind == MATERIAL_KIND_LIT ? VERTEX_BATCH_MAX_LIT : VERTEX_BATCH_MAX_UNLIT;
    batch->vertex[count] = batch->current;
    count++;
    batch->vertexCount = count;
    if (count == max) {
        BatchVertex lastTwo[2];
        Material* material = batch->material;
        CopyMemory(lastTwo, &batch->vertex[batch->vertexCount - 2], sizeof(lastTwo));
        FlushVertexBatch(batch);
        SetVertexBatchMaterial(batch, material);
        CopyMemory(batch->vertex, lastTwo, sizeof(lastTwo));
        batch->vertexCount = 2;
    }
}

// Lists the animators of a model's parts.
void CollectModelAnimators(PlacedObjectModel* model)
{
    model->animators = (MaterialAnimator**)AllocateFrontMemory(model->animatorCount * sizeof(MaterialAnimator*));
    s32 found = 0;
    for (s32 i = 0; i < model->partCount; i++) {
        MaterialAnimator* animator = model->parts[i].animator;
        if (animator) {
            model->animators[found++] = animator;
        }
    }
}
