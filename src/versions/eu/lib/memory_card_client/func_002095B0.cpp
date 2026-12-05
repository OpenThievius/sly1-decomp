// SPDX-License-Identifier: CC0-1.0
// PAL copies the name with its own copy of CopyStringBounded (func_001F7738, the same bytes), placed elsewhere
s32 OpenCardFile(s32 port, s32 slot, const char* path, s32 openFlags)
{
    if (TrySemaphore(g_cardSemaphore) < 0) {
        return CARD_ERROR_BUSY;
    }
    RemoteCallClient* client = &g_cardClient;
    if (client->server == 0) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_UNBOUND;
    }
    if (path == 0 || *path == 0) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_NO_NAME;
    }
    // Copy the name, then fill the five words before it. Retail addresses the request through
    // the name's pointer; taking the request's address first (as ReadCardDirectory does) gives
    // other registers and offsets.
    char* name = g_cardPathRequestBuffer.name;
    CopyStringBounded(name, path, CARD_NAME_MAX);
    CardNameRequest* request = (CardNameRequest*)(name - 5 * sizeof(s32));
    request->port = port;
    request->openFlags = openFlags;
    request->slot = slot;
    request->name[CARD_NAME_MAX] = 0;
    s32 result = CallRemoteService(client, CARD_OP_OPEN, CARD_CALL_NO_WAIT, request, sizeof(CardNameRequest), &g_cardReplyBuffer, sizeof(s32), 0, 0);
    if (result == 0) {
        g_cardRequestInFlight = CARD_OP_OPEN;
    } else {
        PostSemaphore(g_cardSemaphore);
    }
    return result;
}
