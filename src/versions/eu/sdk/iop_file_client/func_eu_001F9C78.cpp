// SPDX-License-Identifier: CC0-1.0
// Only in PAL: true when the file service's answer (g_fileClientResult, the word the client got from the
// IOP) differs from both words this client knows: the kernel library's version digits ("2430", the
// end of g_kernelLibraryId) and the string g_fileClientAnyVersion points at, which also differ from
// each other, as IsModuleLoaderMismatched tests the module loader's. CompareMemory returns 0 for
// equal words, so a known answer gives 0.
extern char g_kernelLibraryId[16];
extern const char* g_fileClientAnyVersion;   // defined at the end of iop_file_client.cpp
#include "asm_functions.h"

s32 IsFileServiceVersionUnknown(void)
{
    const void* version = &g_kernelLibraryId[12];
    const void* reply = &g_fileClientResult;
    s32 ok = 0;
    if (CompareMemory(reply, version, 4) != 0) {
        if (CompareMemory(reply, g_fileClientAnyVersion, 4) != 0) {
            ok = CompareMemory(version, g_fileClientAnyVersion, 4) != 0;
        }
    }
    return ok;
}
