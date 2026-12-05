// SPDX-License-Identifier: CC0-1.0
// Only in PAL: opens a file on the IOP. Claims a handle of the file table (ClaimFreeFileHandle),
// sends the open request (the flags without their top bits, the mode, the name up to 0x400
// bytes) and waits for the reply; the handle's id and flags are set under the table's lock
// (g_fileHandleTableSemaphore, the one ClaimFreeFileHandle takes). Returns the handle's index, or a negative error.
// The name is copied as chars and the copy's value tested, so the test sign-extends the stored
// byte (retail's sll by 24). As CloseFile does with its reply, one variable holds the reply word
// and then the index returned (retail's copy into s1 before the last lock).
struct FileOpenRequest {
    s32 sema;
    s32 result;
    s32 resultSize;
    s32 flags;
    s32 mode;
    char name[0x400];
    s32 index;
};

s32 IsFileServiceVersionUnknown(void);

s32 OpenFile(const char* name, u32 flags, ...)
{
    FileOpenRequest* request = (FileOpenRequest*)&g_fileRequestBuffer;
    FileHandleEntry* entry;
    s32 mode;
    s32 sema;
    s32 i;
    s32 result;
    s32 index;
    s32 out;
    s32* reply;
    SemaphoreParams params;

    // One request at a time, to a file service of a known version, with a free handle.
    LockFileRequests(0);
    if (g_fileClientOpen == 0) {
        OpenFileClient();
    }
    if (IsFileServiceVersionUnknown() != 0) {
        UnlockFileRequests();
        return 0xFFFEFFFC;
    }
    entry = ClaimFreeFileHandle();
    if (entry == 0) {
        UnlockFileRequests();
        return -0x13;
    }
    // The request: the name (cut at 0x400 bytes), the flags without their top bits, the mode and
    // the handle's index, with a semaphore the reply posts.
    mode = *(s32*)((char*)__builtin_next_arg(flags) - 48);
    for (i = 0; i < 0x400; i++) {
        if ((request->name[i] = name[i]) == 0) {
            break;
        }
    }
    if (i == 0x400) {
        request->name[0x3FF] = 0;
    }
    index = ((s32)entry - (s32)g_fileHandleTable) >> 4;
    request->flags = flags & 0x6FFFFFFF;
    request->mode = mode;
    request->index = index;
    params.maxCount = 1;
    params.initCount = 0;
    params.option = 0;
    sema = NewSemaphore(&params);
    request->result = (s32)&out;
    request->sema = sema;
    request->resultSize = 4;
    // Send it; a refused call or a zero result fails, otherwise wait for the reply.
    if (CallRemoteService(&g_fileClient, 0, 0, &g_fileRequestBuffer, 0x418, g_fileCallResult, 4, 0, 0) < 0) {
        FreeSemaphore(sema);
        UnlockFileRequests();
        return -0xB;
    }
    reply = (s32*)((s32)g_fileCallResult | 0x20000000);
    result = *reply;
    UnlockFileRequests();
    if (result == 0) {
        FreeSemaphore(sema);
        return -0xB;
    }
    AwaitSemaphore(sema);
    FreeSemaphore(sema);
    // A failed open frees the handle; a good one records the IOP's file id and the flags.
    if (out < 0) {
        AwaitSemaphore(g_fileHandleTableSemaphore);
        entry->used = 0;
        PostSemaphore(g_fileHandleTableSemaphore);
        return out;
    }
    result = index;
    AwaitSemaphore(g_fileHandleTableSemaphore);
    entry->id = out;
    entry->used |= flags;
    PostSemaphore(g_fileHandleTableSemaphore);
    return result;
}
