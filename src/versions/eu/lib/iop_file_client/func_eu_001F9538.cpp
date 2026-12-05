// SPDX-License-Identifier: CC0-1.0
// Only in PAL: claims the first free handle of the file table (marking it used) and returns it, or 0 when all 32 are in use.
FileHandleEntry* ClaimFreeFileHandle(void)
{
    CreateFileTableLock();
    AwaitSemaphore(g_fileHandleTableSemaphore);
    for (FileHandleEntry* entry = g_fileHandleTable; entry < g_fileHandleTable + 32; entry++) {
        if (entry->used == 0) {
            entry->used = 0x10000000;
            PostSemaphore(g_fileHandleTableSemaphore);
            return entry;
        }
    }
    PostSemaphore(g_fileHandleTableSemaphore);
    return 0;
}
