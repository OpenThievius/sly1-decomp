// SPDX-License-Identifier: CC0-1.0
// The last object of .text, 0x211DE0-0x211E0C, built whole (layout/us/files.tsv): the pair of
// functions that register the program's exception frame information with the runtime
// (RegisterFrameInfo, in src/sdk/unwind.c) at startup and take it back at exit. Retail's constructor
// list (g_constructorList) ends with RegisterProgramFrameInfo and its destructor list with
// ReleaseProgramFrameInfo. g_frameInfoList is the linker's list of the objects with frame information; this
// file's only data is the runtime's bookkeeping record for it, the 0x18 bytes of .bss at
// g_programFrameTable. Written for this project from retail's code.
#include "common.h"
#include "frame_table.h"

extern u8 g_frameInfoList[];

extern "C" void RegisterFrameInfo(void* begin, FrameTable* ob);
extern "C" void* DeregisterFrameInfo(void* value);

// The runtime's record of the registered frame information (include/frame_table.h).
static FrameTable g_programFrameTable;

// Run at startup (the last entry of the constructor list): registers the program's exception frame
// information (g_frameInfoList) with the runtime's RegisterFrameInfo, using the file's 0x18-byte
// record.
void RegisterProgramFrameInfo(void)
{
    RegisterFrameInfo(g_frameInfoList, &g_programFrameTable);
}

// Run at exit (the last entry of the destructor list): gives the program's exception frame
// information back to the runtime (DeregisterFrameInfo).
void ReleaseProgramFrameInfo(void)
{
    DeregisterFrameInfo(g_frameInfoList);
}
