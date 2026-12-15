// SPDX-License-Identifier: CC0-1.0
// The kernel library's module loader:
// a client of an IOP service over the command channel (0x80000006). BindModuleLoader binds the
// client g_moduleLoaderClient once (g_moduleLoaderBound, -1 until then) and keeps the service's
// version word in g_moduleLoaderVersion; IsModuleLoaderMismatched tells whether that word, the
// library's own ("2430", the end of g_kernelLibraryId) and the string "...."
// g_moduleLoaderAnyVersion points to differ; ForgetModuleLoader forgets the binding.
// SendModuleLoadRequest sends a request: a name of up to 0xFB characters and up to 0xFC bytes of
// data in the buffer g_moduleLoaderBuffer, and returns the reply's size and its word;
// LoadIopModuleFile sends one with the command 0.
#include "common.h"
#include "asm_functions.h"
#include "remote_call_client.h"
#include "unaligned_word.h"
#include "functions/memory_compare.h"
#include "functions/memory_copy.h"
#include "functions/memory_set.h"
#include "functions/remote_call.h"
#include "functions/strncpy.h"
#include "functions/system_calls.h"

// A name or a block of data of the request: 0xFC bytes.
struct ModuleBlob { u8 b[0xFC]; };
// The buffer of the request and of its reply: the size of the data it carries (the reply's
// result, in the same word), the reply's second word, the name and the data.
struct ModuleLoadBuffer { s32 size; s32 word; ModuleBlob name; ModuleBlob data; };

#define MODULE_LOADER_SERVICE_ID 0x80000006  // the IOP service of the module loader
#define MODULE_LOADER_CMD_LOAD_FILE 0         // load a module from a file
#define MODULE_LOADER_CMD_VERSION 0xFF        // reply with the service's version word
#define MODULE_LOADER_BLOB_SIZE 0xFC          // sizeof(ModuleBlob): the longest name or data
// SendModuleLoadRequest's results.
#define MODULE_LOADER_ERROR_BIND -0x10000
#define MODULE_LOADER_ERROR_CALL -0x10001
#define MODULE_LOADER_ERROR_VERSION -0x10004
#define MODULE_LOADER_BIND_RETRY_SPINS 0x100000 // the busy-wait between two tries at binding
#define KERNEL_LIBRARY_VERSION_OFFSET 12      // the version digits in g_kernelLibraryId ("PsIIlibkernl2430")

s32 g_moduleLoaderBound = -1;
const char* g_moduleLoaderAnyVersion = "....";
// A string no code reads.
extern const char g_unusedModuleLoaderAllText[] = "all";

static ModuleLoadBuffer g_moduleLoaderBuffer __attribute__((aligned(64)));
static RemoteCallClient g_moduleLoaderClient __attribute__((aligned(64)));
static s32 g_moduleLoaderVersion;

// Binds g_moduleLoaderClient to the IOP's service 0x80000006 once, retrying until it is bound, and
// keeps the service's version word in g_moduleLoaderVersion.
s32 BindModuleLoader(void)
{
    s32 delay;

    if (g_moduleLoaderBound < 0) {
        for (;;) {
            if (BindRemoteService(&g_moduleLoaderClient, MODULE_LOADER_SERVICE_ID, 0) < 0) {
                return -1;
            }
            if (g_moduleLoaderClient.server != 0) {
                g_moduleLoaderBound = 0;
                // Ask for the service's version word.
                if (CallRemoteService(&g_moduleLoaderClient, MODULE_LOADER_CMD_VERSION, 0, NULL, 0, &g_moduleLoaderBuffer, 4, NULL, NULL) < 0) {
                    return MODULE_LOADER_ERROR_CALL;
                }
                *(UnalignedWord*)&g_moduleLoaderVersion = *(UnalignedWord*)&g_moduleLoaderBuffer;
                return 0;
            }
            // The service is not up yet: spin a while before binding again.
            for (delay = MODULE_LOADER_BIND_RETRY_SPINS; delay != -1; ) delay--;
        }
    }
    return 0;
}

// Tells whether g_moduleLoaderVersion, the library's own version (the end of its identification
// string g_kernelLibraryId) and the string g_moduleLoaderAnyVersion points to all differ.
s32 IsModuleLoaderMismatched(void)
{
    s32 result = 0;
    void* libraryVersion = &g_kernelLibraryId[KERNEL_LIBRARY_VERSION_OFFSET];
    if (CompareMemory(&g_moduleLoaderVersion, libraryVersion, 4) != 0) {
        if (CompareMemory(&g_moduleLoaderVersion, g_moduleLoaderAnyVersion, 4) != 0) {
            result = CompareMemory(libraryVersion, g_moduleLoaderAnyVersion, 4) != 0;
        }
    }
    return result;
}

// Sets g_moduleLoaderBound back to -1 and clears the version word (LoadIopModules calls it).
s32 ForgetModuleLoader(void)
{
    g_moduleLoaderBound = -1;
    FillMemory(&g_moduleLoaderVersion, 0, 4);
    return 0;
}

// Sends the module loader a file name of up to 0xFB characters and up to 0xFC bytes of arguments
// with a command, and returns the reply's size and word.
s32 SendModuleLoadRequest(ModuleBlob* name, s32 size, ModuleBlob* args, s32* outReplyWord, s32 cmd)
{
    if (BindModuleLoader() < 0) {
        return MODULE_LOADER_ERROR_BIND;
    }
    if (IsModuleLoaderMismatched() != 0) {
        return MODULE_LOADER_ERROR_VERSION;
    }
    // The name (cut to 0xFB characters) and the arguments (the first 0xFC bytes when larger),
    // in the shared request buffer.
    ModuleBlob* nameField = &g_moduleLoaderBuffer.name;
    CopyStringBounded((char*)nameField, (const char*)name, MODULE_LOADER_BLOB_SIZE);
    ModuleLoadBuffer* request = &g_moduleLoaderBuffer;
    request->name.b[MODULE_LOADER_BLOB_SIZE - 1] = 0;
    if (args != NULL) {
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
    if (CallRemoteService(&g_moduleLoaderClient, cmd, 0, reply, sizeof(ModuleLoadBuffer), reply, 8, NULL, NULL) < 0) {
        return MODULE_LOADER_ERROR_CALL;
    }
    s32 replyWord = reply->word;
    s32 replySize = g_moduleLoaderBuffer.size;
    *outReplyWord = replyWord;
    return replySize;
}

// Sends a module load request (command 0) for a file name and its arguments; LoadIopModules loads
// each name of g_iopModuleNames with it.
s32 LoadIopModuleFile(ModuleBlob* name, s32 size, ModuleBlob* args)
{
    s32 replyWord[4];
    return SendModuleLoadRequest(name, size, args, replyWord, MODULE_LOADER_CMD_LOAD_FILE);
}
