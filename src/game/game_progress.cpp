// SPDX-License-Identifier: CC0-1.0
// The file from 0x15F678 to 0x162890 (its .rodata from 0x24A2D0, its .data from 0x2623C0): the
// level names, the game progress pointers and the code around them, the GIF packet writer with
// its method table g_gifPacketMethods, and the vertex batch. Its .rodata ends with that table at
// 0x24A710 (a file's vtables follow all of its functions' literals and jump tables), so the
// FLT_MAX after it starts the next file (placed_object_model.cpp, which says why its start in
// the code is a choice). One file between two edges otherwise; it could be several. Its name is
// ours, after its largest family, the game progress (the level entries, the completion and the
// saved counts); the object groups, the GIF packet writer and the vertex batch share it.
#include "common.h"
#include "world_load_request.h"
#include "class_id.h"
#include "flag_table.h"
#include "assist_controller.h"
#include "movie.h"
#include "button_code.h"
#include "pause_menu_page.h"
#include "asm_functions.h"
#include "id_lookup_object.h"
#include "placed_object.h"
#include "model_build.h"
#include "world.h"
#include "animation.h"
#include "sound_record.h"
#include "asm_func.h"
#include "vu0.h"
#include "collider.h"
#include "list_iter.h"
#include "packet_writer.h"
#include "game_progress.h"
#include "memory_card.h"
#include "screen_fade.h"
#include "level_info.h"
#include "identity_key.h"
#include "strip_mesh.h"
#include "vertex_batch.h"
#include "shapes.h"
#include "word_copy.h"
#include "camera.h"
#include "object_finder.h"
#include "element_stack.h"
#include "mesh_collision.h"
#include "screen_element.h"
#include "globals.h"
#include "functions/anim_record.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/flagged_object.h"
#include "functions/heap.h"
#include "functions/link_constraint.h"
#include "functions/matrix.h"
#include "functions/movie_player.h"
#include "functions/oscillator.h"
#include "functions/pair_controller.h"
#include "functions/placed_object.h"
#include "functions/placed_object_model.h"
#include "functions/sound_system.h"
#include "functions/texture_upload.h"
#include "functions/world.h"
#include "functions/zone_collider.h"
#include "functions/main_loop.h"
#include "functions/assist_controller.h"
#include "functions/object_list.h"
#include "functions/packet_writer.h"
#include "functions/element_stack.h"
#include "functions/vif_writer.h"
#include "functions/screen_fade.h"
#include "placed_model_parts.h"
#include "gs_registers.h"
#ifdef VERSION_EU
extern char g_emptyText[];
u32 GetSystemLanguage(void);
void SelectLanguageFromSystem(s32 key);
#endif

struct CountedArray
{
    s32 count;
};

struct LinkListWalk {
    ObjectList* list;
    u8* link;
    s32 offset;
    LinkListWalk* prev;
};

struct RefCounted
{
    u8 pad[4];
    s32 refs;
};

struct Counter
{
    u8 pad[4];
    s32 count;
};

// An entry of a table of functions (g_gifPacketMethods, defined below).
typedef void (*Fn_Table)();

struct AppendVertexBatch {
    u8 pad0[0xF8];
    u8* mode;
    BatchVertexWords cur;
    s32 count;
    BatchVertexWords recs[1];
};

struct DrawMesh;

// A point and a fourth word, as the vertex packets write them.
struct VifPoint { Vec3 v; f32 w; };
struct UnlitVertex { Vec3 v; u8 pad[0xC]; u8 rgba[4]; f32 texU; f32 texV; s32 flag; };
struct UnlitVertexBatch {
    u8 pad[0x80];
    f32 base;
    u8 pad2[0xF8 - 0x84];
    DrawMesh* mesh;
    u8 pad3[0x124 - 0xFC];
    s32 vertexCount;
    UnlitVertex e[1];
};
struct UnlitUnpackHeader { u16 arrayOffset; u16 frameDataOffset; u8 pad[4]; u16 frameOffsets[4]; u16 arrayCount; u8 pad3[6]; };

// The lit header as VU1 reads it (TOP+0x0B..0x0D, docs/VU_MICROCODE.md): arraysEnd (0x0B.y) is where
// the lit programs' per-vertex loops stop, lightAccumulators (0x0C.w) the quadword per vertex of light
// (group_main.vsm: A_Ambient clears it, A_Mode1 sets it, the cone light programs add into it, g_litBatchSecondProgram reads it).
struct LitUnpackHeader { u16 arrayOffset; u16 arraysEnd; u8 pad4[4]; u16 frameOffsets[3]; u16 lightAccumulators; u16 arrayCount; u8 pad12[6]; };
struct LitVertex
{
    Vec3 pos;
    f32 nx, ny, nz;
    u8 col[4];
    f32 u, v;
    s32 flag;
};
// The mesh the two vertex-packet builders draw (the layout of StripMesh): its color, its
// frames of packet data and the cursor whose frame picks one.
struct MeshFrameCursor { u8 pad[0x18]; s32 n; };
struct MeshFrameData { s32 n; u8* data; };
struct DrawMesh
{
    u8 pad0[4];
    u8 col[4];
    u8 pad8[0x10];
    s32 count;
    MeshFrameData* ents;
    u8 pad20[4];
    MeshFrameCursor* sub;
};
struct BatchTexture { u8 pad[0x418]; s32 n; u8 pad41C[4]; u8 data[1]; };
struct LitVertexBatch
{
    u8 pad0[0x80];
    f32 base;
    u8 pad84[0x30];
    s32 texCount;
    BatchTexture* tex[16];
    DrawMesh* mesh;
    u8 padFC[0x28];
    s32 n;
    LitVertex verts[1];
};

extern FlagTable g_flagTable;   // flagged_object.cpp defines it as two byte arrays
extern s32 g_screenFadeMode;
extern u8 g_hideoutLevelKey[];
extern u8 g_flushBatchProgram[];
extern u8 g_unlitBatchProgram[];
extern u8 g_unlitBatchFinishProgram[];
extern u8 g_litBatchProgram[];
extern u8 g_litBatchSecondProgram[];
extern u8 g_litBatchThirdProgram[];
extern u8 g_litBatchFinishProgram[];

extern "C" void* FillMemory(void* p, s32 value, s32 size);
void SetPauseMenuLayerPage(PauseMenu* self, s32 idx, s32 value);
void ResetGameProgress(void* self);
void BeginGifTag(void* self, s32 prim, s32 registerCount, u64 registers);
void AddGifRegisterWrite(PacketWriter* self, s32 reg, u64 data);
void AddGifXyzfEntry(PacketWriter* self, s32 x, s32 y, s32 z, s32 fog);
void CollectNonNullRefs(AttachmentCopy* o);

// This file's functions.
void QueueObjectForRegroup(World* owner, PlacedObject* obj);
void MergeObjectLinkLists(World* ctx, PlacedObject* self, PlacedObject* other);
void DissolveObjectLinkList(World* self, PlacedObject* owner);
void MergeObjectGroupMembers(World* self, FoundList* group);
void RegisterObjectGroup(World* self, FoundList* group);
void RemoveValueFromArray(CountedArray* list, void** arr, void* value);
void UnregisterObjectGroup(World* self, FoundList* s);
void RegroupQueuedObjects(World* self);
void SetObjectTreeFrozen(PlacedObject* self, s32 frozen);
s32 GetPlacedObjectFrozen(PlacedObject* self, s32* out);
void SetPlacedObjectFrozen(PlacedObject* self, s32 flag);
void UpdateWorldObjectLists(World* self);
void AddLookupId(IdLookupObject* obj, s32 value);
void RunResetGameSession();
LevelInfo* FindLevelInfoByKey(LevelInfo* key);
void* FindLevelInfo(s32 key);
char* GetLevelName(s32 id);
void* LookupLevelInfo(s32 id);
s32 GetLevelIdByKey(LevelInfo* key);
u32 GetLevelFlags(s32 id);
void CountEpisodeLevelFlags(s32 episode, s32* keys, s32* vaults, s32* sprints);
s32 ComputeCompletedGoals(void);
void UnlockEpisodeMovie(s32 n);
void MarkBossBeaten(s32 n);
void UnlockGoalRewards(s32 mode);
void FadeOutToGoalMovie(s32 goal);
void ResetGameProgress(GameProgress* self);
s32 ChecksumGameProgress(GameProgress* progress);
void EnterLevel(LevelInfo* key, s32 flags);
void AddElapsedTime(f32 dx);
LevelRecord* GetLevelRecord(s32 id);
s32 GetLevelRecordFlags(s32 key);
void ResetGameSession(void);
void ResetLivesAndCharms(void);
void ResetGameSessionAndFade(void);
void ResumeAtSavedLevel(void);
s32 ComputeCompletionPercent(GameProgress* progress);
void SetLuckyCharms(s32 value);
s32 HasLuckyCharm();
void* GetSequencePlayedSlot(void* self, s32 index);
void ClearTwoWords(void* p);
void ResetCounter(Counter* c);
s32 IncrementCounter(Counter* c);
void ReleaseCounterRef(RefCounted* self);
s32 GetUsableVaultRewards();
void GetEpisodeBlueprintsReward(u32* out);
s32 GetMaxLuckyCharms(void);
void LoseLife(void);
void ClearRecordBody(CollisionMesh* self);
s32 CollectEntriesForKey(CollisionMesh* mesh, MeshTree* tree, s32 key, s32 maxOut, MeshEdge** out);
PacketWriter* InitGifPacket(PacketWriter* self);
void EndGifPacket(PacketWriter* self);
void CloseGifTag(PacketWriter* writer, s32 endPacket);
void CountGifEntry(PacketWriter* self, s32 format, s32 reg);
void ReserveGifPackedData(PacketWriter* self, u64 prim, s32 nloop, s32 nreg, u64 data, u8** out);
void BeginGifTag(PacketWriter* self, s32 prim, s32 registerCount, u64 registers);
void AddGifRgbaEntry(PacketWriter* self, u32 value);
void AddGifUvEntry(PacketWriter* self,s32 u,s32 v);
void AddGifStEntry(PacketWriter* self,f32 s,f32 t,f32 q);
void AddGifXyzEntry(PacketWriter* self, s32 x, s32 y, u64 z);
void AddGifXyzfEntry(PacketWriter* self, u32 x, u32 y, u32 z, u32 fog);
void AddGifXyzfNoDrawEntry(PacketWriter* self, u32 x, u32 y, u32 z, u32 fog);
void AddGifRegisterWrite(PacketWriter* self, u64 reg, u64 data);
void BeginGifRegListTag(PacketWriter* self, u32 registerCount, u64 registers);
void AddGifRegListFloat(PacketWriter* self, s32 tag, f32 value);
void AddGifUvRegListEntry(PacketWriter* self, s32 u, s32 v);
void AddGifXyzfRegListEntry(PacketWriter* self, s32 x, s32 y, u32 z, u32 fog);
void DestroyVertexBatch(VertexBatch* self, s32 flag);
void SetVertexBatchTransform(VertexBatch* batch, void* pos, void* rot);
void ResetVertexBatch(VertexBatch* batch);
void SetVertexBatchMode(VertexBatch* batch, u8* value);
void BuildUnlitVertexPacket(VertexBatch* batch);
void BuildLitVertexPacket(VertexBatch* batch);
void FlushVertexBatch(VertexBatch* batch);
void SetVertexPosition(VertexBatch* body, Vec3* v);
void SetVertexColor(VertexBatch* batch, void* src);
void SetVertexTexCoord(VertexBatch* dst, U64P* src);
void AddVertex(VertexBatch* batch, s32 value);
void CollectNonNullRefs(RefOwner* owner);

struct BeginLinkListWalk {
    static void Of(LinkListWalk* it, ObjectList* list)
    {
        it->list = list;
        it->link = (u8*)list;
        it->offset = list->offset;
        it->prev = (LinkListWalk*)g_activeListFrames;
        g_activeListFrames = (ListFrame*)it;
    }
};

struct NextInLinkList {
    static PlacedObject* Of(LinkListWalk* it)
    {
        PlacedObject* obj = *(PlacedObject**)it->link;
        it->link = (u8*)obj + it->offset;
        return obj;
    }
};

// A level key compared by its words 2 and 6 (the same pointer, or the same pair of words).
struct SessionKey : IdentityKey {
    // static: a key can be null, which a method on this must not be called with
    static s32 Same(SessionKey* k, SessionKey* o)
    {
        if (k == o) {
            return 1;
        }
        if (k == 0) {
            return 0;
        }
        if (o == 0) {
            return 0;
        }
        return ((k->signedWords[2] ^ k->signedWords[6]) ^ (o->signedWords[2] ^ o->signedWords[6])) == 0;
    }
};

struct PlayerListWalk {
    void* list;
    void* cursor;
    s32 next_off;
    PlayerListWalk* prev;
    PlayerListWalk(ObjectList* l)
    {
        list = l;
        cursor = l;
        next_off = l->offset;
        prev = (PlayerListWalk*)g_activeListFrames;
        g_activeListFrames = (ListFrame*)this;
    }
    ~PlayerListWalk() { g_activeListFrames = (ListFrame*)prev; }
    void* Next()
    {
        void* n = *(void**)cursor;
        cursor = (u8*)n + next_off;
        return n;
    }
};

struct PercentClampS32 {
    static s32 Of(s32 v, s32 lo, s32 hi)
    {
        if (v < lo) return lo;
        if (v > hi) return hi;
        return v;
    }
};

#ifdef VERSION_EU
#include "pal_language.h"
// PAL only: the file's .data begins with the languages its menus offer, before the game progress
// pointers. The language page lists g_languageIds (the game's language ids, in the order offered:
// English, French, German, Spanish, Italian, the order of each level's keys), SelectLanguage and
// SelectLanguageFromSystem (func_eu_00160568) search it, and g_languageCount (read at 0x18FFC0,
// 0x1946A4, 0x1AEDF4) says how many it holds.
s32 g_languageIds[PAL_LANGUAGE_COUNT] = {
    PAL_LANGUAGE_ID_ENGLISH, PAL_LANGUAGE_ID_FRENCH, PAL_LANGUAGE_ID_GERMAN, PAL_LANGUAGE_ID_SPANISH, PAL_LANGUAGE_ID_ITALIAN
};
s32 g_languageCount = PAL_LANGUAGE_COUNT;
#endif

// The file's .data, in order. It begins with the game progress pointers
// (game_progress.h), which this file's functions read and render_frame.cpp's do not.
GameProgress* g_saveData = &g_saveDataBlock;
EpisodeRecord* g_currentEpisode = g_saveEpisodes;
LevelRecord* g_currentLevel = g_saveEpisodes[0].levels;
s32 g_previousEpisodeIndex = -1;
char g_missingLevelName[8] = "<none>";
u8 g_sprintSpeedUpCounter[4] = { 0 };
s32 g_timerRateExponent = 0;
#ifdef VERSION_EU
// PAL only: the language being played, its index in g_languageIds (SelectLanguage,
// SelectLanguageFromSystem and RunResetGameSession write it).
s32 g_languageIndex = 0;
#endif

// The 46 level names of g_levelInfos (level_info.h), which this file's functions walk, which begin the file's .rodata, before its functions' own literals.
#ifndef VERSION_EU
// PAL has no level-name strings: g_levelInfos holds text ids.
extern const char g_levelNameSplash[8] = "Splash";
extern const char g_levelNameParisFrance[16] = "Paris, France";
extern const char g_levelNameTheHideout[16] = "The Hideout";
extern const char g_levelNameAStealthyApproach[24] = "A Stealthy Approach";
extern const char g_levelNameProwlingTheGrounds[24] = "Prowling the Grounds";
extern const char g_levelNameHighClassHeist[24] = "High Class Heist";
extern const char g_levelNameIntoTheMachine[24] = "Into the Machine";
extern const char g_levelNameACunningDisguise[24] = "A Cunning Disguise";
extern const char g_levelNameTheFireDownBelow[24] = "The Fire Down Below";
extern const char g_levelNameTreasureInTheDepths[24] = "Treasure in the Depths";
extern const char g_levelNameTheGunboatGraveyard[24] = "The Gunboat Graveyard";
extern const char g_levelNameTheEyeOfTheStorm[24] = "The Eye of the Storm";
extern const char g_levelNameARockyStart[16] = "A Rocky Start";
extern const char g_levelNameMuggshotsTurf[16] = "Muggshot's Turf";
extern const char g_levelNameBoneyardCasino[16] = "Boneyard Casino";
extern const char g_levelNameMurraysBigGamble[24] = "Murray's Big Gamble";
extern const char g_levelNameAtTheDogTrack[24] = "At the Dog Track";
extern const char g_levelNameTwoToTango[16] = "Two to Tango";
extern const char g_levelNameStraightToTheTop[24] = "Straight to the Top";
extern const char g_levelNameBackAlleyHeist[24] = "Back Alley Heist";
extern const char g_levelNameLastCall[16] = "Last Call";
extern const char g_levelNameTheDreadSwampPath[24] = "The Dread Swamp Path";
extern const char g_levelNameTheSwampsDarkCenter[24] = "The Swamp's Dark Center";
extern const char g_levelNameTheLairOfTheBeast[24] = "The Lair of the Beast";
extern const char g_levelNameAGraveUndertaking[24] = "A Grave Undertaking";
extern const char g_levelNamePiranhaLake[16] = "Piranha Lake";
extern const char g_levelNameDescentIntoDanger[24] = "Descent into Danger";
extern const char g_levelNameAGhastlyVoyage[24] = "A Ghastly Voyage";
extern const char g_levelNameDownHomeCooking[24] = "Down Home Cooking";
extern const char g_levelNameADeadlyDance[16] = "A Deadly Dance";
extern const char g_levelNameAPerilousAscent[24] = "A Perilous Ascent";
extern const char g_levelNameInsideTheStronghold[24] = "Inside the Stronghold";
extern const char g_levelNameFlamingTempleOfFlame[24] = "Flaming Temple of Flame";
extern const char g_levelNameTheUnseenFoe[16] = "The Unseen Foe";
extern const char g_levelNameTheKingOfTheHill[24] = "The King of the Hill";
extern const char g_levelNameRapidFireAssault[24] = "Rapid Fire Assault";
extern const char g_levelNameDuelByTheDragon[24] = "Duel by the Dragon";
extern const char g_levelNameADesperateRace[24] = "A Desperate Race";
extern const char g_levelNameFlameFu[16] = "Flame Fu!";
extern const char g_levelNameAHazardousPath[24] = "A Hazardous Path";
extern const char g_levelNameBurningRubber[16] = "Burning Rubber";
extern const char g_levelNameADaringRescue[16] = "A Daring Rescue";
extern const char g_levelNameBentleyComesThrough[24] = "Bentley Comes Through";
extern const char g_levelNameATemporaryTruce[24] = "A Temporary Truce";
extern const char g_levelNameSinkingPeril[16] = "Sinking Peril";
extern const char g_levelNameAStrangeReunion[24] = "A Strange Reunion";
#else
// PAL only: by the game's language id, the console's language setting (GetSystemLanguage) it
// stands for, which SelectLanguageFromSystem (func_eu_00160568) copies to its stack.
struct PalSystemLanguageCodes {
    s32 codes[PAL_LANGUAGE_ID_COUNT];
};
extern const PalSystemLanguageCodes g_systemLanguageCodes = { {
    SYSTEM_LANGUAGE_ENGLISH, SYSTEM_LANGUAGE_FRENCH, SYSTEM_LANGUAGE_ITALIAN, SYSTEM_LANGUAGE_GERMAN,
    SYSTEM_LANGUAGE_SPANISH, SYSTEM_LANGUAGE_JAPANESE, SYSTEM_LANGUAGE_NONE
} };
#endif

// Adds the object to the world's regroup queue (drained by RegroupQueuedObjects each frame), once:
// PLACED_FLAG_REGROUP_QUEUED marks it as queued until then.
void QueueObjectForRegroup(World* world, PlacedObject* obj)
{
    u64 flags = obj->flags;
    if (!(flags & PLACED_FLAG_REGROUP_QUEUED))
    {
        obj->flags = flags | PLACED_FLAG_REGROUP_QUEUED;
        world->regroupObjects[world->regroupCount++] = obj;
    }
}

// Joins other's link list onto the end of self's, pointing every member of other at self as its
// owner; nothing happens if they are the same object.
void MergeObjectLinkLists(World* world, PlacedObject* self, PlacedObject* other)
{
    ListFrame frame;
    if (self != other) {
        for (PlacedObject* member = (PlacedObject*)other->linkList.head; member != 0; member = (PlacedObject*)member->linkListEntry.next) {
            member->linkListOwner = self;
        }
        SpliceListToEnd(&self->linkList, &other->linkList);
    }
}

// Breaks the link list owned by owner apart: every other member gets a list of its own again,
// and every member (the owner included) is queued for regrouping.
void DissolveObjectLinkList(World* world, PlacedObject* owner)
{
    LinkListWalk walk;
    PlacedObject* member;
    BeginLinkListWalk::Of(&walk, &owner->linkList);
    while ((member = NextInLinkList::Of(&walk)) != 0) {
        if (member != owner) {
            RemoveFromList(&owner->linkList, member);
            member->linkListOwner = member;
            member->linkList.tail = member;
            member->linkList.head = member;
        }
        QueueObjectForRegroup(world, member);
    }
    g_activeListFrames = (ListFrame*)walk.prev;
}

// Joins the link lists of the group's attached objects into one: starting from the first
// attached member, each later attached member's list is merged into the first one's.
void MergeObjectGroupMembers(World* self, FoundList* group)
{
    s32 i = 0;
    while (i < group->count) {
        if (IsObjectAttached(group->objects[i]) != 0) {
            break;
        }
        i++;
    }
    s32 first = i;
    for (; i < group->count; i++) {
        if (IsObjectAttached(group->objects[i]) != 0) {
            MergeObjectLinkLists(self, group->objects[first]->linkListOwner, group->objects[i]->linkListOwner);
        }
    }
}

// Adds a group of two or more objects to each member's list of groups (at most four) and merges
// the members' link lists. ResolveLookupIds registers the groups.
void RegisterObjectGroup(World* world, FoundList* group)
{
    if (group->count >= 2) {
        for (s32 i = 0; i < group->count; i++) {
            PlacedObject* member = group->objects[i];
            u32 groupCount = member->linkGroupCount;
            if (groupCount < 4) {
                member->linkGroups[groupCount] = group;
                member->linkGroupCount = groupCount + 1;
            }
        }
        MergeObjectGroupMembers(world, group);
    }
}

// Removes the last entry equal to value from the pointer array, moving the later ones down and
// decrementing the array's count; does nothing if it is not there.
void RemoveValueFromArray(CountedArray* list, void** entries, void* value)
{
    s32 i = list->count;
    void** entry = (void**)(i * sizeof(void*) + (uptr)entries);
    for (i--; ; i--) {
        if (i < 0) {
            return;
        }
        entry--;
        if (*entry == value) {
            break;
        }
    }
    MoveMemory(entries, entries + 1, (list->count - i) * sizeof(void*) - sizeof(void*));
    list->count--;
}

// Takes a group of two or more objects out of each member's group list and then dissolves the
// link list of the first member that has one.
void UnregisterObjectGroup(World* world, FoundList* group)
{
    s32 i;
    PlacedObject* member;
    if (group->count >= 2) {
        for (i = 0; i < group->count; i++) {
            member = group->objects[i];
            RemoveValueFromArray((CountedArray*)&member->linkGroupCount, (void**)member->linkGroups, group);
        }
        for (i = 0; i < group->count; i++) {
            member = group->objects[i];
            if (member->linkListOwner != 0) {
                DissolveObjectLinkList(world, member->linkListOwner);
                break;
            }
        }
    }
}

// Drains the world's regroup queue (QueueObjectForRegroup), last queued first: clears each
// object's PLACED_FLAG_REGROUP_QUEUED and, for an object that heads its own link list, re-merges
// the link lists of the groups it belongs to. Runs each frame (UpdateWorldObjectLists).
void RegroupQueuedObjects(World* world)
{
    s32 i = world->regroupCount;
    for (i--; i >= 0; i--) {
        PlacedObject* obj = world->regroupObjects[i];
        obj->flags &= ~PLACED_FLAG_REGROUP_QUEUED;
        if (obj->linkListOwner == obj) {
            s32 j = obj->linkGroupCount;
            for (j--; j >= 0; j--) {
                MergeObjectGroupMembers(world, obj->linkGroups[j]);
            }
        }
    }
    world->regroupCount = 0;
}

// Freezes (frozen non-zero) or unfreezes an object through its class's setFrozen slot, then does
// the same to each child of a placed-object class, down the whole tree. UpdateGroupsNearCamera
// freezes a group's members when it becomes inactive and unfreezes them when it becomes active.
void SetObjectTreeFrozen(PlacedObject* self, s32 frozen)
{
    ListFrame frame;
    if (self->desc->setFrozen != 0)
        self->desc->setFrozen(self, frozen);
    for (PlacedObject* child = (PlacedObject*)self->children.head; child != 0; child = (PlacedObject*)child->next) {
        if (child->desc->flags & CLASS_FLAG_PLACED_OBJECT)
            SetObjectTreeFrozen(child, frozen);
    }
}

// Gives whether the placed object is frozen (PLACED_FLAG_FROZEN, SetPlacedObjectFrozen), also
// through out.
s32 GetPlacedObjectFrozen(PlacedObject* self, s32* out)
{
    s32 frozen = (self->flags & PLACED_FLAG_FROZEN) != 0;
    *out = frozen;
    return frozen;
}

// Class slot 20 (setFrozen) of the placed objects: freezing (frozen non-zero) saves the velocity
// and spin, stops the object's sound, zeroes both and sets PLACED_FLAG_FROZEN; unfreezing clears
// the flag, restores them and starts the sound again.
void SetPlacedObjectFrozen(PlacedObject* self, s32 frozen)
{
    if (frozen != 0) {
        self->frozenVelocity = self->velocity;
        self->frozenAngularVelocity = self->angularVelocity;
        self->eventTimerWord = 0;
        if (self->soundRecord != 0) {
            StopSoundRecord(self->soundRecord->sound, 0);
        }
        self->desc02()->setVelocity(self, &g_zeroVector);
        self->desc02()->setSpin(self, &g_zeroVector);
        self->flags |= PLACED_FLAG_FROZEN;
    } else {
        self->flags &= ~PLACED_FLAG_FROZEN;
        self->desc02()->setVelocity(self, &self->frozenVelocity);
        self->desc02()->setSpin(self, &self->frozenAngularVelocity);
        SoundRecord* sound = self->soundRecord;
        if (sound != 0) {
            StartSoundEffect(sound->soundId, (PlayingSound**)&sound->sound, (BaseObject*)self, 0, sound->outerRange, sound->innerRange, sound->baseVolume, sound->pitch, sound->startParam, &sound->intervalMin, 0);
        }
    }
}

// The colliders' setFrozen slot: freezing saves the two anchor modes, sets both anchors to 3,
// zeroes the accelerations, frees the touch nodes and freezes the object; unfreezing unfreezes
// it and restores the anchor modes.
void SetColliderFrozen(Collider* self, s32 frozen)
{
    if (frozen != 0) {
        self->savedLinearAnchorMode = self->linearAnchorMode;
        self->savedAngularAnchorMode = self->angularAnchorMode;
        SetColliderAnchors(self, 3, 0, 3, 0);
        Vu0::Q(self->acceleration) = Vu0::Zero();
        Vu0::Q(self->angularAcceleration) = Vu0::Zero();
        FreeTouchNodes(self->world, self->touching);
        self->touching = 0;
        SetPlacedObjectFrozen(self, 1);
    } else {
        SetPlacedObjectFrozen(self, 0);
        SetColliderAnchors(self, self->savedLinearAnchorMode, 0, self->savedAngularAnchorMode, 0);
    }
}

// Each frame (UpdateWorldObjectLists): decides for each group (a root heading its own link list)
// whether it is active, and starts or stops the members whose state changes: unfrozen and put in
// the world's activeRoots (and updatedObjects), or frozen and taken out.
void UpdateGroupsNearCamera(World* world)
{
    for (PlacedObject* root = (PlacedObject*)world->rootPlacedObjects.head; root != 0; root = (PlacedObject*)root->rootListLink.next) {
        if (root->linkListOwner != root) {
            continue;
        }
        // The group is active as soon as one member is forced on or seen by the camera within its
        // fade distance; a member forced off makes the whole group inactive.
        PlacedObject* member = (PlacedObject*)root->linkList.head;
        PlacedObject* first = member;
        s32 active;
        for (; member != 0; member = (PlacedObject*)member->linkListEntry.next) {
            Camera* cam = g_camera;
            s32 mode = (s32)(member->flags >> PLACED_FLAG_GROUP_MODE_SHIFT) & 3;
            if (mode == PLACED_GROUP_MODE_FORCE_ON) {
                goto decided;
            }
            if (mode == PLACED_GROUP_MODE_FORCE_OFF) {
                member = 0;
                goto decided;
            }
            if ((member->visibilityMask & cam->areaMask) == cam->areaMask) {
                f32 reach = member->fadeDistanceFar + member->boundRadius;
                u128 offset = Vu0::Sub(Vu0::Q(member->worldPos), Vu0::Q(cam->position));
                f32 distanceSquared = Vu0::ToFloatMoved(Vu0::Dot(offset, offset));
                if (!(reach * reach < distanceSquared)) {
                    goto decided;
                }
            }
        }
        // Start or stop each member whose state changes.
    decided:
        active = member != 0;
        member = first;
        if (member == 0) {
            continue;
        }
        u64 activeBit = (u64)active << PLACED_FLAG_IN_ACTIVE_LISTS_BIT;
        u64 keepMask = ~PLACED_FLAG_IN_ACTIVE_LISTS;
        while (member != 0) {
            if (active != ((member->flags & PLACED_FLAG_IN_ACTIVE_LISTS) != 0)) {
                if (active != 0) {
                    SetObjectTreeFrozen(member, 0);
                    AppendToList((ObjectList*)&world->activeRoots, member);
                    if (member->desc->flags & CLASS_FLAG_COLLIDER) {
                        AppendToList((ObjectList*)&world->updatedObjects, member);
                    }
                } else {
                    SetObjectTreeFrozen(member, 1);
                    RemoveFromList((ObjectList*)&world->activeRoots, member);
                    if (member->desc->flags & CLASS_FLAG_COLLIDER) {
                        RemoveFromList((ObjectList*)&world->updatedObjects, member);
                    }
                }
                member->flags = (member->flags & keepMask) | activeBit;
            }
            member = (PlacedObject*)member->linkListEntry.next;
        }
    }
}

// Per-frame step: regroups the queued objects, then updates the groups near the camera.
void UpdateWorldObjectLists(World* world)
{
    RegroupQueuedObjects(world);
    UpdateGroupsNearCamera(world);
}

// Starts the object, looks up each of its ids under its parent (the first object found with
// that id) into a freshly allocated list, then registers that list as a group.
void ResolveLookupIds(IdLookupObject* self)
{
    StartObject(self);
    World* world = self->world;
    FoundList* found = &self->found;
    found->items = (BaseObject**)AllocateFrontMemory(self->idCount * sizeof(BaseObject*));
    for (s32 i = 0; i < self->idCount; i++) {
        BaseObject* obj = FindDescendantById(world, self->ids[i], self->parent);
        if (obj != 0) {
            found->items[found->count++] = obj;
        }
    }
    RegisterObjectGroup(world, &self->found);
}

// Appends an id to the object's list of ids to look up (ResolveLookupIds).
void AddLookupId(IdLookupObject* obj, s32 value) { obj->ids[obj->idCount++] = value; }

// Resets the game session, then starts the session object fade (the fade that follows a reset).
// PAL first clears the language being played and sets it from the system's language setting: the
// first language offered (English) unless the console's setting is one of the others.
void RunResetGameSession()
{
#ifdef VERSION_EU
    g_languageIndex = 0;
    SelectLanguageFromSystem(GetSystemLanguage());
#endif
    ResetGameSessionAndFade();
}

LINKER_REMNANT(func_00160090);

#ifdef VERSION_EU
// PAL only: picks the language that matches the system's language setting key, storing its index
// among the languages offered in g_languageIndex (left as it is when none matches); the table of
// codes is copied to the stack first.
void SelectLanguageFromSystem(s32 key)
{
    PalSystemLanguageCodes t = g_systemLanguageCodes;
    for (u32 i = 0; i < PAL_LANGUAGE_COUNT; i++) {
        if (key == t.codes[g_languageIds[i]]) {
            g_languageIndex = i;
            break;
        }
    }
}

// PAL only: selects the language with the game's language id p, storing its index among the
// languages offered in g_languageIndex.
void SelectLanguage(s32 p)
{
    u32 i = 0;
    while (i < PAL_LANGUAGE_COUNT) {
        if (p == g_languageIds[i]) {
            g_languageIndex = i;
            break;
        }
        i++;
    }
}

// PAL only, in place of FindLevelInfoByKey: the level that has the key in any of its five
// languages (a key the same pointer or with the same two words), or 0.
u8* FindLevelInfoByAnyKey(u8* key)
{
    IdentityKey* wanted = (IdentityKey*)key;
    s32 same;
    LevelInfo* level = (LevelInfo*)g_levelInfos;
    LevelInfo* end = level + LEVEL_INFO_COUNT;
    do {
        u32 language = 0;
        IdentityKey* levelKey = level->keys;
        do {
            if (wanted == levelKey) {
                same = 1;
            } else if (wanted == 0) {
                same = 0;
            } else if (levelKey == 0) {
                same = 0;
            } else {
                s32 wantedWords = wanted->signedWords[2] ^ wanted->signedWords[6];
                s32 levelWords = levelKey->signedWords[2] ^ levelKey->signedWords[6];
                same = wantedWords == levelWords;
            }
            language++;
            if (!same) {
                levelKey++;
                continue;
            }
            return (u8*)level;
        } while (language < PAL_LANGUAGE_COUNT);
        level++;
    } while (level < end);
    return 0;
}

LINKER_REMNANT(func_eu_00160710);
#endif

#ifndef VERSION_EU
// The level whose world has this key (the key is the first member of a LevelInfo, so callers pass
// a world key cast to one), or 0.
LevelInfo* FindLevelInfoByKey(LevelInfo* worldKey)
{
    LevelInfo* level = (LevelInfo*)g_levelInfos;
    LevelInfo* end = (LevelInfo*)(g_levelInfos + LEVEL_INFO_COUNT);
    s32 same;

    do {
        if (worldKey == level) {
            same = 1;
        } else if (worldKey == 0 || level == 0) {
            same = 0;
        } else {
            same = ((worldKey->key.signedWords[2] ^ worldKey->key.signedWords[6]) ^ (level->key.signedWords[2] ^ level->key.signedWords[6])) == 0;
        }
        if (!same) {
            level++;
        } else {
            return level;
        }
    } while (level < end);
    return 0;
}
#endif

// The level with the id ((episode << 8) | level), or 0.
void* FindLevelInfo(s32 id)
{
    LevelInfo* level = (LevelInfo*)g_levelInfos;
    const LevelInfo* end = g_levelInfos + LEVEL_INFO_COUNT;
    for (;;) {
        if (id != level->id) {
            level++;
            if ((u32)level < (u32)end) {
                continue;
            }
            return 0;
        }
        return level;
    }
}

// The name of the level with the id, or "<none>" (PAL: the text of the level's name id, or the
// empty text).
#ifdef VERSION_EU
char* GetLevelName(s32 id)
{
    LevelInfo* level = (LevelInfo*)FindLevelInfo(id);
    if (level != 0) {
        return (char*)GetTextTableEntry(level->nameId);
    }
    return g_emptyText;
}
#else
char* GetLevelName(s32 id)
{
    void* level = FindLevelInfo(id);
    if (level == 0) {
        return g_missingLevelName;
    }
    return (char*)((LevelInfo*)level)->name;
}
#endif

LINKER_REMNANT(func_00160178);

// FindLevelInfo of the id (PAL: the key of the language being played in the level found, the
// level's keys coming first in its entry).
#ifdef VERSION_EU
void* LookupLevelInfo(s32 id)
{
    u8* level = (u8*)FindLevelInfo(id);
    if (level == 0) {
        return 0;
    }
    return level + g_languageIndex * sizeof(IdentityKey);  // LevelInfo::keys[language]
}
#else
void* LookupLevelInfo(s32 id)
{
    return FindLevelInfo(id);
}
#endif

// The id of the level whose world has this key, or -1.
s32 GetLevelIdByKey(LevelInfo* worldKey)
{
#ifdef VERSION_EU
    LevelInfo* level = (LevelInfo*)FindLevelInfoByAnyKey((u8*)worldKey);
#else
    LevelInfo* level = FindLevelInfoByKey(worldKey);
#endif
    return level != 0 ? level->id : -1;
}

LINKER_REMNANT(func_001601D0);

// What the level with the id has (LevelFlag bits: key, vault, sprint), or 0 when no level has it.
u32 GetLevelFlags(s32 id)
{
    LevelInfo* level = (LevelInfo*)FindLevelInfo(id);
    return level != 0 ? level->flags : 0;
}

// Counts the levels of an episode that have a treasure key, a vault and a Master Thief Sprint.
void CountEpisodeLevelFlags(s32 episode, s32* keys, s32* vaults, s32* sprints)
{
    LevelInfo* level;
    LevelInfo* end;

    *sprints = 0;
    *vaults = 0;
    level = (LevelInfo*)g_levelInfos;
    *keys = 0;
    end = (LevelInfo*)(g_levelInfos + LEVEL_INFO_COUNT);
    do {
        if ((level->id >> 8) == episode) {
            if (level->signedFlags & LEVEL_FLAG_KEY) {
                (*keys)++;
            }
            if (level->signedFlags & LEVEL_FLAG_VAULT) {
                (*vaults)++;
            }
            if (level->signedFlags & LEVEL_FLAG_SPRINT) {
                (*sprints)++;
            }
        }
        level++;
    } while (level < end);
}

// The goals reached over the whole game, as LevelFlag bits: a goal counts once every level that
// has it has done it (every key found, every vault opened, every sprint beaten). The key goal is
// the story: it also needs the bosses of episodes 1 to 5 beaten.
s32 ComputeCompletedGoals(void)
{
    u32 goals = LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT;
    LevelInfo* level = (LevelInfo*)g_levelInfos;
    LevelInfo* end = (LevelInfo*)(g_levelInfos + LEVEL_INFO_COUNT);
    do {
        LevelRecord* record = GetLevelRecord(level->id);
        goals &= ~level->flags | record->bits;
        level++;
    } while (level < end);
    s32 notStory = ~LEVEL_FLAG_KEY;
    s32 n = 4;
    // The flags of episodes 1 to 5 (the five with a boss), one record apart.
    u8* episodeFlags = (u8*)&g_saveData->episodes[1].flags;
    do {
        u32 beaten = *(u32*)episodeFlags & EPISODE_FLAG_BOSS_BEATEN;
        goals = (beaten == 0) ? (goals & (u32)notStory) : goals;
        episodeFlags += sizeof(EpisodeRecord);
        n--;
    } while (n >= 0);
    return goals;
}

// Unlocks the movie of an episode (1 to 5), the one named after it, when the hideout's episode
// choice is first confirmed.
void UnlockEpisodeMovie(s32 episode)
{
    switch (episode) {
    case 1: g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_TIDE_OF_TERROR); break;
    case 2: g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_SUNSET_SNAKE_EYES); break;
    case 3: g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_VICIOUS_VOODOO); break;
    case 4: g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_FIRE_IN_THE_SKY); break;
    case 5: g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_COLD_HEART_OF_HATE); break;
    }
}

// Records an episode's boss as beaten and unlocks the movie of the boss's defeat (for episode 3
// also 0x10000 of the vault rewards, the Invisibility ancestor page [inference: the boss of
// episode 3 gives that page]). Beating episode 5's boss finishes the story.
void MarkBossBeaten(s32 episode)
{
    g_saveData->episodes[episode].flags |= EPISODE_FLAG_BOSS_BEATEN;
    switch (episode) {
    case 1:
        g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_RALEIGH_HUNG_OUT_TO_DRY);
        break;
    case 2:
        g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_MUGGSHOT_BUSTED);
        break;
    case 3:
        g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_MZ_RUBY_VEXED);
        g_saveData->vaultRewards |= VAULT_REWARD_INVISIBILITY;
        break;
    case 4:
        g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_PANDA_KING_ON_ICE);
        break;
    case 5:
        UnlockGoalRewards(LEVEL_FLAG_KEY);
        break;
    }
}

// Unlocks the movies a goal over the whole game gives: the story (LEVEL_FLAG_KEY) when the last
// boss is beaten, and every vault or every sprint when ComputeCompletedGoals confirms it. The
// bonus movies the player has not seen yet are marked watched too, so that they can be skipped.
void UnlockGoalRewards(s32 goal)
{
    switch (goal) {
    case LEVEL_FLAG_KEY:
        g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_TOKYO_POLICE_FILE) | MOVIE_BIT(MOVIE_TEN_SECONDS) | MOVIE_BIT(MOVIE_CREDITS);
        g_saveData->watchedMovies |= MOVIE_BIT(MOVIE_TOKYO_POLICE_FILE);
        break;
    case LEVEL_FLAG_VAULT:
        if ((ComputeCompletedGoals() & LEVEL_FLAG_VAULT) != 0) {
            g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_THIEVIUS_RACCOONUS) | MOVIE_BIT(MOVIE_CREDITS);
        }
        break;
    case LEVEL_FLAG_SPRINT:
        if ((ComputeCompletedGoals() & LEVEL_FLAG_SPRINT) != 0) {
            g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_MAKING_OF) | MOVIE_BIT(MOVIE_COMMERCIALS_AND_OUTTAKES);
            g_saveData->watchedMovies |= MOVIE_BIT(MOVIE_MAKING_OF) | MOVIE_BIT(MOVIE_COMMERCIALS_AND_OUTTAKES);
        }
        break;
    }
}

// Fades the screen out after a goal over the whole game and queues its movie, then the credits:
// "Ten Seconds" for the story's end, "The Thievius Raccoonus" for every vault; nothing for every
// sprint.
void FadeOutToGoalMovie(s32 goal)
{
    s32 movie = MOVIE_NONE;

    switch (goal) {
    case LEVEL_FLAG_KEY: movie = MOVIE_TEN_SECONDS; break;
    case LEVEL_FLAG_VAULT: movie = MOVIE_THIEVIUS_RACCOONUS; break;
    case LEVEL_FLAG_SPRINT: break;  // every sprint: no movie here (UnlockGoalRewards unlocks two)
    }
#ifdef VERSION_EU
    StartLevelFade((IdentityKey*)g_hideoutLevelKey + g_languageIndex, -1, SCREEN_FADE_STYLE_SLOW);
#else
    StartLevelFade((IdentityKey*)g_hideoutLevelKey, -1, SCREEN_FADE_STYLE_SLOW);
#endif
    if (movie != MOVIE_NONE) {
        QueueMovieWithSuccessor(movie, MOVIE_CREDITS);
    }
}

// The lives Sly has at the start of a game and after a game over.
#define SLY_STARTING_LIVES 5

// Starts a new saved game: all zeros, then its type (0x12) and size, five lives, no last power-up,
// and level 0x003 (Paris, France) as the one to play, then applies the pad pattern setting.
void ResetGameProgress(GameProgress* self)
{
    FillMemory(self, 0, sizeof(GameProgress));
    self->type = GAME_PROGRESS_FORMAT;
    self->episodeIndex = 0;
    self->vaultRewards = 0;
    self->size = sizeof(GameProgress);
    self->levelIndex = 3;
    self->lives = SLY_STARTING_LIVES;
    self->lastPowerUp = -1;
    ApplyPadPatternSetting(self);
}

// Byte sum of the save record from its total-time field to its end.
s32 ChecksumGameProgress(GameProgress* progress)
{
    u8* byte = (u8*)&progress->totalTime;
    s32 sum = 0;
    for (s32 i = 0; i < (u8*)(progress + 1) - (u8*)&progress->totalTime; i++) {
        sum += *byte++;
    }
    return sum;
}

// Makes the level whose world has this key the current one (g_currentEpisode, g_currentLevel and
// the indexes in the saved game) and marks it and its episode visited. Before that, by the load's
// flags (WorldLoadFlag): lives and charms are reset (or always after a game over), the checkpoint's
// flag table is restored, or the whole session is reset; otherwise the level's flag table is
// cleared.
void EnterLevel(LevelInfo* worldKey, s32 flags)
{
    s32 id = GetLevelIdByKey(worldKey);
    s32 episodeIndex = (id != -1) ? (id >> 8) : 0;
    s32 levelIndex = (id != -1) ? (id & 0xFF) : 0;
    EpisodeRecord* episode = &g_saveData->episodes[episodeIndex];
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
    GameProgress* save = g_saveData;
    g_previousEpisodeIndex = save->episodeIndex;
    save->episodeIndex = episodeIndex;
    save->levelIndex = levelIndex;
    g_currentEpisode->flags |= EPISODE_FLAG_VISITED;
    g_currentLevel->flags |= LEVEL_FLAG_VISITED;
}

// Adds the frame's seconds to the time played: in all, in the episode and in the level.
void AddElapsedTime(f32 seconds)
{
    g_saveData->totalTime += seconds;
    g_currentEpisode->elapsedTime += seconds;
    g_currentLevel->elapsedTime += seconds;
}

// The saved record of the level with the id, or 0 for -1.
LevelRecord* GetLevelRecord(s32 id)
{
    return id == -1 ? 0 : &g_saveData->episodes[id >> 8].levels[id & 0xFF];
}

// What the level with the id has done (LevelFlag bits), or 0 for -1.
s32 GetLevelRecordFlags(s32 id)
{
    LevelRecord* level = GetLevelRecord(id);
    return level != 0 ? level->flags : 0;
}

// Resets the whole game session: clears the save record, forgets the memory card's save slot
// (autosave stops until a slot is saved to or loaded again), clears a couple of globals and the
// assist controller, forgets the previous level and resets lives and charms.
void ResetGameSession(void)
{
    ResetGameProgress(g_saveData);
    ((PtrP*)&g_memoryCard.saveSlot)->v = 0;
    ClearTwoWords(g_sprintSpeedUpCounter);
    ClearAssistController(&g_assistController);
    g_buttonCodeFlags = 0;
    g_previousEpisodeIndex = -1;
    ResetLivesAndCharms();
}

// Gives Sly the five lives he starts with and no lucky charms, and clears the level's flag table:
// a new game, or a level entered after a game over.
void ResetLivesAndCharms(void)
{
    g_saveData->lives = SLY_STARTING_LIVES;
    g_saveData->luckyCharms = 0;
    ResetFlagTable(&g_flagTable);
}

// Resets the whole game session and fades to the front end's level (PAL: in the language being
// played).
void ResetGameSessionAndFade(void)
{
    ResetGameSession();
#ifdef VERSION_EU
    StartLevelFade((IdentityKey*)&g_frontEndLevelKey + g_languageIndex, -1, SCREEN_FADE_STYLE_QUICK);
#else
    StartLevelFade((IdentityKey*)&g_frontEndLevelKey, -1, SCREEN_FADE_STYLE_QUICK);
#endif
}

// The world object (id 0x494) whose animation players stop when a saved game resumes on the title
// level, as FindFirstObjectById finds it.
enum {
    RESUME_ANIMATIONS_ID = 0x494,
};

// Resumes the game at the level and entry in the save data: looks the entry up, and starts the
// object fade to it, or, when the game is already there with no time played, only restores the
// sound options and the player's animations.
void ResumeAtSavedLevel(void)
{
    // The saved level's key, the front end's level's when there is none.
    SessionKey* key = (SessionKey*)LookupLevelInfo(LEVEL_KEY(g_saveData->episodeIndex, g_saveData->levelIndex));
    if (key == 0) {
#ifdef VERSION_EU
        key = (SessionKey*)((IdentityKey*)&g_frontEndLevelKey + g_languageIndex);
#else
        key = (SessionKey*)&g_frontEndLevelKey;
#endif
    }
    ClearTwoWords(g_sprintSpeedUpCounter);
    if (g_elementStack.resumeState != ELEMENT_STACK_TITLE || g_saveData->totalTime != 0.0f || !SessionKey::Same(key, (SessionKey*)&g_loadedLevelKey)) {
        StartLevelFade(key, -1, SCREEN_FADE_STYLE_SLOW);
    } else if (g_elementStack.resumeState == ELEMENT_STACK_TITLE) {
        // Already in the saved level with no time played: once no fade runs, restore the sound
        // options, stop the animations of object 0x494 and resume play.
        if (g_screenFadeMode == SCREEN_FADE_MODE_IDLE) {
            ApplyMusicOption(g_saveData->optionFlags & GAME_OPTION_MUSIC_OFF);
            ApplySpeakersOption(g_saveData->optionFlags & GAME_OPTION_SPEAKERS_MONO);
            Animation* animation = (Animation*)FindFirstObjectById(g_currentWorld, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD, RESUME_ANIMATIONS_ID, 0);
            if (animation != 0) {
                PlayerListWalk walk(&animation->players);
                for (void* player = walk.Next(); player != 0; player = walk.Next()) {
                    StopAnimationPlayer((AnimationPlayer*)player);
                }
            }
            g_elementStack.resumeState = ELEMENT_STACK_NO_RESUME;
            SetElementStackState(&g_elementStack, ELEMENT_STACK_PLAY);
        }
    }
}

// The bosses (one per episode 1 to 5) the percentage counts.
#define COMPLETION_BOSS_COUNT 5

// The completion percentage shown on the pause screen. Every level outside episode 0 (Paris and
// the hideout) is worth a point for being visited and one for each goal it has (key, vault, sprint)
// that is done, and each of the five bosses a point; the result is clamped to 1..99 unless nothing
// or everything is done.
s32 ComputeCompletionPercent(GameProgress* progress)
{
    s32 total = 0;
    s32 done = 0;
    u32 levelIndex;
    s32 boss;
    // A point per level outside episode 0 for its visit, and one per goal it has that is done.
    for (levelIndex = 0; levelIndex < LEVEL_INFO_COUNT; levelIndex++) {
        LevelInfo* level = (LevelInfo*)g_levelInfos + levelIndex;
        u32 id = level->id;
        s32 episode = (s32)id >> 8;
        if (episode != 0) {
            u32 has = level->flags;
            u32* record = &progress->episodes[episode].levels[id & 0xFF].bits;
            u32 goal;
            total++;
            done += *record & LEVEL_FLAG_VISITED;
            for (goal = LEVEL_FLAG_KEY; goal & (LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT); goal <<= 1) {
                if (has & goal) {
                    total++;
                    if (*record & goal) done++;
                }
            }
        }
    }
    // A point per boss beaten.
    for (boss = 0; boss < COMPLETION_BOSS_COUNT; boss++) {
        total++;
        if (*(u32*)((u8*)&progress->episodes[1].flags + boss * sizeof(EpisodeRecord)) & EPISODE_FLAG_BOSS_BEATEN) done++;
    }
    if (done == 0) return 0;
    if (done == total) return 100;
    return PercentClampS32::Of(done * 100 / total, 1, 99);
}

// Sets the number of lucky charms Sly wears.
void SetLuckyCharms(s32 charms)
{
    g_saveData->luckyCharms = charms;
}

// Whether a hit knocks off a lucky charm instead of costing a life: Sly wears at least one charm,
// or the Infinite Lucky Charms debug code is on.
s32 HasLuckyCharm()
{
    return g_saveData->luckyCharms > 0 || (g_buttonCodeFlags & BUTTON_CODE_FLAG_INFINITE_CHARMS);
}

LINKER_REMNANT(func_00160C90);

// The step sequences whose played flag the level record keeps (ids 0x33B to 0x346, the sequences'
// object ids), and where that table of 12 words sits in the record (LevelRecord, from +0x14).
#define PLAYED_FLAG_FIRST_ID 0x33B
#define PLAYED_FLAG_COUNT 12
#define PLAYED_FLAG_TABLE_OFFSET 0x14

// Gives the address of the played flag of the step sequence with id (0x33B to 0x346) in a level
// record, or 0 outside that range (the sequence then keeps its own word, StartStepSequence).
void* GetSequencePlayedSlot(void* self, s32 id)
{
    if ((u32)(id - PLAYED_FLAG_FIRST_ID) >= PLAYED_FLAG_COUNT) return 0;
    return &((s32*)((u8*)self + PLAYED_FLAG_TABLE_OFFSET))[id - PLAYED_FLAG_FIRST_ID];
}

// Zeroes 8 bytes.
void ClearTwoWords(void* words)
{
    FillMemory(words, 0, 8);
}

// Sets the counter to 0.
void ResetCounter(Counter* counter)
{
    counter->count = 0;
}

// Adds one to the counter and gives the new count.
s32 IncrementCounter(Counter* counter)
{
    return ++counter->count;
}

// Drops one reference from the count.
void ReleaseCounterRef(RefCounted* self)
{
    self->refs--;
}

// The vault rewards Sly has that the current world allows (World::allowedVaultRewards): what he can use here.
s32 GetUsableVaultRewards()
{
    return g_saveData->vaultRewards & g_currentWorld->allowedVaultRewards;
}

// The blueprints reward of the episode being played (episodes 1 to 4), or 0 for Paris and episode
// 5, which have none.
void GetEpisodeBlueprintsReward(u32* out)
{
    s32 reward;
    switch (g_saveData->episodeIndex) {
    case 4: reward = VAULT_REWARD_BLUEPRINTS_4; break;
    case 1: reward = VAULT_REWARD_BLUEPRINTS_1; break;
    case 2: reward = VAULT_REWARD_BLUEPRINTS_2; break;
    case 3: reward = VAULT_REWARD_BLUEPRINTS_3; break;
    case 0:
    case 5: reward = 0; break;
    }
    if (out) *out = reward;
}

// The most lucky charms Sly can wear at once: a blue charm, then a gold one over it.
#define SLY_MAX_LUCKY_CHARMS 2

s32 GetMaxLuckyCharms(void)
{
    return SLY_MAX_LUCKY_CHARMS;
}

// Takes a life when Sly dies (FinishPlayerDeath at the end of a death clip, or a marker of the
// agent a turret covers, HandleSeekingAgentNotification), then restarts play:
// - in a hub (entry 1 of an episode), the hub reloads at the point Sly arrived at, even on the
//   last life; a count below 0 goes back to 5 when the hub is entered (EnterLevel);
// - elsewhere, while the count is still 0 or more, the level reloads at the last signal repeater
//   reached, with the flag table it saved (SaveFlagTableSnapshot: the guards defeated, pickups
//   taken and objects broken by then), or from its start, its flags cleared, when none was;
// - otherwise the pause menu opens on page 1, "Game Over. Try again?": Yes reloads the level from
//   its start and No leaves it (ExitLevelFromPauseMenu), and either entry, with the count below 0,
//   gives back 5 lives and no charms (EnterLevel); a Yes reload, or a hub's after a death on its
//   last life, then gets the mercy charms below like any other reload (ApplyLevelEntryAssist).
// Each death also raises the current level's assist level (RaiseAssistForFailure). With the
// normal tuning a death adds 0.1, a signal repeater reached or a boss phase hit (Sir Raleigh's)
// for the first time takes 0.8 off, and a fresh entry caps it at 0.6; a reload with it at 0.399 or
// more gives Sly at least one lucky charm, at 0.799 or more two (ApplyLevelEntryAssist): the
// mercy charms players report [inference].
void LoseLife(void)
{
    g_saveData->lives--;
    // End a framed caption or an in-engine cutscene on screen, and the spoken line streaming, even
    // a locked one.
    PopActiveSequenceElement(g_currentWorld);
    StopLockedStreamVoice();
    if (g_saveData->levelIndex == LEVEL_INDEX_HUB) {
        FadeRequest reload;
        reload.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
        // The level loaded last, at the arrival point of the world load request it is part of.
        reload.key = &g_loadedLevelKey;
        WorldLoadRequest* request = (WorldLoadRequest*)((u8*)reload.key - offsetof(WorldLoadRequest, current));
        reload.arrivalKeyA = request->arrivalKeyA;
        reload.arrivalKeyB = request->arrivalKeyB;
        reload.flags = WORLD_LOAD_FLAG_SHOW_LIVES;
        StartScreenFade(&g_screenFade, &reload, SCREEN_FADE_STYLE_SLOW);
    } else if (g_saveData->lives >= 0) {
        StartScreenFadeFromFlagTable(&g_flagTable);
    } else {
        SetPauseMenuLayerPage(&g_pauseMenuElement, 0, PAUSE_MENU_PAGE_GAME_OVER);
    }
    RaiseAssistForFailure(&g_assistController, 1.0f);
}

// Empties a collision mesh: zeroes its vertex, face and edge counts and tables, keeping its radius.
void ClearRecordBody(CollisionMesh* self)
{
    self->vertCount = 0;
    self->verts = 0;
    self->faceCount = 0;
    self->faces = 0;
    self->edgeCount = 0;
    self->edges = 0;
}

// Copies a mesh (vertices, faces, face centers and radii) into front memory, sharing its edge list,
// and when a matrix is given transforms the copied vertices (and the face data) by it.
void CopyMeshTransformed(CollisionMesh* src, s32 matrix, CollisionMesh* dst)
{
    dst->vertCount = src->vertCount;
    dst->verts = (Vec4*)CopyToFrontMemory(src->vertCount * sizeof(Vec4), src->verts);
    dst->faceCount = src->faceCount;
    dst->faces = (MeshFace*)CopyToFrontMemory(src->faceCount * sizeof(MeshFace), src->faces);
    dst->faceCenters = (Vec4*)CopyToFrontMemory(src->faceCount * sizeof(Vec4), src->faceCenters);
    dst->faceRadii = (f32*)CopyToFrontMemory(src->faceCount * sizeof(u32), src->faceRadii);
    dst->edgeCount = src->edgeCount;
    dst->edges = src->edges;
    if (matrix != 0) {
        // Vertices and face centers move as points (w 1), face normals as directions (w 0); each
        // face's distance is recomputed from its first vertex.
        for (s32 i = 0; i < dst->vertCount; i++) {
            Vec4* vertex = &dst->verts[i];
            TransformByMatrixWithW((const Quad16*)matrix, vertex, 1.0f, vertex);
        }
        for (s32 i = 0; i < dst->faceCount; i++) {
            MeshFace* face = &dst->faces[i];
            TransformByMatrixWithW((const Quad16*)matrix, &face->normal, 0.0f, &face->normal);
            Vec4* vertex = (Vec4*)((face->ref << 4) + (uptr)dst->verts);
            *(u32*)&face->dist = Vu0::ToBits(Vu0::Dot(Vu0::Q(face->normal), Vu0::Q(*vertex)));
            Vec4* point = &dst->faceCenters[i];
            TransformByMatrixWithW((const Quad16*)matrix, point, 1.0f, point);
        }
    }
}

// Collects the mesh edges that touch vertex key: queries the tree with that vertex of mesh, then
// walks the edge list of the face of each node the query gives and adds every edge with an end at
// key (without duplicates, up to maxOut) to out. Returns how many.
s32 CollectEntriesForKey(CollisionMesh* mesh, MeshTree* tree, s32 key, s32 maxOut, MeshEdge** out)
{
    FaceTreeNode* hitsEnd;

    // The tree nodes near the vertex.
    PushBackMemoryMark();
    FaceTreeNode* hits = (FaceTreeNode*)AllocateBackMemory(tree->cutNodeCapacity * sizeof(FaceTreeNode));
    hitsEnd = hits;
    if (QueryPlaneTreePoint(tree->nodes, &mesh->verts[key], 1.0f, &hitsEnd) != 2) {
        PopBackMemoryMark();
        return 0;
    }
    // Each node's face holds a chain of edges: keep those with an end at key, each once.
    s32 i = 0;
    s32 hitCount = hitsEnd - hits;
    s32 found = 0;
    if (hitCount > 0) {
        for (; i < hitCount; i++) {
            MeshEdge* edge = hits[i].face->edges;
            if (edge == 0) {
                continue;
            }
            MeshEdge** slot = (MeshEdge**)(found * sizeof(MeshEdge*) + (uptr)out);
            while (edge != 0) {
                if (key == edge->x || key == edge->y) {
                    s32 m;
                    for (m = 0; m < found; m++) {
                        if (edge == out[m]) {
                            break;
                        }
                    }
                    if (m >= found && found < maxOut) {
                        *slot = edge;
                        slot++;
                        found++;
                    }
                }
                edge = edge->next;
            }
        }
    }
    PopBackMemoryMark();
    return found;
}

extern const Fn_Table g_gifPacketMethods[6] = { 0, 0, 0, (Fn_Table)(void (*)(PacketWriter* f, s32 n))CloseGifTag, 0, 0 };

// Initializes a packet writer for GIF data (its method table closes tags with CloseGifTag) with
// no tag open.
PacketWriter* InitGifPacket(PacketWriter* self)
{
    InitPacketBuffer(self);
    self->closesThroughTable = 1;
    self->vt = (const PacketWriterVt*)g_gifPacketMethods;
    self->openTag = 0;
    self->registerCount = 0;
    self->entryCount = 0;
    return self;
}

// Closes the writer's open GIF tag and ends the packet; with no tag open it first writes a one-
// register A+D tag so the packet still ends properly.
void EndGifPacket(PacketWriter* self)
{
    if (self->openTag != 0) {
        self->Close(1);
    } else {
        BeginGifTag(self, 0, 1, GIF_REG_AD);
        self->Close(1);
    }
}

// Closes the open GIF tag: pads the data to a quadword, then stores into the tag the loop count
// (entries / registers) and, if endPacket is set, the end-of-packet bit.
void CloseGifTag(PacketWriter* writer, s32 endPacket)
{
    if (writer->openTag == 0)
        return;
    u32 loops = writer->entryCount / writer->registerCount;
    u32 cursor = writer->curU;
    if (cursor & 0xF) {
        writer->curU = cursor + 8;
        *(u64*)cursor = 0;
    }
    u32* tag = writer->openTag;
    u32 word;
    if (endPacket) {
        word = *tag;
        word |= GIF_TAG_EOP;
    } else {
        word = *tag;
    }
    word |= loops;
    *tag = word;
    writer->openTag = 0;
}

// CountGifEntry's format argument.
enum GifEntryFormat {
    GIF_ENTRY_REGLIST = 0,
    GIF_ENTRY_PACKED = 1,
};

// Counts one entry on the open tag; the format (GifEntryFormat) and the register (GifRegister) the
// entry writes are not read.
void CountGifEntry(PacketWriter* self, s32 format, s32 reg) { ++self->entryCount; }

// Writes a PACKED GIF tag for loopCount loops of registerCount registers (prim, register
// descriptors registers) after closing any open tag, and gives back through out the start of the
// room reserved for the data, which it then skips.
void ReserveGifPackedData(PacketWriter* self, u64 prim, s32 loopCount, s32 registerCount, u64 registers, u8** out)
{
    self->Close(0);

    u8* tagStart = self->cur;
    u64 tag = (prim << GIF_TAG_PRIM_SHIFT) | (1ULL << GIF_TAG_PRE_SHIFT) | (u64)loopCount | ((u64)registerCount << GIF_TAG_NREG_SHIFT);
    self->cur = tagStart + 16;
    // the tag's two doublewords: packet data, not an object
    *(u64*)(tagStart + 8) = registers;
    *(u64*)tagStart = tag;
    if (out != 0) {
        *out = self->cur;
    }
    self->cur += loopCount * registerCount * 16;
}

// Closes any open GIF tag and starts a new PACKED one at the writer's cursor (the prim word, the
// register count and the register descriptors); CloseGifTag fills in its loop count later.
void BeginGifTag(PacketWriter* self, s32 prim, s32 registerCount, u64 registers)
{
    self->Close(0);
    u8* tagStart = self->cur;
    s64 fields = ((s64)registerCount << GIF_TAG_NREG_SHIFT) | ((s64)1 << GIF_TAG_PRE_SHIFT);
    s64 tag = ((s64)prim << GIF_TAG_PRIM_SHIFT) | fields;
    self->cur = tagStart + 0x10;
    // the tag's two doublewords: packet data, not an object
    *(s64*)tagStart = tag;
    *(u64*)(tagStart + 8) = registers;
    self->block = tagStart;
    self->registerCount = registerCount;
    self->entryCount = 0;
}

// Appends one RGBAQ entry: the four bytes of the packed color, each widened to a word, as one
// quadword.
void AddGifRgbaEntry(PacketWriter* self, u32 color)
{
    CountGifEntry(self, GIF_ENTRY_PACKED, GIF_REG_RGBAQ);
    u32* entry = (u32*)self->cur;
    self->cur = (u8*)(entry + 4);
    entry[0] = color & 0xFF;
    entry[1] = (color & 0xFF00) >> 8;
    entry[2] = (color >> 16) & 0xFF;
    entry[3] = color >> 24;
}

// Appends one UV entry (the texel coordinates) to the open tag.
void AddGifUvEntry(PacketWriter* self, s32 u, s32 v)
{
    CountGifEntry(self, GIF_ENTRY_PACKED, GIF_REG_UV);
    s32* entry = (s32*)self->cur;
    self->cur += 16;
    entry[0] = u;
    entry[1] = v;
}

// Appends one ST entry (s, t, q floats) to the open tag.
void AddGifStEntry(PacketWriter* self, f32 s, f32 t, f32 q)
{
    CountGifEntry(self, GIF_ENTRY_PACKED, GIF_REG_ST);
    f32* entry = (f32*)self->cur;
    self->cur += 16;
    entry[0] = s;
    entry[1] = t;
    entry[2] = q;
}

// Appends one XYZ2 entry to the open tag: x and y words, then z as a doubleword.
void AddGifXyzEntry(PacketWriter* self, s32 x, s32 y, u64 z)
{
    CountGifEntry(self, GIF_ENTRY_PACKED, GIF_REG_XYZ2);
    u8* entry = self->cur;
    self->cur = entry + 0x10;
    // the entry's words: packet data, not an object
    *(s32*)(entry + 0x0) = x;
    *(s32*)(entry + 0x4) = y;
    *(u64*)(entry + 0x8) = z;
}

// Appends one XYZF2 entry (x, y, z, then the 8-bit fog value shifted left 4) to the open tag as
// one quadword.
void AddGifXyzfEntry(PacketWriter* self, u32 x, u32 y, u32 z, u32 fog)
{
    CountGifEntry(self, GIF_ENTRY_PACKED, GIF_REG_XYZF2);
    u32* entry = (u32*)self->cur;
    self->cur = (u8*)(entry + 4);
    entry[0] = x;
    entry[1] = y;
    entry[2] = z;
    entry[3] = (fog & 0xFF) << 4;
}

// Bit 111 of a PACKED XYZF2 quadword (bit 15 of its last word): the GS takes the vertex without
// drawing (ADC).
#define GIF_PACKED_XYZ_NO_KICK 0x8000

// Appends one XYZF2 entry to the open tag; like AddGifXyzfEntry with a 24-bit z, and the vertex
// does not kick a primitive.
void AddGifXyzfNoDrawEntry(PacketWriter* self, u32 x, u32 y, u32 z, u32 fog)
{
    CountGifEntry(self, GIF_ENTRY_PACKED, GIF_REG_XYZF2);
    u32* entry = (u32*)self->cur;
    self->cur = (u8*)(entry + 4);
    entry[0] = x;
    entry[1] = y;
    entry[2] = (z & 0xFFFFFF) << 4;
    entry[3] = ((fog & 0xFF) << 4) | GIF_PACKED_XYZ_NO_KICK;
}

// Appends an A+D entry: the data, then the register (GsRegister) it goes to.
void AddGifRegisterWrite(PacketWriter* self, u64 reg, u64 data)
{
    CountGifEntry(self, GIF_ENTRY_PACKED, GIF_REG_AD);
    u64* entry = self->curDwords;
    self->curDwords = entry + 2;
    entry[0] = data;
    entry[1] = reg;
}

LINKER_REMNANT(func_00161760);

// Closes any open tag and starts a REGLIST-format GIF tag with registerCount registers (registers is
// its register descriptor word); the entry count is reset.
void BeginGifRegListTag(PacketWriter* self, u32 registerCount, u64 registers)
{
    self->Close(0);
    u64* tag = self->curDwords;
    self->curDwords = tag + 2;
    tag[1] = registers;
    tag[0] = ((u64)registerCount << GIF_TAG_NREG_SHIFT) | ((u64)GIF_FLG_REGLIST << GIF_TAG_FLG_SHIFT);
    self->registerCount = registerCount;
    self->last = tag;
    self->entryCount = 0;
}

// Appends one 64-bit REGLIST entry: low in the low word and the float's bits in the high word
// (an RGBAQ entry: the color, then q).
void AddGifRegListFloat(PacketWriter* self, s32 low, f32 value)
{
    CountGifEntry(self, GIF_ENTRY_REGLIST, GIF_REG_RGBAQ);
    s32 bits = *(s32*)&value;
    u64 hi = (u64)(s64)bits << 32;
    u64 lo = (u64)(u32)low;
    u64* entry = (u64*)self->cur;
    self->cur = (u8*)(entry + 1);
    *entry = lo | hi;
}

LINKER_REMNANT(func_00161858);

// Appends one UV entry in a REGLIST tag, packed into one 64-bit word (u in the low half, v from
// bit 16).
void AddGifUvRegListEntry(PacketWriter* self, s32 u, s32 v)
{
    CountGifEntry(self, GIF_ENTRY_REGLIST, GIF_REG_UV);
    u64 packed = (u64)u | (u64)(v << 16);
    u64* entry = self->curDwords;
    self->curDwords = entry + 1;
    *entry = packed;
}

// Appends one XYZF2 entry in a REGLIST tag, packed into a single 64-bit word (x, y, a 24-bit z,
// then fog in the top byte).
void AddGifXyzfRegListEntry(PacketWriter* self, s32 x, s32 y, u32 z, u32 fog)
{
    CountGifEntry(self, GIF_ENTRY_REGLIST, GIF_REG_XYZF2);
    u64 xy = (u64)x | (u64)(y << 16);
    u64 depth = z & 0xFFFFFF;
    u64* entry = self->curDwords;
    self->curDwords = entry + 1;
    *entry = (xy | (depth << 32)) | ((u64)fog << 56);
}

LINKER_REMNANT(func_00161950);

// Closes any open tag and writes an IMAGE-format GIF tag for count quadwords.
void AddGifImageTag(PacketWriter* self, s32 count)
{
    self->Close(0);
    u64* tag = self->curDwords;
    self->curDwords = tag + 2;
    tag[0] = (u64)count | ((u64)GIF_FLG_IMAGE << GIF_TAG_FLG_SHIFT);
    tag[1] = 0;
}

// Clears a vertex batch, sets its defaults (alpha scale 1.0, no light selection, a copy of the camera's
// fog terms) and resets it with ResetVertexBatch.
u8* InitVertexBatch(VertexBatch* batch)
{
    // An empty count-down over the batch's 0x94 vertex records [inference: what is left of a
    // constructor loop over them].
    for (s32 i = 0x93; i != -1; i--) {
    }
    FillMemory(&batch->x, 0, 0x28);
    FillMemory(batch, 0, 0xB0);
    Camera* camera = g_camera;
    batch->cullBackfaces = 1;
    batch->alphaScale = 1.0f;
    batch->fogTerms = *(FogTermBytes*)camera->fogTerms;
    batch->flaggedLightCount = 0;
    batch->lightCount = 0;
    batch->lightingMode = -1;
    batch->worldValue = 1.0f;
    ResetVertexBatch(batch);
    return (u8*)batch;
}

// Frees the batch's memory when bit 0 of flag is set.
void DestroyVertexBatch(VertexBatch* self, s32 flag)
{
    if (flag & 1) {
        FreeObjectMemory(self);
    }
}

// Flushes the batch, then sets its transform from a position and rotation and stores the
// transform's rigid inverse.
void SetVertexBatchTransform(VertexBatch* batch, void* pos, void* rot)
{
    FlushVertexBatch(batch);
    BuildMatrixFromRotationAndTranslation((const Vec4*)pos, (const Mat3*)rot, (Mat4A*)batch);
    InvertRigidTransform(pos, rot, (Quad16*)batch->rigidInverse);
}

// Chooses the lights for a vertex batch around a sphere (center, radius) with
// CollectLightsForSphere (up to 16 lights, mask 1), or clears the selection when the batch's mode
// is not 0 (unlit). The caller, trail_ribbon.cpp's builder, sets the center and radius.
void SelectVertexBatchLights(VertexBatch* batch, void* center, f32 radius)
{
    if (*batch->mode != 0) {
        batch->lightCount = 0;
        batch->lightingMode = -1;
        batch->flaggedLightCount = 0;
    } else {
        batch->strongestLight = CollectLightsForSphere(g_currentWorld, (const Vec4*)center, radius, 1, 0x10,
                                                       &batch->flaggedLightCount, &batch->lightCount, batch->lights);
        batch->lightingMode = 4;
    }
}

// The bytes of the vertex area ResetVertexBatch clears: all but the area's last 8 bytes.
#define VERTEX_BATCH_CLEARED_BYTES 0x1720

// Clears the batch's mode, vertex count and vertex area.
void ResetVertexBatch(VertexBatch* batch)
{
    batch->mode = 0;
    batch->vertexCount = 0;
    FillMemory(batch->vertices, 0, VERTEX_BATCH_CLEARED_BYTES);
}

// Flushes the batch, sets its mode pointer to value and resets the vertex color to opaque
// white.
void SetVertexBatchMode(VertexBatch* batch, u8* value)
{
    FlushVertexBatch(batch);
    batch->mode = value;
    u32 white = 0xFFFFFFFF;
    SetVertexColor(batch, &white);
}

// Where the vertex packets unpack into VU memory (quadword addresses): the header, and the first
// vertex array after it.
#define VERTEX_PACKET_HEADER_ADDR 0xB
#define VERTEX_PACKET_ARRAYS_ADDR 0x24

// Turns an unlit vertex batch into a VIF unpack packet in the VIF writer: the unpack header, then
// each vertex's position, color and texture coordinates, with the batch's GIF tags copied in.
void BuildUnlitVertexPacket(VertexBatch* batch)
{
    UnlitVertexBatch* self = (UnlitVertexBatch*)batch;
    UnlitUnpackHeader* header;
    f32* texCoords;
    VifPoint* points;
    u8* colors;
    s32 copySize;
    CopiedGifTags* tags;
    s32 address;
    s32 i;
    s32 frameIndex;
    UnlitVertex* vertex;

    // The header: three arrays per vertex and where the frame data starts.
    address = VERTEX_PACKET_ARRAYS_ADDR;
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_16, 3, VERTEX_PACKET_HEADER_ADDR, 0, (u8**)&header);
    FillMemory(header, 0, sizeof(UnlitUnpackHeader));
    header->arrayCount = 3;
    header->arrayOffset = address;
    address = self->vertexCount * 3 + VERTEX_PACKET_ARRAYS_ADDR;
    header->frameDataOffset = address;
    WriteVifStcycl(&g_vifPacketWriter, 1, 3);
    // Texture coordinates and positions (w carries the vertex's flag), then the first microprogram.
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V3_32, self->vertexCount, header->arrayOffset, 0, (u8**)&texCoords);
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, self->vertexCount, header->arrayOffset + 2, 0, (u8**)&points);
    WriteVifStcycl(&g_vifPacketWriter, 1, 1);
    for (i = 0; i < self->vertexCount; i++) {
        vertex = &self->e[i];
        texCoords[0] = vertex->texU;
        texCoords[1] = vertex->texV;
        texCoords[2] = 1.0f;
        points->v = vertex->v;
        points->w = vertex->flag != 0 ? self->base + 32768.0f : self->base;
        texCoords += 3;
        points++;
    }
    WriteVifMscal(&g_vifPacketWriter, g_unlitBatchProgram);
    WriteVifStcycl(&g_vifPacketWriter, 1, 3);
    // Colors: the mesh's color times the vertex's, scaled so that 255 by 255 gives 128 (full).
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_8, self->vertexCount, header->arrayOffset + 1, 0, &colors);
    WriteVifStcycl(&g_vifPacketWriter, 1, 1);
    for (i = 0; i < self->vertexCount; i++) {
        s32 channel;
        vertex = &self->e[i];
        for (channel = 0; channel < 4; channel++) {
            colors[channel] = (self->mesh->col[channel] * vertex->rgba[channel] + 0x100) / 0x1FE;
        }
        colors += 4;
    }
    // The mesh's GIF tags of the current frame, closed with the vertex count, then the last
    // microprogram.
    for (frameIndex = 0; frameIndex < self->mesh->count; frameIndex++) {
        MeshFrameData* frameData = &self->mesh->ents[frameIndex];
        s32 frame;
        ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, frameData->n, address, &copySize, (u8**)&tags);
        frame = 0;
        if (self->mesh->sub != 0) {
            frame = self->mesh->sub->n;
        }
        CopyMemory(tags, frameData->data + ((frame * frameData->n) << 4), copySize);
        tags->w[0] |= GIF_TAG_EOP | self->vertexCount;
        tags->w[4] |= GIF_TAG_EOP;
        header->frameOffsets[frameIndex] = address;
        address += frameData->n;
    }
    WriteVifMscalf(&g_vifPacketWriter, g_unlitBatchFinishProgram);
}

// Turns a lit vertex batch into a VIF unpack packet in the VIF writer: reserves the unpack header,
// copies the batch's transform and tags, and writes each vertex's position, normal, color and
// texture coordinates in the layout the microprogram reads.
void BuildLitVertexPacket(VertexBatch* batch)
{
    LitVertexBatch* self = (LitVertexBatch*)batch;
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
    LitVertex* vertex;

    // The header: four arrays per vertex, the normals padded to a multiple of four, and where the
    // frame data starts.
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_16, 3, VERTEX_PACKET_HEADER_ADDR, 0, (u8**)&header);
    FillMemory((ByteSpan*)header, 0, sizeof(LitUnpackHeader));
    header->arrayCount = 4;
    header->arrayOffset = address;
    address += self->n * 4;
    header->arraysEnd = address;
    address += (((self->n + 3) & ~3) - self->n) * 4;
    header->lightAccumulators = address;
    address += self->n;
    WriteVifStcycl(&g_vifPacketWriter, 1, 4);
    // Positions, w carrying the vertex's flag.
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, self->n, header->arrayOffset + 3, 0, (u8**)&points);
    WriteVifStcycl(&g_vifPacketWriter, 1, 1);
    for (i = 0; i < self->n; i++) {
        vertex = &self->verts[i];
        points->v = vertex->pos;
        if (vertex->flag != 0)
            points->w = self->base + 32768.0f;
        else
            points->w = self->base + 28672.0f;
        points++;
    }
    WriteVifStcycl(&g_vifPacketWriter, 1, 4);
    // Normals four vertices at a time as matrix columns, and colors, for the first microprogram.
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, (self->n + 3) & ~3, header->arrayOffset, 0, (u8**)&normals);
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_8, self->n, header->arrayOffset + 1, 0, &colors);
    WriteVifStcycl(&g_vifPacketWriter, 1, 1);
    WriteVifMscal(&g_vifPacketWriter, g_litBatchProgram);
    for (i = 0; i < self->n; i += 4) {
        for (column = 0; column < 4; column++) {
            if (i + column < self->n) {
                normals->m[0][column] = self->verts[i + column].nx;
                normals->m[1][column] = self->verts[i + column].ny;
                normals->m[2][column] = self->verts[i + column].nz;
            } else {
                normals->m[0][column] = normals->m[1][column] = normals->m[2][column] = 0.0f;
            }
        }
        FillMemory((ByteSpan*)normals->m[3], 0, 0x10);
        normals++;
    }
    for (i = 0; i < self->n; i++) {
        vertex = &self->verts[i];
        for (s32 channel = 0; channel < 4; channel++)
            colors[channel] = (self->mesh->col[channel] * vertex->col[channel] + 0x100) / 0x1FE;
        colors += 4;
    }
    // The batch's textures by reference, in their own DMA tags.
    CloseDmaTag(&g_vifPacketWriter);
    for (s32 t = 0; t < self->texCount; t++)
        AddDmaRefTag(&g_vifPacketWriter, self->tex[t]->n, self->tex[t]->data);
    // Texture coordinates for the next microprogram.
    BeginDmaTag(&g_vifPacketWriter);
    WriteVifMscal(&g_vifPacketWriter, g_litBatchSecondProgram);
    WriteVifFlushE(&g_vifPacketWriter);
    WriteVifStcycl(&g_vifPacketWriter, 1, 4);
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V3_32, self->n, header->arrayOffset, 0, (u8**)&texCoords);
    WriteVifStcycl(&g_vifPacketWriter, 1, 1);
    WriteVifMscal(&g_vifPacketWriter, g_litBatchThirdProgram);
    for (i = 0; i < self->n; i++) {
        vertex = &self->verts[i];
        texCoords->x = vertex->u;
        texCoords->y = vertex->v;
        texCoords->z = 1.0f;
        texCoords++;
    }
    // The mesh's GIF tags of the current frame, closed with the vertex count, then the last
    // microprogram.
    s32 slot = 0;
    for (s32 t = 0; t < self->mesh->count; t++) {
        MeshFrameData* frameData = &self->mesh->ents[t];
        ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, frameData->n, address, &copySize, (u8**)&tags);
        MeshFrameCursor* cursor = self->mesh->sub;
        s32 frame = cursor ? cursor->n : 0;
        CopyMemory((ByteSpan*)tags, frameData->data + frame * frameData->n * 16, copySize);
        tags[0] |= GIF_TAG_EOP | self->n;
        tags[4] |= GIF_TAG_EOP;
        header->frameOffsets[slot] = address;
        slot++;
        address += frameData->n;
    }
    WriteVifMscalf(&g_vifPacketWriter, g_litBatchFinishProgram);
}

// What a vertex batch's mode byte (*VertexBatch::mode) picks: 0 is the lit packet, 1, 6, 7 and 8
// the unlit one; any other mode sends only the batch's own words.
#define VERTEX_BATCH_MODE_LIT 0

// The quadwords at the start of the batch that FlushVertexBatch sends to VU memory first.
#define VERTEX_BATCH_HEADER_QUADS 11

// Sends the vertex batch: nothing without a mode, a batch of fewer than 3 vertices is just reset,
// otherwise it flips the VIF base offset, copies the batch's own words into the packet behind an
// unpack header and adds the vertices by the mode's packet kind; then the batch is reset.
void FlushVertexBatch(VertexBatch* batch)
{
    if (batch->mode == 0) {
        return;
    }
    // Fewer than three vertices make no triangle: drop them.
    if (batch->vertexCount < 3) {
        ResetVertexBatch(batch);
        return;
    }
    {
        // Send the batch's own words to VU memory, then the vertices by the mode's packet kind.
        FlipVifBaseOffset();
        PacketWriter* writer = &g_vifPacketWriter;
        s32 size = WriteVifUnpackHeader(writer, VIF_UNPACK_V4_32, VERTEX_BATCH_HEADER_QUADS, 0);
        WordCopy::Words((s32*)writer->cur, (s32*)batch, size >> 2);
        writer->cur += size;
        WriteVifMscal(&g_vifPacketWriter, g_flushBatchProgram);
        switch (*batch->mode) {
        case 1:
        case 6:
        case 7:
        case 8:
            BuildUnlitVertexPacket(batch);
            break;
        case VERTEX_BATCH_MODE_LIT:
            BuildLitVertexPacket(batch);
            break;
        }
    }
    ResetVertexBatch(batch);
}

// Sets the position of the vertex the batch builds next.
void SetVertexPosition(VertexBatch* batch, Vec3* position)
{
    batch->x = position->x;
    batch->y = position->y;
    batch->z = position->z;
}

LINKER_REMNANT(func_001626A0);

// Copies a packed 32-bit color into the batch as the color of the vertices that follow.
void SetVertexColor(VertexBatch* batch, void* color)
{
    batch->color = *(U32P*)color;
}

// Sets the texture coordinates of the vertex the batch builds next.
void SetVertexTexCoord(VertexBatch* batch, U64P* texCoord)
{
    batch->texCoord.v = texCoord->v;
}

// The vertices a batch holds before AddVertex flushes it: fewer for the lit packet, whose
// vertices take more VU memory.
#define VERTEX_BATCH_MAX_LIT 0x50
#define VERTEX_BATCH_MAX_UNLIT 0x94

// Adds the vertex being built (its last word set to flag) to the batch; when the batch is full it
// flushes it and keeps the last two vertices as the start of the next strip.
void AddVertex(VertexBatch* batch, s32 flag)
{
    AppendVertexBatch* self = (AppendVertexBatch*)batch;
    s32 count;
    s64 max;

    self->cur.value = flag;
    count = self->count;
    max = (*self->mode == VERTEX_BATCH_MODE_LIT) ? VERTEX_BATCH_MAX_LIT : VERTEX_BATCH_MAX_UNLIT;
    self->recs[count] = self->cur;
    count++;
    self->count = count;
    if (count == max) {
        BatchVertexWords lastTwo[2];
        u8* mode = self->mode;
        CopyMemory(lastTwo, &self->recs[self->count - 2], sizeof(lastTwo));
        FlushVertexBatch(batch);
        SetVertexBatchMode(batch, mode);
        CopyMemory(self->recs, lastTwo, sizeof(lastTwo));
        self->count = 2;
    }
}

// Allocates an array of capacity pointers and fills it with the animators of the owner's parts
// that have one, in order.
void CollectNonNullRefs(RefOwner* owner)
{
    owner->refs = (CursorAnimator**)AllocateFrontMemory(owner->capacity * sizeof(void*));
    s32 found = 0;
    for (s32 i = 0; i < owner->count; i++) {
        CursorAnimator* animator = owner->parts[i].animator;
        if (animator != 0)
            owner->refs[found++] = animator;
    }
}
