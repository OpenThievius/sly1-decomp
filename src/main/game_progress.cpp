// SPDX-License-Identifier: CC0-1.0
// The file from 0x15F678 to 0x162890 (its .rodata from 0x24A2D0, its .data from 0x2623C0): the
// level names, the game progress pointers and the code around them, the GIF packet writer with
// its GCC vtable D_0024A6F8, and the vertex batch. Its .rodata ends with that vtable at 0x24A710:
// GCC 2.95 writes a file's vtables after all of its functions' literals and jump tables, so the
// FLT_MAX after it starts the next file (placed_object_model.cpp, which says why its start in
// the code is a choice). One file between two edges otherwise; it could be several. Its name is
// ours, after its largest family, the game progress (the level entries, the completion and the
// saved counts); the object groups, the GIF packet writer and the vertex batch share it.
#include "common.h"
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
#include "mesh_face03.h"
#include "functions/anim_record.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/flagged_object.h"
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
struct NodeAttachment;
struct NodeOwner;
struct Oscillator;


// Types other files define, named by the parameters of their functions declared here.
struct AnimationPlayer;
struct PauseMenu;


void RegroupQueuedObjects(World* self);
void UpdateGroupsNearCamera(World* self);


void DissolveObjectLinkList(World* self, PlacedObject* owner);

struct VisitClass { u8 pad0[8]; s32 flags; u8 pad1[0x54]; void (*visit)(void* self, void* arg); };
struct VisitNode { VisitClass* cls; u8 pad0[0x18]; VisitNode* next; u8 pad1[0x14]; VisitNode* child; };



void SpliceListToEnd(ObjectList* dst, ObjectList* src);


void MergeObjectLinkLists(World* ctx, PlacedObject* self, PlacedObject* other);


void MergeObjectGroupMembers(World* self, FoundList* group);

struct CountedArray
{
    s32 count;
};

void RemoveValueFromArray(CountedArray* list, void** arr, void* value);



void MergeObjectGroupMembers(World* self, FoundList* group);

extern u8 g_zeroVector[];

struct PlayingSound;
void StartSoundEffect(s32 id, PlayingSound** out, BaseObject* p2, Vec4* p3,
                   f32 fa, f32 fb, f32 fc, f32 fd, f32 fe, f32* p4, U64P* p5);

void* AllocateFrontMemory(s32 size);
void RegisterObjectGroup(World* self, FoundList* group);


struct LinkListWalk {
    ObjectList* list;
    u8* link;
    s32 offset;
    LinkListWalk* prev;
};


void RemoveFromList(ObjectList* list, void* item);
void QueueObjectForRegroup(World* owner, PlacedObject* obj);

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



struct RefCounted
{
    u8 pad[4];
    s32 refs;
};





s32 ComputeCompletedGoals(void);

extern s32 g_previousEpisodeIndex;
extern u8 g_flagTable[];

void ResetLivesAndCharms(void);
struct FlagTable;
void ResetGameSession(void);


void* AllocateFrontMemory(s32 size);

#include "placed_model_parts.h"





struct Counter
{
    u8 pad[4];
    s32 count;
};


extern World* g_currentWorld;

void FreeObjectMemory(void* self);

void FlushVertexBatch(VertexBatch* batch);

struct ColoredVertexBatch {
    u8 pad0[0xF8];
    u8* mode;
};

void FlushVertexBatch(VertexBatch* batch);
void SetVertexColor(VertexBatch* batch, void* src);



extern u8 g_assistController[];
extern U32P D_00269984;
extern s32 g_buttonCodeFlags;
extern s32 g_previousEpisodeIndex;

void ResetGameProgress(void* self);
void ClearTwoWords(void* self);
void ClearAssistController(void* self);
void ResetLivesAndCharms(void);






struct ClearedRecord { u8 pad0[4]; s32 f4; s32 f8; s32 fC; s32 f10; s32 f14; s32 f18; };

void BeginGifTag(void* self, s32 a, s32 b, u64 c);



void ResetGameSessionAndFade();

typedef void* (*MemoryFillFn)(void*,s32,s32);



struct KeyedPointSet { u8 pad0[4]; s32 count; u8* base; };
struct KeyedEdge { s16 k0; s16 k1; u8 pad[4]; KeyedEdge* next; };
struct EdgeHolder { u8 pad0[0x14]; KeyedEdge* head; };
struct ContactHit { EdgeHolder* holder; u8 pad[8]; };

void PushBackMemoryMark(void);
u8* AllocateBackMemory(s32 size);
void PopBackMemoryMark(void);
struct PlaneTreeNode;
struct PlaneTreeOutput;

extern u8 g_flushBatchProgram[];
extern u8 g_stripMeshMode1Program[];

void WriteVifMscal(PacketWriter* s, void* program);

extern u8 g_morphTargetMode0Program[];
extern u8 g_morphTargetMode1Program[];


extern u8 g_morphTargetMode0Program[];
extern u8 g_morphTargetMode1Program[];


extern u8 g_flushBatchProgram[];
extern u8 g_stripMeshMode1Program[];



// the key keeps the file's comparison (IdentityKey has no method of its own: the forms differ per file)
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

struct PlayerListWalk;

struct AnimationPlayerList {
    void* head;
    s32 pad4;
    s32 next_off;
};

struct PlayerListWalk {
    void* list;
    void* cursor;
    s32 next_off;
    PlayerListWalk* prev;
    PlayerListWalk(AnimationPlayerList* l)
    {
        list = l;
        cursor = l;
        next_off = l->next_off;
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

extern SessionKey g_titleLevelKey;
extern s32 g_screenFadeMode;

void ClearTwoWords(void* p);
void StartLevelFade(IdentityKey* obj, s32 value, s32 count);
struct ElementStack;
void SetElementStackState(ElementStack* self, s32 state);

extern u8 g_flushBatchProgram[];
extern u8 g_stripMeshMode1Program[];


extern u8 g_morphTargetMode0Program[];
extern u8 g_morphTargetMode1Program[];



extern u8 g_flagTable[];


extern u8 g_assistController[];
extern u8 g_flagTable[];
extern u8 g_pauseMenuElement[];

struct AssistController;
void StartScreenFade(ScreenFade* dst, FadeRequest* args, s32 count);
void SetPauseMenuLayerPage(PauseMenu* self, s32 idx, s32 value);
void RaiseAssistForFailure(AssistController* self, f32 amount);




extern u8 g_hideoutLevelKey[];

void StartLevelFade(IdentityKey* obj, s32 value, s32 count);


void ResetGameSession(void);
void StartLevelFade(IdentityKey* obj, s32 value, s32 count);

// An entry of a table of functions defined at the end of this file.
typedef void (*Fn_Table)();
extern const Fn_Table g_gifPacketMethods[];
PacketWriter* InitPacketBuffer(PacketWriter* a);

void UnlockGoalRewards(s32 mode);

// EXACT: self->block store ahead of self->f20 store.


// Built at startup: the compiler's initialiser and constructor for this file are func_00167D20
// and func_00167D48 (config/us/generated.tsv).


// The file's .data, in retail's order. It begins with the game progress pointers
// (game_progress.h), which this file's functions read and render_frame.cpp's do not.
GameProgress* g_saveData = &g_saveDataBlock;
EpisodeRecord* g_currentEpisode = D_0027C230;
LevelRecord* g_currentLevel = D_0027C230[0].levels;
s32 g_previousEpisodeIndex = -1;
char g_missingLevelName[8] = "<none>";
u8 D_002623D8[4] = { 0 };
s32 g_timerRateExponent = 0;
extern u8 g_morphTargetBlendProgram[];
extern u8 g_morphTargetTailProgram[];
extern u8 g_morphTargetEndProgram[];

void ReserveVifUnpack(PacketWriter* s, s32 a, s32 size, s32 d, s32* outSize, u8** outCursor);
extern "C" void* FillMemory(void* p, s32 value, s32 size);
void AllocateTempPacketBuffer(PacketWriter* buffer, u32 count);
void BeginGifTag(PacketWriter* f, s32 a, s32 b, u64 c);
void AddGifRegisterWrite(PacketWriter* f, s32 a, u64 b);
void CloseGifTag(PacketWriter* f, s32 n);
void CopyWordsToWriter(PacketWriter* s, s32 a1, s32 size, u32* src, s32 a4);
void RewindPacketBuffer(PacketWriter* f);
void AddGifXyzfEntry(PacketWriter* f, s32 a1, s32 a2, s32 a3, s32 a4);
void WriteVifStrow(PacketWriter* s, u32* src);
void WriteVifStmask(PacketWriter* s, s32 value);
void WriteVifFlushE(PacketWriter* s);



struct PercentClampS32 {
    static s32 Of(s32 v, s32 lo, s32 hi)
    {
        if (v < lo) return lo;
        if (v > hi) return hi;
        return v;
    }
};

// Tables of functions this file's code reads: a class's methods, or a dispatch table by kind.

struct FlushedVertexBatch { u8 pad0[0xF8]; u8* mode; u8 pad1[0x28]; s32 vertexCount; };

extern PacketWriter g_vifPacketWriter;
extern u8 g_flushBatchProgram[];

s32 WriteVifUnpackHeader(PacketWriter* s, s32 a, s32 b, s32 c);
void ResetVertexBatch(VertexBatch* batch);
void BuildUnlitVertexPacket(VertexBatch* batch);
void BuildLitVertexPacket(VertexBatch* batch);



struct AppendVertexBatch {
    u8 pad0[0xF8];
    u8* pF8;
    BatchVertexWords cur;
    s32 count;
    BatchVertexWords recs[1];
};

void CopyMemory(void* dst, void* src, u32 size);
void FlushVertexBatch(VertexBatch* batch);
void SetVertexBatchMode(VertexBatch* batch, u8* value);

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


extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern u8 g_unlitBatchProgram[];
extern u8 g_unlitBatchFinishProgram[];
void CopyMemory(void* dst, void* src, u32 size);

// A run of bytes, for the fill and copy calls.

struct LitUnpackHeader { u16 arrayOffset; u16 f2; u8 pad4[4]; u16 frameOffsets[3]; u16 fE; u16 arrayCount; u8 pad12[6]; };
struct LitVertex
{
    Vec3 pos;
    f32 nx, ny, nz;
    u8 col[4];
    f32 u, v;
    s32 flag;
};
// The mesh the two vertex-packet builders draw (the layout of StripMesh): its colour, its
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

extern u8 g_litBatchProgram[];
extern u8 g_litBatchSecondProgram[];
extern u8 g_litBatchThirdProgram[];
extern u8 g_litBatchFinishProgram[];

void ReserveVifUnpack(PacketWriter* s, s32 a, s32 size, s32 d, s32* outSize, u8** outCursor);
extern "C" void* FillMemory(void* p, s32 value, s32 size);
void WriteVifMscalf(PacketWriter* s, void* program);
void WriteVifFlushE(PacketWriter* s);
void CloseDmaTag(PacketWriter* s);
void AddDmaRefTag(PacketWriter* self, s32 lo, void* hi);
void BeginDmaTag(PacketWriter* s);
void CopyMemory(void* dst, void* src, u32 size);


// A vertex's indices into the position, normal and uv arrays, and its flags.

// A weight's two index lists: the positions it moves, then the normals.

extern u8 g_unlitBatchFinishProgram[];
extern u8 g_unlitBatchProgram[];
extern u8 g_unlitKind4BatchFinishProgram[];
extern u8 g_unlitKind4BatchProgram[];
extern u8 g_nodeLinkProgram[];
extern u8 g_skinWeightProgram[];
extern u8 g_positionDeltaProgram[];
extern u8 g_extraStreamFirstProgram[];
extern u8 g_unlitExtraStreamSecondProgram[];

void BeginDmaTag(PacketWriter* pkt);
void CloseDmaTag(PacketWriter* pkt);
void AddDmaReturnTag(PacketWriter* pkt);
void ReserveVifUnpack(PacketWriter* s, s32 a, s32 size, s32 d, s32* outSize, u8** outCursor);
extern "C" void* FillMemory(void* p, s32 value, s32 size);
void WriteVifStcycl(PacketWriter* b, u32 x, u32 y);
void WriteVifStrow(PacketWriter* s, u32* src);
void WriteVifStmask(PacketWriter* s, s32 value);
void WriteVifFlushE(PacketWriter* s);
void CopyWordsToWriter(PacketWriter* s, s32 a1, s32 size, u32* src, s32 a4);
void* AllocateZeroedFrontMemory(s32 bytes);

void WriteVifBaseOffset(PacketWriter* s, u32 a, u32 b);




// Four quadwords: a matrix as the attachment code copies it.




struct TargetFrames { Quad16 a; u8 pad0[0x30]; Quad16 b; u8 pad1[0x30]; QuadMatrix m; };








extern u8 g_litBatchFinishProgram[];
extern u8 g_litBatchSecondFinishProgram[];


void* InitPacketWriter(PacketWriter* self);
void AllocateQuadwordBuffer(PacketWriter* buffer, u32 count, u32 kind);
void WriteVifStcycl(PacketWriter* b, u32 x, u32 y);
void ReserveVifUnpack(PacketWriter* s, s32 a, s32 size, s32 d, s32* outSize, u8** outCursor);
void DetachPacketBuffer(PacketWriter* self, u32* outCount, u8** outBegin);


void CopyMemory(void* dst, void* src, u32 size);
void* AllocateZeroedFrontMemory(s32 n);
void* CopyToFrontMemory(s32 size, void* src);
void CollectNonNullRefs(AttachmentCopy* o);

// Index written (i << 4) * 9: a plain &items[i] gives a mult that loop.c does not strength-reduce (no s4 offset giv).

QuadMatrix MultiplyMatrices(QuadMatrix a, void* q);

// The lit strip builder's packets: 0x24-byte slots, written two apart.



extern u8 g_litBatchProgram[];
extern u8 g_litBatchThirdProgram[];
extern u8 g_skinWeightProgram[];
extern u8 g_litSkinWeightProgram[];
extern u8 g_positionDeltaProgram[];
extern u8 g_normalDeltaProgram[];
extern u8 g_normalDeltaFinishProgram[];
extern u8 g_nodeLinkProgram[];
extern u8 g_extraStreamFirstProgram[];
extern u8 g_litExtraStreamSecondProgram[];

void BeginDmaTag(PacketWriter* self);
void CloseDmaTag(PacketWriter* self);
void AddDmaReturnTag(PacketWriter* self);
void ReserveVifUnpack(PacketWriter* s, s32 a, s32 size, s32 d, s32* outSize, u8** outCursor);
extern "C" void* FillMemory(void* p, s32 value, s32 size);
void WriteVifStcycl(PacketWriter* b, u32 x, u32 y);
void WriteVifStrow(PacketWriter* b, u32* src);
void WriteVifStmask(PacketWriter* self, s32 value);
void WriteVifFlushE(PacketWriter* b);
void CopyWordsToWriter(PacketWriter* s, s32 a1, s32 size, u32* src, s32 a4);
void* AllocateZeroedFrontMemory(s32 bytes);

void QueueObjectForRegroup(World* owner, PlacedObject* obj);
void MergeObjectLinkLists(World* ctx, PlacedObject* self, PlacedObject* other);
void DissolveObjectLinkList(World* self, PlacedObject* owner);
void MergeObjectGroupMembers(World* self, FoundList* group);
void RegisterObjectGroup(World* self, FoundList* group);
void RemoveValueFromArray(CountedArray* list, void** arr, void* value);
void UnregisterObjectGroup(World* self, FoundList* s);
void RegroupQueuedObjects(World* self);
void VisitObjectTree(VisitNode* self, void* arg);
s32 GetPlacedObjectFrozen(PlacedObject* self, s32* out);
void SetPlacedObjectFrozen(PlacedObject* self, s32 flag);
void UpdateWorldObjectLists(World* self);
void AddLookupId(IdLookupObject* obj, s32 value);
void RunResetGameSession();
LevelInfo* FindLevelInfoByKey(LevelInfo* key);
void* FindLevelInfo(s32 key);
void* GetLevelName(s32 id);
void* LookupLevelInfo(s32 id);
s32 GetLevelIdByKey(LevelInfo* key);
s32 GetLevelFlags(s32 id);
void CountEpisodeLevelFlags(s32 key, s32* a1, s32* a2, s32* a3);
s32 ComputeCompletedGoals(void);
void UnlockEpisodeMovie(s32 n);
void MarkBossBeaten(s32 n);
void UnlockGoalRewards(s32 mode);
void FadeOutToGoalMovie(s32 kind);
void ResetGameProgress(GameProgress* self);
s32 ChecksumGameProgress(GameProgress* s);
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
void* GetIndexedTargetSlot(void* self, s32 index);
void ClearTwoWords(void* p);
void ResetCounter(Counter* c);
s32 IncrementCounter(Counter* c);
void ReleaseCounterRef(RefCounted* self);
s32 GetUsableVaultRewards();
void GetEpisodeBlueprintsReward(u32* out);
s32 GetMaxLuckyCharms(void);
void LoseLife(void);
void ClearRecordBody(ClearedRecord* self);
s32 CollectEntriesForKey(KeyedPointSet* dst, KeyedPointSet* src, s32 key, s32 maxOut, KeyedEdge** out);
PacketWriter* InitGifPacket(PacketWriter* self);
void EndGifPacket(PacketWriter* self);
void CloseGifTag(PacketWriter* f, s32 n);
void CountGifEntry(PacketWriter* obj, s32 unused1, s32 unused2);
void ReserveGifPackedData(PacketWriter* self, u64 prim, s32 nloop, s32 nreg, u64 data, u8** out);
void BeginGifTag(PacketWriter* self, s32 a1, s32 a2, u64 a3);
void AddGifRgbaEntry(PacketWriter* self, u32 value);
void AddGifUvEntry(PacketWriter* self,s32 a,s32 b);
void AddGifStEntry(PacketWriter* self,f32 a,f32 b,f32 c);
void AddGifXyzEntry(PacketWriter* self, s32 a1, s32 a2, u64 a3);
void AddGifXyzfEntry(PacketWriter* self, u32 a1, u32 a2, u32 a3, u32 a4);
void AddGifXyzfNoDrawEntry(PacketWriter* self, u32 a1, u32 a2, u32 a3, u32 a4);
void AddGifRegisterWrite(PacketWriter* self, u64 a1, u64 a2);
void BeginGifRegListTag(PacketWriter* self, u32 a1, u64 a2);
void AddGifRegListFloat(PacketWriter* self, s32 tag, f32 value);
void AddGifUvRegListEntry(PacketWriter* self, s32 a1, s32 a2);
void AddGifXyzfRegListEntry(PacketWriter* self, s32 a1, s32 a2, u32 a3, u32 a4);
void DestroyVertexBatch(VertexBatch* self, s32 flag);
void SetVertexBatchTransform(VertexBatch* batch, void* a1, void* a2);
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
void BuildMorphTargetPacket(MeshBuildState* self, s32 mode, MorphTargetHeader* hdr, s32 n, Vec3* vecs, s32 extra,
                   void* extraData, WeightIndices* ents, Vec3* verts, void* data, PacketWriter* pkt);
void BuildStripMeshPacket(MeshBuildState* self, StripMeshOwner* obj, s32 mode, StripHeader* hdr, StripMesh* mesh,
                   Vec3* vecs, s32 unused6, u8 (*tints)[4], MeshUv* uvs, s32 n, VertexRefs* recs,
                   WeightIndices* ents, Vec3* verts, s32 unused13, f32* weights, PacketWriter* pkt,
                   s32** outs);
void BuildLitStripMeshPacket(MeshBuildState* self, StripMeshOwner* obj, s32 unused2, s32 mode, StripHeader* hdr,
                   StripMesh* mesh, Vec3* vecs, Vec3* nrms, u8 (*tints)[4], MeshUv* uvs,
                   s32 n, VertexRefs* recs, WeightIndices* ents, Vec3* verts, Vec3* vnrms,
                   f32* weights, PacketSlot* pkt, s32** outs);

// The 46 level names of g_levelInfos (level_info.h), which this file's functions walk, which begin the file's .rodata, before its functions' own literals.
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

// Adds the object to the world's regroup queue, once: bit 0x80 of its high flags marks it as
// queued (cleared by RegroupQueuedObjects).
void QueueObjectForRegroup(World* owner, PlacedObject* obj)
{
    u64 flags = obj->flags;
    u64 bit = (u64)0x8000 << 24;
    if (!(flags & bit))
    {
        obj->flags = flags | bit;
        s32 n = owner->regroupCount;
        owner->regroupObjects[n] = obj;
        owner->regroupCount = n + 1;
    }
}

// Joins other's link list onto the end of self's, pointing every member of other at self as its
// owner; nothing happens if they are the same object.
void MergeObjectLinkLists(World* ctx, PlacedObject* self, PlacedObject* other)
{
    ListFrame frame;
    if (self != other) {
        PlacedObject* e = (PlacedObject*)other->list60.head;
        if (e != 0) {
            e->linkListOwner = self;
            for (e = (PlacedObject*)e->link58.next; e != 0; e = (PlacedObject*)e->link58.next) {
                e->linkListOwner = self;
            }
        }
        SpliceListToEnd((ObjectList*)&self->list60.head, (ObjectList*)&other->list60.head);
    }
}

// Breaks the link list owned by owner apart: every other member gets a list of its own again,
// and every member (the owner included) is queued for regrouping.
void DissolveObjectLinkList(World* self, PlacedObject* owner)
{
    LinkListWalk it;
    PlacedObject* node;
    BeginLinkListWalk::Of(&it, &owner->list60);
    while ((node = NextInLinkList::Of(&it)) != 0) {
        if (node != owner) {
            RemoveFromList(&owner->list60, node);
            node->linkListOwner = node;
            node->list60.tail = node;
            node->list60.head = node;
        }
        QueueObjectForRegroup(self, node);
    }
    g_activeListFrames = (ListFrame*)it.prev;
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
// the members' link lists.
void RegisterObjectGroup(World* self, FoundList* group)
{
    if (group->count >= 2) {
        for (s32 i = 0; i < group->count; i++) {
            PlacedObject* item = group->objects[i];
            u32 n = item->count6C;
            if (n < 4) {
                item->items70[n] = group;
                item->count6C = n + 1;
            }
        }
        MergeObjectGroupMembers(self, group);
    }
}

// Removes the last entry equal to value from the pointer array, moving the later ones down and
// decrementing the array's count; does nothing if it is not there.
void RemoveValueFromArray(CountedArray* list, void** arr, void* value)
{
    s32 i = list->count;
    void** p = (void**)(i * sizeof(void*) + (uptr)arr);
    i--;
    for (;;)
    {
        if (i < 0)
        {
            return;
        }
        p--;
        if (*p == value)
        {
            break;
        }
        i--;
    }
    (void)MoveMemory(arr, arr + 1, (list->count - i) * sizeof(void*) - sizeof(void*));
    list->count--;
}

// Takes a group of two or more objects out of each member's group list and then dissolves the
// link list of the first member that has one.
void UnregisterObjectGroup(World* self, FoundList* s)
{
    s32 i;
    PlacedObject* obj;
    if (s->count >= 2) {
        for (i = 0; i < s->count; i++) {
            obj = s->objects[i];
            RemoveValueFromArray((CountedArray*)&obj->count6C, (void**)obj->items70, s);
        }
        for (i = 0; i < s->count; i++) {
            obj = s->objects[i];
            if (obj->linkListOwner != 0) {
                DissolveObjectLinkList(self, obj->linkListOwner);
                break;
            }
        }
    }
}

// Drains the world's regroup queue (QueueObjectForRegroup): clears each queued object's bit
// 0x80 and, for an object that heads its own list, re-merges the link lists of the groups it
// belongs to.
void RegroupQueuedObjects(World* self)
{
    s32 i = self->regroupCount;
    i--;
    if (i >= 0) {
        u64 mask = ((u64)~0x80 << 32) | 0xFFFFFFFF;
        do {
            PlacedObject* obj = self->regroupObjects[i];
            obj->flags &= mask;
            if (obj->linkListOwner == obj) {
                s32 j = obj->count6C;
                j--;
                for (; j >= 0; j--) {
                    MergeObjectGroupMembers(self, obj->items70[j]);
                }
            }
            i--;
        } while (i >= 0);
    }
    self->regroupCount = 0;
}

// Calls the class's visit method on a node, then recurses into each child whose class has flag
// 1.
void VisitObjectTree(VisitNode* self, void* arg)
{
    ListFrame frame;
    if (self->cls->visit != 0)
        self->cls->visit(self, arg);
    VisitNode* node = self->child;
    if (node != 0)
    {
        do
        {
            if (node->cls->flags & 1)
                VisitObjectTree(node, arg);
            node = node->next;
        } while (node != 0);
    }
}

s32 GetPlacedObjectFrozen(PlacedObject* self, s32* out)
{
    s32 bit = (s32)(self->flags >> 38) & 1;
    *out = bit;
    return bit;
}

// Freezes (flag non-zero) or unfreezes a placed object: freezing saves its velocity and spin, stops
// its sound, zeroes both and sets flag bit 38; unfreezing clears the bit and restores them.
void SetPlacedObjectFrozen(PlacedObject* self, s32 flag)
{
    if (flag != 0) {
        self->vA0 = self->v150;
        self->vB0 = self->v160;
        self->f29C = 0;
        if (self->soundRecord != 0) {
            StopSoundRecord((PlayingSound*)self->soundRecord->sound, 0);
        }
        self->desc02()->m20(self, (Vec4*)g_zeroVector);
        self->desc02()->m21(self, (Vec4*)g_zeroVector);
        self->flags |= (u64)1 << 38;
    } else {
        self->flags &= ~((u64)1 << 38);
        self->desc02()->m20(self, &self->vA0);
        self->desc02()->m21(self, &self->vB0);
        SoundRecord* c = self->soundRecord;
        if (c != 0) {
            StartSoundEffect(c->soundId, (PlayingSound**)&c->sound, (BaseObject*)self, 0, c->outerRange, c->innerRange, c->baseVolume, c->pitch, c->startParam, (f32*)&c->b14, 0);
        }
    }
}

// Freezes or unfreezes a collider: freezing saves its two modes, sets both anchors to 3, zeroes
// two vectors, frees the touch nodes and freezes the object; unfreezing undoes that and
// restores the modes.
void SetColliderFrozen(Collider* self, s32 flag)
{
    if (flag != 0) {
        self->save90 = self->mode450;
        self->save94 = self->mode470;
        SetColliderAnchors(self, 3, 0, 3, 0);
        u128 zero = Vu0::Zero();
        Vu0::Q(self->v170) = zero;
        Vu0::Q(self->v180) = zero;
        FreeTouchNodes(self->world, self->touching);
        self->touching = 0;
        SetPlacedObjectFrozen(self, 1);
    } else {
        SetPlacedObjectFrozen(self, 0);
        SetColliderAnchors(self, self->save90, 0, self->save94, 0);
    }
}

extern u8* g_camera;
void AppendToList(ObjectList* self, void* item);
void RemoveFromList(ObjectList* list, void* item);

// Marks each group active (bit 37 of its members' flags) when a member's mode bits force it or the
// camera sees a member within its radius, and moves the members into or out of the world's lists.
void UpdateGroupsNearCamera(World* self)
{
    for (PlacedObject* g = (PlacedObject*)self->list54.head; g != 0; g = (PlacedObject*)g->link48.next) {
        if (g->linkListOwner != g) {
            continue;
        }
        PlacedObject* m = (PlacedObject*)g->list60.head;
        PlacedObject* first = m;
        s32 active;
        for (; m != 0; m = (PlacedObject*)m->link58.next) {
            Camera* cam = (Camera*)g_camera;
            s32 mode = (s32)(m->flags >> 40) & 3;
            if (mode == 1) {
                goto done;
            }
            if (mode == 2) {
                m = 0;
                goto done;
            }
            if ((m->visibilityMask & cam->areaMask) == cam->areaMask) {
                f32 r = m->fadeDistanceFar + m->boundRadius;
                u128 diff = Vu0::Sub(Vu0::Q(m->v140), Vu0::Q(cam->position));
                f32 d = Vu0::ToFloatMoved(Vu0::Dot(diff, diff));
                if (!(r * r < d)) {
                    goto done;
                }
            }
        }
    done:
        active = m != 0;
        m = first;
        if (m == 0) {
            continue;
        }
        u64 bit = (u64)active << 37;
        u64 mask = ~((u64)1 << 37);
        while (m != 0) {
            if (active != ((s32)(m->flags >> 37) & 1)) {
                if (active != 0) {
                    VisitObjectTree((VisitNode*)m, 0);
                    AppendToList((ObjectList*)&self->list60, m);
                    if (m->desc->flags & 2) {
                        AppendToList((ObjectList*)&self->list6C, m);
                    }
                } else {
                    VisitObjectTree((VisitNode*)m, (void*)1);
                    RemoveFromList((ObjectList*)&self->list60, m);
                    if (m->desc->flags & 2) {
                        RemoveFromList((ObjectList*)&self->list6C, m);
                    }
                }
                m->flags = (m->flags & mask) | bit;
            }
            m = (PlacedObject*)m->link58.next;
        }
    }
}

// Per-frame step: regroups the queued objects, then updates the groups near the camera.
void UpdateWorldObjectLists(World* self)
{
    RegroupQueuedObjects(self);
    UpdateGroupsNearCamera(self);
}

// Starts the object, looks up each of its ids under its parent (the first object found with
// that id) into a freshly allocated list, then registers that list as a group.
void ResolveLookupIds(IdLookupObject* self)
{
    StartObject(self);
    World* cur = self->world;
    FoundList* sub = &self->found;
    sub->items = (BaseObject**)AllocateFrontMemory(self->idCount * 4);
    for (s32 i = 0; i < self->idCount; i++) {
        BaseObject* r = FindFirstObjectByIdMode1(cur, self->ids[i], self->parent);
        if (r != 0) { s32 n = sub->count; sub->items[n] = r; sub->count = n + 1; }
    }
    RegisterObjectGroup(cur, &self->found);
}

void AddLookupId(IdLookupObject* obj, s32 value) { obj->ids[obj->idCount++] = value; }

// Resets the game session, then starts the session object fade (the fade that follows a reset).
void RunResetGameSession() { ResetGameSessionAndFade(); }

LINKER_REMNANT(func_00160090);

// The level whose world has this key (the key is the first member of a LevelInfo, so callers pass
// a world key cast to one), or 0.
LevelInfo* FindLevelInfoByKey(LevelInfo* worldKey)
{
    LevelInfo* level = (LevelInfo*)g_levelInfos;
    LevelInfo* end = (LevelInfo*)(g_levelInfos + 46);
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

// The level with the id ((episode << 8) | level), or 0.
void* FindLevelInfo(s32 id)
{
    LevelInfo* level = (LevelInfo*)g_levelInfos;
    const LevelInfo* end = g_levelInfos + 46;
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

// The name of the level with the id, or "<none>".
void* GetLevelName(s32 id)
{
    void* level = FindLevelInfo(id);
    if (level == 0) {
        return g_missingLevelName;
    }
    return (void*)((LevelInfo*)level)->name;
}

LINKER_REMNANT(func_00160178);

void* LookupLevelInfo(s32 id)
{
    return FindLevelInfo(id);
}

// The id of the level whose world has this key, or -1.
s32 GetLevelIdByKey(LevelInfo* worldKey)
{
    s32 id;
    LevelInfo* level = FindLevelInfoByKey(worldKey);
    id = -1;
    if (level != 0) id = level->id;
    return id;
}

LINKER_REMNANT(func_001601D0);

// What the level with the id has (LevelFlag bits: key, vault, sprint), or 0 when no level has it.
s32 GetLevelFlags(s32 id)
{
    LevelInfo* level = (LevelInfo*)FindLevelInfo(id);
    s32 flags = 0;
    if (level != 0) {
        flags = level->flags;
    }
    return flags;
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
    end = (LevelInfo*)(g_levelInfos + 46);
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
s32 ComputeCompletedGoals(void) {
    u32 goals = LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT;
    LevelInfo* level = (LevelInfo*)g_levelInfos;
    LevelInfo* end = (LevelInfo*)(g_levelInfos + 46);
    do {
        LevelRecord* record = GetLevelRecord(level->id);
        goals &= ~level->flags | record->bits;
        level++;
    } while (level < end);
    s32 notStory = ~LEVEL_FLAG_KEY;
    s32 n = 4;
    // Walks episodes[1..5].flags by address: a field access here changes retail's code.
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

    if (goal != LEVEL_FLAG_VAULT) { if (goal < 5) { if (goal == LEVEL_FLAG_KEY) { movie = MOVIE_TEN_SECONDS; } } } else { movie = MOVIE_THIEVIUS_RACCOONUS; }
    StartLevelFade((IdentityKey*)g_hideoutLevelKey, -1, SCREEN_FADE_STYLE_SLOW);
    if (movie != MOVIE_NONE) {
        QueueMovieWithSuccessor(movie, MOVIE_CREDITS);
    }
}

// Starts a new saved game: all zeros, then its type (0x12) and size, five lives, no last hint mode,
// and level 0x003 (Paris, France) as the one to play, then applies the pad pattern setting.
void ResetGameProgress(GameProgress* self)
{
    FillMemory(self, 0, 0x1A00);
    self->type = 0x12;
    self->episodeIndex = 0;
    self->vaultRewards = 0;
    self->size = 0x1A00;
    self->levelIndex = 3;
    self->lives = 5;
    self->lastPowerUp = -1;
    ApplyPadPatternSetting(self);
}

// Byte sum of the save record from its total-time field to its end.
s32 ChecksumGameProgress(GameProgress* s)
{
    u8* p = (u8*)&s->totalTime;
    s32 sum = 0;
    for (s32 i = 0; i < (u8*)(s + 1) - (u8*)&s->totalTime; i++) {
        sum += *p++;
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
    GameProgress* save = g_saveData;
    s32 lives = save->lives;
    g_currentEpisode = episode;
    g_currentLevel = &episode->levels[levelIndex];
    if (lives < 0 || (flags & WORLD_LOAD_FLAG_RESET_LIVES) != 0) {
        ResetLivesAndCharms();
    } else if ((flags & WORLD_LOAD_FLAG_RESTORE_CHECKPOINT) != 0) {
        RestoreFlagTableSnapshot((FlagTable*)g_flagTable);
    } else if ((flags & WORLD_LOAD_FLAG_NEW_SESSION) != 0) {
        ResetGameSession();
    } else {
        ResetFlagTable((FlagTable*)g_flagTable);
    }
    save = g_saveData;
    g_previousEpisodeIndex = save->episodeIndex;
    save->episodeIndex = episodeIndex;
    save->levelIndex = levelIndex;
    g_currentEpisode->flags |= EPISODE_FLAG_VISITED;
    g_currentLevel->flags |= LEVEL_FLAG_VISITED;
}

// Adds the frame's seconds to the time played: in all, in the episode and in the level.
void AddElapsedTime(f32 dx)
{
    g_saveData->totalTime += dx;
    g_currentEpisode->elapsedTime += dx;
    g_currentLevel->elapsedTime += dx;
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
    s32 flags = 0;
    if (level) {
        flags = level->flags;
    }
    return flags;
}

// Resets the whole game session: clears the save record, a couple of globals and the assist
// controller, forgets the previous level and resets lives and charms.
void ResetGameSession(void)
{
    ResetGameProgress(g_saveData);
    D_00269984.v = 0;
    ClearTwoWords(D_002623D8);
    ClearAssistController(g_assistController);
    g_buttonCodeFlags = 0;
    g_previousEpisodeIndex = -1;
    ResetLivesAndCharms();
}

// Gives Sly the five lives he starts with and no lucky charms, and clears the level's flag table:
// a new game, or a level entered after a game over.
void ResetLivesAndCharms(void)
{
    GameProgress* save = g_saveData;
    save->lives = 5;
    save->luckyCharms = 0;
    ResetFlagTable((FlagTable*)g_flagTable);
}

void ResetGameSessionAndFade(void)
{
    ResetGameSession();
    StartLevelFade(&g_titleLevelKey, -1, SCREEN_FADE_STYLE_QUICK);
}

// Resumes the game at the level and entry in the save data: looks the entry up, and starts the
// object fade to it, or, when the game is already there with no time played, only restores the
// sound options and the player's animations.
void ResumeAtSavedLevel(void)
{
    SessionKey* k = (SessionKey*)LookupLevelInfo((g_saveData->episodeIndex << 8) | g_saveData->levelIndex);
    if (k == 0) {
        k = &g_titleLevelKey;
    }
    ClearTwoWords(D_002623D8);
    if (g_elementStack.resumeState != 1 || g_saveData->totalTime != 0.0f || !SessionKey::Same(k, (SessionKey*)&g_loadedLevelKey)) {
        StartLevelFade(k, -1, SCREEN_FADE_STYLE_SLOW);
    } else if (g_elementStack.resumeState == 1) {
        if (g_screenFadeMode == SCREEN_FADE_MODE_IDLE) {
            SilenceVolumeChannel3(g_saveData->optionFlags & 0x80);
            ApplySoundOptionFlag(g_saveData->optionFlags & 0x40);
            Animation* r = (Animation*)FindFirstObjectById(g_currentWorld, 0x105, 0x494, 0);
            if (r != 0) {
                PlayerListWalk frame((AnimationPlayerList*)r->props6C);
                void* head = *(void**)r->props6C;
                frame.cursor = (u8*)head + frame.next_off;
                void* node = head;
                if (node != 0) {
                    do {
                        StopAnimationPlayer((AnimationPlayer*)node);
                        node = frame.Next();
                    } while (node != 0);
                }
            }
            g_elementStack.resumeState = -1;
            SetElementStackState(&g_elementStack, 3);
        }
    }
}

// The completion percentage shown on the pause screen. Every level outside episode 0 (Paris and
// the hideout) is worth a point for being visited and one for each goal it has (key, vault, sprint)
// that is done, and each of the five bosses a point; the result is clamped to 1..99 unless nothing
// or everything is done.
s32 ComputeCompletionPercent(GameProgress* progress)
{
    u8* save = (u8*)progress;
    s32 total = 0;
    s32 done = 0;
    u32 i;
    s32 k;
    for (i = 0; i < 0x2E; i++) {
        LevelInfo* level = (LevelInfo*)g_levelInfos + i;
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
    for (k = 0; k < 5; k++) {
        total++;
        // episodes[k + 1].flags by address: a field access here changes retail's code
        if (*(u32*)(save + 0x8A4 + k * 0x44C) & EPISODE_FLAG_BOSS_BEATEN) done++;
    }
    if (done == 0) return 0;
    if (done == total) return 100;
    return PercentClampS32::Of(done * 100 / total, 1, 99);
}

void SetLuckyCharms(s32 charms)
{
    g_saveData->luckyCharms = charms;
}

// Whether a hit knocks off a lucky charm instead of costing a life: Sly wears at least one charm,
// or the Infinite Lucky Charms debug code is on.
s32 HasLuckyCharm()
{
    s32 result = 0;
    if (g_saveData->luckyCharms > 0 || (g_buttonCodeFlags & BUTTON_CODE_FLAG_INFINITE_CHARMS)) result = 1;
    return result;
}

LINKER_REMNANT(func_00160C90);

// Gives the address of slot index in a table of 12 words at self-0xCD8 (indices 0x33B to
// 0x346), or 0 outside it.
void* GetIndexedTargetSlot(void* self,s32 index)
{
    if ((u32)(index-0x33B)>=12) return 0;
    // address arithmetic over a variable index
    else return (u8*)self+(index*4-0xCD8);
}

// Zeroes 8 bytes.
void ClearTwoWords(void* p)
{
    FillMemory(p, 0, 8);
}

void ResetCounter(Counter* c)
{
    c->count = 0;
}

s32 IncrementCounter(Counter* c)
{
    return ++c->count;
}

void ReleaseCounterRef(RefCounted* self)
{
    self->refs--;
}

// The vault rewards Sly has that the current world allows (World::flagBits): what he can use here.
s32 GetUsableVaultRewards()
{
    return g_saveData->vaultRewards & g_currentWorld->flagBits;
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
s32 GetMaxLuckyCharms(void)
{
    return 2;
}

// Takes a life when Sly dies, then restarts play:
// - in a hub (entry 1 of an episode), the hub reloads at the point Sly arrived at, even on the
//   last life; a count below 0 goes back to 5 when the hub is entered (EnterLevel);
// - elsewhere, while the count is still 0 or more, the level restarts from the checkpoint the
//   flag table saved last (SaveFlagTableSnapshot), or from its start when none was saved;
// - otherwise the pause menu opens on page 1, "Game Over. Try again?".
// Each death also raises the current level's assist level (RaiseAssistForFailure).
// ApplyLevelEntryAssist gives lucky charms once that level passes the table's thresholds. That
// fits the mercy charms players report after dying repeatedly in a level [inference].
void LoseLife(void)
{
    g_saveData->lives--;
    // What these two stop in game terms is not known: the element sequence on screen, if any, and
    // the streamed voice line holding the lock.
    PopActiveSequenceElement(g_currentWorld);
    StopLockedStreamVoice();
    if (g_saveData->levelIndex == 1) {
        FadeRequest reload;
        reload.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
        // g_loadedLevelKey is g_worldLoadRequest.current, the key of the level loaded last. Retail reads
        // the request's arrival keys (+0x8, +0xC) back from that address; WorldLoadRequest is
        // only declared in on_off_object.cpp.
        reload.key = &g_loadedLevelKey;
        u8* request = (u8*)reload.key - 0x14;
        reload.arrivalKeyA = *(s32*)(request + 0x8);
        reload.arrivalKeyB = *(s32*)(request + 0xC);
        reload.flags = WORLD_LOAD_FLAG_SHOW_LIVES;
        StartScreenFade(&g_screenFade, &reload, SCREEN_FADE_STYLE_SLOW);
    } else if (g_saveData->lives >= 0) {
        StartScreenFadeFromFlagTable((FlagTable*)g_flagTable);
    } else {
        SetPauseMenuLayerPage((PauseMenu*)g_pauseMenuElement, 0, PAUSE_MENU_PAGE_GAME_OVER);
    }
    RaiseAssistForFailure((AssistController*)g_assistController, 1.0f);
}

// Zeroes the six words after the first word of a record.
void ClearRecordBody(ClearedRecord* self)
{
    self->f4 = 0;
    self->f8 = 0;
    self->fC = 0;
    self->f10 = 0;
    self->f14 = 0;
    self->f18 = 0;
}

// A face of a collision mesh (CollisionMesh::faces, 0x20 bytes): its normal, the plane's offset (as bits)
// and the index of one of its vertices.

// Copies a mesh (vertices, faces, face points and words) into front memory, sharing its edge list,
// and when a matrix is given transforms the copied vertices (and the face data) by it.
void CopyMeshTransformed(CollisionMesh* src, s32 matrix, CollisionMesh* dst)
{
    dst->vertCount = src->vertCount;
    dst->verts = CopyToFrontMemory(src->vertCount << 4, src->verts);
    dst->faceCount = src->faceCount;
    dst->faces = CopyToFrontMemory(src->faceCount << 5, src->faces);
    dst->points = CopyToFrontMemory(src->faceCount << 4, src->points);
    dst->words = CopyToFrontMemory(src->faceCount << 2, src->words);
    dst->edgeCount = src->edgeCount;
    dst->edges = src->edges;
    if (matrix != 0) {
        for (s32 i = 0; i < dst->vertCount; i++) {
            Vec4* v = &((Vec4*)dst->verts)[i];
            TransformByMatrixWithW((const Quad16*)matrix, v, 1.0f, v);
        }
        for (s32 i = 0; i < dst->faceCount; i++) {
            MeshFace03* face = &((MeshFace03*)dst->faces)[i];
            TransformByMatrixWithW((const Quad16*)matrix, &face->normal, 0.0f, &face->normal);
            Vec4* vert = (Vec4*)((face->vert << 4) + (uptr)dst->verts);
            face->offset = Vu0::ToBits(Vu0::Dot(Vu0::Q(face->normal), Vu0::Q(*vert)));
            Vec4* p = &((Vec4*)dst->points)[i];
            TransformByMatrixWithW((const Quad16*)matrix, p, 1.0f, p);
        }
    }
}

// Collects the keyed edges that touch key: queries src's plane tree with the point of dst at key,
// then walks the edge list of each hit and adds every edge whose end key is the key (without
// duplicates, up to maxOut) to out. Returns how many.
s32 CollectEntriesForKey(KeyedPointSet* dst, KeyedPointSet* src, s32 key, s32 maxOut, KeyedEdge** out)
{
    sptr buf[4];

    PushBackMemoryMark();
    u8* k = AllocateBackMemory(src->count * 12);
    buf[0] = (sptr)k;
    if (QueryPlaneTreePoint((PlaneTreeNode*)src->base, (Vec4*)(dst->base + key * 16), 1.0f, (PlaneTreeOutput*)buf) != 2) {
        PopBackMemoryMark();
        return 0;
    }
    s32 i = 0;
    s32 n = ((s32)(buf[0] - (sptr)k) * (s32)0xAAAAAAAB) >> 2;
    s32 j = 0;
    if (n > 0) {
        for (; i < n; i++) {
            ContactHit* e = (ContactHit*)(k + i * 12);
            KeyedEdge* p = e->holder->head;
            if (p == 0) {
                continue;
            }
            KeyedEdge** o = (KeyedEdge**)(j * sizeof(KeyedEdge*) + (uptr)out);
            while (p != 0) {
                if (key == p->k0 || key == p->k1) {
                    s32 m;
                    for (m = 0; m < j; m++) {
                        if (p == out[m]) {
                            break;
                        }
                    }
                    if (m >= j && j < maxOut) {
                        *o = p;
                        o++;
                        j++;
                    }
                }
                p = p->next;
            }
        }
    }
    PopBackMemoryMark();
    return j;
}

extern const Fn_Table g_gifPacketMethods[6] = { 0, 0, 0, (Fn_Table)(void (*)(PacketWriter* f, s32 n))CloseGifTag, 0, 0 };

// Initialises a packet writer for GIF data (its method table closes tags with CloseGifTag) with
// no tag open.
PacketWriter* InitGifPacket(PacketWriter* self)
{
    (void)InitPacketBuffer(self);
    self->closesThroughTable = 1;
    self->vt = (const PacketWriterVt*)g_gifPacketMethods;
    self->openTag = 0;
    self->registerCount = 0;
    self->entryCount = 0;
    return self;
}

// Closes the writer's open GIF tag and ends the packet; with no tag open it first writes a one-
// register tag (descriptor 0xE) so the packet still ends properly.
void EndGifPacket(PacketWriter* self)
{
    if (self->openTag != 0) {
        const PacketWriterVt* s = self->vt;
        // the class's this-adjustment from its vtable, not a field
        s->close((PacketWriter*)((u8*)self + s->adj1), 1);
    } else {
        BeginGifTag(self, 0, 1, 0xE);
        const PacketWriterVt* s = self->vt;
        // the class's this-adjustment from its vtable, not a field
        s->close((PacketWriter*)((u8*)self + s->adj1), 1);
    }
}

// Closes the open GIF tag: pads the data to a quadword, then stores into the tag the loop count
// (entries / registers) and, if n is set, the 0x8000 end-of-packet bit.
void CloseGifTag(PacketWriter* f, s32 n)
{
    if (f->openTag == 0)
        return;
    u32 q = f->entryCount / f->registerCount;
    u32 a2 = f->curU;
    if (a2 & 0xF) {
        f->curU = a2 + 8;
        *(u64*)a2 = 0;
    }
    u32* p = f->openTag;
    u32 w;
    if (n) {
        w = *p;
        w |= 0x8000;
    } else {
        w = *p;
    }
    w |= q;
    *p = w;
    f->openTag = 0;
}

// Counts one entry on the open tag (its two other arguments are unused).
void CountGifEntry(PacketWriter* obj, s32 unused1, s32 unused2) { ++obj->entryCount; }

// Writes a PACKED GIF tag with EOP set for nloop loops of nreg registers (prim, register
// descriptor word data) after closing any open tag, and gives back through out the start of the
// room reserved for the data, which it then skips.
void ReserveGifPackedData(PacketWriter* self, u64 prim, s32 nloop, s32 nreg, u64 data, u8** out)
{
    PacketWriter* w = self;
    const PacketWriterVt* sub = w->vt;
    // the class's this-adjustment from its vtable, not a field
    sub->close((PacketWriter*)((u8*)self + sub->adj1), 0);

    u8* p = w->cur;
    u64 tag = (prim << 47) | (1ULL << 46) | (u64)nloop | ((u64)nreg << 60);
    w->cur = p + 16;
    // packet record, not an object
    *(u64*)(p + 8) = data;
    *(u64*)p = tag;
    if (out != 0) {
        *out = w->cur;
    }
    w->cur = w->cur + nloop * nreg * 16;
}

// Closes any open GIF tag and starts a new one at the writer's cursor with EOP set (a1 is the
// prim word, a2 the register count, a3 the register descriptor); the entry count is reset.
void BeginGifTag(PacketWriter* self, s32 a1, s32 a2, u64 a3)
{
    const PacketWriterVt* d = self->vt;
    // the class's this-adjustment from its vtable, not a field
    d->close((PacketWriter*)((u8*)self + d->adj1), 0);
    u8* blk = self->cur;
    s64 lo = ((s64)a2 << 60) | ((s64)1 << 46);
    s64 hdr = ((s64)a1 << 47) | lo;
    // packet record, not an object
    self->cur = blk + 0x10;
    *(s64*)blk = hdr;
    // packet record, not an object
    *(u64*)(blk + 8) = a3;
    self->block = blk;
    self->registerCount = a2;
    self->entryCount = 0;
}

// Appends one RGBA entry: the four bytes of the packed colour, each widened to a word, as one
// quadword.
void AddGifRgbaEntry(PacketWriter* self, u32 value)
{
    CountGifEntry(self, 1, 1);
    u32* p = (u32*)self->cur;
    self->cur = (u8*)(p + 4);
    p[0] = value & 0xFF;
    p[1] = (value & 0xFF00) >> 8;
    p[2] = (value >> 16) & 0xFF;
    p[3] = value >> 24;
}

// Appends one UV entry (two words) to the open tag.
void AddGifUvEntry(PacketWriter* self,s32 a,s32 b)
{
    CountGifEntry(self,1,3);
    s32* p=(s32*)self->cur;
    self->cur+=16;
    p[0]=a;
    p[1]=b;
}

// Appends one ST entry (s, t, q floats) to the open tag.
void AddGifStEntry(PacketWriter* self,f32 a,f32 b,f32 c)
{
    CountGifEntry(self,1,2);
    f32* p=(f32*)self->cur;
    self->cur+=16;
    p[0]=a;
    p[1]=b;
    p[2]=c;
}

// Appends one XYZ entry to the open tag: two words and a 64-bit value.
void AddGifXyzEntry(PacketWriter* self, s32 a1, s32 a2, u64 a3)
{
    CountGifEntry(self, 1, 5);
    u8* p = self->cur;
    // packet record, not an object
    self->cur = p + 0x10;
    *(s32*)(p + 0x0) = a1;
    *(s32*)(p + 0x4) = a2;
    *(u64*)(p + 0x8) = a3;
}

// Appends one XYZF entry (x, y, z, then the 8-bit fog value shifted left 4) to the open tag as
// one quadword.
void AddGifXyzfEntry(PacketWriter* self, u32 a1, u32 a2, u32 a3, u32 a4)
{
    CountGifEntry(self, 1, 4);
    u32* p = (u32*)self->cur;
    self->cur = (u8*)(p + 4);
    p[0] = a1;
    p[1] = a2;
    p[2] = a3;
    p[3] = (a4 & 0xFF) << 4;
}

// Appends one XYZF entry to the open tag; like AddGifXyzfEntry but with the 0x8000 (no-draw)
// bit set in the last word.
void AddGifXyzfNoDrawEntry(PacketWriter* self, u32 a1, u32 a2, u32 a3, u32 a4)
{
    CountGifEntry(self, 1, 4);
    u32* p = (u32*)self->cur;
    self->cur = (u8*)(p + 4);
    p[0] = a1;
    p[1] = a2;
    p[2] = (a3 & 0xFFFFFF) << 4;
    p[3] = ((a4 & 0xFF) << 4) | 0x8000;
}

// Appends an A+D (register 0xE) entry: a1 is the register address and a2 the data.
void AddGifRegisterWrite(PacketWriter* self, u64 a1, u64 a2)
{
    CountGifEntry(self, 1, 14);
    u64* p = self->cur64;
    self->cur64 = p + 2;
    p[0] = a2;
    p[1] = a1;
}

LINKER_REMNANT(func_00161760);

// Closes any open tag and starts a REGLIST-format GIF tag with a1 registers (a2 is its register
// descriptor word); the entry count is reset.
void BeginGifRegListTag(PacketWriter* self, u32 a1, u64 a2)
{
    const PacketWriterVt* sub = self->vt;
    // the class's this-adjustment from its vtable, not a field
    sub->close((PacketWriter*)((u8*)self + sub->adj1), 0);
    u64* p = self->cur64;
    self->cur64 = p + 2;
    p[1] = a2;
    p[0] = ((u64)a1 << 60) | ((u64)0x8000 << 43);
    self->registerCount = a1;
    self->last = p;
    self->entryCount = 0;
}

// Appends one 64-bit REGLIST entry: tag in the low word and the float's bits in the high word.
void AddGifRegListFloat(PacketWriter* self, s32 tag, f32 value)
{
    CountGifEntry(self, 0, 1);
    s32 bits = *(s32*)&value;
    u64 hi = (u64)(s64)bits << 32;
    u64 lo = (u64)(u32)tag;
    u64* p = (u64*)self->cur;
    self->cur = (u8*)(p + 1);
    *p = lo | hi;
}

LINKER_REMNANT(func_00161858);

// Appends one UV entry in a REGLIST tag, packed into one 64-bit word (u in the low half, v from
// bit 16).
void AddGifUvRegListEntry(PacketWriter* self, s32 a1, s32 a2)
{
    CountGifEntry(self, 0, 3);
    u64 v = (u64)a1 | (u64)(a2 << 16);
    u64* p = self->cur64;
    self->cur64 = p + 1;
    *p = v;
}

// Appends one XYZF entry in a REGLIST tag, packed into a single 64-bit word (x, y, a 24-bit z,
// then a4 in the top byte).
void AddGifXyzfRegListEntry(PacketWriter* self, s32 a1, s32 a2, u32 a3, u32 a4)
{
    CountGifEntry(self, 0, 4);
    u64 lo = (u64)a1 | (u64)(a2 << 16);
    u64 mid = a3 & 0xFFFFFF;
    u64* p = self->cur64;
    self->cur64 = p + 1;
    *p = (lo | (mid << 32)) | ((u64)a4 << 56);
}

LINKER_REMNANT(func_00161950);

// Closes any open tag and writes an IMAGE-format GIF tag for count quadwords.
void AddGifImageTag(PacketWriter* self, s32 count)
{
    self->Close(0);
    u64* p = self->cur64;
    self->cur64 = p + 2;
    p[0] = (u64)count | ((u64)2 << 58);
    p[1] = 0;
}

// Clears a vertex batch, sets its defaults (scale 1.0, no light selection, a copy of 16 bytes
// of the camera at +0x208) and resets it with ResetVertexBatch.
u8* InitVertexBatch(VertexBatch* batch)
{
    s32 i;
    for (i = 0x93; i != -1; i--) {
    }
    FillMemory(&batch->x, 0, 0x28);
    FillMemory(batch, 0, 0xB0);
    Camera* camera = (Camera*)g_camera;
    batch->f98 = 1;
    batch->scale = 1.0f;
    batch->camera080 = *(CameraBlock16*)camera->fogTerms;
    batch->flaggedLightCount = 0;
    batch->lightCount = 0;
    batch->f94 = -1;
    batch->f0AC = 1.0f;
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

// Flushes the batch, then sets its transform from a rotation and translation (a1, a2) and
// stores the rigid inverse at +0x40.
void SetVertexBatchTransform(VertexBatch* batch, void* a1, void* a2)
{
    FlushVertexBatch(batch);
    BuildMatrixFromRotationAndTranslation((const Vec4*)a1, (const Mat3*)a2, (Mat4A*)batch);
    InvertRigidTransform(a1, a2, (Quad16*)batch->inverse040);
}

// The lights a batch is lit by: CollectLightsForSphere (main_loop.cpp) takes the world, the
// sphere's centre in a1 and its radius in $f12, which this function passes on untouched (the
// caller, trail_ribbon.cpp's builder, sets both), then a mask, a maximum and the three outputs.
struct LightObject;
s32 CollectLightsForSphere(World* world, const Vec4* centre, f32 radius, u32 skipMask, s32 maxLights, s32* flagged, s32* outCount,
                  LightObject** out);
struct LightedVertexBatch {
    u8 pad0[0x94];
    s32 f94;
    u8 pad98[4];
    s32 strongestLight;
    u8 padA0[0xB0 - 0xA0];
    s32 flaggedLightCount;
    s32 lightCount;
    LightObject* lights[16]; // 0xB8: the lights CollectLightsForSphere gives
    u8* mode;
};

// Chooses the lights for a vertex batch around a sphere (center, radius) with
// CollectLightsForSphere, or clears the selection when the batch's mode is not 0.
void SelectVertexBatchLights(VertexBatch* batch, void* center, f32 radius)
{
    LightedVertexBatch* self = (LightedVertexBatch*)batch;
    if (*self->mode != 0) {
        self->lightCount = 0;
        self->f94 = -1;
        self->flaggedLightCount = 0;
    } else {
        self->strongestLight = CollectLightsForSphere(g_currentWorld, (const Vec4*)center, radius, 1, 0x10, &self->flaggedLightCount,
                                           &self->lightCount, self->lights);
        self->f94 = 4;
    }
}

// Clears the batch's two buffer counters and its 0x1720-byte vertex area.
void ResetVertexBatch(VertexBatch* batch)
{
    *(s32*)&batch->mode=0;
    batch->vertexCount=0;
    ((MemoryFillFn)FillMemory)(batch->vertices,0,0x1720);
}

// Flushes the batch, sets its mode pointer to value and resets the vertex colour to opaque
// white.
void SetVertexBatchMode(VertexBatch* batch, u8* value)
{
    ColoredVertexBatch* self = (ColoredVertexBatch*)batch;
    u32 local;
    FlushVertexBatch(batch);
    self->mode = value;
    local = 0xFFFFFFFF;
    SetVertexColor(batch, &local);
}

// Turns an unlit vertex batch into a VIF unpack packet in the VIF writer: the unpack header, then
// each vertex's position, colour and texture coordinates, with the batch's GIF tags copied in.
void BuildUnlitVertexPacket(VertexBatch* batch)
{
    UnlitVertexBatch* self = (UnlitVertexBatch*)batch;
    UnlitUnpackHeader* hd;
    f32* out1;
    VifPoint* out2;
    u8* out3;
    s32 count;
    CopiedGifTags* dst;
    s32 base;
    s32 i;
    s32 k;
    UnlitVertex* c;

    base = 0x24;
    ReserveVifUnpack(&g_vifPacketWriter, 0xD, 3, 0xB, 0, (u8**)&hd);
    FillMemory(hd, 0, 0x18);
    hd->arrayCount = 3;
    hd->arrayOffset = base;
    base = self->vertexCount * 3 + 0x24;
    hd->frameDataOffset = base;
    WriteVifStcycl(&g_vifPacketWriter, 1, 3);
    ReserveVifUnpack(&g_vifPacketWriter, 8, self->vertexCount, hd->arrayOffset, 0, (u8**)&out1);
    ReserveVifUnpack(&g_vifPacketWriter, 0xC, self->vertexCount, hd->arrayOffset + 2, 0, (u8**)&out2);
    WriteVifStcycl(&g_vifPacketWriter, 1, 1);
    for (i = 0; i < self->vertexCount; i++) {
        c = &self->e[i];
        out1[0] = c->texU;
        out1[1] = c->texV;
        out1[2] = 1.0f;
        out2->v = c->v;
        out2->w = c->flag != 0 ? self->base + 32768.0f : self->base;
        out1 += 3;
        out2++;
    }
    WriteVifMscal(&g_vifPacketWriter, g_unlitBatchProgram);
    WriteVifStcycl(&g_vifPacketWriter, 1, 3);
    ReserveVifUnpack(&g_vifPacketWriter, 0xE, self->vertexCount, hd->arrayOffset + 1, 0, &out3);
    WriteVifStcycl(&g_vifPacketWriter, 1, 1);
    for (i = 0; i < self->vertexCount; i++) {
        s32 j;
        c = &self->e[i];
        for (j = 0; j < 4; j++) {
            out3[j] = (self->mesh->col[j] * c->rgba[j] + 0x100) / 0x1FE;
        }
        out3 += 4;
    }
    for (k = 0; k < self->mesh->count; k++) {
        MeshFrameData* pair = &self->mesh->ents[k];
        s32 frame;
        ReserveVifUnpack(&g_vifPacketWriter, 0xC, pair->n, base, &count, (u8**)&dst);
        frame = 0;
        if (self->mesh->sub != 0) {
            frame = self->mesh->sub->n;
        }
        CopyMemory(dst, pair->data + ((frame * pair->n) << 4), count);
        dst->w[0] |= 0x8000 | self->vertexCount;
        dst->w[4] |= 0x8000;
        hd->frameOffsets[k] = base;
        base += pair->n;
    }
    WriteVifMscalf(&g_vifPacketWriter, g_unlitBatchFinishProgram);
}

// Turns a lit vertex batch into a VIF unpack packet in the VIF writer: reserves the unpack header,
// copies the batch's transform and tags, and writes each vertex's position, normal, colour and
// texture coordinates in the layout the microprogram reads.
void BuildLitVertexPacket(VertexBatch* batch)
{
    LitVertexBatch* self = (LitVertexBatch*)batch;
    LitUnpackHeader* hdr;
    VifPoint* p4;
    Mat4* p8;
    u8* pC;
    Vec3* p10;
    s32 size;
    u32* dst;
    s32 off = 0x24;
    s32 j;
    s32 i;
    LitVertex* v;

    ReserveVifUnpack(&g_vifPacketWriter, 0xD, 3, 0xB, 0, (u8**)&hdr);
    FillMemory((ByteSpan*)hdr, 0, 0x18);
    hdr->arrayCount = 4;
    hdr->arrayOffset = off;
    off += self->n * 4;
    hdr->f2 = off;
    off += (((self->n + 3) & ~3) - self->n) * 4;
    hdr->fE = off;
    off += self->n;
    WriteVifStcycl(&g_vifPacketWriter, 1, 4);
    ReserveVifUnpack(&g_vifPacketWriter, 0xC, self->n, hdr->arrayOffset + 3, 0, (u8**)&p4);
    WriteVifStcycl(&g_vifPacketWriter, 1, 1);
    for (i = 0; i < self->n; i++)
    {
        v = &self->verts[i];
        p4->v = v->pos;
        if (v->flag != 0)
            p4->w = self->base + 32768.0f;
        else
            p4->w = self->base + 28672.0f;
        p4++;
    }
    WriteVifStcycl(&g_vifPacketWriter, 1, 4);
    ReserveVifUnpack(&g_vifPacketWriter, 0xC, (self->n + 3) & ~3, hdr->arrayOffset, 0, (u8**)&p8);
    ReserveVifUnpack(&g_vifPacketWriter, 0xE, self->n, hdr->arrayOffset + 1, 0, &pC);
    WriteVifStcycl(&g_vifPacketWriter, 1, 1);
    WriteVifMscal(&g_vifPacketWriter, g_litBatchProgram);
    for (i = 0; i < self->n; i += 4)
    {
        for (j = 0; j < 4; j++)
        {
            if (i + j < self->n)
            {
                p8->m[0][j] = self->verts[i + j].nx;
                p8->m[1][j] = self->verts[i + j].ny;
                p8->m[2][j] = self->verts[i + j].nz;
            }
            else
            {
                p8->m[0][j] = p8->m[1][j] = p8->m[2][j] = 0.0f;
            }
        }
        FillMemory((ByteSpan*)p8->m[3], 0, 0x10);
        p8++;
    }
    for (i = 0; i < self->n; i++)
    {
        v = &self->verts[i];
        for (s32 m = 0; m < 4; m++)
            pC[m] = (self->mesh->col[m] * v->col[m] + 0x100) / 0x1FE;
        pC += 4;
    }
    CloseDmaTag(&g_vifPacketWriter);
    for (s32 t = 0; t < self->texCount; t++)
        AddDmaRefTag(&g_vifPacketWriter, self->tex[t]->n, self->tex[t]->data);
    BeginDmaTag(&g_vifPacketWriter);
    WriteVifMscal(&g_vifPacketWriter, g_litBatchSecondProgram);
    WriteVifFlushE(&g_vifPacketWriter);
    WriteVifStcycl(&g_vifPacketWriter, 1, 4);
    ReserveVifUnpack(&g_vifPacketWriter, 8, self->n, hdr->arrayOffset, 0, (u8**)&p10);
    WriteVifStcycl(&g_vifPacketWriter, 1, 1);
    WriteVifMscal(&g_vifPacketWriter, g_litBatchThirdProgram);
    for (i = 0; i < self->n; i++)
    {
        v = &self->verts[i];
        p10->x = v->u;
        p10->y = v->v;
        p10->z = 1.0f;
        p10++;
    }
    s32 k = 0;
    for (s32 t = 0; t < self->mesh->count; t++)
    {
        MeshFrameData* e = &self->mesh->ents[t];
        ReserveVifUnpack(&g_vifPacketWriter, 0xC, e->n, off, &size, (u8**)&dst);
        MeshFrameCursor* sub = self->mesh->sub;
        s32 m = sub ? sub->n : 0;
        CopyMemory((ByteSpan*)dst, e->data + m * e->n * 16, size);
        dst[0] |= 0x8000 | self->n;
        dst[4] |= 0x8000;
        hdr->frameOffsets[k] = off;
        k++;
        off += e->n;
    }
    WriteVifMscalf(&g_vifPacketWriter, g_litBatchFinishProgram);
}

// Sends the vertex batch: nothing in mode 0, a batch of fewer than 3 vertices is just reset,
// otherwise it flips the VIF base offset, writes an unpack header and copies the batch words into
// the packet.
void FlushVertexBatch(VertexBatch* batch)
{
    FlushedVertexBatch* self = (FlushedVertexBatch*)batch;
    if (self->mode == 0) {
        return;
    }
    if (self->vertexCount < 3) {
        ResetVertexBatch(batch);
        return;
    }
    {
        FlipVifBaseOffset();
        PacketWriter* s = &g_vifPacketWriter;
        s32 size = WriteVifUnpackHeader(s, 12, 11, 0);
        WordCopy::Words((s32*)s->cur, (s32*)self, size >> 2);
        s->cur += size;
        WriteVifMscal(&g_vifPacketWriter, g_flushBatchProgram);
        switch (*self->mode) {
        case 1:
        case 6:
        case 7:
        case 8:
            BuildUnlitVertexPacket(batch);
            break;
        case 0:
            BuildLitVertexPacket(batch);
            break;
        }
    }
    ResetVertexBatch(batch);
}

void SetVertexPosition(VertexBatch* body, Vec3* v)
{
    body->x = v->x;
    body->y = v->y;
    body->z = v->z;
}

LINKER_REMNANT(func_001626A0);

// Copies a packed 32-bit colour into the batch as the colour of the vertices that follow.
void SetVertexColor(VertexBatch* batch, void* src)
{
    batch->color = *(U32P*)src;
}

void SetVertexTexCoord(VertexBatch* dst, U64P* src)
{
    dst->texCoord.v = src->v;
}

// Adds a vertex with value to the batch's record list; when the list reaches its limit (0x50, or
// 0x94 in the other mode) it flushes the batch and keeps the last two records as the start of the
// next strip.
void AddVertex(VertexBatch* batch, s32 value)
{
    AppendVertexBatch* self = (AppendVertexBatch*)batch;
    s32 n;
    s64 max;

    self->cur.value = value;
    n = self->count;
    max = (*self->pF8 == 0) ? 0x50 : 0x94;
    self->recs[n] = self->cur;
    n++;
    self->count = n;
    if (n == max) {
        BatchVertexWords tmp[2];
        u8* p = self->pF8;
        CopyMemory(tmp, &self->recs[self->count - 2], sizeof(tmp));
        FlushVertexBatch(batch);
        SetVertexBatchMode(batch, p);
        CopyMemory(self->recs, tmp, sizeof(tmp));
        self->count = 2;
    }
}

// Allocates an array of capacity pointers and fills it with the non-null refs of the owner's
// items, in order.
void CollectNonNullRefs(RefOwner* owner)
{
    owner->refs = (void**)AllocateFrontMemory(owner->capacity << 2);
    s32 n = 0;
    for (s32 i = 0; i < owner->count; i++) {
        void* ref = owner->items[i].ref;
        if (ref != 0)
            owner->refs[n++] = ref;
    }
}

