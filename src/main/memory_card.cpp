// SPDX-License-Identifier: CC0-1.0
// The file from 0x18B580 to 0x18D410: the background job (include/background_job.h) and the
// memory card (include/memory_card.h): the background job the card's calls run on (a thread of
// its own), the card object and its states, the save files (the directory, its icon and header,
// the three slots) and the wrappers of the card library's calls, each finished through
// FinishMemoryCardCall. Its name is ours, after the card.
#include "common.h"
#include "pause_menu_page.h"
#include "asm_functions.h"
#include "asm_func.h"
#include "memory_card.h"
#include "thread_params.h"
#include "background_job.h"
#include "game_clock.h"
#include "game_progress.h"
#include "screen_element.h"
#include "buffered_stream.h"
#include "key_id.h"
#include "key_record.h"
#include "functions/disc_access.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/memory_card_client.h"
#include "functions/pair_controller.h"
#include "functions/state_walker.h"
#include "functions/text_format.h"
#include "functions/buffered_stream.h"

// The icon file icon.sys: the magic it starts with (g_iconSysMagic), an icon file's name, and the
// whole 0x3C4-byte header (the title's line break, the background colours, the lights and the
// three icon files' names).
struct IconSysMagic {
    s32 magic;
    u8 terminator;
};

struct IconFileName {
    u8 name[8];
};

struct IconSysHeader {
    s32 magic;
    u8 magicTerminator;     // 0x004: the 0 after the magic "PS2D", copied with it from g_iconSysMagic
    s16 titleBreakOffset;
    u8 pad08[4];
    s32 backgroundAlpha;
    s32 backgroundColor0Red;
    s32 backgroundColor0Green;
    s32 backgroundColor0Blue;
    u8 pad1C[4];
    s32 backgroundColor1Red;
    s32 backgroundColor1Green;
    s32 backgroundColor1Blue;
    u8 pad2C[4];
    s32 backgroundColor2Red;
    s32 backgroundColor2Green;
    s32 backgroundColor2Blue;
    u8 pad3C[4];
    s32 backgroundColor3Red;
    s32 backgroundColor3Green;
    s32 backgroundColor3Blue;
    u8 pad4C[4];
    s32 lightDir1X;
    f32 lightDir1Y;
    f32 lightDir1Z;
    u8 pad5C[4];
    f32 lightDir2X;
    f32 lightDir2Y;
    f32 lightDir2Z;
    u8 pad6C[4];
    f32 lightDir3X;
    f32 lightDir3Y;
    f32 lightDir3Z;
    u8 pad7C[4];
    f32 lightColor1Red;
    f32 lightColor1Green;
    f32 lightColor1Blue;
    u8 pad8C[4];
    f32 lightColor2Red;
    s32 lightColor2Green;
    f32 lightColor2Blue;
    u8 pad9C[4];
    f32 lightColor3Red;
    f32 lightColor3Green;
    f32 lightColor3Blue;
    u8 padAC[4];
    f32 ambientRed;
    f32 ambientGreen;
    f32 ambientBlue;
    u8 padBC[4];
    u8 pad0C0[0x104 - 0xC0];
    IconFileName listIconName;
    u8 pad10C[0x144 - 0x10C];
    IconFileName copyIconName;
    u8 pad14C[0x184 - 0x14C];
    IconFileName deleteIconName;
    u8 pad18C[0x3C4 - 0x18C];
};

// A directory entry as the card returns it (0x40 bytes): two times, the size, the attributes
// and the name at 0x20 (ListMemoryCardDirectory reads 0x480 bytes of them).
struct CardDirEntry {
    u8 pad0[1];
    u8 createdSecond;
    u8 createdMinute;
    u8 createdHour;
    u8 createdDay;
    u8 createdMonth;
    u16 createdYear;
    u8 pad3[1];
    u8 modifiedSecond;
    u8 modifiedMinute;
    u8 modifiedHour;
    u8 modifiedDay;
    u8 modifiedMonth;
    u16 modifiedYear;
    s32 size;
    u16 attributes;
    u8 pad2[0x20 - 0x16];
    u8 sub20[0x10];
};

// What ConvertMemoryCardDirEntry makes of one (0x5C bytes): the name, the size at 0x44, the
// flags at 0x48 and the two times.
struct CardFileInfo {
    u8 pad0[0x44];
    s32 size;               // 0x44: the size
    union {
        s32 flags;          // 0x48: the attributes, rearranged
        struct {
            u8 pad48[2];
            u8 createdMonth; // 0x4A
            u8 createdDay;  // 0x4B
        };
    };
    u16 createdYear;
    u8 createdHour;
    u8 createdMinute;
    u8 createdSecond;
    u8 pad3[1];
    u8 modifiedMonth;
    u8 modifiedDay;
    u16 modifiedYear;
    u8 modifiedHour;
    u8 modifiedMinute;
    u8 modifiedSecond;
};

// A file info record's modification time, as CompareMemoryCardEntryTimes reads it.
struct CardEntryTimes {
    u8 pad00[0x52];
    u8 modifiedMonth;       // 0x52
    u8 modifiedDay;         // 0x53
    u16 modifiedYear;       // 0x54
    u8 modifiedHour;        // 0x56
    u8 modifiedMinute;      // 0x57
    u8 modifiedSecond;      // 0x58
};

// Two words a card call gives back: SyncCardRequest's command and result, or a file's handle and
// the count written (CreateMemoryCardFile).
struct CardCallResult { s32 id; s32 value; };

// The 16 bytes GetKeyedDataSize hands GetKeyIdSecond: a KeyId and two words it leaves alone.
struct KeyIdSlot { KeyId id; s32 w8; s32 wC; };

// A save file's name ("/%s/%s%d" and the like), built on the stack.
struct CardFileName {
    char path[0x50];
};

// The first words of a save image (a GameProgress) as WriteMemoryCardSlotFile stamps it.
struct ProgressHeader { s32 type; s32 size; s32 handle; };

extern u8 g_backgroundJobThread[];
extern u8 g_backgroundJobStack[];
extern u8 g_globalPointer[];
extern const u32 g_memoryCardIconKey[8];
extern u8 g_cardDirectoryBuffer[];
extern u8 g_cardDirectoryPath[];

extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" s32 AwaitSemaphore(s32 sema);
extern "C" s32 PostSemaphore(s32 sema);
s32 EndOwnThread();
s32 MakeThread(ThreadParams* param);
void SetThreadPriority(s32 thread, s32 b);
void SetPauseMenuLayerPage(PauseMenu* self, s32 a, s32 b);

void InitBackgroundJob(BackgroundJob* self);
void StartBackgroundJob(BackgroundJob* job, void* fn, void* arg);
void WaitForBackgroundJob(BackgroundJob* job);
s32 IsBackgroundJobRunning(BackgroundJob* p);
s32 ClassifyMemoryCardCallResult(s32 value);
s32 ClassifyMemoryCardSyncResult(s32 value);
s32 MapMemoryCardErrorCode(s32 call, s32 result);
s32 SyncMemoryCardResult(s32 noWait, s32 call, s32* out);
s32 FinishMemoryCardCall(s32 value, s32 call, s32* out);
void InitMemoryCard(MemoryCard* self, s32 port, s32 slot);
s32 CompareMemoryCardEntryTimes(void* lhs, void* rhs);
void SetMemoryCardState(MemoryCard* self, s32 value);
void SetMemoryCardDisplayMode(MemoryCard* self, s32 value);
s32 LoadMemoryCardSaveSlots(void* self);
s32 SaveGameToMemoryCardSlot(MemoryCard* self);
s32 ListMemoryCardDirectory(void* owner, u8* path, s32 maxCount, u8* infos, s32* count);
s32 CheckMemoryCardFileExists(void* owner, void* path, void* infoOut);
s32 WriteMemoryCardSaveHeader(void* owner, void* path, void* infoOut);
s32 WriteMemoryCardIcon(void* self, const char* dir);
s32 WriteMemoryCardKeyedFile(void* self, const char* dir, void* key, const char* name);
s32 ReadMemoryCardSlotFile(void* owner, void* path, GameProgress* out, void* info);
s32 WriteMemoryCardSlotFile(void* owner, void* name, void* state);
s32 WriteMemoryCardSlot(void* owner, void* path, void* infoOut, void* a3);
s32 PollMemoryCard(MemoryCard* o);
s32 GetMemoryCardFreeBytes(void* owner, s32* path);
s32 FormatMemoryCard(void* p);
s32 CreateMemoryCardDirectory(void* p, void* value);
s32 OpenMemoryCardFile(void* p, const char* name, s32 mode, s32* fd);
s32 CloseMemoryCardFile(void* owner, s32 fd);
s32 ReadMemoryCardFile(void* owner, s32 fd, void* buf, s32 size, s32* got);
s32 WriteMemoryCardFile(void* owner, s32 fd, const void* data, s32 n, s32* got);
s32 CreateMemoryCardFile(void* self, void* code, void* data, s32 version);

MemoryCard g_memoryCard = {};
BackgroundJob g_backgroundJob = {0};

// Starts the card client, the background job and the global memory card object (port 0, slot 0).
void InitMemoryCardSystem(void)
{
    InitMemoryCardClient();
    InitBackgroundJob(&g_backgroundJob);
    InitMemoryCard(&g_memoryCard, 0, 0);
}

// Creates the job's lock semaphore (count 1) and sets no thread and result 0x22.
void InitBackgroundJob(BackgroundJob* self)
{
    s32 r = CreateLockSemaphore(1, 1);
    self->semaphore = r; self->thread = -1; self->result = 0x22;
}

// The background thread's entry: waits for the job's semaphore, runs the job, stores its result,
// clears the job and thread, posts the semaphore and ends the thread.
void RunBackgroundJob()
{
    AwaitSemaphore(g_backgroundJob.semaphore);
    BackgroundJob* o = &g_backgroundJob;
    s32 r = o->job(o->arg);
    o->result = r;
    *(s32*)g_backgroundJobThread = -1;
    o->thread = -1;
    o->arg = 0;
    o->job = 0;
    PostSemaphore(g_backgroundJob.semaphore);
    EndOwnThread();
}

// Waits for the previous job, then runs fn(arg) on a new thread (priority 3, 0x4000-byte stack)
// through RunBackgroundJob; the job's result starts as 0x20 (running).
void StartBackgroundJob(BackgroundJob* job, void* fn, void* arg)
{
    ThreadParams param;
    WaitForBackgroundJob(job);
    job->job = (s32 (*)(void*))fn;
    job->arg = arg;
    job->result = 0x20;
    FillMemory(&param, 0, 0x30);
    param.entry = RunBackgroundJob;
    param.stack = g_backgroundJobStack;
    param.stackSize = 0x4000;
    param.gp = g_globalPointer;
    param.priority = 3;
    job->thread = MakeThread(&param);
    *(s32*)g_backgroundJobThread = job->thread;
    RunThread(job->thread, job);
}

// When a job is running, raises its thread's priority to 1, then waits for the job's semaphore and
// posts it again.
void WaitForBackgroundJob(BackgroundJob* job)
{
    if (IsBackgroundJobRunning(&g_backgroundJob)) {
        SetThreadPriority(job->thread, 1);
    }
    AwaitSemaphore(job->semaphore);
    PostSemaphore(job->semaphore);
}

// True while the job has a thread (its thread id is not -1).
s32 IsBackgroundJobRunning(BackgroundJob* p)
{
    return *(s32*)((char*)p + 4) != -1;
}

// Converts a card directory entry into the game's file info record: the name and size, the
// attribute bits moved to the game's flag bits, and the creation and modification times.
void ConvertMemoryCardDirEntry(CardDirEntry* entry, CardFileInfo* info)
{
    FillMemory(info, 0, 0x5C);
    CopyString(info, (const char*)entry->sub20);
    info->size = entry->size;
    if (entry->attributes & 0x1) {
        info->flags |= 0x1;
    }
    if (entry->attributes & 0x2) {
        info->flags |= 0x2;
    }
    if (entry->attributes & 0x4) {
        info->flags |= 0x4;
    }
    if (entry->attributes & 0x8) {
        info->flags |= 0x8;
    }
    if (entry->attributes & 0x20) {
        info->flags |= 0x10;
    }
    if (entry->attributes & 0x80) {
        info->flags |= 0x20;
    }
    if (entry->attributes & 0x800) {
        info->flags |= 0x40;
    }
    if (entry->attributes & 0x1000) {
        info->flags |= 0x80;
    }
    info->createdMonth = entry->createdMonth;
    info->createdDay = entry->createdDay;
    info->createdYear = entry->createdYear;
    info->createdHour = entry->createdHour;
    info->createdMinute = entry->createdMinute;
    info->createdSecond = entry->createdSecond;
    info->modifiedMonth = entry->modifiedMonth;
    info->modifiedDay = entry->modifiedDay;
    info->modifiedYear = entry->modifiedYear;
    info->modifiedHour = entry->modifiedHour;
    info->modifiedMinute = entry->modifiedMinute;
    info->modifiedSecond = entry->modifiedSecond;
}

// Maps a card call's immediate result to a code: 0 to 29 (pending, to be waited for), positive to
// 30, negative to 31.
s32 ClassifyMemoryCardCallResult(s32 value)
{
    if (value == 0) return 29;
    if (value > 0) return 30;
    return 31;
}

// Maps a sync call's raw result to a code: 0 to 32, 1 to 33, -1 to 34, anything else 31.
s32 ClassifyMemoryCardSyncResult(s32 value)
{
    switch (value) {
    case 0: return 32;
    case 1: return 33;
    case -1: return 34;
    default: return 31;
    }
}

struct ErrorCodeTail
{
    static s32 Get(s32 result, s32 code, s32 limit)
    {
        s32 r = code;
        if (result >= limit) r = 31;
        return r;
    }
};

// Turns the result of a memory card library call into the game's own error code, by which call
// it was (1 to 21): 0 or a non-negative result is success (0), a few results (-2, -3, -4, -5 and
// others) have codes of their own per call, and the remaining negative ones go through
// ErrorCodeTail. Unknown calls give 31.
s32 MapMemoryCardErrorCode(s32 call, s32 result)
{
    s32 r;
    switch (call) {
    // The card info call
    case 1:
        switch (result) {
        case 0: return 0;
        case -1: return 9;
        case -2: return 10;
        case -5: return 11;
        }
        return ErrorCodeTail::Get(result, 11, -9);
    // Opening a file
    case 2:
        switch (result) {
        case -2: return 12;
        case -3: return 1;
        case -4: return 13;
        case -5: return 6;
        case -7: return 25;
        }
        if (result >= 0) return 0;
        return ErrorCodeTail::Get(result, 11, -9);
    // Closing a file
    case 3:
        switch (result) {
        case 0: return 0;
        case -2: return 12;
        case -4: return 16;
        }
        return ErrorCodeTail::Get(result, 11, -9);
    case 4:
        switch (result) {
        case -2: return 12;
        case -4: return 16;
        }
        if (result >= 0) return 0;
        return ErrorCodeTail::Get(result, 11, -9);
    // Reading a file
    case 5:
        switch (result) {
        case -2: return 12;
        case -4: return 16;
        case -5: return 17;
        }
        if (result >= 0) return 0;
        return ErrorCodeTail::Get(result, 11, -9);
    // Writing a file
    case 6:
        switch (result) {
        case -2: return 12;
        case -3: return 1;
        case -4: return 16;
        case -5: return 18;
        case -8: return 26;
        }
        if (result >= 0) return 0;
        return ErrorCodeTail::Get(result, 11, -9);
    case 10:
        switch (result) {
        case 0: return 0;
        case -2: return 12;
        case -4: return 16;
        }
        return ErrorCodeTail::Get(result, 11, -9);
    // Making a directory
    case 11:
        switch (result) {
        case 0: return 0;
        case -2: return 12;
        case -3: return 1;
        case -4: return 24;
        }
        return ErrorCodeTail::Get(result, 11, -9);
    case 12:
        switch (result) {
        case 0: return 0;
        case -2: return 12;
        case -4: return 21;
        }
        return ErrorCodeTail::Get(result, 11, -9);
    // Reading a directory
    case 13:
        switch (result) {
        case -2: return 12;
        case -4: return 21;
        }
        if (result >= 0) return 0;
        return ErrorCodeTail::Get(result, 11, -9);
    case 14:
        switch (result) {
        case 0: return 0;
        case -2: return 12;
        case -4: return 22;
        }
        return ErrorCodeTail::Get(result, 11, -9);
    case 15:
        switch (result) {
        case 0: return 0;
        case -2: return 12;
        case -4: return 14;
        case -5: return 19;
        case -6: return 23;
        }
        return ErrorCodeTail::Get(result, 11, -9);
    // Formatting
    case 16:
        r = 0;
        if (result != 0) return ErrorCodeTail::Get(result, 4, 0);
        break;
    case 17:
        r = 0;
        if (result != 0) return ErrorCodeTail::Get(result, 5, 0);
        break;
    // Asking for the space a path needs
    case 18:
        switch (result) {
        case -2: return 12;
        }
        if (result >= 0) return 0;
        return ErrorCodeTail::Get(result, 11, -9);
    case 19:
        switch (result) {
        case 0: return 0;
        case -2: return 12;
        case -4: return 22;
        }
        return ErrorCodeTail::Get(result, 11, -9);
    case 20:
        switch (result) {
        case 0: return 0;
        case -403: return 35;
        }
        return 31;
    case 21:
        if (result >= 0) return 0;
        if ((u32)(result + 100) < 100) return 31;
        return ErrorCodeTail::Get(result, 30, -99);
    default:
        r = 31;
        break;
    }
    return r;
}

// Waits for (or, with noWait, polls) the card call's result; *out gets its value and an error
// result 0x21 is mapped to a code by MapMemoryCardErrorCode for the call number.
s32 SyncMemoryCardResult(s32 noWait, s32 call, s32* out)
{
    CardCallResult callResult;
    s32 r = ClassifyMemoryCardSyncResult(SyncCardRequest(noWait, &callResult.id, &callResult.value));
    if (out) {
        *out = callResult.value;
    }
    if (r == 0x21) {
        r = MapMemoryCardErrorCode(call, callResult.value);
    }
    return r;
}

// Classifies the result of a card call and, when it is still pending (29), waits for it with
// SyncMemoryCardResult.
s32 FinishMemoryCardCall(s32 value, s32 call, s32* out)
{
    s32 result = ClassifyMemoryCardCallResult(value);
    if (result == 29)
        result = SyncMemoryCardResult(0, call, out);
    return result;
}

// Clears a card object (0x4F50 bytes), sets state -1, target state 0, display mode 0 and its port
// and slot.
void InitMemoryCard(MemoryCard* self, s32 port, s32 slot)
{
    FillMemory(self, 0, 0x4F50);
    self->state = -1;
    self->targetState = 0;
    SetMemoryCardDisplayMode(self, 0);
    self->port = port;
    self->slot = slot;
    self->newestSlotBits = 0;
    self->saveSlotBits = 0;
}

// The memory card object's per-frame update: while no background job runs it moves to the target
// state (SetMemoryCardState) or, at the next poll time, starts a card poll job. In display mode 1,
// 0.3 s after the state was entered, it puts the pause menu on the page for that state (pages 3, 4,
// 7 and 10 for states 1 to 4, or 0x15 and 0x20 while saving or in an error).
void UpdateMemoryCard(MemoryCard* self)
{
    if (IsBackgroundJobRunning(&g_backgroundJob) != 0) return;
    if (self->state == self->targetState) {
        if (self->nextPollTime <= g_gameClock.elapsed)
            StartBackgroundJob(&g_backgroundJob, (void*)PollMemoryCard, self);
    } else {
        SetMemoryCardState(self, self->targetState);
    }
    if (IsBackgroundJobRunning(&g_backgroundJob) != 0) return;
    if (self->displayMode == 1 && g_gameClock.elapsed - self->stateTime >= 0.3f) {
        if (self->saveSlotBits != 0) {
            if (self->state != 5) SetPauseMenuLayerPage(&g_pauseMenuElement, 1, PAUSE_MENU_PAGE_CARD_REMOVED);
        } else if (g_pauseMenuElement.open != 0 && g_pauseMenuElement.want[0] == 0x11) {
            if (self->state != 5) SetPauseMenuLayerPage(&g_pauseMenuElement, 1, PAUSE_MENU_PAGE_INSERT_CARD_WITH_SAVE);
        } else {
            switch (self->state) {
            case 1: SetPauseMenuLayerPage(&g_pauseMenuElement, 1, PAUSE_MENU_PAGE_NO_MEMORY_CARD); break;
            case 2: SetPauseMenuLayerPage(&g_pauseMenuElement, 1, PAUSE_MENU_PAGE_CARD_UNFORMATTED); break;
            case 3: SetPauseMenuLayerPage(&g_pauseMenuElement, 1, PAUSE_MENU_PAGE_NO_SAVE_FILE); break;
            case 4: SetPauseMenuLayerPage(&g_pauseMenuElement, 1, PAUSE_MENU_PAGE_CARD_FULL); break;
            }
        }
    }
}

// Compares two file info records (CardFileInfo) by their modification times: the year, then the
// month, day, hour, minute and second in turn; the first difference is the result.
s32 CompareMemoryCardEntryTimes(void* lhs, void* rhs)
{
    CardEntryTimes* l = (CardEntryTimes*)lhs;
    CardEntryTimes* r = (CardEntryTimes*)rhs;
    s32 difference = l->modifiedYear - r->modifiedYear;
    if (difference) return difference;
    difference = l->modifiedMonth - r->modifiedMonth;
    if (difference) return difference;
    difference = l->modifiedDay - r->modifiedDay;
    if (difference) return difference;
    difference = l->modifiedHour - r->modifiedHour;
    if (difference) return difference;
    difference = l->modifiedMinute - r->modifiedMinute;
    if (difference) return difference;
    return l->modifiedSecond - r->modifiedSecond;
}

// Changes the memory card object's state (0 to 5): states 0 and 1 start a card poll job, 3 starts
// the job that loads the save slots, and 5 picks the newest of the three slots (newestSlot), resetting
// empty ones. Leaving state 5 clears that pick.
void SetMemoryCardState(MemoryCard* self, s32 value)
{
    s32 old = self->state;
    s32 n;
    if (value == old) return;
    if (old == 5) self->newestSlot = 0;
    // States 0 and 1 poll the card, state 3 loads the save slots
    if (value == 3) goto c420;
    if (value < 4) goto small;
    if (value == 5) goto loop;
    goto store;
small:
    if (value >= 2) goto store;
    if (value < 0) goto store;
    StartBackgroundJob(&g_backgroundJob, (void*)PollMemoryCard, self);
    goto store;
c420:
    StartBackgroundJob(&g_backgroundJob, (void*)LoadMemoryCardSaveSlots, self);
    goto store;
    // State 5 (slots loaded): the newest slot with a play time is picked, empty ones reset
loop: {
    CardSlot* e;
    CardSlot* p = (CardSlot*)self->slots[0].info;
    e = (CardSlot*)(self->newestSlot = &self->slots[0]);
    n = 2;
    do {
        if (e->totalTime != 0.0f) {
            s32 r = CompareMemoryCardEntryTimes(((CardSlot*)self->newestSlot)->info, p);
            if (r < 0) self->newestSlot = e;
        } else {
            ResetGameProgress((GameProgress*)e);
        }
        p++;
        e++;
    } while (--n >= 0);
}

store:
    self->state = value;
    self->stateTime = g_gameClock.elapsed;
}

// Changes the display mode and notes the time; mode 2 also clears the save-wanted flag.
void SetMemoryCardDisplayMode(MemoryCard* self, s32 value)
{
    if (value != self->displayMode) {
        if (value == 2) self->saveSlotBits = 0;
        self->displayMode = value;
        self->displayModeTime = g_gameClock.elapsed;
    }
}

// The background job that formats the card: target state 3 on success, 2 on an error.
s32 RunMemoryCardFormatJob(MemoryCard* self)
{
    s32 r = FormatMemoryCard(self);
    if (r != 0) {
        self->targetState = 2;
    } else {
        self->targetState = 3;
    }
    return r;
}

// Unmasks a key record's two words into a key id and gives back its second part when the key is
// set, else 0.
s32 GetKeyedDataSize(KeyRecord* self)
{
    KeyIdSlot key;
    s32 flag;
    ClearKeyId(&key.id);
    if (self == 0) {
        flag = 0;
    } else {
        s32 x = self->wordB ^ self->maskB;
        key.id.first = self->wordA ^ self->maskA;
        key.id.second = x;
        flag = x != 0;
    }
    if (flag != 0) {
        return GetKeyIdSecond((KeyId*)&key);
    }
    return 0;
}

// The save files' names, in the order retail's .rodata holds them.
extern const char g_cardRootPath[8] = "/";
extern const char g_saveDirectoryPath[24] = "/BASCUS-97198YAOTWTD!";
extern const char g_saveFilePath[48] = "/BASCUS-97198YAOTWTD!/BASCUS-97198YAOTWTD!";
extern const char g_saveTitle[16] = "Sly Cooper";
extern const char g_saveSlotPathFormat[16] = "/%s/%s%d";
extern const char g_saveDirectoryName[24] = "BASCUS-97198YAOTWTD!";
extern const char g_saveSlotBaseName[8] = "save";

// Creates the game's save on the card: checks the card has the blocks needed (the directory, the
// icon files and three 0x15-block slots), then makes the directory, the title file, the icon header
// and icon, and the three slot files from the object's three slots, and finally raises the target
// state to 5. Gives 1 when the card is too full, or the first card error.
s32 CreateMemoryCardSaveFiles(MemoryCard* self)
{
    char name[0x50];
    s32 info[4];
    s32 r = FinishMemoryCardCall(RequestCardSpaceForPath(self->port, self->slot, g_cardRootPath), 0x12, info);
    if (r != 0) return r;
    // Refuse a card without the blocks the save needs
    s32 need = info[0] == 0 ? 2 : 1;
    s32 sz = GetKeyedDataSize((KeyRecord*)g_memoryCardIconKey);
    need += 5;
    need += (sz + 1023) / 1024;
    need += 0x15;
    if (self->freeBlocks < need) return 1;
    // The directory, the title, icon header and icon files, then the three slots
    const char* dir = g_saveDirectoryPath;
    r = CreateMemoryCardDirectory(self, (void*)dir);
    if (r == 0) {
        const char* title = g_saveTitle;
        r = CreateMemoryCardFile(self, (void*)g_saveFilePath, (void*)title, 10);
        if (r == 0) {
            r = WriteMemoryCardSaveHeader(self, (void*)dir, (void*)title);
            if (r == 0) {
                r = WriteMemoryCardIcon(self, dir);
                if (r == 0) {
                    for (s32 i = 0; i < 3; i++) {
                        FormatToString(name, g_saveSlotPathFormat, g_saveDirectoryName, g_saveSlotBaseName, i + 1);
                        r = WriteMemoryCardSlot(self, name, &self->slots[i], self->slots[i].info);
                        if (r != 0) return r;
                    }
                    if (self->targetState < 5) self->targetState = 5;
                }
            }
        }
    }
    return r;
}

// The background job that reads the save directory and its three slots into the object: with no
// save directory it asks for state 4 (card full) when under 0xC400 bytes are free and gives 0xE;
// otherwise it reads each slot file (ReadMemoryCardSlotFile) and raises the target state to 5.
s32 LoadMemoryCardSaveSlots(void* card)
{
    MemoryCard* self = (MemoryCard*)card;
    CardFileName buf;
    s32 r;
    s32 n;
    s32 entryCount;
    s32 freeBytes;

    r = FinishMemoryCardCall(ReadCardDirectory(self->port, self->slot, g_saveDirectoryPath, 0, -1, 0), 0xD, &entryCount);
    if (entryCount <= 0) {
        GetMemoryCardFreeBytes(self, &freeBytes);
        if (freeBytes <= 0xC3FF) {
            self->targetState = 4;
        }
        return 0xE;
    }
    n = 0;
    if (r == 0) {
        for (; r == 0 && n < 3; n++) {
            FormatToString((char*)&buf, g_saveSlotPathFormat, g_saveDirectoryName, g_saveSlotBaseName, n + 1);
            (void)ReadMemoryCardSlotFile(self, &buf, &self->slots[n].data, self->slots[n].info);
        }
        if (r == 0 && self->targetState < 5) {
            self->targetState = 5;
        }
    }
    return r;
}

// Copies the loaded save image into the global save data and applies its pad-pattern setting; gives
// back 0x2C when no image was loaded, else 0.
s32 ApplyMemoryCardImage(MemoryCard* self)
{
    if (self->image == 0) {
        return 0x2C;
    }
    *g_saveData = *self->image;
    ApplyPadPatternSetting(g_saveData);
    return 0;
}

// Saves the game to the slot chosen (saveSlotBytes): applies the pad setting, copies the save data into the
// slot's record, works out the slot's number and writes its file. Gives 0x2C when no slot is
// chosen.
s32 SaveGameToMemoryCardSlot(MemoryCard* self)
{
    CardFileName buf;
    s32 n;

    if (self->saveSlotBytes == 0) {
        return 0x2C;
    }
    ApplyPadPatternSetting(g_saveData);
    *(GameProgress*)self->saveSlotBytes = *(GameProgress*)(*(u8**)&g_saveData);
    n = (s32)self->saveSlotBytes - 0x30;
    n = n - (s32)self;
    n = n * 0x26FFD927;
    n = (n >> 2) + 1;
    FormatToString((char*)&buf, g_saveSlotPathFormat, g_saveDirectoryName, g_saveSlotBaseName, n);
    return WriteMemoryCardSlotFile(self, &buf, self->saveSlotBytes);
}

// Writes the save slot whose data pickedSlotBits (pickedSlot) points to: builds the slot's file name from its number (its
// index in the slot array), then writes it with WriteMemoryCardSlot; 0x2C when no slot is selected.
s32 WriteSelectedMemoryCardSlot(MemoryCard* self)
{
    CardFileName buf;
    s32 picked = self->pickedSlotBits;
    s32 n;
    s32 slotData;

    if (picked == 0) {
        return 0x2C;
    }
    n = picked - 0x30;
    n = n - (s32)self;
    n = n * 0x26FFD927;
    n = (n >> 2) + 1;
    FormatToString((char*)&buf, g_saveSlotPathFormat, g_saveDirectoryName, g_saveSlotBaseName, n);
    slotData = self->pickedSlotBits;
    return WriteMemoryCardSlot(self, &buf, (void*)slotData, (void*)(slotData + 0x1A00));
}

// When a save is wanted (saveSlot), either opens the pause menu's page 0x14 when the save option bit
// 0x100 is not set, or starts SaveGameToMemoryCardSlot as a background job and shows the cycling
// glyph.
void StartMemoryCardSave(MemoryCard* self)
{
    if (self->saveSlotBits != 0) {
        if ((g_saveData->optionFlags & 0x100) == 0) {
            g_pauseMenuElement.stage = -1;
            SetPauseMenuLayerPage(&g_pauseMenuElement, 1, PAUSE_MENU_PAGE_AUTOSAVE_NOTICE);
        } else {
            StartBackgroundJob(&g_backgroundJob, (void*)SaveGameToMemoryCardSlot, self);
            CyclingGlyphElement* obj = &g_cyclingGlyphElement;
            ((S32P*)&obj->flag)->v = 0;
            obj->vt->show(obj);
        }
    }
}

// Lists a card directory: the entries of path (or, with none, of the previous path, continuing
// that listing), at most maxCount of them (under 0x13), are converted into the file info records at
// infos and their count is stored in *count. Gives 0x25 for too big a count and 0xD for a path over
// 0x40 characters.
s32 ListMemoryCardDirectory(void* owner, u8* path, s32 maxCount, u8* infos, s32* count)
{
    MemoryCard* card = (MemoryCard*)owner;
    s32 flag;
    s32 r;
    u8* info;
    s32 i;
    u8* buf;
    if (maxCount >= 0x13) {
        return 0x25;
    }
    if (path != 0) {
        if ((u32)GetStringLength((const char*)path) >= 0x41) {
            return 0xD;
        }
        CopyString(g_cardDirectoryPath, (const char*)path);
        flag = 0;
    } else {
        flag = 1;
        path = g_cardDirectoryPath;
    }
    buf = g_cardDirectoryBuffer;
    FillMemory(buf, 0, 0x480);
    r = FinishMemoryCardCall(ReadCardDirectory(card->port, card->slot, (const char*)path, flag, maxCount, buf), 0xD, count);
    if (r != 0) {
        return r;
    }
    i = 0;
    if (*count > 0) {
        info = infos;
        do {
            ConvertMemoryCardDirEntry((CardDirEntry*)buf, (CardFileInfo*)info);
            i++;
            info += 0x5C;
            buf += 0x40;
        } while (i < *count);
    }
    return 0;
}

// Lists the directory for a name: 0 when exactly one entry is found, else 14 (or the listing's
// error).
s32 CheckMemoryCardFileExists(void* owner, void* path, void* infoOut)
{
    s32 count;
    s32 result = ListMemoryCardDirectory(owner, (u8*)path, 1, (u8*)infoOut, &count);
    if (result != 0)
        return result;
    return count == 1 ? 0 : 14;
}

LINKER_REMNANT(func_0018C9F8);

// The header and icon files' names.
extern const IconSysMagic g_iconSysMagic = { 0x44325350, 0 };
extern const char g_iconFileName[8] = "sly.ico";
extern const char g_pathJoinFormat[8] = "%s/%s";
extern const char g_iconSysFileName[24] = "icon.sys";

// Writes the save's icon header file (the one named g_iconSysFileName) into directory dir on the
// card: a 0x3C4-byte record with the title (title, converted to character codes, line break at 0x20),
// the background colours, the lights, and the three icon file names.
s32 WriteMemoryCardSaveHeader(void* owner, void* dir, void* title)
{
    IconSysHeader header;
    CardFileName buf;
    (void)FillMemory(&header, 0, 0x3C4);
    header.magic = ((IconSysMagic*)&g_iconSysMagic)->magic;
    header.magicTerminator = ((IconSysMagic*)&g_iconSysMagic)->terminator;
    header.titleBreakOffset = 0x20;
    header.backgroundAlpha = 0x60;
    header.backgroundColor0Red = 0;
    header.backgroundColor0Green = 0x87;
    header.backgroundColor0Blue = 0xFF;
    header.backgroundColor1Red = 0;
    header.backgroundColor1Green = 0x29;
    header.backgroundColor1Blue = 0x6F;
    header.backgroundColor2Red = 0;
    header.backgroundColor2Green = 0x29;
    header.backgroundColor2Blue = 0x6F;
    header.backgroundColor3Red = 0;
    header.backgroundColor3Green = 0x87;
    header.backgroundColor3Blue = 0xFF;
    header.lightDir1X = 0;
    header.lightDir1Y = 0.5f;
    header.lightDir1Z = -0.5f;
    header.lightDir2X = 0.5f;
    header.lightDir2Y = -0.4f;
    header.lightDir2Z = 0.1f;
    header.lightDir3X = -0.5f;
    header.lightDir3Y = 0.5f;
    header.lightDir3Z = 0.5f;
    header.lightColor1Red = 0.14f;
    header.lightColor1Green = 0.03f;
    header.lightColor1Blue = 0.48f;
    header.lightColor2Red = 0.33f;
    header.lightColor2Green = 0;
    header.lightColor2Blue = 0.33f;
    header.lightColor3Red = 0.14f;
    header.lightColor3Green = 0.14f;
    header.lightColor3Blue = 0.38f;
    header.ambientRed = 0.5f;
    header.ambientGreen = 0.5f;
    header.ambientBlue = 0.5f;
    ConvertStringToCharCodes((u8*)title, (u16*)((u8*)&header + 0xC0));
    header.listIconName = (*(IconFileName*)&g_iconFileName);
    header.copyIconName = (*(IconFileName*)&g_iconFileName);
    header.deleteIconName = (*(IconFileName*)&g_iconFileName);
    FormatToString(buf.path, g_pathJoinFormat, dir, g_iconSysFileName);
    return CreateMemoryCardFile(owner, &buf, &header, 0x3C4);
}

// Writes the icon file into the save directory, with the icon key and file name.
s32 WriteMemoryCardIcon(void* self, const char* dir)
{
    return WriteMemoryCardKeyedFile(self, dir, (void*)g_memoryCardIconKey, g_iconFileName);
}

struct KeyIdFromRecord : KeyId {
    s32 Set(KeyRecord* key)
    {
        s32 has;
        ClearKeyId(this);
        if (!key) {
            has = 0;
        } else {
            s32 t = key->wordB ^ key->maskB;
            second = t;
            first = key->wordA ^ key->maskA;
            has = t != 0;
        }
        return has;
    }
};

// Copies the file the key record names (read through a buffered stream, 0x1000 bytes at a time)
// into a new file called name in directory dir on the card. Gives 0 or the card error code (0x27
// when the key cannot be opened, 7 on a short write).
s32 WriteMemoryCardKeyedFile(void* self, const char* dir, void* keyRecord, const char* name)
{
    KeyRecord* key = (KeyRecord*)keyRecord;
    char text[0x50];
    BufferedStream obj;
    KeyIdFromRecord pair;
    u8 data[0x1000];
    s32 code;
    s32 got;
    s32 status;

    // Open the new card file and the keyed file, then copy 4 KiB at a time
    PushBackMemoryMark();
    code = -1;
    (void)InitBufferedStream(&obj, 0x8040, (u8*)AllocateBackMemory(0x8040), 0);
    FormatToString(text, g_pathJoinFormat, dir, name);
    status = OpenMemoryCardFile(self, text, 0x202, &code);
    if (status == 0) {
        if (!pair.Set(key) || !OpenBufferedSectorStreamRange(&obj, &pair)) {
            status = 0x27;
        } else {
            s32 left = obj.totalSize;
            while (left > 0) {
                s32 n = 0x1000;
                if (left <= 0xFFF) n = left;
                ReadBufferedStreamBytes(&obj, n, data);
                status = WriteMemoryCardFile(self, code, data, n, &got);
                if (status) goto done;
                left -= got;
                if (got != n) { status = 7; goto done; }
            }
            status = 0;
        }
    done:
        CloseBufferedStream(&obj);
        s32 r = CloseMemoryCardFile(self, code);
        if (status == 0) status = r;
        PopBackMemoryMark();
    }
    DestroyBufferedStream(&obj, 2);
    return status;
}

// Reads one save slot file into *out (a game progress record, reset first): the file must exist, be
// a plain file and be exactly 0x1A00 bytes, and its type must be 18 with matching size and
// checksum. Gives 0 or a card error code (20 not a save file, 28 wrong size or type, 27 bad
// checksum, 8 short read); the file's info goes to infoOut when given.
s32 ReadMemoryCardSlotFile(void* owner, void* path, GameProgress* out, void* infoOut)
{
    CardFileInfo* info = (CardFileInfo*)infoOut;
    CardFileInfo scratchInfo;
    GameProgress buf;
    s32 handle = -1;
    s32 got;
    s32 r;
    s32 size;
    if (info == 0) info = &scratchInfo;
    FillMemory(info, 0, 0x5C);
    ResetGameProgress(out);
    r = CheckMemoryCardFileExists(owner, path, info);
    if (r != 0) return r;
    if ((info->flags & 0xD4) != 4) return 20;
    size = info->size;
    if (size != 0x1A00) return 28;
    r = OpenMemoryCardFile(owner, (const char*)path, 1, &handle);
    if (r != 0) return r;
    r = ReadMemoryCardFile(owner, handle, &buf, 0x1A00, &got);
    if (r == 0) {
        r = 8;
        if (got == size) {
            if (buf.type != 18 || buf.size != got) r = 28;
            else if (buf.sum != ChecksumGameProgress(&buf)) r = 27;
            else {
                *out = buf;
                r = 0;
            }
        }
    }
    CloseMemoryCardFile(owner, handle);
    return r;
}

// Marks the progress block as type 18, size 0x1A00, stores its checksum and creates the card file
// from it.
s32 WriteMemoryCardSlotFile(void* owner, void* name, void* progress)
{
    ProgressHeader* state = (ProgressHeader*)progress;
    state->type = 18;
    state->size = 0x1A00;
    return CreateMemoryCardFile(owner, name,
        (state->handle = ChecksumGameProgress((GameProgress*)state), state), 0x1A00);
}

// Resets the game progress at progress, writes the slot file and then checks that it is on the card
// (into infoOut, or a scratch entry when infoOut is 0); gives back the first error.
s32 WriteMemoryCardSlot(void* owner, void* path, void* progress, void* infoOut)
{
    u8 scratchInfo[0x60];
    ResetGameProgress((GameProgress*)progress);
    if (infoOut == 0) infoOut = scratchInfo;
    s32 result = WriteMemoryCardSlotFile(owner, path, (ProgressHeader*)progress);
    if (result != 0) return result;
    return CheckMemoryCardFileExists(owner, path, infoOut);
}

// Asks the card for its info and sets the target state from the answer: 1 for results 9 and 11
// (reported as 11), 2 for 10, 12 and for a card that has no formatted flag, 3 once the card is
// formatted. Schedules the next poll 0.3 s later.
s32 PollMemoryCard(MemoryCard* self)
{
    s32 r = FinishMemoryCardCall(GetCardInfo(self->port, self->slot, &self->cardType, &self->freeBlocks, &self->formatted), 1, 0);
    switch (r) {
    // No card
    case 9:
    case 11:
        self->targetState = 1;
        r = 11;
        break;
    // An unformatted card
    case 10:
    case 12:
        self->targetState = 2;
        r = 12;
        break;
    // A card answered: formatted or not
    case 0:
        if (self->formatted != 0) {
            if (self->targetState < 3)
                self->targetState = 3;
            else
                break;
        } else
            self->targetState = 2;
        break;
    }
    self->nextPollTime = g_gameClock.elapsed + 0.3f;
    return r;
}

// Reads the card info; *bytesOut gets the free space in bytes (free blocks times 1024), or 0 on an
// error.
// Result 9 counts as success and 10 maps to 12.
s32 GetMemoryCardFreeBytes(void* owner, s32* bytesOut)
{
    MemoryCard* card = (MemoryCard*)owner;
    s32 result = FinishMemoryCardCall(GetCardInfo(card->port, card->slot, &card->cardType, &card->freeBlocks, &card->formatted), 1, 0);
    switch (result) {
    case 9: result = 0; break;
    case 10: result = 12; break;
    }
    if (result == 0) { *bytesOut = card->freeBlocks << 10; } else { *bytesOut = 0; }
    return result;
}

// Starts a format of the card and waits for it (call 0x10).
s32 FormatMemoryCard(void* owner)
{
    s32 result = RequestCardFormat(*(s32*)((char*)owner + 4), *(s32*)((char*)owner + 8));
    return FinishMemoryCardCall(result, 0x10, 0);
}

// Makes a directory on the card (call 0xB); an already-exists result (0x18) counts as success.
s32 CreateMemoryCardDirectory(void* owner, void* path)
{
    s32 result = FinishMemoryCardCall(MakeCardDirectory(*(s32*)((char*)owner + 4), *(s32*)((char*)owner + 8), (const char*)path), 0xB, 0);
    return result == 0x18 ? 0 : result;
}

// Opens a file on the card's port and slot; the file handle goes to *fd. Call number 2.
s32 OpenMemoryCardFile(void* owner, const char* name, s32 mode, s32* fd)
{
    return FinishMemoryCardCall(OpenCardFile(*(s32*)((char*)owner + 4), *(s32*)((char*)owner + 8), name, mode), 2, fd);
}

// Closes an open file (call 3).
s32 CloseMemoryCardFile(void* owner, s32 fd)
{
    return FinishMemoryCardCall(CloseCardFile(fd), 3, 0);
}

LINKER_REMNANT(func_0018D2E0);

// Reads size bytes from an open file; *got is the count read. Call number 5.
s32 ReadMemoryCardFile(void* owner, s32 fd, void* buf, s32 size, s32* got)
{
    return FinishMemoryCardCall(ReadCardFile(fd, buf, size), 5, got);
}

// Writes n bytes to an open file; *got is the count written. Call number 6.
s32 WriteMemoryCardFile(void* owner, s32 fd, const void* data, s32 n, s32* got)
{
    return FinishMemoryCardCall(WriteCardFile(fd, data, n), 6, got);
}

// Creates a file on the card (open with mode 514), writes size bytes of data and closes it;
// gives back the first error, or 7 when fewer bytes than that were written.
s32 CreateMemoryCardFile(void* self, void* path, void* data, s32 size)
{
    CardCallResult result;
    result.id = -1;
    s32 status = OpenMemoryCardFile(self, (const char*)path, 514, &result.id);
    if (status != 0) return status;
    status = WriteMemoryCardFile(self, result.id, data, size, &result.value);
    if (status == 0) status = result.value == size ? 0 : 7;
    CloseMemoryCardFile(self, result.id);
    return status;
}

LINKER_REMNANT(func_0018D408);
