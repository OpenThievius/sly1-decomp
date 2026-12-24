// SPDX-License-Identifier: CC0-1.0
// What the build links in place of src/sdk/launch_patch.cpp: an installer that installs nothing.
//
// That file's patch has the kernel of the oldest consoles end the threads of the program that is
// running before it starts another. The game never starts another, and the kernel ends the threads
// itself when a program exits, so the build does without it.
#include "functions/launch_patch.h"

// Does nothing (InitKernelLibrary calls it).
void InstallLaunchPatch(void)
{
}
