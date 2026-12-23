// SPDX-License-Identifier: CC0-1.0
// The memory card (memory_card.h) and the background job its calls run on (background_job.h).
//
// While the game shows a use for it, the card is polled a few times a second (UpdateMemoryCard). A card
// with the game's save directory has its three slots read into memory. Every call of the card library
// is finished through FinishMemoryCardCall, which waits for its result.
#include "common.h"
#include "unaligned_word.h"
#include "pause_menu_page.h"
#include "memory_card.h"
#include "thread_params.h"
#include "background_job.h"
#include "game_clock.h"
#include "game_progress.h"
#include "screen_element.h"
#include "buffered_stream.h"
#include "disc_file_range.h"
#include "disc_file_key.h"
#include "functions/disc_access.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/memory_card_client.h"
#include "functions/chest_hunt.h"
#include "functions/state_walker.h"
#include "functions/text_format.h"
#include "functions/buffered_stream.h"
#include "functions/pause_menu.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/memory_card.h"
#include "functions/memory_set.h"
#include "functions/screen_element_set.h"
#include "kernel_calls.h"
#include "link_symbols.h"

// The card library's calls the game makes, by the number SyncCardRequest reports for the one that runs.
enum MemoryCardCall {
    MEMORY_CARD_CALL_GET_INFO = 1,
    MEMORY_CARD_CALL_OPEN = 2,
    MEMORY_CARD_CALL_CLOSE = 3,
    MEMORY_CARD_CALL_READ = 5,
    MEMORY_CARD_CALL_WRITE = 6,
    MEMORY_CARD_CALL_MAKE_DIRECTORY = 11,
    MEMORY_CARD_CALL_READ_DIRECTORY = 13,
    MEMORY_CARD_CALL_FORMAT = 16,
    MEMORY_CARD_CALL_SPACE_FOR_PATH = 18
};

// The library's results of GetCardInfo. "Changed" is another card than at the last call.
enum CardInfoResult {
    CARD_INFO_RESULT_OK = 0,
    CARD_INFO_RESULT_CHANGED_FORMATTED = -1,
    CARD_INFO_RESULT_CHANGED_UNFORMATTED = -2,
    CARD_INFO_RESULT_NO_CARD = -5
};

// The attributes of a directory entry (CardDirEntry), and the flags the game keeps for them
// (CardFileInfo).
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

// The modes a card file is opened in.
#define CARD_OPEN_READ 0x1
#define CARD_OPEN_CREATE_WRITE 0x202

// The background job's thread, and the priority it gets once something waits for it.
#define BACKGROUND_JOB_STACK_SIZE 0x4000
#define BACKGROUND_JOB_PRIORITY 3
#define BACKGROUND_JOB_URGENT_PRIORITY 1
#define NO_THREAD (-1)

#define CARD_BLOCK_SIZE 1024
// The blocks the save directory's files take besides the icon: the directory with its title and
// icon.sys, and each slot.
#define SAVE_FILE_BLOCKS 5
#define SAVE_SLOT_BLOCKS 7
// The free space a card without a save must have: the "49 KB of free space" the pause menu asks for.
#define SAVE_MIN_FREE_BYTES (49 * CARD_BLOCK_SIZE)
// The seconds between two polls of the card, and from a change of its state to the dialog about it.
#define MEMORY_CARD_POLL_INTERVAL 0.3f
#define MEMORY_CARD_PAGE_DELAY 0.3f
// The bytes a disc file is copied to the card at a time, and the buffer it is read through.
#define KEYED_COPY_CHUNK 0x1000
#define KEYED_COPY_STREAM_BUFFER_SIZE 0x8040
#define CARD_DIRECTORY_PATH_MAX 64
#define CARD_DIRECTORY_MAX_ENTRIES 18
// The type of a PS2 card, where a PS1 card or a PocketStation has others (MemoryCard::cardType).
#define CARD_TYPE_PS2 2

// The icon header icon.sys of a save, which the console's browser reads: the title and where its second
// line starts, the background's four corners, three lights, and the icon shown in the list, while the
// save is copied and while it is deleted.
struct IconSysMagic {
    s32 magic;              // "PS2D"
    u8 terminator;
};

struct IconFileName {
    char name[8];
};

struct IconColor {
    s32 red;
    s32 green;
    s32 blue;
    u8 reserved[4];
};

struct IconLightVector {
    f32 x;                  // or red
    f32 y;                  // or green
    f32 z;                  // or blue
    u8 reserved[4];
};

struct IconFile {
    IconFileName name;
    u8 reserved[56];        // the rest of the name's 64 bytes
};

struct IconSysHeader {
    s32 magic;
    u8 magicTerminator;
    s16 titleBreakOffset;   // the bytes of the title's first line
    u8 reserved[4];
    s32 backgroundAlpha;
    IconColor backgroundColors[4];
    IconLightVector lightDirections[3];
    IconLightVector lightColors[3];
    IconLightVector ambientColor;
    u16 title[34];          // in the browser's character codes (ConvertStringToShiftJis)
    IconFile listIcon;
    IconFile copyIcon;
    IconFile deleteIcon;
    u8 reservedTail[512];
};

typedef char check_IconSysHeader[sizeof(IconSysHeader) == 0x3C4 ? 1 : -1];

// A directory entry as the card library lists it.
struct CardDirEntry {
    u8 createdReserved;
    u8 createdSecond;
    u8 createdMinute;
    u8 createdHour;
    u8 createdDay;
    u8 createdMonth;
    u16 createdYear;
    u8 modifiedReserved;
    u8 modifiedSecond;
    u8 modifiedMinute;
    u8 modifiedHour;
    u8 modifiedDay;
    u8 modifiedMonth;
    u16 modifiedYear;
    s32 size;
    u16 attributes;
    u8 reserved[10];
    char name[32];
};

typedef char check_CardDirEntry[sizeof(CardDirEntry) == 0x40 ? 1 : -1];

// A card call and its result, or a file and the bytes written to it.
struct CardCallResult { s32 id; s32 value; };

// The place on the disc of the file a key names.
struct KeyedFileRange : DiscFileRange {
    // Takes the place of the key's file. Returns whether the key names one.
    s32 Set(const DiscFileKey* key)
    {
        ClearDiscFileRange(this);
        if (!key) return 0;
        s32 unmaskedSize = key->maskedSize ^ key->sizeMask;
        size = unmaskedSize;
        sector = key->maskedSector ^ key->sectorMask;
        return unmaskedSize != 0;
    }
};

// The path of a file of the save.
struct CardFileName {
    char path[80];
};

u8 g_backgroundJobStack[BACKGROUND_JOB_STACK_SIZE] __attribute__((aligned(16)));
CardDirEntry g_cardDirectoryListing[CARD_DIRECTORY_MAX_ENTRIES] __attribute__((aligned(64)));
char g_cardDirectoryPath[80] __attribute__((aligned(64)));

MemoryCard g_memoryCard = {};
BackgroundJob g_backgroundJob = {0};

// Starts the card library, the background job and the card in the first slot (at start-up).
void InitMemoryCardSystem(void)
{
    InitMemoryCardClient();
    InitBackgroundJob(&g_backgroundJob);
    InitMemoryCard(&g_memoryCard, 0, 0);
}

// Sets up the background job, with none running.
void InitBackgroundJob(BackgroundJob* self)
{
    self->semaphore = CreateLockSemaphore(1, 1);
    self->thread = NO_THREAD;
    self->result = MEMORY_CARD_SYNC_NO_REQUEST;
}

// The background thread: runs the job and keeps its result.
void RunBackgroundJob()
{
    AwaitSemaphore(g_backgroundJob.semaphore);
    BackgroundJob* job = &g_backgroundJob;
    job->result = job->run(job->card);
    g_threadIds.backgroundJob = NO_THREAD;
    job->thread = NO_THREAD;
    job->card = NULL;
    job->run = NULL;
    PostSemaphore(g_backgroundJob.semaphore);
    EndOwnThread();
}

// Runs a job on the background thread, once the job before it has ended.
void StartBackgroundJob(BackgroundJob* job, MemoryCardJob run, MemoryCard* card)
{
    ThreadParams param;
    WaitForBackgroundJob(job);
    job->run = run;
    job->card = card;
    job->result = MEMORY_CARD_SYNC_RUNNING;
    FillMemory(&param, 0, sizeof(param));
    param.entry = RunBackgroundJob;
    param.stack = g_backgroundJobStack;
    param.stackSize = BACKGROUND_JOB_STACK_SIZE;
    param.gp = g_globalPointer;
    param.priority = BACKGROUND_JOB_PRIORITY;
    job->thread = MakeThread(&param);
    g_threadIds.backgroundJob = job->thread;
    RunThread(job->thread, job);
}

// Waits for the running job, if there is one, to end.
void WaitForBackgroundJob(BackgroundJob* job)
{
    if (IsBackgroundJobRunning(&g_backgroundJob)) {
        SetThreadPriority(job->thread, BACKGROUND_JOB_URGENT_PRIORITY);
    }
    AwaitSemaphore(job->semaphore);
    PostSemaphore(job->semaphore);
}

s32 IsBackgroundJobRunning(BackgroundJob* job)
{
    return job->thread != NO_THREAD;
}

// Makes a file's information from its directory entry.
void ConvertMemoryCardDirEntry(CardDirEntry* entry, CardFileInfo* info)
{
    FillMemory(info, 0, sizeof(CardFileInfo));
    CopyString(info, entry->name);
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

// Returns the MemoryCardResult for the value a card call returned: 0 means that the call runs, a positive
// value that it already has its result.
s32 ClassifyMemoryCardCallResult(s32 value)
{
    if (value == 0) return MEMORY_CARD_PENDING;
    if (value > 0) return MEMORY_CARD_IMMEDIATE;
    return MEMORY_CARD_ERROR;
}

// Returns the MemoryCardResult for what SyncCardRequest says of the call that runs.
s32 ClassifyMemoryCardSyncResult(s32 value)
{
    switch (value) {
    case 0: return MEMORY_CARD_SYNC_RUNNING;
    case 1: return MEMORY_CARD_SYNC_DONE;
    case -1: return MEMORY_CARD_SYNC_NO_REQUEST;
    default: return MEMORY_CARD_ERROR;
    }
}

// Returns the MemoryCardResult for a result that a call has no case for: code below the limit, else
// MEMORY_CARD_ERROR.
inline s32 UnlistedCardError(s32 result, s32 code, s32 limit)
{
    s32 mapped = code;
    if (result >= limit) mapped = MEMORY_CARD_ERROR;
    return mapped;
}

// Returns the MemoryCardResult for the library's result of a card call, whose meaning differs from call to
// call. The calls written as numbers are those the game does not make, and the results written as numbers
// are those it does not tell apart.
s32 MapMemoryCardErrorCode(s32 call, s32 result)
{
    s32 code;
    switch (call) {
    case MEMORY_CARD_CALL_GET_INFO:
        switch (result) {
        case CARD_INFO_RESULT_OK: return MEMORY_CARD_OK;
        case CARD_INFO_RESULT_CHANGED_FORMATTED: return MEMORY_CARD_CHANGED_FORMATTED;
        case CARD_INFO_RESULT_CHANGED_UNFORMATTED: return MEMORY_CARD_CHANGED_UNFORMATTED;
        case CARD_INFO_RESULT_NO_CARD: return MEMORY_CARD_NO_CARD;
        }
        return UnlistedCardError(result, MEMORY_CARD_NO_CARD, -9);
    case MEMORY_CARD_CALL_OPEN:
        switch (result) {
        case -2: return MEMORY_CARD_UNFORMATTED;
        case -3: return MEMORY_CARD_NO_SPACE;
        case -4: return MEMORY_CARD_BAD_PATH;
        case -5: return 6;
        case -7: return 25;
        }
        if (result >= 0) return MEMORY_CARD_OK;
        return UnlistedCardError(result, MEMORY_CARD_NO_CARD, -9);
    case MEMORY_CARD_CALL_CLOSE:
        switch (result) {
        case 0: return MEMORY_CARD_OK;
        case -2: return MEMORY_CARD_UNFORMATTED;
        case -4: return 16;
        }
        return UnlistedCardError(result, MEMORY_CARD_NO_CARD, -9);
    case 4:
        switch (result) {
        case -2: return MEMORY_CARD_UNFORMATTED;
        case -4: return 16;
        }
        if (result >= 0) return MEMORY_CARD_OK;
        return UnlistedCardError(result, MEMORY_CARD_NO_CARD, -9);
    case MEMORY_CARD_CALL_READ:
        switch (result) {
        case -2: return MEMORY_CARD_UNFORMATTED;
        case -4: return 16;
        case -5: return 17;
        }
        if (result >= 0) return MEMORY_CARD_OK;
        return UnlistedCardError(result, MEMORY_CARD_NO_CARD, -9);
    case MEMORY_CARD_CALL_WRITE:
        switch (result) {
        case -2: return MEMORY_CARD_UNFORMATTED;
        case -3: return MEMORY_CARD_NO_SPACE;
        case -4: return 16;
        case -5: return 18;
        case -8: return 26;
        }
        if (result >= 0) return MEMORY_CARD_OK;
        return UnlistedCardError(result, MEMORY_CARD_NO_CARD, -9);
    case 10:
        switch (result) {
        case 0: return MEMORY_CARD_OK;
        case -2: return MEMORY_CARD_UNFORMATTED;
        case -4: return 16;
        }
        return UnlistedCardError(result, MEMORY_CARD_NO_CARD, -9);
    case MEMORY_CARD_CALL_MAKE_DIRECTORY:
        switch (result) {
        case 0: return MEMORY_CARD_OK;
        case -2: return MEMORY_CARD_UNFORMATTED;
        case -3: return MEMORY_CARD_NO_SPACE;
        case -4: return MEMORY_CARD_ALREADY_EXISTS;
        }
        return UnlistedCardError(result, MEMORY_CARD_NO_CARD, -9);
    case 12:
        switch (result) {
        case 0: return MEMORY_CARD_OK;
        case -2: return MEMORY_CARD_UNFORMATTED;
        case -4: return 21;
        }
        return UnlistedCardError(result, MEMORY_CARD_NO_CARD, -9);
    case MEMORY_CARD_CALL_READ_DIRECTORY:
        switch (result) {
        case -2: return MEMORY_CARD_UNFORMATTED;
        case -4: return 21;
        }
        if (result >= 0) return MEMORY_CARD_OK;
        return UnlistedCardError(result, MEMORY_CARD_NO_CARD, -9);
    case 14:
        switch (result) {
        case 0: return MEMORY_CARD_OK;
        case -2: return MEMORY_CARD_UNFORMATTED;
        case -4: return 22;
        }
        return UnlistedCardError(result, MEMORY_CARD_NO_CARD, -9);
    case 15:
        switch (result) {
        case 0: return MEMORY_CARD_OK;
        case -2: return MEMORY_CARD_UNFORMATTED;
        case -4: return MEMORY_CARD_NOT_FOUND;
        case -5: return 19;
        case -6: return 23;
        }
        return UnlistedCardError(result, MEMORY_CARD_NO_CARD, -9);
    case MEMORY_CARD_CALL_FORMAT:
        code = MEMORY_CARD_OK;
        if (result != 0) return UnlistedCardError(result, MEMORY_CARD_FORMAT_FAILED, 0);
        break;
    case 17:
        code = MEMORY_CARD_OK;
        if (result != 0) return UnlistedCardError(result, 5, 0);
        break;
    case MEMORY_CARD_CALL_SPACE_FOR_PATH:
        switch (result) {
        case -2: return MEMORY_CARD_UNFORMATTED;
        }
        if (result >= 0) return MEMORY_CARD_OK;
        return UnlistedCardError(result, MEMORY_CARD_NO_CARD, -9);
    case 19:
        switch (result) {
        case 0: return MEMORY_CARD_OK;
        case -2: return MEMORY_CARD_UNFORMATTED;
        case -4: return 22;
        }
        return UnlistedCardError(result, MEMORY_CARD_NO_CARD, -9);
    case 20:
        switch (result) {
        case 0: return MEMORY_CARD_OK;
        case -403: return 35;
        }
        return MEMORY_CARD_ERROR;
    case 21:
        if (result >= 0) return MEMORY_CARD_OK;
        if ((u32)(result + 100) < 100) return MEMORY_CARD_ERROR;   // -100 to -1
        return UnlistedCardError(result, MEMORY_CARD_IMMEDIATE, -99);
    default:
        code = MEMORY_CARD_ERROR;
        break;
    }
    return code;
}

// Waits for the card call that runs, or only asks after it with noWait, and returns its MemoryCardResult.
// The library's own result goes to out.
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

// Returns the MemoryCardResult of a card call that returned `value`, waiting for the call while it runs.
// The library's own result goes to out, unless the call failed or ended at once.
s32 FinishMemoryCardCall(s32 value, s32 call, s32* out)
{
    s32 result = ClassifyMemoryCardCallResult(value);
    if (result == MEMORY_CARD_PENDING) {
        result = SyncMemoryCardResult(0, call, out);
    }
    return result;
}

// Sets up the card in a slot of the console, not checked yet.
void InitMemoryCard(MemoryCard* self, s32 port, s32 slot)
{
    FillMemory(self, 0, sizeof(MemoryCard));
    self->state = MEMORY_CARD_STATE_NONE;
    self->targetState = MEMORY_CARD_STATE_CHECKING;
    SetMemoryCardDisplayMode(self, MEMORY_CARD_DISPLAY_OFF);
    self->port = port;
    self->slot = slot;
    self->newestSlot = NULL;
    self->saveSlot = NULL;
}

// Moves the card to the state its last job found, or polls it when it is time. While the pause menu asks
// for reports, opens the dialog that tells the player what is wrong with the card.
void UpdateMemoryCard(MemoryCard* self)
{
    if (IsBackgroundJobRunning(&g_backgroundJob)) {
        return;
    }
    if (self->state == self->targetState) {
        if (self->nextPollTime <= g_gameClock.elapsed) {
            StartBackgroundJob(&g_backgroundJob, PollMemoryCard, self);
        }
    } else {
        SetMemoryCardState(self, self->targetState);
    }
    if (IsBackgroundJobRunning(&g_backgroundJob)) {
        return;
    }
    if (self->displayMode == MEMORY_CARD_DISPLAY_REPORT && g_gameClock.elapsed - self->stateTime >= MEMORY_CARD_PAGE_DELAY) {
        if (self->saveSlot) {
            if (self->state != MEMORY_CARD_STATE_SLOTS_LOADED) {
                SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_CARD_REMOVED);
            }
        } else if (g_pauseMenuElement.open != 0
                   && g_pauseMenuElement.layerPages[PAUSE_MENU_LAYER_MENU] == PAUSE_MENU_PAGE_LOAD_GAME) {
            if (self->state != MEMORY_CARD_STATE_SLOTS_LOADED) {
                SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_CARD_DIALOG,
                                      PAUSE_MENU_PAGE_INSERT_CARD_WITH_SAVE);
            }
        } else {
            switch (self->state) {
            case MEMORY_CARD_STATE_NO_CARD:
                SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NO_MEMORY_CARD);
                break;
            case MEMORY_CARD_STATE_UNFORMATTED:
                SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_CARD_UNFORMATTED);
                break;
            case MEMORY_CARD_STATE_FORMATTED:
                SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NO_SAVE_FILE);
                break;
            case MEMORY_CARD_STATE_FULL:
                SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_CARD_FULL);
                break;
            }
        }
    }
}

// Compares when two files were last written; returns a negative number when left is the older one.
s32 CompareMemoryCardEntryTimes(CardFileInfo* left, CardFileInfo* right)
{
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

// Enters a state and starts the job that takes the card further. Once the slots are loaded, picks the
// slot written last, which the title screen offers to resume.
void SetMemoryCardState(MemoryCard* self, s32 state)
{
    s32 old = self->state;
    if (state == old) {
        return;
    }
    if (old == MEMORY_CARD_STATE_SLOTS_LOADED) {
        self->newestSlot = NULL;
    }
    switch (state) {
    case MEMORY_CARD_STATE_CHECKING:
    case MEMORY_CARD_STATE_NO_CARD:
        StartBackgroundJob(&g_backgroundJob, PollMemoryCard, self);
        break;
    case MEMORY_CARD_STATE_FORMATTED:
        StartBackgroundJob(&g_backgroundJob, LoadMemoryCardSaveSlots, self);
        break;
    case MEMORY_CARD_STATE_SLOTS_LOADED:
        // Bug: the first slot is taken even when it is empty, so if it was erased after the others were
        // saved, no game is offered.
        self->newestSlot = &self->slots[0];
        for (s32 i = 0; i < MEMORY_CARD_SLOT_COUNT; i++) {
            CardSlot* slot = &self->slots[i];
            if (slot->data.totalTime != 0.0f) {
                if (CompareMemoryCardEntryTimes(&self->newestSlot->info, &slot->info) < 0) {
                    self->newestSlot = slot;
                }
            } else {
                ResetGameProgress(&slot->data);
            }
        }
        break;
    }
    self->state = state;
    self->stateTime = g_gameClock.elapsed;
}

// Changes whether the player hears about the card. Dismissing the dialog also takes the save slot out of
// use.
void SetMemoryCardDisplayMode(MemoryCard* self, s32 mode)
{
    if (mode != self->displayMode) {
        if (mode == MEMORY_CARD_DISPLAY_DISMISSED) {
            self->saveSlot = NULL;
        }
        self->displayMode = mode;
        self->displayModeTime = g_gameClock.elapsed;
    }
}

// The job that formats the card.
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

// Returns the size of the disc file a key names, or 0.
s32 GetDiscFileSize(const DiscFileKey* key)
{
    KeyedFileRange file;
    if (file.Set(key)) {
        return GetDiscFileRangeSize(&file);
    }
    return 0;
}

// The save directory is named after the disc's serial. In it are a file of the same name that holds the
// title, the icon header icon.sys, the icon sly.ico and the slots save1 to save3.
#ifdef VERSION_EU
#define SAVE_DIRECTORY_NAME "BESCES-50917YAOTWTD!"
#define SAVE_TITLE "Sly Raccoon"
#else
#define SAVE_DIRECTORY_NAME "BASCUS-97198YAOTWTD!"
#define SAVE_TITLE "Sly Cooper"
#endif
extern const char g_cardRootPath[] = "/";
extern const char g_saveDirectoryPath[24] = "/" SAVE_DIRECTORY_NAME;
extern const char g_saveFilePath[48] = "/" SAVE_DIRECTORY_NAME "/" SAVE_DIRECTORY_NAME;
extern const char g_saveTitle[16] = SAVE_TITLE;
extern const char g_saveSlotPathFormat[] = "/%s/%s%d";
extern const char g_saveDirectoryName[24] = SAVE_DIRECTORY_NAME;
extern const char g_saveSlotBaseName[] = "save";

// The job that makes the save directory on the card, with three empty slots.
s32 CreateMemoryCardSaveFiles(MemoryCard* self)
{
    char name[80];
    s32 freeEntries[4];
    s32 result = FinishMemoryCardCall(RequestCardSpaceForPath(self->port, self->slot, g_cardRootPath),
                                      MEMORY_CARD_CALL_SPACE_FOR_PATH, freeEntries);
    if (result != MEMORY_CARD_OK) {
        return result;
    }
    // One block for the directory's entry in the card's root, or two when the root has no free entry left.
    s32 needBlocks = freeEntries[0] == 0 ? 2 : 1;
    s32 iconSize = GetDiscFileSize(&g_memoryCardIconKey);
    needBlocks += SAVE_FILE_BLOCKS;
    needBlocks += (iconSize + CARD_BLOCK_SIZE - 1) / CARD_BLOCK_SIZE;
    needBlocks += SAVE_SLOT_BLOCKS * MEMORY_CARD_SLOT_COUNT;
    if (self->freeBlocks < needBlocks) {
        return MEMORY_CARD_NO_SPACE;
    }
    const char* dir = g_saveDirectoryPath;
    result = CreateMemoryCardDirectory(self, g_saveDirectoryPath);
    if (result == MEMORY_CARD_OK) {
        const char* title = g_saveTitle;
        result = CreateMemoryCardFile(self, g_saveFilePath, title, sizeof(SAVE_TITLE) - 1);
        if (result == MEMORY_CARD_OK) {
            result = WriteMemoryCardSaveHeader(self, dir, title);
            if (result == MEMORY_CARD_OK) {
                result = WriteMemoryCardIcon(self, dir);
                if (result == MEMORY_CARD_OK) {
                    for (s32 i = 0; i < MEMORY_CARD_SLOT_COUNT; i++) {
                        FormatToString(name, g_saveSlotPathFormat, g_saveDirectoryName, g_saveSlotBaseName, i + 1);
                        result = WriteEmptyMemoryCardSlot(self, name, &self->slots[i].data, &self->slots[i].info);
                        if (result != MEMORY_CARD_OK) {
                            return result;
                        }
                    }
                    if (self->targetState < MEMORY_CARD_STATE_SLOTS_LOADED) {
                        self->targetState = MEMORY_CARD_STATE_SLOTS_LOADED;
                    }
                }
            }
        }
    }
    return result;
}

// The job that reads the three slots, when the card has the save directory. A slot that cannot be read
// is left empty.
s32 LoadMemoryCardSaveSlots(MemoryCard* self)
{
    CardFileName slotPath;
    s32 entryCount;
    s32 freeBytes;

    // Bug: entryCount stays unset when the call fails at once.
    s32 result = FinishMemoryCardCall(
        ReadCardDirectory(self->port, self->slot, g_saveDirectoryPath, 0, -1, NULL),
        MEMORY_CARD_CALL_READ_DIRECTORY, &entryCount);
    if (entryCount <= 0) {
        GetMemoryCardFreeBytes(self, &freeBytes);
        if (freeBytes < SAVE_MIN_FREE_BYTES) {
            self->targetState = MEMORY_CARD_STATE_FULL;
        }
        return MEMORY_CARD_NOT_FOUND;
    }
    s32 slotIndex = 0;
    if (result == MEMORY_CARD_OK) {
        for (; result == MEMORY_CARD_OK && slotIndex < MEMORY_CARD_SLOT_COUNT; slotIndex++) {
            FormatToString(slotPath.path, g_saveSlotPathFormat, g_saveDirectoryName, g_saveSlotBaseName, slotIndex + 1);
            ReadMemoryCardSlotFile(self, slotPath.path, &self->slots[slotIndex].data, &self->slots[slotIndex].info);
        }
        if (result == MEMORY_CARD_OK && self->targetState < MEMORY_CARD_STATE_SLOTS_LOADED) {
            self->targetState = MEMORY_CARD_STATE_SLOTS_LOADED;
        }
    }
    return result;
}

// Makes the saved game of the save slot in use the one being played.
s32 LoadGameFromMemoryCardSlot(MemoryCard* self)
{
    if (!self->saveSlot) {
        return MEMORY_CARD_NO_SLOT;
    }
    *g_saveData = self->saveSlot->data;
    ApplyVibrationSetting(g_saveData);
    return MEMORY_CARD_OK;
}

// The job that saves the game to the save slot in use.
// Bug: newestSlot is not picked again here or when a slot is erased. Until the card is read again, the title
// screen offers the slot picked when the slots were loaded, even if another was saved later, or no game if
// that slot is empty.
s32 SaveGameToMemoryCardSlot(MemoryCard* self)
{
    CardFileName slotPath;

    if (!self->saveSlot) {
        return MEMORY_CARD_NO_SLOT;
    }
    ApplyVibrationSetting(g_saveData);
    self->saveSlot->data = *g_saveData;
    s32 slotNumber = self->saveSlot - self->slots + 1;
    FormatToString(slotPath.path, g_saveSlotPathFormat, g_saveDirectoryName, g_saveSlotBaseName, slotNumber);
    return WriteMemoryCardSlotFile(self, slotPath.path, &self->saveSlot->data);
}

// The job that empties the slot picked on the pause menu.
s32 EraseMemoryCardSlot(MemoryCard* self)
{
    CardFileName slotPath;

    if (!self->pickedSlot) {
        return MEMORY_CARD_NO_SLOT;
    }
    s32 slotNumber = self->pickedSlot - self->slots + 1;
    FormatToString(slotPath.path, g_saveSlotPathFormat, g_saveDirectoryName, g_saveSlotBaseName, slotNumber);
    return WriteEmptyMemoryCardSlot(self, slotPath.path, &self->pickedSlot->data, &self->pickedSlot->info);
}

// Autosaves the game when a save slot is in use, with the saving icon on screen. The first time, the
// pause menu's notice about autosaving comes up instead, which then starts the save.
void StartMemoryCardSave(MemoryCard* self)
{
    if (self->saveSlot) {
        if ((g_saveData->flags & GAME_FLAG_AUTOSAVE_NOTICE_SEEN) == 0) {
            g_pauseMenuElement.savePage = PAUSE_MENU_PAGE_NONE;
            SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_AUTOSAVE_NOTICE);
        } else {
            StartBackgroundJob(&g_backgroundJob, SaveGameToMemoryCardSlot, self);
            SavingIconElement* glyph = &g_savingIconElement;
            STORE_WORD(&glyph->withLetterbox, 0);
            glyph->vt->show(glyph);
        }
    }
}

// Lists the files of a card directory, at most maxCount of them. Without a path it goes on with the
// directory listed last.
s32 ListMemoryCardDirectory(MemoryCard* card, const char* path, s32 maxCount, CardFileInfo* infos, s32* count)
{
    s32 continueListing;
    if (maxCount > CARD_DIRECTORY_MAX_ENTRIES) {
        return MEMORY_CARD_TOO_MANY_ENTRIES;
    }
    if (path) {
        if ((u32)GetStringLength(path) > CARD_DIRECTORY_PATH_MAX) {
            return MEMORY_CARD_BAD_PATH;
        }
        CopyString(g_cardDirectoryPath, path);
        continueListing = 0;
    } else {
        continueListing = 1;
        path = g_cardDirectoryPath;
    }
    CardDirEntry* entries = g_cardDirectoryListing;
    FillMemory(entries, 0, sizeof(g_cardDirectoryListing));
    s32 result = FinishMemoryCardCall(
        ReadCardDirectory(card->port, card->slot, path, continueListing, maxCount, entries),
        MEMORY_CARD_CALL_READ_DIRECTORY, count);
    if (result != MEMORY_CARD_OK) {
        return result;
    }
    for (s32 i = 0; i < *count; i++) {
        ConvertMemoryCardDirEntry(&entries[i], &infos[i]);
    }
    return MEMORY_CARD_OK;
}

// Gets the information of a file of the card.
s32 FindMemoryCardFile(MemoryCard* card, const char* path, CardFileInfo* info)
{
    s32 count;
    s32 result = ListMemoryCardDirectory(card, path, 1, info, &count);
    if (result != MEMORY_CARD_OK) return result;
    return count == 1 ? MEMORY_CARD_OK : MEMORY_CARD_NOT_FOUND;
}

extern const IconSysMagic g_iconSysMagic = { 0x44325350, 0 };
extern const IconFileName g_iconFileName = { "sly.ico" };
extern const char g_pathJoinFormat[] = "%s/%s";
extern const char g_iconSysFileName[24] = "icon.sys";

// Writes the icon header of the save: a background in two shades of blue, and one icon for every use.
s32 WriteMemoryCardSaveHeader(MemoryCard* card, const char* dir, const char* title)
{
    IconSysHeader header;
    CardFileName headerPath;
    FillMemory(&header, 0, sizeof(header));
    const IconSysMagic* magic = &g_iconSysMagic;
    header.magic = magic->magic;
    header.magicTerminator = magic->terminator;
    header.titleBreakOffset = 16 * sizeof(u16);
    header.backgroundAlpha = 0x60;
    header.backgroundColors[0].red = 0;
    header.backgroundColors[0].green = 0x87;
    header.backgroundColors[0].blue = 0xFF;
    header.backgroundColors[1].red = 0;
    header.backgroundColors[1].green = 0x29;
    header.backgroundColors[1].blue = 0x6F;
    header.backgroundColors[2].red = 0;
    header.backgroundColors[2].green = 0x29;
    header.backgroundColors[2].blue = 0x6F;
    header.backgroundColors[3].red = 0;
    header.backgroundColors[3].green = 0x87;
    header.backgroundColors[3].blue = 0xFF;
    header.lightDirections[0].x = 0.0f;
    header.lightDirections[0].y = 0.5f;
    header.lightDirections[0].z = -0.5f;
    header.lightDirections[1].x = 0.5f;
    header.lightDirections[1].y = -0.4f;
    header.lightDirections[1].z = 0.1f;
    header.lightDirections[2].x = -0.5f;
    header.lightDirections[2].y = 0.5f;
    header.lightDirections[2].z = 0.5f;
    header.lightColors[0].x = 0.14f;
    header.lightColors[0].y = 0.03f;
    header.lightColors[0].z = 0.48f;
    header.lightColors[1].x = 0.33f;
    header.lightColors[1].y = 0.0f;
    header.lightColors[1].z = 0.33f;
    header.lightColors[2].x = 0.14f;
    header.lightColors[2].y = 0.14f;
    header.lightColors[2].z = 0.38f;
    header.ambientColor.x = 0.5f;
    header.ambientColor.y = 0.5f;
    header.ambientColor.z = 0.5f;
    ConvertStringToShiftJis(title, header.title);
    header.listIcon.name = g_iconFileName;
    header.copyIcon.name = g_iconFileName;
    header.deleteIcon.name = g_iconFileName;
    FormatToString(headerPath.path, g_pathJoinFormat, dir, g_iconSysFileName);
    return CreateMemoryCardFile(card, headerPath.path, &header, sizeof(header));
}

// Copies the save's icon from the disc.
s32 WriteMemoryCardIcon(MemoryCard* self, const char* dir)
{
    return CopyDiscFileToMemoryCard(self, dir, &g_memoryCardIconKey, g_iconFileName.name);
}

// Copies a file of the disc to a new file in a directory of the card.
s32 CopyDiscFileToMemoryCard(MemoryCard* self, const char* dir, const DiscFileKey* key, const char* name)
{
    char path[80];
    s32 written;

    PushBackMemoryMark();
    s32 fd = -1;
    BufferedStream stream(KEYED_COPY_STREAM_BUFFER_SIZE, (u8*)AllocateBackMemory(KEYED_COPY_STREAM_BUFFER_SIZE), 0);
    KeyedFileRange file;
    u8 chunk[KEYED_COPY_CHUNK];
    FormatToString(path, g_pathJoinFormat, dir, name);
    s32 status = OpenMemoryCardFile(self, path, CARD_OPEN_CREATE_WRITE, &fd);
    if (status == MEMORY_CARD_OK) {
        if (!file.Set(key) || !OpenBufferedDiscFileStream(&stream, &file)) {
            status = MEMORY_CARD_KEY_NOT_OPENED;
        } else {
            s32 left = stream.totalSize;
            while (left > 0) {
                s32 chunkSize = KEYED_COPY_CHUNK;
                if (left < KEYED_COPY_CHUNK) {
                    chunkSize = left;
                }
                ReadStreamBytes(&stream, chunkSize, chunk);
                status = WriteMemoryCardFile(self, fd, chunk, chunkSize, &written);
                if (status) {
                    goto done;
                }
                left -= written;
                if (written != chunkSize) {
                    status = MEMORY_CARD_SHORT_WRITE;
                    goto done;
                }
            }
            status = MEMORY_CARD_OK;
        }
    done:
        CloseBufferedStream(&stream);
        s32 closeStatus = CloseMemoryCardFile(self, fd);
        if (status == MEMORY_CARD_OK) {
            status = closeStatus;
        }
        PopBackMemoryMark();
    }
    // Bug: when the card file does not open, the memory mark is not popped and the heap lock stays held. The
    // next other thread to push a mark waits forever.
    return status;
}

// Reads a slot file into a saved game, which is left empty on any error, and the file's information into
// info when it is given.
s32 ReadMemoryCardSlotFile(MemoryCard* card, const char* path, GameProgress* out, CardFileInfo* info)
{
    CardFileInfo scratchInfo;
    GameProgress image;
    s32 fd = -1;
    s32 got;
    if (!info) {
        info = &scratchInfo;
    }
    FillMemory(info, 0, sizeof(CardFileInfo));
    ResetGameProgress(out);
    s32 result = FindMemoryCardFile(card, path, info);
    if (result != MEMORY_CARD_OK) {
        return result;
    }
    if ((info->flags & (CARD_FILE_HIDDEN | CARD_FILE_PS1 | CARD_FILE_DIRECTORY | CARD_FILE_EXECUTE)) != CARD_FILE_EXECUTE) {
        return MEMORY_CARD_NOT_A_SAVE;
    }
    s32 size = info->size;
    if (size != sizeof(GameProgress)) {
        return MEMORY_CARD_BAD_SAVE;
    }
    result = OpenMemoryCardFile(card, path, CARD_OPEN_READ, &fd);
    if (result != MEMORY_CARD_OK) {
        return result;
    }
    result = ReadMemoryCardFile(card, fd, &image, sizeof(GameProgress), &got);
    if (result == MEMORY_CARD_OK) {
        result = MEMORY_CARD_SHORT_READ;
        if (got == size) {
            if (image.formatVersion != GAME_PROGRESS_FORMAT_VERSION || image.size != got) {
                result = MEMORY_CARD_BAD_SAVE;
            } else if (image.checksum != ChecksumGameProgress(&image)) {
                result = MEMORY_CARD_BAD_CHECKSUM;
            } else {
                *out = image;
                result = MEMORY_CARD_OK;
            }
        }
    }
    CloseMemoryCardFile(card, fd);
    return result;
}

// Writes a saved game to a slot file.
s32 WriteMemoryCardSlotFile(MemoryCard* card, const char* path, GameProgress* progress)
{
    progress->formatVersion = GAME_PROGRESS_FORMAT_VERSION;
    progress->size = sizeof(GameProgress);
    progress->checksum = ChecksumGameProgress(progress);
    return CreateMemoryCardFile(card, path, progress, sizeof(GameProgress));
}

// Empties a slot: resets the saved game, writes it to the slot's file and gets the file's information
// when info is given.
s32 WriteEmptyMemoryCardSlot(MemoryCard* card, const char* path, GameProgress* progress, CardFileInfo* info)
{
    CardFileInfo scratchInfo;
    ResetGameProgress(progress);
    if (!info) info = &scratchInfo;
    s32 result = WriteMemoryCardSlotFile(card, path, progress);
    if (result != MEMORY_CARD_OK) return result;
    return FindMemoryCardFile(card, path, info);
}

// The job that asks what card is in the slot. A card just swapped in counts as none until the next poll.
s32 PollMemoryCard(MemoryCard* self)
{
    s32 result = FinishMemoryCardCall(
        GetCardInfo(self->port, self->slot, &self->cardType, &self->freeBlocks, &self->formatted),
        MEMORY_CARD_CALL_GET_INFO, NULL);
    switch (result) {
    case MEMORY_CARD_CHANGED_FORMATTED:
    case MEMORY_CARD_NO_CARD:
        self->targetState = MEMORY_CARD_STATE_NO_CARD;
        result = MEMORY_CARD_NO_CARD;
        break;
    case MEMORY_CARD_CHANGED_UNFORMATTED:
    case MEMORY_CARD_UNFORMATTED:
        self->targetState = MEMORY_CARD_STATE_UNFORMATTED;
        result = MEMORY_CARD_UNFORMATTED;
        break;
    case MEMORY_CARD_OK:
        if (self->formatted != 0) {
            if (self->targetState < MEMORY_CARD_STATE_FORMATTED) {
                self->targetState = MEMORY_CARD_STATE_FORMATTED;
            }
        } else {
            self->targetState = MEMORY_CARD_STATE_UNFORMATTED;
        }
        break;
    }
#ifdef VERSION_EU
    if ((result == MEMORY_CARD_OK || result == MEMORY_CARD_UNFORMATTED) && self->cardType != CARD_TYPE_PS2) {
        self->targetState = MEMORY_CARD_STATE_NO_CARD;
        result = MEMORY_CARD_NO_CARD;
    }
#endif
    self->nextPollTime = g_gameClock.elapsed + MEMORY_CARD_POLL_INTERVAL;
    return result;
}

// Gets the card's free space, or 0 on an error.
s32 GetMemoryCardFreeBytes(MemoryCard* card, s32* bytesOut)
{
    s32 result = FinishMemoryCardCall(
        GetCardInfo(card->port, card->slot, &card->cardType, &card->freeBlocks, &card->formatted),
        MEMORY_CARD_CALL_GET_INFO, NULL);
    switch (result) {
    case MEMORY_CARD_CHANGED_FORMATTED: result = MEMORY_CARD_OK; break;
    case MEMORY_CARD_CHANGED_UNFORMATTED: result = MEMORY_CARD_UNFORMATTED; break;
    }
    if (result == MEMORY_CARD_OK) {
        *bytesOut = card->freeBlocks * CARD_BLOCK_SIZE;
    } else {
        *bytesOut = 0;
    }
    return result;
}

s32 FormatMemoryCard(MemoryCard* card)
{
    s32 result = RequestCardFormat(card->port, card->slot);
    return FinishMemoryCardCall(result, MEMORY_CARD_CALL_FORMAT, NULL);
}

// Makes a directory on the card, if it does not exist yet.
s32 CreateMemoryCardDirectory(MemoryCard* card, const char* path)
{
    s32 result = FinishMemoryCardCall(MakeCardDirectory(card->port, card->slot, path),
                                      MEMORY_CARD_CALL_MAKE_DIRECTORY, NULL);
    return result == MEMORY_CARD_ALREADY_EXISTS ? MEMORY_CARD_OK : result;
}

s32 OpenMemoryCardFile(MemoryCard* card, const char* name, s32 mode, s32* fd)
{
    return FinishMemoryCardCall(OpenCardFile(card->port, card->slot, name, mode), MEMORY_CARD_CALL_OPEN, fd);
}

s32 CloseMemoryCardFile(MemoryCard* card, s32 fd)
{
    return FinishMemoryCardCall(CloseCardFile(fd), MEMORY_CARD_CALL_CLOSE, NULL);
}

s32 ReadMemoryCardFile(MemoryCard* card, s32 fd, void* buf, s32 size, s32* got)
{
    return FinishMemoryCardCall(ReadCardFile(fd, buf, size), MEMORY_CARD_CALL_READ, got);
}

s32 WriteMemoryCardFile(MemoryCard* card, s32 fd, const void* data, s32 n, s32* got)
{
    return FinishMemoryCardCall(WriteCardFile(fd, data, n), MEMORY_CARD_CALL_WRITE, got);
}

// Writes a new file on the card.
s32 CreateMemoryCardFile(MemoryCard* self, const char* path, const void* data, s32 size)
{
    CardCallResult file;
    file.id = -1;
    s32 status = OpenMemoryCardFile(self, path, CARD_OPEN_CREATE_WRITE, &file.id);
    if (status != MEMORY_CARD_OK) return status;
    status = WriteMemoryCardFile(self, file.id, data, size, &file.value);
    if (status == MEMORY_CARD_OK) status = file.value == size ? MEMORY_CARD_OK : MEMORY_CARD_SHORT_WRITE;
    CloseMemoryCardFile(self, file.id);
    return status;
}
