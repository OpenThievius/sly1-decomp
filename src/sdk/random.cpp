// SPDX-License-Identifier: CC0-1.0
// The C library's pseudo-random numbers: a linear congruential generator.
#include "common.h"
#include "library_state.h"
#include "functions/library_state.h"

#define RANDOM_MULTIPLIER 1103515245
#define RANDOM_INCREMENT 12345
#define RANDOM_MAX 0x7FFFFFFF

// Starts the sequence of numbers a seed gives (srand).
void SeedRandom(u32 seed)
{
    g_libraryState->randomSeed = seed;
}

// The next number, 0 to RANDOM_MAX (rand).
u32 NextRandom(void)
{
    u32 seed = g_libraryState->randomSeed * RANDOM_MULTIPLIER + RANDOM_INCREMENT;
    g_libraryState->randomSeed = seed;
    return seed & RANDOM_MAX;
}
