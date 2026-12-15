// SPDX-License-Identifier: CC0-1.0
// The C library's pseudo-random numbers: the seed setter and the generator. The seed lives at
// +0x58 of the record g_libraryState points to.
#include "common.h"
#include "library_state.h"
#include "functions/library_state.h"

// The linear congruential generator's multiplier and increment, and the largest number it gives.
#define RANDOM_MULTIPLIER 0x41C64E6Du
#define RANDOM_INCREMENT 0x3039u
#define RANDOM_MAX 0x7FFFFFFFu

// Sets the pseudo-random generator's seed, the word at +0x58 of the library state record.
void SeedRandom(u32 value)
{
    g_libraryState->randomSeed = value;
}

// The next pseudo-random number: a linear congruential step (seed * RANDOM_MULTIPLIER +
// RANDOM_INCREMENT), stored back as the seed, giving the low 31 bits (0 to RANDOM_MAX).
u32 NextRandom(void)
{
    u32 state = g_libraryState->randomSeed * RANDOM_MULTIPLIER + RANDOM_INCREMENT;
    g_libraryState->randomSeed = state;
    return state & RANDOM_MAX;
}
