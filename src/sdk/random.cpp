// SPDX-License-Identifier: CC0-1.0
// The C library's pseudo-random numbers: the seed setter and the generator. The seed lives at
// +0x58 of the record g_libraryState points to.
#include "common.h"
#include "library_state.h"

// Sets the pseudo-random generator's seed, the word at +0x58 of the library state record.
void SeedRandom(u32 value)
{
    g_libraryState->randomSeed = value;
}

// The next pseudo-random number: a linear congruential step (seed * 0x41C64E6D + 0x3039), stored
// back as the seed, giving the low 31 bits (0 to 0x7FFFFFFF).
u32 NextRandom(void)
{
    u32 state = g_libraryState->randomSeed * 0x41C64E6Du + 0x3039u;
    g_libraryState->randomSeed = state;
    return state & 0x7FFFFFFFu;
}
