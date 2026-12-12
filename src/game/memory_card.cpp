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

// The number each card client call records as the request in flight (g_cardRequestInFlight)
// before it sends it, which SyncCardRequest hands back and MapMemoryCardErrorCode reads a result by.
// Named after the client function of src/sdk/memory_card_client.cpp that records it;
// MapMemoryCardErrorCode also knows numbers no client function of this game sends (left numeric).
enum MemoryCardCall {
    MEMORY_CARD_CALL_GET_INFO = 1,          // GetCardInfo
    MEMORY_CARD_CALL_OPEN = 2,              // OpenCardFile
    MEMORY_CARD_CALL_CLOSE = 3,             // CloseCardFile
    MEMORY_CARD_CALL_READ = 5,              // ReadCardFile
    MEMORY_CARD_CALL_WRITE = 6,             // WriteCardFile
    MEMORY_CARD_CALL_MAKE_DIRECTORY = 11,   // MakeCardDirectory
    MEMORY_CARD_CALL_READ_DIRECTORY = 13,   // ReadCardDirectory
    MEMORY_CARD_CALL_FORMAT = 16,           // RequestCardFormat
    MEMORY_CARD_CALL_SPACE_FOR_PATH = 18    // RequestCardSpaceForPath
};

// The game's card result codes: what the functions of this file give back, and the background
// job's result while it runs a card job. Named from what this file's code does with them; codes
// that only MapMemoryCardErrorCode produces and nothing here tests stay numeric there.
enum MemoryCardResult {
    MEMORY_CARD_OK = 0,
    MEMORY_CARD_NO_SPACE = 1,           // CreateMemoryCardSaveFiles: too few free blocks for the save
    MEMORY_CARD_FORMAT_FAILED = 4,      // the format call's non-zero result (RunMemoryCardFormatJob)
    MEMORY_CARD_SHORT_WRITE = 7,        // fewer bytes written than asked
    MEMORY_CARD_SHORT_READ = 8,         // fewer bytes read than asked
    MEMORY_CARD_CHANGED_FORMATTED = 9,  // card info result -1: free space readable, but polled as no card
                                        // first ([inference] another, formatted card)
    MEMORY_CARD_CHANGED_UNFORMATTED = 10, // card info result -2: polled as unformatted ([inference] another card)
    MEMORY_CARD_NO_CARD = 11,           // PollMemoryCard's no-card answer (also most unlisted errors)
    MEMORY_CARD_UNFORMATTED = 12,       // PollMemoryCard's unformatted answer
    MEMORY_CARD_BAD_PATH = 13,          // ListMemoryCardDirectory: a path longer than 0x40 characters
    MEMORY_CARD_NOT_FOUND = 14,         // the file asked for is not exactly one directory entry
    MEMORY_CARD_NOT_A_SAVE = 20,        // a slot whose flags are not a save file's
    MEMORY_CARD_ALREADY_EXISTS = 24,    // CreateMemoryCardDirectory counts it as success [inference]
    MEMORY_CARD_BAD_CHECKSUM = 27,
    MEMORY_CARD_BAD_SAVE = 28,          // a slot of the wrong size or type
    MEMORY_CARD_PENDING = 29,           // the call was queued: wait for it with SyncMemoryCardResult
    MEMORY_CARD_IMMEDIATE = 30,         // a positive immediate result
    MEMORY_CARD_ERROR = 31,             // any other error
    MEMORY_CARD_SYNC_RUNNING = 32,      // the sync call: the request still runs (and a job's result while it runs)
    MEMORY_CARD_SYNC_DONE = 33,         // the sync call: finished, its value to be mapped by call
    MEMORY_CARD_SYNC_NO_REQUEST = 34,   // the sync call: nothing was asked (and a job's result before any job)
    MEMORY_CARD_TOO_MANY_ENTRIES = 0x25, // a directory listing asked for more entries than the buffer holds
    MEMORY_CARD_KEY_NOT_OPENED = 0x27,  // the keyed file to copy could not be opened
    MEMORY_CARD_NO_SLOT = 0x2C          // no save slot (or no loaded image) to work on
};

// A directory entry's attribute bits, and the game's flag bits ConvertMemoryCardDirEntry moves them
// to (the low four bits stay where they are). The meanings are [inference]: ReadMemoryCardSlotFile
// accepts a slot only with flag 0x4 set and 0x10, 0x40 and 0x80 clear.
enum CardAttribute {
    CARD_ATTRIBUTE_READ = 0x1,
    CARD_ATTRIBUTE_WRITE = 0x2,
    CARD_ATTRIBUTE_EXECUTE = 0x4,
    CARD_ATTRIBUTE_PROTECTED = 0x8,
    CARD_ATTRIBUTE_DIRECTORY = 0x20,
    CARD_ATTRIBUTE_CLOSED = 0x80,
    CARD_ATTRIBUTE_PS1 = 0x800,
    CARD_ATTRIBUTE_HIDDEN = 0x1000
};

enum CardFileFlag {
    CARD_FILE_READ = 0x1,
    CARD_FILE_WRITE = 0x2,
    CARD_FILE_EXECUTE = 0x4,
    CARD_FILE_PROTECTED = 0x8,
    CARD_FILE_DIRECTORY = 0x10,
    CARD_FILE_CLOSED = 0x20,
    CARD_FILE_PS1 = 0x40,
    CARD_FILE_HIDDEN = 0x80
};

// Open modes: the one ReadMemoryCardSlotFile reads with, the one the creating functions write
// with ([inference] the names).
#define CARD_OPEN_READ 0x1
#define CARD_OPEN_CREATE_WRITE 0x202

// The background job's thread: its stack, its priority, and the priority a waiter raises it to.
#define BACKGROUND_JOB_STACK_SIZE 0x4000
#define BACKGROUND_JOB_PRIORITY 3
#define BACKGROUND_JOB_URGENT_PRIORITY 1
#define NO_THREAD (-1)

// A save slot file: a whole GameProgress (its type GAME_PROGRESS_FORMAT, game_progress.h), and the
// card's 1 KiB block.
#define SAVE_SLOT_FILE_SIZE 0x1A00
#define CARD_BLOCK_SIZE 1024
// The blocks a save needs besides its keyed icon and the save directory's own entry in the root:
// 5 for the directory's files and entries, and 0x15 (7 each) for the three slots.
#define SAVE_FILE_BLOCKS 5
#define SAVE_SLOTS_BLOCKS 0x15
// The free space under which a card without the save directory counts as full: 49 KiB, the
// "49 KB of free space" the card pages ask for.
#define SAVE_MIN_FREE_BYTES 0xC400
// The seconds between two polls of the card, and before the state's dialog page opens.
#define MEMORY_CARD_POLL_INTERVAL 0.3f
#define MEMORY_CARD_PAGE_DELAY 0.3f
// The copy chunk of WriteMemoryCardKeyedFile.
#define KEYED_COPY_CHUNK 0x1000
// The longest directory path ListMemoryCardDirectory takes, and the most entries it lists.
#define CARD_DIRECTORY_PATH_MAX 0x40
#define CARD_DIRECTORY_MAX_ENTRIES 0x12
// The stride of the card's directory entries (CardDirEntry declares their first 0x30 bytes).
#define CARD_DIR_ENTRY_SIZE 0x40
// The card type PAL's PollMemoryCard accepts (any other counts as no card); [inference] a PS2 card.
#define CARD_TYPE_PS2 2

// The icon file icon.sys: the magic it starts with (g_iconSysMagic), an icon file's name, and the
// whole 0x3C4-byte header (the title's line break, the background colors, the lights and the
// three icon files' names).
struct IconSysMagic {
    s32 magic;
    u8 terminator;
};

struct IconFileName {
    char name[8];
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
    u16 title[0x22];        // 0x0C0: the title in character codes (ConvertStringToCharCodes)
    IconFileName listIconName;
    u8 pad10C[0x144 - 0x10C];
    IconFileName copyIconName;
    u8 pad14C[0x184 - 0x14C];
    IconFileName deleteIconName;
    u8 pad18C[0x3C4 - 0x18C];
};

typedef char check_IconSysHeader[sizeof(IconSysHeader) == 0x3C4 ? 1 : -1];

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
    u8 name[0x10];          // 0x20
};

typedef char check_CardDirEntry[sizeof(CardDirEntry) == 0x30 ? 1 : -1];

// Two words a card call gives back: SyncCardRequest's command and result, or a file's handle and
// the count written (CreateMemoryCardFile).
struct CardCallResult { s32 id; s32 value; };

// A key id filled from a key record: unmasks its two words and tells whether the key is set.
struct KeyIdFromRecord : KeyId {
    s32 Set(KeyRecord* key)
    {
        s32 isSet;
        ClearKeyId(this);
        if (!key) {
            isSet = 0;
        } else {
            s32 unmaskedSecond = key->wordB ^ key->maskB;
            second = unmaskedSecond;
            first = key->wordA ^ key->maskA;
            isSet = unmaskedSecond != 0;
        }
        return isSet;
    }
};

// A save file's name ("/%s/%s%d" and the like), built on the stack.
struct CardFileName {
    char path[0x50];
};

// The first words of a save image (a GameProgress) as WriteMemoryCardSlotFile stamps it.
struct ProgressHeader { s32 type; s32 size; s32 sum; };

// The running job's thread id (NO_THREAD when none).
extern s32 g_backgroundJobThread[];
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
void SetThreadPriority(s32 thread, s32 priority);
void SetPauseMenuLayerPage(PauseMenu* self, s32 layer, s32 page);

void InitBackgroundJob(BackgroundJob* self);
void StartBackgroundJob(BackgroundJob* job, void* fn, void* arg);
void WaitForBackgroundJob(BackgroundJob* job);
s32 IsBackgroundJobRunning(BackgroundJob* job);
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
s32 WriteMemoryCardSaveHeader(void* owner, void* dir, void* title);
s32 WriteMemoryCardIcon(void* self, const char* dir);
s32 WriteMemoryCardKeyedFile(void* self, const char* dir, void* key, const char* name);
s32 ReadMemoryCardSlotFile(void* owner, void* path, GameProgress* out, void* info);
s32 WriteMemoryCardSlotFile(void* owner, void* name, void* progress);
s32 WriteMemoryCardSlot(void* owner, void* path, void* progress, void* infoOut);
s32 PollMemoryCard(MemoryCard* self);
s32 GetMemoryCardFreeBytes(void* owner, s32* bytesOut);
s32 FormatMemoryCard(void* owner);
s32 CreateMemoryCardDirectory(void* owner, void* path);
s32 OpenMemoryCardFile(void* owner, const char* name, s32 mode, s32* fd);
s32 CloseMemoryCardFile(void* owner, s32 fd);
s32 ReadMemoryCardFile(void* owner, s32 fd, void* buf, s32 size, s32* got);
s32 WriteMemoryCardFile(void* owner, s32 fd, const void* data, s32 n, s32* got);
s32 CreateMemoryCardFile(void* self, void* path, void* data, s32 size);

MemoryCard g_memoryCard = {};
BackgroundJob g_backgroundJob = {0};

// Starts the card client, the background job and the global memory card object (port 0, slot 0).
void InitMemoryCardSystem(void)
{
    InitMemoryCardClient();
    InitBackgroundJob(&g_backgroundJob);
    InitMemoryCard(&g_memoryCard, 0, 0);
}

// Creates the job's lock semaphore (count 1); no thread runs and no job has been asked for yet.
void InitBackgroundJob(BackgroundJob* self)
{
    s32 semaphore = CreateLockSemaphore(1, 1);
    self->semaphore = semaphore;
    self->thread = NO_THREAD;
    self->result = MEMORY_CARD_SYNC_NO_REQUEST;
}

// The background thread's entry: waits for the job's semaphore, runs the job, stores its result,
// clears the job and thread, posts the semaphore and ends the thread.
void RunBackgroundJob()
{
    AwaitSemaphore(g_backgroundJob.semaphore);
    BackgroundJob* job = &g_backgroundJob;
    s32 result = job->job(job->arg);
    job->result = result;
    g_backgroundJobThread[0] = NO_THREAD;
    job->thread = NO_THREAD;
    job->arg = 0;
    job->job = 0;
    PostSemaphore(g_backgroundJob.semaphore);
    EndOwnThread();
}

// Waits for the previous job, then runs fn(arg) on a new thread of its own through
// RunBackgroundJob; the job's result reads "running" until it ends.
void StartBackgroundJob(BackgroundJob* job, void* fn, void* arg)
{
    ThreadParams param;
    WaitForBackgroundJob(job);
    job->job = (s32 (*)(void*))fn;
    job->arg = (MemoryCard*)arg;
    job->result = MEMORY_CARD_SYNC_RUNNING;
    FillMemory(&param, 0, sizeof(param));
    param.entry = RunBackgroundJob;
    param.stack = g_backgroundJobStack;
    param.stackSize = BACKGROUND_JOB_STACK_SIZE;
    param.gp = g_globalPointer;
    param.priority = BACKGROUND_JOB_PRIORITY;
    job->thread = MakeThread(&param);
    g_backgroundJobThread[0] = job->thread;
    RunThread(job->thread, job);
}

// Blocks until the running job (if any) ends: raises its thread's priority so it finishes first,
// then takes and gives back the job's semaphore.
void WaitForBackgroundJob(BackgroundJob* job)
{
    if (IsBackgroundJobRunning(&g_backgroundJob)) {
        SetThreadPriority(job->thread, BACKGROUND_JOB_URGENT_PRIORITY);
    }
    AwaitSemaphore(job->semaphore);
    PostSemaphore(job->semaphore);
}

// True while the job has a thread.
s32 IsBackgroundJobRunning(BackgroundJob* job)
{
    return job->thread != NO_THREAD;
}

// Converts a card directory entry into the game's file info record: the name and size, the
// attribute bits moved to the game's flag bits, and the creation and modification times.
void ConvertMemoryCardDirEntry(CardDirEntry* entry, CardFileInfo* info)
{
    FillMemory(info, 0, sizeof(CardFileInfo));
    CopyString(info, (const char*)entry->name);
    info->size = entry->size;
    if (entry->attributes & CARD_ATTRIBUTE_READ) {
        info->flags |= CARD_FILE_READ;
    }
    if (entry->attributes & CARD_ATTRIBUTE_WRITE) {
        info->flags |= CARD_FILE_WRITE;
    }
    if (entry->attributes & CARD_ATTRIBUTE_EXECUTE) {
        info->flags |= CARD_FILE_EXECUTE;
    }
    if (entry->attributes & CARD_ATTRIBUTE_PROTECTED) {
        info->flags |= CARD_FILE_PROTECTED;
    }
    if (entry->attributes & CARD_ATTRIBUTE_DIRECTORY) {
        info->flags |= CARD_FILE_DIRECTORY;
    }
    if (entry->attributes & CARD_ATTRIBUTE_CLOSED) {
        info->flags |= CARD_FILE_CLOSED;
    }
    if (entry->attributes & CARD_ATTRIBUTE_PS1) {
        info->flags |= CARD_FILE_PS1;
    }
    if (entry->attributes & CARD_ATTRIBUTE_HIDDEN) {
        info->flags |= CARD_FILE_HIDDEN;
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

// Sorts a card call's immediate result: 0 means the call was queued and must be waited for, a
// positive value is an immediate answer, a negative one an error.
s32 ClassifyMemoryCardCallResult(s32 value)
{
    if (value == 0) return MEMORY_CARD_PENDING;
    if (value > 0) return MEMORY_CARD_IMMEDIATE;
    return MEMORY_CARD_ERROR;
}

// Sorts the sync call's raw result: 0 still running, 1 finished, -1 nothing asked, anything else an
// error.
s32 ClassifyMemoryCardSyncResult(s32 value)
{
    switch (value) {
    case 0: return MEMORY_CARD_SYNC_RUNNING;
    case 1: return MEMORY_CARD_SYNC_DONE;
    case -1: return MEMORY_CARD_SYNC_NO_REQUEST;
    default: return MEMORY_CARD_ERROR;
    }
}

// The code of a negative library result no case names: results at or above limit (the library's
// small error numbers) are a plain error, lower ones get code.
struct UnlistedCardError
{
    static s32 Code(s32 result, s32 code, s32 limit)
    {
        s32 mapped = code;
        if (result >= limit) mapped = MEMORY_CARD_ERROR;
        return mapped;
    }
};

// Turns the result of a memory card library call into the game's own result code, by which call
// it was: 0 or a non-negative result is success, a few negative results have codes of their own per
// call, and the remaining negative ones go through UnlistedCardError. Unknown calls give an error.
// Calls 4, 10, 12, 14, 15, 17 and 19 to 21 are numbers no client function of this game records, and
// the codes left numeric are ones nothing in this file tests.
s32 MapMemoryCardErrorCode(s32 call, s32 result)
{
    s32 code;
    switch (call) {
    case MEMORY_CARD_CALL_GET_INFO:
        switch (result) {
        case 0: return MEMORY_CARD_OK;
        case -1: return MEMORY_CARD_CHANGED_FORMATTED;
        case -2: return MEMORY_CARD_CHANGED_UNFORMATTED;
        case -5: return MEMORY_CARD_NO_CARD;
        }
        return UnlistedCardError::Code(result, MEMORY_CARD_NO_CARD, -9);
    case MEMORY_CARD_CALL_OPEN:
        switch (result) {
        case -2: return MEMORY_CARD_UNFORMATTED;
        case -3: return MEMORY_CARD_NO_SPACE;
        case -4: return MEMORY_CARD_BAD_PATH;
        case -5: return 6;
        case -7: return 25;
        }
        if (result >= 0) return MEMORY_CARD_OK;
        return UnlistedCardError::Code(result, MEMORY_CARD_NO_CARD, -9);
    case MEMORY_CARD_CALL_CLOSE:
        switch (result) {
        case 0: return MEMORY_CARD_OK;
        case -2: return MEMORY_CARD_UNFORMATTED;
        case -4: return 16;
        }
        return UnlistedCardError::Code(result, MEMORY_CARD_NO_CARD, -9);
    case 4:
        switch (result) {
        case -2: return MEMORY_CARD_UNFORMATTED;
        case -4: return 16;
        }
        if (result >= 0) return MEMORY_CARD_OK;
        return UnlistedCardError::Code(result, MEMORY_CARD_NO_CARD, -9);
    case MEMORY_CARD_CALL_READ:
        switch (result) {
        case -2: return MEMORY_CARD_UNFORMATTED;
        case -4: return 16;
        case -5: return 17;
        }
        if (result >= 0) return MEMORY_CARD_OK;
        return UnlistedCardError::Code(result, MEMORY_CARD_NO_CARD, -9);
    case MEMORY_CARD_CALL_WRITE:
        switch (result) {
        case -2: return MEMORY_CARD_UNFORMATTED;
        case -3: return MEMORY_CARD_NO_SPACE;
        case -4: return 16;
        case -5: return 18;
        case -8: return 26;
        }
        if (result >= 0) return MEMORY_CARD_OK;
        return UnlistedCardError::Code(result, MEMORY_CARD_NO_CARD, -9);
    case 10:
        switch (result) {
        case 0: return MEMORY_CARD_OK;
        case -2: return MEMORY_CARD_UNFORMATTED;
        case -4: return 16;
        }
        return UnlistedCardError::Code(result, MEMORY_CARD_NO_CARD, -9);
    case MEMORY_CARD_CALL_MAKE_DIRECTORY:
        switch (result) {
        case 0: return MEMORY_CARD_OK;
        case -2: return MEMORY_CARD_UNFORMATTED;
        case -3: return MEMORY_CARD_NO_SPACE;
        case -4: return MEMORY_CARD_ALREADY_EXISTS;
        }
        return UnlistedCardError::Code(result, MEMORY_CARD_NO_CARD, -9);
    case 12:
        switch (result) {
        case 0: return MEMORY_CARD_OK;
        case -2: return MEMORY_CARD_UNFORMATTED;
        case -4: return 21;
        }
        return UnlistedCardError::Code(result, MEMORY_CARD_NO_CARD, -9);
    case MEMORY_CARD_CALL_READ_DIRECTORY:
        switch (result) {
        case -2: return MEMORY_CARD_UNFORMATTED;
        case -4: return 21;
        }
        if (result >= 0) return MEMORY_CARD_OK;
        return UnlistedCardError::Code(result, MEMORY_CARD_NO_CARD, -9);
    case 14:
        switch (result) {
        case 0: return MEMORY_CARD_OK;
        case -2: return MEMORY_CARD_UNFORMATTED;
        case -4: return 22;
        }
        return UnlistedCardError::Code(result, MEMORY_CARD_NO_CARD, -9);
    case 15:
        switch (result) {
        case 0: return MEMORY_CARD_OK;
        case -2: return MEMORY_CARD_UNFORMATTED;
        case -4: return MEMORY_CARD_NOT_FOUND;
        case -5: return 19;
        case -6: return 23;
        }
        return UnlistedCardError::Code(result, MEMORY_CARD_NO_CARD, -9);
    // Formatting (and call 17) succeed on exactly 0.
    case MEMORY_CARD_CALL_FORMAT:
        code = MEMORY_CARD_OK;
        if (result != 0) return UnlistedCardError::Code(result, MEMORY_CARD_FORMAT_FAILED, 0);
        break;
    case 17:
        code = MEMORY_CARD_OK;
        if (result != 0) return UnlistedCardError::Code(result, 5, 0);
        break;
    case MEMORY_CARD_CALL_SPACE_FOR_PATH:
        switch (result) {
        case -2: return MEMORY_CARD_UNFORMATTED;
        }
        if (result >= 0) return MEMORY_CARD_OK;
        return UnlistedCardError::Code(result, MEMORY_CARD_NO_CARD, -9);
    case 19:
        switch (result) {
        case 0: return MEMORY_CARD_OK;
        case -2: return MEMORY_CARD_UNFORMATTED;
        case -4: return 22;
        }
        return UnlistedCardError::Code(result, MEMORY_CARD_NO_CARD, -9);
    case 20:
        switch (result) {
        case 0: return MEMORY_CARD_OK;
        case -403: return 35;
        }
        return MEMORY_CARD_ERROR;
    case 21:
        if (result >= 0) return MEMORY_CARD_OK;
        if ((u32)(result + 100) < 100) return MEMORY_CARD_ERROR;   // -100 to -1
        return UnlistedCardError::Code(result, MEMORY_CARD_IMMEDIATE, -99);
    default:
        code = MEMORY_CARD_ERROR;
        break;
    }
    return code;
}

// Waits for (or, with noWait, polls) the queued card call's result; *out gets its value, and a
// finished call's value is mapped to a result code by which call it was (MapMemoryCardErrorCode).
s32 SyncMemoryCardResult(s32 noWait, s32 call, s32* out)
{
    CardCallResult callResult;
    s32 result = ClassifyMemoryCardSyncResult(SyncCardRequest(noWait, &callResult.id, &callResult.value));
    if (out) {
        *out = callResult.value;
    }
    if (result == MEMORY_CARD_SYNC_DONE) {
        result = MapMemoryCardErrorCode(call, callResult.value);
    }
    return result;
}

// Finishes a card library call: sorts its immediate result and, when the call was queued, waits
// for it with SyncMemoryCardResult. Every card call of this file goes through it.
s32 FinishMemoryCardCall(s32 value, s32 call, s32* out)
{
    s32 result = ClassifyMemoryCardCallResult(value);
    if (result == MEMORY_CARD_PENDING)
        result = SyncMemoryCardResult(0, call, out);
    return result;
}

// Clears a card object and sets it up for the card in port and slot: no state yet, a poll wanted,
// no dialog and no save slot.
void InitMemoryCard(MemoryCard* self, s32 port, s32 slot)
{
    FillMemory(self, 0, sizeof(MemoryCard));
    self->state = MEMORY_CARD_STATE_NONE;
    self->targetState = MEMORY_CARD_STATE_CHECKING;
    SetMemoryCardDisplayMode(self, MEMORY_CARD_DISPLAY_OFF);
    self->port = port;
    self->slot = slot;
    self->newestSlot = 0;
    self->saveSlot = 0;
}

// The memory card object's per-frame update: while no background job runs it moves to the target
// state (SetMemoryCardState) or, at the next poll time, starts a card poll job. While the pause menu
// wants card reports, a moment after the state was entered, it opens the card dialog page for the
// state: the card was removed while a save slot is in use, a card with the save is wanted for the
// Load Game page, or no card, unformatted, no save file or full. (Layer 1 is the pause menu's card
// dialog layer.)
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
    if (self->displayMode == MEMORY_CARD_DISPLAY_REPORT && g_gameClock.elapsed - self->stateTime >= MEMORY_CARD_PAGE_DELAY) {
        if (self->saveSlot != 0) {
            if (self->state != MEMORY_CARD_STATE_SLOTS_LOADED) SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_CARD_REMOVED);
        } else if (g_pauseMenuElement.open != 0 && g_pauseMenuElement.want[PAUSE_MENU_LAYER_MENU] == PAUSE_MENU_PAGE_LOAD_GAME) {
            if (self->state != MEMORY_CARD_STATE_SLOTS_LOADED) SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_INSERT_CARD_WITH_SAVE);
        } else {
            switch (self->state) {
            case MEMORY_CARD_STATE_NO_CARD: SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NO_MEMORY_CARD); break;
            case MEMORY_CARD_STATE_UNFORMATTED: SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_CARD_UNFORMATTED); break;
            case MEMORY_CARD_STATE_FORMATTED: SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NO_SAVE_FILE); break;
            case MEMORY_CARD_STATE_FULL: SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_CARD_FULL); break;
            }
        }
    }
}

// Compares two file info records (CardFileInfo) by their modification times: the year, then the
// month, day, hour, minute and second in turn; the first difference is the result.
s32 CompareMemoryCardEntryTimes(void* lhs, void* rhs)
{
    CardFileInfo* left = (CardFileInfo*)lhs;
    CardFileInfo* right = (CardFileInfo*)rhs;
    s32 difference = left->modifiedYear - right->modifiedYear;
    if (difference) return difference;
    difference = left->modifiedMonth - right->modifiedMonth;
    if (difference) return difference;
    difference = left->modifiedDay - right->modifiedDay;
    if (difference) return difference;
    difference = left->modifiedHour - right->modifiedHour;
    if (difference) return difference;
    difference = left->modifiedMinute - right->modifiedMinute;
    if (difference) return difference;
    return left->modifiedSecond - right->modifiedSecond;
}

// Enters a new state: checking or no card starts a card poll job, a formatted card starts the
// job that loads the save slots, and loaded slots pick the slot whose file is newest (newestSlot):
// slot 0, replaced by each used slot whose file was written later; empty slots are reset. Leaving
// the loaded state clears that pick.
void SetMemoryCardState(MemoryCard* self, s32 state)
{
    s32 old = self->state;
    if (state == old) return;
    if (old == MEMORY_CARD_STATE_SLOTS_LOADED) self->newestSlot = 0;
    switch (state) {
    case MEMORY_CARD_STATE_CHECKING:
    case MEMORY_CARD_STATE_NO_CARD:
        StartBackgroundJob(&g_backgroundJob, (void*)PollMemoryCard, self);
        break;
    case MEMORY_CARD_STATE_FORMATTED:
        StartBackgroundJob(&g_backgroundJob, (void*)LoadMemoryCardSaveSlots, self);
        break;
    case MEMORY_CARD_STATE_SLOTS_LOADED:
        // Slot 0 first, then any used slot with a newer file; empty ones reset
        self->newestSlot = &self->slots[0];
        for (s32 i = 0; i < 3; i++) {
            CardSlot* slot = &self->slots[i];
            if (slot->data.totalTime != 0.0f) {
                if (CompareMemoryCardEntryTimes(&self->newestSlot->info, &slot->info) < 0) self->newestSlot = slot;
            } else {
                ResetGameProgress(&slot->data);
            }
        }
        break;
    }
    self->state = state;
    self->stateTime = g_gameClock.elapsed;
}

// Changes the display mode and notes the time; dismissing the dialog also forgets the save slot.
void SetMemoryCardDisplayMode(MemoryCard* self, s32 mode)
{
    if (mode != self->displayMode) {
        if (mode == MEMORY_CARD_DISPLAY_DISMISSED) self->saveSlot = 0;
        self->displayMode = mode;
        self->displayModeTime = g_gameClock.elapsed;
    }
}

// The background job that formats the card: a formatted card on success, still unformatted on an
// error.
s32 RunMemoryCardFormatJob(MemoryCard* self)
{
    s32 result = FormatMemoryCard(self);
    if (result != MEMORY_CARD_OK) {
        self->targetState = MEMORY_CARD_STATE_UNFORMATTED;
    } else {
        self->targetState = MEMORY_CARD_STATE_FORMATTED;
    }
    return result;
}

// The size of the data a key record names (GetKeyIdSecond of its unmasked key id), 0 for a missing
// or unset key.
s32 GetKeyedDataSize(KeyRecord* record)
{
    KeyIdFromRecord key;
    if (key.Set(record)) {
        return GetKeyIdSecond(&key);
    }
    return 0;
}

// The save files' names: the directory "/<SAVE_DIRECTORY_NAME>" is "BA" in US and "BE" in PAL
// ([inference] a region code), the disc's serial (US's SCUS-97198, PAL's SCES-50917) and the
// suffix "YAOTWTD!". In it are a file of the directory's own name holding the title (the game's
// name in each version), icon.sys, sly.ico and the slot files save1 to save3.
#ifdef VERSION_EU
#define SAVE_DIRECTORY_NAME "BESCES-50917YAOTWTD!"
#define SAVE_TITLE "Sly Raccoon"
#else
#define SAVE_DIRECTORY_NAME "BASCUS-97198YAOTWTD!"
#define SAVE_TITLE "Sly Cooper"
#endif
extern const char g_cardRootPath[8] = "/";
extern const char g_saveDirectoryPath[24] = "/" SAVE_DIRECTORY_NAME;
extern const char g_saveFilePath[48] = "/" SAVE_DIRECTORY_NAME "/" SAVE_DIRECTORY_NAME;
extern const char g_saveTitle[16] = SAVE_TITLE;
extern const char g_saveSlotPathFormat[16] = "/%s/%s%d";
extern const char g_saveDirectoryName[24] = SAVE_DIRECTORY_NAME;
extern const char g_saveSlotBaseName[8] = "save";

// Creates the game's save on the card: checks the card has the blocks needed, then makes the
// directory, the title file, the icon header (icon.sys) and icon (sly.ico), and the three slot files,
// each a fresh (reset) save, and finally asks for the loaded state. Gives MEMORY_CARD_NO_SPACE when
// the card is too full, or the first card error. The pause menu runs it as a background job after
// a format, or on "Yes" to its question about a missing save file.
s32 CreateMemoryCardSaveFiles(MemoryCard* self)
{
    char name[0x50];
    s32 freeEntries[4];
    s32 result = FinishMemoryCardCall(RequestCardSpaceForPath(self->port, self->slot, g_cardRootPath), MEMORY_CARD_CALL_SPACE_FOR_PATH, freeEntries);
    if (result != MEMORY_CARD_OK) return result;
    // Refuse a card without the blocks the save needs: one for the directory's entry in the root
    // (two when the space call finds no free entry there), the directory's files, the icon and the
    // three slots
    s32 needBlocks = freeEntries[0] == 0 ? 2 : 1;
    s32 iconSize = GetKeyedDataSize((KeyRecord*)g_memoryCardIconKey);
    needBlocks += SAVE_FILE_BLOCKS;
    needBlocks += (iconSize + CARD_BLOCK_SIZE - 1) / CARD_BLOCK_SIZE;
    needBlocks += SAVE_SLOTS_BLOCKS;
    if (self->freeBlocks < needBlocks) return MEMORY_CARD_NO_SPACE;
    // The directory, the title, icon header and icon files, then the three slots
    const char* dir = g_saveDirectoryPath;
    result = CreateMemoryCardDirectory(self, (void*)dir);
    if (result == MEMORY_CARD_OK) {
        const char* title = g_saveTitle;
        result = CreateMemoryCardFile(self, (void*)g_saveFilePath, (void*)title, sizeof(SAVE_TITLE) - 1);
        if (result == MEMORY_CARD_OK) {
            result = WriteMemoryCardSaveHeader(self, (void*)dir, (void*)title);
            if (result == MEMORY_CARD_OK) {
                result = WriteMemoryCardIcon(self, dir);
                if (result == MEMORY_CARD_OK) {
                    for (s32 i = 0; i < 3; i++) {
                        FormatToString(name, g_saveSlotPathFormat, g_saveDirectoryName, g_saveSlotBaseName, i + 1);
                        result = WriteMemoryCardSlot(self, name, &self->slots[i], &self->slots[i].info);
                        if (result != MEMORY_CARD_OK) return result;
                    }
                    if (self->targetState < MEMORY_CARD_STATE_SLOTS_LOADED) self->targetState = MEMORY_CARD_STATE_SLOTS_LOADED;
                }
            }
        }
    }
    return result;
}

// The background job that reads the save directory and its three slots into the object: with no
// save directory it gives MEMORY_CARD_NOT_FOUND, and asks for the full state when the card lacks the
// room to make one; otherwise it reads each slot file (ReadMemoryCardSlotFile; a slot that fails
// is left reset) and asks for the loaded state.
s32 LoadMemoryCardSaveSlots(void* card)
{
    MemoryCard* self = (MemoryCard*)card;
    CardFileName slotPath;
    s32 result;
    s32 slotIndex;
    s32 entryCount;
    s32 freeBytes;

    result = FinishMemoryCardCall(ReadCardDirectory(self->port, self->slot, g_saveDirectoryPath, 0, -1, 0), MEMORY_CARD_CALL_READ_DIRECTORY, &entryCount);
    if (entryCount <= 0) {
        GetMemoryCardFreeBytes(self, &freeBytes);
        if (freeBytes < SAVE_MIN_FREE_BYTES) {
            self->targetState = MEMORY_CARD_STATE_FULL;
        }
        return MEMORY_CARD_NOT_FOUND;
    }
    slotIndex = 0;
    if (result == MEMORY_CARD_OK) {
        for (; result == MEMORY_CARD_OK && slotIndex < 3; slotIndex++) {
            FormatToString(slotPath.path, g_saveSlotPathFormat, g_saveDirectoryName, g_saveSlotBaseName, slotIndex + 1);
            ReadMemoryCardSlotFile(self, &slotPath, &self->slots[slotIndex].data, &self->slots[slotIndex].info);
        }
        if (result == MEMORY_CARD_OK && self->targetState < MEMORY_CARD_STATE_SLOTS_LOADED) {
            self->targetState = MEMORY_CARD_STATE_SLOTS_LOADED;
        }
    }
    return result;
}

// Loads the chosen slot's save image into the global save data and applies its pad-pattern
// setting; gives MEMORY_CARD_NO_SLOT when no slot is chosen.
s32 ApplyMemoryCardImage(MemoryCard* self)
{
    if (self->saveSlot == 0) {
        return MEMORY_CARD_NO_SLOT;
    }
    *g_saveData = self->saveSlot->data;
    ApplyPadPatternSetting(g_saveData);
    return MEMORY_CARD_OK;
}

// Saves the game to the save slot (saveSlot): applies the pad setting, copies the save data into
// the slot's image and writes it to the slot's file ("save1" to "save3", by its place in slots).
// Gives MEMORY_CARD_NO_SLOT when no slot is chosen.
s32 SaveGameToMemoryCardSlot(MemoryCard* self)
{
    CardFileName slotPath;

    if (self->saveSlot == 0) {
        return MEMORY_CARD_NO_SLOT;
    }
    ApplyPadPatternSetting(g_saveData);
    self->saveSlot->data = *g_saveData;
    s32 slotNumber = self->saveSlot - self->slots + 1;
    FormatToString(slotPath.path, g_saveSlotPathFormat, g_saveDirectoryName, g_saveSlotBaseName, slotNumber);
    return WriteMemoryCardSlotFile(self, &slotPath, self->saveSlot);
}

// The erase job: writes a fresh (reset) save over the slot picked on the pause menu (pickedSlot),
// in the slot's file by its place in slots; MEMORY_CARD_NO_SLOT when no slot is picked.
s32 WriteSelectedMemoryCardSlot(MemoryCard* self)
{
    CardFileName slotPath;
    CardSlot* picked = self->pickedSlot;

    if (picked == 0) {
        return MEMORY_CARD_NO_SLOT;
    }
    s32 slotNumber = picked - self->slots + 1;
    FormatToString(slotPath.path, g_saveSlotPathFormat, g_saveDirectoryName, g_saveSlotBaseName, slotNumber);
    // The slot is read from the object again.
    CardSlot* slot = self->pickedSlot;
    return WriteMemoryCardSlot(self, &slotPath, slot, &slot->info);
}

// The autosave: when a save slot is in use, the first time opens the pause menu's autosave notice
// (with no page waiting on it, so its Cross starts the save itself); once the player has seen it,
// starts SaveGameToMemoryCardSlot as a background job and shows the saving icon (g_savingIconElement). Called on
// a treasure key, a vault's page (not the Police File), each boss beaten, a new best sprint time or
// the last sprint beaten, the hideout's first step sequence (sequences[0]), and after a change of
// level (RunPendingWorldLoad, when the slot's saved level differs).
// (Layer 1 is the pause menu's card dialog layer.)
void StartMemoryCardSave(MemoryCard* self)
{
    if (self->saveSlot != 0) {
        if ((g_saveData->optionFlags & GAME_OPTION_AUTOSAVE_NOTICE_SEEN) == 0) {
            g_pauseMenuElement.savePage = PAUSE_MENU_PAGE_NONE;
            SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_AUTOSAVE_NOTICE);
        } else {
            StartBackgroundJob(&g_backgroundJob, (void*)SaveGameToMemoryCardSlot, self);
            SavingIconElement* glyph = &g_savingIconElement;
            ((S32P*)&glyph->withLetterbox)->v = 0;
            glyph->vt->show(glyph);
        }
    }
}

// Lists a card directory into file info records: the entries of path (or, with none, the next
// entries of the previous path's listing), at most maxCount of them, each converted into a record
// at infos; *count gets their number. Gives MEMORY_CARD_TOO_MANY_ENTRIES for more entries than the
// buffer holds and MEMORY_CARD_BAD_PATH for too long a path.
s32 ListMemoryCardDirectory(void* owner, u8* path, s32 maxCount, u8* infos, s32* count)
{
    MemoryCard* card = (MemoryCard*)owner;
    s32 continueListing;
    s32 result;
    CardFileInfo* info;
    s32 i;
    u8* entry;
    if (maxCount > CARD_DIRECTORY_MAX_ENTRIES) {
        return MEMORY_CARD_TOO_MANY_ENTRIES;
    }
    if (path != 0) {
        if ((u32)GetStringLength((const char*)path) > CARD_DIRECTORY_PATH_MAX) {
            return MEMORY_CARD_BAD_PATH;
        }
        CopyString(g_cardDirectoryPath, (const char*)path);
        continueListing = 0;
    } else {
        continueListing = 1;
        path = g_cardDirectoryPath;
    }
    entry = g_cardDirectoryBuffer;
    FillMemory(entry, 0, CARD_DIRECTORY_MAX_ENTRIES * CARD_DIR_ENTRY_SIZE);
    result = FinishMemoryCardCall(ReadCardDirectory(card->port, card->slot, (const char*)path, continueListing, maxCount, entry), MEMORY_CARD_CALL_READ_DIRECTORY, count);
    if (result != MEMORY_CARD_OK) {
        return result;
    }
    i = 0;
    if (*count > 0) {
        info = (CardFileInfo*)infos;
        do {
            ConvertMemoryCardDirEntry((CardDirEntry*)entry, info);
            i++;
            info++;
            entry += CARD_DIR_ENTRY_SIZE;
        } while (i < *count);
    }
    return MEMORY_CARD_OK;
}

// Looks a file up by its path: MEMORY_CARD_OK when the listing finds exactly one entry (its record
// goes to infoOut), else MEMORY_CARD_NOT_FOUND or the listing's error.
s32 CheckMemoryCardFileExists(void* owner, void* path, void* infoOut)
{
    s32 count;
    s32 result = ListMemoryCardDirectory(owner, (u8*)path, 1, (u8*)infoOut, &count);
    if (result != MEMORY_CARD_OK)
        return result;
    return count == 1 ? MEMORY_CARD_OK : MEMORY_CARD_NOT_FOUND;
}

LINKER_REMNANT(func_0018C9F8);

// The header and icon files' names.
extern const IconSysMagic g_iconSysMagic = { 0x44325350, 0 };
extern const IconFileName g_iconFileName = { "sly.ico" };
extern const char g_pathJoinFormat[8] = "%s/%s";
extern const char g_iconSysFileName[24] = "icon.sys";

// Writes the save's icon header file (icon.sys) into directory dir on the card: the browser's
// record with the title (in character codes, its second line starting at character 16), the
// background colors and alpha, the three lights and the ambient color, and the icon file shown for
// the save in the list, while copying and while deleting (one icon for all three).
s32 WriteMemoryCardSaveHeader(void* owner, void* dir, void* title)
{
    IconSysHeader header;
    CardFileName headerPath;
    FillMemory(&header, 0, sizeof(header));
    header.magic = ((IconSysMagic*)&g_iconSysMagic)->magic;
    header.magicTerminator = ((IconSysMagic*)&g_iconSysMagic)->terminator;
    header.titleBreakOffset = 0x20;
    // A blue background: bright at the top corners, dark at the bottom ones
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
    // The lights' directions and colors, and the ambient light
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
    ConvertStringToCharCodes((u8*)title, header.title);
    header.listIconName = g_iconFileName;
    header.copyIconName = g_iconFileName;
    header.deleteIconName = g_iconFileName;
    FormatToString(headerPath.path, g_pathJoinFormat, dir, g_iconSysFileName);
    return CreateMemoryCardFile(owner, &headerPath, &header, sizeof(header));
}

// Writes the icon file into the save directory, with the icon key and file name.
s32 WriteMemoryCardIcon(void* self, const char* dir)
{
    return WriteMemoryCardKeyedFile(self, dir, (void*)g_memoryCardIconKey, g_iconFileName.name);
}

// Copies the file the key record names (read from the disc through a buffered stream in back
// memory, KEYED_COPY_CHUNK bytes at a time) into a new file called name in directory dir on the
// card. Gives MEMORY_CARD_OK or the card error (MEMORY_CARD_KEY_NOT_OPENED when the keyed file
// cannot be opened, MEMORY_CARD_SHORT_WRITE on a short write).
s32 WriteMemoryCardKeyedFile(void* self, const char* dir, void* keyRecord, const char* name)
{
    KeyRecord* key = (KeyRecord*)keyRecord;
    char path[0x50];
    BufferedStream stream;
    KeyIdFromRecord keyId;
    u8 chunk[KEYED_COPY_CHUNK];
    s32 fd;
    s32 written;
    s32 status;

    // Open the new card file and the keyed file, then copy a chunk at a time
    PushBackMemoryMark();
    fd = -1;
    InitBufferedStream(&stream, 0x8040, (u8*)AllocateBackMemory(0x8040), 0);
    FormatToString(path, g_pathJoinFormat, dir, name);
    status = OpenMemoryCardFile(self, path, CARD_OPEN_CREATE_WRITE, &fd);
    if (status == MEMORY_CARD_OK) {
        if (!keyId.Set(key) || !OpenBufferedSectorStreamRange(&stream, &keyId)) {
            status = MEMORY_CARD_KEY_NOT_OPENED;
        } else {
            // A failed or short write jumps past the "copied" status to the closing.
            s32 left = stream.totalSize;
            while (left > 0) {
                s32 chunkSize = KEYED_COPY_CHUNK;
                if (left < KEYED_COPY_CHUNK) chunkSize = left;
                ReadBufferedStreamBytes(&stream, chunkSize, chunk);
                status = WriteMemoryCardFile(self, fd, chunk, chunkSize, &written);
                if (status) goto done;
                left -= written;
                if (written != chunkSize) { status = MEMORY_CARD_SHORT_WRITE; goto done; }
            }
            status = MEMORY_CARD_OK;
        }
    done:
        // The card file is closed after a failed copy too
        CloseBufferedStream(&stream);
        s32 closeStatus = CloseMemoryCardFile(self, fd);
        if (status == MEMORY_CARD_OK) status = closeStatus;
        PopBackMemoryMark();
    }
    DestroyBufferedStream(&stream, 2);
    return status;
}

// Reads one save slot file into *out (a game progress record, reset first): the file must exist, be
// a plain file of exactly a slot's size, and hold a slot image (its type, size and checksum).
// Gives MEMORY_CARD_OK or the error (not a save, bad save, bad checksum, short read); the file's
// info goes to infoOut when given.
s32 ReadMemoryCardSlotFile(void* owner, void* path, GameProgress* out, void* infoOut)
{
    CardFileInfo* info = (CardFileInfo*)infoOut;
    CardFileInfo scratchInfo;
    GameProgress image;
    s32 fd = -1;
    s32 got;
    s32 result;
    s32 size;
    if (info == 0) info = &scratchInfo;
    FillMemory(info, 0, sizeof(CardFileInfo));
    ResetGameProgress(out);
    result = CheckMemoryCardFileExists(owner, path, info);
    if (result != MEMORY_CARD_OK) return result;
    // A visible file of this console's (not a directory, not a PS1 save, not hidden)
    if ((info->flags & (CARD_FILE_HIDDEN | CARD_FILE_PS1 | CARD_FILE_DIRECTORY | CARD_FILE_EXECUTE)) != CARD_FILE_EXECUTE)
        return MEMORY_CARD_NOT_A_SAVE;
    size = info->size;
    if (size != SAVE_SLOT_FILE_SIZE) return MEMORY_CARD_BAD_SAVE;
    result = OpenMemoryCardFile(owner, (const char*)path, CARD_OPEN_READ, &fd);
    if (result != MEMORY_CARD_OK) return result;
    result = ReadMemoryCardFile(owner, fd, &image, SAVE_SLOT_FILE_SIZE, &got);
    if (result == MEMORY_CARD_OK) {
        result = MEMORY_CARD_SHORT_READ;
        if (got == size) {
            if (image.type != GAME_PROGRESS_FORMAT || image.size != got) result = MEMORY_CARD_BAD_SAVE;
            else if (image.sum != ChecksumGameProgress(&image)) result = MEMORY_CARD_BAD_CHECKSUM;
            else {
                *out = image;
                result = MEMORY_CARD_OK;
            }
        }
    }
    CloseMemoryCardFile(owner, fd);
    return result;
}

// Stamps the progress block as a slot image (its type, size and checksum) and writes it as the
// card file name.
s32 WriteMemoryCardSlotFile(void* owner, void* name, void* progress)
{
    ProgressHeader* header = (ProgressHeader*)progress;
    header->type = GAME_PROGRESS_FORMAT;
    header->size = SAVE_SLOT_FILE_SIZE;
    header->sum = ChecksumGameProgress((GameProgress*)header);
    return CreateMemoryCardFile(owner, name, header, SAVE_SLOT_FILE_SIZE);
}

// Writes a fresh save into a slot: resets the game progress at progress, writes it as the slot
// file and then checks that it is on the card (its record into infoOut, or a scratch one when
// infoOut is 0); gives back the first error.
s32 WriteMemoryCardSlot(void* owner, void* path, void* progress, void* infoOut)
{
    u8 scratchInfo[0x60];
    ResetGameProgress((GameProgress*)progress);
    if (infoOut == 0) infoOut = scratchInfo;
    s32 result = WriteMemoryCardSlotFile(owner, path, (ProgressHeader*)progress);
    if (result != MEMORY_CARD_OK) return result;
    return CheckMemoryCardFileExists(owner, path, infoOut);
}

// The poll job: asks the card for its info and sets the target state from the answer (no card,
// unformatted, or formatted, which never lowers a later state), then schedules the next poll.
s32 PollMemoryCard(MemoryCard* self)
{
    s32 result = FinishMemoryCardCall(GetCardInfo(self->port, self->slot, &self->cardType, &self->freeBlocks, &self->formatted), MEMORY_CARD_CALL_GET_INFO, 0);
    switch (result) {
    // No card (a card swapped in counts as none until the next poll)
    case MEMORY_CARD_CHANGED_FORMATTED:
    case MEMORY_CARD_NO_CARD:
        self->targetState = MEMORY_CARD_STATE_NO_CARD;
        result = MEMORY_CARD_NO_CARD;
        break;
    // An unformatted card
    case MEMORY_CARD_CHANGED_UNFORMATTED:
    case MEMORY_CARD_UNFORMATTED:
        self->targetState = MEMORY_CARD_STATE_UNFORMATTED;
        result = MEMORY_CARD_UNFORMATTED;
        break;
    // The same card as before: formatted or not
    case MEMORY_CARD_OK:
        if (self->formatted != 0) {
            if (self->targetState < MEMORY_CARD_STATE_FORMATTED)
                self->targetState = MEMORY_CARD_STATE_FORMATTED;
        } else
            self->targetState = MEMORY_CARD_STATE_UNFORMATTED;
        break;
    }
#ifdef VERSION_EU
    // PAL: a card of another type (PS1 or PocketStation) is treated as no card
    if ((result == MEMORY_CARD_OK || result == MEMORY_CARD_UNFORMATTED) && self->cardType != CARD_TYPE_PS2) {
        self->targetState = MEMORY_CARD_STATE_NO_CARD;
        result = MEMORY_CARD_NO_CARD;
    }
#endif
    self->nextPollTime = g_gameClock.elapsed + MEMORY_CARD_POLL_INTERVAL;
    return result;
}

// Reads the card info; *bytesOut gets the free space in bytes, or 0 on an error. A newly inserted
// formatted card counts as success, a newly inserted unformatted one as unformatted.
s32 GetMemoryCardFreeBytes(void* owner, s32* bytesOut)
{
    MemoryCard* card = (MemoryCard*)owner;
    s32 result = FinishMemoryCardCall(GetCardInfo(card->port, card->slot, &card->cardType, &card->freeBlocks, &card->formatted), MEMORY_CARD_CALL_GET_INFO, 0);
    switch (result) {
    case MEMORY_CARD_CHANGED_FORMATTED: result = MEMORY_CARD_OK; break;
    case MEMORY_CARD_CHANGED_UNFORMATTED: result = MEMORY_CARD_UNFORMATTED; break;
    }
    if (result == MEMORY_CARD_OK) { *bytesOut = card->freeBlocks * CARD_BLOCK_SIZE; } else { *bytesOut = 0; }
    return result;
}

// Formats the card and waits for it.
s32 FormatMemoryCard(void* owner)
{
    MemoryCard* card = (MemoryCard*)owner;
    s32 result = RequestCardFormat(card->port, card->slot);
    return FinishMemoryCardCall(result, MEMORY_CARD_CALL_FORMAT, 0);
}

// Makes a directory on the card; one that already exists counts as success.
s32 CreateMemoryCardDirectory(void* owner, void* path)
{
    MemoryCard* card = (MemoryCard*)owner;
    s32 result = FinishMemoryCardCall(MakeCardDirectory(card->port, card->slot, (const char*)path), MEMORY_CARD_CALL_MAKE_DIRECTORY, 0);
    return result == MEMORY_CARD_ALREADY_EXISTS ? MEMORY_CARD_OK : result;
}

// Opens a file on the card's port and slot; the file handle goes to *fd.
s32 OpenMemoryCardFile(void* owner, const char* name, s32 mode, s32* fd)
{
    MemoryCard* card = (MemoryCard*)owner;
    return FinishMemoryCardCall(OpenCardFile(card->port, card->slot, name, mode), MEMORY_CARD_CALL_OPEN, fd);
}

// Closes an open file.
s32 CloseMemoryCardFile(void* owner, s32 fd)
{
    return FinishMemoryCardCall(CloseCardFile(fd), MEMORY_CARD_CALL_CLOSE, 0);
}

LINKER_REMNANT(func_0018D2E0);

// Reads size bytes from an open file; *got is the count read.
s32 ReadMemoryCardFile(void* owner, s32 fd, void* buf, s32 size, s32* got)
{
    return FinishMemoryCardCall(ReadCardFile(fd, buf, size), MEMORY_CARD_CALL_READ, got);
}

// Writes n bytes to an open file; *got is the count written.
s32 WriteMemoryCardFile(void* owner, s32 fd, const void* data, s32 n, s32* got)
{
    return FinishMemoryCardCall(WriteCardFile(fd, data, n), MEMORY_CARD_CALL_WRITE, got);
}

// Creates a file on the card, writes size bytes of data to it and closes it; gives back the first
// error, or MEMORY_CARD_SHORT_WRITE when fewer bytes than that were written.
s32 CreateMemoryCardFile(void* self, void* path, void* data, s32 size)
{
    CardCallResult file;
    file.id = -1;
    s32 status = OpenMemoryCardFile(self, (const char*)path, CARD_OPEN_CREATE_WRITE, &file.id);
    if (status != MEMORY_CARD_OK) return status;
    status = WriteMemoryCardFile(self, file.id, data, size, &file.value);
    if (status == MEMORY_CARD_OK) status = file.value == size ? MEMORY_CARD_OK : MEMORY_CARD_SHORT_WRITE;
    CloseMemoryCardFile(self, file.id);
    return status;
}

LINKER_REMNANT(func_0018D408);
