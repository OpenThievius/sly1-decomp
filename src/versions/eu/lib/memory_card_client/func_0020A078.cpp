// SPDX-License-Identifier: CC0-1.0
// PAL copies the name with its own copy of CopyStringBounded (func_001F7738, the same bytes), placed elsewhere
s32 RequestCardSpaceForPath(s32 port, s32 slot, const char* path)
{
    RemoteCallClient* client;
    CardNameRequest* request;
    s32 result;

    if (TrySemaphore(g_cardSemaphore) < 0) {
        return CARD_ERROR_BUSY;
    }
    client = &g_cardClient;
    if (client->server == 0) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_UNBOUND;
    }
    if (path == 0 || *path == 0) {
        PostSemaphore(g_cardSemaphore);
        return CARD_ERROR_NO_NAME;
    }
    // The request with its name, cut at CARD_NAME_MAX characters.
    request = &g_cardPathRequestBuffer;
    request->port = port;
    request->slot = slot;
    CopyStringBounded(request->name, path, CARD_NAME_MAX);
    request->name[CARD_NAME_MAX] = 0;
    result = CallRemoteService(client, CARD_OP_GET_SPACE, CARD_CALL_NO_WAIT, request, sizeof(CardNameRequest), &g_cardReplyBuffer, sizeof(s32), 0, 0);
    if (result == 0) {
        g_cardRequestInFlight = CARD_OP_GET_SPACE;
    } else {
        PostSemaphore(g_cardSemaphore);
    }
    return result;
}
