// SPDX-License-Identifier: CC0-1.0
// PAL copies the name with its own copy of CopyStringBounded (func_001F7738, the same bytes), placed elsewhere
s32 ReadCardDirectory(s32 port, s32 slot, const char* name, s32 openFlags, s32 entryCount, void* entries)
{
    s32 status = TrySemaphore(g_cardSemaphore);
    if (status < 0) {
        return -200;
    }
    RemoteCallClient* mgr = &g_cardClient;
    if (g_cardClient.server == 0) {
        PostSemaphore(g_cardSemaphore);
        return -100;
    }
    if (name == 0 || *name == 0) {
        PostSemaphore(g_cardSemaphore);
        return -210;
    }
    // The request with its name; the entries are written back so the IOP fills them in memory.
    CardNameRequest* rec = &g_cardPathRequestBuffer;
    rec->port = port;
    rec->slot = slot;
    rec->openFlags = openFlags;
    rec->entryCount = entryCount;
    rec->entries = (s32)entries;
    CopyStringBounded(rec->name, name, 0x3FF);
    rec->name[0x3FF] = 0;
    if (entryCount >= 0) {
        WriteBackDataCacheRange(entries, entryCount << 6);
    }
    s32 r = CallRemoteService(mgr, 0xD, 1, rec, 0x414, &g_cardReplyBuffer, 4, 0, 0);
    if (r == 0) {
        g_cardRequestInFlight = 0xD;
    } else {
        PostSemaphore(g_cardSemaphore);
    }
    return r;
}
