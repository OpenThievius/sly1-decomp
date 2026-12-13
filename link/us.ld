/* SPDX-License-Identifier: CC0-1.0 */
/* The NTSC-U build's linker script (Makefile): link/sly1.ld and link/aliases.ld, and the names of
   three fields that some functions read as variables of their own rather than as members: the
   compiler schedules a member's load against the stores around it otherwise. */
INCLUDE sly1.ld
INCLUDE aliases.ld

g_gameTime = g_gameClock + 0x4;                 /* GameClock::time */
g_padConnectionMode = g_padRecord + 0x14;       /* PadRecord::connectionMode */
g_memoryCardNewestSlot = g_memoryCard + 0x4F48; /* MemoryCard::newestSlot */
g_destructorFunctions = g_constructorList + 0x54;
