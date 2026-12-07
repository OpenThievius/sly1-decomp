// SPDX-License-Identifier: CC0-1.0
// Only in PAL: claims the first free handle of the file table (marking it used) and returns it, or 0 when all 32 are in use.
// The mark of a handle claimed but not yet opened (OpenFile adds the open flags to it).
#define FILE_HANDLE_CLAIMED 0x10000000

FileHandleEntry* ClaimFreeFileHandle(void)
{
    CreateFileTableLock();
    AwaitSemaphore(g_fileHandleTableSemaphore);
    for (FileHandleEntry* entry = g_fileHandleTable; entry < g_fileHandleTable + FILE_HANDLE_COUNT; entry++) {
        if (entry->used == 0) {
            entry->used = FILE_HANDLE_CLAIMED;
            PostSemaphore(g_fileHandleTableSemaphore);
            return entry;
        }
    }
    PostSemaphore(g_fileHandleTableSemaphore);
    return 0;
}
