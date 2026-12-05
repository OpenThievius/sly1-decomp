// SPDX-License-Identifier: CC0-1.0
// PAL copies the name with its own copy of CopyStringBounded (func_001F7738, the same bytes), placed elsewhere
s32 RequestCardSpaceForPath(s32 port, s32 slot, const char* path)
{
    RemoteCallClient* reg;
    CardNameRequest* buf;
    s32 res;

    if (TrySemaphore(g_cardSemaphore) < 0) {
        return -200;
    }
    reg = &g_cardClient;
    if (reg->server == 0) {
        PostSemaphore(g_cardSemaphore);
        return -100;
    }
    if (path == 0 || *path == 0) {
        PostSemaphore(g_cardSemaphore);
        return -210;
    }
    // The request with its name, cut at 0x3FF characters.
    buf = &g_cardPathRequestBuffer;
    buf->port = port;
    buf->slot = slot;
    CopyStringBounded(buf->name, path, 0x3FF);
    buf->name[0x3FF] = 0;
    res = CallRemoteService(reg, 0x12, 1, buf, 0x414, &g_cardReplyBuffer, 4, 0, 0);
    if (res == 0) {
        g_cardRequestInFlight = 0x12;
    } else {
        PostSemaphore(g_cardSemaphore);
    }
    return res;
}
