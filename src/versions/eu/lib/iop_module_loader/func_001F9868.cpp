// SPDX-License-Identifier: CC0-1.0
// Sends the module loader a file name and arguments with a command (SendModuleLoadRequest in
// iop_module_loader.cpp). PAL copies the name with its own copy of CopyStringBounded
// (func_001F7738, the same bytes), placed elsewhere.

s32 SendModuleLoadRequest(ModuleBlob* name, s32 size, ModuleBlob* args, s32* outReplyWord, s32 cmd)
{
    if (BindModuleLoader() < 0) {
        return MODULE_LOADER_ERROR_BIND;
    }
    if (IsModuleLoaderMismatched() != 0) {
        return MODULE_LOADER_ERROR_VERSION;
    }
    // The name (cut to 0xFB characters) and the arguments (the first 0xFC bytes when larger),
    // in the shared request buffer. Retail addresses the buffer from the name field back by its
    // 8-byte header; writing every store through &g_moduleLoaderBuffer gives other registers.
    ModuleBlob* nameField = &g_moduleLoaderBuffer.name;
    CopyStringBounded((char*)nameField, (const char*)name, MODULE_LOADER_BLOB_SIZE);
    ModuleLoadBuffer* request = (ModuleLoadBuffer*)((u8*)nameField - 8);
    request->name.b[MODULE_LOADER_BLOB_SIZE - 1] = 0;
    if (args != 0) {
        if (size > MODULE_LOADER_BLOB_SIZE) {
            request->data = *args;
            g_moduleLoaderBuffer.size = MODULE_LOADER_BLOB_SIZE;
        } else {
            CopyBytes(&request->data, args, size);
            request->size = size;
        }
    } else {
        request->data.b[0] = 0;
        request->size = 0;
    }
    // Send it; the reply comes back in the same buffer.
    ModuleLoadBuffer* reply = &g_moduleLoaderBuffer;
    if (CallRemoteService(&g_moduleLoaderClient, cmd, 0, reply, 0x200, reply, 8, 0, 0) < 0) {
        return MODULE_LOADER_ERROR_CALL;
    }
    s32 replyWord = reply->word;
    s32 replySize = g_moduleLoaderBuffer.size;
    *outReplyWord = replyWord;
    return replySize;
}
