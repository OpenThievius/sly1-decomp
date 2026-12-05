// SPDX-License-Identifier: CC0-1.0
// PAL copies the name with its own copy of CopyStringBounded (func_001F7738, the same bytes), placed elsewhere
s32 ReadCardDirectory(s32 port, s32 slot, const char* name, s32 openFlags, s32 entryCount, void* entries)
{
    s32 status = TrySemaphore(g_cardSemaphore);
    if (status < 0) {
        return CARD_ERROR_BUSY;
    }
    RemoteCallClient* client = &g_cardClient;
    if (g_cardClient.server == 0) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_UNBOUND;
    }
    if (name == 0 || *name == 0) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_NO_NAME;
    }
    // The request with its name; the entries are written back so the IOP fills them in memory.
    CardNameRequest* request = &g_cardPathRequestBuffer;
    request->port = port;
    request->slot = slot;
    request->openFlags = openFlags;
    request->entryCount = entryCount;
    request->entries = (s32)entries;
    CopyStringBounded(request->name, name, CARD_NAME_MAX);
    request->name[CARD_NAME_MAX] = 0;
    if (entryCount >= 0) {
        WriteBackDataCacheRange(entries, entryCount << CARD_DIRECTORY_ENTRY_SHIFT);
    }
    s32 result = CallRemoteService(client, CARD_OP_READ_DIRECTORY, CARD_CALL_NO_WAIT, request, sizeof(CardNameRequest), &g_cardReplyBuffer, sizeof(s32), 0, 0);
    if (result == 0) {
        g_cardRequestInFlight = CARD_OP_READ_DIRECTORY;
    } else {
        PostSemaphore(g_cardSemaphore);
    }
    return result;
}
