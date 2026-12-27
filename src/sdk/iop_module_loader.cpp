// SPDX-License-Identifier: CC0-1.0
// The kernel library's loading of IOP modules: a client of the IOP's module loader service.
#include "common.h"
#include "remote_call_client.h"
#include "unaligned_word.h"
#include "kernel_calls.h"
#include "functions/memory_compare.h"
#include "functions/memory_copy.h"
#include "functions/memory_set.h"
#include "functions/remote_call.h"
#include "functions/strncpy.h"
#include "functions/system_calls.h"

#define MODULE_LOADER_SERVICE_ID 0x80000006
#define MODULE_LOADER_BIND_RETRY_SPINS 0x100000 // the spins between two tries at binding

// The service's functions.
#define MODULE_LOADER_LOAD_FILE 0
#define MODULE_LOADER_GET_VERSION 0xFF

// The client's errors.
#define MODULE_LOADER_ERROR_UNBOUND (-0x10000)
#define MODULE_LOADER_ERROR_CALL_FAILED (-0x10001)
#define MODULE_LOADER_ERROR_MISMATCHED (-0x10004)   // the service is of another version

#define MODULE_NAME_SIZE 252            // the longest module name, its terminator included
#define MODULE_ARGS_SIZE 252

// The arguments of a module: strings, one after the other.
struct ModuleArgs {
    char bytes[MODULE_ARGS_SIZE];
};

// A request to load a module, and the reply to it.
struct ModuleLoadBuffer {
    union {
        s32 argsSize;
        s32 result;             // the module's id, or an error
    };
    s32 startResult;            // what the module's start function returned
    char name[MODULE_NAME_SIZE];
    ModuleArgs args;
};

s32 g_moduleLoaderBound = -1;   // 0 once bound
// The version of a module loader that any library accepts, and of a library that accepts any.
const char* g_moduleLoaderAnyVersion = "....";
extern const char g_unusedModuleLoaderAllText[] = "all";

static ModuleLoadBuffer g_moduleLoadBuffer __attribute__((aligned(64)));
static RemoteCallClient g_moduleLoaderClient __attribute__((aligned(64)));
static char g_moduleLoaderVersion[4];

// Binds the client to the module loader, waiting until the IOP has it up, and asks its version.
// Returns 0, or a negative error; a client already bound stays as it is.
s32 BindModuleLoader(void)
{
    s32 spins;

    if (g_moduleLoaderBound < 0) {
        for (;;) {
            if (BindRemoteService(&g_moduleLoaderClient, MODULE_LOADER_SERVICE_ID, REMOTE_CALL_WAIT) < 0) {
                return -1;
            }
            if (g_moduleLoaderClient.server != NULL) {
                g_moduleLoaderBound = 0;
                if (CallRemoteService(&g_moduleLoaderClient, MODULE_LOADER_GET_VERSION, REMOTE_CALL_WAIT, NULL, 0,
                                      &g_moduleLoadBuffer, sizeof(g_moduleLoaderVersion), NULL, NULL) < 0) {
                    return MODULE_LOADER_ERROR_CALL_FAILED;
                }
                COPY_WORD(g_moduleLoaderVersion, &g_moduleLoadBuffer);
                return 0;
            }
            spins = MODULE_LOADER_BIND_RETRY_SPINS;
            while (spins-- != 0) {
            }
        }
    }
    return 0;
}

// Whether the module loader is of another version than this library. Either may accept any version.
s32 IsModuleLoaderMismatched(void)
{
    const void* libraryVersion = &g_kernelLibraryId[KERNEL_LIBRARY_VERSION_OFFSET];
    s32 mismatched = 0;
    if (CompareMemory(g_moduleLoaderVersion, libraryVersion, 4) != 0
        && CompareMemory(g_moduleLoaderVersion, g_moduleLoaderAnyVersion, 4) != 0) {
        mismatched = CompareMemory(libraryVersion, g_moduleLoaderAnyVersion, 4) != 0;
    }
    return mismatched;
}

// Forgets the module loader, which goes away with a reset of the IOP.
s32 ForgetModuleLoader(void)
{
    g_moduleLoaderBound = -1;
    FillMemory(g_moduleLoaderVersion, 0, sizeof(g_moduleLoaderVersion));
    return 0;
}

// Asks the module loader to load a module with arguments (cut to MODULE_ARGS_SIZE bytes; NULL for
// none). Returns the module's id, or a negative error.
s32 SendModuleLoadRequest(const char* name, s32 argsSize, const void* args, s32* outStartResult, s32 function)
{
    if (BindModuleLoader() < 0) {
        return MODULE_LOADER_ERROR_UNBOUND;
    }
    if (IsModuleLoaderMismatched()) {
        return MODULE_LOADER_ERROR_MISMATCHED;
    }
    CopyStringBounded(g_moduleLoadBuffer.name, name, MODULE_NAME_SIZE);
    g_moduleLoadBuffer.name[MODULE_NAME_SIZE - 1] = 0;
    if (args) {
        if (argsSize > MODULE_ARGS_SIZE) {
            g_moduleLoadBuffer.args = *(const ModuleArgs*)args;
            g_moduleLoadBuffer.argsSize = MODULE_ARGS_SIZE;
        } else {
            CopyBytes(&g_moduleLoadBuffer.args, args, argsSize);
            g_moduleLoadBuffer.argsSize = argsSize;
        }
    } else {
        g_moduleLoadBuffer.args.bytes[0] = 0;
        g_moduleLoadBuffer.argsSize = 0;
    }
    if (CallRemoteService(&g_moduleLoaderClient, function, REMOTE_CALL_WAIT, &g_moduleLoadBuffer, sizeof(ModuleLoadBuffer),
                          &g_moduleLoadBuffer, offsetof(ModuleLoadBuffer, name), NULL, NULL) < 0) {
        return MODULE_LOADER_ERROR_CALL_FAILED;
    }
    s32 result = g_moduleLoadBuffer.result;
    *outStartResult = g_moduleLoadBuffer.startResult;
    return result;
}

// Loads and starts a module from a file. Returns the module's id, or a negative error.
s32 LoadIopModuleFile(const char* path, s32 argsSize, const void* args)
{
    s32 startResult;
    return SendModuleLoadRequest(path, argsSize, args, &startResult, MODULE_LOADER_LOAD_FILE);
}
