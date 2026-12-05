// SPDX-License-Identifier: CC0-1.0
// PAL copies the name with its own copy of CopyStringBounded (func_001F7738, the same bytes), placed elsewhere
s32 OpenCardFile(s32 port, s32 slot, const char* path, s32 openFlags)
{
    if (TrySemaphore(g_cardSemaphore) < 0) {
        return -200;
    }
    RemoteCallClient* pool = &g_cardClient;
    if (pool->server == 0) {
        PostSemaphore(g_cardSemaphore);
        return -100;
    }
    if (path == 0 || *path == 0) {
        PostSemaphore(g_cardSemaphore);
        return -210;
    }
    // The name is addressed first and the request through it: the original's pointer was the
    // name's, and the words before it the request's.
    char* name = g_cardPathRequestBuffer.name;
    CopyStringBounded(name, path, 0x3FF);
    ((s32*)name)[-5] = port;
    CardNameRequest* r = (CardNameRequest*)(name - 0x14);
    r->openFlags = openFlags;
    r->slot = slot;
    r->name[0x3FF] = 0;
    s32 result = CallRemoteService(pool, 2, 1, r, 0x414, &g_cardReplyBuffer, 4, 0, 0);
    if (result == 0) {
        g_cardRequestInFlight = 2;
    } else {
        PostSemaphore(g_cardSemaphore);
    }
    return result;
}
