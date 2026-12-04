// SPDX-License-Identifier: CC0-1.0
// The source file from 0x1A7FE8 to 0x1AA268, built whole (config/us/files.tsv): the object pool
// (class 0x8C, from its init method func_001A7FE8), the agent of class 0x0D, and the set-up,
// update and drawing of the 37 screen elements (func_001A9C68 ... func_001AA1F0), whose objects
// it defines. Its .rodata is the FLT_MAX literal of func_001A7FE8 (0x24CBC4); its .data
// (0x26C3E0 to 0x274398) is the per-element placement table D_0026C3E0, then the 37 screen
// objects, uninitialised (zero, filled at run time by func_001A9C68), which GCC puts at the end
// of the file's .data in definition order. Its name is ours, after its first and largest family,
// the object pool.
#include "common.h"
#include "player_state.h"
#include "agent_state.h"
#include "asm_functions.h"
#include "attachment.h"
#include "list_walk.h"

#include "switched_collider.h"
#include "list_iter.h"
#include "world.h"
#include "object_pool.h"
#include "screen_element.h"
#include "font.h"
#include "shapes.h"
#include "game_clock.h"
#include "game_progress.h"
#include "text_reader.h"
#include "globals.h"
#include "asm_func.h"
#include "vu0.h"
#include "object_finder.h"
#include "functions/agent.h"
#include "functions/arc_element.h"
#include "functions/collider.h"
#include "functions/commentary_best_time.h"
#include "functions/game_progress.h"
#include "functions/item_column.h"
#include "functions/matrix.h"
#include "functions/memory_card.h"
#include "functions/mode_walker.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/point_graph.h"
#include "functions/pooled_object.h"
#include "functions/screen_element.h"
#include "functions/selection_menus.h"
#include "functions/text_format.h"
#include "functions/text_panel.h"
#include "functions/warp_menu.h"
struct BaseObject;
struct Vec4;

struct BaseObject;

struct BaseObject;
struct Mat3;

struct BaseObject;
struct Mat3;
struct Vec4;


// Types other files define, named by the parameters of their functions declared here.
struct MemoryCard;

// The font object's calls.
Font* GetFontById(s32 k);
void PushFontScale(Font* font, f32 x, f32 y);
f32 MeasureFontString(Font* self, const char* s);
struct Font;
struct StringLayout;
void DrawFontString(Font *self, const char *str, StringLayout *par, Vec4U *clip, PacketWriter *s);
void PopFontScale(Font* font);
void* InitTextReader(TextReader* self, char* text, Font* font);
struct TextBoxLayout;
struct PacketWriter;
struct TextReader;
struct Vec4U;
void DrawAlignedText(TextReader* self, TextBoxLayout* p, Vec4U* clip, PacketWriter* s);

void UnregisterObject(BaseObject* self);
void ClearObjectPoolChoice(ObjectPool* p);


extern "C" f32 ArctangentOfRatio(f32 y, f32 x);




extern f32 g_gameTime;
extern f32 g_frameDt;


extern Font* g_defaultFont;

typedef void (*VirtualCall_1AA790)(void* a, void* b, void* c, void* d);



void SetWorldActiveFollower(World* self, void* v);


s32 IsPadSelectFlagHeld(World* self);


typedef void* (*VFn_1A9960)(void* self);




extern u8 g_memoryCard[];



extern GaugeBar g_gaugeBarElement;




extern ElementPlaceTable g_elementPlaces;
extern u8 g_elapsedTime[];


void* AllocateZeroedFrontMemory(s32 n);


void StartObject(BaseObject* self);


extern "C" void* FillMemory(void* p, s32 value, s32 size);


extern "C" void* FillMemory(void* p, s32 value, s32 size);


void ClearObjectPoolChoice(ObjectPool* p);



ObjectPoolEntry* FindObjectPoolEntry(ObjectPool* table, s32 key);







// The launch record of a pool (ObjectPool+0x60), where its shots start: a point object's world
// position, an object's world frame, a placed object's m110 and v140, or its own copy of both
// (GetObjectPoolLaunchTransform).
struct ObjectPoolLaunch {
    void* pointObject;
    void* frameObject;
    PlacedObject* placedObject;
    u8 pad0[4];
    Vec4 pos;
    Vec4 rot[3];
};



extern u8 g_elapsedTime[];

void CopyObjectData(BaseObject* self, BaseObject* src);
void* GetObjectPoolShare(void* self);
u8* CopyToFrontMemory(s32 size, void* src);









extern void* const g_screenElements[];
extern u8 g_padRouting[];
extern u8 g_padRecord[];
extern u8 g_blankPadRecord[];
extern u8 g_screenFade[];

struct ScreenFade;


extern void* const g_screenElements[];


// An entry of a table of functions defined at the end of this file.
typedef void (*Fn_Table)();

extern const Fn_Table g_livesCaptionMethods[];
extern const Fn_Table g_clueBottleCaptionMethods[];
extern const Fn_Table g_keyCountCaptionMethods[];
extern const Fn_Table g_coinCountCaptionMethods[];
extern const Fn_Table g_pairControllerCountCaptionMethods[];
extern const Fn_Table g_minigameCountCaptionMethods[];
extern const Fn_Table g_nitroCountCaptionMethods[];
extern const Fn_Table g_racePlaceCaptionMethods[];
extern const Fn_Table g_raceLapCaptionMethods[];
extern const Fn_Table g_hitCountCaptionAMethods[];
extern const Fn_Table g_hitCountCaptionBMethods[];
extern const Fn_Table g_swampSkiffFuelCaptionMethods[];
extern const Fn_Table g_completionPercentCaptionMethods[];
extern const Fn_Table g_firstTallyCaptionMethods[];
extern const Fn_Table g_secondTallyCaptionMethods[];
extern const Fn_Table g_gaugeBarElementMethods[];
extern const Fn_Table g_buttonHintElementMethods[];
extern const Fn_Table g_pointerTextCaptionMethods[];
extern const Fn_Table g_copiedTextCaptionMethods[];
extern const Fn_Table g_hintGlyphElementMethods[];
extern const Fn_Table g_titleElementMethods[];
extern const Fn_Table g_promptElementMethods[];
extern const Fn_Table g_timerElementMethods[];
extern const Fn_Table g_letterboxElementMethods[];
extern const Fn_Table g_letterGlyphElementMethods[];
extern const Fn_Table g_cyclingGlyphElementMethods[];
extern const Fn_Table g_pauseMenuElementMethods[];
extern const Fn_Table g_stackedCaptionGroupMethods[];
extern const Fn_Table g_arcElementMethods[];
extern const Fn_Table g_typedTextCaptionBoxMethods[];
extern const Fn_Table g_spinningSpriteElementMethods[];
extern const Fn_Table g_mapScreenListMethods[];
extern const Fn_Table g_selectionCaptionMethods[];
extern const Fn_Table g_movieSelectorMethods[];
extern const Fn_Table g_timerCaptionMethods[];
extern u8 g_screenFade[];



extern s8 g_fontEscapeKeys[];
extern u8 g_charClassFlags[];


void* AllocateFrontMemory(s32 size);
PlacedObject* CreateObjectCopy(BaseObject* self, World* world, BaseObject* parent);





void ChooseObjectPoolItem(ObjectPool* self);





extern void* const g_screenElements[];


extern void* const g_screenElements[];


extern void* const g_screenElements[];

extern ElementPlaceTable g_elementPlaces;



// allocator puts the count in $s1 and the pointer in $s0; retail is the other way round.

extern u8 g_screenFade[];




void* AllocateZeroedFrontMemory(s32 n);


extern s32 D_002751D4;

// EXACT: dst built as i*4 + (u32)items

void AdvanceObjectPoolEntry(ObjectPool* self);
struct PoolCandidate;
s32 IsObjectPoolItemFree(ObjectPool* self, PoolCandidate* key);



s32 IsObjectPoolItemFree(ObjectPool* self, PoolCandidate* key);




struct PlayingSound;
void StartSoundEffect(s32 id, PlayingSound** out, BaseObject* p2, Vec4* p3,
                   f32 fa, f32 fb, f32 fc, f32 fd, f32 fe, f32* p4, U64P* p5);


// Tables of functions this file's code reads: a class's methods, or a dispatch table by kind.
void InitScreenElement();
void InitPauseMenu();
void SetPauseMenuOpen();
void UpdatePauseMenu();
void SetPauseMenuMode();
void ShowPauseMenu();
void HidePauseMenu();
void DrawPauseMenu();
struct HeldItemSparkle;
void InitWarpMenu();
void HandleWarpMenuInput();
void SetWarpMenuOpen();
void DrawWarpMenu();


void MeasureText(TextReader*, f32, f32*, f32*);

extern f32 g_frameDt;

f32 SumTextWidth(TextReader* loc);


// An object func_001A88A0 may add to a pool: a class 0x3B with 0x678 clear or a class 0x20
// with 0x680 set is refused.
struct PoolCandidate { u8 pad0[0x678]; s32 f678; u8 pad1[4]; s32 f680; };

s32 IsObjectAttached(BaseObject* self);

// The list walk (list_iter.h): push a frame, step through the elements, pop it.


struct ListWalkEnd {
    static void Of(ListFrame* it)
    {
        g_activeListFrames = it->prev;
    }
};


// Data defined by this file.
ElementPlaceTable g_elementPlaces = {
    {
        { 0.0f, 0.0f, -1, -1, -1 },
        { 0.0f, 0.0f, -1, -1, -1 },
        { 0.0f, 0.0f, -1, -1, -1 },
        { 0.0f, 20.0f, 2, -1, -1 },
        { -18.0f, 20.0f, 1, -1, -1 },
        { -18.0f, 20.0f, 1, 4, 2 },
        { 18.0f, 20.0f, 0, -1, -1 },
        { -18.0f, 20.0f, 1, 5, 2 },
        { -18.0f, 20.0f, 1, -1, -1 },
        { 18.0f, 20.0f, 2, 6, 2 },
        { 0.0f, 20.0f, 2, 3, 2 },
        { -18.0f, 20.0f, 2, 5, 2 },
        { -18.0f, 20.0f, 2, 5, 2 },
        { 18.0f, 20.0f, 2, 6, 2 },
        { 18.0f, 20.0f, 0, -1, -1 },
        { 18.0f, 20.0f, 0, -1, -1 },
        { 18.0f, -20.0f, 0, -1, -1 },
        { 18.0f, -20.0f, 0, 16, 3 },
        { 18.0f, -20.0f, -1, -1, -1 },
        { -18.0f, -20.0f, 1, -1, -1 },
        { -18.0f, -20.0f, 1, 19, 3 },
        { 18.0f, -20.0f, 0, 18, 3 },
        { 18.0f, -20.0f, -1, -1, -1 },
        { 0.0f, -40.0f, -1, -1, -1 },
        { 0.0f, 0.0f, -1, -1, -1 },
        { 0.0f, 0.0f, -1, -1, -1 },
        { 1.0f, -20.0f, 0, -1, -1 },
        { -1.0f, -20.0f, 1, -1, -1 },
        { -18.0f, 20.0f, 2, -1, -1 },
        { 18.0f, 20.0f, 2, -1, -1 },
        { 18.0f, 20.0f, 2, -1, -1 },
        { -18.0f, -20.0f, 3, -1, -1 },
        { 18.0f, 20.0f, -1, -1, -1 },
        { 18.0f, -20.0f, 2, -1, -1 },
        { 18.0f, -20.0f, 2, -1, -1 },
        { 18.0f, -20.0f, 3, -1, -1 },
        { 0.0f, -20.0f, 3, -1, -1 },
    },
    0,
};

// The 37 screen objects, in address order (D_002486B0 lists them in another order). They have
// no initialiser: func_001A9C68 installs their tables at run time.
CounterCaption g_livesCaption;
CounterCaption g_clueBottleCaption;
CounterCaption g_keyCountCaption;
CounterCaption g_coinCountCaption;
CounterCaption g_pairControllerCountCaption;
CounterCaption g_minigameCountCaption;
CounterCaption g_raceLapCaption;
CounterCaption g_nitroCountCaption;
CounterCaption g_racePlaceCaption;
CounterCaption g_hitCountCaptionA;
CounterCaption g_hitCountCaptionB;
GaugeBar g_gaugeBarElement;
CounterCaption g_swampSkiffFuelCaption;
TimerElement g_timerElement;
SprintCaption g_timerCaption;
ButtonHintElement g_buttonHintElement;
PointerTextCaption g_pointerTextCaption;
CopiedTextCaption g_copiedTextCaption;
HintGlyphElement g_hintGlyphElement;
WarpPageList g_mapScreenList;
ObjectScreenCaption g_selectionCaption;
MovieSelector g_movieSelector;
PauseMenu g_pauseMenuElement;
CaptionBox g_typedTextCaptionBox;
AimReticle g_spinningSpriteElement;
HeldItemSparkle g_leftArcElement;
HeldItemSparkle g_rightArcElement;
LetterboxElement g_letterboxElement;
CounterCaption g_firstTallyCaption;
CounterCaption g_secondTallyCaption;
TitleElement g_titleElement;
PromptElement g_promptElement;
StackedCaptionGroup g_stackedCaptionGroup;
BeatGlyphElement g_mzRubyCallGlyphElement;
BeatGlyphElement g_mzRubyResponseGlyphElement;
CyclingGlyphElement g_cyclingGlyphElement;
CounterCaption g_completionPercentCaption;




void InitObject(BaseObject* self);

void AppendQueuedCall(World* self, void* code, void* arg, s32 c, s32 d);
void SpawnObjectPoolCopies(ObjectPool* self);



// Sets an object pool's defaults: the four ids to -1, its records cleared (the launch record with
// an identity rotation, the target record with the distance as the reach clamped to 20000 and no
// upper clamp on the lead time, the heading record), a 5 s lifetime, and queues
// SpawnObjectPoolCopies.
void InitObjectPool(ObjectPool* self)
{
    InitObject(self);
    u8* s1 = (u8*)&self->launchPointObject;
    self->launchSourceId = -1;
    self->targetId = -1;
    self->headingSourceId = -1;
    self->frameId = -1;
    (void)FillMemory(s1, 0, 0x80);
    const Quad16* src = (const Quad16*)&g_identityMatrix;
    *(Quad16*)(s1 + 0x20) = src[0];
    *(Quad16*)(s1 + 0x30) = src[1];
    *(Quad16*)(s1 + 0x40) = src[2];
    (void)FillMemory(&self->targetFrameObject, 0, 0x70);
    V8C* p = &self->reachPolynomial;
    p->a = 0;
    p->b = 1.0f;
    p->c = 0;
    self->reachMin = 0;
    self->reachMax = 20000.0f;
    (void)FillMemory(&self->heading, 0, 0x18);
    f32 d = 3.4028235e+38f;
    self->lifetime = 5.0f;
    self->idsResolved = 0;
    self->leadTimeMax = d;
    AppendQueuedCall(self->world, (void*)SpawnObjectPoolCopies, self, 0, 0);
}

// Slot 7 of the object pool: unregisters the object and clears the chosen item.
void UnregisterObjectPool(ObjectPool* self)
{
    UnregisterObject(self);
    ClearObjectPoolChoice(self);
}

// The pool's shared record, allocated (0x20 bytes, pointing back at the pool) on first use.
void* GetObjectPoolShare(ObjectPool* self)
{
    if (self->share == 0) {
        ObjectPoolShare* p = (ObjectPoolShare*)AllocateZeroedFrontMemory(0x20);
        self->share = p;
        *(ObjectPool**)p = self;
    }
    return self->share;
}

// Appends an entry (id, count and two flag bits) to the pool, allocating room for 4 entries on
// first use.
void AddObjectPoolEntry(ObjectPool* self, s32 a1, s32 a2, s32 a3, s32 a4)
{
    if (self->entries == 0) {
        self->entries = (ObjectPoolEntry*)AllocateZeroedFrontMemory(0x50);
    }
    ObjectPoolEntry* e = &self->entries[self->entryCount++];
    e->id = a1;
    e->count = a2;
    e->flags = ((((e->flags & -2) | (a3 & 1)) & -3) | ((a4 & 1) << 1));
}

// Set-up of the pool's objects, queued by InitObjectPool: for each entry finds the original
// object by id and creates copies of it up to the entry's count (fewer when a lent-out sub pool
// already holds some), starting each one and recording them in the entry's list.
void SpawnObjectPoolCopies(ObjectPool* self)
{
    s32 i;
    if (self->share != 0) {
        if (self->share->shared != 0) {
            self->share->savedPoses = (Quad16*)AllocateFrontMemory(self->entryCount << 5);
        }
    }
    for (i = 0; i < self->entryCount; i++) {
        ObjectPoolEntry* e = &self->entries[i];
        PlacedObject* obj = (PlacedObject*)FindFirstObjectById(self->world, 4, e->id, self);
        s32 n;
        s32 cnt;
        if (obj == 0) {
            e->count = 0;
            continue;
        }
        if (self->share != 0 && self->share->shared != 0) {
            s32 x = self->share->role;
            if (x == 1) goto c1;
            if (x < 2) {
                if (x == 0) goto c0;
            } else if (x == 2) {
                n = 0;
                cnt = 0;
            }
            goto done;
        c0:
            self->share->role = 1;
            SetListLinkOffset((ObjectList*)&self->share->sharers, 0x18);
        c1: {
                s32 r = CountListItems((ObjectList*)&self->share->sharers);
                s32 lim = r + 1;
                s32 m = e->count;
                s32 q = lim;
                if (q < m) q = m;
                n = q;
                cnt = n - r - 1;
            }
        } else {
            n = e->count;
            cnt = n - 1;
        }
    done:
        if (n != 0) e->objects = (void**)AllocateFrontMemory(n << 2);
        e->objects[e->total++] = obj;
        if (cnt > 0) {
            s32 k = cnt;
            do {
                PlacedObject* o2 = CreateObjectCopy(obj, obj->world, obj->parent);
                e->objects[e->total++] = o2;
                if (o2->desc->m0F != 0) o2->desc->m0F(o2);
                o2->desc->m10(o2);
                o2->desc->m15(o2, 0);
                o2->desc->m03(o2);
            } while (--k);
        }
        if (obj->desc->m0F != 0) obj->desc->m0F(obj);
        obj->desc->m10(obj);
        obj->desc->m15(obj, 0);
        obj->desc->m03(obj);
        if (self->share != 0 && self->share->shared != 0) {
            Quad16* d = self->share->savedPoses + (i << 1);
            d[0] = *(Quad16*)&obj->v190;
            d[1] = *(Quad16*)&obj->v1D0;
        }
    }
}

// Slot 9 of the object pool: copies the object data, then either shares the source's record
// (marking it lent and linking itself in its list) or duplicates the source's entry array.
void CopyObjectPool(ObjectPool* self, ObjectPool* other)
{
    CopyObjectData(self, other);
    if (self->share != 0 && self->share->shared != 0) {
        if (other->share->role != 0) {
            self->share = 0;
        } else {
            other->share->role = 1;
            SetListLinkOffset((ObjectList*)&other->share->sharers, 0x18);
            self->share = 0;
        }
        GetObjectPoolShare(self);
        self->share->shared = 1;
        self->share->role = 2;
        self->share->sharers = other;
        AppendToList((ObjectList*)&other->share->sharers, self->share);
    } else {
        self->entries = (ObjectPoolEntry*)CopyToFrontMemory(other->entryCount * 0x14, other->entries);
    }
}

// Starts a pool and, the first time, finds the objects its four ids name and files each by its
// kind (0x7E, 0x73, 2 or 0x75) in the matching field.
void StartObjectPool(ObjectPool* self)
{
    StartObject(self);
    if (self->idsResolved != 0) {
        return;
    }
    self->idsResolved = 1;
    if (self->launchSourceId != -1) {
        void* p = FindFirstObjectByIdMode4(self->world, self->launchSourceId, self);
        if (p != 0) {
            if (IsObjectOfKind((BaseObject*)p, 0x7E) != 0) {
                self->launchPointObject = p;
            } else if (IsObjectOfKind((BaseObject*)p, 0x73) != 0) {
                self->launchFrameObject = p;
            } else if (IsObjectOfKind((BaseObject*)p, 2) != 0) {
                self->launchPlacedObject = p;
            }
        }
    }
    if (self->targetId != -1) {
        void* p = FindFirstObjectByIdMode4(self->world, self->targetId, self);
        if (p != 0) {
            if (IsObjectOfKind((BaseObject*)p, 2) != 0) {
                self->targetFrameObject = p;
            } else if (IsObjectOfKind((BaseObject*)p, 0x75) != 0) {
                self->targetPointObject = p;
            }
        }
    }
    if (self->headingSourceId != -1) {
        void* p = FindFirstObjectByIdMode4(self->world, self->headingSourceId, self);
        if (p != 0) {
            if (IsObjectOfKind((BaseObject*)p, 0x73) != 0) {
                self->headingObject = p;
            } else if (IsObjectOfKind((BaseObject*)p, 2) != 0) {
                self->headingCollider = p;
            }
        }
    }
    if (self->frameId != -1) {
        self->launchFrame = FindFirstObjectByIdMode4(self->world, self->frameId, self);
    }
}

// Slot 20 of the object pool: clears the chosen item when the flag is set.
void ClearObjectPoolChoiceIfFlag(ObjectPool* self, s32 flag)
{
    if (flag) {
        ClearObjectPoolChoice(self);
    }
}

// The pool entry with the given id, or 0.
ObjectPoolEntry* FindObjectPoolEntry(ObjectPool* self, s32 key)
{
    s32 i;
    for (i = 0; i < self->entryCount; i++) {
        if (self->entries[i].id == key) break;
    }
    if (i < self->entryCount) return &self->entries[i];
    return 0;
}

// Sets the enabled bit (2) of the entry with the id.
void EnableObjectPoolEntry(ObjectPool* table, s32 key)
{
    ObjectPoolEntry* e = FindObjectPoolEntry(table, key);
    if (e) {
        e->flags |= 2;
    }
}

// Clears the enabled bit (2) of the entry with the id.
void DisableObjectPoolEntry(ObjectPool* table, s32 key)
{
    ObjectPoolEntry* e = FindObjectPoolEntry(table, key);
    if (e != 0) {
        e->flags &= ~2;
    }
}

// Sets the count of the entry with the id, limited to its total.
void SetObjectPoolEntryCount(ObjectPool* table, s32 key, s32 value)
{
    ObjectPoolEntry* e = FindObjectPoolEntry(table, key);
    if (e != 0) {
        if (value >= e->total) {
            value = e->total;
        }
        e->count = value;
    }
}

// True when query is one of the objects in the pool: finds the entry whose objects share query's id
// and looks through its list.
s32 IsObjectInPool(ObjectPool* list, BaseObject* query) { for(s32 i=0;i<list->entryCount;i++){ ObjectPoolEntry* row=&list->entries[i]; if(row->count<=0) continue; void** items=row->objects; if(*(s32*)((u8*)items[0]+8) != query->id) continue; for(s32 j=0;j<row->count;j++) if(query==items[j]) return 1; } return 0; }

// Tells whether an object can be released: not already chosen by another pool of the same sub
// pool, not attached anywhere, and, for kinds 0x3B and 0x20, in their right state.
s32 IsObjectPoolItemFree(ObjectPool* self, PoolCandidate* key)
{
    ObjectPoolShare* group = self->share;

    if (group != 0 && group->shared != 0) {
        ObjectList* list;
        ObjectPool* skip;
        ListFrame it;
        u8* obj;

        switch (group->role) {
        case 1:
            list = (ObjectList*)&group->sharers;
            skip = 0;
            break;
        case 2: {
            ObjectPool* e = (ObjectPool*)group->sharers;
            skip = self;
            if (e->chosenObject == (s32)key) {
                return 0;
            }
            list = (ObjectList*)&e->share->sharers;
            break;
        }
        }
        ListWalkBegin::Of(&it, list);
        for (obj = ListWalkNext::Of(&it); obj != 0; obj = ListWalkNext::Of(&it)) {
            ObjectPool* e = *(ObjectPool**)obj;
            if (e != skip && e->chosenObject == (s32)key) {
                ListWalkEnd::Of(&it);
                return 0;
            }
        }
        ListWalkEnd::Of(&it);
    }
    if (IsObjectAttached((BaseObject*)key) != 0) {
        return 0;
    }
    if (IsObjectOfKind((BaseObject*)key, 0x3B) != 0 && key->f678 == 0) {
        return 0;
    }
    if (IsObjectOfKind((BaseObject*)key, 0x20) != 0 && key->f680 != 0) {
        return 0;
    }
    return 1;
}

// Moves lastItemIndex to the next entry (cyclically) that is enabled (flag 2) and has a free
// object; leaves it unchanged when there is none.
void AdvanceObjectPoolEntry(ObjectPool* self)
{
    s32 i;
    s32 pos;
    s32 k;

    if (self->entryCount == 0) {
        return;
    }
    i = 1;
    pos = (self->entryIndex + 1) % self->entryCount;
    if (!(i < self->entryCount)) {
        return;
    }
    do {
        ObjectPoolEntry* rec = &self->entries[pos];
        if ((rec->flags & 2) != 0) {
            for (k = 0; k < rec->count; k++) {
                if (IsObjectPoolItemFree(self, (PoolCandidate*)rec->objects[k]) != 0) {
                    goto found;
                }
            }
        }
        pos = (pos + 1) % self->entryCount;
        i++;
    } while (i < self->entryCount);
found:
    if (i < self->entryCount) {
        self->entryIndex = pos;
    }
}

// Picks the next item to release: moves on to the next entry that has a free object when needed
// (AdvanceObjectPoolEntry), and takes the first free object of the entry, removing it from the
// entry's list unless the entry's flag 1 keeps it; the choice is stored in chosenItem.
void ChooseObjectPoolItem(ObjectPool* self)
{
    s32 s5 = 0;
    s32 s4 = 0;
    if (self->entryCount != 0) {
        if (self->holdsEntry == 0) {
            AdvanceObjectPoolEntry(self);
        }
        ObjectPoolEntry* rec = &self->entries[self->entryIndex];

        if (rec->flags & 2) {
            s32 i = 0;
            if (rec->count > 0) {
                do {
                    if (IsObjectPoolItemFree(self, (PoolCandidate*)rec->objects[i]) != 0) {
                        s4 = (s32)rec->objects[i];
                        if (self->share != 0 && self->share->shared != 0) {
                            s5 = self->share->fC + (self->entryIndex << 5);
                        }
                        if (rec->flags & 1) {
                        } else {
                            rec->count = rec->count - 1;
                            s32* p = (s32*)((u8*)0 + i * 4 + (u32)rec->objects);
                            MoveMemory(p, p + 1, (rec->count - i) * 4);
                        }
                        break;
                    }
                    i++;
                } while (i < rec->count);
            }
        }
    }
    self->chosenObject = s4;
    if (self->share != 0 && self->share->shared != 0) {
        self->share->chosenPose = s5;
    }
}

// True when the pool has a chosen item, choosing one first when it has none.
s32 HasObjectPoolChoice(ObjectPool* self)
{
    if (self->chosenObject != 0) {
        return 1;
    }
    ChooseObjectPoolItem(self);
    return self->chosenObject != 0;
}

#include "placed_object.h"
#include "object_event.h"
#include "object_message.h"
#include "hit_target.h"
#include "value_range.h"
extern const Vec4 g_unitXVector;
struct ReleasedObject;
typedef void (*ReleasedFn_1A8C90)(ReleasedObject* self, void* a, void* b);
struct ReleasedObjectClass {
    u8 pad00[8];
    u32 flags;                      // 0x08
    u8 pad0C[0x18 - 0x0C];
    void (*m18)(ReleasedObject* self);                 // 0x18: into the parent's list
    u8 pad1C[0x84 - 0x1C];
    void (*m84)(ReleasedObject* self, Vec4* pos);     // 0x84: the position
    void (*m88)(ReleasedObject* self, void* rot);      // 0x88: the orientation
    void (*m8C)(ReleasedObject* self, Vec4* v);
    void (*m90)(ReleasedObject* self, Vec4* vel);     // 0x90: the velocity
    void (*m94)(ReleasedObject* self, Vec4* spin);    // 0x94: the spin
    u8 pad98[0x130 - 0x98];
    void (*m130)(ReleasedObject* self, void* frame, void* at);  // 0x130
};
struct ReleasedObjectTrack { u8 pad00[0x60]; void* frame; u8 pad64[0xB0 - 0x64]; u32 flags; };
struct ReleasedObject {
    ReleasedObjectClass* desc;
    u8 pad004[0x190 - 0x004];
    Vec4 v190;                     // 0x190
    u8 pad1A0[0x1D0 - 0x1A0];
    Vec4 v1D0;                     // 0x1D0
    u8 pad1E0[0x224 - 0x1E0];
    ReleasedObjectTrack* track;    // 0x224
    u8 pad228[0x554 - 0x228];
    f32 expiryTime;                 // 0x554: the game time at which the released object expires
    u8 pad558[0x690 - 0x558];
    f32 speed;                      // 0x690
    u8 pad694[0x6E4 - 0x694];
    void* f6E4;                     // 0x6E4
    u8 pad6E8[0xC3C - 0x6E8];
    s32 fC3C;                       // 0xC3C
};
// The heading record of a pool (ObjectPool+0x150): what its flags (ObjectPoolHeadingFlag) say
// comes from the record, with the object or collider whose rotation gives the yaw and pitch.
struct ObjectPoolHeading {
    u32 flags;              // 0x00
    f32 pitch;              // 0x04
    f32 yaw;                // 0x08
    f32 speed;              // 0x0C
    BaseObject* object;     // 0x10
    PlacedObject* collider; // 0x14
};
struct ReleasePoolOwner { u8 pad00[8]; u32 flags; };
struct ReleasePoolParent { u8 pad00[0x50]; ReleasePoolOwner** root; };
struct LaunchPoolView {
    u8 pad000[0x18];
    ReleasePoolParent* parent;      // 0x18
    u8 pad01C[0x3C - 0x1C];
    ObjectPoolShare* share;         // 0x3C
    u8 pad040[0x48 - 0x40];
    ReleasedObject* chosenObject; // 0x48
    u8 pad04C[0x5C - 0x4C];
    void* launchFrame;              // 0x5C
    u8 pad060[0x68 - 0x60];
    void* launchPlacedObject;       // 0x68
    u8 pad06C[0xB0 - 0x6C];
    Vec4 launchVelocity;           // 0xB0
    Vec4 launchSpin;               // 0xC0
    ValueRange spinRange;           // 0xD0
    f32 lifetime;                   // 0xD8
    u8 padDC[0xE0 - 0xDC];
    void* targetFrameObject;        // 0xE0
    PlacedObject* targetPointObject; // 0xE4
    u8 padE8[0xF0 - 0xE8];
    Vec4 targetPoint;              // 0xF0
    s32 aimMode;                    // 0x100: ObjectPoolAimMode
    u8 pad104[0x110 - 0x104];
    TimePolynomial reachPolynomial; // 0x110
    u8 pad11C[0x120 - 0x11C];
    ValueRange reachRange;          // 0x120
    u8 pad128[0x150 - 0x128];
    ObjectPoolHeading heading;  // 0x150
};

struct ObjectPoolTarget;
void GetObjectPoolLaunchTransform(ObjectPoolLaunch* self, Vec4* a1, Vec4* a2, void* a3);
void ComputeObjectPoolTargetPoint(ObjectPoolTarget* self, Vec4* target, Vec4* out, void* to);
void GetObjectPoolHeadingYaw(ObjectPoolHeading* self, f32* out, void* frame);
void GetObjectPoolHeadingPitch(ObjectPoolHeading* self, f32* out, void* frame);
void TriggerScriptEvent(BaseObject* self, s32 idx, s32 flag, void* out);

// v made a unit vector, or the fallback when shorter than 1e-4; its length.
static inline u128 NormalizeVectorOr(Vec4& v, const Vec4& fallback)
{
    u128 len = Vu0::Length(Vu0::Q(v));
    if (Vu0::ToFloat(len) < 0.0001f) {
        v = fallback;
    } else {
        Vu0::Q(v) = Vu0::DivX(Vu0::Q(v), len);
    }
    return len;
}

// Launches the pool's chosen object (choosing one first if none is): places it at the launch
// point and gives it a velocity and spin, either the launch placed object's motion or, with
// aimAtTarget, aimed at the target point (by the heading record, on a ballistic arc or at a set
// speed; else the preset launch velocity). Also sets its lifetime, hands a homing shot the
// target's frame, sets a launched agent going, and sends script event 0xD. Gives 1, or 0 when
// there is nothing to launch.
s32 LaunchChosenPoolObject(ObjectPool* pool, s32 aimAtTarget)
{
    LaunchPoolView* self = (LaunchPoolView*)pool;
    Vec4 pos;
    Vec4 to;
    Vec4 dir;
    Mat3 rot;
    ReleasedObject* obj = self->chosenObject;
    if (obj == 0) {
        ChooseObjectPoolItem((ObjectPool*)self);
        if (self->chosenObject == 0) {
            return 0;
        }
        obj = self->chosenObject;
    }
    GetObjectPoolLaunchTransform((ObjectPoolLaunch*)&pool->launchPointObject, &pos, rot.r, self->launchFrame);
    ComputeObjectPoolTargetPoint((ObjectPoolTarget*)&pool->targetFrameObject, &pos, &to, self->launchFrame);
    Vu0::Q(dir) = Vu0::Sub(Vu0::Q(to), Vu0::Q(pos));
    u128 len = NormalizeVectorOr(dir, g_unitXVector);
    f32 reach = self->reachRange.Clamp(self->reachPolynomial.Eval(Vu0::ToFloatMoved(len)));
    Vu0::Q(to) = Vu0::Add(Vu0::Q(pos), Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(reach)));
    if (self->parent != 0 && self->parent->root != 0 && ((*self->parent->root)->flags & 2) && IsObjectOfKind((BaseObject*)obj, 0x3C)) {
        obj->f6E4 = self->parent->root;
    }
    if (self->launchFrame != 0) {
        if (obj->track == 0) {
            obj->track = (ReleasedObjectTrack*)AllocateZeroedFrontMemory(0xC0);
        }
        obj->track->flags |= 0xC;
        obj->track->frame = self->launchFrame;
    }
    obj->desc->m18(obj);
    SetColliderAnchors((Collider*)obj, 0, 0, 0, 0);
    obj->desc->m84(obj, &pos);
    obj->desc->m88(obj, &rot);
    if (self->share != 0 && self->share->shared != 0) {
        Vec4* q = (Vec4*)self->share->chosenPose;
        obj->v190 = q[0];
        obj->v1D0 = q[1];
    }
    if (self->launchPlacedObject != 0) {
        Vec4 vel;
        Vec4 spin;
        ComputeObjectMotionInFrame((PlacedObject*)self->launchPlacedObject, 0, &((PlacedObject*)self->launchPlacedObject)->v140, &vel, &spin, 0, 0);
        obj->desc->m90(obj, &vel);
        obj->desc->m94(obj, &spin);
    } else {
        Vec4* vel = vel;
        if (aimAtTarget != 0) {
            ObjectPoolHeading* h = &self->heading;
            if (IsObjectOfKind((BaseObject*)obj, 0x3E) || IsObjectOfKind((BaseObject*)obj, 0x3D)) {
                Vec4 delta;
                Vec4 scale;
                Mat3 m;
                f32 yaw;
                f32 pitch;
                Vu0::Q(delta) = Vu0::Sub(Vu0::Q(to), Vu0::Q(pos));
                if (h->flags & OBJECT_POOL_HEADING_FLAG_YAW) {
                    GetObjectPoolHeadingYaw(h, &yaw, self->launchFrame);
                } else {
                    yaw = ArctangentOfRatio(delta.y, delta.x);
                }
                if (h->flags & OBJECT_POOL_HEADING_FLAG_PITCH) {
                    GetObjectPoolHeadingPitch(h, &pitch, self->launchFrame);
                } else {
                    pitch = ArctangentOfRatio(delta.z, Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(delta), Vu0::Q(delta)))));
                }
                f32 speed;
                if (h->flags & OBJECT_POOL_HEADING_FLAG_SPEED) {
                    speed = h->speed;
                } else {
                    speed = obj->speed;
                }
                BuildYawPitchMatrix(yaw, pitch, &m);
                Vu0::Q(scale) = Vu0::FromFloat(speed);
                Vu0::Q(self->launchVelocity) = Vu0::MulX(Vu0::Q(m.r[0]), Vu0::Q(scale));
            } else {
                Vec4 delta;
                Vu0::Q(delta) = Vu0::Sub(Vu0::Q(to), Vu0::Q(pos));
                if (h->flags & OBJECT_POOL_HEADING_FLAG_YAW) {
                    f32 yaw;
                    f32 a = ArctangentOfRatio(delta.y, delta.x);
                    GetObjectPoolHeadingYaw(h, &yaw, self->launchFrame);
                    a = WrapAngle(a);
                    AreFloatsNearlyEqual(a, WrapAngle(yaw), 0.0001f);
                }
                if (self->heading.flags & OBJECT_POOL_HEADING_FLAG_PITCH) {
                    f32 t;
                    GetObjectPoolHeadingPitch(h, &t, self->launchFrame);
                    ForwardBallisticLaunchVelocity(t, &pos, &to, &self->launchVelocity, (u8*)obj);
                } else if (self->heading.flags & OBJECT_POOL_HEADING_FLAG_SPEED) {
                    ComputeLaunchVelocityToPoint(h->speed, &pos, &to, &self->launchVelocity, (u8*)obj);
                } else {
                    ComputeBallisticLaunchVelocity(0.5f, &pos, &to, &self->launchVelocity, (u8*)obj);
                }
            }
        }
        obj->desc->m90(obj, &self->launchVelocity);
        if (0.0f < self->spinRange.hi) {
            Vec4 spin;
            f32 m = self->spinRange.Random();
            spin.x = RandomFloatInRange(-1.0f, 1.0f);
            spin.y = RandomFloatInRange(-1.0f, 1.0f);
            spin.z = RandomFloatInRange(-1.0f, 1.0f);
            Vu0::Set(spin, Vu0::MulX(Vu0::NormalizeOr(Vu0::Q(spin), Vu0::Q(g_unitXVector)), Vu0::Scalar(m)));
            obj->desc->m94(obj, &spin);
        } else {
            obj->desc->m94(obj, &self->launchSpin);
        }
    }
    if (0.0f < self->lifetime && IsObjectOfKind((BaseObject*)obj, 0x3B)) {
        obj->expiryTime = g_gameTime + self->lifetime;
    }
    if (IsObjectOfKind((BaseObject*)obj, 0x3C)) {
        switch (self->aimMode) {
        case OBJECT_POOL_AIM_MODE_CURRENT:
        case OBJECT_POOL_AIM_MODE_LEAD:
        default:
            obj->desc->m130(obj, 0, &to);
            break;
        case OBJECT_POOL_AIM_MODE_HOMING: {
            void* frame = self->targetFrameObject;
            void* point;
            if (frame != 0 || self->targetPointObject == 0) {
                point = &self->targetPoint;
            } else {
                frame = self->targetPointObject->parent;
                point = &self->targetPointObject->link40;
            }
            obj->desc->m130(obj, frame, point);
            break;
        }
        }
    }
    if (IsObjectOfKind((BaseObject*)obj, 8)) {
        ChangeAgentState((Agent*)obj, 0x10, 0);
        if (IsObjectOfKind((BaseObject*)obj, 0xA)) {
            obj->fC3C = 1;
        }
    }
    ReleasedObject** held = &obj;
    TriggerScriptEvent((BaseObject*)self, 0xD, 1, &held);
    ClearObjectPoolChoice((ObjectPool*)self);
    return 1;
}

// Clears the chosen item, and the lent record's copy of it.
void ClearObjectPoolChoice(ObjectPool* p) { p->chosenObject = 0; if (p->share != 0 && p->share->shared != 0) p->share->chosenPose = 0; }

// Clears the pool's launch record (0x80 bytes) and sets its rotation to the identity, as
// InitObjectPool does; a script host function calls it.
void ResetObjectPoolLaunch(ObjectPool* self)
{
    u8* p = (u8*)&self->launchPointObject;
    FillMemory(p, 0, 0x80);
    *(Mat3*)(p + 0x20) = g_identityMatrix;
}

// Clears the pool's target record (0x70 bytes) and sets the reach back to the distance clamped to
// 20000, as InitObjectPool does; a script host function calls it. Unlike InitObjectPool it leaves
// the lead time's upper clamp at 0.
void ResetObjectPoolTarget(ObjectPool* self)
{
    FillMemory(&self->targetFrameObject, 0, 0x70);
    V8C* t = &self->reachPolynomial;
    t->a = 0;
    t->b = 1.0f;
    t->c = 0;
    self->reachMax = 20000.0f;
    self->reachMin = 0;
}

// Clears the pool's 0x18-byte heading record, as InitObjectPool does; a script host function calls
// it.
void ClearObjectPoolHeading(ObjectPool* self)
{
    FillMemory(&self->heading, 0, 0x18);
}

// Gives the release point of a placement record in a1 (position) and a2 (rotation): from its
// position object, its frame object, its placed object, or its own position and rotation;
// converted into the frame a3 when given.
void GetObjectPoolLaunchTransform(ObjectPoolLaunch* self, Vec4* a1, Vec4* a2, void* a3)
{
    if (self->pointObject != 0) {
        ConvertPositionToWorld((BaseObject*)self->pointObject, a1);
        a2[0] = self->rot[0];
        a2[1] = self->rot[1];
        a2[2] = self->rot[2];
    } else if (self->frameObject != 0) {
        GetObjectWorldPosition((BaseObject*)self->frameObject, a1);
        GetObjectWorldRotation((BaseObject*)self->frameObject, (Mat3*)a2);
    } else {
        if (self->placedObject != 0) {
            a1[0] = self->placedObject->v140;
            PlacedObject* in = self->placedObject;
            a2[0] = in->m110.r[0];
            a2[1] = in->m110.r[1];
            a2[2] = in->m110.r[2];
        } else {
            a1[0] = self->pos;
            a2[0] = self->rot[0];
            a2[1] = self->rot[1];
            a2[2] = self->rot[2];
        }
    }
    if (a3 != 0) {
        TransformPointBetweenFrames(0, (PlacedObject*)a3, a1, a1);
        TransformRotationBetweenFrames(0, (PlacedObject*)a3, (Mat3*)a2, (Mat3*)a2);
    }
}

#include "placed_object.h"

// The target record of a pool (ObjectPool+0xE0): a point in the target's frame, or a point
// object's, and how to aim at it; in the lead modes the lead time is a quadratic of the distance,
// clamped.
struct ObjectPoolTarget {
    PlacedObject* frameObject;      // 0x00
    u8* pointObject;                // 0x04: of class 0x75: its frame at 0x18, its local point at 0x40
    u8 pad08[0x10 - 0x08];
    Vec4 point;                    // 0x10
    s32 aimMode;                    // 0x20: ObjectPoolAimMode
    u8 pad24[0x50 - 0x24];
    f32 leadPolynomial[3];          // 0x50
    u8 pad5C[0x60 - 0x5C];
    f32 leadTimeMin;                // 0x60
    f32 leadTimeMax;                // 0x64
};


// Gives in *out the point a pool's target record aims at, in the frame `to` (or the world): the
// point's local position in its frame object (or its point object's), as it is now, or, in the
// lead modes, as the frame will be a time ahead (a clamped quadratic of the distance from
// `target`, the launch point).
void ComputeObjectPoolTargetPoint(ObjectPoolTarget* self, Vec4* target, Vec4* out, void* to)
{
    Vec4 here;
    Mat3 rot;
    Vec4 pos2;
    Mat3 rot2;
    void* frame;
    Vec4* local;
    if (self->frameObject != 0 || self->pointObject == 0) {
        frame = self->frameObject;
        local = &self->point;
    } else {
        frame = *(void**)(self->pointObject + 0x18);
        local = (Vec4*)(self->pointObject + 0x40);
    }
    switch (self->aimMode) {
    case OBJECT_POOL_AIM_MODE_CURRENT:
        TransformPointBetweenFrames((PlacedObject*)frame, (PlacedObject*)to, local, out);
        return;
    case OBJECT_POOL_AIM_MODE_LEAD:
    case OBJECT_POOL_AIM_MODE_HOMING: {
        TransformPointBetweenFrames((PlacedObject*)frame, 0, local, &here);
        f32 len = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(here), Vu0::Q(*target))));
        f32* p = self->leadPolynomial;
        f32 v = self->leadPolynomial[0] + len * (p[1] + len * p[2]);
        f32 lo = self->leadTimeMin;
        f32 hi = self->leadTimeMax;
        f32 t;
        if (v < lo) {
            t = lo;
        } else if (hi < v) {
            t = hi;
        } else {
            t = v;
        }
        ComputeObjectFrameAtTime((PlacedObject*)frame, 0, t, &here, &rot, 0, 0);
        Vu0::Q(*out) = Vu0::Add(Vu0::Rotate(rot, Vu0::Q(*local)), Vu0::Q(here));
        if (to != 0) {
            ComputeObjectFrameAtTime((PlacedObject*)to, 0, t, &pos2, &rot2, 0, 0);
            Vu0::Q(*out) = Vu0::RotateTransposed(rot2, Vu0::Sub(Vu0::Q(*out), Vu0::Q(pos2)));
        }
        break;
    }
    }
}

// Writes the yaw a heading record names: that of its object's rotation, or of its collider's,
// seen from the frame, else the yaw stored in the record.
void GetObjectPoolHeadingYaw(ObjectPoolHeading* self, f32* out, void* frame)
{
    f32 v[12];
    if (self->object != 0) {
        GetObjectWorldRotation(self->object, (Mat3*)v);
        TransformRotationBetweenFrames(0, (PlacedObject*)frame, (Mat3*)v, (Mat3*)v);
        *out = ArctangentOfRatio(v[1], v[0]);
    } else if (self->collider != 0) {
        TransformRotationBetweenFrames(0, (PlacedObject*)frame, &self->collider->m110, (Mat3*)v);
        *out = ArctangentOfRatio(v[1], v[0]);
    } else {
        *out = self->yaw;
    }
}

// Writes the pitch a heading record names: the elevation of its object's rotation seen from the
// frame, else the pitch stored in the record.
void GetObjectPoolHeadingPitch(ObjectPoolHeading* self, f32* out, void* frame)
{
    f32 v[12] __attribute__((aligned(16)));
    if (self->object != 0) {
        GetObjectWorldRotation(self->object, (Mat3*)v);
        TransformRotationBetweenFrames(0, (PlacedObject*)frame, (Mat3*)v, (Mat3*)v);
        u128 r = Vu0::Q(*(u128*)v);
        *out = ArctangentOfRatio(v[2], Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(r, r))));
    } else {
        *out = self->pitch;
    }
}

// Slot 16 of the fourth boss: starts the agent and makes itself the world's active follower.
void StartPandaKingBoss(PandaKingBoss* self)
{
    StartAgent(self);
    SetWorldActiveFollower(self->world, self);
}

// Slot 0x16C of the fourth boss: 0 while the pad-select hold is set, else its free flag.
s32 CanPandaKingBossSeeTarget(PandaKingBoss* self)
{
    if (IsPadSelectFlagHeld(self->world) != 0)
        return 0;
    return self->seesTarget;
}

// Slot 94 of the fourth boss: the agent's goal, and in state 0x10 the position of the object its
// slot 102 returns.
void UpdatePandaKingBossGoal(PandaKingBoss* self, s32 flag)
{
    UpdateAgentGoal(self, flag);
    if (self->state == AGENT_STATE_HURT) {
        void* r = ((VFn_1A9960*)self->desc)[102](self);
        if (r != 0)
            SetAgentGoalPoint(self, &((PlacedObject*)r)->v140);
    }
}

// Slot 90 of the fourth boss: the agent's state update, and in state 0x10 it turns toward the goal
// point.
void UpdatePandaKingBossState(PandaKingBoss* self)
{
    UpdateAgentState(self);
    if (self->state == AGENT_STATE_HURT)
        FaceAgentTowardGoalPoint(self);
}

// Slot 92 of the Panda King: enters the agent state; on his defeat it marks the boss of episode 4
// beaten (MarkBossBeaten(4)) and saves the game.
void EnterPandaKingBossState(PandaKingBoss* self, s32 evt, Animation* arg)
{
    EnterAgentState(self, evt, arg);
    if (self->state == AGENT_STATE_DEFEATED) {
        MarkBossBeaten(4);
        StartMemoryCardSave((MemoryCard*)g_memoryCard);
    }
}

// Slot 17 of the fourth boss: updates the agent, then stops and forgets the animation player at
// +0xC20 once its rate has fallen to 0.
void UpdatePandaKingBoss(PandaKingBoss* self, f32 dt)
{
    UpdateAgent(self, dt);
    AnimationPlayer* p = self->hitPlayer;
    if (p != 0) {
        if (p->speed == 0.0f) {
            StopAnimationPlayer(p);
            self->hitPlayer = 0;
        }
    }
}

// Slot 46 of the fourth boss: shows the gauge bar element while the menus and fade are clear,
// otherwise hides it.
void ShowPandaKingBossBar(void)
{
    if (AreMenusAndFadeClear()) {
        g_gaugeBarElement.vt->show(&g_gaugeBarElement);
    } else {
        g_gaugeBarElement.vt->hide(&g_gaugeBarElement);
    }
}

#include "object_event.h"
#include "object_message.h"

typedef void (*VFn_1A9AE8)(void* self, SlotMessage* msg);
struct Agent;
extern Player* g_player;
extern const Vec4 g_unitXVector;


// Object event handler of the world 4 boss: on an event with flag 0x20 it counts the hit, lowers
// the gauge, sends a message to its attached object and starts one of three animations (chosen by
// the event's extra flags and the player's aim mode); then handles the event as an agent.
s32 HandlePandaKingBossObjectEvent(PandaKingBoss* self, ObjectEvent* ev)
{
    if (self->hitAnimation != 0 && (ev->eventFlags & OBJECT_EVENT_FLAG_DAMAGE) != 0) {
        self->hitCount = self->hitCount + 1;
        DecrementGaugeCount(&g_gaugeBarElement);
        if (self->memberGroup != 0) {
            SlotMessage msg;
            msg.kind = 6;
            msg.vb = ev->pos;
            Vu0::Set(msg.va, Vu0::NormalizeOrMoved(Vu0::Q(ev->direction), Vu0::Q(g_unitXVector)));
            void* o = self->memberGroup;
            ((VFn_1A9AE8*)(*(void***)o))[0x7C / 4](o, &msg);
        }
        Animation* which;
        if ((ev->attackMask & ATTACK_KIND_CANE) != 0) {
            if (g_player == 0 || g_player->caneMode == PLAYER_CANE_MODE_ATTACK_A || g_player->caneMode == PLAYER_CANE_MODE_ATTACK_A_STANDING)
                which = self->hitAnimation;
            else
                which = self->altHitAnimation;
        } else if ((ev->attackMask & ATTACK_KIND_JUMP_ATTACK) != 0) {
            which = self->thirdHitAnimation;
        } else {
            which = self->hitAnimation;
        }
        ReplaceAnimationPlayer(which, self, 1, &self->hitPlayer, 0.0f, 1.0f);
        ev->eventFlags &= ~OBJECT_EVENT_FLAG_DAMAGE;
    }
    return HandleAgentObjectEvent(self, (ObjectEvent*)ev);
}

// Stores three animation values in the fourth boss (+0xC14, +0xC18, +0xC1C).
void SetPandaKingBossValues(PandaKingBoss* self, Animation* a, Animation* b, Animation* c)
{
    self->hitAnimation = a;
    self->altHitAnimation = b;
    self->thirdHitAnimation = c;
}

// Sets the method table of each screen element global (captions, gauges, timer, prompts, menus,
// letterbox, glyph elements), calls slot 0 of each of the 0x25 elements with its index and resets
// the screen fade.
void InstallScreenElements()
{
    g_livesCaption.vt = (const ScreenElementMethods*)g_livesCaptionMethods;
    g_clueBottleCaption.vt = (const ScreenElementMethods*)g_clueBottleCaptionMethods;
    g_keyCountCaption.vt = (const ScreenElementMethods*)g_keyCountCaptionMethods;
    g_coinCountCaption.vt = (const ScreenElementMethods*)g_coinCountCaptionMethods;
    g_pairControllerCountCaption.vt = (const ScreenElementMethods*)g_pairControllerCountCaptionMethods;
    g_minigameCountCaption.vt = (const ScreenElementMethods*)g_minigameCountCaptionMethods;
    g_raceLapCaption.vt = (const ScreenElementMethods*)g_raceLapCaptionMethods;
    g_nitroCountCaption.vt = (const ScreenElementMethods*)g_nitroCountCaptionMethods;
    g_racePlaceCaption.vt = (const ScreenElementMethods*)g_racePlaceCaptionMethods;
    g_hitCountCaptionA.vt = (const ScreenElementMethods*)g_hitCountCaptionAMethods;
    g_hitCountCaptionB.vt = (const ScreenElementMethods*)g_hitCountCaptionBMethods;
    g_gaugeBarElement.vt = (const ScreenElementMethods*)g_gaugeBarElementMethods;
    g_swampSkiffFuelCaption.vt = (const ScreenElementMethods*)g_swampSkiffFuelCaptionMethods;
    g_timerElement.vt = (const ScreenElementMethods*)g_timerElementMethods;
    g_timerCaption.vt = (const ScreenElementMethods*)g_timerCaptionMethods;
    g_buttonHintElement.vt = (const ScreenElementMethods*)g_buttonHintElementMethods;
    g_pointerTextCaption.vt = (const ScreenElementMethods*)g_pointerTextCaptionMethods;
    g_copiedTextCaption.vt = (const ScreenElementMethods*)g_copiedTextCaptionMethods;
    g_hintGlyphElement.vt = (const ScreenElementMethods*)g_hintGlyphElementMethods;
    g_mapScreenList.vt = (const ScreenElementMethods*)g_mapScreenListMethods;
    g_selectionCaption.vt = (const ScreenElementMethods*)g_selectionCaptionMethods;
    g_movieSelector.vt = (const ScreenElementMethods*)g_movieSelectorMethods;
    g_pauseMenuElement.vt = (const ScreenElementMethods*)g_pauseMenuElementMethods;
    g_typedTextCaptionBox.vt = (const ScreenElementMethods*)g_typedTextCaptionBoxMethods;
    g_spinningSpriteElement.vt = (const ScreenElementMethods*)g_spinningSpriteElementMethods;
    g_leftArcElement.vt = (const ScreenElementMethods*)g_arcElementMethods;
    g_rightArcElement.vt = (const ScreenElementMethods*)g_arcElementMethods;
    g_firstTallyCaption.vt = (const ScreenElementMethods*)g_firstTallyCaptionMethods;
    g_secondTallyCaption.vt = (const ScreenElementMethods*)g_secondTallyCaptionMethods;
    g_titleElement.vt = (const ScreenElementMethods*)g_titleElementMethods;
    g_promptElement.vt = (const ScreenElementMethods*)g_promptElementMethods;
    g_letterboxElement.vt = (const ScreenElementMethods*)g_letterboxElementMethods;
    g_stackedCaptionGroup.vt = (const ScreenElementMethods*)g_stackedCaptionGroupMethods;
    g_mzRubyCallGlyphElement.vt = (const ScreenElementMethods*)g_letterGlyphElementMethods;
    g_mzRubyResponseGlyphElement.vt = (const ScreenElementMethods*)g_letterGlyphElementMethods;
    g_cyclingGlyphElement.vt = (const ScreenElementMethods*)g_cyclingGlyphElementMethods;
    g_completionPercentCaption.vt = (const ScreenElementMethods*)g_completionPercentCaptionMethods;
    for (s32 i = 0x24; i >= 0; i--) {
        ((ScreenElement**)g_screenElements)[i]->vt->init(((ScreenElement**)g_screenElements)[i], i);
    }
    ResetScreenFade((ScreenFade*)g_screenFade);
}

// Initialises every screen element (slot 1, last to first).
void InitScreenElements(void)
{
    ScreenElement** base = (ScreenElement**)g_screenElements;
    ScreenElement** p = base + 36;
    s32 i = 0x24;
    do {
        i--;
        (*p)->vt->setUp(*p);
        p--;
    } while (i >= 0);
}

// Updates every screen element (slot 2, last to first), then the screen fade with the live pad
// record or a blank one depending on the pad routing bit.
void UpdateScreenElements(void)
{
    ScreenElement** slots = (ScreenElement**)g_screenElements;
    for (s32 i = 36; i >= 0; i--) {
        ScreenElement* o = slots[i];
        o->vt->updateSlide(o);
    }
    u8* g = g_screenFade;
    void* b;
    if (*(s32*)g_padRouting & 4) {
        b = g_padRecord;
    } else {
        b = g_blankPadRecord;
    }
    UpdateScreenFade((ScreenFade*)g, (PadRecord*)b);
}

// Hides every screen element (slot 16 with 0).
void HideScreenElements(void)
{
    ScreenElement** base = (ScreenElement**)g_screenElements;
    ScreenElement** p = base + 36;
    s32 i = 0x24;
    do {
        ScreenElement* o = *p;
        p--;
        o->vt->setMode(o, 0);
        i--;
    } while (i >= 0);
}

// Resets every screen element (slot 5).
void ResetScreenElements(void)
{
    ScreenElement** p = (ScreenElement**)g_screenElements;
    s32 n = 0x24;
    do {
        n--;
        ScreenElement* o = *p;
        o->vt->reset(o);
        p++;
    } while (n >= 0);
}

// Lets each shown screen element that has a queueing slot (10) queue its draw;
// QueueScreenElementDraws calls it.
void QueueEachScreenElementDraw(void)
{
    s32 n = 0x24;
    ScreenElement** p = (ScreenElement**)g_screenElements;
    do {
        ScreenElement* o = *p;
        p++;
        n--;
        if (o->mode != 0) {
            void (*fn)(ScreenElement*) = o->vt->m10;
            if (fn != 0) {
                fn(o);
            }
        }
    } while (n >= 0);
}

// Draws every screen element that is on (slot 9), then the screen fade and the cycling glyph
// element.
void DrawScreenElements(void)
{
    s32 i;
    for (i = 0; i < 0x25; i++) {
        ScreenElement* p = ((ScreenElement**)g_screenElements)[i];
        if (p->mode != 0) {
            p->vt->draw(p);
        }
    }
    DrawScreenFade((ScreenFade*)g_screenFade);
    DrawCyclingGlyphElement((CyclingGlyphElement*)&g_cyclingGlyphElement);
}

// Sets up a screen element from its placement record number: slide times of 0.25, the default
// clock, its size, and its position at the hidden spot.
void InitScreenElement(ScreenElement* self, s32 index)
{
    self->place = (T217D_Place*)((u8*)&g_elementPlaces + index * 20);
    self->outTime = 0.25f;
    self->inTime = 0.25f;
    self->clock = (f32*)g_elapsedTime;
    self->index = index;
    SetScreenElementSize(self, self->w, self->h);
    self->x = self->hiddenX;
    self->y = self->hiddenY;
}
